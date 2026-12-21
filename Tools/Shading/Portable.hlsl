// @Celestial
// Ground-view cloud impostor. Integrate a bounded set of columns in front of
// the sky, using the same weather map, vertical envelope and cell as the volume.
float3 Observer = (CameraCm-OriginCm.xyz)*1.e-5;
float3 d = viewDir;
float mu = saturate(d.z);
float solar = saturate(dot(d,towards));
float3 energy = lerp(float3(0.012,0.021,0.044),float3(1,0.97,0.91),Sun.w);
float twilight = Sky.x;
float shade = Sky.y;
float3 warm = float3(1.0,0.38,0.105);
float3 radiance = lerp(energy,warm,twilight*0.89);
float3 zenith = lerp(float3(0.002,0.0055,0.016),float3(0.028,0.152,0.405),Sun.w);
float3 horizon = lerp(float3(0.020,0.034,0.067),float3(0.51,0.74,0.93),Sun.w);
horizon = lerp(horizon,lerp(float3(0.45,0.21,0.18),float3(1.9,0.47,0.09),solar),twilight);
float3 background = lerp(horizon,zenith,1-exp(-3.85*mu));
background += radiance*(0.093*pow(solar,8)+0.57*pow(solar,170))*Sun.w;
float sunDisc = (1-smoothstep(0.009,0.011,length(d-towards)))*Sun.w;
background += sunDisc*11*radiance + nightLights;

