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
// Single scattering lobe plus a diffuse approximation for repeated scattering.
// Angular term is bounded for the finite source and the display exposure.
float g = 0.85;
float dHG = 1+g*g-2*g*mu;
float phase = (1-g*g)*rsqrt(dHG)/dHG;
float glow = phase/(1+0.09*phase);
float3 haze = lerp(night,float3(0.38,0.485,0.63),Sun.w)*(1-0.55*Sky.y);
float3 fogSource = haze*0.64+illumination*(0.18+0.079*glow)*(1-0.45*Sky.y);
float fogTau = 0;
if (Mist.y>0)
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
    float hi = Medium.x+(1.0+0.40*r)*Medium.y;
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
        float3 ambient = lerp(night*0.87,float3(0.16,0.235,0.34),Sun.w);
        float3 sunward = illumination*(0.81+0.105*glow);
        int count = (int)Mist.z;
        float segment = min(interval, max(6000,32*Medium.y));
        float invCount = rcp(float(count));
        [loop] for (int i=0; i<count; ++i)
        {
            float a = i*invCount;
            float b = (i+1)*invCount;
            float t = entry+segment*0.5*(a*a+b*b);
            float ds = segment*(b*b-a*a);
            float3 placeM = start+ray*t;
            float Mip = clamp(log2(max(1.0,t*0.00052)),0,4);
            // @Marine
            float delta = ds*betaWater;
            float opacity = 1-exp(-delta);
            // Approximate the optical depth remaining above this sample.
            float overhead = Medium.z*Medium.y*massFactor*(1-saturate(fraction*fraction/0.97))/muSun;
            float sunlit = exp(-0.43*overhead);
            float3 source = ambient*(0.63+0.85*fraction)+sunward*sunlit;
            source *= 1+0.60*ruffle;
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
