// A separate high ice deck. Tighter spacing across the wind than along it.
float2 cirrus = float2(dot(XY,Wind.xy),dot(XY,float2(-Wind.y,Wind.x)))/float2(60,33)-Drift.zw;
cirrus += 0.076*(Texture2DSampleLevel(Field,FieldSampler,cirrus*1.2,Mip+0.5).rg-0.5);
float4 feather = Texture2DSampleLevel(Field, FieldSampler, cirrus, Mip);
float ice = saturate((0.51*feather.r+0.49*feather.a-0.69+Optics.w*0.46)*5.2);
ice *= step(0.001,Optics.w);
