// LukasX Engine 1.6.0 - rigid props.
//
// Cones, crates, barrels, bins, tyres, dumpsters and concrete barriers are oriented
// boxes with mass and inertia. Contacts are found by testing box corners against the
// ground, city colliders, vehicles and other props, then solved with sequential
// impulses (the same family of solver the ragdoll uses).
//
// Vehicles take part with their real mass. The solver hands the car back the opposite
// impulse, so a 3 kg cone costs nothing and a 2.4 t barrier nearly stops a hatchback.
#include "sim.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace ax {
namespace {
using glm::mat3;
using glm::quat;
constexpr float Gravity=9.81f;
constexpr int Iterations=6;

struct Frame{vec3 c;mat3 r;vec3 half;};                 // an oriented box in world space
Frame frameOf(const Prop& prop){return {prop.p,glm::mat3_cast(prop.q),propSpec(prop.kind).half};}
vec3 toLocal(const Frame& f,vec3 world){return glm::transpose(f.r)*(world-f.c);}
bool inside(vec3 local,vec3 half){
    return std::abs(local.x)<half.x&&std::abs(local.y)<half.y&&std::abs(local.z)<half.z;
}
vec3 cornerOf(const Frame& f,int i){
    return f.c+f.r*(f.half*vec3(i&1?1.f:-1.f,i&2?1.f:-1.f,i&4?1.f:-1.f));
}
vec3 boxInverseInertia(vec3 half,float mass){
    const vec3 h2=half*half;
    return (3.f/mass)/vec3(h2.y+h2.z,h2.x+h2.z,h2.x+h2.y);
}
vec3 applyInverseInertia(const Prop& prop,const mat3& r,vec3 torque){
    const auto& spec=propSpec(prop.kind);
    return r*(boxInverseInertia(spec.half,spec.mass)*(glm::transpose(r)*torque));
}

// A point is inside a box. Decide which face it should leave through and how deep it is.
// Fast objects can be several faces deep in one step, so the relative velocity picks the
// face the point most recently crossed; slow ones fall back to the shallowest face.
struct Exit{vec3 normal{};float depth=0;};
Exit exitFace(vec3 local,vec3 half,vec3 velocity,bool bottom=true){
    Exit best;
    float bestTime=std::numeric_limits<float>::infinity(),shallow=std::numeric_limits<float>::infinity();
    Exit nearest;
    for(int k=0;k<3;++k){
        const float side=local[k]<0?-1.f:1.f;
        if(k==1&&side<0&&!bottom)continue;
        const float depth=half[k]-std::abs(local[k]);
        vec3 normal(0);normal[k]=side;
        if(depth<shallow){shallow=depth;nearest={normal,depth};}
        const float inward=-side*velocity[k];
        if(inward>.35f){
            const float time=depth/inward;
            if(time<bestTime&&time<.3f){bestTime=time;best={normal,depth};}
        }
    }
    return std::isfinite(bestTime)?best:nearest;
}

struct Contact{
    int a=-1,b=-1;          // prop indices; b < 0 is the world or a vehicle
    int vehicle=-1;         // index into the traffic snapshot
    vec3 point{},normal{};  // the normal pushes prop a away
    float depth=0,normalMass=0,lambda=0,friction=0,bounce=0,bias=0;
};
}

const PropSpec& propSpec(PropKind kind){
    // name, half size m, mass kg, friction, bounce, displaced volume m3, break speed m/s, colour, surface
    static const std::array<PropSpec,11> specs{{
        {"CONE",{.19f,.33f,.19f},3.2f,.55f,.30f,.012f,0,{1.f,.33f,.05f},Paint},
        {"CAIXOTE",{.42f,.42f,.42f},38.f,.62f,.12f,.13f,13.f,{.42f,.27f,.13f},Paint},
        {"TAMBOR",{.30f,.46f,.30f},62.f,.50f,.22f,.21f,0,{.07f,.20f,.38f},Metal},
        {"LIXEIRA",{.26f,.46f,.26f},24.f,.55f,.18f,.045f,0,{.075f,.25f,.19f},Paint},
        {"PNEU",{.33f,.13f,.33f},11.f,.85f,.55f,.030f,0,{.045f,.051f,.056f},Rubber},
        {"CACAMBA",{.95f,.62f,.58f},430.f,.58f,.08f,.30f,0,{.10f,.24f,.20f},Metal},
        {"BARREIRA",{1.45f,.42f,.26f},2400.f,.74f,.04f,1.05f,0,{.50f,.50f,.47f},Concrete},
        // 1.6.1 v2: a lamp post snapped off at the base by a car (pole only; arm and lamp are drawn on).
        {"POSTE",{.12f,2.6f,.12f},150.f,.60f,.10f,.09f,0,{.16f,.20f,.21f},Metal},
        // 1.6.1 v4: a birch snapped off by a car (trunk; the crown is drawn on).
        {"BIRCH",{.16f,3.15f,.16f},95.f,.70f,.08f,.18f,0,{.80f,.78f,.70f},Bark},
        {"PINE",{.24f,5.35f,.24f},420.f,.76f,.06f,1.25f,0,{.19f,.11f,.062f},Bark},
        {"OAK",{.30f,3.80f,.30f},635.f,.78f,.05f,1.70f,0,{.16f,.09f,.042f},Bark},
    }};
    return specs[size_t(kind)];
}

