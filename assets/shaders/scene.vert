#version 450 core
#include "vegetation.glsl"
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in mat4 model;
layout(location=6) in vec4 tint;
layout(location=7) in vec3 aColor;   // 1.6.1 v4: terrain vertices carry their own colour
uniform mat4 vp,view;
uniform float sceneTime,rainAmount;
out vec3 w,n,local,objectMeters;
out vec2 chipUV;
out float depth;
out vec3 vertexColor;
flat out vec4 material;
void main(){
    vec4 p=model*vec4(aPos,1.);
    p.xyz=plantWind(p.xyz,model[3].xyz,aPos.y,tint.a,sceneTime,rainAmount);
    gl_Position=vp*p;
    w=p.xyz;
    // The instance basis is orthogonal. Bevels need the inverse of its scale;
    // an axis-aligned normal only needs the corresponding normalized axis.
    mat3 basis=mat3(model);
    objectMeters=aPos*vec3(length(basis[0]),length(basis[1]),length(basis[2]));
    vec3 corrected=aNormal;
    if(dot(abs(aNormal),vec3(1.))>1.0001)
        corrected/=max(vec3(dot(basis[0],basis[0]),dot(basis[1],basis[1]),dot(basis[2],basis[2])),vec3(1e-10));
    n=normalize(basis*corrected);
    local=aNormal;
    chipUV=aPos.xy;
    material=tint;
    vertexColor=aColor;
    depth=-(view*p).z;
}
