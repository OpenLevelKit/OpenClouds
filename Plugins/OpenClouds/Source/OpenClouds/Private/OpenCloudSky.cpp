#include "OpenCloudSky.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
UMaterialInstanceDynamic* Instance(AActor* Owner, const TCHAR* Path)
{
    auto* Parent = LoadObject<UMaterialInterface>(nullptr,Path);
    if (!Parent)
    {
        UE_LOG(LogTemp,Error,TEXT("OpenClouds missing material %s. Check the cook directories."),Path);
        return nullptr;
    }
    return UMaterialInstanceDynamic::Create(Parent,Owner);
}

FOpenCloudsPath LiquidSegment(const OpenClouds::LiquidColumn& Column, FVector OriginCm, FVector StartCm, FVector EndCm)
{
    if (EndCm.ContainsNaN()) return {};
    const double Distance = FVector::Distance(StartCm,EndCm)*0.01;
    const FVector A = (StartCm-OriginCm)*0.01, B = (EndCm-OriginCm)*0.01;
    if (!FMath::IsFinite(Distance) || A.ContainsNaN() || B.ContainsNaN()) return {};
    const double Tau = Column.OpticalDepth({A.X,A.Y,A.Z},{B.X,B.Y,B.Z},Distance);
    if (!FMath::IsFinite(Tau)) return {};
    FOpenCloudsPath Result;
    Result.bValid = true;
    Result.bMarineLayer = Column.extinction>0;
    Result.bSurfaceFog = Column.fogExtinction>0;
    Result.DistanceMetres = Distance;
    Result.OpticalDepth = Tau;
    Result.DirectTransmission = std::exp(-Tau);
    return Result;
}

FVector VectorOf(const OpenClouds::Direction& V) { return FVector(V.x,V.y,V.z); }
}

OpenClouds::Settings FOpenCloudsForecast::Settings(double Seconds) const
{
    OpenClouds::Settings S;
    S.sky = static_cast<OpenClouds::Preset>(Preset);
    S.startHour = StartHour;
    S.daySeconds = DaySeconds;
    S.latitude = Latitude;
    S.dayOfYear = DayOfYear;
    S.northDegrees = NorthDegrees;
    S.speed = WindMetresPerSecond;
    S.heading = HeadingDegrees;
    S.windShear = WindShear;
    S.seed = Seed;
    S.coverBias = CoverBias;
    S.altitudeScale = AltitudeScale;
    S.depthScale = DepthScale;
    S.highCoverScale = HighCoverScale;
    S.rainScale = RainScale;
    S.radiusKm = CellRadiusKm;
    S.duration = StormSeconds;
    S.lightning = bLightning;
    S.liquid = Liquid.Settings(Seconds);
    S.broken = {Broken.bEnabled,Broken.Cover,Broken.BaseMetres,Broken.DepthMetres,
                Broken.OpticalDepth,Broken.RepeatMetres,Broken.HazeRangeMetres};
    return S;
}

AOpenCloudSky::AOpenCloudSky()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("WeatherOrigin")));
    Air = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
    Air->SetupAttachment(RootComponent);
    Air->TransformMode = ESkyAtmosphereTransformMode::PlanetTopAtComponentTransform;
    Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("CloudVolume"));
    Clouds->SetupAttachment(RootComponent);
    Clouds->SetVisibility(false);
    SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("Ambient"));
    SkyLight->SetupAttachment(RootComponent);
    SkyLight->SetMobility(EComponentMobility::Movable);
    SkyLight->SetVisibility(false);
    Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
    Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
    for (auto* Light : {Sun.Get(), Moon.Get()})
    {
        Light->SetupAttachment(RootComponent);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetAtmosphereSunLight(true);
    }
    Moon->SetAtmosphereSunLightIndex(1);
    Moon->SetCastShadows(false);
    Sun->CloudShadowExtent = 24.0f;
    SkyDome = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SkyBackground"));
    SkyDome->SetupAttachment(RootComponent);
    SkyDome->SetRelativeScale3D(FVector(180000)); // 90 km radius.
    LiquidShell = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LiquidLayer"));
    LiquidShell->SetupAttachment(RootComponent);
    LiquidShell->SetRelativeScale3D(FVector(180000));
    LiquidShell->SetTranslucentSortPriority(-100);
    Shafts = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SunShafts"));
    Shafts->SetupAttachment(RootComponent);
    Shafts->SetRelativeScale3D(FVector(180000));
    Shafts->SetTranslucentSortPriority(-101);
    Streaks = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("LocalRain"));
    Streaks->SetupAttachment(RootComponent);
    ConfigureSkyMesh(SkyDome);
    ConfigureSkyMesh(LiquidShell);
    ConfigureSkyMesh(Shafts);
    ConfigureStreaks(Streaks);
}