size_t Game::spawnProp(PropKind kind,vec3 position,float yaw,int tile,bool asleep){
    for(size_t i=0;i<props.size();++i){
        auto& prop=props[i];
        if(prop.active)continue;
        prop={};
        prop.kind=kind;prop.active=true;prop.asleep=asleep;prop.tile=tile;
        position.y=std::max(position.y,world.ground(position)+propSpec(kind).half.y);
        prop.p=prop.prev=position;
        prop.q=prop.oldQ=glm::angleAxis(-yaw,vec3(0,1,0));
        return i;
    }
    return props.size();
}

// Street furniture is placed per block from a hash of the tile, on the kerb side of the
// pavement so it stays clear of the pedestrian route. Blocks far behind are recycled.
void Game::streamProps(){
    if(scenario!=Scenario::City&&scenario!=Scenario::Pursuit)return;
    const vec3 around=focus().p;
    for(auto& prop:props){
        if(!prop.active||prop.tile<0)continue;
        const float x=float(prop.tile%GRID)*TILE-HALF+36.f,z=float(prop.tile/GRID)*TILE-HALF+36.f;
        if(std::abs(x-around.x)>TILE*3.6f||std::abs(z-around.z)>TILE*3.6f){
            propTiles[size_t(prop.tile)]=false;prop.active=false;
        }
    }
    const int cx=glm::clamp(int(std::floor((around.x+HALF)/TILE)),0,GRID-1);
    const int cz=glm::clamp(int(std::floor((around.z+HALF)/TILE)),0,GRID-1);
    for(int j=std::max(0,cz-2);j<=std::min(GRID-1,cz+2);++j)for(int i=std::max(0,cx-2);i<=std::min(GRID-1,cx+2);++i){
        const int tile=j*GRID+i;
        if(propTiles[size_t(tile)])continue;
        propTiles[size_t(tile)]=true;
        const float x=float(i)*TILE-HALF,z=float(j)*TILE-HALF;
        if(coastTile(i,j)!=Coast::Land||lakeArea({x+36.f,0,z+36.f})||biomeTile(i,j)!=Biome::City)continue;
        const unsigned hash=unsigned(i)*73856093u^unsigned(j)*19349663u;
        auto place=[&](PropKind kind,float a,float c,float yaw){spawnProp(kind,{x+a,0,z+c},yaw,tile);};
        if(hash%3==0)place(PropKind::Bin,19.2f,7.75f,0);
        if(hash%5==1){place(PropKind::Cone,27.6f,7.6f,0);place(PropKind::Cone,29.0f,7.6f,0);}
        if(hash%4==2){place(PropKind::Crate,58.f,7.85f,.2f);place(PropKind::Crate,59.f,7.85f,-.1f);}
        if(hash%6==3)place(PropKind::Dumpster,7.85f,44.f,PI*.5f);
        if(hash%7==4){place(PropKind::Barrel,7.75f,24.f,0);place(PropKind::Barrel,7.75f,24.75f,.6f);}
        if(hash%8==5)place(PropKind::Tyre,7.8f,58.f,0);
    }
}

void Game::breakProp(Prop& prop,vec3 velocity){
    std::uint32_t seed=std::uint32_t(nextDebris+17)*2654435761u;
    auto random=[&](){seed=seed*1664525u+1013904223u;return float(seed>>8)/16777216.f;};
    const auto& spec=propSpec(prop.kind);
    for(int i=0;i<16;++i){
        auto& piece=debris[nextDebris++%debris.size()];
        const vec3 scatter(random()*2-1,random(),random()*2-1);
        piece={};
        piece.p=piece.prev=prop.p+scatter*spec.half;
        piece.vel=velocity*.55f+scatter*(1.5f+random()*3.5f)+vec3(0,2.2f,0);
        piece.life=1.1f+random()*1.3f;piece.spin=random()*14.f;
        piece.size=vec3(.30f+random()*.34f,.035f,.09f+random()*.06f);
        piece.color=spec.color*(.75f+random()*.4f);piece.material=spec.surface;
    }
    prop.active=false;
    ++telemetry.propsBroken;
}

bool Game::propBlocksCapsule(vec3 feet,float radius,float height,vec3 push){
    bool blocked=false;
    for(auto& prop:props){
        if(!prop.active)continue;
        const vec3 gap=prop.p-feet;
        if(gap.x*gap.x+gap.z*gap.z>4.6f)continue;
        const Frame frame=frameOf(prop);
        // Closest point of the capsule's axis to the box centre, then a sphere test.
        const vec3 centre=feet+vec3(0,glm::clamp(prop.p.y-feet.y,radius,std::max(radius,height-radius)),0);
        const vec3 local=toLocal(frame,centre);
        const vec3 offset=local-glm::clamp(local,-frame.half,frame.half);
        if(glm::dot(offset,offset)>=radius*radius)continue;
        const auto& spec=propSpec(prop.kind);
        if(spec.mass>70.f){blocked=true;continue;}
        // Light enough to shove: a walking person passes on a share of their momentum.
        vec3 away(gap.x,0,gap.z);
        const float distance=glm::length(away);
        if(distance<.001f)continue;
        away/=distance;
        const float speed=glm::dot(push,away);
        if(speed<=0)continue;
        const float target=speed*(160.f/(80.f+spec.mass))*.62f;
        const float shortfall=target-glm::dot(prop.v,away);
        if(shortfall>0){
            prop.v+=away*shortfall;prop.asleep=false;prop.quiet=0;
            prop.w+=vec3(away.z,0,-away.x)*(shortfall*.9f);
        }
    }
    return blocked;
}

