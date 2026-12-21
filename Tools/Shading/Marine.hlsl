// The unperturbed profile integrates to one. At Relief > 0 let the inversion
// undulate with the advected field. Vary the local mass and erode the edges.
// Medium = base [m], depth [m], mean extinction [1/m], relief [0..1].
float flatH = (placeM.z-Medium.x)/Medium.y;
float hWater = flatH;
float massFactor = 1;
float thickness = 1;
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
    ruffle = 0.51*(eddy.g-0.46)+0.23*(eddy.b-0.46)+0.26*(billow.g-0.46);
    float floorShift = clamp(0.16*(roll.r-0.5)+0.09*ruffle,-0.10,0.10)*Medium.w;
    float pockets = 0.60*roll.r+0.40*eddy.r+0.29*ruffle;
    float ridge = smoothstep(0.30,0.56,pockets)-0.5;
    float lift = clamp(0.31*(roll.r-0.5)+0.45*(roll.g-0.46)+0.46*ruffle+0.26*ridge,-0.40,0.40)*Medium.w;
    thickness = 1+lift-floorShift;
    hWater = (flatH-floorShift)/thickness;
    float hole = smoothstep(0.32,0.48,pockets);
    massFactor = lerp(1,hole*max(0,0.96+1.35*(roll.g-0.46)+1.30*ruffle),Medium.w)/thickness;
}
// Unresolved, sharp inversions cause speckle. Broaden the cap symmetrically
// for textured decks, renormalizing the profile to preserve its integral.
// The envelope allows an additional 7% to include the volume wisps.
float pad = 0.026*Medium.w;
float fraction = saturate(hWater/(1+pad));
float cap = (0.97-pad)/(1+pad);
float ramp = 2.0*min(fraction/cap,1.0-smoothstep(cap,1.0,fraction))/(1+pad);
float betaWater = Medium.z*massFactor*ramp;
float upper = saturate((fraction-cap)/(1-cap));
float lower = min(cap,fraction);
float accumulated = lower*lower/cap+2*(1-cap)*upper*(1-upper*upper*(1-0.5*upper));
float waterAbove = max(0,Medium.z*Medium.y*massFactor*thickness*(1-accumulated));
