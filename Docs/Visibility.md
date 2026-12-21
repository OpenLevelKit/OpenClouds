# Fog with a known optical range

Start [CloudLab at the airstrip](https://openlevelkit.dev/play/cloudlab/?scene=fog) or run it with `-CloudFog`. The posts are 25 metres apart. Press **G** to clear the fog and **G** again to restore it. Press **E** for a moving bank. Press **B** for **Pallas** and drag the strip from start to end. The recorded range grows from 90 m to 860 m over 30 weather minutes. Play runs at 14× and holds the final reading. Space replays the sequence.

![A clear observer, a distant fog bank and a 0.6% direct reading at 400 metres on the projected runway](Views/BankAheadHUD.webp)

**Local** estimates the optical range if the air at the camera continued unchanged. **Direct light** shows the fraction transmitted through the actual liquid profile along three horizontal paths over the runway centreline. Each starts at eye height and stays fixed when you look around. The labels give distance in metres and direct transmission in percent. They omit light scattered back into the view and the contrast of each post against its background.

Try these two moments with **E**. The clock shows elapsed minutes and seconds while playing a moving bank or a recording.

| Moving bank | Local range | 100 m | 200 m | 400 m |
| --- | ---: | ---: | ---: | ---: |
| +12:30, centred at the camera | 135 m | 13.3% | 4.9% | 4.6% |
| +20:50, centred 300 m ahead | Locally clear | 92.4% | 34.3% | 0.6% |

The second case is a reason to test an entire line of sight. Use the [batch query](Optics.md#query-a-path) to do this in a game. For a uniform example, select **B**. At +15:00 the measured range is 200 m. The 200 m beam passes 5% of its direct light.

## Choose the input you know

* **A measured or designed distance.** On a **CoastalFog** forecast set **Liquid → Fog Ranges Metres** to one entry, such as 100. For a timed fade add more distances and set **Fog Sample Seconds**. Entries start at weather second zero. Scrub or sample at any time, including in reverse. The forecast holds the last value. These settings also work with **Surface Fog** on other skies.
* **A physical mixture.** Leave the array empty. Set the mass in g/m³ and effective droplet radius in µm. These determine the [extinction coefficient](Optics.md). Use this mode when changing the droplet size should change the distance.
* **A patch.** Add a bank radius and wind fraction to either input. The specified optical range then applies only at full density, near the bottom of the bank and on its centre line. Test crossing rays with **Sample Liquid Path**. They can leave the bank well before their direct signal falls to 5%.

For example, use this part of an Unreal forecast in C++ or set the equivalent Blueprint fields.

```cpp
FOpenCloudsForecast Forecast;
Forecast.Preset = EOpenCloudsPreset::CoastalFog;
Forecast.Liquid.FogRangesMetres = {100., 200.};
Forecast.Liquid.FogSampleSeconds = 60.;
```

At 30 s the range is 133.33 m. We interpolate **extinction**, which is proportional to the inverse of range. At a fixed effective radius this blends liquid mass linearly. At 60 s the range is 200 m. With an array, the reported liquid mass is inferred from the requested extinction and radius. It is no longer an independent measurement. Opaque objects, the eye's response and scattered light also affect how far a player can see.

Use up to 256 positive distances, with spacing from 1 to 86,400 s. The largest distance is 100 km. The smallest depends on the radius since the mass limit is 0.5 g/m³. At 6.4 µm it is about 25.56 m. An impossible key anywhere in the array rejects the update. Use an empty array and zero mass for clear air. The default path has no key storage allocation. In portable C++ call `FogMassAt` before evaluating the column. In Unreal, the actor, Blueprint samples and [editor tools](Automation.md) already use the query time.

## How well do droplets predict visibility?

The [Pallas Cloud Experiment 2022, version 3](https://doi.org/10.5281/zenodo.19220993) includes droplet distributions from four instruments at a Finnish mountaintop and horizontal visibility from a separate FD12P sensor. These are one-minute observations inside cloud. Visibility also helped the researchers identify periods of cloud. That makes this a comparison with a different instrument in selected conditions. It cannot validate detection of clear air or the specific coastal fog in the default preset.

We passed each probe's reported liquid content and half its effective diameter to the **compiled C++ fog model**. No parameters were fitted. The reference is the FD12P range for the same minute. Each absolute error is the distance between those two readings. The last column repeats the comparison with the measured water content and a fixed 6.4 µm radius. The probes overlap in time, so the rows should not be pooled.

| Probe | Retained / available minutes | Median measured range | Median signed error | Median absolute error | 90th percentile absolute error | Median relative error | Fixed radius |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| CAS | 18,538 / 63,848 | 150 m | +622.27 m | 625.80 m | 5,035.12 m | 415.61% | 500.44% |
| CDA | 23,301 / 24,225 | 150 m | +300.92 m | 307.50 m | 3,258.17 m | 202.86% | 208.20% |
| FSSP-100 | 37,496 / 43,347 | 140 m | +55.41 m | 69.38 m | 1,328.82 m | 54.44% | 62.09% |
| ICEMET | 41,458 / 54,295 | 210 m | −49.91 m | 66.83 m | 326.19 m | 34.52% | 59.93% |

**Same weather, different inputs.** Restricting all four probes to the same 2,605 minutes leaves median absolute errors of 455.85, 646.71, 74.58 and 46.46 m respectively. The [campaign paper](https://essd.copernicus.org/articles/17/6497/2025/) discusses the sensitivity of liquid water content to sampling direction. The last two instruments tracked the wind. The differences illustrate input uncertainty. Aerosol, ice, other hydrometeors, sampling volume and the assumption of uniform liquid also limit the comparison. Do not use these game estimates for navigation or weather decisions.

## What the airstrip reproduces

The [Pallas example](../Source/CloudLab/PallasVisibility.h) uses the **FD12P distances themselves**, selected for a visible clearing with temperatures above freezing. It uses the 31 minute marks from 07:20 through 07:50 on 27 September 2022 in the FSSP table. The location, lighting, droplets and vertical structure of the airstrip are artistic choices. Replaying these distances tests the controls. It is separate from predicting them with a spectrometer.

## Reproduce the comparison

Get the 14 CSV observation files in [the manifest](../Tests/pace.tsv) from the [v3 record](https://zenodo.org/records/19220993) and keep them outside the checkout. The code checks every SHA-256 and compares each replay key with its source. It drops all rows with duplicate timestamps per instrument, nonzero quality flags where present, missing or nonpositive visibility, and measurements outside the supported liquid range (0 < mass ≤ 0.5 g/m³ and 3–30 µm radius). It keeps readings over 1 km. Relative errors are absolute errors divided by measured range. The script also checks that the common minutes agree on the visibility sensor reading.

```powershell
. ./Tools/compiler.ps1
Build-CloudsUtility Tests/columns.cpp columns
python Tools/check_visibility.py $folder
```

See [credits and reuse terms](Credits.md). No CSVs, online connection or scientific Python packages are needed to play.
