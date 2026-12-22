// Unreal integrates its repeated-scattering order with that order's own weak
// extinction, so a long step adds too much of it. The excess depends on the
// optical depth of one step and changes brightness with quality and distance.
// Repeat the engine's step length here, then divide the albedo by the excess.
// Docs/Scattering.md has the derivation and the check across step lengths.
float excess = 1.0;
#if (defined(SHADER_RENDERVIEW_PS) && SHADER_RENDERVIEW_PS) || (defined(SHADER_RENDERVIEW_CS) && SHADER_RENDERVIEW_CS)
[branch] if (Phase.w>0.0 && SampleData.x>0.0)
{
    #define Trace RenderVolumetricCloudParameters
    float3 ray = -Parameters.CameraVector;
    // An orthographic view starts every pixel's ray somewhere else.
    float3 eye = GetTranslatedWorldCameraPosFromView(Parameters.SvPosition.xy);
    float3 origin = DFHackToFloat(ResolvedView.WorldCameraOrigin);
    if (IsOrthoProjection()) origin = DFHackToFloat(DFSubtract(eye,PrimaryView.PreViewTranslation));
    float3 fromCentre = origin*1.0e-5-Trace.CloudLayerCenterKm;
    float range = length(fromCentre);
    float along = dot(fromCentre,ray);
    // Distances to the bottom and top of the layer. Factored to keep precision.
    float2 shell = float2(Trace.BottomRadiusKm,Trace.TopRadiusKm);
    float2 inside = along*along-(range-shell)*(range+shell);
    float2 root = sqrt(max(0.0,inside));
    float2 first = -along-root;
    float2 last = -along+root;
    float2 span = float2(max(0.0,first.y),max(0.0,last.y));
    if (inside.x>0.0 && last.x>0.0)
        span = first.x>0.0 ? float2(span.x,first.x) : float2(last.x,span.y);
    // Terrain that cuts the ray shortens the step. Short rays need this too,
    // because the engine rounds their few samples down.
    [branch] if (Trace.OpaqueIntersectionMode>=2 && (!IsOrthoProjection() || span.y*1.0e5<View.OrthoFarPlane))
    {
        uint2 at = uint2(Parameters.SvPosition.xy-0.5)*Trace.TracingCoordToZbufferCoordScaleBias.xy+Trace.TracingCoordToZbufferCoordScaleBias.zw;
        at = clamp(at,Trace.SceneDepthTextureMinMaxCoord.xy,Trace.SceneDepthTextureMinMaxCoord.zw);
        #if defined(CLOUD_MIN_AND_MAX_DEPTH) && CLOUD_MIN_AND_MAX_DEPTH
        float deviceZ = Trace.SceneDepthMinAndMaxTexture.Load(uint3(at/2,0)).r;
        #else
        float deviceZ = Trace.SceneDepthTexture.Load(uint3(at,0)).r;
        #endif
        float3 solid = SvPositionToTranslatedWorld(float4(Parameters.SvPosition.xy,max(1.0e-12,deviceZ),1.0));
        span.y = min(span.y,length(solid-eye)*1.0e-5);
    }
    float lengthCm = min(max(0.0,span.y-span.x)*1.0e5,Trace.TracingMaxDistance);
    float count = max(1.0,floor(max(float(Trace.SampleCountMin),
        float(Trace.SampleCountMax)*saturate(lengthCm*Trace.InvDistanceToSampleCountMax))));
    #undef Trace
    float depth = SampleData.x*lengthCm*0.01/count;
    if (depth>1.0e-3) excess = (1.0-exp(-Repeat.y*depth))/(Repeat.y*(1.0-exp(-depth)));
}
#endif
