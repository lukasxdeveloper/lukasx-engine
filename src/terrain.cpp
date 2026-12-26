// 1.6.1 v4: biomes, the mountain heightfield and the mountain road.
#include "terrain.hpp"
#include "sim.hpp"
#include <algorithm>
#include <cmath>

namespace ax {
namespace {
float smooth(float a,float b,float x){const float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3-2*t);}
constexpr int OldLo=OldGridOffset,OldHi=OldGridOffset+32;
// Forest park: a 3 x 3 block in the eastern district.
constexpr int ParkI0=50,ParkJ0=25,ParkSize=3;
const std::vector<Biome>& biomes(){
    static const std::vector<Biome> table=[]{
        std::vector<Biome> t(size_t(GRID*GRID),Biome::City);
        for(int j=0;j<GRID;++j)for(int i=0;i<GRID;++i){
            if(coastTile(i,j)!=Coast::Land)continue;
            const float x=float(i)*TILE-HALF,z=float(j)*TILE-HALF;
            if(lakeArea({x+.1f,0,z+.1f}))continue;
            const bool old=i>=OldLo&&i<OldHi&&j>=OldLo&&j<OldHi&&z<CoastStart;
            Biome b=Biome::City;
            if(i>=ParkI0&&i<ParkI0+ParkSize&&j>=ParkJ0&&j<ParkJ0+ParkSize)b=Biome::Park;
            else if(!old){
                if(j<OldLo)b=Biome::Mountain;
                else if(z>=CoastStart)b=Biome::Woods;
                else{
                    // A fringe of woods along the coast of the new districts.
                    bool coastal=false;
                    for(int dj=-1;dj<=1;++dj)for(int di=-1;di<=1;++di)
                        if(coastTile(i+di,j+dj)!=Coast::Land)coastal=true;
                    if(coastal)b=Biome::Woods;
                }
            }
            t[size_t(j*GRID+i)]=b;
        }
        return t;
    }();
    return table;
}
struct Peak{float x,z,height,spread;};
constexpr Peak Peaks[]={{-1080,-1580,165,240},{-640,-1700,140,210},{-260,-1520,105,190},
                        {330,-1560,175,230},{820,-1470,130,200},{1240,-1380,95,180}};
float mountainMask(float x,float z){
    const float inland=-coastDistance({x,0,z});
    return smooth(-1166.f,-1450.f,z)*smooth(25.f,170.f,inland);
}
bool mountainTile(int i,int j){
    if(i<0||j<0||i>=GRID||j>=GRID)return false;
    return biomes()[size_t(j*GRID+i)]==Biome::Mountain;
}
// 1.6.1 v4: 0 at the edge of a mountain tile that borders anything else (beach, city, woods),
// rising to 1 within BorderBlend metres, so the relief never ends in a wall at a tile border.
constexpr float BorderBlend=130.f;
float mountainBorder(float x,float z){
    const float a=x+7.f+HALF,c=z+7.f+HALF;
    const int ci=int(std::floor(a/TILE)),cj=int(std::floor(c/TILE));
    if(!mountainTile(ci,cj))return 0.f;
    float nearest=BorderBlend;
    for(int dj=-2;dj<=2;++dj)for(int di=-2;di<=2;++di){
        if((di|dj)==0||mountainTile(ci+di,cj+dj))continue;
        const float x0=float(ci+di)*TILE,x1=x0+TILE,z0=float(cj+dj)*TILE,z1=z0+TILE;
        const float dx=std::max({x0-a,0.f,a-x1}),dz=std::max({z0-c,0.f,c-z1});
        nearest=std::min(nearest,std::sqrt(dx*dx+dz*dz));
    }
    return smooth(0.f,BorderBlend,nearest);
}
// The relief before the road is carved in.
float rawMountain(float x,float z){
    const float m=mountainMask(x,z)*mountainBorder(x,z);
    if(m<=0.f)return 0.f;
    float h=14.f+9.f*std::sin(x/83.f+1.3f)*std::sin(z/71.f+.4f)+5.f*std::sin(x/37.f-z/53.f);
    for(const auto& p:Peaks){
        const float dx=x-p.x,dz=z-p.z;
        h+=p.height*std::exp(-(dx*dx+dz*dz)/(p.spread*p.spread));
    }
    return m*h;
}
struct Road{
    std::vector<glm::vec2> line;      // waypoints
    std::vector<float> start;         // arc length at each waypoint
    std::vector<float> profile;       // road height every Step metres
    float length=0;
    static constexpr float Step=2.f;
};
const Road& road(){
    static const Road mountainRoad=[]{
        Road r;
        r.line={{-216,-1150},{-216,-1290},{-300,-1380},{-470,-1420},{-640,-1470},{-760,-1545},
                {-700,-1630},{-560,-1660},{-470,-1740}};
        r.start.push_back(0);
        for(size_t i=1;i<r.line.size();++i)r.start.push_back(r.start.back()+glm::distance(r.line[i-1],r.line[i]));
        r.length=r.start.back();
        const int n=int(std::ceil(r.length/Road::Step))+1;
        std::vector<float> raw(static_cast<size_t>(n),0.f);
        size_t seg=0;
        for(int k=0;k<n;++k){
            const float s=std::min(r.length,float(k)*Road::Step);
            while(seg+2<r.line.size()&&s>r.start[seg+1])++seg;
            const float t=(s-r.start[seg])/std::max(.001f,r.start[seg+1]-r.start[seg]);
            const glm::vec2 p=glm::mix(r.line[seg],r.line[seg+1],t);
            raw[size_t(k)]=rawMountain(p.x,p.y);
        }
        // Smooth over 60 m, then cap the grade at 13% both ways (a road you can drive up).
        std::vector<float> sm(static_cast<size_t>(n),0.f);
        for(int k=0;k<n;++k){
            float sum=0;int count=0;
            for(int q=std::max(0,k-30);q<=std::min(n-1,k+30);++q){sum+=raw[size_t(q)];++count;}
            sm[size_t(k)]=sum/float(count);
        }
        const float g=.13f*Road::Step;
        sm[0]=0;
        for(int k=1;k<n;++k)sm[size_t(k)]=std::clamp(sm[size_t(k)],sm[size_t(k-1)]-g,sm[size_t(k-1)]+g);
        for(int k=n-2;k>=0;--k)sm[size_t(k)]=std::clamp(sm[size_t(k)],sm[size_t(k+1)]-g,sm[size_t(k+1)]+g);
        sm[0]=0;
        r.profile=sm;
        return r;
    }();
    return mountainRoad;
}
float profileAt(float s){
    const auto& r=road();
    const float f=std::clamp(s,0.f,r.length)/Road::Step;
    const size_t k=std::min(r.profile.size()-2,size_t(f));
    return glm::mix(r.profile[k],r.profile[k+1],std::clamp(f-float(k),0.f,1.f));
}
// Distance to the road, the arc length of the nearest point, without the height.
float roadNearest(float x,float z,float& along){
    const auto& r=road();
    float best=1e9f;along=0;
    const glm::vec2 q(x,z);
    for(size_t i=1;i<r.line.size();++i){
        const glm::vec2 a=r.line[i-1],b=r.line[i],ab=b-a;
        const float t=std::clamp(glm::dot(q-a,ab)/glm::dot(ab,ab),0.f,1.f);
        const float d=glm::distance(q,a+ab*t);
        if(d<best){best=d;along=r.start[i-1]+t*(r.start[i]-r.start[i-1]);}
    }
    return best;
}
constexpr float ValleyWidth=70.f;
float carvedMountain(float x,float z){
    const float h=rawMountain(x,z);
    float along=0;
    const float d=roadNearest(x,z,along);
    if(d>SerraHalfWidth+ValleyWidth)return h;
    const float p=profileAt(along);
    return glm::mix(p,h,smooth(SerraHalfWidth+1.5f,SerraHalfWidth+ValleyWidth,d));
}
// The carved relief is sampled once on a 4 m grid over the north of the map.
constexpr float GridStep=4.f,GridX0=-HALF,GridZ0=-HALF,GridZ1=-HALF+float(OldGridOffset)*TILE+8.f;
struct HeightGrid{
    int cols=0,rows=0;
    std::vector<float> h;
    HeightGrid(){
        cols=int((2*HALF)/GridStep)+2;rows=int((GridZ1-GridZ0)/GridStep)+2;
        h.assign(size_t(cols*rows),0.f);
        for(int r=0;r<rows;++r)for(int c=0;c<cols;++c){
            const float x=GridX0+float(c)*GridStep,z=GridZ0+float(r)*GridStep;
            if(coastDistance({x,0,z})>-20.f||mountainMask(x,z)<=0.f)continue;
            h[size_t(r*cols+c)]=carvedMountain(x,z);
        }
    }
    float at(float x,float z)const{
        const float fx=(x-GridX0)/GridStep,fz=(z-GridZ0)/GridStep;
        const int c=std::clamp(int(fx),0,cols-2),r=std::clamp(int(fz),0,rows-2);
        const float u=std::clamp(fx-float(c),0.f,1.f),v=std::clamp(fz-float(r),0.f,1.f);
        const float* row=&h[size_t(r*cols+c)];
        return glm::mix(glm::mix(row[0],row[1],u),glm::mix(row[cols],row[cols+1],u),v);
    }
};
const HeightGrid& grid(){static const HeightGrid g;return g;}
}

