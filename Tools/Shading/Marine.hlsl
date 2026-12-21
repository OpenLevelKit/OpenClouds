// The unperturbed profile integrates to one. At Relief > 0 let the inversion
// undulate with the advected field. Vary the local mass and erode the edges.
// Medium = base [m], depth [m], mean extinction [1/m], relief [0..1].
float flatH = (placeM.z-Medium.x)/Medium.y;
float hWater = flatH;
float massFactor = 1;
float ruffle = 0;
[branch] if (Medium.w > 0)
{
    // All multipliers on the wrapped offset are integers. No resetting at a
    // tile edge, even when an aircraft moves against the wind for many km.
    float2 airUV = placeM.xy*(1.0/12000.0)-Drift.xy;
    airUV += Wind.xy*(flatH*Shape.z*0.0045);
    float4 roll = Texture2DSampleLevel(Field,FieldSampler,airUV,Mip);
    float2 eddyUV = airUV*5+0.028*(roll.gb-0.5)+flatH*float2(0.009,-0.012);
    float4 eddy = Texture2DSampleLevel(Field,FieldSampler,eddyUV,Mip+0.25);
    float4 billow = Texture2DSampleLevel(Field,FieldSampler,eddyUV*4+0.043*eddy.gb+Flow.xy,Mip+0.35);
    ruffle = 0.52*(eddy.g-0.46)+0.25*(eddy.b-0.46)+0.23*(billow.g-0.46);
    float floorShift = clamp(0.16*(roll.r-0.5)+0.09*ruffle,-0.10,0.10)*Medium.w;
    float lift = clamp(0.46*(roll.r-0.5)+0.57*(roll.g-0.46)+0.61*ruffle,-0.40,0.40)*Medium.w;
    float localDepth = 1+lift-floorShift;
    hWater = (flatH-floorShift)/localDepth;
    float hole = smoothstep(0.16,0.41,0.60*roll.r+0.40*eddy.r+0.29*ruffle);
    massFactor = lerp(1,hole*max(0,0.96+1.35*(roll.g-0.46)+1.30*ruffle),Medium.w)/localDepth;
}
// Keep the linear part and the smooth upper transition consistent with LiquidColumn.
float fraction = saturate(hWater);
float ramp = 2.0*min(fraction/0.97,1.0-smoothstep(0.97,1.0,fraction));
float betaWater = Medium.z*massFactor*ramp;
