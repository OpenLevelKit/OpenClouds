// Single scattering by haze between the ground and the cloud base, up to the
// first opaque surface. Extinction is constant below the base and zero above.
// Haze = extinction 1/m, albedo, asymmetry, twilight. Beam.a enables shade.
// @Sunlit
float3 ray = normalize(-ToEye);
float3 start = (CameraCm-OriginCm.xyz)*0.01;
float reach = min(140000.0,0.01*max(0.0,Depth)*length(WorldCm-CameraCm)/max(1.0,EyeDepth));
float room = Layer.x-start.z;
if (room<=0.0) return float4(0,0,0,0);
// Distance to the base over a curved Earth, without the difference of large terms.
float up = ray.z+sqrt(max(0.0,ray.z*ray.z+2.0*room/6360000.0));
reach = min(reach,2.0*room/max(1.0e-5,up));
float opacity = 1.0-exp(-Haze.x*reach);
// Samples carry equal shares of the scattered light, whatever the haze.
int count = (int)OriginCm.w;
// Only move the noise when temporal anti-aliasing can average it.
float3 frag = float3(Pixel.xy,Gain.y>0.0 && View.TemporalAAParams.y>1.5 ? 5.588238*float(View.StateFrameIndexMod8) : 0.0);
float jitter = frac(52.9829189*frac(dot(frag.xy+frag.z,float2(0.06711056,0.00583715))));
float lit = 1.0;
[branch] if (Beam.a>0.0 && opacity>0.0005)
{
    lit = 0.0;
    [loop] for (int i=0; i<count; ++i)
    {
        float s = -log(1.0-opacity*(float(i)+jitter)/float(count))/Haze.x;
        lit += broken.Sun(SunField,SunFieldSampler,start+ray*s,Sun.xyz,Layer,Rank,4);
    }
    lit /= float(count);
}
float g = Haze.z;
float phase = (1.0-g*g)/(12.5663706*pow(max(1.0e-4,1.0+g*g-2.0*g*dot(ray,Sun.xyz)),1.5));
// The haze thins out over the last metres before the camera enters the cloud.
return float4(Haze.y*(Beam.rgb*(phase*lit)+Ambient.rgb),opacity*saturate(room/min(150.0,0.25*Layer.x)));
