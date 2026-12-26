#include "sim.hpp"
#include "terrain.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace ax {
bool lakeArea(vec3 p){
    for(const auto& lake:LakeBasins){
        const vec2 offset=vec2(p.x,p.z)-lake.center;
        if(offset.x>=-LakePatchHalf&&offset.x<LakePatchHalf&&offset.y>=-LakePatchHalf&&offset.y<LakePatchHalf)return true;
    }
    return false;
}
float lakeFloor(vec3 p){
    const auto& lake=LakeBasins[p.x<0?1u:0u];
    const float distance=glm::length(vec2(p.x,p.z)-lake.center);
    return -lake.depth*(1.f-glm::smoothstep(lake.radius*.57f,lake.radius,distance));
}
namespace {
float smooth(float a,float b,float x){const float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3-2*t);}
}
float coastDistance(vec3 p){
    // Island body: a squashed, wobbly circle centred north of the old downtown.
    const float dx=p.x+60.f,dz=(p.z+220.f)*1.16f;
    const float r=std::sqrt(dx*dx+dz*dz),a=std::atan2(dz,dx);
    const float R=1870.f+105.f*std::sin(3*a+.9f)+80.f*std::sin(5*a+2.3f)+50.f*std::sin(9*a+.4f)+28.f*std::sin(14*a+1.7f);
    const float island=r-R;
    // South coast: the old straight beach around x = 0, two peninsulas further out, a gentle wave.
    const float ax=std::abs(p.x),k=(ax-930.f)/200.f;
    const float shoreZ=CoastStart+330.f*std::exp(-k*k)+40.f*std::sin(p.x/97.f)*smooth(450.f,620.f,ax);
    const float south=p.z-shoreZ;
    // Eastern cape: a tapered capsule.
    const vec2 ca(1500.f,-700.f),cb(1880.f,-900.f),q(p.x,p.z);
    const float t=std::clamp(glm::dot(q-ca,cb-ca)/glm::dot(cb-ca,cb-ca),0.f,1.f);
    const float cape=glm::length(q-ca-t*(cb-ca))-(120.f-50.f*t);
    // Three bays bitten out of the shore.
    const float bay1=230.f-glm::length(q-vec2(-1720.f,-640.f));
    const float bay2=260.f-glm::length(q-vec2(430.f,-1800.f));
    const float bay3=170.f-glm::length(q-vec2(1880.f,150.f));
    const float body=std::max({std::min(std::max(island,south),cape),bay1,bay2,bay3});
    // Safety: never closer than 170 m to the edge of the grid.
    const float edge=std::max(std::abs(p.x),std::abs(p.z))-(HALF-170.f);
    return std::max(body,edge);
}
namespace {
const std::vector<Coast>& coastTiles(){
    static const std::vector<Coast> table=[]{
        std::vector<Coast> t(size_t(GRID*GRID));
        for(int j=0;j<GRID;++j)for(int i=0;i<GRID;++i){
            const float x=float(i)*TILE-HALF-7.f,z=float(j)*TILE-HALF-7.f;
            float lo=1e9f,hi=-1e9f;
            for(int b=0;b<=12;++b)for(int a=0;a<=12;++a){
                const float d=coastDistance({x+float(a)*6.f,0,z+float(b)*6.f});
                lo=std::min(lo,d);hi=std::max(hi,d);
            }
            t[size_t(j*GRID+i)]=hi<-5.f?Coast::Land:lo>2.f?Coast::Sea:Coast::Shore;
        }
        return t;
    }();
    return table;
}
}
Coast coastTile(int i,int j){
    if(i<0||j<0||i>=GRID||j>=GRID)return Coast::Sea;
    return coastTiles()[size_t(j*GRID+i)];
}
Coast coastAt(vec3 p){
    return coastTile(int(std::floor((p.x+7.f+HALF)/TILE)),int(std::floor((p.z+7.f+HALF)/TILE)));
}
bool seaArea(vec3 p){
    switch(coastAt(p)){
        case Coast::Land:return false;
        case Coast::Sea:return true;
        default:return coastDistance(p)>=0.f;
    }
}
// 1.6.1 v4: the mountains are not part of the street grid (the mountain road is driven, not routed).
float dangerWater(vec3 p){
    if(!seaArea(p))return -1000.f;
    const float edge=std::max(std::abs(p.x),std::abs(p.z))-(HALF-140.f);
    return std::max(coastDistance(p)-DangerCoast,edge);
}
bool cityGround(vec3 p){return coastAt(p)==Coast::Land&&!lakeArea(p)&&biomeAt(p)!=Biome::Mountain;}
float pierDeck(vec3 p){
    for(const auto& pier:Piers)
        if(p.x>=pier.lo.x&&p.x<=pier.hi.x&&p.z>=pier.lo.y&&p.z<=pier.hi.y&&p.y>pier.deck-1.6f)
            return pier.deck*std::min(1.f,(p.z-pier.lo.y)/PierRamp);   // a ramp up from the sand
    return -1000.f;
}
float seaFloor(vec3 p){
    const float shore=std::max(0.f,coastAt(p)==Coast::Land?0.f:coastDistance(p));
    return -std::min(28.f,shore*(.118f+shore*.00092f));
}
float waterLevel(WaterKind kind){return kind==WaterKind::Sea?-.72f:-.83f;}
const std::array<Wave,4>& wavesFor(WaterKind kind){
    // Angular frequencies use the deep-water dispersion relation omega^2 = g |k|.
    static const std::array<Wave,4> sea{{
        {.34f,.104f,-.259f,1.65f},{.14f,-.242f,-.288f,1.92f},
        {.068f,.375f,-.315f,2.19f},{.034f,-.44f,-.641f,2.76f}
    }};
    static const std::array<Wave,4> lake{{
        {.065f,.264f,-.23f,1.85f},{.032f,-.31f,-.37f,2.18f},
        {.016f,.48f,-.43f,2.52f},{.009f,-.65f,.70f,3.06f}
    }};
    return kind==WaterKind::Sea?sea:lake;
}
std::optional<WaterSample> waterAt(vec3 p,float time){
    const bool sea=seaArea(p);
    if(!sea&&!lakeArea(p))return {};
    const WaterKind kind=sea?WaterKind::Sea:WaterKind::Lake;
    float height=waterLevel(kind),dx=0,dz=0;
    vec3 flow=sea?vec3(.18f,0,-.10f):vec3(.035f,0,0);
    for(const auto& w:wavesFor(kind)){
        const float phase=w.kx*p.x+w.kz*p.z-w.omega*time;
        const float sine=std::sin(phase),cosine=std::cos(phase);
        height+=w.amplitude*sine;
        dx+=w.amplitude*w.kx*cosine;dz+=w.amplitude*w.kz*cosine;
        const float horizontal=w.amplitude*w.omega*sine/std::sqrt(w.kx*w.kx+w.kz*w.kz);
        flow+=vec3(horizontal*w.kx,-w.amplitude*w.omega*cosine,horizontal*w.kz);
    }
    if(height<=(sea?seaFloor(p):lakeFloor(p))+.005f)return {};
    return WaterSample{height,sea?1025.f:998.f,glm::normalize(vec3(-dx,1,-dz)),flow,kind};
}

