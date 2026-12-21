// Clip to the physical interval inside the cylinder, then split at the
// surface shelf. Two cubic/quartic products take at most 2 x 4 evaluations.
// Work in metres along a normalized ray so distant geometry cannot change
// the integration grid within a nearer bank.
float2 fromBank = start.xy-Bank.xy;
float speedSq = dot(ray.xy,ray.xy);
float radiusSq = Bank.z*Bank.z;
float first = 0;
float last = metres;
if (speedSq>1.e-14)
{
    float centre = -dot(ray.xy,fromBank)/speedSq;
    float2 closest = fromBank+centre*ray.xy;
    float span = sqrt(max(0,radiusSq-dot(closest,closest))/speedSq);
    first = max(first,centre-span);
    last = min(last,centre+span);
}
if (ray.z>0) last = min(last,(Mist.x-start.z)/ray.z);
if (ray.z<0) first = max(first,(Mist.x-start.z)/ray.z);
if (last>first)
{
    float split = abs(ray.z)<1.e-9 ? last : clamp((0.20*Mist.x-start.z)/ray.z,first,last);
    float2 edge = float2(first,split);
    float2 end = float2(split,last);
    [unroll] for (int j=0; j<2; j++)
    {
        float halfLength = 0.5*(end[j]-edge[j]);
        if (halfLength>0)
        {
            float4 t = edge[j]+halfLength*(1+float4(-0.86113631,-0.33998104,0.33998104,0.86113631));
            float4 x = fromBank.x+ray.x*t, y = fromBank.y+ray.y*t;
            float4 weight = saturate(1-(x*x+y*y)/radiusSq);
            float4 u = saturate(((start.z+ray.z*t)/Mist.x-0.2)*1.25);
            float4 profile = weight*weight*(1-u*u*(3-2*u));
            fogTau += Mist.y*halfLength*dot(profile,float4(0.34785485,0.65214515,0.65214515,0.34785485));
        }
    }
}
