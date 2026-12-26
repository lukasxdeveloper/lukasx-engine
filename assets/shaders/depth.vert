#version 450 core
#include "vegetation.glsl"
layout(location=0) in vec3 pos;
layout(location=2) in mat4 model;
layout(location=6) in vec4 tint;
uniform mat4 light;
uniform float sceneTime,rainAmount;
void main(){
    vec4 world=model*vec4(pos,1.);
    world.xyz=plantWind(world.xyz,model[3].xyz,pos.y,tint.a,sceneTime,rainAmount);
    gl_Position=light*world;
}
