#include "sim.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace ax {
namespace {
constexpr float HalfTrack=.85f, WheelRadius=.34f;
vec3 rightOf(vec3 forward){return {-forward.z,0,forward.x};}
void setVelocity(const Transform& pose,Vehicle& vehicle,vec3 velocity){
    const vec3 f=forward(pose.yaw);
    vehicle.speed=glm::dot(velocity,f);
    vehicle.slide=-glm::dot(velocity,rightOf(f));
}
void spring(float& value,float& rate,float target,float stiffness,float damping,float dt){
    rate+=(stiffness*(target-value)-damping*rate)*dt;
    value+=rate*dt;
}
}

vec3 vehicleVelocity(const Transform& pose,const Vehicle& vehicle){
    const vec3 f=forward(pose.yaw);
    return f*vehicle.speed-rightOf(f)*vehicle.slide;
}

float World::wheelSurface(vec3 anchor,float maxDrop)const{
    const float base=ground(anchor);
    const float low=anchor.y-maxDrop;
    float height=base>=low&&base<=anchor.y?base:-std::numeric_limits<float>::infinity();
    nearby({anchor.x-.03f,anchor.z-.03f},{anchor.x+.03f,anchor.z+.03f},[&](const Bounds& b){
        if(anchor.x>=b.lo.x&&anchor.x<=b.hi.x&&anchor.z>=b.lo.z&&anchor.z<=b.hi.z&&
           b.hi.y<=anchor.y&&b.hi.y>=low)height=std::max(height,b.hi.y);
    });
    return height;
}

void followTerrain(const World& world,Transform& pose,Vehicle& vehicle,float dt){
    const float settle=1.f-std::exp(-10.f*dt);
    const bool wild=wildBiome(biomeAt(pose.p));
    if(isBoat(vehicle)||vehicle.immersion>0.f||vehicle.verticalSpeed!=0.f||(!wild&&pose.p.y<=0.f)||coastAt(pose.p)!=Coast::Land){
        vehicle.slopePitch=glm::mix(vehicle.slopePitch,0.f,settle);
        vehicle.slopeRoll=glm::mix(vehicle.slopeRoll,0.f,settle);
        vehicle.fallSpeed=0;
        return;
    }
    const auto& spec=vehicleSpec(vehicle.model);
    const vec3 f=forward(pose.yaw),r=rightOf(f);
    const float halfBase=spec.wheelbase*.5f;
    auto height=[&](vec3 p){return wildBiome(biomeAt(p))?world.ground(p):0.f;};
    const float front=height(pose.p+f*halfBase),rear=height(pose.p-f*halfBase);
    const float right=height(pose.p+r*HalfTrack),left=height(pose.p-r*HalfTrack);
    const float target=std::max(.25f*(front+rear+right+left),height(pose.p)-.05f);
    if(target>=pose.p.y-.02f){
        pose.p.y=target;vehicle.fallSpeed=0;
    }else{
        // Over a crest or a drop the car falls back down instead of being glued to the ground.
        vehicle.fallSpeed+=9.81f*dt;
        pose.p.y=std::max(target,pose.p.y-vehicle.fallSpeed*dt);
        if(pose.p.y<=target)vehicle.fallSpeed=0;
    }
    if(!wild&&pose.p.y<.002f)pose.p.y=0;
    const float pitch=std::atan((front-rear)/(2.f*halfBase));
    const float roll=std::atan((right-left)/(2.f*HalfTrack));
    // The body follows the ground with a little lag (tyres and springs), without overshoot.
    const float follow=1.f-std::exp(-14.f*dt);
    vehicle.slopePitch=glm::mix(vehicle.slopePitch,std::clamp(pitch,-.75f,.75f),follow);
    vehicle.slopeRoll=glm::mix(vehicle.slopeRoll,std::clamp(roll,-.6f,.6f),follow);
}

