#include "sim.hpp"
#include "vehicle_body.hpp"
#include <algorithm>
#include <cmath>

namespace ax {
bool lostPart(const Vehicle& vehicle,Part part){
    return (vehicle.lostParts&static_cast<std::uint32_t>(part))!=0;
}
Part wheelPart(size_t wheel){
    constexpr Part parts[]{Part::FrontLeftWheel,Part::RearLeftWheel,Part::FrontRightWheel,Part::RearRightWheel};
    return parts[wheel];
}

void Game::losePart(Vehicle& vehicle,const Transform& pose,Part part,vec3 velocity,vec3 normal,float severity){
    if(lostPart(vehicle,part))return;
    vehicle.lostParts|=static_cast<std::uint32_t>(part);
    ++telemetry.partsLost;
    const vec3 f=forward(pose.yaw),r(-f.z,0,f.x);
    const auto chassis=chassisPose(glm::rotate(glm::translate(mat4(1),pose.p),-pose.yaw,vec3(0,1,0)),vehicle,vehicle.roll,1.f);
    const auto shell=shellPose(chassis,vehicle);
    // 1.6.1 v2: lamps shatter into glass and plastic chips; nothing big comes off.
    const bool lamp=part==Part::FrontLeftLamp||part==Part::FrontRightLamp||part==Part::RearLeftLamp||part==Part::RearRightLamp;
    if(lamp){
        const bool front=part==Part::FrontLeftLamp||part==Part::FrontRightLamp;
        const vec3 at=shell*vec4(bodyPiece(vehicle,part).center,1.f);
        std::uint32_t seed=std::uint32_t(nextDebris+31)*2246822519u;
        auto random=[&](){seed=seed*1664525u+1013904223u;return float(seed>>8)/16777216.f;};
        for(int i=0;i<9;++i){
            auto& chip=debris[nextDebris++%debris.size()];
            chip={};
            chip.p=chip.prev=at;
            chip.vel=velocity*.3f+normal*(1.2f+2.5f*random())+vec3(random()-.5f,.8f+random()*1.6f,random()-.5f)*2.f;
            chip.life=.8f+random()*.9f;chip.spin=6.f+random()*12.f;
            chip.size=vec3(.05f+.05f*random(),.012f,.04f+.04f*random());
            chip.color=front?vec3(.80f,.84f,.78f):vec3(.65f,.05f,.03f);chip.material=GlassChip;
        }
        glassPosition=at;++glassSerial;
        return;
    }
    const bool mirror=part==Part::LeftMirror||part==Part::RightMirror;
    const bool door=part==Part::LeftDoor||part==Part::RightDoor;
    const bool bumper=part==Part::FrontBumper||part==Part::RearBumper;
    const bool wheel=isWheelPiece(part);
    const bool hood=part==Part::Hood;
    const bool fender=part==Part::FrontLeftFender||part==Part::FrontRightFender;
    const auto piece=bodyPiece(vehicle,part);
    if(door){vehicle.doorGone=true;vehicle.detachedSide=piece.center.x<0?-1.f:1.f;}
    if(hood)vehicle.hoodGone=true;
    auto& panel=panels[nextPanel++%panels.size()];
    panel={};
    const auto& basis=wheel?chassis:shell;
    panel.part=part;
    panel.p=panel.prev=basis*vec4(piece.center,1.f);
    panel.orientation=panel.previousOrientation=glm::normalize(glm::quat_cast(glm::mat3(basis))*piece.rotation);
    panel.size=piece.size;
    panel.mass=wheel?24.f:door?22.f:mirror?1.2f:bumper?8.f:fender?5.f:hood?13.f:11.f;
    panel.material=wheel?Rubber:bumper?Metal:Paint;
    panel.color=wheel?vec3(.045f,.051f,.056f):vehicle.color*(bumper?.8f:1.f);
    panel.active=true;
    const vec3 arm=panel.p-(pose.p+vec3(0,.55f,0));
    const vec3 yawVelocity(0,-vehicle.steeringYaw-vehicle.yawRate,0);
    const vec3 angular=yawVelocity+f*vehicle.rollRate;
    const vec3 away=glm::normalize(vec3(arm.x,.25f,arm.z));
    panel.velocity=velocity*.67f+glm::cross(angular,arm)+normal*(.9f+severity*1.7f)+
        away*(1.f+severity*2.6f)+vec3(0,.65f+severity*(hood?3.8f:2.2f),0);
    const float handed=piece.center.x<0?-1.f:1.f;
    const vec3 spin=wheel?r*(std::clamp(vehicle.speed/(panel.size.y*.5f),-34.f,34.f)+vehicle.wheelSpin*6.f):
        glm::cross(away,normal+vec3(0,1,0))*(handed*(2.f+severity*5.f));
    panel.angular=angular+spin;
}

void Game::damageBody(Vehicle& vehicle,const Transform& pose,vec3 velocity,vec3 normal,vec3 contact,float closing){
    if(closing<1.45f)return;
    const vec3 f=forward(pose.yaw),r(-f.z,0,f.x);
    const float flank=glm::dot(normal,r),fore=glm::dot(normal,f);
    const float x=glm::dot(contact-pose.p,r),z=glm::dot(contact-pose.p,f);
    const bool side=std::abs(flank)>.63f;
    const bool front=side?z>0.f:fore<0.f;
    const bool left=side?flank>0.f:x<0.f;
    const size_t zone=side?(left?2u:3u):(front?0u:1u);
    const float severity=std::clamp(closing/39.f,.06f,1.f);
    vehicle.damage=std::min(1.f,vehicle.damage+closing/72.f);
    // 1.6.1 v2: structural health. One crash, however hard, costs at most about 60: it takes
    // a second big hit (or a lot of small ones) to set a car on fire.
    if(!vehicle.burnt){
        const float loss=std::min(62.f,closing*closing*.05f+closing*.4f);
        vehicle.health=std::max(isBoat(vehicle)?1.f:0.f,vehicle.health-loss);
    }
    auto& dent=vehicle.dents[zone];
    dent=std::min(1.f,dent+closing/46.f);
    vehicle.wobble=std::min(1.65f,vehicle.wobble+.14f+closing*.038f);
    vehicle.heaveRate+=std::min(1.0f,closing*.023f);
    if(isBoat(vehicle))return;
    // Lamps go first: anything above a parking bump on that corner (both on a square hit).
    if(!side&&closing>=5.f){
        const bool both=std::abs(x)<.42f;
        if(front){
            if(both||x<0)losePart(vehicle,pose,Part::FrontLeftLamp,velocity,normal,severity);
            if(both||x>0)losePart(vehicle,pose,Part::FrontRightLamp,velocity,normal,severity);
        }else{
            if(both||x<0)losePart(vehicle,pose,Part::RearLeftLamp,velocity,normal,severity);
            if(both||x>0)losePart(vehicle,pose,Part::RearRightLamp,velocity,normal,severity);
        }
    }else if(side&&closing>=8.f&&std::abs(z)>1.55f){
        // A side swipe at the very end of the car takes that corner's lamp with it.
        const Part lamp=z>0?(left?Part::FrontLeftLamp:Part::FrontRightLamp):(left?Part::RearLeftLamp:Part::RearRightLamp);
        losePart(vehicle,pose,lamp,velocity,normal,severity);
    }
    // Mirrors stick out: a side impact near the front doors, or a corner hit, knocks them off.
    if((side&&closing>=6.f&&z>-.9f)||(!side&&front&&std::abs(x)>.62f&&closing>=11.f))
        losePart(vehicle,pose,left?Part::LeftMirror:Part::RightMirror,velocity,normal,severity);
    if(!side&&(closing>12.5f||dent>.62f))
        losePart(vehicle,pose,front?Part::FrontBumper:Part::RearBumper,velocity,normal,severity);
    if(front&&!side&&(closing>=19.f||(dent>.85f&&closing>=9.f)))
        losePart(vehicle,pose,Part::Hood,velocity,normal,severity);
    if(!front&&!side&&(closing>=14.f||(dent>.66f&&closing>=6.f)))
        losePart(vehicle,pose,Part::Trunk,velocity,normal,severity);
    if(side&&(closing>=14.f||dent>.70f))
        losePart(vehicle,pose,left?Part::LeftDoor:Part::RightDoor,velocity,normal,severity);
    if(front&&((side&&closing>=18.f&&z>.65f)||(!side&&closing>=22.f&&std::abs(x)>.43f)||closing>=32.f)){
        if(left||std::abs(x)<.43f)losePart(vehicle,pose,Part::FrontLeftFender,velocity,normal,severity);
        if(!left||std::abs(x)<.43f)losePart(vehicle,pose,Part::FrontRightFender,velocity,normal,severity);
    }
    const bool atWheel=std::abs(z)>vehicleSpec(vehicle.model).wheelbase*.20f;
    if((side&&atWheel&&closing>=22.f)||(!side&&std::abs(x)>.55f&&closing>=27.f)||closing>=36.f){
        const size_t wheel=(left?0u:2u)+(front?0u:1u);
        losePart(vehicle,pose,wheelPart(wheel),velocity,normal,severity);
    }
}
}
