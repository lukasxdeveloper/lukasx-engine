#include "audio.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

namespace ax {
struct EngineSound::Device {
    std::atomic<float> rpm{900}, gain{0}, pan{0}, doppler{1}, tire{0}, rain{0}, sirenGain{0}, sirenPan{0};
    std::atomic<float> trafficGain{0},trafficPan{0},trafficRpm{900};
    std::atomic<float> surfGain{0},surfPan{0};
    struct Event { float strength=0,pan=0; int kind=0; };
#ifdef _WIN32
    static constexpr int Rate=48000, Length=512;
    static constexpr float Tau=6.28318531f;
    struct Buffer{std::array<short,Length*2> samples{};WAVEHDR header{};bool prepared=false;};
    struct Voice{Event event{};float elapsed=0,lp=0,lp2=0,phase=0,left=0,right=0;bool live=false;};
    std::array<Buffer,4> buffers;
    std::array<Event,64> commands{};
    std::array<Voice,12> voices{};
    std::atomic<unsigned> read{0},write{0};
    HWAVEOUT out=nullptr;
    HANDLE event=nullptr;
    std::atomic<bool> stop{false};
    std::thread worker;
    float phase=0,current=900,amp=0,filtered=0,softNoise=0,currentPan=0,currentTire=0,currentRain=0;
    float siren=0,sirenPhase=0,sirenSweep=0;
    float traffic=0,trafficPhase=0,trafficPitch=900,trafficSide=0;
    float surf=0,surfPhase=0;
    std::uint32_t rng=3738;
    void play(Event x){
        unsigned head=write.load(std::memory_order_relaxed);
        unsigned next=(head+1)%unsigned(commands.size());
        if(!out||next==read.load(std::memory_order_acquire))return;
        commands[head]=x;
        write.store(next,std::memory_order_release);
    }
    void drain(){
        unsigned i=read.load(std::memory_order_relaxed);
        unsigned end=write.load(std::memory_order_acquire);
        while(i!=end){
            Event e=commands[i];
            auto slot=std::find_if(voices.begin(),voices.end(),[](const Voice& v){return !v.live;});
            if(slot==voices.end())
                slot=std::max_element(voices.begin(),voices.end(),[](const Voice& a,const Voice& b){return a.elapsed<b.elapsed;});
            *slot={e,0,0,0,0,std::sqrt((1-e.pan)*.5f),std::sqrt((1+e.pan)*.5f),true};
            i=(i+1)%unsigned(commands.size());
        }
        read.store(i,std::memory_order_release);
    }
    void fill(Buffer& b){
        drain();
        float target=rpm.load(std::memory_order_relaxed)*doppler.load(std::memory_order_relaxed);
        float level=gain.load(std::memory_order_relaxed),targetPan=pan.load(std::memory_order_relaxed);
        float tireLevel=tire.load(std::memory_order_relaxed),rainLevel=rain.load(std::memory_order_relaxed);
        float sirenTarget=sirenGain.load(std::memory_order_relaxed), sirenSide=sirenPan.load(std::memory_order_relaxed);
        const float trafficTarget=trafficGain.load(std::memory_order_relaxed);
        const float trafficPanTarget=trafficPan.load(std::memory_order_relaxed);
        const float trafficRpmTarget=trafficRpm.load(std::memory_order_relaxed);
        const float surfTarget=surfGain.load(std::memory_order_relaxed),surfSide=surfPan.load(std::memory_order_relaxed);
        constexpr float durations[]={.20f,.36f,.43f,.92f,.11f,.14f,.34f,.33f,.63f,.42f};
        constexpr float baseHz[]={68.f,89.f,79.f,37.f,98.f,69.f,1770.f,420.f,52.f,61.f};
        for(int i=0;i<Length;++i){
            current+=(target-current)*.00040f;
            amp+=(level-amp)*.00075f;
            currentPan+=(targetPan-currentPan)*.0010f;
            currentTire+=(tireLevel-currentTire)*.0006f;
            currentRain+=(rainLevel-currentRain)*.0005f;
            phase+=Tau*(current/60.f)/Rate;
            if(phase>Tau)phase-=Tau;
            rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
            float noise=float(rng>>8)*(2.f/16777216.f)-1.f;
            filtered+=(noise-filtered)*.072f;
            softNoise+=(noise-softNoise)*.010f;
            float high=noise-filtered;
            float motor=.34f*std::sin(phase*2)+.17f*std::sin(phase*4+.7f)+
                .11f*std::sin(phase*6)+.05f*std::sin(phase*10)+.08f*std::sin(phase)+
                filtered*(.22f+.22f*(current/6700.f));
            float road=currentTire*(.15f*high+.15f*filtered+.05f*std::sin(phase*12));
            float live=motor*amp+road;
            float left=live*(.73f-currentPan*.27f)+currentRain*(.046f*high+.06f*filtered);
            float right=live*(.73f+currentPan*.27f)+currentRain*(.041f*high-.046f*softNoise);
            surf+=(surfTarget-surf)*.00038f;
            if(surf>.0005f){
                surfPhase+=Tau*.28f/Rate;
                if(surfPhase>Tau)surfPhase-=Tau;
                const float breaking=.44f+.56f*std::max(0.f,std::sin(surfPhase));
                const float wash=surf*breaking*(.28f*softNoise+.17f*filtered+.078f*high);
                left+=wash*(.71f-surfSide*.29f);right+=wash*(.71f+surfSide*.29f);
            }
            traffic+=(trafficTarget-traffic)*.00055f;
            if(traffic>.0005f){
                trafficPitch+=(trafficRpmTarget-trafficPitch)*.0005f;
                trafficSide+=(trafficPanTarget-trafficSide)*.001f;
                trafficPhase+=Tau*trafficPitch/(60.f*Rate);
                if(trafficPhase>Tau)trafficPhase-=Tau;
                const float motorPass=traffic*(.33f*std::sin(trafficPhase*2.f)+.12f*std::sin(trafficPhase*4.f)+.16f*filtered);
                left+=motorPass*(.73f-trafficSide*.27f);right+=motorPass*(.73f+trafficSide*.27f);
            }
            siren+=(sirenTarget-siren)*.0009f;
            if(siren>.001f){
                sirenSweep+=Tau*.81f/Rate;if(sirenSweep>Tau)sirenSweep-=Tau;
                float hz=895.f+276.f*std::sin(sirenSweep);
                sirenPhase+=Tau*hz/Rate;if(sirenPhase>Tau)sirenPhase-=Tau;
                float tone=(.22f*std::sin(sirenPhase)+.069f*std::sin(2*sirenPhase)+
                    .026f*std::sin(3*sirenPhase))*siren;
                left+=tone*(.73f-sirenSide*.27f);right+=tone*(.73f+sirenSide*.27f);
            }
            for(auto& v:voices)if(v.live){
                const int kind=v.event.kind;
                v.elapsed+=1.f/Rate;
                const float t=v.elapsed/durations[kind];
                if(t>=1){v.live=false;continue;}
                v.lp+=(noise-v.lp)*(kind==3?.027f:.075f);
                v.lp2+=(noise-v.lp2)*.016f;
                const float envelope=(1-t)*(1-t);
                const float snap=envelope*std::max(0.f,1.f-t*8);
                v.phase+=Tau*baseHz[kind]*(1.20f-.70f*t)/Rate;
                if(v.phase>Tau)v.phase-=Tau;
                float bass=std::sin(v.phase);
                float x=0;
                if(kind==0) x=envelope*(.37f*bass+.35f*v.lp)+snap*.17f*high;
                else if(kind==1||kind==2)
                    x=envelope*(.37f*bass+.31f*v.lp+.14f*std::sin(v.phase*5.39f))+
                      snap*(.37f*high+.13f*std::sin(v.phase*12.1f));
                else if(kind==3)
                    x=envelope*(.50f*bass+.42f*v.lp+.31f*v.lp2)+snap*(.36f*high+.12f*std::sin(v.phase*8));
                else if(kind==6){
                    const float clicks=.45f+.55f*std::pow(std::max(0.f,std::sin(t*51.f)),8.f);
                    x=envelope*clicks*(.49f*high+.15f*bass+.13f*std::sin(v.phase*1.577f))+.25f*snap*high;
                }else if(kind==7){
                    const float gate=std::min(1.f,30.f*t)*std::min(1.f,12.f*(1.f-t));
                    x=gate*(.32f*bass+.19f*std::sin(v.phase*1.19f)+.066f*std::sin(v.phase*3.f));
                }else if(kind==8){
                    x=envelope*(.40f*v.lp+.18f*std::sin(v.phase*(1.f+.22f*std::sin(t*51.f))))+
                      snap*(.29f*high+.26f*v.lp2);
                }else if(kind==9){
                    // 1.6.1 v3: pistol shot: a hard crack, a short thump and a little room tail.
                    const float crack=std::max(0.f,1.f-t*22.f);
                    x=crack*crack*(1.15f*high+.55f*noise)+envelope*envelope*(.55f*bass+.30f*v.lp)+envelope*.16f*v.lp2;
                }else x=envelope*(.27f*bass+.50f*(kind==4?high:v.lp));
                x*=v.event.strength;
                left+=x*v.left;right+=x*v.right;
            }
            auto pcm=[](float x){return short((x/(1.f+.35f*std::abs(x)))*26000.f);};
            b.samples[size_t(i)*2]=pcm(std::clamp(left,-1.2f,1.2f));
            b.samples[size_t(i)*2+1]=pcm(std::clamp(right,-1.2f,1.2f));
        }
    }
    Device(){
        WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,Rate,4*Rate,4,16,0};
        event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!event)return;
        if(waveOutOpen(&out,WAVE_MAPPER,&fmt,reinterpret_cast<DWORD_PTR>(event),0,CALLBACK_EVENT)!=MMSYSERR_NOERROR){
            out=nullptr;return;
        }
        for(auto& b:buffers){
            b.header.lpData=reinterpret_cast<LPSTR>(b.samples.data());
            b.header.dwBufferLength=DWORD(sizeof(b.samples));
            if(waveOutPrepareHeader(out,&b.header,sizeof(WAVEHDR))!=MMSYSERR_NOERROR)continue;
            b.prepared=true;waveOutWrite(out,&b.header,sizeof(WAVEHDR));
        }
        worker=std::thread([this]{
            while(!stop.load(std::memory_order_relaxed)){
                WaitForSingleObject(event,15);
                for(auto& b:buffers)if(b.prepared&&(b.header.dwFlags&WHDR_DONE)){
                    fill(b);waveOutWrite(out,&b.header,sizeof(WAVEHDR));
                }
            }
        });
    }
    ~Device(){
        stop.store(true,std::memory_order_relaxed);
        if(event)SetEvent(event);
        if(worker.joinable())worker.join();
        if(out){
            waveOutReset(out);
            for(auto& b:buffers)if(b.prepared)waveOutUnprepareHeader(out,&b.header,sizeof(WAVEHDR));
            waveOutClose(out);
        }
        if(event)CloseHandle(event);
    }
    bool active()const{return out!=nullptr;}
