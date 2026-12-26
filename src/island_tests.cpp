// 1.6.1 v3: the bigger island city (no invisible wall, sea all round) and the lighter steering.
#include "sim.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ax;

namespace {
void check(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
void run(Game& game,float seconds,const Input& in={}){for(int i=0;i<int(seconds*120.f);++i)game.tick(in);}
}

int main(){
    try{
        Game game;
        // ------------------------------------------------ bigger, and an island
        {
            // Land area measured on a 12 m grid, against the old 2304 x 1728 m of streets.
            int land=0;
            for(float z=-HALF;z<HALF;z+=12.f)for(float x=-HALF;x<HALF;x+=12.f)if(coastDistance({x+6,0,z+6})<0.f)++land;
            const float area=float(land)*144.f,old=2304.f*1728.f;
            check(area>1.8f*old,"the island is not much bigger than the old map");
            int landTiles=0;
            for(int j=0;j<GRID;++j)for(int i=0;i<GRID;++i)if(coastTile(i,j)==Coast::Land)++landTiles;
            check(landTiles>1250,"too few city blocks on the island");
            // Sea on every side: along the edge of the map there is only water.
            for(float t=-HALF+40.f;t<HALF-40.f;t+=37.f)
                for(const vec3 p:{vec3(t,0,-HALF+60.f),vec3(t,0,HALF-60.f),vec3(-HALF+60.f,0,t),vec3(HALF-60.f,0,t)})
                    check(seaArea(p)&&waterAt(p,0.f).has_value(),"the map edge is not open sea");
            // Walking out from downtown in any direction always reaches the sea well inside the map.
            for(int k=0;k<24;++k){
                const float a=float(k)/24.f*2.f*PI;
                const vec3 d(std::cos(a),0,std::sin(a));
                float r=0;
                while(r<HALF*1.5f&&!seaArea(d*r))r+=8.f;
                const vec3 shore=d*r;
                check(std::abs(shore.x)<HALF-150.f&&std::abs(shore.z)<HALF-150.f,"a stretch of coast runs into the edge of the map");
            }
            // The old south beach is where it was.
            check(std::abs(coastDistance({0,0,CoastStart}))<.5f,"the old beach moved");
            check(std::abs(seaFloor({4.6f,0,CoastStart+30.f})+std::min(28.f,30.f*(.118f+30.f*.00092f)))<.01f,"the old beach profile changed");
            // The hospital and the police station are still there.
            check(cityGround(HospitalDoor)&&cityGround(StationDoor),"the hospital or the police station is off the street grid");
            check(!game.world.tiles[size_t((GRID/2)*GRID+GRID/2-1)].footprint.empty(),"the hospital block is empty");
        }
        // ------------------------------------------------ no invisible wall
        {
            // The old wall stood 7 m inside +-1152 m. A person on the road there is free now.
            const vec3 oldEdge(-1150.f,0,-1100.f);
            check(cityGround(oldEdge),"the road past the old edge of the map is not city");
            check(!game.world.capsuleBlocked(oldEdge,.3f,1.7f),"the old invisible wall still blocks people");
            check(!game.world.contact({-1149.f,0,-1100.f},{.9f,2.2f},PI*.5f,1.4f).has_value(),"the old invisible wall still blocks cars");
            // A car driven west along the old edge road keeps going past it.
            game.resetScenario(Scenario::City);
            auto& t=game.ecs.get<Transform>(game.car);auto& v=game.ecs.get<Vehicle>(game.car);
            auto& p=game.ecs.get<Ped>(game.player);
            p.seated=true;
            t.p=t.prev=vec3(-1100.f,0,-1156.6f);t.yaw=t.oldYaw=-PI*.5f;v.speed=14.f;v.gear=3;   // westbound lane
            Input go{};go.throttle=.5f;
            run(game,6.f,go);
            check(t.p.x<-1175.f,"the car stopped at the old edge of the map");
        }
        // ------------------------------------------------ driving off the coast into the sea
        {
            game.resetScenario(Scenario::Island);
            Input go{};go.throttle=.8f;
            run(game,12.f,go);
            const auto& v=game.ecs.get<Vehicle>(game.car);
            check(game.telemetry.waterEntries>=1&&v.immersion>.2f,"driving off the east coast did not put the car in the sea");
            check(seaArea(game.ecs.get<Transform>(game.car).p),"the car is not in the sea");
        }
        // ------------------------------------------------ the pier
        {
            const auto& pier=Piers[0];
            const vec3 deck((pier.lo.x+pier.hi.x)*.5f,1.f,pier.hi.y-10.f);
            check(seaArea(deck)&&std::abs(game.world.ground(deck)-pier.deck)<.01f,"the pier deck is not walkable over the sea");
        }
        // ------------------------------------------------ steering: lighter in town
        {
            auto radius=[](int model,float speed,bool handbrake,float& slide){
                Vehicle car{};car.model=model;car.speed=speed;
                DriveInput in{};in.steer=1.f;in.handbrake=handbrake;
                for(int i=0;i<240;++i){car.speed=speed;stepDrive(car,in,false,1.f,STEP);}
                slide=car.slide;
                return speed/std::max(.001f,car.steeringYaw);
            };
            float slide=0;
            for(int model=0;model<CarModels;++model){
                const float r=radius(model,11.11f,false,slide);
                if(r>10.3f)std::cerr<<"model "<<model<<" radius at 40 km/h "<<r<<"\n";
                check(r<=10.3f,"turning radius at 40 km/h is too wide for a city corner");
                check(std::abs(slide)<=.91f,"the lighter steering brought back sideways drift");
            }
            check(radius(0,11.11f,false,slide)<8.5f&&radius(1,11.11f,false,slide)<9.5f,"the sports car and the sedan do not turn tight enough at 40 km/h");
            check(radius(0,30.f,false,slide)>85.f,"the car got twitchy at 108 km/h");
            // Quicker rack: most of the lock is there after 0.15 s.
            Vehicle car{};car.speed=8.f;DriveInput in{};in.steer=1.f;
            for(int i=0;i<18;++i)stepDrive(car,in,false,1.f,STEP);
            check(car.steer>.8f,"the steering rack is still slow");
            // The handbrake slide is still there.
            const float drift=radius(0,10.f,true,slide);
            check(std::abs(slide)>1.f&&drift>0.f,"the handbrake no longer slides the car");
            // The corner scene: 40 km/h, a right turn at the first junction, clean.
            game.resetScenario(Scenario::Corner);
            for(int i=0;i<int(5.5f*120.f);++i)game.tick(cornerPilot(game));
            const auto& t=game.ecs.get<Transform>(game.car);
            check(game.telemetry.impacts==0,"the car hit something in the corner");
            check(std::abs(std::remainder(t.yaw-PI*.5f,2*PI))<.2f&&t.p.x>20.f,"the car did not make the right turn");
            check(t.p.z>-70.f&&t.p.z<-63.f,"the car left the eastbound lane after the corner");
            check(std::abs(game.ecs.get<Vehicle>(game.car).speed)>10.f,"the corner needed braking below 36 km/h");
        }
        std::cout<<"island tests passed\n";
    }catch(const std::exception& error){
        std::cerr<<error.what()<<"\n";
        return 1;
    }
    return 0;
}
