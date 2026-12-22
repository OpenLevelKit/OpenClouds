// The projected broken deck. March the slab with the same field that shades
// the ground, so a gap overhead and the light below it always correspond.
// @Celestial
// @Daylight
// @Sunlit
float3 shell = lerp(float3(0.011,0.022,0.052),float3(0.31,0.43,0.57),Sun.w);
float3 start = Observer*1000.0;
float2 edge = float2(Layer.x,Layer.x+Layer.y)-start.z;
float enter = 0, leave = 0;
if (edge.x>0.0 || (edge.y>0.0 && d.z>0.0))
{
    // Distance to a level surface above a curved Earth.
    float2 up = d.z+sqrt(max(0.0,d.z*d.z+2.0*max(0.0,edge)/6360000.0));
    float2 hit = 2.0*max(0.0,edge)/max(1.0e-5,up);
    enter = hit.x;
    leave = hit.y;
}
else if (d.z<0.0)
{
    enter = max(0.0,edge.y/d.z);
    leave = edge.x/d.z;
}
float3 colour = 0;
float through = 1;
float reach = leave-enter;
[branch] if (reach>0.0 && enter<90000.0 && Layer.w>0.0 && (d.z>-0.02 || start.z>Layer.x))
{
    float3 towardLight = lerp(lunar,towards,Sun.w);
    towardLight.z = max(0.08,towardLight.z);
    float bright = saturate(dot(d,towardLight));
    float rim = 0.23*pow(bright,6)+0.62*pow(bright,46);
    int count = (int)OriginCm.w;
    int taps = max(2,count/6);
    float low = saturate((start.z+d.z*enter-Layer.x)/Layer.y);
    float rise = d.z>0.0 || edge.x>0.0 ? 1.0-low : -low;
    // Filter the field to the pixel or the step, whichever covers more of it.
    float ds = reach/float(count);
    float cell = max(enter*0.0011/max(0.05,abs(d.z)+0.03),0.9*ds);
    float lod = clamp(log2(max(1.0,cell*512.0*Layer.z)),0.0,5.0);
    // Only move the noise when temporal anti-aliasing can average it.
    float turn = View.TemporalAAParams.y>1.5 ? 5.588238*float(View.StateFrameIndexMod8) : 0.0;
    float dither = frac(52.9829189*frac(dot(Pixel.xy+turn,float2(0.06711056,0.00583715))));
    [loop] for (int i=0; i<count; ++i)
    {
        float u = (float(i)+dither)/float(count);
        float h = low+rise*u;
        float2 xy = start.xy+d.xy*(enter+reach*u);
        float2 uv = xy*Layer.z-Rank.zw;
        float m = saturate((SunField.SampleLevel(SunFieldSampler,uv,lod).r-Rank.x)/Rank.y);
        float density = broken.Shape(m,h);
        if (density<=0.0) continue;
        float4 lobes = Texture2DSampleLevel(Field,FieldSampler,uv*9.0+h*float2(0.031,0.047),lod);
        density *= max(0.05,1.0+lerp(3.0,1.5,m)*((lobes.g-0.4762)+0.7*(lobes.b-0.4886)));
        float alpha = 1.0-exp(-Layer.w*density*ds);
        float3 P = float3(xy,Layer.x+h*Layer.y);
        float tau = broken.Slant(SunField,SunFieldSampler,P,towardLight,Layer,Rank,taps);
        // Single scattering, then two softer octaves for repeated scattering.
        float direct = exp(-tau);
        float soft = 0.50*direct+0.32*exp(-0.32*tau)+0.18*exp(-0.09*tau);
        float3 source = radiance*(1.05*soft+rim*direct)+shell*lerp(0.42,0.80,h);
        source = lerp(source,horizon,1.0-exp(-0.000022*(enter+reach*u)));
        colour += through*alpha*source;
        through *= 1.0-alpha;
        if (through<0.006) break;
    }
    // Fade the farthest cloud into the horizon before it aliases.
    float far = smoothstep(45000.0,90000.0,enter);
    colour = lerp(colour,(1.0-through)*horizon,far);
}
through = saturate((through-0.006)/0.994); // Close the ray cutoff without a step.
colour += through*background;
float3 skyColour = lerp(horizon*0.14,colour,start.z>Layer.x ? 1.0 : smoothstep(-0.32,-0.12,d.z));
return max(0,skyColour+Shape.w*through*float3(0.55,0.66,0.95));
