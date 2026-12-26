#include "sim.hpp"
#include <algorithm>
#include <cmath>

namespace ax {
namespace {
float smooth(float a,float b,float x){const float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3-2*t);}
struct Hash{
    std::uint32_t s;
    float next(){s^=s<<13;s^=s>>17;s^=s<<5;return float(s>>8)/16777216.f;}
};
Item plant(vec3 c,vec3 size,vec3 tint,Surface material,ItemMesh mesh,const mat4& basis=mat4(1)){
    auto item=box(c,size,tint,material,basis);
    item.mesh=mesh;
    return item;
}
void grass(Tile& tile,vec3 base,float scale,float yaw,vec3 tint){
    const mat4 root=glm::rotate(glm::translate(mat4(1),base),yaw,vec3(0,1,0));
    tile.understory.push_back(plant({0,.23f*scale,0},vec3(.69f,.46f,.67f)*scale,tint,Foliage,ItemMesh::Grass,root));
}
}

void treeItems(const Tree& t,std::vector<Item>& nearItems,std::vector<Item>& farItems){
    const mat4 base=glm::rotate(glm::translate(mat4(1),t.base),-t.yaw,vec3(0,1,0));
    const float s=t.scale,H=t.height;
    auto near=[&](vec3 c,vec3 size,vec3 col,Surface m,ItemMesh mesh=ItemMesh::Box,float turn=0){
        nearItems.push_back(plant(c,size,col,m,mesh,turn==0?base:glm::rotate(base,turn,vec3(0,1,0))));
    };
    auto far=[&](vec3 c,vec3 size,vec3 col,ItemMesh mesh){farItems.push_back(plant(c,size,col,Foliage,mesh,base));};
    const vec3 bark(.16f,.10f,.06f);
    switch(t.kind){
    case TreeKind::Pine:{
        const vec3 green=vec3(.040f,.105f,.060f)*t.tint;
        near({0,H*.20f,0},{.34f*s,H*.40f,.34f*s},bark,Bark);
        near({0,H*.42f,0},{3.7f*s,H*.46f,3.7f*s},green,Foliage,ItemMesh::Conifer);
        near({0,H*.59f,0},{2.9f*s,H*.43f,2.8f*s},green*1.11f,Foliage,ItemMesh::Conifer,PI*.20f);
        near({.06f*s,H*.76f,0},{1.9f*s,H*.47f,1.9f*s},green*1.22f,Foliage,ItemMesh::Conifer);
        far({0,H*.59f,0},{3.3f*s,H*.81f,3.3f*s},green,ItemMesh::Conifer);
        break;}
    case TreeKind::Oak:{
        const vec3 green=vec3(.065f,.16f,.055f)*t.tint;
        near({0,H*.28f,0},{.51f*s,H*.56f,.51f*s},bark,Bark);
        near({-.9f*s,H*.65f,.2f*s},{3.8f*s,H*.38f,4.4f*s},green,Foliage,ItemMesh::Canopy);
        near({.85f*s,H*.74f,-.16f*s},{3.9f*s,H*.42f,3.7f*s},green*1.12f,Foliage,ItemMesh::Canopy,PI*.25f);
        near({.05f*s,H*.88f,-.5f*s},{3.3f*s,H*.26f,3.f*s},green*1.26f,Foliage,ItemMesh::Canopy,.4f);
        far({0,H*.73f,0},{5.1f*s,H*.55f,4.6f*s},green,ItemMesh::Canopy);
        break;}
    case TreeKind::Birch:{
        const vec3 green=vec3(.13f,.25f,.065f)*t.tint;
        near({0,H*.33f,0},{.20f*s,H*.66f,.20f*s},{.66f,.63f,.54f},Bark);
        near({-.23f*s,H*.70f,0},{2.38f*s,H*.49f,2.28f*s},green,Foliage,ItemMesh::Canopy,.3f);
        near({.36f*s,H*.88f,-.20f*s},{1.5f*s,H*.27f,1.6f*s},green*1.12f,Foliage,ItemMesh::Canopy,PI*.25f+.3f);
        far({0,H*.76f,0},{2.48f*s,H*.51f,2.31f*s},green,ItemMesh::Canopy);
        break;}
    case TreeKind::Bush:{
        const vec3 green=vec3(.055f,.13f,.045f)*t.tint;
        near({0,.40f*s,0},{1.7f*s,.90f*s,1.4f*s},green,Foliage,ItemMesh::Canopy);
        near({.46f*s,.31f*s,.27f*s},{1.1f*s,.68f*s,1.2f*s},green*1.22f,Foliage,ItemMesh::Canopy,.7f);
        break;}
    }
}

