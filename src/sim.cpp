#include "sim.hpp"
#include "vehicle_body.hpp"
#include <algorithm>
#include <cmath>
#include <random>

namespace ax {
vec3 forward(float a){return {std::sin(a),0,-std::cos(a)};}
float angleMix(float a,float b,float t){return a+std::remainder(b-a,2*PI)*t;}
vec3 interpolated(const Transform& t,float a){return glm::mix(t.prev,t.p,a);}
Item box(vec3 c,vec3 s,vec3 tint,Surface k,const mat4& parent){
    return {glm::scale(glm::translate(parent,c),s),vec4(tint,float(k))};
}

World::World(std::uint32_t seed):tiles(GRID*GRID){
    std::mt19937 rng(seed),outer(seed*2654435761u+17u);
    std::mt19937* gen=&rng;
    auto u=[&](){return float((*gen)()>>8)/16777216.f;};
    const std::array<vec3,8> pal={vec3(.36,.29,.21),{.31,.25,.19},{.19,.30,.35},{.42,.38,.28},{.21,.24,.23},{.35,.19,.13},{.32,.30,.29},{.19,.22,.28}};
    // 1.6.1 v3: the grid grew from 32x32 to GRID x GRID tiles around the same centre. The old
    // 32x32 downtown is generated first, in its old order and with the old random sequence and
    // indices, so every old building, park and lamp post comes out exactly where it was; tiles
    // the new coastline turned into beach are built and thrown away to keep the sequence intact.
    // The new outer districts come after, from their own random sequence.
    std::vector<char> built(size_t(GRID*GRID),0);
    Tile scratch;
    auto build=[&](int ti,int tj,bool keep){
        const int i=ti-OldGridOffset,j=tj-OldGridOffset;   // indices of the old 32x32 grid
        scratch=Tile{};
        auto& t=keep?tiles[size_t(tj*GRID+ti)]:scratch;
        float x=float(ti)*TILE-HALF,z=float(tj)*TILE-HALF,top=1;
        auto add=[&](float a,float b,float c,float w,float h,float d,vec3 tint,Surface m,bool detail=false){
            (detail?t.detail:t.solid).push_back(box({x+a,b,z+c},{w,h,d},tint,m));
        };
        auto bounds=[&](float a,float b,float c,float w,float h,float d){
            return Bounds{{x+a-w/2,b-h/2,z+c-d/2},{x+a+w/2,b+h/2,z+c+d/2}};
        };
        add(29,-.27f,29,72,.5f,72,{.072f,.083f,.094f},Asphalt);
        add(36,-.06f,36,58,.4f,58,{.30f,.29f,.26f},Concrete);
        int district=(i>=16?1:0)+(j>=16?2:0);
        const int parkEvery=district==3?6:district==1?14:11;
        bool park=(((i*13+j*7)%parkEvery+parkEvery)%parkEvery==0);
        if(park){
            add(36,.13f,36,49,.11f,49,{.097f,.22f,.13f},Park);
            for(int q=0;q<6;++q){
                float a=17+q%3*19.f,c=18+q/3*36.f,h=3.4f+u()*2;
                if(!keep)continue;
                const auto kind=q%3==1?TreeKind::Birch:TreeKind::Oak;
                plantTree(t,tj*GRID+ti,kind,{x+a,.185f,z+c},float(q)*.93f,.59f+h*.055f,{.92f,1.06f,1.07f});
                auto& planted=trees.back();
                planted.rootBounds=bounds(a,h/2,c,.42f,h,.42f);
                t.colliders.back()=planted.rootBounds;
                top=std::max(top,trees.back().height+.7f);
            }
        }else{
            for(int q=0;q<4;++q){
                float a=23+(q%2)*26.f+(u()-.5f)*4,c=23+(q/2)*26.f+(u()-.5f)*4;
                float w=13+u()*8,d=13+u()*8;
                float center=glm::clamp(1.f-glm::length(vec2(x+36,z+36))/650.f,.10f,1.f);
                float h=5+u()*14+u()*u()*center*(district==1?69.f:district==3?24.f:48.f);
                vec3 tint=pal[size_t(u()*pal.size())]*std::array<vec3,4>{{{1,.96f,.84f},{.87f,1,1.2f},{1.16f,.92f,.83f},{.87f,1.08f,.87f}}}[district];
                add(a,h/2,c,w,h,d,tint,Building);
                const auto b=bounds(a,h/2,c,w,h,d);
                t.colliders.push_back(b);t.footprint.push_back(b);
                add(a,h+.18f,c,w+.35f,.36f,d+.35f,tint*.65f,Concrete,true);
                if(h>15)add(a,h+.95f,c,w*.26f,1.9f,d*.32f,tint*.68f,Metal,true);
                add(a,.37f,c,w+.4f,.68f,d+.4f,tint*.6f,Concrete,true);
                top=std::max(top,h+2.f);
            }
        }
        const int furniture=((i*11+j*17)%10+10)%10;
        if(furniture==0||furniture==3){
            const float a=furniture==0?34.f:40.f;
            const vec3 frame(.078f,.18f,.20f),accent(.035f,.46f,.48f);
            add(a,2.73f,7.96f,4.96f,.16f,1.74f,frame,Metal);
            add(a,2.68f,7.11f,4.94f,.16f,.08f,accent,Paint,true);
            for(float side:{-1.f,1.f}){
                const float end=a+side*2.27f;
                add(end,1.43f,8.57f,.13f,2.58f,.13f,frame,Metal);
                t.colliders.push_back(bounds(end,1.43f,8.57f,.13f,2.58f,.13f));
            }
            add(a,1.70f,8.56f,4.49f,1.31f,.060f,{.10f,.23f,.25f},Glass);
            t.colliders.push_back(bounds(a,1.70f,8.56f,4.49f,1.31f,.060f));
            t.colliders.push_back(bounds(a,2.73f,7.96f,4.96f,.16f,1.74f));
            add(a,2.59f,7.99f,2.1f,.052f,.13f,{.93f,.79f,.51f},Lamp,true);
            add(a-.35f,.63f,8.16f,2.53f,.13f,.61f,{.30f,.16f,.095f},Paint,true);
            t.colliders.push_back(bounds(a-.35f,.39f,8.16f,2.53f,.52f,.61f));
            for(float side:{-1.f,1.f})
                add(a-.35f+side*.90f,.37f,8.16f,.13f,.47f,.38f,frame,Metal,true);
            add(a+3.08f,1.30f,7.85f,.09f,2.32f,.09f,frame,Metal,true);
            add(a+3.08f,2.24f,7.81f,.43f,.49f,.11f,accent,Paint,true);
            add(a+3.08f,2.24f,7.744f,.24f,.19f,.02f,{.66f,.91f,.85f},Lamp,true);
            t.colliders.push_back(bounds(a+3.08f,1.30f,7.85f,.11f,2.32f,.11f));
        }
        if(park||furniture==6){
            for(float a:{23.f,49.f}){
                const vec3 timber(.37f,.19f,.083f),iron(.10f,.13f,.14f);
                add(a,.62f,11.47f,2.30f,.13f,.55f,timber,Paint,true);
                add(a,.93f,11.69f,2.30f,.30f,.105f,timber,Paint,true);
                for(float side:{-1.f,1.f})
                    add(a+side*.83f,.36f,11.50f,.13f,.45f,.43f,iron,Metal,true);
                t.colliders.push_back(bounds(a,.64f,11.48f,2.30f,.98f,.60f));
            }
            add(26.6f,.59f,11.50f,.51f,.90f,.54f,{.075f,.25f,.19f},Paint,true);
            add(26.6f,1.04f,11.50f,.58f,.10f,.61f,{.085f,.11f,.12f},Metal,true);
            t.colliders.push_back(bounds(26.6f,.61f,11.50f,.58f,.94f,.61f));
        }
        for(float along:{16.f,52.f}){
            for(int axis=0;axis<2;++axis){
                float a=axis?8.5f:along,c=axis?along:8.5f;
                // 1.6.1 v2: remember where every lamp post's pieces are, so one can be snapped off.
                LampPost post;
                post.base={x+a,0,z+c};post.tile=tj*GRID+ti;post.alongX=axis!=0;
                post.pole=std::uint32_t(t.solid.size());post.foot=std::uint32_t(t.detail.size());
                post.arm=post.foot+1;post.head=post.foot+2;post.collider=std::uint32_t(t.colliders.size());
                add(a,2.6f,c,.24f,5.2f,.24f,{.16f,.20f,.21f},Metal);
                add(a,.27f,c,.52f,.54f,.52f,{.19f,.19f,.19f},Concrete,true);
                add(a-(axis?.75f:0.f),5.2f,c-(axis?0.f:.75f),axis?1.65f:.22f,.16f,axis?.22f:1.65f,{.18f,.21f,.22f},Metal,true);
                add(a-(axis?1.45f:0.f),5.14f,c-(axis?0.f:1.45f),.59f,.1f,.4f,{1.f,.58f,.22f},Lamp,true);
                t.colliders.push_back(bounds(a,2.6f,c,.52f,5.2f,.52f));
                post.poleItem=t.solid[post.pole];post.footItem=t.detail[post.foot];
                post.armItem=t.detail[post.arm];post.headItem=t.detail[post.head];
                post.bounds=t.colliders[post.collider];
                if(keep){t.posts.push_back(int(posts.size()));posts.push_back(post);}
            }
        }
        for(int s=0;s<6;++s){
            float a=12.f+9.f*s;
            add(a,-.012f,0,3.7f,.017f,.14f,{.65f,.40f,.13f},RoadMark,true);
            add(0,-.011f,a,.14f,.017f,3.7f,{.65f,.40f,.13f},RoadMark,true);
            float c=-5.25f+s*2.1f;
            add(8.6f,-.010f,c,2.4f,.017f,.75f,{.54f,.57f,.55f},RoadMark,true);
            add(c,-.009f,8.6f,.75f,.017f,2.4f,{.54f,.57f,.55f},RoadMark,true);
        }
        for(float edge:{-6.6f,6.6f}){
            add(36,-.014f,edge,52,.016f,.10f,{.34f,.37f,.39f},RoadMark,true);
            add(edge,-.013f,36,.10f,.016f,52,{.34f,.37f,.39f},RoadMark,true);
        }
        t.bounds={{x-7,-.6f,z-7},{x+72,std::max(top,6.5f),z+72}};
        built[size_t(tj*GRID+ti)]=keep?1:0;
    };
    auto water=[&](int ti,int tj){
        const float x=float(ti)*TILE-HALF,z=float(tj)*TILE-HALF;
        tiles[size_t(tj*GRID+ti)].bounds={{x,-29.f,z},{x+TILE,.8f,z+TILE}};
    };
    for(int j=0;j<32;++j)for(int i=0;i<32;++i){
        const int ti=i+OldGridOffset,tj=j+OldGridOffset;
        const float x=float(ti)*TILE-HALF,z=float(tj)*TILE-HALF;
        if(z>=CoastStart||lakeArea({x+.1f,0,z+.1f}))continue;    // the old map had nothing here
        build(ti,tj,coastTile(ti,tj)==Coast::Land);
    }
    gen=&outer;
    for(int tj=0;tj<GRID;++tj)for(int ti=0;ti<GRID;++ti){
        const size_t k=size_t(tj*GRID+ti);
        if(built[k])continue;
        const float x=float(ti)*TILE-HALF,z=float(tj)*TILE-HALF;
        const bool old=ti>=OldGridOffset&&tj>=OldGridOffset&&ti<OldGridOffset+32&&tj<OldGridOffset+32;
        if(coastTile(ti,tj)==Coast::Land&&!lakeArea({x+.1f,0,z+.1f})&&!(old&&lakeArea({x+.1f,0,z+.1f}))){
            // 1.6.1 v4: woods, mountains and the forest park. The city block that used to be there
            // is still generated (and thrown away) so the random sequence of the districts after it
            // does not change.
            const Biome biome=biomeTile(ti,tj);
            if(biome==Biome::City)build(ti,tj,true);
            else{build(ti,tj,false);plantWild(ti,tj,biome);}
        }
        else water(ti,tj);
    }
    // The pier off the old beach: a plank deck on piles, with a low rail along both sides.
    for(const auto& pier:Piers){
        const vec2 c=(pier.lo+pier.hi)*.5f,size=pier.hi-pier.lo;
        const int ti=glm::clamp(int(std::floor((c.x+HALF)/TILE)),0,GRID-1),tj=glm::clamp(int(std::floor((c.y+HALF)/TILE)),0,GRID-1);
        auto& t=tiles[size_t(tj*GRID+ti)];
        const vec3 wood(.30f,.19f,.11f),dark(.17f,.11f,.07f);
        const float flat=size.y-PierRamp,slope=std::atan2(pier.deck,PierRamp);
        t.solid.push_back(box({c.x,pier.deck-.12f,pier.hi.y-flat*.5f},{size.x,.24f,flat},wood,Paint));
        const mat4 ramp=glm::rotate(glm::translate(mat4(1),vec3(c.x,pier.deck*.5f-.12f,pier.lo.y+PierRamp*.5f)),-slope,vec3(1,0,0));
        t.solid.push_back(box({0,0,0},{size.x,.24f,std::sqrt(PierRamp*PierRamp+pier.deck*pier.deck)},wood,Paint,ramp));
        t.colliders.push_back({{pier.lo.x,pier.deck-.9f,pier.lo.y+8.f},{pier.hi.x,pier.deck-.24f,pier.hi.y}});
        for(float side:{-1.f,1.f}){
            const float rx=c.x+side*(size.x*.5f-.08f);
            t.solid.push_back(box({rx,pier.deck+.55f,pier.hi.y-flat*.5f},{.12f,.10f,flat},dark,Paint));
            t.colliders.push_back({{rx-.08f,pier.deck,pier.lo.y+PierRamp},{rx+.08f,pier.deck+.62f,pier.hi.y}});
            for(float zz=pier.lo.y+PierRamp+2.f;zz<pier.hi.y;zz+=4.f){
                t.detail.push_back(box({rx,pier.deck+.28f,zz},{.12f,.56f,.12f},dark,Paint));
                t.detail.push_back(box({rx,(pier.deck-14.f)*.5f,zz},{.34f,pier.deck+14.f,.34f},dark,Paint));
            }
        }
        t.solid.push_back(box({c.x,pier.deck+.55f,pier.hi.y-.06f},{size.x,.10f,.12f},dark,Paint));
        t.colliders.push_back({{pier.lo.x,pier.deck,pier.hi.y-.14f},{pier.hi.x,pier.deck+.62f,pier.hi.y}});
        t.bounds.lo=glm::min(t.bounds.lo,vec3(pier.lo.x,-29.f,pier.lo.y));
        t.bounds.hi=glm::max(t.bounds.hi,vec3(pier.hi.x,2.f,pier.hi.y));
    }
    // 1.6.1 v2: the hospital and the police station face each other... almost: both stand on
    // the west side of the start boulevard, a short walk from where the game begins. Their
    // tiles were generated like any other (the random sequence is untouched); the ordinary
    // buildings are taken out and the civic ones put in.
    auto civic=[&](int ci,int cj,float a0,float a1,float c0,float c1,float height,vec3 wall,vec3 trim){
        const int i=ci+OldGridOffset,j=cj+OldGridOffset;
        auto& t=tiles[size_t(j*GRID+i)];
        const float x=float(i)*TILE-HALF,z=float(j)*TILE-HALF;
        const Bounds gone{{x+36.f,-1001.f,z+36.f},{x+36.f,-1000.f,z+36.f}};
        for(const auto& b:t.footprint){
            for(auto& c:t.colliders)if(c.lo==b.lo&&c.hi==b.hi)c=gone;
            auto inside=[&](const Item& item){
                const vec3 at(item.model[3]);
                return at.x>b.lo.x-.3f&&at.x<b.hi.x+.3f&&at.z>b.lo.z-.3f&&at.z<b.hi.z+.3f;
            };
            for(auto& item:t.solid)if(int(item.tint.a)==Building&&inside(item))item.model=mat4(0);
            for(auto& item:t.detail)if(inside(item))item.model=mat4(0);
        }
        t.footprint.clear();
        const vec3 centre(x+(a0+a1)*.5f,height*.5f,z+(c0+c1)*.5f),size(a1-a0,height,c1-c0);
        t.solid.push_back(box(centre,size,wall,Building));
        const Bounds body{centre-size*.5f,centre+size*.5f};
        t.colliders.push_back(body);t.footprint.push_back(body);
        t.detail.push_back(box(centre+vec3(0,height*.5f+.18f,0),size+vec3(.35f,.36f-height,.35f),trim,Concrete));
        t.detail.push_back(box({centre.x,.37f,centre.z},size+vec3(.4f,.68f-height,.4f),trim*.8f,Concrete));
        t.bounds.hi.y=std::max(t.bounds.hi.y,height+2.f);
        return centre;
    };
    {
        // Hospital: white block, red crosses on the facade and the roof, a canopy over the door.
        const vec3 c=civic(15,16,30.f,61.f,14.f,58.f,14.f,{.78f,.80f,.80f},{.55f,.57f,.58f});
        auto& t=tiles[size_t((16+OldGridOffset)*GRID+15+OldGridOffset)];
        const float face=-11.f+.05f;
        const vec3 red(.86f,.06f,.05f);
        for(const float zc:{c.z-13.f,c.z+13.f}){
            t.detail.push_back(box({face+.06f,9.2f,zc},{.12f,3.2f,.95f},red,Paint));
            t.detail.push_back(box({face+.06f,9.2f,zc},{.12f,.95f,3.2f},red,Paint));
        }
        t.detail.push_back(box({c.x,14.06f,c.z},{7.5f,.06f,2.2f},red,Paint));
        t.detail.push_back(box({c.x,14.06f,c.z},{2.2f,.06f,7.5f},red,Paint));
        // "H" sign over the door, lit, and the glass doors themselves.
        const vec3 lit(1.6f,1.7f,1.8f),blue(.10f,.25f,.75f);
        t.detail.push_back(box({face+.10f,5.6f,HospitalDoor.z},{.10f,1.9f,3.4f},blue,Paint));
        for(float side:{-1.f,1.f})t.detail.push_back(box({face+.17f,5.6f,HospitalDoor.z+side*.55f},{.05f,1.35f,.22f},lit,Lamp));
        t.detail.push_back(box({face+.17f,5.6f,HospitalDoor.z},{.05f,.22f,1.1f},lit,Lamp));
        t.detail.push_back(box({face+.04f,1.35f,HospitalDoor.z},{.08f,2.5f,3.0f},{.10f,.23f,.25f},Glass));
        t.detail.push_back(box({face+1.4f,3.05f,HospitalDoor.z},{2.8f,.16f,4.6f},{.62f,.64f,.64f},Metal));
        for(float side:{-1.f,1.f})t.detail.push_back(box({face+2.65f,1.5f,HospitalDoor.z+side*2.1f},{.14f,2.9f,.14f},{.62f,.64f,.64f},Metal));
    }
    {
        // Police station: dark blue-grey block, a blue light bar and a lit "P" sign by the door.
        const vec3 c=civic(15,15,30.f,61.f,30.f,60.f,10.f,{.20f,.25f,.33f},{.13f,.16f,.21f});
        auto& t=tiles[size_t((15+OldGridOffset)*GRID+15+OldGridOffset)];
        const float face=-11.f+.05f;
        t.detail.push_back(box({face+.08f,8.3f,c.z},{.10f,.55f,26.f},{.12f,.35f,1.9f},Lamp));
        t.detail.push_back(box({face+.10f,5.0f,StationDoor.z},{.10f,1.9f,1.9f},{.08f,.12f,.30f},Paint));
        const vec3 lit(1.7f,1.75f,1.8f);
        t.detail.push_back(box({face+.17f,5.0f,StationDoor.z-.42f},{.05f,1.4f,.20f},lit,Lamp));
        t.detail.push_back(box({face+.17f,5.55f,StationDoor.z},{.05f,.20f,.85f},lit,Lamp));
        t.detail.push_back(box({face+.17f,5.0f,StationDoor.z},{.05f,.20f,.85f},lit,Lamp));
        t.detail.push_back(box({face+.17f,5.27f,StationDoor.z+.42f},{.05f,.55f,.20f},lit,Lamp));
        t.detail.push_back(box({face+.04f,1.35f,StationDoor.z},{.08f,2.5f,2.4f},{.10f,.23f,.25f},Glass));
        for(float side:{-1.f,1.f})t.detail.push_back(box({face+.7f,.6f,StationDoor.z+side*2.4f},{.3f,1.2f,.3f},{.12f,.35f,1.9f},Lamp));
    }
    // 1.6.1 v4: the mountain road's centre line and reflector posts.
    for(float along=6.f;along<serraLength()-2.f;along+=9.f){
        const vec3 a=serraPoint(along),b=serraPoint(along+1.5f);
        const vec3 d=b-a;
        const float yaw=std::atan2(d.x,-d.z);
        const int ti=glm::clamp(int(std::floor((a.x+7.f+HALF)/TILE)),0,GRID-1),tj=glm::clamp(int(std::floor((a.z+7.f+HALF)/TILE)),0,GRID-1);
        auto& t=tiles[size_t(tj*GRID+ti)];
        const mat4 frame=glm::rotate(glm::translate(mat4(1),(a+b)*.5f+vec3(0,.035f,0)),-yaw,vec3(0,1,0));
        t.detail.push_back(box({},{.14f,.02f,3.f},{.65f,.40f,.13f},RoadMark,frame));
        if(int(along/9.f)%2==0)for(float side:{-1.f,1.f}){
            const vec3 right(-d.z/glm::length(d),0,d.x/glm::length(d));
            const vec3 post=a+right*(side*(SerraHalfWidth+.6f));
            t.detail.push_back(box(post+vec3(0,.45f,0),{.12f,.9f,.12f},{.80f,.80f,.76f},Paint));
            t.detail.push_back(box(post+vec3(0,.78f,0),{.13f,.10f,.13f},{1.6f,.55f,.08f},Lamp));
        }
    }
    // Permanent low crash barrier in the eastbound lane of the test boulevard.
    const vec3 wall(4.6f,.51f,-215.f),wallSize(5.4f,1.02f,1.06f);
    auto& lab=tiles[(GRID/2-3)*GRID+GRID/2];
    lab.solid.push_back(box(wall,wallSize,{.29f,.32f,.30f}));
    lab.colliders.push_back({wall-wallSize*.5f,wall+wallSize*.5f});
    for(int n=0;n<8;++n){
        float a=2.28f+float(n)*.66f;
        lab.detail.push_back(box({a,.72f,-214.463f},{.44f,.30f,.02f},n%2?vec3(.74f,.28f,.026f):vec3(.037f,.048f,.052f),Paint));
    }
    plantUrban(seed);
}
std::optional<World::Contact> World::contact(vec3 p,vec2 half,float yaw,float h,const Contact* separating)const{
    const vec2 c(p.x,p.z),u(std::cos(yaw),std::sin(yaw)),v(-u.y,u.x);
    const vec2 ext=glm::abs(u)*half.x+glm::abs(v)*half.y;
    // 1.6.1 v3: no invisible wall around the city any more; the sea is the edge. Only far out at
    // sea, at the very end of the map (over 150 m of open water past the farthest beach), a
    // boat still bumps into the limit of the world.
    for(int i=0;i<2;++i)if(std::abs(c[i])+ext[i]>HALF-7){
        vec3 n{};n[i*2]=-std::copysign(1.f,c[i]);
        const float depth=std::abs(c[i])+ext[i]-(HALF-7);
        if(!separating||separating->obstacle||separating->normal!=n||depth>=separating->penetration-.0001f)
            return Contact{n,p,depth};
    }
    std::optional<Contact> hit;
    nearby(c-ext,c+ext,[&](const Bounds& b){
        if(p.y+h<=b.lo.y || p.y>=b.hi.y)return;
        vec2 lo(b.lo.x,b.lo.z),hi(b.hi.x,b.hi.z),r=(hi-lo)*.5f,d=c-(lo+hi)*.5f;
        float penetration=1e6f;vec2 axis{};
        for(vec2 a:{vec2(1,0),vec2(0,1),u,v}){
            float side=glm::dot(d,a);
            float depth=glm::dot(r,glm::abs(a))+half.x*std::abs(glm::dot(a,u))+half.y*std::abs(glm::dot(a,v))-std::abs(side);
            if(depth<0)return;
            if(depth<penetration){penetration=depth;axis=a*std::copysign(1.f,side);}
        }
        if(separating&&separating->obstacle==&b&&penetration<separating->penetration-.0001f)return;
        if(!hit||penetration>hit->penetration){
            vec3 n(axis.x,0,axis.y);
            vec3 point=glm::clamp(p+vec3(0,.57f,0)-n*glm::dot(glm::abs(axis),ext),b.lo,b.hi);
            hit=Contact{n,point,penetration};
            hit->obstacle=&b;
        }
    });
    return hit;
}
bool World::blocked(vec3 p,vec2 half,float yaw,float h)const{return contact(p,half,yaw,h).has_value();}
int World::postNear(vec3 p,float reach)const{
    int best=-1;float distance=reach*reach;
    const int ci=glm::clamp(int(std::floor((p.x+HALF)/TILE)),0,GRID-1),cj=glm::clamp(int(std::floor((p.z+HALF)/TILE)),0,GRID-1);
    for(int j=std::max(0,cj-1);j<=std::min(GRID-1,cj+1);++j)for(int i=std::max(0,ci-1);i<=std::min(GRID-1,ci+1);++i)
        for(int index:tiles[size_t(j*GRID+i)].posts){
            const auto& post=posts[size_t(index)];
            if(post.broken)continue;
            const float dx=post.base.x-p.x,dz=post.base.z-p.z,d=dx*dx+dz*dz;
            if(d<distance){distance=d;best=index;}
        }
    return best;
}
void World::breakPost(int index){
    auto& post=posts[size_t(index)];
    if(post.broken)return;
    post.broken=true;
    auto& t=tiles[size_t(post.tile)];
    t.solid[post.pole].model=mat4(0);
    t.detail[post.arm].model=mat4(0);
    t.detail[post.head].model=mat4(0);
    // Snapped at the base: a low stub of the concrete foot is all that is left.
    t.detail[post.foot]=box(post.base+vec3(0,.07f,0),{.50f,.14f,.50f},{.15f,.15f,.15f},Concrete);
    t.colliders[post.collider]={post.base-vec3(0,1001.f,0),post.base-vec3(0,1000.f,0)};
}
void World::restorePost(int index){
    auto& post=posts[size_t(index)];
    if(!post.broken)return;
    post.broken=false;
    auto& t=tiles[size_t(post.tile)];
    t.solid[post.pole]=post.poleItem;
    t.detail[post.foot]=post.footItem;t.detail[post.arm]=post.armItem;t.detail[post.head]=post.headItem;
    t.colliders[post.collider]=post.bounds;
}
bool World::capsuleBlocked(vec3 p,float r,float h)const{
    if(std::abs(p.x)+r>HALF-7||std::abs(p.z)+r>HALF-7)return true;
    bool hit=false;
    nearby({p.x-r,p.z-r},{p.x+r,p.z+r},[&](const Bounds& b){
        const float dx=std::max({0.f,b.lo.x-p.x,p.x-b.hi.x});
        const float dy=std::max({0.f,b.lo.y-(p.y+h-r),p.y+r-b.hi.y});
        const float dz=std::max({0.f,b.lo.z-p.z,p.z-b.hi.z});
        hit|=dx*dx+dy*dy+dz*dz<r*r;
    });
    return hit;
}
float World::capsuleSweep(vec3 from,vec3 to,float r,float h)const{
    int steps=std::max(1,int(std::ceil(glm::distance(from,to)/std::max(.03f,r*.35f))));
    for(int i=1;i<=steps;++i){
        float hi=float(i)/float(steps);
        if(!capsuleBlocked(glm::mix(from,to,hi),r,h))continue;
        float lo=float(i-1)/float(steps);
        for(int b=0;b<8;++b){
            float m=(lo+hi)*.5f;
            if(capsuleBlocked(glm::mix(from,to,m),r,h))hi=m;else lo=m;
        }
        return lo;
    }
    return 1;
}
float World::ray(vec3 from,vec3 to,float pad)const{
    const vec3 d=to-from,lo=glm::min(from,to)-pad,hi=glm::max(from,to)+pad;
    float closest=1;
    nearby({lo.x,lo.z},{hi.x,hi.z},[&](const Bounds& b){
        float a=0,z=closest;
        for(int i=0;i<3;++i){
            float mn=b.lo[i]-pad,mx=b.hi[i]+pad;
            if(std::abs(d[i])<1e-6f){if(from[i]<mn||from[i]>mx)return;continue;}
            float t0=(mn-from[i])/d[i],t1=(mx-from[i])/d[i];
            a=std::max(a,std::min(t0,t1));z=std::min(z,std::max(t0,t1));
            if(a>z)return;
        }
        closest=a;
    });
    return closest;
}
float World::fastSphereSweep(vec3 from,vec3 to,float radius,vec3& normal)const{
    const vec3 delta=to-from,lo=glm::min(from,to)-radius,hi=glm::max(from,to)+radius;
    float closest=1.f;
    nearby({lo.x,lo.z},{hi.x,hi.z},[&](const Bounds& box){
        float enter=0.f,exit=closest;
        vec3 axisNormal{};
        for(int axis=0;axis<3;++axis){
            const float low=box.lo[axis]-radius,high=box.hi[axis]+radius;
            if(std::abs(delta[axis])<1e-7f){
                if(from[axis]<low||from[axis]>high)return;
                continue;
            }
            const float a=(low-from[axis])/delta[axis],b=(high-from[axis])/delta[axis];
            if(std::min(a,b)>enter){
                enter=std::min(a,b);axisNormal={};axisNormal[axis]=-std::copysign(1.f,delta[axis]);
            }
            exit=std::min(exit,std::max(a,b));
            if(enter>exit)return;
        }
        // Existing overlaps belong to the discrete contact solver.
        if(enter>0.f&&enter<closest){closest=enter;normal=axisNormal;}
    });
    return closest;
}
float World::ground(vec3 p)const{
    const Coast coast=coastAt(p);
    if(coast!=Coast::Land){
        const float deck=pierDeck(p);
        if(deck>-999.f)return deck;
        return coast==Coast::Sea?seaFloor(p):std::min(0.f,seaFloor(p));   // beach sand, then the sea bed
    }
    if(lakeArea(p))return lakeFloor(p);
    // 1.6.1 v4: the woods and the mountains follow the terrain (no curbs).
    if(wildBiome(biomeAt(p)))return terrainHeight(p);
    const float x=p.x+HALF,z=p.z+HALF;
    const float a=x-TILE*std::floor(x/TILE),c=z-TILE*std::floor(z/TILE);
    return (a>=7 && a<=65 && c>=7 && c<=65)?.14f:0.f;
}
Game::Game():crowd(world),falls(Crowd::Capacity),propTiles(size_t(GRID*GRID),false){
    car=ecs.create(); player=ecs.create();
    ecs.add<Transform>(car,{{4.6f,0,-13.5f},{4.6f,0,-13.5f}});
    ecs.add<Vehicle>(car);
    ecs.add<Transform>(player,{{2.f,0,-11.f},{2.f,0,-11.f}});
    ecs.add<Ped>(player);
    resetScenario(Scenario::City);
}
static float approach(float a,float b,float rate,float dt){return glm::mix(a,b,1-std::exp(-rate*dt));}
std::optional<World::Contact> vehicleContact(vec3 p,float yaw,float width,const TrafficBody& obstacle){
    const vec3 offset=p-obstacle.p;
    if(std::abs(offset.y)>1.35f||glm::dot(offset,offset)>28.f)return {};
    const vec3 front=forward(yaw),otherFront=forward(obstacle.yaw);
    const vec3 right(-front.z,0,front.x),otherRight(-otherFront.z,0,otherFront.x);
    World::Contact result{{},p,100.f};
    for(vec3 axis:{front,right,otherFront,otherRight}){
        const float signedDistance=glm::dot(offset,axis);
        const float half1=2.15f*std::abs(glm::dot(front,axis))+width*std::abs(glm::dot(right,axis));
        const float half2=2.15f*std::abs(glm::dot(otherFront,axis))+obstacle.width*std::abs(glm::dot(otherRight,axis));
        const float overlap=half1+half2-std::abs(signedDistance);
        if(overlap<0)return {};
        if(overlap<result.penetration)
            result={axis*std::copysign(1.f,signedDistance),p-axis*std::copysign(half1,signedDistance)+vec3(0,.56f,0),overlap};
    }
    const vec3 tangent(-result.normal.z,0,result.normal.x);
    const float extentA=2.15f*std::abs(glm::dot(front,tangent))+width*std::abs(glm::dot(right,tangent));
    const float extentB=2.15f*std::abs(glm::dot(otherFront,tangent))+obstacle.width*std::abs(glm::dot(otherRight,tangent));
    const float centerB=glm::dot(obstacle.p-p,tangent);
    const float middle=(std::max(-extentA,centerB-extentB)+std::min(extentA,centerB+extentB))*.5f;
    result.point+=tangent*middle;
    result.velocity=obstacle.velocity;result.driver=obstacle.driver;result.parked=obstacle.parked;
    result.cop=obstacle.cop;
    return result;
}
void Game::tick(const Input& command,float dt){
    // 1.6.1 v2: no control while dead, handcuffed or being taken away.
    Input locked{};locked.look=command.look;
    // 1.6.1 v3: how long the controls have been left alone (standing still at gunpoint means
    // giving up); on your knees you stay put until you touch them again.
    const bool touched=std::abs(command.move)>.15f||std::abs(command.side)>.15f||command.jump||command.push||
        command.punch||command.interact||command.climbRoof||command.sprintTap||std::abs(command.throttle)>.15f;
    idle=touched?0.f:idle+dt;
    const Input& in=(fadeKind!=Fade::None||cuffLock||surrendered)?locked:command;
    ecs.each<Transform,Vehicle>([](Id,Transform& t,Vehicle& v){t.prev=t.p;t.oldYaw=t.yaw;v.oldRoll=v.roll;});
    ecs.each<Transform,Ped>([](Id,Transform& t,Ped&){t.prev=t.p;t.oldYaw=t.yaw;});
    auto& p=ecs.get<Ped>(player);auto& pt=ecs.get<Transform>(player);
    auto& v=ecs.get<Vehicle>(car);auto& t=ecs.get<Transform>(car);
    hitFlash=std::max(0.f,hitFlash-dt*2.1f);
    sceneAge+=dt;
    if(sceneAge<=dt||int(sceneAge*2)!=int((sceneAge-dt)*2)){spawnDrivers();streamProps();}
    const bool wasDown=down();
    const vec3 oldPlayer=pt.p;
    Traffic traffic{};
    size_t trafficCount=trafficSnapshot(traffic);
    const bool onFoot=!p.seated&&!wasDown&&!climb&&!roofRide;
    const float signalTime=scenario==Scenario::City||scenario==Scenario::Pursuit?sceneAge:-1.f;
    auto ai=jobs.submit([this,focusPos=focus().p,carPos=t.p,carVel=forward(t.yaw)*v.speed,dt,traffic,trafficCount,onFoot,oldPlayer,signalTime]{
        crowd.tick(world,focusPos,carPos,carVel,dt,traffic.data(),trafficCount,onFoot?&oldPlayer:nullptr,signalTime);
    });
    for(auto& d:debris)if(d.age<d.life){
        d.prev=d.p;d.age+=dt;d.vel.y-=9.81f*dt;
        vec3 n=d.p+d.vel*dt;
        if(n.y<world.ground(n)+.03f){n.y=world.ground(n)+.03f;d.vel.y*=-.37f;d.vel.x*=.78f;d.vel.z*=.78f;}
        if(world.ray(d.p,n,.025f)<1.f){d.vel.x*=-.35f;d.vel.z*=-.35f;n=d.p;}
        d.p=n;
    }
    updatePanels(dt,traffic,trafficCount);
    updateGlass(dt);
    updateWaterEffects(dt);
    ai.get();
    if(scenario==Scenario::Blast && sceneAge>=.82f && sceneAge-dt<.82f)blast();
    const bool wasClimbing=climbing();
    if(wasClimbing)updateClimb(in,dt,traffic);
    else if(in.climbRoof&&!roofRide){
        Climb route;
        if(planRoofClimb(route)){climb=route;p.velocity={};p.up=0;}
    }
    else if(in.interact&&!down()){
        Climb route{};
        int selected=p.seated?-1:enterableVehicle(&route);
        if(selected>0&&selected<=int(ParkedCount)&&!releaseOccupant(parked[size_t(selected-1)]))selected=-1;
        if(selected>=0){
            // 1.6.1: taking your own car back (or any other) throws the carjacker out first.
            if(thief>=0&&route.vehicle<0)evictThief();
            if(route.vehicle>=0){climb=route;p.velocity={};p.up=0;}
            else{mount(selected,traffic);trafficCount=trafficSnapshot(traffic);}
        }
        else if(p.seated && std::abs(v.speed)<2 && !v.righting && v.rollTime<=0){
            vec3 f=forward(t.yaw),r(-f.z,0,f.x);
            // 1.6.1 v4: an overturned car also tries the corners and a step further out, so the
            // player is never trapped inside a shell lying against a wall.
            const bool upsideDown=overturned(v);
            const std::array<vec3,8> sides{-r,r,-f,f,glm::normalize(-r-f),glm::normalize(r-f),glm::normalize(-r+f),glm::normalize(r+f)};
            for(int attempt=0;attempt<(upsideDown?16:4);++attempt){
                const vec3 d=sides[size_t(attempt%8)];
                const bool diagonal=attempt%8>=4;
                float distance=diagonal?3.2f:(std::abs(glm::dot(d,r))>.5f)?traffic[0].width+.74f:2.9f;
                if(attempt>=8)distance+=1.1f;
                vec3 exit=t.p+d*distance;
                exit.y=world.ground(exit);
                if(const auto water=waterAt(exit,sceneAge))
                    exit.y=std::max(exit.y,water->surface-.89f);
                bool busy=crowd.occupied(exit,.32f);
                for(size_t i=1;i<trafficCount&&!busy;++i)busy=carBlocksCapsule(traffic[i],exit,.32f,1.8f);
                if(!busy&&!world.capsuleBlocked(exit,.32f,1.8f) &&
                    world.ray(t.p+vec3(0,1,0),exit+vec3(0,1,0),.28f)>.999f){
                    p.seated=false;pt.p=pt.prev=exit;pt.yaw=pt.oldYaw=t.yaw;break;
                }
            }
        }
    }
    v.hit=false;
    const bool tipped=overturned(v);
    DriveInput drive;
    drive.throttle=p.seated&&!tipped&&!v.waterStall?in.throttle:0;
    drive.steer=p.seated&&!tipped?in.steer:0;
    drive.brake=tipped||(p.seated?in.brake:std::abs(v.speed)<.15f);
    drive.handbrake=p.seated&&in.handbrake;
    if(thief>=0&&!p.seated&&!isBoat(v))drive=thiefDrive(dt);   // 1.6.1: a carjacker has the wheel
    if(v.burnt){drive={};drive.brake=true;}                     // 1.6.1 v2: a carcass does not drive
    const float entrySpeed=v.speed;
    if(isBoat(v))stepBoat(v,drive,t.p.y<=world.ground(t.p)+.04f,dt);
    else if(const int tip=stepDrive(v,drive,tipped,world.tyreContacts(t,v,wetness),dt)){
        // Cornering harder than the track width allows: the vehicle goes over on its side.
        if(v.rollTime==0&&std::abs(v.roll)<.2f){
            v.rollRate=float(tip)*3.9f;v.rollTime=1.15f;++telemetry.tipOvers;
        }
    }
    // 1.6.1 v4: gravity along the slope. Brakes hold a stopped car.
    if(!isBoat(v)&&std::abs(v.slopePitch)>.01f&&!tipped){
        const bool holding=(drive.brake||drive.handbrake)&&std::abs(v.speed)<1.2f&&std::abs(drive.throttle)<.05f;
        if(holding)v.speed=approach(v.speed,0.f,6.f,dt);
        else v.speed-=9.81f*std::sin(v.slopePitch)*dt*.92f;
    }
    telemetry.peakLateralG=std::max(telemetry.peakLateralG,std::abs(v.curveG));
    const float yawDelta=(v.steeringYaw+v.yawRate)*dt;
    updateRoll(in,dt,traffic,trafficCount);
    const auto chassis=trafficBody(t,v);
    int pieces=std::max(1,int(std::ceil((std::abs(v.speed)+std::abs(v.slide))*dt/.25f)));
    for(int k=0;k<pieces;++k){
        if(std::abs(v.speed)+std::abs(v.slide)+std::abs(yawDelta)<.0001f)break;
        const float previousYaw=t.yaw;
        const vec2 half(chassis.width,2.15f);
        const float height=std::max(1.4f,chassis.height);
        auto trafficContact=[&](vec3 position,float angle)->std::optional<World::Contact>{
            for(size_t i=1;i<trafficCount;++i)
                if(auto hit=vehicleContact(position,angle,chassis.width,traffic[i]))return hit;
            return {};
        };
        std::optional<World::Contact> initial;
        float targetYaw=previousYaw+yawDelta/float(pieces);
        vec3 dir=forward(targetYaw),right(-dir.z,0,dir.x);
        vec3 velocity=dir*v.speed-right*v.slide;
        vec3 next=t.p+velocity*dt/float(pieces);
        auto solid=[&](vec3 position,float angle){
            if(auto hit=world.contact(position,half,angle,height,initial?&*initial:nullptr))return hit;
            return trafficContact(position,angle);
        };
        auto wall=solid(next,targetYaw);
        if(wall&&wall->driver<0&&wall->parked<0&&wall->cop<0){
            initial=world.contact(t.p,half,previousYaw,height);
            if(initial){
                if(initial->penetration>.0005f){
                    // Terrain can settle onto a collider after a horizontal sweep.
                    // Move back in small steps, checking the world and other vehicles.
                    const vec3 offset=initial->normal*std::min(initial->penetration+.006f,.075f);
                    const vec3 corrected=t.p+offset;
                    if(!world.contact(corrected,half,previousYaw,height,&*initial)&&!trafficContact(corrected,previousYaw)){
                        t.p=corrected;next+=offset;
                        initial=world.contact(t.p,half,previousYaw,height);
                    }
                }
                wall=solid(next,targetYaw);
            }
        }
        if(wall&&wall->obstacle&&std::abs(targetYaw-previousYaw)>.0001f){
            // At low speed the outer corner can touch while the wheels still have a clear
            // path to reverse or slide alongside. Try the same move with the rotation held.
            const vec3 straight=vehicleVelocity(t,v);
            const vec3 translation=t.p+straight*dt/float(pieces);
            if(std::hypot(v.speed,v.slide)<6.f&&!solid(translation,previousYaw)){
                targetYaw=previousYaw;next=translation;velocity=straight;wall.reset();
            }
        }
        float clear=1.f;
        if(wall){
            float blocked=1.f;clear=0;
            for(int i=0;i<7;++i){
                const float middle=(clear+blocked)*.5f;
                if(solid(glm::mix(t.p,next,middle),glm::mix(previousYaw,targetYaw,middle)))blocked=middle;else clear=middle;
            }
        }
        const vec3 allowed=glm::mix(t.p,next,clear);
        const float a=glm::mix(previousYaw,targetYaw,clear);
        dir=forward(a);right={-dir.z,0,dir.x};
        const float interval=float(k)/float(pieces);
        bool blockedByPed=false;
        // 1.6.1: the pedestrian test reaches 6 cm wider and 3 cm longer than the body, which
        // makes clipping somebody with a corner of the car a little easier.
        for(const auto& hit:crowd.sweep(t.p,allowed,a,{chassis.width+.06f,2.18f},velocity,interval,
                interval+clear/float(pieces),chassis.height,yawDelta/dt)){
            if(walkerImpact(hit,velocity,p.seated)){
                t.p=glm::mix(t.p,allowed,std::max(0.f,hit.fraction-.008f));
                v.speed=0;v.slide=0;blockedByPed=true;break;
            }
            v.speed*=.96f;
        }
        if(blockedByPed)break;
        t.p=allowed;t.yaw=a;
        if(wall){
            const float closing=std::max(0.f,-glm::dot(velocity-wall->velocity,wall->normal));
            // 1.6.1 v2: a lamp post snaps off at the base and the car carries on, slower.
            if(wall->driver<0&&wall->parked<0&&wall->cop<0&&(hitLampPost(t,v,*wall,velocity,closing)||hitTree(t,v,*wall,velocity,closing)))continue;
            Vehicle* other=nullptr;
            const Transform* otherPose=nullptr;
            if(wall->driver>=0){
                auto& driver=drivers[size_t(wall->driver)];
                other=&driver.vehicle;otherPose=&driver.pose;
            }else if(wall->parked>=0){
                auto& entry=parked[size_t(wall->parked)];
                other=&entry.vehicle;otherPose=&entry.pose;
            }else if(wall->cop>=0){
                auto& cop=cops[size_t(wall->cop)];
                other=&cop.vehicle;otherPose=&cop.pose;
            }
            if(other&&p.seated&&closing>4.f){
                commitCrime(wall->cop>=0?Crime::HitPolice:Crime::RamVehicle,wall->point);
                other->blamed=true;
            }
            if(other){
                solveChassisImpact(t,v,*otherPose,*other,*wall);
                if(closing>1.45f)++telemetry.vehiclePushes;
            }
            if(closing>1.45f){
                v.hit=true;damageBody(v,t,velocity,wall->normal,wall->point,closing);
                if(wall->driver>=0){
                    auto& driver=drivers[size_t(wall->driver)];
                    damageBody(driver.vehicle,driver.pose,wall->velocity,-wall->normal,wall->point,closing*.93f);
                    driver.hazard=std::max(driver.hazard,.6f+closing*.065f);
                    driver.shock=std::max(driver.shock,closing/12.f);
                }else if(wall->parked>=0){
                    auto& entry=parked[size_t(wall->parked)];
                    damageBody(entry.vehicle,entry.pose,wall->velocity,-wall->normal,wall->point,closing*.90f);
                }else if(wall->cop>=0){
                    auto& cop=cops[size_t(wall->cop)];
                    damageBody(cop.vehicle,cop.pose,wall->velocity,-wall->normal,wall->point,closing*.90f);
                }
                const float side=glm::dot(wall->normal,right);
                v.diveRate+=glm::clamp(-glm::dot(wall->normal,dir)*closing*.17f,-5.f,5.f);
                v.bankRate+=glm::clamp(side*closing*.19f,-6.f,6.f);
                const bool rollover=closing>=15.f&&std::abs(side)>.61f&&v.rollTime==0&&std::abs(v.roll)<.2f&&!isBoat(v);
                if(rollover){v.rollRate=std::copysign(std::clamp(closing*.43f,6.4f,11.8f),side);v.rollTime=1.45f;}
                const bool eject=p.seated&&(closing>=25.f||rollover);
                float strength=std::clamp(closing/43.f,.10f,1.f);
                const vec3 direction=glm::length(velocity)>.001f?glm::normalize(velocity):-wall->normal;
                emit(eject?ImpactKind::Ejection:ImpactKind::Vehicle,wall->point,direction,closing,strength);
                fragments(wall->point,wall->normal,strength,ImpactKind::Vehicle);
                if(eject){
                    const float lateral=glm::dot(wall->point-t.p,right)>0.f?-.28f:.28f;
                    const auto glass=!rollover?breakWindshield(v,t,direction,strength,lateral):std::nullopt;
                    // Align the rig's chest with the swept exit before the tumbling impulse.
                    const float pitch=glass?-1.01f:0.f;
                    const vec3 chest=glm::angleAxis(-a,vec3(0,1,0))*
                        (glm::angleAxis(pitch,vec3(1,0,0))*vec3(0,1.30f,0));
                    const vec3 origin=glass?*glass+direction*.14f-chest:
                        t.p+direction*.55f+right*lateral+vec3(0,.87f,0);
                    const vec3 launch=direction*std::clamp(closing*.43f,10.f,26.f)+right*(lateral*8.f)+vec3(0,3.6f+closing*.064f,0);
                    p.seated=false;p.velocity={};p.up=0;
                    auto& fall=playerFall.emplace();fall.yaw=a;
                    fall.rig.activate(origin,a,launch*.68f,launch*.32f,
                                      glass.value_or(origin+vec3(0,1.23f,0)-direction*.16f),strength,pitch);
                    pt.p=pt.prev=fall.rig.pelvis();pt.yaw=pt.oldYaw=a;
                    ++telemetry.ejections;
                }
                // 1.6.1 v2: a hard crash hurts whoever is at the wheel. One crash from full
                // health is survivable; a second one, or a crash already hurt, may not be.
                if(p.seated||eject)hurtPlayer(std::min(55.f,std::max(0.f,closing-12.f)*1.8f),wall->point);
            }
            if(!other){
                const float normalSpeed=glm::dot(velocity,wall->normal);
                const vec3 tangent=velocity-wall->normal*normalSpeed;
                const float scrape=glm::mix(.96f,.70f,glm::smoothstep(1.f,12.f,closing));
                const float bounce=glm::mix(0.f,.16f,glm::smoothstep(2.f,11.f,closing));
                const vec3 rebound=tangent*scrape+wall->normal*(std::max(0.f,normalSpeed)+closing*bounce);
                v.speed=glm::dot(rebound,dir);v.slide=-glm::dot(rebound,right);
                v.steeringYaw*=glm::mix(.76f,.35f,glm::smoothstep(1.f,9.f,closing));
                // Keep a small gap so a glancing contact can continue along the face next tick.
                const vec3 apart=t.p+wall->normal*.008f;
                if(!solid(apart,a))t.p=apart;
            }
            break;
        }
    }
    waterVehicle(t,v,dt,true);
    followTerrain(world,t,v,dt);
    // 1.6.1 v4: a swamped boat goes down under you: you end up swimming where it sank.
    if(isBoat(v)&&p.seated&&v.flood>.80f){
        const auto water=waterAt(t.p,sceneAge);
        if(water&&t.p.y<water->surface-.55f){
            p.seated=false;p.swimming=true;p.velocity={};p.up=0;
            pt.p=pt.prev=vec3(t.p.x,water->surface-.95f,t.p.z)+vec3(std::cos(t.yaw),0,std::sin(t.yaw))*1.4f;
            pt.yaw=pt.oldYaw=t.yaw;
            ++telemetry.boatsSunk;
            sinkNotice=4.f;
        }
    }
    updateSuspension(world,t,v,(v.speed-entrySpeed)/dt,yawDelta/dt,dt);
    updatePolice(dt);
    updateWanted(dt);
    updateDrivers(dt);
    updatePushedParked(dt);
    updateCrowdEvents();
    trafficCount=trafficSnapshot(traffic);
    updateProps(dt,traffic,trafficCount);
    updateFalls(dt);
    updateParked(dt);
    updateGrudges(dt);
    updateOfficers(dt);
    updateGunfire(dt);
    updateWrecks(dt);
    updateHealth(dt);
    carryRoofRider(dt);
    sinkNotice=std::max(0.f,sinkNotice-dt);
    radioTimer=std::max(0.f,radioTimer-dt);
    p.shove=std::max(0.f,p.shove-dt/.38f);
    p.shoveCooldown=std::max(0.f,p.shoveCooldown-dt);
    if(p.seated){
        p.swimming=false;pt.p=t.p;pt.yaw=t.yaw;
        p.breath=std::min(1.f,p.breath+BreathRecover*dt);p.sink=0;   // 1.6.1 v4: catching your breath in the boat
        return;
    }
    if(wasDown||down()||wasClimbing||climbing()){
        if(down()){roofLaunchVehicle=-1;roofLaunchVelocity={};}
        return;
    }
    p.cooldown=std::max(0.f,p.cooldown-dt);
    // 1.6.1: shove whoever is in front (B on the controller, F on the keyboard).
    if(in.push&&p.shoveCooldown<=0&&!p.swimming){
        p.shoveCooldown=.75f;p.shove=1.f;
        const int target=shoveTarget();
        if(target>=0)shove(size_t(target));
    }
    // 1.6.1 v3: punch whoever is in front (left mouse, X on the controller).
    if(in.punch&&p.punchCooldown<=0&&p.shove<=0&&!p.swimming){
        p.punchCooldown=.42f;p.punch=1.f;
        const int target=punchTarget();
        if(target>=0)punchWalker(size_t(target));
    }
    vec3 f=forward(in.look),r(-f.z,0,f.x);
    vec3 desire=f*in.move+r*in.side;
    const auto surface=waterAt(pt.p,sceneAge);
    p.swimming=surface&&surface->surface-world.ground(pt.p)>.96f&&pt.p.y<surface->surface+.40f;
    // Wading: water resists every step long before it is deep enough to swim in.
    const float depth=surface?std::max(0.f,surface->surface-world.ground(pt.p)):0.f;
    const float wade=p.swimming?1.f:1.f-.62f*glm::clamp(depth/.96f,0.f,1.f);
    // A swimmer is carried by the current and the orbital motion of the waves.
    const vec3 drift=p.swimming?vec3(surface->flow.x,0,surface->flow.z)*.55f:vec3(0);
    float n=glm::length(desire);
    if(n>0){
        const bool running=!in.crouch&&p.stamina>.025f;
        if(in.sprintTap&&running){
            if(p.tapWindow>0)p.tapBoost=std::min(1.f,p.tapBoost+.48f);
            p.tapWindow=.34f;
        }
        const bool sprint=running&&(in.sprint||p.tapBoost>.15f);
        const float speed=(p.swimming?(sprint?3.2f:2.15f):in.crouch?1.8f:sprint?6.3f+2.7f*p.tapBoost:3.7f)*wade;
        if(p.swimming)p.breath=std::max(0.f,p.breath-dt*(sprint?BreathSprint:BreathSwim));
        if(sprint)p.stamina=std::max(0.f,p.stamina-dt*(.095f+.24f*p.tapBoost));
        else if(!in.sprint)p.stamina=std::min(1.f,p.stamina+.15f*dt);
        desire*=speed/std::max(1.f,n);
        pt.yaw=angleMix(pt.yaw,std::atan2(desire.x,-desire.z),1-std::exp(-13*dt));
    }else p.stamina=std::min(1.f,p.stamina+.19f*dt);
    p.tapBoost=std::max(0.f,p.tapBoost-dt*1.7f);
    p.tapWindow=std::max(0.f,p.tapWindow-dt);
    // 1.6.1 v4: breath. Treading water costs a little, swimming more, sprinting the most; it
    // comes back on land or in a boat. Out of breath, the swimmer goes under, swims at half
    // speed and loses health until they reach the shallows or drown (and wake at the hospital).
    if(p.swimming){
        if(n<=0)p.breath=std::max(0.f,p.breath-dt*BreathTread);
        if(p.breath<=0.f&&fadeKind!=Fade::Dying){
            p.sink=std::min(3.5f,p.sink+.42f*dt);
            p.drownClock+=dt;
            if(p.drownClock>=.25f){
                p.drownClock-=.25f;
                hurtPlayer(DrownDamage*.25f,pt.p);
                if(p.health<=0.f)++telemetry.drownings;
            }
        }else{p.sink=std::max(0.f,p.sink-1.2f*dt);p.drownClock=0;}
    }else{
        p.breath=std::min(1.f,p.breath+BreathRecover*dt);p.sink=0;p.drownClock=0;
    }
    if(p.swimming&&p.breath<=0.f)desire*=.5f;
    p.velocity=glm::mix(p.velocity,desire,1-std::exp(-(n>0?9.f:12.f)*dt));
    float desiredCrouch=in.crouch?1.f:0.f;
    if(!in.crouch&&world.capsuleBlocked(pt.p,.29f,1.77f))desiredCrouch=1.f;
    p.crouch=approach(p.crouch,desiredCrouch,14.f,dt);
    const float height=1.77f-.63f*p.crouch;
    const bool dismount=in.climbRoof&&roofRide.has_value();
    auto obstructed=[&](vec3 q){
        if(world.capsuleSweep(pt.p,q,.29f,height)<.999f)return true;
        if(crowd.occupied(q,.29f,Crowd::Capacity,height))return true;
        const auto* support=roofVehicle(roofRide?roofRide->vehicle:roofLaunchVehicle).first;
        if(support!=&t&&carBlocksCapsule(trafficBody(t,v),q,.29f,height))return true;
        for(size_t j=1;j<trafficCount;++j){
            const auto& body=traffic[j];
            const auto* pose=body.parked>=0?&parked[size_t(body.parked)].pose:
                body.driver>=0?&drivers[size_t(body.driver)].pose:&cops[size_t(body.cop)].pose;
            if(support!=pose&&carBlocksCapsule(body,q,.29f,height))return true;
        }
        // Light props are shoved along; heavy ones stop a person like a wall.
        return propBlocksCapsule(q,.29f,height,p.velocity);
    };
    float impactSpeed=0;
    vec3 contact{};
    for(int i:{0,2}){
        vec3 q=pt.p;q[i]+=(p.velocity[i]+drift[i]+roofLaunchVelocity[i])*dt;
        if(!obstructed(q))pt.p=q;
        else {impactSpeed=std::max(impactSpeed,std::abs(p.velocity[i]));contact[i]=-p.velocity[i];p.velocity[i]=roofLaunchVelocity[i]=0;}
    }
    float floor=playerFloor();
    const auto water=waterAt(pt.p,sceneAge);
    if(water&&water->surface-floor>.96f&&pt.p.y<water->surface+.40f){
        const float target=std::max(floor,water->surface-.95f-p.sink);
        p.up=0;pt.p.y=approach(pt.p.y,target,7.f,dt);p.swimming=true;
        if(n>.1f&&int(sceneAge*6)!=int((sceneAge-dt)*6))sprayWater(pt.p,p.velocity,.13f);
    }else if(depth>.15f&&pt.p.y<=floor+.05f&&n>.1f&&int(sceneAge*5)!=int((sceneAge-dt)*5)){
        sprayWater(pt.p,p.velocity,.07f);   // splashing through the shallows
        pt.p.y=approach(pt.p.y,floor,19.f,dt);
    }else if(p.up!=0||pt.p.y>floor+.16f||in.jump||dismount){
        if((in.jump||dismount)&&pt.p.y<=floor+.045f&&p.up<=0&&(p.crouch<.30f||dismount)){
            p.up=dismount?3.2f:4.9f;
            if(roofRide){
                const auto* pose=roofVehicle(roofRide->vehicle).first;
                roofLaunchVehicle=roofRide->vehicle;
                roofLaunchVelocity={roofRide->velocity.x,0,roofRide->velocity.z};
                if(dismount&&pose){
                    const vec3 front=forward(pose->yaw),right(-front.z,0,front.x);
                    const float preferred=std::abs(roofRide->local.x)>.12f?roofRide->local.x:glm::dot(f,right);
                    roofLaunchVelocity+=right*std::copysign(3.4f,preferred);
                }
                roofRide.reset();
            }
        }
        const float before=pt.p.y;
        p.up-=9.81f*dt;
        vec3 next=pt.p+vec3(0,p.up*dt,0);
        float fraction=world.capsuleSweep(pt.p,next,.29f,height);
        pt.p.y=std::max(floor,glm::mix(pt.p.y,next.y,fraction));
        if(!roofRide&&next.y<before&&!p.swimming)landOnVehicleRoof(before);
        if(pt.p.y<=floor||fraction<.999f)p.up=0;
    }else pt.p.y=approach(pt.p.y,floor,19.f,dt);
    if(p.swimming||roofRide||(p.up<=0&&pt.p.y<=floor+.045f)){
        roofLaunchVehicle=-1;roofLaunchVelocity={};
    }else roofLaunchVelocity*=std::exp(-.62f*dt);
    playerTravel+=glm::length(vec2(pt.p.x-oldPlayer.x,pt.p.z-oldPlayer.z));
    // 1.6.1 v4 (animation): turning rate, time in the air and the landing squash.
    p.turnRate=approach(p.turnRate,std::remainder(pt.yaw-pt.oldYaw,2*PI)/dt,10.f,dt);
    {
        const bool airborne=!p.swimming&&!roofRide&&pt.p.y>world.ground(pt.p)+.06f;
        if(airborne)p.airTime+=dt;
        else{if(p.airTime>.15f)p.landing=std::min(1.f,.35f+p.airTime*1.1f);p.airTime=0;}
        p.landing=std::max(0.f,p.landing-dt*3.4f);
    }
    vec3 front=forward(pt.yaw),right(-front.z,0,front.x);
    if(impactSpeed>2.2f && p.cooldown<=0){
        p.recoil=std::min(1.f,impactSpeed/5.4f);p.cooldown=.38f;
        p.leanVel+=glm::dot(contact,front)*1.30f;
        p.bankVel-=glm::dot(contact,right)*.93f;
    }
    p.recoil=approach(p.recoil,0,5.f,dt);
    float speed=glm::length(p.velocity);
    p.phase=std::remainder(p.phase+speed*2.4f*dt,2*PI);
    p.gait=approach(p.gait,glm::clamp(speed/5.5f,0.f,1.f),12.f,dt);
    // A damped spring carries momentum through impact and recovers to the locomotion pose.
    p.leanVel+=(82.f*(glm::clamp(speed*.035f,0.f,.24f)-p.lean)-13.f*p.leanVel)*dt;
    p.lean+=p.leanVel*dt;
    p.bankVel+=(-74.f*p.bank-12.f*p.bankVel)*dt;
    p.bank+=p.bankVel*dt;
}
std::vector<Item> Game::actors(float a)const{
    std::vector<Item> out;out.reserve(1120);
    auto root=[&](Id id){
        const auto& t=ecs.get<Transform>(id);
        return glm::rotate(glm::translate(mat4(1),interpolated(t,a)), -angleMix(t.oldYaw,t.yaw,a),vec3(0,1,0));
    };
    auto add=[&](const mat4& m,vec3 center,vec3 sz,vec3 col,Surface k,ItemMesh mesh=ItemMesh::Box){
        auto item=box(center,sz,col,k,m);item.mesh=mesh;out.push_back(item);
    };
    const float climbTime=climb?glm::mix(climb->oldElapsed,climb->elapsed,a):0.f;
    auto renderCar=[&](mat4 rootPose,const Vehicle& v,bool detailed,int index,const Driver* driver=nullptr){
    // 1.6.1 v2: a burnt carcass sits on its hubs, charred black, without glass or lights.
    if(v.burnt)rootPose=glm::translate(rootPose,{0,-.27f,0});
    const mat4 c=chassisPose(rootPose,v,angleMix(v.oldRoll,v.roll,a),a);
    const mat4 shell=shellPose(c,v);
    const auto& spec=vehicleSpec(v.model);
    if(isBoat(v)){
        // Open speedboat: the bow points along -z like a car's bonnet.
        const vec3 white=v.color*(1-.25f*v.dents[0]),trim(.05f,.22f,.42f),dark(.07f,.08f,.085f);
        add(shell,{0,.30f,.25f},{1.86f,.60f,3.60f},white,Paint);
        add(shell,{0,.34f,-1.85f},{1.36f,.52f,.62f},white,Paint);
        add(shell,{0,.38f,-2.22f},{.76f,.44f,.30f},white,Paint);
        add(shell,{0,.615f,.30f},{1.64f,.03f,3.30f},{.33f,.21f,.11f},Paint);
        for(float x:{-.88f,.88f})add(shell,{x,.72f,.25f},{.10f,.24f,3.60f},trim,Paint);
        add(shell,{0,.72f,2.02f},{1.86f,.24f,.10f},trim,Paint);
        add(shell,{0,.72f,-1.50f},{1.66f,.24f,.10f},trim,Paint);
        add(shell,{0,.90f,-.35f},{.92f,.56f,.42f},white,Paint);
        if(!v.windshieldBroken)add(shell,{0,1.30f,-.52f},{.96f,.30f,.04f},{.071f,.16f,.19f},Glass);
        add(shell,{0,.80f,.46f},{.92f,.36f,.42f},{.061f,.069f,.065f},Fabric);
        add(shell,{0,.80f,2.24f},{.34f,.54f,.38f},dark,Metal);
        add(shell,{0,.22f,2.30f},{.12f,.66f,.14f},dark,Metal);
        if(index==0&&driving()){
            add(shell,{0,1.17f,.36f},{.43f,.52f,.27f},{.10f,.29f,.25f},Fabric);
            add(shell,{0,1.56f,.36f},{.22f,.26f,.23f},{.50f,.28f,.16f},Skin);
        }
        return;
    }
    const auto& style=roadCarStyle(v.model);
    const float height=spec.roof,crush=v.dents[0],rearDent=v.dents[1];
    const vec3 charred=glm::mix(vec3(.030f,.027f,.025f),v.color*.08f,.35f);
    const vec3 bodyColor=v.burnt?charred:v.color*(1-.26f*crush);
    const vec3 dark(.044f,.052f,.056f),glassTint(.052f,.119f,.145f),alloy(.29f,.33f,.35f);
    const auto piecePose=[](const mat4& parent,const BodyPiece& piece){
        return glm::translate(parent,piece.center)*glm::mat4_cast(piece.rotation);
    };
    const auto addPiece=[&](Part part,vec3 color,Surface material,ItemMesh mesh){
        const auto piece=bodyPiece(v,part);
        add(piecePose(shell,piece),{},piece.size,color,material,mesh);
    };
    if(!detailed){
        add(shell,{0,style.belt-.27f,0},{std::max(style.frontWidth,style.rearWidth),.52f,4.18f-.36f*(crush+rearDent)},
            bodyColor,Paint,ItemMesh::Panel);
        const float top=1.12f*height;
        if(!v.burnt)add(shell,{0,(style.belt+top)*.5f,spec.cabinZ},{style.roofWidth,top-style.belt,spec.cabinLength},glassTint,Glass,ItemMesh::Panel);
        add(shell,{0,top,spec.cabinZ},{style.roofWidth,.11f,spec.cabinLength-.18f},bodyColor,Paint,ItemMesh::Panel);
        if(!v.burnt)for(const auto part:{Part::RearLeftLamp,Part::RearRightLamp})
            if(!lostPart(v,part))addPiece(part,{.89f,.047f,.028f},Lamp,ItemMesh::Box);
        for(std::size_t i=0;i<4;++i){
            const auto part=wheelPart(i);
            const auto wheel=bodyPiece(v,part);
            if(!lostPart(v,part))add(piecePose(c,wheel),{},wheel.size*(flatTyre(v,i)?vec3(1.f,.77f,.77f):vec3(1)),dark,Rubber,ItemMesh::Tyre);
        }
        if(v.police&&!v.burnt)
            add(shell,{0,top+.12f,spec.cabinZ},{1.44f,.13f,.22f},{.16f,.20f,.58f},Lamp,ItemMesh::Panel);
        return;
    }
    const bool entry=climb&&!climb->ontoRoof&&climb->vehicle==index;
    // 1.6.1: a carjacker at the driver's door; 1.6.1 v2: or a police officer.
    const float heldOpen=std::max(jackDoor,copDoor);
    const bool jacked=index==0&&heldOpen>.001f;
    const float opening=entry?climb->door(climbTime):jacked?heldOpen:0.f;
    // The frame stays under the doors and the bonnet. Separate outer skins leave a real opening when torn off.
    add(shell,{0,.34f,0},{1.64f,.23f,3.85f-.32f*(crush+rearDent)},dark,Metal,ItemMesh::Panel);
    add(shell,{0,style.belt-.255f,-1.20f+.23f*crush},{style.frontWidth*.77f,.45f,1.65f-.39f*crush},bodyColor,Paint,ItemMesh::Nose);
    add(shell,{0,style.belt-.258f,1.27f-.16f*rearDent},{style.rearWidth*.95f,.45f,1.56f-.27f*rearDent},bodyColor,Paint,ItemMesh::Tail);
    if(!v.hoodGone&&!lostPart(v,Part::Hood))addPiece(Part::Hood,bodyColor,Paint,ItemMesh::Nose);
    else{
        add(shell,{0,style.belt-.10f,-1.19f+.15f*crush},{1.28f,.12f,1.03f},dark,Metal,ItemMesh::Panel);
        add(shell,{0,style.belt-.047f,-1.14f+.15f*crush},{.64f,.15f,.68f},alloy*.57f,Metal,ItemMesh::Panel);
        if(detailed)for(float x:{-.41f,.41f})
            add(shell,{x,style.belt-.041f,-1.19f+.15f*crush},{.15f,.12f,.73f},dark,Metal,ItemMesh::Panel);
    }
    const auto pane=windshieldPose(shell,v);
    const float glassHeight=windshieldHeight(v);
    const auto roof=carRoof(v);
    const float roofY=roof.top-.0615f;
    const float roofFront=roof.front;
    const float rearSill=spec.cabinZ+.5f*spec.cabinLength;
    const float roofBack=roof.back;
    const float roofLength=roofBack-roofFront;
    const float windowBottom=style.belt+.004f,windowTop=roofY-.028f;
    const auto addPillar=[&](float x,vec2 bottom,vec2 top){
        const auto d=top-bottom;
        const auto pillar=glm::rotate(glm::translate(shell,{x,(bottom.x+top.x)*.5f,(bottom.y+top.y)*.5f}),
                                      std::atan2(d.y,d.x),vec3(1,0,0));
        add(pillar,{},{.073f,glm::length(d),.084f},bodyColor,Metal,ItemMesh::Panel);
    };
    add(shell,{0,roofY,(roofFront+roofBack)*.5f},{style.roofWidth,.123f,roofLength+.09f},bodyColor,Paint,ItemMesh::Panel);
    for(float side:{-1.f,1.f}){
        const auto doorPart=side<0?Part::LeftDoor:Part::RightDoor;
        const auto fenderPart=side<0?Part::FrontLeftFender:Part::FrontRightFender;
        const auto mirrorPart=side<0?Part::LeftMirror:Part::RightMirror;
        const auto frontFender=bodyPiece(v,fenderPart);
        const auto doorPiece=bodyPiece(v,doorPart);
        const float glassX=side*(style.roofWidth*.5f-.022f);
        addPillar(glassX,{windowBottom,roofFront-.13f},{windowTop,roofFront+.01f});
        addPillar(glassX,{windowBottom,rearSill+.01f},{windowTop,roofBack-.035f});
        const float seam=doorPiece.center.z+doorPiece.size.z*.42f;
        if(seam<roofBack-.09f){
            const float quarterLength=roofBack-seam;
            if(!v.burnt)
                add(shell,{glassX,(windowBottom+windowTop)*.5f,(seam+roofBack)*.5f},
                    {.045f,windowTop-windowBottom,quarterLength},glassTint,Glass,ItemMesh::Panel);
            addPillar(glassX,{windowBottom,seam},{windowTop,seam-.025f});
        }
        if(!lostPart(v,fenderPart)){
            const auto fenderPose=piecePose(shell,frontFender);
            add(fenderPose,{},frontFender.size,bodyColor,Paint,ItemMesh::Nose);
            if(detailed&&!v.burnt)
                add(fenderPose,{side*.105f,.006f,-.13f},{.033f,.052f,.46f},alloy*.38f,Metal,ItemMesh::Panel);
        }else add(shell,{frontFender.center.x*.85f,frontFender.center.y-.065f,frontFender.center.z},
                  {.09f,.19f,.92f},dark,Metal,ItemMesh::Panel);
        const bool doorMissing=lostPart(v,doorPart)||(v.doorGone&&side==v.detachedSide);
        const float swing=(entry&&climb->side==side)||(jacked&&side<0)?opening:0.f;
        if(doorMissing||swing>.18f){
            const float x=side*.43f;
            add(shell,{x,style.belt-.193f,doorPiece.center.z+.23f},{.43f,.15f,.45f},dark,Fabric,ItemMesh::Panel);
            add(shell,{x,style.belt+.021f,doorPiece.center.z+.36f},{.40f,.42f,.125f},dark,Fabric,ItemMesh::Panel);
        }
        if(doorMissing)continue;
        auto hinge=glm::rotate(glm::translate(shell,doorPiece.center-vec3(0,0,doorPiece.size.z*.5f)),side*swing*1.28f,vec3(0,1,0));
        const auto door=glm::translate(hinge,{0,0,doorPiece.size.z*.5f})*glm::mat4_cast(doorPiece.rotation);
        add(door,{},doorPiece.size,bodyColor*.92f,Paint,ItemMesh::Panel);
        if(v.police||v.model==7)
            add(door,{side*.06f,.02f,0},{.015f,.082f,1.02f},v.police?vec3(.68f,.71f,.73f):dark,Paint,ItemMesh::Panel);
        if(detailed)add(door,{side*.066f,doorPiece.size.y*.33f,.33f},{.034f,.047f,.16f},alloy,Metal,ItemMesh::Panel);
        const float sideFront=roofFront+.05f,sideBack=std::min(seam,roofBack-.045f);
        if(!v.burnt&&sideBack>sideFront+.10f)
            add(door,{glassX-doorPiece.center.x,(windowTop+windowBottom)*.5f-doorPiece.center.y,
                      (sideFront+sideBack)*.5f-doorPiece.center.z},
                {.041f,windowTop-windowBottom,sideBack-sideFront},glassTint,Glass,ItemMesh::Panel);
        if(detailed&&!v.burnt&&!lostPart(v,mirrorPart)){
            const auto mirror=bodyPiece(v,mirrorPart);
            const vec3 offset=glm::inverse(doorPiece.rotation)*(mirror.center-doorPiece.center);
            add(door,offset,mirror.size,bodyColor*.86f,Paint,ItemMesh::Panel);
            add(door,offset+vec3(0,0,mirror.size.z*.46f),{mirror.size.x*.71f,.073f,.023f},alloy,Glass,ItemMesh::Panel);
        }
    }
    if(!v.burnt){
        const float rearGlassY=(windowTop+windowBottom)*.5f;
        const auto back=glm::rotate(glm::translate(shell,{0,rearGlassY,(roofBack+rearSill)*.5f}),
                                    -std::atan2(rearSill-roofBack,windowTop-windowBottom),vec3(1,0,0));
        add(back,{},{style.roofWidth*.97f,std::hypot(windowTop-windowBottom,rearSill-roofBack),.032f},glassTint,Glass,ItemMesh::Panel);
    }
    if(!v.burnt&&!v.windshieldBroken)
        add(pane,{},{style.roofWidth+.06f,glassHeight,.028f},glassTint,Glass,ItemMesh::Panel);
    if(!v.burnt&&v.windshieldBroken){
        for(float side:{-1.f,1.f}){
            add(pane,{side*style.roofWidth*.49f,0,0},{.032f,glassHeight,.036f},dark,Metal);
            add(pane,{side*style.roofWidth*.41f,-glassHeight*.37f,0},{.23f,.11f,.022f},{.35f,.57f,.62f},GlassChip);
        }
        add(pane,{0,-glassHeight*.5f,0},{style.roofWidth,.033f,.04f},bodyColor,Metal);
    }
    if(v.model==2)add(shell,{0,1.0f,1.42f},{1.82f,.84f,1.28f},{.49f,.52f,.48f},Metal);
    if(v.model==6){
        add(shell,{0,1.06f,1.01f},{1.69f,1.21f,1.91f},bodyColor,Paint,ItemMesh::Tail);
        for(float x:{-.42f,.42f}){
            add(shell,{x,1.36f,1.938f},{.66f,.36f,.07f},glassTint,Glass,ItemMesh::Panel);
            add(shell,{x,.92f,1.978f},{.46f,.048f,.034f},dark,Metal,ItemMesh::Panel);
        }
    }
    if(v.model==2){
        const float start=.86f;
        for(float x:{-.94f,.94f})for(int i=0;i<5;++i)
            add(shell,{x,1.05f,start+float(i)*.25f},{.055f,.55f,.055f},alloy*.72f,Metal,ItemMesh::Panel);
    }
    if(v.model==0&&!lostPart(v,Part::Trunk)){
        for(float x:{-.58f,.58f})add(shell,{x,.92f,1.76f},{.11f,.18f,.13f},bodyColor,Paint);
        add(shell,{0,1.02f,1.76f},{1.74f,.08f,.27f},bodyColor,Paint);
    }
    if(v.model==4||v.model==5)for(float x:{-.61f,.61f})
        add(shell,{x,1.12f*height+.10f,.61f},{.07f,.08f,1.63f},{.095f,.11f,.12f},Metal);
    if(v.model==5)for(float x:{-.91f,.91f})add(shell,{x,.36f,0},{.13f,.18f,2.60f},{.11f,.13f,.13f},Metal);
    if(v.model==7){
        add(shell,{0,1.12f*height+.15f,spec.cabinZ},{.64f,.17f,.26f},{1.45f,1.12f,.62f},Lamp,ItemMesh::Panel);
    }
    if(v.model==8){
        // Pickup: open bed behind the cab, with side rails and a tailgate.
        const vec3 bed(.07f,.075f,.08f);
        for(float x:{-.89f,.89f})add(shell,{x,.98f,1.30f},{.085f,.34f,1.62f},bodyColor,Paint);
        add(shell,{0,.94f,1.30f},{1.70f,.03f,1.60f},bed,Rubber);
        if(detailed)for(float x:{-.89f,.89f})add(shell,{x,1.16f,1.30f},{.10f,.03f,1.66f},{.20f,.22f,.23f},Metal);
    }
    if(!v.hoodGone&&!lostPart(v,Part::Hood)&&(v.model==0||v.model==5||v.model==9)){
        const auto hood=bodyPiece(v,Part::Hood);
        const auto hoodPose=piecePose(shell,hood);
        if(v.model==9){
            add(hoodPose,{0,.07f,.11f},{.54f,.12f,.57f},bodyColor*.73f,Paint,ItemMesh::Nose);
            add(hoodPose,{0,.07f,-.16f},{.36f,.051f,.052f},dark,Metal,ItemMesh::Panel);
        }else for(float x:{-.36f,.36f}){
            const auto vent=glm::rotate(glm::translate(hoodPose,{x,.064f,-.14f}),std::copysign(.18f,x),vec3(0,1,0));
            add(vent,{},{.16f,.018f,.39f},dark,Metal,ItemMesh::Nose);
            for(int bar=0;bar<3;++bar)add(vent,{0,.014f,-.10f+float(bar)*.087f},{.13f,.018f,.028f},alloy*.49f,Metal,ItemMesh::Panel);
        }
    }
    if(v.model==9&&!lostPart(v,Part::Trunk)){
        for(float x:{-.62f,.62f})add(shell,{x,.95f,1.80f},{.10f,.16f,.12f},bodyColor*.7f,Paint);
        add(shell,{0,1.04f,1.80f},{1.78f,.06f,.30f},{.05f,.055f,.06f},Paint);
        for(float x:{-.94f,.94f})add(shell,{x,.30f,0},{.08f,.10f,2.40f},{.05f,.055f,.06f},Paint);
    }
    if(v.payload>0){
        // Visible cargo: crates on the truck bed, a loaded roof box on everything else.
        const float load=v.payload/std::max(1.f,spec.payloadMax);
        const vec3 crate(.42f,.27f,.13f);
        if(v.model==2){
            for(float x:{-.44f,.44f})add(shell,{x,1.64f,1.30f},{.82f,.44f,.96f},crate,Paint);
            if(load>.75f)add(shell,{0,2.06f,1.42f},{.96f,.40f,.90f},crate*.86f,Paint);
        }else if(v.model==8){
            for(float x:{-.40f,.40f})add(shell,{x,1.16f,1.25f},{.70f,.42f,.78f},crate,Paint);
            if(load>.75f)add(shell,{0,1.52f,1.30f},{.80f,.32f,.70f},crate*.86f,Paint);
        }else add(shell,{0,1.12f*height+.13f+.11f*load,spec.cabinZ+.12f},{1.22f,.12f+.22f*load,1.50f},{.085f,.095f,.10f},Fabric);
    }
    if(v.police&&!v.burnt){
        // 1.6.1 v4: a proper strobe. Four segments flash in a double-pulse pattern (red side,
        // then blue side, with the white centre on the off beat); each car has its own phase.
        const vec3 at=vec3(rootPose[3]);
        const float offset=std::fmod(std::abs(at.x*.37f+at.z*.23f),1.f);
        const bool on=wanted.stars>0;
        const float cycle=std::fmod(sceneAge*2.6f+offset,1.f);
        auto pulse=[&](float start){const float u=cycle-start;return (u>=0&&u<.09f)||(u>=.14f&&u<.23f);};
        const bool red=on&&pulse(0.f),blue=on&&pulse(.5f),white=on&&(pulse(.27f)||pulse(.77f));
        const float top=1.12f*height+.14f;
        add(shell,{-.62f,top,spec.cabinZ},{.36f,.15f,.21f},red?vec3(5.5f,.05f,.03f):vec3(.34f,.045f,.04f),Lamp);
        add(shell,{-.22f,top,spec.cabinZ},{.36f,.15f,.21f},red||white?vec3(3.8f,.18f,.12f)*(white?vec3(1,8,10)*.4f:vec3(1)):vec3(.30f,.05f,.05f),Lamp);
        add(shell,{.22f,top,spec.cabinZ},{.36f,.15f,.21f},blue||white?vec3(.10f,.30f,4.2f)*(white?vec3(10,4,1)*.4f:vec3(1)):vec3(.05f,.06f,.30f),Lamp);
        add(shell,{.62f,top,spec.cabinZ},{.36f,.15f,.21f},blue?vec3(.04f,.30f,6.f):vec3(.045f,.06f,.34f),Lamp);
        if(red||blue){
            // A soft halo around the lit side (reads as glow through the bloom).
            add(shell,{red?-.45f:.45f,top+.02f,spec.cabinZ},{.95f,.30f,.55f},red?vec3(1.3f,.02f,.015f):vec3(.015f,.08f,1.5f),Lamp);
            // Grille flashers.
            add(shell,{red?-.40f:.40f,.62f,-2.16f},{.26f,.08f,.04f},red?vec3(4,.05f,.03f):vec3(.04f,.25f,4.5f),Lamp);
        }
    }
    if(!lostPart(v,Part::Trunk))addPiece(Part::Trunk,bodyColor,Paint,ItemMesh::Tail);
    else if(!style.cargoBed)add(shell,{0,style.belt-.098f,1.59f-.13f*rearDent},{1.55f,.042f,.87f},dark,Metal,ItemMesh::Panel);
    for(const bool front:{true,false}){
        const float sign=front?-1.f:1.f;
        const Part bumper=front?Part::FrontBumper:Part::RearBumper;
        const auto piece=bodyPiece(v,bumper);
        const auto mount=piecePose(shell,piece);
        if(!lostPart(v,bumper)){
            add(mount,{},piece.size,bodyColor*.83f,Paint,front?ItemMesh::Nose:ItemMesh::Tail);
            const vec3 grille(front&&v.model==5?.19f:.064f);
            add(mount,{0,.005f,sign*.122f},{piece.size.x*(front?.56f:.60f),.088f,.031f},grille,Metal,ItemMesh::Panel);
            if(!v.burnt){
                add(mount,{0,.009f,sign*.146f},{.30f,.082f,.022f},{.77f,.75f,.64f},Paint,ItemMesh::Panel);
                add(mount,{0,.009f,sign*.158f},{.22f,.024f,.006f},dark,Metal);
                if(front&&(v.model==2||v.model==5||v.model==6))
                    for(int i=-2;i<=2;++i)add(mount,{float(i)*.122f,.012f,sign*.145f},{.025f,.085f,.009f},alloy,Metal);
            }
        }else add(shell,{0,piece.center.y,piece.center.z*.92f},{1.32f,.13f,.13f},alloy*.47f,Metal,ItemMesh::Panel);
        for(const bool left:{true,false}){
            const Part lampPart=front?(left?Part::FrontLeftLamp:Part::FrontRightLamp):(left?Part::RearLeftLamp:Part::RearRightLamp);
            const auto lamp=bodyPiece(v,lampPart);
            const auto lampPose=piecePose(shell,lamp);
            vec3 light=front?vec3(1.05f,.91f,.69f):vec3(.79f,.030f,.020f);
            if(!front&&driver&&driver->state!=DriverState::Cruise&&v.speed>driver->desired+.1f)light*=2.5f;
            if(!front&&driver&&driver->next!=driver->direction&&driver->state==DriverState::Turning&&
               std::fmod(sceneAge,.72f)<.36f&&(!left==((driver->next-driver->direction+4)%4==1)))light={2.4f,.75f,.05f};
            add(lampPose,{},lamp.size*vec3(1.12f,1.17f,1.f),dark,Metal,ItemMesh::Panel);
            if(!v.burnt&&!lostPart(v,lampPart)){
                add(lampPose,{0,0,sign*.047f},lamp.size*vec3(.90f,.75f,.45f),light,Lamp,ItemMesh::Panel);
                add(lampPose,{(left?-1.f:1.f)*lamp.size.x*.33f,0,sign*.056f},
                    {lamp.size.x*.14f,lamp.size.y*.56f,.039f},front?vec3(.69f,.25f,.055f):light*.62f,Lamp,ItemMesh::Panel);
            }
        }
    }
    if(!v.burnt&&v.model!=2&&v.model!=6){
        const auto bumper=bodyPiece(v,Part::RearBumper);
        for(float x:{-.63f,.63f})add(shell,{x,.32f,bumper.center.z-.085f},{.13f,.070f,.28f},alloy*.52f,Metal,ItemMesh::Panel);
    }
    for(std::size_t i=0;i<4;++i){
        const Part part=wheelPart(i);
        const auto wheel=bodyPiece(v,part);
        const auto w=piecePose(c,wheel);
        if(lostPart(v,part)){
            add(w,{},{.22f,.255f,.255f},v.burnt?charred:alloy*.55f,Metal,ItemMesh::Tyre);
            continue;
        }
        if(flatTyre(v,i)){
            // Keep the rim and show torn, compressed rubber against the road.
            add(w,{},wheel.size*vec3(.82f,.77f,.77f),{.025f,.028f,.030f},Rubber,ItemMesh::Tyre);
            add(c,{wheel.center.x,wheel.center.y-wheel.size.y*.39f,wheel.center.z},
                {wheel.size.x*.95f,.051f,wheel.size.z*.51f},dark,Rubber,ItemMesh::Panel);
        }else add(w,{},wheel.size,{.038f,.042f,.045f},Rubber,ItemMesh::Tyre);
        const float side=std::copysign(1.f,wheel.center.x),face=side*wheel.size.x*.502f;
        add(w,{face,0,0},{.023f,wheel.size.y*.66f,wheel.size.z*.66f},alloy*.77f,Metal,ItemMesh::Tyre);
        add(w,{face+side*.012f,0,0},{.015f,wheel.size.y*.49f,wheel.size.z*.49f},dark,Metal,ItemMesh::Tyre);
        if(v.model==0||v.model==5||v.model==9)
            for(int spoke=0;spoke<3;++spoke){
                const auto rim=glm::rotate(w,float(spoke)*PI/3,vec3(1,0,0));
                add(rim,{face+side*.018f,0,0},{.013f,wheel.size.y*.52f,.028f},alloy,Metal,ItemMesh::Panel);
            }
        add(w,{face+side*.020f,0,0},{.025f,.115f,.115f},alloy,Metal,ItemMesh::Tyre);
    }
    };
    renderCar(root(car),ecs.get<Vehicle>(car),true,0);
    for(size_t i=0;i<parked.size();++i){
        const auto& entry=parked[i];
        const auto& t=entry.pose;
        if(glm::distance(t.p,focus().p)>200.f)continue;
        auto pose=glm::rotate(glm::translate(mat4(1),interpolated(t,a)),-angleMix(t.oldYaw,t.yaw,a),vec3(0,1,0));
        renderCar(pose,entry.vehicle,glm::distance(t.p,focus().p)<38.f,int(i)+1);
    }
    for(const auto& driver:drivers){
        if(!driver.active)continue;
        const auto& t=driver.pose;
        const float distance=glm::distance(t.p,focus().p);
        if(distance>165.f)continue;
        auto pose=glm::rotate(glm::translate(mat4(1),interpolated(t,a)),-angleMix(t.oldYaw,t.yaw,a),vec3(0,1,0));
        renderCar(pose,driver.vehicle,distance<38.f,-1,&driver);
    }
    for(const auto& cop:cops){
        if(!cop.active)continue;
        const auto& t=cop.pose;
        const float distance=glm::distance(t.p,focus().p);
        if(distance>190.f)continue;
        auto pose=glm::rotate(glm::translate(mat4(1),interpolated(t,a)),-angleMix(t.oldYaw,t.yaw,a),vec3(0,1,0));
        renderCar(pose,cop.vehicle,distance<38.f,-1);
    }
    for(const auto& prop:props)
        if(prop.active&&glm::distance(prop.p,focus().p)<170.f)appendProp(out,prop,a);
    if(scenario==Scenario::City||scenario==Scenario::Pursuit){
        const vec3 focusPos=focus().p;
        const vec3 center(std::round(focusPos.x/TILE)*TILE,0,std::round(focusPos.z/TILE)*TILE);
        for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x){
            const vec3 junction=center+vec3(float(x)*TILE,0,float(z)*TILE);
            if(glm::distance(focusPos,junction)>102.f)continue;
            if(biomeAt(junction)!=Biome::City||coastAt(junction)!=Coast::Land)continue;   // 1.6.1 v4: no lights in the woods
            for(vec3 direction:{vec3(1,0,0),vec3(0,0,1)}){
                const bool green=signalAllows(junction,direction,sceneAge);
                const vec3 right(-direction.z,0,direction.x);
                for(float side:{-1.f,1.f}){
                    const vec3 f=direction*side;
                    const vec3 pole=junction-f*7.8f+right*(side*6.65f);
                    add(mat4(1),pole+vec3(0,1.50f,0),{.10f,3.f,.10f},{.12f,.15f,.14f},Metal);
                    add(mat4(1),pole+vec3(0,2.95f,0),{.27f,.43f,.27f},{.052f,.065f,.07f},Metal);
                    for(int light=0;light<2;++light){
                        const bool lit=green==(light==1);
                        const vec3 at=pole-f*.15f+vec3(0,3.05f-.20f*float(light),0);
                        add(mat4(1),at,{.12f,.13f,.12f},lit?(green?vec3(.07f,2.25f,.32f):vec3(2.65f,.055f,.025f)):vec3(.085f,.10f,.09f),lit?Lamp:Paint);
                    }
                }
            }
        }
    }
    // 1.6.1 v4: a more detailed person. Pelvis, belly, chest and neck; a head with hair, ears
    // and nose; hands with a thumb; shoes with pale soles; a jacket open over a shirt, jeans with
    // cuffs. Walk and run blend by speed (longer stride, higher knees and pumping arms when
    // running), the body banks into turns, breathes when standing, tucks in the air and
    // squashes on landing; the punch winds up with a twist of the torso.
    struct Look{vec3 coat,shirt,pants,shoes,hair,skin;int hairStyle=0;};
    auto renderPed=[&](mat4 m,const Ped& p,const Look& look,float time){
        vec3 coat=look.coat,denim=look.pants,shirt=look.shirt;
        // 1.6.1 v2: police officers wear a dark blue uniform and a peaked cap.
        if(p.officer){coat=vec3(.030f,.045f,.105f);denim=vec3(.022f,.026f,.050f);shirt=vec3(.06f,.09f,.17f);}
        const vec3 skin=look.skin,shoe=look.shoes,sole(.62f,.61f,.57f);
        // 1.6.1 v3: kneeling (surrender) lowers the whole body onto the knees.
        const float kneel=glm::smoothstep(0.f,1.f,p.surrender);
        const float air=glm::smoothstep(.05f,.25f,p.airTime)*(1-kneel);
        const float squash=.16f*std::sin(PI*std::min(1.f,p.landing))*(1-kneel);
        m=glm::translate(m,{0,-.36f*kneel-squash*.55f,0});
        m=glm::scale(m,vec3(1,1-.35f*p.crouch*(1-kneel),1));
        const float run=glm::smoothstep(.62f,.95f,p.gait);
        const float idle=1.f-glm::smoothstep(.02f,.15f,p.gait);
        const float breath=std::sin(time*2.2f)*idle;
        const float bob=(.012f+(.049f+.03f*run)*std::abs(std::sin(p.phase)))*p.gait;
        // Leaning into turns while moving.
        const float turnBank=std::clamp(-p.turnRate*.055f*p.gait,-.20f,.20f);
        // The punch: wind up (arm back, shoulders turn away), strike (twist through), recover.
        const float u=1.f-p.punch;
        const float strike=p.punch<=0.f?0.f:u<.20f?-.55f*glm::smoothstep(0.f,.20f,u):
                           u<.42f?glm::mix(-.55f,1.f,glm::smoothstep(.20f,.42f,u)):1.f-glm::smoothstep(.42f,1.f,u);
        const float twist=-.38f*strike;
        const float shoveLean=p.shove>0.f?.26f*std::sin((1.f-p.shove)*PI):0.f;
        // Pelvis with belt.
        auto hips=glm::rotate(glm::translate(m,{0,.87f+bob,0}),turnBank*.4f,vec3(0,0,1));
        add(hips,{},{.37f,.22f,.23f},denim,Fabric);
        add(hips,{0,.105f,0},{.38f,.05f,.24f},{.05f,.035f,.025f},Rubber);
        add(hips,{0,.105f,-.122f},{.07f,.045f,.01f},{.55f,.50f,.35f},Metal);   // buckle
        auto torso=glm::rotate(glm::translate(m,{0,.94f+bob,0}),p.lean+shoveLean+.12f*std::max(0.f,strike)+.10f*air,vec3(1,0,0));
        torso=glm::rotate(torso,p.bank+turnBank,vec3(0,0,1));
        torso=glm::rotate(torso,twist,vec3(0,1,0));
        // Belly and chest (the chest rises a little with each breath).
        add(torso,{0,.09f,0},{.36f,.20f,.23f},shirt,Fabric);
        auto chest=glm::translate(torso,{0,.20f+.006f*breath,0});
        add(chest,{0,.15f,0},{.43f,.32f,.27f},coat,Fabric);
        add(chest,{0,.14f,-.137f},{.13f,.30f,.012f},shirt,Fabric);              // shirt in the open jacket
        add(torso,{0,.07f,-.118f},{.40f,.18f,.012f},coat*.85f,Fabric);          // jacket hem
        add(chest,{0,.31f,0},{.26f,.06f,.24f},coat*.80f,Fabric);                // collar
        // Neck and head.
        auto head=glm::rotate(glm::translate(chest,{0,.34f,0}),-.06f*p.lean+.05f*air,vec3(1,0,0));
        add(head,{0,.04f,0},{.12f,.09f,.12f},skin,Skin);
        add(head,{0,.19f,0},{.205f,.235f,.215f},skin,Skin);
        add(head,{0,.18f,-.112f},{.035f,.05f,.03f},skin*.92f,Skin);             // nose
        for(float e:{-1.f,1.f})add(head,{e*.106f,.18f,0},{.02f,.06f,.04f},skin*.9f,Skin);   // ears
        for(float e:{-1.f,1.f})add(head,{e*.045f,.205f,-.108f},{.035f,.018f,.008f},{.03f,.03f,.035f},Paint);   // eyes
        if(p.officer){
            add(head,{0,.325f,0},{.25f,.07f,.26f},{.025f,.035f,.08f},Fabric);
            add(head,{0,.30f,-.15f},{.23f,.025f,.10f},{.012f,.012f,.015f},Rubber);
            add(chest,{-.09f,.18f,-.14f},{.07f,.06f,.02f},{.80f,.66f,.20f},Metal);   // badge
            add(hips,{0,.105f,0},{.45f,.06f,.29f},{.015f,.015f,.018f},Rubber);       // duty belt
        }else{
            const vec3 hair=look.hair;
            add(head,{0,.315f,.01f},{.215f,.05f,.225f},hair,Fabric);              // top
            add(head,{0,.24f,.105f},{.215f,.17f,.03f},hair,Fabric);               // back
            for(float e:{-1.f,1.f})add(head,{e*.104f,.26f,.03f},{.02f,.09f,.16f},hair,Fabric);
            if(look.hairStyle==1){
                add(head,{0,.27f,-.10f},{.20f,.05f,.03f},hair,Fabric);            // fringe
                add(head,{0,.12f,.12f},{.17f,.20f,.04f},hair,Fabric);             // long at the back
            }else if(look.hairStyle==2)add(head,{0,.30f,.13f},{.09f,.09f,.08f},hair,Fabric);   // bun
        }
        for(int s:{-1,1}){
            float side=float(s),phase=p.phase+(s>0?0.f:PI),wave=std::sin(phase);
            // Two-bone sagittal IK: keep the ankle down during stance and lift it on the swing.
            // Running lifts the knees higher and lengthens the stride.
            const float hip=.83f+bob*.48f, thigh=.43f, calf=.42f;
            float ankleY=.073f+std::max(0.f,-wave)*(.15f+.17f*run)*p.gait;
            float ankleZ=-std::cos(phase)*(.30f+.17f*run)*p.gait;
            // In the air: knees tucked, one leg a little ahead. Landing: knees bend.
            ankleY=glm::mix(ankleY,.30f+side*.04f,air);ankleZ=glm::mix(ankleZ,side*.10f-.05f,air);
            float down=hip-ankleY-squash*.4f;
            float length=glm::clamp(std::sqrt(down*down+ankleZ*ankleZ),.12f,thigh+calf-.001f);
            float bend=std::acos(glm::clamp((length*length-thigh*thigh-calf*calf)/(2*thigh*calf),-1.f,1.f));
            float hipAngle=std::atan2(-ankleZ,down)+std::atan2(calf*std::sin(bend),thigh+calf*std::cos(bend));
            hipAngle=glm::mix(hipAngle,.05f,kneel);bend=glm::mix(bend,1.57f,kneel);   // thighs down, shins flat behind
            auto leg=glm::rotate(glm::translate(m,{side*.11f,hip,0}),hipAngle,vec3(1,0,0));
            add(leg,{0,-thigh*.5f,0},{.165f,thigh,.175f},denim,Fabric);
            auto shin=glm::rotate(glm::translate(leg,{0,-thigh,0}),-bend,vec3(1,0,0));
            add(shin,{0,-calf*.5f,0},{.13f,calf,.145f},denim,Fabric);
            add(shin,{0,-calf+.03f,0},{.145f,.05f,.16f},denim*.8f,Fabric);       // turned-up cuff
            auto foot=glm::rotate(glm::translate(shin,{0,-calf,0}),bend-hipAngle,vec3(1,0,0));
            add(foot,{0,.005f,-.05f},{.15f,.11f,.27f},shoe,Rubber);
            add(foot,{0,-.06f,-.05f},{.155f,.03f,.28f},sole,Rubber);
            add(foot,{0,.03f,-.17f},{.13f,.05f,.04f},sole*.95f,Rubber);          // toe cap
            // The right hand comes up to the ear while a witness is on the phone.
            const float call=s>0?p.phone:0.f;
            // 1.6.1: both arms thrust forward in a shove; the right arm swings through a punch.
            const float push=p.shove>0.f?std::sin((1.f-p.shove)*PI):0.f;
            const float jab=s>0?std::max(0.f,strike):0.f;
            const float wind=s>0?std::max(0.f,-strike):0.f;
            const float guard=s<0&&p.punch>0.f?.8f:0.f;   // the other hand stays up
            const float reach=std::max(push,jab);
            // 1.6.1 v2: handcuffed, both hands are pulled together behind the back.
            const float cuff=p.cuffed;
            // 1.6.1 v3: hands up when surrendering; a two-handed pistol grip when aiming.
            const float up=p.surrender*(1-cuff),aim=p.aim*(1-up)*(1-cuff);
            const float swing=-wave*(.51f+.35f*run)*p.gait*(1-call);
            float shoulder=(swing+.9f*p.recoil+.55f*call+1.1f*guard-.5f*wind)*(1-reach)+1.42f*reach+air*.55f;
            float spread=side*(.11f+p.recoil*.30f+.04f*air)*(1-reach)-side*.10f*push;
            float elbow=(.24f+.95f*run+p.recoil*.7f+2.05f*call+1.6f*guard+1.2f*wind)*(1-reach)+.08f*reach;
            shoulder=glm::mix(glm::mix(shoulder,2.85f,up),s>0?1.50f:1.30f,aim);
            spread=glm::mix(glm::mix(spread,side*.32f,up),-side*(s>0?.06f:.42f),aim);
            elbow=glm::mix(glm::mix(elbow,.35f,up),s>0?.0f:.25f,aim);
            auto arm=glm::rotate(glm::translate(chest,{side*.265f,.27f+.008f*breath,0}),glm::mix(shoulder,-.46f,cuff),vec3(1,0,0));
            arm=glm::rotate(arm,glm::mix(spread,-side*.16f,cuff),vec3(0,0,1));
            add(arm,{0,-.14f,0},{.135f,.29f,.145f},coat,Fabric);
            auto fore=glm::rotate(glm::translate(arm,{0,-.275f,0}),glm::mix(elbow,.62f,cuff),vec3(1,0,0));
            fore=glm::rotate(fore,-side*.55f*cuff,vec3(0,0,1));
            add(fore,{0,-.10f,0},{.115f,.23f,.125f},coat,Fabric);
            add(fore,{0,-.205f,0},{.125f,.03f,.135f},shirt,Fabric);               // shirt cuff
            // Hand: palm (a fist while punching or shoving) and thumb.
            const float fist=std::max(reach,guard);
            add(fore,{0,-.27f,-.005f},{.085f,.10f-.025f*fist,.11f},skin,Skin);
            add(fore,{-side*.045f,-.25f,-.035f},{.03f,.06f,.035f},skin*.95f,Skin);
            if(s>0&&p.aim>.05f&&cuff<.5f){
                // The pistol: slide and barrel along the forearm, grip under the hand.
                const vec3 black(.018f,.019f,.021f);
                add(fore,{0,-.34f,-.015f},{.05f,.21f,.075f},black,Metal);
                add(fore,{0,-.27f,.055f},{.045f,.06f,.11f},black,Rubber);
            }else if(s>0&&p.officer&&cuff<.5f)
                add(hips,{side*.24f,.0f,.05f},{.07f,.16f,.11f},{.018f,.019f,.021f},Rubber);   // holster
            if(cuff>.6f)add(fore,{0,-.20f,0},{.135f,.035f,.145f},{.55f,.57f,.60f},Metal);   // the cuffs
        }
    };
    // Clothes and hair for a pedestrian, varied by their slot id (same person, same look).
    auto lookFor=[&](vec3 coat,std::uint32_t id){
        std::uint32_t h=id*2654435761u+0x9e3779b9u;h^=h>>15;h*=0x2c1b3c6du;h^=h>>12;
        static const std::array<vec3,6> shirts{{{.75f,.75f,.72f},{.12f,.13f,.16f},{.55f,.13f,.10f},{.80f,.70f,.40f},{.20f,.35f,.55f},{.35f,.40f,.30f}}};
        static const std::array<vec3,5> pants{{{.071f,.096f,.14f},{.05f,.05f,.055f},{.30f,.26f,.19f},{.11f,.15f,.21f},{.20f,.20f,.22f}}};
        static const std::array<vec3,5> hair{{{.035f,.022f,.014f},{.09f,.055f,.028f},{.012f,.012f,.014f},{.40f,.28f,.12f},{.30f,.30f,.30f}}};
        static const std::array<vec3,4> skins{{{.50f,.28f,.16f},{.62f,.40f,.27f},{.30f,.17f,.10f},{.42f,.24f,.14f}}};
        static const std::array<vec3,4> shoes{{{.036f,.043f,.04f},{.70f,.70f,.68f},{.20f,.10f,.05f},{.08f,.09f,.20f}}};
        Look l;
        l.coat=coat;l.shirt=shirts[h%6u];l.pants=pants[(h>>4)%5u];l.hair=hair[(h>>8)%5u];
        l.skin=skins[(h>>12)%4u];l.shoes=shoes[(h>>16)%4u];l.hairStyle=int((h>>20)%3u);
        return l;
    };
    const vec3 playerCoat(.10f,.29f,.25f),denim(.071f,.096f,.14f);
    auto renderFall=[&](const Fall& f,vec3 coat){
        float pose=f.recover<0?0.f:glm::smoothstep(f.faceDown?.12f:.05f,.99f,f.recover);
        f.rig.append(out,a,coat,denim,pose,f.feet,f.yaw+(f.faceDown?0.f:PI),&world);
    };
    if(playerFall)renderFall(*playerFall,playerCoat);
    else if(climb){
        const float u=climbTime/Climb::Duration;
        const vec3 base=interpolated(ecs.get<Transform>(player),a);
        const vec3 front=glm::normalize(vec3(climb->sill.x-climb->approach.x,0,climb->sill.z-climb->approach.z));
        const vec3 side(-front.z,0,front.x),skin(.50f,.28f,.16f);
        const float tuck=glm::smoothstep(.27f,.66f,u);
        const float settle=glm::smoothstep(.78f,1.f,u);
        const float folding=climb->ontoRoof?tuck*(1.f-settle):tuck;
        const vec3 hips=base+vec3(0,.86f-.46f*folding-(climb->ontoRoof?0.f:.25f*settle),0);
        const vec3 neck=hips+front*(.36f*folding)+vec3(0,.53f-.24f*folding,0);
        auto limb=[&](vec3 from,vec3 to,float thick,vec3 color,Surface material){
            const vec3 d=to-from;
            const float length=glm::length(d);
            if(length<.001f)return;
            const vec3 y=d/length;
            const vec3 x=glm::normalize(glm::cross(y,std::abs(y.y)>.90f?vec3(0,0,1):vec3(0,1,0)));
            const mat4 frame(vec4(x,0),vec4(y,0),vec4(glm::cross(x,y),0),vec4((from+to)*.5f,1));
            add(frame,{},{thick,length+.035f,thick},color,material);
        };
        limb(hips,neck,.38f,playerCoat,Fabric);
        add(glm::translate(mat4(1),neck+vec3(0,.12f,0)),{},{.22f,.25f,.22f},skin,Skin);
        for(float sign:{-1.f,1.f}){
            const vec3 shoulder=neck+side*(sign*.23f)-vec3(0,.09f,0);
            const float reach=glm::smoothstep(.20f,.39f,u)*(1.f-settle);
            const vec3 anchor=sign>0?climb->handle:climb->rail;
            const vec3 reachDelta=anchor-shoulder;
            const vec3 reachable=shoulder+reachDelta*std::min(1.f,.59f/std::max(.001f,glm::length(reachDelta)));
            const vec3 hand=glm::mix(shoulder-vec3(0,.51f,0)+front*.13f,reachable,reach);
            const vec3 elbow=glm::mix(shoulder,hand,.54f)+side*(sign*.11f)-vec3(0,.11f,0);
            limb(shoulder,elbow,.14f,playerCoat,Fabric);limb(elbow,hand,.12f,playerCoat,Fabric);
            add(glm::translate(mat4(1),hand),{},{.12f,.11f,.11f},skin,Skin);
            const float stride=(1-tuck)*std::sin(u*35.f)*.14f*sign;
            const vec3 foot=base+side*(sign*.13f)+front*(stride+.22f*tuck*sign)+vec3(0,.06f,0);
            const vec3 knee=glm::mix(hips+side*(sign*.12f),foot,.5f)+front*(.16f+.16f*tuck);
            limb(hips+side*(sign*.12f),knee,.17f,denim,Fabric);limb(knee,foot,.13f,denim,Fabric);
            add(glm::translate(mat4(1),foot),{},{.16f,.12f,.22f},{.036f,.043f,.04f},Rubber);
        }
    }
    else if(!driving()){
        const auto& p=ecs.get<Ped>(player);
        auto pose=root(player);
        if(p.swimming){
            // 1.6.1 v4: an exhausted swimmer goes under, more upright and struggling.
            const float tired=glm::smoothstep(.0f,.25f,1.f-p.breath)*(p.breath<=0.f?1.f:.3f);
            pose=glm::rotate(glm::translate(pose,{0,.65f,0}),-1.10f*(1.f-.55f*tired),vec3(1,0,0));
        }
        Look me;
        me.coat=playerCoat;me.shirt={.78f,.78f,.74f};me.pants=denim;me.shoes={.04f,.045f,.05f};
        me.hair={.035f,.022f,.014f};me.skin={.50f,.28f,.16f};me.hairStyle=1;
        renderPed(pose,p,me,sceneAge);
    }
    for(size_t i=0;i<Crowd::Capacity;++i){
        const auto& w=crowd.walkers()[i];
        if(!w.active||w.riding)continue;
        const vec3 coat=w.officer?vec3(.030f,.045f,.105f):w.coat;
        if(falls[i]){renderFall(*falls[i],coat);continue;}
        vec3 feet=glm::mix(w.prev,w.p,a);
        auto m=glm::rotate(glm::translate(mat4(1),feet),-angleMix(w.oldYaw,w.yaw,a),vec3(0,1,0));
        if(glm::distance(feet,focus().p)>75.f){
            add(m,{0,.71f,0},{.33f,1.39f,.23f},coat,Fabric);
            add(m,{0,1.53f,0},{.22f,.25f,.22f},{.50f,.28f,.16f},Skin);
        }else{
            Ped pose;pose.phase=w.phase;pose.gait=w.gait;pose.recoil=w.brace;
            pose.turnRate=std::remainder(w.yaw-w.oldYaw,2*PI)*120.f;
            const bool cower=w.reaction==PedReaction::Cower;
            pose.crouch=w.brace*(cower?.78f:.31f);pose.lean=w.brace*(cower?.42f:.18f);pose.phone=w.phone;
            pose.punch=w.punch;pose.officer=w.officer;
            if(w.officer)pose.aim=glm::smoothstep(0.f,1.f,officers[i].aim);
            renderPed(m,pose,lookFor(w.coat,w.id+std::uint32_t(i)*7u),sceneAge+float(i)*.37f);
        }
    }

