// 1.6.1 v4: un-flipping, ragdoll limits and rest, the boat sinking far out, drowning, the
// police escalation (roadblock, search), trees and the mountain terrain.
// Run with a section name (unflip, limits, sink, drown, police, trees, terrain) or none for all.
#include "sim.hpp"
#include "terrain.hpp"
#include "water.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace ax;

namespace {
void check(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
bool want(int argc,char** argv,const char* name){return argc<2||std::strcmp(argv[1],name)==0;}

void unflip(Game& game){
    game.resetScenario(Scenario::Unflip);
    auto& v=game.ecs.get<Vehicle>(game.car);auto& t=game.ecs.get<Transform>(game.car);
    check(overturned(v),"the un-flip scene does not start on the roof");
    // Nothing happens by itself, and the button does nothing before the car has been stuck 2.5 s.
    float previous=v.roll,biggestStep=0;
    for(int i=0;i<int(2.0f*120);++i){Input in{};in.unflip=true;game.tick(in);}
    check(overturned(v)&&!v.righting,"the car was righted before being stuck for 2.5 s");
    for(int i=0;i<int(1.0f*120);++i)game.tick({});
    check(v.stuckTimer>=UnflipDelay,"the stuck timer did not reach the hint delay");
    // Hold G / B: a smooth push back onto the wheels.
    previous=v.roll;
    bool done=false;
    for(int i=0;i<int(4.f*120)&&!done;++i){
        Input in{};in.unflip=true;game.tick(in);
        biggestStep=std::max(biggestStep,std::abs(std::remainder(v.roll-previous,2*PI)));previous=v.roll;
        done=!overturned(v)&&!v.righting&&std::abs(v.roll)<.05f;
    }
    check(done,"holding un-flip did not put the car back on its wheels");
    check(game.telemetry.assistedRecoveries==1,"the assisted recovery was not counted");
    check(biggestStep<.06f,"the righting snapped instead of easing");
    check(std::abs(t.p.y-game.world.ground(t.p))<.25f,"the righted car is not on the ground");
    check(std::abs(v.speed)<.5f,"the righted car shot off");
    // Rocking with steer while stopped still works on its own.
    game.resetScenario(Scenario::Unflip);
    done=false;
    for(int i=0;i<int(6.f*120)&&!done;++i){
        Input in{};in.steer=std::fmod(game.sceneAge,.8f)<.4f?1.f:-1.f;game.tick(in);
        done=!overturned(v)&&!v.righting;
    }
    check(done,"rocking with the steering did not un-flip the car");
    check(game.telemetry.assistedRecoveries==0,"rocking was counted as an assisted recovery");
    // The driver can still climb out of an overturned car.
    game.resetScenario(Scenario::Unflip);
    for(int i=0;i<60;++i)game.tick({});
    Input out{};out.interact=true;game.tick(out);
    for(int i=0;i<int(2.f*120);++i)game.tick({});
    check(!game.driving(),"the driver could not get out of the overturned car");
    const auto& p=game.ecs.get<Transform>(game.player);
    check(!game.world.capsuleBlocked(p.p,.3f,1.7f),"the driver got out inside something");
}

void limits(Game& game){
    game.resetScenario(Scenario::Tumble);
    float worst=0,restEnergy=0;int falls=0,rested=0;float highest=0;
    for(int i=0;i<int(14.f*120);++i){
        Input in{};in.throttle=game.sceneAge<2.f?.5f:0.f;in.brake=game.sceneAge>2.f;game.tick(in);
        int n=0,r=0;
        for(auto& f:game.falls){
            if(!f)continue;++n;
            // A surviving NPC can begin the get-up blend on the same tick the solver sleeps.
            if(f->rig.resting()){++r;restEnergy=std::max(restEnergy,f->rig.kineticEnergy());}
            if(f->recover>=0)continue;
            worst=std::max(worst,f->rig.worstLimitError());
            highest=std::max(highest,f->rig.pelvis().y);
            // No limb under the ground.
            for(int b=0;b<Ragdoll::boneCount;++b){
                const vec3 q=f->rig.bonePosition(b);
                check(q.y>game.world.ground(q)-.05f,"a ragdoll limb went through the ground");
            }
        }
        falls=std::max(falls,n);rested=std::max(rested,r);
    }
    check(falls==3,"the three people were not all knocked down");
    check(highest>1.1f,"nobody went up over the hood");
    check(worst<.08f,"a knee, elbow or neck bent past its limit");
    check(rested>=1,"no body came to rest");
    check(restEnergy<1e-4f,"a resting body still trembles");
}

void sink(Game& game){
    game.resetScenario(Scenario::Sink);
    auto& v=game.ecs.get<Vehicle>(game.car);
    check(game.driving()&&isBoat(v),"the sink scene does not start in the boat");
    check(dangerWater(game.focus().p)>-DangerWarn-12.f,"the boat starts far from the dangerous waters");
    float flood3=0;bool gradual=false;
    for(int i=0;i<int(40.f*120)&&game.telemetry.boatsSunk==0;++i){
        Input in{};in.throttle=1;in.steer=.25f*std::sin(game.sceneAge*.5f);game.tick(in);
        if(std::abs(game.sceneAge-3.f)<.005f)flood3=v.flood;
        if(v.flood>.3f&&v.flood<.7f&&game.driving())gradual=true;
    }
    check(flood3<.25f,"the boat filled up at once");
    check(gradual,"the boat did not flood gradually");
    check(game.telemetry.boatsSunk==1,"the boat did not sink in the dangerous waters");
    check(game.ecs.get<Ped>(game.player).swimming&&!game.driving(),"the player is not swimming after the boat sank");
    // A boat close to shore never takes water.
    game.resetScenario(Scenario::Boat);
    for(int i=0;i<int(10.f*120);++i){Input in{};in.throttle=.4f;game.tick(in);}
    check(game.ecs.get<Vehicle>(game.car).flood<.01f,"a boat near the coast took water");
}

void drown(Game& game){
    game.resetScenario(Scenario::Drown);
    auto& p=game.ecs.get<Ped>(game.player);
    check(p.swimming,"the drown scene does not start in the water");
    const float start=p.breath;
    for(int i=0;i<int(2.f*120);++i){Input in{};in.move=1;in.look=PI;game.tick(in);}
    check(p.breath<start&&p.breath>0.f,"swimming does not use up breath");
    const float slow=start-p.breath;
    game.resetScenario(Scenario::Drown);
    for(int i=0;i<int(2.f*120);++i){Input in{};in.move=1;in.sprint=true;in.look=PI;game.tick(in);}
    check(start-p.breath>slow*1.5f,"sprinting in the water does not use breath faster");
    // Out of breath: sinking, losing health, death and the hospital.
    bool hurt=false;
    for(int i=0;i<int(60.f*120)&&game.telemetry.drownings==0;++i){
        Input in{};in.move=1;in.sprint=true;in.look=PI;game.tick(in);
        if(p.breath<=0.f&&game.playerHealth()<Ped::MaxHealth)hurt=true;
    }
    check(hurt,"no damage while out of breath");
    check(game.telemetry.drownings==1&&game.telemetry.playerDeaths==1,"the swimmer did not drown");
    for(int i=0;i<int(8.f*120)&&game.fadeKind!=Game::Fade::None;++i)game.tick({});
    const auto& t=game.ecs.get<Transform>(game.player);
    check(glm::distance(vec2(t.p.x,t.p.z),vec2(HospitalDoor.x,HospitalDoor.z))<6.f,"the drowned player did not wake up at the hospital");
    check(game.playerHealth()>Ped::MaxHealth-1.f&&game.ecs.get<Ped>(game.player).breath>.99f&&!game.ecs.get<Ped>(game.player).swimming,"the player woke up hurt, wet or out of breath");
    // Breath comes back on land.
    game.resetScenario(Scenario::City);
    p.breath=.2f;
    for(int i=0;i<int(2.f*120);++i)game.tick({});
    check(p.breath>.6f,"breath does not recover on land");
}

void police(Game& game){
    // Escalation: more units and faster cars with the stars.
    game.resetScenario(Scenario::City);
    game.setWanted(1);
    for(int i=0;i<int(4.f*120);++i)game.tick({});
    int one=0;for(auto& c:game.cops)one+=c.active&&c.state!=CopState::Leave;
    game.resetScenario(Scenario::Manhunt);
    check(game.wanted.stars==3,"the manhunt scene is not 3 stars");
    int most=0,blockers=0;
    for(int i=0;i<int(8.f*120);++i){
        Input in{};in.throttle=.6f;in.steer=std::sin(game.sceneAge*.4f)*.2f;game.tick(in);
        int n=0,b=0;for(auto& c:game.cops){n+=c.active&&c.state!=CopState::Leave;b+=c.active&&c.state==CopState::Roadblock;}
        most=std::max(most,n);blockers=std::max(blockers,b);
    }
    check(most>one&&most>3,"3 stars did not bring more units than 1 star");
    check(game.telemetry.roadblocks>=1&&blockers>=2,"no roadblock was set up at 3 stars");
    // Lost from sight: the search phase, then the units give up.
    game.resetScenario(Scenario::Manhunt);
    for(int i=0;i<int(1.f*120);++i)game.tick({});
    auto& t=game.ecs.get<Transform>(game.car);
    t.p=t.prev=vec3(-1100.f,0,-1156.6f);   // far away on the west of the island
    for(auto& c:game.cops)c.sees=false;
    bool searched=false;float radius=0;
    for(int i=0;i<int(12.f*120);++i){game.tick({});if(game.wanted.searching){searched=true;radius=std::max(radius,game.wanted.searchRadius);}}
    check(searched&&game.telemetry.searches>=1,"the police never started searching");
    check(radius>40.f,"the search area does not grow");
    for(int i=0;i<int(40.f*120)&&game.wanted.stars>0;++i)game.tick({});
    check(game.wanted.stars==0&&game.telemetry.escapes>=1,"the search was never called off");
}

void trees(Game& game){
    auto& t=game.ecs.get<Transform>(game.car);auto& v=game.ecs.get<Vehicle>(game.car);
    check(game.world.trees.size()>3000,"too few trees");
    int kinds[4]{};for(const auto& tr:game.world.trees)++kinds[int(tr.kind)];
    check(kinds[0]>0&&kinds[1]>0&&kinds[2]>0&&kinds[3]>0,"not every kind of tree is planted");
    int selectedPine=-1;
    for(TreeKind kind:{TreeKind::Pine,TreeKind::Birch}){
        int pick=-1;
        for(size_t k=0;k<game.world.trees.size()&&pick<0;++k){
            const auto& tr=game.world.trees[k];
            if(tr.kind!=kind||tr.broken||biomeAt(tr.base)!=Biome::Woods||game.world.groundNormal(tr.base).y<.995f)continue;
            bool clear=true;
            for(const auto& o:game.world.trees)if(&o!=&tr&&std::abs(o.base.x-tr.base.x)<3.f&&std::abs(o.base.z-tr.base.z-8.f)<10.f){clear=false;break;}
            if(clear)pick=int(k);
        }
        check(pick>=0,"no clear tree to drive into");
        const vec3 base=game.world.trees[size_t(pick)].base;
        if(kind==TreeKind::Pine)selectedPine=pick;
        game.resetScenario(Scenario::Forest);
        t.p=t.prev=base+vec3(0,0,16.f);t.p.y=t.prev.y=game.world.ground(t.p);t.yaw=t.oldYaw=0;
        v.speed=kind==TreeKind::Pine?9.f:12.f;v.gear=2;
        float closest=1e9f,maxBend=0.f;
        bool bentBeforeFalling=false;
        for(int i=0;i<int(4.f*120);++i){
            Input in{};in.throttle=.5f;game.tick(in);
            closest=std::min(closest,std::hypot(t.p.x-base.x,t.p.z-base.z));
            for(const auto& motion:game.treeMotions)if(motion.index==pick){
                maxBend=std::max(maxBend,std::abs(motion.bend));
                bentBeforeFalling|=motion.failing&&motion.bend>.04f&&!game.world.trees[size_t(pick)].broken;
            }
        }
        if(maxBend<=.04f) std::cerr<<"Tree fixture: kind="<<int(kind)<<" pick="<<pick<<" closest="<<closest<<" impact="<<game.telemetry.impactSpeed<<" bend="<<maxBend<<" broken="<<game.telemetry.treesBroken<<" base="<<base.x<<","<<base.y<<","<<base.z<<" car="<<t.p.x<<","<<t.p.y<<","<<t.p.z<<" speed="<<v.speed<<"\n";
        check(maxBend>.04f,"the trunk never bent on impact");
        if(kind==TreeKind::Pine){
            check(closest>1.8f&&t.p.z>base.z,"the car drove through a pine trunk");
            check(!game.world.trees[size_t(pick)].broken,"a pine broke");
        }else{
            check(bentBeforeFalling&&game.world.trees[size_t(pick)].broken&&game.telemetry.treesBroken==1,"a birch did not bend before falling");
            check(std::any_of(game.props.begin(),game.props.end(),[](const Prop& p){return p.active&&p.kind==PropKind::Sapling;}),
                  "the fallen birch had no rigid-body trunk");
        }
    }
    game.resetScenario(Scenario::Forest);
    const vec3 pine=game.world.trees[size_t(selectedPine)].base;
    t.p=t.prev=pine+vec3(0,0,9.f);t.p.y=t.prev.y=game.world.ground(t.p);t.yaw=t.oldYaw=0;
    v.speed=36.f;v.gear=4;
    for(int i=0;i<160&&!game.world.trees[size_t(selectedPine)].broken;++i)game.tick({});
    check(game.world.trees[size_t(selectedPine)].broken&&
          std::any_of(game.props.begin(),game.props.end(),[](const Prop& p){return p.active&&p.kind==PropKind::FallenPine;}),
          "a high-energy crash did not break a pine and release a heavy log");
    // A broken tree and its original collider come back after a reset.
    game.resetScenario(Scenario::Forest);
    for(const auto& tr:game.world.trees)check(!tr.broken,"a broken tree was not restored");
    const auto& restored=game.world.trees[size_t(selectedPine)];
    const auto& collider=game.world.tiles[size_t(restored.tile)].colliders[restored.collider];
    check(collider.lo==restored.rootBounds.lo&&collider.hi==restored.rootBounds.hi,"the restored trunk changed its collision bounds");
}

void terrain(Game& game){
    // The ground follows the height map in the mountains, the road climbs and is drivable.
    const vec3 top=serraPoint(serraLength());
    check(top.y>90.f,"the mountain road does not climb");
    check(game.world.ground(top)>90.f,"the ground at the top of the road is not the mountain");
    game.resetScenario(Scenario::Mountain);
    auto& t=game.ecs.get<Transform>(game.car);
    float worst=0,along=0;
    for(int i=0;i<int(40.f*120);++i){
        Input in=serraPilot(game,14.f);game.tick(in);
        float h=0;const float off=serraDistance(t.p,&h,&along);
        check(off<SerraHalfWidth+2.f,"the car left the mountain road");
        worst=std::max(worst,std::abs(t.p.y-game.world.ground(t.p)));
    }
    check(along>350.f,"the car did not get far up the road");
    check(t.p.y>30.f,"the car did not climb");
    check(worst<.6f,"the car did not follow the terrain");
    // A person walking up the slope stays on it.
    game.resetScenario(Scenario::Mountain);
    for(int i=0;i<int(2.5f*120);++i){Input stop{};stop.brake=true;game.tick(stop);}
    Input out{};out.interact=true;game.tick(out);
    for(int i=0;i<int(1.5f*120);++i)game.tick({});
    check(!game.driving(),"could not get out on the mountain");
    auto& p=game.ecs.get<Transform>(game.player);
    float pedWorst=0;
    for(int i=0;i<int(5.f*120);++i){Input in{};in.move=1;in.look=p.yaw;game.tick(in);
        if(!game.down())pedWorst=std::max(pedWorst,std::abs(p.p.y-game.world.ground(p.p)));}
    check(pedWorst<.35f,"a person on the slope floats or sinks");
    // The coast blends into the sea: walking from the open sea up into the mountains the ground
    // has no step (no wall at the waterline), and it meets sea level at the shore.
    for(float x=-1000.f;x<=1000.f;x+=200.f){
        float last=game.world.ground({x,0,-2150.f});bool crossed=false;
        for(float z=-2150.f;z<-1300.f;z+=4.f){
            const vec3 q(x,0,z);const float g=game.world.ground(q);
            check(std::abs(g-last)<8.f,"a wall in the ground between the sea and the mountains");
            if(coastDistance(q)>-60.f)check(std::abs(g-last)<2.5f,"the mountains rise too steeply from the beach");
            if(!crossed&&coastDistance(q)<0.f){crossed=true;check(std::abs(g)<1.5f,"the shore is not at sea level");}
            last=g;
        }
        check(crossed,"no shore north of the mountains");
    }
}

void terrainContacts(Game& game){
    auto& t=game.ecs.get<Transform>(game.car);auto& v=game.ecs.get<Vehicle>(game.car);
    // Find real obstacles on a slope, away from the road and the sea.
    const Tile* mountain=nullptr;
    Bounds rock{};
    for(const auto& tile:game.world.tiles){
        for(const auto& item:tile.solid){
            const vec3 center(item.model[3]);
            if(biomeAt(center)!=Biome::Mountain||coastDistance(center)>-50.f)continue;
            for(const auto& b:tile.colliders){
                const vec3 middle=(b.lo+b.hi)*.5f;
                if(b.hi.x-b.lo.x>1.f&&b.hi.x-b.lo.x<4.f&&
                   std::hypot(center.x-middle.x,center.z-middle.z)<.001f){
                    rock=b;mountain=&tile;break;
                }
            }
            if(mountain)break;
        }
        if(mountain)break;
    }
    check(mountain!=nullptr,"no mountain boulder found");
    const Tree* pine=nullptr;
    for(const auto& tree:game.world.trees)if(tree.kind==TreeKind::Pine&&biomeAt(tree.base)==Biome::Mountain&&
        coastDistance(tree.base)<-50.f&&game.world.groundNormal(tree.base).y<.96f){
        pine=&tree;break;
    }
    check(pine!=nullptr,"no pine on a slope found");
    for(const Bounds obstacle:{rock,pine->rootBounds}){
        game.resetScenario(Scenario::Mountain);
        const float width=trafficBody(t,v).width;
        const float z=glm::mix(obstacle.lo.z,obstacle.hi.z,.5f);
        const float right=obstacle.hi.x+width-.055f,left=obstacle.lo.x-width+.055f;
        const float side=game.world.ground({right,0,z})<=game.world.ground({left,0,z})?1.f:-1.f;
        const float face=side>0.f?obstacle.hi.x:obstacle.lo.x;
        const float yaw=side>0.f?0.f:PI;
        t.yaw=t.oldYaw=yaw;
        // Start with a shallow overlap as can happen when the body settles onto the slope.
        t.p=t.prev={face+side*(width-.055f),0,z};
        t.p.y=t.prev.y=game.world.ground(t.p);
        followTerrain(game.world,t,v,STEP);
        v.speed=-.3f;v.gear=-1;
        if(!game.world.blocked(t.p,{width,2.15f},t.yaw,1.45f))
            std::cerr<<"Slope fixture position "<<t.p.x<<","<<t.p.y<<","<<t.p.z
                     <<"; obstacle height "<<obstacle.lo.y<<" to "<<obstacle.hi.y<<'\n';
        check(game.world.blocked(t.p,{width,2.15f},t.yaw,1.45f),"fixture must start against the obstacle");
        Input reverse;reverse.throttle=-1.f;reverse.steer=1.f;
        for(int i=0;i<80;++i)game.tick(reverse);
        check((t.p.z-z)*side>1.f,"reverse with steering stayed pinned to a slope obstacle");
        check(!game.world.blocked(t.p,{width,2.15f},t.yaw,1.4f),"reversing failed to clear the obstacle");
        check(game.telemetry.impacts==0,"escaping contact was reported as a new crash");

        game.resetScenario(Scenario::Mountain);
        t.yaw=t.oldYaw=yaw;
        t.p=t.prev={face+side*(width+.024f),0,z+side*1.2f};
        t.p.y=t.prev.y=game.world.ground(t.p);
        followTerrain(game.world,t,v,STEP);
        v.speed=5.f;v.slide=.85f;
        Input drive;drive.throttle=.38f;drive.steer=-.08f;
        float progress=0;
        for(int i=0;i<96;++i){
            game.tick(drive);
            progress=std::min(progress,(t.p.z-z)*side);
        }
        if(progress>=-.75f)std::cerr<<"Glance width "<<obstacle.hi.x-obstacle.lo.x<<", progress "<<progress
            <<", speed "<<v.speed<<", yaw "<<t.yaw<<", impacts "<<game.telemetry.impacts<<'\n';
        check((t.p.z-z)*side<-.75f,"a grazing impact stopped travel parallel to the obstacle");
        check((t.p.x-face)*side>0.f,"the car crossed the solid obstacle");
    }
}
}

int main(int argc,char** argv){
    try{
        Game game;
        if(want(argc,argv,"unflip"))unflip(game);
        if(want(argc,argv,"limits"))limits(game);
        if(want(argc,argv,"sink"))sink(game);
        if(want(argc,argv,"drown"))drown(game);
        if(want(argc,argv,"police"))police(game);
        if(want(argc,argv,"trees"))trees(game);
        if(want(argc,argv,"terrain"))terrain(game);
        if(want(argc,argv,"terrain_contacts"))terrainContacts(game);
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
    std::cout<<"round 4 tests passed\n";
    return 0;
}
