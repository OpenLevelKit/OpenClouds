// Skip only the places where the medium is exactly zero.
// @Sunlit
float h = (HeightCm*0.01-Layer.x)/Layer.y;
if (h<=0.0 || h>=1.0) return float3(0,0,0);
return float3(broken.Mass(SunField,SunFieldSampler,(WorldCm.xy-OriginCm.xy)*0.01,Layer,Rank)>0.0 ? 1.0 : 0.0,0,0);
