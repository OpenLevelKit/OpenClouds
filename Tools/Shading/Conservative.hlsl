// Only skip bands where the full density function is identically zero.
float z = HeightCm*1e-5;
bool primary = Deck.w>0 && z>=Deck.x && z<=Deck.x+Deck.y;
bool upper = Optics.w>0 && z>=7.3 && z<=8.7;
bool rain = Precip.x>0 && z<=Deck.x;
return float3((primary || upper || rain) ? 1.0 : 0.0,0,0);
