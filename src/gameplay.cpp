
#include "sim.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace ax {
void Game::resetScenario(Scenario scene){
    scenario=scene;
    auto serial=impact.serial;
    telemetry={};impact={};impact.serial=serial;
    sceneAge=hitFlash=playerTravel=0;
    crowd.clear();
    climb.reset();roofRide.reset();roofLaunchVehicle=-1;roofLaunchVelocity={};
    playerFall.reset();for(auto& f:falls)f.reset();
    for(auto& d:debris)d={};
    for(auto& panel:panels)panel={};
    drivers={};shards={};spray={};nextShard=nextSpray=0;glassPosition={};
    nextPanel=0;
    nextDebris=0;
    wanted={};cops={};props={};
    grudges={};thief=-1;thiefTimer=jackDoor=theftNotice=0;
    // 1.6.1 v2: smoke, officers, the death/arrest fade and every broken lamp post.
    smoke={};nextSmoke=0;officers={};
    // 1.6.1 v3: gunfire, surrender and health bars.
    shots={};nextShot=0;idle=0;surrendered=false;gunpoint=0;shout=Shout::None;shoutTimer=0;copRage=0;healthBars={};
    fadeKind=Fade::None;banner=Fade::None;fadeTimer=bannerTimer=0;copDoor=0;cuffLock=false;
    for(size_t i=0;i<world.posts.size();++i)if(world.posts[i].broken)world.restorePost(int(i));
    brokenPosts.clear();
    for(size_t i=0;i<world.trees.size();++i)if(world.trees[i].broken)world.restoreTree(int(i));
    for(const auto& tree:treeMotions)world.bendTree(tree.index,tree.displayed,glm::quat(1,0,0,0));
    treeMotions.clear();
    brokenTrees.clear();
    sinkNotice=0;radio=nullptr;radioTimer=0;
    propTiles.assign(size_t(GRID*GRID),false);
    propHitStrength=0;
    vec3 vehicle{4.6f,0,-13.5f},ped{2.f,0,-11.f};
    auto& v=ecs.get<Vehicle>(car);v={};
    auto& p=ecs.get<Ped>(player);p={};
    struct Spot{vec3 p;float yaw;int model;};
    const std::array<Spot,ParkedCount> parking{{
        {{-26.f,0,4.4f},PI*.5f,1},{{24.f,0,4.4f},PI*.5f,2},{{34.f,0,-76.4f},PI*.5f,0},
        {{-4.6f,0,-18.f},PI,3},{{-4.6f,0,19.f},PI,4},{{-4.6f,0,34.f},PI,5},
        {{48.f,0,4.4f},PI*.5f,6},{{76.4f,0,-38.f},0,5},{{-32.f,0,-76.4f},-PI*.5f,1},
        {{-55.f,0,4.4f},PI*.5f,3},
        // 1.6.1: four more kerbside cars, including the new taxi, pickup and coupe.
        {{-4.6f,0,52.f},PI,7},{{100.f,0,4.4f},PI*.5f,8},{{-67.6f,0,30.f},0,9},{{-58.f,0,-76.4f},-PI*.5f,7},
        // Two speedboats, moored a short swim from the beach and from the lake shore.
        {{20.f,-1.1f,CoastStart+14.f},PI,BoatModel},{{176.f,-1.2f,198.f},PI*.5f,BoatModel},
    }};
    // Flotsam: light things float, and anything driven or thrown into the water joins them.
    for(int i=0;i<5;++i){
        const float along=float(i);
        const PropKind kind=i%3==0?PropKind::Barrel:i%3==1?PropKind::Crate:PropKind::Tyre;
        spawnProp(kind,{2.6f+along*1.7f,waterLevel(WaterKind::Sea),CoastStart+21.f+float(i%2)*3.f},along*.7f,-1,false);
        spawnProp(kind,{188.f+along*1.6f,waterLevel(WaterKind::Lake),214.f+float(i%2)*2.5f},along*.9f,-1,false);
    }
    for(size_t i=0;i<parked.size();++i){
        parked[i]={};
        const auto& spot=parking[i];
        parked[i].pose={spot.p,spot.p,spot.yaw,spot.yaw};
        parked[i].vehicle.model=spot.model;
        parked[i].vehicle.color=vehiclePaint(spot.model,unsigned(i)*11u+4u);
        parked[i].seatTimer=1.25f+float(i)*.4f;
    }
    int officerScene=-1;
    if(scene==Scenario::Runover){
        // An ordinary pedestrian, already in the path when the scenario starts.
        // The driver has enough room to steer away or see a genuine bumper strike.
        vehicle.z=-36;v.speed=32;v.gear=3;p.seated=true;ped=vehicle;
        crowd.spawnAt({4.6f,0,-47},0);
        crowd.stageWalker({-2.7f,0,-50},-.5f);
    }else if(scene==Scenario::Crash){
        vehicle.z=-181;v.speed=50;v.gear=5;p.seated=true;ped=vehicle;
    }else if(scene==Scenario::Blast){
        for(int i=0;i<12;++i){
            float a=float(i)*2*PI/12.f;
            float r=2.1f+float(i%3)*.67f;
            crowd.stageWalker({std::cos(a)*r,0,-25+std::sin(a)*r},a);
        }
    }else if(scene==Scenario::Pursuit){
        vehicle.z=-12;v.speed=9;v.gear=1;p.seated=true;ped=vehicle;
    }else if(scene==Scenario::Weight){
        // Keep this course centred so the run measures mass without a series of glancing blows.
        vehicle.z=-24;v.speed=24;v.gear=3;p.seated=true;ped=vehicle;
        for(float z:{-38.f,-43.f,-48.f})spawnProp(PropKind::Cone,{4.6f,0,z},0);
        for(float z:{-54.f,-61.f})spawnProp(PropKind::Crate,{4.6f,0,z},0);
        for(float z:{-70.f,-77.f})spawnProp(PropKind::Barrel,{4.6f,0,z},0);
        spawnProp(PropKind::Bin,{4.6f,0,-85.f},0);
        spawnProp(PropKind::Tyre,{4.6f,0,-91.f},0);
        spawnProp(PropKind::Dumpster,{4.6f,0,-100.f},0);
        spawnProp(PropKind::Barrier,{4.6f,0,-124.f},0);
    }else if(scene==Scenario::Boat){
        vehicle={4.6f,-1.1f,CoastStart+34.f};ped=vehicle;p.seated=true;
        v.model=BoatModel;v.color=vehicleSpec(BoatModel).color;v.speed=6.f;
    }else if(scene==Scenario::Rollover){
        v.model=4;v.color=vehicleSpec(v.model).color;v.damage=.22f;
        v.roll=v.oldRoll=v.rockRest=PI*.5f;
        ped={2.08f,0,-13.45f};
    }else if(scene==Scenario::Push){
        vehicle.z=-30.f;ped=vehicle;v.speed=23.f;v.gear=3;p.seated=true;
        auto& driver=drivers[0];
        const vec3 ahead{3.2f,0,-47.f};
        driver.active=true;driver.pose={ahead,ahead,0,0};driver.junction={0,0,-72.f};
        driver.vehicle.model=1;driver.vehicle.color=vehicleSpec(1).color;driver.vehicle.speed=6.f;
    }else if(scene==Scenario::Coast){
        vehicle={4.6f,0,561.f};ped=vehicle;p.seated=true;v.speed=24.f;v.gear=3;
    }else if(scene==Scenario::Lake){
        vehicle={154.f,0,216.f};ped=vehicle;p.seated=true;v.speed=19.f;v.gear=3;
    }else if(scene==Scenario::Brawl){
        // 1.6.1: on foot facing two people; the one straight ahead is a hothead.
        const size_t angry=crowd.stageWalker({2.f,0,-12.45f},PI);
        crowd.setHothead(angry,true);
        const size_t calm=crowd.stageWalker({3.6f,0,-12.2f},PI*.5f);
        crowd.setHothead(calm,false);
        // Both stand where they are (facing you) until somebody does something.
        crowd.direct(angry,{2.f,0,-11.f},0);
        crowd.direct(calm,{2.f,0,-11.f},0);
    }else if(scene==Scenario::Post){
        // 1.6.1 v2: rolling at 15 m/s (54 km/h) straight at a lamp post on the pavement.
        int best=-1;float score=1e9f;
        for(size_t i=0;i<world.posts.size();++i){
            const auto& post=world.posts[i];
            // On the boulevard pavement, east side, ahead of the start (the arm points at the road).
            if(!post.alongX||post.base.x<0.f||post.base.z>-30.f||post.base.z<-70.f)continue;
            const float d=std::abs(post.base.x-6.5f)+std::abs(post.base.z+40.f)*.2f;
            if(d<score){score=d;best=int(i);}
        }
        vehicle={6.5f,0,-12.f};
        if(best>=0){vehicle.x=world.posts[size_t(best)].base.x;vehicle.z=world.posts[size_t(best)].base.z+24.f;}
        v.speed=15.f;v.gear=2;p.seated=true;ped=vehicle;
    }else if(scene==Scenario::Wreck){
        // 1.6.1 v2: the car is already smoking and catches fire; get clear before it goes up.
        v.health=0;v.fire=-1.5f;   // 1.5 s of smoke first, then 5 s of fire
        v.damage=.7f;v.dents={.6f,.3f,.4f,.2f};
        ped={1.2f,0,-6.f};
        for(const vec3 at:{vec3{8.6f,0,-11.f},vec3{7.9f,0,-16.5f},vec3{1.5f,0,-17.f},vec3{-1.f,0,-13.f}})
            crowd.stageWalker(at,PI*.5f);
    }else if(scene==Scenario::Police){
        // 1.6.1 v2: an officer on the corner and a civilian in front of you. Shove (F) the
        // civilian and see what happens; run (Shift) and break line of sight to get away.
        const size_t civilian=crowd.stageWalker({2.f,0,-12.45f},PI);
        crowd.setHothead(civilian,false);
        crowd.direct(civilian,{2.f,0,-11.f},0);
        const size_t officer=crowd.stageWalker({-1.8f,0,-14.5f},PI*.75f);
        setOfficer(officer,true);
        crowd.direct(officer,{2.f,0,-11.f},0);
    }else if(scene==Scenario::Death){
        // 1.6.1 v2: badly hurt and heading for the barrier: the crash is the last one.
        vehicle.z=-150.f;v.speed=34.f;v.gear=4;p.seated=true;ped=vehicle;
        p.health=25.f;
    }else if(scene==Scenario::Surrender||scene==Scenario::Shootout){
        // 1.6.1 v3: wanted, on foot, with an officer drawing on you from across the road.
        // Stand still and you give up; run (the shootout) and he warns you, then fires.
        ped={2.f,0,-11.f};
        const size_t officer=crowd.stageWalker({2.f,0,-21.f},0.f);
        setOfficer(officer,true);
        crowd.direct(officer,ped,0);
        officerScene=int(officer);
    }else if(scene==Scenario::CopFight){
        // 1.6.1 v3: an officer right in front of you, not after you yet. Punch him (left mouse).
        ped={2.f,0,-11.f};
        const size_t officer=crowd.stageWalker({2.f,0,-12.25f},0.f);
        setOfficer(officer,true);
        crowd.setHothead(officer,false);
        crowd.direct(officer,ped,0);
    }else if(scene==Scenario::Island){
        // 1.6.1 v3: eastbound on the boulevard towards the new east coast: no wall any more,
        // the road ends at the beach and the sea is right after it.
        float coastX=600.f;
        while(coastX<HALF&&cityGround({coastX,0,4.6f}))coastX+=2.f;
        vehicle={coastX-120.f,0,4.6f};v.speed=16.f;v.gear=3;p.seated=true;ped=vehicle;
    }else if(scene==Scenario::Corner){
        // 1.6.1 v3: 40 km/h towards a right turn: the lighter steering makes the corner.
        vehicle={4.6f,0,-30.f};v.speed=11.f;v.gear=2;p.seated=true;ped=vehicle;
    }else if(scene==Scenario::Unflip){
        // 1.6.1 v4: on its roof in the middle of the street, at the wheel. Wait 2.5 s and hold
        // G (B on the pad) for the push back onto the wheels, or rock it with the steering.
        v.model=1;v.color=vehicleSpec(1).color;v.damage=.18f;
        v.roll=v.oldRoll=v.rockRest=PI;
        p.seated=true;ped=vehicle;
    }else if(scene==Scenario::Tumble){
        // 1.6.1 v4: three people across the lane, hit at 50 km/h: over the hood and windscreen.
        vehicle.z=-24.f;v.speed=14.f;v.gear=3;p.seated=true;ped=vehicle;
        crowd.stageWalker({4.1f,0,-44.f},PI*.5f);
        crowd.stageWalker({5.6f,0,-46.5f},-PI*.5f);
        crowd.stageWalker({3.3f,0,-50.f},0.f);
    }else if(scene==Scenario::Sink){
        // 1.6.1 v4: in the boat, a little short of the dangerous waters off the south coast.
        vehicle={4.6f,-1.1f,CoastStart+DangerCoast-40.f};ped=vehicle;p.seated=true;
        while(dangerWater(vehicle)<-DangerWarn-10.f&&vehicle.z<HALF-200.f)vehicle.z+=5.f;
        ped=vehicle;
        v.model=BoatModel;v.color=vehicleSpec(BoatModel).color;v.speed=12.f;
    }else if(scene==Scenario::Drown){
        // 1.6.1 v4: swimming well out from the beach, already short of breath.
        ped={4.6f,-1.f,CoastStart+150.f};
        p.breath=.30f;p.swimming=true;
    }else if(scene==Scenario::Manhunt){
        // 1.6.1 v4: three stars on the boulevard: pursuit cars, a roadblock ahead, a search
        // once you lose them.
        vehicle.z=-12.f;v.speed=15.f;v.gear=3;p.seated=true;ped=vehicle;
    }else if(scene==Scenario::Forest){
        // 1.6.1 v4: the road into the woods of the south-west peninsula.
        vehicle={-1008.f-3.2f,0,520.f};v.speed=12.f;v.gear=2;p.seated=true;ped=vehicle;
    }else if(scene==Scenario::Mountain){
        // 1.6.1 v4: the foot of the mountain road north of the city.
        vehicle=serraPoint(4.f);v.speed=9.f;v.gear=2;p.seated=true;ped=vehicle;
    }else if(scene==Scenario::Theft){
        // 1.6.1: rolling slowly at a hothead crossing the boulevard. Hit them, stop, wait.
        vehicle.z=-24.f;v.speed=9.f;v.gear=2;p.seated=true;ped=vehicle;
        const size_t angry=crowd.stageWalker({4.6f,0,-36.f},PI*.5f);
        crowd.setHothead(angry,true);
    }
    ecs.get<Transform>(car)={vehicle,vehicle};
    ecs.get<Transform>(player)={ped,ped};
    if(scene==Scenario::Coast||scene==Scenario::Lake||scene==Scenario::Boat){
        const float yaw=scene==Scenario::Lake?PI*.5f:PI;
        ecs.get<Transform>(car).yaw=ecs.get<Transform>(car).oldYaw=yaw;
        ecs.get<Transform>(player).yaw=ecs.get<Transform>(player).oldYaw=yaw;
    }
    if(scene==Scenario::Pursuit){setWanted(2);spawnCop(true);}
    if(scene==Scenario::Manhunt){setWanted(3);spawnCop(true);wanted.roadblockTimer=1.5f;}
    if(scene==Scenario::Sink||scene==Scenario::Drown||scene==Scenario::Forest){
        ecs.get<Transform>(car).yaw=ecs.get<Transform>(car).oldYaw=PI;
        ecs.get<Transform>(player).yaw=ecs.get<Transform>(player).oldYaw=PI;
    }
    if(scene==Scenario::Mountain){
        const vec3 a=serraPoint(4.f),b=serraPoint(12.f);
        const float yaw=std::atan2(b.x-a.x,-(b.z-a.z));
        ecs.get<Transform>(car).yaw=ecs.get<Transform>(car).oldYaw=yaw;
        ecs.get<Transform>(player).yaw=ecs.get<Transform>(player).oldYaw=yaw;
    }
    if(scene==Scenario::Island){
        ecs.get<Transform>(car).yaw=ecs.get<Transform>(car).oldYaw=PI*.5f;
        ecs.get<Transform>(player).yaw=ecs.get<Transform>(player).oldYaw=PI*.5f;
    }
    if(officerScene>=0){
        setWanted(1);wanted.spawnTimer=60.f;   // just this officer, no patrol car yet
        auto& o=officers[size_t(officerScene)];
        o={};o.state=OfficerState::Respond;o.walker=crowd.walkers()[size_t(officerScene)].id;
    }
}
// 1.6.1 v4: drives up the mountain road: aims at a point ~11 m further along it and holds
// the cruise speed (less in the hairpins).
Input serraPilot(const Game& game,float cruise){
    Input in{};
    const auto& t=game.ecs.get<Transform>(game.car);const auto& v=game.ecs.get<Vehicle>(game.car);
    float along=0;
    serraDistance(t.p,nullptr,&along);
    const vec3 ahead=serraPoint(std::min(serraLength(),along+9.f+std::abs(v.speed)*.35f));
    const vec3 further=serraPoint(std::min(serraLength(),along+26.f));
    const float want=std::atan2(ahead.x-t.p.x,-(ahead.z-t.p.z));
    const float error=std::remainder(want-t.yaw,2*PI);
    const float bendAhead=std::abs(std::remainder(std::atan2(further.x-ahead.x,-(further.z-ahead.z))-want,2*PI));
    float target=cruise*(1.f-glm::clamp(bendAhead*.55f,0.f,.55f));
    if(along>serraLength()-30.f)target=0.f;   // the summit: stop at the end of the road
    in.steer=glm::clamp(error*2.6f-v.yawRate*.15f,-1.f,1.f);
    in.throttle=v.speed<target?glm::clamp((target-v.speed)*.5f+.35f,0.f,1.f):0.f;
    in.brake=v.speed>target+2.5f||(target==0.f&&v.speed>.3f);
    return in;
}
Input lanePilot(const Game& game,float x,float cruise){
    Input in{};
    const auto& t=game.ecs.get<Transform>(game.car);const auto& v=game.ecs.get<Vehicle>(game.car);
    const float heading=std::cos(t.yaw)<0?PI:0.f;      // northbound or southbound
    const float sign=heading==0.f?1.f:-1.f;
    const float error=std::remainder(heading-t.yaw,2*PI)+sign*glm::clamp((t.p.x-x)*.08f,-.4f,.4f)*-1.f;
    in.steer=glm::clamp(error*2.2f,-1.f,1.f);
    in.throttle=v.speed<cruise?.6f:0.f;
    return in;
}
// 1.6.1 v3: drives the corner scene: hold 40 km/h, turn right into the eastbound lane at the
// first junction (z = -72), then straighten up. Shared by the benchmark and the tests.
Input cornerPilot(const Game& game){
    Input in{};
    const auto& t=game.ecs.get<Transform>(game.car);const auto& v=game.ecs.get<Vehicle>(game.car);
    in.throttle=v.speed<10.7f?.65f:0.f;
    in.brake=v.speed>11.8f;
    const float heading=std::remainder(t.yaw,2*PI);
    constexpr float turnInZ=-60.f;
    if(t.p.z<turnInZ&&heading<PI*.5f-.05f&&t.p.x<30.f)in.steer=1.f;
    else if(t.p.z<turnInZ)in.steer=std::clamp((PI*.5f-heading)*2.5f+(-67.4f-t.p.z)*-.08f,-1.f,1.f);
    in.side=in.steer;
    return in;
}
bool Game::cycleCargo(){
    auto& v=ecs.get<Vehicle>(car);
    const float capacity=vehicleSpec(v.model).payloadMax;
    if(capacity<=0||!driving()||std::abs(v.speed)>1.f||overturned(v))return false;
    v.payload=v.payload>=capacity-1.f?0.f:std::min(capacity,v.payload+capacity*.5f);
    v.heaveRate-=.6f;   // the springs take the new weight
    return true;
}
// Reports that finished and escape dives that survived this tick's vehicle sweeps.
void Game::updateCrowdEvents(){
    float heat=0;
    vec3 where{};
    while(crowd.takeReport(heat,where)){
        ++telemetry.witnessReports;
        addHeat(heat,where);
    }
    size_t slot=0;
    vec3 direction{};
    while(crowd.takeDive(slot,direction)){
        const auto& walker=crowd.walkers()[slot];
        if(falls[slot]||!walker.active||walker.down||walker.riding)continue;
        auto& fall=falls[slot].emplace();
        fall.yaw=walker.yaw;fall.dive=true;
        // A leap is a ragdoll launched sideways by the person, gentle enough to get up from.
        fall.rig.activate(walker.p,walker.yaw,walker.velocity,direction*5.75f+vec3(0,2.0f,0),walker.p+vec3(0,1.1f,0),.12f);
        crowd.knockDown(slot);
        ++telemetry.dives;
    }
}
void Game::emit(ImpactKind k,vec3 p,vec3 direction,float speed,float strength){
    impact={impact.serial+1,p,direction,strength,k};
    ++telemetry.impacts;
    telemetry.impactSpeed=speed;
    crowd.alert(p,strength);
    if(strength>.42f){
        for(auto& driver:drivers){
            const vec3 offset=p-driver.pose.p;
            if(!driver.active||driver.abandoned)continue;
            if(glm::dot(offset,offset)<144.f&&glm::dot(offset,forward(driver.pose.yaw))>0.f)
                driver.hazard=std::max(driver.hazard,.32f+strength*.82f);
            // A serious crash behind or beside a bold driver: they speed away from it.
            else if(strength>.6f&&driver.temperament>1.1f&&driver.panic<=0&&glm::dot(offset,offset)<24.f*24.f&&
                    driver.vehicle.pushedFor<=0){driver.panic=7.f;++telemetry.panics;}
        }
    }
    hitFlash=std::max(hitFlash,strength);
}
bool Game::walkerImpact(const PedHit& hit,vec3 velocity,bool byPlayer){
    const auto& walker=crowd.walkers()[hit.slot];
    if(falls[hit.slot]||walker.down||walker.riding||!walker.active)return false;
    // A slow nudge is a blocking contact. A strike loads the struck limb and produces
    // rotation around the pelvis from the real bumper height and contact offset.
    if(hit.closing<2.35f)return true;
    const float strength=std::clamp(hit.closing/29.f,.10f,1.f);
    const vec3 relative=velocity-walker.velocity;
    const vec3 tangent=relative-hit.normal*glm::dot(relative,hit.normal);
    const float tangentialSpeed=glm::length(tangent);
    const vec3 scrape=tangentialSpeed>.001f?tangent*(std::min(.16f*tangentialSpeed,.25f*hit.closing)/tangentialSpeed):vec3(0);
    const vec3 planar=hit.normal*std::min(.57f*hit.closing,23.f)+scrape;
    const vec3 push=glm::normalize(planar);
    const vec3 kick=planar+vec3(0,std::min(.20f+.075f*hit.closing,2.7f),0);
    auto& fall=falls[hit.slot].emplace();fall.yaw=hit.yaw;
    fall.rig.activate(hit.feet,hit.yaw,walker.velocity,kick,hit.contact,strength);
    crowd.knockDown(hit.slot);
    walkerStrike(hit.slot,hit.contact,push,hit.closing,byPlayer);
    return false;
}
void Game::walkerStrike(size_t slot,vec3 contact,vec3 direction,float closing,bool byPlayer){
    emit(ImpactKind::Pedestrian,contact,direction,closing,std::clamp(closing/29.f,.10f,1.f));
    ++telemetry.runovers;
    // 1.6.1 v2: the damage grows with the square of the speed. 6 m/s (22 km/h) takes about a
    // fifth of their health; from about 16 m/s (58 km/h) it kills.
    const bool officer=crowd.walkers()[slot].officer;
    const bool killed=hurtWalker(slot,closing*closing*.32f+closing*1.5f);
    if(byPlayer){
        commitCrime(killed?Crime::Kill:officer?Crime::HitPolice:Crime::HitPedestrian,contact);
        // Hotheads get up and come for the driver; the dead do not.
        if(!killed)provoke(slot);
    }
}
bool Game::releaseOccupant(ParkedCar& entry){
    if(entry.occupant<0)return true;
    const vec3 front=forward(entry.pose.yaw),right(-front.z,0,front.x);
    const size_t slot=size_t(entry.occupant);
    for(float side:{-1.f,1.f}){
        vec3 feet=entry.pose.p+right*(side*1.65f);feet.y=world.ground(feet);
        if(world.capsuleBlocked(feet,.32f,1.77f)||crowd.occupied(feet,.32f,slot)||
           world.ray(entry.pose.p+vec3(0,.8f,0),feet+vec3(0,.8f,0),.22f)<.999f)continue;
        const auto& current=ecs.get<Transform>(car);
        if(carBlocksCapsule(trafficBody(current,ecs.get<Vehicle>(car)),feet,.32f,1.77f))continue;
        bool blocked=false;
        for(const auto& other:parked)
            if(&other!=&entry&&carBlocksCapsule(trafficBody(other.pose,other.vehicle),feet,.32f,1.77f))blocked=true;
        for(const auto& driver:drivers)
            if(driver.active&&carBlocksCapsule(trafficBody(driver.pose,driver.vehicle),feet,.32f,1.77f))blocked=true;
        for(const auto& cop:cops)
            if(cop.active&&carBlocksCapsule(trafficBody(cop.pose,cop.vehicle),feet,.32f,1.77f))blocked=true;
        if(!driving()&&!down()){
            const vec3 playerFeet=ecs.get<Transform>(player).p;
            blocked|=glm::distance(vec2(feet.x,feet.z),vec2(playerFeet.x,playerFeet.z))<.67f;
        }
        if(blocked)continue;
        crowd.recover(slot,feet,entry.pose.yaw);
        entry.occupant=-1;entry.seatTimer=6.f;
        return true;
    }
    return false;
}
void Game::updateParked(float dt){
    for(size_t i=0;i<parked.size();++i){
        auto& entry=parked[i];
        if(entry.vehicle.pushedFor>0)continue;
        // Anything left in a basin keeps floating, flooding or sinking, moored boats included.
        if(coastAt(entry.pose.p)!=Coast::Land||lakeArea(entry.pose.p)){
            entry.pose.prev=entry.pose.p;
            waterVehicle(entry.pose,entry.vehicle,dt,false);
            if(glm::distance(entry.pose.p,focus().p)<120.f)updateSuspension(world,entry.pose,entry.vehicle,0,0,dt);
        }
        if(isBoat(entry.vehicle))continue;
        if(entry.pose.p.y>0.f||wildBiome(biomeAt(entry.pose.p)))followTerrain(world,entry.pose,entry.vehicle,dt);
        if(climb&&climb->vehicle==int(i)+1)continue;
        entry.seatTimer-=dt;
        if(entry.seatTimer>0)continue;
        if(entry.occupant>=0){
            if(!releaseOccupant(entry))entry.seatTimer=.35f;
            continue;
        }
        entry.seatTimer=.45f;
        if(entry.vehicle.damage>.72f||overturned(entry.vehicle)||
           glm::distance(focus().p,entry.pose.p)>75.f)continue;
        const vec3 f=forward(entry.pose.yaw),r(-f.z,0,f.x);
        const vec3 door=entry.pose.p-r*1.48f;
        for(size_t slot=0;slot<Crowd::Capacity;++slot){
            const auto& w=crowd.walkers()[slot];
            if(!w.active||w.down||w.riding||glm::distance(w.p,door)>.73f)continue;
            if(world.ray(w.p+vec3(0,.8f,0),door+vec3(0,.8f,0),.22f)<.999f)continue;
            if(crowd.board(slot,entry.pose.p+vec3(0,.75f,0))){
                entry.occupant=int(slot);entry.seatTimer=5.f;break;
            }
        }
    }
}
void Game::fragments(vec3 p,vec3 dir,float strength,ImpactKind kind){
    auto seed=impact.serial*1664525u+1013904223u;
    auto rand=[&](){seed=seed*1664525u+1013904223u;return float(seed>>8)/16777216.f;};
    int count=kind==ImpactKind::Blast?84:int(7+45*strength);
    for(int j=0;j<count;++j){
        auto& d=debris[nextDebris++%debris.size()];
        vec3 v{rand()*2-1,.3f+rand(),rand()*2-1};
        v=glm::normalize(v+(kind==ImpactKind::Blast?vec3(0):dir*.6f));
        bool spark=j%4!=0;
        d.p=d.prev=p+v*.12f+vec3(0,.04f,0);d.vel=v*(3.f+rand()*(9+12*strength));
        d.age=0;d.life=spark?.24f+rand()*.62f:.95f+rand()*.92f;d.spin=rand()*15;
        d.size=spark?vec3(.027f,.027f,.09f+rand()*.15f):vec3(.06f,.04f,.11f)*(1+rand());
        d.color=spark?vec3(1.65f,.37f,.035f):vec3(.31f,.42f,.46f);
        d.material=spark?Lamp:Metal;
    }
}
void Game::blast(){
    const vec3 center{0,.65f,-25};
    emit(ImpactKind::Blast,center,{0,1,0},0,1);
    fragments(center,{0,1,0},1,ImpactKind::Blast);
    for(size_t i=0;i<Crowd::Capacity;++i){
        const auto& w=crowd.walkers()[i];
        if(!w.active||w.down||w.riding)continue;
        vec3 delta=w.p+vec3(0,.9f,0)-center;
        float dist=glm::length(delta);if(dist>7.2f)continue;
        const float strength=std::clamp(1.f-dist/8.6f,.22f,1.f);
        auto& fall=falls[i].emplace();fall.yaw=w.yaw;
        fall.rig.activate(w.p,w.yaw,w.velocity,glm::normalize(delta)*(9+18*strength)+vec3(0,3.4f+3*strength,0),
                          w.p+vec3(0,.8f,0)-glm::normalize(delta)*.17f,strength);
        crowd.knockDown(i);
        hurtWalker(i,40.f*strength);   // the lab charge throws people more than it hurts them
    }
    auto& pt=ecs.get<Transform>(player);
    vec3 delta=pt.p+vec3(0,.8f,0)-center;
    if(!down()&&!driving()&&glm::length(delta)<7.2f){
        auto& p=ecs.get<Ped>(player);auto& f=playerFall.emplace();f.yaw=pt.yaw;
        f.rig.activate(pt.p,pt.yaw,p.velocity,glm::normalize(delta)*11.f+vec3(0,5,0),pt.p+vec3(0,.8f,0),.85f);
        p.velocity={};p.up=0;
        hurtPlayer(35.f,center);
    }
}
void Game::updateFalls(float dt){
    telemetry.pedestrians=int(std::count_if(crowd.walkers().begin(),crowd.walkers().end(),[](auto& w){return w.active;}));
    if(!playerFall&&std::none_of(falls.begin(),falls.end(),[](const auto& f){return f.has_value();})){
        telemetry.activeRagdolls=0;return;
    }
    std::array<Fall*,Crowd::Capacity+1> active{};
    std::array<size_t,Crowd::Capacity+1> slots{};
    size_t used=0;
    if(playerFall&&playerFall->recover<0){slots[used]=Crowd::Capacity;active[used++]=&*playerFall;}
    for(size_t i=0;i<falls.size();++i)if(falls[i]&&falls[i]->recover<0){slots[used]=i;active[used++]=&*falls[i];}
    const auto& t=ecs.get<Transform>(car);
    std::array<RagdollCar,std::tuple_size<Traffic>::value> vehicles{};
    Traffic bodies{};
    auto registerCar=[&](size_t i,const Transform& pose,const Vehicle& v,vec3 velocity,bool recordedMotion){
        bodies[i]=trafficBody(pose,v);
        const float half=chassisHalfHeight(v);
        const float pivot=std::abs(std::cos(v.roll))*half+std::abs(std::sin(v.roll))*.96f;
        vehicles[i]={pose.p,velocity,pose.yaw,v.roll,recordedMotion?std::remainder(v.roll-v.oldRoll,2*PI)/dt:0.f,pivot,half};
        const auto& spec=vehicleSpec(v.model);
        vehicles[i].roofTop=1.12f*spec.roof+.06f;
        vehicles[i].cabinFront=spec.cabinZ-spec.cabinLength*.5f;
        vehicles[i].cabinBack=std::min(1.9f,spec.cabinZ+spec.cabinLength*.5f);
        vehicles[i].halfWidth=.96f;
        vehicles[i].halfLength=2.15f;
        vehicles[i].yawRate=recordedMotion?std::remainder(pose.yaw-pose.oldYaw,2*PI)/dt:0.f;
        vehicles[i].hasWindscreen=!isBoat(v)&&!v.windshieldBroken;
    };
    registerCar(0,t,ecs.get<Vehicle>(car),(t.p-t.prev)/dt,true);
    for(size_t i=0;i<parked.size();++i){
        const auto& entry=parked[i];
        // Parked poses retain their last interpolation sample once they go to sleep.
        const bool rolling=entry.vehicle.pushedFor>0.f;
        registerCar(i+1,entry.pose,entry.vehicle,rolling?(entry.pose.p-entry.pose.prev)/dt:vec3(0),rolling);
    }
    size_t countVehicles=parked.size()+1;
    for(const auto& cop:cops)
        if(cop.active)registerCar(countVehicles++,cop.pose,cop.vehicle,(cop.pose.p-cop.pose.prev)/dt,true);
    for(const auto& driver:drivers)
        if(driver.active)registerCar(countVehicles++,driver.pose,driver.vehicle,(driver.pose.p-driver.pose.prev)/dt,true);
    std::array<const RagdollCar*,Crowd::Capacity+1> contacted{};
    auto physics=[&](size_t i){
        auto* f=active[i];
        const bool ejecting=playerFall&&f==&*playerFall&&f->rig.elapsed<.15f;
        const RagdollCar* nearest=nullptr;
        float distance=9.f;
        const vec3 pelvis=f->rig.pelvis();
        for(size_t j=ejecting?1:0;j<countVehicles;++j){
            const auto& vehicle=vehicles[j];
            const vec3 gap=pelvis-vehicle.position+vehicle.velocity*(.5f*dt);
            if(glm::dot(gap,gap)>36.f)continue;
            const vec3 front=forward(vehicle.yaw),right(-front.z,0,front.x);
            const vec3 extent(bodies[j].width+.5f*dt*std::abs(glm::dot(vehicle.velocity,right)),
                              bodies[j].height*.5f,
                              vehicle.halfLength+.5f*dt*std::abs(glm::dot(vehicle.velocity,front)));
            const vec3 local(glm::dot(gap,right),gap.y-extent.y,glm::dot(gap,front));
            const vec3 outside=glm::max(glm::abs(local)-extent,vec3(0));
            const float score=glm::dot(outside,outside)+.008f*glm::dot(local,local);
            if(score<distance){distance=score;nearest=&vehicle;}
        }
        f->rig.step(dt,world,nearest,sceneAge);
        contacted[i]=nearest;
    };
    if(used>=4)jobs.parallelFor(used,physics);
    else for(size_t i=0;i<used;++i)physics(i);
    // An escape dive can still be struck. Preserve the running rigid-body pose and
    // account for the measured chassis contact once, instead of launching a new rig.
    for(size_t i=0;i<used;++i){
        const auto* vehicle=contacted[i];
        auto& f=*active[i];
        const float speed=f.rig.vehicleImpactSpeed();
        if(slots[i]>=Crowd::Capacity||!f.dive||!vehicle||speed<4.5f||glm::dot(vehicle->velocity,vehicle->velocity)<16.f)continue;
        f.dive=false;
        walkerStrike(slots[i],f.rig.pelvis(),glm::normalize(vehicle->velocity),speed,vehicle==vehicles.data()&&driving());
    }
    auto freeToStand=[&](vec3 feet,size_t slot){
        if(world.capsuleBlocked(feet,.32f,1.77f)||crowd.occupied(feet,.32f,slot))return false;
        for(size_t j=0;j<countVehicles;++j)
            if(carBlocksCapsule(bodies[j],feet,.35f,1.77f))return false;
        if(slot<Crowd::Capacity&&!driving()&&!down()){
            vec3 d=feet-ecs.get<Transform>(player).p;
            if(std::abs(d.y)<1.65f&&d.x*d.x+d.z*d.z<.62f*.62f)return false;
        }
        return true;
    };
    telemetry.floatingBodies=0;
    // 1.6.1 v2: landing hard hurts (the player too).
    if(playerFall&&playerFall->recover<0)hurtByFall(*playerFall,Crowd::Capacity,dt);
    for(size_t i=0;i<falls.size();++i)if(falls[i]&&falls[i]->recover<0)hurtByFall(*falls[i],i,dt);
    auto advance=[&](Fall& f,size_t slot){
        if(f.dead){f.deadTime+=dt;return false;}   // the dead do not get up
        if(f.recover>=0){
            if(!freeToStand(f.feet,slot)){f.recover=-1;f.retry=.12f;return false;}
            f.recover+=dt;return f.recover>=1.02f;
        }
        // A body in deep water floats instead of resting on the ground.
        const vec3 hips=f.rig.pelvis();
        const auto water=waterAt(hips,sceneAge);
        if(water&&water->surface-world.ground(hips)>.96f&&hips.y<water->surface+.45f){
            if(!f.wet){f.wet=true;sprayWater(hips,f.rig.velocity(),.6f);}
            if(slot<Crowd::Capacity||hips.y>water->surface-.65f)f.afloat+=dt;
            else f.afloat=0;
            ++telemetry.floatingBodies;
            if(slot<Crowd::Capacity)return false;      // pedestrians cannot swim; they drift
            if(f.afloat<1.5f)return false;
            f.feet={hips.x,water->surface-.95f,hips.z}; // the player comes round and starts swimming
            return true;
        }
        f.afloat=0;
        if(f.rig.elapsed<(f.dive?.85f:1.30f)||(!f.rig.resting()&&f.rig.elapsed<(f.dive?2.4f:5.5f)))return false;
        f.retry-=dt;
        if(f.retry>0)return false;
        const vec3 pelvis=f.rig.pelvis();
        if(pelvis.y>world.ground(pelvis)+1.04f)return false;
        f.faceDown=f.rig.faceDown();
        for(float dist:{0.f,.58f,1.18f,1.85f,2.5f})for(int dir=0;dir<(dist==0?1:8);++dir){
            vec3 ground=pelvis+forward(float(dir)*PI/4)*dist;ground.y=world.ground(ground);
            if(!freeToStand(ground,slot))continue;
            if(dist>0.f&&world.ray(pelvis,ground+vec3(0,.45f,0),.13f)<.999f)continue;
            f.feet=ground;f.recover=0;return false;
        }
        f.retry=.14f;return false;
    };
    int count=0;
    if(playerFall){
        auto& p=ecs.get<Transform>(player);
        auto& f=*playerFall;
        bool done=advance(f,Crowd::Capacity);
        p.p=f.recover<0?f.rig.pelvis():glm::mix(f.rig.pelvis(),f.feet+vec3(0,.83f,0),std::clamp(f.recover,0.f,1.f));
        if(done){
            p.p=p.prev=f.feet;p.yaw=p.oldYaw=f.yaw+(f.faceDown?0.f:PI);
            auto& ped=ecs.get<Ped>(player);
            const float stamina=ped.stamina,health=ped.health;ped={};ped.stamina=stamina;ped.health=health;
            ped.swimming=f.afloat>=1.5f;
            playerFall.reset();
        }else ++count;
    }
    for(size_t i=0;i<falls.size();++i)if(falls[i]){
        auto& f=*falls[i];
        if(advance(f,i)){crowd.recover(i,f.feet,f.yaw+(f.faceDown?0.f:PI));falls[i].reset();}
        else if(f.afloat>18.f&&glm::distance(f.rig.pelvis(),focus().p)>70.f){
            crowd.despawn(i);falls[i].reset();          // long gone and far away: free the slot
        }else if(f.dead&&[&]{
            // A body is taken away once nobody is looking: out of sight or far enough.
            const vec3 body=f.rig.pelvis(),eye=focus().p+vec3(0,1.5f,0);
            const float distance=glm::distance(body,eye);
            const bool hidden=distance>45.f||world.ray(eye,body+vec3(0,.3f,0),.05f)<.999f;
            f.unseen=hidden?f.unseen+dt:0.f;
            return (f.deadTime>20.f&&f.unseen>3.f)||distance>120.f;
        }()){
            crowd.despawn(i);falls[i].reset();
        }else{
            vec3 feet=f.recover>=0?f.feet:f.rig.pelvis();
            const float ground=world.ground(feet);
            const bool grounded=f.recover>=0||feet.y-ground<.78f;
            if(grounded)feet.y=ground;
            crowd.trackFall(i,feet,grounded);
            ++count;
        }
    }
    telemetry.activeRagdolls=count;
}
std::vector<DebugLine> Game::debugLines()const{
    std::vector<DebugLine> out;out.reserve(400);
    const vec3 around=focus().p;
    world.nearby({around.x-27,around.z-27},{around.x+27,around.z+27},[&](const Bounds& b){
        vec3 c=(b.lo+b.hi)*.5f;if(glm::distance(c,around)>45.f)return;
        for(int y:{0,1}){
            float h=y?b.hi.y:b.lo.y;
            vec3 a(b.lo.x,h,b.lo.z),d(b.hi.x,h,b.lo.z),e(b.hi.x,h,b.hi.z),f(b.lo.x,h,b.hi.z);
            vec4 tint(.24f,.77f,.99f,.65f);
            out.insert(out.end(),{{a,d,tint},{d,e,tint},{e,f,tint},{f,a,tint}});
        }
        for(float x:{b.lo.x,b.hi.x})for(float z:{b.lo.z,b.hi.z})
            out.push_back({{x,b.lo.y,z},{x,b.hi.y,z},{.24f,.77f,.99f,.65f}});
    });
    static constexpr int parent[Ragdoll::boneCount]={-1,0,1,2,3,3,5,6,3,8,9,0,11,12,0,14,15};
    auto drawRig=[&](const Fall& f){
        for(int i=1;i<Ragdoll::boneCount;++i)
            out.push_back({f.rig.bonePosition(parent[i]),f.rig.bonePosition(i),{1,.83f,.19f,1}});
    };
    if(playerFall)drawRig(*playerFall);
    for(const auto& f:falls)if(f)drawRig(*f);
    const auto& nodes=crowd.navigation().nodes();
    for(const auto& n:nodes)if(glm::distance(around,n.p)<27.f){
        for(int i=0;i<n.count;++i)
            out.push_back({n.p+vec3(0,.05f,0),nodes[size_t(n.links[i])].p+vec3(0,.05f,0),{.23f,.95f,.52f,.55f}});
    }
    for(size_t n=0;n<Crowd::Capacity;++n){
        const auto& w=crowd.walkers()[n];
        if(!w.active||w.down||w.riding||glm::distance(w.p,around)>29.f)continue;
        const auto& path=crowd.route(n);
        for(size_t j=1;j<path.size()&&j<10;++j)
            out.push_back({nodes[size_t(path[j-1])].p+vec3(0,.1f,0),nodes[size_t(path[j])].p+vec3(0,.1f,0),{.98f,.70f,.21f,.50f}});
    }
    for(const auto& cop:cops){
        if(!cop.active)continue;
        // Red while it sees the suspect, blue while it is driving the road grid.
        const vec4 tint=cop.sees?vec4(1,.2f,.2f,.9f):vec4(.3f,.5f,1,.9f);
        out.push_back({cop.pose.p+vec3(0,1.5f,0),(cop.sees?focus().p:cop.goal)+vec3(0,1.f,0),tint});
    }
    for(const auto& prop:props){
        if(!prop.active||prop.asleep||glm::distance(prop.p,around)>40.f)continue;
        out.push_back({prop.p,prop.p+prop.v*.25f,{.95f,.95f,.3f,.9f}});
    }
    if(impact.serial&&hitFlash>.01f)
        out.push_back({impact.position,impact.position+impact.direction*2.8f,{1,.51f,.18f,1}});
    return out;
}
}
