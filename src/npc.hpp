#pragma once

#include <glm/glm.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ax {
struct World;
struct TrafficBody { glm::vec3 p{}; float yaw=0,width=.96f,height=1.35f; glm::vec3 velocity{}; int driver=-1,parked=-1,cop=-1; };
bool carBlocksCapsule(const TrafficBody&,glm::vec3 feet,float radius,float height);

// Each block has an inset walkable strip. Its eight samples and the two marked
// crosswalks form the graph searched by A*; roads away from crossings are not walkable.
class SidewalkNav {
public:
    struct Node {
        glm::vec3 p{};
        std::array<int,4> links{};
        int count=0;
    };
    explicit SidewalkNav(const World&);
    int nearest(glm::vec3 p) const;
    std::vector<int> path(int start,int end) const;
    const std::vector<Node>& nodes() const {return nodes_;}
private:
    std::vector<Node> nodes_;
};

// Cower: frozen and crouched beside the danger. Report: on the phone to the police.
// Dive: leaping out of a car's path (the game turns it into a short ragdoll).
enum class PedReaction { Walk, WaitToCross, Flinch, Flee, Watch, Cower, Report, Dive };
struct Walker {
    static constexpr float MaxHealth=135.f;
    glm::vec3 p{},prev{},velocity{},coat{};
    float yaw=0,oldYaw=0,phase=0,gait=0;
    bool active=false,down=false;
    bool groundedFall=false;
    bool riding=false;
    PedReaction reaction=PedReaction::Walk;
    float brace=0;
    float courage=.5f,phone=0; // personality 0..1 and how far the phone arm is raised
    // 1.6.1: about one in three people are hotheads who take revenge when knocked down.
    bool hothead=false;
    float punch=0;              // right arm swing while throwing a punch, 0..1
    std::uint32_t id=0;         // changes every time the slot is given to a new person
    float health=MaxHealth;
    bool dead=false;
    bool officer=false;         // police officer on foot patrol (dark blue uniform, cap)
};
struct PedHit {
    std::size_t slot=0;
    glm::vec3 contact{},normal{},feet{};
    float closing=0,fraction=1,yaw=0;
};
inline constexpr std::size_t CrowdCapacity=56;
struct PedHits {
    std::array<PedHit,CrowdCapacity> items;
    std::size_t count=0;
    const PedHit* begin()const{return items.data();}
    const PedHit* end()const{return items.data()+count;}
    bool empty()const{return count==0;}
    std::size_t size()const{return count;}
    const PedHit& front()const{return items.front();}
    const PedHit& operator[](std::size_t i)const{return items[i];}
};

class Crowd {
public:
    static constexpr std::size_t Capacity=CrowdCapacity;
    explicit Crowd(const World& world):nav_(world){}
    void tick(const World&,glm::vec3 focus,glm::vec3 carPosition,glm::vec3 carVelocity,float dt,
              const TrafficBody* traffic=nullptr,std::size_t trafficCount=0,const glm::vec3* player=nullptr,
              float signalTime=-1);
    PedHits sweep(glm::vec3 from,glm::vec3 to,float yaw,glm::vec2 half,glm::vec3 velocity,
                  float begin=0,float end=1,float bodyHeight=1.4f,float yawRate=0) const;
    bool occupied(glm::vec3 feet,float radius,std::size_t ignore=Capacity,float height=1.77f)const;
    void trackFall(std::size_t slot,glm::vec3 feet,bool grounded);
    bool board(std::size_t slot,glm::vec3 seat);
    void knockDown(std::size_t slot);
    void alert(glm::vec3 position,float severity);
    // A crime happened at position. Everyone with a clear view counts as a witness; the
    // ones brave enough start a phone call that ends in a report. Returns the witnesses.
    int witness(const World&,glm::vec3 position,float heat);
    // Makes one walker report on their own (the victim of a carjacking, for instance).
    void accuse(std::size_t slot,float heat);
    // Finished phone calls, one per incident. False when there is nothing to collect.
    bool takeReport(float& heat,glm::vec3& where);
    // Walkers who decided to jump out of a car's way since the last call.
    bool takeDive(std::size_t& slot,glm::vec3& direction);
    // Adds a walker outside the usual sidewalk spawning; urgency above zero starts them fleeing.
    std::size_t spawnAt(glm::vec3 position,float yaw,glm::vec3 threat={},float urgency=0);
    void despawn(std::size_t slot);
    void recover(std::size_t slot,glm::vec3 position,float yaw);
    // Spawn a moving test-scenario walker, exempt from road avoidance and distance recycling.
    std::size_t stageWalker(glm::vec3 position,float yaw);
    void clear();
    // 1.6.1: the game takes over a walker (revenge). They head straight for `goal` at
    // `speed` m/s, ignoring their route and their fear; speed 0 stands and faces the goal.
    void direct(std::size_t slot,glm::vec3 goal,float speed);
    void release(std::size_t slot);
    bool directed(std::size_t slot) const{return slot<Capacity&&agents_[slot].directed;}
    void setHothead(std::size_t slot,bool hothead);
    void setPunch(std::size_t slot,float amount);
    // 1.6.1 v2: takes health away; true when this hit killed them.
    bool hurt(std::size_t slot,float amount);
    void setOfficer(std::size_t slot,bool officer);
    const std::array<Walker,Capacity>& walkers() const{return walkers_;}
    const SidewalkNav& navigation() const{return nav_;}
    const std::vector<int>& route(std::size_t slot) const{return agents_.at(slot).path;}
private:
    struct Agent {
        std::vector<int> path;
        std::size_t next=0;
        int current=-1;
        float pace=1.4f,wait=0;
        bool staged=false;
        glm::vec3 stageStart{},stageAxis{};
        float stageTravel=0;
        int stageSign=1;
        float alarm=0,obstructed=0,shock=0,urgency=0;
        glm::vec3 threat{};
        float report=0,reportHeat=0,diveCooldown=0,threatTime=0;
        std::uint32_t incident=0;
        bool replan=false;
        bool directed=false;
        glm::vec3 goal{};
        float directSpeed=0;
    };
    struct Report {float heat=0;glm::vec3 where{};};
    struct Dive {std::size_t slot=0;glm::vec3 direction{};};
    std::array<Report,8> reports_{};
    std::array<Dive,8> dives_{};
    std::size_t reportCount_=0,diveCount_=0,contagion_=0;
    std::uint32_t incident_=0;
    void fleeRoute(Agent& agent,glm::vec3 from);
    SidewalkNav nav_;
    std::array<Walker,Capacity> walkers_{};
    std::array<Agent,Capacity> agents_{};
    std::uint32_t seed_=397418u;
    std::uint32_t serial_=0;
    static bool temper(float courage);
    static bool patrol(float courage);
    float spawnWait_=0;
    bool spawned_=false;
    std::uint32_t random();
    float unit();
    void recycle(std::size_t slot);
    void chooseRoute(Agent& agent);
    bool spawn(const World&,std::size_t slot,glm::vec3 focus,const TrafficBody*,std::size_t trafficCount);
};
}
