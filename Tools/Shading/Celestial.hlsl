// Derive stars on a sphere. An orthogonal pair on the moon avoids a pole seam.
float3 viewDir = normalize(-ToEye);
float3 towards = normalize(Sun.xyz);
float3 lunar = -towards;
float evening = 1-Sun.w;
float above = smoothstep(-0.015,0.22,viewDir.z);
float phase = Sky.z;
float2 spin = float2(cos(phase),sin(phase));
float3 space = float3(dot(viewDir.xy, spin),dot(viewDir.xy,float2(-spin.y,spin.x)),viewDir.z);
float3 bins = space * 163.0;
float3 hash = frac(floor(bins)*float3(0.113,0.137,0.109));
hash += dot(hash,hash.yzx+31.41);
float starID = frac((hash.x+hash.z)*hash.y);
float3 local = frac(bins)-0.5;
float sparkle = saturate(1-8.5*dot(local,local));
float stars = sparkle*smoothstep(0.962,0.999,starID);
float lunarDist = length(viewDir-lunar);
float disc = 1-smoothstep(0.0184,0.0198,lunarDist);
float3 lunarP = (viewDir-lunar)/0.019;
float relief = sqrt(saturate(1-dot(lunarP,lunarP)));
float mare = Texture2DSampleLevel(Field,FieldSampler,(lunarP.xz+lunarP.y*0.3)*0.12,0.5).r;
float moon = disc*(0.74+0.26*relief)*(0.38+1.16*mare);
float glow = exp(-lunarDist*13.0);
float3 nightLights = float3(0.72,0.86,1.0)*above*evening*
    (0.40*stars + 2.65*moon + 0.10*glow);
