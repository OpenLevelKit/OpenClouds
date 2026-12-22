#include "OpenCloudSky.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "OpenCloudParameters.h"

using OpenClouds::Private::Four;
using OpenClouds::Private::Wrap;

namespace
{
constexpr double EarthSunLux = 120000.0;
constexpr double GameSunLux = 6.9;
constexpr double MoonLux = 0.26;

double SolarGain(double Height, double NightLux)
{
    return OpenClouds::Blend(NightLux,EarthSunLux,OpenClouds::Ease(-0.08,0.27,Height))/GameSunLux;
}

// Replenish scattering missed by the finite native march. This maps a
// lower-face flux into this material's units. See the paired HDR sweeps in
// Docs/EarthLighting.md. It never feeds back into the physical column.
double EarthFill(double Tau, double Mu)
{
    constexpr double Unit = GameSunLux/(0.115*UE_DOUBLE_PI); // Diffuse.hlsl gain
    const double Missing = 0.125 + 1.0/FMath::Max(0.25,Tau);
    return OpenClouds::Ease(0.10,0.45,Mu)*(1 + Unit*Mu*Missing);
}

// Changing this distance recreates the cloud, so round up to a few steps.
float SlantStep(double Km)
{
    const double Step = FMath::Pow(1.25,FMath::CeilToDouble(FMath::LogX(1.25,FMath::Clamp(Km,0.35,3.0))-1.e-6));
    return float(FMath::Min(3.0,Step));
}

double SeedShift(int Seed)
{
    uint32 H = uint32(Seed)*747796405u + 2891336453u;
    H = ((H>>((H>>28u)+4u))^H)*277803737u;
    return double((H>>22u)^H)/4294967296.0;
}
}

double AOpenCloudSky::EmissionScale(double SunHeight) const
{
    // Preserve the approximate brightness of the artistic terms relative to
    // daylight. Keep the night scale and all optical depths unchanged.
    return UsesEarthLighting() && FMath::IsFinite(SunHeight) ? SolarGain(SunHeight,GameSunLux) : 1.0;
}

// Real-time sky reflections can still contain the previous sun after an
// abrupt hour change. Only attenuate this actor's live capture. Never
// change engine-wide time slicing or the player's exposure.
float AOpenCloudSky::LiveAmbient(double Gain)
{
    static const auto* Slicing = IConsoleManager::Get().FindTConsoleVariableDataInt(
        TEXT("r.SkyLight.RealTimeReflectionCapture.TimeSlice"));
    if (PreviousSkyGain>4*Gain && IsActorTickEnabled() && HasActorBegunPlay() &&
        Slicing && Slicing->GetValueOnGameThread()>0 && SkyLight->IsRealTimeCaptureEnabled())
    {
        // Allow one partial plus one full capture. In 5.9 the cycle has
        // 12 stages, two of which can each take up to six frames.
        StaleSkyGain = GFrameCounter<RestoreSkyFrame ? FMath::Max(StaleSkyGain,PreviousSkyGain) : PreviousSkyGain;
        static const auto* Faces = IConsoleManager::Get().FindTConsoleVariableDataInt(
            TEXT("r.SkyLight.RealTimeReflectionCapture.TimeSlice.SkyCloudCubeFacePerFrame"));
        const int32 Batch = Faces ? FMath::Clamp(Faces->GetValueOnGameThread(),1,6) : 1;
        RestoreSkyFrame = GFrameCounter+2*(10+2*FMath::DivideAndRoundUp(6,Batch));
    }
    PreviousSkyGain = Gain;
    if (GFrameCounter>=RestoreSkyFrame || !IsActorTickEnabled() || !SkyLight->IsRealTimeCaptureEnabled())
        return AmbientScale;
    return AmbientScale*float(FMath::Min(1.,Gain/StaleSkyGain));
}

// Colour and strength of the game sun without cloud shade.
FLinearColor AOpenCloudSky::PortableSun(const OpenClouds::Frame& F)
{
    const double Beam = GameSunLux*OpenClouds::Ease(-0.065,0.10,F.sun.z);
    return Four(Beam,Beam*(0.91-0.32*F.twilight),Beam*(0.77-0.48*F.twilight),1);
}

