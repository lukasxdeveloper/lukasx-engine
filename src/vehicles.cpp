#include "sim.hpp"
#include "vehicle_body.hpp"
#include <algorithm>
#include <cmath>

namespace ax {
namespace {
constexpr float Width=.96f, Length=2.15f;
constexpr float ClimbHeight=.90f, ClimbRadius=.24f;
constexpr int FirstDriver=int(ParkedCount)+1, FirstCop=FirstDriver+int(DriverCount);
constexpr int RoofVehicleCount=FirstCop+int(CopCount);
vec3 lateral(float yaw){const vec3 f=forward(yaw);return {-f.z,0,f.x};}
vec3 point(const mat4& pose,vec3 p){return vec3(pose*vec4(p,1));}
mat4 vehicleShell(const Transform& t,const Vehicle& v){
    return shellPose(chassisPose(glm::rotate(glm::translate(mat4(1),t.p),-t.yaw,vec3(0,1,0)),v,v.roll),v);
}
bool roofUsable(const Vehicle& vehicle){
    return !isBoat(vehicle)&&!overturned(vehicle)&&!vehicle.burnt;
}
struct RoofSample { vec3 point; vec2 local; };
std::optional<RoofSample> sampleRoof(const Transform& t,const Vehicle& v,vec3 position){
    if(!roofUsable(v))return {};
    const auto shape=carRoof(v);
    const auto shell=vehicleShell(t,v);
    const vec3 top=point(shell,{0,shape.top,0});
    const vec3 normal(shell[1]);
    if(normal.y<.72f)return {};
    position.y=top.y-(normal.x*(position.x-top.x)+normal.z*(position.z-top.z))/normal.y;
    const vec3 relative=position-top;
    const vec2 local(glm::dot(relative,vec3(shell[0])),glm::dot(relative,vec3(shell[2])));
    if(std::abs(local.x)>shape.halfWidth-.05f||local.y<shape.front-.01f||local.y>shape.back+.01f)return {};
    return RoofSample{position,local};
}
float projectedWidth(const Vehicle& v,float angle){
    return std::abs(std::cos(angle))*Width+std::abs(std::sin(angle))*chassisHalfHeight(v);
}
float lift(const Vehicle& v,float angle){
    return std::abs(std::sin(angle))*Width+std::abs(std::cos(angle))*chassisHalfHeight(v);
}
float smooth(float a,float b,float t){return glm::smoothstep(a,b,t);}
}

const VehicleSpec& vehicleSpec(int model){
    // name, mass kg, torque N.m, final drive, top speed m/s, wheelbase, roof, cabin length, cabin z, colour,
    // centre-of-gravity height m, front weight share, tyre grip, cargo capacity kg, driven axle, hull volume m3
    static const std::array<VehicleSpec,VehicleModels> specs{{
        {"ESPORTIVO",1290,326,3.52f,61,2.65f,1.f,1.36f,.77f,{.81f,.23f,.055f},.46f,.47f,1.12f,0,Drivetrain::Rear,0},
        {"SEDA",1530,269,3.40f,54,2.65f,1.14f,1.62f,.46f,{.14f,.34f,.52f},.55f,.60f,.98f,0,Drivetrain::Front,0},
        {"CAMINHAO",2520,410,3.94f,41,3.3f,1.38f,1.15f,.04f,{.38f,.49f,.22f},.86f,.52f,.90f,1800,Drivetrain::Rear,0},
        {"COMPACTO",1040,184,3.88f,47,2.39f,1.12f,1.43f,.43f,{.75f,.52f,.07f},.54f,.62f,.95f,0,Drivetrain::Front,0},
        {"PERUA",1680,288,3.64f,52,2.83f,1.24f,2.48f,.57f,{.66f,.12f,.19f},.60f,.56f,.96f,450,Drivetrain::Front,0},
        {"SUV",2080,366,3.83f,48,2.91f,1.42f,2.45f,.42f,{.18f,.36f,.31f},.74f,.54f,.97f,600,Drivetrain::All,0},
        {"UTILITARIO",2340,333,4.20f,42,3.1f,1.51f,2.74f,.48f,{.62f,.64f,.60f},.84f,.50f,.90f,1400,Drivetrain::Rear,0},
        // 1.6.1 additions: a city taxi, a crew-cab pickup with an open bed and a two-door coupe.
        {"TAXI",1460,262,3.45f,52,2.70f,1.13f,1.60f,.44f,{.86f,.63f,.05f},.55f,.60f,.98f,0,Drivetrain::Front,0},
        {"PICAPE",1960,352,3.73f,46,3.05f,1.24f,1.28f,-.12f,{.13f,.14f,.15f},.70f,.56f,.95f,900,Drivetrain::Rear,0},
        {"CUPE",1360,305,3.58f,58,2.56f,.97f,1.28f,.64f,{.36f,.10f,.44f},.48f,.52f,1.08f,0,Drivetrain::Rear,0},
        {"LANCHA",780,300,3.50f,24,2.65f,.92f,1.20f,.30f,{.86f,.88f,.84f},.40f,.50f,1.f,300,Drivetrain::Rear,3.1f},
    }};
    return specs[size_t(std::clamp(model,0,VehicleModels-1))];
}
vec3 vehiclePaint(int model,unsigned seed){
    static const std::array<vec3,12> palette{{
        {.81f,.23f,.055f},{.14f,.34f,.52f},{.75f,.52f,.07f},{.66f,.12f,.19f},{.18f,.36f,.31f},{.62f,.64f,.60f},
        {.055f,.06f,.065f},{.84f,.85f,.82f},{.40f,.42f,.45f},{.32f,.11f,.40f},{.09f,.40f,.52f},{.47f,.28f,.13f}}};
    if(model==7||model>=CarModels||seed%3==0)return vehicleSpec(model).color;
    return palette[(seed/3+unsigned(model)*5u)%palette.size()];
}
bool overturned(const Vehicle& v){
    return v.rollTime>0||v.righting||std::abs(std::remainder(v.roll,2*PI))>.42f;
}
float chassisHalfHeight(const Vehicle& v){return std::max(.66f,(1.12f*vehicleSpec(v.model).roof+.065f)*.5f);}
mat4 chassisPose(mat4 root,const Vehicle& v,float roll,float alpha){
    // 1.6.1 v4: the slope of the terrain under the car comes first.
    if(std::abs(v.slopePitch)+std::abs(v.slopeRoll)>.0005f)
        root=glm::rotate(glm::rotate(root,v.slopePitch,vec3(1,0,0)),v.slopeRoll,vec3(0,0,1));
    root=glm::translate(root,{0,glm::mix(v.oldHeave,v.heave,alpha)*std::pow(std::max(0.f,std::cos(roll)),2.f),0});
    if(std::abs(v.waterPitch)+std::abs(v.waterRoll)>.001f){
        root=glm::translate(root,{0,.58f,0});
        root=glm::rotate(glm::rotate(root,v.waterPitch,vec3(1,0,0)),v.waterRoll,vec3(0,0,1));
        root=glm::translate(root,{0,-.58f,0});
    }
    if(std::abs(std::remainder(roll,2*PI))<.0001f)return root;
    auto m=glm::translate(root,{0,lift(v,roll),0});
    m=glm::rotate(m,roll,vec3(0,0,1));
    return glm::translate(m,{0,-chassisHalfHeight(v),0});
}
mat4 shellPose(mat4 chassis,const Vehicle& v){
    const float shake=std::sin(v.wobblePhase)*v.wobble;
    const float sway=std::sin(v.wobblePhase*.64f+.57f)*v.wobble;
    chassis=glm::translate(chassis,{.025f*sway,.026f*shake,0});
    return glm::rotate(glm::rotate(chassis,v.dive*.57f+.071f*shake,vec3(1,0,0)),
                       v.bank*.52f+.136f*sway,vec3(0,0,1));
}
TrafficBody trafficBody(const Transform& pose,const Vehicle& v){
    return {pose.p,pose.yaw,projectedWidth(v,v.roll),std::max(1.35f,lift(v,v.roll)*2.f),
            vehicleVelocity(pose,v)};
}

vec3 Climb::position(float time)const{
    const float u=glm::clamp(time/Duration,0.f,1.f);
    if(u<.23f)return glm::mix(start,approach,smooth(0,.23f,u));
    if(u<.56f)return glm::mix(approach,step,smooth(.23f,.56f,u));
    if(u<.77f)return glm::mix(step,sill,smooth(.56f,.77f,u));
    return glm::mix(sill,seat,smooth(.77f,1.f,u));
}
float Climb::door(float time)const{
    return smooth(.34f,.62f,time/Duration)*(1.f-smooth(.81f,1.12f,time/Duration));
}

bool Game::climbClear(int index,vec3 from,vec3 to,float height)const{
    if(world.capsuleSweep(from,to,ClimbRadius,height)<.999f||world.capsuleBlocked(to,ClimbRadius,height))return false;
    if(crowd.occupied(to,ClimbRadius,Crowd::Capacity,height))return false;
    if(index!=0&&carBlocksCapsule(trafficBody(ecs.get<Transform>(car),ecs.get<Vehicle>(car)),to,ClimbRadius,height))return false;
    for(size_t i=0;i<parked.size();++i){
        const auto& entry=parked[i];
        if(index!=int(i)+1&&carBlocksCapsule(trafficBody(entry.pose,entry.vehicle),to,ClimbRadius,height))return false;
    }
    for(size_t i=0;i<drivers.size();++i){
        const auto& driver=drivers[i];
        if(index!=FirstDriver+int(i)&&driver.active&&carBlocksCapsule(trafficBody(driver.pose,driver.vehicle),to,ClimbRadius,height))return false;
    }
    for(size_t i=0;i<cops.size();++i){
        const auto& cop=cops[i];
        if(index!=FirstCop+int(i)&&cop.active&&carBlocksCapsule(trafficBody(cop.pose,cop.vehicle),to,ClimbRadius,height))return false;
    }
    return true;
}

bool Game::planClimb(int index,const Transform& t,const Vehicle& v,vec3 feet,Climb& result)const{
    if(std::abs(feet.y-world.ground(feet))>.28f)return false;
    const auto m=vehicleShell(t,v);
    const auto& spec=vehicleSpec(v.model);
    const float doorZ=std::clamp(spec.cabinZ-.32f,-.37f,.48f);
    const float tilt=std::sin(v.roll);
    const auto body=trafficBody(t,v);
    float best=3.85f;
    for(float side:{-1.f,1.f}){
        if(tilt*side<-.40f)continue; // The door against the ground cannot be opened.
        Climb plan{};plan.vehicle=index;plan.side=side;plan.start=feet;
        plan.handle=point(m,{side*.98f,.78f,doorZ+.22f});
        plan.rail=point(m,{side*.92f,.78f,doorZ-.40f});
        const vec3 right=lateral(t.yaw);
        const float sideOfDoor=glm::dot(plan.handle-t.p,right);
        float access=std::abs(sideOfDoor)>.20f?std::copysign(1.f,sideOfDoor):std::copysign(1.f,glm::dot(feet-t.p,right));
        plan.approach=t.p+right*(access*(body.width+.52f))-forward(t.yaw)*doorZ;
        plan.approach.y=world.ground(plan.approach);
        const float distance=glm::distance(feet,plan.approach);
        if(distance>=best)continue;
        plan.sill=point(m,{side*1.00f,.55f,doorZ});
        plan.sill.y=std::max(plan.approach.y+.22f,plan.sill.y-.07f);
        plan.step=plan.approach-right*(access*.23f);
        plan.step.y=std::max(plan.approach.y+.16f,plan.sill.y-.045f);
        plan.seat=point(m,{-side*.31f,.64f,doorZ});
        plan.seat.y=std::max(world.ground(plan.seat)+.18f,plan.seat.y-.37f);
        if(!climbClear(index,feet,plan.approach,1.47f)||
           !climbClear(index,plan.approach,plan.step,ClimbHeight)||
           !climbClear(index,plan.step,plan.sill,ClimbHeight)||
           !climbClear(index,plan.sill,plan.seat,ClimbHeight))continue;
        best=distance;result=plan;
    }
    return best<3.85f;
}

int Game::enterableVehicle(Climb* plan)const{
    if(down()||driving()||climb||roofRide)return -1;
    const vec3 feet=ecs.get<Transform>(player).p;
    int best=-1;float distance=4.1f;
    Climb route{};
    auto consider=[&](int index,const Transform& pose,const Vehicle& vehicle){
        const float d=glm::distance(feet,pose.p);
        if(d>=distance||std::abs(vehicle.speed)+std::abs(vehicle.slide)>=1.f||vehicle.pushedFor>0||
           vehicle.rollTime>0||vehicle.righting||vehicle.damage>=.97f||vehicle.burnt||(isBoat(vehicle)&&vehicle.flood>.7f))return;
        Climb candidate{};
        if(overturned(vehicle)){
            if(!planClimb(index,pose,vehicle,feet,candidate))return;
        }else if(world.ray(feet+vec3(0,1,0),pose.p+vec3(0,1,0),.10f)<.999f)return;
        distance=d;best=index;route=candidate;
    };
    consider(0,ecs.get<Transform>(car),ecs.get<Vehicle>(car));
    for(size_t i=0;i<parked.size();++i)consider(int(i)+1,parked[i].pose,parked[i].vehicle);
    // Civilian traffic can be taken too, once it is standing still: at a light, in a queue, after a crash.
    for(size_t i=0;i<drivers.size();++i)
        if(drivers[i].active&&!overturned(drivers[i].vehicle))
            consider(int(ParkedCount+1+i),drivers[i].pose,drivers[i].vehicle);
    if(plan)*plan=route;
    return best;
}
bool Game::canEnter()const{return enterableVehicle()>=0;}
bool Game::canCarjack()const{
    const int index=enterableVehicle();
    return index>int(ParkedCount)&&!drivers[size_t(index)-ParkedCount-1].abandoned;
}
bool Game::canClimb()const{Climb plan{};return enterableVehicle(&plan)>=0&&plan.vehicle>=0;}

std::pair<const Transform*,const Vehicle*> Game::roofVehicle(int index)const{
    if(index==0)return {&ecs.get<Transform>(car),&ecs.get<Vehicle>(car)};
    if(index>0&&index<FirstDriver){
        const auto& entry=parked[size_t(index-1)];return {&entry.pose,&entry.vehicle};
    }
    if(index>=FirstDriver&&index<FirstCop){
        const auto& driver=drivers[size_t(index-FirstDriver)];
        if(driver.active)return {&driver.pose,&driver.vehicle};
    }
    if(index>=FirstCop&&index<RoofVehicleCount){
        const auto& cop=cops[size_t(index-FirstCop)];
        if(cop.active)return {&cop.pose,&cop.vehicle};
    }
    return {};
}

bool Game::planRoofClimb(Climb& result)const{
    if(down()||driving()||climb||roofRide||dead()||arrested()||cuffed()||surrendered)return false;
    const auto& ped=ecs.get<Ped>(player);
    const vec3 feet=ecs.get<Transform>(player).p;
    if(ped.swimming||std::abs(ped.up)>.5f||std::abs(feet.y-world.ground(feet))>.20f)return false;
    float best=1.65f;
    for(int i=0;i<RoofVehicleCount;++i){
        const auto [pose,vehicle]=roofVehicle(i);
        if(!pose||std::abs(feet.x-pose->p.x)>3.7f||std::abs(feet.z-pose->p.z)>3.7f||
           !roofUsable(*vehicle)||glm::length(vehicleVelocity(*pose,*vehicle))>1.05f)continue;
        const auto shell=vehicleShell(*pose,*vehicle);
        const auto shape=carRoof(*vehicle);
        const vec3 front=forward(pose->yaw),right=lateral(pose->yaw);
        const float x=glm::dot(feet-pose->p,right),z=-glm::dot(feet-pose->p,front);
        const float reachZ=std::clamp(z,shape.front+.13f,shape.back-.13f);
        const float side=std::copysign(1.f,x);
        Climb plan{};plan.vehicle=i;plan.ontoRoof=true;plan.side=side;plan.start=feet;
        plan.approach=pose->p+right*(side*(trafficBody(*pose,*vehicle).width+.39f))-front*reachZ;
        plan.approach.y=world.ground(plan.approach);
        const float distance=glm::distance(feet,plan.approach);
        if(distance>=best||std::abs(feet.y-plan.approach.y)>.34f)continue;
        const vec3 anchor=point(shell,{0,shape.top,reachZ});
        const vec3 sill=point(shell,{side*(shape.halfWidth-.13f),shape.top,reachZ});
        const float rise=anchor.y-plan.approach.y;
        if(rise<.45f||rise>1.92f)continue;
        plan.step={plan.approach.x,std::max(anchor.y,sill.y)+.07f,plan.approach.z};
        plan.sill={sill.x,plan.step.y,sill.z};
        plan.seat=anchor;
        plan.handle=point(shell,{side*(shape.halfWidth-.025f),shape.top,reachZ+.20f});
        plan.rail=point(shell,{side*(shape.halfWidth-.025f),shape.top,reachZ-.20f});
        if(!climbClear(i,feet,plan.approach,1.58f)||!climbClear(i,plan.approach,plan.step,ClimbHeight)||
           !climbClear(i,plan.step,plan.sill,ClimbHeight)||!climbClear(i,plan.sill,plan.seat,ClimbHeight)||
           !climbClear(i,plan.seat,plan.seat,1.77f))continue;
        best=distance;result=plan;
    }
    return best<1.65f;
}

bool Game::canClimbRoof()const{Climb plan;return planRoofClimb(plan);}

void Game::carryRoofRider(float dt){
    if(!roofRide)return;
    auto& ped=ecs.get<Ped>(player);
    if(driving()||down()||dead()||arrested()||cuffed()) {roofRide.reset();return;}
    auto& ride=*roofRide;
    const auto [pose,vehicle]=roofVehicle(ride.vehicle);
    const auto detach=[&](){
        roofLaunchVehicle=ride.vehicle;
        roofLaunchVelocity={ride.velocity.x,0,ride.velocity.z};
        roofRide.reset();
    };
    if(!pose||!roofUsable(*vehicle)){
        ped.up=std::max(0.f,ride.velocity.y);
        detach();return;
    }
    auto& feet=ecs.get<Transform>(player).p;
    const vec3 anchor=point(vehicleShell(*pose,*vehicle),{ride.local.x,carRoof(*vehicle).top,ride.local.y});
    const vec3 motion=anchor-ride.anchor;
    const vec3 velocity=motion/dt;
    // Sharp changes in platform velocity or a blocked path release the rider at their last safe point.
    if(glm::dot(motion,motion)>.25f||glm::length(velocity-ride.velocity)>6.8f||
       !climbClear(ride.vehicle,feet,feet+motion,1.77f-.63f*ped.crouch)){
        detach();return;
    }
    feet+=motion;
    ride.anchor=anchor;ride.velocity=velocity;
}

float Game::playerFloor(){
    const vec3 feet=ecs.get<Transform>(player).p;
    if(roofRide){
        auto& ride=*roofRide;
        const auto [pose,vehicle]=roofVehicle(ride.vehicle);
        if(pose)if(const auto surface=sampleRoof(*pose,*vehicle,feet)){
            ride.local=surface->local;ride.anchor=surface->point;
            return surface->point.y;
        }
        roofLaunchVehicle=ride.vehicle;
        roofLaunchVelocity={ride.velocity.x,0,ride.velocity.z};
        roofRide.reset();
    }
    return world.ground(feet);
}

void Game::landOnVehicleRoof(float previousHeight){
    auto& feet=ecs.get<Transform>(player).p;
    std::optional<RoofRide> best;
    for(int i=0;i<RoofVehicleCount;++i){
        const auto [pose,vehicle]=roofVehicle(i);
        if(!pose||std::abs(feet.x-pose->p.x)>2.6f||std::abs(feet.z-pose->p.z)>2.6f)continue;
        const auto surface=sampleRoof(*pose,*vehicle,feet);
        if(!surface||surface->point.y>previousHeight+.012f||surface->point.y<feet.y||
           (best&&surface->point.y<=best->anchor.y)||!climbClear(i,surface->point,surface->point,1.77f))continue;
        best=RoofRide{i,surface->local,surface->point,vehicleVelocity(*pose,*vehicle)};
    }
    if(best){
        roofRide=best;feet.y=best->anchor.y;ecs.get<Ped>(player).up=0;
    }
}

void Game::mount(int index,Traffic& traffic){
    evictThief();   // 1.6.1: nobody keeps driving car 0 once the player takes a seat anywhere
    auto& t=ecs.get<Transform>(car);auto& v=ecs.get<Vehicle>(car);
    if(index>int(ParkedCount)){
        auto& driver=drivers[size_t(index)-ParkedCount-1];
        if(!driver.abandoned){
            // Pulling someone out of their car is a crime, and the victim is the first witness.
            const bool seen=std::any_of(cops.begin(),cops.end(),[](const Cop& c){return c.active&&c.sees;});
            const size_t victim=leaveVehicle(driver);
            ++telemetry.carjacks;
            commitCrime(Crime::Carjack,driver.pose.p);
            if(!seen)crowd.accuse(victim,.9f);
        }
        // The car left behind takes over the traffic slot as an empty, stopped vehicle.
        std::swap(t,driver.pose);std::swap(v,driver.vehicle);
        driver.pose.prev=driver.pose.p;driver.pose.oldYaw=driver.pose.yaw;
        driver.vehicle.speed=driver.vehicle.slide=0;driver.vehicle.oldRoll=driver.vehicle.roll;
        driver.abandoned=true;driver.state=DriverState::Hazard;driver.curve=-1;
        driver.passing=false;driver.desired=0;driver.panic=0;
    }else if(index>0){
        auto& entry=parked[size_t(index-1)];
        std::swap(t,entry.pose);std::swap(v,entry.vehicle);
        entry.pose.prev=entry.pose.p;entry.pose.oldYaw=entry.pose.yaw;
        entry.vehicle.speed=0;entry.vehicle.slide=0;entry.vehicle.oldRoll=entry.vehicle.roll;
        entry.seatTimer=4.f;
        traffic[size_t(index)]=trafficBody(entry.pose,entry.vehicle);
        traffic[size_t(index)].parked=index-1;
    }
    t.prev=t.p;t.oldYaw=t.yaw;v.oldRoll=v.roll;
    traffic[0]=trafficBody(t,v);
    auto& p=ecs.get<Ped>(player);p.seated=true;p.velocity={};p.up=0;p.tapBoost=0;
}

void Game::updateClimb(const Input& in,float dt,Traffic& traffic){
    auto& route=*climb;
    auto& pt=ecs.get<Transform>(player);auto& ped=ecs.get<Ped>(player);
    const auto [pose,vehicle]=roofVehicle(route.vehicle);
    const float elapsed=std::min(Climb::Duration,route.elapsed+dt);
    const vec3 next=route.position(elapsed);
    const auto surface=pose&&route.ontoRoof?sampleRoof(*pose,*vehicle,route.seat):std::nullopt;
    const bool staleRoof=route.ontoRoof&&(!surface||std::abs(surface->point.y-route.seat.y)>.24f);
    if(in.interact||in.climbRoof||down()||!pose||staleRoof||(!route.ontoRoof&&!overturned(*vehicle))||
       glm::length(vehicleVelocity(*pose,*vehicle))>1.05f||
       !climbClear(route.vehicle,pt.p,next,ClimbHeight)){
        if(!down()){
            // Retreat to the base if the route remains clear; otherwise resume at the last safe point.
            if(climbClear(route.vehicle,pt.p,route.approach,ClimbHeight)&&
               (!pose||!carBlocksCapsule(trafficBody(*pose,*vehicle),route.approach,.29f,1.77f)))pt.p=pt.prev=route.approach;
            ped.crouch=.8f;
        }
        climb.reset();return;
    }
    route.oldElapsed=route.elapsed;route.elapsed=elapsed;
    pt.p=next;
    const vec3 toward=pose->p-route.approach;
    pt.yaw=angleMix(pt.yaw,std::atan2(toward.x,-toward.z),1-std::exp(-12.f*dt));
    if(elapsed>=Climb::Duration){
        if(route.ontoRoof){
            pt.p=surface->point;
            roofRide=RoofRide{route.vehicle,surface->local,surface->point,vehicleVelocity(*pose,*vehicle)};
        }else mount(route.vehicle,traffic);
        climb.reset();++telemetry.climbs;
    }
}

void Game::updateRoll(const Input& in,float dt,const Traffic& traffic,size_t count){
    auto& v=ecs.get<Vehicle>(car);auto& t=ecs.get<Transform>(car);
    if(v.rollTime>0){
        // 1.6.1 v4: still up on two wheels? Steering towards the low side (and lifting off the
        // throttle) takes load off the outside wheels and can bring it back down.
        if(std::abs(std::remainder(v.roll,2*PI))<.95f&&driving()){
            const float rescue=std::max(0.f,-std::copysign(1.f,v.rollRate)*in.steer)*(in.throttle>.3f?.55f:1.f);
            const float before=v.rollRate;
            v.rollRate-=std::copysign(rescue*9.5f*dt,v.rollRate);
            if(before*v.rollRate<0)v.rollRate=std::copysign(std::min(std::abs(v.rollRate),1.6f),v.rollRate);
        }
        v.rollTime=std::max(0.f,v.rollTime-dt);v.roll+=v.rollRate*dt;
        v.rollRate*=std::exp(-1.8f*dt);
        if(v.rollTime==0){
            v.roll=std::remainder(v.roll,2*PI);v.rockRest=std::round(v.roll/(PI*.5f))*(PI*.5f);
            // Landing on the rest angle: keep the remaining motion as a damped wobble (no snap).
            v.rollRate=std::clamp(v.rollRate*.25f,-1.2f,1.2f);
        }
        v.stuckTimer=0;
        return;
    }
    if(!overturned(v)&&v.rockStroke==0&&std::abs(v.rockRest)<.01f){
        v.roll*=std::exp(-9.f*dt);v.stuckTimer=v.unflipHold=0;v.unflipBlocked=false;return;
    }
    if(v.rockStroke==0&&!v.righting)v.rockRest=std::round(v.roll/(PI*.5f))*(PI*.5f);
    auto obstruction=[&](float angle){
        const float width=projectedWidth(v,angle),height=lift(v,angle)*2;
        const float oldWidth=projectedWidth(v,v.rockRest),oldHeight=lift(v,v.rockRest)*2;
        if(auto hit=world.contact(t.p,{width,Length},t.yaw,height)){
            const auto previous=world.contact(t.p,{oldWidth,Length},t.yaw,oldHeight);
            if(!previous||hit->penetration>previous->penetration+.024f)return true;
        }
        const vec3 right=lateral(t.yaw),front=forward(t.yaw);
        for(size_t i=1;i<count;++i){
            const auto& other=traffic[i];const vec3 gap=other.p-t.p;
            if(glm::dot(gap,gap)>28.f)continue;
            const vec3 r=lateral(other.yaw),f=forward(other.yaw);
            bool overlaps=true;float depth=100.f,oldDepth=100.f;
            for(vec3 axis:{right,front,r,f}){
                const float projection=std::abs(glm::dot(right,axis));
                const float common=Length*(std::abs(glm::dot(front,axis))+std::abs(glm::dot(f,axis)))+
                    other.width*std::abs(glm::dot(r,axis))-std::abs(glm::dot(gap,axis));
                depth=std::min(depth,common+width*projection);
                oldDepth=std::min(oldDepth,common+oldWidth*projection);
                if(depth<=0){overlaps=false;break;}
            }
            if(overlaps&&depth>std::max(0.f,oldDepth)+.024f)return true;
        }
        return false;
    };
    auto pathClear=[&](float from,float to){
        for(int i=1;i<=24;++i)if(obstruction(glm::mix(from,to,float(i)/24.f)))return false;
        return true;
    };
    // Starts an eased righting from the current angle; the side and roof take different times.
    auto startRighting=[&](float target,bool assisted){
        v.rockTarget=target;v.righting=true;v.assisted=assisted;
        v.rightFrom=v.roll;v.rightClock=0;
        v.rightDuration=std::clamp(.42f*std::abs(target-v.roll),.62f,1.45f);
    };
    // 1.6.1 v4: an overturned shell that is wedged into a wall slides out of it (a few cm per tick).
    if(!v.righting){
        if(auto hit=world.contact(t.p,{projectedWidth(v,v.roll),Length},t.yaw,lift(v,v.roll)*2)){
            if(hit->penetration>.03f&&hit->penetration<1.2f&&hit->driver<0&&hit->parked<0&&hit->cop<0){
                const vec3 push=hit->normal*std::min(hit->penetration,1.8f*dt);
                if(!world.blocked(t.p+push,{projectedWidth(v,v.roll),Length},t.yaw,lift(v,v.roll)*2)||hit->penetration>.12f)t.p+=push;
            }
        }
    }
    if(v.righting){
        v.rightClock+=dt;
        const float u=std::clamp(v.rightClock/v.rightDuration,0.f,1.f);
        // Slow to lift the weight, faster once it passes over the balance point (smootherstep).
        const float s=u*u*u*(u*(u*6.f-15.f)+10.f);
        const float next=glm::mix(v.rightFrom,v.rockTarget,s);
        if(obstruction(next)){
            // Something moved into the way: it falls back onto the side it came from.
            v.righting=false;v.assisted=false;v.rock=.2f;v.rockBlocked=true;v.unflipBlocked=true;
            v.rollRate=-(next-v.roll)/std::max(dt,1e-4f)*.3f;
            return;
        }
        v.rollRate=(next-v.roll)/std::max(dt,1e-4f);
        v.roll=next;
        if(u>=1.f){
            const bool assisted=v.assisted;
            v.roll=v.rockRest=v.rockTarget=0;v.rollRate=v.rock=v.rockTimer=0;
            v.rockStroke=0;v.righting=v.rockBlocked=v.assisted=v.unflipBlocked=false;
            v.stuckTimer=v.unflipHold=0;
            // It drops onto its springs.
            v.diveRate-=.75f;v.bankRate+=.85f;
            for(auto& rate:v.wheelRate)rate-=.53f;
            ++telemetry.recoveries;
            if(assisted)++telemetry.assistedRecoveries;
        }
        return;
    }
    // Stuck-on-the-side timer for the HUD hint and the G / B assisted righting.
    const bool still=std::abs(v.speed)<.5f&&std::abs(v.slide)<.5f;
    v.stuckTimer=driving()&&still?v.stuckTimer+dt:std::max(0.f,v.stuckTimer-dt*2.f);
    v.unflipHold=driving()&&in.unflip&&v.stuckTimer>=UnflipDelay?v.unflipHold+dt:0.f;
    if(v.nudgeTime>0){
        // Moving clear of the wall before an assisted righting.
        const float step=std::min(1.f,dt/v.nudgeTime);
        t.p+=v.nudge*step;v.nudge*=1.f-step;v.nudgeTime=std::max(0.f,v.nudgeTime-dt);
    }
    if(v.unflipHold>=.35f&&v.nudgeTime<=0){
        const bool onRoof=std::abs(v.rockRest)>2.6f;
        std::array<float,2> targets{0.f,onRoof?std::copysign(2*PI,v.rockRest):0.f};
        bool started=false;
        for(float target:targets)if(pathClear(v.roll,target)){startRighting(target,true);started=true;break;}
        if(started)return;
        // Blocked by a wall: slide up to 1.6 m sideways or along to clear room, then try again.
        v.unflipBlocked=true;
        const vec3 right=lateral(t.yaw),front=forward(t.yaw);
        const vec3 origin=t.p;
        bool moved=false;
        for(float distance:{.4f,.8f,1.2f,1.6f}){
            for(vec3 dir:{right,-right,front,-front}){
                t.p=origin+dir*distance;
                bool ok=!world.blocked(t.p,{projectedWidth(v,v.roll),Length},t.yaw,lift(v,v.roll)*2)&&
                        world.ray(origin+vec3(0,.6f,0),t.p+vec3(0,.6f,0),.2f)>.999f;
                if(ok){
                    ok=false;
                    for(float target:targets)if(pathClear(v.roll,target)){ok=true;break;}
                }
                t.p=origin;
                if(ok){v.nudge=dir*distance;v.nudgeTime=.45f;moved=true;break;}
            }
            if(moved)break;
        }
        v.unflipHold=moved?.0f:.2f;
        if(!moved)v.rockBlocked=true;
    }
    v.rockTimer+=dt;
    v.rock=std::max(0.f,v.rock-dt*(driving()?.13f:.6f));
    // Rocking it back: alternating strokes of the steering (or throttle / brake) rock the
    // shell. Only when (almost) stopped: a car sliding on its roof cannot be rocked upright.
    const int steerStroke=in.steer>.56f?1:in.steer<-.56f?-1:0;
    const int pedalStroke=in.throttle>.56f?1:(in.throttle<-.56f||in.brake)?-1:0;
    const int stroke=steerStroke!=0?steerStroke:pedalStroke;
    const bool slow=std::abs(v.speed)<2.5f&&std::abs(v.slide)<2.5f;
    if(driving()&&slow&&std::abs(v.rockRest)>.4f&&stroke!=0&&stroke!=v.rockStroke&&
       (v.rockStroke==0||v.rockTimer>.115f)){
        const bool rhythmic=v.rockStroke!=0&&v.rockTimer<.88f;
        v.rock=rhythmic?std::min(1.f,v.rock+.28f):std::max(v.rock,.16f);
        v.rockTimer=0;v.rockStroke=stroke;v.rockBlocked=false;
        v.rollRate+=float(stroke)*(2.3f+v.rock*4.f);
        if(v.rock>=.99f){
            const bool onRoof=std::abs(v.rockRest)>2.6f;
            const float target=onRoof&&float(stroke)*v.rockRest>0?std::copysign(2*PI,v.rockRest):0.f;
            if(pathClear(v.roll,target)){startRighting(target,false);return;}
            v.rock=.56f;v.rockBlocked=true;
        }
    }
    // The rocking spring around the resting angle. Past +-0.31 rad it is stiffer instead of a
    // hard stop (the old clamp made the shell jitter against it), and it settles fully at rest.
    const float error=v.roll-v.rockRest;
    const float stiffness=std::abs(error)>.31f?150.f:64.f;
    v.rollRate+=(-stiffness*error-(std::abs(error)>.31f?16.f:7.1f)*v.rollRate)*dt;
    if(std::abs(error)>.31f&&error*v.rollRate>0)v.rollRate*=std::exp(-12.f*dt);
    float next=v.roll+v.rollRate*dt;
    if(std::abs(next-v.rockRest)>.45f)next=v.rockRest+std::copysign(.45f,next-v.rockRest),v.rollRate*=.3f;
    if(obstruction(next))v.rollRate=0;   // resting against something: stop, don't bounce
    else v.roll=next;
    if(std::abs(v.roll-v.rockRest)<.0025f&&std::abs(v.rollRate)<.03f&&(v.rockStroke==0||v.rockTimer>.9f)){v.roll=v.rockRest;v.rollRate=0;}
}
}
