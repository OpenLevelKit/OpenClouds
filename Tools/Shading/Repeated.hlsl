// Strength of repeated scattering for this pixel. A thick cloud returns more
// light towards the sun than it passes on, so weigh the two lights by angle.
float strength = Repeat.x;
#if (defined(SHADER_RENDERVIEW_PS) && SHADER_RENDERVIEW_PS) || (defined(SHADER_RENDERVIEW_CS) && SHADER_RENDERVIEW_CS)
float3 ray = -Parameters.CameraVector;
float3 sunward = ResolvedView.AtmosphereLightDirection[0].xyz;
float3 moonward = ResolvedView.AtmosphereLightDirection[1].xyz;
#if defined(CLOUD_PER_SAMPLE_ATMOSPHERE_TRANSMITTANCE) && CLOUD_PER_SAMPLE_ATMOSPHERE_TRANSMITTANCE
// High quality lights each sample from space. Twilight still reaches cloud tops
// after the ground is dark, so fade each light at the horizon seen from there.
#define Trace RenderVolumetricCloudParameters
float dip = sqrt(max(0.0,2.0*(Trace.TopRadiusKm-Trace.PlanetRadiusKm)/Trace.PlanetRadiusKm));
float3 up = normalize(DFHackToFloat(ResolvedView.WorldCameraOrigin)*1.0e-5-Trace.CloudLayerCenterKm);
#undef Trace
float2 power = float2(dot(ResolvedView.AtmosphereLightIlluminanceOuterSpace[0].rgb,0.3333),
                      dot(ResolvedView.AtmosphereLightIlluminanceOuterSpace[1].rgb,0.3333));
power *= smoothstep(-dip,0.05-dip,float2(dot(sunward,up),dot(moonward,up)));
#else
float2 power = float2(dot(ResolvedView.AtmosphereLightIlluminanceOnGroundPostTransmittance[0].rgb,0.3333),
                      dot(ResolvedView.AtmosphereLightIlluminanceOnGroundPostTransmittance[1].rgb,0.3333));
#endif
float2 aim = float2(dot(ray,sunward),dot(ray,moonward));
float total = power.x+power.y;
if (total>1.0e-6) strength *= dot(power,exp(-Repeat.w*aim))/total;
#endif
return strength;
