#include "sim.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace ax;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
}

int main(){
    try{
        Game game;
        game.resetScenario(Scenario::Runover);
        game.crowd.clear();
        auto& car=game.ecs.get<Vehicle>(game.car);
        auto& pose=game.ecs.get<Transform>(game.car);
        pose.p=pose.prev={0.f,0.f,-42.f};
        pose.yaw=pose.oldYaw=0.f;
        car.speed=8.f;
        const size_t slot=game.crowd.stageWalker({4.8f,0.f,-43.25f},-PI*.5f);
        game.setOfficer(slot,true);
        const auto initialHealth=game.playerHealth();
        const size_t civilian=game.crowd.stageWalker({2.7f,0.f,-43.25f},0.f);
        const size_t civilianRear=game.crowd.stageWalker({2.7f,0.f,-41.7f},0.f);
        check(!game.fireAtTyre(slot)&&!car.burstTyres,"the officer fired past a pedestrian in the shot path");
        game.crowd.despawn(civilian);game.crowd.despawn(civilianRear);
        for(int i=0;i<8&&!car.burstTyres;++i)check(game.fireAtTyre(slot),"the officer could not shoot at an exposed tyre");
        check(flatTyre(car,2)&&!flatTyre(car,0)&&game.telemetry.tyresBurst==1,"the bullet burst the wrong tyre or no tyre");
        check(!lostPart(car,wheelPart(2))&&game.playerHealth()==initialHealth,"a tyre shot detached the rim or injured the driver");
        for(int i=0;i<8&&!flatTyre(car,3);++i)check(game.fireAtTyre(slot),"the other exposed tyre could not be targeted");
        check(flatTyre(car,3)&&game.telemetry.tyresBurst==2&&!game.fireAtTyre(slot),"an already-flat tyre was shot again");

        game.resetScenario(Scenario::Runover);
        game.crowd.clear();
        game.setWanted(3);
        const size_t responder=game.crowd.stageWalker({4.8f,0.f,-44.f},-PI*.5f);
        game.setOfficer(responder,true);
        auto& order=game.officers[responder];
        order.state=Game::OfficerState::ToCar;
        order.walker=game.crowd.walkers()[responder].id;
        order.aim=1.f;
        pose.p=pose.prev={0.f,0.f,-42.f};pose.yaw=pose.oldYaw=0.f;
        car.speed=7.f;
        for(int i=0;i<240&&!car.burstTyres;++i)game.tick({});
        check(car.burstTyres&&game.telemetry.tyresBurst==1,"police AI never targeted a fleeing vehicle's exposed tyre");

        Vehicle intact{},damaged{};
        damaged.burstTyres=1;
        DriveInput gas{};gas.throttle=.62f;
        for(int i=0;i<360;++i){stepDrive(intact,gas,false,1.f,STEP);stepDrive(damaged,gas,false,1.f,STEP);}
        check(damaged.speed>5.f&&damaged.speed<intact.speed-1.f,"a flat tyre should slow the car while leaving it drivable");
        check(damaged.steeringYaw>.035f,"a flat front tyre should pull the car to that side");
        intact.speed=damaged.speed=12.f;intact.steer=damaged.steer=0.f;
        intact.steeringYaw=damaged.steeringYaw=0.f;
        DriveInput turn{};turn.steer=-1.f;
        for(int i=0;i<12;++i){stepDrive(intact,turn,false,1.f,STEP);stepDrive(damaged,turn,false,1.f,STEP);}
        check(std::abs(damaged.steeringYaw)<std::abs(intact.steeringYaw)*.8f,"flat-tyre steering responded like an intact car");

        Transform split{{7.02f,0,0.f},{},0,0};
        const auto dry=game.world.tyreContacts(split,intact,0.f);
        const auto wet=game.world.tyreContacts(split,intact,1.f);
        check(wet.front<dry.front*.8f&&wet.rear<dry.rear*.8f,"rain did not reduce the grip of individual tyre contacts");
        split.p={7.4f,0,-20.f};
        const auto curb=game.world.tyreContacts(split,intact,0.f);
        check(std::abs(curb.pull)>.005f,"split-surface steering did not detect the edge of the pavement");
        std::cout<<"Exposed tyre ray, civilian protection, retained rim and low-grip steering passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