void Game::waterVehicle(Transform& pose,Vehicle& vehicle,float dt,bool playerCar){
    if(coastAt(pose.p)==Coast::Land&&!lakeArea(pose.p)&&vehicle.immersion==0.f&&
       vehicle.verticalSpeed==0.f&&vehicle.flood==0.f&&pose.p.y>=0.f)return;
    const auto& spec=vehicleSpec(vehicle.model);
    const bool boat=isBoat(vehicle);
    // Cargo counts: the hull displaces the same volume, so a loaded vehicle sits lower.
    const float mass=vehicleMass(vehicle);
    const vec3 f=forward(pose.yaw),r(-f.z,0,f.x);
    const float previous=vehicle.immersion;
    const float volume=boat?spec.hull*(1.f-.82f*vehicle.flood):
        glm::mix(1.12f+.95f*spec.mass/1000.f,.36f+.10f*spec.mass/1000.f,vehicle.flood);
    const float floor=world.ground(pose.p);
    float wet=0,force=0,pitchForce=0,rollForce=0,surfaceSum=0;
    int surfaceCount=0;
    vec3 flow{};
    for(float x:{-.78f,.78f})for(float z:{-1.51f,0.f,1.51f}){
        const vec3 cell=pose.p+r*x-f*z;
        const auto water=waterAt(cell,sceneAge);
        if(!water)continue;
        if(boat){surfaceSum+=water->surface;++surfaceCount;}
        const float base=pose.p.y+.20f-vehicle.waterPitch*z+vehicle.waterRoll*x;
        const float coverage=std::clamp((water->surface-base)/.71f,0.f,1.f);
        wet+=coverage;flow+=water->flow*coverage;
        const float uplift=water->density*9.81f*(volume/6.f)*coverage;
        force+=uplift;pitchForce-=z*uplift;rollForce+=x*uplift;
    }
    if(wet>0)flow/=wet;
    vehicle.immersion=wet/6.f;
    const float coverage=vehicle.immersion;
    const float speed=std::abs(vehicle.speed);
    if(coverage>.045f&&previous<=.045f){
        if(playerCar)++telemetry.waterEntries;
        if(playerCar||glm::distance(pose.p,focus().p)<55.f)
            sprayWater(pose.p+f*.6f,vehicleVelocity(pose,vehicle),std::clamp(speed*.062f,.22f,1.f));
        if(speed>15.f&&!boat){
            const float extra=(speed-15.f)*.014f;
            vehicle.damage=std::min(1.f,vehicle.damage+extra);
            vehicle.dents[0]=std::min(1.f,vehicle.dents[0]+extra*.72f);
            vehicle.wobble=std::min(1.5f,vehicle.wobble+extra*2.6f);
        }
    }
    if(boat){
        // A hull is built to sit in water. It only takes water in once it is holed.
        if(vehicle.damage>.55f&&coverage>.1f)vehicle.flood=std::min(1.f,vehicle.flood+dt*.06f*vehicle.damage);
        // 1.6.1 v4: past the safe limit the open sea swamps the boat: waves break over the
        // sides faster the further out it goes, it settles stern-first, lists and goes under.
        const float danger=dangerWater(pose.p);
        if(danger>0.f&&coverage>.02f)
            vehicle.flood=std::min(1.f,vehicle.flood+dt*(.045f+.11f*glm::smoothstep(0.f,150.f,danger)));
        else if(danger<-150.f&&vehicle.flood>0.f&&vehicle.damage<.55f)
            vehicle.flood=std::max(0.f,vehicle.flood-.012f*dt);   // bailing out in calm water
        vehicle.waterStall=vehicle.flood>.62f;
    }else if(coverage>.21f){
        const float breach=vehicle.damage+(vehicle.windshieldBroken?.48f:0.f)+(vehicle.doorGone?.35f:0.f);
        vehicle.flood=std::min(1.f,vehicle.flood+dt*(.059f+.23f*breach)*coverage);
        vehicle.waterStall=true;
    }else if(coverage<.065f){
        vehicle.flood=std::max(0.f,vehicle.flood-.10f*dt);
        if(vehicle.flood<.62f)vehicle.waterStall=false;
    }
    // Hydrodynamic lift grows with forward speed squared and vanishes as the hull leaves the water.
    const float planingSpeed=boat?std::max(0.f,vehicle.speed-3.5f):0.f;
    const float planing=std::min(6.2f,.047f*planingSpeed*planingSpeed)*glm::smoothstep(.012f,.16f,coverage);
    const float vertical=force/mass-9.81f+planing;
    // A moving hull filters short waves rather than inheriting the full vertical velocity of each crest.
    const float planingBlend=glm::smoothstep(4.f,13.f,planingSpeed);
    const float surfaceSpeed=flow.y*(1.f-.76f*planingBlend);
    const float gap=surfaceCount?pose.p.y+.20f-surfaceSum/float(surfaceCount):1.f;
    const float closeToSurface=1.f-glm::smoothstep(.35f,.8f,gap);
    const float heaveDrag=boat?glm::mix(15.f*coverage,8.f*closeToSurface,planingBlend):3.7f*coverage;
    vehicle.verticalSpeed+=(vertical-(vehicle.verticalSpeed-surfaceSpeed)*heaveDrag)*dt;
    pose.p.y+=vehicle.verticalSpeed*dt;
    if(pose.p.y<=floor){
        pose.p.y=floor;
        vehicle.verticalSpeed=0;
    }
    if(boat&&vehicle.flood>.05f){
        // Water inside runs to the stern and to one side.
        pitchForce+=vehicle.flood*mass*9.81f*.42f;
        rollForce+=vehicle.flood*mass*9.81f*.10f;
    }
    const float pitchInertia=mass*1.58f,rollInertia=mass*.56f;
    vehicle.waterPitchRate+=(pitchForce/pitchInertia-4.4f*vehicle.waterPitchRate-4.f*vehicle.waterPitch)*dt;
    vehicle.waterRollRate+=(rollForce/rollInertia-4.9f*vehicle.waterRollRate-4.f*vehicle.waterRoll)*dt;
    vehicle.waterPitch=std::clamp(vehicle.waterPitch+vehicle.waterPitchRate*dt,-.32f,.32f);
    vehicle.waterRoll=std::clamp(vehicle.waterRoll+vehicle.waterRollRate*dt,-.43f,.43f);
    if(boat){
        // Hull drag is part of stepBoat; here the boat only drifts with the current.
        // Heavy seas past the limit: a swamped boat makes little headway.
        if(const float danger=dangerWater(pose.p);danger>0.f){
            const float top=glm::mix(20.f,3.5f,glm::smoothstep(0.f,110.f,danger))*(1.f-.7f*vehicle.flood);
            if(std::abs(vehicle.speed)>top)vehicle.speed=glm::mix(vehicle.speed,std::copysign(top,vehicle.speed),1.f-std::exp(-2.5f*dt));
        }
        if(coverage>.01f){
            const float carry=1.f-std::exp(-.35f*coverage*dt);
            vehicle.speed=glm::mix(vehicle.speed,glm::dot(flow,f),carry);
            vehicle.slide=glm::mix(vehicle.slide,-glm::dot(flow,r),carry);
            if(playerCar&&speed>4.f&&int(sceneAge*20.f)!=int((sceneAge-dt)*20.f))
                sprayWater(pose.p-f*2.1f,vehicleVelocity(pose,vehicle)*.35f,.24f+.03f*speed);
        }
    }else if(coverage>.01f){
        const float drag=std::exp(-(1.05f+.26f*speed)*coverage*dt*1520.f/mass);
        vehicle.speed=glm::mix(glm::dot(flow,f),vehicle.speed,drag);
        vehicle.slide=glm::mix(-glm::dot(flow,r),vehicle.slide,std::pow(drag,1.35f));
        vehicle.yawRate*=std::pow(drag,1.7f);
        vehicle.steeringYaw*=std::pow(drag,1.7f);
        if(playerCar&&speed>2.4f&&int(sceneAge*16.f)!=int((sceneAge-dt)*16.f))
            sprayWater(pose.p-f*.86f,vehicleVelocity(pose,vehicle)*.42f,.20f+.033f*speed);
    }
}

