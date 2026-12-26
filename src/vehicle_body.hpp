#pragma once

#include "sim.hpp"
#include <glm/gtc/quaternion.hpp>

namespace ax {

struct RoadCarStyle {
    float belt, frontWidth, rearWidth, roofWidth, wheelRadius;
    float lampWidth, lampHeight, rearRake;
    bool cargoBed;
};

inline const RoadCarStyle& roadCarStyle(int model){
    static constexpr RoadCarStyle styles[]{
        {.76f,1.82f,1.90f,1.48f,.335f,.51f,.095f,.58f}, // esportivo
        {.83f,1.77f,1.81f,1.49f,.32f,.43f,.12f,.37f},   // sedã
        {.93f,1.89f,1.93f,1.63f,.355f,.33f,.18f,.10f},  // caminhão
        {.78f,1.66f,1.71f,1.43f,.305f,.38f,.17f,.24f},  // compacto
        {.86f,1.82f,1.87f,1.55f,.33f,.40f,.13f,.18f},   // perua
        {.94f,1.90f,1.92f,1.63f,.355f,.38f,.15f,.11f},  // SUV
        {.94f,1.84f,1.87f,1.63f,.35f,.34f,.18f,.06f},   // utilitário
        {.83f,1.77f,1.81f,1.49f,.32f,.43f,.12f,.37f},   // táxi
        {.88f,1.87f,1.91f,1.56f,.345f,.39f,.14f,.10f,true}, // picape
        {.75f,1.79f,1.86f,1.43f,.327f,.49f,.088f,.63f}, // cupê
    };
    return styles[std::clamp(model,0,CarModels-1)];
}

struct BodyPiece {
    vec3 center{}, size{1};
    glm::quat rotation{1,0,0,0};
};

struct CarRoof {
    float front, back, top, halfWidth;
};

inline CarRoof carRoof(const Vehicle& v){
    const auto& spec=vehicleSpec(v.model);
    const auto& style=roadCarStyle(v.model);
    return {spec.cabinZ-.50f*spec.cabinLength-.10f+.09f*spec.roof,
            spec.cabinZ+.50f*spec.cabinLength-style.rearRake*.63f,
            1.12f*spec.roof+.0615f,style.roofWidth*.5f};
}

inline bool isWheelPiece(Part part){
    return (static_cast<std::uint32_t>(part)&AllWheels)!=0;
}

inline BodyPiece bodyPiece(const Vehicle& v,Part part){
    const auto& spec=vehicleSpec(v.model);
    const auto& style=roadCarStyle(v.model);
    const float frontDent=v.dents[0],rearDent=v.dents[1];
    const float doorZ=std::clamp(spec.cabinZ-.32f,-.37f,.48f);
    const auto yaw=[](float r){return glm::angleAxis(r,vec3(0,1,0));};
    const auto pitch=[](float r){return glm::angleAxis(r,vec3(1,0,0));};
    switch(part){
    case Part::Hood:
        return {{0,style.belt+.016f+.12f*frontDent,-1.17f+.23f*frontDent},
                {style.frontWidth*.91f,.115f,1.60f-.42f*frontDent},pitch(.045f+.37f*frontDent)};
    case Part::Trunk:
        if(style.cargoBed)return {{0,style.belt+.11f,2.045f-.18f*rearDent},
                                  {style.rearWidth*.95f,.30f,.095f},pitch(-.22f*rearDent)};
        return {{0,style.belt-.018f+.07f*rearDent,1.62f-.17f*rearDent},
                {style.rearWidth*.92f,.115f,1.04f-.20f*rearDent},pitch(-.07f-.28f*rearDent)};
    case Part::FrontBumper: case Part::RearBumper:{
        const bool front=part==Part::FrontBumper;
        return {{0,.43f,(front?-2.05f:2.05f)+(front?.26f*frontDent:-.21f*rearDent)},
                {(front?style.frontWidth:style.rearWidth)*.99f,.235f,.27f},pitch(front?.14f*frontDent:-.12f*rearDent)};
    }
    case Part::LeftDoor: case Part::RightDoor:{
        const float side=part==Part::LeftDoor?-1.f:1.f;
        const float dent=v.dents[side<0?2:3];
        return {{side*((style.frontWidth+style.rearWidth)*.25f-.015f-.15f*dent),.44f+(style.belt-.44f)*.5f-.027f*dent,doorZ},
                {.12f,style.belt-.40f,1.13f},yaw(side*.16f*dent)};
    }
    case Part::LeftMirror: case Part::RightMirror:{
        const float side=part==Part::LeftMirror?-1.f:1.f;
        const auto door=bodyPiece(v,side<0?Part::LeftDoor:Part::RightDoor);
        return {door.center+door.rotation*vec3(side*.155f,door.size.y*.5f+.11f,-.43f),
                {.225f,.12f,.19f},door.rotation};
    }
    case Part::FrontLeftFender: case Part::FrontRightFender:{
        const float side=part==Part::FrontLeftFender?-1.f:1.f;
        const float dent=v.dents[side<0?2:3];
        return {{side*(style.frontWidth*.5f-.115f-.06f*dent),style.belt-.145f,-spec.wheelbase*.5f+.09f*frontDent},
                {.25f,.27f,1.04f-.14f*frontDent},yaw(side*.10f*dent)};
    }
    case Part::FrontLeftLamp: case Part::FrontRightLamp: case Part::RearLeftLamp: case Part::RearRightLamp:{
        const bool front=part==Part::FrontLeftLamp||part==Part::FrontRightLamp;
        const float side=part==Part::FrontLeftLamp||part==Part::RearLeftLamp?-1.f:1.f;
        const float width=front?style.frontWidth:style.rearWidth;
        return {{side*(width*.5f-style.lampWidth*.51f-.035f),style.belt-.153f,
                front?-2.085f+.25f*frontDent:2.085f-.18f*rearDent},
                {style.lampWidth,style.lampHeight,.13f},yaw(side*(front?.12f:-.12f))};
    }
    case Part::FrontLeftWheel: case Part::RearLeftWheel: case Part::FrontRightWheel: case Part::RearRightWheel:{
        const bool left=part==Part::FrontLeftWheel||part==Part::RearLeftWheel;
        const bool front=part==Part::FrontLeftWheel||part==Part::FrontRightWheel;
        const size_t i=(left?0u:2u)+(front?0u:1u);
        const float x=(left?-1.f:1.f)*.815f,z=(front?-.5f:.5f)*spec.wheelbase;
        const float link=-v.dive*z*.42f+v.bank*x*.45f;
        return {{x,style.wheelRadius+.018f+link+v.wheelTravel[i],z},
                {.287f,2.f*style.wheelRadius,2.f*style.wheelRadius},yaw(front?-frontWheelAngle(v,left):0.f)*pitch(v.wheel)};
    }
    }
    return {};
}

}
