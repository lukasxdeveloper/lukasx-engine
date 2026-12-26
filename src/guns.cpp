// LukasX Engine 1.6.1 v3 - armed police, surrender, punches and NPC health bars.
//
// Officers who come for you on foot now draw a pistol, stop at a few metres and keep you at
// gunpoint (arrest.cpp). Stand still for a moment and you go down on your knees with your hands
// up: the officer walks over and cuffs you. Keep moving and they shout first ("PARADO!",
// "MAOS PRA CIMA!"), then open fire: one shot about every second, with a muzzle flash, a tracer
// and a bang. Far away or running, they miss more. They never fire with anybody else near the
// line of fire, nor through a wall.
//
// You can fight back: punch (left mouse / X on the controller) or shove. Every hit costs the
// officer health; enough of them knock him out, and at zero he dies. Hitting an officer is a
// crime the police take personally: for a while they skip the warnings.
#include "sim.hpp"
#include "vehicle_body.hpp"
#include <algorithm>
#include <cmath>

namespace ax {
namespace {
constexpr float PunchReach=1.45f;     // m from the player's feet
constexpr float PunchCone=.42f;       // cos of the widest angle off the player's facing
constexpr float PunchDamage=17.f;
constexpr float KnockoutHealth=36.f;  // a punch at or below this knocks a person out
constexpr float PistolDamage=15.f;
constexpr float HealthBarTime=4.5f;
float hash01(std::uint32_t h){h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;return float(h>>8)/16777216.f;}
// Distance from point c to the segment a-b, and how far along it (0..1) the closest point is.
float segmentDistance(vec3 a,vec3 b,vec3 c,float& along){
    const vec3 ab=b-a;
    const float l=glm::dot(ab,ab);
    along=l>1e-6f?std::clamp(glm::dot(c-a,ab)/l,0.f,1.f):0.f;
    return glm::length(a+ab*along-c);
}

// Intersect a shot segment with the wheel's local cylinder. X is its axle.
float tyreIntersection(vec3 origin,vec3 end,const BodyPiece& wheel){
    const vec3 d=end-origin;
    const float a=d.y*d.y+d.z*d.z;
    const float b=origin.y*d.y+origin.z*d.z;
    const float r=wheel.size.y*.5f;
    const float c=origin.y*origin.y+origin.z*origin.z-r*r;
    const float halfWidth=wheel.size.x*.5f;
    float enter=0.f,exit=1.f;
    if(std::abs(d.x)<1e-6f){if(std::abs(origin.x)>halfWidth)return 1.f;}
    else{
        const float first=(-halfWidth-origin.x)/d.x,last=(halfWidth-origin.x)/d.x;
        enter=std::max(enter,std::min(first,last));exit=std::min(exit,std::max(first,last));
    }
    if(a<1e-6f){if(c>0.f)return 1.f;}
    else{
        const float discriminant=b*b-a*c;
        if(discriminant<0.f)return 1.f;
        const float root=std::sqrt(discriminant);
        enter=std::max(enter,(-b-root)/a);exit=std::min(exit,(-b+root)/a);
    }
    return enter<=exit?enter:1.f;
}
}

bool Game::aimedAt()const{
    for(size_t i=0;i<officers.size();++i)if(officers[i].state==OfficerState::Respond&&officers[i].aim>.6f)return true;
    return false;
}

int Game::punchTarget()const{
    if(driving()||down()||climbing())return -1;
    const auto& pt=ecs.get<Transform>(player);
    if(ecs.get<Ped>(player).swimming)return -1;
    const vec3 facing=forward(pt.yaw);
    int best=-1;float score=1e9f;
    for(size_t i=0;i<Crowd::Capacity;++i){
        const auto& w=crowd.walkers()[i];
        if(!w.active||w.down||w.riding||w.dead||falls[i])continue;
        if(std::abs(w.p.y-pt.p.y)>.9f)continue;
        vec3 d=w.p-pt.p;d.y=0;
        const float distance=glm::length(d);
        if(distance>PunchReach||distance<.05f)continue;
        const float along=glm::dot(d/distance,facing);
        if(along<PunchCone)continue;
        if(world.ray(pt.p+vec3(0,1.3f,0),w.p+vec3(0,1.3f,0),.05f)<.999f)continue;
        const float value=distance-along*.6f;
        if(value<score){score=value;best=int(i);}
    }
    return best;
}

void Game::punchWalker(size_t slot){
    const auto& w=crowd.walkers()[slot];
    auto& pt=ecs.get<Transform>(player);auto& p=ecs.get<Ped>(player);
    vec3 d=w.p-pt.p;d.y=0;
    const vec3 dir=glm::length(d)>.01f?glm::normalize(d):forward(pt.yaw);
    pt.yaw=std::atan2(dir.x,-dir.z);
    p.leanVel+=1.6f;
    ++telemetry.playerPunches;
    melee(w.p+vec3(0,1.45f,0),.42f);
    const vec3 at=w.p;
    const bool officer=w.officer;
    const float before=w.health;
    // The crime first, while the officer is still standing there to see it.
    commitCrime(officer?Crime::HitPolice:Crime::Assault,at);
    if(officer){
        ++telemetry.copsHit;
        auto& o=officers[slot];
        if(o.state==OfficerState::None){o={};o.state=OfficerState::Respond;o.walker=w.id;}
    }
    const bool killed=hurtWalker(slot,PunchDamage);
    if(killed){
        if(officer)++telemetry.copsKilled;
        return;
    }
    crowd.alert(at,.32f);
    if(before-PunchDamage<=KnockoutHealth){
        // Knocked out: they go down like a shoved person, only from the head.
        auto& fall=falls[slot].emplace();fall.yaw=w.yaw;
        const vec3 push=dir*3.6f+vec3(0,.9f,0)+p.velocity*.35f;
        fall.rig.activate(w.p,w.yaw,w.velocity,push,w.p+vec3(0,1.55f,0)-dir*.1f,.20f);
        crowd.knockDown(slot);
        ++telemetry.knockouts;
        if(officer)++telemetry.copsKnockedOut;
        if(!officer)provoke(slot);
    }else{
        crowd.setPunch(slot,0);
        if(!officer&&w.hothead)provoke(slot);
    }
}

bool Game::fireAt(size_t slot,vec3 target,float playerSpeed){
    const auto& w=crowd.walkers()[slot];
    auto& o=officers[slot];
    vec3 aim=target-w.p;aim.y=0;
    const float distance=glm::length(aim);
    if(distance<.3f)return false;
    aim/=distance;
    const vec3 muzzle=w.p+vec3(0,1.40f,0)+aim*.62f+vec3(-aim.z,0,aim.x)*.12f;
    // Never through a wall, never with somebody else close to the line of fire.
    if(world.ray(muzzle,target,.02f)<.999f)return false;
    for(size_t i=0;i<Crowd::Capacity;++i){
        if(i==slot)continue;
        const auto& other=crowd.walkers()[i];
        if(!other.active||other.riding)continue;
        const vec3 body=(falls[i]?falls[i]->rig.pelvis():other.p+vec3(0,1.f,0));
        float along=0;
        if(segmentDistance(muzzle,target+(target-muzzle)*.6f,body,along)<1.1f)return false;
    }
    if(driving())return false;
    auto& p=ecs.get<Ped>(player);
    // Hit chance: about 90% at 6 m standing still, 35% at 17 m sprinting, never below 15%.
    const float chance=std::clamp(1.05f-.022f*distance-.05f*playerSpeed,.15f,.9f);
    const float roll=hash01(w.id*747796405u+std::uint32_t(o.shots)*2891336453u+std::uint32_t(telemetry.shotsFired)*97u);
    const bool hit=roll<chance;
    ++o.shots;++telemetry.shotsFired;
    vec3 end=target;
    if(hit){
        ++telemetry.shotsHit;
        hurtPlayer(PistolDamage,w.p);
        p.recoil=std::max(p.recoil,.8f);p.velocity+=aim*.9f;
    }else{
        // A miss: the bullet passes beside you and flies on until it hits something.
        const vec3 side(-aim.z,0,aim.x);
        const float off=(hash01(std::uint32_t(telemetry.shotsFired)*2654435761u)-.5f)*2.f;
        const vec3 by=target+side*(std::copysign(.55f,off)+off*.6f)+vec3(0,(roll-.5f)*.8f,0);
        const vec3 far=muzzle+glm::normalize(by-muzzle)*(distance+28.f);
        end=glm::mix(muzzle,far,world.ray(muzzle,far,.01f));
    }
    auto& s=shots[nextShot++%shots.size()];
    s={muzzle,end,0.f,hit};
    ++shotSerial;shotPosition=muzzle;
    crowd.alert(muzzle,.75f);
    o.cooldown=1.05f+.35f*hash01(std::uint32_t(o.shots)*40503u+w.id);
    return true;
}

bool Game::fireAtTyre(size_t slot){
    const auto& officer=crowd.walkers()[slot];
    if(!officer.active||!officer.officer||officer.down||officer.dead||!driving())return false;
    auto& vehicle=ecs.get<Vehicle>(car);
    const auto& pose=ecs.get<Transform>(car);
    if(isBoat(vehicle)||overturned(vehicle)||vehicle.burnt)return false;
    const vec3 forwardAxis=forward(pose.yaw),right(-forwardAxis.z,0,forwardAxis.x);
    const vec3 shooter=officer.p-pose.p;
    const float distance=glm::length(vec2(shooter.x,shooter.z));
    const float lateral=glm::dot(shooter,right);
    if(distance<3.f||distance>24.f||std::abs(lateral)<1.25f)return false;
    const auto chassis=chassisPose(glm::rotate(glm::translate(mat4(1),pose.p),-pose.yaw,vec3(0,1,0)),vehicle,vehicle.roll,1.f);
    const auto invChassis=glm::inverse(chassis);
    const float side=std::copysign(1.f,lateral);
    size_t chosen=4;
    float best=1e9f;
    vec3 muzzle{},aimPoint{};
    for(size_t i=side<0?0u:2u;i<(side<0?2u:4u);++i){
        if(flatTyre(vehicle,i)||lostPart(vehicle,wheelPart(i)))continue;
        const auto wheel=bodyPiece(vehicle,wheelPart(i));
        const vec3 at=chassis*vec4(wheel.center+wheel.rotation*vec3(side*wheel.size.x*.43f,-.025f,0),1.f);
        vec3 facing=at-officer.p;facing.y=0;
        const float range=glm::length(facing);
        if(range<.01f||range>=best)continue;
        facing/=range;
        const vec3 start=officer.p+vec3(0,1.40f,0)+facing*.62f+vec3(-facing.z,0,facing.x)*.12f;
        if(world.ray(start,at,.018f)<.999f)continue;
        bool blocked=false;
        for(size_t j=0;j<Crowd::Capacity&&!blocked;++j){
            const auto& walker=crowd.walkers()[j];
            if(j==slot||!walker.active||walker.riding)continue;
            float along=0;
            const vec3 body=falls[j]?falls[j]->rig.pelvis():walker.p+vec3(0,.83f,0);
            blocked=segmentDistance(start,at,body,along)<.85f;
        }
        if(blocked)continue;
        chosen=i;best=range;muzzle=start;aimPoint=at;
    }
    if(chosen>=4)return false;
    auto& response=officers[slot];
    const auto seed=officer.id*747796405u+std::uint32_t(response.shots)*2891336453u+std::uint32_t(telemetry.shotsFired)*97u;
    const float spread=.09f+distance*.013f+std::abs(vehicle.speed)*.018f;
    const vec3 to=glm::normalize(aimPoint-muzzle);
    const vec3 aimSide=glm::normalize(glm::cross(to,vec3(0,1,0)));
    const vec3 deviation=spread*((hash01(seed)-.5f)*2.f*aimSide+(hash01(seed^0xa5ac137du)-.5f)*2.f*vec3(0,1,0));
    const vec3 far=muzzle+glm::normalize(aimPoint+deviation-muzzle)*(distance+4.f);
    const auto wheel=bodyPiece(vehicle,wheelPart(chosen));
    const auto local=[&](vec3 p){return glm::conjugate(wheel.rotation)*(vec3(invChassis*vec4(p,1.f))-wheel.center);};
    const float hit=tyreIntersection(local(muzzle),local(far),wheel);
    float obstruction=world.ray(muzzle,far,.01f);
    // The sampled shot must also be clear, including when spread makes it miss the tyre.
    for(size_t j=0;j<Crowd::Capacity;++j){
        const auto& walker=crowd.walkers()[j];
        if(j==slot||!walker.active||walker.riding)continue;
        float along=0;
        const vec3 body=falls[j]?falls[j]->rig.pelvis():walker.p+vec3(0,.83f,0);
        if(segmentDistance(muzzle,far,body,along)<.65f&&along<std::min(hit,obstruction))return false;
    }
    Traffic traffic{};
    const size_t count=trafficSnapshot(traffic);
    for(size_t j=1;j<count;++j){
        const auto& body=traffic[j];
        float along=0;
        const vec3 center=body.p+vec3(0,.55f,0);
        if(segmentDistance(muzzle,far,center,along)>2.7f)continue;
        const auto f=forward(body.yaw);
        const vec3 lateralAxis(-f.z,0,f.x);
        const auto local=[&](vec3 point){
            const vec3 delta=point-body.p;
            return vec3(glm::dot(delta,lateralAxis),delta.y,glm::dot(delta,f));
        };
        const vec3 start=local(muzzle),direction=local(far)-start;
        const vec3 low(-body.width,.10f,-2.12f),high(body.width,body.height,2.12f);
        float enter=0.f,exit=obstruction;
        for(int axis=0;axis<3&&enter<=exit;++axis){
            if(std::abs(direction[axis])<1e-6f){if(start[axis]<low[axis]||start[axis]>high[axis])exit=-1.f;continue;}
            const float a=(low[axis]-start[axis])/direction[axis],b=(high[axis]-start[axis])/direction[axis];
            enter=std::max(enter,std::min(a,b));exit=std::min(exit,std::max(a,b));
        }
        if(enter<=exit)obstruction=enter;
    }
    const bool burst=hit<obstruction;
    const vec3 end=glm::mix(muzzle,far,std::min(hit,obstruction));
    ++response.shots;++telemetry.shotsFired;
    if(burst){
        vehicle.burstTyres|=static_cast<std::uint8_t>(1u<<chosen);
        vehicle.wobble=std::min(1.35f,vehicle.wobble+.38f);
        ++telemetry.tyresBurst;
        fragments(end,side*right,.16f,ImpactKind::Vehicle);
    }
    shots[nextShot++%shots.size()]={muzzle,end,0.f,burst};
    ++shotSerial;shotPosition=muzzle;
    crowd.alert(muzzle,.75f);
    response.cooldown=1.15f+.45f*hash01(std::uint32_t(response.shots)*40503u+officer.id);
    return true;
}

void Game::updateGunfire(float dt){
    for(auto& s:shots)s.age+=dt;
    copRage=std::max(0.f,copRage-dt);
    shoutTimer=std::max(0.f,shoutTimer-dt);
    if(shoutTimer<=0)shout=Shout::None;
    for(size_t i=0;i<healthBars.size();++i)healthBars[i]=std::max(0.f,healthBars[i]-dt);
    auto& p=ecs.get<Ped>(player);
    p.surrender=surrendered||(p.surrender>0&&cuffLock)?std::min(1.f,p.surrender+dt*4.f):std::max(0.f,p.surrender-dt*3.f);
    p.punch=std::max(0.f,p.punch-dt/.30f);
    p.punchCooldown=std::max(0.f,p.punchCooldown-dt);
}

void Game::showHealthBar(size_t slot,bool died){
    if(slot>=healthBars.size())return;
    healthBars[slot]=died?std::min(1.3f,std::max(healthBars[slot],1.3f)):HealthBarTime;
}
}
