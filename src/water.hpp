#pragma once
#include <glm/glm.hpp>
#include <array>
#include <optional>

namespace ax {
enum class WaterKind { Sea, Lake };
constexpr float CoastStart=576.f;
constexpr float LakeStart=144.f, LakeEnd=288.f, LakeCenter=216.f;
struct LakeBasin { glm::vec2 center;float radius,depth; };
inline constexpr std::array<LakeBasin,2> LakeBasins{{
    {{LakeCenter,LakeCenter},67.f,8.4f},
    {{-288.f,288.f},54.f,5.8f}
}};
constexpr float LakePatchHalf=72.f;

struct Wave {float amplitude,kx,kz,omega;};
struct WaterSample {
    float surface,density;
    glm::vec3 normal,flow;
    WaterKind kind;
};

bool lakeArea(glm::vec3 p);
// 1.6.1 v3: the city is an island. The old south beach (z = CoastStart near x = 0) is kept as it
// was; the rest of the coast wanders around the city with bays, two southern peninsulas and an
// eastern cape. coastDistance is a signed distance in metres to the shoreline, > 0 at sea.
float coastDistance(glm::vec3 p);
enum class Coast : unsigned char { Land, Shore, Sea };
// Class of the grid tile whose asphalt covers p (a tile's road runs 7 m past its -x/-z edge).
// Land tiles are fully on the island, Sea tiles fully in the water, Shore tiles are beach.
Coast coastTile(int i,int j);
Coast coastAt(glm::vec3 p);
bool seaArea(glm::vec3 p);
// Ground that belongs to the street grid: a Land tile, not a lake. Traffic and police stay on it.
bool cityGround(glm::vec3 p);
// A wooden pier sticking out from the old beach: you can walk and drive on its deck.
struct Pier { glm::vec2 lo,hi; float deck; };
constexpr float PierRamp=10.f;
inline constexpr std::array<Pier,1> Piers{{ {{-66.f,566.f},{-58.f,708.f},.62f} }};
// Deck height when p is above a pier (and not far below it), else -1000.
float pierDeck(glm::vec3 p);
float lakeFloor(glm::vec3 p);
// 1.6.1 v4: open sea far from the island. Metres past the safe limit (< 0 inside it). Boats get a
// warning from DangerWarn metres before the limit and take water past it until they sink.
float dangerWater(glm::vec3 p);
constexpr float DangerWarn=70.f;
constexpr float DangerCoast=420.f;   // metres of open water off the nearest beach
float seaFloor(glm::vec3 p);
float waterLevel(WaterKind kind);
const std::array<Wave,4>& wavesFor(WaterKind kind);
std::optional<WaterSample> waterAt(glm::vec3 p,float time);
}
