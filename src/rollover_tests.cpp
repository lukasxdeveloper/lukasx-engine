#include "sim.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ax;
namespace {
void check(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
Input interact(){Input in{};in.interact=true;return in;}
float runClimb(Game& game){
    check(game.canClimb(),"no climb route to an exposed door");
    game.tick(interact());
    check(game.climbing()&&!game.driving(),"entry skipped climbing");
    float highest=game.focus().p.y;
    for(int i=0;i<240&&game.climbing();++i){game.tick({});highest=std::max(highest,game.focus().p.y);}
    check(game.driving()&&!game.climbing()&&game.telemetry.climbs==1,"climb never transferred control to the seat");
    return highest;
}
void rock(Game& game,int ticks,int interval,float steer=1.f){
    for(int i=0;i<ticks;++i){Input in{};in.steer=(i/interval)%2?-steer:steer;game.tick(in);}
}
std::vector<Bounds>& tileFor(World& world,vec3 at){
    const int x=int(std::floor((at.x+HALF)/TILE)),z=int(std::floor((at.z+HALF)/TILE));
    return world.tiles[size_t(z*GRID+x)].colliders;
}
}
int main(){
    try{
        Game game;
        auto& car=game.ecs.get<Vehicle>(game.car);
        auto& transform=game.ecs.get<Transform>(game.car);
        auto& player=game.ecs.get<Transform>(game.player);
        std::array<int,VehicleModels> models{};
        ++models[size_t(car.model)];
        for(const auto& parked:game.parked){
            ++models[size_t(parked.vehicle.model)];
            check(!game.world.blocked(parked.pose.p,{.96f,2.15f},parked.pose.yaw,1.75f),"parked car spawns inside city geometry");
        }
        check(std::all_of(models.begin(),models.end(),[](int n){return n>0;}),"some models aren't present in the city");
        game.resetScenario(Scenario::Rollover);
        check(runClimb(game)>1.40f,"the player never actually climbed above the side of the vehicle");
        const vec3 start=transform.p;
        Input gas{};gas.throttle=1;
        for(int i=0;i<120;++i)game.tick(gas);
        check(overturned(car)&&glm::distance(start,transform.p)<.01f,"throttle moved a tipped vehicle");
        rock(game,240,10000);
        check(overturned(car)&&game.telemetry.recoveries==0,"holding a single direction righted the car");
        rock(game,180,25,.28f);
        check(overturned(car)&&game.telemetry.recoveries==0,"small stick motion righted the car");
        rock(game,480,29);
        check(!overturned(car)&&game.telemetry.recoveries==1&&glm::distance(start,transform.p)<.01f,"alternating strokes failed to restore four wheels");
        for(int i=0;i<125;++i)game.tick(gas);
        check(car.speed>2.f&&glm::distance(start,transform.p)>.5f,"vehicle wasn't drivable after righting");

        game.resetScenario(Scenario::Rollover);
        car.roll=car.oldRoll=car.rockRest=-PI*.5f;
        check(runClimb(game)>1.40f,"opposite side had no usable climbing route");
        rock(game,480,26);
        check(!overturned(car)&&game.telemetry.recoveries==1,"opposite side did not recover");
        game.resetScenario(Scenario::Rollover);
        car.roll=car.oldRoll=car.rockRest=PI;
        runClimb(game);
        rock(game,530,30);
        check(!overturned(car)&&game.telemetry.recoveries==1,"car did not recover from the roof");

        game.resetScenario(Scenario::Rollover);
        auto& wallTile=tileFor(game.world,{2.78f,0,-13.5f});
        wallTile.push_back({{2.74f,0,-15.6f},{2.93f,3.2f,-11.6f}});
        check(!game.canClimb(),"climb route incorrectly passed through a wall");
        game.tick(interact());
        check(!game.driving()&&!game.climbing(),"player mounted through a wall");
        wallTile.pop_back();
        game.tick(interact());
        check(game.climbing(),"unable to start climb with obstruction removed");
        for(int i=0;i<36;++i)game.tick({});
        game.tick(interact());
        check(!game.climbing()&&!game.driving()&&!game.world.capsuleBlocked(player.p,.29f,1.77f),"climb did not cancel at a clear point");
        runClimb(game);
        auto& rollTile=tileFor(game.world,transform.p);
        rollTile.push_back({transform.p+vec3(1.06f,0,-2.5f),transform.p+vec3(1.33f,2.8f,2.5f)});
        rock(game,550,29);
        check(overturned(car)&&game.telemetry.recoveries==0,"chassis righted through an obstruction");
        rollTile.pop_back();
        rock(game,490,29);
        check(game.telemetry.recoveries==1&&!overturned(car),"removing obstruction did not allow recovery");

        game.resetScenario(Scenario::City);
        auto& parked=game.parked[0];
        const vec3 previous=transform.p,selected=parked.pose.p;
        parked.vehicle.roll=parked.vehicle.oldRoll=parked.vehicle.rockRest=PI*.5f;
        player.p=player.prev=selected+vec3(0,0,-2.45f);
        runClimb(game);
        check(glm::distance(transform.p,selected)<.05f&&glm::distance(parked.pose.p,previous)<.05f,"parked climb lost or duplicated a car");
        rock(game,480,30);
        check(!overturned(car)&&game.telemetry.recoveries==1,"parked car did not recover");
        game.tick(interact());
        check(!game.driving()&&!carBlocksCapsule(trafficBody(transform,car),player.p,.29f,1.77f),"exit left the player intersecting the vehicle");
        game.resetScenario(Scenario::City);
        const vec3 roofSide=transform.p+vec3(-1.57f,0,.65f);
        player.p=player.prev=roofSide;
        auto& cover=tileFor(game.world,transform.p);
        cover.push_back({transform.p+vec3(-1.1f,2.12f,-.9f),transform.p+vec3(1.1f,3.4f,1.9f)});
        check(!game.canClimbRoof(),"roof was offered under a low ceiling");
        cover.pop_back();
        check(game.canClimbRoof()&&game.canEnter(),"roof or normal entry missing beside the upright car");
        Input roof{};roof.climbRoof=true;
        game.tick(roof);
        check(game.climbingRoof()&&!game.driving(),"roof input selected the seat");
        for(int i=0;i<230&&game.climbing();++i)game.tick({});
        check(game.onVehicleRoof()&&!game.driving()&&player.p.y>1.1f,"player did not reach the roof");
        const float roofZ=player.p.z-transform.p.z;
        car.speed=2.2f;
        for(int i=0;i<28;++i)game.tick({});
        check(game.onVehicleRoof()&&std::abs(player.p.z-transform.p.z-roofZ)<.09f,"roof rider was not carried with the car");
        game.tick(roof);
        for(int i=0;i<140;++i)game.tick({});
        check(!game.onVehicleRoof()&&!game.driving()&&player.p.y<.22f&&
              !carBlocksCapsule(trafficBody(transform,car),player.p,.29f,1.77f),"roof dismount did not land clear of the car");
        game.resetScenario(Scenario::City);
        player.p=player.prev=roofSide;
        game.tick(roof);
        for(int i=0;i<230&&game.climbing();++i)game.tick({});
        check(game.onVehicleRoof(),"second roof climb failed");
        car.roll=car.oldRoll=PI*.5f;
        game.tick({});
        check(!game.onVehicleRoof()&&!game.driving(),"rollover failed to release the roof rider");
        std::cout<<"rollover tests passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
