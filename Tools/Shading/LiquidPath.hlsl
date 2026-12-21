// A scene-depth-limited optical integral, composited only when a liquid layer is
// enabled. Under the native renderer only ground fog is integrated here.
// Camera and scene depth are centimetres. All subsequent distances are m.
// Exact mean of the liquid profile along a straight interval. Use metres
// above the origin for fog and layer depths above the base for the deck.
// The second case also accepts a local top and peak for a textured deck.
struct FOpenCloudsInterval
{
    float Mean(float2 z, float peak, float top, bool fog)
    {
        // Clipped fractions of the ray below the base, peak and top.
        // For a level ray the endpoints give the same density, including
        // on the boundaries. The minimum span just keeps division finite.
        float span = max(abs(z.y-z.x),1.e-8);
        float3 cuts = saturate((float3(0,peak,top)-min(z.x,z.y))/span);
        // Integrate the cubic in distance down from the top. A difference
        // of cumulative masses loses precision when both approach one.
        float2 u = saturate((top-z)/(top-peak));
        float m = 0.5*(u.x+u.y);
        float r = 0.5*(u.x-u.y);
        float taper = (cuts.z-cuts.y)*(m*m*(3-2*m)+r*r*(1-2*m));
        if (fog) return cuts.y+taper;
        float2 ramp = saturate(z/peak);
        return ((cuts.y-cuts.x)*(ramp.x+ramp.y)+2*taper)/top;
    }
};
FOpenCloudsInterval layerIntegral;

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
    float mean = layerIntegral.Mean(start.z+float2(0,rise),0.2*Mist.x,Mist.x,true);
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
    // Concentrate samples at the camera or the inversion. Skip empty sky.
    if (interval>0)
    {
        float muSun = max(0.12,abs(lightDir.z));
        float dusk = 1-smoothstep(0.10,0.51,abs(lightDir.z));
        float3 ambient = lerp(night*0.87,float3(0.059,0.095,0.159),Sun.w);
        ambient *= lerp(float3(1,1,1),float3(0.77,0.52,0.51),dusk);
        float3 warm = lerp(illumination,illumination*float3(1.0,0.65,0.41),dusk*Sun.w);
        float3 sunward = warm*(0.61+0.165*glow.x);
        float shadowRate = 0.67/muSun;
        int count = (int)Mist.z;
        // The shell sets the grid. Opaque depth can shorten a ray but
        // moving an occluder must not redistribute all the samples.
        float farBound = max(intersection.x,intersection.y)-entry;
        float reach = max(4500,14*Medium.y);
        float segment = min(farBound,reach);
        float focus = 0.32*Medium.y;
        float coarse = max(0.0, min(start.z-lo,hi-start.z))/Medium.y;
        float interior = smoothstep(0.0,0.25,coarse);
        // From above the textured shell starts well above the expected
        // cloud top. Cross the empty cap quickly. Blend back to the
        // ordinary grid as the camera enters or looks along the layer.
        float capWeight = r*smoothstep(0.0,0.045,-dz)*smoothstep(0.24,0.50,(start.z-Medium.x)/Medium.y-1);
        float invCount = rcp(float(count));
        float advance = 0;
        // Normalize the advance to 18 intervals at Balanced. A grazing ray
        // travels farther horizontally for the same loss of altitude.
        float stride = Medium.y*18*invCount/(lerp(0.12,0.55,smoothstep(0,0.34,abs(dz)))+abs(dz));
        // Carry the last endpoint. One extra profile lookup for the whole ray
        // lets each interval follow a sloping cloud boundary continuously.
        float4 prev = 0; // relative height, mass scale, cumulative mass, depth above
        float prevT = 0, prevRipple = 0;
        [loop] for (int i=0; i<=count; ++i)
        {
            float u = i*invCount;
            // At grazing angles the exit can move kilometres between rays.
            // Pin the near field to the observer with a reciprocal distance
            // grid so the cloud features stay put as the view turns.
            float localEdge = focus*u/(1-(1-focus/reach)*u);
            // Approach the local top with shorter steps. Reserve the late
            // taps for crossing holes, even if we skim the boundary.
            float edge = lerp(segment*u*u,localEdge,interior);
            float adaptive = clamp(advance,segment*u*u*u*u,segment);
            edge = max(prevT,lerp(edge,adaptive,capWeight));
            float s = min(interval,edge);
            float ds = s-prevT;
            float t = entry+s;
            float3 placeM = start+ray*t;
            float Mip = clamp(log2(max(1.0,max(t*0.00064,ds*0.022))),0,4);
            // @Marine
            // Keep a positive step even at the crest. The floor is in
            // layer depths. The excess height follows the local thickness.
            advance = s + stride*(0.023+max(0,hWater-1.009)*thickness);
            float4 first = prev;
            float ripple = 0.5*(prevRipple+ruffle);
            prev = float4(hWater,massFactor,accumulated,waterAbove);
            prevRipple = ruffle;
            prevT = s;
            if (i==0) continue;
            // Integrate across the sloping top, including short intervals
            // that start or end outside the cloud.
            float density = layerIntegral.Mean(float2(first.x,hWater),0.97-pad,1+pad,false);
            float delta = ds*Medium.z*0.5*(massFactor+first.y)*density;
            if (delta>=1.e-6)
            {
                float opacity = 1-exp(-delta);
                t -= 0.5*ds;
                float shade = 0;
                if (r>0)
                {
                    // Compare two nearby crests along the light direction.
                    // The local slope matters even when both crests are far
                    // above the flat reference top. Filter at the probe scale.
                    float localHeight = (start.z+ray.z*t-Medium.x)/Medium.y;
                    float2 uv = (start.xy+ray.xy*t)/12000.0-Drift.xy+Wind.xy*(localHeight*Shape.z*0.0045);
                    float2 sunUV = uv+lightDir.xy*(76.0/12000.0);
                    float lod = clamp(log2(max(1,t*0.00064)),0,4);
                    float3 here = Texture2DSampleLevel(Field,FieldSampler,uv,lod).rgb;
                    float3 crest = Texture2DSampleLevel(Field,FieldSampler,sunUV,lod).rgb;
                    float3 weight = float3(0.56,0.81,0.58);
                    float slope = dot(crest-here,weight);
                    float relief = 1+r*dot(crest-float3(0.5,0.46,0.46),weight)-localHeight;
                    float dzSun = 76*abs(lightDir.z)/Medium.y;
                    shade = r*smoothstep(-0.105,0.16,max(slope,relief)-dzSun);
                }
                // Integrate the exponent of camera depth plus solar depth.
                // Factoring out the smaller endpoint handles either slope.
                float nearTau = shadowRate*first.w;
                float farTau = delta+shadowRate*waterAbove;
                float span = abs(farTau-nearTau);
                float meanLight = span<0.001 ? 1-0.5*span : (1-exp(-span))/max(1.e-7,span);
                float sunlit = exp(-min(nearTau,farTau))*meanLight*delta/max(1.e-7,opacity);
                sunlit = saturate(sunlit)*(1-0.89*shade);
                float flux = lerp(Transport.y,Transport.x,0.5*(first.z+accumulated));
                float3 fill = warm*(0.22*Transport.z*flux)*(1-0.34*shade);
                float mid = saturate(0.5*(first.x+hWater)/(1+pad));
                float3 source = ambient*(0.68+0.52*mid)+fill+sunward*sunlit;
                source *= max(0.3,1+1.24*ripple);
                source = lerp(source,haze,1-exp(-0.000028*t));
                scatter += through*opacity*source;
                through *= (1-opacity);
            }
            if (s>=interval || through<0.004) break;
        }
        // Plane-parallel calibration uses the closed-form optical depth even
        // for paths that barely graze the deck, avoiding quadrature drift.
        if (r==0)
        {
            float2 z = (start.z-Medium.x+float2(0,rise))/Medium.y;
            float mean = layerIntegral.Mean(z,0.97,1,false);
            float exact = exp(-mean*metres*Medium.z);
            scatter = (through<0.99999 ? scatter/(1-through) : ambient)*(1-exact);
            through = exact;
        }
    }
}
float fogT = exp(-fogTau);
// Mist.w scales fog radiance only. Attenuation is independent of exposure.
float3 air = (1-fogT)*fogSource*Mist.w;
// Camera looking down from above the deck sees the cloud before valley fog.
float3 rgb = start.z>Medium.x && ray.z<0 ? scatter+through*air : air+fogT*scatter;
float opacity = 1-through*fogT;
return float4(rgb/max(1e-6,opacity),opacity);
