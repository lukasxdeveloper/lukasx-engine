#include <lukasx/core.hpp>
#include <lukasx/renderer.hpp>
#include <lukasx/scene.hpp>
#include "audio.hpp"
#ifdef _WIN32
#include "media_capture.hpp"
#include <windows.h>
#include <psapi.h>
#ifdef LUKASX_DISTRICT_APP
#include "pause_menu.hpp"
#include <shellapi.h>
#include <shlobj.h>
#endif
#endif
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#ifdef LUKASX_DISTRICT_APP
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace fs=std::filesystem;
using namespace ax;
namespace {
void errors(int code,const char* s){std::cerr<<"GLFW "<<code<<": "<<s<<'\n';}
#ifdef LUKASX_DISTRICT_APP
fs::path settingsFile(){
    PWSTR folder=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&folder)))return {};
    const fs::path path=fs::path(folder)/"LukasX Games"/"Distrito 07"/"settings.txt";
    CoTaskMemFree(folder);
    return path;
}
bool loadAlwaysDay(const fs::path& path){
    if(path.empty())return false;
    std::ifstream input(path);
    std::string entry;
    while(std::getline(input,entry))if(entry=="always_day=1")return true;
    return false;
}
bool saveAlwaysDay(const fs::path& path,bool enabled){
    if(path.empty())return false;
    std::error_code error;
    fs::create_directories(path.parent_path(),error);
    if(error)return false;
    auto temporary=path;
    temporary+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
    std::ofstream output(temporary,std::ios::trunc);
    if(!output)return false;
    output<<"always_day="<<(enabled?'1':'0')<<'\n';
    output.close();
    if(output&&MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
    fs::remove(temporary,error);
    return false;
}
#endif
struct Options{
    int w=1920,h=1080,frames=0,shadow=1024,captureFrame=100;
    bool vsync=true,mute=false,windowed=true,hidden=false,drive=false,night=false;
    fs::path assets,capture,report,record,project,mediaSmoke;
    Scenario scene=Scenario::City;bool rain=false,slow=false;
};
std::optional<Scenario> namedScene(const std::string& s){
    if(s=="city")return Scenario::City;
    if(s=="runover")return Scenario::Runover;
    if(s=="crash")return Scenario::Crash;
    if(s=="blast")return Scenario::Blast;
    if(s=="pursuit")return Scenario::Pursuit;
    if(s=="rollover")return Scenario::Rollover;
    if(s=="push")return Scenario::Push;
    if(s=="coast"||s=="mar")return Scenario::Coast;
    if(s=="lake"||s=="lago")return Scenario::Lake;
    if(s=="weight"||s=="peso"||s=="massa")return Scenario::Weight;
    if(s=="boat"||s=="lancha")return Scenario::Boat;
    if(s=="brawl"||s=="briga"||s=="shove")return Scenario::Brawl;
    if(s=="theft"||s=="roubo"||s=="revanche")return Scenario::Theft;
    // 1.6.1 v2
    if(s=="post"||s=="poste")return Scenario::Post;
    if(s=="wreck"||s=="explosao"||s=="fogo")return Scenario::Wreck;
    if(s=="police"||s=="policia"||s=="prisao")return Scenario::Police;
    if(s=="death"||s=="morte"||s=="hospital")return Scenario::Death;
    // 1.6.1 v3
    if(s=="surrender"||s=="rendicao"||s=="render"||s=="renda-se")return Scenario::Surrender;
    if(s=="shootout"||s=="tiroteio"||s=="tiro")return Scenario::Shootout;
    if(s=="copfight"||s=="bater-policia"||s=="baterpolicia"||s=="bater"||s=="soco")return Scenario::CopFight;
    if(s=="island"||s=="ilha"||s=="costa"||s=="cidade-mar")return Scenario::Island;
    if(s=="corner"||s=="curva")return Scenario::Corner;
    // 1.6.1 v4
    if(s=="desvirar"||s=="unflip"||s=="capotado")return Scenario::Unflip;
    if(s=="ragdoll"||s=="tumble"||s=="capo")return Scenario::Tumble;
    if(s=="afundar"||s=="sink"||s=="naufragio")return Scenario::Sink;
    if(s=="afogar"||s=="drown"||s=="folego")return Scenario::Drown;
    if(s=="perseguicao"||s=="manhunt"||s=="cerco"||s=="bloqueio")return Scenario::Manhunt;
    if(s=="floresta"||s=="forest"||s=="mata")return Scenario::Forest;
    if(s=="montanha"||s=="mountain"||s=="serra")return Scenario::Mountain;
    return {};
}
const char* sceneName(Scenario s){
    switch(s){case Scenario::Runover:return "runover";case Scenario::Crash:return "crash";
        case Scenario::Blast:return "blast";case Scenario::Pursuit:return "pursuit";
        case Scenario::Rollover:return "rollover";case Scenario::Push:return "push";
        case Scenario::Coast:return "coast";case Scenario::Lake:return "lake";
        case Scenario::Weight:return "weight";case Scenario::Boat:return "boat";
        case Scenario::Brawl:return "brawl";case Scenario::Theft:return "theft";
        case Scenario::Post:return "post";case Scenario::Wreck:return "wreck";
        case Scenario::Police:return "police";case Scenario::Death:return "death";
        case Scenario::Surrender:return "surrender";case Scenario::Shootout:return "shootout";
        case Scenario::CopFight:return "copfight";case Scenario::Island:return "island";
        case Scenario::Corner:return "corner";
        case Scenario::Unflip:return "unflip";case Scenario::Tumble:return "tumble";
        case Scenario::Sink:return "sink";case Scenario::Drown:return "drown";
        case Scenario::Manhunt:return "manhunt";case Scenario::Forest:return "forest";
        case Scenario::Mountain:return "mountain";default:return "city";}
}
Options options(int argc,char** argv){
    Options o;
    for(int i=1;i<argc;++i){
        std::string k=argv[i];
        auto value=[&](){if(i+1==argc)throw std::runtime_error("missing value after "+k);return argv[++i];};
        auto number=[&](){
            const std::string raw=value();
            std::size_t used=0;
            int result=0;
            try{result=std::stoi(raw,&used);}catch(const std::exception&){used=0;}
            if(used==0||used!=raw.size())throw std::runtime_error("invalid integer for "+k+": "+raw);
            return result;
        };
        if(k=="--benchmark"){
            o.frames=number();
            if(o.frames<1||o.frames>1000000)throw std::runtime_error("benchmark frames must be between 1 and 1000000");
            o.vsync=false;
        }
        else if(k=="--width")o.w=number();
        else if(k=="--height")o.h=number();
        else if(k=="--shadow")o.shadow=number();
        else if(k=="--capture-frame")o.captureFrame=number();
        else if(k=="--assets")o.assets=fs::u8path(value());
        else if(k=="--project")o.project=fs::u8path(value());
        else if(k=="--capture")o.capture=fs::u8path(value());
        else if(k=="--report")o.report=fs::u8path(value());
        else if(k=="--scene"){auto s=namedScene(value());if(!s)throw std::runtime_error("unknown scene");o.scene=*s;}
        else if(k=="--rain")o.rain=true;
        else if(k=="--slow")o.slow=true;
        else if(k=="--record")o.record=fs::u8path(value());
        else if(k=="--windowed")o.windowed=true;
        else if(k=="--fullscreen")o.windowed=false;
#ifdef _WIN32
        else if(k=="--media-smoke"){
            o.mediaSmoke=fs::u8path(value());
            o.frames=140;o.w=1280;o.h=720;o.hidden=true;o.mute=true;o.vsync=false;
        }
#endif
        else if(k=="--hidden")o.hidden=true;
        else if(k=="--no-vsync")o.vsync=false;
        else if(k=="--mute")o.mute=true;
        else if(k=="--drive")o.drive=true;
        else if(k=="--night")o.night=true;
        else throw std::runtime_error("unknown option: "+k);
    }
    if(!o.record.empty()&&o.frames==0)throw std::runtime_error("--record requires --benchmark <frames>");
    if(!o.capture.empty()&&o.frames&&o.captureFrame>=o.frames+std::min(120,o.frames/5))
        throw std::runtime_error("--capture-frame is outside the benchmark");
    if(o.w<640||o.w>7680||o.h<360||o.h>4320||o.shadow<256||o.shadow>4096||o.captureFrame<0)
        throw std::runtime_error("invalid resolution (640x360 to 7680x4320), shadow size (256 to 4096), or capture frame");
    return o;
}
fs::path assetRoot(fs::path executable,fs::path custom){
    if(!custom.empty()){
        auto p=fs::absolute(custom);
        if(!fs::is_regular_file(p/"shaders"/"scene.vert"))
            throw std::runtime_error("assets/shaders/scene.vert missing in --assets directory: "+p.u8string());
        return p;
    }
    const auto directory=fs::absolute(executable).parent_path();
    for(auto p:{directory/"assets",directory.parent_path()/"assets",fs::current_path()/"assets"})
        if(fs::is_regular_file(p/"shaders"/"scene.vert"))return p;
    throw std::runtime_error("assets/shaders not found; pass --assets <path>");
}
struct Window{
    GLFWwindow* w=nullptr;
#ifdef LUKASX_DISTRICT_APP
    int windowX=0,windowY=0,windowWidth=1280,windowHeight=720;
    bool savedWindow=false;
    bool fullscreen() const { return glfwGetWindowMonitor(w)!=nullptr; }
    bool toggleFullscreen(bool vsync){
        if(const auto monitor=glfwGetWindowMonitor(w)){
            if(!savedWindow){
                int x=0,y=0,width=0,height=0;
                glfwGetMonitorWorkarea(monitor,&x,&y,&width,&height);
                if(width>100&&height>100){
                    windowWidth=std::min(windowWidth,width-36);windowHeight=std::min(windowHeight,height-56);
                    windowX=x+(width-windowWidth)/2;windowY=y+(height-windowHeight)/2;
                }
            }
            glfwSetWindowMonitor(w,nullptr,windowX,windowY,windowWidth,windowHeight,GLFW_DONT_CARE);
            glfwSwapInterval(vsync?1:0);
            return !fullscreen();
        }
        glfwGetWindowPos(w,&windowX,&windowY);glfwGetWindowSize(w,&windowWidth,&windowHeight);
        savedWindow=true;
        auto* best=glfwGetPrimaryMonitor();
        int count=0,bestArea=0;
        auto** monitors=glfwGetMonitors(&count);
        for(int i=0;i<count;++i){
            int x=0,y=0,width=0,height=0;
            glfwGetMonitorWorkarea(monitors[i],&x,&y,&width,&height);
            const int overlapX=std::min(windowX+windowWidth,x+width)-std::max(windowX,x);
            const int overlapY=std::min(windowY+windowHeight,y+height)-std::max(windowY,y);
            const int area=std::max(0,overlapX)*std::max(0,overlapY);
            if(area>bestArea){bestArea=area;best=monitors[i];}
        }
        const auto* mode=best?glfwGetVideoMode(best):nullptr;
        if(!mode)return false;
        glfwSetWindowMonitor(w,best,0,0,mode->width,mode->height,mode->refreshRate);
        glfwSwapInterval(vsync?1:0);
        return fullscreen();
    }
#endif
    explicit Window(const Options& o){
        glfwSetErrorCallback(errors);
        if(!glfwInit())throw std::runtime_error("glfwInit failed");
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,4);glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,5);
        glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_DEPTH_BITS,24);glfwWindowHint(GLFW_SAMPLES,0);
        glfwWindowHint(GLFW_VISIBLE,o.hidden?GLFW_FALSE:GLFW_TRUE);
        GLFWmonitor* monitor=(o.windowed||o.hidden)?nullptr:glfwGetPrimaryMonitor();
        int width=o.w,height=o.h,x=0,y=0,workWidth=0,workHeight=0;
        if(o.windowed&&!o.hidden&&!o.frames){
            if(const auto primary=glfwGetPrimaryMonitor()){
                glfwGetMonitorWorkarea(primary,&x,&y,&workWidth,&workHeight);
                if(workWidth>80&&workHeight>80){
                    const double fit=std::min({1.0,double(workWidth-36)/width,double(workHeight-56)/height});
                    width=std::max(1,int(width*fit));height=std::max(1,int(height*fit));
                }
            }
        }
        w=glfwCreateWindow(width,height,"LukasX Engine " LUKASX_VERSION " / Distrito 07",monitor,nullptr);
        if(!w){glfwTerminate();throw std::runtime_error("OpenGL 4.5 core context unavailable");}