void Game::sprayWater(vec3 origin,vec3 velocity,float strength){
    const auto water=waterAt(origin,sceneAge);
    if(!water)return;
    std::uint32_t rng=std::uint32_t(nextSpray+1)*21241483u;
    auto random=[&](){rng=rng*1664525u+1013904223u;return float(rng>>8)/16777216.f;};
    const int count=3+int(18.f*std::clamp(strength,0.f,1.f));
    origin.y=water->surface+.045f;
    for(int i=0;i<count;++i){
        auto& drop=spray[nextSpray++%spray.size()];
        const vec3 spread(random()-.5f,random(),random()-.5f);
        drop={};
        drop.p=drop.prev=origin+vec3(spread.x*.85f,0,spread.z*.85f);
        drop.v=spread*(1.8f+strength*6.f)+velocity*.15f+water->flow+vec3(0,.40f,0);
        drop.life=.26f+random()*.71f;
        drop.radius=.035f+random()*(.047f+strength*.12f);
    }
}

void Game::updateWaterEffects(float dt){
    for(auto& drop:spray){
        if(drop.age>=drop.life)continue;
        drop.prev=drop.p;drop.age+=dt;drop.v.y-=9.81f*dt;
        drop.p+=drop.v*dt;
        const auto water=waterAt(drop.p,sceneAge);
        if((water&&drop.p.y<water->surface-.03f)||drop.p.y<world.ground(drop.p))
            drop.age=drop.life;
    }
}
}
