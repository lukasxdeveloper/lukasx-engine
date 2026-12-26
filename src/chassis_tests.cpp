#include "sim.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ax;

namespace {
void check(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
}

int main(){
    try{
        const Transform a{{0,0,0},{},0,0},b{{0,0,-4.3f},{},0,0};
        const World::Contact front{{0,0,1},{0,.55f,-2.15f},0};
        Vehicle player,light,heavy;
        player.speed=17.f;light.model=3;heavy.model=2;
        const float momentum=vehicleSpec(player.model).mass*player.speed;
        auto otherPlayer=player;
        solveChassisImpact(a,player,b,light,front);
        solveChassisImpact(a,otherPlayer,b,heavy,front);
        check(light.speed>heavy.speed+2.f&&player.speed<17.f&&heavy.speed>0.f,
              "impact failed to transfer momentum according to the vehicle mass");
        check(std::abs(momentum-vehicleSpec(player.model).mass*player.speed-
                       vehicleSpec(light.model).mass*light.speed)<.03f,"longitudinal momentum was not conserved");
        const World::Contact corner{{0,0,1},{.73f,.55f,-2.15f},0};
        Vehicle p{},q{};p.speed=15.f;
        solveChassisImpact(a,p,b,q,corner);
        check(std::abs(q.yawRate)>.35f&&p.yawRate*q.yawRate<0,"off-centre impact failed to rotate both cars");

        Game game;
        Vehicle suspension;
        const Transform curb{{6.9f,0,-38.f},{},0,0};
        for(int i=0;i<140;++i)updateSuspension(game.world,curb,suspension,0,0,STEP);
        check(suspension.heave>.03f&&suspension.bank>.02f&&suspension.grip>.9f,
              "four ground probes did not detect and settle on the curb");
        check(suspension.wheelTravel[2]>suspension.wheelTravel[0]+.07f,
              "wheels on opposite sides did not have independent travel");
        for(int i=0;i<60;++i)updateSuspension(game.world,curb,suspension,-8,0,STEP);
        check(suspension.dive<-.035f,"braking did not load the front suspension");

        auto testPush=[&](bool parked){
            game.resetScenario(Scenario::Push);
            auto& target=game.drivers[0];
            auto& spare=game.parked[0];
            if(parked){spare.pose=target.pose;spare.vehicle=target.vehicle;spare.vehicle.speed=0;target.active=false;}
            const auto& pose=parked?spare.pose:target.pose;
            const auto& car=parked?spare.vehicle:target.vehicle;
            Input drive{};drive.throttle=.30f;
            for(int i=0;i<310&&game.telemetry.vehiclePushes==0;++i)game.tick(drive);
            check(game.telemetry.vehiclePushes>0&&car.pushedFor>0,"running collision did not push the other vehicle");
            const vec3 touch=pose.p;const float yaw=pose.yaw;
            for(int i=0;i<70;++i)game.tick({});
            check(glm::distance(touch,pose.p)>.8f&&std::abs(std::remainder(pose.yaw-yaw,2*PI))>.10f,
                  "struck vehicle failed to slide and yaw after the collision");
        };
        testPush(false);
        testPush(true);
        std::cout<<"chassis tests passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