void AOpenCloudSky::ConfigureSkyMesh(UPrimitiveComponent* Mesh)
{
    Mesh->SetCastShadow(false);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetVisibleInRayTracing(false);
    Mesh->SetAffectDistanceFieldLighting(false);
    Mesh->SetAffectDynamicIndirectLighting(false);
    Mesh->SetVisibility(false);
}

void AOpenCloudSky::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (!IsRunningCommandlet()) RefreshSky();
}

void AOpenCloudSky::BeginPlay()
{
    Super::BeginPlay();
    if (!IsWeatherReady()) RefreshSky();
}

FVector AOpenCloudSky::Observer() const
{
    if (const UWorld* World = GetWorld())
    {
        const auto* Player = World->GetFirstLocalPlayerFromController();
        if (auto* PC = Player ? Player->GetPlayerController(World) : nullptr)
        {
            FVector Eye;
            FRotator View;
            PC->GetPlayerViewPoint(Eye,View);
            if (!Eye.ContainsNaN()) return Eye;
        }
        if (!World->ViewLocationsRenderedLastFrame.IsEmpty())
            return World->ViewLocationsRenderedLastFrame[0];
    }
    return GetActorLocation();
}

bool AOpenCloudSky::TraceRoof(FVector PositionCm, FVector DropVelocity, AActor* IgnoreActor) const
{
    const UWorld* World=GetWorld();
    if (!World || PositionCm.ContainsNaN() || !(ShelterHeightMetres>0 && ShelterHeightMetres<=500)) return false;
    const FVector End=PositionCm+DropVelocity*(100.*ShelterHeightMetres/DropVelocity.Z);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(OpenCloudsRoof),false,this);
    if (IgnoreActor) Params.AddIgnoredActor(IgnoreActor);
    return World->LineTraceTestByChannel(PositionCm,End,ECC_Visibility,Params);
}

bool AOpenCloudSky::IsRainSheltered(FVector WorldPositionCm, AActor* IgnoreActor) const
{
    OpenClouds::Frame F;
    return OpenClouds::Evaluate(Forecast.Settings(WeatherSeconds),WeatherSeconds,F) &&
        TraceRoof(WorldPositionCm,VectorOf(F.DropVelocity()),IgnoreActor);
}

bool AOpenCloudSky::SetForecast(const FOpenCloudsForecast& NewForecast, double Seconds)
{
    if (!OpenClouds::Valid(NewForecast.Settings(Seconds)) || !(Seconds >= 0 && Seconds <= OpenClouds::MaxSeconds))
        return false;
    Forecast = NewForecast;
    return Seek(Seconds);
}

bool AOpenCloudSky::Seek(double Seconds)
{
    if (!(Seconds >= 0 && Seconds <= OpenClouds::MaxSeconds)) return false;
    WeatherSeconds = Seconds;
    DropSeconds = Seconds;
    UpdateWeather();
    return true;
}

bool AOpenCloudSky::SetRate(double NewRate)
{
    if (!(NewRate >= 0 && NewRate <= 7200)) return false;
    Rate = NewRate;
    return true;
}

bool AOpenCloudSky::SetRenderer(EOpenCloudsRenderer Mode, EOpenCloudsQuality Detail)
{
    if (Mode > EOpenCloudsRenderer::Projection || Detail > EOpenCloudsQuality::High) return false;
    Renderer = Mode;
    Quality = Detail;
    RefreshSky();
    return IsWeatherReady();
}

void AOpenCloudSky::SetEarthLighting(bool Enabled)
{
    if (bEarthLighting == Enabled) return;
    bEarthLighting = Enabled;
    RefreshSky();
}

bool AOpenCloudSky::IsWeatherReady() const
{
    return SkyDome->GetStaticMesh() && SkyMaterial && RainMaterial && LiquidMaterial && (!bNative || VolumeMaterial) &&
        (!bBroken || (BeamMaterial && ShaftMaterial && SunFieldTexture));
}

bool AOpenCloudSky::SampleAt(double Seconds, FVector WorldPositionCm, double Exposure, FOpenCloudsSample& Sample) const
{
    return EvaluateWeather(Forecast,Seconds,GetActorLocation(),WorldPositionCm,Exposure,Sample);
}

#if WITH_EDITOR
void AOpenCloudSky::PostEditUndo()
{
    Super::PostEditUndo();
    if (IsValid(this) && !IsActorBeingDestroyed()) RefreshSky();
}
#endif

