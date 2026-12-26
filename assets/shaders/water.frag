#version 450 core
#include "atmosphere.glsl"
layout(binding=4) uniform sampler2DArray surfaceMap;
in vec3 worldPos,waveNormal;
in float bottom,crest;
out vec4 color;
uniform vec3 eye,sun;
uniform float sceneTime,level,rainAmount;
uniform int postMode,basin;

void main(){
    vec3 ray=worldPos-eye;
    float distanceToEye=length(ray);
    vec3 viewDir=-ray/max(.001,distanceToEye);
    float sunOn=smoothstep(-.10,.25,sun.y);
    vec3 result;
    if(postMode==0){
        vec3 normal=normalize(cross(dFdx(worldPos),dFdy(worldPos)));
        normal*=normal.y<0.?-1.:1.;
        float wet=1.-smoothstep(level,level+.62,bottom);
        float fade=1.-smoothstep(32.,112.,distanceToEye);
        vec4 tex=texture(surfaceMap,vec3(worldPos.xz*.76,4.));
        float detail=1.+fade*((tex.r-.5)*.83+(tex.a-.5)*.22);
        normal=normalize(normal-vec3(tex.g-.5,0.,tex.b-.5)*fade*.56);
        vec3 sand=mix(vec3(.36,.285,.163),vec3(.17,.139,.091),wet);
        vec3 grass=vec3(.16,.24,.125)*(basin==1?1.09:.88);
        result=mix(sand,grass,smoothstep(-.34,.02,bottom)*(basin==1?.92:.55));
        result*=detail*(.33+.67*max(0.,dot(normal,sun))*sunOn);
    }else{
        float depth=worldPos.y-bottom;
        if(depth<=.003)discard;
        vec2 rippleUV=worldPos.xz;
        float fade=1.-smoothstep(55.,260.,distanceToEye);
        float a=sin(dot(rippleUV,vec2(2.26,1.81))-sceneTime*4.2);
        float b=cos(dot(rippleUV,vec2(-1.64,2.55))+sceneTime*3.3);
        vec3 normal=normalize(waveNormal+vec3(a,0.,b)*fade*(.031+.021*rainAmount));
        float fresnel=.021+.79*pow(1.-clamp(dot(normal,viewDir),0.,1.),5.);
        vec3 reflected=reflect(-viewDir,normal);
        vec3 reflection=skyBase(reflected,sun);
        vec3 shallow=basin==0?vec3(.075,.287,.268):vec3(.115,.320,.240);
        vec3 deep=basin==0?vec3(.014,.097,.151):vec3(.020,.105,.098);
        vec3 body=mix(shallow,deep,1.-exp(-depth*.49))*(.32+.68*sunOn);
        float glitter=pow(max(0.,dot(reflected,sun)),105.)*sunOn;
        result=mix(body,reflection,fresnel)+vec3(1.,.79,.51)*glitter*1.5;
        float foamLines=.5+.5*sin(depth*19.+sin(worldPos.x*.36+worldPos.z*.24)*1.36+sceneTime*1.8);
        float breakup=.72+.28*sin(worldPos.x*1.82+worldPos.z*.71+a);
        float shore=(1.-smoothstep(.025,basin==0?.51:.26,depth))*smoothstep(.53,.91,foamLines)*breakup;
        float breaker=smoothstep(.37,.54,crest)*smoothstep(.50,.86,.5+.5*a*b)*fade;
        result=mix(result,vec3(.63,.81,.79)*(.39+.61*sunOn),max(shore*.68,breaker*.37));
    }
    float haze=1.-exp(-distanceToEye*(.00155+rainAmount*.0017));
    color=vec4(mix(result,skyBase(-viewDir,sun),haze),1.);
}
