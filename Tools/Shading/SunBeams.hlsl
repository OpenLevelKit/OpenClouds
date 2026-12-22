// Direct beam through the deck to this point, for a light function.
// @Sunlit
float t = broken.Sun(SunField,SunFieldSampler,(WorldCm-OriginCm.xyz)*0.01,Sun.xyz,Layer,Rank,12);
return t.xxx;
