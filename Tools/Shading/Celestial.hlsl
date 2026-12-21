// @Stars
float lunarDist = length(viewDir-lunar);
float disc = 1-smoothstep(0.0184,0.0198,lunarDist);
float3 lunarP = (viewDir-lunar)/0.019;
float relief = sqrt(saturate(1-dot(lunarP,lunarP)));
float mare = Texture2DSampleLevel(Field,FieldSampler,(lunarP.xz+lunarP.y*0.3)*0.12,0.5).r;
float moon = disc*(0.74+0.26*relief)*(0.38+1.16*mare);
float glow = exp(-lunarDist*13.0);
float3 nightLights = float3(0.72,0.86,1.0)*above*evening*
    (0.40*stars + 2.65*moon + 0.10*glow);