void Game::updatePanels(float dt,const Traffic& traffic,size_t count){
    for(auto& panel:panels){
        if(!panel.active)continue;
        panel.prev=panel.p;panel.previousOrientation=panel.orientation;
        panel.age+=dt;
        const vec3 half=panel.size*.5f;
        const float radius=glm::length(half);
        if(panel.sleeping){
            for(size_t i=0;i<count;++i){
                const auto& body=traffic[i];
                const vec3 gap=panel.p-body.p;
                const float reach=2.5f+radius+dt*glm::length(body.velocity);
                if(glm::dot(body.velocity,body.velocity)>.64f&&gap.x*gap.x+gap.z*gap.z<reach*reach&&
                   gap.y<body.height+radius&&gap.y>-radius){panel.sleeping=false;panel.quiet=0;break;}
            }
            if(panel.sleeping)continue;
        }
        const bool basin=coastAt(panel.p)!=Coast::Land||lakeArea(panel.p);
        const auto water=basin?waterAt(panel.p,sceneAge):std::nullopt;
        const bool immersed=water&&panel.p.y<water->surface;
        panel.velocity.y-=Gravity*dt;
        if(immersed){
            const float wet=glm::clamp((water->surface-panel.p.y)/std::max(.10f,radius),0.f,1.f);
            const float area=std::max({panel.size.x*panel.size.y,panel.size.x*panel.size.z,panel.size.y*panel.size.z});
            const float drag=std::min(12.f,90.f*area/panel.mass)*wet;
            panel.velocity=glm::mix(panel.velocity,water->flow*.55f,1.f-std::exp(-drag*dt));
            panel.angular*=std::exp(-3.f*wet*dt);
        }
        const bool rubber=panel.material==Rubber;
        const float substep=dt*.5f;
        bool supported=false;
        for(int step=0;step<2;++step){
            const auto basis=glm::mat3_cast(panel.orientation);
            const Frame frame{panel.p,basis,half};
            const auto localInertia=boxInverseInertia(half,panel.mass);
            const auto inertia=[&](vec3 torque){return basis*(localInertia*(glm::transpose(basis)*torque));};
            auto resolve=[&](vec3 arm,vec3 normal,vec3 surfaceVelocity,float restitution,float grip){
                auto denominator=[&](vec3 axis){const vec3 t=glm::cross(arm,axis);return 1.f/panel.mass+glm::dot(t,inertia(t));};
                auto push=[&](vec3 impulse){panel.velocity+=impulse/panel.mass;panel.angular+=inertia(glm::cross(arm,impulse));};
                vec3 relative=panel.velocity+glm::cross(panel.angular,arm)-surfaceVelocity;
                const float normalSpeed=glm::dot(relative,normal);
                if(normalSpeed>=0.f)return;
                const float impulse=-normalSpeed*(normalSpeed<-1.25f?1.f+restitution:1.f)/denominator(normal);
                push(normal*impulse);
                relative=panel.velocity+glm::cross(panel.angular,arm)-surfaceVelocity;
                const vec3 slide=relative-normal*glm::dot(relative,normal);
                const float length=glm::length(slide);
                if(length>.001f){const vec3 tangent=slide/length;push(-tangent*std::min(impulse*grip,length/denominator(tangent)));}
            };
            std::array<vec3,8> corners;
            for(int i=0;i<8;++i)corners[size_t(i)]=cornerOf(frame,i);
            vec3 movement=panel.velocity*substep;
            float earliest=1.f;
            vec3 hitNormal{},hitArm{};
            if(glm::dot(movement,movement)>.0081f){
                for(const vec3& corner:corners){
                    const vec3 arm=corner-panel.p;
                    vec3 normal;
                    const float toi=world.fastSphereSweep(corner,corner+movement+glm::cross(panel.angular,arm)*substep,.018f,normal);
                    if(toi<earliest){earliest=toi;hitNormal=normal;hitArm=arm;}
                }
                if(earliest<1.f)resolve(hitArm,hitNormal,{},rubber?.32f:.16f,.40f);
            }
            panel.p+=movement*std::max(0.f,earliest-.002f)+panel.velocity*(substep*(1.f-earliest));
            const float spin=glm::length(panel.angular);
            if(spin>40.f)panel.angular*=40.f/spin;
            const quat angular(0,panel.angular.x,panel.angular.y,panel.angular.z);
            panel.orientation=glm::normalize(panel.orientation+angular*panel.orientation*(.5f*substep));
            const Frame next{panel.p,glm::mat3_cast(panel.orientation),half};
            for(int i=0;i<8;++i)corners[size_t(i)]=cornerOf(next,i);
            float depth=0;
            for(const vec3& corner:corners){
                const float overlap=world.ground(corner)-corner.y;
                if(overlap<-.008f)continue;
                supported=true;
                depth=std::max(depth,overlap);
                resolve(corner-panel.p,{0,1,0},{},rubber?.42f:.17f,rubber?.78f:.53f);
            }
            panel.p.y+=depth;
            const auto collide=[&](const Frame& other,vec3 speed){
                vec3 normal{},arm{};float penetration=0;
                for(const vec3& corner:corners){
                    const vec3 local=toLocal(other,corner);
                    if(!inside(local,other.half))continue;
                    const vec3 relative=panel.velocity+glm::cross(panel.angular,corner-panel.p)-speed;
                    const Exit hit=exitFace(local,other.half,glm::transpose(other.r)*relative,false);
                    if(hit.depth>penetration){normal=other.r*hit.normal;penetration=hit.depth;arm=corner-panel.p;}
                }
                if(penetration<=0.f)return;
                resolve(arm,normal,speed,rubber?.26f:.13f,.42f);
                panel.p+=normal*std::min(.16f,penetration+.003f);
            };
            world.nearby({panel.p.x-radius,panel.p.z-radius},{panel.p.x+radius,panel.p.z+radius},[&](const Bounds& box){
                if(panel.p.x-radius>box.hi.x||panel.p.x+radius<box.lo.x||panel.p.y-radius>box.hi.y||
                   panel.p.y+radius<box.lo.y||panel.p.z-radius>box.hi.z||panel.p.z+radius<box.lo.z)return;
                collide({(box.lo+box.hi)*.5f,mat3(1),(box.hi-box.lo)*.5f},{});
            });
            // Let a fresh part clear the chassis it broke from before reacting to cars.
            if(panel.age>.12f)for(size_t i=0;i<count;++i){
                const auto& body=traffic[i];
                const vec3 gap=panel.p-body.p;
                if(std::abs(gap.x)>2.5f+radius||std::abs(gap.z)>2.5f+radius||gap.y>body.height+radius||gap.y<-radius)continue;
                const vec3 forwardAxis=forward(body.yaw),right(-forwardAxis.z,0,forwardAxis.x);
                const vec3 center=body.p+vec3(0,body.height*.5f+.10f,0)+body.velocity*(substep*float(step+1));
                collide({center,mat3(right,vec3(0,1,0),-forwardAxis),{body.width,body.height*.5f,2.15f}},body.velocity);
            }
            panel.angular*=std::exp(-(supported?(rubber?1.6f:5.4f):.20f)*substep);
            if(supported&&!rubber)panel.velocity*=std::exp(-1.5f*substep);
        }
        if(!immersed&&basin){
            const auto surface=waterAt(panel.p,sceneAge);
            if(surface&&panel.p.y<surface->surface&&panel.prev.y>=surface->surface)sprayWater(panel.p,panel.velocity,.23f);
        }
        const float energy=glm::dot(panel.velocity,panel.velocity)+radius*radius*.2f*glm::dot(panel.angular,panel.angular);
        panel.quiet=supported&&energy<.085f?panel.quiet+dt:0.f;
        if(panel.quiet>.40f){panel.sleeping=true;panel.velocity=panel.angular={};}
        if(panel.p.y<-45.f||std::abs(panel.p.x)>HALF||std::abs(panel.p.z)>HALF)panel.active=false;
    }
}

