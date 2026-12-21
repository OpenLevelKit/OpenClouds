// A scene-depth-limited optical integral, composited only when a liquid layer is
// enabled. Under the native renderer only ground fog is integrated here.
// Camera and scene depth are centimetres. All subsequent distances are m.
float3 ray = normalize(-ToEye);
float3 start = (CameraCm-OriginCm.xyz)*0.01;
float metres = min(140000.0,0.01*max(0.0,Depth)*length(WorldCm-CameraCm)/max(1.0,EyeDepth));
float rise = ray.z*metres;
float3 lightDir = lerp(-Sun.xyz,Sun.xyz,Sun.w);
float mu = clamp(dot(ray,lightDir),-1,1);
float3 night = float3(0.009,0.017,0.039);
float3 illumination = lerp(night,lerp(float3(1.0,0.961,0.89),float3(1.0,0.48,0.24),Sky.x),Sun.w);
// Single scattering plus a diffuse approximation for repeated scattering.
// Angular term is bounded for the finite source and the display exposure.
// Both normalized two-lobe fits are evaluated once per view ray. Work
// with the phase relative to isotropic, then compress for display.
float4 g = float4(Phase.xy,FogPhase.xy);
float4 dHG = max(1.e-7,1+g*g-2*g*mu);
float4 lobe = (1-g*g)*rsqrt(dHG)/dHG;
float2 phase = lerp(lobe.xz,lobe.yw,float2(Phase.z,FogPhase.z));
float2 glow = phase/(1+0.08*phase);
float3 haze = lerp(night,float3(0.38,0.485,0.63),Sun.w)*(1-0.55*Sky.y);
float3 fogSource = haze*0.64+illumination*(0.18+0.079*glow.y)*(1-0.45*Sky.y);
float fogTau = 0;
[branch] if (Mist.y>0 && Bank.z>0)
{
    // @FogBank
}
else if (Mist.y>0)
{
    // Exact primitive for uniform surface fog with a smooth upper boundary.
    float2 z = (start.z+float2(0,rise))/Mist.x;
    float2 t = saturate((z-0.20)/0.80);
    float2 primitive = min(z,0.2)+0.8*t*(1-t*t*(1-0.5*t));
    float mean = abs(rise)<0.001*Mist.x ? 1-smoothstep(0.2,1,0.5*(z.x+z.y))
        : saturate((primitive.y-primitive.x)*Mist.x/rise);
    fogTau = metres*mean*Mist.y;
}

