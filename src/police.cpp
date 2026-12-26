// LukasX Engine 1.6.0 - wanted level and patrol cars.
//
// Crimes become heat only when someone sees them (see Game::commitCrime). Heat maps to
// one to five stars, and stars decide how many patrol cars come and how hard they play.
// A patrol car drives the road grid to the last place the suspect was seen, switches to
// direct pursuit while it has line of sight, and rams with its real mass from two stars up.
#include "sim.hpp"
#include <algorithm>
#include <cmath>

namespace ax {
namespace {
constexpr float Lane=3.2f;
const std::array<vec3,4> Directions{{{0,0,-1},{1,0,0},{0,0,1},{-1,0,0}}};
vec3 rightOf(vec3 f){return {-f.z,0,f.x};}
float heading(vec3 d){return std::atan2(d.x,-d.z);}
float flatDistance(vec3 a,vec3 b){return glm::length(vec2(a.x-b.x,a.z-b.z));}
float manhattan(vec3 a,vec3 b){return std::abs(a.x-b.x)+std::abs(a.z-b.z);}
vec3 junctionNear(vec3 p){return {std::round(p.x/TILE)*TILE,0,std::round(p.z/TILE)*TILE};}
bool drivable(vec3 p){return cityGround(p)&&cityGround(p+vec3(0,0,6.f));}
constexpr float OfficerWitness=46.f;   // m an officer on foot can see a crime from
int starsFor(float heat){return heat>=6.5f?5:heat>=4.5f?4:heat>=3.f?3:heat>=1.8f?2:heat>=.8f?1:0;}

// Every block edge is a road, so routing is a walk over junctions: take the neighbour
// that most reduces the distance left, avoiding U-turns and anything under water.
vec3 nextJunction(vec3 at,vec3 target,vec3 travelling){
    vec3 best=at;
    float cost=1e9f;
    for(const vec3& d:Directions){
        const vec3 candidate=at+d*TILE;
        if(!drivable(candidate)||!drivable(at+d*(TILE*.5f)))continue;
        const float turnBack=glm::dot(d,travelling)<-.7f?TILE*1.5f:0.f;
        const float c=manhattan(candidate,target)+turnBack;
        if(c<cost){cost=c;best=candidate;}
    }
    return best;
}
}

const Cop* Game::nearestCop(vec3 from)const{
    const Cop* best=nullptr;
    float distance=1e9f;
    for(const auto& cop:cops){
        if(!cop.active||cop.state==CopState::Leave)continue;
        const float d=glm::distance(cop.pose.p,from);
        if(d<distance){distance=d;best=&cop;}
    }
    return best;
}

void Game::addHeat(float amount,vec3 at){
    wanted.heat=std::min(7.5f,wanted.heat+amount);
    const int stars=starsFor(wanted.heat);
    if(stars>wanted.stars){
        if(wanted.stars==0){wanted.lastKnown=at;wanted.spawnTimer=0;wanted.footTimer=5.f;}
        wanted.stars=stars;wanted.unseen=0;wanted.notice=3.f;wanted.busted=false;
        announceStars(stars);
    }
}
// 1.6.1 v4: what the radio says when the wanted level goes up.
void Game::announceStars(int stars){
    static constexpr const char* lines[]{nullptr,
        "CENTRAL: SUSPEITO IDENTIFICADO. PARADO, POLICIA!",
        "CENTRAL: PERSEGUICAO AUTORIZADA. PODEM ABALROAR",
        "CENTRAL: TODAS AS UNIDADES. MONTEM BLOQUEIOS",
        "CENTRAL: REFORCOS A CAMINHO",
        "CENTRAL: PRIORIDADE MAXIMA. TODAS AS VIATURAS"};
    if(stars>=1&&stars<=5)radioSay(lines[stars]);
}

void Game::setWanted(int stars){
    static constexpr float heat[]{0,.8f,1.8f,3.f,4.5f,6.5f};
    stars=std::clamp(stars,0,5);
    wanted.heat=heat[stars];wanted.stars=stars;wanted.unseen=0;wanted.bust=0;wanted.busted=false;
    wanted.lastKnown=focus().p;wanted.spawnTimer=0;wanted.notice=stars?3.f:0.f;
    wanted.searching=false;wanted.searchRadius=0;wanted.roadblockTimer=4.f;wanted.footTimer=5.f;
    if(stars)announceStars(stars);
    if(stars==0)for(auto& cop:cops)if(cop.active)cop.state=CopState::Leave;
}

void Game::commitCrime(Crime crime,vec3 at){
    // pedestrian, carjack, ramming, police, assault (1.6.1 v2), killing, a car blown up
    static constexpr float weight[]{1.f,.9f,.45f,1.4f,.85f,1.9f,1.2f};
    const float amount=weight[size_t(crime)];
    // 1.6.1 v3: hit the police and they stop asking nicely for a while.
    if(crime==Crime::HitPolice)copRage=std::max(copRage,40.f);
    // A patrol car with line of sight needs no phone call, nor does an officer on foot who
    // watched it happen. Hitting the police reports itself.
    if(crime==Crime::HitPolice||std::any_of(cops.begin(),cops.end(),[](const Cop& c){return c.active&&c.sees;})||
       officerSees(at,OfficerWitness)){
        addHeat(amount,focus().p);
        return;
    }
    // Nobody phones the police over a shove: that only counts when the police see it.
    if(crime==Crime::Assault)return;
    crowd.witness(world,at,amount);
}

void Game::spawnCop(bool behindPlayer){
    const auto slot=std::find_if(cops.begin(),cops.end(),[](const Cop& c){return !c.active;});
    if(slot==cops.end())return;
    const vec3 around=focus().p;
    Traffic bodies{};
    const size_t count=trafficSnapshot(bodies);
    int role=0;
    for(const auto& c:cops)if(c.active&&c.state!=CopState::Roadblock&&c.state!=CopState::Leave)++role;
    auto place=[&](vec3 p,float yaw){
        *slot={};
        slot->role=role;
        slot->active=true;slot->pose={p,p,yaw,yaw};
        slot->vehicle.model=1;slot->vehicle.police=true;slot->vehicle.color={.105f,.15f,.24f};
        slot->goal=junctionNear(p+forward(yaw)*20.f);
    };
    if(behindPlayer){
        const auto& t=ecs.get<Transform>(car);
        vec3 p=t.p-forward(t.yaw)*26.f;p.y=wildBiome(biomeAt(p))?world.ground(p):0.f;
        place(p,t.yaw);slot->vehicle.speed=10.f;
        return;
    }
    // Arrive from two blocks away, preferably from a street the suspect cannot see.
    const vec3 base=junctionNear(around);
    const unsigned seed=unsigned(sceneAge*7.f)+unsigned(slot-cops.begin())*5u;
    vec3 fallback{};float fallbackYaw=0;bool found=false;
    for(unsigned attempt=0;attempt<16;++attempt){
        const unsigned n=seed+attempt;
        const vec3 d=Directions[n%4],side=Directions[(n+1+(n/4)%2*2)%4];
        const vec3 junction=base+d*(TILE*2.f)+side*(TILE*float((n/8)%2));
        const vec3 toward=nextJunction(junction,base,vec3(0));
        if(!drivable(junction)||toward==junction)continue;
        const vec3 lane=glm::normalize(toward-junction);
        const vec3 p=junction+lane*14.f+rightOf(lane)*Lane;
        const float yaw=heading(lane);
        if(world.blocked(p,{1.f,2.2f},yaw,1.6f)||crowd.occupied(p,2.4f))continue;
        bool clear=true;
        for(size_t j=0;j<count&&clear;++j)clear=glm::distance(bodies[j].p,p)>8.f;
        if(!clear)continue;
        if(world.ray(p+vec3(0,1.3f,0),around+vec3(0,1.3f,0),.05f)<.999f){place(p,yaw);slot->vehicle.speed=8.f;return;}
        if(!found){fallback=p;fallbackYaw=yaw;found=true;}
    }
    if(found){place(fallback,fallbackYaw);slot->vehicle.speed=8.f;}
}

void Game::updateWanted(float dt){
    auto& w=wanted;
    w.notice=std::max(0.f,w.notice-dt);
    if(w.stars==0){
        w.heat=std::max(0.f,w.heat-.02f*dt);   // an unreported offence is slowly forgotten
        w.visible=false;w.bust=0;
        return;
    }
    const vec3 suspect=focus().p;
    w.visible=false;
    int pursuing=0;
    float nearest=1e9f;
    for(const auto& cop:cops){
        if(!cop.active||cop.state==CopState::Leave)continue;
        ++pursuing;
        if(!cop.sees)continue;
        w.visible=true;
        nearest=std::min(nearest,flatDistance(cop.pose.p,suspect));
    }
    if(w.visible){w.unseen=0;w.lastKnown=suspect;}
    else w.unseen+=dt;
    // 1.6.1 v4: the search phase. Out of sight for 3 s, the units stop chasing and comb an
    // area around the last known position; the area grows the longer you stay hidden.
    {
        const bool was=w.searching;
        w.searching=!w.visible&&w.unseen>3.f;
        if(w.searching&&!was){radioSay("CENTRAL: PERDEMOS CONTATO. VASCULHEM A AREA");++telemetry.searches;}
        if(!w.searching&&was)radioSay("UNIDADE: SUSPEITO AVISTADO DE NOVO!");
        w.searchRadius=w.searching?std::min(280.f,40.f+8.f*(w.unseen-3.f)):0.f;
    }
    // Out of sight for long enough and the search is called off.
    if(w.unseen>16.f+5.f*float(w.stars)){
        w.stars=0;w.heat=0;w.unseen=0;w.bust=0;w.notice=3.f;
        w.searching=false;w.searchRadius=0;
        radioSay("CENTRAL: BUSCA ENCERRADA. TODAS AS UNIDADES LIBERADAS");
        ++telemetry.escapes;
        for(auto& cop:cops)if(cop.active)cop.state=CopState::Leave;
        return;
    }
    // Arrest: a patrol car beside a suspect who has stopped or is only walking.
    const float pace=driving()?std::abs(ecs.get<Vehicle>(car).speed):glm::length(ecs.get<Ped>(player).velocity);
    const bool cornered=w.visible&&nearest<7.5f&&pace<(driving()?1.5f:4.2f)&&!down();
    w.bust=cornered?w.bust+dt:std::max(0.f,w.bust-dt*.5f);
    if(fadeKind!=Fade::None||cuffLock||officerChasing()>=0)w.bust=0;   // an arrest is already under way
    if(w.bust>2.4f){
        w.bust=0;
        // 1.6.1 v2: an officer gets out of the nearest patrol car and comes to make the arrest
        // (pulling the suspect out of the driver's seat if need be).
        const Cop* nearestCar=nullptr;float best=1e9f;
        for(const auto& cop:cops){
            if(!cop.active||!cop.sees)continue;
            const float d=flatDistance(cop.pose.p,suspect);
            if(d<best){best=d;nearestCar=&cop;}
        }
        size_t slot=Crowd::Capacity;
        if(nearestCar){
            const vec3 f=forward(nearestCar->pose.yaw),r=rightOf(f);
            // The door on the suspect's side first.
            const float near=glm::dot(suspect-nearestCar->pose.p,r)>=0.f?1.f:-1.f;
            for(float side:{near,-near}){
                vec3 feet=nearestCar->pose.p+r*(side*1.6f);feet.y=world.ground(feet);
                if(world.capsuleBlocked(feet,.32f,1.77f))continue;
                const vec3 to=suspect-feet;
                slot=crowd.spawnAt(feet,std::atan2(to.x,-to.z));
                if(slot<Crowd::Capacity)break;
            }
        }
        if(slot<Crowd::Capacity){
            setOfficer(slot,true);
            auto& o=officers[slot];
            o={};o.state=OfficerState::Respond;o.walker=crowd.walkers()[slot].id;
            return;
        }
        // Nowhere to put an officer: the arrest happens on the spot, as in 1.6.0.
        fadeKind=Fade::Arrest;fadeTimer=0;banner=Fade::Arrest;
        return;
    }
    w.spawnTimer-=dt;
    // 1.6.1 v4: one or two stars, one car per star; from three up, one more than the stars
    // (up to six) plus roadblocks ahead of a driving suspect.
    int chasing=0,blocking=0;
    for(const auto& cop:cops){
        if(!cop.active||cop.state==CopState::Leave)continue;
        if(cop.state==CopState::Roadblock)++blocking;else ++chasing;
    }
    const int needed=w.stars<=2?w.stars:std::min(6,w.stars+1);
    if(chasing<needed&&w.spawnTimer<=0){spawnCop(false);w.spawnTimer=w.stars>=3?2.6f:3.5f;}
    w.roadblockTimer-=dt;
    if(w.stars>=3&&driving()&&blocking==0&&w.roadblockTimer<=0){spawnRoadblock();w.roadblockTimer=20.f;}
    // At high alert, officers can also engage the tyres of a fleeing road car.
    w.footTimer-=dt;
    const bool officerOut=std::any_of(officers.begin(),officers.end(),[](const Officer& o){return o.state!=OfficerState::None;});
    const bool armedRoadResponse=w.stars>=3&&w.visible&&driving()&&!isBoat(ecs.get<Vehicle>(car));
    if(w.stars>=1&&(!driving()||armedRoadResponse)&&!officerOut&&!cuffLock&&fadeKind==Fade::None&&w.footTimer<=0){
        spawnFootOfficer();w.footTimer=14.f;
    }
}

void Game::spawnRoadblock(){
    // Two patrol cars parked across the road, two or three junctions ahead of the suspect.
    const auto& t=ecs.get<Transform>(car);
    const vec3 f=forward(t.yaw);
    const vec3 axis=std::abs(f.x)>std::abs(f.z)?vec3(std::copysign(1.f,f.x),0,0):vec3(0,0,std::copysign(1.f,f.z));
    const vec3 here=junctionNear(t.p+axis*(TILE*.5f));
    for(float k:{2.f,3.f,1.f}){
        const vec3 junction=here+axis*(TILE*k);
        const vec3 centre=junction-axis*16.f;
        if(!drivable(junction)||!drivable(centre)||waterAt(centre,sceneAge))continue;
        if(flatDistance(centre,t.p)<70.f)continue;
        const vec3 across=rightOf(axis);
        const float yaw=heading(across);
        bool ok=true;
        std::array<vec3,2> spots{centre+across*2.7f,centre-across*2.7f};
        for(vec3 s:spots)ok=ok&&!world.blocked(s,{1.f,2.2f},yaw,1.6f);
        if(!ok)continue;
        int placed=0;
        for(size_t i=0;i<spots.size();++i){
            const auto slot=std::find_if(cops.begin(),cops.end(),[](const Cop& c){return !c.active;});
            if(slot==cops.end())break;
            *slot={};
            const vec3 s=spots[i];
            const float y=i?yaw+PI:yaw;
            slot->active=true;slot->pose={s,s,y,y};
            slot->vehicle.model=i?5:1;slot->vehicle.police=true;slot->vehicle.color={.105f,.15f,.24f};
            slot->state=CopState::Roadblock;slot->blockAt=centre;slot->blockAxis=axis;slot->goal=junction;
            ++placed;
        }
        if(placed){++telemetry.roadblocks;radioSay("CENTRAL: BLOQUEIO MONTADO A FRENTE");}
        return;
    }
}

void Game::spawnFootOfficer(){
    const vec3 me=focus().p;
    const vec3 base=junctionNear(me);
    vec3 fallback{};bool found=false;
    for(int attempt=0;attempt<24;++attempt){
        const vec3 d=Directions[size_t(attempt%4)],side=Directions[size_t((attempt/4+1)%4)];
        vec3 feet=base+d*(TILE*.5f)+side*(5.5f+float(attempt/8)*3.f)+d*float((attempt*7)%11);
        if(flatDistance(feet,me)<26.f||flatDistance(feet,me)>70.f)continue;
        if(!cityGround(feet)||waterAt(feet,sceneAge))continue;
        feet.y=world.ground(feet);
        if(world.capsuleBlocked(feet,.32f,1.77f)||crowd.occupied(feet,.6f))continue;
        if(world.ray(feet+vec3(0,1.5f,0),me+vec3(0,1.5f,0),.05f)<.999f){fallback=feet;found=true;break;}
        if(!found){fallback=feet;found=true;}
    }
    if(!found)return;
    const vec3 to=me-fallback;
    const size_t slot=crowd.spawnAt(fallback,std::atan2(to.x,-to.z));
    if(slot>=Crowd::Capacity)return;
    setOfficer(slot,true);
    auto& o=officers[slot];
    o={};o.state=OfficerState::Respond;o.walker=crowd.walkers()[slot].id;
    ++telemetry.footOfficers;
    radioSay("CENTRAL: POLICIAL A PE A CAMINHO");
}

void Game::updatePolice(float dt){
    telemetry.copsActive=0;
    if(std::none_of(cops.begin(),cops.end(),[](const Cop& c){return c.active;})){
        for(auto& cop:cops)cop.sees=false;
        return;
    }
    Traffic bodies{};
    const size_t count=trafficSnapshot(bodies);
    auto& playerPose=ecs.get<Transform>(car);auto& playerCar=ecs.get<Vehicle>(car);
    const vec3 suspect=focus().p;
    const bool onFoot=!driving();
    const vec3 suspectVelocity=onFoot?ecs.get<Ped>(player).velocity:vehicleVelocity(playerPose,playerCar);
    const float suspectSpeed=glm::length(suspectVelocity);
    for(size_t j=0;j<count;++j){
        const int id=bodies[j].cop;
        if(id<0)continue;
        auto& cop=cops[size_t(id)];auto& p=cop.pose;auto& v=cop.vehicle;
        p.prev=p.p;p.oldYaw=p.yaw;
        cop.age+=dt;cop.ramCooldown=std::max(0.f,cop.ramCooldown-dt);
        const float distance=flatDistance(p.p,suspect);
        ++telemetry.copsActive;
        const bool wrecked=v.damage>=.93f||overturned(v)||v.immersion>.3f||v.health<=0.f||v.burnt;
        cop.sees=!wrecked&&wanted.stars>0&&distance<95.f&&
            world.ray(p.p+vec3(0,1.3f,0),suspect+vec3(0,1.2f,0),.05f)>.999f;
        if(v.pushedFor>0){
            advancePushed(p,v,dt,bodies,count,j);
            bodies[j]=trafficBody(p,v);bodies[j].cop=id;
            continue;
        }
        if(wrecked||(cop.state==CopState::Leave&&distance>150.f)){
            v.speed=v.slide=0;
            if(distance>150.f)cop.active=false;
            continue;
        }
        if(cop.state==CopState::Roadblock){
            // Parked across the road until the suspect gets past it (or far away); then it joins in.
            const float passed=glm::dot(suspect-cop.blockAt,cop.blockAxis);
            if(wanted.stars==0)cop.state=CopState::Leave;
            else if(passed>18.f||flatDistance(cop.blockAt,suspect)>340.f)cop.state=cop.sees?CopState::Chase:CopState::Respond;
        }else if(cop.state==CopState::Reverse){
            cop.reverse-=dt;
            if(cop.reverse<=0)cop.state=CopState::Respond;
        }else if(cop.state!=CopState::Leave){
            if(wanted.stars==0)cop.state=CopState::Leave;
            else if(cop.sees)cop.state=CopState::Chase;
            else if(wanted.searching||flatDistance(p.p,wanted.lastKnown)<26.f)cop.state=CopState::Search;
            else if(cop.state!=CopState::Search)cop.state=CopState::Respond;
        }

        // --- Decide where to point the car and how fast to go.
        const vec3 f=forward(p.yaw);
        vec3 aim=p.p+f*10.f;
        float wantSpeed=0;
        // 1.6.1 v4: faster pursuit from three stars up.
        const float topSpeed=36.f+2.5f*float(std::max(0,wanted.stars-2));
        // A chase across the grid follows the roads: unless both are on the same street (or
        // close), the unit routes over the junctions towards the suspect at pursuit speed.
        const vec3 rel=suspect-p.p;
        const bool sameStreet=std::abs(rel.x)<9.f||std::abs(rel.z)<9.f;
        int units=0;
        for(const auto& other:cops)if(other.active&&other.state==CopState::Chase)++units;
        const bool routed=cop.state==CopState::Chase&&!onFoot&&distance>38.f&&!sameStreet&&drivable(p.p);
        if(cop.state==CopState::Roadblock){
            wantSpeed=0;aim=p.p+f*10.f;
        }else if(cop.state==CopState::Chase&&!routed){
            aim=suspect+suspectVelocity*glm::clamp(distance/22.f,0.f,1.3f); // lead a moving target
            if(onFoot)wantSpeed=glm::clamp((distance-5.5f)*1.4f,0.f,13.f);
            else if(wanted.stars>=2&&cop.ramCooldown<=0)
                wantSpeed=std::min(topSpeed,suspectSpeed+5.f+2.f*float(wanted.stars)+(distance>25.f?8.f:0.f));
            else wantSpeed=distance>9.f?std::min(topSpeed-2.f,suspectSpeed+7.f):std::max(0.f,suspectSpeed-1.f);
            if(!onFoot&&wanted.stars>=2&&distance<70.f){
                // Pursuit roles: PIT from the rear quarter, cut off ahead, or ram from behind.
                const vec3 fs=forward(playerPose.yaw),rs=rightOf(fs);
                const float along=glm::dot(p.p-suspect,fs),across=glm::dot(p.p-suspect,rs);
                const int role=cop.role%3;
                if(suspectSpeed<5.f&&units>=2){
                    // Boxing in a slow suspect: behind, ahead and beside, then stop.
                    const vec3 spot=role==0?suspect-fs*6.2f:role==1?suspect+fs*6.4f:suspect+rs*(across>=0?3.4f:-3.4f);
                    aim=spot;
                    wantSpeed=glm::clamp((flatDistance(p.p,spot)-1.2f)*1.3f,0.f,12.f);
                    if(flatDistance(p.p,spot)<4.f)aim=p.p+f*10.f;
                }else if(role==0&&suspectSpeed>11.f){
                    const float side=across>=0.f?1.f:-1.f;
                    if(along>-5.f&&along<1.5f&&std::abs(across)<3.4f){
                        aim=suspect-fs*1.3f+suspectVelocity*.2f;     // turn in on the rear quarter
                        wantSpeed=suspectSpeed+3.f;
                    }else{
                        aim=suspect-fs*2.4f+rs*(side*2.3f)+suspectVelocity*.35f;
                        wantSpeed=std::min(topSpeed,suspectSpeed+(along<-5.f?7.f:2.f));
                    }
                }else if(role==1&&along<20.f){
                    aim=suspect+fs*(11.f+suspectSpeed*.5f);
                    wantSpeed=std::min(topSpeed,suspectSpeed+9.f);
                }
            }
        }else{
            vec3 destination=wanted.lastKnown;
            float cruise=24.f;
            if(routed){destination=suspect;cruise=std::min(topSpeed,suspectSpeed+10.f);}
            else if(cop.state==CopState::Search){
                // Nothing at the last known position: comb the junctions inside the search
                // area, a different one per unit and every few seconds.
                const vec3 centre=junctionNear(wanted.lastKnown);
                const int reach=std::max(1,int(wanted.searchRadius/TILE));
                const unsigned n=unsigned(id)*7919u+unsigned(sceneAge/7.f)*104729u;
                const vec3 beat=centre+vec3(float(int(n%unsigned(2*reach+1))-reach)*TILE,0,float(int((n/13u)%unsigned(2*reach+1))-reach)*TILE);
                destination=drivable(beat)?beat:centre;
                cruise=12.f;
            }else if(cop.state==CopState::Leave){
                destination=p.p+glm::normalize(p.p-suspect+vec3(.01f,0,0))*400.f;
                cruise=13.f;
            }
            if(flatDistance(p.p,cop.goal)<10.f)cop.goal=nextJunction(cop.goal,destination,f);
            const bool arriving=cop.state==CopState::Respond&&junctionNear(destination)==cop.goal&&flatDistance(p.p,destination)<TILE;
            if(arriving)aim=destination;
            else{
                const vec3 along=cop.goal-p.p;
                const float gap=glm::length(vec2(along.x,along.z));
                aim=cop.goal+(gap>14.f?rightOf(along/gap)*Lane:vec3(0)); // keep to the right-hand lane
                if(gap<17.f)cruise=std::min(cruise,9.5f);
            }
            wantSpeed=cruise;
        }
        const vec3 toAim=aim-p.p;
        float error=std::remainder(heading(toAim)-p.yaw,2*PI);
        if(std::abs(error)>.55f)wantSpeed=std::min(wantSpeed,8.f);
        if(std::abs(error)>1.3f)wantSpeed=std::min(wantSpeed,4.5f);
        for(const auto& walker:crowd.walkers()){
            if(!walker.active||walker.riding||(walker.down&&!walker.groundedFall))continue;
            const vec3 gap=walker.p-p.p;
            const float ahead=glm::dot(gap,f);
            if(ahead>1.8f&&ahead<7.f+v.speed*.6f&&std::abs(glm::dot(gap,rightOf(f)))<1.6f)
                wantSpeed=std::min(wantSpeed,std::sqrt(8.f*std::max(0.f,ahead-3.2f)));
        }
        if(cop.state==CopState::Reverse)wantSpeed=-5.5f;

        const float before=v.speed;
        const float pedal=wantSpeed<v.speed?12.f:6.8f+1.4f*float(std::max(0,wanted.stars-2));
        v.speed+=std::clamp(wantSpeed-v.speed,-12.f*dt,pedal*dt);
        v.slide=0;v.yawRate=0;
        const float yawLimit=std::min(1.55f,10.5f/std::max(4.f,std::abs(v.speed)));
        const float turn=std::abs(v.speed)<.25f?0.f:std::clamp(error*2.8f,-yawLimit,yawLimit);
        const float yaw=p.yaw+turn*dt;
        const vec3 velocity=forward(yaw)*v.speed;
        const vec3 next=p.p+velocity*dt;

        // --- Move, unless something is in the way.
        bool blocked=waterAt(next,sceneAge).has_value()||world.blocked(next,{.96f,2.15f},yaw,1.5f);
        for(size_t k=0;k<count&&!blocked;++k){
            if(k==j)continue;
            const auto hit=vehicleContact(next,yaw,.96f,bodies[k]);
            if(!hit)continue;
            blocked=true;
            const float closing=std::max(0.f,-glm::dot(velocity-hit->velocity,hit->normal));
            if(k!=0||closing<1.2f)continue;
            // Contact with the suspect's car: an ordinary two-body impact, mass against mass.
            solveChassisImpact(p,v,playerPose,playerCar,*hit);
            playerCar.pushedFor=0;
            ++telemetry.copRams;cop.ramCooldown=1.8f;
            // 1.6.1 v4: a PIT. Pushing the rear quarter sideways spins the suspect's car.
            if(cop.role%3==0&&wanted.stars>=2&&!onFoot&&suspectSpeed>11.f){
                const vec3 fs=forward(playerPose.yaw),rs=rightOf(fs);
                const float along=glm::dot(hit->point-playerPose.p,fs);
                const float side=glm::dot(p.p-playerPose.p,rs)>=0.f?1.f:-1.f;
                if(along<-.4f){
                    playerCar.yawRate+=side*std::clamp(closing*.32f,.9f,2.6f);
                    playerCar.slide+=side*std::min(4.f,closing*.35f);
                    ++telemetry.pits;
                    radioSay("UNIDADE: MANOBRA PIT!");
                }
            }
            if(closing>1.45f){
                damageBody(v,p,velocity,hit->normal,hit->point,closing*.85f);
                damageBody(playerCar,playerPose,hit->velocity,-hit->normal,hit->point,closing);
                const float strength=std::clamp(closing/43.f,.10f,1.f);
                emit(ImpactKind::Vehicle,hit->point,glm::normalize(velocity),closing,strength);
                fragments(hit->point,hit->normal,strength,ImpactKind::Vehicle);
            }
        }
        if(!blocked&&onFoot&&!down())blocked=carBlocksCapsule({next,yaw},ecs.get<Transform>(player).p,.29f,1.77f);
        if(!blocked){
            for(const auto& hit:crowd.sweep(p.p,next,yaw,{.96f,2.15f},velocity)){
                if(walkerImpact(hit,velocity)){blocked=true;break;}
                v.speed*=.96f;
            }
        }
        if(blocked){
            if(v.pushedFor<=0)v.speed=std::abs(v.speed)>3.f?v.speed*.2f:0.f;
        }else{p.p=next;p.yaw=yaw;}
        const bool trying=std::abs(wantSpeed)>3.f;
        cop.stuck=trying&&(blocked||std::abs(v.speed)<.7f)?cop.stuck+dt:std::max(0.f,cop.stuck-dt);
        if(cop.stuck>.8f){
            // Back away and try again, or drive forward again if the way behind is shut too.
            cop.stuck=0;
            if(cop.state==CopState::Reverse)cop.state=CopState::Respond;
            else{cop.state=CopState::Reverse;cop.reverse=1.3f;}
        }
        v.steer=glm::mix(v.steer,std::clamp(turn*.9f,-1.f,1.f),.15f);
        v.frontSteerAngle=v.steer*.35f;
        followTerrain(world,p,v,dt);
        if(distance<95.f)updateSuspension(world,p,v,(v.speed-before)/dt,turn,dt);
        bodies[j]=trafficBody(p,v);bodies[j].cop=id;
    }
}
}
