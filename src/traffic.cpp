#include "sim.hpp"
#include <algorithm>
#include <cmath>

namespace ax {
namespace {
const std::array<vec3,4> Directions{{{0,0,-1},{1,0,0},{0,0,1},{-1,0,0}}};
constexpr float Lane=3.2f, Entry=9.f;
vec3 rightOf(vec3 f){return {-f.z,0,f.x};}
float squared(vec3 v){return glm::dot(v,v);}
bool insideCity(vec3 p){return cityGround(p);}   // 1.6.1 v3: the island's street grid
float heading(vec3 d){return std::atan2(d.x,-d.z);}
vec3 curvePoint(const Driver& driver,float u){
    const vec3 f=Directions[size_t(driver.direction)],out=Directions[size_t(driver.next)];
    const vec3 a=driver.junction-f*Entry+rightOf(f)*Lane;
    const vec3 d=driver.junction+out*Entry+rightOf(out)*Lane;
    const vec3 b=a+f*7.8f,c=d-out*7.8f;
    const float v=1-u;
    return a*(v*v*v)+b*(3*v*v*u)+c*(3*v*u*u)+d*(u*u*u);
}
int nextDirection(const Driver& driver,size_t id){
    constexpr int choices[]{0,0,1,3};
    const unsigned seed=unsigned(id*7)+driver.trips*13u+
        unsigned(int((driver.junction.x+HALF)/TILE)*7+int((driver.junction.z+HALF)/TILE)*11);
    for(int i=0;i<4;++i){
        const int turn=choices[(seed+unsigned(i))%4];
        const int direction=(driver.direction+turn)%4;
        if(insideCity(driver.junction+Directions[size_t(direction)]*TILE))return direction;
    }
    return (driver.direction+2)%4;
}
}

bool signalAllows(vec3 junction,vec3 direction,float time){
    const int x=int(std::round(junction.x/TILE)),z=int(std::round(junction.z/TILE));
    const float offset=float(((x*7+z*11)%8+8)%8);
    const float phase=std::fmod(std::max(0.f,time)+offset,18.f);
    return std::abs(direction.x)>.5f?phase>=9.f&&phase<16.8f:phase<7.8f;
}

size_t Game::trafficSnapshot(Traffic& traffic)const{
    const auto& t=ecs.get<Transform>(car);
    traffic[0]=trafficBody(t,ecs.get<Vehicle>(car));
    size_t used=1;
    for(size_t i=0;i<parked.size();++i){
        traffic[used]=trafficBody(parked[i].pose,parked[i].vehicle);
        traffic[used++].parked=int(i);
    }
    for(size_t i=0;i<cops.size();++i){
        if(!cops[i].active)continue;
        auto body=trafficBody(cops[i].pose,cops[i].vehicle);
        body.cop=int(i);
        traffic[used++]=body;
    }
    for(size_t i=0;i<drivers.size();++i){
        const auto& d=drivers[i];
        if(!d.active)continue;
        auto body=trafficBody(d.pose,d.vehicle);
        body.driver=int(i);
        traffic[used++]=body;
    }
    return used;
}

void Game::advancePushed(Transform& p,Vehicle& v,float dt,const Traffic& bodies,size_t count,size_t self){
    const float before=v.speed;
    v.pushedFor=std::max(0.f,v.pushedFor-dt);
    vec3 velocity=vehicleVelocity(p,v)*std::exp(-2.65f*dt);
    const float yaw=p.yaw+v.yawRate*dt;
    v.yawRate*=std::exp(-2.8f*dt);
    const auto shape=trafficBody(p,v);
    const vec3 destination=p.p+velocity*dt;
    auto contact=[&](vec3 point,float angle){
        auto hit=world.contact(point,{shape.width,2.15f},angle,shape.height);
        if(hit)return hit;
        for(size_t i=0;i<count;++i){
            if(i==self)continue;
            hit=vehicleContact(point,angle,shape.width,bodies[i]);
            if(hit)return hit;
        }
        return hit;
    };
    auto hit=contact(destination,yaw);
    if(hit){
        const auto initial=contact(p.p,p.yaw);
        if(initial&&initial->penetration>hit->penetration+.001f)hit.reset();
    }
    const bool stopsAtPlayer=!driving()&&!down()&&!climbing()&&!onVehicleRoof()&&
        carBlocksCapsule({destination,yaw,shape.width,shape.height},ecs.get<Transform>(player).p,.29f,1.77f);
    bool stopsAtWalker=false;
    if(!hit&&!stopsAtPlayer){
        for(const auto& walker:crowd.sweep(p.p,destination,yaw,{shape.width,2.15f},velocity)){
            if(walkerImpact(walker,velocity)){stopsAtWalker=true;break;}
            velocity*=.87f;
        }
    }
    if(!hit&&!stopsAtPlayer&&!stopsAtWalker){
        p.p=destination;p.yaw=yaw;
    }else{
        if(hit)velocity-=hit->normal*(1.13f*std::min(0.f,glm::dot(velocity-hit->velocity,hit->normal)));
        velocity*=hit?.48f:0.f;v.yawRate*=.34f;
    }
    const vec3 f=forward(p.yaw);
    v.speed=glm::dot(velocity,f);
    v.slide=-glm::dot(velocity,rightOf(f));
    waterVehicle(p,v,dt,false);
    followTerrain(world,p,v,dt);
    if(v.pushedFor<=0){
        if(squared(velocity)>.32f*.32f||std::abs(v.yawRate)>.19f)v.pushedFor=.16f;
        else v.speed=v.slide=v.yawRate=0;
        if(v.immersion>.05f&&(v.flood<.99f||p.p.y>world.ground(p.p)+.06f))v.pushedFor=.16f;
    }
    updateSuspension(world,p,v,(v.speed-before)/dt,v.yawRate,dt);
}

void Game::updatePushedParked(float dt){
    if(std::none_of(parked.begin(),parked.end(),[](const auto& entry){return entry.vehicle.pushedFor>0;}))return;
    Traffic bodies{};
    const size_t count=trafficSnapshot(bodies);
    for(size_t i=0;i<parked.size();++i){
        auto& entry=parked[i];
        if(entry.vehicle.pushedFor<=0)continue;
        auto& p=entry.pose;
        p.prev=p.p;p.oldYaw=p.yaw;
        advancePushed(p,entry.vehicle,dt,bodies,count,i+1);
        bodies[i+1]=trafficBody(p,entry.vehicle);
        bodies[i+1].parked=int(i);
        if(entry.vehicle.pushedFor<=0)entry.seatTimer=0;
    }
}

void Game::spawnDrivers(){
    if(scenario!=Scenario::City&&scenario!=Scenario::Pursuit)return;
    const vec3 around=focus().p;
    Traffic bodies{};
    size_t count=trafficSnapshot(bodies);
    const vec3 base(std::round(around.x/TILE)*TILE,0,std::round(around.z/TILE)*TILE);
    for(size_t i=0;i<drivers.size();++i){
        auto& d=drivers[i];
        if(d.active)continue;
        for(unsigned attempt=0;attempt<12;++attempt){
            const unsigned seed=unsigned(i*17)+attempt*11+unsigned(sceneAge*.25f);
            const int direction=int(seed%4);
            const vec3 f=Directions[size_t(direction)],right=rightOf(f);
            const vec3 junction=base+vec3(float(int(seed/4%3)-1)*TILE,0,float(int(seed/12%3)-1)*TILE);
            const vec3 p=junction-f*(24.f+float(seed%32))+right*Lane;
            const float distance=squared(p-around);
            if(distance<19.f*19.f||distance>133.f*133.f||!insideCity(junction)||!insideCity(p))continue;
            const float yaw=heading(f);
            if(world.blocked(p,{1.f,2.18f},yaw,1.65f)||crowd.occupied(p,2.3f))continue;
            bool clear=true;
            for(size_t j=0;j<count&&clear;++j)clear=squared(bodies[j].p-p)>8.f*8.f;
            if(!clear)continue;
            d={};
            d.active=true;d.pose={p,p,yaw,yaw};d.direction=direction;d.junction=junction;
            d.temperament=.82f+.07f*float(seed%7);
            d.vehicle.model=int((i+seed/3)%CarModels);
            d.vehicle.color=vehiclePaint(d.vehicle.model,seed*7u+unsigned(i)*13u);
            // Two in three working vehicles are carrying something, which changes how they take a hit.
            const float capacity=vehicleSpec(d.vehicle.model).payloadMax;
            if(capacity>0&&seed%3!=0)d.vehicle.payload=capacity*(.35f+.3f*float(seed%3));
            d.vehicle.speed=5.0f+float(seed%4);
            d.next=nextDirection(d,i);
            auto body=trafficBody(d.pose,d.vehicle);
            body.driver=int(i);
            bodies[count++]=body;
            break;
        }
    }
}

// 1.6.1: a carjacker drives off in the player's car. The traffic AI takes it over in a panic
// (fast, through red lights, back into the lane first). The slot comes from the civilian car
// farthest from the player, out of sight, which takes the stolen car's place as car 0.
bool Game::handOffStolenCar(){
    if(scenario!=Scenario::City&&scenario!=Scenario::Pursuit)return false;
    auto& t=ecs.get<Transform>(car);auto& v=ecs.get<Vehicle>(car);
    if(isBoat(v)||overturned(v)||v.pushedFor>0)return false;
    const vec3 me=ecs.get<Transform>(player).p;
    size_t pick=drivers.size();
    float farthest=85.f*85.f;
    for(size_t i=0;i<drivers.size();++i){
        const auto& d=drivers[i];
        if(!d.active||overturned(d.vehicle)||isBoat(d.vehicle))continue;
        const float gap=std::min(squared(d.pose.p-me),squared(d.pose.p-t.p));
        if(gap>farthest){farthest=gap;pick=i;}
    }
    if(pick==drivers.size())return false;
    auto& d=drivers[pick];
    const Transform spare=d.pose;
    Vehicle spareCar=d.vehicle;
    d={};
    d.active=true;d.pose=t;d.vehicle=v;
    d.pose.prev=d.pose.p;d.pose.oldYaw=d.pose.yaw;
    const int direction=((int(std::lround(t.yaw/(PI*.5f)))%4)+4)%4;
    d.direction=direction;
    const vec3 lane=Directions[size_t(direction)];
    const vec3 anchor=t.p+lane*(Entry+12.f);
    d.junction={std::round(anchor.x/TILE)*TILE,0,std::round(anchor.z/TILE)*TILE};
    if(glm::dot(d.junction-t.p,lane)<Entry+1.f)d.junction+=lane*TILE;
    d.next=nextDirection(d,pick);
    d.rejoining=true;d.temperament=1.18f;d.panic=14.f;d.state=DriverState::Panic;
    d.vehicle.speed=std::max(0.f,v.speed);d.vehicle.slide=0;d.vehicle.pushedFor=0;
    ++telemetry.panics;
    t=spare;v=spareCar;
    t.prev=t.p;t.oldYaw=t.yaw;
    v.speed=v.slide=v.yawRate=v.steeringYaw=0;v.oldRoll=v.roll;v.police=false;
    return true;
}

// The driver gets out and runs from whatever frightened them. The car stays where it stopped.
// Returns the pedestrian slot, or Crowd::Capacity when no door was clear.
size_t Game::leaveVehicle(Driver& driver){
    const vec3 f=forward(driver.pose.yaw),right=rightOf(f);
    driver.abandoned=true;driver.desired=0;driver.panic=0;
    driver.vehicle.speed=driver.vehicle.slide=0;
    ++telemetry.abandoned;
    const vec3 threat=focus().p,playerFeet=ecs.get<Transform>(player).p;
    for(float side:{-1.f,1.f}){
        vec3 feet=driver.pose.p+right*(side*1.75f);
        feet.y=world.ground(feet);
        if(world.capsuleBlocked(feet,.32f,1.77f)||crowd.occupied(feet,.32f))continue;
        if(!driving()&&squared(feet-playerFeet)<.8f*.8f)continue;
        return crowd.spawnAt(feet,driver.pose.yaw,threat,.9f);
    }
    return Crowd::Capacity;
}

void Game::updateDrivers(float dt){
    if(scenario!=Scenario::City&&scenario!=Scenario::Pursuit&&scenario!=Scenario::Push)return;
    Traffic bodies{};
    const size_t count=trafficSnapshot(bodies);
    telemetry.civilianCars=0;
    const vec3 playerFeet=ecs.get<Transform>(player).p;
    const bool onFoot=!driving()&&!down()&&!climbing()&&!onVehicleRoof();
    for(size_t j=0;j<count;++j){
        const int id=bodies[j].driver;
        if(id<0)continue;
        auto& d=drivers[size_t(id)];auto& v=d.vehicle;auto& p=d.pose;
        p.prev=p.p;p.oldYaw=p.yaw;
        if(squared(p.p-focus().p)>185.f*185.f){d.active=false;continue;}
        ++telemetry.civilianCars;
        if(v.pushedFor>0){
            d.state=DriverState::Hazard;
            d.desired=0;
            d.rejoining=true;d.passing=false;d.curve=-1;
            advancePushed(p,v,dt,bodies,count,j);
            bodies[j]=trafficBody(p,v);bodies[j].driver=id;
            if(v.pushedFor<=0){
                const vec3 lane=Directions[size_t(d.direction)];
                const vec3 anchor=p.p+lane*(Entry+12.f);
                d.junction={std::round(anchor.x/TILE)*TILE,0,std::round(anchor.z/TILE)*TILE};
                if(glm::dot(d.junction-p.p,lane)<Entry+1.f)d.junction+=lane*TILE;
                d.next=nextDirection(d,size_t(id));
                d.hazard=.36f;
                // After a real hit the driver decides: the bold drive off in a panic,
                // the rest of a badly damaged car get out and run.
                if(!d.abandoned&&d.shock>.5f){
                    if(d.temperament>1.02f&&v.damage<.6f){d.panic=9.f;++telemetry.panics;}
                    else if(v.damage>.18f)leaveVehicle(d);
                }
                d.shock=0;
            }
            continue;
        }
        if(d.abandoned){v.speed=0;d.state=DriverState::Hazard;d.desired=0;continue;}
        d.hazard=std::max(0.f,d.hazard-dt);
        d.panic=std::max(0.f,d.panic-dt);
        const bool panicking=d.panic>0;
        const vec3 lane=Directions[size_t(d.direction)],f=forward(p.yaw),right=rightOf(f);
        const float distance=glm::dot(d.junction-p.p,lane);
        const bool approaching=d.curve<0&&distance<27.f;
        const float cruise=panicking?std::min(21.f,19.f*d.temperament):std::min(13.6f,11.4f*d.temperament);
        float target=cruise;
        DriverState state=panicking?DriverState::Panic:DriverState::Cruise;
        // A patrol car closing from behind with the siren on: move to the kerb and let it by.
        bool pullOver=false;
        if(wanted.stars>0&&!panicking)for(const auto& cop:cops){
            if(!cop.active||cop.state==CopState::Leave||cop.vehicle.speed<8.f)continue;
            const vec3 gap=cop.pose.p-p.p;
            if(squared(gap)<42.f*42.f&&glm::dot(gap,lane)<-3.f&&glm::dot(forward(cop.pose.yaw),lane)>.6f){pullOver=true;break;}
        }
        auto limit=[&](float speed,DriverState reason){
            if(speed<target){target=speed;state=reason;}
        };
        if(d.curve>=0)limit(d.next==d.direction?9.2f:6.1f,DriverState::Turning);
        bool reserved=false;
        if(approaching){
            for(const auto& other:drivers){
                if(!other.active||&other==&d||other.curve<0)continue;
                if(squared(other.junction-d.junction)<.1f){reserved=true;break;}
            }
            // A panicking driver runs the red light, but still will not enter an occupied junction.
            if((!signalAllows(d.junction,lane,sceneAge)&&!panicking)||reserved)
                limit(std::sqrt(7.5f*std::max(0.f,distance-Entry-.08f)),DriverState::Red);
            else if(d.next!=d.direction)
                limit(std::sqrt(36.f+6.f*std::max(0.f,distance-Entry)),DriverState::Turning);
        }
        const float lookout=7.f+v.speed*v.speed/10.f;
        bool stoppedAhead=false;
        bool passClear=true;
        for(size_t k=0;k<count;++k){
            if(k==j)continue;
            const vec3 offset=bodies[k].p-p.p;
            const float ahead=glm::dot(offset,f),side=std::abs(glm::dot(offset,right));
            const float laneSide=glm::dot(offset,rightOf(lane));
            const bool parkedOnEdge=laneSide>.65f&&squared(bodies[k].velocity)<.1f;
            if(ahead>1.5f&&ahead<10.f&&side<1.96f&&parkedOnEdge)stoppedAhead=true;
            if(ahead>-4.8f&&ahead<12.f&&laneSide<.40f&&laneSide>-3.75f)passClear=false;
            if(ahead>0.f&&ahead<lookout+5.f&&side<1.96f&&!(d.passing&&parkedOnEdge))
                limit(std::sqrt(6.6f*std::max(0.f,ahead-5.15f)),DriverState::Following);
        }
        d.waiting=stoppedAhead&&v.speed<1.3f?d.waiting+dt:0.f;
        if(!d.passing&&d.curve<0&&distance>24.f&&d.waiting>1.25f&&passClear)d.passing=true;
        const vec3 laneRight=rightOf(lane);
        const float offset=glm::dot(p.p-d.junction,laneRight);
        if(d.rejoining){
            limit(5.4f,DriverState::Hazard);
            if(std::abs(offset-Lane)<.14f&&std::abs(std::remainder(p.yaw-heading(lane),2*PI))<.18f)d.rejoining=false;
        }
        if(d.passing){
            bool alongside=false;
            for(size_t k=0;k<count&&!alongside;++k){
                if(k==j)continue;
                const vec3 delta=bodies[k].p-p.p;
                const float ahead=glm::dot(delta,lane),side=glm::dot(delta,laneRight);
                alongside=ahead>-5.3f&&ahead<10.f&&side>.54f&&side<4.7f&&squared(bodies[k].velocity)<.1f;
            }
            if(!alongside)d.passing=false;
            limit(passClear?4.1f:0.f,DriverState::Following);
        }
        auto yieldTo=[&](vec3 position,vec3 velocity){
            const vec3 relative=position-p.p;
            if(std::abs(relative.y)>1.6f)return;
            const float ahead=glm::dot(relative,f),side=glm::dot(relative,right);
            if(ahead<1.75f||ahead>lookout||std::abs(side)>5.f)return;
            const float arrival=std::clamp((ahead-2.1f)/std::max(2.f,v.speed),0.f,1.2f);
            if(std::abs(side)<1.5f||std::abs(side+glm::dot(velocity,right)*arrival)<1.6f)
                limit(std::sqrt(8.f*std::max(0.f,ahead-3.2f)),DriverState::Yield);
        };
        for(const auto& w:crowd.walkers())
            if(w.active&&!w.riding&&(!w.down||w.groundedFall))yieldTo(w.p,w.velocity);
        if(onFoot)yieldTo(playerFeet,ecs.get<Ped>(player).velocity);
        if(pullOver&&d.curve<0&&distance>20.f)limit(2.4f,DriverState::PullOver);
        if(d.hazard>0||v.damage>=.93f)limit(0,DriverState::Hazard);
        d.desired=target;
        d.hornCooldown=std::max(0.f,d.hornCooldown-dt);
        const bool queued=state==DriverState::Following&&target<.5f&&v.speed<1.1f&&!d.passing&&
            (distance>27.f||signalAllows(d.junction,lane,sceneAge));
        d.congestion=queued?d.congestion+dt:0.f;
        if(d.congestion>2.25f*d.temperament&&d.hornCooldown<=0&&squared(p.p-focus().p)<70.f*70.f){
            d.hornCooldown=6.f+3.f*d.temperament;
            hornPosition=p.p;++hornSerial;++telemetry.horns;
            crowd.alert(p.p,.27f);
        }
        if(state!=d.state){
            if(state==DriverState::Red)++telemetry.redWaits;
            if(state==DriverState::Yield)++telemetry.driverYields;
            d.state=state;
        }
        const float before=v.speed;
        v.speed+=std::clamp(target-v.speed,-(state==DriverState::Yield?8.6f:5.5f)*dt,(panicking?4.4f:2.6f)*dt);
        const float travel=v.speed*dt;
        if(travel<.0001f)continue;
        const float laneTarget=d.passing?1.32f:state==DriverState::PullOver?Lane+1.5f:Lane;
        const float lateral=d.curve<0?std::clamp(laneTarget-offset,-1.18f*dt,1.18f*dt):0.f;
        vec3 next=p.p+lane*travel+laneRight*lateral;
        float curve=d.curve;
        const float targetYaw=heading(lane+laneRight*(lateral/std::max(travel,.12f)));
        float yaw=d.rejoining?angleMix(p.yaw,targetYaw,1.f-std::exp(-3.7f*dt)):targetYaw;
        if(curve>=0){
            const float length=d.direction==d.next?18.f:20.f;
            curve=std::min(1.f,curve+travel/length);
            next=curvePoint(d,curve);
            if(squared(next-p.p)>.000001f)yaw=heading(next-p.p);
        }else if(distance-travel<=Entry){
            next=p.p+lane*std::max(0.f,distance-Entry)+laneRight*lateral;
            if(reserved||(!signalAllows(d.junction,lane,sceneAge)&&!panicking)){
                v.speed=0;
            }else if(std::abs(offset+lateral-Lane)<.10f)curve=0;
        }
        bool blocked=waterAt(next,sceneAge).has_value()||world.blocked(next,{.96f,2.15f},yaw,1.6f);
        for(size_t k=0;k<count&&!blocked;++k)
            if(k!=j)blocked=vehicleContact(next,yaw,.96f,bodies[k]).has_value();
        if(onFoot&&!blocked)blocked=carBlocksCapsule({next,yaw},playerFeet,.29f,1.77f);
        if(!blocked){
            for(const auto& hit:crowd.sweep(p.p,next,yaw,vec2(.96f,2.15f),f*v.speed)){
                if(walkerImpact(hit,f*v.speed)){blocked=true;break;}
                d.hazard=.42f;
                v.speed*=.72f;
            }
        }
        if(blocked){
            if(before>2.5f)d.hazard=.35f;
            v.speed=0;continue;
        }
        d.curve=curve;
        p.p=next;p.yaw=yaw;
        bodies[j]=trafficBody(p,v);bodies[j].driver=id;
        if(curve>=1.f){
            d.direction=d.next;d.junction+=Directions[size_t(d.direction)]*TILE;
            d.curve=-1;++d.trips;++telemetry.junctions;
            d.next=nextDirection(d,size_t(id));
        }
        v.steer=glm::mix(v.steer,std::clamp(std::remainder(p.yaw-p.oldYaw,2*PI)*20.f,-1.f,1.f),.12f);
        v.frontSteerAngle=v.steer*.35f;
        if(squared(p.p-focus().p)<90.f*90.f)
            updateSuspension(world,p,v,(v.speed-before)/dt,std::remainder(p.yaw-p.oldYaw,2*PI)/dt,dt);
        else v.wheel=std::remainder(v.wheel+travel/.34f,2*PI);
    }
}
}
