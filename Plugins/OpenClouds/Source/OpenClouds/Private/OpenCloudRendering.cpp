#include "OpenCloudSky.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
FLinearColor Four(double X, double Y, double Z = 0, double W = 0)
{
    return FLinearColor(float(X),float(Y),float(Z),float(W));
}

double Wrap(double X) { return X-std::floor(X); }

double SeedShift(int Seed)
{
    uint32 H = uint32(Seed)*747796405u + 2891336453u;
    H = ((H>>((H>>28u)+4u))^H)*277803737u;
    return double((H>>22u)^H)/4294967296.0;
}
}

void AOpenCloudSky::UpdateLight(const OpenClouds::Frame& F, double Shade)
{
    if (!bManageSunAndSkyLight) return;
    const FVector ToSun(F.sun.x,F.sun.y,F.sun.z);
    Sun->SetWorldRotation((-ToSun).Rotation());
    Moon->SetWorldRotation(ToSun.Rotation());
    const double Elevation = OpenClouds::Ease(-0.065,0.10,F.sun.z);
    const double Night = 1-F.daylight;
    const double LowSun = F.twilight;
    Sun->SetIntensity(float(6.9*Elevation*(1-0.57*Shade)+F.flash*1.3));
    Sun->SetLightColor(Four(1,0.91-0.32*LowSun,0.77-0.48*LowSun,1));
    Moon->SetIntensity(float(0.26*Night*(1-0.72*Shade)));
    Moon->SetLightColor(FLinearColor(0.48f,0.64f,1.f));
    SkyLight->SetIntensity(float(AmbientScale*(bNative && !ReflectionSource ? 1.6 : 1.17)*
        (0.23+0.77*F.daylight)*(1-0.59*Shade)));
    SkyLight->SetLightColor(Four(1-0.5*Night,1-0.32*Night-0.21*LowSun,1-0.37*LowSun,1));
}

void AOpenCloudSky::UpdateWeather()
{
    if (!IsWeatherReady()) return;
    const auto S = Forecast.Settings();
    OpenClouds::Frame F;
    if (!OpenClouds::Evaluate(S,WeatherSeconds,F)) return;
    const FVector Eye = Observer();
    // Recenter only after substantial travel to avoid a transform update every frame.
    if (FVector::DistSquared(Eye,SkyDome->GetComponentLocation())>FMath::Square(1000000.))
    {
        SkyDome->SetWorldLocation(Eye);
        LiquidShell->SetWorldLocation(Eye);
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
    const auto Budget = L.ColumnLight(S.liquid,F.sun.z);
    const auto Transport = Four(Budget.reflected,Budget.diffuse,
        bManageSunAndSkyLight ? FMath::Sqrt(FMath::Max(0.,F.sun.z)) : 0.,F.twilight);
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
        Clouds->SetViewSampleCountScale(Marine ? (Low ? 2.0f : High ? 8.f : 5.75f)
                                                : (Low ? 0.64f : High ? 2.35f : 1.47f));
        Clouds->SetShadowViewSampleCountScale(Marine ? (High ? 1.55f : 0.95f) : (High ? 1.08f : 0.54f));
        Clouds->SetShadowTracingDistance(Marine ? float(FMath::Clamp(0.002*L.depth,0.35,3.0)) : 15.f);
        const double Base = Marine ? FMath::Max(0.,(L.base-0.10*L.depth*S.liquid.relief)*0.001)
            : (F.local || F.peak>0) ? 0.045 : D.baseKm;
        const double Top = Marine ? (L.base+(1+0.505*S.liquid.relief)*L.depth)*0.001 :
            F.local ? 1.26*S.altitudeScale + 11.50*S.depthScale : D.baseKm+D.depthKm;
        const float Span = float(FMath::Max(Top,F.veil>0 ? 8.7 : 0.)-Base);
        if (Clouds->LayerBottomAltitude != float(Base)) Clouds->SetLayerBottomAltitude(float(Base));
        if (Clouds->LayerHeight != Span) Clouds->SetLayerHeight(Span);
        Clouds->SetVisibility(D.cover>0 || F.veil>0 || F.peak>0);
        M->SetVectorParameterValue(TEXT("Origin"),Four(Origin.X,Origin.Y,Origin.Z));
        M->SetVectorParameterValue(TEXT("Medium"),Medium);
        M->SetVectorParameterValue(TEXT("Phase"),Marine ? Phase(S.liquid.radiusMicrons) : Four(-0.58,0.19,0.25));
        M->SetVectorParameterValue(TEXT("Transport"),Transport);
    }
    else M->SetVectorParameterValue(TEXT("OriginCm"),OriginCm);

    const double Shift = SeedShift(S.seed);
    const double Km = F.seconds*0.001;
    const double Ice = F.seconds*S.speed*(1+0.72*S.windShear)/60000;
    const double Angle = S.heading*OpenClouds::Radians;
    M->SetVectorParameterValue(TEXT("Deck"),Four(D.baseKm,D.depthKm,D.scaleKm,Marine && !bNative ? 0 : D.cover));
    M->SetVectorParameterValue(TEXT("Optics"),Four(D.extinction,D.puff,D.fibre,F.veil));
    const auto Shape = Four(F.core,F.anvil,S.windShear,F.flash);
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
        LiquidMaterial->SetVectorParameterValue(TEXT("Mist"),Four(L.fogDepth,L.fogExtinction,Samples));
        LiquidMaterial->SetVectorParameterValue(TEXT("Bank"),Four(L.bankX,L.bankY,L.bankRadius));
        LiquidMaterial->SetVectorParameterValue(TEXT("Phase"),Phase(S.liquid.radiusMicrons));
        LiquidMaterial->SetVectorParameterValue(TEXT("FogPhase"),Phase(S.liquid.fogRadiusMicrons));
        LiquidMaterial->SetVectorParameterValue(TEXT("Transport"),Transport);
        if (PortableDeck) Motion(LiquidMaterial);
    }
    UpdateStreaks(F,Eye);
}