void Game::updateProps(float dt,const Traffic& traffic,size_t count){
    int live=0;
    for(auto& prop:props)if(prop.active){prop.prev=prop.p;prop.oldQ=prop.q;++live;}
    telemetry.activeProps=live;
    if(!live)return;

    // A sleeping prop costs nothing until a moving vehicle comes within reach.
    bool any=false;
    for(auto& prop:props){
        if(!prop.active)continue;
        if(prop.asleep){
            const float radius=glm::length(propSpec(prop.kind).half);
            for(size_t j=0;j<count;++j){
                if(glm::dot(traffic[j].velocity,traffic[j].velocity)<.09f)continue;
                const vec3 gap=traffic[j].p-prop.p;
                const float reach=2.5f+radius+dt*glm::length(traffic[j].velocity);
                if(gap.x*gap.x+gap.z*gap.z<reach*reach&&std::abs(gap.y)<3.f){prop.asleep=false;prop.quiet=0;break;}
            }
        }
        any|=!prop.asleep;
    }
    if(!any)return;

    // Vehicles as seen by the solver: a velocity that reacts, and 1/mass (0 = immovable).
    std::array<vec3,std::tuple_size<Traffic>::value> carVelocity{},carImpulse{};
    std::array<float,std::tuple_size<Traffic>::value> carInverse{},carInverseYaw{},carYaw{},carPeak{};
    auto& playerPose=ecs.get<Transform>(car);auto& playerCar=ecs.get<Vehicle>(car);
    for(size_t j=0;j<count;++j)carVelocity[j]=traffic[j].velocity;
    carInverse[0]=1.f/vehicleMass(playerCar);  // traffic on rails and parked cars act as infinitely heavy
    carInverseYaw[0]=12.f*carInverse[0]/(1.9f*1.9f+4.3f*4.3f);
    const float initialYaw=-(playerCar.steeringYaw+playerCar.yawRate);
    carYaw[0]=initialYaw;

    static thread_local std::vector<Contact> contacts;
    constexpr int Substeps=2;
    const float h=dt/float(Substeps);
    for(int step=0;step<Substeps;++step){
        // --- Forces: gravity, buoyancy and water drag.
        for(auto& prop:props){
            if(!prop.active||prop.asleep)continue;
            const auto& spec=propSpec(prop.kind);
            prop.v.y-=Gravity*h;
            const bool basin=coastAt(prop.p)!=Coast::Land||lakeArea(prop.p);
            const auto water=basin?waterAt(prop.p,sceneAge):std::nullopt;
            const float before=prop.immersion;
            prop.immersion=0;
            if(water){
                const Frame frame=frameOf(prop);
                // The box is split in eight cells, one per corner; each floats on its own,
                // which is what rights a crate and tilts it along the wave.
                for(int i=0;i<8;++i){
                    const vec3 corner=cornerOf(frame,i);
                    const float level=water->surface-((corner.x-prop.p.x)*water->normal.x+(corner.z-prop.p.z)*water->normal.z)/water->normal.y;
                    const float tall=std::max(.05f,std::abs(corner.y-prop.p.y));
                    const float under=glm::clamp((level-std::min(corner.y,prop.p.y))/tall,0.f,1.f);
                    if(under<=0)continue;
                    const vec3 lift(0,water->density*Gravity*spec.displacement*.125f*under,0);
                    prop.v+=lift*(h/spec.mass);
                    prop.w+=applyInverseInertia(prop,frame.r,glm::cross((corner-prop.p)*.5f,lift))*h;
                    prop.immersion+=.125f*under;
                }
                if(prop.immersion>0){
                    // Water drag grows with speed and with area per kilogram: it keeps a light crate
                    // from leaping out, while a concrete block drops straight to the bottom.
                    const float bluff=std::min(9.f,500.f*4.f*spec.half.x*spec.half.z/spec.mass);
                    const float drag=1.f-std::exp(-bluff*(.5f+glm::length(prop.v))*prop.immersion*h);
                    prop.v=glm::mix(prop.v,water->flow,drag);
                    prop.w*=std::exp(-2.6f*prop.immersion*h);
                    if(before<.08f&&prop.immersion>=.08f&&prop.v.y<-1.2f)
                        sprayWater(prop.p,prop.v,glm::clamp(spec.mass/90.f,.12f,.9f));
                }
            }
        }
        // --- Contacts.
        contacts.clear();
        for(int i=0;i<int(props.size());++i){
            auto& prop=props[size_t(i)];
            if(!prop.active||prop.asleep)continue;
            const Frame frame=frameOf(prop);
            const float radius=glm::length(frame.half);
            std::array<vec3,8> corners;
            for(int k=0;k<8;++k)corners[size_t(k)]=cornerOf(frame,k);
            auto pointVelocity=[&](vec3 point){return prop.v+glm::cross(prop.w,point-prop.p);};
            auto add=[&](vec3 point,vec3 normal,float depth,int other=-1,int vehicle=-1){
                Contact c;c.a=i;c.b=other;c.vehicle=vehicle;c.point=point;c.normal=normal;c.depth=depth;
                contacts.push_back(c);
            };
            for(const vec3& corner:corners){
                const float floor=world.ground(corner);
                if(corner.y<floor)add(corner,{0,1,0},floor-corner.y);
            }
            world.nearby({prop.p.x-radius,prop.p.z-radius},{prop.p.x+radius,prop.p.z+radius},[&](const Bounds& box){
                if(prop.p.y-radius>box.hi.y||prop.p.y+radius<box.lo.y)return;
                const vec3 centre=(box.lo+box.hi)*.5f,half=(box.hi-box.lo)*.5f;
                for(const vec3& corner:corners){
                    const vec3 local=corner-centre;
                    if(!inside(local,half))continue;
                    const Exit out=exitFace(local,half,pointVelocity(corner),false);
                    add(corner,out.normal,out.depth);
                }
                // Thin colliders such as lamp posts fit between the corners: test their edges too.
                const float y=glm::clamp(prop.p.y,box.lo.y,box.hi.y);
                for(float x:{box.lo.x,box.hi.x})for(float z:{box.lo.z,box.hi.z}){
                    const vec3 edge(x,y,z),local=toLocal(frame,edge);
                    if(!inside(local,frame.half))continue;
                    const Exit out=exitFace(local,frame.half,-(glm::transpose(frame.r)*pointVelocity(edge)));
                    add(edge,-(frame.r*out.normal),out.depth);
                }
            });
            for(size_t j=0;j<count;++j){
                const auto& body=traffic[j];
                const vec3 gap=prop.p-body.p;
                const float reach=radius+2.6f;
                if(gap.x*gap.x+gap.z*gap.z>reach*reach||gap.y>body.height+radius||gap.y<-radius-.2f)continue;
                const vec3 f=forward(body.yaw),r(-f.z,0,f.x);
                const vec3 half(body.width,body.height*.5f,2.15f);
                const vec3 centre=body.p+vec3(0,half.y,0);
                auto bodyLocal=[&](vec3 v){return vec3(glm::dot(v,r),v.y,glm::dot(v,f));};
                for(const vec3& corner:corners){
                    const vec3 local=bodyLocal(corner-centre);
                    if(!inside(local,half))continue;
                    const Exit out=exitFace(local,half,bodyLocal(pointVelocity(corner)-carVelocity[j]),false);
                    add(corner,r*out.normal.x+vec3(0,out.normal.y,0)+f*out.normal.z,out.depth,-1,int(j));
                }
                // The car's own outline against big props: corners and the middle of each side.
                const float y=body.p.y+std::min(.45f,body.height*.5f);
                for(vec2 edge:{vec2(-1,-1),vec2(1,-1),vec2(-1,1),vec2(1,1),vec2(0,-1),vec2(0,1),vec2(-1,0),vec2(1,0)}){
                    vec3 point=body.p+r*(edge.x*body.width)+f*(edge.y*2.15f);point.y=y;
                    const vec3 local=toLocal(frame,point);
                    if(!inside(local,frame.half))continue;
                    const Exit out=exitFace(local,frame.half,glm::transpose(frame.r)*(carVelocity[j]-pointVelocity(point)));
                    add(point,-(frame.r*out.normal),out.depth,-1,int(j));
                }
            }
            for(int k=0;k<int(props.size());++k){
                auto& other=props[size_t(k)];
                if(k==i||!other.active||(!other.asleep&&k<i))continue; // awake pairs are visited once
                const Frame otherFrame=frameOf(other);
                const float reach=radius+glm::length(otherFrame.half);
                const vec3 gap=other.p-prop.p;
                if(glm::dot(gap,gap)>reach*reach)continue;
                const size_t before=contacts.size();
                for(const vec3& corner:corners){
                    const vec3 local=toLocal(otherFrame,corner);
                    if(!inside(local,otherFrame.half))continue;
                    const vec3 relative=pointVelocity(corner)-other.v-glm::cross(other.w,corner-other.p);
                    const Exit out=exitFace(local,otherFrame.half,glm::transpose(otherFrame.r)*relative);
                    add(corner,otherFrame.r*out.normal,out.depth,k);
                }
                for(int n=0;n<8;++n){
                    const vec3 corner=cornerOf(otherFrame,n),local=toLocal(frame,corner);
                    if(!inside(local,frame.half))continue;
                    const vec3 relative=other.v+glm::cross(other.w,corner-other.p)-pointVelocity(corner);
                    const Exit out=exitFace(local,frame.half,glm::transpose(frame.r)*relative);
                    add(corner,-(frame.r*out.normal),out.depth,k);
                }
                if(contacts.size()>before&&other.asleep&&glm::dot(prop.v,prop.v)>.25f){other.asleep=false;other.quiet=0;}
            }
        }
        // --- Solve. Prepare the effective mass and the target speed of every contact.
        std::array<mat3,PropCount> basis;
        std::array<float,PropCount> speedBefore{};
        std::array<bool,PropCount> touching{};
        for(size_t i=0;i<props.size();++i)if(props[i].active){
            basis[i]=glm::mat3_cast(props[i].q);speedBefore[i]=glm::length(props[i].v);
        }
        auto velocityAt=[&](const Contact& c){
            const auto& a=props[size_t(c.a)];
            vec3 relative=a.v+glm::cross(a.w,c.point-a.p);
            if(c.b>=0){const auto& b=props[size_t(c.b)];relative-=b.v+glm::cross(b.w,c.point-b.p);}
            else if(c.vehicle>=0){
                const size_t j=size_t(c.vehicle);
                const vec3 arm=c.point-traffic[j].p;
                relative-=carVelocity[j]+glm::cross(vec3(0,carYaw[j],0),arm);
            }
            return relative;
        };
        auto push=[&](Contact& c,vec3 impulse){
            auto& a=props[size_t(c.a)];
            a.v+=impulse/propSpec(a.kind).mass;
            a.w+=applyInverseInertia(a,basis[size_t(c.a)],glm::cross(c.point-a.p,impulse));
            if(c.b>=0){
                auto& b=props[size_t(c.b)];
                if(!b.asleep){
                    b.v-=impulse/propSpec(b.kind).mass;
                    b.w-=applyInverseInertia(b,basis[size_t(c.b)],glm::cross(c.point-b.p,impulse));
                }
            }else if(c.vehicle>=0){
                const size_t j=size_t(c.vehicle);
                carVelocity[j]-=impulse*carInverse[j];
                carImpulse[j]-=impulse;
                carYaw[j]-=glm::cross(c.point-traffic[j].p,impulse).y*carInverseYaw[j];
            }
        };
        for(auto& c:contacts){
            const auto& a=props[size_t(c.a)];
            const auto& spec=propSpec(a.kind);
            touching[size_t(c.a)]=true;
            auto angular=[&](const Prop& body,const mat3& r){
                const vec3 arm=glm::cross(c.point-body.p,c.normal);
                return glm::dot(arm,applyInverseInertia(body,r,arm));
            };
            float inverse=1.f/spec.mass+angular(a,basis[size_t(c.a)]);
            float bounce=spec.bounce;
            if(c.b>=0){
                const auto& b=props[size_t(c.b)];
                if(!b.asleep)inverse+=1.f/propSpec(b.kind).mass+angular(b,basis[size_t(c.b)]);
                bounce=std::min(bounce,propSpec(b.kind).bounce);
            }else if(c.vehicle>=0){
                const size_t j=size_t(c.vehicle);
                const float arm=glm::cross(c.point-traffic[j].p,c.normal).y;
                inverse+=carInverse[j]+arm*arm*carInverseYaw[j];
            }
            c.normalMass=1.f/inverse;
            const float approach=glm::dot(velocityAt(c),c.normal);
            c.bounce=approach<-1.2f?-bounce*approach:0.f;
            c.bias=std::min(2.6f,.2f*std::max(0.f,c.depth-.012f)/h);
        }
        for(int iteration=0;iteration<Iterations;++iteration)for(auto& c:contacts){
            vec3 relative=velocityAt(c);
            const float normalSpeed=glm::dot(relative,c.normal);
            const float total=std::max(0.f,c.lambda+(std::max(c.bias,c.bounce)-normalSpeed)*c.normalMass);
            push(c,c.normal*(total-c.lambda));
            c.lambda=total;
            // Coulomb friction, limited by the normal impulse gathered so far.
            relative=velocityAt(c);
            const vec3 sliding=relative-c.normal*glm::dot(relative,c.normal);
            const float speed=glm::length(sliding);
            if(speed<1e-4f)continue;
            float grip=propSpec(props[size_t(c.a)].kind).friction;
            if(c.vehicle>=0)grip*=.55f;                 // painted steel is slippery
            const float room=std::max(0.f,grip*c.lambda-c.friction);
            const float amount=std::min(speed*c.normalMass,room);
            c.friction+=amount;
            push(c,sliding*(-amount/speed));
        }
        for(const auto& c:contacts){
            if(c.vehicle>=0)carPeak[size_t(c.vehicle)]=std::max(carPeak[size_t(c.vehicle)],c.lambda);
            for(int index:{c.a,c.b}){
                if(index<0)continue;
                auto& prop=props[size_t(index)];
                const auto& spec=propSpec(prop.kind);
                if(prop.active&&spec.breakSpeed>0&&c.lambda/spec.mass>spec.breakSpeed){
                    breakProp(prop,prop.v);
                    propHitPosition=c.point;propHitStrength=.55f;++propHitSerial;
                }
            }
        }
        // --- Integrate and decide who may go back to sleep.
        for(size_t i=0;i<props.size();++i){
            auto& prop=props[i];
            if(!prop.active||prop.asleep)continue;
            const float speed=glm::length(prop.v);
            if(speed>60.f)prop.v*=60.f/speed;
            const float turning=glm::length(prop.w);
            if(turning>28.f)prop.w*=28.f/turning;
            prop.w*=std::exp(-.35f*h);
            prop.p+=prop.v*h;
            const quat spin(0,prop.w.x,prop.w.y,prop.w.z);
            prop.q=glm::normalize(prop.q+(spin*prop.q)*(.5f*h));
            if(std::abs(prop.p.x)>HALF-3.f||std::abs(prop.p.z)>HALF-3.f||prop.p.y<-45.f){prop.active=false;continue;}
            if(speedBefore[i]<.6f&&speed>1.8f){
                ++telemetry.propHits;
                telemetry.heaviestPush=std::max(telemetry.heaviestPush,propSpec(prop.kind).mass);
            }
            const float energy=glm::dot(prop.v,prop.v)+.15f*glm::dot(prop.w,prop.w);
            prop.quiet=touching[i]&&energy<.035f&&prop.immersion<.02f?prop.quiet+h:0.f;
            if(prop.quiet>.55f){prop.asleep=true;prop.v=prop.w=vec3(0);}
        }
    }

    // --- Give the vehicles their share of the momentum.
    playerCar.yawRate-=carYaw[0]-initialYaw;
    if(glm::dot(carImpulse[0],carImpulse[0])>1.f){
        const float inverse=carInverse[0];
        const vec3 kick=carImpulse[0]*inverse;
        const vec3 f=forward(playerPose.yaw),r(-f.z,0,f.x);
        const vec3 before=vehicleVelocity(playerPose,playerCar);
        playerCar.speed+=glm::dot(kick,f);
        playerCar.slide-=glm::dot(kick,r);
        const float jolt=glm::length(kick);
        if(jolt>1.45f){
            // Same damage path as hitting a wall at the speed the car actually lost.
            const vec3 normal=kick/jolt;
            const vec3 point=playerPose.p-normal*1.6f+vec3(0,.55f,0);
            playerCar.hit=true;
            damageBody(playerCar,playerPose,before,normal,point,jolt);
            if(jolt>4.f){
                const float strength=std::clamp(jolt/30.f,.10f,1.f);
                emit(ImpactKind::Vehicle,point,-normal,jolt,strength);
                fragments(point,normal,strength*.6f,ImpactKind::Vehicle);
            }
        }
        if(jolt>.05f){propHitPosition=playerPose.p;propHitStrength=std::clamp(jolt*.22f+.12f,0.f,1.f);++propHitSerial;}
    }
    for(size_t j=1;j<count;++j){
        // A driver on rails does not feel the impulse, but notices having hit something solid.
        if(carPeak[j]<900.f||traffic[j].driver<0)continue;
        auto& driver=drivers[size_t(traffic[j].driver)];
        driver.hazard=std::max(driver.hazard,.7f);
        driver.vehicle.damage=std::min(1.f,driver.vehicle.damage+carPeak[j]/60000.f);
    }
}

