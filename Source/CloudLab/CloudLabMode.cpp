#include "CloudLabMode.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "OpenCloudSky.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "Materials/MaterialInterface.h"
#endif

namespace CloudLab { void BuildRidges(UWorld* World); }
namespace
{
using Preset = EOpenCloudsPreset;
constexpr int32 CloudPresetCount = int32(OpenClouds::Profiles.size());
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
    {TEXT("Growth"),Preset::StormFront,315,14,25,10,false,{-1720000,-806000,294000}},
    {TEXT("Tower"),Preset::StormFront,990,14,25,10,false,{-1720000,-806000,294000}},
    {TEXT("Rain"),Preset::StormFront,990,14},
    {TEXT("Shelter"),Preset::StormFront,990,14,-119,17,true},
    {TEXT("Anvil"),Preset::StormFront,1495,14,25,10,false,{-1720000,-806000,294000}},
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
    {TEXT("Cumulonimbus"),Preset::Cumulonimbus,0,15,-82,11,false,{0,1760000,286000}}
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
    CloudLab::BuildRidges(World);
    auto* Haze = World->SpawnActor<AExponentialHeightFog>()->GetComponent();
    Haze->SetFogDensity(0.00124f);
    Haze->SetFogHeightFalloff(0.032f);
    Haze->SetFogMaxOpacity(0.54f);
    Haze->SetFogInscatteringColor(FLinearColor(0.068f,0.096f,0.139f));
    Weather = World->SpawnActorDeferred<AOpenCloudSky>(AOpenCloudSky::StaticClass(),FTransform::Identity);
    if (FParse::Param(FCommandLine::Get(),TEXT("CloudProjection")))
        Weather->Renderer = EOpenCloudsRenderer::Projection;
    Weather->SetRate(14);
    Weather->FinishSpawning(FTransform::Identity);
    if (!Weather->IsWeatherReady()) UE_LOG(LogTemp,Fatal,TEXT("CloudLab is missing its sky assets."));
#if WITH_EDITOR
    FString Run;
    FGuid Guid;
    if (!GIsEditor && FParse::Value(FCommandLine::Get(),TEXT("CloudCapture="),Run) &&
        FGuid::ParseExact(Run,EGuidFormats::Digits,Guid))
    {
        Output = FPaths::ProjectSavedDir()/TEXT("Screenshots/CloudLab")/Run;
        IFileManager::Get().MakeDirectory(*Output,true);
        Weather->bPaused = true;
        Frame = -65;
        UMaterialInterface::SubmitRemainingJobsForWorld(World);
        FAssetCompilingManager::Get().FinishAllCompilation();
    }
#endif
    UE_LOG(LogTemp,Display,TEXT("CloudLab renderer %s"),Weather->UsesVolume()?TEXT("volume"):TEXT("projection"));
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
    if (!Output.IsEmpty() && Frame < 0) { ++Frame; return; }
    ++Frame;
    if (Output.IsEmpty()) Input(Player,Seconds);
    else Capture();
}

void ACloudLabMode::Input(APlayerController* Player, float Seconds)
{
    auto Hit = [Player](FKey Key) { return Player->WasInputKeyJustPressed(Key); };
    auto Axis = [Player](FKey Positive,FKey Negative) {
        return int(Player->IsInputKeyDown(Positive))-int(Player->IsInputKeyDown(Negative));
    };
    if (Hit(EKeys::H)) bOverlay = !bOverlay;
    if (Hit(EKeys::SpaceBar)) Weather->bPaused = !Weather->bPaused;
    if (Hit(EKeys::V)) Weather->SetRenderer(Weather->UsesVolume() ? EOpenCloudsRenderer::Projection :
                                            EOpenCloudsRenderer::Volume,Weather->Quality);
    if (Hit(EKeys::Q)) Weather->SetRenderer(Weather->Renderer,EOpenCloudsQuality((int(Weather->Quality)+1)%3));
    if (Hit(EKeys::E)) Weather->ObserverExposure = 1-Weather->ObserverExposure;
    auto SetupForecast = Weather->Forecast;
    int32 Step = int(Hit(EKeys::Right))-int(Hit(EKeys::Left));
    if (Step || Hit(EKeys::R))
    {
        SetupForecast.Preset = Step ? Preset((int(SetupForecast.Preset)+Step+CloudPresetCount)%CloudPresetCount) : Preset::StormFront;
        Weather->SetForecast(SetupForecast);
        Weather->bPaused = false;
    }
    if (Hit(EKeys::T))
    {
        SetupForecast.DaySeconds = SetupForecast.DaySeconds>0 ? 0 : 2400;
        Weather->SetForecast(SetupForecast,Weather->WeatherSeconds);
    }
    if (Hit(EKeys::N))
    {
        SetupForecast.DaySeconds = 0;
        const double Hour = SetupForecast.StartHour;
        SetupForecast.StartHour = Hour<5 ? DefaultHour : (Hour<17 ? 18.15 : 0);
        Camera->SetActorRotation(Hour<5 ? CloudView : FRotator(Hour<17?13:22,Hour<17?-72:-177,0));
        Weather->SetForecast(SetupForecast,Weather->WeatherSeconds);
    }
    const int32 Seek = Axis(EKeys::Up,EKeys::Down);
    if (Seek) Weather->Seek(FMath::Clamp(Weather->WeatherSeconds+Seconds*270*Seek,0.,OpenClouds::MaxSeconds));
    FRotator Aim = Camera->GetActorRotation();
    Aim.Yaw += 42*Seconds*Axis(EKeys::D,EKeys::A);
    Aim.Pitch = FMath::Clamp(Aim.Pitch+42*Seconds*Axis(EKeys::W,EKeys::S),-25.,89.);
    Camera->SetActorRotation(Aim);
}

