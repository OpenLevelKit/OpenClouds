// Only skip bands where the full density function is identically zero.
float z = HeightCm*1e-5;
if (Medium.z>0)
{
    float h = (HeightCm*0.01-Medium.x)/Medium.y;
    // Enclose even the most displaced cloud base and cap.
    return float3(h>=-0.10*Medium.w && h<=1+0.505*Medium.w ? 1.0 : 0.0,0,0);
}
bool primary = Deck.w>0 && z>=Deck.x && z<=Deck.x+Deck.y;
bool upper = Optics.w>0 && z>=7.3 && z<=8.7;
bool rain = Precip.x>0 && z<=Deck.x;
return float3((primary || upper || rain) ? 1.0 : 0.0,0,0);
