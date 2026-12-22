# Sunlight through broken cloud

Turn on **Broken** in a forecast to replace its main layer with a dry deck of water cloud with gaps. The deck, the light on the ground, the shafts in the haze and the C++ or Blueprint query all read the same field at the same time, so a bright patch lies where the sun really comes through a gap.

```cpp
FOpenCloudsForecast Sky;
Sky.Preset = EOpenCloudsPreset::Stratocumulus;
Sky.StartHour = 15.5;
Sky.Broken.bEnabled = true;
Sky.Broken.Cover = 0.60;
Clouds->SetForecast(Sky, 0);

const double Beam = Clouds->SampleWeather(SurfaceCm).CloudSunTransmission;
```

`CloudSunTransmission` is the fraction of the direct beam that crosses this deck without scattering, from the queried point towards the centre of the sun. It is 0 with the sun below the horizon and 1 by day without a broken deck. Haze, fog, the marine layer and solid objects are separate. Multiply by `LiquidSunTransmission` if fog lies underneath. Use `SampleAt` to look ahead without moving the clock.

The first time the editor draws a native deck it compiles the shaders, and Unreal shows a clear sky until they are ready. Wait a few seconds before you judge or capture the view. The capture test rejects a view of an undrawn deck.

## Settings

| Setting | Default | Meaning |
| --- | ---: | --- |
| Cover | 0.60 | Share of the plan area with a vertical optical depth of at least 1 |
| Base Metres | 1200 | Flat cloud base above the sky actor |
| Depth Metres | 450 | Tallest cloud. Thin edges are shallower |
| Optical Depth | 14 | Vertical, through the thickest cloud |
| Repeat Metres | 12000 | Distance at which the pattern tiles |
| Haze Range Metres | 50000 | Distance to 5% direct transmission below the base. Zero removes haze and shafts. Other values below 2,000 act as 2,000 |

Below about 30% cover no cloud reaches full thickness. At 10% cover with the other defaults, the tallest is about 265 m deep with an optical depth of 6.

These are choices for a stylised deck, not a climatology. Observers report **broken** when cloud hides [5/8 to 7/8 of the sky](https://forecast.weather.gov/glossary.php?word=broken). Cloud sides hide part of the gaps when seen from the ground, so that number exceeds plan cover. The portable test casts rays over the dome and checks that the default falls in this range.

Broken applies to every preset except Nimbostratus, Cumulonimbus, StormFront and MarineLayer, which keep their own decks. It is off by default, so existing forecasts are unchanged. The deck carries no rain.

## Clocks and motion

The pattern moves with **Wind** and **Heading** on the weather clock, calculated from absolute time. Seeking to a time gives the same light as playing to it. The clouds translate without changing shape. With **Day Seconds** at zero a shadow crosses the ground at the wind speed, 8 m/s by default. With the sun moving, the shadow also shifts as the sun does. A cloud at height *z* above the ground casts its shadow *z* cot *e* away from the sun, where *e* is the solar elevation.

## The light calculation

A 512 × 512 periodic field ranks each point of the plan, so a threshold gives the requested cover. Rank sets cloud height and density. Extinction is summed at 12 heights towards the sun and the beam follows Beer–Lambert, exp(−τ). [OpenCloudsBroken.h](../Plugins/OpenClouds/Source/OpenClouds/Public/OpenCloudsBroken.h) and [Sunlit.hlsl](../Tools/Shading/Sunlit.hlsl) hold the same functions for the processor and the graphics card.

- **Ground.** A light function on the sun multiplies direct light. Surfaces from other plugins need no changes. The older uniform cloud shade and the cloud shadow map are switched off for the deck, so the sun is dimmed once.
- **Shafts.** Haze below the base scatters the surviving beam once towards the camera. Its density follows ln 20 / range. A Henyey–Greenstein phase function with g = 0.65 makes shafts strongest when you look towards the sun. Look low and towards the sun for the clearest view.
- **Clouds.** The native volume and the projected sky draw their shapes from the same field.

## What we measured

`./Tools/capture.ps1 -Mode Volume -Beams` photographs a gray plane from below the deck. At each of 65,536 pixels it divides sunlit by unshaded light and compares the result with the query at that place. Eight cases vary hour, cover, base and time, up to a full day ahead.

| Renderer | Largest RMS error of beam fraction | Accepted limit |
| --- | ---: | ---: |
| Native volume, D3D12 SM6 | 0.0015 | 0.005 |
| Projection, D3D12 SM6 | 0.0008 | 0.005 |
| Mobile preview, D3D11 ES3.1 | 0.0685 | 0.08 |

The same command measures the shafts. It hides the clouds, photographs the haze with and without shade, and compares the light removed with the forecast integrated along each ray. One brightness scale is fitted per case. The RMS difference was under 1% of the signal in two afternoon cases and 5.2% with the sun at 17:00, on all three renderers. Shafts take four samples through the cloud, which shows most at low sun.

`./Tools/capture.ps1 -Mode Volume -Broken` compares the picture of the clouds overhead with the opacity the forecast predicts along the same camera rays. The correlation was 0.93 on the volume and 0.96 on the projection. With the prediction reversed left to right or top to bottom it was 0.20 or less.

This shows that rendered light agrees with the model. It does not validate the cloud shapes against observations. The mobile error comes from 32 m texels at shadow edges and from the fade to the mean light near the edge of the window. The mean differs by at most 0.0072.

## Limits

- The sun is treated as a point. A real solar disc, [about 0.53° wide](https://nssdc.gsfc.nasa.gov/planetary/factsheet/sunfact.html), blurs the shadow of a sharp edge 1 km up by about 13 m at 45° elevation. The deck has soft rims, so its shadows are already wider than this in most places.
- Light scattered by cloud sides is omitted. Real gaps can be brighter than a clear sky for this reason.
- Fine texture erodes the native clouds around the smooth field. Visible wisps can differ slightly from the shadow outline.
- The haze adds to the aerosol already in Unreal's atmosphere. The shafts use single scattering.
- The mobile renderer reads the light from an atlas **Sunlight Window Metres** wide, 4,096 m by default. Shade is exact up to 0.375 of the width from the camera and becomes the mean light at 0.47, or 1,536 m and 1,920 m by default. The distance is measured in 3D, so a camera higher than that sees no patches on the ground. A project needs `r.Mobile.LightFunctionAtlas=1` on that path.
- Unreal's Single Layer Water takes a light function only from the atlas. Set `r.SingleLayerWater.UsesLightFunctionAtlas=1` in the project and choose a **Sunlight Window Metres**, for example 3,200. Desktop ground then uses the same atlas, with the same fade and some loss of sharpness.
- The atlas stores one value per ray of sunlight. It suits ground below the cloud base. It clears as the camera climbs through the deck, but a mountain that rises above the deck is still shaded when seen from below. Exact desktop light handles both.
- Low shadow quality sets `r.LightFunctionQuality` to 0, which turns off every light function. The volume then uses its coarser cloud shadow map. The projection dims the whole sun to the mean, so its ground has no patches.
- The projected deck is part of the sky. From above, it does not cover the ground. Use the volume to fly over it.
- With **Manage Sun And Sky Light** off, shade your own light from the query.
- Only the light directly from the sun is shaded. Moonlight ignores the deck.
- WebGPU has not been tested with this feature. The mobile preview is not evidence for a browser or phone.
