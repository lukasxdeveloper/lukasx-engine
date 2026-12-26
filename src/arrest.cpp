// LukasX Engine 1.6.1 v2 - police officers on foot.
//
// About one pedestrian in eleven is a police officer (Walker::officer). They do not run from
// trouble and do not need to phone it in: a crime one of them sees raises the wanted level
// straight away (Game::commitCrime). While you are wanted, an officer who can see you close
// by runs at you; at arm's length they cuff you, the screen fades and you are taken to the
// police station. At the wheel of a stopped car they open the driver's door and drag you out
// first. Patrol cars that corner you send an officer the same way.
//
// It stays fair: they have to see you, they run a little slower than you sprint, and they
// give up once they have lost sight of you for a few seconds or you are far enough away.
#include "sim.hpp"
#include <algorithm>
#include <cmath>

namespace ax {
namespace {
constexpr float SightRange=48.f;     // m an officer keeps track of you from
constexpr float JoinRange=24.f;      // m from which a patrolling officer joins a chase by themselves
constexpr float RunSpeed=5.4f;       // m/s: a sprinting player (about 6.5) can get away
constexpr float CuffReach=1.05f;
constexpr float CuffTime=1.7f;       // s with the hands behind the back before the fade
constexpr float DoorReach=.6f;
constexpr float DoorTime=.6f;
constexpr int MaxOfficers=2;         // at most this many come for you at once
// 1.6.1 v3: armed. They hold you at gunpoint from a few metres, warn, then shoot.
constexpr float HoldDistance=9.f;    // m they close in to before stopping to aim
constexpr float SurrenderDelay=1.2f; // s without touching the controls before you give up
constexpr float WarnTime=2.2f;       // s of shouting before the first shot
vec3 rightOf(vec3 f){return {-f.z,0,f.x};}
float flat(vec3 a,vec3 b){return glm::length(vec2(a.x-b.x,a.z-b.z));}
float approachTo(float a,float b,float rate,float dt){return glm::mix(a,b,1-std::exp(-rate*dt));}
}

bool Game::officerSees(vec3 at,float range)const{
    for(size_t i=0;i<Crowd::Capacity;++i){
        const auto& w=crowd.walkers()[i];
        if(!w.active||!w.officer||w.dead||w.down||w.riding||falls[i])continue;
        if(flat(w.p,at)>range)continue;
        if(world.ray(w.p+vec3(0,1.6f,0),at+vec3(0,1.f,0),.05f)<.999f)continue;
        return true;
    }
    return false;
}

int Game::officerChasing()const{
    int best=-1;float distance=1e9f;
    const vec3 me=focus().p;
    for(size_t i=0;i<officers.size();++i){
        if(officers[i].state==OfficerState::None)continue;
        const float d=flat(crowd.walkers()[i].p,me);
        if(d<distance){distance=d;best=int(i);}
    }
    return best;
}

void Game::updateOfficers(float dt){
    auto& pt=ecs.get<Transform>(player);auto& p=ecs.get<Ped>(player);
    const auto& t=ecs.get<Transform>(car);const auto& v=ecs.get<Vehicle>(car);
    const vec3 f=forward(t.yaw),r=rightOf(f);
    const float doorZ=std::clamp(vehicleSpec(v.model).cabinZ-.32f,-.37f,.48f);
    const vec3 door=t.p-r*1.42f-f*doorZ;
    const vec3 me=focus().p;
    float doorTarget=0;
    bool cuffing=false;
    int chasing=0;
    bool aiming=false;
    // Walkable straight line for an officer: no wall and no car body in the way.
    Traffic bodies{};
    const size_t count=trafficSnapshot(bodies);
    auto clear=[&](vec3 from,vec3 to){
        const float length=flat(from,to);
        const int steps=std::max(1,int(length/.4f));
        for(int k=1;k<=steps;++k){
            vec3 q=glm::mix(from,to,float(k)/float(steps));q.y=world.ground(q);
            if(world.capsuleBlocked(q,.3f,1.7f))return false;
            for(size_t j=0;j<count;++j)if(carBlocksCapsule(bodies[j],q,.3f,1.7f))return false;
        }
        return true;
    };
    for(const auto& o:officers)if(o.state!=OfficerState::None)++chasing;
    for(size_t slot=0;slot<officers.size();++slot){
        auto& o=officers[slot];
        const auto& w=crowd.walkers()[slot];
        if(o.state!=OfficerState::None&&(!w.active||w.id!=o.walker||w.dead||!w.officer)){o={};continue;}
        if(!w.active||!w.officer||w.riding||w.dead)continue;
        {
            const bool drawn=o.state==OfficerState::Respond||o.state==OfficerState::ToCar||o.state==OfficerState::Hold;
            o.aim=drawn&&!(o.state==OfficerState::Respond&&surrendered&&flat(w.p,me)<3.5f)?std::min(1.f,o.aim+dt*3.f):std::max(0.f,o.aim-dt*4.f);
        }
        if(falls[slot]||w.down){
            // Knocked over: back on the case once they are up, if you are still around.
            if(o.state!=OfficerState::None&&o.state!=OfficerState::Respond){o.state=OfficerState::Respond;crowd.release(slot);}
            continue;
        }
        auto stand=[&](){o={};crowd.release(slot);};
        // Run toward a goal; when the straight line is blocked (a car, a corner) and they stop
        // making progress, side-step for a moment, alternating sides.
        auto runTo=[&](vec3 goal,float speed){
            o.detourTime=std::max(0.f,o.detourTime-dt);
            if(o.detourTime>0){crowd.direct(slot,o.detour,speed);return;}
            const float moved=flat(w.p,o.last);
            o.last=w.p;
            const bool trying=speed>1.f&&flat(w.p,goal)>1.2f;
            o.stuck=trying&&moved<speed*dt*.25f?o.stuck+dt:0.f;
            if(o.stuck>.35f){
                vec3 to=goal-w.p;to.y=0;
                const float n=glm::length(to);
                to=n>.01f?to/n:vec3(0,0,-1);
                // Pick the side that is actually open, preferring one with a clear line on to
                // the goal from there (round the end of a car rather than along its flank).
                int best=0,score=-1;
                for(int side:{o.side,-o.side})for(float reach:{2.2f,3.4f}){
                    const vec3 at=w.p+rightOf(to)*(float(side)*reach)+to*.5f;
                    if(!clear(w.p,at))continue;
                    const int value=clear(at,goal)?2:1;
                    if(value>score){score=value;best=side;o.detour=at;}
                    if(value==2)break;
                }
                if(best==0){best=o.side;o.detour=w.p+rightOf(to)*(float(best)*2.8f)+to*.6f;}
                o.detourTime=.9f;o.stuck=0;o.side=-best;
                crowd.direct(slot,o.detour,speed);
                return;
            }
            crowd.direct(slot,goal,speed);
        };
        if(fadeKind!=Fade::None){if(o.state!=OfficerState::None)stand();continue;}
        const float toPlayer=flat(w.p,me);
        const bool sees=toPlayer<SightRange&&world.ray(w.p+vec3(0,1.6f,0),me+vec3(0,1.1f,0),.05f)>.999f;
        if(o.state==OfficerState::None){
            if(wanted.stars==0||chasing>=MaxOfficers||!sees||toPlayer>JoinRange)continue;
            if(driving()&&(isBoat(v)||(std::abs(v.speed)>2.f&&wanted.stars<3&&copRage<=0.f)))continue;
            o.state=OfficerState::Respond;o.walker=w.id;++chasing;
        }
        if(wanted.stars==0&&o.state!=OfficerState::Cuff){stand();continue;}
        o.unseen=sees?0.f:o.unseen+dt;
        if(o.state!=OfficerState::Cuff&&(o.unseen>6.f||toPlayer>70.f)){stand();continue;}   // lost you
        switch(o.state){
        case OfficerState::Respond:
        case OfficerState::Hold:{
            if(driving()){
                if(isBoat(v)){crowd.direct(slot,me,0);break;}
                o.state=OfficerState::ToCar;o.fast=0;break;
            }
            if(down()||climbing()){
                // On the floor: stand over you until you are up.
                o.state=OfficerState::Hold;
                runTo(pt.p,toPlayer>1.6f?2.2f:0.f);
                break;
            }
            o.state=OfficerState::Respond;
            if(toPlayer<CuffReach&&!p.swimming){
                o.state=OfficerState::Cuff;o.timer=CuffTime;
                crowd.direct(slot,pt.p,0);
                cuffing=true;
                break;
            }
            if(surrendered){
                // You gave up: holster on the way and walk over to cuff you.
                runTo(pt.p,toPlayer>3.f?2.6f:1.4f);
                break;
            }
            // 1.6.1 v3: gun drawn. Close in to a few metres with a clear line, then hold you
            // there: warn first, shoot if you keep moving (straight away once a cop was hit).
            if(!sees||toPlayer>HoldDistance+1.5f||p.swimming)runTo(pt.p,sees&&toPlayer<HoldDistance+4.f?2.4f:RunSpeed);
            else crowd.direct(slot,pt.p,0);
            if(!sees)o.warn=std::min(o.warn,1.f);
            if(sees&&toPlayer<26.f&&o.aim>.6f){
                aiming=true;
                o.warn+=dt;
                const bool moving=idle<.3f;
                if(copRage<=0.f&&o.warn<WarnTime){
                    const Shout s=o.warn<1.05f?Shout::Freeze:Shout::HandsUp;
                    if(shout!=Shout::Fire||shoutTimer<=0){shout=s;shoutTimer=.35f;}
                }else if(moving||copRage>0.f){
                    o.cooldown-=dt;
                    if(o.cooldown<=0.f&&!p.swimming){
                        if(fireAt(slot,pt.p+vec3(0,1.15f-.4f*p.crouch,0),glm::length(vec2(p.velocity.x,p.velocity.z)))){
                            shout=Shout::Fire;shoutTimer=.5f;
                        }else o.cooldown=.25f;   // no clear shot: look again shortly
                    }
                }
            }
            break;
        }
        case OfficerState::ToCar:{
            if(!driving()){o.state=OfficerState::Respond;break;}
            if(isBoat(v)||overturned(v)){stand();break;}
            const float toDoor=flat(w.p,door);
            const float speed=std::abs(v.speed)+std::abs(v.slide);
            const bool disabling=sees&&speed>3.f&&o.aim>.6f&&(wanted.stars>=3||copRage>0.f);
            if(disabling){
                o.cooldown=std::max(0.f,o.cooldown-dt);
                if(o.cooldown<=0.f){
                    if(fireAtTyre(slot)){crowd.direct(slot,t.p,0);break;}
                    o.cooldown=.22f;
                }
            }
            o.fast=speed>3.f?o.fast+dt:0.f;
            if(o.fast>3.f||toDoor>40.f){o.state=OfficerState::Respond;crowd.direct(slot,me,RunSpeed);break;}
            if(toDoor<DoorReach&&speed<1.2f){
                o.state=OfficerState::OpenDoor;o.timer=DoorTime;
                crowd.direct(slot,t.p,0);
                break;
            }
            // Round the nose or the tail to the driver's side, like a carjacker.
            vec3 goal=door;
            const vec3 offset=w.p-t.p;
            const float lateral=glm::dot(offset,r),along=glm::dot(offset,f);
            const float end=along>=0.f?1.f:-1.f;
            if(lateral>-1.30f){
                if(std::abs(along)<2.62f)goal=t.p+f*(end*2.9f)+r*(lateral>=1.27f?std::max(lateral,1.5f):lateral);
                else goal=t.p+f*(end*2.9f)-r*1.5f;
            }
            runTo(goal,toDoor>2.f?RunSpeed:1.8f);
            break;
        }
        case OfficerState::OpenDoor:{
            crowd.direct(slot,t.p,0);
            const float speed=std::abs(v.speed)+std::abs(v.slide);
            if(!driving()){o.state=OfficerState::Respond;break;}
            if(speed>2.f||flat(w.p,door)>1.1f){o.state=OfficerState::ToCar;break;}
            o.timer-=dt;
            doorTarget=1.f;
            if(o.timer<=0){
                dragOutPlayer();
                ++telemetry.doorPulls;
                o.state=OfficerState::Hold;
            }
            break;
        }
        case OfficerState::Cuff:{
            crowd.direct(slot,pt.p,0);
            cuffing=true;
            o.timer-=dt;
            if(o.timer<=0&&fadeKind==Fade::None){
                fadeKind=Fade::Arrest;fadeTimer=0;banner=Fade::Arrest;bannerTimer=0;
            }
            break;
        }
        default:break;
        }
    }
    // 1.6.1 v3: standing still at gunpoint for a moment means giving up; moving again (before
    // the cuffs are on) means trying your luck.
    const bool onFoot=!driving()&&!down()&&!climbing()&&!p.swimming&&fadeKind==Fade::None;
    gunpoint=aiming&&onFoot?gunpoint+dt:0.f;
    if(!surrendered&&aiming&&onFoot&&std::min(idle,gunpoint)>=SurrenderDelay){
        surrendered=true;++telemetry.surrenders;shout=Shout::Surrender;shoutTimer=1.2f;
        for(auto& o:officers)o.warn=0;
    }
    if(surrendered&&!cuffing&&(!onFoot||idle<=0.f||officerChasing()<0))surrendered=false;
    cuffLock=cuffing||(fadeKind==Fade::Arrest&&fadeTimer<2.f);   // cuffs off once at the station (health.cpp ArrestRespawn)
    p.cuffed=cuffLock?approachTo(p.cuffed,1.f,9.f,dt):std::max(0.f,p.cuffed-dt*3.f);
    if(p.cuffed<.002f)p.cuffed=0;
    copDoor=doorTarget>copDoor?std::min(doorTarget,copDoor+dt/DoorTime*1.15f):approachTo(copDoor,doorTarget,7.f,dt);
    if(copDoor<.002f)copDoor=0;
}
}