#ifdef LUKASX_DISTRICT_APP
        if(const auto icon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(101))){
            SendMessageW(glfwGetWin32Window(w),WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(icon));
            SendMessageW(glfwGetWin32Window(w),WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(icon));
        }
#endif
        if(workWidth>0&&workHeight>0)glfwSetWindowPos(w,x+(workWidth-width)/2,y+(workHeight-height)/2);
        glfwMakeContextCurrent(w);
        if(!gladLoadGL(glfwGetProcAddress)||!GLAD_GL_VERSION_4_5){
            glfwDestroyWindow(w);glfwTerminate();throw std::runtime_error("OpenGL 4.5 is required");
        }
        glfwSwapInterval(o.vsync?1:0);
        if(o.frames==0&&!o.hidden)glfwSetInputMode(w,GLFW_CURSOR,GLFW_CURSOR_DISABLED);
    }
    ~Window(){glfwDestroyWindow(w);glfwTerminate();}
};
struct Gamepad{
    int joystick=-1;
    GLFWgamepadstate state{};
    std::array<unsigned char,GLFW_GAMEPAD_BUTTON_LAST+1> taps{};

    void poll(bool focused){
        GLFWgamepadstate next{};
        int found=-1;
        if(focused){
            if(joystick>=0&&glfwGetGamepadState(joystick,&next))found=joystick;
            else for(int id=GLFW_JOYSTICK_1;id<=GLFW_JOYSTICK_LAST;++id){
                if(glfwGetGamepadState(id,&next)){found=id;break;}
            }
        }
        taps.fill(false);
        if(found>=0&&found==joystick)
            for(size_t i=0;i<taps.size();++i)
                taps[i]=next.buttons[i]==GLFW_PRESS&&state.buttons[i]!=GLFW_PRESS;
        joystick=found;
        state=next;
    }
    bool connected()const{return joystick>=0;}
    bool held(int button)const{return connected()&&state.buttons[button]==GLFW_PRESS;}
    bool tapped(int button)const{return taps[button]!=0;}
    vec2 stick(int x,int y)const{
        if(!connected())return vec2(0);
        constexpr float deadzone=.18f;
        const vec2 raw(state.axes[x],state.axes[y]);
        const float length=glm::length(raw);
        if(length<=deadzone)return vec2(0);
        return (raw/length)*std::clamp((length-deadzone)/(1.f-deadzone),0.f,1.f);
    }
    float trigger(int axis)const{
        if(!connected())return 0;
        constexpr float deadzone=.06f;
        const float raw=(state.axes[axis]+1.f)*.5f;
        return std::clamp((raw-deadzone)/(1.f-deadzone),0.f,1.f);
    }
};
struct CameraRig{
    float yaw=.22f,pitch=.22f,reach=5.0f,hold=0;
    vec3 pivot{};
    bool initialized=false;
    Camera update(const Game& g,float alpha,float dt,bool align){
        const Transform& t=g.focus();
        const bool tipped=g.driving()&&overturned(g.ecs.get<Vehicle>(g.car));
        if(align && g.driving() && !tipped && hold<=0)
            yaw=angleMix(yaw,angleMix(t.oldYaw,t.yaw,alpha),1-std::exp(-2.9f*dt));
        hold=std::max(0.f,hold-dt);
        yaw=std::remainder(yaw,2*PI);
        vec3 actual=interpolated(t,alpha)+vec3(0,g.climbing()?.81f:g.driving()?1.13f:g.down()?.24f:1.53f,0);
        if(const auto water=waterAt(actual,g.sceneAge))actual.y=std::max(actual.y,water->surface-.13f);
        float distance=tipped?6.6f:g.driving()?8.6f:g.climbing()?5.6f:g.down()?6.2f:5.05f;
        if(!initialized){pivot=actual;reach=distance;initialized=true;}
        pivot=glm::mix(pivot,actual,1-std::exp(-15*dt));
        if(g.world.ray(actual,pivot,.23f)<.999f)pivot=actual;
        vec3 arm=-forward(yaw)*std::cos(pitch)+vec3(0,std::sin(pitch),0);
        float allowed=distance*g.world.ray(pivot,pivot+arm*distance,.24f);
        if(allowed<distance)allowed=std::max(.085f,allowed-.16f);
        reach=std::min(allowed,glm::mix(reach,distance,1-std::exp(-6.5f*dt)));
        vec3 eye=pivot+arm*reach;
        const auto water=waterAt(eye,g.sceneAge);
        eye.y=std::max(eye.y,water?water->surface+.32f:g.world.ground(eye)+.28f);
        // Recast after applying the ground constraint so the rendered position also has line of sight.
        const float tSafe=g.world.ray(pivot,eye,.22f);
        if(tSafe<1.f)eye=glm::mix(pivot,eye,std::max(.005f,tSafe-.015f));
        return {eye,pivot,glm::radians(g.driving()?64.f:62.f)};
    }
};
struct Script{
    size_t index=0;int lap=0;
    const std::array<vec2,5> route{{{4.6f,-67.4f},{68.f,-67.4f},{68.f,-4.f},{4.6f,-4.f},{4.6f,-67.4f}}};
    Input input(const Game& g){
        auto& tr=g.ecs.get<Transform>(g.car);auto& v=g.ecs.get<Vehicle>(g.car);
        vec2 delta=route[index]-vec2(tr.p.x,tr.p.z);
        if(glm::length(delta)<8.f){++index;if(index==route.size()){index=1;++lap;}delta=route[index]-vec2(tr.p.x,tr.p.z);}
        float error=std::remainder(std::atan2(delta.x,-delta.y)-tr.yaw,2*PI);
        Input in{};
        float target=glm::length(delta)<18||std::abs(error)>.45f?6.0f:15.f;
        in.throttle=v.speed<target?.90f:0.f;
        in.steer=glm::clamp(error*1.8f,-1.f,1.f);in.brake=v.speed>target+1.3f;
        return in;
    }
};
void capture(const fs::path& path,int w,int h){
    std::vector<unsigned char> pix(size_t(w)*size_t(h)*3);
    glPixelStorei(GL_PACK_ALIGNMENT,1);glReadBuffer(GL_BACK);glReadPixels(0,0,w,h,GL_RGB,GL_UNSIGNED_BYTE,pix.data());
    std::ofstream f(path,std::ios::binary);f<<"P6\n"<<w<<" "<<h<<"\n255\n";
    for(int y=h-1;y>=0;--y)f.write(reinterpret_cast<char*>(pix.data()+size_t(y)*size_t(w)*3),std::streamsize(w)*3);
    if(!f)throw std::runtime_error("could not write capture");
}
int run(int argc,char** argv){
#ifdef _WIN32
    SetProcessDPIAware();
#endif
    if(argc==2&&std::string_view(argv[1])=="--version"){
        std::cout<<"LukasX Engine " LUKASX_VERSION "\n";
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--help"){
        std::cout<<"LukasX Engine " LUKASX_VERSION " / Distrito 07\n"
                 <<"Usage: LukasXEngine [--windowed|--fullscreen] [--width N] [--height N] [--shadow N]\n"
                 <<"       [--mute] [--no-vsync] [--rain] [--night] [--assets DIRECTORY]\n"
                 <<"       [--scene city|runover|crash|blast|pursuit|rollover|...]\n"
                 <<"       [--project FILE.lxscene] [--validate-project FILE.lxscene]\n"
                 <<"       [--benchmark FRAMES] [--hidden] [--report FILE]\n"
                 <<"       [--capture FILE] [--capture-frame N] [--version]\n"
                 <<"Press F1 in the demo for controls. See README.md for scenarios and options.\n";
        return 0;
    }
    if(argc==3&&std::string_view(argv[1])=="--validate-project"){
        const auto project=loadScene(fs::u8path(argv[2]));
        Game game;
        game.world.setScene(project);
        if(!game.placePlayer(project.playerSpawn.value_or(SceneSpawn{})))
            throw std::runtime_error("project spawn overlaps a collider or the starting car");
        std::cout<<"Valid project: "<<project.objects.size()<<" objects\n";
        return 0;
    }
    Options o=options(argc,argv);
    const auto project=o.project.empty()?std::optional<Scene>{}:loadScene(o.project);
    bool alwaysDay=false;
#ifdef LUKASX_DISTRICT_APP
    const auto preferences=(!o.frames&&!o.hidden)?settingsFile():fs::path{};
    alwaysDay=!o.night&&loadAlwaysDay(preferences);
#endif
    const auto shaders=assetRoot(fs::u8path(argv[0]),o.assets)/"shaders";
    Window win(o);auto* w=win.w;
    std::cout<<"GPU: "<<glGetString(GL_RENDERER)<<" / "<<glGetString(GL_VENDOR)<<'\n'
             <<"OpenGL: "<<glGetString(GL_VERSION)<<std::endl;
    Renderer renderer(shaders,o.shadow);
#ifdef _WIN32
    MediaCapture media;
    bool mediaPhoto=false,mediaVideo=false,mediaVerified=false;
    const char* mediaNotice=nullptr;
    double mediaNoticeUntil=0;
    if(!o.mediaSmoke.empty())fs::create_directories(o.mediaSmoke);
#endif
    std::unique_ptr<EngineSound> audio;
    if(!o.mute){audio=std::make_unique<EngineSound>();std::cout<<"WinMM audio: "<<(audio->active()?"active":"unavailable")<<std::endl;}
    Game game; CameraRig rig; Script script; Gamepad pad;
    if(project)game.world.setScene(*project);
    auto reset=[&](Scenario s){
        game.resetScenario(s);rig=CameraRig{};script.index=0;script.lap=0;
        if(project&&s==Scenario::City){
            if(!game.placePlayer(project->playerSpawn.value_or(SceneSpawn{})))
                throw std::runtime_error("project spawn overlaps a collider or the starting car");
            rig.yaw=game.focus().yaw;
        }
        if(game.driving()){rig.yaw=s==Scenario::Runover?-.31f:-.20f;rig.pitch=.28f;rig.hold=s==Scenario::Runover?1.5f:0.f;}
        if(s==Scenario::Blast){rig.yaw=.02f;rig.pitch=.30f;}
        if(s==Scenario::Rollover){rig.yaw=1.08f;rig.pitch=.33f;rig.hold=5.f;}
        if(s==Scenario::Coast||s==Scenario::Lake||s==Scenario::Boat){
            rig.yaw=game.focus().yaw-.43f;rig.pitch=.36f;rig.hold=4.5f;
        }
        if(s==Scenario::Weight){rig.yaw=-.34f;rig.pitch=.30f;rig.hold=2.5f;}
        if((o.frames||o.drive)&&s==Scenario::City){Input in;in.interact=true;game.tick(in);rig.yaw=-.20f;}
    };
    reset(o.scene);
    const float rainAmount=o.rain?1.f:project?project->rain:0.f;
    bool help=false,debug=false,slow=o.slow,free=false,console=false,raining=rainAmount>0;
    if(!o.record.empty())fs::create_directories(o.record);
    bool interaction=false,jump=false,sprintTap=false,push=false,punch=false,roofClimb=false,mouseHeld=false;
    std::uint32_t seenShot=game.shotSerial;
    std::array<bool,GLFW_KEY_LAST+1> edges{};
    std::string line;
    struct ConsoleState{bool* open;std::string* line;} cs{&console,&line};
    glfwSetWindowUserPointer(w,&cs);
    glfwSetCharCallback(w,[](GLFWwindow* win,unsigned ch){
        auto& st=*static_cast<ConsoleState*>(glfwGetWindowUserPointer(win));
        if(*st.open&&ch>32&&ch<127&&ch!=39&&ch!=96&&st.line->size()<45)
            st.line->push_back(char(ch));
    });
    vec3 freeEye{};
    float rain=rainAmount,previousDistance=-1,footMark=0;
    std::uint32_t seenImpact=game.impact.serial;
    std::uint32_t seenGlass=game.glassSerial;
    std::uint32_t seenHorn=game.hornSerial;
    std::uint32_t seenProp=game.propHitSerial;
    std::uint32_t seenMelee=game.meleeSerial;
    int peakProps=0,peakPropHits=0,peakBroken=0,peakReports=0,peakCops=0,peakRams=0,peakStars=0;
    int peakDives=0,peakPanics=0,peakFloating=0;
    int peakPosts=0,peakFires=0,peakExplosions=0,peakDeaths=0,peakPlayerDeaths=0,peakArrests=0,peakDoorPulls=0;
    int peakShots=0,peakShotHits=0,peakSurrenders=0,peakPunches=0,peakCopsHit=0,peakCopsOut=0;
    int peakTyreBursts=0;
    float peakLateral=0,peakHeaviest=0;
    int seenWater=0;
    int seenRecoveries=0;
    int peakPeople=0,peakRigs=0,peakRunovers=0,peakEjections=0,peakClimbs=0,peakRecoveries=0;
    int peakDrivers=0,peakGlass=0,peakJunctions=0,peakYields=0,peakRed=0,peakHorns=0,peakPushes=0;
    int peakWater=0,peakLostParts=0;
    float peakSubmergence=0;
    float peakSpeed=0,patrolDistance=0;
    auto key=[&](int k){return glfwGetKey(w,k)==GLFW_PRESS;};
    auto pressed=[&](int k){bool now=key(k),old=edges[size_t(k)];edges[size_t(k)]=now;return now&&!old;};
    FixedStep simulationClock;
    double last=glfwGetTime(),lastReload=last,mx=0,my=0,fpsStart=last;
    glfwGetCursorPos(w,&mx,&my);
    bool paused=false;
#ifdef LUKASX_DISTRICT_APP
    PausePage menuPage=PausePage::Main;
    bool english=true;
    const auto localizedNotice=[&](const char* pt,const char* en){return english?en:pt;};
#else
    const auto localizedNotice=[](const char* pt,const char*){return pt;};
#endif
#ifdef LUKASX_DISTRICT_APP
    bool cleanCapture=true,vsync=o.vsync,sound=!o.mute;
    int sensitivity=1;
    constexpr float mouseScales[]={.65f,1.f,1.5f};
    int menuSelection=0;
    double menuX=0,menuY=0;
    auto pause=[&](bool open){
        paused=open;
        console=false;
        interaction=jump=sprintTap=push=punch=roofClimb=false;
        glfwSetInputMode(w,GLFW_CURSOR,open?GLFW_CURSOR_NORMAL:GLFW_CURSOR_DISABLED);
        glfwGetCursorPos(w,&mx,&my);
        menuX=mx;menuY=my;
        mouseHeld=glfwGetMouseButton(w,GLFW_MOUSE_BUTTON_LEFT)==GLFW_PRESS;
        if(open){menuSelection=0;menuPage=PausePage::Main;}
    };
    auto toggleFullscreen=[&](double now){
        if(!win.toggleFullscreen(vsync)){
            mediaNotice=localizedNotice("ERRO AO MUDAR TELA","DISPLAY MODE ERROR");
            mediaNoticeUntil=now+4;
        }
        glfwGetCursorPos(w,&mx,&my);
        menuX=mx;menuY=my;
    };
#endif
    int counter=0,frame=0,W=0,H=0,peakInstances=0,peakShadows=0;
    float fps=0,day=o.night?.97f:project?project->daylight:.674f,travel=0;
    double simMs=0,drawCpuMs=0,actorsMs=0;int ticksMeasured=0;   // 1.6.1 v4: CPU split
    auto warmup=std::min(120,o.frames/5);
    std::vector<double> samples;
    if(o.frames)samples.reserve(size_t(o.frames));
    while(!glfwWindowShouldClose(w)&&(o.frames==0||frame<o.frames+warmup)){
        double frameStart=glfwGetTime();
        double frameSimMs=0;int frameTicks=0;
        glfwPollEvents();
        auto change=[&](Scenario s){reset(s);free=false;simulationClock.reset();footMark=0;previousDistance=-1;interaction=jump=sprintTap=push=punch=roofClimb=false;};
        const bool focused=glfwGetWindowAttrib(w,GLFW_FOCUSED)==GLFW_TRUE;
        if(!o.frames)pad.poll(focused);
        const bool wasPaused=paused;
#ifdef LUKASX_DISTRICT_APP
        const bool enter=pressed(GLFW_KEY_ENTER);
        const bool alt=key(GLFW_KEY_LEFT_ALT)||key(GLFW_KEY_RIGHT_ALT);
        if(!o.frames&&enter&&alt)toggleFullscreen(frameStart);
        const bool togglePause=pressed(GLFW_KEY_ESCAPE)||pad.tapped(GLFW_GAMEPAD_BUTTON_START);
        const bool goBack=paused&&menuPage!=PausePage::Main&&(togglePause||pad.tapped(GLFW_GAMEPAD_BUTTON_B));
        if(goBack){menuPage=PausePage::Main;menuSelection=0;}
        else if(!o.frames&&togglePause)pause(!paused);
        if(paused&&wasPaused&&pad.tapped(GLFW_GAMEPAD_BUTTON_X)){
            help=!help;
            pause(false);
        }else if(paused&&wasPaused&&!goBack){
            const bool up=pressed(GLFW_KEY_UP)||pad.tapped(GLFW_GAMEPAD_BUTTON_DPAD_UP);
            const bool down=pressed(GLFW_KEY_DOWN)||pad.tapped(GLFW_GAMEPAD_BUTTON_DPAD_DOWN);
            const bool confirm=(enter&&!alt)||pad.tapped(GLFW_GAMEPAD_BUTTON_A);
            const int rows=pauseRows(menuPage);
            if(up||down)menuSelection=(menuSelection+rows+int(down)-int(up))%rows;
            double x=0,y=0;glfwGetCursorPos(w,&x,&y);
            int fw=0,fh=0,ww=0,wh=0;
            glfwGetFramebufferSize(w,&fw,&fh);glfwGetWindowSize(w,&ww,&wh);
            const int hovered=fw>0&&fh>0&&ww>0&&wh>0?PauseMenuLayout(fw,fh,menuPage).hit(x*fw/ww,y*fh/wh):-1;
            if(hovered>=0&&(x!=menuX||y!=menuY))menuSelection=hovered;
            menuX=x;menuY=y;
            const bool held=glfwGetMouseButton(w,GLFW_MOUSE_BUTTON_LEFT)==GLFW_PRESS;
            const bool click=held&&!mouseHeld&&hovered>=0;
            mouseHeld=held;
            if(click)menuSelection=hovered;
            const bool ctrl=key(GLFW_KEY_LEFT_CONTROL)||key(GLFW_KEY_RIGHT_CONTROL);
            if(pressed(GLFW_KEY_F5)&&ctrl)mediaPhoto=true;
            if(pressed(GLFW_KEY_F9)&&ctrl){
                mediaVideo=true;
                if(!media.recording()&&!media.finishing())pause(false);
            }
            if((click||confirm)&&menuPage==PausePage::Locations){
                constexpr Scenario locations[]={Scenario::City,Scenario::Coast,Scenario::Lake,Scenario::Forest,Scenario::Mountain,Scenario::Manhunt};
                if(menuSelection==pauseActionCount-1){menuPage=PausePage::Main;menuSelection=0;}
                else{change(locations[menuSelection]);pause(false);}
            }else if((click||confirm)&&menuPage==PausePage::Settings){
                switch(menuSelection){
                    case 0: cleanCapture=!cleanCapture;break;
                    case 1: vsync=!vsync;glfwSwapInterval(vsync?1:0);break;
                    case 2:
                        sound=!sound;
                        if(sound&&!audio)audio=std::make_unique<EngineSound>();
                        break;
                    case 3: sensitivity=(sensitivity+1)%3;break;
                    case 4: raining=!raining;break;
                    case 5: if(!alwaysDay)day=std::fmod(day+.125f,1.f);break;
                    case 6: toggleFullscreen(frameStart);break;
                    case 7: english=!english;break;
                    case 8:
                        alwaysDay=!alwaysDay;
                        if(!saveAlwaysDay(preferences,alwaysDay)){
                            mediaNotice=localizedNotice("ERRO AO SALVAR OPCOES","COULD NOT SAVE SETTINGS");mediaNoticeUntil=frameStart+4;
                        }
                        break;
                    case 9: menuPage=PausePage::Main;menuSelection=0;break;
                }
            }else if(click||confirm)switch(static_cast<PauseAction>(menuSelection)){
                case PauseAction::Resume: pause(false);break;
                case PauseAction::Photo: mediaPhoto=true;break;
                case PauseAction::Video:
                    mediaVideo=true;
                    if(!media.recording()&&!media.finishing())pause(false);
                    break;
                case PauseAction::Folder:
                    try{
                        const auto folder=defaultCaptureDirectory("Distrito 07");
                        fs::create_directories(folder);
                        const auto result=ShellExecuteW(glfwGetWin32Window(w),L"open",folder.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
                        if(reinterpret_cast<INT_PTR>(result)<=32)throw std::runtime_error("Could not open the capture directory");
                    }catch(const std::exception& error){
                        std::cerr<<error.what()<<'\n';
                        mediaNotice=localizedNotice("ERRO AO ABRIR CAPTURAS","CAPTURE FOLDER ERROR");mediaNoticeUntil=frameStart+4;
                    }
                    break;
                case PauseAction::Locations: menuPage=PausePage::Locations;menuSelection=0;break;
                case PauseAction::Settings: menuPage=PausePage::Settings;menuSelection=0;break;
                case PauseAction::Quit: glfwSetWindowShouldClose(w,GLFW_TRUE);break;
            }
        }
#else
        if(key(GLFW_KEY_ESCAPE))break;
#endif
        if(glfwWindowShouldClose(w))break;
        double delta=std::min(frameStart-last,.16);last=frameStart;
        if(paused||wasPaused)delta=0;
        if(o.frames){
            delta=1.0/60.0;
            const bool waterLab=o.scene==Scenario::Coast||o.scene==Scenario::Lake||o.scene==Scenario::Boat;
            const bool lab=o.scene==Scenario::Crash||o.scene==Scenario::Runover||o.scene==Scenario::Blast||
                o.scene==Scenario::Push||o.scene==Scenario::Weight||o.scene==Scenario::Post||
                o.scene==Scenario::Wreck||o.scene==Scenario::Police||o.scene==Scenario::Death||
                o.scene==Scenario::Surrender||o.scene==Scenario::Shootout||o.scene==Scenario::CopFight||
                o.scene==Scenario::Island||o.scene==Scenario::Corner||
                o.scene==Scenario::Unflip||o.scene==Scenario::Tumble||o.scene==Scenario::Sink||o.scene==Scenario::Drown||
                o.scene==Scenario::Manhunt||o.scene==Scenario::Forest||o.scene==Scenario::Mountain;
            // 1.6.1 v2: the fire, arrest and death scenes need longer to play out (v3: and the
            // surrender, the shootout, the fight with an officer and the drive into the sea).
            const bool longLab=o.scene==Scenario::Wreck||o.scene==Scenario::Police||o.scene==Scenario::Death||
                o.scene==Scenario::Surrender||o.scene==Scenario::Shootout||o.scene==Scenario::CopFight||o.scene==Scenario::Island;
            // 1.6.1 v4: sinking, drowning, the manhunt and the mountain climb run for the whole benchmark.
            const bool wholeRun=o.scene==Scenario::Sink||o.scene==Scenario::Drown||o.scene==Scenario::Manhunt||o.scene==Scenario::Mountain;
            const float labLength=wholeRun?1e9f:o.scene==Scenario::Unflip?7.f:o.scene==Scenario::Forest?11.f:
                o.scene==Scenario::Weight?11.5f:longLab?9.5f:4.8f;
            if(waterLab&&frame==warmup){reset(o.scene);simulationClock.reset();}
            if(lab&&(frame==warmup||game.sceneAge>labLength)){
                reset(o.scene);simulationClock.reset();footMark=0;previousDistance=-1;
            }
        }
        Input in{};
        if(!o.frames){
          if(!paused&&!wasPaused){
            double x=0,y=0;glfwGetCursorPos(w,&x,&y);
            if(focused){
                double dx=x-mx,dy=y-my;
#ifdef LUKASX_DISTRICT_APP
                dx*=mouseScales[sensitivity];dy*=mouseScales[sensitivity];
#endif
                rig.yaw+=float(dx)*.0027f;rig.pitch=glm::clamp(rig.pitch+float(dy)*.0022f,-.21f,1.21f);
                if(std::abs(dx)+std::abs(dy)>.08)rig.hold=2.7f;
            }
            mx=x;my=y;
            bool grave=pressed(GLFW_KEY_GRAVE_ACCENT),apostrophe=pressed(GLFW_KEY_APOSTROPHE);
            if(grave||apostrophe){console=!console;if(console)line.clear();}
            if(console){
                if(pressed(GLFW_KEY_BACKSPACE)&&!line.empty())line.pop_back();
#ifdef LUKASX_DISTRICT_APP
                if(enter&&!alt){
#else
                if(pressed(GLFW_KEY_ENTER)){
#endif
                    std::string command=line;
                    for(char& ch:command)ch=char(std::tolower(static_cast<unsigned char>(ch)));
                    if(auto s=namedScene(command)){change(*s);console=false;}
                    else if(command=="reset"){change(game.scenario);console=false;}
                    else if(command=="rain"){raining=!raining;console=false;}
                    else if(command=="slow"){slow=!slow;console=false;}
                    else if(command=="debug"){debug=!debug;console=false;}
                    else if(command=="cargo"){game.cycleCargo();console=false;}
                    else if(command=="clear"){game.setWanted(0);console=false;}
                    else if(command.size()==7&&command.compare(0,6,"wanted")==0&&command[6]>='0'&&command[6]<='5'){
                        game.setWanted(command[6]-'0');console=false;
                    }
                    else line="CITY / CRASH / PUSH / MAR / LAGO / PESO / LANCHA / BRIGA / ROUBO";
                }
            }else{
                const vec2 look=pad.stick(GLFW_GAMEPAD_AXIS_RIGHT_X,GLFW_GAMEPAD_AXIS_RIGHT_Y);
                if(look.x!=0||look.y!=0){
                    rig.yaw+=look.x*2.7f*float(delta);
                    rig.pitch=glm::clamp(rig.pitch+look.y*2.f*float(delta),-.21f,1.21f);
                    rig.hold=2.7f;
                }
                const vec2 move=pad.stick(GLFW_GAMEPAD_AXIS_LEFT_X,GLFW_GAMEPAD_AXIS_LEFT_Y);
                in.move=float(key(GLFW_KEY_W))-float(key(GLFW_KEY_S));in.side=float(key(GLFW_KEY_D))-float(key(GLFW_KEY_A));
                in.throttle=in.move!=0.f?in.move:pad.trigger(GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER)-pad.trigger(GLFW_GAMEPAD_AXIS_LEFT_TRIGGER);
                if(in.move==0.f)in.move=-move.y;
                if(in.side==0.f)in.side=move.x;
                in.steer=in.side;in.look=rig.yaw;
                in.brake=game.driving()&&key(GLFW_KEY_SPACE);
                in.sprint=key(GLFW_KEY_LEFT_SHIFT)||pad.held(GLFW_GAMEPAD_BUTTON_A);
                // 1.6.1: B shoves (F on the keyboard); crouch moved to clicking the left stick.
                in.crouch=key(GLFW_KEY_LEFT_CONTROL)||pad.held(GLFW_GAMEPAD_BUTTON_LEFT_THUMB);
                const bool tapPush=pressed(GLFW_KEY_F);
                const bool tapB=pad.tapped(GLFW_GAMEPAD_BUTTON_B);
                const bool tapG=pressed(GLFW_KEY_G);
                const bool roofB=tapB&&!game.driving()&&(game.onVehicleRoof()||game.climbingRoof()||game.canClimbRoof());
                if(!game.driving()&&(tapG||roofB))roofClimb=true;
                if(!game.driving()&&(tapPush||(tapB&&!roofB)))push=true;
                // 1.6.1 v3: punch: left mouse button or Q (RB on the controller, on foot).
                const bool mouseNow=glfwGetMouseButton(w,GLFW_MOUSE_BUTTON_LEFT)==GLFW_PRESS;
                const bool click=mouseNow&&!mouseHeld;mouseHeld=mouseNow;
                if((click||pressed(GLFW_KEY_Q)||pad.tapped(GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER))&&!game.driving())punch=true;
                in.handbrake=key(GLFW_KEY_LEFT_SHIFT)||pad.held(GLFW_GAMEPAD_BUTTON_A)||pad.held(GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER);
                // 1.6.1 v4: hold G (B on the pad, at the wheel) to right an overturned car.
                in.unflip=key(GLFW_KEY_G)||(game.driving()&&pad.held(GLFW_GAMEPAD_BUTTON_B));
                const bool tapSpace=pressed(GLFW_KEY_SPACE);
                if((tapSpace||pad.tapped(GLFW_GAMEPAD_BUTTON_X))&&!game.driving())jump=true;
                if(pad.tapped(GLFW_GAMEPAD_BUTTON_A)&&!game.driving())sprintTap=true;
                if(pressed(GLFW_KEY_E)||pad.tapped(GLFW_GAMEPAD_BUTTON_Y))interaction=true;
#ifdef LUKASX_DISTRICT_APP
                if(pressed(GLFW_KEY_F1))help=!help;
#else
                if(pressed(GLFW_KEY_F1)||pad.tapped(GLFW_GAMEPAD_BUTTON_START))help=!help;
#endif
                if(pressed(GLFW_KEY_F2))debug=!debug;
                if(pressed(GLFW_KEY_F3)||pad.tapped(GLFW_GAMEPAD_BUTTON_BACK))slow=!slow;
                if(pressed(GLFW_KEY_F4)&&!game.climbing()&&std::abs(game.ecs.get<Vehicle>(game.car).speed)<2.f){
                    auto& v=game.ecs.get<Vehicle>(game.car);
                    // The boat stays out of the cycle: it is boarded on the water, not swapped in on land.
                    if(!overturned(v)&&!isBoat(v)){
                        v.model=(v.model+1)%CarModels;v.color=vehicleSpec(v.model).color;v.payload=0;
                    }
                }
                if(pressed(GLFW_KEY_C))game.cycleCargo();
                if(pressed(GLFW_KEY_1))change(Scenario::Post);
                if(pressed(GLFW_KEY_2))change(Scenario::Wreck);
                if(pressed(GLFW_KEY_3))change(Scenario::Police);
                if(pressed(GLFW_KEY_4))change(Scenario::Death);
                if(pressed(GLFW_KEY_5))change(Scenario::Brawl);
                if(pressed(GLFW_KEY_6))change(Scenario::Theft);
                if(pressed(GLFW_KEY_9))change(Scenario::Weight);
                if(pressed(GLFW_KEY_0))change(Scenario::Boat);
                // 1.6.1 v3 test scenes.
                if(pressed(GLFW_KEY_Y))change(Scenario::Surrender);
                if(pressed(GLFW_KEY_U))change(Scenario::Shootout);
                if(pressed(GLFW_KEY_I))change(Scenario::CopFight);
                if(pressed(GLFW_KEY_O))change(Scenario::Island);
                if(pressed(GLFW_KEY_P))change(Scenario::Corner);
                // 1.6.1 v4 test scenes (G is the un-flip key, so it is not a scene key).
                if(pressed(GLFW_KEY_H))change(Scenario::Unflip);
                if(pressed(GLFW_KEY_J))change(Scenario::Tumble);
                if(pressed(GLFW_KEY_K))change(Scenario::Sink);
                if(pressed(GLFW_KEY_L))change(Scenario::Drown);
                if(pressed(GLFW_KEY_Z))change(Scenario::Manhunt);
                if(pressed(GLFW_KEY_V))change(Scenario::Forest);
                if(pressed(GLFW_KEY_N))change(Scenario::Mountain);
                if(pressed(GLFW_KEY_F6)||pad.tapped(GLFW_GAMEPAD_BUTTON_DPAD_LEFT))change(Scenario::Runover);
                if(pressed(GLFW_KEY_F7)||pad.tapped(GLFW_GAMEPAD_BUTTON_DPAD_RIGHT))change(Scenario::Crash);
                if(pressed(GLFW_KEY_F8)||pad.tapped(GLFW_GAMEPAD_BUTTON_DPAD_UP))change(Scenario::Blast);
                if(pressed(GLFW_KEY_F10)||pad.tapped(GLFW_GAMEPAD_BUTTON_DPAD_DOWN))change(Scenario::Pursuit);
                if(pressed(GLFW_KEY_F11))change(Scenario::Rollover);
                if(pressed(GLFW_KEY_F12))change(Scenario::Push);
                if(pressed(GLFW_KEY_7))change(Scenario::Coast);
                if(pressed(GLFW_KEY_8))change(Scenario::Lake);
                if(pressed(GLFW_KEY_BACKSPACE)||pad.tapped(GLFW_GAMEPAD_BUTTON_LEFT_BUMPER))change(Scenario::City);
                if(pressed(GLFW_KEY_F9)){
#ifdef _WIN32
                    if(key(GLFW_KEY_LEFT_CONTROL)||key(GLFW_KEY_RIGHT_CONTROL))mediaVideo=true;
                    else
#endif
                    {free=!free;freeEye=rig.pivot-forward(rig.yaw)*5.f+vec3(0,2,0);if(!free)rig.initialized=false;}
                }
                if(pressed(GLFW_KEY_R))raining=!raining;
                if(pressed(GLFW_KEY_T)&&!alwaysDay)day+=.1f;
                if(pressed(GLFW_KEY_F5)){
#ifdef _WIN32
                    if(key(GLFW_KEY_LEFT_CONTROL)||key(GLFW_KEY_RIGHT_CONTROL))mediaPhoto=true;
                    else
#endif
                    renderer.reload(true);
                }
                if(free){
                    vec3 f=forward(rig.yaw),r(-f.z,0,f.x);
                    freeEye+=(f*in.move+r*in.side+vec3(0,float(key(GLFW_KEY_PAGE_UP))-float(key(GLFW_KEY_PAGE_DOWN)),0))*float(delta)*(in.sprint?30.f:9.f);
                    in={};interaction=jump=sprintTap=push=punch=roofClimb=false;
                }
            }
            if(frameStart-lastReload>.40){renderer.reload();lastReload=frameStart;}
          }
        }else if(o.scene==Scenario::City||o.scene==Scenario::Pursuit||o.scene==Scenario::Manhunt)in=script.input(game);
        // 1.6.1 v4 benchmark drivers.
        else if(o.scene==Scenario::Unflip){
            in.unflip=game.sceneAge>2.8f;
            if(!overturned(game.ecs.get<Vehicle>(game.car)))in.throttle=.45f;
        }
        else if(o.scene==Scenario::Tumble)in.throttle=.5f;
        else if(o.scene==Scenario::Sink){in.throttle=1;in.steer=.25f*std::sin(game.sceneAge*.5f);}
        else if(o.scene==Scenario::Drown){in.move=1;in.sprint=true;in.look=PI;}
        else if(o.scene==Scenario::Forest)in=lanePilot(game,-1008.f-3.2f,14.f);
        else if(o.scene==Scenario::Mountain)in=serraPilot(game,14.f);
        else if(o.scene==Scenario::Crash||o.scene==Scenario::Runover||o.scene==Scenario::Death)in.throttle=1;
        else if(o.scene==Scenario::Post)in.throttle=.35f;
        else if(o.scene==Scenario::Police)push=game.sceneAge>1.f&&game.telemetry.shoves==0;
        // 1.6.1 v3 benchmark drivers: stand still (surrender), run sideways (shootout), punch
        // the officer every half second, drive into the sea, take the corner at 40 km/h.
        else if(o.scene==Scenario::Shootout){in.move=game.sceneAge<7.f?-1.f:0.f;in.look=0;in.sprint=true;}
        else if(o.scene==Scenario::CopFight)punch=int(game.sceneAge/.5f)!=int((game.sceneAge-1.f/60.f)/.5f);
        else if(o.scene==Scenario::Island)in.throttle=.8f;
        else if(o.scene==Scenario::Corner)in=cornerPilot(game);
        else if(o.scene==Scenario::Push)in.throttle=game.telemetry.vehiclePushes==0?.30f:0.f;
        else if(o.scene==Scenario::Coast||o.scene==Scenario::Lake)in.throttle=.55f;
        else if(o.scene==Scenario::Weight)in.throttle=1;
        else if(o.scene==Scenario::Boat){in.throttle=1;in.steer=.55f*std::sin(game.sceneAge*.7f);}
        else if(o.scene==Scenario::Rollover){
            interaction=game.sceneAge>.20f&&game.sceneAge<.23f&&!game.climbing()&&!game.driving();
            if(game.driving()){
                if(overturned(game.ecs.get<Vehicle>(game.car)))in.steer=int(game.sceneAge/.24f)%2==0?1.f:-1.f;
                else in.throttle=.40f;
            }
        }
        simulationClock.addFrame(delta*(slow?(o.record.empty()?.24:.48):1.0));
        game.wetness=rain;   // wet asphalt costs the tyres about a third of their grip
        while(simulationClock.nextTick()){
            auto pos=game.ecs.get<Transform>(game.car).p,police=game.cops[0].pose.p;
            const bool chasing=game.cops[0].active;
            in.interact=interaction;in.jump=jump;in.sprintTap=sprintTap;in.push=push;
            in.punch=punch;in.climbRoof=roofClimb;
            const double tickStart=glfwGetTime();
            game.tick(in);interaction=jump=sprintTap=push=punch=roofClimb=false;
            frameSimMs+=(glfwGetTime()-tickStart)*1000.0;++frameTicks;
            travel+=glm::distance(pos,game.ecs.get<Transform>(game.car).p);
            if(chasing&&game.cops[0].active)patrolDistance+=glm::distance(police,game.cops[0].pose.p);
            if(frame>=warmup){
                peakPeople=std::max(peakPeople,game.telemetry.pedestrians);peakRigs=std::max(peakRigs,game.telemetry.activeRagdolls);
                peakRunovers=std::max(peakRunovers,game.telemetry.runovers);peakEjections=std::max(peakEjections,game.telemetry.ejections);
                peakClimbs=std::max(peakClimbs,game.telemetry.climbs);peakRecoveries=std::max(peakRecoveries,game.telemetry.recoveries);
                peakDrivers=std::max(peakDrivers,game.telemetry.civilianCars);
                peakGlass=std::max(peakGlass,game.telemetry.glassBreaks);
                peakJunctions=std::max(peakJunctions,game.telemetry.junctions);
                peakYields=std::max(peakYields,game.telemetry.driverYields);
                peakRed=std::max(peakRed,game.telemetry.redWaits);
                peakHorns=std::max(peakHorns,game.telemetry.horns);
                peakPushes=std::max(peakPushes,game.telemetry.vehiclePushes);
                peakWater=std::max(peakWater,game.telemetry.waterEntries);
                peakLostParts=std::max(peakLostParts,game.telemetry.partsLost);
                peakSubmergence=std::max(peakSubmergence,game.ecs.get<Vehicle>(game.car).immersion);
                peakSpeed=std::max(peakSpeed,game.telemetry.impactSpeed);
                const auto& tel=game.telemetry;
                peakProps=std::max(peakProps,tel.activeProps);peakPropHits=std::max(peakPropHits,tel.propHits);
                peakBroken=std::max(peakBroken,tel.propsBroken);peakReports=std::max(peakReports,tel.witnessReports);
                peakCops=std::max(peakCops,tel.copsActive);peakRams=std::max(peakRams,tel.copRams);
                peakStars=std::max(peakStars,game.wanted.stars);peakDives=std::max(peakDives,tel.dives);
                peakPanics=std::max(peakPanics,tel.panics);peakFloating=std::max(peakFloating,tel.floatingBodies);
                peakPosts=std::max(peakPosts,tel.postsBroken);peakFires=std::max(peakFires,tel.fires);
                peakExplosions=std::max(peakExplosions,tel.explosions);peakDeaths=std::max(peakDeaths,tel.deaths);
                peakPlayerDeaths=std::max(peakPlayerDeaths,tel.playerDeaths);peakArrests=std::max(peakArrests,tel.arrests);
                peakDoorPulls=std::max(peakDoorPulls,tel.doorPulls);
                peakShots=std::max(peakShots,tel.shotsFired);peakShotHits=std::max(peakShotHits,tel.shotsHit);
                peakTyreBursts=std::max(peakTyreBursts,tel.tyresBurst);
                peakSurrenders=std::max(peakSurrenders,tel.surrenders);peakPunches=std::max(peakPunches,tel.playerPunches);
                peakCopsHit=std::max(peakCopsHit,tel.copsHit);peakCopsOut=std::max(peakCopsOut,tel.copsKnockedOut+tel.copsKilled);
                peakLateral=std::max(peakLateral,tel.peakLateralG);peakHeaviest=std::max(peakHeaviest,tel.heaviestPush);
            }
        }
        if(!alwaysDay)day=std::fmod(day+float(delta)/(o.frames?210.f:300.f),1.f);
        float alpha=simulationClock.alpha();
        auto cam=rig.update(game,alpha,float(delta),!free);
        if(free){
            vec3 f=forward(rig.yaw)*std::cos(rig.pitch)-vec3(0,std::sin(rig.pitch),0);
            cam={freeEye,freeEye+f};
        }
        rain=glm::mix(rain,raining?(rainAmount>0.f?rainAmount:1.f):0.f,1-std::exp(-2.5f*float(delta)));
        if(audio&&paused){
            if(!wasPaused){
                audio->set(0,0);audio->setLayers(0,0);audio->setSiren(0,0);audio->setTraffic(0,0,0);audio->setSurf(0,0);
            }
            previousDistance=-1;
        }
        if(audio&&!paused
#ifdef LUKASX_DISTRICT_APP
           &&sound
#endif
        ){
            auto& v=game.ecs.get<Vehicle>(game.car);
            vec3 toCar=game.ecs.get<Transform>(game.car).p-cam.eye;
            vec3 right=glm::normalize(glm::cross(cam.target-cam.eye,vec3(0,1,0)));
            auto pan=[&](vec3 d){return glm::dot(d,right)/std::max(.1f,glm::length(d));};
            float distance=glm::length(toCar);
            float dv=previousDistance<0?0.f:glm::clamp((distance-previousDistance)/std::max(float(delta),.001f),-60.f,60.f);
            previousDistance=distance;
            audio->set(v.rpm,game.driving()?.32f+.18f*std::abs(in.throttle):.42f/(1.f+distance*.25f));
            audio->setSpatial(pan(toCar),343.f/(343.f+dv));
            const Cop* siren=game.wanted.stars>0?game.nearestCop(cam.eye):nullptr;
            const vec3 toPolice=siren?siren->pose.p-cam.eye:vec3(0,0,1);
            audio->setSiren(siren?.65f/(1.f+glm::length(toPolice)*.065f):0.f,pan(toPolice));
            float trafficGain=0,trafficPan=0,trafficRpm=0;
            for(const auto& driver:game.drivers){
                if(!driver.active)continue;
                const vec3 offset=driver.pose.p-cam.eye;
                const float length=glm::length(offset);
                if(length>90.f)continue;
                const float speed=driver.vehicle.speed;
                const float volume=(.12f+speed*.015f)/(1.f+length*.11f+length*length*.0014f);
                const float relative=glm::dot(forward(driver.pose.yaw)*speed,offset)/std::max(length,.1f);
                const float pitch=(900.f+speed*126.f)*343.f/(343.f+relative);
                trafficGain+=volume;
                trafficPan+=pan(offset)*volume;
                trafficRpm+=pitch*volume;
            }
            const float trafficWeight=std::max(.0001f,trafficGain);
            audio->setTraffic(trafficGain,trafficPan/trafficWeight,trafficRpm/trafficWeight);
            float surf=0;vec3 toWater{};
            const float seaDistance=std::max(0.f,7.f-coastDistance(cam.eye));
            if(seaDistance<95.f){
                surf=.60f/(1.f+seaDistance*.105f);
                const vec2 toward(coastDistance(cam.eye+vec3(3,0,0))-coastDistance(cam.eye-vec3(3,0,0)),
                                  coastDistance(cam.eye+vec3(0,0,3))-coastDistance(cam.eye-vec3(0,0,3)));
                const vec2 dir=glm::length(toward)>1e-4f?glm::normalize(toward):vec2(0,1);
                toWater=vec3(dir.x,0,dir.y)*std::max(seaDistance,.5f);
            }
            for(const auto& lake:LakeBasins){
                const vec3 offset(lake.center.x-cam.eye.x,0,lake.center.y-cam.eye.z);
                const float shore=std::max(0.f,glm::length(offset)-lake.radius*.9f);
                const float quiet=shore<48.f?.23f/(1.f+.11f*shore):0.f;
                if(quiet>surf){surf=quiet;toWater=offset;}
            }
            audio->setSurf(surf,pan(toWater));
            if(game.telemetry.waterEntries>seenWater)audio->splash(.88f,pan(toCar));
            seenWater=game.telemetry.waterEntries;
            // Tyre noise: sideways slip, braking and wheelspin on the driven axle.
            const float rolling=glm::smoothstep(1.5f,18.f,std::abs(v.speed));
            const float roughTyres=(1.f-v.surface)*.22f+(v.burstTyres?.18f:0.f);
            const float squeal=isBoat(v)?0.f:std::abs(v.slide)*.20f*std::min(1.f,std::abs(v.speed)/12.f)+
                (in.brake?.23f*std::abs(v.speed)/12.f:0.f)+v.wheelSpin*.7f+roughTyres*rolling;
            audio->setLayers(glm::clamp(squeal,0.f,1.f),rain*.48f);
            if(game.propHitSerial!=seenProp){
                seenProp=game.propHitSerial;
                audio->impact(game.propHitStrength*.6f,pan(game.propHitPosition-cam.eye),int(ImpactKind::Vehicle));
            }
            if(game.impact.serial!=seenImpact){
                seenImpact=game.impact.serial;
                audio->impact(game.impact.strength,pan(game.impact.position-cam.eye),int(game.impact.kind));
            }
            if(game.meleeSerial!=seenMelee){
                seenMelee=game.meleeSerial;
                audio->impact(game.meleeStrength,pan(game.meleePosition-cam.eye),int(ImpactKind::Pedestrian));
            }
            if(game.glassSerial!=seenGlass){seenGlass=game.glassSerial;audio->glass(pan(game.glassPosition-cam.eye));}
            if(game.shotSerial!=seenShot){
                seenShot=game.shotSerial;
                const vec3 offset=game.shotPosition-cam.eye;
                audio->gunshot(.95f/(1.f+glm::length(offset)*.03f),pan(offset));
            }
            if(game.hornSerial!=seenHorn){
                seenHorn=game.hornSerial;
                const vec3 offset=game.hornPosition-cam.eye;
                audio->horn(.72f/(1.f+glm::length(offset)*.056f),pan(offset));
            }
            if(game.telemetry.recoveries>seenRecoveries)audio->impact(.48f,pan(toCar),int(ImpactKind::Vehicle));
            seenRecoveries=game.telemetry.recoveries;
            if(!game.driving()&&!game.down()&&game.playerTravel-footMark>.76f){
                auto pos=game.focus().p;
                audio->footstep(in.sprint?.60f:.34f,pan(pos-cam.eye),game.world.ground(pos)>.10f);
                footMark=game.playerTravel;
            }
        }
        glfwGetFramebufferSize(w,&W,&H);
        if(W<=0||H<=0){if(o.frames)throw std::runtime_error("invalid benchmark framebuffer");glfwWaitEventsTimeout(.05);continue;}
        if(o.frames&&(W!=o.w||H!=o.h))throw std::runtime_error("framebuffer does not match requested benchmark resolution");
        ++counter;
        if(frameStart-fpsStart>=.25){fps=float(counter/(frameStart-fpsStart));counter=0;fpsStart=frameStart;}
        auto lines=debug?game.debugLines():std::vector<DebugLine>{};
        const double drawStart=glfwGetTime();
        View view{W,H,alpha,alwaysDay?.5f:day,fps,help,float(delta),rain,debug,slow,debug?&lines:nullptr,console?line.c_str():nullptr,pad.connected()};
#ifdef LUKASX_DISTRICT_APP
        view.captureMenu=!o.frames;
        view.english=english;
        const bool captureWithoutHud=cleanCapture&&(mediaPhoto||mediaVideo||media.recording());
        view.hud=!captureWithoutHud;
#endif
#ifdef _WIN32
        if(const auto result=media.takeResult()){
            mediaVerified=result->error.empty();
            mediaNotice=mediaVerified?localizedNotice("VIDEO SALVO","VIDEO SAVED"):localizedNotice("ERRO AO GRAVAR VIDEO","VIDEO RECORDING ERROR");
            mediaNoticeUntil=frameStart+4;
            if(!mediaVerified)std::cerr<<result->error<<'\n';
        }
        view.mediaNotice=media.recording()?"REC":media.finishing()?localizedNotice("SALVANDO MP4","SAVING MP4"):
            frameStart<mediaNoticeUntil?mediaNotice:nullptr;
#endif
        auto st=renderer.draw(game,cam,view);
        const double drawMs=(glfwGetTime()-drawStart)*1000.0;
        bool snap=!o.capture.empty()&&frame==o.captureFrame;
        if(snap)capture(o.capture,W,H);
        if(!o.record.empty()&&frame>=warmup){
            char name[32];std::snprintf(name,sizeof(name),"frame-%05d.ppm",frame-warmup);
            capture(o.record/name,W,H);
        }
#ifdef _WIN32
        try {
            if(mediaPhoto||mediaVideo||(!o.mediaSmoke.empty()&&(frame==10||frame==100))){
                if(!o.mediaSmoke.empty()){
                    if(frame==10){media.photo(0,W,H,o.mediaSmoke/"Foto.png");media.startVideo(o.mediaSmoke/"Gravacao.mp4");}
                    else if(frame==100)media.stopVideo();
                }else{
                    if(mediaPhoto){
                        media.photo(0,W,H,captureFilename(defaultCaptureDirectory("Distrito 07"),".png"));
                        mediaNotice=localizedNotice("FOTO SALVA","SCREENSHOT SAVED");mediaNoticeUntil=frameStart+4;
                    }
                    if(mediaVideo){
                        if(media.recording())media.stopVideo();
                        else if(!media.finishing())media.startVideo(captureFilename(defaultCaptureDirectory("Distrito 07"),".mp4"));
                    }
                }
                mediaPhoto=mediaVideo=false;
            }
            media.recordFrame(0,W,H);
        } catch(const std::exception& error){
            if(!o.mediaSmoke.empty())throw;
            mediaPhoto=mediaVideo=false;
            media.stopVideo();
            mediaNotice=localizedNotice("ERRO NA CAPTURA","CAPTURE ERROR");mediaNoticeUntil=frameStart+4;
            std::cerr<<error.what()<<'\n';
        }
        if(!o.mediaSmoke.empty())std::this_thread::sleep_for(std::chrono::milliseconds(8));
#endif
#ifdef LUKASX_DISTRICT_APP
        if(captureWithoutHud)renderer.drawHud(game,view);
        if(paused)renderer.drawPauseMenu(view,{menuSelection,menuPage,media.recording(),media.finishing(),
            cleanCapture,vsync,sound,raining,win.fullscreen(),alwaysDay,sensitivity,frameStart<mediaNoticeUntil?mediaNotice:nullptr});
#endif
        glfwSwapBuffers(w);
        if(o.frames){
            // Measure the real completed frame, including GPU execution and presentation.
            glFinish();
            GLenum error=glGetError();
            if(error!=GL_NO_ERROR)throw std::runtime_error("OpenGL error "+std::to_string(error));
            if(frame>=warmup&&!snap){
                samples.push_back((glfwGetTime()-frameStart)*1000.0);
                simMs+=frameSimMs;ticksMeasured+=frameTicks;drawCpuMs+=drawMs;actorsMs+=st.actorsMs;
            }
            peakInstances=std::max(peakInstances,st.instances);peakShadows=std::max(peakShadows,st.shadowInstances);
        }
        ++frame;
    }
#ifdef _WIN32
    if(!o.mediaSmoke.empty()){
        if(!mediaVerified||!fs::is_regular_file(o.mediaSmoke/"Foto.png")||!fs::is_regular_file(o.mediaSmoke/"Gravacao.mp4"))
            throw std::runtime_error("media smoke did not produce both files");
        return 0;
    }
#endif
    if(!o.record.empty())return 0;
    if(o.frames){
        if(samples.empty())throw std::runtime_error("benchmark interrupted before samples");
        double sum=0;for(double x:samples)sum+=x;
        size_t under=size_t(std::count_if(samples.begin(),samples.end(),[](double x){return x<=1000./60.;}));
        std::sort(samples.begin(),samples.end());
        auto pct=[&](double p){return samples[size_t(std::ceil(p*double(samples.size())))-1];};
        const size_t tail=std::max<size_t>(1,(samples.size()+99)/100);
        double slowSum=0;for(size_t i=samples.size()-tail;i<samples.size();++i)slowSum+=samples[i];
        std::ostringstream report;
        report<<std::fixed<<std::setprecision(2)
            <<"GPU: "<<glGetString(GL_RENDERER)<<"\nOpenGL: "<<glGetString(GL_VERSION)<<"\n"
            <<W<<"x"<<H<<", shadows "<<o.shadow<<"x"<<o.shadow<<" x 3, VSync off, "
            <<(o.hidden?"hidden":o.windowed?"windowed":"fullscreen")<<"\n"
            <<"Scene: "<<sceneName(o.scene)<<", profile: "
            <<(W==1920&&H==1080&&o.shadow==1024?"Balanced":"Custom")<<"\n"
            <<"Frames: "<<samples.size()<<", warm-up: "<<warmup<<"\n"
            <<"Mean FPS: "<<1000.0*double(samples.size())/sum<<"\n"
            <<"1% low FPS (slowest 1% mean): "<<1000.0*double(tail)/slowSum<<"\n"
            <<"Frame time p50/p95/p99 (ms): "<<pct(.50)<<" / "<<pct(.95)<<" / "<<pct(.99)<<"\n"
            <<"Frames at or below 16.67 ms: "<<100.*double(under)/double(samples.size())<<"%\n"
            <<"Longest frame (ms): "<<samples.back()<<"\n"
            <<"Distance driven (including warm-up): "<<travel<<" m; patrol: "<<patrolDistance<<" m\n"
            <<"Peak NPCs: "<<peakPeople<<"; peak simultaneous ragdolls: "<<peakRigs<<"\n"
            <<"Peak runovers: "<<peakRunovers<<"; peak ejections: "<<peakEjections<<"; peak impact: "<<peakSpeed<<" m/s\n"
            <<"Peak climbs: "<<peakClimbs<<"; peak self-rightings: "<<peakRecoveries<<"\n"
            <<"Peak windshield breaks: "<<peakGlass<<"; civilian vehicles: "<<peakDrivers
            <<"; junctions: "<<peakJunctions<<"; pedestrian yields: "<<peakYields<<"; red-light responses: "<<peakRed
            <<"; horns: "<<peakHorns<<"; vehicle-to-vehicle pushes: "<<peakPushes<<"\n"
            <<"Peak water entries: "<<peakWater<<"; hull immersion: "<<peakSubmergence*100.f
            <<"%; detached parts: "<<peakLostParts<<"\n"
            <<"Rigid props: "<<peakProps<<"; launched: "<<peakPropHits<<"; broken: "<<peakBroken
            <<"; heaviest moved: "<<peakHeaviest<<" kg; peak lateral: "<<peakLateral<<" g\n"
            <<"Wanted stars: "<<peakStars<<"; patrol cars: "<<peakCops<<"; rams: "<<peakRams
            <<"; witness reports: "<<peakReports<<"; dives: "<<peakDives<<"; driver panics: "<<peakPanics
            <<"; floating bodies: "<<peakFloating<<"\n"
            <<"Lamp posts broken: "<<peakPosts<<"; car fires: "<<peakFires<<"; explosions: "<<peakExplosions
            <<"; pedestrian deaths: "<<peakDeaths<<"; player deaths: "<<peakPlayerDeaths
            <<"; arrests: "<<peakArrests<<"; pulled from car: "<<peakDoorPulls<<"\n"
            <<"Shots fired / hit: "<<peakShots<<" / "<<peakShotHits<<"; tyres burst: "<<peakTyreBursts<<"; surrenders: "<<peakSurrenders
            <<"; player punches: "<<peakPunches<<"; officers hit: "<<peakCopsHit<<"; officers down: "<<peakCopsOut<<"\n"
            <<"Peak instances (forward / depth): "<<peakInstances<<" / "<<peakShadows<<"\n"
            // 1.6.1 v4: where the CPU time goes (simulation on the main thread + 2 job workers,
            // rendering single-threaded OpenGL). GPU = the rest of the frame (glFinish wait).
            <<"CPU sim (Game::tick): "<<simMs/double(samples.size())<<" ms/frame, "<<simMs/double(std::max(1,ticksMeasured))
            <<" ms/tick, "<<double(ticksMeasured)/double(samples.size())<<" ticks/frame (120 Hz fixed step)\n"
            <<"CPU render (scene build + GL submit): "<<drawCpuMs/double(samples.size())<<" ms/frame, of which actors "
            <<actorsMs/double(samples.size())<<" ms\n"
            <<"GPU + present wait: "<<std::max(0.,sum/double(samples.size())-simMs/double(samples.size())-drawCpuMs/double(samples.size()))<<" ms/frame\n"
            <<"Un-flips (assisted): "<<game.telemetry.assistedRecoveries<<"; boats sunk: "<<game.telemetry.boatsSunk
            <<"; drownings: "<<game.telemetry.drownings<<"; roadblocks: "<<game.telemetry.roadblocks<<"; PITs: "<<game.telemetry.pits
            <<"; officers on foot: "<<game.telemetry.footOfficers<<"; searches: "<<game.telemetry.searches
            <<"; trees broken: "<<game.telemetry.treesBroken<<"\n";
#ifdef _WIN32
        PROCESS_MEMORY_COUNTERS_EX mem{};
        mem.cb=sizeof(mem);
        if(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem),sizeof(mem)))
            report<<"Peak process working set: "<<double(mem.PeakWorkingSetSize)/(1024.*1024.)<<" MiB\n"
                  <<"Private commit (end): "<<double(mem.PrivateUsage)/(1024.*1024.)<<" MiB\n";
#endif
        std::cout<<report.str();
        if(!o.report.empty()){std::ofstream f(o.report);f<<report.str();if(!f)throw std::runtime_error("could not write report");}
    }
    return 0;
}
}
int guardedRun(int argc,char** argv){
    try{return run(argc,argv);}
    catch(const std::exception& e){
        std::cerr<<"LukasX Engine: "<<e.what()<<'\n';
#ifdef LUKASX_DISTRICT_APP
        bool automated=false;
        for(int i=1;i<argc;++i){
            const std::string_view arg=argv[i];
            if(arg=="--hidden"||arg=="--media-smoke"||arg=="--validate-project")automated=true;
        }
        if(!automated)MessageBoxA(nullptr,e.what(),"Distrito 07",MB_OK|MB_ICONERROR);
#endif
        return 1;
    }
}
#ifdef _WIN32
int runWide(int argc,wchar_t** argv){
    std::vector<std::string> arguments;
    arguments.reserve(size_t(argc));
    for(int i=0;i<argc;++i)arguments.push_back(fs::path(argv[i]).u8string());
    std::vector<char*> pointers;
    pointers.reserve(arguments.size());
    for(auto& argument:arguments)pointers.push_back(argument.data());
    return guardedRun(argc,pointers.data());
}
#ifdef LUKASX_DISTRICT_APP
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int){
    int argc=0;
    auto* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(!argv)return 1;
    const int result=runWide(argc,argv);
    LocalFree(argv);
    return result;
}
#else
int wmain(int argc,wchar_t** argv){return runWide(argc,argv);}
#endif
#else
int main(int argc,char** argv){return guardedRun(argc,argv);}
#endif
