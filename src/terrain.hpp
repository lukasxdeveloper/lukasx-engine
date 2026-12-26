#pragma once
// 1.6.1 v4: the wild side of the island. Mountains fill the north of the island with a road
// (the Estrada da Serra) climbing to a lookout; woods grow on the southern peninsulas and along
// the coast, and a forest park sits in the eastern district. The city itself stays flat.
#include <glm/glm.hpp>
#include <vector>

namespace ax {
enum class Biome : unsigned char { City, Park, Woods, Mountain };
// Biome of grid tile (i,j) and of the tile whose ground covers p (same owner rule as coastAt).
Biome biomeTile(int i,int j);
Biome biomeAt(glm::vec3 p);
inline bool wildBiome(Biome b){return b==Biome::Woods||b==Biome::Mountain;}
// Height of the natural ground: 0 in the city, gentle mounds in the woods, real relief in
// the mountains (with the mountain road carved in). World::ground() adds curbs, beaches and water.
float terrainHeight(float x,float z);
inline float terrainHeight(glm::vec3 p){return terrainHeight(p.x,p.z);}
glm::vec3 terrainNormal(float x,float z);
// The mountain road: a polyline from the city's north edge up to the lookout.
const std::vector<glm::vec2>& serraRoad();
constexpr float SerraHalfWidth=4.2f;
// Distance (m, horizontal) from p to the road centre line and the height of the road there.
float serraDistance(glm::vec3 p,float* roadHeight=nullptr,float* along=nullptr);
float serraLength();
glm::vec3 serraPoint(float along);    // a point on the road surface, along metres from the city
float woodsMound(float x,float z);    // the mounds in a woods tile (0 at the tile's road strips)
}
