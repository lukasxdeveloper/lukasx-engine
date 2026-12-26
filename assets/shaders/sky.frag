#version 450 core
#include "atmosphere.glsl"
in vec2 ndc;
layout(location=0) out vec4 color;
uniform mat4 invVP;
uniform vec3 eye,sun;
uniform float rainAmount;
float hash(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
float cloudNoise(vec2 p){
    vec2 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
    return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+1.),f.x),f.y);
}
void main(){
    vec4 p=invVP*vec4(ndc,1.,1.);
    vec3 d=normalize(p.xyz/p.w-eye);
    vec3 c=skyBase(d,sun);
    if(d.y>0.){
        c+=vec3(8.,4.7,2.8)*smoothstep(.99960,.99984,dot(sun,d))*smoothstep(-.025,.07,sun.y);
        vec3 moon=normalize(vec3(-sun.x,max(.15,-sun.y),-sun.z));
        float night=1.-smoothstep(-.20,.03,sun.y);
        c+=vec3(.52,.66,.82)*night*smoothstep(.99976,.99987,dot(moon,d));
        vec2 stars=d.xz/(.35+d.y)*430.;
        float star=step(.997,hash(floor(stars)))*(1.-smoothstep(.05,.29,length(fract(stars)-.5)));
        c+=vec3(.59,.68,.84)*star*night*smoothstep(.07,.35,d.y);
        vec2 cloud=d.xz/(.30+d.y)*7.+vec2(sun.x*2.,sun.y*.7);
        float f=cloudNoise(cloud)*.64+cloudNoise(cloud*2.36)*.24+cloudNoise(cloud*5.1)*.12;
        float a=smoothstep(.56,.76,f)*smoothstep(.03,.42,d.y)*.36;
        c=mix(c,c*.67+vec3(.27,.22,.19)*smoothstep(-.16,.15,sun.y),a);
    }
    c=mix(c,c*.52+vec3(.073,.105,.13),rainAmount*.84);
    color=vec4(c,1.);
}
