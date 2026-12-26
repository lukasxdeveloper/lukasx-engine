#version 450 core
layout(location=0) in vec3 terrain;
uniform mat4 vp;
uniform float sceneTime,level;
uniform vec4 waveSet[4];
uniform int postMode;
out vec3 worldPos,waveNormal;
out float bottom,crest;
void main(){
    worldPos=terrain;
    bottom=terrain.y;
    crest=0.;
    vec2 gradient=vec2(0.);
    if(postMode==1){
        for(int i=0;i<4;++i){
            vec4 wave=waveSet[i];
            float phase=dot(terrain.xz,wave.yz)-sceneTime*wave.w;
            crest+=wave.x*sin(phase);
            gradient+=wave.x*wave.yz*cos(phase);
        }
        worldPos.y=level+crest;
    }
    waveNormal=normalize(vec3(-gradient.x,1.,-gradient.y));
    gl_Position=vp*vec4(worldPos,1.);
}