int32 AOpenCloudSky::GetStreakBudget() const
{
    if (Quality==EOpenCloudsQuality::Economy) return 1024;
    if (!bNative) return 2048;
    return Quality==EOpenCloudsQuality::High ? 8192 : 4096;
}

void AOpenCloudSky::BuildStreaks()
{
    const int32 Count = GetStreakBudget();
    if (BuiltDrops==Count) return;
    TArray<FVector> Points;
    TArray<int32> Indices;
    TArray<FVector2D> Tex;
    TArray<FColor> Seeds;
    Points.Reserve(4*Count);
    Tex.Reserve(4*Count);
    Indices.Reserve(6*Count);
    Seeds.Reserve(4*Count);
    FRandomStream Rng(40861);
    for (int32 I=0; I<Count; ++I)
    {
        const int32 Start = Points.Num();
        const uint32 Bits = Rng.GetUnsignedInt();
        const FColor Seed(uint8(Bits>>24),uint8(Bits>>16),uint8(Bits>>8),uint8(Bits));
        for (int32 J=0; J<4; ++J)
        {
            const double U = J&1, V = J>>1;
            Points.Emplace(U-0.5,0,V-0.5);
            Tex.Emplace(U,V);
            Seeds.Add(Seed);
        }
        Indices.Append({Start,Start+2,Start+1,Start+1,Start+2,Start+3});
    }
    Streaks->CreateMeshSection(0,Points,Indices,{},Tex,Seeds,{},false);
    BuiltDrops = Count;
}

void AOpenCloudSky::UpdateStreaks(const OpenClouds::Frame& F, const FVector& Eye)
{
    const FVector Local = (Eye-GetActorLocation())*1.e-5;
    double Amount = F.RainBelow(Local.X,Local.Y,Local.Z,ObserverExposure);
    const auto Velocity = F.DropVelocity();
    const FVector Speed(Velocity.x,Velocity.y,Velocity.z);
    if (bCheckRainShelter && Amount>0.01)
    {
        const auto* PC = GetWorld()->GetFirstPlayerController();
        if (TraceRoof(Eye,Speed,PC ? PC->GetPawn() : nullptr)) Amount = 0;
    }
    Streaks->SetVisibility(Amount>0.01);
    if (Amount<=0.01) return;
    BuildStreaks();
    Streaks->SetWorldLocation(Eye);
    const double Intensity = std::sqrt(OpenClouds::Saturate(Amount/38));
    const double Box = bNative ? 2220 : 1620;
    const FVector Shift = (Speed*(100*DropSeconds)-Eye)/Box;
    RainMaterial->SetVectorParameterValue(TEXT("Travel"),Four(Wrap(Shift.X),Wrap(Shift.Y),Wrap(Shift.Z)));
    RainMaterial->SetVectorParameterValue(TEXT("Box"),Four(Box,Box,Box));
    RainMaterial->SetVectorParameterValue(TEXT("Drizzle"),Four(Speed.X,Speed.Y,Speed.Z,Intensity));
    const double Brightness = (0.16+F.daylight*0.74+F.flash)*(bNative ? 1.0 : 1.33);
    RainMaterial->SetVectorParameterValue(TEXT("Tint"),Four(0.53*Brightness,0.69*Brightness,
        0.86*Brightness,0.13+(bNative ? 0.19 : 0.33)*Intensity));
}
