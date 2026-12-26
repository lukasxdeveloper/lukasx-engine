// 1.6.0 NPC intelligence: witnesses, wanted level, patrol cars, carjacking and frightened people.
#include "sim.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ax;

namespace {
void check(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
int activeCops(const Game& game){
    return int(std::count_if(game.cops.begin(),game.cops.end(),[](const Cop& c){return c.active;}));
}
bool insideBuilding(const Game& game,vec3 p){
    bool inside=false;
    game.world.nearby({p.x,p.z},{p.x,p.z},[&](const Bounds& b){
        inside|=b.hi.y>3.f&&p.x>b.lo.x&&p.x<b.hi.x&&p.z>b.lo.z&&p.z<b.hi.z;
    });
    return inside;
}
}

int main(){
    try{
        Game game;
        // --- A crime nobody sees stays unknown.
        game.resetScenario(Scenario::Runover);
        game.crowd.clear();
        game.commitCrime(Crime::HitPedestrian,{4.6f,0,-47.f});
        for(int i=0;i<120*8;++i)game.tick({});
        check(game.wanted.stars==0&&game.telemetry.witnessReports==0,"a crime with no witnesses raised a wanted level");

        // --- The same crime in front of people: one of them phones it in, once.
        game.resetScenario(Scenario::Runover);
        game.crowd.clear();
        const vec3 scene{4.6f,0,-47.f};
        for(int i=0;i<6;++i)game.crowd.spawnAt({9.6f+float(i)*1.1f,.14f,-40.f-float(i)},0);
        game.commitCrime(Crime::HitPedestrian,scene);
        bool phoning=false;
        for(int i=0;i<120*7&&game.wanted.stars==0;++i){
            game.tick({});
            for(const auto& w:game.crowd.walkers())phoning|=w.active&&w.reaction==PedReaction::Report&&w.phone>.5f;
        }
        check(phoning,"no witness took out a phone");
        check(game.wanted.stars==1&&game.telemetry.witnessReports==1,"a witnessed crime did not produce exactly one report");
        for(int i=0;i<120*3;++i)game.tick({});
        check(game.telemetry.witnessReports==1,"several witnesses reported the same incident");

        // --- A wall between the witness and the crime: nothing to report.
        game.resetScenario(Scenario::City);
        game.crowd.clear();
        const Bounds tower=game.world.tiles[(2+OldGridOffset)*GRID+2+OldGridOffset].footprint[0];
        const vec3 hidden{tower.lo.x-2.f,.14f,(tower.lo.z+tower.hi.z)*.5f};
        check(game.crowd.witness(game.world,{tower.hi.x+2.f,.14f,hidden.z},1.f)==0,"an empty street produced a witness");
        game.crowd.spawnAt(hidden,0);
        check(game.crowd.witness(game.world,{tower.hi.x+2.f,.14f,hidden.z},1.f)==0,"a pedestrian saw a crime through a building");
        check(game.crowd.witness(game.world,hidden+vec3(-3,0,0),1.f)==1,"a pedestrian with a clear view was not counted");

        // --- Patrol cars: called, they come by road and find a suspect who stays put.
        game.resetScenario(Scenario::City);
        game.tick({});
        game.setWanted(2);
        const vec3 suspect=game.focus().p;
        float closest=1e9f,driven=0;
        bool throughBuilding=false,sawSuspect=false;
        vec3 last{};bool tracking=false;
        for(int i=0;i<120*40&&game.wanted.stars>0;++i){
            game.tick({});
            const auto& cop=game.cops[0];
            if(!cop.active){tracking=false;continue;}
            if(tracking)driven+=glm::distance(cop.pose.p,last);
            last=cop.pose.p;tracking=true;
            closest=std::min(closest,glm::distance(cop.pose.p,suspect));
            throughBuilding|=insideBuilding(game,cop.pose.p);
            sawSuspect|=cop.sees;
        }
        check(driven>70.f&&closest<12.f&&sawSuspect,"the patrol car never reached the suspect");
        check(!throughBuilding,"the patrol car drove through a building");
        check(game.telemetry.busts==1&&game.wanted.busted&&game.wanted.stars==0,"a cornered suspect on foot was not arrested");

        // --- Escape: out of sight for long enough and the search is called off.
        game.resetScenario(Scenario::City);
        game.tick({});
        game.setWanted(1);
        for(int i=0;i<120*4;++i)game.tick({});
        check(activeCops(game)==1,"one star did not send exactly one patrol car");
        auto& feet=game.ecs.get<Transform>(game.player);
        feet.p=feet.prev={-700.f,.14f,-700.f};
        bool searching=false;
        for(int i=0;i<120*30&&game.wanted.stars>0;++i){game.tick({});searching|=game.wanted.unseen>3.f;}
        check(searching&&game.wanted.stars==0&&game.telemetry.escapes==1&&!game.wanted.busted,"losing the police did not clear the wanted level");

        // --- Stars scale the response, and a patrol car uses its mass.
        game.resetScenario(Scenario::City);
        game.tick({});
        game.setWanted(4);
        for(int i=0;i<120*16;++i)game.tick({});
        check(activeCops(game)>=3,"four stars did not bring several patrol cars");
        game.resetScenario(Scenario::Pursuit);
        check(game.wanted.stars==2&&activeCops(game)==1,"the pursuit scene did not start with a patrol car");
        auto& car=game.ecs.get<Vehicle>(game.car);
        Input coast{};
        float shove=0;
        for(int i=0;i<120*12&&game.telemetry.copRams==0;++i){
            const float before=car.speed;
            game.tick(coast);
            shove=std::max(shove,car.speed-before);
        }
        check(game.telemetry.copRams>=1&&shove>.5f,"the patrol car did not ram a slow suspect from behind");

        // --- Carjacking: the driver is put on the street, runs, and reports it.
        game.resetScenario(Scenario::City);
        game.tick({});
        game.crowd.clear();
        for(auto& driver:game.drivers)driver.active=false;
        auto& victim=game.drivers[0];
        victim={};victim.active=true;victim.direction=1;victim.next=1;victim.junction={72.f,0,144.f};
        victim.pose={{20.f,0,147.2f},{20.f,0,147.2f},PI*.5f,PI*.5f};
        victim.vehicle.model=4;victim.vehicle.color=vehicleSpec(4).color;
        victim.hazard=30.f;                       // held at a standstill, as in a traffic queue
        feet.p=feet.prev={20.f,0,144.6f};
        const vec3 own=game.ecs.get<Transform>(game.car).p;
        for(int i=0;i<10;++i)game.tick({});
        check(game.canCarjack(),"a stopped civilian car could not be taken");
        game.tick(Input{0,0,0,0,0,false,true});
        check(game.driving()&&game.telemetry.carjacks==1&&car.model==4,"taking the car did not put the player at its wheel");
        check(victim.abandoned&&glm::distance(victim.pose.p,own)<.1f,"the player's previous car was lost in the swap");
        const auto& people=game.crowd.walkers();
        const bool onStreet=std::any_of(people.begin(),people.end(),[&](const Walker& w){
            return w.active&&glm::distance(w.p,game.focus().p)<4.f;});
        check(onStreet,"the driver was not put on the street");
        for(int i=0;i<120*12&&game.wanted.stars==0;++i)game.tick({});
        check(game.wanted.stars>=1&&game.telemetry.witnessReports==1,"the carjacked driver never reported it");

        // --- A driver who has been hit hard gets out and leaves the car.
        game.resetScenario(Scenario::Push);
        Input gas{};gas.throttle=.3f;
        for(int i=0;i<310&&game.telemetry.vehiclePushes==0;++i)game.tick(gas);
        for(int i=0;i<120*6&&game.telemetry.abandoned==0;++i)game.tick({});
        check(game.telemetry.abandoned==1&&game.drivers[0].abandoned,"a rammed driver neither fled nor left the car");

        // --- Too late to step aside: a pedestrian in the path of a very fast car jumps.
        game.resetScenario(Scenario::Runover);
        game.crowd.clear();
        auto& t=game.ecs.get<Transform>(game.car);
        t.p=t.prev={-148.6f,0,-30.f};car.speed=44.f;car.gear=5;
        const size_t jumper=game.crowd.spawnAt({-148.0f,0,-58.f},0);
        Input hold{};hold.throttle=1;
        for(int i=0;i<120&&game.telemetry.dives==0;++i)game.tick(hold);
        check(game.telemetry.dives==1&&game.falls[jumper].has_value()&&game.falls[jumper]->dive,"nobody dived out of the way of a speeding car");
        // Move the car away to isolate voluntary-dive recovery from a second impact.
        t.p=t.prev={-148.6f,0,-29.f};car.speed=car.slide=0;
        for(int i=0;i<120*8&&game.falls[jumper];++i)game.tick({});
        check(!game.falls[jumper]&&game.crowd.walkers()[jumper].active&&!game.crowd.walkers()[jumper].down,"the pedestrian never got up after the dive");
        check(game.telemetry.runovers==0,"an escape without contact was counted as a collision");

        // With the car kept on course, a leg left inside its path is physically struck.
        game.resetScenario(Scenario::Runover);
        game.crowd.clear();
        t.p=t.prev={-148.6f,0,-30.f};car.speed=44.f;car.gear=5;
        const size_t clipped=game.crowd.spawnAt({-148.0f,0,-58.f},0);
        for(int i=0;i<120;++i)game.tick(hold);
        check(game.telemetry.dives==1&&game.telemetry.runovers==1&&game.falls[clipped]&&
              !game.falls[clipped]->dive&&game.falls[clipped]->rig.elapsed>.35f,
              "chassis strike on a diving pedestrian was lost or restarted the ragdoll");

        // --- Traffic gives way to a siren.
        game.resetScenario(Scenario::City);
        game.tick({});
        for(auto& driver:game.drivers)driver.active=false;
        auto& ahead=game.drivers[0];
        ahead={};ahead.active=true;ahead.direction=1;ahead.next=1;ahead.junction={72.f,0,144.f};
        ahead.pose={{-20.f,0,147.2f},{-20.f,0,147.2f},PI*.5f,PI*.5f};
        ahead.vehicle.speed=9.f;
        game.setWanted(1);
        auto& unit=game.cops[0];
        unit={};unit.active=true;unit.vehicle.model=1;unit.vehicle.police=true;unit.vehicle.speed=14.f;
        unit.pose={{-52.f,0,147.2f},{-52.f,0,147.2f},PI*.5f,PI*.5f};
        unit.goal={72.f,0,144.f};
        bool pulled=false;
        for(int i=0;i<120*3;++i){game.tick({});pulled|=ahead.state==DriverState::PullOver;}
        check(pulled,"a driver ignored a patrol car closing with its siren on");

        std::cout<<"wanted tests passed: patrol drove "<<driven<<" m, closest "<<closest<<" m\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
