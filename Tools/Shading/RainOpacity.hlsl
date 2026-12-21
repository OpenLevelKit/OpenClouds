float2 edge = abs(UV*2-1);
float streak = saturate(1-edge.x*edge.x)*(1-edge.y*edge.y);
return saturate(streak*Tint.w*(0.48+Seed.x));
