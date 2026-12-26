#version 450 core
layout(location=0) in vec3 pos;
layout(location=1) in vec4 colorIn;
uniform mat4 vp;
out vec4 tint;
void main(){gl_Position=vp*vec4(pos,1.);tint=colorIn;}