void AOpenCloudSky::UpdateLight(const OpenClouds::Frame& F, double Shade)
{
    if (!bManageSunAndSkyLight) return;
    const float Ambient = LiveAmbient(UsesEarthLighting() ? SolarGain(F.sun.z,MoonLux) : 1.);
    const FVector ToSun(F.sun.x,F.sun.y,F.sun.z);
    Sun->SetWorldRotation((-ToSun).Rotation());
    Moon->SetWorldRotation(ToSun.Rotation());
    if (UsesEarthLighting())
    {
        // The atmosphere handles the slant path and the cloud shadow map
        // handles local shade. Keep directional irradiance independent of the eye.
        Sun->SetIntensity(float(EarthSunLux*OpenClouds::Ease(-0.20,-0.08,F.sun.z)));
        Sun->SetLightColor(FLinearColor::White);
        Moon->SetIntensity(float(MoonLux*OpenClouds::Ease(-0.20,-0.08,-F.sun.z)));
        Moon->SetLightColor(FLinearColor::White);
        SkyLight->SetIntensity(Ambient);
        SkyLight->SetLightColor(FLinearColor::White);
        return;
    }
    const double Elevation = OpenClouds::Ease(-0.065,0.10,F.sun.z);
    const double Night = 1-F.daylight;
    const double LowSun = F.twilight;
    // Without light functions the projection can only dim the whole sun.
    double Through = 1;
    if (bBroken && !bNative && !bLightFunctions && bCloudShadows)
    {
        RefreshMeanBeam(F);
        Through = FMath::Max(0.f,MeanBeam);
    }
    // The native cloud shadow map takes the rest of the beam. Without it, shade takes all.
    const double Cover = Sun->bCastCloudShadows ? 0.57 : 1;
    Sun->SetIntensity(float(GameSunLux*Elevation*(1-Cover*Shade)*Through+F.flash*1.3));
    Sun->SetLightColor(Four(1,0.91-0.32*LowSun,0.77-0.48*LowSun,1));
    // Mobile has one directional light slot. The sun needs it for the deck.
    const bool SunOnly = bBroken && !bNative && Elevation>0;
    Moon->SetIntensity(SunOnly ? 0.f : float(0.26*Night*(1-0.72*Shade)));
    Moon->SetLightColor(FLinearColor(0.48f,0.64f,1.f));
    SkyLight->SetIntensity(float(Ambient*(bNative && !ReflectionSource ? 1.6 : 1.17)*
        (0.23+0.77*F.daylight)*(1-0.59*Shade)));
    SkyLight->SetLightColor(Four(1-0.5*Night,1-0.32*Night-0.21*LowSun,1-0.37*LowSun,1));
}

