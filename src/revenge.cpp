// LukasX Engine 1.6.1 - shoving people and people who shove back.
//
// The player can shove whoever stands in front of them into a ragdoll. About a third of the
// city are hotheads (Walker::hothead): knock one down, by hand or with your car, and once
// they are back on their feet they come for you. On foot they throw punches; if you are at
// the wheel they open the driver's door, drag you out onto the street and drive off with it.
#include "sim.hpp"
#include <algorithm>
#include <cmath>

namespace ax {
namespace {
constexpr float ShoveReach=1.75f;     // m from the player's feet
constexpr float ShoveCone=.34f;       // cos of the widest angle off the player's facing (~70 deg)
constexpr float ShoveCooldown=.75f;
constexpr float PunchReach=1.08f;
constexpr float PunchWindup=.30f;
constexpr float RunSpeed=4.3f;        // a hothead runs at about jogging-sprint pace
constexpr float DoorReach=.55f;
constexpr float DoorTime=.55f;        // the door swings open while they grab the handle
constexpr float EnterTime=.65f;
vec3 rightOf(vec3 f){return {-f.z,0,f.x};}
float flat(vec3 a,vec3 b){return glm::length(vec2(a.x-b.x,a.z-b.z));}
float approachTo(float a,float b,float rate,float dt){return glm::mix(a,b,1-std::exp(-rate*dt));}
// Deterministic per person and per punch, so tests and replays behave the same.
bool hardPunch(std::uint32_t id,int hits){
    const std::uint32_t h=(id*2654435761u)^(std::uint32_t(hits)*40503u);
    return hits>=3||((h>>27)&7u)<2u;     // the third punch always lands hard; before that 1 in 4
}
}

int Game::shoveTarget()const{
    if(driving()||down()||climbing())return -1;
    const auto& pt=ecs.get<Transform>(player);
    if(ecs.get<Ped>(player).swimming)return -1;
    const vec3 facing=forward(pt.yaw);
    int best=-1;float score=1e9f;
    for(size_t i=0;i<Crowd::Capacity;++i){
        const auto& w=crowd.walkers()[i];
        if(!w.active||w.down||w.riding||falls[i])continue;
        if(std::abs(w.p.y-pt.p.y)>.9f)continue;
        vec3 d=w.p-pt.p;d.y=0;
        const float distance=glm::length(d);
        if(distance>ShoveReach||distance<.05f)continue;
        const float along=glm::dot(d/distance,facing);
        if(along<ShoveCone)continue;
        if(world.ray(pt.p+vec3(0,1.1f,0),w.p+vec3(0,1.1f,0),.05f)<.999f)continue;
        const float value=distance-along*.6f;
        if(value<score){score=value;best=int(i);}
    }
    return best;
}

bool Game::threatened()const{
    const vec3 me=ecs.get<Transform>(player).p;
    for(size_t i=0;i<grudges.size();++i){
        const auto s=grudges[i].state;
        if(s!=GrudgeState::Chase&&s!=GrudgeState::Windup&&s!=GrudgeState::ToCar&&s!=GrudgeState::OpenDoor)continue;
        if(flat(crowd.walkers()[i].p,me)<28.f)return true;
    }
    return false;
}

void Game::melee(vec3 at,float strength){
    meleePosition=at;meleeStrength=strength;++meleeSerial;
}

bool Game::provoke(size_t slot,bool hardHit){
    if(slot>=Crowd::Capacity)return false;
    const auto& w=crowd.walkers()[slot];
    auto& g=grudges[slot];
    if(!w.active||!w.hothead||w.dead||int(slot)==thief){return false;}
    if(g.state!=GrudgeState::None&&g.walker==w.id){
        // Knocked down again while coming for you: that is enough for anybody, they stay
        // down a while and then walk away.
        g={};crowd.release(slot);
        return false;
    }
    // A hit hard enough to put them in hospital ends any thought of payback.
    if(hardHit)return false;
    g={};g.state=GrudgeState::Down;g.walker=w.id;
    ++telemetry.grudges;
    return true;
}

void Game::shove(size_t slot){
    const auto& w=crowd.walkers()[slot];
    auto& pt=ecs.get<Transform>(player);auto& p=ecs.get<Ped>(player);
    vec3 d=w.p-pt.p;d.y=0;
    const vec3 dir=glm::length(d)>.01f?glm::normalize(d):forward(pt.yaw);
    pt.yaw=std::atan2(dir.x,-dir.z);
    p.leanVel+=2.4f;
    // A two-handed push in the chest: mostly forward, a little lift, high on the torso so
    // the rig tips over backwards instead of sliding along the pavement.
    auto& fall=falls[slot].emplace();fall.yaw=w.yaw;
    const vec3 push=dir*5.4f+vec3(0,1.25f,0)+p.velocity*.45f;
    fall.rig.activate(w.p,w.yaw,w.velocity,push,w.p+vec3(0,1.22f,0)-dir*.14f,.22f);
    crowd.knockDown(slot);
    crowd.alert(w.p,.30f);
    ++telemetry.shoves;
    melee(w.p+vec3(0,1.2f,0),.32f);
    // 1.6.1 v2: a shove hurts a little, and it is a crime if the police see it (nobody
    // phones the police over a push, so only an officer or a patrol car counts).
    const vec3 at=w.p;
    const bool officer=w.officer;
    hurtWalker(slot,6.f);
    provoke(slot);
    commitCrime(officer?Crime::HitPolice:Crime::Assault,at);
}

void Game::punchPlayer(size_t slot,bool hard){
    const auto& w=crowd.walkers()[slot];
    auto& pt=ecs.get<Transform>(player);auto& p=ecs.get<Ped>(player);
    vec3 d=pt.p-w.p;d.y=0;
    const vec3 dir=glm::length(d)>.01f?glm::normalize(d):forward(w.yaw);
    ++telemetry.punches;
    melee(pt.p+vec3(0,1.45f,0),hard?.55f:.36f);
    if(hard){
        // A proper hit: the player goes down and has to get up again.
        auto& f=playerFall.emplace();f.yaw=pt.yaw;
        f.rig.activate(pt.p,pt.yaw,p.velocity,dir*5.6f+vec3(0,1.6f,0),pt.p+vec3(0,1.48f,0)-dir*.12f,.30f);
        p.velocity={};p.up=0;
        ++telemetry.knockouts;
        hurtPlayer(22.f,w.p);
        return;
    }
    // A jab: knocked back half a step, arms up, torso snapped back.
    const vec3 front=forward(pt.yaw),right=rightOf(front);
    p.velocity+=dir*3.4f;
    p.recoil=1.f;p.cooldown=.38f;
    p.leanVel+=glm::dot(dir,front)*-3.2f;
    p.bankVel-=glm::dot(dir,right)*2.4f;
    hurtPlayer(9.f,w.p);
}

// Drags the player out of the driver's seat into a ragdoll on the street (carjackers and,
// in 1.6.1 v2, police officers).
void Game::dragOutPlayer(){
    auto& t=ecs.get<Transform>(car);auto& v=ecs.get<Vehicle>(car);
    auto& pt=ecs.get<Transform>(player);auto& p=ecs.get<Ped>(player);
    const vec3 f=forward(t.yaw),r=rightOf(f);
    const float doorZ=std::clamp(vehicleSpec(v.model).cabinZ-.32f,-.37f,.48f);
    vec3 feet=t.p-r*1.18f-f*doorZ;feet.y=world.ground(feet);
    const vec3 velocity=vehicleVelocity(t,v);
    p.seated=false;p.velocity={};p.up=0;p.tapBoost=0;
    auto& fall=playerFall.emplace();fall.yaw=t.yaw;
    // Yanked sideways out of the seat by the collar: away from the car and slightly up.
    fall.rig.activate(feet,t.yaw,velocity,-r*4.4f+f*.4f+vec3(0,1.7f,0),feet+vec3(0,1.32f,0)+r*.18f,.24f);
    pt.p=pt.prev=fall.rig.pelvis();pt.yaw=pt.oldYaw=t.yaw;
    crowd.alert(t.p,.38f);
    melee(feet+vec3(0,1.f,0),.42f);
}

// Opens the driver's door, drags the player out into a ragdoll on the street and sits down.
void Game::pullOutPlayer(size_t slot){
    const auto& t=ecs.get<Transform>(car);
    dragOutPlayer();
    crowd.board(slot,t.p+vec3(0,.75f,0));
    thief=int(slot);thiefTimer=0;theftNotice=4.f;
    ++telemetry.carThefts;
}

// The thief gets out (the player is taking the car back, or they gave up driving).
void Game::evictThief(){
    if(thief<0)return;
    const size_t slot=size_t(thief);
    thief=-1;thiefTimer=0;
    grudges[slot]={};
    const auto& w=crowd.walkers()[slot];
    if(!w.active||!w.riding)return;
    const auto& t=ecs.get<Transform>(car);
    const vec3 f=forward(t.yaw),r=rightOf(f),me=ecs.get<Transform>(player).p;
    for(float side:{-1.f,1.f}){
        vec3 feet=t.p+r*(side*1.75f);feet.y=world.ground(feet);
        if(world.capsuleBlocked(feet,.32f,1.77f)||crowd.occupied(feet,.32f,slot))continue;
        if(!driving()&&!down()&&flat(feet,me)<.8f)continue;
        crowd.recover(slot,feet,t.yaw);
        crowd.alert(t.p,.7f);               // and runs, along with anybody watching
        return;
    }
    crowd.despawn(slot);
}

// Fallback driver for car 0 when the traffic AI cannot take the stolen car (lab scenes):
// straighten onto the nearest road heading, accelerate away, give up when stuck.
DriveInput Game::thiefDrive(float dt){
    DriveInput in;
    auto& t=ecs.get<Transform>(car);auto& v=ecs.get<Vehicle>(car);
    thiefTimer+=dt;
    const float axis=std::round(t.yaw/(PI*.5f))*(PI*.5f);
    const float error=std::remainder(axis-t.yaw,2*PI);
    in.steer=glm::clamp(error*1.8f,-1.f,1.f);
    if(thiefTimer<EnterTime){in.brake=true;return in;}
    const bool done=thiefTimer>16.f;
    if(done){in.brake=true;return in;}
    in.throttle=v.speed<15.f?.85f:0.f;
    return in;
}

void Game::updateGrudges(float dt){
    theftNotice=std::max(0.f,theftNotice-dt);
    auto& pt=ecs.get<Transform>(player);
    const auto& t=ecs.get<Transform>(car);const auto& v=ecs.get<Vehicle>(car);
    const vec3 f=forward(t.yaw),r=rightOf(f);
    const float doorZ=std::clamp(vehicleSpec(v.model).cabinZ-.32f,-.37f,.48f);
    const vec3 door=t.p-r*1.42f-f*doorZ;
    float doorTarget=0;
    for(size_t slot=0;slot<grudges.size();++slot){
        auto& g=grudges[slot];
        if(g.state==GrudgeState::None)continue;
        const auto& w=crowd.walkers()[slot];
        if(!w.active||w.id!=g.walker||w.dead){
            if(int(slot)==thief)thief=-1;
            g={};continue;
        }
        if(g.state==GrudgeState::Driving){
            if(int(slot)!=thief||!w.riding){g={};continue;}
            // Car 0 is driven by thiefDrive. Out of the car once it is stuck or after a while.
            const bool stuck=thiefTimer>2.5f&&std::abs(v.speed)<.4f;
            g.timer=stuck?g.timer+dt:0.f;
            if(g.timer>1.2f||(thiefTimer>16.f&&std::abs(v.speed)<1.f))evictThief();
            continue;
        }
        if(falls[slot]||w.down){
            if(g.state!=GrudgeState::Down){g.state=GrudgeState::Down;crowd.release(slot);}
            continue;
        }
        g.cooldown=std::max(0.f,g.cooldown-dt);
        const bool onFoot=!driving()&&!down()&&!climbing();
        const float toPlayer=flat(w.p,pt.p);
        auto giveUp=[&](){g={};crowd.release(slot);crowd.setPunch(slot,0);};
        switch(g.state){
        case GrudgeState::Down:
            // Just got up: a beat to find you before going for it.
            g.state=GrudgeState::Recover;g.timer=.55f;g.patience=15.f;
            crowd.direct(slot,pt.p,0);
            break;
        case GrudgeState::Recover:
            crowd.direct(slot,pt.p,0);
            g.timer-=dt;
            if(g.timer<=0)g.state=driving()?GrudgeState::ToCar:GrudgeState::Chase;
            break;
        case GrudgeState::Chase:{
            crowd.setPunch(slot,std::max(0.f,w.punch-dt*4.f));
            g.patience-=dt;
            if(g.patience<=0||toPlayer>30.f){giveUp();break;}
            if(driving()){
                if(isBoat(v)){giveUp();break;}
                g.state=GrudgeState::ToCar;break;
            }
            if(!onFoot){
                // You are on the floor or climbing: stand over you and wait.
                crowd.direct(slot,pt.p,toPlayer>2.2f?1.6f:0.f);
                break;
            }
            if(toPlayer<PunchReach&&g.cooldown<=0){
                g.state=GrudgeState::Windup;g.timer=PunchWindup;
                crowd.direct(slot,pt.p,0);
                break;
            }
            crowd.direct(slot,pt.p,toPlayer>2.5f?RunSpeed:2.2f);
            break;
        }
        case GrudgeState::Windup:{
            crowd.direct(slot,pt.p,0);
            g.timer-=dt;
            crowd.setPunch(slot,1.f-std::max(0.f,g.timer)/PunchWindup);
            if(g.timer>0)break;
            g.cooldown=1.05f;g.state=GrudgeState::Chase;
            if(onFoot&&toPlayer<PunchReach+.22f){
                ++g.hits;
                const bool hard=hardPunch(w.id,g.hits);
                punchPlayer(slot,hard);
                // Put you on the floor and the score is settled.
                if(hard){g.patience=std::min(g.patience,1.4f);}
            }
            break;
        }
        case GrudgeState::ToCar:{
            g.patience-=dt;
            if(!driving()){g.state=GrudgeState::Chase;break;}
            if(isBoat(v)||overturned(v)){giveUp();break;}
            const float toDoor=flat(w.p,door);
            const float speed=std::abs(v.speed)+std::abs(v.slide);
            // You drove off: they run after the car for a few seconds and then give up.
            g.fast=speed>3.f?g.fast+dt:0.f;
            if(g.patience<=0||toDoor>26.f||g.fast>3.2f){giveUp();break;}
            if(toDoor<DoorReach&&speed<1.2f){
                g.state=GrudgeState::OpenDoor;g.timer=DoorTime;
                crowd.direct(slot,t.p,0);
                break;
            }
            // Walk round the nose or the tail instead of into the bodywork: first clear the
            // end nearest to them, then cross to the driver's side, then go along it to the door.
            vec3 goal=door;
            const vec3 offset=w.p-t.p;
            const float lateral=glm::dot(offset,r),along=glm::dot(offset,f);
            const float end=along>=0.f?1.f:-1.f;
            if(lateral>-1.30f){
                if(std::abs(along)<2.62f)goal=t.p+f*(end*2.9f)+r*(lateral>=1.27f?std::max(lateral,1.5f):lateral);
                else goal=t.p+f*(end*2.9f)-r*1.5f;
            }
            crowd.direct(slot,goal,toDoor>2.f?RunSpeed+.5f:1.8f);
            break;
        }
        case GrudgeState::OpenDoor:{
            crowd.direct(slot,t.p,0);
            const float speed=std::abs(v.speed)+std::abs(v.slide);
            if(!driving()){g.state=GrudgeState::Chase;break;}
            if(speed>2.f||flat(w.p,door)>1.1f){g.state=GrudgeState::ToCar;break;}
            g.timer-=dt;
            doorTarget=1.f;
            if(g.timer<=0){
                pullOutPlayer(slot);
                g.state=GrudgeState::Enter;g.timer=EnterTime;
            }
            break;
        }
        case GrudgeState::Enter:
            // Riding (hidden) in the driver's seat; the door closes behind them.
            g.timer-=dt;
            doorTarget=std::max(doorTarget,glm::clamp(g.timer/EnterTime,0.f,1.f));
            if(g.timer<=0){
                if(handOffStolenCar()){
                    // The traffic AI drives it now; its driver is this person.
                    thief=-1;g={};crowd.despawn(slot);
                }else{g.state=GrudgeState::Driving;g.timer=0;thiefTimer=EnterTime;}
            }
            break;
        default:break;
        }
    }
    jackDoor=doorTarget>jackDoor?std::min(doorTarget,jackDoor+dt/DoorTime*1.15f):approachTo(jackDoor,doorTarget,7.f,dt);
    if(jackDoor<.002f)jackDoor=0;
}
}
