// 1.6.1 v3: armed police, surrender, shooting, hitting officers, NPC health bars.
#include "sim.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ax;

namespace {
void check(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
void run(Game& game,float seconds,const Input& in={}){for(int i=0;i<int(seconds*120.f);++i)game.tick(in);}
int officerSlot(const Game& game){
    for(size_t i=0;i<Crowd::Capacity;++i)
        if(game.officers[i].state!=Game::OfficerState::None)return int(i);
    return -1;
}
int stagedOfficer(const Game& game,vec3 near){
    int best=-1;float d=1e9f;
    for(size_t i=0;i<Crowd::Capacity;++i){
        const auto& w=game.crowd.walkers()[i];
        if(!w.active||!w.officer)continue;
        const float x=glm::distance(w.p,near);
        if(x<d){d=x;best=int(i);}
    }
    return best;
}
}

int main(){
    try{
        Game game;
        // ------------------------------------------------ standing still at gunpoint = surrender
        game.resetScenario(Scenario::Surrender);
        check(officerSlot(game)>=0,"the surrender scene has no officer after you");
        run(game,.8f);
        const int cop=officerSlot(game);
        check(cop>=0&&game.officers[size_t(cop)].aim>.9f,"the officer did not draw his pistol");
        check(game.aimedAt(),"aimedAt() does not report the gun pointed at the player");
        check(!game.surrendered,"surrendered before standing still long enough");
        run(game,1.f);
        check(game.surrendered&&game.telemetry.surrenders==1,"standing still at gunpoint did not make the player surrender");
        run(game,.5f);
        check(game.ecs.get<Ped>(game.player).surrender>.9f,"the player is not on his knees with the hands up");
        check(game.telemetry.shotsFired==0,"the police shot a player who had surrendered");
        run(game,6.f);
        check(game.telemetry.arrests==1||game.arrested(),"the officer did not come over and cuff the surrendered player");
        check(game.telemetry.shotsFired==0,"shots fired during a surrender");

        // ------------------------------------------------ moving at gunpoint: no surrender
        game.resetScenario(Scenario::Surrender);
        Input wiggle{};
        for(int i=0;i<int(3.f*120.f);++i){wiggle.side=(i/30)%2?.5f:-.5f;game.tick(wiggle);}
        check(!game.surrendered,"surrendered while moving");

        // ------------------------------------------------ shootout: warnings first, then fire
        game.resetScenario(Scenario::Shootout);
        const std::uint32_t serialBefore=game.shotSerial;
        Input flee{};flee.move=-1;flee.sprint=true;
        float firstShout=-1,firstShot=-1;
        for(int i=0;i<int(7.f*120.f);++i){
            game.tick(flee);
            if(firstShout<0&&(game.shout==Game::Shout::Freeze||game.shout==Game::Shout::HandsUp))firstShout=game.sceneAge;
            if(firstShot<0&&game.telemetry.shotsFired>0)firstShot=game.sceneAge;
        }
        check(firstShout>=0&&firstShot>=0,"the officer neither warned nor fired at a fleeing suspect");
        check(firstShot>firstShout+1.5f,"the officer fired without warning first");
        check(game.telemetry.shotsFired>=3,"the officer stopped firing at a suspect who keeps running");
        bool tracer=false;
        for(const auto& s:game.shots)tracer|=glm::length(s.to-s.from)>1.f;
        check(tracer&&game.shotSerial-serialBefore==std::uint32_t(game.telemetry.shotsFired),"shots leave no tracer / sound serial");

        // ------------------------------------------------ hit chance and damage
        auto rate=[&](float distance,float speed,int& damageOk){
            game.resetScenario(Scenario::CopFight);
            const int slot=stagedOfficer(game,{2,0,-12});
            check(slot>=0,"no officer to test shooting with");
            auto& pt=game.ecs.get<Transform>(game.player);
            pt.p=pt.prev=vec3(2.f,game.world.ground({2,0,-12.25f+distance}),-12.25f+distance);
            int hits=0;
            for(int k=0;k<60;++k){
                auto& p=game.ecs.get<Ped>(game.player);p.health=Ped::MaxHealth;p.velocity={};
                const int before=game.telemetry.shotsHit;
                check(game.fireAt(size_t(slot),pt.p+vec3(0,1.15f,0),speed),"no clear shot down an empty boulevard");
                if(game.telemetry.shotsHit>before){
                    ++hits;
                    if(std::abs(game.ecs.get<Ped>(game.player).health-(Ped::MaxHealth-15.f))<.01f)++damageOk;
                }
            }
            return hits;
        };
        int damageOk=0;
        const int closeHits=rate(5.f,0.f,damageOk);
        int ignored=0;
        const int farHits=rate(25.f,6.3f,ignored);
        check(closeHits>=45,"close shots at a standing target miss too often");
        check(farHits<closeHits-15,"distance and speed do not lower the hit chance");
        check(damageOk==closeHits,"a pistol hit does not take 15 health");

        // ------------------------------------------------ never through a civilian, never through a wall
        game.resetScenario(Scenario::CopFight);
        {
            const int slot=stagedOfficer(game,{2,0,-12});
            auto& pt=game.ecs.get<Transform>(game.player);
            pt.p=pt.prev=vec3(2.f,.0f,-2.f);
            const size_t civilian=game.crowd.stageWalker({2.f,0,-7.f},0.f);
            const int before=game.telemetry.shotsFired;
            check(!game.fireAt(size_t(slot),pt.p+vec3(0,1.15f,0),0.f)&&game.telemetry.shotsFired==before,
                  "the officer fired with a civilian in the line of fire");
            game.crowd.release(civilian);
            // Behind a tower block: no shot.
            const Bounds tower=game.world.tiles[(2+OldGridOffset)*GRID+2+OldGridOffset].footprint[0];
            const vec3 c=(tower.lo+tower.hi)*.5f;
            pt.p=pt.prev=vec3(c.x,0,tower.hi.z+3.f);
            const size_t hidden=game.crowd.stageWalker(vec3(c.x,0,tower.lo.z-3.f),0.f);
            game.setOfficer(hidden,true);
            check(!game.fireAt(hidden,pt.p+vec3(0,1.15f,0),0.f),"the officer fired through a building");
        }

        // ------------------------------------------------ punching an officer
        game.resetScenario(Scenario::CopFight);
        {
            const int slot=stagedOfficer(game,{2,0,-12});
            check(slot>=0&&game.punchTarget()==slot,"the officer in front is not the punch target");
            Input punch{};punch.punch=true;
            game.tick(punch);
            const auto& w=game.crowd.walkers()[size_t(slot)];
            check(std::abs(w.health-(Walker::MaxHealth-17.f))<.01f,"a punch did not take 17 health from the officer");
            check(game.telemetry.copsHit==1&&game.telemetry.playerPunches==1,"the punch on the officer was not counted");
            check(game.wanted.stars>=1&&game.copRage>0.f,"hitting an officer did not make the police hostile");
            check(game.officers[size_t(slot)].state!=Game::OfficerState::None,"the officer who was hit is not after the player");
            check(game.healthBars[size_t(slot)]>4.f,"no health bar over the officer after the punch");
            // Keep the remaining blows on the same target to test resilience independently of AI movement.
            for(int k=0;k<4;++k)game.punchWalker(size_t(slot));
            check(!w.down&&game.telemetry.copsKnockedOut==0&&std::abs(w.health-(Walker::MaxHealth-5.f*17.f))<.01f,
                  "the officer did not withstand five punches with the increased health");
            game.punchWalker(size_t(slot));
            check(game.telemetry.copsKnockedOut==1&&game.falls[size_t(slot)].has_value(),"six punches did not knock the officer out");
            check(game.hurtWalker(size_t(slot),200.f)&&w.dead,"an officer at zero health does not die");
            check(game.healthBars[size_t(slot)]<=1.31f,"a dead officer keeps a full-time health bar");
        }
        // A shove ragdolls an officer and is hitting the police too.
        game.resetScenario(Scenario::CopFight);
        {
            const int slot=stagedOfficer(game,{2,0,-12});
            Input push{};push.push=true;
            game.tick(push);
            check(game.falls[size_t(slot)].has_value(),"a shove did not ragdoll the officer");
            check(game.copRage>0.f&&game.wanted.stars>=1,"shoving an officer did not make the police hostile");
        }

        // ------------------------------------------------ health bar timer on a civilian
        game.resetScenario(Scenario::Police);
        {
            int civilian=-1;
            for(size_t i=0;i<Crowd::Capacity;++i){const auto& w=game.crowd.walkers()[i];if(w.active&&!w.officer&&glm::distance(w.p,vec3(2,0,-12.45f))<.5f)civilian=int(i);}
            check(civilian>=0,"no civilian in the police scene");
            check(game.healthBars[size_t(civilian)]==0.f,"a health bar shows before anybody was hit");
            Input push{};push.push=true;
            game.tick(push);
            const float start=game.healthBars[size_t(civilian)];
            check(start>4.3f&&start<=4.5f,"a shove did not show the health bar for about 4.5 s");
            run(game,2.f);
            check(std::abs(game.healthBars[size_t(civilian)]-(start-2.f))<.05f,"the health bar timer does not count down");
            run(game,3.f);
            check(game.healthBars[size_t(civilian)]==0.f,"the health bar did not go away");
        }
        std::cout<<"armed tests passed: shots "<<game.telemetry.shotsFired<<"\n";
    }catch(const std::exception& error){
        std::cerr<<error.what()<<"\n";
        return 1;
    }
    return 0;
}
