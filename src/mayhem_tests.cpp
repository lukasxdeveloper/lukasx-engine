// 1.6.1 v2: lamp posts, wrecks and explosions, health and death, police officers and arrests.
#include "sim.hpp"
#include <lukasx/scene.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ax;

namespace {
void check(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
float flat(vec3 a,vec3 b){return glm::length(vec2(a.x-b.x,a.z-b.z));}
void run(Game& game,float seconds,const Input& in={}){for(int i=0;i<int(seconds*120.f);++i)game.tick(in);}
int nearestPost(const Game& game,vec3 p){
    int best=-1;float d=1e9f;
    for(size_t i=0;i<game.world.posts.size();++i){
        const float x=flat(game.world.posts[i].base,p);
        if(x<d){d=x;best=int(i);}
    }
    return best;
}
}

int main(){
    try{
        Game game;
        // ---------------------------------------------------------------- lamp posts
        game.resetScenario(Scenario::Post);
        check(!game.world.posts.empty(),"the city has no lamp posts");
        auto& car=game.ecs.get<Transform>(game.car);
        auto& v=game.ecs.get<Vehicle>(game.car);
        const int target=nearestPost(game,car.p+forward(car.yaw)*24.f);
        check(target>=0&&flat(game.world.posts[size_t(target)].base,car.p)<26.f,"the post scene has no post ahead");
        const vec3 base=game.world.posts[size_t(target)].base;
        // A slow bump: the post stands and the car stops as before.
        car.p=car.prev={base.x,0,base.z+3.6f};v.speed=4.f;
        run(game,2.f);
        check(!game.world.posts[size_t(target)].broken&&game.telemetry.postsBroken==0,"a 4 m/s bump broke a lamp post");
        check(car.p.z>base.z+1.f,"the car went through a standing post");
        // At 15 m/s it snaps: a LampPost prop falls, the car slows but carries on, damaged.
        game.resetScenario(Scenario::Post);
        float before=0,after=0;
        for(int i=0;i<120*4&&game.telemetry.postsBroken==0;++i){before=v.speed;game.tick({});after=v.speed;}
        check(game.telemetry.postsBroken==1&&game.world.posts[size_t(target)].broken,"a 15 m/s hit did not break the post");
        check(after>before*.45f&&after<before*.92f,"the car did not lose some (but not all) of its speed on the post");
        check(v.health<100.f,"hitting a post did no damage");
        const bool fallen=std::any_of(game.props.begin(),game.props.end(),[](const Prop& p){return p.active&&p.kind==PropKind::LampPost;});
        check(fallen,"no lamp post prop was spawned");
        run(game,1.5f);
        check(car.p.z<base.z-2.f,"the car did not carry on past the broken post");
        game.resetScenario(Scenario::City);
        check(!game.world.posts[size_t(target)].broken,"a broken post was not restored by the reset");

        // ---------------------------------------------------------------- car damage and health
        game.resetScenario(Scenario::Crash);
        run(game,3.f);
        const auto& crashed=game.ecs.get<Vehicle>(game.car);
        check(crashed.health<60.f,"a 50 m/s crash did not take most of the car's health");
        check(game.playerHealth()>0.f&&game.playerHealth()<Ped::MaxHealth,"the barrier crash should hurt but not kill from full health");
        const std::uint16_t lights=std::uint16_t(Part::FrontLeftLamp)|std::uint16_t(Part::FrontRightLamp);
        check((crashed.lostParts&lights)!=0,"a head-on crash broke no headlight");

        // ---------------------------------------------------------------- fire and explosion
        game.resetScenario(Scenario::City);
        game.tick({});
        auto& wreck=game.parked[0];
        auto& pt=game.ecs.get<Transform>(game.player);
        pt.p=pt.prev=wreck.pose.p+vec3(0,0,2.1f);pt.p.y=pt.prev.y=game.world.ground(pt.p);
        game.tick({});
        check(game.canEnter(),"the parked car could not be entered before the fire");
        pt.p=pt.prev=wreck.pose.p+vec3(0,0,30.f);pt.p.y=pt.prev.y=game.world.ground(pt.p);
        const size_t bystander=game.crowd.stageWalker(wreck.pose.p+vec3(3.f,0,1.5f),0);
        game.crowd.direct(bystander,wreck.pose.p+vec3(3.f,0,1.5f),0);
        game.ignite(wreck.vehicle,1.5f);
        run(game,1.f);
        check(game.telemetry.fires==1&&!wreck.vehicle.burnt,"the car did not burn before exploding");
        check(std::any_of(game.smoke.begin(),game.smoke.end(),[](const auto& s){return s.flame&&s.age<s.life;}),"a burning car showed no flames");
        run(game,1.f);
        check(wreck.vehicle.burnt&&game.telemetry.explosions==1,"the burning car did not explode");
        check((wreck.vehicle.lostParts&AllWheels)==AllWheels,"the carcass kept its wheels");
        check(game.falls[bystander].has_value()&&game.crowd.walkers()[bystander].health<Walker::MaxHealth-40.f,"the blast did not throw and hurt a bystander");
        run(game,1.f);
        pt.p=pt.prev=wreck.pose.p+vec3(0,0,2.1f);pt.p.y=pt.prev.y=game.world.ground(pt.p);
        game.tick({});
        check(!game.canEnter(),"a burnt carcass could still be entered");
        // At the wheel when it goes up: that is the end.
        game.resetScenario(Scenario::City);
        game.ecs.get<Ped>(game.player).seated=true;
        game.ignite(game.ecs.get<Vehicle>(game.car),.5f);
        run(game,1.f);
        check(game.dead()&&game.telemetry.playerDeaths==1&&!game.driving(),"the player survived their car exploding with them in it");

        // Smoke, active flames, line of sight, and continued exposure from a wreck.
        game.resetScenario(Scenario::City);
        game.crowd.clear();
        auto& heatSource=game.parked[0];
        heatSource.pose={{4.6f,0,-31.f},{4.6f,0,-31.f},0,0};
        const vec3 nearFlame{2.85f,0,-32.45f};
        pt.p=pt.prev=nearFlame;
        const auto warm=game.crowd.stageWalker({6.15f,0,-32.45f},0);
        const auto far=game.crowd.stageWalker({6.15f,0,-39.f},0);
        game.crowd.direct(warm,game.crowd.walkers()[warm].p,0);
        game.crowd.direct(far,game.crowd.walkers()[far].p,0);
        heatSource.vehicle.health=0.f;heatSource.vehicle.fire=-.5f;
        run(game,.40f);
        check(game.playerHealth()==Ped::MaxHealth&&game.crowd.walkers()[warm].health==Walker::MaxHealth,
              "smoke alone dealt heat damage");
        Scene shield;
        shield.objects.push_back({"Heat shield",{3.65f,.9f,-32.45f},{.22f,1.8f,1.6f}});
        game.world.setScene(shield);
        run(game,.8f);
        check(game.playerHealth()==Ped::MaxHealth&&game.ecs.get<Ped>(game.player).fireExposure==0.f,
              "vehicle fire harmed a player through a wall");
        check(game.crowd.walkers()[warm].health<Walker::MaxHealth-2.f&&
              game.crowd.walkers()[far].health==Walker::MaxHealth,
              "fire did not distinguish exposed and distant pedestrians");
        game.world.setScene(Scene{});
        run(game,.6f);
        check(game.playerHealth()<Ped::MaxHealth-2.f&&game.ecs.get<Ped>(game.player).fireExposure>.08f,
              "standing near an unobstructed fire did not hurt the player");
        const float healthBefore=game.playerHealth();
        pt.p=pt.prev=nearFlame+vec3(0,0,-6.f);
        run(game,1.f);
        check(std::abs(game.playerHealth()-healthBefore)<.01f&&game.ecs.get<Ped>(game.player).fireExposure==0.f,
              "fire continued hurting the player after leaving the hazard");
        heatSource.vehicle.burnt=true;heatSource.vehicle.burnTime=0.f;
        pt.p=pt.prev={2.85f,0,-31.f};
        run(game,.6f);
        check(game.playerHealth()<healthBefore-1.f,"a wreck with active flames caused no exposure");
        const float afterWreckHeat=game.playerHealth();
        heatSource.vehicle.burnTime=10.f;
        run(game,.6f);
        check(std::abs(game.playerHealth()-afterWreckHeat)<.01f,"a smouldering wreck still caused heat damage");
        game.resetScenario(Scenario::City);
        game.ecs.get<Ped>(game.player).seated=true;
        game.ignite(game.ecs.get<Vehicle>(game.car));
        run(game,1.f);
        check(game.playerHealth()<Ped::MaxHealth-15.f&&!game.dead()&&game.driving(),
              "occupant escaped damage before their own vehicle exploded");

        // ---------------------------------------------------------------- player death and respawn
        game.resetScenario(Scenario::City);
        game.tick({});
        game.hurtPlayer(30.f,{});
        check(std::abs(game.playerHealth()-(Ped::MaxHealth-30.f))<.01f&&!game.dead(),"damage was not taken from health");
        game.hurtPlayer(Ped::MaxHealth,{});
        check(game.dead()&&game.playerHealth()==0.f,"zero health did not kill the player");
        Input walk{};walk.move=1;walk.sprint=true;
        run(game,1.f,walk);
        check(game.fade()>.05f&&game.fade()<.6f,"the screen did not fade slowly after dying");
        check(game.down(),"the dead player is not lying on the ground");
        run(game,2.6f,walk);
        check(game.fade()>.97f,"the screen did not go black");
        run(game,2.f,walk);
        check(!game.dead()&&std::abs(game.playerHealth()-Ped::MaxHealth)<.01f,"the player did not come back with full health");
        check(flat(game.focus().p,HospitalDoor)<1.5f,"the player did not respawn at the hospital door");
        check(game.fade()<.01f&&game.bannerTimer>0&&game.banner==Game::Fade::Dying,"no fade-in or death message after the respawn");
        // The death scene: a last crash at 34 m/s with a quarter of the health left.
        game.resetScenario(Scenario::Death);
        for(int i=0;i<120*8&&game.telemetry.playerDeaths==0;++i)game.tick({});
        check(game.telemetry.playerDeaths==1,"the death scene did not kill the player");

        // ---------------------------------------------------------------- pedestrian health and death
        game.resetScenario(Scenario::Theft);     // 9 m/s into a hothead: hurt, gets up, wants payback
        for(int i=0;i<120*3&&game.telemetry.runovers==0;++i)game.tick({});
        size_t victim=Crowd::Capacity;
        for(size_t i=0;i<Crowd::Capacity;++i)if(game.falls[i])victim=i;
        check(victim<Crowd::Capacity,"the theft scene hit nobody");
        check(!game.crowd.walkers()[victim].dead&&game.crowd.walkers()[victim].health<Walker::MaxHealth-15.f,"a 9 m/s hit did no lasting damage");
        check(game.grudges[victim].state!=GrudgeState::None,"the hurt hothead let it go");
        game.resetScenario(Scenario::Theft);
        v.speed=21.f;
        for(int i=0;i<120*3&&game.telemetry.runovers==0;++i)game.tick({});
        victim=Crowd::Capacity;
        for(size_t i=0;i<Crowd::Capacity;++i)if(game.falls[i])victim=i;
        check(victim<Crowd::Capacity&&game.crowd.walkers()[victim].dead&&game.telemetry.deaths>=1,"a 21 m/s hit did not kill");
        Input stop{};stop.brake=true;
        run(game,12.f,stop);
        check(game.falls[victim].has_value()&&game.falls[victim]->dead&&game.crowd.walkers()[victim].down,"the body got up");
        check(game.grudges[victim].state==GrudgeState::None,"a dead pedestrian is out for revenge");

        // ---------------------------------------------------------------- police on foot
        game.resetScenario(Scenario::Police);
        run(game,.5f);
        int officer=-1;
        for(size_t i=0;i<Crowd::Capacity;++i)
            if(game.crowd.walkers()[i].active&&game.crowd.walkers()[i].officer&&flat(game.crowd.walkers()[i].p,{-1.8f,0,-14.5f})<1.f)officer=int(i);
        check(officer>=0,"the police scene has no officer");
        check(game.wanted.stars==0,"wanted before doing anything");
        Input push{};push.push=true;
        game.tick(push);
        check(game.telemetry.shoves==1,"the shove missed");
        check(game.wanted.stars>=1,"an officer watched a shove and did nothing");
        bool cuffedSeen=false;
        for(int i=0;i<120*15&&game.telemetry.arrests==0;++i){game.tick({});cuffedSeen|=game.cuffed();}
        check(cuffedSeen&&game.telemetry.arrests==1&&game.telemetry.busts==1,"the officer did not cuff and arrest the player");
        run(game,1.5f);
        check(game.wanted.stars==0&&game.wanted.busted&&flat(game.focus().p,StationDoor)<1.5f,"the arrest did not end at the police station");
        check(game.banner==Game::Fade::Arrest&&!game.cuffed(),"no PRESO message, or still cuffed after the respawn");
        // Escape: sprint away from a single officer and keep going.
        game.resetScenario(Scenario::Police);
        run(game,.5f);
        game.tick(push);
        check(game.wanted.stars>=1,"the second shove was not seen");
        Input flee{};flee.move=1;flee.sprint=true;flee.look=PI;   // south, along the boulevard pavement
        run(game,9.f,flee);
        check(game.telemetry.arrests==0&&!game.cuffed(),"a sprinting player was caught by an officer on foot");
        check(game.officerChasing()<0||flat(game.crowd.walkers()[size_t(game.officerChasing())].p,game.focus().p)>6.f,"the officer kept up with a sprint");

        // ---------------------------------------------------------------- pulled out of the car
        game.resetScenario(Scenario::City);
        game.ecs.get<Ped>(game.player).seated=true;
        game.tick({});
        game.setWanted(1);
        auto& seat=game.ecs.get<Transform>(game.car);
        const size_t cop=game.crowd.spawnAt(seat.p+vec3(-4.f,.14f,-3.f),0);
        check(cop<Crowd::Capacity,"no room for the officer");
        game.setOfficer(cop,true);
        bool pulled=false;
        for(int i=0;i<120*25&&game.telemetry.arrests==0;++i){game.tick({});pulled|=game.telemetry.doorPulls>0;}
        check(pulled&&game.telemetry.arrests==1,"the officer did not pull the driver out and arrest him");

        // ---------------------------------------------------------------- lighter steering
        {
            const float wheelbase=vehicleSpec(0).wheelbase;
            auto steady=[&](float speed,float steer){
                Vehicle car{};car.speed=speed;
                DriveInput in{};in.steer=steer;
                for(int i=0;i<240;++i){car.speed=speed;stepDrive(car,in,false,1.f,STEP);}
                return car.steeringYaw;
            };
            auto old=[&](float speed,float steer){return speed/wheelbase*std::tan(steer*.578f/(1.f+speed*.1065f));};
            check(steady(6.f,1.f)>old(6.f,1.f)*1.10f,"steering is not noticeably lighter at 22 km/h");
            check(steady(12.f,.45f)>old(12.f,.45f)*1.06f,"steering is not lighter at 43 km/h");
            check(steady(30.f,.3f)<old(30.f,.3f)*1.06f,"steering got twitchy at 108 km/h");
        }
        std::cout<<"mayhem tests passed: posts "<<game.world.posts.size()<<"\n";
    }catch(const std::exception& error){
        std::cerr<<error.what()<<"\n";
        return 1;
    }
    return 0;
}
