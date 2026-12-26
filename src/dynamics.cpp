// LukasX Engine 1.6.1 - vehicle dynamics.
//
// Steering follows the 1.5 rack response and lateral slip targets.
// The 1.6 axle loads still govern traction, braking and the cornering limit.
#include "sim.hpp"
#include <algorithm>
#include <cmath>

namespace ax {
namespace {
constexpr float Gravity=9.81f, WheelRadius=.34f, HalfTrack=.85f;
constexpr float Ratios[]={3.45f,2.24f,1.55f,1.12f,.84f};
float approach(float a,float b,float rate,float dt){return glm::mix(a,b,1-std::exp(-rate*dt));}

}

float vehicleMass(const Vehicle& v){return vehicleSpec(v.model).mass+v.payload;}

// Centre of gravity height with cargo. The load rides about 55 cm above the empty
// vehicle's centre, so a full truck leans and tips much sooner than an empty one.
float cargoHeight(const Vehicle& v){
    const auto& spec=vehicleSpec(v.model);
    return (spec.mass*spec.cgHeight+v.payload*(spec.cgHeight+.55f))/(spec.mass+v.payload);
}

float World::grip(vec3 p,float wetness)const{
    float base=1.f;                                   // asphalt
    if(coastAt(p)!=Coast::Land)base=pierDeck(p)>-999.f?.85f:.60f;   // beach sand (or pier planks)
    else if(lakeArea(p))base=.52f;                    // lake bed mud
    else if(biomeAt(p)==Biome::Mountain)base=serraDistance(p)<SerraHalfWidth+.3f?1.f:.60f;   // 1.6.1 v4: road or grass and dirt
    else{
        const float x=p.x+HALF,z=p.z+HALF;
        const int i=glm::clamp(int(std::floor(x/TILE)),0,GRID-1),j=glm::clamp(int(std::floor(z/TILE)),0,GRID-1);
        const float a=x-TILE*float(i),c=z-TILE*float(j);
        if(a>=7&&a<=65&&c>=7&&c<=65){
            const bool lawn=tiles[size_t(j*GRID+i)].footprint.empty()&&a>=11.5f&&a<=60.5f&&c>=11.5f&&c<=60.5f;
            base=lawn?.62f:.93f;                      // park grass or pavement
        }
    }
    // Rain costs about 30% on hard ground and more on grass.
    return base*(1.f-wetness*(base<.7f?.36f:.30f));
}

RoadContact World::tyreContacts(const Transform& pose,const Vehicle& v,float wetness)const{
    const vec3 f=forward(pose.yaw),r(-f.z,0,f.x);
    const float halfBase=vehicleSpec(v.model).wheelbase*.5f;
    std::array<float,4> traction{};
    RoadContact result;
    size_t wheel=0;
    for(float lateral:{-.85f,.85f})for(float axle:{halfBase,-halfBase}){
        const vec3 contact=pose.p+r*lateral+f*axle;
        const float dry=grip(contact,0.f);
        traction[wheel++]=dry*(1.f-wetness*(dry<.7f?.36f:.30f));
        const float loose=1.f-glm::smoothstep(.50f,.96f,dry);
        result.roughness+=.25f*loose;
        result.drag+=.25f*loose*(dry<.60f?.036f:.022f);
    }
    result.front=(traction[0]+traction[2])*.5f;
    result.rear=(traction[1]+traction[3])*.5f;
    result.pull=((traction[2]+traction[3])-(traction[0]+traction[1]))*.21f;
    return result;
}

int stepDrive(Vehicle& v,const DriveInput& in,bool tipped,float surfaceGrip,float dt){
    return stepDrive(v,in,tipped,RoadContact{surfaceGrip,surfaceGrip},dt);
}

float frontWheelAngle(const Vehicle& v,bool left){
    const float lock=v.frontSteerAngle;
    const float tangent=std::tan(std::clamp(lock,-.99f,.99f));
    // The wheel nearer the turn centre needs more lock than the outside wheel.
    const float side=left?-1.f:1.f;
    return std::atan(tangent/(1.f-side*.815f*tangent/vehicleSpec(v.model).wheelbase));
}

int stepDrive(Vehicle& v,const DriveInput& in,bool tipped,const RoadContact& road,float dt){
    const auto& spec=vehicleSpec(v.model);
    const float mass=vehicleMass(v);
    const float absV=std::abs(v.speed);
    const float surfaceGrip=(road.front+road.rear)*.5f;
    v.surface=surfaceGrip;

    if(tipped){
        // On its side or roof the body scrapes along the ground: plain sliding friction.
        const float scrape=.62f*Gravity*dt,planar=std::hypot(v.speed,v.slide);
        const float keep=planar>scrape?(planar-scrape)/planar:0.f;
        v.speed*=keep;v.slide*=keep;
        v.steeringYaw=(v.steeringYaw+v.yawRate)*std::exp(-2.6f*dt);
        v.yawRate=0;
        v.steer=approach(v.steer,0,7.8f,dt);
        v.frontSteerAngle=approach(v.frontSteerAngle,0,7.8f,dt);
        v.rpm=approach(v.rpm,850.f,6.f,dt);
        v.longG=v.lateralG=v.curveG=v.wheelSpin=v.tipTimer=0;
        return 0;
    }

    // --- Gearbox: automatic, five forward ratios and reverse.
    const float gas=in.throttle;
    if(v.shift>0)v.shift-=dt;
    if(gas<0&&absV<.65f){v.gear=-1;v.shift=0;}
    if(gas>0&&absV<.65f&&v.gear<0){v.gear=1;v.shift=0;}
    auto ratio=[&](){return v.gear<0?3.15f:Ratios[v.gear-1];};
    auto wheelRPM=[&](){return absV/WheelRadius*60/(2*PI)*ratio()*spec.finalDrive;};
    if(v.gear>0&&v.shift<=0){
        if(wheelRPM()>5600.f-float(v.gear-1)*330.f&&v.gear<5){++v.gear;v.shift=.22f;}
        else if(wheelRPM()<2100&&v.gear>1){--v.gear;v.shift=.18f;}
    }
    v.rpm=approach(v.rpm,glm::clamp(wheelRPM()+std::abs(gas)*260.f+v.wheelSpin*1700.f,850.f,6700.f),v.shift>0?7.f:12.f,dt);
    const bool reverseBrake=(gas<0&&v.gear>0)||(gas>0&&v.gear<0);

    // --- Axle loads. a/b are the distances from the centre of gravity to each axle.
    const float wheelbase=spec.wheelbase;
    const float front=(spec.mass*spec.frontWeight+v.payload*.18f)/mass; // cargo sits over the rear axle
    const float height=cargoHeight(v);
    const float a=wheelbase*(1.f-front),b=wheelbase*front;
    const float weight=mass*Gravity+(v.model==0||v.model==9?.42f:.10f)*absV*absV;    // plus aerodynamic downforce
    const float transfer=mass*v.longG*Gravity*height/wheelbase;          // accelerating loads the rear
    const float frontLoad=glm::clamp(weight*front-transfer,.06f*weight,.94f*weight);
    const float rearLoad=weight-frontLoad;
    v.frontLoad=frontLoad;v.rearLoad=rearLoad;

    // Friction available to an axle. A tyre carrying more than its share grips slightly
    // less per newton, and so does an axle whose load has moved to the outside wheels.
    const float lean=glm::clamp(std::abs(v.lateralG)*height/HalfTrack,0.f,1.f);
    const float afloat=glm::clamp(1.f-v.immersion*1.6f,.05f,1.f);
    auto capacity=[&](float load,float share,float grip){
        const float sensitivity=glm::clamp(1.f-.11f*(load/(mass*Gravity*share)-1.f),.72f,1.10f);
        return spec.tyreGrip*grip*v.grip*afloat*sensitivity*(1.f-.10f*lean*lean)*load;
    };
    const auto rollingFlat=[&](size_t wheel){return flatTyre(v,wheel)&&!lostPart(v,wheelPart(wheel));};
    const int frontFlats=int(rollingFlat(0))+int(rollingFlat(2)),rearFlats=int(rollingFlat(1))+int(rollingFlat(3));
    const int flats=frontFlats+rearFlats;
    const float frontGrip=std::max(1.f,capacity(frontLoad,front,road.front)*(1.f-.31f*float(frontFlats)));
    const float rearGrip=std::max(1.f,capacity(rearLoad,1.f-front,road.rear)*(1.f-.31f*float(rearFlats)));

    // --- Longitudinal forces: engine through the driven axle, then brakes.
    const float curve=.74f+.26f*std::sin(glm::clamp((v.rpm-800)/5800.f,0.f,1.f)*PI);
    const float torque=spec.torque*(1.f-v.damage*.63f)*curve;
    const float traction=(in.brake||reverseBrake||v.shift>0)?0:gas*torque*ratio()*spec.finalDrive*.84f/WheelRadius;
    const float frontShare=spec.drive==Drivetrain::Front?1.f:spec.drive==Drivetrain::All?.42f:0.f;
    float driveFront=traction*frontShare,driveRear=traction*(1.f-frontShare);
    float spin=0;
    auto limitTraction=[&](float& force,float grip){
        if(std::abs(force)<=grip)return;
        // More torque than the tyre can hold: the wheel spins and sliding rubber grips a bit less.
        spin=std::max(spin,std::min(1.f,(std::abs(force)-grip)/grip));
        force=std::copysign(grip*.90f,force);
    };
    limitTraction(driveFront,frontGrip);limitTraction(driveRear,rearGrip);
    v.wheelSpin=approach(v.wheelSpin,spin,spin>v.wheelSpin?18.f:5.f,dt);

    const float pedal=in.brake?11000.f:(reverseBrake?11000.f*std::abs(gas):0.f);
    const float brakeFront=std::min(pedal*.62f,frontGrip);
    const float brakeRear=std::min(pedal*.38f+(in.handbrake?5500.f:0.f),rearGrip);
    // The lower sports body presents less drag than the taller road cars.
    const float aero=v.model==0||v.model==9?.92f:1.05f;
    const float flatDrag=float(flats)*(160.f+46.f*absV);
    const float resistance=absV>0?145.f+aero*absV*absV+flatDrag+mass*Gravity*road.drag:0.f;

    const float slow=(resistance+brakeFront+brakeRear)/mass*dt;
    const float slowed=std::copysign(std::max(0.f,absV-slow),v.speed);
    const float nextSpeed=std::clamp(slowed+(driveFront+driveRear)/mass*dt,-9.f,spec.topSpeed);
    const float forwardG=(nextSpeed-v.speed)/(dt*Gravity);
    v.speed=nextSpeed;

    // Friction circle: the part of each axle's grip already used along the car.
    const float usedFront=std::min(.97f,(std::abs(driveFront)+brakeFront)/frontGrip);
    const float usedRear=in.handbrake?.97f:std::min(.97f,(std::abs(driveRear)+brakeRear)/rearGrip);
    const float sideFront=.95f*frontGrip*std::sqrt(1.f-usedFront*usedFront); // road cars are set up to push wide first
    const float sideRear=rearGrip*std::sqrt(1.f-usedRear*usedRear);

    // Low-speed rack and yaw response. Assistance fades with speed, soft ground and tyre damage.
    const float flatPull=(float(rollingFlat(0))-float(rollingFlat(2)))*.21f+
        (float(rollingFlat(1))-float(rollingFlat(3)))*.075f;
    const float wheelPull=(float(lostPart(v,Part::FrontLeftWheel))-float(lostPart(v,Part::FrontRightWheel)))*.13f+
        (flatPull+road.pull)*glm::smoothstep(.4f,7.f,absV)*(v.speed<0.f?-1.f:1.f);
    const float speed=std::abs(v.speed);
    const float urban=1.f-glm::smoothstep(14.f,26.f,speed);
    const float tightTurn=1.f-glm::smoothstep(6.f,17.f,speed);
    const float tyreCondition=1.f/(1.f+.57f*float(frontFlats)+.14f*float(rearFlats));
    const float assist=in.handbrake?0.f:urban*(1.f-.72f*road.roughness)*tyreCondition;
    const float intent=std::abs(in.steer);
    const float request=std::clamp(in.steer*(1.f+.24f*assist*(1.f-intent))+wheelPull,-1.f,1.f);
    v.steer=approach(v.steer,request,(in.handbrake?8.6f:11.5f+11.f*assist)*tyreCondition,dt);
    // More lock for intentional turn-in, without amplifying small pulls from damage or split grip.
    const float normalLock=v.steer*(.80f+(.22f+.13f*tightTurn)*assist*intent)/(1.f+speed*(.0758f+speed*.00271f));
    const float lock=(in.handbrake?v.steer*.76f/(1.f+speed*.056f):normalLock)*(1.f-.27f*float(frontFlats));
    v.frontSteerAngle=lock;
    const float cornerBoost=in.handbrake?1.f:1.f+.60f*urban*(1.f-.54f*road.roughness)+(.18f+.07f*tightTurn)*assist;
    const float availableGrip=(sideFront+sideRear)/mass;
    const float lateralLimit=in.handbrake?12.f*v.grip*surfaceGrip:std::min(10.2f*v.grip,availableGrip)*cornerBoost;
    const float yawLimit=lateralLimit/std::max(4.f,speed);
    const float turn=v.speed/wheelbase*std::tan(lock);
    const float yawResponse=(in.handbrake?5.8f:(std::abs(request)<.06f?12.f:11.f)+16.f*assist)*tyreCondition;
    v.steeringYaw=approach(v.steeringYaw,std::clamp(turn,-yawLimit,yawLimit),yawResponse,dt);
    v.yawRate*=std::exp(-3.7f*dt);
    const float slideLimit=in.handbrake?6.f:.9f+road.roughness*.45f;
    const float steeringTravel=std::max(std::abs(in.steer),std::abs(v.steer-wheelPull));
    const float slipAssist=assist*glm::smoothstep(.01f,.30f,steeringTravel);
    const float slideTarget=std::clamp(v.steer*v.speed*(in.handbrake?.31f:.037f-.024f*slipAssist+.025f*road.roughness),-slideLimit,slideLimit);
    const float centring=assist*glm::smoothstep(.015f,.10f,steeringTravel);
    v.slide=approach(v.slide,slideTarget,in.handbrake?3.7f:7.f+3.f*v.grip+8.f*centring,dt);

    // Report the actual axle slip from the body velocity and steering angle.
    const float yawRate=v.steeringYaw+v.yawRate;
    const float frontSide=-v.slide+a*yawRate;
    const float cosine=std::cos(lock),sine=std::sin(lock);
    const float frontRoll=v.speed*cosine+frontSide*sine;
    const float frontSkid=-v.speed*sine+frontSide*cosine;
    v.slipFront=std::atan2(frontSkid,std::max(std::abs(frontRoll),2.2f));
    v.slipRear=std::atan2(-v.slide-b*yawRate,std::max(speed,2.2f));
    v.longG=approach(v.longG,glm::clamp(forwardG,-1.6f,1.6f),9.f,dt);
    const float turnG=v.speed*v.steeringYaw/Gravity;
    v.curveG=approach(v.curveG,turnG,11.f,dt);
    // The arcade corner boost changes the trajectory, while chassis load uses the original calibration.
    v.lateralG=approach(v.lateralG,glm::clamp(turnG/cornerBoost,-1.8f,1.8f),11.f,dt);
    v.wobble=std::max(v.wobble,road.roughness*.36f*glm::smoothstep(2.f,20.f,speed));

    // --- Rollover threshold. The outside tyres carry everything when
    // lateral g x (centre of gravity height / half track) reaches 1.
    // Body roll on the springs moves the centre of gravity outwards, which is worth about 10%.
    const float tipping=std::abs(v.lateralG)*height/(HalfTrack*.90f);
    v.tipTimer=tipping>1.f&&absV>8.f?v.tipTimer+dt:std::max(0.f,v.tipTimer-2.f*dt);
    if(v.tipTimer>.24f){v.tipTimer=0;return v.lateralG>0?-1:1;} // the body falls to the outside of the turn
    return 0;
}

void stepBoat(Vehicle& v,const DriveInput& in,bool aground,float dt){
    const float absV=std::abs(v.speed);
    float yawRate=v.steeringYaw+v.yawRate;
    v.yawRate=0;v.wheelSpin=0;v.longG=v.lateralG=v.curveG=0;
    v.gear=in.throttle<0?-1:1;v.shift=0;
    v.steer=approach(v.steer,in.steer,5.5f,dt);
    float vx=v.speed,vy=-v.slide;
    if(v.immersion<.06f&&!aground){
        // Airborne off a wave: no thrust and no drag until the hull lands again.
        v.steeringYaw=yawRate*std::exp(-.6f*dt);
        v.rpm=approach(v.rpm,900.f+std::abs(in.throttle)*4200.f,9.f,dt);
        return;
    }
    if(v.immersion<.06f){
        // Beached: the hull drags on sand and the propeller has nothing to push.
        const float drag=7.f*dt,planar=std::hypot(vx,vy);
        const float keep=planar>drag?(planar-drag)/planar:0.f;
        v.speed=vx*keep;v.slide=-vy*keep;
        v.steeringYaw=yawRate*std::exp(-5.f*dt);
        v.rpm=approach(v.rpm,900.f+std::abs(in.throttle)*2600.f,6.f,dt);
        return;
    }
    // Propeller thrust against planing drag. Top speed settles near 85 km/h.
    const float thrust=(in.throttle>=0?9.2f:3.4f)*in.throttle*(1.f-.5f*v.damage);
    // At idle the unpowered propeller adds drag. Blend it out as the throttle opens.
    const float propellerDrag=.145f*(1.f-glm::smoothstep(.01f,.24f,std::abs(in.throttle)));
    const float hull=absV*(.10f+propellerDrag+.012f*absV)+(in.brake?3.f*std::min(1.f,absV):0.f);
    vx+=thrust*dt;
    vx-=std::copysign(std::min(std::abs(vx),hull*dt),vx);
    // The outboard steers by pointing its thrust, so it still turns when barely moving.
    const float authority=.95f*glm::clamp(absV/9.f,0.f,1.f)+.38f*std::abs(in.throttle);
    yawRate=approach(yawRate,v.steer*authority*(vx<-.2f?-1.f:1.f),3.2f,dt);
    // No tyres: the hull keeps sliding sideways and only the keel bleeds the drift.
    const float nextVx=vx+yawRate*vy*dt;
    vy+=(-yawRate*vx-2.6f*vy)*dt;
    v.speed=glm::clamp(nextVx,-7.f,vehicleSpec(v.model).topSpeed);
    v.slide=-vy;v.steeringYaw=yawRate;
    v.rpm=approach(v.rpm,900.f+std::abs(in.throttle)*3300.f+absV*95.f,6.f,dt);
}
}
