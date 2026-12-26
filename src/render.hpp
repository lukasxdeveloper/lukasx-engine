#pragma once
#include "sim.hpp"
#include <filesystem>
#include <memory>
#include <string>
namespace ax {
struct PauseMenu;
struct Camera {vec3 eye{},target{};float fov=glm::radians(62.f);};
struct RenderStats{int tiles=0,instances=0,shadowInstances=0;double actorsMs=0;};   // 1.6.1 v4: CPU time building the actors
struct View{
    int w=1920,h=1080;
    float alpha=0,clock=0,fps=0;
    bool help=false;
    float dt=0,rain=0;
    bool debug=false,slow=false;
    const std::vector<DebugLine>* debugLines=nullptr;
    const char* consoleLine=nullptr;
    bool gamepad=false;
    bool hud=true;
    unsigned outputFramebuffer=0;
    const char* mediaNotice=nullptr;
    bool captureMenu=false;
    bool english=false;
};
class Renderer {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    Renderer(const std::filesystem::path& dir,int shadowSize);
    ~Renderer();
    RenderStats draw(const Game&,const Camera&,const View&);
    void drawHud(const Game&,const View&);
    void drawPauseMenu(const View&,const PauseMenu&);
    void reload(bool force=false);
    const std::string& assetStatus() const;
};
}
