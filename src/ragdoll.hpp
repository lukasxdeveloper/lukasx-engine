#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <array>
#include <vector>

namespace ax {
struct World;
struct Item;

struct RagdollCar {
    glm::vec3 position{},velocity{};
    float yaw=0;
    float roll=0,rollRate=0,pivot=.66f,halfHeight=.66f;
    // 1.6.1 v4: the cabin above the body: roof height and where it starts and ends along the
    // car (local z, + is the back). The windscreen slopes from the hood up to the roof front.
    float roofTop=1.32f,cabinFront=-.45f,cabinBack=1.05f;
    float halfWidth=.94f,halfLength=2.12f,yawRate=0;
    bool hasWindscreen=true;
};

// Articulated character island. World coordinates, kilograms, seconds.
class Ragdoll {
public:
    static constexpr int boneCount=17;
    enum Bone { Pelvis, Lumbar, Thorax, Chest, Head,
        LeftUpperArm, LeftForearm, LeftHand, RightUpperArm, RightForearm, RightHand,
        LeftThigh, LeftShin, LeftFoot, RightThigh, RightShin, RightFoot };
    void activate(glm::vec3 feet,float yaw,glm::vec3 linearVelocity,glm::vec3 hitVelocity,
                  glm::vec3 contactPoint,float severity,float initialPitch=0);
    void impulse(glm::vec3 deltaVelocity,glm::vec3 worldPoint);
    // waterTime is the simulation clock used to sample the waves, or -1 to ignore water.
    void step(float dt,const World& world,const RagdollCar* car=nullptr,float waterTime=-1);
    void append(std::vector<Item>& out,float alpha,glm::vec3 coat,glm::vec3 pants,
                float uprightBlend=0,glm::vec3 standFeet={},float standYaw=0,const World* floor=nullptr) const;
    glm::vec3 pelvis() const;
    glm::vec3 velocity() const;
    glm::vec3 bonePosition(int bone) const;
    float maxJointGap() const;
    bool faceDown() const;
    // 1.6.1 v4: how far each joint is outside its limits (radians, worst axis) - for tests.
    float worstLimitError() const;
    float kineticEnergy() const;
    // Peak normal closing speed transferred by a vehicle contact in the last step.
    float vehicleImpactSpeed() const {return vehicleImpactSpeed_;}
    bool resting() const;
    float elapsed=0;
private:
    struct Body {
        glm::vec3 p{},prev{},v{},w{},invI{};
        glm::quat q{1,0,0,0},oldQ{1,0,0,0};
        glm::mat3 worldInvI{0};
        float invMass=0;
    };
    struct Joint {
        glm::vec3 a{},b{},cached{};
    };
    struct CachedContact {
        glm::vec3 point{},normal{},tangent{};
        float lambda=0;
        int feature=-1;
    };
    std::array<Body,boneCount> bodies{};
    std::array<Joint,boneCount-1> joints{};
    std::array<std::array<CachedContact,8>,boneCount> cache{};
    float severity_=0, quiet_=0, waterTime_=-1,vehicleImpactSpeed_=0;
    glm::vec3 localHit_{};
    glm::vec3 braceDirection_{};
    float brace_=0;
    bool proneAtRest_=false;   // which get-up to play, decided when the body comes to rest
    bool asleep_=false;
    void substep(float dt,const World& world,const RagdollCar* car,float timeBeforeCarPose);
};
}