void World::plantTree(Tile& tile,int tileIndex,TreeKind kind,vec3 base,float yaw,float scale,vec3 tint){
    Tree t;
    t.base=base;t.kind=kind;t.yaw=yaw;t.scale=scale;t.tint=tint;t.tile=tileIndex;
    switch(kind){
    case TreeKind::Pine:t.height=(9.f+3.5f*scale)*scale;t.radius=.22f*scale;break;
    case TreeKind::Oak:t.height=(6.5f+2.f*scale)*scale;t.radius=.31f*scale;break;
    case TreeKind::Birch:t.height=(5.6f+1.6f*scale)*scale;t.radius=.13f*scale;break;
    case TreeKind::Bush:t.height=.9f*scale;t.radius=0;break;
    }
    t.nearFirst=std::uint32_t(tile.trees.size());t.farFirst=std::uint32_t(tile.treesFar.size());
    treeItems(t,tile.trees,tile.treesFar);
    t.nearCount=std::uint32_t(tile.trees.size())-t.nearFirst;t.farCount=std::uint32_t(tile.treesFar.size())-t.farFirst;
    if(kind!=TreeKind::Bush){
        t.collider=std::uint32_t(tile.colliders.size());
        const float r=t.radius+.05f,h=std::max(3.4f,t.height*.5f);
        t.rootBounds={base-vec3(r,2.5f,r),base+vec3(r,h,r)};
        tile.colliders.push_back(t.rootBounds);
    }
    tile.treeIds.push_back(int(trees.size()));
    tile.bounds.lo.y=std::min(tile.bounds.lo.y,base.y-.5f);
    tile.bounds.hi.y=std::max(tile.bounds.hi.y,base.y+t.height+.5f);
    trees.push_back(t);
}

