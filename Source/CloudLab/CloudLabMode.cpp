#include "CloudLabMode.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Canvas.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "OpenCloudSky.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "Materials/MaterialInterface.h"
#endif

namespace CloudLab { UMaterialInstanceDynamic* BuildRidges(UWorld* World); }
namespace
{
using Preset = EOpenCloudsPreset;
constexpr double DefaultHour = 15.5;
const FRotator CloudView(17,-119,0);
const FVector Eye(0,0,7000);

#if WITH_EDITOR
struct FStill
{
    const TCHAR* Name;
    Preset Type;
    double Seconds;
    double Hour = DefaultHour;
    double Yaw = -119;
    double Pitch = 17;
    bool bShelter = false;
    FVector Location = Eye;
};

const FStill Stills[] =
{
    {TEXT("Controls"),Preset::Cumulus,0},
    {TEXT("Clear"),Preset::Clear,0},
    {TEXT("Cumulus"),Preset::Cumulus,0},
    {TEXT("Drift"),Preset::Cumulus,140},
    {TEXT("Growth"),Preset::StormFront,315,14,CloudLab::TowerView.Yaw,CloudLab::TowerView.Pitch,false,CloudLab::TowerEye},
    {TEXT("Tower"),Preset::StormFront,990,14,CloudLab::TowerView.Yaw,CloudLab::TowerView.Pitch,false,CloudLab::TowerEye},
    {TEXT("Rain"),Preset::StormFront,990,14},
    {TEXT("Shelter"),Preset::StormFront,990,14,-119,17,true},
    {TEXT("Anvil"),Preset::StormFront,1495,14,CloudLab::TowerView.Yaw,CloudLab::TowerView.Pitch,false,CloudLab::TowerEye},
    {TEXT("Passing"),Preset::StormFront,1780,14},
    {TEXT("Sunset"),Preset::Cumulus,140,18.15,-72,13},
    {TEXT("Night"),Preset::Cumulus,130,0,-177,22},
    {TEXT("Moon"),Preset::Clear,130,0,-177,22},
    {TEXT("Cirrus"),Preset::Cirrus,30},
    {TEXT("Cirrocumulus"),Preset::Cirrocumulus,30},
    {TEXT("Cirrostratus"),Preset::Cirrostratus,30},
    {TEXT("Altocumulus"),Preset::Altocumulus,30},
    {TEXT("Altostratus"),Preset::Altostratus,30},
    {TEXT("Nimbostratus"),Preset::Nimbostratus,30},
    {TEXT("Stratocumulus"),Preset::Stratocumulus,30},
    {TEXT("Stratus"),Preset::Stratus,30},
    {TEXT("Cumulonimbus"),Preset::Cumulonimbus,0,11,114,10,false,{740000,-1690000,268000}}
};
#endif
}

ACloudLabMode::ACloudLabMode()
{
    DefaultPawnClass = nullptr;
    HUDClass = ACloudLabHUD::StaticClass();
    PrimaryActorTick.bCanEverTick = true;
}

void ACloudLabMode::Setup(APlayerController* Player)
{
    auto* World = GetWorld();
    Camera = World->SpawnActor<ACameraActor>(Eye,CloudView);
    Camera->GetCameraComponent()->bConstrainAspectRatio = false;
    Camera->GetCameraComponent()->SetFieldOfView(82);
    Player->bAutoManageActiveCameraTarget = false;
    Player->SetViewTarget(Camera);
    Player->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false)
        .SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
    Weather = World->SpawnActorDeferred<AOpenCloudSky>(AOpenCloudSky::StaticClass(),FTransform::Identity);
    if (FParse::Param(FCommandLine::Get(),TEXT("CloudProjection")))
        Weather->Renderer = EOpenCloudsRenderer::Projection;
    if (FParse::Param(FCommandLine::Get(),TEXT("CloudEconomy"))) Weather->Quality = EOpenCloudsQuality::Economy;
    if (FParse::Param(FCommandLine::Get(),TEXT("CloudHigh"))) Weather->Quality = EOpenCloudsQuality::High;
    Weather->bEarthLighting = FParse::Param(FCommandLine::Get(),TEXT("CloudEarth"));
    Weather->SetRate(14);
    Weather->FinishSpawning(FTransform::Identity);
    if (!Weather->IsWeatherReady()) UE_LOG(LogTemp,Fatal,TEXT("CloudLab is missing its sky assets."));
