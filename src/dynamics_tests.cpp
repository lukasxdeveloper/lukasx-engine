// 1.6.0 vehicle dynamics: weight transfer, tyre limits, drivetrain layout, cargo and rollover.
#include "sim.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ax;

namespace {
void check(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
Vehicle make(int model,float speed=0,float payload=0){
    Vehicle v;v.model=model;v.speed=speed;v.payload=payload;
    v.gear=speed>30?5:speed>18?3:speed>9?2:1;
    return v;
}
float frontShare(const Vehicle& v){return v.frontLoad/(v.frontLoad+v.rearLoad);}
// Distance needed to stop from `speed` on a given surface.
float stoppingDistance(int model,float payload,float speed,float grip){
    Vehicle v=make(model,speed,payload);
    DriveInput brake;brake.brake=true;
    float distance=0;
    for(int i=0;i<120*30&&std::abs(v.speed)>.01f;++i){stepDrive(v,brake,false,grip,STEP);distance+=v.speed*STEP;}
    return distance;
}
// Highest sustained cornering acceleration, in g, holding full lock at constant throttle.
float skidpad(int model,float grip,float speed=17.f){
    Vehicle v=make(model,speed);
    DriveInput in;in.steer=1;in.throttle=.45f;
    float peak=0;
    for(int i=0;i<120*5;++i){
        stepDrive(v,in,false,grip,STEP);
        check(std::isfinite(v.speed)&&std::isfinite(v.slide)&&std::isfinite(v.steeringYaw),"tyre model produced a non-finite state");
        if(i>180)peak=std::max(peak,std::abs(v.lateralG));
    }
    return peak;
}
}

int main(){
    try{
        // --- Weight transfer: the same car, parked, launching and braking.
        Vehicle rest=make(0);
        stepDrive(rest,{},false,1.f,STEP);
        const float parked=frontShare(rest);
        check(std::abs(parked-vehicleSpec(0).frontWeight)<.02f,"static weight distribution does not match the specification");
        Vehicle launch=make(0);
        DriveInput gas;gas.throttle=1;
        float rearMost=1;
        for(int i=0;i<120;++i){stepDrive(launch,gas,false,1.f,STEP);rearMost=std::min(rearMost,frontShare(launch));}
        Vehicle stop=make(0,30.f);
        DriveInput brake;brake.brake=true;
        float frontMost=0;
        for(int i=0;i<90;++i){stepDrive(stop,brake,false,1.f,STEP);frontMost=std::max(frontMost,frontShare(stop));}
        check(rearMost<parked-.05f,"acceleration did not move load to the rear axle");
        check(frontMost>parked+.08f,"braking did not move load to the front axle");

        // --- Mass: the brakes are the same, the cargo is not.
        const float empty=stoppingDistance(2,0,20.f,1.f),loaded=stoppingDistance(2,1800.f,20.f,1.f);
        check(loaded>empty*1.35f,"a loaded truck stopped as quickly as an empty one");
        const float dry=stoppingDistance(0,0,30.f,1.f),wet=stoppingDistance(0,0,30.f,.70f),grass=stoppingDistance(0,0,30.f,.40f);
        check(wet>dry*1.05f&&grass>wet*1.3f,"surface grip did not lengthen the braking distance");

        // --- Cornering limit follows the surface, and never exceeds what the tyres can hold.
        const float dryG=skidpad(0,1.f),wetG=skidpad(0,.70f);
        check(dryG>.75f&&dryG<1.35f,"dry cornering limit is outside a believable range");
        check(wetG<dryG*.82f,"wet asphalt did not lower the cornering limit");

        // --- Driven axle: full throttle from rest on a wet road.
        auto wheelspin=[&](int model){
            Vehicle v=make(model);
            float spin=0;
            for(int i=0;i<150;++i){stepDrive(v,gas,false,.55f,STEP);spin=std::max(spin,v.wheelSpin);}
            return spin;
        };
        const float rearDrive=wheelspin(0),allDrive=wheelspin(5);
        check(rearDrive>.25f,"a powerful rear-drive car did not spin its wheels on a wet launch");
        check(allDrive<rearDrive*.6f,"four driven wheels did not improve traction");

        // --- Handbrake: locked rear tyres lose their sideways grip and the tail comes round.
        auto slideWith=[&](bool handbrake){
            Vehicle v=make(0,20.f);
            DriveInput in;in.steer=.8f;in.handbrake=handbrake;
            float slip=0;
            for(int i=0;i<150;++i){stepDrive(v,in,false,1.f,STEP);slip=std::max(slip,std::abs(v.slipRear));}
            return slip;
        };
        const float normalSlip=slideWith(false),lockedSlip=slideWith(true);
        check(lockedSlip>normalSlip*1.8f&&lockedSlip>.25f,"handbrake did not break rear traction");

        // Normal steering should stay composed and settle quickly when released.
        Vehicle roadTurn=make(0,21.f);
        DriveInput turn;turn.steer=.75f;turn.throttle=.30f;
        float sideways=0.f;
        for(int i=0;i<360;++i){
            stepDrive(roadTurn,turn,false,1.f,STEP);
            sideways=std::max(sideways,std::abs(roadTurn.slide));
        }
        check(sideways<=.91f,"ordinary cornering caused a sustained slide");
        turn.steer=0.f;
        for(int i=0;i<60;++i)stepDrive(roadTurn,turn,false,1.f,STEP);
        check(std::abs(roadTurn.slide)<.08f&&std::abs(roadTurn.steeringYaw)<.055f,
              "the car kept sliding after the steering was released");

        // Quick city turn-in and return to centre with both keyboard and partial stick input.
        auto held=[](float speed,float steering,float grip,int ticks){
            Vehicle v=make(0,speed);
            DriveInput in{};in.steer=steering;
            for(int i=0;i<ticks;++i){v.speed=speed;stepDrive(v,in,false,grip,STEP);}
            return v;
        };
        const float townSpeed=40.f/3.6f;
        const auto first=held(townSpeed,1.f,1.f,12);
        const auto partial=held(townSpeed,.45f,1.f,12);
        check(first.steeringYaw>1.32f&&partial.steeringYaw>.48f&&partial.steeringYaw<first.steeringYaw*.70f,
              "city steering was delayed or a partial stick input behaved like full lock");
        auto settled=held(townSpeed,1.f,1.f,120);
        check(townSpeed/settled.steeringYaw<6.8f&&std::abs(settled.slide)<.20f,
              "dry full-lock city turn is too wide or slides sideways");
        check(frontWheelAngle(settled,false)>frontWheelAngle(settled,true)&&
              frontWheelAngle(settled,true)>0.f,"inside and outside front wheels did not follow the turn geometry");
        const auto wetTurn=held(townSpeed,1.f,.70f,120);
        check(wetTurn.steeringYaw<settled.steeringYaw*.84f,"wet tyres turned as sharply as dry tyres");
        for(int i=0;i<24;++i){settled.speed=townSpeed;stepDrive(settled,{},false,1.f,STEP);}
        check(std::abs(settled.steeringYaw)<.13f&&std::abs(settled.slide)<.045f,
              "the car kept turning after the city steering input was released");
        const auto fastTurn=held(30.f,1.f,1.f,120);
        check(30.f/fastTurn.steeringYaw>85.f,"the city steering assist carried over to highway speed");

        // The meter follows the tighter city turn while the chassis keeps its calibrated load.
        for(float steer:{-1.f,1.f}){
            Vehicle cityTurn=make(0,11.11f);
            DriveInput corner;corner.steer=steer;
            for(int i=0;i<240;++i){
                cityTurn.speed=11.11f;
                stepDrive(cityTurn,corner,false,1.f,STEP);
            }
            const float expected=cityTurn.speed*cityTurn.steeringYaw/9.81f;
            check(std::abs(cityTurn.curveG-expected)<.02f&&cityTurn.curveG*steer>1.f,
                  "the meter did not reflect the assisted turn and its direction");
            check(cityTurn.lateralG*steer>.90f&&cityTurn.lateralG*steer<1.09f&&
                  std::abs(cityTurn.lateralG)<.60f*std::abs(cityTurn.curveG),
                  "the meter changed the calibrated chassis load");
            stepDrive(cityTurn,corner,true,1.f,STEP);
            check(cityTurn.curveG==0.f,"the meter showed cornering while overturned");
        }

        // --- Rollover: the same manoeuvre in the same van, empty and fully loaded.
        auto tips=[&](float payload){
            Vehicle v=make(6,19.f,payload);
            DriveInput in;in.steer=1;in.throttle=.5f;
            for(int i=0;i<120*4;++i)if(stepDrive(v,in,false,1.f,STEP)!=0)return true;
            return false;
        };
        check(cargoHeight(make(6,0,1400.f))>cargoHeight(make(6))+.15f,"cargo did not raise the centre of gravity");
        check(!tips(0),"an empty van rolled over in a hard corner");
        check(tips(1400.f),"a fully loaded van did not roll over at the cornering limit");
        Vehicle sport=make(0,26.f);
        DriveInput hard;hard.steer=1;hard.throttle=.6f;
        bool sportTipped=false;
        for(int i=0;i<120*4;++i)sportTipped|=stepDrive(sport,hard,false,1.f,STEP)!=0;
        check(!sportTipped,"a low sports car rolled over from cornering alone");

        // --- Straight-line stability at top speed.
        Vehicle fast=make(0,44.f);
        for(int i=0;i<120*20;++i)stepDrive(fast,gas,false,1.f,STEP);
        check(std::abs(fast.slide)<.05f&&std::abs(fast.steeringYaw)<.01f&&fast.speed>46.f,"car wandered or lost speed in a straight line");

        // --- In the game: cargo is refused by cars that cannot carry it and slows the ones that can.
        Game game;
        game.tick(Input{0,0,0,0,0,false,true});
        check(game.driving()&&!game.cycleCargo(),"a sports car accepted cargo");
        auto launchTime=[&](float payload){
            game.resetScenario(Scenario::Runover);
            game.crowd.clear();
            auto& t=game.ecs.get<Transform>(game.car);auto& v=game.ecs.get<Vehicle>(game.car);
            t.p.x=t.prev.x=-148.6f;v.model=2;v.speed=0;v.gear=1;v.payload=payload;
            Input go{};go.throttle=1;
            int ticks=0;
            while(v.speed<15.f&&ticks<120*40){game.tick(go);++ticks;}
            return float(ticks)*STEP;
        };
        const float light=launchTime(0),heavy=launchTime(1800.f);
        check(heavy>light*1.4f,"cargo did not slow the truck's acceleration");

        std::cout<<"dynamics tests passed: axle share "<<parked<<" -> launch "<<rearMost<<" / brake "<<frontMost
                 <<"; truck stop "<<empty<<" m empty, "<<loaded<<" m loaded; sport stop dry/wet/grass "<<dry<<"/"<<wet<<"/"<<grass
                 <<" m; skidpad "<<dryG<<" g dry, "<<wetG<<" g wet; wheelspin RWD "<<rearDrive<<" AWD "<<allDrive
                 <<"; rear slip "<<normalSlip<<" -> "<<lockedSlip<<" rad; truck 0-54 km/h "<<light<<" s / "<<heavy<<" s\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