void World::plantWild(int ti,int tj,Biome biome){
    const int index=tj*GRID+ti;
    auto& t=tiles[size_t(index)];
    t=Tile{};
    const float x=float(ti)*TILE-HALF,z=float(tj)*TILE-HALF;
    Hash rng{std::uint32_t(ti*73856093)^std::uint32_t(tj*19349663)^0x9e3779b9u};
    rng.next();rng.next();
    auto add=[&](float a,float b,float c,float w,float h,float d,vec3 tint,Surface m,bool detail=false){
        (detail?t.detail:t.solid).push_back(box({x+a,b,z+c},{w,h,d},tint,m));
    };
    const vec3 asphalt(.072f,.083f,.094f),mark(.65f,.40f,.13f);
    float lo=0,hi=1;
    if(biome==Biome::Park){
        // The forest park: the usual streets round the block, lawn inside, gravel paths and trees.
        add(29,-.27f,29,72,.5f,72,asphalt,Asphalt);
        add(36,-.06f,36,58,.4f,58,{.30f,.29f,.26f},Concrete);
        add(36,.13f,36,52,.11f,52,{.090f,.21f,.11f},Park);
        add(36,.19f,36,52,.02f,3.2f,{.36f,.31f,.22f},Concrete,true);
        add(36,.19f,36,3.2f,.02f,52,{.36f,.31f,.22f},Concrete,true);
        for(int q=0;q<20;++q){
            const float a=14.f+rng.next()*44.f,c=14.f+rng.next()*44.f;
            if(std::abs(a-36.f)<3.5f||std::abs(c-36.f)<3.5f)continue;
            const float r=rng.next();
            const TreeKind kind=r<.5f?TreeKind::Oak:r<.78f?TreeKind::Birch:r<.9f?TreeKind::Pine:TreeKind::Bush;
            plantTree(t,index,kind,{x+a,.19f,z+c},rng.next()*6.28f,.85f+rng.next()*.35f,vec3(.85f+rng.next()*.3f));
        }
        for(float a:{24.f,48.f}){
            const vec3 timber(.37f,.19f,.083f);
            add(a,.62f,38.6f,2.30f,.13f,.55f,timber,Paint,true);
            add(a,.93f,38.82f,2.30f,.30f,.105f,timber,Paint,true);
            t.colliders.push_back({{x+a-1.15f,.19f,z+38.3f},{x+a+1.15f,1.1f,z+38.9f}});
        }
        hi=12.f;
    }else if(biome==Biome::Woods){
        // Streets keep running through the woods (flat strips at the tile edges).
        add(0,-.27f,29,14,.5f,72,asphalt,Asphalt);
        add(36,-.27f,0,58,.5f,14,asphalt,Asphalt);
        for(int s=0;s<6;++s){
            const float a=12.f+9.f*float(s);
            add(a,-.012f,0,3.7f,.017f,.14f,mark,RoadMark,true);
            add(0,-.011f,a,.14f,.017f,3.7f,mark,RoadMark,true);
        }
        for(int gz=0;gz<6;++gz)for(int gx=0;gx<6;++gx){
            if(rng.next()>.74f)continue;
            const float a=13.5f+(float(gx)+.15f+.7f*rng.next())*7.6f,c=13.5f+(float(gz)+.15f+.7f*rng.next())*7.6f;
            const float r=rng.next();
            const TreeKind kind=r<.42f?TreeKind::Oak:r<.70f?TreeKind::Birch:r<.88f?TreeKind::Pine:TreeKind::Bush;
            const vec3 p(x+a,0,z+c);
            if(coastDistance(p)>-6.f)continue;
            plantTree(t,index,kind,{p.x,woodsMound(p.x,p.z),p.z},rng.next()*6.28f,.8f+rng.next()*.45f,vec3(.8f+rng.next()*.35f));
        }
        hi=8.f;
    }else{
        // Mountain: no streets, only the mountain road (drawn by the renderer's terrain).
        lo=1e9f;hi=-1e9f;
        for(int b=0;b<=6;++b)for(int a=0;a<=6;++a){
            const float h=terrainHeight(x-7.f+float(a)*12.f,z-7.f+float(b)*12.f);
            lo=std::min(lo,h);hi=std::max(hi,h);
        }
        for(int gz=0;gz<6;++gz)for(int gx=0;gx<6;++gx){
            const vec3 p(x-5.f+(float(gx)+.1f+.8f*rng.next())*11.8f,0,z-5.f+(float(gz)+.1f+.8f*rng.next())*11.8f);
            const float roll=rng.next(),kindRoll=rng.next(),yaw=rng.next()*6.28f,size=rng.next(),tint=rng.next();
            if(biomeAt(p)!=Biome::Mountain||coastDistance(p)>-18.f||serraDistance(p)<9.5f)continue;
            const float h=terrainHeight(p),slope=terrainNormal(p.x,p.z).y;
            const float density=.30f+.30f*std::sin(p.x/61.f+.5f)*std::sin(p.z/47.f)+.25f*(1.f-smooth(70.f,135.f,h));
            if(slope<.78f||h>150.f||roll>density)continue;
            const TreeKind kind=kindRoll<.62f+.3f*smooth(40.f,110.f,h)?TreeKind::Pine:kindRoll<.86f?TreeKind::Oak:kindRoll<.95f?TreeKind::Birch:TreeKind::Bush;
            plantTree(t,index,kind,{p.x,h-.15f,p.z},yaw,.8f+size*.5f,vec3(.8f+tint*.35f));
        }
        // A few boulders on the steeper ground.
        for(int q=0;q<3;++q){
            const vec3 p(x+rng.next()*60.f,0,z+rng.next()*60.f);
            const float s=1.2f+rng.next()*2.2f,yaw=rng.next()*1.5f;
            if(biomeAt(p)!=Biome::Mountain||serraDistance(p)<10.f||coastDistance(p)>-25.f)continue;
            if(terrainNormal(p.x,p.z).y>.93f)continue;
            const float h=terrainHeight(p);
            const vec3 grey=vec3(.22f,.21f,.19f)*(.8f+rng.next()*.4f);
            t.solid.push_back(plant({0,0,0},{s*1.3f,s*.8f,s},grey,Rock,ItemMesh::Boulder,
                glm::rotate(glm::translate(mat4(1),{p.x,h+s*.25f,p.z}),yaw,vec3(0,1,0))));
            t.colliders.push_back({{p.x-s*.55f,h-2.5f,p.z-s*.55f},{p.x+s*.55f,h+s*.6f,p.z+s*.55f}});
        }
    }
    t.bounds={{x-7,std::min(lo,-.6f)-1.f,z-7},{x+65,std::max({t.bounds.hi.y,hi+2.f,6.5f}),z+65}};
    for(const int id:t.treeIds)t.bounds.hi.y=std::max(t.bounds.hi.y,trees[size_t(id)].base.y+trees[size_t(id)].height+.5f);
    // Understory has its own sequence so the position and collision of established trees stays stable.
    Hash groundRng{std::uint32_t(index)*2246822519u+3266489917u};
    for(int k=0;k<34;++k){
        const float a=11.f+groundRng.next()*50.f,c=11.f+groundRng.next()*50.f;
        const float size=groundRng.next(),tone=groundRng.next(),yaw=groundRng.next()*2*PI;
        vec3 base(x+a,0,z+c);
        if(biome==Biome::Park){
            if(std::abs(a-36.f)<2.f||std::abs(c-36.f)<2.f)continue;
            base.y=.186f;
        }else{
            if(coastDistance(base)>-8.f||biomeAt(base)!=biome||lakeArea(base))continue;
            if(biome==Biome::Mountain&&(serraDistance(base)<SerraHalfWidth+1.7f||terrainNormal(base.x,base.z).y<.76f))continue;
            base.y=terrainHeight(base)-.035f;
            if(base.y>125.f)continue;
        }
        grass(t,base,.62f+size*.96f,yaw,glm::mix(vec3(.095f,.205f,.044f),vec3(.21f,.28f,.064f),tone));
        if(k%11==0){
            const float radius=.44f+size*.32f;
            t.understory.push_back(plant(base+vec3(0,radius*.47f,0),{radius*2.3f,radius*1.13f,radius*1.8f},
                {.084f,.19f,.060f},Foliage,ItemMesh::Canopy));
        }
    }
}