#if WITH_EDITOR
    FString Run;
    FGuid Guid;
    if (!GIsEditor && FParse::Value(FCommandLine::Get(),TEXT("CloudCapture="),Run) &&
        FGuid::ParseExact(Run,EGuidFormats::Digits,Guid))
    {
        FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("OPENCLOUDS_CAPTURES"));
        if (Root.IsEmpty() || FPaths::IsRelative(Root)) Root = FPaths::ProjectSavedDir()/TEXT("Screenshots/CloudLab");
        Output = Root/Run;
        bMeter = FParse::Param(FCommandLine::Get(),TEXT("CloudMeter"));
        bBeams = FParse::Param(FCommandLine::Get(),TEXT("CloudBeams"));
        bRange = bMeter || bBeams || FParse::Param(FCommandLine::Get(),TEXT("CloudRange"));
        IFileManager::Get().MakeDirectory(*Output,true);
        Weather->bPaused = true;
        Frame = -65;
    }
#endif
    Player->bShowMouseCursor = Output.IsEmpty();
    UE_LOG(LogTemp,Display,TEXT("CloudLab renderer %s"),Weather->UsesVolume()?TEXT("volume"):TEXT("projection"));
    UE_LOG(LogTemp,Display,TEXT("CloudLab lighting %s quality %d"),Weather->UsesEarthLighting()?TEXT("earth"):TEXT("default"),
           int32(Weather->Quality));
#if WITH_EDITOR
    if (bRange)
    {
        bOverlay = false;
        Weather->SetActorTickEnabled(false);
    }
    else
#endif
    {
        Terrain = CloudLab::BuildRidges(World);
        auto* Haze = World->SpawnActor<AExponentialHeightFog>()->GetComponent();
        Haze->SetFogDensity(0.00124f);
        Haze->SetFogHeightFalloff(0.032f);
        Haze->SetFogMaxOpacity(0.54f);
        Haze->SetFogInscatteringColor(FLinearColor(0.068f,0.096f,0.139f));
    }
#if WITH_EDITOR
    if (!Output.IsEmpty())
    {
        UMaterialInterface::SubmitRemainingJobsForWorld(World);
        FAssetCompilingManager::Get().FinishAllCompilation();
        if (bRange) return;
    }
#endif
    const auto Flag = [](const TCHAR* Name){ return FParse::Param(FCommandLine::Get(),Name); };
    if (Flag(TEXT("CloudFlight"))) Select(Preset::MarineLayer,0,16.6,false,true);
    else if (Flag(TEXT("CloudFog"))) Select(Preset::CoastalFog,0,16.6,false);
    else if (Flag(TEXT("CloudTower"))) Select(Preset::StormFront,990,14,true);
    else if (Flag(TEXT("CloudRain"))) Select(Preset::StormFront,990,14,false);
    else if (Flag(TEXT("CloudSunset"))) Select(Preset::Cumulus,140,18.15,false);
    else if (Flag(TEXT("CloudNight"))) Select(Preset::Cumulus,130,0,false);
    else if (Flag(TEXT("CloudClear"))) Select(Preset::Clear,0,DefaultHour,false);
#if WITH_EDITOR
    if (!GIsEditor && Flag(TEXT("CloudStudy")))
    {
        bOverlay = false;
        if (Flag(TEXT("CloudCrest"))) Select(Preset::MarineLayer,33.5,16.6,false,true);
        if (Flag(TEXT("CloudInterior"))) Select(Preset::MarineLayer,53.5,16.6,false,true);
        if (Flag(TEXT("CloudBank"))) SelectBank(750);
        if (Flag(TEXT("CloudSheet")))
        {
            // The same sky with and without a broken deck, looking towards the sun.
            FOpenCloudsForecast Sky;
            Sky.Preset = Preset::Stratocumulus;
            Sky.StartHour = DefaultHour;
            Sky.Broken.bEnabled = Flag(TEXT("CloudDeck"));
            if (Flag(TEXT("CloudNoHaze"))) Sky.Broken.HazeRangeMetres = 0;
            Weather->bCloudShadows = !Flag(TEXT("CloudNoBeams"));
            Weather->SetForecast(Sky,0);
            Weather->RefreshSky();
            Weather->Seek(0);
            UE_LOG(LogTemp,Display,TEXT("Broken study %d haze %.0f shadows %d"),int32(Sky.Broken.bEnabled),
                Sky.Broken.HazeRangeMetres,int32(Weather->bCloudShadows));
        }
        Weather->SetRate(0);
        if (Flag(TEXT("CloudShelter"))) Weather->ObserverExposure = 0;
        int32 Width, Height;
        Player->GetViewportSize(Width,Height);
        const auto Sample = Weather->SampleWeather(Camera->GetActorLocation(),Weather->ObserverExposure);
        UE_LOG(LogTemp,Display,TEXT("Sky study %d x %d / %d streak budget / %.1f mm/h / %.3f m / %.4f g/m3"),
            Width,Height,Weather->GetStreakBudget(),Sample.RainMmPerHour,Camera->GetActorLocation().Z*.01,
            Sample.LiquidGramsPerCubicMetre);
    }
