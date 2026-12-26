// 1.6.1: shoving, revenge, carjacking by NPCs, the run-over threshold, steering and the new cars.
#include "sim.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>
#include <tuple>
using namespace ax;

namespace {
void check(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
size_t find(const Game& game,vec3 near){
    size_t best=Crowd::Capacity;float distance=.6f;
    for(size_t i=0;i<Crowd::Capacity;++i){
        const auto& w=game.crowd.walkers()[i];
        if(!w.active)continue;
        const float d=glm::length(vec2(w.p.x-near.x,w.p.z-near.z));
        if(d<distance){distance=d;best=i;}
    }
    return best;
}
}

int main(){
    try{
        Game game;
        // --- Shove: B / F knocks the person in front into a ragdoll, with a cooldown.
        game.resetScenario(Scenario::Brawl);
        const size_t angry=find(game,{2.f,0,-12.45f}),calm=find(game,{3.6f,0,-12.2f});
        check(angry<Crowd::Capacity&&calm<Crowd::Capacity,"brawl scene did not place its two people");
        check(game.crowd.walkers()[angry].hothead&&!game.crowd.walkers()[calm].hothead,"brawl temperaments wrong");
        game.tick({});
        check(game.canShove()&&game.shoveTarget()==int(angry),"the person in front was not the shove target");
        Input push{};push.push=true;
        game.tick(push);
        check(game.falls[angry].has_value()&&game.crowd.walkers()[angry].down,"shove did not ragdoll the target");
        check(!game.falls[calm].has_value(),"shove hit somebody off to the side");
        check(game.telemetry.shoves==1&&game.ecs.get<Ped>(game.player).shove>.9f,"shove not counted or not animated");
        check(game.grudges[angry].state==GrudgeState::Down,"hothead did not start a grudge");
        game.tick(push);
        check(game.telemetry.shoves==1,"shove ignored its cooldown");
        const vec3 hips=game.falls[angry]->rig.pelvis();
        for(int i=0;i<60;++i)game.tick({});
        check(glm::length(vec2(game.falls[angry]->rig.pelvis().x-hips.x,game.falls[angry]->rig.pelvis().z-hips.z))>.25f||
              game.falls[angry]->rig.pelvis().y<hips.y-.25f,"shoved ragdoll did not move");

        // --- Revenge on foot: gets up, walks over, winds up and punches. Player stands still.
        std::set<GrudgeState> seen;
        int ticks=0;
        for(;ticks<120*25&&game.telemetry.punches<2;++ticks){game.tick({});seen.insert(game.grudges[angry].state);}
        check(seen.count(GrudgeState::Recover)&&seen.count(GrudgeState::Chase)&&seen.count(GrudgeState::Windup),
              "revenge skipped a state (recover, chase, windup)");
        check(game.telemetry.punches>=1,"the hothead never threw a punch");
        const float firstFight=float(ticks)*STEP;
        // Fight until the player is knocked down or the attacker gives up.
        for(int i=0;i<120*20&&game.grudges[angry].state!=GrudgeState::None;++i)game.tick({});
        check(game.grudges[angry].state==GrudgeState::None,"the attacker never gave up");
        check(game.telemetry.knockouts<=1,"knocked the player down more than once");
        for(int i=0;i<120*12&&game.down();++i)game.tick({});
        check(!game.down(),"player never got up after the fight");
        check(!game.crowd.directed(angry),"the attacker was not released back to the crowd");

        // --- A calm person shoved: falls, gets up, no grudge.
        game.resetScenario(Scenario::Brawl);
        const size_t calm2=find(game,{3.6f,0,-12.2f});
        auto& me=game.ecs.get<Transform>(game.player);
        me.p=me.prev={3.6f,0,-10.9f};me.yaw=me.oldYaw=0;
        game.tick({});
        check(game.shoveTarget()==int(calm2),"could not target the calm person");
        game.tick(push);
        check(game.falls[calm2].has_value()&&game.grudges[calm2].state==GrudgeState::None,"calm person started a grudge");
        for(int i=0;i<120*10&&game.falls[calm2];++i)game.tick({});
        check(!game.falls[calm2]&&game.telemetry.punches==0,"calm person did not just get up and walk on");
        // Nobody in reach: the shove plays but hits nothing.
        me.p=me.prev={30.f,0,-30.f};
        for(int i=0;i<100;++i)game.tick({});
        const int before=game.telemetry.shoves;
        if(game.shoveTarget()<0){game.tick(push);check(game.telemetry.shoves==before,"shoved thin air into somebody");}

        // --- Run-over threshold: 2.8 m/s now knocks a person over; a crawl still stops.
        for(float speed:{1.45f,2.8f}){
            game.resetScenario(Scenario::Runover);
            game.crowd.clear();
            auto& t=game.ecs.get<Transform>(game.car);
            t.p=t.prev={4.6f,0,-40.35f};
            game.ecs.get<Vehicle>(game.car).speed=speed;
            const size_t target=game.crowd.stageWalker({4.6f,0,-43.f},PI);
            for(int k=0;k<70&&game.telemetry.runovers==0;++k)game.tick({});
            if(speed<2.f)check(game.telemetry.runovers==0,"a crawling car knocked someone over");
            else check(game.falls[target].has_value()&&game.telemetry.runovers==1,"2.8 m/s did not knock the pedestrian over");
        }
        // A pedestrian just outside the old footprint (corner clip) is now caught.
        {
            Crowd crowd(game.world);
            const size_t edge=crowd.stageWalker({4.6f+.96f+.31f+.03f,0,-44.f},0);
            const auto oldHits=crowd.sweep({4.6f,0,-36.f},{4.6f,0,-50.f},0,{.96f,2.15f},{0,0,-20.f});
            const auto newHits=crowd.sweep({4.6f,0,-36.f},{4.6f,0,-50.f},0,{.96f+.06f,2.18f},{0,0,-20.f});
            check(oldHits.empty()&&!newHits.empty()&&newHits.front().slot==edge,"wider pedestrian sweep did not catch a corner clip");
        }

        // --- Run over a hothead, stop, and lose the car (lab scene: game drives the thief).
        game.resetScenario(Scenario::Theft);
        Input brake{};brake.brake=true;
        int hitAt=-1;
        for(int k=0;k<120*4&&hitAt<0;++k){game.tick({});if(game.telemetry.runovers>0)hitAt=k;}
        check(hitAt>=0,"theft scene: the car never hit the hothead");
        size_t victim=Crowd::Capacity;
        for(size_t i=0;i<Crowd::Capacity;++i)if(game.grudges[i].state!=GrudgeState::None)victim=i;
        check(victim<Crowd::Capacity,"running over a hothead did not start a grudge");
        std::set<GrudgeState> states;
        for(int k=0;k<120*30&&game.telemetry.carThefts==0;++k){
            game.tick(brake);states.insert(game.grudges[victim].state);
        }
        check(states.count(GrudgeState::ToCar)&&states.count(GrudgeState::OpenDoor),"carjacker never went for the driver's door");
        check(game.telemetry.carThefts==1,"the hothead did not take the car");
        check(!game.driving()&&game.down()&&game.thief==int(victim)&&game.crowd.walkers()[victim].riding,
              "player was not pulled out into a ragdoll with the thief at the wheel");
        check(game.theftNotice>0,"no on-screen notice for the stolen car");
        const vec3 lost=game.ecs.get<Transform>(game.car).p;
        float opened=0;
        for(int k=0;k<120*4;++k){game.tick({});opened=std::max(opened,game.jackDoor);}
        check(glm::distance(lost,game.ecs.get<Transform>(game.car).p)>8.f,"the thief did not drive away");
        for(int k=0;k<120*10&&game.down();++k)game.tick({});
        check(!game.down()&&!game.driving(),"player did not get back up after being dragged out");
        for(int k=0;k<120*20&&game.thief>=0;++k)game.tick({});
        check(game.thief<0&&!game.crowd.walkers()[victim].riding,"the thief never left the car");

        // --- Driving off while they come for the door: they give up.
        game.resetScenario(Scenario::Theft);
        for(int k=0;k<120*4&&game.telemetry.runovers==0;++k)game.tick({});
        size_t chaser=Crowd::Capacity;
        for(size_t i=0;i<Crowd::Capacity;++i)if(game.grudges[i].state!=GrudgeState::None)chaser=i;
        check(chaser<Crowd::Capacity,"second theft run: no grudge");
        for(int k=0;k<120*20&&game.grudges[chaser].state!=GrudgeState::ToCar;++k)game.tick(brake);
        check(game.grudges[chaser].state==GrudgeState::ToCar,"second theft run: never went for the car");
        Input reverse{};reverse.throttle=-1;
        for(int k=0;k<120*12&&game.grudges[chaser].state!=GrudgeState::None;++k)game.tick(reverse);
        check(game.grudges[chaser].state==GrudgeState::None&&game.telemetry.carThefts==0&&game.driving(),
              "reversing away did not make the carjacker give up");

        // --- A grudge holder knocked down twice lets it go.
        game.resetScenario(Scenario::Brawl);
        const size_t twice=find(game,{2.f,0,-12.45f});
        check(game.provoke(twice)&&!game.provoke(twice)&&game.grudges[twice].state==GrudgeState::None,
              "second knockdown did not end the grudge");
        check(!game.provoke(twice,true),"a hard hit still produced a grudge");

        // --- Steering: a little more angle at low and medium speed than 1.6.0, same slide.
        // At 12 m/s full lock is tyre-limited in both versions, so check a part-lock
        // street turn there instead of the grip ceiling.
        for(float speed:{6.f,12.f}){
            Vehicle v;v.model=1;v.speed=speed;v.gear=speed>9?2:1;
            DriveInput in;in.steer=speed>9?.45f:1.f;in.throttle=.25f;
            for(int i=0;i<120;++i)stepDrive(v,in,false,1.f,STEP);
            const float old=v.speed/vehicleSpec(1).wheelbase*std::tan(v.steer*.53f/(1.f+std::abs(v.speed)*.103f));
            if(!(v.steeringYaw>old*1.035f))std::cerr<<"steer probe speed "<<v.speed<<" yaw "<<v.steeringYaw<<" old "<<old<<" steer "<<v.steer<<" slide "<<v.slide<<"\n";
            check(v.steeringYaw>old*1.035f,"steering is not lighter than 1.6.0 at town speed");
            check(std::abs(v.slide)<=.91f,"the extra lock brought back sideways drift");
        }

        // --- More cars: new models exist, are drivable, and the city is not monochrome.
        check(CarModels==10&&BoatModel==VehicleModels-1,"model table not extended");
        check(std::string(vehicleSpec(7).name)=="TAXI"&&std::string(vehicleSpec(8).name)=="PICAPE"&&std::string(vehicleSpec(9).name)=="CUPE",
              "new models missing");
        for(unsigned seed=0;seed<30;++seed)check(vehiclePaint(7,seed)==vehicleSpec(7).color,"a taxi was not yellow");
        std::set<std::tuple<float,float,float>> paints;
        for(int model=0;model<CarModels;++model)for(unsigned seed=0;seed<6;++seed){
            const vec3 c=vehiclePaint(model,seed);paints.insert({c.r,c.g,c.b});
        }
        check(paints.size()>=10,"traffic paint has too little variety");
        for(int model=7;model<CarModels;++model){
            Vehicle v;v.model=model;
            DriveInput gas;gas.throttle=1;
            for(int i=0;i<120*4;++i)stepDrive(v,gas,false,1.f,STEP);
            check(v.speed>12.f&&std::isfinite(v.slide),"a new model could not drive");
        }
        int parkedCars=0;
        for(const auto& p:game.parked)if(!isBoat(p.vehicle))++parkedCars;
        check(parkedCars==14,"parked car count did not grow to fourteen");

        std::cout<<"revenge tests passed: first punch after "<<firstFight<<" s; theft hit at "<<float(hitAt)*STEP
                 <<" s; door opened "<<opened<<"; paints "<<paints.size()<<"\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