void appendProp(std::vector<Item>& out,const Prop& prop,float alpha){
    const auto& spec=propSpec(prop.kind);
    const mat4 pose=glm::translate(mat4(1),glm::mix(prop.prev,prop.p,alpha))*glm::mat4_cast(glm::slerp(prop.oldQ,prop.q,alpha));
    const vec3 size=spec.half*2.f,dark(.075f,.085f,.09f);
    auto add=[&](vec3 centre,vec3 extent,vec3 colour,Surface surface,float turn=0,ItemMesh mesh=ItemMesh::Box){
        auto item=box(centre,extent,colour,surface,turn==0?pose:glm::rotate(pose,turn,vec3(0,1,0)));
        item.mesh=mesh;
        out.push_back(item);
    };
    switch(prop.kind){
    case PropKind::Cone:
        add({0,-.305f,0},{.40f,.05f,.40f},dark,Rubber);
        add({0,-.10f,0},{.25f,.36f,.25f},spec.color,spec.surface);
        add({0,.19f,0},{.14f,.28f,.14f},spec.color,spec.surface);
        add({0,.03f,0},{.21f,.08f,.21f},{.82f,.84f,.80f},Paint);
        break;
    case PropKind::Crate:
        add({},size,spec.color,spec.surface);
        for(float y:{-.27f,.27f})add({0,y,0},{size.x+.03f,.09f,size.z+.03f},spec.color*.62f,spec.surface);
        break;
    case PropKind::Barrel:
        add({},{.52f,size.y,.52f},spec.color,spec.surface);
        add({},{.52f,size.y,.52f},spec.color,spec.surface,PI*.25f);
        for(float y:{-.27f,.27f})add({0,y,0},{.60f,.05f,.60f},dark,Metal);
        break;
    case PropKind::Bin:
        add({0,-.03f,0},{size.x,size.y-.06f,size.z},spec.color,spec.surface);
        add({0,.43f,0},{size.x+.07f,.07f,size.z+.07f},dark,Metal);
        break;
    case PropKind::Tyre:
        add({},{.58f,size.y,.58f},spec.color,spec.surface);
        add({},{.58f,size.y,.58f},spec.color,spec.surface,PI*.25f);
        break;
    case PropKind::Dumpster:
        add({0,-.05f,0},{size.x,size.y-.10f,size.z},spec.color,spec.surface);
        add({0,.56f,0},{size.x+.05f,.10f,size.z+.05f},dark,Metal);
        for(float x:{-.97f,.97f})add({x,.22f,0},{.07f,.12f,.50f},dark,Metal);
        break;
    case PropKind::LampPost:
        // Local -z is the side the arm reaches out over the road.
        add({},size,spec.color,spec.surface);
        add({0,2.6f,-.75f},{.22f,.16f,1.65f},{.18f,.21f,.22f},Metal);
        add({0,2.54f,-1.45f},{.59f,.10f,.40f},{.30f,.22f,.12f},Paint);  // the bulb went out
        break;
    case PropKind::Sapling:
        add({},size,spec.color,spec.surface);
        add({0,1.3f,0},{2.35f,2.9f,2.24f},{.13f,.25f,.065f},Foliage,0,ItemMesh::Canopy);
        add({.3f,2.5f,.2f},{1.55f,1.6f,1.46f},{.15f,.28f,.08f},Foliage,.6f,ItemMesh::Canopy);
        break;
    case PropKind::FallenPine:
        add({},size,spec.color,spec.surface);
        add({0,-.6f,0},{3.7f,4.9f,3.7f},{.040f,.105f,.060f},Foliage,0,ItemMesh::Conifer);
        add({0,1.2f,0},{2.9f,4.6f,2.8f},{.045f,.12f,.069f},Foliage,.42f,ItemMesh::Conifer);
        add({0,3.05f,0},{1.9f,4.8f,1.9f},{.053f,.132f,.074f},Foliage,0,ItemMesh::Conifer);
        break;
    case PropKind::FallenOak:
        add({},size,spec.color,spec.surface);
        add({-.74f,.9f,.2f},{3.8f,3.1f,4.4f},{.065f,.16f,.055f},Foliage,0,ItemMesh::Canopy);
        add({.70f,1.7f,-.12f},{3.9f,3.4f,3.7f},{.075f,.18f,.061f},Foliage,.60f,ItemMesh::Canopy);
        add({.06f,2.83f,-.5f},{3.3f,2.0f,3.f},{.083f,.20f,.071f},Foliage,.4f,ItemMesh::Canopy);
        break;
    case PropKind::Barrier:
        add({0,-.27f,0},{size.x,.30f,size.z},spec.color,spec.surface);
        add({0,.14f,0},{size.x,.56f,.24f},spec.color*.94f,spec.surface);
        for(float x:{-1.05f,-.35f,.35f,1.05f})add({x,.20f,0},{.34f,.26f,.25f},{.74f,.28f,.026f},Paint);
        break;
    }
}
}
