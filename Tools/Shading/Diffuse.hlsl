// A cheap residual for paths which the finite number of UE scattering orders
// misses in an optically thick cloud. Weight the lower face by transmitted
// diffuse flux, the upper face by reflected flux. Fade near the directly lit
// cap. The scalar converts normalized flux to this sample sky's exposure.
// UE expects luminance per metre here. No fill under external light control.
float3 extra = Shape.w * 1.8;
if (Transport.z>0 && SampleData.z>0)
{
    float flux = lerp(Transport.y,Transport.x,SampleData.y);
    float inside = 1-exp(-0.53*SampleData.z);
    float3 colour = lerp(float3(1,0.97,0.91),float3(1,0.57,0.30),Transport.w);
    extra += colour*(0.115*Transport.z*flux*inside);
}
return SampleData.x*extra;
