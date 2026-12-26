#version 450 core
#include "atmosphere.glsl"
in vec2 uv;
layout(location=0) out vec4 color;
layout(binding=0) uniform sampler2D imageColor;
layout(binding=1) uniform sampler2D sceneDepth;
layout(binding=2) uniform sampler2D bloomImage;
uniform int postMode;
uniform vec2 viewport;
uniform float impactFlash,slowMotion;
vec3 bright(vec3 c){
    float l=max(max(c.r,c.g),c.b);
    float knee=clamp((l-.78)/.65,0.,1.);
    return c*knee*knee;
}
float linearDepth(vec2 p){
    const float n=.16,f=750.;
    float d=texture(sceneDepth,p).r;
    return (n*f)/(f-d*(f-n));
}
float ambientOcclusion(vec2 p){
    float z=linearDepth(p);
    if(z>=95.)return 0.;
    vec2 pixel=.5/viewport; // viewport here is the half-resolution prepass
    vec2 radius=pixel*clamp(37./max(z,1.),2.,18.);
    const vec2 sampleDir[6]=vec2[6](vec2(1,0),vec2(0,1),vec2(.707,.707),vec2(-.707,.707),vec2(.93,-.39),vec2(.38,.92));
    float outOcc=0.;
    for(int i=0;i<6;++i){
        vec2 off=sampleDir[i]*radius*(i<4?1.:.47);
        float a=linearDepth(p+off), b=linearDepth(p-off);
        float aa=z-a, bb=z-b;
        // Symmetric taps reject depth gradients from slanted walls/streets.
        float edge=max(aa,bb)-max(-min(aa,bb),0.)*.72;
        float delta=min(abs(aa),abs(bb));
        outOcc+=smoothstep(.10,.69,edge)*(1.-smoothstep(.50,2.9,delta))*
                (1.-smoothstep(2.6,7.2,max(aa,bb)));
    }
    return outOcc*.113*(1.-smoothstep(55.,95.,z));
}
void main(){
    if(postMode==0){
        vec2 px=1./viewport;
        vec3 c=texture(imageColor,uv).rgb*.40;
        c+=(texture(imageColor,uv+vec2(px.x,0)).rgb+texture(imageColor,uv-vec2(px.x,0)).rgb)*.30;
        color=vec4(bright(c),ambientOcclusion(uv));
        return;
    }
    if(postMode==1){
        vec2 o=vec2(1.55/viewport.x,0);
        vec3 c=texture(imageColor,uv).rgb*.32;
        c+=(texture(imageColor,uv+o).rgb+texture(imageColor,uv-o).rgb)*.24;
        c+=(texture(imageColor,uv+o*2.).rgb+texture(imageColor,uv-o*2.).rgb)*.10;
        color=vec4(c,texture(imageColor,uv).a);
        return;
    }
    vec3 c=texture(imageColor,uv).rgb;
    vec2 o=vec2(0.,3./viewport.y);
    vec4 filtered=texture(bloomImage,uv);
    vec3 bloom=filtered.rgb*.40;
    bloom+=(texture(bloomImage,uv+o).rgb+texture(bloomImage,uv-o).rgb)*.23;
    bloom+=(texture(bloomImage,uv+o*2.).rgb+texture(bloomImage,uv-o*2.).rgb)*.07;
    c*=1.-filtered.a*.47;
    c+=bloom*.14;
    vec2 v=(uv-.5)*vec2(1.18,1.);
    float edge=smoothstep(.28,.72,length(v));
    c*=1.-edge*(.12+slowMotion*.20+impactFlash*.34);
    c=mix(c,c*vec3(1.13,.71,.57)+vec3(.12,.02,.008),edge*impactFlash*.60);
    c=mix(c,mix(c,vec3(dot(c,vec3(.21,.72,.07))),.32)*vec3(.91,.97,1.08),slowMotion*.60);
    color=vec4(displayColor(c),1.);
}
