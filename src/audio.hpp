#pragma once
#include <memory>
namespace ax {
class EngineSound {
    struct Device;
    std::unique_ptr<Device> p;
public:
    EngineSound();
    ~EngineSound();
    void set(float rpm,float gain);
    void setSpatial(float pan,float doppler);
    void setLayers(float tire,float rain);
    void setSiren(float gain,float pan);
    void setTraffic(float gain,float pan,float rpm);
    void setSurf(float gain,float pan);
    // SPSC event inputs: call from the thread that updates the listener.
    void impact(float strength,float pan,int kind);
    void glass(float pan);
    void gunshot(float gain,float pan);   // 1.6.1 v3
    void horn(float gain,float pan);
    void splash(float gain,float pan);
    void footstep(float strength,float pan,bool pavement);
    bool active() const;
};
}
