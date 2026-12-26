vec3 skyBase(vec3 d, vec3 sun) {
    float day=smoothstep(-.20,.24,sun.y);
    float twilight=exp(-abs(sun.y)*5.0);
    vec3 horizon=mix(vec3(.023,.030,.064),vec3(.53,.66,.78),day);
    horizon=mix(horizon,vec3(.76,.28,.113),twilight*.62);
    vec3 zenith=mix(vec3(.006,.010,.030),vec3(.105,.29,.60),day);
    float y=max(0.,d.y);
    vec3 c=mix(horizon,zenith,pow(y,.43));
    float glow=max(dot(d,sun),0.);
    c+=vec3(1,.43,.16)*pow(glow,12.)*(twilight*.5+.1*day);
    return c;
}
vec3 displayColor(vec3 x) {
    x=max(x,vec3(0.));
    return pow(clamp((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14),0.,1.),vec3(1./2.2));
}
