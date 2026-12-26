// Scratch measurements while tuning 1.6.0. Not part of the release.
#include "sim.hpp"
#include <cstdio>
using namespace ax;
int main(int argc,char** argv){
    const int which=argc>1?std::atoi(argv[1]):0;
    if(which==0){
        for(float payload:{0.f,1400.f}){
            Vehicle v;v.model=6;v.speed=19;v.gear=3;v.payload=payload;
            DriveInput in;in.steer=1;in.throttle=.5f;
            float peak=0;int tip=0;
            for(int i=0;i<480;++i){
                tip|=stepDrive(v,in,false,1.f,STEP);
                peak=std::max(peak,std::abs(v.lateralG));
                if(i%60==0)std::printf("  t=%.1f v=%.1f slide=%.2f yaw=%.2f latG=%.2f longG=%.2f F=%.0f R=%.0f sf=%.2f sr=%.2f tipT=%.2f\n",
                    i/120.f,v.speed,v.slide,v.steeringYaw,v.lateralG,v.longG,v.frontLoad,v.rearLoad,v.slipFront,v.slipRear,v.tipTimer);
            }
            std::printf("payload %.0f: cg %.2f peak latG %.2f ratio %.2f tip %d\n",payload,cargoHeight(v),peak,peak*cargoHeight(v)/.85f,tip);
        }
    }
    if(which==1){
        Game game;
        game.resetScenario(Scenario::Lake);
        const vec3 lake{LakeCenter,0,LakeCenter};
        const size_t crate=game.spawnProp(PropKind::Crate,lake+vec3(0,1,0),0,-1,false);
        const size_t tyre=game.spawnProp(PropKind::Tyre,lake+vec3(3,1,0),0,-1,false);
        const size_t skip=game.spawnProp(PropKind::Dumpster,lake+vec3(-4,1,0),0,-1,false);
        for(int i=0;i<120*9;++i){
            game.tick({});
            if(i%90==0){
                const float level=waterAt(lake,game.sceneAge)->surface;
                std::printf("t=%.1f level %.2f crate y=%.2f im=%.2f act=%d tyre y=%.2f im=%.2f skip y=%.2f bed %.2f\n",i/120.f,level,
                    game.props[crate].p.y,game.props[crate].immersion,int(game.props[crate].active),game.props[tyre].p.y,game.props[tyre].immersion,
                    game.props[skip].p.y,game.world.ground(lake));
            }
        }
    }
    if(which==2){
        Game game;
        auto& t=game.ecs.get<Transform>(game.car);auto& v=game.ecs.get<Vehicle>(game.car);
        game.resetScenario(Scenario::Boat);
        v.speed=0;
        Input ahead{};
        for(int i=0;i<120*16;++i){
            if(i==720)ahead.throttle=1;
            game.tick(ahead);
            if(i%90==0){
                const float level=waterAt(t.p,game.sceneAge)->surface;
                std::printf("t=%.1f z=%.1f y=%.2f level=%.2f draft=%.2f v=%.2f im=%.2f vs=%.2f pitch=%.2f flood=%.2f hit=%d dmg=%.2f\n",
                    i/120.f,t.p.z,t.p.y,level,level-t.p.y,v.speed,v.immersion,v.verticalSpeed,v.waterPitch,v.flood,int(v.hit),v.damage);
            }
        }
    }
    if(which==3){
        Vehicle car;car.model=0;car.speed=44;car.gear=5;
        DriveInput in;in.throttle=1;
        for(int i=0;i<120*25;++i){
            stepDrive(car,in,false,1.f,STEP);
            if(i%240==0)std::printf("t=%.1f speed=%.3f slide=%.4f yaw=%.4f rpm=%.0f gear=%d long=%.3f\n",
                i/120.f,car.speed,car.slide,car.steeringYaw,car.rpm,car.gear,car.longG);
        }
    }
    if(which==4){
        Game game;game.resetScenario(Scenario::Weight);
        auto& t=game.ecs.get<Transform>(game.car);auto& v=game.ecs.get<Vehicle>(game.car);
        Input go{};go.throttle=1;
        for(int i=0;i<120*12;++i){
            game.tick(go);
            if(i%60==0)std::printf("t=%4.1f x=%6.2f z=%7.2f v=%6.2f slide=%6.2f yaw=%5.2f dmg=%.2f hits=%d heavy=%.0f broken=%d\n",
                i/120.f,t.p.x,t.p.z,v.speed,v.slide,t.yaw,v.damage,game.telemetry.propHits,game.telemetry.heaviestPush,game.telemetry.propsBroken);
        }
        for(const auto& p:game.props)if(p.p.z<-20)std::printf("kind=%d x=%.1f z=%.1f v=%.2f awake=%d\n",int(p.kind),p.p.x,p.p.z,glm::length(p.v),int(!p.asleep));
    }
    if(which==5){
        Game game;game.resetScenario(Scenario::Boat);
        auto& t=game.ecs.get<Transform>(game.car);auto& v=game.ecs.get<Vehicle>(game.car);v.speed=0;
        float rest=0,running=0,draft=0,planing=0;
        Input in{};
        for(int i=0;i<1560;++i){
            if(i==720)in.throttle=1;
            game.tick(in);
            const float depth=waterAt(t.p,game.sceneAge)->surface-t.p.y;
            if(i>360&&i<720){rest+=v.immersion/360.f;draft+=depth/360.f;}
            if(i>=1200){running+=v.immersion/360.f;planing+=depth/360.f;}
        }
        std::printf("rest %.3f, moving %.3f, rest draft %.3f, moving draft %.3f, cruise %.3f\n",rest,running,draft,planing,v.speed);
    }
    if(which==7){
        Vehicle v;v.model=0;v.speed=21.f;v.gear=3;
        DriveInput in;in.steer=.75f;in.throttle=.30f;
        for(int i=0;i<360;++i)stepDrive(v,in,false,1.f,STEP);
        in.steer=0.f;
        for(int i=0;i<=90;++i){
            if(i%15==0)std::printf("t=%.3f speed=%.3f slide=%.5f yaw=%.5f wheel=%.5f\n",
                i*STEP,v.speed,v.slide,v.steeringYaw,v.steer);
            stepDrive(v,in,false,1.f,STEP);
        }
    }
    return 0;
}
