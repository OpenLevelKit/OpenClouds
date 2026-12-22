// Light a projected cloud with the lobes of the native one. x is the moon, y the
// sun. Weigh finished lobes, since a mean of opposite directions has no length.
// The numbers are CloudLobes in OpenCloudsScattering.h, checked by the tests.
float2 facing = float2(dot(d,lunar),dot(d,towards));
float2 lobe = 0.0795775*(0.03*(1.0-0.90*0.90)/pow(1.0+0.90*0.90-2.0*0.90*facing,1.5)
                        +0.97*(1.0-0.63*0.63)/pow(1.0+0.63*0.63-2.0*0.63*facing,1.5));
float2 again = 1.80*exp(-0.80*facing)*(0.0795775*(1.0-0.60)+0.60*lobe);
// The projected sun is given as the radiance of a bright cloud top, near E/6.
float single = 6.0*lerp(lobe.x,lobe.y,Sun.w);
float repeated = 6.0*lerp(again.x,again.y,Sun.w);
