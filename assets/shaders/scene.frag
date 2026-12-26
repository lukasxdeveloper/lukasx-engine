#version 450 core
#include "atmosphere.glsl"
#include "surface_detail.glsl"
in vec3 w,n,local,objectMeters;
in vec2 chipUV;
in float depth;
in vec3 vertexColor;
flat in vec4 material;
layout(location=0) out vec4 color;
layout(binding=0) uniform sampler2DArrayShadow shadows;
layout(binding=3) uniform sampler2D grain;
uniform mat4 lightVP[3];
uniform vec3 splits,eye,sun,carLamp,carDir;
uniform float shadowTexel,rainAmount,sceneTime;
const float PI=3.14159265359;
float hash(vec2 v){return fract(sin(dot(v,vec2(27.132,93.83)))*43758.5453);}
float shadowAt(int i,vec3 normal,float nl){
    vec4 clip=lightVP[i]*vec4(w+normal*(.045+.045*float(i)),1.);
    vec3 p=clip.xyz/clip.w*.5+.5;
    float ref=p.z-max(.00009,.00040*(1.-nl));
    if(any(lessThan(p,vec3(0)))||any(greaterThan(p,vec3(1))))return 1.;
    vec2 t=vec2(shadowTexel)*.7;
    return .25*(texture(shadows,vec4(p.xy+t,i,ref))
                +texture(shadows,vec4(p.xy-t,i,ref))
                +texture(shadows,vec4(p.xy+t*vec2(-1,1),i,ref))
                +texture(shadows,vec4(p.xy+t*vec2(1,-1),i,ref)));
}
float visibility(vec3 norm,float nl){
    int i=depth<splits.x?0:depth<splits.y?1:2;
    if(depth>=splits.z)return 1.;
    float a=shadowAt(i,norm,nl);
    float start=i==0?0.:splits[i-1];
    float blend=smoothstep(mix(start,splits[i],.83),splits[i],depth);
    if(blend>0.) a=mix(a,i==2?1.:shadowAt(i+1,norm,nl),blend);
    return a;
}
vec2 materialPlane(vec3 norm){
    if(abs(norm.y)>=max(abs(norm.x),abs(norm.z)))return w.xz;
    return abs(norm.x)>abs(norm.z)?w.zy:w.xy;
}
float grout(vec2 q){
    vec2 edge=min(fract(q),1.-fract(q)),aa=clamp(fwidth(q),vec2(.001),vec2(.30));
    vec2 seam=1.-smoothstep(vec2(.017),vec2(.024)+aa,edge);
    return max(seam.x,seam.y)*(1.-smoothstep(.07,.26,max(aa.x,aa.y)));
}
void main(){
    int k=int(material.a+.5);
    if(k==12 && abs(chipUV.x) > (.50-chipUV.y)*.50) discard;
    vec3 base=material.r<0.?vertexColor:material.rgb,emission=vec3(0.);
    float rough=.83,metal=0.;
    float day=smoothstep(-.12,.26,sun.y);
    vec3 norm=normalize(n);
    vec3 d=w-eye;
    float dist=length(d);
    vec3 v=-d/max(dist,.0001);
    if(k==2){
        if(abs(local.y)<.5 && dist<210.){
            vec2 q=vec2((abs(local.x)>.5?w.z:w.x)/2.1,w.y/2.85);
            vec2 cell=floor(q), p=fract(q), aa=max(fwidth(q),vec2(.003));
            vec2 edges=smoothstep(vec2(.16,.27)-aa,vec2(.16,.27)+aa,p)*
                      (1.-smoothstep(vec2(.84,.87)-aa,vec2(.84,.87)+aa,p));
            float window=edges.x*edges.y*float(w.y>1.1)*(1.-smoothstep(125.,210.,dist));
            float rand=hash(cell+floor(w.xz/17.)*13.);
            base=mix(base,vec3(.027,.057,.079)*(1.1+rand*.5),window*.92);
            rough=mix(rough,.33,window);
            emission=vec3(1.2,.69,.27)*window*step(.69,rand)*(1.-day)*.95;
            base*=.94+.06*smoothstep(.02,.08,p.y);
        }else if(local.y>.5)base*=.64;
    }else if(k==3){rough=.29;metal=.52;}
    else if(k==4){rough=.47;metal=.79;}
    else if(k==5){rough=.20;metal=.47;}
    else if(k==6){emission=base*(.34+1.8*(1.-day));}
    else if(k==7){rough=.91;}
    else if(k==12){rough=.16;metal=.40;emission=base*(.12+.38*pow(1.-abs(dot(norm,v)),3.));}
    if(dist<112. && (k==0||k==1||k==2||k==7||k==11||k==15)){
        const float fade=1.-smoothstep(50.,112.,dist);
        vec2 plane=materialPlane(norm);
        vec2 stretch=k==7?vec2(1.15,.49):vec2(.71,.79);
        vec4 tex=texture(grain,plane*stretch);
        if(k==1 || k==11){
            const float aggregate=(tex.r-.5)*.48+(tex.g-.5)*.19;
            float tar=sin(w.x*.67+w.z*.32+(tex.b-.5)*.32);
            float seam=.11*smoothstep(.91,1.,abs(tar))*smoothstep(.37,.72,tex.b);
            base*=1.+fade*(aggregate-seam-(k==11?.28*tex.a:0.));
            rough=clamp(rough+fade*(tex.g-.5)*.15,.44,.99);
        }else if(k==0 || k==2){
            const float joints=grout(plane/(k==2?vec2(1.05,.76):vec2(1.40,1.40)));
            float stain=tex.a*(k==2?.17:.22);
            base*=1.+fade*((tex.r-.5)*.24+(tex.b-.5)*.15-joints*.19-stain);
        }else if(k==15){
            base*=1.+fade*((tex.r-.5)*.21+(tex.g-.5)*.27+(tex.b-.5)*.25-tex.a*.11);
        }else{
            base*=1.+fade*((tex.r-.5)*.18+(tex.b-.5)*.09);
        }
    }
    if(k==10||k==16)terrainMaterial(w,k==16,1.-smoothstep(26.,85.,dist),rainAmount,base,norm,rough);
    if(k==13||k==14||k==17){
        float fade=1.-smoothstep(34.,104.,dist);
        if(fade>0.)objectMaterial(k,objectMeters,local,fade,rainAmount,base,norm,rough);
        if(k==13)emission=base*(.08+.22*max(0.,-dot(norm,sun)))*day;
    }
    float wet=0.;
    if(rainAmount>.01 && (k==1 || k==11) && norm.y>.55){
        vec2 pool=w.xz*vec2(.20,.13);
        float puddleMask=sin(pool.x+.37*sin(pool.y))*sin(pool.y+.43*sin(pool.x));
        wet=rainAmount*(.42+.58*smoothstep(-.46,.68,puddleMask));
        rough=mix(rough,.18,wet);
        base*=1.-wet*.49;
        float ripple=sin(w.x*6.7+w.z*2.1+sceneTime*13.)*sin(w.z*5.7-sceneTime*9.);
        norm=normalize(norm+vec3(ripple,.0,-ripple)*wet*.018);
    }
    vec3 h=normalize(sun+v);
    float nl=max(dot(norm,sun),0.), nv=max(dot(norm,v),.001);
    float nh=max(dot(norm,h),0.), hv=max(dot(h,v),0.);
    float a=rough*rough,a2=a*a;
    float den=nh*nh*(a2-1.)+1.;
    float D=a2/(PI*den*den);
    float g=(rough+1.)*(rough+1.)*.125;
    float G=(nv/(nv*(1.-g)+g))*(nl/(nl*(1.-g)+g));
    vec3 F0=mix(vec3(.04),base,metal);
    vec3 F=F0+(1.-F0)*pow(1.-hv,5.);
    vec3 spec=D*G*F/max(.001,4.*nv*nl);
    vec3 diffuse=(1.-F)*(1.-metal)*base/PI;
    float sunOn=smoothstep(-.035,.17,sun.y);
    float sh=(sunOn>.01 && nl>.001)?visibility(norm,nl):1.;
    vec3 light=mix(vec3(3.2,1.22,.54),vec3(3.0,2.78,2.48),smoothstep(0.,.62,sun.y))*sunOn*(1.-.43*rainAmount);
    vec3 ambient=mix(vec3(.11,.135,.23),vec3(.53,.62,.74),day)*(.49+.51*max(norm.y,0.));
    vec3 c=(diffuse+spec)*light*nl*sh+base*ambient*(1.-metal*.54)+emission;
    if(day<.92 && dist<85.){
        vec3 toLamp=carLamp-w;
        float l2=dot(toLamp,toLamp);
        if(l2<3600.){
            vec3 l=toLamp*inversesqrt(max(l2,.001));
            float beam=smoothstep(.83,.965,dot(-l,carDir));
            c+=vec3(1.0,.79,.54)*base*beam*max(dot(norm,l),0.)*
                (1.-smoothstep(.30,.92,day))*42./(3.+l2);
        }
    }
    if(k==3||k==5||k==12)c+=skyBase(reflect(-v,norm),sun)*(F0*.48+pow(1.-nv,4.)*.19);
    if(wet>.01){
        vec3 refl=reflect(-v,norm);
        float grazing=.05+.57*pow(1.-nv,3.);
        c+=skyBase(refl,sun)*wet*grazing*.65;
        c+=vec3(1.08,.66,.36)*pow(max(dot(refl,sun),0.),28.)*wet*sunOn*.35*sh;
    }
    float fog=1.-exp(-dist*(mix(.0032,.00165,day)+rainAmount*.002)*(1.+dist*.00075));
    c=mix(c,skyBase(normalize(d),sun),fog);
    color=vec4(c,1.);
}