#endif
}

void ACloudLabMode::Tick(float Seconds)
{
    Super::Tick(Seconds);
    auto* Player = GetWorld()->GetFirstPlayerController();
    if (!Player || !Player->IsLocalPlayerController()) return;
    int32 Width, Height;
    Player->GetViewportSize(Width,Height);
    if (!Width || !Height) return;
    if (!Weather) Setup(Player);
    Camera->GetCameraComponent()->SetAspectRatioAxisConstraint(Width < Height*1.5 ?
        AspectRatio_MaintainYFOV : AspectRatio_MaintainXFOV);
    if (!Output.IsEmpty() && Frame < 0) { ++Frame; return; }
    ++Frame;
#if WITH_EDITOR
    // The last 480 of 720 captured frames are measured. Shaders compile when a
    // material is first drawn, and until then the material draws as something else.
    // Finish them in the frames before and report anything left.
    if (Output.IsEmpty() && FParse::Param(FCommandLine::Get(),TEXT("CloudStudy")))
    {
        auto& Compiler = FAssetCompilingManager::Get();
        if (Frame<=200 && Frame%10==0)
        {
            UMaterialInterface::SubmitRemainingJobsForWorld(GetWorld());
            Compiler.FinishAllCompilation();
        }
        if (Frame==230 || Frame==700)
            UE_LOG(LogTemp,Display,TEXT("Sky study compiling %d at frame %d"),Compiler.GetNumRemainingAssets(),Frame);
    }
#endif
    if (Output.IsEmpty()) Input(Player,Seconds);
    else Capture();
    if (Terrain)
    {
        const auto State = Weather->SampleWeather(Camera->GetActorLocation());
        const float Sun = float(State.Daylight), Dusk = float(State.Twilight);
        const float Mist = float(State.CloudShade);
        const float Light = 0.058f+Sun*(1-0.55f*Mist);
        const FLinearColor Tint((0.24f+0.3f*Dusk)*Light,(0.34f-0.08f*Dusk)*Light,
                                (0.47f-0.21f*Dusk)*Light,0.046f+0.035f*Mist);
        // The projected sky lacks atmosphere perspective on ground pixels.
        // Let the far edge fade into the same overcast horizon.
        FLinearColor Climate = Tint;
        if (!Weather->UsesVolume())
        {
            auto L = [Sun](FLinearColor A,FLinearColor B){ return A+(B-A)*Sun; };
            FLinearColor Clear = L({0.020f,0.034f,0.067f},{0.51f,0.74f,0.93f});
            FLinearColor Cloud = L({0.011f,0.022f,0.052f},{0.31f,0.43f,0.57f});
            Clear += (FLinearColor(.49f,.22f,.17f)-Clear)*Dusk;
            const FLinearColor Sky = Clear+(Cloud*.37f-Clear)*Mist;
            Climate += (Sky-Tint)*.85f;
            Climate.A = .038f+.079f*Mist;
        }
        ApplyExposure(Player,State,Climate);
        Terrain->SetVectorParameterValue(TEXT("Climate"),Climate);
    }
}

