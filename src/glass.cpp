#include "sim.hpp"
#include <algorithm>
#include <cmath>

namespace ax {
float windshieldHeight(const Vehicle& v){return .43f*vehicleSpec(v.model).roof;}
mat4 windshieldPose(const mat4& shell,const Vehicle& v){
    const auto& spec=vehicleSpec(v.model);
    return glm::rotate(glm::translate(shell,{0,.92f*spec.roof,spec.cabinZ-.5f*spec.cabinLength-.145f}),
                       .67f,vec3(1,0,0));
}

std::optional<vec3> Game::breakWindshield(Vehicle& v,const Transform& pose,vec3 direction,float strength,float lateral){
    if(v.windshieldBroken||glm::dot(forward(pose.yaw),direction)<.65f)return {};
    const auto root=glm::rotate(glm::translate(mat4(1),pose.p),-pose.yaw,vec3(0,1,0));
    const auto pane=windshieldPose(shellPose(chassisPose(root,v,v.roll),v),v);
    const auto inverse=glm::inverse(pane);
    const vec3 localDirection=vec3(inverse*vec4(direction,0));
    // Sweep the occupant's upper body from behind the glass through the finite pane.
    const vec3 start(lateral,.070f,.27f);
    const vec3 end=start+localDirection*1.42f;
    if(end.z>=0||localDirection.z>=-.01f)return {};
    const vec3 hit=glm::mix(start,end,start.z/(start.z-end.z));
    if(std::abs(hit.x)>.84f||std::abs(hit.y)>windshieldHeight(v)*.5f+.03f)return {};
    glassPosition=vec3(pane*vec4(hit,1));
    v.windshieldBroken=true;
    ++glassSerial;++telemetry.glassBreaks;
    auto seed=glassSerial*271941787u+107u;
    auto random=[&](){
        seed=1664525u*seed+1013904223u;
        return float(seed>>8)/16777216.f;
    };
    const float height=windshieldHeight(v);
    const vec3 right(pane[0]),up(pane[1]),out=-vec3(pane[2]);
    for(int i=0;i<54;++i){
        const vec3 point{(float(i%9)+random())/9.f*1.63f-.815f,
                         ((float(i/9)+random())/6.f-.5f)*height,0};
        auto& piece=shards[nextShard++%shards.size()];
        piece={};
        piece.p=piece.prev=vec3(pane*vec4(point,1));
        piece.axis=glm::normalize(vec3(random()-.5f,.35f+random(),random()-.5f));
        piece.life=.58f+random()*1.12f;
        piece.size=.046f+random()*.118f;
        piece.angle=random()*2*PI;
        piece.spin=(random()-.5f)*34.f;
        const vec3 scatter=right*((point.x-hit.x)*5.8f+(random()-.5f)*6.f)+
                           up*((point.y-hit.y)*8.f+random()*4.f);
        piece.velocity=direction*(3.f+strength*7.f+random()*4.f)+out*(.6f+random()*2.3f)+scatter;
    }
    return glassPosition;
}

void Game::updateGlass(float dt){
    for(auto& piece:shards){
        if(piece.age>=piece.life)continue;
        piece.prev=piece.p;
        piece.age+=dt;piece.angle+=piece.spin*dt;
        piece.velocity.y-=9.81f*dt;
        vec3 next=piece.p+piece.velocity*dt;
        vec3 normal{};
        const float fraction=world.fastSphereSweep(piece.p,next,.018f,normal);
        if(fraction<1.f){
            next=glm::mix(piece.p,next,std::max(0.f,fraction-.016f));
            piece.velocity-=normal*(1.24f*std::min(0.f,glm::dot(piece.velocity,normal)));
            piece.velocity*=.65f;
        }
        const float floor=world.ground(next)+.023f;
        if(next.y<floor){
            next.y=floor;
            piece.velocity={piece.velocity.x*.62f,std::max(0.f,-piece.velocity.y*.24f),piece.velocity.z*.62f};
            piece.spin*=.76f;
            if(glm::dot(piece.velocity,piece.velocity)<.04f)piece.age=std::max(piece.age,piece.life-.16f);
        }
        piece.p=next;
    }
}
}