float elevation = sqrt(mu*mu+0.00095);
float Mip = 0.45+2.35*(1-smoothstep(0.02,0.21,mu));
if (Optics.w>0)
{
    float2 XY = Observer.xy+d.xy*max(0,8-Observer.z)/elevation;
    // @Cirrus
    background = lerp(background,energy*(0.56+0.47*solar)+0.24*radiance,
                      ice*(0.32+0.20*solar));
}
float3 colour = 0;
float through = 1;
float3 lightVector = lerp(lunar,towards,Sun.w);
float bright = saturate(dot(d,lightVector));
float rim = 0.23*pow(bright,6)+0.62*pow(bright,46);
float3 shell = lerp(float3(0.011,0.022,0.052),float3(0.31,0.43,0.57),Sun.w);
float3 cloudTop = radiance*(1.12+rim)+shell*0.48;
[branch] if (Deck.w>0.0 && d.z>-0.02)
{
    // One curved height field per deck. Reproject at the estimated cloud front,
    // then compare the same field upsun at three scales for soft self-shadow.
    float depth = lerp(Deck.y,min(1.62,Deck.y),Precip.y);
    float dist = (max(0.22,Deck.x-Observer.z)+depth*0.42)/(0.11+0.89*mu);
    float2 uv = (Observer.xy+d.xy*dist)/Deck.z-Drift.xy;
    float2 axis = float2(-Wind.y,Wind.x);
    float2 iceUV = float2(dot(uv,Wind.xy),dot(uv,axis))*float2(0.63,1.53);
    uv = lerp(uv,iceUV,Optics.z);
    float4 front = Texture2DSampleLevel(Field,FieldSampler,uv,Mip);
    uv += (front.gb-0.5)*0.014*Optics.y;
    uv -= d.xy*(front.r-0.45)*0.042*Optics.y;
    float2 towardLight = lightVector.xy-d.xy*lightVector.z;
    float2 ray = towardLight*rsqrt(max(0.004,dot(towardLight,towardLight)))*0.019;
    float2 fineUV = uv*3-Flow.xy;
    float4 a = Texture2DSampleLevel(Field,FieldSampler,uv,Mip);
    float4 b = Texture2DSampleLevel(Field,FieldSampler,fineUV,Mip);
    float4 c = Texture2DSampleLevel(Field,FieldSampler,uv*9+Flow.yz,Mip);
    float4 u = Texture2DSampleLevel(Field,FieldSampler,uv+ray*0.65,Mip);
    float4 v = Texture2DSampleLevel(Field,FieldSampler,fineUV+ray*0.61,Mip);
    float4 w = Texture2DSampleLevel(Field,FieldSampler,uv+ray*2.0,Mip);
    float clumps = 0.27*a.g+0.15*b.g+0.06*b.b+0.035*c.g;
    float base = lerp(a.r,clumps+0.485*a.r,Optics.y);
    float primary = lerp(base,0.50*a.r+0.39*a.a+0.11*b.a,Optics.z);
    float field = primary + (a.b-0.49)*0.075+(c.b-0.53)*0.057;
    float towerWeight = max(Shape.x,Shape.y);
    float threshold = 0.507+(0.5-Deck.w)*0.49+0.086*towerWeight;
    float profile = smoothstep(threshold-0.061,threshold+0.115,field);
    float path = min(3.8,1/(mu+0.17));
    float optical = profile*depth*Optics.x*path*lerp(2.6,1.31,Optics.z);
    float opacity = (1-exp(-optical)) * (1-smoothstep(Deck.x,Deck.x+depth,Observer.z));
    float soft = (a.r-w.r)*1.48+(a.r-u.r)*1.67;
    float micro = (a.g-u.g)*1.82+(b.g-v.g)*1.02;
    float gradient = lerp(soft,0.55*soft+0.45*micro,Optics.y);
    float density = saturate((field-threshold)*3.62+0.24);
    float direct = saturate(0.57+gradient-0.65*density-0.28*shade);
    // Preserve rolling relief under a continuous deck even when backlighting
    // saturates. Reuse the short-wavelength sample for the ragged scud.
    float relief = saturate(0.53 + (a.g-0.5)*0.75+(a.b-0.5)*0.31+
                            gradient*0.82+(c.g-0.5)*0.32);
    float3 underside = shell*lerp(0.35,0.85,relief);
    float3 scatter = lerp(underside,cloudTop,direct*direct);
    scatter += (1-density)*radiance*(rim*0.42+0.075);
    scatter *= (1-0.74*shade);
    scatter = lerp(scatter,lerp(horizon,shell*0.37,shade),1-exp(-0.027*dist));
    through = 1-opacity;
    colour = opacity*scatter;
}
// Do the distant horizon blend before the local cell, so the cloud and
// rain can extend below the horizon when viewed from above their base.
float3 fog = lerp(horizon,shell*0.37,shade);
background = lerp(fog,colour+through*background,smoothstep(-0.015,0.075,d.z));
colour = 0;
through = 1;
// Local tower only. Sample across the line of sight rather than horizontal
// slices. This keeps the silhouette continuous as the view crosses the horizon.
if (Shape.x+Shape.y>0 && d.z>-0.45 && Deck.w>0)
{
    float3 centre = float3(Cell.xy,Deck.x+Deck.y*0.49);
    float3 toCore = centre-Observer.xyz;
    float tMid = dot(toCore,d);
    float tRadius = max(1.85/Cell.z,Deck.y*0.82);
    float tStart = max(0,tMid-tRadius);
    float tEnd = max(0,tMid+tRadius);
    float tStep = (tEnd-tStart)/15.0;
    if (tStep>0 && length(toCore-d*tMid)<tRadius*1.25)
    {
        [loop] for (int j=0; j<15; ++j)
        {
            float t = tStart+(j+0.5)*tStep;
            float3 place = Observer.xyz+d*t;
            float2 XY = place.xy;
            float h = saturate((place.z-Deck.x)/Deck.y);
            float2 sampleUV = XY / Deck.z-Drift.xy;
            float4 region = Texture2DSampleLevel(Field,FieldSampler,sampleUV,1);
            float2 side = float2(dot(XY,float2(-Wind.y,Wind.x)),place.z);
            float4 cells = Texture2DSampleLevel(Field,FieldSampler,side/23.0-Flow.xy,0.5);
            cells = 0.65*cells+0.35*Texture2DSampleLevel(Field,FieldSampler,
                sampleUV*2+float2(0.024,-0.041)*place.z,0.5);
            // @Storm
            float alpha = 1-exp(-tower*tStep*3.56*Optics.x);
            float lit = saturate(0.16+0.54*h+1.06*(cells.g-0.42)+0.12*profile+
                0.38*dot(float3(rel,0.65*(h-0.36)),lightVector)+0.10*(1-tower));
            float3 billow = lerp(shell*0.34,cloudTop,lit*lit*0.77);
            // Multiple-scattered light gives way to blue-grey under the updraft.
            // An observer underneath sees scud while distant viewers see the sides.
            float under = (1-smoothstep(0.015,0.23,h))*saturate(2.5*d.z);
            float textureLight = saturate(0.34+0.91*(cells.g-0.5)+0.45*(region.r-0.5));
            billow = lerp(billow,shell*(0.065+0.21*textureLight),under*shade);
            // A distant precipitation shaft shares the forecast's ground
            // footprint. Integrate a soft vertical interval at each sample.
            float spread = 0.09+0.5*tStep*abs(d.z);
            float veil = (1-smoothstep(0.1,1,dot(rel,rel))) * Precip.x *
                (1-smoothstep(Deck.x-spread,Deck.x+0.4+spread,place.z)) *
                smoothstep(-spread,spread+0.1,place.z);
            float curtain = (1-exp(-veil*tStep*(0.07+0.32*region.b))) * (1-shade);
            billow = lerp(billow,shell*(0.38+0.44*region.r),curtain/(alpha+curtain+0.0001));
            alpha += (1-alpha)*curtain;
            billow *= lerp(1.0,0.52+0.30*textureLight,shade);
            colour += through*alpha*lerp(billow,horizon,1-exp(-0.009*t));
            through *= 1-alpha;
            if (through<0.009) break;
        }
    }
}
colour += through*background;
if (Precip.x>0)
{
    float distanceKm = max(0,Deck.x-Observer.z)/elevation;
    float2 XY = Observer.xy+d.xy*distanceKm*0.60;
    float2 delta = (XY-Cell.xy)*Cell.z;
    float shower = lerp(1,1-smoothstep(0.1,1,dot(delta,delta)),Precip.y);
    float threads = Texture2DSampleLevel(Field, FieldSampler,
        0.07*(XY+Wind.xy*0.21)-Drift.xy,Mip).b;
    float curtain = saturate((0.60+threads)*shower*Precip.x*distanceKm*0.24);
    colour = lerp(colour,shell*(0.25+0.31*threads),curtain);
}
float3 skyColour = lerp(fog*0.14,colour,smoothstep(-0.32,-0.12,d.z));
return max(0,skyColour+Shape.w*through*float3(0.55,0.66,0.95));
