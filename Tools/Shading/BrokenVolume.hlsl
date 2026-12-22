// Native medium for a broken deck. The ground light uses the same column of
// extinction. Fine structure only redistributes water around a mean of one.
// @Sunlit
float heightM = HeightCm*0.01;
float h = (heightM-Layer.x)/Layer.y;
if (h<=0.0 || h>=1.0) return float3(0,0,0);
float2 xy = (WorldCm.xy-OriginCm.xy)*0.01;
float m = broken.Mass(SunField,SunFieldSampler,xy,Layer,Rank);
float density = broken.Shape(m,h);
[branch] if (density>0.0)
{
    // Twelve whole tiles per repeat, so the detail wraps with the field.
    float3 uvw = float3((xy*Layer.z-Rank.zw)*12.0,heightM*Layer.z*12.0);
    float4 lobes = Texture3DSampleLevel(VolumeTex,VolumeTexSampler,uvw,0);
    float4 wisps = Texture3DSampleLevel(VolumeTex,VolumeTexSampler,uvw*3.0+0.37,0);
    float ragged = (lobes.g-0.4893)+0.7*(lobes.b-0.4897)+0.6*(wisps.g-0.4893);
    density *= max(0.05,1.0+lerp(3.4,1.7,m)*ragged);
}
// The diffuse fill needs the light path through the column at this height.
return float3(Layer.w*density,h*h,Layer.w*Layer.y*0.5*m*(1.0-h));