#else
    void play(Event){}
    bool active()const{return false;}
#endif
};
EngineSound::EngineSound():p(std::make_unique<Device>()){}
EngineSound::~EngineSound()=default;
void EngineSound::set(float rpm,float gain){
    p->rpm.store(std::clamp(rpm,0.f,7600.f),std::memory_order_relaxed);
    p->gain.store(std::clamp(gain,0.f,1.f),std::memory_order_relaxed);
}
void EngineSound::setSpatial(float pan,float doppler){
    p->pan.store(std::clamp(pan,-1.f,1.f),std::memory_order_relaxed);
    p->doppler.store(std::clamp(doppler,.60f,1.58f),std::memory_order_relaxed);
}
void EngineSound::setLayers(float tire,float rain){
    p->tire.store(std::clamp(tire,0.f,1.f),std::memory_order_relaxed);
    p->rain.store(std::clamp(rain,0.f,1.f),std::memory_order_relaxed);
}
void EngineSound::setSiren(float gain,float pan){
    p->sirenGain.store(std::clamp(gain,0.f,1.f),std::memory_order_relaxed);
    p->sirenPan.store(std::clamp(pan,-1.f,1.f),std::memory_order_relaxed);
}
void EngineSound::setTraffic(float gain,float pan,float rpm){
    p->trafficGain.store(std::clamp(gain,0.f,1.f),std::memory_order_relaxed);
    p->trafficPan.store(std::clamp(pan,-1.f,1.f),std::memory_order_relaxed);
    p->trafficRpm.store(std::clamp(rpm,650.f,4000.f),std::memory_order_relaxed);
}
void EngineSound::setSurf(float gain,float pan){
    p->surfGain.store(std::clamp(gain,0.f,1.f),std::memory_order_relaxed);
    p->surfPan.store(std::clamp(pan,-1.f,1.f),std::memory_order_relaxed);
}
void EngineSound::impact(float strength,float pan,int kind){
    p->play({std::clamp(strength,0.f,1.f),std::clamp(pan,-1.f,1.f),std::clamp(kind,0,3)});
}
void EngineSound::gunshot(float gain,float pan){p->play({std::clamp(gain,0.f,1.f),std::clamp(pan,-1.f,1.f),9});}
void EngineSound::glass(float pan){p->play({.86f,std::clamp(pan,-1.f,1.f),6});}
void EngineSound::horn(float gain,float pan){p->play({std::clamp(gain,0.f,1.f),std::clamp(pan,-1.f,1.f),7});}
void EngineSound::splash(float gain,float pan){p->play({std::clamp(gain,0.f,1.f),std::clamp(pan,-1.f,1.f),8});}
void EngineSound::footstep(float strength,float pan,bool pavement){
    p->play({std::clamp(strength,0.f,1.f),std::clamp(pan,-1.f,1.f),pavement?4:5});
}
bool EngineSound::active()const{return p->active();}
}