void World::plantUrban(std::uint32_t seed){
    for(int j=0;j<GRID;++j)for(int i=0;i<GRID;++i){
        const int index=j*GRID+i;
        auto& tile=tiles[size_t(index)];
        if(tile.posts.empty())continue; // no ordinary city block here
        Hash rng{(std::uint32_t(index)*747796405u+seed+2891336453u)|1u};
        const float x=float(i)*TILE-HALF,z=float(j)*TILE-HALF;
        if(tile.footprint.empty()){
            for(int k=0;k<22;++k){
                const vec3 base(x+13.f+rng.next()*46.f,.186f,z+13.f+rng.next()*46.f);
                grass(tile,base,.58f+rng.next()*.83f,rng.next()*2*PI,{.16f,.27f,.072f});
            }
            for(float along:{19.f,33.f,47.f,58.f}){
                const float width=.85f+rng.next()*.85f;
                tile.understory.push_back(plant({x+along,.50f,z+13.f},{width,.69f,1.f},
                    {.076f,.203f,.049f},Foliage,ItemMesh::Canopy));
            }
        }
        // Planters face the street but stay behind the sidewalk, away from lamps and shelters.
        if((i+3*j)%3==0||std::abs(x)+std::abs(z)<TILE*3){
            const vec3 base(x+57.f,.14f,z+11.35f);
            if(!capsuleBlocked(base,.90f,1.0f)){
                tile.detail.push_back(plant(base+vec3(0,.21f,0),{2.40f,.42f,1.10f},{.29f,.31f,.29f},Concrete,ItemMesh::Panel));
                tile.detail.push_back(box(base+vec3(0,.425f,0),{2.20f,.03f,.92f},{.16f,.098f,.052f},Soil));
                for(float offset:{-.72f,0.f,.72f})
                    tile.understory.push_back(plant(base+vec3(offset,.70f,0),{.86f,.68f,.87f},
                        glm::mix(vec3(.063f,.17f,.043f),vec3(.14f,.25f,.058f),rng.next()),Foliage,ItemMesh::Canopy));
            }
        }
    }
}

