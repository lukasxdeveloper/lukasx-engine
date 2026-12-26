// 1.6.0 water: the speedboat, cargo draft, floating bodies, wading and currents.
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
        Game game;
        auto& t=game.ecs.get<Transform>(game.car);auto& v=game.ecs.get<Vehicle>(game.car);
        // --- At rest the hull floats high, dry, with the motor running.
        game.resetScenario(Scenario::Boat);
        check(isBoat(v)&&game.driving(),"the boat scene did not put the player at the helm");
        v.speed=0;
        float low=1e9f,high=-1e9f,restImmersion=0;
        for(int i=0;i<120*6;++i){
            game.tick({});
            if(i>360){low=std::min(low,t.p.y);high=std::max(high,t.p.y);restImmersion+=v.immersion/360.f;}
        }
        const float level=waterAt(t.p,game.sceneAge)->surface;
        check(level-t.p.y>.10f&&level-t.p.y<.75f,"the boat does not float at a sensible draft");
        check(high-low>.05f,"the boat did not ride the swell");
        check(!v.waterStall&&v.flood==0.f&&v.immersion>.08f&&v.immersion<.6f,"an intact hull flooded or stalled");

        // --- Under power: it accelerates, planes, turns and slides wide like a boat.
        Input ahead{};ahead.throttle=1;
        const vec3 start=t.p;
        float planingImmersion=0;
        for(int i=0;i<120*7;++i){game.tick(ahead);if(i>=480)planingImmersion+=v.immersion/360.f;}
        const float cruise=v.speed;
        check(cruise>14.f&&cruise<=vehicleSpec(BoatModel).topSpeed+.01f&&glm::distance(start,t.p)>55.f,"the boat did not get up to speed");
        check(planingImmersion<restImmersion*.9f,"the hull did not rise onto the plane");
        Input turn=ahead;turn.steer=1;
        const float heading=t.yaw;
        float drift=0;
        for(int i=0;i<120*2;++i){game.tick(turn);drift=std::max(drift,std::abs(v.slide));}
        check(std::abs(std::remainder(t.yaw-heading,2*PI))>.7f&&drift>1.5f,"the boat did not turn with a sideways slide");
        for(int i=0;i<120*6;++i)game.tick({});
        check(std::abs(v.speed)<3.f,"the hull kept its speed with the throttle closed");

        // --- Out of the water there is nothing for the propeller to push.
        game.resetScenario(Scenario::Boat);
        t.p=t.prev={-148.6f,0,-30.f};v.speed=0;
        for(int i=0;i<120*3;++i)game.tick(ahead);
        check(std::abs(v.speed)<.5f&&glm::distance(t.p,vec3(-148.6f,0,-30.f))<1.5f,"a beached boat drove across dry land");

        // --- Boarding from the water: swim to the moored boat and climb in.
        game.resetScenario(Scenario::City);
        const auto moored=std::find_if(game.parked.begin(),game.parked.end(),[](const ParkedCar& e){return isBoat(e.vehicle);});
        check(moored!=game.parked.end(),"no boat is moored in the city");
        for(int i=0;i<240;++i)game.tick({});
        check(moored->vehicle.immersion>.08f&&moored->pose.p.y>game.world.ground(moored->pose.p)+.5f,"the moored boat sank or left the water");
        auto& feet=game.ecs.get<Transform>(game.player);
        feet.p=feet.prev=moored->pose.p+vec3(2.6f,0,0);
        for(int i=0;i<60;++i)game.tick({});
        check(game.ecs.get<Ped>(game.player).swimming&&game.canEnter(),"a swimmer beside the boat could not board it");
        game.tick(Input{0,0,0,0,0,false,true});
        check(game.driving()&&isBoat(v),"boarding did not hand over the helm");
        for(int i=0;i<60;++i)game.tick({});
        game.tick(Input{0,0,0,0,0,false,true});
        for(int i=0;i<60;++i)game.tick({});
        check(!game.driving()&&game.ecs.get<Ped>(game.player).swimming,"leaving the boat did not put the player back in the water");

        // --- Cargo makes a floating vehicle sit lower.
        auto draft=[&](float payload){
            game.resetScenario(Scenario::Lake);
            t.p=t.prev={LakeCenter,-1.28f,LakeCenter};
            v.model=2;v.speed=0;v.payload=payload;
            float height=0;
            for(int i=0;i<600;++i){game.tick({});if(i>=480)height+=t.p.y/120.f;}
            return height;
        };
        const float emptyTruck=draft(0),loadedTruck=draft(1800.f);
        check(loadedTruck<emptyTruck-.12f,"cargo did not change the flotation of a truck");

        // --- A limp body floats; without water forces the same body goes to the bottom.
        const vec3 lake{LakeCenter,0,LakeCenter};
        const float surface=waterAt(lake,0)->surface;
        Ragdoll floating,sinking;
        floating.activate(lake+vec3(0,surface+.3f,0),0,{},{0,-1,0},lake+vec3(0,surface+1.4f,0),.4f);
        sinking=floating;
        float clock=0;
        for(int i=0;i<120*8;++i){
            clock+=STEP;
            floating.step(STEP,game.world,nullptr,clock);
            sinking.step(STEP,game.world,nullptr);
        }
        const float waterline=waterAt(floating.pelvis(),clock)->surface;
        check(std::isfinite(floating.pelvis().y)&&floating.maxJointGap()<.31f,"buoyancy destabilised the ragdoll");
        check(std::abs(floating.pelvis().y-waterline)<.45f,"a body did not float at the surface");
        check(sinking.pelvis().y<waterline-2.5f,"the reference body did not sink");

        // --- Thrown from a car into the lake, the player surfaces and swims.
        game.resetScenario(Scenario::Lake);
        game.tick(Input{0,0,0,0,0,false,true});
        feet.p=feet.prev=lake;
        game.playerFall.emplace();
        game.playerFall->rig.activate(lake+vec3(0,surface+.6f,0),0,{},{2,-2,0},lake+vec3(0,surface+1.5f,0),.5f);
        bool floated=false;
        for(int i=0;i<120*6&&game.down();++i){game.tick({});floated|=game.telemetry.floatingBodies>0;}
        check(floated&&!game.down()&&game.ecs.get<Ped>(game.player).swimming,"an unconscious player in deep water never came round to swim");

        // --- Wading slows a walker long before the water is deep enough to swim in.
        auto walked=[&](vec3 from,bool inShallows){
            game.resetScenario(Scenario::City);
            feet.p=feet.prev=from;feet.p.y=feet.prev.y=game.world.ground(from);
            Input walk{};walk.move=1;walk.look=PI*.5f;
            for(int i=0;i<120;++i){
                game.tick(walk);
                if(inShallows){
                    const auto surface=waterAt(feet.p,game.sceneAge);
                    const float depth=surface?surface->surface-game.world.ground(feet.p):0.f;
                    check(depth>.18f&&depth<.90f&&!game.ecs.get<Ped>(game.player).swimming,
                          "wading fixture left the shallow-water band");
                }
            }
            return glm::distance(vec2(feet.p.x,feet.p.z),vec2(from.x,from.z));
        };
        const float dryPace=walked({0,0,173.f},false),wetPace=walked({0,0,CoastStart+11.f},true);
        check(wetPace<dryPace*.85f&&wetPace>dryPace*.3f,"shallow water did not slow walking");

        std::cout<<"boat tests passed: draft "<<level-low<<" m, swell "<<high-low<<" m, cruise "<<cruise*3.6f
                 <<" km/h, turn slide "<<drift<<" m/s; truck rides "<<emptyTruck-loadedTruck<<" m lower with cargo; wading "
                 <<wetPace/dryPace<<" of dry pace\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
