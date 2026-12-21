#include "CloudLabMode.h"

#if WITH_EDITOR
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CloudRoute.h"
#include "Engine/Engine.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UnrealClient.h"

namespace
{
using Preset = EOpenCloudsPreset;
struct FView
{
    const TCHAR* Name;
    double Seconds;
    double Hour = 16.6;
    bool bWing = true;
    bool bFog = false;
    bool bSurface = false;
    bool bBank = false;
    bool bFlat = false;
    bool bPallas = false;
};

const FView Views[] =
{
    {TEXT("FlightHUD"),0},
    {TEXT("AboveDeck"),0},
    {TEXT("WithoutWing"),0,16.6,false},
    {TEXT("AboveSunset"),0,18.26},
    {TEXT("AboveNight"),0,0},
    {TEXT("Skimming"),31},
    {TEXT("Crest"),33.5},
    {TEXT("Inversion"),39},
    {TEXT("InCloud"),53.5},
    {TEXT("InCloudClearView"),53.5,16.6,false},
    {TEXT("LowerCloud"),66},
    {TEXT("BelowDeck"),91},
    {TEXT("LowFog"),91,16.6,true,true},
    {TEXT("Return"),129},
    {TEXT("Breakout"),155},
    {TEXT("Ascending"),172},
    {TEXT("FogGround"),0,16.6,false,true,true},
    {TEXT("FogOff"),0,16.6,false,false,true},
    {TEXT("BankBehind"),0,16.6,false,true,true,true},
    {TEXT("BankCross"),750,16.6,false,true,true,true},
    {TEXT("BankAhead"),1500,16.6,false,true,true,true},
    {TEXT("FlatDeck"),0,16.6,true,false,false,false,true},
    {TEXT("FlatBreakout"),155,16.6,true,false,false,false,true},
    {TEXT("PallasStart"),0,16.6,false,true,true,false,false,true},
    {TEXT("PallasMiddle"),900,16.6,false,true,true,false,false,true},
    {TEXT("PallasGap"),1530,16.6,false,true,true,false,false,true},
    {TEXT("PallasEnd"),1800,16.6,false,true,true,false,false,true},
    {TEXT("PallasHUD"),0,16.6,false,true,true,false,false,true},
    {TEXT("BankHUD"),1250,16.6,false,true,true,true}
};
}

void ACloudLabMode::CaptureGrain()
{
    // Stationary holds isolate temporal noise from actual motion and wind.
    static const bool bDense = FParse::Param(FCommandLine::Get(),TEXT("CloudDense"));
    static const bool bCheck = FParse::Param(FCommandLine::Get(),TEXT("CloudHoldout"));
    constexpr double Times[][2] = {{0,18},{33.5,30},{39,37},{53.5,157.5},{159.25,171}};
    constexpr int32 Warm = 64, Frames = 16, Count = Warm+Frames;
    const int32 View = (Frame-1)/Count, Step = (Frame-1)%Count;
    if (View>=UE_ARRAY_COUNT(Times))
    {
        if (Step==6) FPlatformMisc::RequestExit(false);
        return;
    }
    if (Step==0)
    {
        if (bDense) Weather->SetActorTickEnabled(true);
        Select(Preset::MarineLayer,Times[View][bCheck ? 1 : 0],16.6,false,true);
        Weather->bPaused = true;
        bOverlay = false;
        FlightView();
    }
    if (Step==8 && bDense)
    {
        // Let the new camera and weather settle before holding a much finer
        // quadrature. Do this in one test process only, outside game code.
        Weather->SetActorTickEnabled(false);
        auto* Material = CastChecked<UMaterialInstanceDynamic>(Weather->LiquidShell->GetMaterial(0));
        auto Mist = Material->K2_GetVectorParameterValue(TEXT("Mist"));
        Mist.B = 144;
        Material->SetVectorParameterValue(TEXT("Mist"),Mist);
        UE_LOG(LogTemp,Display,TEXT("CloudDensityReference 144"));
    }
    if (Step>=Warm)
    {
        const FString Name = FString::Printf(TEXT("Hold%d-%02d"),View,Step-Warm);
        UE_LOG(LogTemp,Display,TEXT("CloudHold %s %.2f"),*Name,Weather->WeatherSeconds);
        FScreenshotRequest::RequestScreenshot(Output/Name+TEXT(".png"),false,false);
    }
}