int World::treeNear(vec3 p,float reach)const{
    int best=-1;float distance=reach*reach;
    const int ci=glm::clamp(int(std::floor((p.x+HALF)/TILE)),0,GRID-1),cj=glm::clamp(int(std::floor((p.z+HALF)/TILE)),0,GRID-1);
    for(int j=std::max(0,cj-1);j<=std::min(GRID-1,cj+1);++j)for(int i=std::max(0,ci-1);i<=std::min(GRID-1,ci+1);++i)
        for(int id:tiles[size_t(j*GRID+i)].treeIds){
            const auto& t=trees[size_t(id)];
            if(t.broken||t.kind==TreeKind::Bush)continue;
            const float dx=t.base.x-p.x,dz=t.base.z-p.z,d=dx*dx+dz*dz;
            if(d<distance){distance=d;best=id;}
        }
    return best;
}
void World::breakTree(int index){
    auto& t=trees[size_t(index)];
    if(t.broken)return;
    t.broken=true;
    auto& tile=tiles[size_t(t.tile)];
    for(std::uint32_t k=0;k<t.nearCount;++k)tile.trees[t.nearFirst+k].model=mat4(0);
    for(std::uint32_t k=0;k<t.farCount;++k)tile.treesFar[t.farFirst+k].model=mat4(0);
    // A splintered stump is left.
    tile.trees[t.nearFirst]=box(t.base+vec3(0,.22f,0),{t.radius*2.1f,.44f,t.radius*2.1f},{.30f,.22f,.13f},Bark);
    tile.colliders[t.collider]={t.base-vec3(0,1001.f,0),t.base-vec3(0,1000.f,0)};
}
void World::bendTree(int index,glm::quat from,glm::quat to){
    const auto& t=trees[size_t(index)];
    auto& tile=tiles[size_t(t.tile)];
    const mat4 relative=glm::translate(mat4(1),t.base)*glm::mat4_cast(to*glm::conjugate(from))*glm::translate(mat4(1),-t.base);
    for(std::uint32_t k=0;k<t.nearCount;++k)tile.trees[t.nearFirst+k].model=relative*tile.trees[t.nearFirst+k].model;
    for(std::uint32_t k=0;k<t.farCount;++k)tile.treesFar[t.farFirst+k].model=relative*tile.treesFar[t.farFirst+k].model;
}
void World::restoreTree(int index){
    auto& t=trees[size_t(index)];
    if(!t.broken)return;
    t.broken=false;
    auto& tile=tiles[size_t(t.tile)];
    std::vector<Item> nearItems,farItems;
    treeItems(t,nearItems,farItems);
    std::copy(nearItems.begin(),nearItems.end(),tile.trees.begin()+t.nearFirst);
    std::copy(farItems.begin(),farItems.end(),tile.treesFar.begin()+t.farFirst);
    tile.colliders[t.collider]=t.rootBounds;
}
vec3 World::groundNormal(vec3 p)const{
    if(!wildBiome(biomeAt(p)))return {0,1,0};
    return terrainNormal(p.x,p.z);
}
}
