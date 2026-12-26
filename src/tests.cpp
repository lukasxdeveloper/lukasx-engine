#include "sim.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ax;
static void check(bool yes,const char* s){if(!yes)throw std::runtime_error(s);}
int main(){
    try{
        Game game;
        check(GRID*TILE>=2000,"map smaller than two kilometers");
        check(game.canEnter(),"cannot enter car at spawn");
        auto& car=game.ecs.get<Transform>(game.car);
        auto& v=game.ecs.get<Vehicle>(game.car);
        auto& p=game.ecs.get<Transform>(game.player);
        Input i;
        i.interact=true;game.tick(i);check(game.driving(),"entry failed");
        i.interact=false;i.throttle=1;
        for(int k=0;k<580;++k)game.tick(i);
        check(v.speed>12&&car.p.z<-28,"car did not accelerate");
        i.interact=true;game.tick(i);check(game.driving(),"exited moving car");
        i={};i.brake=true;
        for(int k=0;k<500;++k)game.tick(i);
        check(std::abs(v.speed)<.01f,"brakes did not stop");
        i={};i.throttle=-1;
        for(int k=0;k<320;++k)game.tick(i);
        check(v.speed<-2&&v.gear==-1,"reverse did not engage");
        i={};i.brake=true;
        for(int k=0;k<300;++k)game.tick(i);
        i={};i.interact=true;game.tick(i);
        check(!game.driving()&&glm::distance(p.p,car.p)>1.4f,"safe exit failed");
        vec3 before=p.p;i={};i.move=1;
        for(int k=0;k<160;++k)game.tick(i);
        check(glm::distance(p.p,before)>1.f,"pedestrian did not move");
        auto& tile=game.world.tiles[(2+OldGridOffset)*GRID+2+OldGridOffset];
        check(!tile.footprint.empty(),"missing generated block");
        auto b=tile.footprint[0];vec3 mid=(b.hi+b.lo)*.5f;mid.y=0;
        check(game.world.blocked(mid,{.96f,2.15f},.71f,1.4f),"building OBB collision failed");
        const auto pole=tile.colliders[tile.colliders.size()-1];
        vec3 poleMid=(pole.hi+pole.lo)*.5f;poleMid.y=0;
        check(game.world.blocked(poleMid,{.96f,2.15f},1.1f,1.4f),"pole OBB collision failed");
        vec3 ccdNormal{};
        const vec3 poleChest=poleMid+vec3(0,1,0);
        const float poleFraction=game.world.fastSphereSweep(poleChest-vec3(2,0,0),poleChest+vec3(2,0,0),.08f,ccdNormal);
        check(poleFraction>.2f&&poleFraction<.5f&&ccdNormal.x<-.9f,
              "fast limb swept through the pole without a contact");
        vec3 a(b.lo.x-2,1,mid.z),z(b.lo.x+2,1,mid.z);
        float t=game.world.ray(a,z,.2f);
        check(t>.2f&&t<.5f,"camera segment did not hit facade");
        Game impact;
        impact.tick(Input{0,0,0,0,0,false,true});
        auto& it=impact.ecs.get<Transform>(impact.car);auto& iv=impact.ecs.get<Vehicle>(impact.car);
        it.p={b.lo.x-3.0f,0,mid.z};it.yaw=PI*.5f;iv.speed=22;
        bool hit=false;
        for(int k=0;k<12;++k){impact.tick({});hit|=iv.hit;}
        check(hit&&it.p.x<b.lo.x-2.f,"car penetrated building on impact");
        check(impact.driving()&&!impact.down(),"sub-threshold crash ejected the driver");
        check(!iv.windshieldBroken,"non-ejection impact incorrectly triggered windshield shards");
        Game walker;
        auto& wt=walker.ecs.get<Transform>(walker.player);
        auto& pose=walker.ecs.get<Ped>(walker.player);
        wt.p={b.lo.x-1.6f,.14f,mid.z};wt.yaw=PI*.5f;
        Input run{};run.move=1;run.sprint=true;run.look=PI*.5f;
        float reaction=0;
        for(int k=0;k<84;++k){walker.tick(run);reaction=std::max(reaction,pose.recoil);}
        check(reaction>.15f&&wt.p.x<=b.lo.x-.28f,"wall contact did not trigger body recoil");
        for(int k=0;k<200;++k)walker.tick({});
        check(pose.recoil<.01f&&std::abs(pose.lean)<.01f,"body did not recover after impact");
        Game gearing;
        gearing.resetScenario(Scenario::Runover);
        gearing.crowd.clear();
        auto& gt=gearing.ecs.get<Transform>(gearing.car);auto& gv=gearing.ecs.get<Vehicle>(gearing.car);
        // Use the test scene's traffic-free boulevard to isolate the transmission.
        gt.p.x=gt.prev.x=-148.6f;
        int highest=1;Input gas{};gas.throttle=1;
        for(int k=0;k<120*55;++k){
            if(gt.p.z<-500)gt.p.z=480;
            gearing.tick(gas);highest=std::max(highest,gv.gear);
        }
        check(highest==5,"all five forward ratios were not reached");
        Game lab;
        lab.resetScenario(Scenario::Runover);
        for(int k=0;k<144;++k)lab.tick(gas);
        check(lab.telemetry.runovers==1&&lab.telemetry.activeRagdolls>=1,"swept car did not trigger a moving pedestrian ragdoll");
        bool movingRig=false;
        for(const auto& f:lab.falls)if(f)movingRig|=f->rig.velocity().z<-1.f;
        check(movingRig,"pedestrian did not inherit forward impulse");
        lab.resetScenario(Scenario::Crash);
        for(int k=0;k<135;++k)lab.tick(gas);
        check(lab.down()&&!lab.driving()&&lab.telemetry.ejections==1,"hard barrier impact failed to eject player");
        check(lab.telemetry.glassBreaks==1&&lab.ecs.get<Vehicle>(lab.car).windshieldBroken&&
              std::count_if(lab.shards.begin(),lab.shards.end(),[](const auto& s){return s.age<s.life;})>=45,
              "frontal ejection did not open the windshield and scatter glass");
        const auto& damaged=lab.ecs.get<Vehicle>(lab.car);
        check(damaged.hoodGone&&lostPart(damaged,Part::Hood)&&lostPart(damaged,Part::FrontLeftFender)&&
              lostPart(damaged,Part::FrontRightFender),"hard frontal impact did not release its hood and fenders");
        const auto hood=std::find_if(lab.panels.begin(),lab.panels.end(),[](const auto& panel){return panel.active&&panel.part==Part::Hood;});
        check(hood!=lab.panels.end()&&std::isfinite(glm::length(hood->orientation))&&
              std::abs(glm::length(hood->orientation)-1.f)<.001f,"the detached hood lost its physical orientation");
        check(lab.focus().p.z<-216.f&&lab.focus().p.y>1.f,"ejected player did not travel over barrier");
        for(int k=0;k<120*12&&lab.down();++k)lab.tick({});
        check(!lab.down()&&!lab.driving(),"player never regained control after crash");
        lab.resetScenario(Scenario::Crash);
        lab.panels.front()={};
        auto& loose=lab.panels.front();
        loose.active=true;loose.size={1.35f,.10f,.92f};loose.mass=13.f;
        loose.p=loose.prev={4.6f,2.1f,-44.f};loose.velocity={2.f,-2.f,0};loose.angular={0,0,4.f};
        loose.orientation=loose.previousOrientation=glm::angleAxis(.65f,vec3(0,0,1));
        for(int k=0;k<840;++k)lab.tick({});
        check(loose.active&&loose.sleeping&&glm::length(loose.velocity)<.01f,"detached panel did not settle on the road");
        const auto basis=glm::mat3_cast(loose.orientation);
        const float bottom=loose.p.y-glm::dot(vec3(std::abs(basis[0].y),std::abs(basis[1].y),std::abs(basis[2].y)),loose.size*.5f);
        check(bottom>=lab.world.ground(loose.p)-.02f,"a resting detached panel sank into the road");
        auto& wakeCar=lab.ecs.get<Transform>(lab.car);
        wakeCar.p=wakeCar.prev=loose.p+vec3(0,0,2.4f);wakeCar.p.y=wakeCar.prev.y=0;
        lab.ecs.get<Vehicle>(lab.car).speed=18.f;
        lab.tick({});
        check(!loose.sleeping,"a moving car did not wake a nearby detached panel");
        lab.resetScenario(Scenario::Blast);
        for(int k=0;k<124;++k)lab.tick({});
        check(lab.telemetry.activeRagdolls>=12,"blast did not launch 12 simultaneous ragdolls");
        for(int k=0;k<180;++k)lab.tick({});
        for(const auto& fall:lab.falls)if(fall)
            check(std::isfinite(fall->rig.pelvis().y)&&fall->rig.maxJointGap()<.31f,"crowded blast destabilized a rig");
        for(float speed:{1.45f,6.f,18.f,42.f}){
            lab.resetScenario(Scenario::Runover);
            lab.crowd.clear();
            auto& vehicle=lab.ecs.get<Transform>(lab.car);
            vehicle.p=vehicle.prev={4.6f,0,-40.35f};
            lab.ecs.get<Vehicle>(lab.car).speed=speed;
            const size_t target=lab.crowd.stageWalker({4.6f,0,-43.f},PI);
            for(int k=0;k<55&&lab.telemetry.runovers==0;++k)lab.tick({});
            if(speed<3){
                check(lab.telemetry.runovers==0&&vehicle.p.z>-40.59f,
                      "slow vehicle passed through a standing pedestrian");
            }else check(lab.falls[target].has_value()&&lab.telemetry.runovers==1,
                        "vehicle failed to register a pedestrian strike at speed");
        }
        lab.resetScenario(Scenario::Crash);
        auto& crashPose=lab.ecs.get<Transform>(lab.car);
        auto& crashCar=lab.ecs.get<Vehicle>(lab.car);
        crashPose.p=crashPose.prev={b.lo.x-3.8f,0,mid.z+1.f};
        crashPose.yaw=crashPose.oldYaw=PI*.23f;
        crashCar.speed=37;
        for(int k=0;k<35;++k)lab.tick({});
        check(std::abs(crashCar.roll)>.18f&&crashCar.doorGone&&lab.down()&&lab.telemetry.ejections==1,
              "lateral impact did not start an occupied rollover and release the door");
        check(!crashCar.windshieldBroken,"lateral ejection incorrectly shattered the front pane");
        for(int k=0;k<840;++k)lab.tick({});
        check(crashCar.rollTime==0&&std::any_of(lab.panels.begin(),lab.panels.end(),
              [](const auto& panel){return panel.active&&panel.sleeping;}),
              "rollover or detached panel failed to settle");
        lab.resetScenario(Scenario::City);
        auto& parking=lab.parked[0];
        const vec3 door=parking.pose.p+vec3(0,0,-1.48f);
        const size_t passenger=lab.crowd.stageWalker(door,0);
        parking.seatTimer=0;
        lab.tick({});
        check(parking.occupant==int(passenger)&&lab.crowd.walkers()[passenger].riding,"NPC did not board parked car");
        parking.seatTimer=0;
        lab.tick({});
        const auto& exited=lab.crowd.walkers()[passenger];
        check(parking.occupant<0&&!exited.riding&&
              !carBlocksCapsule({parking.pose.p,parking.pose.yaw},exited.p,.31f,1.70f),
              "NPC did not leave at a clear door");
        check(lab.crowd.board(passenger,parking.pose.p+vec3(0,.75f,0)),"could not reseat NPC");
        parking.occupant=int(passenger);parking.seatTimer=5.f;
        const vec3 selectedCar=parking.pose.p;
        lab.ecs.get<Transform>(lab.player).p=selectedCar+vec3(0,0,2.9f);
        Input steal{};steal.interact=true;lab.tick(steal);
        check(lab.driving()&&glm::distance(lab.focus().p,selectedCar)<.1f&&!lab.crowd.walkers()[passenger].riding,
              "boarding an occupied car did not safely transfer control");
        lab.resetScenario(Scenario::Crash);
        for(int k=0;k<1200&&(!lab.playerFall||lab.playerFall->recover<0);++k)lab.tick(gas);
        check(lab.playerFall&&lab.playerFall->recover>=0,"ragdoll never found a free recovery spot");
        auto& obstruction=lab.parked[0].pose;
        const vec3 stand=lab.playerFall->feet;
        std::vector<Item> blendPose;
        lab.playerFall->rig.append(blendPose,1.f,{.2f,.3f,.4f},{.1f,.1f,.2f},.35f,stand,0,&lab.world);
        for(const auto& item:blendPose){
            const auto& m=item.model;
            const float bottom=m[3].y-.5f*(std::abs(m[0].y)+std::abs(m[1].y)+std::abs(m[2].y));
            check(bottom>=lab.world.ground(vec3(m[3]))-.035f,"get-up pose clipped through the ground");
        }
        obstruction.p=obstruction.prev=stand;
        lab.tick({});
        check(lab.playerFall&&lab.playerFall->recover<0,"blocked recovery completed through a parked car");
        obstruction.p=obstruction.prev={-25.f,0,4.4f};
        for(int k=0;k<900&&lab.down();++k)lab.tick({});
        check(!lab.down()&&!lab.world.capsuleBlocked(lab.focus().p,.31f,1.77f)&&
              lab.focus().p.y>=lab.world.ground(lab.focus().p)-.001f,"recovered inside an obstacle or below the ground");
        auto runWith=[&](bool tap){
            lab.resetScenario(Scenario::City);
            auto& feet=lab.ecs.get<Transform>(lab.player);
            feet.p=feet.prev={0,0,173.f};
            Input sprint{};sprint.move=1;sprint.sprint=true;
            for(int k=0;k<240;++k){sprint.sprintTap=tap&&k%18==0;lab.tick(sprint);}
            return std::pair<float,float>{lab.playerTravel,lab.stamina()};
        };
        const auto held=runWith(false),tapped=runWith(true);
        check(tapped.first>held.first+1.f&&tapped.second<held.second-.16f,
              "repeated sprint taps failed to increase speed and stamina use");
        lab.resetScenario(Scenario::City);
        Input jump{};jump.jump=true;lab.tick(jump);
        for(int k=0;k<36;++k)lab.tick({});
        check(lab.focus().p.y>.62f,"capsule jump did not leave ground");
        std::cout<<"simulation tests passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
