#include "npc.hpp"
#include "sim.hpp"
#include <lukasx/scene.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <queue>
#include <stdexcept>

using namespace ax;
namespace {
void require(bool yes,const char* why){if(!yes)throw std::runtime_error(why);}
}
int main(){
    try {
        World world;
        Crowd crowd(world);
        const auto& nav=crowd.navigation();
        const auto& nodes=nav.nodes();
        int start=nav.nearest({9.f,0,8.7f}),end=nav.nearest({206.f,0,-227.f});
        auto route=nav.path(start,end);
        require(route.size()>8&&route.front()==start&&route.back()==end,"cross-block A* route missing");
        require(nav.path(-1,end).empty(),"bad node ID accepted");
        float length=0;
        for(std::size_t i=1;i<route.size();++i){
            const auto& a=nodes[route[i-1]];const auto& b=nodes[route[i]];
            require(std::find(a.links.begin(),a.links.begin()+a.count,route[i])!=a.links.begin()+a.count,"route used nonexistent edge");
            length+=glm::distance(a.p,b.p);
            for(int j=0;j<=48;++j) {
                auto p=glm::mix(a.p,b.p,float(j)/48.f);p.y=world.ground(p);
                require(!world.blocked(p,{.31f,.31f},0,1.70f),"route walks through a collider");
            }
        }
        // Independently check shortest distance with Dijkstra's zero-heuristic search.
        using Entry=std::pair<float,int>;
        std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> heap;
        std::vector<float> dist(nodes.size(),std::numeric_limits<float>::infinity());
        dist[start]=0;heap.emplace(0.f,start);
        while(!heap.empty()){
            auto entry=heap.top();heap.pop();auto& a=nodes[entry.second];
            if(entry.first>dist[entry.second])continue;
            if(entry.second==end)break;
            for(int i=0;i<a.count;++i){
                int to=a.links[i];float d=entry.first+glm::distance(a.p,nodes[to].p);
                if(d<dist[to]){dist[to]=d;heap.emplace(d,to);}
            }
        }
        require(std::abs(length-dist[end])<.03f,"A* selected a nonoptimal route");
        const auto slot=crowd.stageWalker({4.6f,0,-44.f},0);
        const auto miss=crowd.stageWalker({6.0f,0,-44.f},0);
        require(slot<Crowd::Capacity&&miss<Crowd::Capacity,"could not place road walkers");
        auto hits=crowd.sweep({4.6f,0,-36.f},{4.6f,0,-50.f},0,{.96f,2.15f},{0,0,-40.f});
        require(hits.size()==1&&hits.front().slot==slot,"swept car missed the target or hit walker outside the rounded footprint");
        require(hits[0].closing>37.f&&hits[0].normal.z<-.98f&&hits[0].fraction>.3f&&hits[0].fraction<.5f,"invalid impact normal or time");
        require(hits[0].contact.y-hits[0].feet.y>.38f&&hits[0].contact.y-hits[0].feet.y<.50f,
                "sport bumper hit was not delivered to the lower leg");
        require(crowd.sweep({4.6f,-2.f,-36.f},{4.6f,0,-52.f},0,{.96f,.75f},{0,0,-40.f},0,1,.2f).empty(),
                "nonoverlapping vertical and lateral sweep intervals reported a hit");
        crowd.knockDown(slot);
        require(crowd.sweep({4.6f,0,-36.f},{4.6f,0,-50.f},0,{.96f,2.15f},{0,0,-40.f}).empty(),"downed walker hit again");
        crowd.recover(slot,{9.55f,.14f,24.f},.7f);
        require(!crowd.walkers()[slot].down&&crowd.walkers()[slot].prev==crowd.walkers()[slot].p,"recovered walker interpolates through world");
        crowd.tick(world,{0,0,0},{0,0,0},{0,0,0},1.f/120.f);
        const auto live=std::count_if(crowd.walkers().begin(),crowd.walkers().end(),[](const Walker& w){return w.active;});
        require(live>=44&&live<=Crowd::Capacity,"sidewalk population failed to fill its fixed pool");
        auto original=crowd.walkers();
        for(int i=0;i<240;++i)crowd.tick(world,{0,0,0},{0,0,0},{0,0,0},1.f/120.f);
        int moved=0;
        for(std::size_t i=0;i<Crowd::Capacity;++i){
            const auto& w=crowd.walkers()[i];const auto& prev=original[i];
            if(w.active&&prev.active&&glm::distance(w.p,prev.p)>.5f)++moved;
        }
        require(moved>=32,"walking pool never advanced along navigation");
        Crowd timed(world);
        const auto crossing=timed.stageWalker({3.1f,0,-44.f},PI*.5f);
        timed.tick(world,{0,0,0},{0,0,0},{},.65f);
        const vec3 bumper(4.6f,0,-44.f);
        const auto early=timed.sweep(bumper,bumper,0,{.96f,2.15f},{},0,.10f);
        const auto late=timed.sweep(bumper,bumper,0,{.96f,2.15f},{},.1f,1.f);
        require(std::none_of(early.begin(),early.end(),[&](auto& h){return h.slot==crossing;})&&
                std::any_of(late.begin(),late.end(),[&](auto& h){return h.slot==crossing&&h.closing<1.25f;}),
                "slow crossing was lost or registered in the wrong vehicle substep");
        Crowd headOn(world);
        const auto left=headOn.stageWalker({4.6f,0,-32.f},0);
        const auto right=headOn.stageWalker({4.6f,0,-35.f},PI);
        for(int k=0;k<310;++k){
            headOn.tick(world,{0,0,0},{0,0,0},{},STEP);
            const auto& people=headOn.walkers();
            const float gap=glm::distance(people[left].p,people[right].p);
            if(gap<.619f){
                std::cerr<<"Crowd contact at tick "<<k<<", gap "<<gap<<" m, positions "
                         <<people[left].p.z<<" / "<<people[right].p.z<<", slots "<<left<<" / "<<right<<'\n';
                require(false,"pedestrian capsules passed through each other");
            }
        }
        Crowd wreck(world);
        const auto walker=wreck.stageWalker({4.6f,0,-36.6f},0);
        const TrafficBody obstacle{{4.6f,0,-40.f},0};
        for(int k=0;k<240;++k){
            wreck.tick(world,{0,0,0},obstacle.p,{},STEP,&obstacle,1);
            require(!carBlocksCapsule(obstacle,wreck.walkers()[walker].p,.31f,1.70f),
                    "NPC walked through a stationary wreck");
        }
        // A normal (unstaged) civilian first exposed inside the next physics tick must be
        // hit by the bumper before a voluntary dive can take ownership of their pose.
        Game impact;
        for(float speed:{2.8f,10.f,33.f,-24.f}){
            impact.resetScenario(Scenario::Runover);
            impact.crowd.clear();
            auto& pose=impact.ecs.get<Transform>(impact.car);
            pose.p=pose.prev={4.6f,0,-40.35f};
            auto& testCar=impact.ecs.get<Vehicle>(impact.car);
            testCar.speed=speed;
            testCar.gear=speed<0.f?-1:1;
            const float direction=std::copysign(1.f,speed);
            const auto target=impact.crowd.spawnAt({4.6f,0,pose.p.z-direction*2.62f},0);
            Input gas;gas.throttle=direction;
            for(int k=0;k<25&&impact.telemetry.runovers==0;++k)impact.tick(gas);
            const auto& fall=impact.falls[target];
            require(impact.telemetry.runovers==1&&fall&&impact.crowd.walkers()[target].down&&!fall->dive,
                    "moving car failed to trigger collision ragdoll on normal civilian");
            require(fall->rig.velocity().z*direction<-.40f,"pedestrian momentum did not follow the strike");
        }

        // An occluded car with the same approach must not make the civilian flee or dive.
        Scene testScene;
        testScene.objects.push_back({"Divisoria",{4.6f,1.f,-43.f},{5.f,2.f,.16f}});
        World occluded;
        occluded.setScene(testScene);
        Crowd sheltered(occluded);
        const auto watcher=sheltered.spawnAt({4.6f,0,-45.f},0);
        const TrafficBody moving{{4.6f,0,-34.5f},0,.96f,1.35f,{0,0,-20.f}};
        for(int k=0;k<54;++k)sheltered.tick(occluded,moving.p,moving.p,moving.velocity,STEP,&moving,1);
        std::size_t diveSlot=0;vec3 direction{};
        require(!sheltered.takeDive(diveSlot,direction)&&sheltered.walkers()[watcher].reaction!=PedReaction::Flee,
                "pedestrian anticipated a car through a solid wall");
        std::cout<<"Sidewalk routing, pedestrian pool, and car sweep passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