Biome biomeTile(int i,int j){
    if(i<0||j<0||i>=GRID||j>=GRID)return Biome::City;
    return biomes()[size_t(j*GRID+i)];
}
Biome biomeAt(glm::vec3 p){
    return biomeTile(int(std::floor((p.x+7.f+HALF)/TILE)),int(std::floor((p.z+7.f+HALF)/TILE)));
}
float woodsMound(float x,float z){
    // Local tile coordinates measured from the owner tile's road edge, 0..72.
    const float a=x+7.f+HALF,c=z+7.f+HALF;
    const float u=a-TILE*std::floor(a/TILE),v=c-TILE*std::floor(c/TILE);
    const float edge=smooth(16.f,30.f,u)*smooth(16.f,30.f,TILE-u)*smooth(16.f,30.f,v)*smooth(16.f,30.f,TILE-v);
    if(edge<=0.f)return 0.f;
    const float n=.55f+.45f*std::sin(x/23.f+1.7f)*std::sin(z/19.f-.6f)+.25f*std::sin(x/9.f+z/13.f);
    return edge*std::max(0.f,n)*2.6f;
}
float terrainHeight(float x,float z){
    const Biome b=biomeAt({x,0,z});
    if(b==Biome::Woods)return woodsMound(x,z);
    if(b!=Biome::Mountain)return 0.f;
    float h=grid().at(x,z);
    // On and right beside the road the surface is the road itself: flat across, smooth along.
    float along=0;
    const float d=roadNearest(x,z,along);
    if(d<SerraHalfWidth+4.f)h=glm::mix(profileAt(along),h,smooth(SerraHalfWidth+.5f,SerraHalfWidth+4.f,d));
    return h;
}
glm::vec3 terrainNormal(float x,float z){
    const float e=1.f;
    const float dx=terrainHeight(x+e,z)-terrainHeight(x-e,z),dz=terrainHeight(x,z+e)-terrainHeight(x,z-e);
    return glm::normalize(glm::vec3(-dx,2.f*e,-dz));
}
const std::vector<glm::vec2>& serraRoad(){return road().line;}
float serraLength(){return road().length;}
float serraDistance(glm::vec3 p,float* height,float* along){
    float s=0;
    const float d=roadNearest(p.x,p.z,s);
    if(height)*height=profileAt(s);
    if(along)*along=s;
    return d;
}
glm::vec3 serraPoint(float s){
    const auto& r=road();
    s=std::clamp(s,0.f,r.length);
    size_t seg=0;
    while(seg+2<r.line.size()&&s>r.start[seg+1])++seg;
    const float t=(s-r.start[seg])/std::max(.001f,r.start[seg+1]-r.start[seg]);
    const glm::vec2 p=glm::mix(r.line[seg],r.line[seg+1],t);
    return {p.x,profileAt(s),p.y};
}
}
