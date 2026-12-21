// Static quads use vertex seed XYZ as a point in a wrapping world-space box.
// Camera motion only recycles drops at the boundary. One vertex program moves all of them.
float3 centre = frac(Seed.xyz+Travel.xyz)*Box.xyz-0.5*Box.xyz;
float dist = length(centre);
float3 axis = normalize(Drizzle.xyz);
float3 tangent = cross(axis,centre);
float3 right = tangent * rsqrt(max(0.00001,dot(tangent,tangent)));
float spread = (1-smoothstep(0.29,0.49,dist/Box.x))*smoothstep(24,110,dist);
float selected = 1-smoothstep(Drizzle.w,Drizzle.w+0.03,Seed.w);
float2 extent = (UV-0.5)*float2(0.77+dist*0.00194, 12+19*Seed.x);
float3 BaseOffset = float3(UV.x-0.5,0,UV.y-0.5);
return centre + spread*selected*(right*extent.x + axis*extent.y) - BaseOffset;