// CloudLab owns this camera. Release its HDR overrides when switching
// renderer. The sky itself never writes exposure settings.
void ACloudLabMode::ApplyExposure(APlayerController* Player, const FOpenCloudsSample& State, FLinearColor& Climate)
{
    auto& Post = Camera->GetCameraComponent()->PostProcessSettings;
    const bool Earth = Weather->UsesEarthLighting();
    const bool WasEarth = Post.bOverride_AutoExposureBias;
    if (Earth!=WasEarth)
    {
        Post.bOverride_AutoExposureMethod = Earth;
        Post.bOverride_AutoExposureApplyPhysicalCameraExposure = Earth;
        Post.bOverride_AutoExposureBias = Earth;
    }
    const double Gain = Earth ? Weather->EmissionScale(State.SunDirection.Z) : 1.;
    const float Bias = Earth ? float(1.5*(1-State.Daylight)-std::log2(Gain)) : 0;
    // Discard bright cloud history on a hard time-of-day or renderer cut.
    const bool SunCut = !LastSun.IsZero() && FVector::DotProduct(LastSun,State.SunDirection)<0.95;
    LastSun = State.SunDirection;
    if ((SunCut || Earth!=WasEarth || (Earth && FMath::Abs(Bias-Post.AutoExposureBias)>2)) &&
        Player->PlayerCameraManager)
        Player->PlayerCameraManager->SetGameCameraCutThisFrame();
    if (!Earth) return;

    Post.AutoExposureMethod = AEM_Manual;
    Post.AutoExposureApplyPhysicalCameraExposure = false;
    Post.AutoExposureBias = Bias;
    Climate.R *= Gain;
    Climate.G *= Gain;
    Climate.B *= Gain;
}

void ACloudLabMode::Capture()
{
#if WITH_EDITOR
    if (bMeter) { CaptureLight(); return; }
    if (bBeams) { CaptureBeams(); return; }
    if (bRange) { CaptureRange(); return; }
    static const bool bBroken = FParse::Param(FCommandLine::Get(),TEXT("CloudBroken"));
    if (bBroken) { CaptureBroken(); return; }
    static const bool bSplit = FParse::Param(FCommandLine::Get(),TEXT("CloudSplit"));
    if (bSplit) { CaptureSplit(); return; }
    static const bool bGrain = FParse::Param(FCommandLine::Get(),TEXT("CloudGrain"));
    if (bGrain) { CaptureGrain(); return; }
    static const bool bFlySequence = FParse::Param(FCommandLine::Get(),TEXT("CloudFlySequence"));
    static const bool bFly = bFlySequence || FParse::Param(FCommandLine::Get(),TEXT("CloudFlightViews"));
    if (bFly) { CaptureFlight(bFlySequence); return; }
    static const bool bSequence = FParse::Param(FCommandLine::Get(),TEXT("CloudSequence"));
    constexpr int32 Hold = 51;
    constexpr int32 Intervals = 240;
    const int32 Index = (Frame-1)/Hold;
    const int32 Count = bSequence ? Intervals+1 : UE_ARRAY_COUNT(Stills);
    if (Index >= Count)
    {
        if (Frame%Hold==8) FPlatformMisc::RequestExit(false);
        return;
    }
    const FStill Still = bSequence
        ? FStill{TEXT("Storm"),Preset::StormFront,Index*1800.0/Intervals,14,
                 CloudLab::TowerView.Yaw,CloudLab::TowerView.Pitch,false,CloudLab::TowerEye}
        : Stills[Index];
    if (Frame%Hold==1)
    {
        bOverlay = !bSequence && Index==0;
        Camera->SetActorLocationAndRotation(Still.Location,FRotator(Still.Pitch,Still.Yaw,0));
        Weather->ObserverExposure = Still.bShelter ? 0 : 1;
        FOpenCloudsForecast Forecast;
        Forecast.Preset = Still.Type;
        Forecast.StartHour = Still.Hour;
        if (!Weather->SetForecast(Forecast,Still.Seconds)) UE_LOG(LogTemp,Fatal,TEXT("Invalid test sky."));
    }
    if (Frame%Hold==0)
    {
        FString Name = Still.Name;
        if (bSequence)
        {
            // The camera is well outside the rain shaft. Read the valley floor instead.
            const auto Gauge = Weather->SampleWeather(FVector::ZeroVector);
            UE_LOG(LogTemp,Display,TEXT("CloudSample %d %.1f %.3f %.3f %.3f"),
                Index,Still.Seconds,Gauge.CloudBaseKm,Gauge.CloudTopKm,Gauge.RainMmPerHour);
            Name = FString::Printf(TEXT("Storm%03d"),Index);
        }
        else
        {
            const auto State = Weather->SampleWeather(Still.Location,Weather->ObserverExposure);
            UE_LOG(LogTemp,Display,TEXT("CloudLab %s %.3f hours %.3f mm/hour"),Still.Name,State.SolarHour,State.RainMmPerHour);
        }
        FScreenshotRequest::RequestScreenshot(Output/Name+TEXT(".png"),false,false);
    }
#endif
}
