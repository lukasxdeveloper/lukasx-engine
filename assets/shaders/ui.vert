#version 450 core
layout(location=0) in vec2 pixel;
layout(location=1) in vec4 tint;
out vec4 c;
uniform vec2 viewport;
void main(){gl_Position=vec4(pixel/viewport*vec2(2.,-2.)+vec2(-1.,1.),0.,1.);c=tint;}
