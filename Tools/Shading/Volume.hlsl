// Native world-space medium. Extinction is per metre. Geometry remains in km.
float AltitudeKm = HeightCm*1e-5;
float2 XY = WorldCm.xy*1e-5-Origin.xy;
float Mip = 0;
[branch] if (Medium.z>0)
{
    float3 placeM = float3(XY,AltitudeKm)*1000.0;
    // Add advected, three-dimensional folds to the cap before evaluating
    // the vertical profile. Keep the smooth calibration path exact.
    float4 folds = 0.46;
    if (Medium.w>0)
    {
        float3 uvw = float3((XY/12.0-Drift.xy)*13,placeM.z*0.0014)-0.16*Wind.xyz*placeM.z/Medium.y;
        folds = Texture3DSampleLevel(VolumeTex,VolumeTexSampler,uvw,0);
        float distortion = clamp(.12*(folds.g-.46)+.063*(folds.b-.46),-.061,.061);
        placeM.z -= distortion*Medium.y*Medium.w*smoothstep(0.12,0.8,(placeM.z-Medium.x)/Medium.y);
    }
    // @Marine
    // Fine 3D structure only on the detailed renderer. In flat mode every
    // point still has the exact measured-column extinction.
    if (Medium.w>0 && betaWater>0)
    {
        betaWater *= lerp(1,max(0.025,1+2.04*(folds.g-0.46)+1.61*(folds.b-0.46)),Medium.w);
    }
    // Additional channels describe the scattering environment at this point.
    return float3(betaWater,accumulated,waterAbove);
}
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
    // A rain deck has a lowered, broken base. Erode its leading boundary
    // before it becomes optically thick instead of drawing a flat ceiling.
    float wetDeck = Precip.x*(1-Precip.y);
    float scud = saturate(1.8*(detail.g-0.43)+0.55*(body.g-0.48));
    float lift = wetDeck*(0.42-0.41*scud);
    float baseTrim = smoothstep(lift,0.06+lift,altitude);
    float result = smoothstep(-0.022,0.135,field)*trim*baseTrim;
    if (Shape.x+Shape.y>0)
    {
        float4 cells = Texture3DSampleLevel(VolumeTex,VolumeTexSampler,
            float3(driftUV*2.0,AltitudeKm*0.063)-Flow.xyz,0);
        // @Storm
        // Larger, broken cumulus banks beneath the passing core. Keep the
        // cell edges turbulent without turning the entire column opaque.
        float band = smoothstep(0.024,0.19,field)*trim;
        float fringe = saturate((body.g-0.34)*1.35+(detail.b-0.42)*0.45);
        float core = saturate(tower+(fringe-0.38)*tower*(1-tower));
        result = max(lerp(result,band*0.65,max(Shape.x,Shape.y)),core*(0.09+fringe*0.40));
    }
    density = result * Optics.x * lerp(0.0061,0.0028,Optics.z);
}
if (Optics.w>0 && AltitudeKm>7.3 && AltitudeKm<8.7)
{
    // @Cirrus
    float altitudeIce = (AltitudeKm-8.0+0.44*(feather.g-0.50))/0.7;
    density += 0.00036*ice*saturate(1-altitudeIce*altitudeIce)*(1-0.82*max(Shape.x,Shape.y));
}
if (Precip.x>0 && AltitudeKm<Deck.x)
{
    float2 under = XY + Wind.xy*(Deck.x-AltitudeKm)*0.28;
    float2 delta = (under-Cell.xy)*Cell.z;
    float wet = lerp(1,1-smoothstep(0.1,1,dot(delta,delta)),Precip.y);
    float filament = Texture2DSampleLevel(Field,FieldSampler,under*0.07-Drift.xy,1).b;
    density += wet*Precip.x*(0.00010+0.00022*filament);
}
return float3(density,0,0);