    // 1.6.1 v3: muzzle flashes and tracers.
    for(const auto& s:shots){
        if(s.age<.07f){
            const float k=1.f-s.age/.07f;
            add(glm::translate(mat4(1),s.from),{},vec3(.16f+.14f*k),{6.f*k+1.f,4.2f*k+.6f,1.2f*k},Lamp);
        }
        if(s.age<.09f){
            const vec3 d=s.to-s.from;
            const float length=glm::length(d);
            if(length<.1f)continue;
            const vec3 y=d/length;
            const vec3 x=glm::normalize(glm::cross(y,std::abs(y.y)>.9f?vec3(1,0,0):vec3(0,1,0)));
            const float fade=1.f-s.age/.09f;
            const mat4 frame(vec4(x,0),vec4(y,0),vec4(glm::cross(x,y),0),vec4((s.from+s.to)*.5f,1));
            add(frame,{},{.022f,length,.022f},vec3(4.5f,3.6f,1.6f)*fade,Lamp);
        }
    }
    for(const auto& d:debris)if(d.age<d.life){
        auto spin=glm::rotate(glm::translate(mat4(1),glm::mix(d.prev,d.p,a)),d.age*d.spin,glm::normalize(vec3(1,2,3)));
        add(spin,{},d.size*glm::clamp((d.life-d.age)*5,0.f,1.f),d.color,d.material);
    }
    for(const auto& shard:shards)if(shard.age<shard.life){
        const auto m=glm::rotate(glm::translate(mat4(1),glm::mix(shard.prev,shard.p,a)),shard.angle,shard.axis);
        const float scale=shard.size*std::clamp((shard.life-shard.age)*8.f,0.f,1.f);
        add(m,{},vec3(scale,scale*.73f,.013f),{.44f,.76f,.86f},GlassChip);
    }
    for(const auto& panel:panels)if(panel.active){
        const auto m=glm::translate(mat4(1),glm::mix(panel.prev,panel.p,a))*
            glm::mat4_cast(glm::slerp(panel.previousOrientation,panel.orientation,a));
        const bool tyre=isWheelPiece(panel.part);
        const bool front=panel.part==Part::Hood||panel.part==Part::FrontLeftFender||panel.part==Part::FrontRightFender||panel.part==Part::FrontBumper;
        const auto mesh=tyre?ItemMesh::Tyre:front?ItemMesh::Nose:panel.part==Part::Trunk||panel.part==Part::RearBumper?ItemMesh::Tail:ItemMesh::Panel;
        add(m,{},panel.size,panel.color,panel.material,mesh);
        if(tyre)for(float side:{-1.f,1.f})
            add(m,{side*panel.size.x*.503f,0,0},{.026f,panel.size.y*.62f,panel.size.z*.62f},
                {.28f,.31f,.34f},Metal,ItemMesh::Tyre);
    }
    return out;
}
}