void updateSuspension(const World& world,const Transform& pose,Vehicle& vehicle,float acceleration,float turnRate,float dt){
    vehicle.oldHeave=vehicle.heave;
    const auto& spec=vehicleSpec(vehicle.model);
    const vec3 f=forward(pose.yaw),r=rightOf(f);
    const float halfBase=spec.wheelbase*.5f;
    std::array<float,4> surface{};
    float sum=0,fore=0,side=0;
    int contacts=0;
    size_t wheel=0;
    const bool inverted=overturned(vehicle)||isBoat(vehicle);
    for(float x:{-HalfTrack,HalfTrack})for(float z:{-halfBase,halfBase}){
        const float pitch=vehicle.dive*.46f*z,roll=vehicle.bank*.44f*x;
        // 1.6.1 v4: on a slope the wheels sit on the slope plane; the suspension only sees bumps.
        const float plane=-z*std::tan(vehicle.slopePitch)+x*std::tan(vehicle.slopeRoll);
        const vec3 anchor=pose.p+r*x-f*z+vec3(0,.59f+vehicle.heave-pitch+roll+plane,0);
        const float hit=inverted?std::numeric_limits<float>::lowest():world.wheelSurface(anchor,.89f);
        const bool grounded=std::isfinite(hit)&&!inverted&&!lostPart(vehicle,wheelPart(wheel));
        const float tyreSag=flatTyre(vehicle,wheel)?.075f:0.f;
        const float relative=grounded?hit-pose.p.y-plane-tyreSag:0.f;
        surface[wheel++]=grounded?relative:vehicle.heave-.20f;
        if(grounded){sum+=relative;fore+=(z<0?1.f:-1.f)*relative;side+=(x>0?1.f:-1.f)*relative;++contacts;}
    }
    const float weight=vehicleMass(vehicle)/1500.f;
    const float stiffness=108.f/std::sqrt(weight);
    const float sag=spec.payloadMax>0?.075f*vehicle.payload/spec.payloadMax:0.f;
    const float ride=contacts?std::clamp(sum/float(contacts)-sag,-.13f,.25f):0.f;
    spring(vehicle.heave,vehicle.heaveRate,ride,stiffness,15.f,dt);
    vehicle.heave=std::clamp(vehicle.heave,-.14f,.29f);
    const float terrainPitch=contacts==4?fore/(4.f*halfBase):0.f;
    const float terrainRoll=contacts==4?side/(4.f*HalfTrack):0.f;
    const bool boat=isBoat(vehicle);
    const float bow=boat?.11f*glm::smoothstep(3.f,13.f,std::abs(vehicle.speed)):0.f;
    const float pitchGoal=std::clamp(acceleration*.012f+terrainPitch+bow,-.18f,.23f);
    const float rollGoal=std::clamp((boat?-.9f:1.f)*turnRate*vehicle.speed*.018f*(1.f+sag*4.f)+terrainRoll,-.24f,.24f);
    spring(vehicle.dive,vehicle.diveRate,pitchGoal,stiffness,14.f,dt);
    spring(vehicle.bank,vehicle.bankRate,rollGoal,stiffness,13.f,dt);
    vehicle.dive=std::clamp(vehicle.dive,-.39f,.39f);
    vehicle.bank=std::clamp(vehicle.bank,-.46f,.46f);
    wheel=0;
    for(float x:{-HalfTrack,HalfTrack})for(float z:{-halfBase,halfBase}){
        const float target=std::clamp(surface[wheel]-vehicle.heave+vehicle.dive*z*.42f-vehicle.bank*x*.45f,-.23f,.22f);
        spring(vehicle.wheelTravel[wheel],vehicle.wheelRate[wheel],target,157.f,19.f,dt);
        vehicle.wheelTravel[wheel]=std::clamp(vehicle.wheelTravel[wheel],-.24f,.23f);
        ++wheel;
    }
    vehicle.grip=boat?1.f:glm::mix(vehicle.grip,float(contacts)*.25f,1.f-std::exp(-15.f*dt));
    const int wheels=int(lostPart(vehicle,Part::FrontLeftWheel))+int(lostPart(vehicle,Part::FrontRightWheel))+
        int(lostPart(vehicle,Part::RearLeftWheel))+int(lostPart(vehicle,Part::RearRightWheel));
    const float rough=std::abs(vehicle.wheelRate[0]-vehicle.wheelRate[3])*.095f;
    const int flats=int(flatTyre(vehicle,0))+int(flatTyre(vehicle,1))+int(flatTyre(vehicle,2))+int(flatTyre(vehicle,3));
    const float shake=std::min(1.15f,(float(wheels)*.23f+float(flats)*.19f+vehicle.damage*.25f)*std::abs(vehicle.speed)*.085f+rough);
    vehicle.wobble=glm::mix(vehicle.wobble,shake,1.f-std::exp(-2.8f*dt));
    vehicle.wobblePhase=std::fmod(vehicle.wobblePhase+(13.f+std::abs(vehicle.speed)*.38f)*dt,1000.f);
    vehicle.wheel=std::remainder(vehicle.wheel+vehicle.speed/WheelRadius*dt,2*PI);
}

void solveChassisImpact(const Transform& a,Vehicle& first,const Transform& b,Vehicle& second,const World::Contact& contact){
    const float invA=1.f/vehicleMass(first),invB=1.f/vehicleMass(second);
    const float ia=12.f*invA/(1.9f*1.9f+4.3f*4.3f);
    const float ib=12.f*invB/(1.9f*1.9f+4.3f*4.3f);
    vec3 va=vehicleVelocity(a,first),vb=vehicleVelocity(b,second);
    const vec3 ra=contact.point-a.p,rb=contact.point-b.p;
    auto relative=[&](){
        return va-vb+glm::cross(vec3(0,-first.yawRate,0),ra)-glm::cross(vec3(0,-second.yawRate,0),rb);
    };
    auto effective=[&](vec3 axis){
        const float la=glm::cross(ra,axis).y,lb=glm::cross(rb,axis).y;
        return invA+invB+la*la*ia+lb*lb*ib;
    };
    auto apply=[&](vec3 impulse){
        va+=impulse*invA;vb-=impulse*invB;
        first.yawRate-=glm::cross(ra,impulse).y*ia;
        second.yawRate+=glm::cross(rb,impulse).y*ib;
    };
    const vec3 normal=contact.normal;
    const float closing=-glm::dot(relative(),normal);
    if(closing<=.04f)return;
    const float normalImpulse=1.12f*closing/effective(normal);
    apply(normal*normalImpulse);
    const vec3 tangent(-normal.z,0,normal.x);
    const float friction=std::clamp(-glm::dot(relative(),tangent)/effective(tangent),-.37f*normalImpulse,.37f*normalImpulse);
    apply(tangent*friction);
    setVelocity(a,first,va);setVelocity(b,second,vb);
    second.pushedFor=std::max(second.pushedFor,std::clamp(.48f+closing*.046f,.5f,1.65f));
    const vec3 f=forward(b.yaw);
    second.diveRate+=std::clamp(glm::dot(normal,f)*closing*.11f,-4.f,4.f);
    second.bankRate-=std::clamp(glm::dot(normal,rightOf(f))*closing*.17f,-5.f,5.f);
}
}
