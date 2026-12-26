#include "sim.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace ax;
namespace {
void check(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
}

int main(){
    try{
        check(signalAllows({},vec3(0,0,1),2)&&!signalAllows({},vec3(1,0,0),2),
              "north/south green was not exclusive");
        check(signalAllows({},vec3(1,0,0),10)&&!signalAllows({},vec3(0,0,1),10),
              "east/west green was not exclusive");
        check(!signalAllows({},vec3(1,0,0),8.5f)&&!signalAllows({},vec3(0,0,1),8.5f),
              "junction lacked a clearance interval");
        Game game;
        game.tick({});
        check(game.telemetry.civilianCars>=6,"urban traffic did not populate the roads");
        auto& car=game.drivers[0];
        car={};car.active=true;car.direction=1;car.next=1;
        car.pose={{-15.f,0,3.2f},{-15.f,0,3.2f},PI*.5f,PI*.5f};
        car.vehicle.speed=6.f;
        for(int i=0;i<260;++i)game.tick({});
        check(car.pose.p.x>=-10.5f&&car.pose.p.x<=-8.98f&&car.vehicle.speed<1.0f,
              "driver failed to brake for the stop line");
        for(int i=0;i<120*16&&car.trips==0;++i)game.tick({});
        check(car.trips>=1&&car.pose.p.x>7.f,"driver did not clear the junction on green");
        check(game.telemetry.redWaits>0&&game.telemetry.junctions>0,"traffic decisions were not recorded");

        game.resetScenario(Scenario::City);
        game.tick({});
        auto& player=game.ecs.get<Transform>(game.player);
        player.p=player.prev={-34.f,0,75.2f};
        car={};car.active=true;car.direction=1;car.next=1;car.junction={0,0,72.f};
        car.pose={{-45.f,0,75.2f},{-45.f,0,75.2f},PI*.5f,PI*.5f};
        car.vehicle.speed=9.f;
        for(int i=0;i<250;++i)game.tick({});
        check(car.vehicle.speed<.5f&&car.pose.p.x<player.p.x-2.4f&&game.telemetry.driverYields>0,
              "driver did not yield to a person in the lane");

        const auto& walkers=game.crowd.walkers();
        const auto witness=std::find_if(walkers.begin(),walkers.end(),[](const auto& w){
            return w.active&&!w.down&&!w.riding;
        });
        check(witness!=walkers.end(),"city had no witness");
        game.crowd.alert(witness->p,1.f);
        game.tick({});
        check(witness->reaction==PedReaction::Flinch||witness->reaction==PedReaction::Flee,
              "witness ignored the accident");
        for(int i=0;i<100;++i)game.tick({});
        check(witness->reaction==PedReaction::Flee,"witness did not transition from bracing to escaping");

        game.resetScenario(Scenario::City);
        game.tick({});
        player.p=player.prev={-39.f,.14f,81.55f};
        auto& obstruction=game.ecs.get<Transform>(game.car);
        obstruction={{-33.f,0,75.2f},{-33.f,0,75.2f},PI*.5f,PI*.5f};
        car={};car.active=true;car.direction=1;car.next=1;car.junction={0,0,72.f};
        car.pose={{-38.1f,0,75.2f},{-38.1f,0,75.2f},PI*.5f,PI*.5f};
        for(int i=0;i<620;++i)game.tick({});
        check(game.telemetry.horns==1&&glm::distance(game.hornPosition,car.pose.p)<.25f,
              "driver failed to honk once at the stationary blockage");

        const vec3 shelter{184.f,.14f,-63.44f};
        check(game.world.capsuleBlocked(shelter,.31f,1.77f),"bus shelter glass had no collider");
        check(!game.world.capsuleBlocked(shelter+vec3(0,0,.99f),.31f,1.77f),
              "bus shelter blocked the sidewalk path");
        std::cout<<"traffic tests passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
