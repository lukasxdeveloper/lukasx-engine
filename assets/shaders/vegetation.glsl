// Shared by the colour and shadow passes so leaves and their shadows move together.
vec3 plantWind(vec3 p, vec3 origin, float localY, float surface, float time, float rain){
    if(int(surface+.5)!=13)return p;
    float phase=dot(origin.xz,vec2(.092,.064));
    float gust=sin(phase-time*1.35)*.065+sin(phase*1.7+time*2.6)*.023;
    float flex=mix(.32,1.,clamp(localY+.5,0.,1.))*(1.+rain*.75);
    return p+vec3(gust,.014*sin(phase-time*1.9),gust*.52)*flex;
}
