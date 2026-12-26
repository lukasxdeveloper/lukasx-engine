// LukasX Engine 1.6.1 v2 - health, death and coming back.
//
// Punches, being run over, fire, hard landings, explosions and heavy crashes take health. A
// pedestrian at zero dies: the body stays limp where it fell and is cleared away later, out
// of sight. The player at zero loses control, the screen slowly goes black and they wake up
// at the hospital door with full health. An arrest uses the same fade and ends at the police
// station.
#include "sim.hpp"
#include <algorithm>
#include <cmath>

namespace ax {
namespace {
constexpr float DeathFadeIn=3.6f;      // s for the screen to go fully black after dying
constexpr float DeathRespawn=4.2f;     // s after dying when the player is back at the hospital
constexpr float ArrestFadeIn=1.4f;
constexpr float ArrestRespawn=2.0f;
constexpr float FadeOut=1.2f;          // s to fade back in after the respawn
constexpr float BannerHold=2.6f;       // the message stays a little after the fade
}

float Game::fade()const{
    const float t=fadeTimer;
    if(fadeKind==Fade::Dying){
        if(t<DeathFadeIn){const float x=t/DeathFadeIn;return x*x*(3.f-2.f*x);}
        if(t<DeathRespawn)return 1.f;
        return std::clamp(1.f-(t-DeathRespawn)/FadeOut,0.f,1.f);
    }
    if(fadeKind==Fade::Arrest){
        if(t<ArrestFadeIn)return t/ArrestFadeIn;
        if(t<ArrestRespawn)return 1.f;
        return std::clamp(1.f-(t-ArrestRespawn)/FadeOut,0.f,1.f);
    }
    return 0.f;
}

void Game::hurtPlayer(float amount,vec3,bool continuous){
    if(fadeKind==Fade::Dying||amount<=0)return;
    auto& p=ecs.get<Ped>(player);
    p.health=std::max(0.f,p.health-amount);
    if(continuous)p.hurtFlash=std::max(p.hurtFlash,.18f);
    else p.hurtFlash=std::min(1.f,p.hurtFlash+.35f+amount/60.f);
    if(p.health<=0)killPlayer();
}

void Game::killPlayer(){
    if(fadeKind==Fade::Dying)return;
    auto& p=ecs.get<Ped>(player);auto& pt=ecs.get<Transform>(player);
    p.health=0;p.cuffed=0;p.shove=p.punch=0;
    ++telemetry.playerDeaths;
    fadeKind=Fade::Dying;fadeTimer=0;banner=Fade::Dying;bannerTimer=0;
    cuffLock=false;
    climb.reset();roofRide.reset();
    if(!p.seated){
        // Collapse where they stand if nothing threw them already.
        if(!playerFall){
            auto& fall=playerFall.emplace();fall.yaw=pt.yaw;
            fall.rig.activate(pt.p,pt.yaw,p.velocity,-forward(pt.yaw)*1.1f+vec3(0,.4f,0),pt.p+vec3(0,1.3f,0),.18f);
        }
        playerFall->dead=true;
        p.velocity={};p.up=0;
    }
    // Slumped at the wheel (seated) the car just rolls to a stop: there is no input any more.
    for(size_t slot=0;slot<officers.size();++slot)
        if(officers[slot].state!=OfficerState::None){officers[slot]={};crowd.release(slot);}
}

bool Game::hurtWalker(size_t slot,float amount){
    if(slot>=Crowd::Capacity)return false;
    const auto& w=crowd.walkers()[slot];
    if(!w.active||w.dead)return false;
    if(amount>.5f)showHealthBar(slot);
    if(!crowd.hurt(slot,amount))return false;
    showHealthBar(slot,true);   // 1.6.1 v3: an empty bar for a moment, then it fades
    ++telemetry.deaths;
    if(!falls[slot]){
        auto& fall=falls[slot].emplace();fall.yaw=w.yaw;
        fall.rig.activate(w.p,w.yaw,w.velocity,-forward(w.yaw)*1.f+vec3(0,.4f,0),w.p+vec3(0,1.3f,0),.18f);
    }
    falls[slot]->dead=true;
    falls[slot]->recover=-1;
    if(grudges[slot].state!=GrudgeState::None)grudges[slot]={};
    if(officers[slot].state!=OfficerState::None)officers[slot]={};
    return true;
}

void Game::setOfficer(size_t slot,bool officer){crowd.setOfficer(slot,officer);}

void Game::hurtByFall(Fall& f,size_t slot,float dt){
    const float speed=glm::length(f.rig.velocity());
    const float drop=f.lastSpeed-speed;
    f.lastSpeed=speed;
    f.hurtCooldown=std::max(0.f,f.hurtCooldown-dt);
    if(f.dead||f.rig.elapsed<.12f||f.hurtCooldown>0)return;
    // Losing this much speed within one step is a body slamming into the ground or a wall.
    const bool me=slot>=Crowd::Capacity;
    const float threshold=me?9.5f:9.f;
    if(drop<threshold)return;
    f.hurtCooldown=.45f;
    const float amount=std::min(me?24.f:45.f,(drop-threshold)*6.f+4.f);
    if(me)hurtPlayer(amount,f.rig.pelvis());
    else hurtWalker(slot,amount);
}

void Game::respawnPlayer(vec3 at,float yaw){
    playerFall.reset();climb.reset();roofRide.reset();
    auto& p=ecs.get<Ped>(player);auto& pt=ecs.get<Transform>(player);
    if(p.seated&&thief<0){
        // Leave the car where it is; the player is taken away from it.
        p.seated=false;
    }
    p={};
    vec3 feet=at;feet.y=world.ground(at);
    pt.p=pt.prev=feet;pt.yaw=pt.oldYaw=yaw;
    cuffLock=false;copDoor=0;
    surrendered=false;idle=0;gunpoint=0;copRage=0;shout=Shout::None;shoutTimer=0;
    for(size_t slot=0;slot<officers.size();++slot)
        if(officers[slot].state!=OfficerState::None){officers[slot]={};crowd.release(slot);}
    for(size_t slot=0;slot<grudges.size();++slot)
        if(grudges[slot].state!=GrudgeState::None&&grudges[slot].state!=GrudgeState::Driving){grudges[slot]={};crowd.release(slot);}
    // A fresh start: the police stop looking for you.
    wanted.stars=0;wanted.heat=0;wanted.bust=0;wanted.unseen=0;
    for(auto& cop:cops)if(cop.active)cop.state=CopState::Leave;
}

void Game::updateFade(float dt){
    auto& p=ecs.get<Ped>(player);
    p.hurtFlash=std::max(0.f,p.hurtFlash-dt*1.6f);
    if(bannerTimer>0)bannerTimer=std::max(0.f,bannerTimer-dt);
    if(fadeKind==Fade::None)return;
    const float before=fadeTimer;
    fadeTimer+=dt;
    const bool dying=fadeKind==Fade::Dying;
    const float respawnAt=dying?DeathRespawn:ArrestRespawn;
    if(before<respawnAt&&fadeTimer>=respawnAt){
        if(dying)respawnPlayer(HospitalDoor,DoorYaw);
        else{
            respawnPlayer(StationDoor,DoorYaw);
            wanted.busted=true;wanted.notice=4.f;
            ++telemetry.busts;++telemetry.arrests;
        }
    }
    if(fadeTimer>=respawnAt+FadeOut){
        fadeKind=Fade::None;fadeTimer=0;bannerTimer=BannerHold;
    }
}

void Game::updateHealth(float dt){
    updateFade(dt);
    // Slow regeneration while nothing is going on, up to a point: enough to walk off a
    // scuffle, not enough to shrug off a crash.
    auto& p=ecs.get<Ped>(player);
    constexpr float recoveryCeiling=Ped::MaxHealth*.6f;
    if(fadeKind==Fade::None&&p.health>0&&p.health<recoveryCeiling&&p.hurtFlash<=0&&p.fireExposure<.02f&&!down())
        p.health=std::min(recoveryCeiling,p.health+dt*1.2f);
}
}