void ACloudLabMode::Capture()
{
#if WITH_EDITOR
    constexpr int32 Hold = 51;
    const int32 Index = (Frame-1)/Hold;
    if (Index >= UE_ARRAY_COUNT(Stills))
    {
        if (Frame%Hold==8) FPlatformMisc::RequestExit(false);
        return;
    }
    const auto& Still = Stills[Index];
    if (Frame%Hold==1)
    {
        bOverlay = Index==0;
        Camera->SetActorLocationAndRotation(Still.Location,FRotator(Still.Pitch,Still.Yaw,0));
        Weather->ObserverExposure = Still.bShelter ? 0 : 1;
        FOpenCloudsForecast Forecast;
        Forecast.Preset = Still.Type;
        Forecast.StartHour = Still.Hour;
        if (!Weather->SetForecast(Forecast,Still.Seconds)) UE_LOG(LogTemp,Fatal,TEXT("Invalid test sky."));
    }
    if (Frame%Hold==0)
    {
        const auto State = Weather->SampleWeather(Still.Location,Weather->ObserverExposure);
        UE_LOG(LogTemp,Display,TEXT("CloudLab %s %.3f hours %.3f mm/hour"),Still.Name,State.SolarHour,State.RainMmPerHour);
        FScreenshotRequest::RequestScreenshot(Output/Still.Name+TEXT(".png"),false,false);
    }
#endif
}

void ACloudLabHUD::DrawHUD()
{
    Super::DrawHUD();
    if (Canvas)
        if (auto* Mode = GetWorld()->GetAuthGameMode<ACloudLabMode>()) Mode->Draw(*Canvas);
}

void ACloudLabMode::Draw(UCanvas& Canvas) const
{
    if (!bOverlay || !Weather) return;
    const auto State = Weather->SampleWeather(Camera->GetActorLocation(),Weather->ObserverExposure);
    const auto* Name = OpenClouds::Profiles[int(State.Preset)].name;
    const double S = Canvas.SizeX/1440.0;
    const double Top = Canvas.SizeY-108*S;
    const FLinearColor Accent(FColor(149,222,255));
    FCanvasTileItem Back(FVector2D(0,Top),FVector2D(Canvas.SizeX,108*S),FLinearColor(FColor(12,25,38)));
    Canvas.DrawItem(Back);
    auto Label = [&](const FString& Text, int X, int Y, int Size, FLinearColor Colour)
    {
        FSlateFontInfo Font(UEngine::GetMediumFont(),Size*S*0.75,TEXT("Bold"));
        FCanvasTextItem Item(FVector2D(X*S,Top+Y*S),FText::FromString(Text),Font,Colour);
        Item.bCentreY = true;
        Canvas.DrawItem(Item);
    };
    Label(TEXT("CloudLab"),32,33,28,Accent);
    Label(UTF8_TO_TCHAR(Name),205,33,25,FLinearColor::White);
    const int Minutes = int(State.SolarHour*60);
    const TCHAR* Tiers[] = {TEXT("Economy"),TEXT("Balanced"),TEXT("High")};
    Label(FString::Printf(TEXT("%02d:%02d     %.1f - %.1f km      %.1f mm/h      %s   /   %s      %s"),
        Minutes/60,Minutes%60,State.CloudBaseKm,State.CloudTopKm,State.RainMmPerHour,
        Weather->UsesVolume() ? TEXT("Volume") : TEXT("Projection"),Tiers[int(Weather->Quality)],
        Weather->bPaused ? TEXT("Paused") : TEXT("14x")),473,33,22,Accent);
    Label(TEXT("Left / Right   Cloud    Up / Down   Seek    R   Storm    N   Light    T   Cycle    Space   Pause    WASD   Look    V   View    Q   Quality    E   Shelter    H   Hide"),
          32,77,17,FLinearColor::White);
}
