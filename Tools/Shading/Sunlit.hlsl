// Shader copy of OpenCloudsBroken.h. Keep the constants and heights identical.
// Layer = base m, depth m, 1 / repeat m, extinction 1/m. Rank = threshold, rim, drift.
struct FOpenCloudsBroken
{
    float Shape(float m, float h)
    {
        float top = 0.30+0.70*m;
        return min(1.0,3.0*m)*smoothstep(0.0,0.07,h)*(1.0-smoothstep(top-0.26,top,h))*(0.45+0.55*h);
    }
    float Mass(Texture2D Map, SamplerState MapSampler, float2 xy, float4 Layer, float4 Rank)
    {
        return saturate((Map.SampleLevel(MapSampler,xy*Layer.z-Rank.zw,0).r-Rank.x)/Rank.y);
    }
    // Optical depth towards Dir from P to the top, over a chosen number of heights.
    float Slant(Texture2D Map, SamplerState MapSampler, float3 P, float3 Dir, float4 Layer, float4 Rank, int Count)
    {
        float low = max(0.0,(P.z-Layer.x)/Layer.y);
        float spacing = (1.0-low)/float(Count);
        if (spacing<=0.0) return 0.0;
        float sum = 0;
        [loop] for (int i=0; i<Count; ++i)
        {
            float h = low+(float(i)+0.5)*spacing;
            float reach = (Layer.x+h*Layer.y-P.z)/Dir.z;
            sum += Shape(Mass(Map,MapSampler,P.xy+Dir.xy*reach,Layer,Rank),h);
        }
        return Layer.w*Layer.y*spacing*sum/Dir.z;
    }
    float Sun(Texture2D Map, SamplerState MapSampler, float3 P, float3 Dir, float4 Layer, float4 Rank, int Count)
    {
        if (Layer.w<=0.0 || P.z>=Layer.x+Layer.y) return 1.0;
        return Dir.z<0.02 ? 0.0 : exp(-Slant(Map,MapSampler,P,Dir,Layer,Rank,Count));
    }
};
FOpenCloudsBroken broken;
