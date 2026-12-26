#include "render.hpp"
#include "pause_menu.hpp"
#include <lukasx/version.hpp>
#include <glad/gl.h>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace ax {
namespace fs=std::filesystem;
namespace {
constexpr float FAR=750.f, NEAR=.16f;
constexpr vec3 splits(34,106,244);
constexpr size_t Passes=7;
const char* names[Passes]={"scene","depth","sky","ui","fx","post","water"};
std::string source(const fs::path& root,const fs::path& path,int depth=0){
    if(depth>4)throw std::runtime_error("include nesting: "+path.string());
    std::ifstream f(root/path);
    if(!f)throw std::runtime_error("missing shader: "+(root/path).string());
    std::string s,line;
    while(std::getline(f,line)){
        if(line.rfind("#include \"",0)==0 && line.size()>11 && line.back()=='"'){
            fs::path child=line.substr(10,line.size()-11);
            s+=source(root,child,depth+1);
        }else s+=line+'\n';
    }
    return s;
}
GLuint compile(const fs::path& root,const std::string& name,GLenum stage){
    auto str=source(root,name); const char* s=str.c_str();
    GLuint id=glCreateShader(stage);
    glShaderSource(id,1,&s,nullptr);glCompileShader(id);
    GLint ok=0;glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
    if(ok)return id;
    GLint n=0;glGetShaderiv(id,GL_INFO_LOG_LENGTH,&n);
    std::string log(size_t(std::max(1,n)),0);glGetShaderInfoLog(id,n,nullptr,log.data());
    glDeleteShader(id);
    throw std::runtime_error(name+": "+log);
}
struct Program{
    GLuint id=0; GLint vp=-1,view=-1,light=-1,eye=-1,sun=-1,inv=-1,split=-1,texel=-1,viewport=-1,lamp=-1,carDir=-1,rain=-1,time=-1,mode=-1,flash=-1,slow=-1;
    GLint waterLevel=-1,waves=-1,basin=-1;
    Program()=default;
    ~Program(){if(id)glDeleteProgram(id);}
    Program(const Program&)=delete;
    Program& operator=(const Program&)=delete;
    Program(Program&& x)noexcept{*this=std::move(x);}
    Program& operator=(Program&& x)noexcept{
        std::swap(id,x.id);vp=x.vp;view=x.view;light=x.light;eye=x.eye;sun=x.sun;inv=x.inv;split=x.split;texel=x.texel;viewport=x.viewport;lamp=x.lamp;carDir=x.carDir;rain=x.rain;time=x.time;mode=x.mode;flash=x.flash;slow=x.slow;
        waterLevel=x.waterLevel;waves=x.waves;basin=x.basin;return *this;
    }
    Program(const fs::path& root,std::string name){
        GLuint vs=0,ps=0;
        try{vs=compile(root,name+".vert",GL_VERTEX_SHADER);ps=compile(root,name+".frag",GL_FRAGMENT_SHADER);}
        catch(...){if(vs)glDeleteShader(vs);throw;}
        id=glCreateProgram();glAttachShader(id,vs);glAttachShader(id,ps);glLinkProgram(id);
        glDeleteShader(vs);glDeleteShader(ps);
        GLint ok=0;glGetProgramiv(id,GL_LINK_STATUS,&ok);
        if(!ok){
            GLint n=0;glGetProgramiv(id,GL_INFO_LOG_LENGTH,&n);std::string log(size_t(std::max(1,n)),0);
            glGetProgramInfoLog(id,n,nullptr,log.data());glDeleteProgram(id);id=0;
            throw std::runtime_error(name+" link: "+log);
        }
        auto u=[&](const char* k){return glGetUniformLocation(id,k);};
        vp=u("vp");view=u("view");light=u(name=="scene"?"lightVP[0]":"light");eye=u("eye");sun=u("sun");
        inv=u("invVP");split=u("splits");texel=u("shadowTexel");viewport=u("viewport");lamp=u("carLamp");carDir=u("carDir");
        rain=u("rainAmount");time=u("sceneTime");mode=u("postMode");flash=u("impactFlash");slow=u("slowMotion");
        waterLevel=u("level");waves=u("waveSet[0]");basin=u("basin");
    }
};
struct Assets{
    fs::path root;
    std::array<Program,Passes> programs;
    std::vector<fs::file_time_type> times;
    std::string status;
    explicit Assets(fs::path p):root(std::move(p)){reload(true,true);}
    void reload(bool force,bool startup=false){
        std::vector<fs::file_time_type> current;
        auto add=[&](const std::string& s){std::error_code ec;current.push_back(fs::last_write_time(root/s,ec));};
        for(auto n:names){add(std::string(n)+".vert");add(std::string(n)+".frag");}
        add("atmosphere.glsl");
        add("surface_detail.glsl");
        add("vegetation.glsl");
        if(!force&&times==current)return;
        times=std::move(current);
        try{
            std::array<Program,Passes> next;
            for(size_t i=0;i<next.size();++i)next[i]=Program(root,names[i]);
            programs=std::move(next);status=startup?"":"SHADERS RECARREGADOS";
            if(!startup)std::cout<<"Shaders reloaded"<<std::endl;
        }catch(const std::exception& e){
            if(startup)throw;
            status="ERRO GLSL / VEJA O TERMINAL";std::cerr<<e.what()<<'\n';
        }
    }
};
struct Frustum{
    std::array<vec4,6> planes;
    explicit Frustum(const mat4& m){
        auto t=glm::transpose(m);
        for(int i=0;i<3;++i){planes[i*2]=t[3]+t[i];planes[i*2+1]=t[3]-t[i];}
    }
    bool visible(Bounds b)const{
        for(auto p:planes){
            vec3 v(p.x>0?b.hi.x:b.lo.x,p.y>0?b.hi.y:b.lo.y,p.z>0?b.hi.z:b.lo.z);
            if(glm::dot(vec3(p),v)+p.w<0)return false;
        }
        return true;
    }
};
struct Vertex{vec3 pos,normal;};
std::array<Vertex,36> cube(){
    std::array<Vertex,36> vs{};int k=0;
    for(int a=0;a<3;++a)for(float s:{1.f,-1.f}){
        vec3 n(0),u(0),v(0);n[a]=s;u[(a+1)%3]=1;v[(a+2)%3]=s;
        for(vec2 p:{vec2(-1,-1),vec2(1,-1),vec2(1,1),vec2(-1,-1),vec2(1,1),vec2(-1,1)})
            vs[k++]={.5f*(n+u*p.x+v*p.y),n};
    }
    return vs;
}
using VertexRange = std::pair<GLint,GLsizei>;
constexpr std::size_t meshCount=static_cast<std::size_t>(ItemMesh::Count);
void face(std::vector<Vertex>& out,vec3 a,vec3 b,vec3 c){
    const vec3 n=glm::normalize(glm::cross(b-a,c-a));
    for(const vec3 p:{a,b,c})out.push_back({p,n});
}
void quad(std::vector<Vertex>& out,vec3 a,vec3 b,vec3 c,vec3 d){
    face(out,a,b,c);face(out,a,c,d);
}
struct BodyRing {float y,frontWidth,rearWidth,z,corner;};
void bodyMesh(std::vector<Vertex>& out,const std::array<BodyRing,4>& rings){
    std::array<std::array<vec3,8>,4> vertices{};
    for(std::size_t i=0;i<rings.size();++i){
        const auto [y,front,rear,z,corner]=rings[i];
        vertices[i]={{{-front+corner,y,-z},{front-corner,y,-z},{front,y,-z+corner},
                      {rear,y,z-corner},{rear-corner,y,z},{-rear+corner,y,z},
                      {-rear,y,z-corner},{-front,y,-z+corner}}};
    }
    for(std::size_t side=0;side<8;++side){
        const auto next=(side+1)%8;
        for(std::size_t i=1;i<rings.size();++i)
            quad(out,vertices[i-1][side],vertices[i][side],vertices[i][next],vertices[i-1][next]);
    }
    const auto& bottom=vertices.front();const auto& top=vertices.back();
    for(std::size_t i=1;i+1<bottom.size();++i){
        face(out,bottom[0],bottom[i],bottom[i+1]);
        face(out,top[0],top[i+1],top[i]);
    }
}
void tyreMesh(std::vector<Vertex>& out){
    constexpr int sides=16;
    constexpr std::array<vec2,4> profile{{{-.5f,.40f},{-.35f,.50f},{.35f,.50f},{.5f,.40f}}};
    std::array<std::array<vec3,sides>,4> vertices{};
    for(std::size_t i=0;i<profile.size();++i)for(int side=0;side<sides;++side){
        const float a=float(side)*2*PI/float(sides);
        vertices[i][side]={profile[i].x,std::cos(a)*profile[i].y,std::sin(a)*profile[i].y};
    }
    for(int side=0;side<sides;++side){
        const int next=(side+1)%sides;
        for(std::size_t i=1;i<profile.size();++i)
            quad(out,vertices[i-1][side],vertices[i-1][next],vertices[i][next],vertices[i][side]);
        face(out,{-.5f,0,0},vertices.front()[next],vertices.front()[side]);
        face(out,{.5f,0,0},vertices.back()[side],vertices.back()[next]);
    }
}
void canopyMesh(std::vector<Vertex>& out,bool cone){
    constexpr int sides=7;
    std::array<vec3,sides> bottom{},middle{};
    for(int i=0;i<sides;++i){
        const float a=float(i)*2*PI/sides;
        const float radius=i%2==0?.50f:.44f;
        const vec3 radial(std::cos(a),0,std::sin(a));
        bottom[i]=radial*(cone?radius*.98f:radius*.64f)+vec3(0,cone?-.47f:-.33f,0);
        middle[i]=radial*radius+vec3(0,cone?-.28f:.08f+float(i%3)*.038f,0);
    }
    const vec3 peak=cone?vec3(.035f,.5f,.02f):vec3(-.07f,.49f,.04f);
    for(int i=0;i<sides;++i){
        const int next=(i+1)%sides;
        face(out,{0,-.5f,0},bottom[i],bottom[next]);
        quad(out,bottom[i],middle[i],middle[next],bottom[next]);
        face(out,middle[i],peak,middle[next]);
    }
}
void grassMesh(std::vector<Vertex>& out){
    for(int i=0;i<5;++i){
        const float angle=float(i)*2.399963f;
        const vec3 outward(std::cos(angle),0,std::sin(angle));
        const vec3 tangent(-outward.z,0,outward.x);
        const vec3 start=outward*.10f+vec3(0,-.5f,0);
        const vec3 mid=outward*(.13f+float(i%3)*.035f)+vec3(0,-.04f,0);
        const vec3 tip=outward*(.30f+float(i%3)*.064f)+vec3(0,.30f+float(i%3)*.095f,0);
        const vec3 left=start-tangent*.045f,right=start+tangent*.045f;
        const vec3 middleLeft=mid-tangent*.066f,middleRight=mid+tangent*.066f;
        quad(out,left,right,middleRight,middleLeft);
        quad(out,middleLeft,middleRight,right,left);
        face(out,middleLeft,middleRight,tip);
        face(out,middleRight,middleLeft,tip);
    }
}
void boulderMesh(std::vector<Vertex>& out){
    constexpr std::array<vec3,8> shoulders{{
        {-.34f,.10f,-.48f},{.13f,.16f,-.50f},{.42f,.24f,-.27f},{.47f,.13f,.15f},
        {.25f,.02f,.45f},{-.14f,.19f,.49f},{-.48f,.04f,.27f},{-.50f,-.08f,-.17f}
    }};
    std::array<vec3,8> foot{},crown{};
    for(size_t i=0;i<shoulders.size();++i){
        const vec3 p=shoulders[i];
        foot[i]={p.x*.84f-.01f,-.79f+p.y*.48f,p.z*.85f+.035f};
        crown[i]={p.x*.68f+.07f,.37f+p.y*.58f,p.z*.66f-.047f};
    }
    for(size_t i=0;i<shoulders.size();++i){
        const size_t next=(i+1)%shoulders.size();
        quad(out,foot[i],shoulders[i],shoulders[next],foot[next]);
        quad(out,shoulders[i],crown[i],crown[next],shoulders[next]);
        face(out,{.04f,.48f,-.065f},crown[next],crown[i]);
        face(out,{0,-.78f,0},foot[i],foot[next]);
    }
}
GLuint materialGrain(){
    constexpr int size=128;
    std::array<std::uint8_t,size*size*4> pixels{};
    const auto noise=[](int x,int y){
        std::uint32_t n=std::uint32_t(x)*2246822519u+std::uint32_t(y)*3266489917u+374761393u;
        n=(n^(n>>13))*1274126177u;
        return float(n>>8)/16777215.f;
    };
    const auto smooth=[](float t){return t*t*(3.f-2.f*t);};
    const auto field=[&](int x,int y,int cell){
        const int cells=size/cell;
        const int x0=x/cell,y0=y/cell,x1=(x0+1)%cells,y1=(y0+1)%cells;
        const float fx=smooth(float(x%cell)/float(cell)),fy=smooth(float(y%cell)/float(cell));
        return glm::mix(glm::mix(noise(x0,y0),noise(x1,y0),fx),glm::mix(noise(x0,y1),noise(x1,y1),fx),fy);
    };
    for(int y=0;y<size;++y)for(int x=0;x<size;++x){
        const auto at=size_t((y*size+x)*4);
        pixels[at]=std::uint8_t(255.f*noise(x+27,y+53));
        pixels[at+1]=std::uint8_t(255.f*field(x,y,4));
        pixels[at+2]=std::uint8_t(255.f*(field(x,y,16)*.55f+field(x,y,8)*.45f));
        pixels[at+3]=std::uint8_t(255.f*glm::smoothstep(.56f,.91f,field(x,y,2)));
    }
    GLuint texture=0;
    glCreateTextures(GL_TEXTURE_2D,1,&texture);
    glTextureStorage2D(texture,8,GL_RGBA8,size,size);
    glTextureSubImage2D(texture,0,0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    glTextureParameteri(texture,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(texture,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glGenerateTextureMipmap(texture);
    return texture;
}
// Each layer stores a colour mask, two height slopes and a material accent.
GLuint surfaceDetails(){
    constexpr int size=256, layers=5;
    std::vector<std::uint8_t> pixels(size*size*4*layers);
    std::vector<vec3> sample(size*size);
    const auto lattice=[](int x,int y,int seed){
        std::uint32_t n=std::uint32_t(x)*2246822519u+std::uint32_t(y)*3266489917u+std::uint32_t(seed)*668265263u;
        n=(n^(n>>13))*1274126177u;
        return float((n^(n>>16))>>8)/16777215.f;
    };
    const auto noise=[&](float x,float y,int columns,int rows,int seed){
        const int i=int(x*float(columns)),j=int(y*float(rows));
        const int ni=(i+1)%columns,nj=(j+1)%rows;
        const float a=glm::smoothstep(0.f,1.f,x*float(columns)-float(i));
        const float b=glm::smoothstep(0.f,1.f,y*float(rows)-float(j));
        return glm::mix(glm::mix(lattice(i,j,seed),lattice(ni,j,seed),a),
                        glm::mix(lattice(i,nj,seed),lattice(ni,nj,seed),a),b);
    };
    for(int layer=0;layer<layers;++layer){
        for(int y=0;y<size;++y)for(int x=0;x<size;++x){
            const float u=float(x)/size,v=float(y)/size;
            const float fine=noise(u,v,64,64,layer+13);
            const float grain=noise(u,v,32,32,layer+32);
            const float patches=noise(u,v,8,8,layer+49);
            float height=grain, colour=grain*.45f+patches*.55f, accent=patches;
            switch(layer){
            case 0:{ // Grass tufts and gaps between them.
                const float blades=noise(u,v,72,36,18);
                height=.61f*blades+.39f*grain;
                colour=.55f*height+.45f*patches;
                accent=glm::smoothstep(.28f,.65f,patches);
                break;}
            case 1:{ // Grain, fracture lines and pale inclusions.
                const float vein=std::abs(std::sin(2.f*PI*(u*3.f+v*2.f+.49f*patches+.16f*grain)));
                const float fracture=glm::smoothstep(.03f,.28f,vein);
                height=.38f*grain+.24f*fine+.38f*fracture;
                colour=.48f*patches+.34f*height+.18f*fine;
                accent=1.f-fracture;
                break;}
            case 2:{ // Vertical bark ridges, with slower variation along the trunk.
                const float ridge=noise(u,v,56,4,37);
                const float grainLong=noise(u,v,64,13,21);
                height=.64f*ridge+.26f*grainLong+.10f*fine;
                colour=.60f*height+.40f*patches;
                accent=glm::smoothstep(.34f,.72f,1.f-ridge);
                break;}
            case 3:{ // Needle and leaf clusters.
                const float clump=noise(u,v,24,19,79);
                height=.66f*clump+.34f*fine;
                colour=.54f*clump+.29f*fine+.17f*patches;
                accent=glm::smoothstep(.31f,.75f,clump);
                break;}
            case 4:{ // Fine sand grain and parallel ridges shaped by the wind.
                const float ridge=.5f+.5f*std::sin(2.f*PI*(v*14.f+u*2.f+.34f*patches));
                height=.55f*fine+.26f*grain+.19f*ridge;
                colour=.45f*fine+.21f*grain+.20f*patches+.14f*ridge;
                accent=glm::smoothstep(.52f,.83f,grain);
                break;}
            }
            sample[size_t(y*size+x)]={colour,height,accent};
        }
        const auto at=[&](int x,int y){return sample[size_t(((y+size)%size)*size+(x+size)%size)];};
        const auto byte=[](float v){return std::uint8_t(std::clamp(v,0.f,1.f)*255.f+.5f);};
        for(int y=0;y<size;++y)for(int x=0;x<size;++x){
            const vec3 centre=at(x,y);
            const size_t i=size_t(((layer*size+y)*size+x)*4);
            pixels[i]=byte(centre.x);
            pixels[i+1]=byte(.5f+.92f*(at(x+1,y).y-at(x-1,y).y));
            pixels[i+2]=byte(.5f+.92f*(at(x,y+1).y-at(x,y-1).y));
            pixels[i+3]=byte(centre.z);
        }
    }
    GLuint texture=0;
    glCreateTextures(GL_TEXTURE_2D_ARRAY,1,&texture);
    glTextureStorage3D(texture,9,GL_RGBA8,size,size,layers);
    glTextureSubImage3D(texture,0,0,0,0,size,size,layers,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    glTextureParameteri(texture,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(texture,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glGenerateTextureMipmap(texture);
    return texture;
}
std::vector<Vertex> instanceGeometry(std::array<VertexRange,meshCount>& ranges){
    const auto boxVertices=cube();
    std::vector<Vertex> verts(boxVertices.begin(),boxVertices.end());
    ranges[0]={0,GLsizei(verts.size())};
    const auto append=[&](ItemMesh kind,const auto& generate){
        const auto first=verts.size();
        generate(verts);
        ranges[static_cast<std::size_t>(kind)]={GLint(first),GLsizei(verts.size()-first)};
    };
    append(ItemMesh::Panel,[](auto& out){
        bodyMesh(out,{{{-.5f,.44f,.44f,.46f,.10f},{-.34f,.5f,.5f,.50f,.095f},
                       {.27f,.5f,.5f,.50f,.095f},{.5f,.45f,.45f,.47f,.095f}}});
    });
    append(ItemMesh::Nose,[](auto& out){
        bodyMesh(out,{{{-.5f,.38f,.45f,.46f,.11f},{-.20f,.44f,.5f,.50f,.12f},
                       {.29f,.43f,.5f,.50f,.12f},{.5f,.36f,.46f,.47f,.12f}}});
    });
    append(ItemMesh::Tail,[](auto& out){
        bodyMesh(out,{{{-.5f,.45f,.38f,.46f,.11f},{-.20f,.50f,.44f,.50f,.12f},
                       {.29f,.50f,.43f,.50f,.12f},{.5f,.46f,.36f,.47f,.12f}}});
    });
    append(ItemMesh::Tyre,tyreMesh);
    append(ItemMesh::Canopy,[](auto& out){canopyMesh(out,false);});
    append(ItemMesh::Conifer,[](auto& out){canopyMesh(out,true);});
    append(ItemMesh::Grass,grassMesh);
    append(ItemMesh::Boulder,boulderMesh);
    return verts;
}
mat4 lightMatrix(const Camera& cam,float aspect,vec3 sun,float start,float end,int res){
    vec3 f=glm::normalize(cam.target-cam.eye);
    float tangent=std::tan(cam.fov*.5f);
    float radius=std::ceil(std::sqrt(std::pow((end-start)*.5f,2.f)+std::pow(end*tangent,2.f)*(1+aspect*aspect))+3.f);
    vec3 center=cam.eye+f*((start+end)*.5f);
    vec3 axis=std::abs(sun.y)>.97f?vec3(0,0,1):vec3(0,1,0);
    mat4 rotation=glm::lookAt(sun,vec3(0),axis);
    vec3 c=vec3(rotation*vec4(center,1));
    float tex=2*radius/float(res);
    vec3 snapped(std::round(c.x/tex)*tex,std::round(c.y/tex)*tex,c.z);
    center=vec3(glm::inverse(rotation)*vec4(snapped,1));
    float extent=radius+140;
    return glm::ortho(-radius,radius,-radius,radius,.1f,2*extent)*
           glm::lookAt(center+sun*extent,center,axis);
}
struct UiVertex{vec2 xy;vec4 c;};
struct FxVertex{vec3 p;vec4 c;};
struct Spark{vec3 p{},v{};float life=0,initial=1;bool blue=false;};
const char* scenarioName(Scenario s,bool english){
    const auto tr=[&](const char* pt,const char* en){return english?en:pt;};
    switch(s){
    case Scenario::Runover:return tr("ATROPELAMENTO","PEDESTRIAN IMPACT");
    case Scenario::Crash:return tr("COLISAO EM ALTA VELOCIDADE","HIGH-SPEED COLLISION");
    case Scenario::Pursuit:return tr("PERSEGUICAO","PURSUIT");
    case Scenario::Blast:return tr("ONDA DE IMPACTO","BLAST WAVE");
    case Scenario::Rollover:return tr("RECUPERACAO DE CAPOTAMENTO","ROLLOVER RECOVERY");
    case Scenario::Push:return tr("IMPACTO ENTRE CARROS","VEHICLE COLLISION");
    case Scenario::Coast:return tr("COSTA / MAR ABERTO","COAST / OPEN SEA");
    case Scenario::Lake:return tr("LAGO / BACIA DO DISTRITO","DISTRITO LAKE");
    case Scenario::Weight:return tr("LABORATORIO DE MASSA","MASS TEST");
    case Scenario::Boat:return tr("LANCHA / MAR ABERTO","SPEEDBOAT / OPEN SEA");
    case Scenario::Brawl:return tr("BRIGA / EMPURRAO","BRAWL / SHOVE");
    case Scenario::Theft:return tr("REVANCHE / ROUBO DE CARRO","REVENGE / CAR THEFT");
    case Scenario::City:return tr("CIDADE ABERTA","OPEN CITY");
    case Scenario::Post:return tr("POSTE / BATIDA","LAMP POST CRASH");
    case Scenario::Wreck:return tr("CARRO EM CHAMAS / EXPLOSAO","CAR FIRE / EXPLOSION");
    case Scenario::Police:return tr("POLICIA A PE / PRISAO","POLICE ON FOOT / ARREST");
    case Scenario::Death:return tr("MORTE / HOSPITAL","DEATH / HOSPITAL");
    case Scenario::Surrender:return tr("RENDICAO / FIQUE PARADO","SURRENDER / STAND STILL");
    case Scenario::Shootout:return tr("TIROTEIO / POLICIA ARMADA","ARMED POLICE");
    case Scenario::CopFight:return tr("BATER NA POLICIA","FIGHT AN OFFICER");
    case Scenario::Island:return tr("ILHA / ESTRADA ATE O MAR","ISLAND / ROAD TO THE SEA");
    case Scenario::Corner:return tr("CURVA A 40 KM/H","CORNER AT 40 KM/H");
    case Scenario::Unflip:return tr("DESVIRAR / CARRO CAPOTADO","RIGHT OVERTURNED CAR");
    case Scenario::Tumble:return tr("RAGDOLL / ATROPELAMENTO NO CAPO","RAGDOLL / HOOD IMPACT");
    case Scenario::Sink:return tr("AGUAS PERIGOSAS / BARCO AFUNDANDO","DANGEROUS WATER / BOAT SINKING");
    case Scenario::Drown:return tr("FOLEGO / AFOGAMENTO","BREATH / DROWNING");
    case Scenario::Manhunt:return tr("PERSEGUICAO 3 ESTRELAS / BLOQUEIO","THREE STARS / ROADBLOCK");
    case Scenario::Forest:return tr("FLORESTA DA PENINSULA","PENINSULA FOREST");
    case Scenario::Mountain:return tr("SERRA / ESTRADA DA MONTANHA","MOUNTAIN ROAD");
    }
    return "DISTRITO 07";
}
std::string_view policeRadio(std::string_view line,bool english){
    if(!english)return line;
    constexpr std::pair<std::string_view,std::string_view> messages[]={
        {"CENTRAL: SUSPEITO IDENTIFICADO. PARADO, POLICIA!","DISPATCH: SUSPECT IDENTIFIED. STOP, POLICE!"},
        {"CENTRAL: PERSEGUICAO AUTORIZADA. PODEM ABALROAR","DISPATCH: PURSUIT AUTHORIZED. RAM IF NEEDED"},
        {"CENTRAL: TODAS AS UNIDADES. MONTEM BLOQUEIOS","DISPATCH: ALL UNITS. SET UP ROADBLOCKS"},
        {"CENTRAL: REFORCOS A CAMINHO","DISPATCH: BACKUP ON THE WAY"},
        {"CENTRAL: PRIORIDADE MAXIMA. TODAS AS VIATURAS","DISPATCH: TOP PRIORITY. ALL PATROL CARS"},
        {"CENTRAL: PERDEMOS CONTATO. VASCULHEM A AREA","DISPATCH: LOST VISUAL. SEARCH THE AREA"},
        {"UNIDADE: SUSPEITO AVISTADO DE NOVO!","UNIT: SUSPECT SPOTTED AGAIN!"},
        {"CENTRAL: BUSCA ENCERRADA. TODAS AS UNIDADES LIBERADAS","DISPATCH: SEARCH ENDED. ALL UNITS CLEAR"},
        {"CENTRAL: BLOQUEIO MONTADO A FRENTE","DISPATCH: ROADBLOCK SET UP AHEAD"},
        {"CENTRAL: POLICIAL A PE A CAMINHO","DISPATCH: OFFICER ON FOOT RESPONDING"},
        {"UNIDADE: MANOBRA PIT!","UNIT: PIT MANEUVER!"},
    };
    for(const auto& [pt,en]:messages)if(line==pt)return en;
    return line;
}
const char* impactName(ImpactKind kind){
    switch(kind){
    case ImpactKind::Pedestrian:return "ATROPELAMENTO";
    case ImpactKind::Vehicle:return "COLISAO";
    case ImpactKind::Ejection:return "MOTORISTA ARREMESSADO";
    case ImpactKind::Blast:return "ONDA DE IMPACTO";
    }
    return "IMPACTO";
}
float random01(uint32_t& s){
    s^=s<<13;s^=s>>17;s^=s<<5;return float(s>>8)/16777216.f;
}
const unsigned char* glyph(char c){
    static constexpr unsigned char letters[][5]={
        {0x7e,0x11,0x11,0x11,0x7e},{0x7f,0x49,0x49,0x49,0x36},{0x3e,0x41,0x41,0x41,0x22},
        {0x7f,0x41,0x41,0x22,0x1c},{0x7f,0x49,0x49,0x49,0x41},{0x7f,0x09,0x09,0x09,0x01},
        {0x3e,0x41,0x49,0x49,0x7a},{0x7f,0x08,0x08,0x08,0x7f},{0x41,0x41,0x7f,0x41,0x41},
        {0x20,0x40,0x41,0x3f,0x01},{0x7f,0x08,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},
        {0x7f,0x02,0x0c,0x02,0x7f},{0x7f,0x04,0x08,0x10,0x7f},{0x3e,0x41,0x41,0x41,0x3e},
        {0x7f,0x09,0x09,0x09,0x06},{0x3e,0x41,0x51,0x21,0x5e},{0x7f,0x09,0x19,0x29,0x46},
        {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7f,0x01,0x01},{0x3f,0x40,0x40,0x40,0x3f},
        {0x1f,0x20,0x40,0x20,0x1f},{0x7f,0x20,0x18,0x20,0x7f},{0x63,0x14,0x08,0x14,0x63},
        {0x03,0x04,0x78,0x04,0x03},{0x61,0x51,0x49,0x45,0x43}};
    static constexpr unsigned char digits[][5]={
        {0x3e,0x51,0x49,0x45,0x3e},{0x00,0x42,0x7f,0x40,0x00},{0x42,0x61,0x51,0x49,0x46},
        {0x21,0x41,0x45,0x4b,0x31},{0x18,0x14,0x12,0x7f,0x10},{0x27,0x45,0x45,0x45,0x39},
        {0x3c,0x4a,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},{0x36,0x49,0x49,0x49,0x36},
        {0x06,0x49,0x49,0x29,0x1e}};
    static constexpr unsigned char other[][5]={{0,0,0,0,0},{0,0,0x24,0,0},{0x20,0x10,0x08,0x04,0x02},{0x08,0x08,0x08,0x08,0x08},{0,0,0x40,0,0},{0x08,0x08,0x3e,0x08,0x08},{0,0,0x5f,0,0}};
    if(c>='A'&&c<='Z')return letters[c-'A'];
    if(c>='0'&&c<='9')return digits[c-'0'];
    return other[c==':'?1:c=='/'?2:c=='-'?3:c=='.'?4:c=='+'?5:c=='!'?6:0];
}
struct Hud{
    std::vector<UiVertex> v;
    float scale=1;
    void tri(vec2 a,vec2 b,vec2 c,vec4 color){v.push_back({a*scale,color});v.push_back({b*scale,color});v.push_back({c*scale,color});}
    void rect(float x,float y,float w,float h,vec4 c){
        vec2 a(x,y),b(x+w,y),d(x,y+h),e(x+w,y+h);tri(a,b,e,c);tri(a,e,d,c);
    }
    void text(float x,float y,float s,std::string_view value,vec4 c){
        for(char ch:value){
            auto g=glyph(ch);
            for(int i=0;i<5;++i)for(int j=0;j<7;){
                if(!(g[i]&(1<<j))){++j;continue;}
                int end=j+1;while(end<7&&(g[i]&(1<<end)))++end;
                rect(x+float(i)*s,y+float(j)*s,s,float(end-j)*s,c);j=end;
            }
            x+=6*s;
        }
    }
};
}

struct Renderer::Impl {
    Assets assets;
    int shadowSize;
    GLuint mesh=0,vertex=0,instance=0,empty=0,hudVAO=0,hudVBO=0,shadow=0,fbo=0;
    GLuint fxVAO=0,fxVBO=0,frameFbo=0,frameColor=0,frameDepth=0;
    GLuint bloomFbo[2]{},bloomTex[2]{};
    GLuint waterVAO=0,waterVertex=0,waterIndices=0;
    struct WaterPatch {Bounds bounds;WaterKind basin;bool surface;std::uint32_t first,count;};
    std::vector<WaterPatch> waterPatches;
    int renderW=0,renderH=0;
    std::vector<Item> batch;
    std::array<VertexRange,meshCount> meshRanges{};
    std::array<std::vector<Item>,meshCount> actorMeshes,staticMeshes;
    GLuint grain=0,details=0;
    std::vector<FxVertex> fx;
    std::array<Spark,96> sparks{};
    size_t nextSpark=0;
    uint32_t lastSerial=0;
    float sceneTime=0,impactPulse=0,impactLabel=0,lastAge=0;
    Hud hud;
    explicit Impl(const fs::path& dir,int res):assets(dir),shadowSize(res){
        glCreateVertexArrays(1,&mesh);glCreateBuffers(1,&vertex);glCreateBuffers(1,&instance);
        const auto verts=instanceGeometry(meshRanges);
        glNamedBufferStorage(vertex,GLsizeiptr(verts.size()*sizeof(Vertex)),verts.data(),0);
        glVertexArrayVertexBuffer(mesh,0,vertex,0,sizeof(Vertex));
        glVertexArrayVertexBuffer(mesh,1,instance,0,sizeof(Item));
        auto att=[](GLuint vao,GLuint a,GLint sz,GLuint off,GLuint binding){
            glEnableVertexArrayAttrib(vao,a);
            glVertexArrayAttribFormat(vao,a,sz,GL_FLOAT,GL_FALSE,off);
            glVertexArrayAttribBinding(vao,a,binding);
        };
        att(mesh,0,3,offsetof(Vertex,pos),0);att(mesh,1,3,offsetof(Vertex,normal),0);
        for(GLuint i=0;i<4;++i)att(mesh,2+i,4,GLuint(offsetof(Item,model)+i*sizeof(vec4)),1);
        att(mesh,6,4,offsetof(Item,tint),1);glVertexArrayBindingDivisor(mesh,1,1);
        glCreateVertexArrays(1,&empty);
        glCreateVertexArrays(1,&hudVAO);glCreateBuffers(1,&hudVBO);
        glVertexArrayVertexBuffer(hudVAO,0,hudVBO,0,sizeof(UiVertex));
        att(hudVAO,0,2,offsetof(UiVertex,xy),0);att(hudVAO,1,4,offsetof(UiVertex,c),0);
        glCreateVertexArrays(1,&fxVAO);glCreateBuffers(1,&fxVBO);
        glVertexArrayVertexBuffer(fxVAO,0,fxVBO,0,sizeof(FxVertex));
        att(fxVAO,0,3,offsetof(FxVertex,p),0);att(fxVAO,1,4,offsetof(FxVertex,c),0);
        glCreateFramebuffers(1,&frameFbo);glCreateFramebuffers(2,bloomFbo);
        glCreateTextures(GL_TEXTURE_2D_ARRAY,1,&shadow);
        glTextureStorage3D(shadow,1,GL_DEPTH_COMPONENT24,res,res,3);
        glTextureParameteri(shadow,GL_TEXTURE_COMPARE_MODE,GL_COMPARE_REF_TO_TEXTURE);
        glTextureParameteri(shadow,GL_TEXTURE_COMPARE_FUNC,GL_LEQUAL);
        glTextureParameteri(shadow,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTextureParameteri(shadow,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTextureParameteri(shadow,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTextureParameteri(shadow,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glCreateFramebuffers(1,&fbo);
        glNamedFramebufferDrawBuffer(fbo,GL_NONE);glNamedFramebufferReadBuffer(fbo,GL_NONE);
        glNamedFramebufferTextureLayer(fbo,GL_DEPTH_ATTACHMENT,shadow,0,0);
        if(glCheckNamedFramebufferStatus(fbo,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("shadow framebuffer incomplete");
        grain=materialGrain();
        details=surfaceDetails();
        batch.reserve(16000);hud.v.reserve(36000);fx.reserve(2048);
        actorMeshes[0].reserve(1120);
        for(std::size_t i=1;i<meshCount;++i)actorMeshes[i].reserve(128);
    }
    ~Impl(){
        glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&shadow);
        glDeleteTextures(1,&grain);
        glDeleteTextures(1,&details);
        glDeleteFramebuffers(1,&frameFbo);glDeleteFramebuffers(2,bloomFbo);
        freeTargets();
        GLuint vaos[]={mesh,empty,hudVAO,fxVAO},buffers[]={vertex,instance,hudVBO,fxVBO};
        glDeleteVertexArrays(4,vaos);glDeleteBuffers(4,buffers);
        glDeleteVertexArrays(1,&waterVAO);glDeleteBuffers(1,&waterVertex);glDeleteBuffers(1,&waterIndices);
        glDeleteVertexArrays(1,&terrainVAO);
        GLuint terrainBuffers[]={terrainVertex,terrainIndices,terrainInstance};glDeleteBuffers(3,terrainBuffers);
    }
    mat4 lastVP{1};   // 1.6.1 v3: for the health bars over people's heads
    // 1.6.1 v4: terrain of the woods and the mountains, in chunks of 4 x 4 tiles with two levels
    // of detail, plus the mountain road as its own strip. Drawn with the scene shader (the vertex
    // carries its colour; the single instance has an identity transform).
    struct TerrainVertex{vec3 pos,normal,color;};
    struct TerrainChunk{Bounds bounds;std::uint32_t firstHi=0,countHi=0,firstLo=0,countLo=0;bool road=false;};
    std::vector<TerrainChunk> terrainChunks;
    GLuint terrainVAO=0,terrainVertex=0,terrainIndices=0,terrainInstance=0;
    bool terrainBuilt=false;
    int terrainDraws=0;
    void buildTerrain(){
        terrainBuilt=true;
        std::vector<TerrainVertex> vertices;
        std::vector<std::uint32_t> indices;
        auto colour=[](float x,float z,float h,vec3 n,bool woods){
            const float noise=.5f+.5f*std::sin(x*.071f+std::sin(z*.053f)*2.f)*std::sin(z*.083f-x*.021f);
            vec3 c=woods?glm::mix(vec3(.050f,.105f,.040f),vec3(.075f,.125f,.050f),noise):
                         glm::mix(vec3(.070f,.140f,.050f),vec3(.105f,.150f,.060f),noise);
            const float rock=1.f-glm::smoothstep(.70f,.86f,n.y)+(woods?0.f:glm::smoothstep(105.f,135.f,h));
            c=glm::mix(c,vec3(.19f,.18f,.16f)*(.85f+.3f*noise),glm::clamp(rock,0.f,1.f));
            const float shore=-coastDistance({x,0,z});
            c=glm::mix(vec3(.42f,.37f,.26f),c,glm::smoothstep(18.f,40.f,shore));
            if(!woods){
                const float d=serraDistance({x,0,z});
                c=glm::mix(vec3(.21f,.18f,.13f),c,glm::smoothstep(SerraHalfWidth+.8f,SerraHalfWidth+3.5f,d));
            }
            return c;
        };
        auto tileGrid=[&](int ti,int tj,float step,bool woods){
            const float x0=float(ti)*TILE-HALF-7.f,z0=float(tj)*TILE-HALF-7.f;
            const int cells=int(std::round(TILE/step));
            const auto offset=std::uint32_t(vertices.size());
            for(int b=0;b<=cells;++b)for(int a=0;a<=cells;++a){
                const float x=x0+float(a)*step,z=z0+float(b)*step;
                float h=terrainHeight(x,z);
                if(woods){
                    // Under the street strips the ground sinks a little below the asphalt.
                    const float u=float(a)*step,v=float(b)*step;
                    if(u<15.f||v<15.f||u>TILE-1.f||v>TILE-1.f)h-=.12f;
                }
                const vec3 n=terrainNormal(x,z);
                vertices.push_back({{x,h,z},n,colour(x,z,h,n,woods)});
            }
            const auto stride=std::uint32_t(cells+1);
            for(int b=0;b<cells;++b)for(int a=0;a<cells;++a){
                const std::uint32_t q=offset+std::uint32_t(b)*stride+std::uint32_t(a);
                indices.insert(indices.end(),{q,q+stride,q+1,q+1,q+stride,q+stride+1});
            }
        };
        constexpr int Block=4;
        for(int cj=0;cj<GRID;cj+=Block)for(int ci=0;ci<GRID;ci+=Block){
            TerrainChunk chunk;
            bool any=false;
            float lo=1e9f,hi=-1e9f;
            std::vector<std::pair<int,int>> members;
            for(int j=cj;j<std::min(GRID,cj+Block);++j)for(int i=ci;i<std::min(GRID,ci+Block);++i)
                if(wildBiome(biomeTile(i,j))){
                    members.push_back({i,j});any=true;
                }
            if(!any)continue;
            chunk.firstHi=std::uint32_t(indices.size());
            for(auto [i,j]:members)tileGrid(i,j,4.f,biomeTile(i,j)==Biome::Woods);
            chunk.countHi=std::uint32_t(indices.size())-chunk.firstHi;
            const auto firstVertex=vertices.size();
            chunk.firstLo=std::uint32_t(indices.size());
            for(auto [i,j]:members)tileGrid(i,j,12.f,biomeTile(i,j)==Biome::Woods);
            chunk.countLo=std::uint32_t(indices.size())-chunk.firstLo;
            for(size_t k=firstVertex;k<vertices.size();++k){lo=std::min(lo,vertices[k].pos.y);hi=std::max(hi,vertices[k].pos.y);}
            const float x0=float(ci)*TILE-HALF-7.f,z0=float(cj)*TILE-HALF-7.f;
            chunk.bounds={{x0,lo-2.f,z0},{x0+float(Block)*TILE,hi+2.f,z0+float(Block)*TILE}};
            terrainChunks.push_back(chunk);
        }
        // The mountain road: a flat strip on its profile, in pieces of ~120 m.
        const float length=serraLength();
        for(float s0=0;s0<length;s0+=120.f){
            TerrainChunk chunk;
            chunk.road=true;
            chunk.firstHi=chunk.firstLo=std::uint32_t(indices.size());
            Bounds b{vec3(1e9f),vec3(-1e9f)};
            const float s1=std::min(length,s0+120.f);
            std::uint32_t previous=0;bool first=true;
            for(float s=s0;;s+=2.f){
                const float at=std::min(s,s1);
                const vec3 c=serraPoint(at),d=serraPoint(at+1.f)-serraPoint(at-1.f);
                const vec3 f=glm::normalize(vec3(d.x,0,d.z)),r(-f.z,0,f.x);
                const vec3 n=glm::normalize(glm::cross(r,glm::normalize(d)))*-1.f;
                const vec3 asphalt(.072f,.083f,.094f);
                const auto here=std::uint32_t(vertices.size());
                for(float side:{-1.f,1.f}){
                    const vec3 p=c+r*(side*SerraHalfWidth)+vec3(0,.075f,0);
                    vertices.push_back({p,n.y>0?n:-n,asphalt});
                    b.lo=glm::min(b.lo,p);b.hi=glm::max(b.hi,p);
                }
                if(!first)indices.insert(indices.end(),{previous,previous+1,here,previous+1,here+1,here});
                previous=here;first=false;
                if(at>=s1)break;
            }
            chunk.countHi=chunk.countLo=std::uint32_t(indices.size())-chunk.firstHi;
            b.lo-=vec3(1);b.hi+=vec3(1);chunk.bounds=b;
            terrainChunks.push_back(chunk);
        }
        if(vertices.empty())return;
        glCreateVertexArrays(1,&terrainVAO);glCreateBuffers(1,&terrainVertex);glCreateBuffers(1,&terrainIndices);glCreateBuffers(1,&terrainInstance);
        glNamedBufferStorage(terrainVertex,GLsizeiptr(vertices.size()*sizeof(TerrainVertex)),vertices.data(),0);
        glNamedBufferStorage(terrainIndices,GLsizeiptr(indices.size()*sizeof(std::uint32_t)),indices.data(),0);
        const Item ground{mat4(1),vec4(-1,-1,-1,float(Terrain))};
        const Item road{mat4(1),vec4(-1,-1,-1,float(Asphalt))};
        const std::array<Item,2> terrainMaterials{ground,road};
        glNamedBufferStorage(terrainInstance,sizeof(terrainMaterials),terrainMaterials.data(),0);
        glVertexArrayVertexBuffer(terrainVAO,0,terrainVertex,0,sizeof(TerrainVertex));
        glVertexArrayVertexBuffer(terrainVAO,1,terrainInstance,0,sizeof(Item));
        glVertexArrayElementBuffer(terrainVAO,terrainIndices);
        auto att=[&](GLuint a,GLint size,GLuint offset,GLuint binding){
            glEnableVertexArrayAttrib(terrainVAO,a);
            glVertexArrayAttribFormat(terrainVAO,a,size,GL_FLOAT,GL_FALSE,offset);
            glVertexArrayAttribBinding(terrainVAO,a,binding);
        };
        att(0,3,offsetof(TerrainVertex,pos),0);att(1,3,offsetof(TerrainVertex,normal),0);att(7,3,offsetof(TerrainVertex,color),0);
        for(GLuint i=0;i<4;++i)att(2+i,4,GLuint(offsetof(Item,model)+i*sizeof(vec4)),1);
        att(6,4,offsetof(Item,tint),1);glVertexArrayBindingDivisor(terrainVAO,1,1);
    }
    // detail: 0 picks by distance from the eye, 1 forces the fine mesh (shadows).
    void drawTerrain(const Frustum& fr,vec3 eye,bool fine){
        if(!terrainBuilt)buildTerrain();
        if(!terrainVAO)return;
        glBindVertexArray(terrainVAO);
        for(const auto& chunk:terrainChunks){
            if(fine&&chunk.road)continue;
            if(!fr.visible(chunk.bounds))continue;
            const vec3 nearest=glm::clamp(eye,chunk.bounds.lo,chunk.bounds.hi);
            const bool hi=fine||glm::distance(nearest,eye)<260.f;
            const auto first=hi?chunk.firstHi:chunk.firstLo,count=hi?chunk.countHi:chunk.countLo;
            if(!count)continue;
            ++terrainDraws;
            glDrawElementsInstancedBaseInstance(GL_TRIANGLES,GLsizei(count),GL_UNSIGNED_INT,
                reinterpret_cast<const void*>(std::uintptr_t(first)*sizeof(std::uint32_t)),1,chunk.road?1u:0u);
        }
    }
    void buildWater(){
        std::vector<vec3> vertices;
        std::vector<std::uint32_t> indices;
        auto patch=[&](vec2 lo,vec2 hi,float spacing,WaterKind basin,bool surface){
            const int cols=int(std::ceil((hi.x-lo.x)/spacing)),rows=int(std::ceil((hi.y-lo.y)/spacing));
            const std::uint32_t first=std::uint32_t(indices.size()),offset=std::uint32_t(vertices.size());
            for(int row=0;row<=rows;++row)for(int col=0;col<=cols;++col){
                const float x=glm::mix(lo.x,hi.x,float(col)/float(cols));
                const float z=glm::mix(lo.y,hi.y,float(row)/float(rows));
                const vec3 p{x,0,z};
                float y=lakeFloor(p);
                if(basin==WaterKind::Sea){
                    // Sea bed and beach sand; under the street grid it hides below the asphalt.
                    const Coast coast=coastAt(p);
                    y=coast==Coast::Land?-.3f:coast==Coast::Sea?seaFloor(p):std::min(0.f,seaFloor(p));
                }
                vertices.emplace_back(x,y,z);
            }
            const auto stride=std::uint32_t(cols+1);
            for(int row=0;row<rows;++row)for(int col=0;col<cols;++col){
                const std::uint32_t a=offset+std::uint32_t(row)*stride+std::uint32_t(col);
                indices.insert(indices.end(),{a,a+stride,a+1,a+1,a+stride,a+stride+1});
            }
            waterPatches.push_back({{{lo.x,surface?-2.f:-29.f,lo.y},{hi.x,.6f,hi.y}},
                                   basin,surface,first,std::uint32_t(indices.size())-first});
        };
        for(const auto& lake:LakeBasins){
            const vec2 lakeLo=lake.center-LakePatchHalf,lakeHi=lake.center+LakePatchHalf;
            patch(lakeLo,lakeHi,1.50f,WaterKind::Lake,false);
            patch(lakeLo,lakeHi,1.50f,WaterKind::Lake,true);
        }
        // 1.6.1 v3: the sea surrounds the island. Blocks of 144 m that hold any sea get a sea bed
        // and a surface: fine near the beach, coarser offshore, very coarse out at the horizon.
        const float reach=HALF+576.f;
        for(float z=-reach;z<reach;z+=144.f)for(float x=-reach;x<reach;x+=144.f){
            float nearest=1e9f,farthest=-1e9f;
            for(int b=0;b<=8;++b)for(int a=0;a<=8;++a){
                const float d=coastDistance({x+float(a)*18.f,0,z+float(b)*18.f});
                nearest=std::min(nearest,d);farthest=std::max(farthest,d);
            }
            if(farthest<-2.f)continue;                        // all island
            const bool shore=nearest<80.f,open=nearest>300.f;
            patch({x,z},{x+144.f,z+144.f},shore?3.2f:open?36.f:8.f,WaterKind::Sea,false);
            patch({x,z},{x+144.f,z+144.f},shore?3.2f:open?12.f:6.f,WaterKind::Sea,true);
        }
        glCreateVertexArrays(1,&waterVAO);glCreateBuffers(1,&waterVertex);glCreateBuffers(1,&waterIndices);
        glNamedBufferStorage(waterVertex,GLsizeiptr(vertices.size()*sizeof(vec3)),vertices.data(),0);
        glNamedBufferStorage(waterIndices,GLsizeiptr(indices.size()*sizeof(std::uint32_t)),indices.data(),0);
        glVertexArrayVertexBuffer(waterVAO,0,waterVertex,0,sizeof(vec3));
        glVertexArrayElementBuffer(waterVAO,waterIndices);
        glEnableVertexArrayAttrib(waterVAO,0);glVertexArrayAttribFormat(waterVAO,0,3,GL_FLOAT,GL_FALSE,0);
        glVertexArrayAttribBinding(waterVAO,0,0);
    }
    void drawWater(const Frustum& fr,const mat4& vp,const Game& game,const Camera& camera,const View& view,vec3 sun){
        if(!waterVAO)buildWater();
        bool visible=false;
        for(const auto& patch:waterPatches)if(fr.visible(patch.bounds)){visible=true;break;}
        if(!visible)return;
        const auto& p=assets.programs[6];
        glUseProgram(p.id);glBindVertexArray(waterVAO);glDisable(GL_CULL_FACE);
        glUniformMatrix4fv(p.vp,1,GL_FALSE,glm::value_ptr(vp));
        glUniform3fv(p.eye,1,glm::value_ptr(camera.eye));glUniform3fv(p.sun,1,glm::value_ptr(sun));
        glUniform1f(p.time,game.sceneAge+STEP*view.alpha);glUniform1f(p.rain,view.rain);
        for(auto basin:{WaterKind::Lake,WaterKind::Sea}){
            std::array<vec4,4> waveUniform{};
            const auto& waves=wavesFor(basin);
            for(size_t i=0;i<waves.size();++i)waveUniform[i]={waves[i].amplitude,waves[i].kx,waves[i].kz,waves[i].omega};
            glUniform4fv(p.waves,4,glm::value_ptr(waveUniform[0]));
            glUniform1f(p.waterLevel,waterLevel(basin));glUniform1i(p.basin,basin==WaterKind::Lake?1:0);
            for(bool surface:{false,true}){
                glUniform1i(p.mode,surface?1:0);
                for(const auto& patch:waterPatches){
                    if(patch.basin!=basin||patch.surface!=surface||!fr.visible(patch.bounds))continue;
                    const auto offset=std::uintptr_t(patch.first)*sizeof(std::uint32_t);
                    glDrawElements(GL_TRIANGLES,GLsizei(patch.count),GL_UNSIGNED_INT,reinterpret_cast<const void*>(offset));
                }
            }
        }
    }
    void freeTargets(){
        glDeleteTextures(1,&frameColor);glDeleteTextures(1,&frameDepth);glDeleteTextures(2,bloomTex);
        frameColor=frameDepth=bloomTex[0]=bloomTex[1]=0;
    }
    static void target(GLuint& name,GLenum fmt,int w,int h,GLint filter){
        glCreateTextures(GL_TEXTURE_2D,1,&name);
        glTextureStorage2D(name,1,fmt,w,h);
        glTextureParameteri(name,GL_TEXTURE_MIN_FILTER,filter);glTextureParameteri(name,GL_TEXTURE_MAG_FILTER,filter);
        glTextureParameteri(name,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTextureParameteri(name,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    }
    void resize(int w,int h){
        if(renderW==w&&renderH==h)return;
        renderW=w;renderH=h;
        freeTargets();
        target(frameColor,GL_RGBA16F,w,h,GL_LINEAR);
        target(frameDepth,GL_DEPTH_COMPONENT24,w,h,GL_NEAREST);
        glNamedFramebufferTexture(frameFbo,GL_COLOR_ATTACHMENT0,frameColor,0);
        glNamedFramebufferTexture(frameFbo,GL_DEPTH_ATTACHMENT,frameDepth,0);
        if(glCheckNamedFramebufferStatus(frameFbo,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("HDR framebuffer incomplete");
        for(int i=0;i<2;++i){
            target(bloomTex[i],GL_RGBA16F,std::max(1,w/2),std::max(1,h/2),GL_LINEAR);
            glNamedFramebufferTexture(bloomFbo[i],GL_COLOR_ATTACHMENT0,bloomTex[i],0);
            if(glCheckNamedFramebufferStatus(bloomFbo[i],GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
                throw std::runtime_error("bloom framebuffer incomplete");
        }
    }
    void post(const View& view){
        const auto& p=assets.programs[5];
        glUseProgram(p.id);glBindVertexArray(empty);glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);
        glUniform1f(p.flash,impactPulse);glUniform1f(p.slow,view.slow?1.f:0.f);
        glBindTextureUnit(1,frameDepth);
        for(int i=0;i<3;++i){
            const bool final=i==2;
            int w=final?renderW:std::max(1,renderW/2);
            int h=final?renderH:std::max(1,renderH/2);
            glBindFramebuffer(GL_FRAMEBUFFER,final?view.outputFramebuffer:bloomFbo[i]);
            glViewport(0,0,w,h);glUniform2f(p.viewport,float(w),float(h));
            glUniform1i(p.mode,i);
            glBindTextureUnit(0,i==1?bloomTex[0]:frameColor);
            glBindTextureUnit(2,final?bloomTex[1]:0);
            glDrawArrays(GL_TRIANGLES,0,3);
        }
    }
    void fxLine(vec3 a,vec3 b,vec4 ca,vec4 cb){fx.push_back({a,ca});fx.push_back({b,cb});}
    void drawFx(const mat4& vp,bool depthTest,GLenum mode=GL_LINES){
        if(fx.empty())return;
        if(depthTest)glEnable(GL_DEPTH_TEST);else glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        const auto& p=assets.programs[4];glUseProgram(p.id);
        glUniformMatrix4fv(p.vp,1,GL_FALSE,glm::value_ptr(vp));
        glBindVertexArray(fxVAO);glNamedBufferData(fxVBO,GLsizeiptr(fx.size()*sizeof(FxVertex)),fx.data(),GL_STREAM_DRAW);
        glDrawArrays(mode,0,GLsizei(fx.size()));
        glDisable(GL_BLEND);glDepthMask(GL_TRUE);
    }
    void drawSpray(const Game& game,const Camera& camera,const View& view,const mat4& vp){
        if(std::none_of(game.spray.begin(),game.spray.end(),[](const auto& drop){return drop.age<drop.life;}))return;
        const vec3 direction=glm::normalize(camera.target-camera.eye);
        const vec3 right=glm::normalize(glm::cross(direction,vec3(0,1,0)));
        const vec3 up=glm::cross(right,direction);
        fx.clear();
        constexpr float diagonal=.70710678f;
        const std::array<vec2,8> circle{{{1,0},{diagonal,diagonal},{0,1},{-diagonal,diagonal},
                                         {-1,0},{-diagonal,-diagonal},{0,-1},{diagonal,-diagonal}}};
        for(const auto& drop:game.spray){
            if(drop.age>=drop.life)continue;
            const vec3 center=glm::mix(drop.prev,drop.p,view.alpha);
            const float size=drop.radius*(1.f+.26f*drop.age);
            const float opacity=.72f*std::clamp((drop.life-drop.age)*5.f,0.f,1.f);
            const vec4 core(.77f,.94f,.97f,opacity),rim(.49f,.79f,.88f,0.f);
            auto sprayVertex=[&](vec2 p){return center+right*(size*p.x)+up*(size*p.y*1.22f);};
            for(size_t i=0;i<circle.size();++i){
                fx.push_back({center,core});
                fx.push_back({sprayVertex(circle[i]),rim});
                fx.push_back({sprayVertex(circle[(i+1)%circle.size()]),rim});
            }
        }
        drawFx(vp,true,GL_TRIANGLES);
    }
    // 1.6.1 v2: smoke from damaged cars and the flames of burning ones, as soft billboards.
    void drawSmoke(const Game& game,const Camera& camera,const View& view,const mat4& vp){
        if(std::none_of(game.smoke.begin(),game.smoke.end(),[](const auto& s){return s.age<s.life;}))return;
        const vec3 direction=glm::normalize(camera.target-camera.eye);
        const vec3 right=glm::normalize(glm::cross(direction,vec3(0,1,0)));
        const vec3 up=glm::cross(right,direction);
        fx.clear();
        constexpr float diagonal=.70710678f;
        const std::array<vec2,8> circle{{{1,0},{diagonal,diagonal},{0,1},{-diagonal,diagonal},
                                         {-1,0},{-diagonal,-diagonal},{0,-1},{diagonal,-diagonal}}};
        // Smoke first, flames over it.
        for(int pass=0;pass<2;++pass)for(const auto& s:game.smoke){
            if(s.age>=s.life||s.flame!=(pass==1))continue;
            const vec3 center=glm::mix(s.prev,s.p,view.alpha);
            if(glm::distance(center,camera.eye)>160.f)continue;
            const float u=s.age/s.life;
            vec4 core,rim;float size;
            if(s.flame){
                size=s.size*(1.f-.45f*u);
                const float a=.85f*(1.f-u);
                core=vec4(3.4f,1.5f-.6f*u,.30f,a);rim=vec4(1.8f,.35f,.05f,0.f);
            }else{
                size=s.size*(1.f+1.6f*u);
                const float a=.50f*std::min(1.f,s.age*6.f)*(1.f-u);
                const float grey=.055f+.05f*u;
                core=vec4(grey,grey,grey*1.04f,a);rim=vec4(grey,grey,grey,0.f);
            }
            auto corner=[&](vec2 p){return center+right*(size*p.x)+up*(size*p.y);};
            for(size_t i=0;i<circle.size();++i){
                fx.push_back({center,core});
                fx.push_back({corner(circle[i]),rim});
                fx.push_back({corner(circle[(i+1)%circle.size()]),rim});
            }
        }
        drawFx(vp,true,GL_TRIANGLES);
    }
    void sceneFx(const Game& g,const View& view,const Camera& cam,const mat4& vp){
        float dt=glm::clamp(view.dt,0.f,.06f),motion=dt*(view.slow?.33f:1.f);
        sceneTime+=motion;
        if(g.sceneAge+.01f<lastAge){
            impactPulse=impactLabel=0;
            for(auto& spark:sparks)spark.life=0;
        }
        lastAge=g.sceneAge;
        impactPulse=std::max(0.f,impactPulse-dt*1.44f);
        impactLabel=std::max(0.f,impactLabel-dt);
        if(g.impact.serial!=lastSerial){
            lastSerial=g.impact.serial;
            if(lastSerial==0){
                impactPulse=impactLabel=0;
                for(auto& spark:sparks)spark.life=0;
            }else{
                bool blast=g.impact.kind==ImpactKind::Blast;
                bool ped=g.impact.kind==ImpactKind::Pedestrian;
                float power=glm::clamp(g.impact.strength,0.f,1.f);
                impactPulse=.28f+power*.72f;
                impactLabel=2.5f;
                uint32_t rng=lastSerial*747796405u+2891336453u;
                if(!rng)rng=1;
                int count=blast?86:ped?20:58;
                for(int i=0;i<count;++i){
                    auto& s=sparks[nextSpark++%sparks.size()];
                    vec3 scatter(random01(rng)*2-1,random01(rng)*1.6f+.15f,random01(rng)*2-1);
                    s.p=g.impact.position+vec3(0,.12f,0)+scatter*.10f;
                    s.v=scatter*((blast?7.f:4.3f)+power*6.f)*(.32f+random01(rng)*.78f)
                        +g.impact.direction*(ped?3.f:1.6f);
                    s.life=s.initial=(blast?.38f:.16f)+random01(rng)*(blast?.65f:.40f);
                    s.blue=ped||(!blast&&random01(rng)>.67f);
                }
            }
        }
        fx.clear();
        for(auto& s:sparks)if(s.life>0){
            s.p+=s.v*motion;s.v.y-=motion*18.f;s.v*=std::exp(-1.8f*motion);s.life-=motion;
            float a=glm::clamp(s.life/s.initial,0.f,1.f);
            vec3 rgb=s.blue?vec3(.68f,1.32f,2.3f):vec3(3.2f,1.25f,.33f);
            fxLine(s.p,s.p-s.v*(.014f+a*.026f),vec4(rgb,a*.89f),vec4(rgb,a*.11f));
        }
        if(impactLabel>1.95f&&g.impact.kind==ImpactKind::Blast){
            float t=glm::clamp((2.5f-impactLabel)/.55f,0.f,1.f);
            float radius=.5f+7.8f*t;
            vec3 center=g.impact.position;center.y=.15f;
            for(int i=0;i<32;++i){
                float a=float(i)*2*PI/32,b=float(i+1)*2*PI/32;
                vec4 c(2.1f,1.09f,.31f,(1-t)*(1-t)*.75f);
                fxLine(center+vec3(std::cos(a),0,std::sin(a))*radius,
                       center+vec3(std::cos(b),0,std::sin(b))*radius,c,c);
            }
        }
        if(view.rain>.01f){
            vec3 dir=glm::normalize(cam.target-cam.eye);
            vec3 center=cam.eye+dir*13.f;
            uint32_t rng=28237;
            int count=int(420*glm::clamp(view.rain,0.f,1.f));
            for(int i=0;i<count;++i){
                float x=random01(rng)*38.f-19.f,z=random01(rng)*38.f-19.f;
                float phase=random01(rng),speed=15.f+9.f*random01(rng);
                float y=10.f*(1.f-std::fmod(phase+sceneTime*speed*.10f,1.f));
                vec3 p(center.x+x+sceneTime*.62f-38.f*std::floor((x+sceneTime*.62f+19.f)/38.f),
                       std::max(.07f,center.y-3.f)+y,center.z+z);
                float dist=glm::distance(p,cam.eye);
                float a=view.rain*glm::smoothstep(.28f,2.f,dist)*(1.f-glm::smoothstep(17.f,28.f,dist));
                if(a>.015f)fxLine(p,p+vec3(-.11f,.48f+speed*.019f,-.10f),
                    vec4(.36f,.64f,.83f,a*.56f),vec4(.20f,.42f,.61f,a*.07f));
            }
        }
        drawFx(vp,true);
    }
    void debugFx(const View& view,const mat4& vp){
        if(!view.debug||!view.debugLines)return;
        fx.clear();
        for(const auto& x:*view.debugLines)fxLine(x.a,x.b,x.color,x.color);
        drawFx(vp,false);
    }
    void appendStatic(const Item& item){
        const auto type=static_cast<std::size_t>(item.mesh);
        if(type==0)batch.push_back(item);
        else staticMeshes[type].push_back(item);
    }
    void appendStatic(const std::vector<Item>& items){for(const auto& item:items)appendStatic(item);}
    void instances(){
        std::array<GLsizei,meshCount> counts{};
        const GLsizei staticBoxes=GLsizei(batch.size());
        for(std::size_t i=0;i<meshCount;++i){
            auto& world=staticMeshes[i];
            const auto& dynamic=actorMeshes[i];
            counts[i]=GLsizei(dynamic.size()+world.size());
            batch.insert(batch.end(),dynamic.begin(),dynamic.end());
            batch.insert(batch.end(),world.begin(),world.end());
            world.clear();
        }
        counts[0]+=staticBoxes;
        if(batch.empty())return;
        glNamedBufferData(instance,GLsizeiptr(batch.size()*sizeof(Item)),batch.data(),GL_STREAM_DRAW);
        glBindVertexArray(mesh);
        GLuint firstInstance=0;
        for(std::size_t i=0;i<meshCount;++i){
            if(!counts[i])continue;
            const auto [first,count]=meshRanges[i];
            glDrawArraysInstancedBaseInstance(GL_TRIANGLES,first,count,counts[i],firstInstance);
            firstInstance+=GLuint(counts[i]);
        }
    }
    void overlay(const Game& game,const View& view){
        const vec4 ink(.039f,.063f,.078f,.90f), line(.31f,.48f,.50f,.62f), mint(.57f,.91f,.82f,1),
                   pale(.86f,.92f,.89f,1), dim(.57f,.68f,.67f,1), orange(1,.66f,.35f,1);
        auto& h=hud;h.v.clear();h.scale=std::min(float(view.h)/1080.f,float(view.w)/1050.f);
        float W=float(view.w)/h.scale,H=float(view.h)/h.scale;
        auto& veh=game.ecs.get<Vehicle>(game.car);
        const bool driving=game.driving();
        const auto tr=[&](const char* pt,const char* en){return view.english?en:pt;};
        constexpr const char* carNames[]={"SPORTS CAR","SEDAN","TRUCK","COMPACT","WAGON","SUV","UTILITY","TAXI","PICKUP","COUPE","SPEEDBOAT"};
        h.rect(26,24,310,79,ink);h.rect(26,24,3,79,mint);
        h.text(42,37,3.3f,"LUKASX ENGINE",pale);
        h.text(43,77,1.65f,"V" LUKASX_VERSION " / DISTRITO 07",dim);
        if(view.captureMenu){
            h.rect(26,111,310,29,ink);
            h.text(42,120,1.45f,view.gamepad?tr("MENU XBOX / FOTO E VIDEO","XBOX MENU / PHOTO AND VIDEO"):tr("ESC / FOTO E VIDEO","ESC / PHOTO AND VIDEO"),dim);
        }
        if(W>1390){
            float cx=(W-724.f)*.5f;
            h.rect(cx,24,724,43,ink);h.rect(cx,24,724,1,line);
            h.text(cx+14,40,1.48f,tr("F6 ATROPELAMENTO  F7 COLISAO  F8 EXPLOSAO  F10 PERSEGUICAO  9 MASSA  0 LANCHA","F6 PEDESTRIAN IMPACT  F7 CRASH  F8 BLAST  F10 PURSUIT  9 MASS  0 BOAT"),pale);
        }
        h.rect(W-196,24,170,49,ink);h.rect(W-196,24,170,1,line);
        char top[64];
        int minutes=int(view.clock*24.f*60.f)%1440;
        std::snprintf(top,sizeof(top),"%02d:%02d",minutes/60,minutes%60);
        h.text(W-184,43,2,top,pale);
        std::snprintf(top,sizeof(top),"%3.0f FPS",double(view.fps));
        h.text(W-117,43,1.8f,top,mint);
        float statusY=81.f;
        const auto& wanted=game.wanted;
        if(wanted.stars>0){
            // Five markers. They blink while the police have lost sight and are searching.
            const bool searching=!wanted.visible&&wanted.unseen>1.5f;
            const bool lit=!searching||std::fmod(sceneTime*3.f,1.f)<.6f;
            h.rect(W-196,statusY,170,52,ink);
            h.text(W-184,statusY+9,1.4f,searching?tr("BUSCA / FORA DE VISTA","SEARCH / OUT OF SIGHT"):tr("PROCURADO","WANTED"),orange);
            for(int i=0;i<5;++i){
                float x=W-172+30.f*float(i),cy=statusY+36.f;
                vec4 c=i<wanted.stars&&lit?orange:vec4(.27f,.34f,.36f,1);
                h.tri({x,cy-8},{x+8,cy},{x,cy+8},c);
                h.tri({x,cy-8},{x,cy+8},{x-8,cy},c);
            }
            if(wanted.bust>.05f){
                h.rect(W-184,statusY+47,146,3,{.12f,.24f,.25f,1});
                h.rect(W-184,statusY+47,146*std::min(1.f,wanted.bust/2.4f),3,orange);
            }
            statusY+=60.f;
        }else if(wanted.notice>.01f){
            h.rect(W-196,statusY,170,34,ink);
            h.text(W-184,statusY+12,1.4f,wanted.busted?tr("DETIDO PELA POLICIA","ARRESTED"):tr("POLICIA DESPISTADA","POLICE EVADED"),wanted.busted?orange:mint);
            statusY+=42.f;
        }
        if(driving&&vehicleSpec(veh.model).payloadMax>0){
            h.rect(W-196,statusY,170,34,ink);
            std::snprintf(top,sizeof(top),tr("CARGA %4.0f KG  /  C","CARGO %4.0f KG  /  C"),double(veh.payload));
            h.text(W-184,statusY+12,1.4f,top,veh.payload>0?orange:dim);
            statusY+=42.f;
        }
        if(view.slow || view.rain>.1f){
            h.rect(W-196,statusY,170,36,ink);
            if(view.slow){
                h.text(W-184,statusY+8,1.5f,tr("CAMERA LENTA","SLOW MOTION"),mint);
                h.rect(W-184,statusY+25,146,3,{.12f,.24f,.25f,1});
                h.rect(W-184,statusY+25,146*(.58f+.33f*std::sin(sceneTime*9.f)),3,mint);
            }else{
                h.text(W-184,statusY+12,1.5f,tr("PISTA MOLHADA","WET ROAD"),mint);
            }
        }
        float y=H-160;
        // 1.6.1 v2: health bar above the speed panel.
        {
            const auto& me=game.ecs.get<Ped>(game.player);
            const float health=std::clamp(game.playerHealth()/Ped::MaxHealth,0.f,1.f);
            const bool low=health<.3f;
            const bool blink=!low||std::fmod(sceneTime*2.5f,1.f)<.65f;
            h.rect(26,y-40,282,32,ink);h.rect(26,y-40,282,1,line);
            h.text(42,y-30,1.55f,tr("VIDA","HEALTH"),dim);
            h.rect(104,y-31,188,13,{.18f,.26f,.28f,1});
            const vec4 bar=low?vec4(1,.22f,.16f,1):health<.6f?orange:mint;
            if(blink)h.rect(104,y-31,188*health,13,bar);
            if(me.hurtFlash>.01f)h.rect(104,y-31,188,13,{1,.25f,.2f,.35f*me.hurtFlash});
            if(me.fireExposure>.025f&&!game.dead()){
                const float heat=std::min(1.f,me.fireExposure*1.7f);
                h.rect(26,y-70,282,25,{.21f,.08f,.03f,.88f});
                h.rect(26,y-70,3,25,orange);
                h.text(42,y-63,1.55f,tr("CALOR / AFASTE-SE","HEAT / MOVE AWAY"),orange);
                h.rect(244,y-64,48,11,{.35f,.14f,.04f,1});
                h.rect(244,y-64,48*heat,11,orange);
            }
        }
        h.rect(26,y,282,134,ink);h.rect(26,y,282,1,line);
        const bool tipped=driving&&overturned(veh);
        const bool flooding=driving&&!isBoat(veh)&&(veh.immersion>.1f||veh.flood>.15f);
        const bool swimming=game.ecs.get<Ped>(game.player).swimming;
        const float breath=game.ecs.get<Ped>(game.player).breath;
        const bool sinking=driving&&isBoat(veh)&&veh.flood>.02f;   // 1.6.1 v4
        h.text(42,y+12,1.65f,game.down()?tr("MODO / RAGDOLL","MODE / RAGDOLL"):game.climbing()?tr("SUBINDO ATE A PORTA","CLIMBING TO THE DOOR"):
               flooding?tr("CARRO / NA AGUA","VEHICLE IN WATER"):driving?tr(vehicleSpec(veh.model).name,carNames[std::clamp(veh.model,0,VehicleModels-1)]):
               swimming?tr("MODO / NADANDO","MODE / SWIMMING"):tr("MODO / A PE","MODE / ON FOOT"),mint);
        char speed[12];std::snprintf(speed,sizeof(speed),"%03.0f",double(driving?std::abs(veh.speed)*3.6f:0));
        h.text(40,y+35,6.4f,speed,pale);
        h.text(162,y+63,1.8f,"KM/H",dim);
        h.rect(227,y+34,62,55,{.15f,.22f,.23f,1});
        h.text(235,y+43,1.4f,tr("MARCHA","GEAR"),dim);
        std::string gear=driving?(veh.gear<0?"R":std::to_string(veh.gear)):"-";
        h.text(251,y+58,3.3f,gear,orange);
        if(driving&&veh.burstTyres){
            int flats=0;
            for(size_t i=0;i<4;++i)flats+=int(flatTyre(veh,i)&&!lostPart(veh,wheelPart(i)));
            if(flats){
                std::snprintf(top,sizeof(top),tr("PNEUS FURADOS %d","FLAT TYRES %d"),flats);
                h.text(42,y+88,1.32f,top,orange);
            }
        }
        // 1.6.1 v4: in the water the bottom row is the breath (tr("AR","AIR")); a swamped boat shows how full it is.
        h.text(42,y+103,1.45f,flooding||sinking?tr("ALAGADO","FLOODED"):tipped?tr("IMPULSO","ROCK"):driving?"RPM":swimming?tr("AR","AIR"):tr("FOLEGO","STAMINA"),swimming&&breath<.25f?orange:dim);
        const float level=flooding||sinking?veh.flood:tipped?(veh.stuckTimer>=UnflipDelay?std::max(veh.rock,std::min(1.f,veh.unflipHold/.35f)):veh.rock):
            driving?veh.rpm/6700.f:swimming?breath:game.stamina();
        const float start=driving&&!tipped&&!flooding?75.f:105.f,spacing=driving&&!tipped&&!flooding?11.2f:9.4f;
        for(int i=0;i<19;++i){
            const bool active=float(i+1)/19.f<=level;
            const bool alarm=tipped||(driving&&i>=15)||sinking||(swimming&&breath<.25f);
            h.rect(start+float(i)*spacing,y+102,spacing-2.5f,11,active?(alarm?orange:mint):vec4(.18f,.26f,.28f,1));
        }
        const float mx=W-256,my=H-270,sz=206,range=256,k=sz/range;
        h.rect(mx-12,my-27,230,271,ink);h.rect(mx-12,my-27,230,1,line);
        h.text(mx,my-18,1.65f,tr("07 / MINIMAPA","07 / MINIMAP"),pale);h.text(mx+194,my-18,1.65f,"N",mint);
        const vec4 seaInk(.10f,.34f,.42f,1),road(.11f,.19f,.22f,1),sand(.52f,.47f,.33f,1);
        h.rect(mx,my,sz,sz,seaInk);
        vec3 focus=interpolated(game.focus(),view.alpha);
        vec2 lo(focus.x-range/2,focus.z-range/2),hi=lo+range;
        auto mapRect=[&](vec2 a,vec2 b,vec4 c){
            a=(glm::max(a,lo)-lo)*k;b=(glm::min(b,hi)-lo)*k;
            if(a.x<b.x&&a.y<b.y)h.rect(mx+a.x,my+a.y,b.x-a.x,b.y-a.y,c);
        };
        auto mapTile=[](float at){return glm::clamp(int(std::floor((at+HALF)/TILE)),0,GRID-1);};
        for(int j=mapTile(lo.y);j<=mapTile(hi.y);++j)for(int i=mapTile(lo.x);i<=mapTile(hi.x);++i){
            float x=i*TILE-HALF,z=j*TILE-HALF;
            if(x+TILE<lo.x||x>hi.x||z+TILE<lo.y||z>hi.y)continue;
            const auto& t=game.world.tiles[j*GRID+i];
            const Coast coast=coastTile(i,j);
            if(coast==Coast::Sea)continue;
            if(coast==Coast::Shore){
                // Beach: paint the sand cell by cell along the real shoreline.
                for(float cz=z-7;cz<z+65;cz+=8.f)for(float cx=x-7;cx<x+65;cx+=8.f)
                    if(coastDistance({cx+4.f,0,cz+4.f})<0.f)mapRect({cx,cz},{cx+8.f,cz+8.f},sand);
                continue;
            }
            const Biome biome=biomeTile(i,j);
            if(biome==Biome::Mountain){
                // Relief shading: darker green low down, brown and grey up high.
                for(float cz=z-7;cz<z+65;cz+=12.f)for(float cx=x-7;cx<x+65;cx+=12.f){
                    const float hgt=terrainHeight(cx+6.f,cz+6.f);
                    const float u=glm::clamp(hgt/140.f,0.f,1.f);
                    const vec3 c=glm::mix(vec3(.12f,.27f,.16f),vec3(.42f,.36f,.27f),u);
                    mapRect({cx,cz},{cx+12.f,cz+12.f},vec4(c,1));
                }
                continue;
            }
            mapRect({x-7,z-7},{x+65,z+65},road);
            if(biome==Biome::Woods||biome==Biome::Park){
                mapRect({x+7,z+7},{x+65,z+65},{.10f,.25f,.13f,1});
                for(int id:t.treeIds){
                    const vec3 tp=game.world.trees[size_t(id)].base;
                    mapRect({tp.x-1.6f,tp.z-1.6f},{tp.x+1.6f,tp.z+1.6f},{.06f,.17f,.08f,1});
                }
                continue;
            }
            mapRect({x+7,z+7},{x+65,z+65},t.footprint.empty()?vec4(.16f,.32f,.30f,1):vec4(.23f,.33f,.34f,1));
            for(auto& b:t.footprint)mapRect({b.lo.x,b.lo.z},{b.hi.x,b.hi.z},{.37f,.48f,.49f,1});
        }
        for(const auto& pier:Piers)mapRect(pier.lo,pier.hi,{.45f,.32f,.20f,1});
        // The mountain road.
        for(float s=0;s<serraLength();s+=4.f){
            const vec3 p=serraPoint(s);
            if(p.x<lo.x||p.x>hi.x||p.z<lo.y||p.z>hi.y)continue;
            mapRect({p.x-3.5f,p.z-3.5f},{p.x+3.5f,p.z+3.5f},road);
        }
        for(const auto& lake:LakeBasins){
            const float radius=lake.radius*.90f;
            for(float dz=-radius;dz<radius;dz+=4.f){
                const float dx=std::sqrt(std::max(0.f,radius*radius-dz*dz));
                mapRect({lake.center.x-dx,lake.center.y+dz},{lake.center.x+dx,lake.center.y+dz+4.f},{.13f,.35f,.36f,1});
            }
        }
        if(!driving){
            vec3 c=game.ecs.get<Transform>(game.car).p;
            mapRect({c.x-3,c.z-3},{c.x+3,c.z+3},orange);
        }
        // 1.6.1 v2: the hospital (H) and the police station (P).
        auto mapLabel=[&](vec3 at,const char* letter,vec4 c){
            if(at.x<lo.x+6||at.x>hi.x-6||at.z<lo.y+6||at.z>hi.y-6)return;
            const vec2 p=(vec2(at.x,at.z)-lo)*k;
            h.rect(mx+p.x-7,my+p.y-8,14,16,{.04f,.06f,.08f,.95f});
            h.text(mx+p.x-4.5f,my+p.y-5.5f,1.6f,letter,c);
        };
        mapLabel(HospitalDoor+vec3(-12,0,0),"H",{1,.32f,.30f,1});
        mapLabel(StationDoor+vec3(-12,0,0),"P",{.45f,.62f,1,1});
        for(const auto& entry:game.parked){
            vec3 c=entry.pose.p;
            mapRect({c.x-2,c.z-2},{c.x+2,c.z+2},isBoat(entry.vehicle)?vec4(.92f,.93f,.88f,1):vec4(.41f,.68f,.76f,1));
        }
        for(const auto& cop:game.cops){
            if(!cop.active)continue;
            vec3 c=cop.pose.p;
            const bool red=std::fmod(sceneTime*4.f,1.f)<.5f;
            mapRect({c.x-3,c.z-3},{c.x+3,c.z+3},red?vec4(1,.16f,.12f,1):vec4(.18f,.36f,1,1));
        }
        // 1.6.1 v4: the area the police are combing while you are out of sight.
        if(game.wanted.stars>0&&game.wanted.searching){
            const vec3 known=game.wanted.lastKnown;
            const float radius=game.wanted.searchRadius;
            const float pulse=.55f+.45f*std::sin(sceneTime*5.f);
            for(int segment=0;segment<48;++segment){
                const float angle=float(segment)*2.f*PI/48.f;
                const vec2 q(known.x+std::cos(angle)*radius,known.z+std::sin(angle)*radius);
                mapRect(q-vec2(2.f),q+vec2(2.f),{1,.55f,.25f,pulse});
            }
        }
        vec2 center(mx+sz*.5f,my+sz*.5f);
        vec3 dir=forward(angleMix(game.focus().oldYaw,game.focus().yaw,view.alpha));
        vec2 f(dir.x,dir.z),r(-f.y,f.x);
        h.tri(center+f*9.f,center-f*6.f+r*5.5f,center-f*6.f-r*5.5f,driving?orange:mint);
        h.rect(mx+sz-40,my+sz-10,32,1,mint);
        h.text(mx+sz-42,my+sz+13,1.4f,"40 M",dim);
        std::snprintf(top,sizeof(top),"%d X %d M",int(GRID*TILE),int(GRID*TILE));
        h.text(mx,my+sz+13,1.4f,top,dim);
        std::string_view prompt;
        const int chaser=game.officerChasing();
        if(game.dead())prompt=tr("VOCE MORREU","YOU DIED");
        else if(game.arrested()||game.cuffed())prompt=tr("ALGEMADO / PRESO","HANDCUFFED / ARRESTED");
        else if(driving&&!isBoat(veh)&&veh.health<=0&&!veh.burnt)
            prompt=view.gamepad?tr("CARRO PEGANDO FOGO / Y PARA SAIR","CAR ON FIRE / Y TO EXIT"):tr("CARRO PEGANDO FOGO / E PARA SAIR","CAR ON FIRE / E TO EXIT");
        else if(game.surrendered)prompt=tr("RENDIDO / MEXA-SE PARA TENTAR FUGIR","SURRENDERED / MOVE TO TRY TO ESCAPE");
        else if(game.aimedAt()&&!driving)prompt=view.gamepad?tr("ARMA APONTADA / SOLTE O CONTROLE PARA SE RENDER","AT GUNPOINT / RELEASE CONTROLS TO SURRENDER"):tr("ARMA APONTADA / FIQUE PARADO PARA SE RENDER","AT GUNPOINT / STAND STILL TO SURRENDER");
        else if(chaser>=0&&game.wanted.stars>0)prompt=view.gamepad?tr("POLICIAL VINDO / A PARA CORRER","OFFICER APPROACHING / A TO RUN"):tr("POLICIAL VINDO / SHIFT PARA CORRER","OFFICER APPROACHING / SHIFT TO RUN");
        else if(game.theftNotice>0)prompt=tr("LEVARAM SEU CARRO","YOUR CAR WAS STOLEN");
        else if(game.down())prompt=tr("RAGDOLL / RECUPERANDO","RAGDOLL / RECOVERING");
        else if(game.climbingRoof())prompt=tr("SUBINDO AO TETO","CLIMBING ONTO ROOF");
        else if(game.climbing())prompt=tr("ABRINDO ACESSO / SUBINDO","OPENING DOOR / CLIMBING");
        else if(game.onVehicleRoof())prompt=view.gamepad?tr("TETO / X PULA / B DESCE","ROOF / X JUMP / B DISMOUNT"):
            tr("TETO / ESPACO PULA / G DESCE","ROOF / SPACE JUMP / G DISMOUNT");
        else if(flooding&&veh.waterStall)prompt=view.gamepad?tr("MOTOR ALAGADO / Y PARA SAIR","FLOODED ENGINE / Y TO EXIT"):tr("MOTOR ALAGADO / E PARA SAIR","FLOODED ENGINE / E TO EXIT");
        else if(game.sinkNotice>0)prompt=tr("O BARCO AFUNDOU / NADE ATE A COSTA","BOAT SANK / SWIM TO SHORE");
        else if(swimming&&breath<=0.f)prompt=tr("SEM AR / AFUNDANDO - NADE PARA O RASO","OUT OF AIR / SWIM TO SHALLOW WATER");
        else if(sinking&&veh.flood>.25f)prompt=tr("O BARCO ESTA AFUNDANDO / VOLTE PARA A COSTA","BOAT SINKING / HEAD TO SHORE");
        else if(tipped&&veh.righting)prompt=tr("VOLTANDO SOBRE AS RODAS","RIGHTING THE CAR");
        else if(tipped&&veh.nudgeTime>0)prompt=tr("AFASTANDO DA PAREDE","MOVING AWAY FROM WALL");
        else if(tipped&&veh.stuckTimer>=UnflipDelay&&veh.unflipBlocked)
            prompt=view.gamepad?tr("BLOQUEADO / SEM ESPACO - Y PARA SAIR","BLOCKED / Y TO EXIT"):tr("BLOQUEADO / SEM ESPACO - E PARA SAIR","BLOCKED / E TO EXIT");
        else if(tipped&&veh.stuckTimer>=UnflipDelay)
            prompt=view.gamepad?tr("CAPOTADO / SEGURE B PARA DESVIRAR","OVERTURNED / HOLD B TO RIGHT CAR"):tr("CAPOTADO / SEGURE G PARA DESVIRAR","OVERTURNED / HOLD G TO RIGHT CAR");
        else if(tipped&&veh.rockBlocked)prompt=view.gamepad?tr("SEM ESPACO / Y PARA SAIR","NO ROOM / Y TO EXIT"):tr("SEM ESPACO / E PARA SAIR","NO ROOM / E TO EXIT");
        else if(tipped)prompt=view.gamepad?tr("BALANCE O ANALOGICO ESQ. PARA OS LADOS","ROCK LEFT STICK SIDE TO SIDE"):tr("ALTERNE A E D PARA DESVIRAR","ALTERNATE A AND D TO RIGHT CAR");
        else if(driving&&!isBoat(veh)&&veh.health<30.f)prompt=tr("MOTOR SOLTANDO FUMACA","ENGINE SMOKING");
        else if(driving&&std::abs(veh.speed)>=2.f)prompt=view.gamepad?tr("LT / FREIO","LT / BRAKE"):tr("ESPACO / FREIO","SPACE / BRAKE");
        else if(driving&&isBoat(veh))prompt=view.gamepad?tr("Y / SAIR DA LANCHA","Y / EXIT BOAT"):tr("E / SAIR DA LANCHA","E / EXIT BOAT");
        else if(driving)prompt=view.gamepad?tr("Y / SAIR DO CARRO","Y / EXIT CAR"):tr("E / SAIR DO CARRO","E / EXIT CAR");
        else if(game.canClimb())prompt=view.gamepad?tr("Y / SUBIR PELA PORTA","Y / CLIMB INTO CAR"):tr("E / SUBIR PELA PORTA","E / CLIMB INTO CAR");
        else if(game.canCarjack())prompt=view.gamepad?tr("Y / TOMAR O CARRO","Y / TAKE CAR"):tr("E / TOMAR O CARRO","E / TAKE CAR");
        else if(game.canClimbRoof())prompt=view.gamepad?tr("B / SUBIR NO TETO   Y / ENTRAR","B / CLIMB ONTO ROOF   Y / ENTER"):
            tr("G / SUBIR NO TETO   E / ENTRAR","G / CLIMB ONTO ROOF   E / ENTER");
        else if(game.canEnter())prompt=view.gamepad?tr("Y / ENTRAR NO VEICULO","Y / ENTER VEHICLE"):tr("E / ENTRAR NO VEICULO","E / ENTER VEHICLE");
        else if(swimming)prompt=view.gamepad?tr("ANALOGICO ESQ / NADAR","LEFT STICK / SWIM"):tr("WASD / NADAR","WASD / SWIM");
        else if(game.threatened())prompt=view.gamepad?tr("BRIGA - B / EMPURRAR","BRAWL - B / SHOVE"):tr("BRIGA - F / EMPURRAR","BRAWL - F / SHOVE");
        else if(game.canShove())prompt=view.gamepad?tr("B / EMPURRAR   RB / SOCO","B / SHOVE   RB / PUNCH"):tr("F / EMPURRAR   CLIQUE / SOCO","F / SHOVE   CLICK / PUNCH");
        else prompt=view.gamepad?tr("ANALOGICO ESQ / ANDAR","LEFT STICK / WALK"):tr("WASD / ANDAR","WASD / WALK");
        float width=float(prompt.size())*12+34;
        h.rect((W-width)/2,H-69,width,37,ink);
        h.rect((W-width)/2,H-69,width,1,line);
        h.text((W-width)/2+17,H-58,2,prompt,pale);
        const float controlsY=game.ecs.get<Ped>(game.player).fireExposure>.025f&&!game.dead()?H-250.f:H-228.f;
        h.text(28,controlsY,1.55f,view.gamepad?(view.captureMenu?tr("MENU E X / CONTROLES","MENU THEN X / CONTROLS"):tr("MENU / CONTROLES","MENU / CONTROLS")):tr("F1 / CONTROLES","F1 / CONTROLS"),dim);
        float panelY=119.f;
        if(view.help){
            h.rect(26,panelY,402,320,ink);h.rect(26,panelY,3,320,mint);
            h.text(42,panelY+15,2.1f,view.gamepad?tr("CONTROLE XBOX","XBOX CONTROLLER"):tr("CONTROLES","CONTROLS"),mint);
            const char* keyboardRows[]={"WASD / ANDAR OU DIRIGIR","MOUSE / ORBITAR CAMERA","SHIFT / CORRER   F / EMPURRAR",
                                "E / ENTRAR OU SAIR","ESPACO / FREAR","F2 / DEBUG     F3 / CAMERA LENTA",
                                "R / CHUVA     T / HORA     F5 / GLSL","F6 / ATROPELAMENTO   F7 / COLISAO",
                                "F8 / EXPLOSAO   F10 / PERSEGUICAO","F9 / CAM LIVRE  C / CARGA  BKSP / CIDADE",
                                "5 / BRIGA  6 / ROUBO  9 / MASSA  0 / LANCHA","F11 / CAPOTAMENTO   A E D / DESVIRAR",
                                "1 / POSTE  2 / EXPLOSAO  3 / POLICIA  4 / MORTE",
                                "Q OU CLIQUE ESQ / SOCO   G / DESVIRAR",
                                "Y RENDICAO U TIROTEIO I BATER O ILHA P CURVA",
                                "H DESVIRAR J RAGDOLL K AFUNDAR L AFOGAR",
                                "Z PERSEGUICAO V FLORESTA N MONTANHA","G A PE / SUBIR NO TETO OU DESCER"};
            const char* xboxRows[]={"ANALOGICO ESQ / ANDAR OU VIRAR","ANALOGICO DIR / ORBITAR CAMERA",
                                    "RT / ACELERAR   LT / FREAR OU RE","X / PULAR  B / EMPURRAR  L3 / AGACHAR",
                                    "Y / ENTRAR OU SAIR   LB / CIDADE","A / CORRER   TOQUES / CORRER MAIS",
                                    "A NO CARRO / FREIO DE MAO   VIEW / LENTO","D-PAD ESQ / ATROPELAMENTO",
                                    "D-PAD DIR / COLISAO","D-PAD CIMA / EXPLOSAO",
                                    "D-PAD BAIXO / PERSEGUICAO","CAPOTADO / ALTERNE ANALOGICO ESQ.",
                                    "TECLADO 1 A 4 / CENAS NOVAS","RB A PE / SOCO   B CAPOTADO / DESVIRAR",
                                    "TECLADO Y U I O P / CENAS DA V3",
                                    "TECLADO H J K L / CENAS DA V4",
                                    "TECLADO Z V N / POLICIA FLORESTA SERRA","B JUNTO AO CARRO / SUBIR NO TETO"};
            h.rect(26,panelY+320,402,51,ink);
            const char* enKeyboard[]={"WASD / WALK OR DRIVE","MOUSE / ORBIT CAMERA","SHIFT / SPRINT   F / SHOVE",
                "E / ENTER OR EXIT","SPACE / JUMP OR BRAKE","F2 / DEBUG   F3 / SLOW MOTION","R / RAIN   T / TIME   F5 / SHADERS",
                "F6 / PEDESTRIAN IMPACT   F7 / CRASH","F8 / BLAST   F10 / PURSUIT","F9 / FREE CAMERA   C / CARGO",
                "F11 / ROLLOVER   A AND D / ROCK CAR","Q OR LEFT CLICK / PUNCH   G / RIGHT CAR","ESC / PAUSE AND CAPTURE","ALT+ENTER / FULLSCREEN   P / CORNER TEST",
                "G ON FOOT / CLIMB ONTO ROOF OR DISMOUNT"};
            const char* enXbox[]={"LEFT STICK / MOVE OR STEER","RIGHT STICK / ORBIT CAMERA","RT / THROTTLE   LT / BRAKE OR REVERSE",
                "X / JUMP   B / SHOVE   L3 / CROUCH","Y / ENTER OR EXIT   LB / CITY","HOLD OR TAP A / SPRINT",
                "A WHILE DRIVING / HANDBRAKE","D-PAD LEFT / PEDESTRIAN IMPACT","D-PAD RIGHT / CRASH","D-PAD UP / BLAST",
                "D-PAD DOWN / PURSUIT","ROCK LEFT STICK TO RIGHT THE CAR","RB / PUNCH   VIEW / SLOW MOTION","MENU / PAUSE AND CAPTURE","B BY A CAR / CLIMB ONTO ROOF"};
            const auto rows=view.english?(view.gamepad?enXbox:enKeyboard):(view.gamepad?xboxRows:keyboardRows);
            for(int i=0;i<(view.english?15:18);++i)h.text(42,panelY+40+float(i)*17.5f,1.55f,rows[i],pale);
            panelY+=387.f;
        }
        if(view.debug){
            h.rect(26,panelY,382,333,ink);h.rect(26,panelY,3,333,orange);
            h.text(42,panelY+13,1.9f,tr("DEBUG / TELEMETRIA","DEBUG / TELEMETRY"),orange);
            h.text(42,panelY+38,1.65f,scenarioName(game.scenario,view.english),pale);
            const auto& tel=game.telemetry;
            std::snprintf(top,sizeof(top),tr("PEDESTRES %d / RAGDOLLS %d","PEDESTRIANS %d / RAGDOLLS %d"),tel.pedestrians,tel.activeRagdolls);
            h.text(42,panelY+63,1.65f,top,mint);
            std::snprintf(top,sizeof(top),tr("IMPACTOS %d / ATROPELAMENTOS %d","IMPACTS %d / PEDESTRIAN HITS %d"),tel.impacts,tel.runovers);
            h.text(42,panelY+85,1.65f,top,pale);
            std::snprintf(top,sizeof(top),tr("EJECOES %d / ULTIMO %3.0f KM/H","EJECTIONS %d / LAST %3.0f KM/H"),tel.ejections,double(tel.impactSpeed*3.6f));
            h.text(42,panelY+107,1.65f,top,pale);
            std::snprintf(top,sizeof(top),tr("CARROS IA %d / VIDROS %d / EMPURROES %d","AI CARS %d / GLASS %d / PUSHES %d"),tel.civilianCars,tel.glassBreaks,tel.vehiclePushes);
            h.text(42,panelY+129,1.50f,top,pale);
            // 1.6.0: what the tyres are doing. Axle loads are shown as a share of the total weight.
            const float load=std::max(1.f,veh.frontLoad+veh.rearLoad);
            std::snprintf(top,sizeof(top),tr("G CURVA %+.2f / LONGITUDINAL %+.2f","LATERAL G %+.2f / LONGITUDINAL %+.2f"),double(veh.curveG),double(veh.longG));
            h.text(42,panelY+151,1.50f,top,mint);
            std::snprintf(top,sizeof(top),tr("EIXO DIANT %2.0f / TRAS %2.0f / PISO %.2f","AXLE FRONT %2.0f / REAR %2.0f / GRIP %.2f"),
                          double(100.f*veh.frontLoad/load),double(100.f*veh.rearLoad/load),double(veh.surface));
            h.text(42,panelY+173,1.50f,top,pale);
            std::snprintf(top,sizeof(top),tr("MASSA %4.0f KG / PATINAGEM %.2f","MASS %4.0f KG / WHEELSPIN %.2f"),double(vehicleMass(veh)),double(veh.wheelSpin));
            h.text(42,panelY+195,1.50f,top,pale);
            std::snprintf(top,sizeof(top),tr("OBJETOS %d / LANCADOS %d / VIATURAS %d","OBJECTS %d / MOVED %d / POLICE %d"),tel.activeProps,tel.propHits,tel.copsActive);
            h.text(42,panelY+217,1.50f,top,pale);
            std::snprintf(top,sizeof(top),tr("EMPURROES A PE %d / BRIGAS %d / SOCOS %d / ROUBOS %d","SHOVES %d / BRAWLS %d / PUNCHES %d / THEFTS %d"),tel.shoves,tel.grudges,tel.punches,tel.carThefts);
            h.text(42,panelY+239,1.50f,top,orange);
            std::snprintf(top,sizeof(top),tr("POSTES %d / FOGO %d / EXPLOSOES %d / MORTES %d","POSTS %d / FIRES %d / BLASTS %d / DEATHS %d"),tel.postsBroken,tel.fires,tel.explosions,tel.deaths);
            h.text(42,panelY+261,1.50f,top,orange);
            std::snprintf(top,sizeof(top),tr("VIDA %3.0f / CARRO %3.0f / PRISOES %d / PORTAS %d","HEALTH %3.0f / CAR %3.0f / ARRESTS %d / DOORS %d"),
                          double(game.playerHealth()),double(veh.health),tel.arrests,tel.doorPulls);
            h.text(42,panelY+283,1.50f,top,pale);
            h.text(42,panelY+308,1.5f,tr("F2 / FECHAR   F3 / ALTERAR TEMPO","F2 / CLOSE   F3 / SLOW MOTION"),dim);
            panelY+=349.f;
        }
        if(!assets.status.empty())h.text(42,panelY+2,1.6f,assets.status,orange);
        if(impactLabel>.001f&&game.impact.serial!=0){
            constexpr const char* enImpact[]={"PEDESTRIAN IMPACT","COLLISION","DRIVER EJECTED","BLAST WAVE"};
            std::string_view label=tr(impactName(game.impact.kind),enImpact[static_cast<int>(game.impact.kind)]);
            float fade=glm::clamp(impactLabel*2.f,0.f,1.f);
            float w=std::max(290.f,float(label.size())*14.4f+36.f);
            float x=(W-w)*.5f,py=W<1200.f&&(view.help||view.debug)?panelY+30.f:108.f;
            h.rect(x,py,w,71,{ink.r,ink.g,ink.b,ink.a*fade});
            h.rect(x,py,w,2,{orange.r,orange.g,orange.b,fade});
            h.text((W-float(label.size())*14.4f)*.5f,py+13,2.4f,label,{pale.r,pale.g,pale.b,fade});
            if(game.impact.kind==ImpactKind::Blast)
                std::snprintf(top,sizeof(top),tr("RAGDOLLS ATIVOS / %d","ACTIVE RAGDOLLS / %d"),game.telemetry.activeRagdolls);
            else std::snprintf(top,sizeof(top),tr("IMPACTO  /  %.0f KM/H","IMPACT  /  %.0f KM/H"),double(game.telemetry.impactSpeed*3.6f));
            h.text((W-float(std::strlen(top))*9.6f)*.5f,py+44,1.6f,top,{orange.r,orange.g,orange.b,fade});
        }
        if(view.mediaNotice){
            const float x=W-258.f;
            h.rect(x,126,232,27,ink);
            h.text(x+9,132,1.55f,view.mediaNotice,orange);
        }
        if(view.consoleLine){
            float consoleW=std::min(690.f,W-62.f),x=(W-consoleW)*.5f,yc=H-185.f;
            h.rect(x,yc,consoleW,100,{.036f,.055f,.072f,.97f});
            h.rect(x,yc,consoleW,2,mint);
            h.text(x+16,yc+13,1.75f,tr("CONSOLE / ENTER PARA EXECUTAR","CONSOLE / ENTER TO RUN"),mint);
            h.rect(x+16,yc+35,consoleW-32,32,{.10f,.17f,.18f,1});
            h.text(x+24,yc+44,1.7f,"CMD:",dim);
            std::string value(view.consoleLine);
            std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return char(std::toupper(c));});
            const auto limit=size_t((consoleW-90.f)/10.2f);
            if(value.size()>limit)value.erase(0,value.size()-limit);
            h.text(x+77,yc+44,1.7f,value,pale);
            h.rect(x+77+10.2f*float(value.size()),yc+43,2,13,mint);
            h.text(x+16,yc+78,1.15f,"CITY / ILHA / CURVA / DESVIRAR / RAGDOLL / AFUNDAR / AFOGAR / PERSEGUICAO / FLORESTA / MONTANHA / WANTED3",dim);
        }
        // 1.6.1 v3: small health bars over the heads of people just hit, and what the police shout.
        for(size_t i=0;i<game.healthBars.size();++i){
            const float timer=game.healthBars[i];
            if(timer<=0.f)continue;
            const auto& w=game.crowd.walkers()[i];
            if(!w.active||w.riding)continue;
            const vec3 head=game.falls[i]?game.falls[i]->rig.pelvis()+vec3(0,.85f,0):glm::mix(w.prev,w.p,view.alpha)+vec3(0,2.12f,0);
            const vec4 clip=lastVP*vec4(head,1.f);
            if(clip.w<.5f)continue;
            const vec3 ndc=vec3(clip)/clip.w;
            if(std::abs(ndc.x)>1.05f||std::abs(ndc.y)>1.05f||ndc.z>1.f)continue;
            const float distance=clip.w;
            if(distance>60.f)continue;
            const float barScale=std::clamp(12.f/distance,.55f,1.35f);
            const float bw=52.f*barScale,bh=std::max(4.f,7.f*barScale);
            const float sx=(ndc.x*.5f+.5f)*W-bw*.5f,sy=(1.f-(ndc.y*.5f+.5f))*H-bh;
            const float fade=std::clamp(timer/.9f,0.f,1.f);
            const float hp=std::clamp(w.health/Walker::MaxHealth,0.f,1.f);
            const vec3 green(.30f,.92f,.38f),yellow(1.f,.84f,.20f),red(1.f,.20f,.14f);
            const vec3 c=hp>.5f?glm::mix(yellow,green,(hp-.5f)*2.f):glm::mix(red,yellow,hp*2.f);
            h.rect(sx-2,sy-2,bw+4,bh+4,{.02f,.03f,.04f,.75f*fade});
            h.rect(sx,sy,bw,bh,{.16f,.10f,.10f,.85f*fade});
            if(hp>0.f)h.rect(sx,sy,bw*hp,bh,{c.r,c.g,c.b,fade});
            if(w.officer)h.rect(sx,sy-3,bw,2,{.35f,.55f,1.f,fade});   // a blue line over officers
        }
        if(game.shout!=Game::Shout::None&&game.shoutTimer>0&&!game.dead()){
            const char* words=game.shout==Game::Shout::Freeze?tr("PARADO!","STOP!"):game.shout==Game::Shout::HandsUp?tr("MAOS PRA CIMA!","HANDS UP!"):
                game.shout==Game::Shout::Surrender?tr("RENDIDO","SURRENDERED"):tr("POLICIA ATIRANDO!","POLICE FIRING!");
            const float shoutSize=4.2f,shoutWidth=float(std::strlen(words))*6.f*shoutSize;
            const vec4 tone=game.shout==Game::Shout::Surrender?vec4(pale.r,pale.g,pale.b,1):game.shout==Game::Shout::Fire?vec4(1,.25f,.18f,1):orange;
            h.rect((W-shoutWidth)*.5f-18,H*.24f-14,shoutWidth+36,shoutSize*7.f+28,{.03f,.04f,.05f,.72f});
            h.text((W-shoutWidth)*.5f,H*.24f,shoutSize,words,tone);
        }
        // 1.6.1 v4: far out at sea, a warning before the boat starts to take water.
        {
            const vec3 at=game.focus().p;
            const bool onWater=(driving&&isBoat(veh))||swimming;
            const float danger=onWater?dangerWater(at):-1000.f;
            if(danger>-DangerWarn&&!game.dead()){
                const bool blink=std::fmod(sceneTime*2.f,1.f)<.7f;
                const char* title=danger>0.f?tr("AGUAS PERIGOSAS / VOLTE","DANGEROUS WATER / TURN BACK"):tr("AGUAS PERIGOSAS A FRENTE","DANGEROUS WATER AHEAD");
                const float size=3.2f,tw=float(std::strlen(title))*6.f*size;
                h.rect((W-tw)*.5f-18,H*.15f-12,tw+36,size*7.f+24,{.20f,.03f,.02f,.78f});
                if(blink||danger<=0.f)h.text((W-tw)*.5f,H*.15f,size,title,{1,.42f,.25f,1});
            }
            // Police radio.
            if(game.radioTimer>0&&game.radio){
                const float fade=std::clamp(game.radioTimer/.5f,0.f,1.f);
                const auto message=policeRadio(game.radio,view.english);
                const float size=1.7f,tw=float(message.size())*6.f*size;
                const float rx=(W-tw)*.5f,ry=H-118.f;
                h.rect(rx-14,ry-9,tw+28,size*7.f+18,{.03f,.05f,.10f,.80f*fade});
                h.rect(rx-14,ry-9,3,size*7.f+18,{.35f,.55f,1.f,fade});
                h.text(rx,ry,size,message,{.70f,.82f,1.f,fade});
            }
        }
        // 1.6.1 v2: hurt flash at the screen edges, then the death / arrest fade and its message.
        {
            const auto& ped=game.ecs.get<Ped>(game.player);
            const float hurt=ped.hurtFlash;
            if(ped.fireExposure>.025f&&!game.dead()){
                const vec4 heat(1.f,.34f,.055f,.32f*std::min(1.f,ped.fireExposure*1.5f));
                h.rect(0,0,W,18,heat);h.rect(0,H-18,W,18,heat);h.rect(0,18,18,H-36,heat);h.rect(W-18,18,18,H-36,heat);
            }
            if(hurt>.01f&&!game.dead()){
                const vec4 red(.75f,.03f,.02f,.32f*hurt);
                h.rect(0,0,W,22,red);h.rect(0,H-22,W,22,red);h.rect(0,22,22,H-44,red);h.rect(W-22,22,22,H-44,red);
            }
            const float black=game.fade();
            if(black>.001f)h.rect(0,0,W,H,{0,0,0,black});
            const bool showing=(game.fadeKind!=Game::Fade::None&&game.fadeTimer>.7f)||game.bannerTimer>0;
            if(showing&&game.banner!=Game::Fade::None){
                const bool died=game.banner==Game::Fade::Dying;
                const char* title=died?tr("VOCE MORREU","YOU DIED"):tr("PRESO","ARRESTED");
                const char* sub=died?tr("HOSPITAL DO DISTRITO 07","DISTRITO 07 HOSPITAL"):tr("DELEGACIA DO DISTRITO 07","DISTRITO 07 POLICE STATION");
                const float appear=game.fadeKind!=Game::Fade::None?std::clamp((game.fadeTimer-.7f)/.8f,0.f,1.f):
                    std::clamp(game.bannerTimer/.6f,0.f,1.f);
                const float size=7.f,titleWidth=float(std::strlen(title))*6.f*size;
                const vec4 tone=died?vec4(1,.28f,.22f,appear):vec4(orange.r,orange.g,orange.b,appear);
                h.text((W-titleWidth)*.5f,H*.40f,size,title,tone);
                const float subWidth=float(std::strlen(sub))*6.f*2.f;
                h.text((W-subWidth)*.5f,H*.40f+size*7.f+22.f,2.f,sub,{pale.r,pale.g,pale.b,appear*.85f});
            }
        }
        flushHud(view);
    }
    void drawPauseMenu(const View& view,const PauseMenu& menu){
        const PauseMenuLayout layout(view.w,view.h,menu.page);
        const float scale=layout.scale,x=layout.x,y=layout.y,h=layout.height;
        constexpr float w=PauseMenuLayout::width;
        const vec4 mint(.56f,.93f,.80f,1), white(.92f,.96f,.94f,1), dim(.65f,.75f,.75f,1);
        auto& ui=hud;ui.v.clear();ui.scale=scale;
        ui.rect(0,0,float(view.w)/scale,float(view.h)/scale,{.015f,.027f,.035f,.64f});
        ui.rect(x+8,y+10,w,h,{.01f,.015f,.02f,.45f});
        ui.rect(x,y,w,h,{.046f,.073f,.085f,.99f});
        ui.rect(x,y,w,3,mint);
        ui.text(x+24,y+23,2.f,"DISTRITO 07",mint);
        const bool main=menu.page==PausePage::Main;
        const bool locations=menu.page==PausePage::Locations;
        const auto tr=[&](const char* pt,const char* en){return view.english?en:pt;};
        ui.text(x+24,y+50,4.8f,main?tr("JOGO PAUSADO","GAME PAUSED"):locations?tr("EXPLORAR DISTRITO 07","EXPLORE DISTRITO 07"):tr("OPCOES","SETTINGS"),white);
        ui.text(x+24,y+103,1.65f,main?tr("ESCOLHA UMA ACAO","CHOOSE AN ACTION"):locations?tr("ABRA UM LOCAL OU CENARIO","CHOOSE A LOCATION OR SCENARIO"):tr("AJUSTES DA PARTIDA ATUAL","SETTINGS FOR THIS SESSION"),dim);
        const char* mainLabels[]={"CONTINUAR", "TIRAR FOTO PNG",
            menu.finishing?"SALVANDO MP4":menu.recording?"PARAR GRAVACAO":"GRAVAR MP4", "ABRIR CAPTURAS", "EXPLORAR MAPA", "OPCOES", "SAIR DO JOGO"};
        const char* locationsLabels[]={"CENTRO", "COSTA", "LAGO", "FLORESTA", "SERRA", "PERSEGUICAO", "VOLTAR"};
        const char* settingsLabels[]={"CAPTURA SEM HUD", "SINCRONIA VERTICAL", "SOM DO JOGO", "SENSIBILIDADE DO MOUSE", "CHUVA", "AVANCAR HORARIO", "TELA CHEIA", "IDIOMA", "SEMPRE DIA", "VOLTAR"};
        const char* enMain[]={"RESUME","TAKE PNG SCREENSHOT",menu.finishing?"SAVING MP4":menu.recording?"STOP RECORDING":"RECORD MP4",
            "OPEN CAPTURE FOLDER","EXPLORE MAP","SETTINGS","QUIT GAME"};
        const char* enLocations[]={"DOWNTOWN","COAST","LAKE","FOREST","MOUNTAINS","PURSUIT","BACK"};
        const char* enSettings[]={"CAPTURE WITHOUT HUD","VERTICAL SYNC","GAME SOUND","MOUSE SENSITIVITY","RAIN","ADVANCE TIME","FULLSCREEN","LANGUAGE","ALWAYS DAY","BACK"};
        const char* mainValues[]={"ESC", "CTRL+F5", "CTRL+F9", "", "", "", ""};
        const char* locationValues[]={"CIDADE", "MAR", "AGUA DOCE", "MATA", "MONTANHA", "POLICIA", "ESC"};
        const char* enLocationValues[]={"CITY","SEA","FRESH WATER","WOODS","HIGHLANDS","POLICE","ESC"};
        const char* sensitivities[]={tr("BAIXA","LOW"),tr("MEDIA","MEDIUM"),tr("ALTA","HIGH")};
        const auto on=[&](bool enabled){return enabled?tr("SIM","YES"):tr("NAO","NO");};
        const char* settingsValues[]={on(menu.clean),on(menu.vsync),on(menu.sound),sensitivities[menu.sensitivity],
            on(menu.raining),menu.alwaysDay?tr("FIXO","LOCKED"):tr("3 HORAS","3 HOURS"),on(menu.fullscreen),tr("PORTUGUES","ENGLISH"),on(menu.alwaysDay),"ESC"};
        const auto labels=main?(view.english?enMain:mainLabels):locations?(view.english?enLocations:locationsLabels):
            (view.english?enSettings:settingsLabels);
        const auto values=main?mainValues:locations?(view.english?enLocationValues:locationValues):settingsValues;
        const float left=x+PauseMenuLayout::inset;
        for(int i=0;i<layout.rows;++i){
            const float top=layout.rowY(i);
            const bool active=i==menu.selected;
            ui.rect(left,top,w-2*PauseMenuLayout::inset,PauseMenuLayout::rowHeight,
                    active?vec4(.125f,.259f,.251f,1):vec4(.077f,.119f,.138f,1));
            ui.rect(left,top,3,PauseMenuLayout::rowHeight,active?mint:vec4(.22f,.32f,.34f,1));
            ui.text(left+20,top+23,2.4f,labels[i],active?mint:white);
            ui.text(x+w-130,top+25,1.65f,values[i],dim);
        }
        ui.rect(x+24,y+h-72,w-48,1,{.24f,.37f,.39f,1});
        const char* footer=main?tr("DOCUMENTOS / DISTRITO 07 / CAPTURAS","DOCUMENTS / DISTRITO 07 / CAPTURAS"):locations?tr("ESC / VOLTAR","ESC / BACK"):tr("ALT+ENTER / TELA CHEIA","ALT+ENTER / FULLSCREEN");
        ui.text(x+24,y+h-58,1.7f,menu.notice?menu.notice:footer,menu.notice?mint:dim);
        ui.text(x+24,y+h-31,1.45f,tr("MOUSE / SETAS + ENTER / CONTROLE XBOX","MOUSE / ARROWS + ENTER / XBOX CONTROLLER"),dim);
        flushHud(view);
    }
    void flushHud(const View& view){
        auto& h=hud;
        const auto& shader=assets.programs[3];
        glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(shader.id);glUniform2f(shader.viewport,float(view.w),float(view.h));
        glBindVertexArray(hudVAO);
        glNamedBufferData(hudVBO,GLsizeiptr(h.v.size()*sizeof(UiVertex)),h.v.data(),GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES,0,GLsizei(h.v.size()));
        glDisable(GL_BLEND);
    }
    RenderStats draw(const Game& g,const Camera& cam,const View& view){
        RenderStats stats{};
        resize(view.w,view.h);
        float aspect=float(view.w)/float(view.h);
        mat4 camera=glm::lookAt(cam.eye,cam.target,vec3(0,1,0));
        mat4 vp=glm::perspective(cam.fov,aspect,NEAR,FAR)*camera;
        const auto actorsStart=std::chrono::steady_clock::now();
        const auto actors=g.actors(view.alpha);
        for(auto& items:actorMeshes)items.clear();
        for(const auto& item:actors)actorMeshes[static_cast<std::size_t>(item.mesh)].push_back(item);
        stats.actorsMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-actorsStart).count();
        float t=(view.clock-.25f)*2*PI;
        vec3 sun=glm::normalize(vec3(.93f*std::cos(t),std::sin(t),.46f*std::cos(t)+.16f));
        std::array<mat4,3> lm{mat4(1),mat4(1),mat4(1)};
        glEnable(GL_DEPTH_TEST);glEnable(GL_CULL_FACE);glCullFace(GL_BACK);
        glDepthFunc(GL_LESS);glDepthMask(GL_TRUE);
        if(sun.y>-.035f){
            glBindFramebuffer(GL_FRAMEBUFFER,fbo);glViewport(0,0,shadowSize,shadowSize);
            auto& program=assets.programs[1];glUseProgram(program.id);
            glUniform1f(program.time,sceneTime);glUniform1f(program.rain,view.rain);
            glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(1.3f,1.4f);
            for(int i=0;i<3;++i){
                float start=i==0?NEAR:splits[i-1]*.79f;
                lm[i]=lightMatrix(cam,aspect,sun,start,splits[i],shadowSize);
                Frustum fr(lm[i]);batch.clear();
                for(auto& tile:g.world.tiles)if(fr.visible(tile.bounds)){
                    for(auto& item:tile.solid){
                        int k=int(item.tint.a);
                        if(k!=Asphalt&&k!=Concrete)appendStatic(item);
                    }
                    // 1.6.1 v4: trees cast shadows near the camera (simple ones further out).
                    if(!tile.trees.empty()){
                        const vec3 nearest=glm::clamp(cam.eye,tile.bounds.lo,tile.bounds.hi);
                        const float d=glm::distance(nearest,cam.eye);
                        if(i<2&&d<105.f)appendStatic(tile.trees);
                        else if(d<splits[2]+20.f)appendStatic(tile.treesFar);
                    }
                }
                for(const auto& object:g.world.sceneInstances())
                    if(object.visible&&fr.visible(object.bounds))batch.push_back(object.item);
                glNamedFramebufferTextureLayer(fbo,GL_DEPTH_ATTACHMENT,shadow,0,i);
                glClear(GL_DEPTH_BUFFER_BIT);
                glUniformMatrix4fv(program.light,1,GL_FALSE,glm::value_ptr(lm[i]));
                instances();stats.shadowInstances+=int(batch.size());
                drawTerrain(fr,cam.eye,true);
            }
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
        glBindFramebuffer(GL_FRAMEBUFFER,frameFbo);glViewport(0,0,view.w,view.h);
        glClear(GL_DEPTH_BUFFER_BIT);
        auto& program=assets.programs[0];glUseProgram(program.id);
        glUniformMatrix4fv(program.vp,1,GL_FALSE,glm::value_ptr(vp));
        glUniformMatrix4fv(program.view,1,GL_FALSE,glm::value_ptr(camera));
        glUniformMatrix4fv(program.light,3,GL_FALSE,glm::value_ptr(lm[0]));
        glUniform3fv(program.eye,1,glm::value_ptr(cam.eye));
        glUniform3fv(program.sun,1,glm::value_ptr(sun));
        glUniform1f(program.rain,view.rain);glUniform1f(program.time,sceneTime);
        glUniform3fv(program.split,1,glm::value_ptr(splits));glUniform1f(program.texel,1.f/float(shadowSize));
        const auto& car=g.ecs.get<Transform>(g.car);
        vec3 dir=forward(angleMix(car.oldYaw,car.yaw,view.alpha));
        vec3 lamp=interpolated(car,view.alpha)+vec3(0,.63f,0)+dir*2.18f;
        glUniform3fv(program.lamp,1,glm::value_ptr(lamp));glUniform3fv(program.carDir,1,glm::value_ptr(dir));
        glBindTextureUnit(0,shadow);
        glBindTextureUnit(3,grain);
        glBindTextureUnit(4,details);
        Frustum fr(vp);batch.clear();
        for(const auto& tile:g.world.tiles)if(fr.visible(tile.bounds)){
            ++stats.tiles;
            appendStatic(tile.solid);
            vec3 nearest=glm::clamp(cam.eye,tile.bounds.lo,tile.bounds.hi);
            const float d2=glm::dot(nearest-cam.eye,nearest-cam.eye);
            if(d2<130.f*130.f)appendStatic(tile.detail);
            if(d2<52.f*52.f)for(const auto& plant:tile.understory){
                const vec3 offset=vec3(plant.model[3])-cam.eye;
                if(glm::dot(offset,offset)<65.f*65.f)appendStatic(plant);
            }
            // Tree silhouettes are kept in the distance with one canopy per trunk.
            if(!tile.trees.empty()){
                if(d2<170.f*170.f)appendStatic(tile.trees);
                else if(d2<650.f*650.f)appendStatic(tile.treesFar);
            }
        }
        for(const auto& object:g.world.sceneInstances())
            if(object.visible&&fr.visible(object.bounds))batch.push_back(object.item);
        instances();stats.instances=int(batch.size());
        terrainDraws=0;
        drawTerrain(fr,cam.eye,false);
        drawWater(fr,vp,g,cam,view,sun);
        glDisable(GL_CULL_FACE);glDepthFunc(GL_LEQUAL);glDepthMask(GL_FALSE);
        auto& sky=assets.programs[2];glUseProgram(sky.id);
        glUniformMatrix4fv(sky.inv,1,GL_FALSE,glm::value_ptr(glm::inverse(vp)));
        glUniform3fv(sky.eye,1,glm::value_ptr(cam.eye));glUniform3fv(sky.sun,1,glm::value_ptr(sun));
        glUniform1f(sky.rain,view.rain);
        glBindVertexArray(empty);glDrawArrays(GL_TRIANGLES,0,3);
        glDepthMask(GL_TRUE);
        sceneFx(g,view,cam,vp);
        drawSpray(g,cam,view,vp);
        drawSmoke(g,cam,view,vp);
        post(view);
        debugFx(view,vp);
        lastVP=vp;
        if(view.hud)overlay(g,view);
        return stats;
    }
};
Renderer::Renderer(const fs::path& dir,int s):impl(std::make_unique<Impl>(dir,s)){}
Renderer::~Renderer()=default;
RenderStats Renderer::draw(const Game& g,const Camera& c,const View& v){return impl->draw(g,c,v);}
void Renderer::drawHud(const Game& g,const View& v){impl->overlay(g,v);}
void Renderer::drawPauseMenu(const View& v,const PauseMenu& menu){impl->drawPauseMenu(v,menu);}
void Renderer::reload(bool force){impl->assets.reload(force);}
const std::string& Renderer::assetStatus()const{return impl->assets.status;}
}
