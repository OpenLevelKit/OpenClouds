// Shared optical model. XY and AltitudeKm are relative to the weather origin.
// Deck = base, depth, repeat, cover. Optics = density, puffiness, ice, high deck.
// Shape = core, anvil, shear, scattered light. Drift = primary and upper UV offsets.
float h = saturate((AltitudeKm-Deck.x)/Deck.y);
float2 windAxis = Wind.xy;
float2 relative = XY / Deck.z;
float2 driftUV = relative - Drift.xy - windAxis * (Shape.z * h * 0.029);
float2 along = float2(dot(relative,windAxis),dot(relative,float2(-windAxis.y,windAxis.x)));
float2 fibreUV = along * float2(0.65,1.35) - Drift.xy;
float2 weatherUV = lerp(driftUV, fibreUV, Optics.z);
float4 region = Texture2DSampleLevel(Field, FieldSampler, weatherUV, Mip);
float rolls = lerp(region.r, region.g, 0.34*Optics.y);
float sheet = lerp(rolls, 0.48*region.r+0.52*region.a, Optics.z);
float threshold = 0.50+(0.5-Deck.w)*0.55;
float cloud = (sheet-threshold)*1.58;
// The supporting deck stays shallow as the independent storm cell rises.
float shallow = lerp(Deck.y,min(1.62,Deck.y),Precip.y);
float altitude = (AltitudeKm-Deck.x)/shallow;
float crest = 0.76+0.42*(region.g-0.5)*Optics.y;
float trim = smoothstep(0.0,0.105,altitude)*(1.0-smoothstep(crest-0.2,crest+0.18,altitude));
cloud -= 0.19*altitude*altitude*Optics.y;
