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
        const vec3 sea{0,0,610},lake{LakeCenter,0,LakeCenter};
        const auto ocean=waterAt(sea,1.5f),fresh=waterAt(lake,1.5f);
        check(ocean&&fresh&&ocean->density>fresh->density&&ocean->kind==WaterKind::Sea&&fresh->kind==WaterKind::Lake,
              "sea and lake did not provide different water profiles");
        check(std::abs(ocean->surface-waterAt(sea,2.6f)->surface)>.035f&&std::abs(glm::length(ocean->normal)-1.f)<.001f,
              "surface wave did not animate with a normalized slope");
        check(!waterAt({0,0,0},1.f)&&!waterAt({148,0,148},1.f),"dry land incorrectly reported water");
        check(waterAt({-288.f,0,288.f},1.f).has_value(),"second lake did not report water");
        Game game;
        auto& t=game.ecs.get<Transform>(game.car);auto& v=game.ecs.get<Vehicle>(game.car);
        Input gas{};gas.throttle=.65f;
        for(auto scenario:{Scenario::Coast,Scenario::Lake}){
            game.resetScenario(scenario);
            float deepest=0,slowest=std::abs(v.speed);bool spray=false;
            for(int i=0;i<360;++i){
                game.tick(gas);
                deepest=std::max(deepest,v.immersion);slowest=std::min(slowest,std::abs(v.speed));
                for(const auto& d:game.spray)spray|=d.age<d.life;
            }
            check(game.telemetry.waterEntries>0&&deepest>.28f&&spray&&slowest<3.5f&&v.waterStall,
                  "driving into water did not produce drag, spray and a stalled motor");
        }

        auto draft=[&](int model,bool leaking){
            game.resetScenario(Scenario::Lake);
            t.p=t.prev={LakeCenter,-1.28f,LakeCenter};
            v.model=model;v.speed=0;v.damage=leaking?1.f:0.f;v.windshieldBroken=leaking;
            float height=0;
            for(int i=0;i<720;++i){
                game.tick({});
                check(std::isfinite(t.p.y)&&t.p.y>=game.world.ground(t.p)-.01f,"hull fell through the bed");
                if(i>=600)height+=t.p.y/120.f;
            }
            return height;
        };
        const float compact=draft(3,false),truck=draft(2,false),wreck=draft(3,true);
        check(truck<compact-.09f,"vehicle mass did not alter flotation draft");
        check(wreck<compact-1.05f&&v.flood>.66f,"damaged hull did not flood and sink");
        game.tick(Input{0,0,0,0,0,false,true});
        for(int i=0;i<120;++i)game.tick({});
        const auto& player=game.ecs.get<Transform>(game.player);
        const auto swimming=waterAt(player.p,game.sceneAge);
        check(!game.driving()&&game.ecs.get<Ped>(game.player).swimming&&swimming&&
              std::abs(player.p.y-swimming->surface+.95f)<.22f,"exiting the submerged car did not enter swimming");

        game.resetScenario(Scenario::Crash);
        float shake=0;
        for(int i=0;i<150;++i){game.tick(gas);shake=std::max(shake,v.wobble);}
        check(lostPart(v,Part::FrontBumper)&&v.hoodGone&&v.windshieldBroken&&
              v.dents[0]>.60f&&game.telemetry.partsLost>=2&&shake>.55f,
              "strong frontal crash did not deform and detach front parts");

        game.resetScenario(Scenario::Crash);
        t.p=t.prev={4.6f,0,-35.f};
        auto& impactZone=game.world.tiles[(GRID/2-1)*GRID+GRID/2].colliders;
        impactZone.push_back({{5.23f,0,-43.25f},{5.47f,1.18f,-43.0f}});
        for(int i=0;i<55&&!lostPart(v,Part::FrontRightWheel);++i)game.tick(gas);
        check(lostPart(v,Part::FrontRightWheel)&&!lostPart(v,Part::FrontLeftWheel)&&
              !lostPart(v,Part::RearRightWheel),"off-centre impact did not isolate the struck wheel");
        impactZone.pop_back();
        std::cout<<"water and damage tests passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