bool AOpenCloudSky::EvaluateWeather(const FOpenCloudsForecast& Input, double Seconds, FVector OriginCm,
                                     FVector WorldPositionCm, double Exposure, FOpenCloudsSample& Sample)
{
    OpenClouds::Frame F;
    const auto Settings = Input.Settings(Seconds);
    if (OriginCm.ContainsNaN() || WorldPositionCm.ContainsNaN() || !(Exposure >= 0 && Exposure <= 1) ||
        !OpenClouds::Evaluate(Settings,Seconds,F)) return false;
    const FVector P = (WorldPositionCm-OriginCm)*1.e-5;
    Sample.Preset = Input.Preset;
    Sample.SolarHour = F.hour;
    Sample.SunDirection = VectorOf(F.sun);
    Sample.WindMetresPerSecond = VectorOf(F.wind);
    Sample.Daylight = F.daylight;
    Sample.Twilight = F.twilight;
    Sample.CloudBaseKm = F.deck.baseKm;
    Sample.CloudTopKm = F.deck.baseKm+F.deck.depthKm;
    Sample.Coverage = F.deck.cover;
    Sample.Anvil = F.anvil;
    Sample.CloudShade = F.CloudShade(P.X,P.Y);
    Sample.RainMmPerHour = F.RainBelow(P.X,P.Y,P.Z,Exposure);
    Sample.CellCentreCm = OriginCm+FVector(F.cellX,F.cellY,0)*1.e5;
    Sample.Lightning = F.flash;
    const OpenClouds::MetrePoint M{P.X*1000,P.Y*1000,P.Z*1000};
    Sample.bBrokenDeck = F.broken.active;
    Sample.CloudSunTransmission = F.broken.SunTransmission(M.x,M.y,M.z,F.sun.x,F.sun.y,F.sun.z);
    const auto Liquid = F.liquid.At(M.z,M.x,M.y);
    Sample.LiquidGramsPerCubicMetre = Liquid.waterGramsM3;
    Sample.LiquidExtinctionPerMetre = Liquid.extinctionPerM;
    Sample.LiquidOpticalRangeMetres = Liquid.OpticalRangeMetres();
    Sample.LiquidSunTransmission = F.liquid.SunTransmission(M,{F.sun.x,F.sun.y,F.sun.z});
    const auto Light = F.liquid.ColumnLight(Settings.liquid,F.sun.z,M.x,M.y);
    Sample.ColumnReflected = Light.reflected;
    Sample.ColumnDirect = Light.direct;
    Sample.ColumnDiffuse = Light.diffuse;
    return true;
}

FOpenCloudsPath AOpenCloudSky::EvaluateLiquidPath(const FOpenCloudsForecast& Input, FVector OriginCm,
                                                   FVector StartCm, FVector EndCm, double Seconds)
{
    OpenClouds::Frame F;
    if (OriginCm.ContainsNaN() || StartCm.ContainsNaN() ||
        !OpenClouds::Evaluate(Input.Settings(Seconds),Seconds,F)) return {};
    return LiquidSegment(F.liquid,OriginCm,StartCm,EndCm);
}

FOpenCloudsPath AOpenCloudSky::SampleLiquidPath(FVector StartCm, FVector EndCm) const
{
    return EvaluateLiquidPath(Forecast,GetActorLocation(),StartCm,EndCm,WeatherSeconds);
}

void AOpenCloudSky::SampleLiquidPaths(FVector StartCm, const TArray<FVector>& EndpointsCm,
                                     TArray<FOpenCloudsPath>& Paths) const
{
    Paths.Reset(EndpointsCm.Num());
    if (EndpointsCm.IsEmpty()) return;
    const FVector OriginCm = GetActorLocation();
    OpenClouds::Frame F;
    if (OriginCm.ContainsNaN() || StartCm.ContainsNaN() ||
        !OpenClouds::Evaluate(Forecast.Settings(WeatherSeconds),WeatherSeconds,F))
    {
        Paths.AddDefaulted(EndpointsCm.Num());
        return;
    }
    for (const FVector& EndCm : EndpointsCm)
        Paths.Add(LiquidSegment(F.liquid,OriginCm,StartCm,EndCm));
}

FOpenCloudsSample AOpenCloudSky::SampleWeather(FVector WorldPositionCm, double Exposure) const
{
    FOpenCloudsSample Result;
    SampleAt(WeatherSeconds,WorldPositionCm,Exposure,Result);
    return Result;
}

