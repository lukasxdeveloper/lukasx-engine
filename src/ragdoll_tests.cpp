#include "ragdoll.hpp"
#include "sim.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace ax;
namespace {
void expect(bool condition,const char* msg){if(!condition)throw std::runtime_error(msg);}
bool finite(vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
}

int main(){
    try{
        World world;
        Ragdoll fall;
        const vec3 at(1.2f,0,-12.f);
        fall.activate(at,0,{},vec3(0,2.4f,-9.f),at+vec3(.12f,.36f,.07f),.83f);
        expect(fall.maxJointGap()<.001f,"rig anchors do not coincide at activation");
        const float z=fall.pelvis().z;
        float peak=fall.pelvis().y;
        for(int i=0;i<720;++i){
            fall.step(1.f/120.f,world);
            peak=std::max(peak,fall.pelvis().y);
            expect(finite(fall.pelvis()),"ragdoll pelvis became non-finite");
            expect(fall.maxJointGap()<.11f,"joint pulled apart under impact");
        }
        expect(peak>1.f,"vertical impulse did not produce an arc");
        expect(fall.pelvis().z<z-3.f,"impulse did not move the body in its direction");
        expect(fall.resting(),"grounded ragdoll island did not sleep");
        expect(fall.pelvis().y>.03f&&fall.pelvis().y<.41f,"body did not settle onto floor");
        const vec3 settled=fall.pelvis();
        fall.impulse({2.1f,3,0},settled);
        expect(!fall.resting(),"secondary impulse did not wake the island");
        for(int i=0;i<24;++i)fall.step(1.f/120.f,world);
        expect(fall.pelvis().x>settled.x+.18f&&fall.pelvis().y>settled.y+.15f,"secondary impulse moved incorrectly");
        std::vector<Item> draw;
        fall.append(draw,.5f,{.2f,.4f,.3f},{.1f,.12f,.14f});
        expect(draw.size()>=17,"render pose omitted rigid bones");
        expect(finite(vec3(draw.front().model[3])),"render pose non-finite");

        auto& tile=world.tiles[(GRID/2)*GRID+(GRID/2)];
        expect(!tile.footprint.empty(),"solver wall fixture missing");
        const auto b=tile.footprint[0];
        const vec3 outside(b.lo.x-1.5f,.14f,(b.lo.z+b.hi.z)*.5f);
        Ragdoll wall;
        wall.activate(outside,PI*.5f,{},vec3(22,3,0),outside+vec3(0,.80f,.13f),1);
        for(int i=0;i<480;++i){
            wall.step(1.f/120.f,world);
            expect(wall.pelvis().x<b.lo.x+.05f,"ragdoll pelvis tunneled through the facade");
            expect(wall.maxJointGap()<.15f,"wall crash tore joint anchors");
        }
        expect(wall.resting(),"wall collision did not settle");

        // Rotate the chassis ninety degrees so the moving front face pushes along +X.
        constexpr float step=1.f/120.f;
        const vec3 road(0,0,-24);
        Ragdoll pushed;
        pushed.activate(road,0,{}, {},road+vec3(0,.87f,0),0.f);
        RagdollCar car{road+vec3(-4.f,0,0),vec3(12.f,0,0),PI*.5f};
        float peakCarContact=0;
        for(int i=0;i<44;++i){
            car.position+=car.velocity*step;
            pushed.step(step,world,&car);
            peakCarContact=std::max(peakCarContact,pushed.vehicleImpactSpeed());
            expect(pushed.maxJointGap()<.17f,"moving chassis separated the rig");
        }
        expect(pushed.pelvis().x>road.x+1.2f,"chassis failed to transfer motion in its rotated direction");
        expect(peakCarContact>6.f,"solver did not report the closing speed of a real chassis hit");
        pushed.step(step,world);
        expect(pushed.vehicleImpactSpeed()==0.f,"vehicle hit speed leaked into the next step");

        Ragdoll roofContact;
        roofContact.activate(road,0,{},vec3(0,.4f,-1),road+vec3(0,.8f,0),.25f);
        for(int i=0;i<720;++i)roofContact.step(step,world);
        expect(roofContact.resting(),"upside-down vehicle fixture needs a sleeping body");
        const vec3 hips=roofContact.pelvis();
        RagdollCar overturned{vec3(hips.x-2.45f,0,hips.z),vec3(14,0,0)};
        overturned.roll=PI;
        overturned.pivot=.75f;
        overturned.roofTop=1.70f;
        overturned.halfWidth=1.05f;
        overturned.hasWindscreen=false;
        float roofSpeed=0;
        for(int i=0;i<26;++i){
            overturned.position+=overturned.velocity*step;
            roofContact.step(step,world,&overturned);
            roofSpeed=std::max(roofSpeed,roofContact.vehicleImpactSpeed());
        }
        expect(roofSpeed>5.f,"the inverted cabin passed through a resting body");
        expect(!roofContact.resting()&&roofContact.pelvis().x>hips.x+.20f,"moving cabin did not wake or move the resting body");
        std::cout<<"17-body ragdoll: articulation, wall/chassis contacts, sleep and wake passed\n";
        return 0;
    }catch(const std::exception& e){
        std::cerr<<e.what()<<'\n';return 1;
    }
}
