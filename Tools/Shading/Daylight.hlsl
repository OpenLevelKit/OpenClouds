float3 Observer = (CameraCm-OriginCm.xyz)*1.e-5;
float3 d = viewDir;
float mu = saturate(d.z);
float solar = saturate(dot(d,towards));
float3 energy = lerp(float3(0.012,0.021,0.044),float3(1,0.97,0.91),Sun.w);
float twilight = Sky.x;
float shade = Sky.y;
float3 warm = float3(1.0,0.38,0.105);
float3 radiance = lerp(energy,warm,twilight*0.89);
float3 zenith = lerp(float3(0.002,0.0055,0.016),float3(0.028,0.152,0.405),Sun.w);
float3 horizon = lerp(float3(0.020,0.034,0.067),float3(0.51,0.74,0.93),Sun.w);
horizon = lerp(horizon,lerp(float3(0.45,0.21,0.18),float3(1.9,0.47,0.09),solar),twilight);
float3 background = lerp(horizon,zenith,1-exp(-3.85*mu));
background += radiance*(0.093*pow(solar,8)+0.57*pow(solar,170))*Sun.w;
// Mean solar radius, 0.2666 degrees, with a soft pixel inside the edge. The
// smaller disc keeps the energy of the old one by day. Real sunlight needs
// a radiance near 1.0e5, beyond half floats and the ray cutoffs.
float arc = length(d-towards);
float sunDisc = saturate((0.004653-arc)/max(1.0e-5,fwidth(arc)))*Sun.w;
// The directional light already supplies this highlight in reflections.
sunDisc *= View.RenderingReflectionCaptureMask>0.0 ? 0.0 : 1.0;
background += sunDisc*lerp(51.0,11.0,twilight)*radiance + nightLights;