void AOpenCloudSky::RefreshSky()
{
    if (!GetWorld() || GetNetMode() == NM_DedicatedServer) return;
    bNative = Renderer != EOpenCloudsRenderer::Projection &&
        GetWorld()->GetFeatureLevel() >= ERHIFeatureLevel::SM5;
#if PLATFORM_WASM
    bNative = false;
#endif
    const bool High = Quality==EOpenCloudsQuality::High;
    const bool Low = Quality==EOpenCloudsQuality::Economy;
    bBroken = Forecast.Broken.bEnabled && OpenClouds::AcceptsBrokenDeck(static_cast<OpenClouds::Preset>(Forecast.Preset));
    bMarine = Forecast.Preset==EOpenCloudsPreset::MarineLayer;
    if (bNative)
    {
        // A cloud shadow map stores one front and one mean density along each ray, so
        // it fills the gaps between clouds and darkens everything behind the first one
        // under a low sun. It serves an unbroken marine layer and a shallow broken deck.
        // Other clouds march towards the light at every quality.
        VolumeMaterial = Instance(this,
            bBroken ? (Low ? TEXT("/OpenClouds/Native/M_BrokenBeer.M_BrokenBeer") :
                             TEXT("/OpenClouds/Native/M_BrokenVolume.M_BrokenVolume")) :
            Low && bMarine ? TEXT("/OpenClouds/Native/M_CloudBeer.M_CloudBeer") :
                             TEXT("/OpenClouds/Native/M_CloudVolume.M_CloudVolume"));
        Clouds->SetMaterial(VolumeMaterial);
        // A broken deck is thinner than one step of the default sky capture.
        const float Finer = bBroken ? 4.f : 1.f;
        Clouds->SetReflectionViewSampleCountScale((Low ? 0.1f : 0.22f)*Finer);
        Clouds->SetStopTracingTransmittanceThreshold(High ? 0.005f : 0.018f);
        Clouds->SetSkyLightCloudBottomOcclusion(0.16f);
        Clouds->SetTracingStartMaxDistance(310);
        Clouds->SetTracingMaxDistance(High ? 120 : 73);
        Clouds->SetbUsePerSampleAtmosphericLightTransmittance(High);
    }
    else Clouds->SetVisibility(false);
    Air->SetVisibility(bNative);
    const bool Earth = UsesEarthLighting();
    Air->SetSkyLuminanceFactor(Earth ? FLinearColor::White : FLinearColor(1.42f,1.58f,1.77f));
    SkyDome->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    SkyMaterial = Instance(this,!bNative ? (bBroken ? TEXT("/OpenClouds/Sky/M_BrokenSky.M_BrokenSky") :
        TEXT("/OpenClouds/Sky/M_SkyProjection.M_SkyProjection")) :
        Earth ? TEXT("/OpenClouds/Native/M_EarthSky.M_EarthSky") : TEXT("/OpenClouds/Native/M_Starfield.M_Starfield"));
    SkyDome->SetMaterial(0,SkyMaterial);
    LiquidShell->SetStaticMesh(SkyDome->GetStaticMesh());
    if (!LiquidMaterial) LiquidMaterial = Instance(this,TEXT("/OpenClouds/Sky/M_LiquidPath.M_LiquidPath"));
    LiquidShell->SetMaterial(0,LiquidMaterial);
    SkyDome->SetVisibility(SkyMaterial!=nullptr);
    if (!RainMaterial) RainMaterial = Instance(this,TEXT("/OpenClouds/Sky/M_Rain.M_Rain"));
    Streaks->SetMaterial(0,RainMaterial);
    // Apply the same diameters to the atmosphere disks and specular highlights.
    Sun->SetLightSourceAngle(Earth ? 0.545f : 0.533f);
    Moon->SetLightSourceAngle(Earth ? 0.568f : 2.1f);
    Sun->CloudShadowOnAtmosphereStrength = Earth ? 1.0f : 0.14f;
    Sun->CloudShadowOnSurfaceStrength = Earth ? 1.0f : 0.62f;
    Sun->bCastCloudShadows = bNative && bCloudShadows;
    Sun->CloudShadowMapResolutionScale = High ? 2.f : 1.f;
    ConfigureBroken();
    Sun->MarkRenderStateDirty();
    Sun->SetAtmosphereSunLight(bNative);
    Moon->SetAtmosphereSunLight(bNative);
    Sun->SetVisibility(bManageSunAndSkyLight);
    Moon->SetVisibility(bManageSunAndSkyLight);
    SkyLight->SourceType = ReflectionSource ? SLS_SpecifiedCubemap : SLS_CapturedScene;
    SkyLight->SetRealTimeCaptureEnabled(!ReflectionSource && bNative);
    if (ReflectionSource) SkyLight->SetCubemap(ReflectionSource);
    SkyLight->SetVisibility(bManageSunAndSkyLight);
    UpdateWeather();
    if (bManageSunAndSkyLight && (!bNative || ReflectionSource)) SkyLight->RecaptureSky();
}

void AOpenCloudSky::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds < 0) return;
    if (!bPaused)
    {
        WeatherSeconds = FMath::Min(OpenClouds::MaxSeconds,WeatherSeconds+DeltaSeconds*Rate);
        DropSeconds += DeltaSeconds;
    }
    UpdateWeather();
}
