#include "ragdoll.hpp"
#include "sim.hpp"
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ax {
namespace {
using glm::quat;
constexpr int N=Ragdoll::boneCount;
enum class Limit { Root, Spine, Neck, Shoulder, Elbow, Wrist, Hip, Knee, Ankle };
struct BoneDef{
    int parent;
    vec3 center,size,anchor;
    float mass,radius;
    int capsuleAxis;
    Limit limit;
};
const std::array<BoneDef,N> bone{{
    {-1,{0,.872f,0},{.34f,.20f,.24f},{},11.f,.104f,0,Limit::Root},
    {0,{0,1.026f,0},{.31f,.15f,.21f},{0,.963f,0},7.f,.086f,0,Limit::Spine},
    {1,{0,1.158f,0},{.36f,.15f,.23f},{0,1.092f,0},8.f,.094f,0,Limit::Spine},
    {2,{0,1.300f,0},{.405f,.17f,.25f},{0,1.228f,0},10.f,.104f,0,Limit::Spine},
    {3,{0,1.535f,-.009f},{.225f,.278f,.222f},{0,1.397f,-.006f},5.f,.111f,1,Limit::Neck},
    {3,{-.263f,1.218f,0},{.147f,.294f,.159f},{-.245f,1.361f,0},2.3f,.073f,1,Limit::Shoulder},
    {5,{-.280f,.947f,0},{.125f,.248f,.132f},{-.273f,1.077f,0},1.4f,.063f,1,Limit::Elbow},
    {6,{-.283f,.766f,0},{.109f,.130f,.110f},{-.282f,.825f,0},.55f,.052f,1,Limit::Wrist},
    {3,{.263f,1.218f,0},{.147f,.294f,.159f},{.245f,1.361f,0},2.3f,.073f,1,Limit::Shoulder},
    {8,{.280f,.947f,0},{.125f,.248f,.132f},{.273f,1.077f,0},1.4f,.063f,1,Limit::Elbow},
    {9,{.283f,.766f,0},{.109f,.130f,.110f},{.282f,.825f,0},.55f,.052f,1,Limit::Wrist},
    {0,{-.112f,.649f,0},{.167f,.386f,.177f},{-.111f,.837f,0},7.f,.083f,1,Limit::Hip},
    {11,{-.113f,.277f,0},{.133f,.366f,.145f},{-.113f,.460f,0},3.55f,.068f,1,Limit::Knee},
    {12,{-.113f,.069f,-.056f},{.153f,.131f,.259f},{-.113f,.108f,0},1.03f,.065f,2,Limit::Ankle},
    {0,{.112f,.649f,0},{.167f,.386f,.177f},{.111f,.837f,0},7.f,.083f,1,Limit::Hip},
    {14,{.113f,.277f,0},{.133f,.366f,.145f},{.113f,.460f,0},3.55f,.068f,1,Limit::Knee},
    {15,{.113f,.069f,-.056f},{.153f,.131f,.259f},{.113f,.108f,0},1.03f,.065f,2,Limit::Ankle},
}};
vec3 capped(vec3 x,float top){
    const float n=glm::dot(x,x);
    return n>top*top?x*(top/std::sqrt(n)):x;
}
template<class Body> void updateInertia(Body& b){
    const auto r=glm::mat3_cast(b.q);
    b.worldInvI=glm::mat3(r[0]*b.invI.x,r[1]*b.invI.y,r[2]*b.invI.z)*glm::transpose(r);
}
template<class Body> vec3 inverseInertia(const Body& b,vec3 x){return b.worldInvI*x;}
template<class Body> float effective(const Body& b,vec3 r,vec3 n){
    vec3 rxn=glm::cross(r,n);
    return b.invMass+glm::dot(rxn,inverseInertia(b,rxn));
}
template<class Body> void apply(Body& b,vec3 r,vec3 j){
    b.v+=j*b.invMass;b.w+=inverseInertia(b,glm::cross(r,j));
}
vec3 rotationVector(quat q){
    if(q.w<0)q=-q;
    vec3 xyz(q.x,q.y,q.z);
    float len=glm::length(xyz);
    return len<1e-6f?2.f*xyz:xyz*(2.f*std::atan2(len,q.w)/len);
}
struct AngularLimit {
    vec3 lo,hi;
    float cone=0;
    bool hinge=false;
};
AngularLimit angularLimit(Limit k){
    switch(k){
    case Limit::Spine:return {{-.36f,-.31f,-.34f},{.33f,.31f,.34f},.42f};
    // 1.6.1 v4: tighter neck and pure hinges for elbows and knees (a few hundredths of a
    // radian of play off-axis instead of 0.13-0.16), no hyperextension past 0.05 rad.
    case Limit::Neck:return {{-.62f,-.70f,-.45f},{.58f,.70f,.45f},.74f};
    case Limit::Shoulder:return {{-1.9f,-1.16f,-1.75f},{1.93f,1.16f,1.75f},1.86f};
    case Limit::Elbow:return {{-.08f,-.08f,-.08f},{2.41f,.08f,.08f},0,true};
    case Limit::Wrist:return {{-.67f,-.57f,-.36f},{.66f,.57f,.36f},.69f};
    case Limit::Hip:return {{-1.08f,-.49f,-.62f},{1.13f,.49f,.62f},1.12f};
    case Limit::Knee:return {{-2.38f,-.08f,-.08f},{.08f,.08f,.08f},0,true};
    case Limit::Ankle:return {{-.73f,-.32f,-.27f},{.51f,.32f,.27f},.71f};
    default:return {{},{},0};
    }
}
vec3 angularCoordinates(quat q,const AngularLimit& l){
    if(l.hinge){
        // 1.6.1 v4: a hinge is a twist about its x axis plus a small off-axis remainder, so a
        // deeply bent knee or elbow does not show up as sideways bend.
        if(q.w<0)q=-q;
        quat bend(q.w,q.x,0,0);
        const float n2=glm::dot(bend,bend);
        bend=n2>1e-7f?bend/std::sqrt(n2):quat(1,0,0,0);
        const vec3 rest=rotationVector(glm::conjugate(bend)*q);
        return {rotationVector(bend).x,rest.y,rest.z};
    }
    if(l.cone==0.f)return rotationVector(q);
    // Swing around the local XZ plane and twist about the capsule's long Y axis.
    quat twist(q.w,0,q.y,0);
    float n2=glm::dot(twist,twist);
    twist=n2>1e-7f?twist/std::sqrt(n2):quat(1,0,0,0);
    vec3 swing=rotationVector(q*glm::conjugate(twist));
    return {swing.x,rotationVector(twist).y,swing.z};
}
quat fromRotationVector(vec3 r){
    const float angle=glm::length(r);
    return angle>1e-7f?glm::angleAxis(angle,r/angle):quat(1,0,0,0);
}
// 1.6.1 v4: the inverse of angularCoordinates, used to put a joint back inside its limits.
quat fromAngularCoordinates(vec3 c,const AngularLimit& l){
    if(l.hinge)return fromRotationVector({c.x,0,0})*fromRotationVector({0,c.y,c.z});
    if(l.cone==0.f)return fromRotationVector(c);
    return fromRotationVector({c.x,0,c.z})*fromRotationVector({0,c.y,0});
}
vec3 constrainAngular(vec3 coord,const AngularLimit& l){
    vec3 limited=glm::clamp(coord,l.lo,l.hi);
    float radial=glm::length(vec2(limited.x,limited.z));
    if(l.cone>0 && radial>l.cone){limited.x*=l.cone/radial;limited.z*=l.cone/radial;}
    return limited;
}

bool sphereBox(vec3 center,float radius,const Bounds& box,vec3& normal,float& penetration);
quat carRotation(const RagdollCar& car){
    return glm::angleAxis(-car.yaw,vec3(0,1,0))*glm::angleAxis(car.roll,vec3(0,0,1));
}
struct CarShape{
    Bounds box;
    vec3 center{};
    quat orientation{1,0,0,0};
    float friction=.38f;
    vec3 local(vec3 point)const{return glm::conjugate(orientation)*(point-center);}
};
struct CarFrame{
    vec3 pivot,origin,angularVelocity;
    quat rotation;
    CarFrame(const RagdollCar& car,float before){
        RagdollCar pose=car;
        pose.yaw-=car.yawRate*before;pose.roll-=car.rollRate*before;
        rotation=carRotation(pose);
        pivot=car.position-car.velocity*before+vec3(0,car.pivot,0);
        origin=pivot-rotation*vec3(0,car.halfHeight,0);
        angularVelocity=rotation*vec3(0,0,car.rollRate)-vec3(0,car.yawRate,0);
    }
    vec3 local(vec3 point)const{return glm::conjugate(rotation)*(point-origin);}
    vec3 pointVelocity(vec3 linear,vec3 point)const{return linear+glm::cross(angularVelocity,point-pivot);}
};
std::array<CarShape,3> carShapes(const RagdollCar& car){
    const float hood=std::min(std::max(.66f,.90f*car.halfHeight/.66f),car.roofTop-.10f);
    const float cabinWidth=.85f*car.halfWidth;
    const vec3 low(0,hood,car.cabinFront-.62f),high(0,car.roofTop,car.cabinFront);
    const vec3 along=glm::normalize(high-low);
    const vec3 normal(0,along.z,-along.y);
    const vec3 glassHalf(cabinWidth,.09f,glm::length(high-low)*.5f);
    const auto tilt=glm::angleAxis(-std::atan2(along.y,along.z),vec3(1,0,0));
    return {{
        {{vec3(-car.halfWidth,.24f,-car.halfLength),vec3(car.halfWidth,hood,car.halfLength)}},
        {{vec3(-cabinWidth,hood-.02f,car.cabinFront),vec3(cabinWidth,car.roofTop,car.cabinBack)},vec3(0),quat(1,0,0,0),.42f},
        {{-glassHalf,glassHalf},(low+high)*.5f-normal*glassHalf.y,tilt,.30f},
    }};
}

// Conservative advancement against the rounded Minkowski sum of the box and sphere.
// Starts inside are handled by the overlap contacts. Flat faces converge in one advance.
float sweepSphereBox(vec3 from,vec3 to,float radius,const Bounds& box,vec3& normal){
    const vec3 delta=to-from;
    float t=0;
    for(int iteration=0;iteration<8;++iteration){
        const vec3 at=from+t*delta;
        const vec3 offset=at-glm::clamp(at,box.lo,box.hi);
        const float distance=glm::length(offset);
        if(iteration==0&&distance<radius-.0001f)return 1.f;
        const vec3 n=offset/std::max(.0001f,distance);
        const float closing=-glm::dot(delta,n);
        if(closing<=.00001f)return 1.f;
        if(distance<=radius+.00025f){normal=n;return t;}
        t+=(distance-radius)/closing;
        if(t>=1.f)return 1.f;
    }
    return 1.f;
}

bool sphereBox(vec3 center,float radius,const Bounds& box,vec3& normal,float& penetration){
    normal=center-glm::clamp(center,box.lo,box.hi);
    const float distance2=glm::dot(normal,normal);
    if(distance2>=radius*radius)return false;
    if(distance2>1e-9f){
        const float distance=std::sqrt(distance2);
        normal/=distance;
        penetration=radius-distance;
        return true;
    }
    const vec3 loDistance=center-box.lo,hiDistance=box.hi-center;
    float nearest=1e9f;
    for(int k=0;k<3;++k){
        if(loDistance[k]<nearest){normal=vec3(0);normal[k]=-1;nearest=loDistance[k];}
        if(hiDistance[k]<nearest){normal=vec3(0);normal[k]=1;nearest=hiDistance[k];}
    }
    penetration=radius+nearest;
    return true;
}
vec3 capsuleAxis(const BoneDef& def,quat orientation){
    vec3 axis(0);
    axis[def.capsuleAxis]=std::max(0.f,def.size[def.capsuleAxis]*.5f-def.radius);
    return orientation*axis;
}
}

void Ragdoll::activate(vec3 feet,float yaw,vec3 linearVelocity,vec3 hitVelocity,vec3 contactPoint,float severity,float initialPitch){
    elapsed=0.f;severity_=glm::clamp(severity,0.f,1.f);quiet_=0;asleep_=false;
    brace_=0;braceDirection_={};vehicleImpactSpeed_=0;
    cache={};joints={};
    const auto facing=glm::angleAxis(-yaw,vec3(0,1,0));
    const auto q=facing*glm::angleAxis(initialPitch,vec3(1,0,0));
    localHit_=glm::conjugate(facing)*hitVelocity;
    for(int i=0;i<N;++i){
        const auto& d=bone[i];auto& b=bodies[i];
        b={};
        b.p=b.prev=feet+q*d.center;b.q=b.oldQ=q;
        b.v=capped(linearVelocity,34.f);
        b.invMass=1.f/d.mass;
        const vec3 s2=d.size*d.size;
        b.invI=(12.f/d.mass)/vec3(s2.y+s2.z,s2.x+s2.z,s2.x+s2.y);
        updateInertia(b);
        if(i>0){
            auto& j=joints[i-1];
            j.a=d.anchor-bone[d.parent].center;j.b=d.anchor-d.center;
        }
    }
    impulse(hitVelocity,contactPoint);
}
void Ragdoll::impulse(vec3 deltaVelocity,vec3 point){
    if(bodies[0].invMass==0)return;
    asleep_=false;quiet_=0;
    deltaVelocity=capped(deltaVelocity,35.f);
    int nearest=0;
    float best=1e9f;
    // 1.6.1 v4: the push is felt most where it lands. Part of it carries the whole body,
    // the rest falls off with distance from the contact (a bumper sweeps the legs first).
    for(int i=0;i<N;++i){
        float d2=glm::dot(point-bodies[i].p,point-bodies[i].p);
        if(d2<best){nearest=i;best=d2;}
        const float local=std::exp(-d2/(2.f*.38f*.38f));
        bodies[i].v=capped(bodies[i].v+deltaVelocity*(.60f+.42f*local),36.f);
    }
    auto& hit=bodies[nearest];
    apply(hit,capped(point-hit.p,.33f),deltaVelocity*(.92f/hit.invMass));
    hit.v=capped(hit.v,40.f);hit.w=capped(hit.w,24.f);
    // This moment transfers a bumper's below-center hit into an actual tumble.
    vec3 r=capped(point-pelvis(),.70f);
    vec3 tumble=capped(glm::cross(r,deltaVelocity)*1.37f,12.f);
    for(auto& b:bodies){b.v+=glm::cross(tumble,b.p-pelvis());b.w+=tumble;}
}

void Ragdoll::step(float dt,const World& world,const RagdollCar* car,float waterTime){
    vehicleImpactSpeed_=0;
    if(dt<=0.f || bodies[0].invMass==0)return;
    elapsed+=dt;
    // Buoyancy is only evaluated for a body that is actually over the sea or a lake.
    const vec3 hips=pelvis();
    waterTime_=waterTime>=0&&(coastAt(hips)!=Coast::Land||lakeArea(hips))?waterTime:-1.f;
    for(auto& b:bodies){b.prev=b.p;b.oldQ=b.q;}
    if(car && glm::distance(pelvis(),car->position)>car->halfLength+2.15f+dt*glm::length(car->velocity))car=nullptr;
    if(asleep_){
        // Wake on contact with an approaching surface, including a rotating cabin or glass.
        if(!car||(glm::dot(car->velocity,car->velocity)<.25f&&std::abs(car->rollRate)<.35f&&std::abs(car->yawRate)<.25f))return;
        const CarFrame before(*car,dt),after(*car,0);
        const auto shapes=carShapes(*car);
        const int shapeCount=car->hasWindscreen?3:2;
        for(int i=0;i<N&&asleep_;++i){
            const auto& b=bodies[i];const auto& def=bone[i];
            const vec3 axis=capsuleAxis(def,b.q);
            for(int j=-1;j<=1&&asleep_;++j){
                const vec3 point=b.p+axis*float(j);
                const vec3 oldPoint=before.local(point),newPoint=after.local(point);
                for(int shapeIndex=0;shapeIndex<shapeCount;++shapeIndex){
                    const auto& shape=shapes[shapeIndex];
                    const vec3 from=shape.local(oldPoint),to=shape.local(newPoint);
                    vec3 normal{};
                    float penetration=0;
                    if(sweepSphereBox(from,to,def.radius,shape.box,normal)<1.f||
                        (sphereBox(to,def.radius,shape.box,normal,penetration)&&glm::dot(from-to,normal)>.1f*dt)){
                        asleep_=false;
                        quiet_=0;
                        break;
                    }
                }
            }
        }
        if(asleep_)return;
    }
    const auto& chest=bodies[Chest];
    float brace=0;
    const vec3 projection=chest.v*.16f;
    if(elapsed<.80f&&glm::dot(projection,projection)>.028f){
        const vec3 predicted=chest.p+projection;
        if(projection.y<0&&predicted.y<world.ground(predicted)+.31f)brace=.80f;
        const float contact=world.ray(chest.p,predicted,.20f);
        brace=std::max(brace,1.f-contact)*(1.f-glm::smoothstep(.52f,.80f,elapsed));
        if(brace>.08f)braceDirection_=glm::conjugate(chest.q)*glm::normalize(projection);
    }
    brace_=glm::mix(brace_,brace,1.f-std::exp(-16.f*dt));
    const int sub=std::max(1,int(std::ceil(dt*239.99f)));
    const float subDt=dt/float(sub);
    for(int i=0;i<sub;++i)substep(subDt,world,car,subDt*float(sub-i-1));
    const auto p=pelvis();
    const float height=p.y-world.ground(p);
    float motion=0,mass=0;
    for(int i=0;i<N;++i){
        const auto& b=bodies[i];const auto& d=bone[i];
        motion+=d.mass*(glm::dot(b.v,b.v)+d.radius*d.radius*glm::dot(b.w,b.w));
        mass+=d.mass;
    }
    const auto water=waterTime_>=0?waterAt(p,waterTime_):std::nullopt;
    const bool submerged=water&&p.y<water->surface;
    if(elapsed>.8f&&height<.42f&&motion/mass<.095f&&!submerged)quiet_+=dt;
    else quiet_=std::max(0.f,quiet_-dt*3.f);
    if(quiet_>.48f){
        asleep_=true;
        for(auto& b:bodies)b.v=b.w=vec3(0);
    }
}
void Ragdoll::substep(float dt,const World& world,const RagdollCar* car,float timeBeforeCarPose){
    struct Contact{
        vec3 r{},n{},point{},tangent{},normalAngular{},surfaceVelocity{};
        float target=0,lambda=0,normalMass=0,friction=.72f,priority=0,closing=0;
        int feature=-1;
    };
    std::array<std::array<Contact,8>,N> contacts{};
    std::array<int,N> counts{};
    const RagdollCar noCar{};
    const CarFrame carBefore(car?*car:noCar,timeBeforeCarPose+dt),carAfter(car?*car:noCar,timeBeforeCarPose);
    const auto shapes=car?carShapes(*car):std::array<CarShape,3>{};
    const int shapeCount=car?(car->hasWindscreen?3:2):0;
    for(int i=0;i<N;++i){
        auto& b=bodies[i];const auto& d=bone[i];
        const vec3 previous=b.p;
        const quat previousOrientation=b.q;
        b.v.y-=9.81f*dt;
        b.v*=1.f-0.09f*dt;
        b.w=capped(b.w*(1.f-0.45f*dt),33.f);
        // 1.6.1 v4: a limb lying on something rolls and twists much less freely than one in
        // the air (rolling resistance of cloth on asphalt), and a body that has almost stopped
        // is settled quickly instead of trembling until it sleeps.
        bool touching=false;
        for(const auto& c:cache[i])if(c.feature>=0&&c.lambda>0){touching=true;break;}
        if(touching){
            b.w*=1.f-std::min(.9f,5.5f*dt);
            const float slow=glm::dot(b.v,b.v)+.04f*glm::dot(b.w,b.w);
            if(elapsed>.6f&&slow<.09f){b.v*=1.f-std::min(.9f,6.f*dt);b.w*=1.f-std::min(.9f,8.f*dt);}
        }
        if(waterTime_>=0){
            if(const auto water=waterAt(b.p,waterTime_)){
                const float under=glm::clamp((water->surface-(b.p.y-d.radius))/(2.f*d.radius+.06f),0.f,1.f);
                if(under>0){
                    // Air in the lungs floats the trunk; arms and legs are a little denser than
                    // water. That difference is why a limp body ends up floating on its chest or back.
                    const float displacement=i>=Lumbar&&i<=Chest?1.38f:i==Pelvis?1.06f:i==Head?1.06f:.94f;
                    b.v.y+=9.81f*displacement*(water->density*.001f)*under*dt;
                    const float drag=1.f-std::exp(-3.6f*under*dt);
                    b.v=glm::mix(b.v,water->flow,drag);
                    b.w*=1.f-.8f*drag;
                }
            }
        }
        b.p+=b.v*dt;
        const quat omega(0,b.w.x,b.w.y,b.w.z);
        b.q=glm::normalize(b.q+(omega*b.q)*(.5f*dt));
        const float radius=d.radius;
        vec3 axis=capsuleAxis(d,b.q);
        float toi=1.f;
        int sample=0,sweptShape=-1;
        vec3 sweptNormal{};
        const vec3 oldAxis=capsuleAxis(d,previousOrientation);
        const float maxTravel=glm::length(b.p-previous)+glm::length(axis-oldAxis);
        if(maxTravel>radius*.70f){
            for(int j=-1;j<=1;++j){
                vec3 normal{};
                const float fraction=world.fastSphereSweep(previous+oldAxis*float(j),b.p+axis*float(j),radius,normal);
                if(fraction<toi){toi=fraction;sample=j;sweptNormal=normal;}
            }
        }
        if(car){
            for(int j=-1;j<=1;++j){
                const vec3 from=carBefore.local(previous+oldAxis*float(j)),to=carAfter.local(b.p+axis*float(j));
                const vec3 travel=to-from;
                if(glm::dot(travel,travel)<radius*radius*.36f)continue;
                for(int shapeIndex=0;shapeIndex<shapeCount;++shapeIndex){
                    const auto& shape=shapes[shapeIndex];
                    vec3 normal{};
                    const float fraction=sweepSphereBox(shape.local(from),shape.local(to),radius,shape.box,normal);
                    if(fraction<toi){
                        toi=fraction;sample=j;sweptShape=shapeIndex;
                        sweptNormal=shape.orientation*normal;
                    }
                }
            }
        }
        if(toi<1.f){
            const float at=std::max(0.f,toi-.004f);
            b.p=glm::mix(previous,b.p,at);
            b.q=glm::slerp(previousOrientation,b.q,at);
            axis=capsuleAxis(d,b.q);
        }
        // Small overlaps stay in the impulse solver; correct only deep floor
        // intrusion after a fast landing or a transition across a curb.
        float floorPush=0.f;
        std::array<float,3> floors{};
        for(int j=-1;j<=1;++j){
            const vec3 center=b.p+axis*float(j);
            floors[size_t(j+1)]=world.ground(center);
            floorPush=std::max(floorPush,floors[size_t(j+1)]+radius-center.y-.037f);
        }
        b.p.y+=std::min(.095f,floorPush);
        updateInertia(b);
        auto add=[&](vec3 center,vec3 n,float penetration,int feature,vec3 surfaceVelocity=vec3(0),float friction=.95f,bool swept=false){
            Contact c;
            c.n=n;c.point=center-n*radius;c.r=c.point-b.p;c.feature=feature;
            c.surfaceVelocity=surfaceVelocity;c.friction=friction;
            const vec3 jac=glm::cross(c.r,n);
            c.normalAngular=inverseInertia(b,jac);
            c.normalMass=1.f/(b.invMass+glm::dot(jac,c.normalAngular));
            const float inward=glm::dot(n,b.v-c.surfaceVelocity)+glm::dot(jac,b.w);
            c.closing=std::max(0.f,-inward);
            float bounce=inward < -1.85f ? -.16f*inward : 0.f;
            c.target=std::max(bounce,glm::clamp(.21f*(penetration-.005f)/dt,0.f,3.4f));
            c.priority=std::max(0.f,penetration)+.01f*c.closing+(swept?1.f:0.f);
            auto& manifold=contacts[i];
            auto end=manifold.begin()+counts[i];
            auto destination=std::find_if(manifold.begin(),end,[&](const Contact& other){
                const vec3 separation=other.point-c.point;
                const vec3 velocityGap=other.surfaceVelocity-c.surfaceVelocity;
                return glm::dot(other.n,c.n)>.985f&&glm::dot(separation,separation)<.000025f&&
                    glm::dot(velocityGap,velocityGap)<.04f;
            });
            if(destination==end&&end==manifold.end())destination=std::min_element(manifold.begin(),end,
                [](const Contact& a,const Contact& b){return a.priority<b.priority;});
            if(destination!=end&&destination->priority>=c.priority)return;
            for(const auto& prev:cache[i]){
                if(prev.feature!=feature || glm::dot(prev.normal,n)<.93f)continue;
                const auto delta=prev.point-c.point;
                if(glm::dot(delta,delta)>.09f)continue;
                c.lambda=prev.lambda*.8f;c.tangent=(prev.tangent-n*glm::dot(prev.tangent,n))*.8f;
                break;
            }
            *destination=c;
            if(destination==end)++counts[i];
        };
        if(toi<1.f){
            const vec3 center=b.p+axis*float(sample);
            if(sweptShape<0)add(center,sweptNormal,.006f,0x60000001+sample,{},.72f,true);
            else{
                const auto& shape=shapes[sweptShape];
                const CarFrame contactFrame(*car,timeBeforeCarPose+(1.f-toi)*dt);
                const vec3 normal=contactFrame.rotation*sweptNormal;
                add(center,normal,.006f,0x50000001+sweptShape*0x01000000+sample,
                    contactFrame.pointVelocity(car->velocity,center-normal*radius),shape.friction,true);
            }
        }
        for(int j=0;j<3;++j){
            const vec3 center=b.p+axis*float(j-1);
            const float floor=floors[size_t(j)];
            // 1.6.1 v4: the ground normal follows the terrain on slopes.
            const vec3 up=world.groundNormal(center);
            float pen=(floor+radius-center.y)*up.y;
            if(pen>-.0015f)add(center,up,pen,j);
            for(int shapeIndex=0;shapeIndex<shapeCount;++shapeIndex){
                if(shapeIndex==sweptShape&&j==sample+1)continue;
                vec3 normal;
                float penetration=0;
                const auto& shape=shapes[shapeIndex];
                if(!sphereBox(shape.local(carAfter.local(center)),radius,shape.box,normal,penetration))continue;
                normal=carAfter.rotation*(shape.orientation*normal);
                add(center,normal,penetration,0x50000000+shapeIndex*0x01000000+j,
                    carAfter.pointVelocity(car->velocity,center-normal*radius),shape.friction);
            }
        }
        const vec3 pad=glm::abs(axis)+radius;
        world.nearby({b.p.x-pad.x,b.p.z-pad.z},{b.p.x+pad.x,b.p.z+pad.z},[&](const Bounds& box){
            if(b.p.y+pad.y<box.lo.y||b.p.y-pad.y>box.hi.y)return;
            // The three spheres share a capsule axis; plane/end contacts remain stable at rest.
            for(int j=0;j<3;++j){
                const vec3 center=b.p+axis*float(j-1);
                vec3 n;
                float pen=0;
                if(!sphereBox(center,radius,box,n,pen))continue;
                const auto hash=reinterpret_cast<std::uintptr_t>(&box)*std::uintptr_t(2654435761u);
                int feature=4+int((hash>>8)&0x0fffffffu)*4+j;
                add(center,n,pen,feature,vec3(0),.72f);
            }
        });
    }
    struct JointFrame{
        vec3 ra{},rb{},bias{},angles{},limits{},target{},angularWarm{},motor{};
        std::array<vec3,3> raCross{},rbCross{},aKick{},bKick{},axis{},aTurn{},bTurn{};
        vec3 pointMass{},angleMass{};
        bool hinge=false;
    };
    std::array<JointFrame,N-1> frame{};
    const float reach=std::max(.72f*brace_,glm::smoothstep(.025f,.16f,elapsed)*(1.f-glm::smoothstep(.36f,.85f,elapsed)));
    const float recovery=1.f-glm::smoothstep(.5f,1.45f,elapsed);
    const float motorStrength=(.86f-.67f*severity_)*recovery*(1.f-.5f*std::exp(-elapsed*12.f))+.15f*brace_;
    float facing=glm::clamp(-localHit_.z/5.f,-1.f,1.f);
    if(std::abs(facing)<.2f)facing=.45f;
    for(int i=1;i<N;++i){
        auto& a=bodies[bone[i].parent];auto& b=bodies[i];
        auto& j=joints[i-1];auto& f=frame[i-1];auto limit=angularLimit(bone[i].limit);
        f.ra=a.q*j.a;f.rb=b.q*j.b;
        const vec3 anchorError=b.p+f.rb-a.p-f.ra;
        const float gap=glm::length(anchorError);
        f.bias=gap>.004f?capped(anchorError*((gap-.004f)/gap)*(.32f/dt),6.f):vec3(0);
        for(int k=0;k<3;++k){
            vec3 n(0);n[k]=1;
            f.raCross[k]=glm::cross(f.ra,n);f.rbCross[k]=glm::cross(f.rb,n);
            f.aKick[k]=inverseInertia(a,f.raCross[k]);f.bKick[k]=inverseInertia(b,f.rbCross[k]);
            f.pointMass[k]=1.f/(a.invMass+b.invMass+glm::dot(f.raCross[k],f.aKick[k])+glm::dot(f.rbCross[k],f.bKick[k]));
            f.axis[k]=a.q*n;
            f.aTurn[k]=inverseInertia(a,f.axis[k]);f.bTurn[k]=inverseInertia(b,f.axis[k]);
            f.angleMass[k]=1.f/glm::dot(f.axis[k],f.aTurn[k]+f.bTurn[k]);
        }
        f.hinge=limit.hinge;
        f.angles=angularCoordinates(glm::conjugate(a.q)*b.q,limit);
        f.limits=constrainAngular(f.angles,limit);
        switch(bone[i].limit){
        case Limit::Shoulder: {
            float side=bone[i].center.x<0.f?-1.f:1.f;
            const float push=glm::mix(facing,glm::clamp(-braceDirection_.z+.42f,-1.f,1.f),.65f*brace_);
            // 1.6.1 v4: bracing reaches further towards the fall, arms out in front.
            f.target={push*(reach*1.27f+brace_*.45f),0,side*(reach*.32f+brace_*.18f)+braceDirection_.x*brace_*.29f};
            break;
        }
        case Limit::Neck:f.target={.28f*brace_,0,-braceDirection_.x*brace_*.16f};break;
        case Limit::Elbow:f.target={glm::mix(.12f+.89f*reach,.28f,brace_),0,0};break;   // nearly straight to take the fall
        case Limit::Hip:f.target={reach*.44f*(bone[i].center.x<0.f?1.f:-.42f),0,0};break;
        case Limit::Knee:f.target={-.10f-.47f*reach,0,0};break;
        default:break;
        }
        j.cached=capped(j.cached*.7f,60.f);
        apply(a,f.ra,-j.cached);apply(b,f.rb,j.cached);
    }
    for(int i=0;i<N;++i)for(int j=0;j<counts[i];++j){
        auto& c=contacts[i][j];apply(bodies[i],c.r,c.n*c.lambda+c.tangent);
    }
    for(int iteration=0;iteration<10;++iteration){
        for(int i=1;i<N;++i){
            auto& a=bodies[bone[i].parent];auto& b=bodies[i];
            auto& j=joints[i-1];auto& f=frame[i-1];
            for(int k=0;k<3;++k){
                float relative=b.v[k]-a.v[k]+glm::dot(f.rbCross[k],b.w)-glm::dot(f.raCross[k],a.w);
                float lambda=-(relative+f.bias[k])*f.pointMass[k];
                j.cached[k]+=lambda;
                a.v[k]-=a.invMass*lambda;b.v[k]+=b.invMass*lambda;
                a.w-=f.aKick[k]*lambda;b.w+=f.bKick[k]*lambda;
            }
            const vec3 angularError=f.angles-f.limits;
            for(int k=0;k<3;++k){
                const vec3 axis=f.axis[k],invA=f.aTurn[k],invB=f.bTurn[k];
                const float angularMass=f.angleMass[k];
                float relative=glm::dot(b.w-a.w,axis);
                if(std::abs(angularError[k])>.008f){
                    const float stiffness=.25f;
                    float desired=glm::clamp(-stiffness*angularError[k]/dt,-15.f,15.f);
                    float next=f.angularWarm[k]+(desired-relative)*angularMass;
                    next=angularError[k]>0?std::min(next,0.f):std::max(next,0.f);
                    float lambda=next-f.angularWarm[k];f.angularWarm[k]=next;
                    a.w-=invA*lambda;b.w+=invB*lambda;
                }
                if(motorStrength<.005f)continue;
                relative=glm::dot(b.w-a.w,axis);
                const float desired=glm::clamp((f.target[k]-f.angles[k])*9.2f,-9.f,9.f);
                const float limit=motorStrength*(bone[i].mass*6.f+3.f)*dt;
                float next=glm::clamp(f.motor[k]+(desired-relative*.86f)*angularMass,-limit,limit);
                float lambda=next-f.motor[k];f.motor[k]=next;
                a.w-=invA*lambda;b.w+=invB*lambda;
            }
        }
        for(int i=0;i<N;++i){
            auto& b=bodies[i];
            for(int j=0;j<counts[i];++j){
                auto& c=contacts[i][j];
                vec3 v=b.v+glm::cross(b.w,c.r)-c.surfaceVelocity;
                float lambda=(c.target-glm::dot(v,c.n))*c.normalMass;
                const float now=std::max(0.f,c.lambda+lambda);
                const float impulse=now-c.lambda;
                b.v+=c.n*(impulse*b.invMass);b.w+=c.normalAngular*impulse;c.lambda=now;
                v=b.v+glm::cross(b.w,c.r)-c.surfaceVelocity;
                vec3 slip=v-c.n*glm::dot(v,c.n);
                float speed2=glm::dot(slip,slip);
                if(speed2>1e-9f){
                    vec3 dir=slip/std::sqrt(speed2);
                    // Static friction a bit above the sliding value so a body at rest stays put.
                    const float mu=std::sqrt(speed2)<.22f?c.friction*1.2f:c.friction;
                    vec3 tangent=capped(c.tangent-slip/effective(b,c.r,dir),c.lambda*mu);
                    apply(b,c.r,tangent-c.tangent);c.tangent=tangent;
                }
            }
        }
    }
    // 1.6.1 v4: the velocity solver keeps joints near their limits, but a 50 km/h hit can whip
    // an arm or a leg past them in a few ticks. Anything more than 0.05 rad outside is projected
    // back: the limb (and everything hanging from it) turns about the joint to the limit and
    // loses the part of its spin relative to the parent.
    for(int i=1;i<N;++i){
        auto& a=bodies[bone[i].parent];auto& b=bodies[i];
        const auto limit=angularLimit(bone[i].limit);
        if(limit.cone==0.f&&!limit.hinge)continue;
        const quat relative=glm::conjugate(a.q)*b.q;
        const vec3 angles=angularCoordinates(relative,limit);
        const vec3 inside=constrainAngular(angles,limit);
        const vec3 excess=angles-inside;
        const float worst=std::max({std::abs(excess.x),std::abs(excess.y),std::abs(excess.z)});
        if(worst<=.05f)continue;
        const vec3 target=inside+excess*(.05f/worst);
        const quat wanted=glm::normalize(a.q*fromAngularCoordinates(target,limit));
        const quat turn=glm::normalize(wanted*glm::conjugate(b.q));
        const vec3 anchor=a.p+a.q*joints[i-1].a;
        std::array<bool,N> moved{};moved[size_t(i)]=true;
        for(int k=i;k<N;++k){
            if(k>i)moved[size_t(k)]=moved[size_t(bone[k].parent)];
            if(!moved[size_t(k)])continue;
            auto& c=bodies[k];
            c.p=anchor+turn*(c.p-anchor);
            c.q=glm::normalize(turn*c.q);
        }
        b.w=a.w+(b.w-a.w)*.5f;
    }
    for(int i=0;i<N;++i){
        cache[i]={};
        for(int j=0;j<counts[i];++j){
            auto& c=contacts[i][j];
            if(c.feature>=0x50000000&&c.feature<0x53000000&&c.lambda>.01f)
                vehicleImpactSpeed_=std::max(vehicleImpactSpeed_,c.closing);
            cache[i][j]={c.point,c.n,c.tangent,c.lambda,c.feature};
        }
    }
}
vec3 Ragdoll::pelvis()const{return bodies[Pelvis].p;}
vec3 Ragdoll::velocity()const{return bodies[Pelvis].v;}
vec3 Ragdoll::bonePosition(int i)const{return bodies[std::clamp(i,0,N-1)].p;}
float Ragdoll::maxJointGap()const{
    float worst=0;
    for(int i=1;i<N;++i){
        const auto& a=bodies[bone[i].parent];const auto& b=bodies[i];const auto& j=joints[i-1];
        worst=std::max(worst,glm::distance(a.p+a.q*j.a,b.p+b.q*j.b));
    }
    return worst;
}
bool Ragdoll::faceDown()const{return (bodies[Chest].q*vec3(0,0,-1)).y<0.f;}
bool Ragdoll::resting()const{return asleep_;}
float Ragdoll::worstLimitError()const{
    float worst=0;
    for(int i=1;i<N;++i){
        const auto limit=angularLimit(bone[i].limit);
        const vec3 angles=angularCoordinates(glm::conjugate(bodies[bone[i].parent].q)*bodies[i].q,limit);
        const vec3 error=glm::abs(angles-constrainAngular(angles,limit));
        worst=std::max({worst,error.x,error.y,error.z});
    }
    return worst;
}
float Ragdoll::kineticEnergy()const{
    float e=0;
    for(int i=0;i<N;++i)e+=.5f*bone[i].mass*(glm::dot(bodies[i].v,bodies[i].v)+bone[i].radius*bone[i].radius*glm::dot(bodies[i].w,bodies[i].w));
    return e;
}
namespace {
// 1.6.1 v4: keyed get-up poses. Local joint rotations (about x: + bends a limb backwards,
// - forwards; knees flex negative) solved with forward kinematics from the bone table.
struct KeyPose{quat root;vec3 rootOffset;std::array<float,N> pitch;};
void solvePose(const KeyPose& key,quat stand,vec3 feet,std::array<vec3,N>& p,std::array<quat,N>& q){
    std::array<quat,N> local{};
    for(int i=0;i<N;++i)local[size_t(i)]=glm::angleAxis(key.pitch[size_t(i)],vec3(1,0,0));
    q[0]=stand*key.root;
    p[0]=feet+stand*key.rootOffset;
    for(int i=1;i<N;++i){
        const int parent=bone[size_t(i)].parent;
        q[size_t(i)]=q[size_t(parent)]*local[size_t(i)];
        const vec3 joint=p[size_t(parent)]+q[size_t(parent)]*(bone[size_t(i)].anchor-bone[size_t(parent)].center);
        p[size_t(i)]=joint+q[size_t(i)]*(bone[size_t(i)].center-bone[size_t(i)].anchor);
    }
}
// Face up: sit up first, legs bent in front, hands pushing on the ground behind the hips.
const KeyPose SitUp{glm::angleAxis(.30f,vec3(1,0,0)),{0,-.60f,.30f},
    {0,-.18f,-.16f,-.12f,-.10f,  -.55f,-.25f,0, -.55f,-.25f,0,  1.55f,-1.75f,.25f, 1.35f,-1.30f,.20f}};
// Face down: up onto the knees and hands, then the chest comes up.
const KeyPose Kneel{glm::angleAxis(-1.05f,vec3(1,0,0)),{0,-.25f,.42f},
    {0,-.10f,-.08f,-.05f,.55f,  1.10f,-.10f,0, 1.10f,-.10f,0,  1.05f,-1.55f,.45f, 1.05f,-1.55f,.45f}};
}
void Ragdoll::append(std::vector<Item>& out,float alpha,vec3 coat,vec3 pants,float uprightBlend,vec3 standFeet,float standYaw,const World* floor)const{
    const vec3 skin(.50f,.28f,.16f),shoes(.029f,.034f,.033f);
    const quat stand=glm::angleAxis(-standYaw,vec3(0,1,0));
    const float blend=glm::clamp(uprightBlend,0.f,1.f);
    std::array<vec3,N> keyP{},standP{};
    std::array<quat,N> keyQ{},standQ{};
    if(blend>0){
        const bool prone=faceDown();
        solvePose(prone?Kneel:SitUp,stand,standFeet,keyP,keyQ);
        KeyPose upright{quat(1,0,0,0),{},{}};
        solvePose(upright,stand,standFeet,standP,standQ);
    }
    for(int i=0;i<N;++i){
        const auto& d=bone[i];const auto& b=bodies[i];
        vec3 p=glm::mix(b.prev,b.p,alpha);
        quat q=glm::slerp(b.oldQ,b.q,alpha);
        if(blend>0){
            // Two stages: from where the body lies to the sitting (face up) or kneeling (face
            // down) key pose, then from there up to standing. Eased, with the ground clamped.
            const float first=glm::smoothstep(0.f,.55f,blend),second=glm::smoothstep(.45f,1.f,blend);
            vec3 target=glm::mix(keyP[size_t(i)],standP[size_t(i)],second);
            quat turn=glm::slerp(keyQ[size_t(i)],standQ[size_t(i)],second);
            p=glm::mix(p,target,first>0.999f?1.f:std::max(first,second));
            q=glm::slerp(q,turn,first>0.999f?1.f:std::max(first,second));
            if(floor){
                const auto basis=glm::mat3_cast(q);
                const float halfHeight=.5f*(std::abs(basis[0].y)*d.size.x+
                                            std::abs(basis[1].y)*d.size.y+
                                            std::abs(basis[2].y)*d.size.z);
                p.y=std::max(p.y,floor->ground(p)+halfHeight+.005f);
            }
        }
        mat4 pose=glm::translate(mat4(1),p)*glm::mat4_cast(q);
        const size_t first=out.size();
        bool isSkin=(i==Head||i==LeftHand||i==RightHand);
        bool isShoe=(i==LeftFoot||i==RightFoot);
        out.push_back(box({},d.size,isSkin?skin:isShoe?shoes:i>=LeftThigh||i==Pelvis?pants:coat,
                          isSkin?Skin:isShoe?Rubber:Fabric,pose));
        if(i==Head)out.push_back(box({0,.127f,.012f},{.233f,.078f,.226f},{.061f,.041f,.027f},Fabric,pose));
        if(i==Chest)out.push_back(box({0,-.064f,.143f},{.28f,.263f,.073f},coat*.63f,Fabric,pose));
        if(isShoe)out.push_back(box({0,-.055f,0},{d.size.x+.01f,.025f,d.size.z+.01f},{.80f,.80f,.76f},Rubber,pose));   // soles
        if(blend>0&&floor){
            // Keep every piece of this bone (hair, collar, soles) above the ground too.
            float lift=0;
            for(size_t k=first;k<out.size();++k){
                const auto& m=out[k].model;
                const float bottom=m[3].y-.5f*(std::abs(m[0].y)+std::abs(m[1].y)+std::abs(m[2].y));
                lift=std::max(lift,floor->ground(vec3(m[3]))+.004f-bottom);
            }
            if(lift>0)for(size_t k=first;k<out.size();++k)out[k].model[3].y+=lift;
        }
    }
}
}

