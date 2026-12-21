// CloudLab terrain only. Snow and scree are slope- and height-dependent.
float2 uv = WorldCm.xy*0.00000068;
float4 strata = Texture2DSample(Field,FieldSampler,uv+0.036*sin(WorldCm.z*0.00063));
float4 fine = Texture2DSample(Field,FieldSampler,uv*6.1);
float pattern = 0.55*strata.r+0.31*strata.g+0.14*fine.g;
float cliff = smoothstep(0.13,0.47,1-Up.z+0.18*(strata.b-0.5));
float summit = WorldCm.z*0.00001 + 0.39*(pattern-0.5)-0.42*cliff;
float snow = smoothstep(0.67,0.88,summit);
float3 spruce = lerp(float3(0.008,0.029,0.021),float3(0.067,0.099,0.042),pattern*pattern);
float3 stone = lerp(float3(0.055,0.072,0.086),float3(0.21,0.18,0.15),pattern);
float3 rock = lerp(spruce,stone,max(cliff,0.82*smoothstep(0.2,0.95,summit)));
return lerp(rock,float3(0.57,0.64,0.70),snow)*(0.47+fine.b);
