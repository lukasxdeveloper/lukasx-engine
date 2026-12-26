#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cstdint>
#include <array>
#include <algorithm>
#include <vector>
#include <tuple>
#include <optional>
#include "ragdoll.hpp"
#include "npc.hpp"
#include "jobs.hpp"
#include "water.hpp"
#include "terrain.hpp"

namespace ax {
struct Scene;
struct SceneSpawn;
using glm::vec2; using glm::vec3; using glm::vec4; using glm::mat4;
constexpr float PI=3.14159265f, STEP=1.f/120.f;
constexpr int GRID=62;             // 1.6.1 v3: was 32; the old map is the middle 32x32
constexpr int OldGridOffset=(GRID-32)/2;
constexpr float TILE=72, HALF=GRID*TILE*.5f;
using Id=std::uint32_t;
template<class T> struct Pool {
    std::vector<std::optional<T>> data;
    void put(Id e,T t){if(e>=data.size())data.resize(e+1);data[e]=std::move(t);}
    T* get(Id e){return e<data.size()&&data[e]?&*data[e]:nullptr;}
    const T* get(Id e)const{return e<data.size()&&data[e]?&*data[e]:nullptr;}
};
struct Transform{vec3 p{}, prev{}; float yaw=0, oldYaw=0;};
enum class Drivetrain : std::uint8_t { Rear, Front, All };
struct VehicleSpec{
    const char* name;
    float mass, torque, finalDrive, topSpeed, wheelbase, roof, cabinLength, cabinZ;
    vec3 color;
    // 1.6.0 dynamics: centre-of-gravity height (m), static share of the weight on the
    // front axle, peak tyre friction, cargo capacity (kg) and which axle is driven.
    float cgHeight, frontWeight, tyreGrip, payloadMax;
    Drivetrain drive;
    float hull; // displaced volume in m3 when fully submerged; above zero marks a boat
};
// 1.6.1: TAXI, PICAPE and CUPE join the road cars; the speedboat moved to the end of the table.
constexpr int CarModels=10, BoatModel=10, VehicleModels=11;
const VehicleSpec& vehicleSpec(int model);
// 1.6.1: a paint for a parked or traffic car. Most get a colour from the city palette,
// some keep the model's signature colour (taxis are always yellow).
vec3 vehiclePaint(int model,unsigned seed);
struct Vehicle{
    // Cargo in kg. It adds to the mass everywhere: traction, braking, impacts and flotation.
    float payload=0;
    // Filtered accelerations in g. lateralG is the calibrated load; curveG is for telemetry.
    float longG=0,lateralG=0,frontLoad=0,rearLoad=0,slipFront=0,slipRear=0;
    float curveG=0;
    float wheelSpin=0,surface=1,tipTimer=0;
    bool police=false;
    float speed=0,steer=0,rpm=900,shift=0,wheel=0;
    int gear=1,model=0;
    vec3 color{.81f,.23f,.055f};
    bool hit=false,hoodGone=false,doorGone=false;
    bool windshieldBroken=false;
    float damage=0,dive=0,bank=0,slide=0;
    float diveRate=0,bankRate=0,roll=0,rollRate=0,rollTime=0,detachedSide=0;
    float heave=0,oldHeave=0,heaveRate=0,grip=1.f;
    float yawRate=0,steeringYaw=0,pushedFor=0;
    float frontSteerAngle=0;
    float verticalSpeed=0,immersion=0,flood=0,waterPitch=0,waterRoll=0;
    // 1.6.1 v4: the ground plane under the car in the woods and the mountains (radians).
    float slopePitch=0,slopeRoll=0,fallSpeed=0;
    float waterPitchRate=0,waterRollRate=0;
    float wobble=0,wobblePhase=0;
    std::array<float,4> dents{};
    std::uint32_t lostParts=0;
    std::uint8_t burstTyres=0;
    bool waterStall=false;
    float oldRoll=0,rock=0,rockRest=0,rockTimer=0,rockTarget=0;
    int rockStroke=0;
    bool righting=false,rockBlocked=false;
    // 1.6.1 v4: un-flipping. stuckTimer counts the seconds overturned and (almost) stopped;
    // after 2.5 s holding G / B rights the car with a smooth push. The righting itself is an
    // eased motion from rightFrom to rockTarget over rightDuration seconds.
    float stuckTimer=0,unflipHold=0,rightFrom=0,rightClock=0,rightDuration=0,nudgeTime=0;
    vec3 nudge{};
    bool assisted=false,unflipBlocked=false;
    std::array<float,4> wheelTravel{},wheelRate{};
    // 1.6.1 v2: structural health 0..100. Under 30 the engine smokes; at 0 it is on fire and
    // `fire` counts the seconds until it explodes. A burnt car is a carcass: no wheels, no drive.
    float health=100,fire=0,smoke=0,burnTime=0;
    bool burnt=false,blamed=false,onFire=false;   // blamed: the player crashed into it
};
bool overturned(const Vehicle& v);
inline bool isBoat(const Vehicle& v){return v.model==BoatModel;}
float vehicleMass(const Vehicle& v);
float cargoHeight(const Vehicle& v);
constexpr float UnflipDelay=2.5f;
// 1.6.1 v4: breath per second while swimming (1 = full lungs) and drowning damage per second.
constexpr float BreathTread=1.f/75.f,BreathSwim=1.f/42.f,BreathSprint=1.f/19.f,BreathRecover=.25f,DrownDamage=12.f;   // 1.6.1 v4: seconds stuck before G / B can right the car
struct DriveInput{float throttle=0,steer=0;bool brake=false,handbrake=false;};
// Advances speed, lateral slip and yaw rate. Returns the roll direction (-1 or 1) when
// cornering load lifts the inside wheels of a tall vehicle past its tipping point, else 0.
int stepDrive(Vehicle&,const DriveInput&,bool tipped,float surfaceGrip,float dt);
float frontWheelAngle(const Vehicle&,bool left);
struct RoadContact{float front=1.f,rear=1.f,roughness=0.f,drag=0.f,pull=0.f;};
int stepDrive(Vehicle&,const DriveInput&,bool tipped,const RoadContact&,float dt);
// aground: the hull is resting on the bed or the beach, as opposed to flying off a wave.
void stepBoat(Vehicle&,const DriveInput&,bool aground,float dt);
mat4 chassisPose(mat4 root,const Vehicle& v,float roll,float alpha=1.f);
mat4 shellPose(mat4 chassis,const Vehicle& v);
float chassisHalfHeight(const Vehicle& v);
TrafficBody trafficBody(const Transform&,const Vehicle&);
mat4 windshieldPose(const mat4& shell,const Vehicle&);
float windshieldHeight(const Vehicle&);
struct Ped{float phase=0, gait=0, lean=0, leanVel=0, bank=0, bankVel=0, recoil=0, cooldown=0; vec3 velocity{}; bool seated=false,swimming=false;float up=0,crouch=0,stamina=1,tapBoost=0,tapWindow=0,phone=0;
    static constexpr float MaxHealth=150.f;
    // 1.6.1: shove counts down from 1 while both arms push forward; punch raises the right arm.
    float shove=0,shoveCooldown=0,punch=0;
    float health=MaxHealth,cuffed=0,hurtFlash=0,fireExposure=0;
    bool officer=false;   // render-only: draw the police uniform
    // 1.6.1 v3: pistol raised (officers, render-only), kneeling with the hands up (surrender),
    // and the player's own punch cooldown.
    float aim=0,surrender=0,punchCooldown=0;
    // 1.6.1 v4: breath while swimming (1 full, 0 out of air), how far an exhausted swimmer has
    // sunk below the surface and the clock for the drowning damage.
    float breath=1,sink=0,drownClock=0;
    // 1.6.1 v4 (render): landing squash after a jump, turning rate for the body lean.
    float landing=0,turnRate=0,airTime=0;
};
struct Registry {
    Id count=0;
    std::tuple<Pool<Transform>,Pool<Vehicle>,Pool<Ped>> stores;
    Id create(){return count++;}
    template<class T> T& add(Id e,T t={}){auto& p=std::get<Pool<T>>(stores);p.put(e,t);return *p.get(e);}
    template<class T> T& get(Id e){return *std::get<Pool<T>>(stores).get(e);}
    template<class T> const T& get(Id e) const {return *std::get<Pool<T>>(stores).get(e);}
    template<class A,class B,class F> void each(F f){
        auto& a=std::get<Pool<A>>(stores); auto& b=std::get<Pool<B>>(stores);
        for(Id e=0;e<count;++e)if(auto* x=a.get(e))if(auto* y=b.get(e))f(e,*x,*y);
    }
};
enum Surface { Concrete, Asphalt, Building, Paint, Metal, Glass, Lamp, Rubber, Fabric, Skin, Park, RoadMark, GlassChip,
               Foliage, Bark, Soil, Terrain, Rock };
enum class ItemMesh : std::uint8_t { Box, Panel, Nose, Tail, Tyre, Canopy, Conifer, Grass, Boulder, Count };
struct Item {mat4 model{1}; vec4 tint{1}; ItemMesh mesh=ItemMesh::Box;}; // rgb linear; alpha is surface code
Item box(vec3 center, vec3 size, vec3 color, Surface surface=Concrete, const mat4& parent=mat4(1));
struct Bounds {vec3 lo,hi;};
struct SceneInstance {Item item; Bounds bounds; bool collision, visible;};
struct Tile{std::vector<Item> solid, detail;std::vector<Bounds> colliders, footprint; Bounds bounds{};std::vector<int> posts;
    // Small plants are rendered only close to the camera and do not cast shadows.
    std::vector<Item> trees,treesFar,understory;std::vector<int> treeIds;};
enum class TreeKind : std::uint8_t { Pine, Oak, Birch, Bush };
struct Tree{
    vec3 base{};
    Bounds rootBounds{};
    float height=0,radius=0,yaw=0,scale=1;
    TreeKind kind=TreeKind::Pine;
    bool broken=false;
    int tile=-1;
    std::uint32_t nearFirst=0,nearCount=0,farFirst=0,farCount=0,collider=0;
    vec3 tint{1,1,1};
};
void treeItems(const Tree&,std::vector<Item>& nearItems,std::vector<Item>& farItems);
// 1.6.1 v2: a street lamp. It stays in the tile geometry until a car snaps it off; then the
// pole, arm and lamp are hidden there and a LampPost prop takes their place.
struct LampPost{
    vec3 base{};
    int tile=-1;
    bool alongX=false;           // the arm points along -x (else along -z)
    std::uint32_t pole=0,foot=0,arm=0,head=0,collider=0;
    Item poleItem,footItem,armItem,headItem;
    Bounds bounds{};
    bool broken=false;
};
// Where the player comes back: the hospital door after dying, the police station after an arrest.
inline const vec3 HospitalDoor{-10.05f,.14f,36.f};
inline const vec3 StationDoor{-10.05f,.14f,-27.f};
constexpr float DoorYaw=PI*.5f;      // both doors face east, onto the boulevard
struct World{
    std::vector<Tile> tiles;
    explicit World(std::uint32_t seed=7031);
    void setScene(const Scene& scene);
    const std::vector<SceneInstance>& sceneInstances() const {return sceneObjects;}
    template<class F> void nearby(vec2 lo,vec2 hi,F f) const {
        const int minX=tileIndex(lo.x),maxX=tileIndex(hi.x),minZ=tileIndex(lo.y),maxZ=tileIndex(hi.y);
        // Procedural tiles start 7 m before their grid origin. A trunk near that
        // edge is stored in its owning tile even if its entire AABB is over the seam.
        const int tileMaxX=tileIndex(hi.x+7.f),tileMaxZ=tileIndex(hi.y+7.f);
        for(int z=minZ;z<=tileMaxZ;++z)for(int x=minX;x<=tileMaxX;++x)
            for(auto& b:tiles[z*GRID+x].colliders) f(b);
        if(sceneBuckets.empty())return;
        for(int z=minZ;z<=maxZ;++z)for(int x=minX;x<=maxX;++x){
            for(const auto index:sceneBuckets[z*GRID+x]){
                const auto& b=sceneObjects[index].bounds;
                // Report a cross-tile collider only at its first tile in the query.
                if(x==std::max(minX,tileIndex(b.lo.x))&&z==std::max(minZ,tileIndex(b.lo.z)))f(b);
            }
        }
    }
    struct Contact{vec3 normal,point;float penetration;vec3 velocity{};int driver=-1,parked=-1,cop=-1;const Bounds* obstacle=nullptr;};
    std::optional<Contact> contact(vec3 p,vec2 half,float yaw,float height,const Contact* separating=nullptr) const;
    bool blocked(vec3 p,vec2 half,float yaw,float height) const;
    bool capsuleBlocked(vec3 feet,float radius,float height) const;
    float capsuleSweep(vec3 from,vec3 to,float radius,float height) const;
    float ray(vec3 from,vec3 to,float padding) const;
    float fastSphereSweep(vec3 from,vec3 to,float radius,vec3& normal)const;
    float ground(vec3 p) const;
    float wheelSurface(vec3 anchor,float maxDrop)const;
    // Tyre friction multiplier of the ground under p: asphalt, pavement, grass, sand or mud,
    // scaled down by rain (wetness 0..1).
    float grip(vec3 p,float wetness)const;
    RoadContact tyreContacts(const Transform&,const Vehicle&,float wetness)const;
    std::vector<LampPost> posts;
    // Nearest standing lamp post whose base is within reach of p (xz), or -1.
    int postNear(vec3 p,float reach)const;
    void breakPost(int index);
    void restorePost(int index);
    // 1.6.1 v4: forests.
    std::vector<Tree> trees;
    int treeNear(vec3 p,float reach)const;   // a standing tree whose trunk is within reach, or -1
    void breakTree(int index);
    void restoreTree(int index);
    void bendTree(int index,glm::quat from,glm::quat to);
    vec3 groundNormal(vec3 p)const;          // up on the flat city, the terrain normal elsewhere
private:
    static int tileIndex(float v){return glm::clamp(int(glm::floor((v+HALF)/TILE)),0,GRID-1);}
    std::vector<SceneInstance> sceneObjects;
    std::vector<std::vector<std::size_t>> sceneBuckets;
    void plantWild(int ti,int tj,Biome biome);
    void plantUrban(std::uint32_t seed);
    void plantTree(Tile& tile,int tileIndex,TreeKind kind,vec3 base,float yaw,float scale,vec3 tint);
};
vec3 vehicleVelocity(const Transform&,const Vehicle&);
void solveChassisImpact(const Transform&,Vehicle&,const Transform&,Vehicle&,const World::Contact&);
void updateSuspension(const World&,const Transform&,Vehicle&,float acceleration,float turnRate,float dt);
// 1.6.1 v4: keeps a land vehicle on the terrain (height and slope) in the woods and the mountains.
void followTerrain(const World&,Transform&,Vehicle&,float dt);
std::optional<World::Contact> vehicleContact(vec3 position,float yaw,float width,const TrafficBody&);
bool signalAllows(vec3 junction,vec3 direction,float time);
struct Game;
struct Input;
Input cornerPilot(const Game& game);   // 1.6.1 v3: autopilot for the corner scene
Input serraPilot(const Game& game,float cruise=13.f);   // 1.6.1 v4: drives up the mountain road
Input lanePilot(const Game& game,float x,float cruise);  // 1.6.1 v4: holds a north-south lane at x
struct Input{float move=0, side=0, throttle=0, steer=0, look=0;bool brake=false, interact=false, sprint=false, jump=false, crouch=false, handbrake=false, sprintTap=false, push=false, punch=false;
    bool unflip=false;   // G / pad B held while overturned
    bool climbRoof=false;
};
enum class Scenario {City,Runover,Crash,Blast,Pursuit,Rollover,Push,Coast,Lake,Weight,Boat,Brawl,Theft,Post,Wreck,Police,Death,
    Surrender,Shootout,CopFight,Island,Corner,   // 1.6.1 v3
    Unflip,Tumble,Sink,Drown,Manhunt,Forest,Mountain};   // 1.6.1 v4
enum class ImpactKind {Pedestrian,Vehicle,Ejection,Blast};
struct Impact{std::uint32_t serial=0;vec3 position{},direction{};float strength=0;ImpactKind kind=ImpactKind::Vehicle;};
struct Telemetry {
    int impacts=0,runovers=0,ejections=0,activeRagdolls=0,pedestrians=0,climbs=0,recoveries=0,assistedRecoveries=0;
    int glassBreaks=0,civilianCars=0,redWaits=0,driverYields=0,junctions=0,horns=0,vehiclePushes=0;
    int waterEntries=0,partsLost=0,boatsSunk=0,drownings=0,roadblocks=0,pits=0,footOfficers=0,searches=0;
    int propHits=0,propsBroken=0,activeProps=0,floatingBodies=0;
    int witnessReports=0,carjacks=0,dives=0,panics=0,abandoned=0;
    int copsActive=0,copRams=0,busts=0,escapes=0,tipOvers=0;
    int shoves=0,grudges=0,punches=0,knockouts=0,carThefts=0; // 1.6.1
    int treesBroken=0,postsBroken=0,fires=0,explosions=0,deaths=0,playerDeaths=0,arrests=0,doorPulls=0; // 1.6.1 v2
    int shotsFired=0,shotsHit=0,surrenders=0,playerPunches=0,copsHit=0,copsKnockedOut=0,copsKilled=0; // 1.6.1 v3
    float impactSpeed=0,peakLateralG=0,heaviestPush=0;
    int tyresBurst=0;
};
struct DebugLine{vec3 a,b;vec4 color;};
struct Fall{
    Ragdoll rig;
    vec3 feet{};
    float recover=-1,yaw=0;
    float retry=0;
    bool faceDown=false;
    bool wet=false,dive=false;
    float afloat=0;
    // 1.6.1 v2: a dead body never gets up; lastSpeed feeds the impact damage of a hard landing.
    bool dead=false;
    float deadTime=0,lastSpeed=0,hurtCooldown=0,unseen=0;
};
// Loose street objects simulated as rigid boxes. Mass decides everything: what a car
// sends flying, what slows it down and what it cannot move at all.
enum class PropKind : std::uint8_t { Cone, Crate, Barrel, Bin, Tyre, Dumpster, Barrier, LampPost, Sapling, FallenPine, FallenOak };
struct PropSpec{
    const char* name;
    vec3 half;
    float mass,friction,bounce;
    float displacement; // m3 of water pushed aside when fully under; mass/displacement < 1000 floats
    float breakSpeed;   // velocity change in one hit that shatters it, 0 for unbreakable
    vec3 color;
    Surface surface;
};
const PropSpec& propSpec(PropKind);
struct Prop;
void appendProp(std::vector<Item>& out,const Prop&,float alpha);
struct Prop{
    vec3 p{},prev{},v{},w{};
    glm::quat q{1,0,0,0},oldQ{1,0,0,0};
    PropKind kind=PropKind::Cone;
    bool active=false,asleep=false;
    float quiet=0,immersion=0;
    int tile=-1;
};
constexpr size_t PropCount=96;
struct Debris{vec3 p{},prev{},vel{},size{},color{};float age=0,life=0,spin=0;Surface material=Metal;};
struct Shard{
    vec3 p{},prev{},velocity{},axis{0,1,0};
    float age=0,life=0,size=0,angle=0,spin=0;
};
enum class Part : std::uint32_t {
    LeftDoor=1,RightDoor=2,FrontBumper=4,RearBumper=8,
    FrontLeftWheel=16,RearLeftWheel=32,FrontRightWheel=64,RearRightWheel=128,
    // 1.6.1 v2: mirrors and the boot lid come off; lamps only break.
    LeftMirror=256,RightMirror=512,Trunk=1024,
    FrontLeftLamp=2048,FrontRightLamp=4096,RearLeftLamp=8192,RearRightLamp=16384,
    Hood=32768,FrontLeftFender=65536,FrontRightFender=131072
};
constexpr std::uint32_t AllWheels=16|32|64|128;
struct LoosePanel{
    vec3 p{},prev{},velocity{},size{},color{},angular{};
    glm::quat orientation{1,0,0,0},previousOrientation{1,0,0,0};
    float mass=12.f,quiet=0,age=0;
    Part part=Part::Hood;
    Surface material=Paint;
    bool active=false,sleeping=false;
};
bool lostPart(const Vehicle&,Part);
Part wheelPart(size_t wheel);
inline bool flatTyre(const Vehicle& vehicle,size_t wheel){return (vehicle.burstTyres&(1u<<wheel))!=0;}
struct WaterSpray{vec3 p{},prev{},v{};float age=0,life=0,radius=0;};
struct ParkedCar {Transform pose;Vehicle vehicle;int occupant=-1;float seatTimer=0;};
struct Climb{
    int vehicle=-1;
    bool ontoRoof=false;
    float side=1, elapsed=0, oldElapsed=0;
    vec3 start{}, approach{}, step{}, sill{}, seat{}, handle{}, rail{};
    vec3 position(float elapsed)const;
    float door(float elapsed)const;
    static constexpr float Duration=1.58f;
};
struct RoofRide{
    int vehicle=-1;
    vec2 local{};
    vec3 anchor{}, velocity{};
};
constexpr size_t ParkedCount=16; // fourteen cars and two moored boats
constexpr size_t DriverCount=10;
constexpr size_t CopCount=8;   // 1.6.1 v4: up to six in pursuit plus a two-car roadblock
using Traffic=std::array<TrafficBody,ParkedCount+1+CopCount+DriverCount>;
enum class DriverState { Cruise, Red, Following, Yield, Turning, Hazard, Panic, PullOver };
struct Driver {
    Transform pose;
    Vehicle vehicle;
    vec3 junction{};
    int direction=0,next=0;
    float curve=-1,desired=0,temperament=1,hazard=0;
    float waiting=0,congestion=0,hornCooldown=0;
    bool passing=false;
    bool rejoining=false;
    unsigned trips=0;
    DriverState state=DriverState::Cruise;
    bool active=false;
    // 1.6.0: a frightened driver either floors it (panic) or leaves the car where it stopped.
    float panic=0,shock=0;
    bool abandoned=false;
};
enum class Crime { HitPedestrian, Carjack, RamVehicle, HitPolice, Assault, Kill, Arson };
enum class CopState { Respond, Chase, Search, Reverse, Leave, Roadblock };
struct Cop{
    Transform pose;
    Vehicle vehicle;
    CopState state=CopState::Respond;
    vec3 goal{};
    float stuck=0,reverse=0,ramCooldown=0,age=0;
    bool active=false,sees=false;
    // 1.6.1 v4: pursuit role (0 = PIT from the rear quarter, 1 = cut off ahead, 2+ = ram),
    // and for a roadblock car the road it blocks.
    int role=0;
    vec3 blockAt{},blockAxis{};
};
// Wanted level. Heat only rises when a crime is seen: by a patrol car with line of
// sight, or by a pedestrian who lives long enough to finish a phone call.
struct Wanted{
    int stars=0;
    float heat=0,unseen=0,bust=0,spawnTimer=0,notice=0;
    vec3 lastKnown{};
    bool visible=false,busted=false;
    // 1.6.1 v4: search phase (out of sight: the units comb an area around the last known
    // position that grows with time), roadblock timer and the on-foot officer timer.
    bool searching=false;
    float searchRadius=0,roadblockTimer=0,footTimer=0;
};
// 1.6.1 revenge. Down: on the ground after the hit. Recover: back on their feet, sizing
// you up. Chase/Windup: running at you on foot and throwing a punch. ToCar/OpenDoor: going
// for the driver's door. Enter: you are on the pavement and they are getting in.
// Driving: they have your car (only while the game drives car 0 for them).
enum class GrudgeState : std::uint8_t { None, Down, Recover, Chase, Windup, ToCar, OpenDoor, Enter, Driving };
struct Grudge{
    GrudgeState state=GrudgeState::None;
    std::uint32_t walker=0;      // Walker::id of the person holding the grudge
    float timer=0,patience=0,cooldown=0,fast=0;
    int hits=0;
};
struct Game{
    World world; Crowd crowd; Registry ecs; Id car, player;
    Telemetry telemetry; Impact impact; Scenario scenario=Scenario::City;
    Wanted wanted;
    std::array<Cop,CopCount> cops{};
    std::array<Prop,PropCount> props{};
    float hitFlash=0,sceneAge=0,playerTravel=0;
    float wetness=0; // 0 dry, 1 soaked; set by the host from the weather
    vec3 propHitPosition{};
    float propHitStrength=0;
    std::uint32_t propHitSerial=0;
    std::optional<Fall> playerFall;
    std::vector<std::optional<Fall>> falls;
    std::array<Debris,112> debris{};
    std::array<LoosePanel,48> panels{};
    std::array<ParkedCar,ParkedCount> parked{};
    std::array<Driver,DriverCount> drivers{};
    std::array<Shard,96> shards{};
    std::array<WaterSpray,144> spray{};
    vec3 glassPosition{};
    std::uint32_t glassSerial=0;
    vec3 hornPosition{};
    std::uint32_t hornSerial=0;
    std::optional<Climb> climb;
    std::optional<RoofRide> roofRide;
    std::array<Grudge,Crowd::Capacity> grudges{};
    int thief=-1;           // crowd slot of the person driving the player's car, or -1
    float thiefTimer=0,jackDoor=0,theftNotice=0;
    float copDoor=0;        // 1.6.1 v2: driver door held open by an officer
    bool cuffLock=false;    // an officer is cuffing the player right now
    vec3 meleePosition{};   // last shove or punch, for the sound
    float meleeStrength=0;
    std::uint32_t meleeSerial=0;
    // 1.6.1 v2: smoke and flames from damaged cars (billboards drawn by the renderer).
    struct Puff{vec3 p{},prev{},v{};float age=0,life=0,size=0;bool flame=false;};
    std::array<Puff,220> smoke{};
    size_t nextSmoke=0;
    // Police officers on foot, one entry per crowd slot (like grudges).
    enum class OfficerState : std::uint8_t { None, Respond, Hold, ToCar, OpenDoor, Cuff };
    struct Officer{OfficerState state=OfficerState::None;std::uint32_t walker=0;float timer=0,unseen=0,fast=0;
        // Stepping round a car or a corner when the straight line is blocked.
        vec3 detour{},last{};float detourTime=0,stuck=0;int side=1;
        // 1.6.1 v3: pistol drawn (0..1), seconds of warnings shouted, time to the next shot.
        float aim=0,warn=0,cooldown=0;int shots=0;};
    std::array<Officer,Crowd::Capacity> officers{};
    // 1.6.1 v3: gunfire. Each shot leaves a muzzle flash and a tracer for a moment.
    struct Shot{vec3 from{},to{};float age=1;bool hit=false;};
    std::array<Shot,10> shots{};
    size_t nextShot=0;
    std::uint32_t shotSerial=0;      // changes on every shot (for the sound)
    vec3 shotPosition{};
    float idle=0;                    // s on foot without touching the controls
    bool surrendered=false;          // on the knees with the hands up
    float gunpoint=0;                // s an officer has been aiming at the player
    enum class Shout : std::uint8_t { None, Freeze, HandsUp, Surrender, Fire };
    Shout shout=Shout::None;         // what the nearest armed officer is shouting (HUD)
    float shoutTimer=0;
    float copRage=0;                 // s the police shoot without warning (an officer was hit)
    // Seconds left on the small health bar shown above each crowd member after a hit.
    std::array<float,Crowd::Capacity> healthBars{};
    bool aimedAt()const;             // an officer has the player at gunpoint
    int punchTarget()const;
    void punchWalker(size_t slot);
    bool fireAt(size_t slot,vec3 target,float playerSpeed);   // false: no clear shot, nothing fired
    bool fireAtTyre(size_t slot);
    void updateGunfire(float dt);
    void showHealthBar(size_t slot,bool died=false);
    // Fade to black after dying or being arrested, then respawn (hospital or police station).
    enum class Fade : std::uint8_t { None, Dying, Arrest };
    Fade fadeKind=Fade::None;
    float fadeTimer=0,bannerTimer=0;
    Fade banner=Fade::None;      // which message to show ("VOCE MORREU" / "PRESO")
    std::vector<int> brokenPosts;
    std::vector<int> brokenTrees;   // 1.6.1 v4
    struct TreeMotion {
        int index;
        vec3 axis{1,0,0};
        float bend=0,speed=0,strain=0;
        bool failing=false;
        glm::quat displayed{1,0,0,0};
    };
    std::vector<TreeMotion> treeMotions;
    float sinkNotice=0;
    // 1.6.1 v4: police radio line on the HUD.
    const char* radio=nullptr;
    float radioTimer=0;
    void radioSay(const char* line){radio=line;radioTimer=4.f;}
    void spawnRoadblock();
    void spawnFootOfficer();
    void announceStars(int stars);             // 1.6.1 v4: seconds left of the "the boat sank" banner
    size_t nextPanel=0;
    size_t nextDebris=0;
    size_t nextShard=0;
    size_t nextSpray=0;
    Game();
    bool placePlayer(const SceneSpawn& spawn);
    void resetScenario(Scenario scene);
    void tick(const Input& in,float dt=STEP);
    bool driving()const{return ecs.get<Ped>(player).seated;}
    bool down()const{return playerFall.has_value();}
    bool canEnter()const;
    bool canClimb()const;
    bool canClimbRoof()const;
    bool onVehicleRoof()const{return roofRide.has_value();}
    bool climbingRoof()const{return climb&&climb->ontoRoof;}
    bool canCarjack()const;
    // 1.6.1: the walker a shove would hit right now, or -1.
    int shoveTarget()const;
    bool canShove()const{return shoveTarget()>=0;}
    // Someone with a grudge is coming for the player.
    bool threatened()const;
    // Gives a hothead a reason for revenge. False if they let it go.
    bool provoke(size_t slot,bool hardHit=false);
    // Registers a crime at a position. It only becomes heat if somebody saw it.
    void commitCrime(Crime,vec3 at);
    void setWanted(int stars);
    // Cycles the cargo of the current vehicle: empty, half, full. False if it cannot carry any.
    bool cycleCargo();
    size_t spawnProp(PropKind,vec3 position,float yaw,int tile=-1,bool asleep=true);
    const Cop* nearestCop(vec3 from)const;
    // 1.6.1 v2: health, death, arrests and wrecks.
    float playerHealth()const{return ecs.get<Ped>(player).health;}
    bool dead()const{return fadeKind==Fade::Dying;}
    bool arrested()const{return fadeKind==Fade::Arrest;}
    bool cuffed()const{return ecs.get<Ped>(player).cuffed>.01f||cuffLock;}
    float fade()const;           // 0 clear .. 1 black
    void hurtPlayer(float amount,vec3 from,bool continuous=false);
    void killPlayer();
    // Damage a pedestrian; true when it kills them.
    bool hurtWalker(size_t slot,float amount);
    void setOfficer(size_t slot,bool officer);
    // Puts a vehicle on fire right away (tests and the wreck scene); fuse in seconds.
    void ignite(Vehicle&,float fuse=5.f);
    int officerChasing()const;   // crowd slot of an officer coming for the player, or -1
    bool climbing()const{return climb.has_value();}
    float stamina()const{return ecs.get<Ped>(player).stamina;}
    const Transform& focus()const{return ecs.get<Transform>(driving()?car:player);}
    std::vector<Item> actors(float alpha) const;
    std::vector<DebugLine> debugLines() const;
private:
    void emit(ImpactKind kind,vec3 p,vec3 dir,float speed,float strength);
    void fragments(vec3 p,vec3 dir,float strength,ImpactKind kind);
    void updateFalls(float dt);
    void updateWanted(float dt);
    void updatePolice(float dt);
    void spawnCop(bool behindPlayer);
    void addHeat(float amount,vec3 at);
    void updateProps(float dt,const Traffic&,size_t count);
    void streamProps();
    void breakProp(Prop&,vec3 velocity);
    bool propBlocksCapsule(vec3 feet,float radius,float height,vec3 push);
    void updateCrowdEvents();
    size_t leaveVehicle(Driver&);
    std::vector<bool> propTiles;
    size_t trafficSnapshot(Traffic&)const;
    void spawnDrivers();
    void updateDrivers(float dt);
    void updatePushedParked(float dt);
    void updateWaterEffects(float dt);
    void waterVehicle(Transform&,Vehicle&,float dt,bool playerCar);
    void sprayWater(vec3 origin,vec3 velocity,float strength);
    void damageBody(Vehicle&,const Transform&,vec3 velocity,vec3 normal,vec3 contact,float closing);
    void losePart(Vehicle&,const Transform&,Part,vec3 velocity,vec3 normal,float severity);
    void advancePushed(Transform&,Vehicle&,float dt,const Traffic&,size_t count,size_t self);
    void updateGlass(float dt);
    std::optional<vec3> breakWindshield(Vehicle&,const Transform&,vec3 direction,float strength,float lateral);
    bool walkerImpact(const PedHit&,vec3 velocity,bool byPlayer=false);
    void walkerStrike(size_t slot,vec3 contact,vec3 direction,float closing,bool byPlayer);
    int enterableVehicle(Climb* plan=nullptr)const;
    bool planClimb(int index,const Transform&,const Vehicle&,vec3 feet,Climb& result)const;
    bool climbClear(int index,vec3 from,vec3 to,float height)const;
    std::pair<const Transform*,const Vehicle*> roofVehicle(int index)const;
    bool planRoofClimb(Climb& result)const;
    void carryRoofRider(float dt);
    float playerFloor();
    void landOnVehicleRoof(float previousHeight);
    int roofLaunchVehicle=-1;
    vec3 roofLaunchVelocity{};
    void mount(int index,Traffic& traffic);
    void updateClimb(const Input&,float dt,Traffic& traffic);
    void updateRoll(const Input&,float dt,const Traffic&,size_t count);
    void updatePanels(float dt,const Traffic&,size_t count);
    bool releaseOccupant(ParkedCar&);
    void updateParked(float dt);
    void blast();
    void shove(size_t slot);
    void punchPlayer(size_t slot,bool hard);
    void updateGrudges(float dt);
    void pullOutPlayer(size_t slot);
    bool handOffStolenCar();
    void evictThief();
    DriveInput thiefDrive(float dt);
    void melee(vec3 at,float strength);
    void dragOutPlayer();
    void updateHealth(float dt);
    void updateFade(float dt);
    void respawnPlayer(vec3 at,float yaw);
    void updateOfficers(float dt);
    bool officerSees(vec3 at,float range)const;
    void updateWrecks(float dt);
    void explode(Transform&,Vehicle&,bool playerCar);
    void puff(vec3 at,vec3 velocity,float size,float life,bool flame);
    void updateSmoke(float dt);
    bool hitLampPost(Transform&,Vehicle&,const World::Contact&,vec3 velocity,float closing);
    bool hitTree(Transform&,Vehicle&,const World::Contact&,vec3 velocity,float closing);   // 1.6.1 v4
    void updateFallingTrees(float dt);
    void hurtByFall(Fall&,size_t slot,float dt);
    Jobs jobs;
};
vec3 forward(float yaw);
float angleMix(float a,float b,float t);
vec3 interpolated(const Transform& t,float alpha);
}