float through = 1;
float3 scatter = 0;
[branch] if (Medium.z>0)
{
    float r = Medium.w;
    float lo = max(0,Medium.x-0.10*Medium.y*r);
    float hi = Medium.x+(1.0+0.505*r)*Medium.y;
    float dz = abs(ray.z)<1e-6 ? (ray.z>=0 ? 1e-6 : -1e-6) : ray.z;
    float2 intersection = (float2(lo,hi)-start.z)/dz;
    float entry = max(0,min(intersection.x,intersection.y));
    float leave = min(metres,max(intersection.x,intersection.y));
    float interval = max(0,leave-entry);
    // The narrow cap requires more care than an evenly spaced sky projection.
    // Quadratic intervals resolve nearby wisps first. Empty sky costs no taps.
    if (interval>0)
    {
        float muSun = max(0.12,abs(lightDir.z));
        float dusk = 1-smoothstep(0.10,0.51,abs(lightDir.z));
        float3 ambient = lerp(night*0.87,float3(0.059,0.095,0.159),Sun.w);
        ambient *= lerp(float3(1,1,1),float3(0.77,0.52,0.51),dusk);
        float3 warm = lerp(illumination,illumination*float3(1.0,0.65,0.41),dusk*Sun.w);
        float3 sunward = warm*(0.61+0.165*glow.x);
        float shadowRate = 0.67/muSun;
        float netRate = 1-shadowRate*ray.z;
        // Fixed screen-space stratification breaks up regular bands near
        // grazing angles without flickering in a paused game.
        float2 pixel = floor(Parameters.SvPosition.xy);
        float3 random = frac(pixel.xyx*float3(.1123,.1367,.1571));
        random += dot(random,random.zyx+21.73);
        float offset = frac((random.x+random.y)*random.z);
        int count = (int)Mist.z;
        // Derive the step grid from the cloud, never from the mountain
        // behind it. Opaque depth only shortens the very last step.
        float farBound = max(intersection.x,intersection.y)-entry;
        float segment = min(farBound, max(4500,14*Medium.y));
        float coarse = max(0.0, min(start.z-lo,hi-start.z))/Medium.y;
        float interior = smoothstep(0.0,0.25,coarse);
        float invCount = rcp(float(count));
        [loop] for (int i=0; i<count; ++i)
        {
            float a = i*invCount;
            float b = (i+1)*invCount;
            float front = segment*a*a*lerp(1.0,a,interior);
            if (front>=interval) break;
            float back = segment*b*b*lerp(1.0,b,interior);
            float ds = min(interval,back)-front;
            float jitter = frac(offset+i*0.381966)-0.5;
            float t = entry+front+ds*0.5;
            float3 placeM = start+ray*t;
            placeM.xy += ray.xy*ds*(jitter*0.24*r);
            float Mip = clamp(log2(max(1.0,max(t*0.00064,ds*0.022))),0,4);
            // @Marine
            // Hold horizontal structure fixed within this interval. Integrate
            // the profile at both endpoints so a grazing view cannot alias a
            // narrow cap into alternating opaque and transparent slices.
            float dzLayer = ray.z*ds/(Medium.y*thickness*(1+pad));
            float2 hPair = saturate(hWater/(1+pad)+float2(-0.5,0.5)*dzLayer);
            float2 atCap = saturate((hPair-cap)/(1-cap));
            float2 atBase = min(cap,hPair);
            float2 mass = atBase*atBase/cap+2*(1-cap)*atCap*(1-atCap*atCap*(1-0.5*atCap));
            float fullTau = Medium.z*Medium.y*thickness*massFactor;
            float2 over = max(0,fullTau*(1-mass));
            bool level = abs(dzLayer)<0.0004;
            float delta = level ? betaWater*ds : abs(over.x-over.y)/max(1.e-7,abs(ray.z));
            if (delta<1.e-6) continue;
            float opacity = 1-exp(-delta);
            // Reuse the vertical integral. Estimate whether a neighbouring
            // crest blocks sunlight with a short probe along the solar ray.
            float shade = 0;
            if (r>0 && Mist.z>10)
            {
                float2 sunUV = placeM.xy/12000.0-Drift.xy+lightDir.xy*0.011;
                float4 crest = Texture2DSampleLevel(Field,FieldSampler,sunUV,Mip);
                float lift = 0.46*(crest.r-0.5)+0.57*(crest.g-0.46);
                float dzSun = 132*abs(lightDir.z)/Medium.y;
                shade = smoothstep(-0.015,0.21,1+lift*r-flatH-dzSun);
            }
            // Integrate exp(-q) exp(-shadowRate*(over.x-ray.z*q))
            // over optical position q, including its continuous limit.
            float sunlit;
            if (level || delta<0.0002)
                sunlit = exp(-shadowRate*waterAbove);
            else if (abs(netRate)<0.0002)
                sunlit = exp(-shadowRate*over.x)*delta/opacity;
            else
                sunlit = (exp(-shadowRate*over.x)-exp(-delta-shadowRate*over.y))/(netRate*opacity);
            sunlit = saturate(sunlit)*(1-0.89*shade);
            float flux = lerp(Transport.y,Transport.x,accumulated);
            float3 fill = warm*(0.22*Transport.z*flux)*(1-0.34*shade);
            float3 source = ambient*(0.68+0.52*fraction)+fill+sunward*sunlit;
            source *= max(0.3,1+0.51*ruffle);
            source = lerp(source,haze,1-exp(-0.000028*t));
            scatter += through*opacity*source;
            through *= (1-opacity);
            if (through < 0.004) break;
        }
        // Plane-parallel calibration uses the closed-form optical depth even
        // for paths that barely graze the deck, avoiding quadrature drift.
        if (r==0)
        {
            float2 z = saturate((start.z+float2(0,rise)-Medium.x)/Medium.y);
            float2 x = max(0,(z-0.97)/0.03);
            float2 sum = min(z,0.97)*min(z,0.97)/0.97+0.06*x*(1-x*x*(1-0.5*x));
            float h = (z.x+z.y)*0.5;
            float mean = abs(rise)<0.0002*Medium.y ? 2*min(h/0.97,1-smoothstep(0.97,1,h))
                : max(0,(sum.y-sum.x)*Medium.y/rise);
            float exact = exp(-mean*metres*Medium.z);
            scatter = (through<0.99999 ? scatter/(1-through) : ambient)*(1-exact);
            through = exact;
        }
    }
}
float fogT = exp(-fogTau);
float3 air = (1-fogT)*fogSource;
// Camera looking down from above the deck sees the cloud before valley fog.
float3 rgb = start.z>Medium.x && ray.z<0 ? scatter+through*air : air+fogT*scatter;
float opacity = 1-through*fogT;
return float4(rgb/max(1e-6,opacity),opacity);