void AOpenCloudSky::UpdateWeather()
{
    if (!SkyDome->GetStaticMesh()) return;
    const auto S = Forecast.Settings(WeatherSeconds);
    OpenClouds::Frame F;
    if (!OpenClouds::Evaluate(S,WeatherSeconds,F)) return;
    const bool Shadowed = Quality==EOpenCloudsQuality::Economy && bNative;
    if (F.broken.active!=bBroken || (Shadowed && bMarine!=(Forecast.Preset==EOpenCloudsPreset::MarineLayer)))
    {
        // Entering or leaving broken cloud, or a marine layer at Economy, selects other materials. The
        // refresh evaluates the same instant again with those in place.
        RefreshSky();
        return;
    }
    if (!IsWeatherReady()) return;
    const FVector Eye = Observer();
    // Recenter only after substantial travel to avoid a transform update every frame.
    if (FVector::DistSquared(Eye,SkyDome->GetComponentLocation())>FMath::Square(1000000.))
    {
        SkyDome->SetWorldLocation(Eye);
        LiquidShell->SetWorldLocation(Eye);
        Shafts->SetWorldLocation(Eye);
    }
    const FVector Origin = GetActorLocation()*1.e-5;
    const FVector ViewKm = Eye*1.e-5-Origin;
    const double Shade = F.CloudShade(ViewKm.X,ViewKm.Y);
    UpdateLight(F,Shade);
    const FLinearColor Solar = Four(F.sun.x,F.sun.y,F.sun.z,F.daylight);
    const FLinearColor Sky = Four(F.twilight,Shade,F.hour*15*OpenClouds::Radians);
    SkyMaterial->SetVectorParameterValue(TEXT("Sun"),Solar);
    SkyMaterial->SetVectorParameterValue(TEXT("Sky"),Sky);
    const FVector Location = GetActorLocation();
    const FLinearColor OriginCm = Four(Location.X,Location.Y,Location.Z);
    const auto& L = F.liquid;
    const bool Marine = L.extinction>0;
    const auto Phase = [](double Radius)
    {
        const auto Pair = OpenClouds::LiquidPhase(Radius);
        return Four(Pair.peak,Pair.broad,Pair.weight);
    };
    // The native volume emits above the separate fog pass. Do not brighten
    // the cloud base with light scattered by fog below the cloud.
    const bool Broken = F.broken.active;
    const bool EarthDeck = (Marine || Broken) && UsesEarthLighting();
    const double Tau = Broken ? F.broken.extinction*F.broken.depth*OpenClouds::BrokenDeck::Column(1) : L.extinction*L.depth;
    const auto Budget = EarthDeck || Broken ? OpenClouds::SolarBudget(Tau,
        OpenClouds::LiquidPhase(S.liquid.radiusMicrons).MeanCosine(),F.sun.z) : L.ColumnLight(S.liquid,F.sun.z);
    const double Fill = EarthDeck ? EarthFill(Tau,F.sun.z) : 1.0;
    const double Gain = EmissionScale(F.sun.z);
    const auto Transport = Four(Budget.reflected,Budget.diffuse*Fill,
        bManageSunAndSkyLight ? Gain*FMath::Sqrt(FMath::Max(0.,F.sun.z)) : 0.,F.twilight);
    const FLinearColor Medium = Four(L.base,L.depth,L.extinction,S.liquid.relief);
    auto* M = bNative ? VolumeMaterial.Get() : SkyMaterial.Get();
    const auto& D = F.deck;
    if (bNative)
    {
        // Keep the bounding shell stationary during the full life cycle. Changing
        // the component bounds recreates a render proxy and disrupts temporal history.
        // A 377 m stratocumulus layer with a mean free path of a few
        // tens of metres needs shorter view and light steps than a storm.
        // Only change this component. Leave renderer-wide settings alone.
        const bool Low = Quality==EOpenCloudsQuality::Economy;
        const bool High = Quality==EOpenCloudsQuality::High;
        const bool Thin = Marine || F.broken.active;
        Clouds->SetViewSampleCountScale(Thin ? (Low ? 2.0f : High ? 8.f : 5.75f)
                                                : (Low ? 0.64f : High ? 2.35f : 1.47f));
        Clouds->SetShadowViewSampleCountScale(Thin ? (High ? 1.55f : 0.95f) : (High ? 1.08f : 0.54f));
        Clouds->SetShadowTracingDistance(Marine ? float(FMath::Clamp(0.002*L.depth,0.35,3.0)) :
            F.broken.active ? SlantStep(D.depthKm/FMath::Max(0.1,F.sun.z)) :
            // Only a storm needs the full reach. Its few samples would miss a shallow deck,
            // whose depth stays fixed, so this never recreates the cloud.
            F.local ? 15.f : float(FMath::Clamp(4*D.depthKm,2.,15.)));
        const double Base = F.broken.active ? D.baseKm : Marine ? FMath::Max(0.,(L.base-0.10*L.depth*S.liquid.relief)*0.001)
            : (F.local || F.peak>0) ? 0.045 : D.baseKm;
        const double Top = F.broken.active ? D.baseKm+D.depthKm : Marine ? (L.base+(1+0.505*S.liquid.relief)*L.depth)*0.001 :
            F.local ? 1.26*S.altitudeScale + 11.50*S.depthScale : D.baseKm+D.depthKm;
        const float Span = float(FMath::Max(Top,F.veil>0 ? 8.7 : 0.)-Base);
        if (Clouds->LayerBottomAltitude != float(Base)) Clouds->SetLayerBottomAltitude(float(Base));
        if (Clouds->LayerHeight != Span) Clouds->SetLayerHeight(Span);
        Clouds->SetVisibility(D.cover>0 || F.veil>0 || F.peak>0);
        M->SetVectorParameterValue(TEXT("Origin"),Four(Origin.X,Origin.Y,Origin.Z));
        M->SetVectorParameterValue(TEXT("Medium"),Medium);
        // The marine deck keeps the scattering its Earth lighting was measured with.
        constexpr OpenClouds::CloudLobes Lobes;
        M->SetVectorParameterValue(TEXT("Phase"),Marine ? Phase(S.liquid.radiusMicrons) : Four(Lobes.peak,Lobes.broad,Lobes.weight,1));
        const double Thinning = F.broken.active ? 1 : OpenClouds::Blend(Lobes.thinning,Lobes.storm,F.core);
        M->SetVectorParameterValue(TEXT("Repeat"),Marine ? Four(0.72,0.34,0.43) :
            Four(Lobes.strength,Lobes.occlusion*Thinning,Lobes.eccentricity,Lobes.backward));
        M->SetVectorParameterValue(TEXT("Transport"),Transport);
    }
    else M->SetVectorParameterValue(TEXT("OriginCm"),OriginCm);

    const double Shift = SeedShift(S.seed);
    const double Km = F.seconds*0.001;
    const double Ice = F.seconds*S.speed*(1+0.72*S.windShear)/60000;
    const double Angle = S.heading*OpenClouds::Radians;
    M->SetVectorParameterValue(TEXT("Deck"),Four(D.baseKm,D.depthKm,D.scaleKm,Marine && !bNative ? 0 : D.cover));
    M->SetVectorParameterValue(TEXT("Optics"),Four(D.extinction,D.puff,D.fibre,F.veil));
    const auto Shape = Four(F.core,F.anvil,S.windShear,F.flash*Gain);
    const auto Wind = Four(std::cos(Angle),std::sin(Angle));
    M->SetVectorParameterValue(TEXT("Cell"),Four(F.cellX,F.cellY,1/F.radius));
    M->SetVectorParameterValue(TEXT("Precip"),Four(FMath::Min(1.0,F.peak/32),F.local?1:0));
    const auto Drift = Four(Wrap(F.wind.x*Km/D.scaleKm+Shift),
        Wrap(F.wind.y*Km/D.scaleKm+Shift*3.7),Wrap(Ice+Shift*2.5),Wrap(Ice*0.14+Shift*0.74));
    // Detail evolves independently. All UVs wrap at integer periods to preserve precision.
    const auto Flow = Four(Wrap(Km*0.079+Shift),Wrap(Km*0.143),Wrap(Km*(0.154+0.27*F.core)));
    const auto Motion = [&](UMaterialInstanceDynamic* Material)
    {
        Material->SetVectorParameterValue(TEXT("Shape"),Shape);
        Material->SetVectorParameterValue(TEXT("Wind"),Wind);
        Material->SetVectorParameterValue(TEXT("Drift"),Drift);
        Material->SetVectorParameterValue(TEXT("Flow"),Flow);
    };
    Motion(M);
    // Native liquid clouds already participate in scene lighting. Only composite
    // their separate fog. A clear sky should never pay for a translucent draw.
    const bool PortableDeck = Marine && !bNative;
    const bool Active = PortableDeck || L.fogExtinction>0;
    LiquidShell->SetVisibility(Active);
    if (Active)
    {
        const double Samples = Quality==EOpenCloudsQuality::Economy ? 10 : Quality==EOpenCloudsQuality::High ? 30 : 18;
        LiquidMaterial->SetVectorParameterValue(TEXT("Sun"),Solar);
        LiquidMaterial->SetVectorParameterValue(TEXT("Sky"),Sky);
        LiquidMaterial->SetVectorParameterValue(TEXT("OriginCm"),OriginCm);
        LiquidMaterial->SetVectorParameterValue(TEXT("Medium"),PortableDeck ? Medium : FLinearColor::Transparent);
        // LiquidPath already darkens this source by about half of Shade.
        const double Local = UsesEarthLighting() ? FMath::Clamp(LocalLight,0.f,1.f) : 1.;
        const double Dim = FMath::Min(1.,Local/(1-0.5*Shade));
        LiquidMaterial->SetVectorParameterValue(TEXT("Mist"),Four(L.fogDepth,L.fogExtinction,Samples,Gain*Dim));
        LiquidMaterial->SetVectorParameterValue(TEXT("Bank"),Four(L.bankX,L.bankY,L.bankRadius));
        LiquidMaterial->SetVectorParameterValue(TEXT("Phase"),Phase(S.liquid.radiusMicrons));
        LiquidMaterial->SetVectorParameterValue(TEXT("FogPhase"),Phase(S.liquid.fogRadiusMicrons));
        LiquidMaterial->SetVectorParameterValue(TEXT("Transport"),Transport);
        if (PortableDeck) Motion(LiquidMaterial);
    }
    if (bBroken) UpdateBroken(F,Eye);
    UpdateStreaks(F,Eye);
}