void ACloudLabMode::CaptureFlight(bool Sequence)
{
    // Continue two seconds past wrap so a jump at the end of the route is visible.
    static const bool Lap = Sequence && FParse::Param(FCommandLine::Get(),TEXT("CloudFlyLap"));
    const int32 Steps = Lap ? int32((CloudLab::LapSeconds+2)*4) : 360;
    const int32 Hold = Lap ? 4 : Sequence ? 8 : 65;
    // Accumulate history before the first recorded pose.
    int32 StepFrame = Frame - (Sequence ? 56 : 0);
    static const bool bLumen = FParse::Param(FCommandLine::Get(),TEXT("CloudLumenCheck"));
    if (bLumen && !Sequence)
    {
        // After a sudden jump from sunset, measure the near wing as well
        // as the distant sky. Retain the normal AboveNight frame at 65.
        constexpr int32 NightView = 4;
        check(!FCString::Strcmp(Views[NightView].Name,TEXT("AboveNight")));
        const int32 TickInNight = StepFrame - NightView*Hold;
        constexpr int32 LastNight = 512;
        if (TickInNight>0 && (TickInNight<Hold || (TickInNight<=LastNight && FMath::IsPowerOfTwo(TickInNight))))
        {
            const FString Probe = FString::Printf(TEXT("NightProbe%03d.png"),TickInNight);
            FScreenshotRequest::RequestScreenshot(Output/Probe,false,false);
        }
        if (TickInNight>Hold && TickInNight<=LastNight) return;
        if (TickInNight>LastNight) StepFrame -= LastNight-Hold;
    }
    const int32 Index = FMath::Max(0,StepFrame-1)/Hold;
    const int32 Count = Sequence ? Steps+1 : UE_ARRAY_COUNT(Views);
    if (bLumen && !Sequence && Index>=Count && Index<Count+2)
    {
        // Exercise the same volume / projection change as V without
        // changing sun height, flight time or weather between views.
        const bool Native = Index>Count;
        if (StepFrame%Hold==1)
        {
            if (!Native)
            {
                bWing = true;
                Select(Preset::MarineLayer,0,16.6,false,true);
                Weather->bPaused = true;
                bOverlay = false;
            }
            Weather->SetRenderer(Native?EOpenCloudsRenderer::Volume:EOpenCloudsRenderer::Projection,Weather->Quality);
        }
        if (StepFrame%Hold==0)
        {
            const auto& Post = Camera->GetCameraComponent()->PostProcessSettings;
            const FString Label = Native ? TEXT("SwapBack") : TEXT("SwapLow");
            UE_LOG(LogTemp,Display,TEXT("FlightSwap %s %d %d %d %d %d"),*Label,
                   Weather->UsesVolume(),Weather->UsesEarthLighting(),Post.bOverride_AutoExposureMethod,
                   Post.bOverride_AutoExposureApplyPhysicalCameraExposure,Post.bOverride_AutoExposureBias);
            FScreenshotRequest::RequestScreenshot(Output/Label+TEXT(".png"),false,false);
        }
        return;
    }
    if (Index >= Count)
    {
        if (StepFrame>=Count*Hold+6) FPlatformMisc::RequestExit(false);
        return;
    }
    const FView Sample = Lap ? FView{TEXT("Flight"),Index*.25} :
        Sequence ? FView{TEXT("Flight"),143.0+49.*Index/Steps,18.15} : Views[Index];
    if (Frame==1 || (StepFrame>1 && StepFrame%Hold==1))
    {
        if (!Sequence || Index==0)
        {
            Select(Sample.bSurface ? Preset::CoastalFog : Preset::MarineLayer,Sample.Seconds,Sample.Hour,
                   false,!Sample.bSurface);
            if (Sample.bBank) SelectBank(Sample.Seconds);
            if (Sample.bPallas) SelectPallas(Sample.Seconds);
            Weather->bPaused = true;
            auto Input = Weather->Forecast;
            if (Sample.bSurface && !Sample.bFog) Input.Preset = Preset::Clear;
            Input.Liquid.bSurfaceFog = Sample.bFog;
            if (Sample.bFlat) Input.Liquid.Relief = 0;
            Weather->SetForecast(Input,Sample.Seconds);
            bWing = Sample.bWing;
            bOverlay = !Sequence && FString(Sample.Name).EndsWith(TEXT("HUD"));
        }
        else Weather->Seek(Sample.Seconds);
        if (bFlight) FlightView();
    }
    // Confirm actual render passes in a separate editor run. Project flags
    // alone can report Lumen even when the engine has fallen back.
    if (bLumen && !Sequence && StepFrame%Hold==35 &&
        (!FCString::Strcmp(Sample.Name,TEXT("AboveDeck")) || !FCString::Strcmp(Sample.Name,TEXT("FogGround"))))
    {
        UE_LOG(LogTemp,Display,TEXT("FlightProfile %s"),Sample.Name);
        GEngine->Exec(GetWorld(),TEXT("ProfileGPU"));
    }
    if (StepFrame>0 && StepFrame%Hold==0)
    {
        const FString Name = Sequence ? FString::Printf(TEXT("Flight%03d"),Index) : FString(Sample.Name);
        const auto Location = Camera->GetActorLocation();
        const auto State = Weather->SampleWeather(Location);
        UE_LOG(LogTemp,Display,TEXT("FlightSample %s %.3f %.3f %.6f %.3f"),*Name,Sample.Seconds,
               Location.Z*.01,State.LiquidGramsPerCubicMetre,State.LiquidOpticalRangeMetres);
        if (Sample.bSurface)
        {
            Weather->SampleLiquidPaths(Location,RunwayTargets,RunwayBeams);
            for (const auto& Beam : RunwayBeams)
                UE_LOG(LogTemp,Display,TEXT("RunwaySample %s %.3f %d %.7f"),*Name,Beam.DistanceMetres,
                       Beam.bValid,Beam.DirectTransmission);
        }
        FScreenshotRequest::RequestScreenshot(Output/Name+TEXT(".png"),false,false);
    }
}
#endif
