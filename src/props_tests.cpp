// 1.6.0 rigid props: mass-dependent impacts, momentum handed back to the car, buoyancy and sleep.
#include "sim.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ax;

namespace {
void check(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
struct Hit{float carSpeedLost,propTravel,propPeakSpeed;bool broken;};
// Drives one car into one prop on the empty test boulevard and reports what happened to both.
Hit ram(Game& game,int model,PropKind kind,float speed){
    game.resetScenario(Scenario::Runover);
    game.crowd.clear();
    for(auto& prop:game.props)prop.active=false;
    auto& t=game.ecs.get<Transform>(game.car);auto& v=game.ecs.get<Vehicle>(game.car);
    t.p=t.prev={-148.6f,0,-30.f};
    v.model=model;v.speed=speed;v.gear=3;
    const size_t slot=game.spawnProp(kind,{-148.6f,0,-40.f},0);
    check(slot<game.props.size(),"no free prop slot");
    const vec3 start=game.props[slot].p;
    Hit result{};
    float slowest=speed;
    for(int i=0;i<120*3;++i){
        game.tick({});
        const auto& prop=game.props[slot];
        if(i<90)slowest=std::min(slowest,v.speed);
        if(!prop.active){result.broken=true;break;}
        check(std::isfinite(prop.p.x)&&std::isfinite(prop.p.y)&&std::isfinite(prop.q.w),"prop state became non-finite");
        check(prop.p.y>game.world.ground(prop.p)-.25f,"prop sank through the ground");
        result.propPeakSpeed=std::max(result.propPeakSpeed,glm::length(prop.v));
        result.propTravel=glm::distance(prop.p,start);
    }
    result.carSpeedLost=speed-slowest;
    return result;
}
}

int main(){
    try{
        Game game;
        // --- The same car into four masses: 3 kg, 62 kg, 430 kg and 2.4 t.
        const Hit cone=ram(game,0,PropKind::Cone,20.f);
        const Hit barrel=ram(game,0,PropKind::Barrel,20.f);
        const Hit dumpster=ram(game,0,PropKind::Dumpster,20.f);
        const Hit barrier=ram(game,0,PropKind::Barrier,20.f);
        check(cone.propPeakSpeed>12.f&&cone.carSpeedLost<1.0f,"a traffic cone slowed the car instead of flying away");
        check(barrel.carSpeedLost>cone.carSpeedLost&&dumpster.carSpeedLost>barrel.carSpeedLost+1.5f&&
              barrier.carSpeedLost>dumpster.carSpeedLost+3.f,"heavier objects did not cost the car more speed");
        check(barrier.propPeakSpeed<barrel.propPeakSpeed*.75f,"a concrete barrier was thrown like a barrel");
        check(barrier.propTravel>.3f,"the car could not shift the barrier at all");
        // --- The same object against a light and a heavy vehicle.
        const Hit compact=ram(game,3,PropKind::Dumpster,20.f),truck=ram(game,2,PropKind::Dumpster,20.f);
        check(compact.carSpeedLost>truck.carSpeedLost*1.5f,"vehicle mass did not matter in the collision");
        // --- Fragile things break when hit hard enough.
        check(ram(game,0,PropKind::Crate,32.f).broken&&game.telemetry.propsBroken==1,"a crate survived a 115 km/h impact");
        check(!ram(game,0,PropKind::Crate,4.f).broken,"a crate shattered from a gentle push");

        // --- The laboratory row: every object is launched, in order, and the car arrives damaged.
        game.resetScenario(Scenario::Weight);
        game.ecs.get<Vehicle>(game.car).speed=0;
        for(int i=0;i<120;++i)game.tick({});
        for(const auto& prop:game.props)
            if(prop.active&&prop.p.z<-35.f)check(prop.asleep,"untouched props did not stay asleep");
        const auto& v=game.ecs.get<Vehicle>(game.car);
        game.resetScenario(Scenario::Weight);
        const auto barrierInCourse=std::find_if(game.props.begin(),game.props.end(),[](const Prop& prop){
            return prop.active&&prop.kind==PropKind::Barrier;
        });
        check(barrierInCourse!=game.props.end(),"missing heavy barrier on the course");
        const vec3 initialBarrierPosition=barrierInCourse->p;
        Input gas{};gas.throttle=1;
        for(int i=0;i<120*11;++i)game.tick(gas);
        check(game.telemetry.propHits>=8&&barrierInCourse->active&&
              glm::distance(barrierInCourse->p,initialBarrierPosition)>.40f,
              "the course did not move the heavy barrier");
        check(v.damage>.15f&&game.telemetry.impacts>0,"ramming heavy objects did not damage the car");

        // --- A flying crate must stop at a building, not pass through it.
        game.resetScenario(Scenario::City);
        const auto& block=game.world.tiles[(2+OldGridOffset)*GRID+2+OldGridOffset];
        const Bounds wall=block.footprint[0];
        const vec3 face{wall.lo.x-3.f,1.2f,(wall.lo.z+wall.hi.z)*.5f};
        const size_t thrown=game.spawnProp(PropKind::Crate,face,0,-1,false);
        game.props[thrown].v={22.f,1.f,0};
        for(int i=0;i<240;++i){
            game.tick({});
            if(game.props[thrown].active)check(game.props[thrown].p.x<wall.lo.x+.2f,"a thrown crate tunnelled into a building");
        }

        // --- Water: wood floats, concrete and a steel skip go to the bottom.
        game.resetScenario(Scenario::Lake);
        const vec3 lake{LakeCenter,0,LakeCenter};
        const size_t crate=game.spawnProp(PropKind::Crate,lake+vec3(0,1,0),0,-1,false);
        const size_t tyre=game.spawnProp(PropKind::Tyre,lake+vec3(3,1,0),0,-1,false);
        const size_t skip=game.spawnProp(PropKind::Dumpster,lake+vec3(-4,1,0),0,-1,false);
        const size_t block2=game.spawnProp(PropKind::Barrier,lake+vec3(0,1,5),0,-1,false);
        bool splash=false;
        for(int i=0;i<120*14;++i){
            game.tick({});
            for(const auto& drop:game.spray)splash|=drop.age<drop.life;
        }
        const float level=waterAt(lake,game.sceneAge)->surface,bed=game.world.ground(lake);
        check(std::abs(game.props[crate].p.y-level)<.5f&&std::abs(game.props[tyre].p.y-level)<.4f,"buoyant props did not float at the surface");
        check(game.props[crate].immersion>.03f&&game.props[crate].immersion<.6f,"a wooden crate floats too deep or not in the water at all");
        check(game.props[skip].p.y<bed+1.2f&&game.props[block2].p.y<bed+1.f,"heavy props did not sink to the lake bed");
        check(splash,"props entering the water made no splash");

        // --- On foot: a cone can be kicked along, a skip is a wall.
        game.resetScenario(Scenario::City);
        for(auto& prop:game.props)prop.active=false;
        auto& feet=game.ecs.get<Transform>(game.player);
        feet.p=feet.prev={0,0,173.f};
        const size_t kicked=game.spawnProp(PropKind::Cone,{0,0,171.6f},0);
        Input walk{};walk.move=1;
        for(int i=0;i<180;++i)game.tick(walk);
        check(game.props[kicked].p.z<170.9f&&feet.p.z<171.6f,"walking into a cone did not push it");
        for(auto& prop:game.props)prop.active=false;
        feet.p=feet.prev={0,0,173.f};
        game.spawnProp(PropKind::Dumpster,{0,0,171.2f},0);
        for(int i=0;i<240;++i)game.tick(walk);
        check(feet.p.z>171.7f,"the player walked through a 430 kg skip");

        // --- Street furniture appears around the player in the open city and is recycled behind.
        game.resetScenario(Scenario::City);
        for(int i=0;i<90;++i)game.tick({});
        const int near=game.telemetry.activeProps;
        check(near>=12,"the city did not place street furniture around the player");
        for(const auto& prop:game.props)if(prop.active&&prop.tile>=0){
            check(!game.world.blocked(prop.p,{propSpec(prop.kind).half.x,propSpec(prop.kind).half.z},0,.5f),"street furniture spawned inside a collider");
        }

        std::cout<<"props tests passed: car speed lost (m/s) cone "<<cone.carSpeedLost<<", barrel "<<barrel.carSpeedLost
                 <<", skip "<<dumpster.carSpeedLost<<", barrier "<<barrier.carSpeedLost<<"; skip vs compact "<<compact.carSpeedLost
                 <<", vs truck "<<truck.carSpeedLost<<"; launch speeds cone "<<cone.propPeakSpeed<<", barrier "<<barrier.propPeakSpeed
                 <<"; street props "<<near<<"\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
