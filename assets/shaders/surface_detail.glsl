layout(binding=4) uniform sampler2DArray surfaceMap;
const float grassLayer=0.,stoneLayer=1.,barkLayer=2.,leafLayer=3.,sandLayer=4.;

vec3 reliefNormal(vec3 n, vec3 u, vec3 v, vec2 slope, float amount){
    vec3 gradient=u*slope.x+v*slope.y;
    return normalize(n-(gradient-n*dot(gradient,n))*amount);
}

void terrainMaterial(vec3 p, bool wild, float fade, float rain, inout vec3 base, inout vec3 normal, inout float rough){
    vec4 broad=texture(surfaceMap,vec3(p.xz*.077,grassLayer));
    float rock=wild?smoothstep(.06,.39,1.-normal.y+(broad.a-.5)*.21+smoothstep(100.,138.,p.y)*.31):0.;
    float shore=wild?(1.-smoothstep(.8,8.5,p.y))*smoothstep(.035,.105,base.r-base.g):0.;
    vec4 detail=vec4(.5);
    if(fade>0.)detail=texture(surfaceMap,vec3(p.xz*.63,grassLayer));
    if(fade>0.&&rock>.015){
        vec2 plane=p.xz+vec2(.51,-.37)*p.y;
        detail=mix(detail,texture(surfaceMap,vec3(plane*.42,stoneLayer)),rock);
    }
    if(fade>0.&&shore>.015)detail=mix(detail,texture(surfaceMap,vec3(p.xz*.74,sandLayer)),shore);
    vec3 grassTone=mix(vec3(.75,.82,.62),vec3(1.18,1.14,.94),broad.a);
    vec3 gravel=vec3(.23,.214,.181)*(.69+.46*broad.r);
    base=mix(base*grassTone,gravel,rock*.83);
    base*=1.+fade*((detail.r-.5)*1.02+(detail.a-.5)*.29);
    rough=mix(.96,.84,rock);
    base*=1.-rain*.19;
    rough-=rain*.12;
    normal=reliefNormal(normal,vec3(1,0,0),vec3(0,0,1),detail.gb-.5,fade*.60);
}

void objectMaterial(int kind, vec3 p, vec3 local, float fade, float rain,
                    inout vec3 base, inout vec3 normal, inout float rough){
    vec3 axis=abs(local);
    vec2 uv=axis.y>max(axis.x,axis.z)?p.xz:axis.x>axis.z?p.zy:p.xy;
    float layer=kind==17?stoneLayer:kind==14?barkLayer:leafLayer;
    vec2 scale=kind==14?vec2(.93,.38):kind==17?vec2(.53,.56):vec2(.60,.64);
    vec4 tex=texture(surfaceMap,vec3(uv*scale,layer));
    float accent=tex.a;
    if(kind==17){
        base*=1.+fade*((tex.r-.5)*1.17-.22*accent);
        base+=vec3(.036,.032,.023)*fade*smoothstep(.57,.74,tex.r);
        rough=mix(.87,.62,rain);
        base*=1.-.23*rain;
    }else if(kind==14){
        base*=1.+fade*((tex.r-.5)*1.10-.34*accent);
        rough=.92-.15*rain;
        base*=1.-.17*rain;
    }else{
        base*=1.+fade*((tex.r-.5)*.66+(accent-.5)*.27);
        rough=.90-.24*rain;
    }
    vec3 tangent=abs(normal.y)>.95?vec3(1,0,0):normalize(cross(vec3(0,1,0),normal));
    normal=reliefNormal(normal,tangent,cross(normal,tangent),tex.gb-.5,fade*(kind==17?.68:.36));
}
