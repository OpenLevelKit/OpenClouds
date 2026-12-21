// Native world-space medium. Extinction is per metre. Geometry remains in km.
float AltitudeKm = HeightCm*1e-5;
float2 XY = WorldCm.xy*1e-5-Origin.xy;
float Mip = 0;
float density = 0;
if (Deck.w>0 && AltitudeKm > Deck.x && AltitudeKm < Deck.x+Deck.y)
{
    // @Coverage
    float3 p = float3(driftUV*3.0,AltitudeKm*0.149) - Flow.xyz;
    float4 body = Texture3DSampleLevel(VolumeTex,VolumeTexSampler,p,0);
    float4 detail = Texture3DSampleLevel(VolumeTex,VolumeTexSampler,p*4.0+Flow.zxy,0);
    float lobe = body.r*0.64+body.g*0.36;
    float textureShape = (lobe-0.53)*(0.20+0.69*Optics.y);
    float erosion = (0.58*detail.g+0.31*body.b+0.11*detail.a-0.55)*(0.23+0.12*Optics.y);
    float field = cloud+textureShape+erosion+(region.b-0.5)*0.095;
    float result = smoothstep(-0.022,0.135,field)*trim;
    if (Shape.x+Shape.y>0)
    {
        float4 cells = Texture3DSampleLevel(VolumeTex,VolumeTexSampler,
            float3(driftUV*2.0,AltitudeKm*0.063)-Flow.xyz,0);
        // @Storm
        result = max(result*0.76,tower*(0.065+body.g*0.50));
    }
    density = result * Optics.x * lerp(0.0061,0.0028,Optics.z);
}
if (Optics.w>0 && AltitudeKm>7.3 && AltitudeKm<8.7)
{
    // @Cirrus
    float altitudeIce = (AltitudeKm-8.0+0.44*(feather.g-0.50))/0.7;
    density += 0.00041*ice*saturate(1-altitudeIce*altitudeIce);
}
if (Precip.x>0 && AltitudeKm<Deck.x)
{
    float2 under = XY + Wind.xy*(Deck.x-AltitudeKm)*0.28;
    float2 delta = (under-Cell.xy)*Cell.z;
    float wet = lerp(1,1-smoothstep(0.1,1,dot(delta,delta)),Precip.y);
    float filament = Texture2DSampleLevel(Field,FieldSampler,under*0.07-Drift.xy,1).b;
    density += wet*Precip.x*(0.00015+0.00024*filament);
}
return density.xxx;
