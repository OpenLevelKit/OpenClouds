// The light function atlas stores one tile across the beam. Every receiver
// below the base on the same ray shares a texel, so follow it to the ground.
// @Sunlit
float3 P = Corner.xyz+UV.x*AxisU.xyz+UV.y*AxisV.xyz;
P -= Sun.xyz*(P.z/max(0.02,Sun.z));
float t = broken.Sun(SunField,SunFieldSampler,P,Sun.xyz,Layer,Rank,12);
return t.xxx;
