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
    extra += 0.115*Transport.z*flux*inside; // Neutral, as measured for Earth lighting.
}
// @StepRatio
if (Phase.w>0.0)
{
    // Albedo gave up some skylight with the excess. Return it as emission.
    // Unreal adds emission once per order, so share it between the two.
    #if (defined(SHADER_RENDERVIEW_PS) && SHADER_RENDERVIEW_PS) || (defined(SHADER_RENDERVIEW_CS) && SHADER_RENDERVIEW_CS)
    float open = saturate(RenderVolumetricCloudParameters.SkyLightCloudBottomVisibility+Parameters.CloudSampleNormAltitudeInLayer);
    extra = (2.3*extra+View.DistantSkyLightLutBufferSRV[0].rgb*(open*0.995*(1.0-1.0/excess)))/(1.0+excess);
    #endif
}
return SampleData.x*extra;
