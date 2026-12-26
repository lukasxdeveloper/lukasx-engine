// LukasX Engine 1.6.1 v2 - lamp posts that snap, cars that burn and explode.
//
// Every vehicle carries a structural health (Vehicle::health, 0..100) that damageBody takes
// away crash by crash. Under 30 the engine bay smokes; at 0 it catches fire and, a few seconds
// later, explodes: a blast that throws and hurts people and props around it, damages the
// cars nearby and leaves a dark carcass with no wheels that cannot be driven.
//
// Lamp posts are part of the city geometry until a car hits one hard enough. Then the post
// is hidden in its tile and a LampPost rigid prop takes over, tipping and tumbling with the
// same solver as every other prop. Broken posts come back once the block is far behind.
#include "sim.hpp"
#include <algorithm>
#include <cmath>

namespace ax {
namespace {
constexpr float PostBreakSpeed=6.5f;    // m/s closing speed (about 23 km/h) that snaps a post
constexpr float SmokeHealth=30.f;       // below this the engine smokes
constexpr float FireFuse=5.f;           // seconds from catching fire to the explosion
constexpr float BlastRadius=8.5f;
constexpr float WreckFlameTime=10.f;
constexpr float FireRadius=3.35f;
constexpr float FireDamage=21.f;
vec3 rightOf(vec3 f){return {-f.z,0,f.x};}
std::uint32_t mix(std::uint32_t v){v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;v^=v>>16;return v;}
}

void Game::puff(vec3 at,vec3 velocity,float size,float life,bool flame){
    auto& s=smoke[nextSmoke++%smoke.size()];
    s={};
    s.p=s.prev=at;s.v=velocity;s.size=size;s.life=life;s.flame=flame;
}

void Game::updateSmoke(float dt){
    for(auto& s:smoke){
        if(s.age>=s.life)continue;
        s.prev=s.p;s.age+=dt;
        s.v.y+=(s.flame?2.2f:1.05f)*dt;              // hot air rises
        s.v*=std::exp(-(s.flame?2.4f:1.1f)*dt);
        s.v.x+=.35f*dt;                              // a light breeze carries the smoke east
        s.p+=s.v*dt;
    }
}

void Game::ignite(Vehicle& v,float fuse){
    if(v.burnt||isBoat(v))return;
    v.health=0;v.fire=std::max(0.f,FireFuse-fuse);
}

bool Game::hitLampPost(Transform& t,Vehicle& v,const World::Contact& wall,vec3 velocity,float closing){
    if(closing<PostBreakSpeed||isBoat(v))return false;
    const int index=world.postNear(wall.point,.80f);
    if(index<0)return false;
    const auto& post=world.posts[size_t(index)];
    // Only the pole itself: the contact has to be within the post's own footprint.
    if(std::abs(wall.point.x-post.base.x)>.42f||std::abs(wall.point.z-post.base.z)>.42f)return false;
    world.breakPost(index);
    brokenPosts.push_back(index);
    ++telemetry.postsBroken;
    vec3 dir(velocity.x,0,velocity.z);
    dir=glm::length(dir)>.01f?glm::normalize(dir):-wall.normal;
    const size_t slot=spawnProp(PropKind::LampPost,post.base+vec3(0,2.62f,0)+dir*.32f,post.alongX?-PI*.5f:0.f,post.tile,false);
    if(slot<props.size()){
        auto& pole=props[slot];
        // Knocked over in the direction of travel: the base is kicked forward and the top
        // lags behind, so it pivots and falls ahead of the car.
        pole.v=dir*(closing*.62f)+vec3(0,.8f,0);
        pole.w=glm::normalize(glm::cross(vec3(0,1,0),dir))*(-closing*.30f);
    }
    // The car keeps most of its speed: a 150 kg pole is not a wall.
    const float keep=glm::clamp(1.f-150.f/(vehicleMass(v)+150.f)-.13f,.45f,.9f);
    v.speed*=keep;v.slide*=keep;v.steeringYaw*=.8f;
    v.hit=true;
    damageBody(v,t,velocity,wall.normal,wall.point,closing*.48f);
    const float strength=std::clamp(closing/43.f,.10f,1.f)*.75f;
    emit(ImpactKind::Vehicle,wall.point,dir,closing,strength);
    fragments(wall.point,wall.normal,strength*.6f,ImpactKind::Vehicle);
    propHitPosition=wall.point;propHitStrength=.7f;++propHitSerial;
    return true;
}

void Game::explode(Transform& t,Vehicle& v,bool playerCar){
    if(v.burnt)return;
    const vec3 f=forward(t.yaw),r=rightOf(f);
    const vec3 velocity=vehicleVelocity(t,v);
    const vec3 centre=t.p+vec3(0,.85f,0);
    v.burnt=true;v.health=0;v.fire=0;v.burnTime=0;
    v.speed=v.slide=v.yawRate=v.steeringYaw=0;v.windshieldBroken=true;
    // The wheels and the loose panels go flying.
    for(size_t w=0;w<4;++w){
        const vec3 out=glm::normalize(r*((w<2)?-1.f:1.f)+f*((w%2==0)?.4f:-.4f)+vec3(0,.9f,0));
        losePart(v,t,wheelPart(w),velocity,out,1.f);
    }
    losePart(v,t,Part::Hood,velocity,vec3(0,1,0),1.f);
    losePart(v,t,Part::LeftDoor,velocity,-r,1.f);
    losePart(v,t,Part::RightDoor,velocity,r,1.f);
    losePart(v,t,Part::Trunk,velocity,vec3(0,1,0),1.f);
    losePart(v,t,Part::FrontBumper,velocity,f,1.f);
    losePart(v,t,Part::RearBumper,velocity,-f,1.f);
    losePart(v,t,Part::FrontLeftFender,velocity,glm::normalize(f-r),1.f);
    losePart(v,t,Part::FrontRightFender,velocity,glm::normalize(f+r),1.f);
    v.lostParts|=std::uint32_t(Part::LeftMirror)|std::uint32_t(Part::RightMirror)|std::uint32_t(Part::FrontLeftLamp)|
                 std::uint32_t(Part::FrontRightLamp)|std::uint32_t(Part::RearLeftLamp)|std::uint32_t(Part::RearRightLamp);
    emit(ImpactKind::Blast,centre,{0,1,0},0,1);
    fragments(centre,{0,1,0},1,ImpactKind::Blast);
    hitFlash=1.f;
    ++telemetry.explosions;
    std::uint32_t seed=mix(std::uint32_t(telemetry.explosions)*977u+std::uint32_t(sceneAge*100.f));
    auto random=[&](){seed=seed*1664525u+1013904223u;return float(seed>>8)/16777216.f;};
    for(int i=0;i<26;++i){
        const vec3 out(random()*2-1,.4f+random(),random()*2-1);
        puff(centre+out*.6f,out*(2.5f+random()*4.f),.9f+random()*.8f,1.8f+random()*1.6f,false);
    }
    for(int i=0;i<18;++i){
        const vec3 out(random()*2-1,.2f+random(),random()*2-1);
        puff(centre+out*.4f,out*(4.f+random()*5.f),.7f+random()*.6f,.45f+random()*.5f,true);
    }
    if(v.blamed)commitCrime(Crime::Arson,centre);
    // --- The shock wave: people, the player, other cars and loose props.
    for(size_t i=0;i<Crowd::Capacity;++i){
        const auto& w=crowd.walkers()[i];
        if(!w.active||w.riding||w.dead)continue;
        const vec3 delta=w.p+vec3(0,.9f,0)-centre;
        const float distance=glm::length(delta);
        if(distance>BlastRadius)continue;
        const float strength=1.f-distance/BlastRadius;
        const vec3 away=distance>.05f?delta/distance:vec3(0,1,0);
        const vec3 kick=away*(7.f+17.f*strength)+vec3(0,3.f+4.f*strength,0);
        if(falls[i])falls[i]->rig.impulse(kick*.6f,falls[i]->rig.pelvis());
        else{
            auto& fall=falls[i].emplace();fall.yaw=w.yaw;
            fall.rig.activate(w.p,w.yaw,w.velocity,kick,w.p+vec3(0,.8f,0)-away*.17f,std::clamp(strength+.2f,.2f,1.f));
            crowd.knockDown(i);
        }
        hurtWalker(i,140.f*strength+12.f);
    }
    auto& pt=ecs.get<Transform>(player);auto& p=ecs.get<Ped>(player);
    if(playerCar&&p.seated){
        // Sitting in it: thrown out of the fireball. Nobody walks away from that.
        p.seated=false;p.velocity={};p.up=0;
        auto& fall=playerFall.emplace();fall.yaw=t.yaw;
        const vec3 origin=t.p-r*.9f+vec3(0,.6f,0);
        fall.rig.activate(origin,t.yaw,velocity,-r*7.f+vec3(0,8.f,0),origin+vec3(0,1.1f,0),1.f);
        pt.p=pt.prev=fall.rig.pelvis();
        killPlayer();
    }else if(!p.seated&&fadeKind!=Fade::Dying){
        const vec3 delta=pt.p+vec3(0,.9f,0)-centre;
        const float distance=glm::length(delta);
        if(distance<BlastRadius){
            const float strength=1.f-distance/BlastRadius;
            const vec3 away=distance>.05f?delta/distance:vec3(0,1,0);
            const vec3 kick=away*(8.f+14.f*strength)+vec3(0,3.5f+4.f*strength,0);
            climb.reset();roofRide.reset();
            if(playerFall)playerFall->rig.impulse(kick*.6f,playerFall->rig.pelvis());
            else{
                auto& fall=playerFall.emplace();fall.yaw=pt.yaw;
                fall.rig.activate(pt.p,pt.yaw,p.velocity,kick,pt.p+vec3(0,.8f,0),std::clamp(strength+.3f,.3f,1.f));
                p.velocity={};p.up=0;
            }
            hurtPlayer(140.f*strength+10.f,centre);
        }
    }else if(p.seated&&!playerCar){
        // In another car nearby: the blast rocks it and hurts through the glass.
        const float distance=glm::distance(ecs.get<Transform>(car).p,t.p);
        if(distance<BlastRadius)hurtPlayer(35.f*(1.f-distance/BlastRadius),centre);
    }
    auto shake=[&](Transform& pose,Vehicle& other){
        if(&other==&v||other.burnt)return;
        const float distance=glm::distance(pose.p,t.p);
        if(distance>BlastRadius)return;
        const float strength=1.f-distance/BlastRadius;
        other.health=std::max(isBoat(other)?1.f:0.f,other.health-55.f*strength);
        other.wobble=std::min(1.65f,other.wobble+.8f*strength);
        other.heaveRate+=1.6f*strength;
        other.bankRate+=glm::dot(glm::normalize(pose.p-t.p+vec3(.01f,0,0)),rightOf(forward(pose.yaw)))*4.f*strength;
        other.damage=std::min(1.f,other.damage+.35f*strength);
        for(auto& dent:other.dents)dent=std::min(1.f,dent+.25f*strength);
    };
    shake(ecs.get<Transform>(car),ecs.get<Vehicle>(car));
    for(auto& entry:parked)shake(entry.pose,entry.vehicle);
    for(auto& d:drivers)if(d.active)shake(d.pose,d.vehicle);
    for(auto& c:cops)if(c.active)shake(c.pose,c.vehicle);
    for(auto& prop:props){
        if(!prop.active)continue;
        const vec3 delta=prop.p-centre;
        const float distance=glm::length(delta);
        if(distance>BlastRadius||distance<.01f)continue;
        const float strength=1.f-distance/BlastRadius;
        const float scale=std::min(1.f,220.f/propSpec(prop.kind).mass);
        prop.asleep=false;prop.quiet=0;
        prop.v+=(delta/distance*(12.f*strength)+vec3(0,6.f*strength,0))*scale;
        prop.w+=vec3(random()-.5f,random()-.5f,random()-.5f)*(10.f*strength*scale);
    }
}

bool Game::hitTree(Transform& t,Vehicle& v,const World::Contact& wall,vec3 velocity,float closing){
    if(closing<2.f||isBoat(v))return false;
    const int index=world.treeNear(wall.point,.9f);
    if(index<0)return false;
    const auto& tree=world.trees[size_t(index)];
    if(std::abs(wall.point.x-tree.base.x)>tree.radius+.35f||std::abs(wall.point.z-tree.base.z)>tree.radius+.35f)return false;
    const vec3 planar(wall.normal.x,0,wall.normal.z);
    const float normalLength=glm::length(planar);
    if(normalLength<.001f)return false;
    const vec3 direction=-planar/normalLength;
    auto found=std::find_if(treeMotions.begin(),treeMotions.end(),[&](const TreeMotion& motion){return motion.index==index;});
    if(found==treeMotions.end()){
        if(treeMotions.size()==24)return false;
        treeMotions.push_back({index});
        found=treeMotions.end()-1;
    }
    auto& motion=*found;
    if(motion.failing)return true;
    const float rating=tree.kind==TreeKind::Birch?8.f:tree.kind==TreeKind::Pine?23.f:29.f;
    const float threshold=rating*std::clamp(tree.scale,.78f,1.24f);
    const float relative=closing/threshold*std::sqrt(std::clamp(vehicleMass(v)/1450.f,.52f,2.4f));
    motion.axis=glm::cross(vec3(0,1,0),direction);
    motion.speed=std::max(motion.speed,std::clamp(relative*1.55f,.23f,2.15f));
    // Parking nudges can flex the trunk. Only substantial repeated impacts weaken it.
    motion.strain=std::min(1.6f,motion.strain+.85f*std::max(0.f,relative*relative-.15f));
    if(relative<1.f&&motion.strain<1.f)return false;
    motion.failing=true;
    // The rooted trunk no longer arrests the car once it gives way. The falling log gets its own collider.
    world.tiles[size_t(tree.tile)].colliders[tree.collider]={tree.base-vec3(0,1001.f,0),tree.base-vec3(0,1000.f,0)};
    const float mass=tree.kind==TreeKind::Birch?95.f:tree.kind==TreeKind::Pine?420.f:635.f;
    const float keep=std::clamp(1.f-mass/(vehicleMass(v)+mass)-.10f,.42f,.91f);
    v.speed*=keep;v.slide*=keep;v.steeringYaw*=.72f;
    v.hit=true;
    damageBody(v,t,velocity,wall.normal,wall.point,closing*.40f);
    const float strength=std::clamp(closing/43.f,.10f,1.f)*.65f;
    emit(ImpactKind::Vehicle,wall.point,direction,closing,strength);
    fragments(wall.point,wall.normal,strength*.5f,ImpactKind::Vehicle);
    propHitPosition=wall.point;propHitStrength=.6f;++propHitSerial;
    return true;
}

void Game::updateFallingTrees(float dt){
    for(auto it=treeMotions.begin();it!=treeMotions.end();){
        auto& motion=*it;
        const auto& tree=world.trees[size_t(motion.index)];
        if(motion.failing)motion.speed+=dt*(5.5f+2.6f*std::sin(motion.bend));
        else motion.speed+=dt*(-55.f*motion.bend-5.7f*motion.speed);
        motion.bend+=motion.speed*dt;
        const glm::quat next=glm::angleAxis(motion.bend,motion.axis);
        if(motion.failing&&motion.bend>.71f){
            const PropKind kind=tree.kind==TreeKind::Birch?PropKind::Sapling:tree.kind==TreeKind::Pine?PropKind::FallenPine:PropKind::FallenOak;
            const float half=propSpec(kind).half.y;
            const vec3 arm=next*vec3(0,half,0);
            const size_t slot=spawnProp(kind,tree.base+arm,tree.yaw,tree.tile,false);
            if(slot==props.size()){
                motion.bend=.71f;
                world.bendTree(motion.index,motion.displayed,next);
                motion.displayed=next;
                ++it;
                continue;
            }
            auto& trunk=props[slot];
            trunk.p=trunk.prev=tree.base+arm+vec3(0,.06f,0);
            trunk.q=trunk.oldQ=next*trunk.q;
            trunk.w=motion.axis*motion.speed;
            trunk.v=glm::cross(trunk.w,arm)*.77f;
            world.breakTree(motion.index);
            brokenTrees.push_back(motion.index);
            ++telemetry.treesBroken;
            it=treeMotions.erase(it);
        }else if(!motion.failing&&std::abs(motion.bend)<.003f&&std::abs(motion.speed)<.025f){
            world.bendTree(motion.index,motion.displayed,glm::quat(1,0,0,0));
            motion.strain=std::max(0.f,motion.strain-dt*.18f);
            if(motion.strain<.015f)it=treeMotions.erase(it);
            else{motion.displayed=glm::quat(1,0,0,0);++it;}
        }else{
            world.bendTree(motion.index,motion.displayed,next);
            motion.displayed=next;
            ++it;
        }
    }
}

void Game::updateWrecks(float dt){
    updateSmoke(dt);
    updateFallingTrees(dt);
    const vec3 around=focus().p;
    auto& ped=ecs.get<Ped>(player);
    const auto& playerVehicle=ecs.get<Vehicle>(car);
    const vec3 body=ped.seated?ecs.get<Transform>(car).p+vec3(0,.85f,0):
        playerFall?playerFall->rig.pelvis():ecs.get<Transform>(player).p+vec3(0,.95f,0);
    bool activeHeat=false;
    float playerHeat=0;
    std::array<float,Crowd::Capacity> walkerHeat{};
    auto expose=[&](const Vehicle& source,vec3 flame,float intensity){
        const auto water=waterAt(flame,sceneAge);
        if(water&&flame.y<=water->surface)return;
        activeHeat=true;
        intensity*=1.f-.24f*std::clamp(wetness,0.f,1.f);
        const auto heatAt=[&](vec3 target){
            const vec3 offset=target-flame;
            const float distanceSquared=glm::dot(offset,offset);
            if(distanceSquared>=FireRadius*FireRadius)return 0.f;
            const float falloff=1.f-std::max(0.f,std::sqrt(distanceSquared)-.55f)/(FireRadius-.55f);
            const float heat=intensity*falloff*falloff;
            return heat>.025f&&world.ray(flame,target,.025f)>.999f?heat:0.f;
        };
        if(fadeKind==Fade::None){
            const float heat=ped.seated && &source==&playerVehicle?intensity*.9f:
                heatAt(body)*(ped.seated?.42f:1.f);
            playerHeat=std::max(playerHeat,heat);
        }
        for(size_t i=0;i<Crowd::Capacity;++i){
            const auto& walker=crowd.walkers()[i];
            if(!walker.active||walker.riding||walker.dead)continue;
            const vec3 torso=falls[i]?falls[i]->rig.pelvis():walker.p+vec3(0,.95f,0);
            walkerHeat[i]=std::max(walkerHeat[i],heatAt(torso));
        }
    };
    // Bring broken lamp posts back once their block is far behind (props are recycled there too).
    if(int(sceneAge*2)!=int((sceneAge-dt)*2)){
        for(size_t k=0;k<brokenPosts.size();){
            const auto& post=world.posts[size_t(brokenPosts[k])];
            if(std::abs(post.base.x-around.x)>TILE*3.7f||std::abs(post.base.z-around.z)>TILE*3.7f){
                world.restorePost(brokenPosts[k]);
                brokenPosts[k]=brokenPosts.back();brokenPosts.pop_back();
            }else ++k;
        }
        for(size_t k=0;k<brokenTrees.size();){
            const auto& tree=world.trees[size_t(brokenTrees[k])];
            if(std::abs(tree.base.x-around.x)>TILE*3.7f||std::abs(tree.base.z-around.z)>TILE*3.7f){
                world.restoreTree(brokenTrees[k]);
                brokenTrees[k]=brokenTrees.back();brokenTrees.pop_back();
            }else ++k;
        }
    }
    auto burn=[&](Transform& t,Vehicle& v,bool playerCar,Driver* driver,ParkedCar* entry){
        if(isBoat(v))return;
        const bool near=glm::distance(t.p,around)<150.f;
        const vec3 f=forward(t.yaw);
        const vec3 engine=t.p+f*1.45f+vec3(0,.95f,0);
        if(v.burnt){
            v.burnTime+=dt;
            if(!near||v.burnTime>32.f)return;
            if(v.burnTime<WreckFlameTime)
                expose(v,t.p+vec3(0,.75f,0),.75f*(1.f-.6f*v.burnTime/WreckFlameTime));
            // The carcass keeps burning for a while, then only smoulders.
            const float rate=v.burnTime<WreckFlameTime?14.f:v.burnTime<20.f?6.f:2.f;
            v.smoke+=dt*rate;
            while(v.smoke>=1.f){
                v.smoke-=1.f;
                const std::uint32_t h=mix(std::uint32_t(nextSmoke)*2654435761u);
                const float a=float(h&1023u)/1023.f,b=float((h>>10)&1023u)/1023.f;
                const vec3 at=t.p+f*((a-.5f)*2.6f)+rightOf(f)*((b-.5f)*1.2f)+vec3(0,.7f,0);
                puff(at,vec3(0,1.6f,0),.55f+.4f*a,2.6f+1.2f*b,false);
                if(v.burnTime<WreckFlameTime&&(h>>20)%2==0)puff(at,vec3(0,1.2f,0),.45f+.3f*b,.5f+.3f*a,true);
            }
            return;
        }
        if(v.health<=0.f){
            const bool flames=v.fire>=0.f;   // a negative fire is the smoking lead-up (wreck scene)
            if(near&&flames)expose(v,engine,1.f);
            if(!v.onFire&&v.fire+dt>0.f){
                v.onFire=true;
                ++telemetry.fires;
                // Whoever is at the wheel gets out and runs.
                if(driver&&!driver->abandoned)leaveVehicle(*driver);
                if(entry&&entry->occupant>=0)releaseOccupant(*entry);
                crowd.alert(t.p,.55f);
            }
            v.fire+=dt;
            if(near){
                v.smoke+=dt*18.f;
                while(v.smoke>=1.f){
                    v.smoke-=1.f;
                    const std::uint32_t h=mix(std::uint32_t(nextSmoke)*2246822519u);
                    const float a=float(h&1023u)/1023.f,b=float((h>>10)&1023u)/1023.f;
                    const vec3 at=engine+rightOf(f)*((a-.5f)*1.3f)+f*((b-.5f)*.6f);
                    if(!flames||(h>>21)%3==0)puff(at,vec3(0,2.f,0)+vehicleVelocity(t,v)*.5f,.75f+.4f*a,2.4f,false);
                    else puff(at,vec3(0,1.4f,0)+vehicleVelocity(t,v)*.6f,.35f+.35f*b,.35f+.35f*a,true);
                }
            }
            if(v.fire>=FireFuse)explode(t,v,playerCar);
            return;
        }
        if(v.health<SmokeHealth&&near){
            v.smoke+=dt*(1.5f+8.f*(SmokeHealth-v.health)/SmokeHealth);
            while(v.smoke>=1.f){
                v.smoke-=1.f;
                const std::uint32_t h=mix(std::uint32_t(nextSmoke)*3266489917u);
                const float a=float(h&1023u)/1023.f;
                puff(engine+rightOf(f)*((a-.5f)*.9f),vec3(0,1.1f,0)+vehicleVelocity(t,v)*.7f,.35f+.25f*a,1.6f+a,false);
            }
        }
    };
    burn(ecs.get<Transform>(car),ecs.get<Vehicle>(car),true,nullptr,nullptr);
    for(auto& entry:parked)burn(entry.pose,entry.vehicle,false,nullptr,&entry);
    for(auto& d:drivers)if(d.active)burn(d.pose,d.vehicle,false,&d,nullptr);
    for(auto& c:cops)if(c.active)burn(c.pose,c.vehicle,false,nullptr,nullptr);
    ped.fireExposure=std::max(playerHeat,ped.fireExposure-2.4f*dt);
    if(playerHeat>.025f&&fadeKind==Fade::None)hurtPlayer(FireDamage*playerHeat*dt,body,true);
    if(!activeHeat)return;
    for(size_t i=0;i<Crowd::Capacity;++i){
        if(walkerHeat[i]<=.025f)continue;
        const auto& walker=crowd.walkers()[i];
        if(walker.dead||!walker.active||walker.riding)continue;
        showHealthBar(i);
        hurtWalker(i,FireDamage*walkerHeat[i]*dt);
    }
}
}
