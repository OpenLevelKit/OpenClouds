#include "CloudLabMode.h"

#if WITH_EDITOR
#include "Camera/CameraActor.h"
#include "CloudRoute.h"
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
    {TEXT("PallasEnd"),1800,16.6,false,true,true,false,false,true}
};
}

void ACloudLabMode::CaptureFlight(bool Sequence)
{
    constexpr int32 Steps = 360;
    const int32 Hold = Sequence ? 8 : 65;
    // Accumulate history at the first pose before recording the climb.
    const int32 StepFrame = Frame - (Sequence ? 56 : 0);
    const int32 Index = FMath::Max(0,StepFrame-1)/Hold;
    const int32 Count = Sequence ? Steps+1 : UE_ARRAY_COUNT(Views);
    if (Index >= Count)
    {
        if (Frame%Hold==6) FPlatformMisc::RequestExit(false);
        return;
    }
    const FView Sample = Sequence ? FView{TEXT("Flight"),143.0+49.*Index/Steps,18.15} : Views[Index];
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
            bOverlay = !Sequence && Index==0;
        }
        else Weather->Seek(Sample.Seconds);
        if (bFlight) FlightView();
    }
    if (StepFrame>0 && StepFrame%Hold==0)
    {
        const FString Name = Sequence ? FString::Printf(TEXT("Flight%03d"),Index) : FString(Sample.Name);
        const auto Location = Camera->GetActorLocation();
        const auto State = Weather->SampleWeather(Location);
        UE_LOG(LogTemp,Display,TEXT("FlightSample %s %.3f %.3f %.6f %.3f"),*Name,Sample.Seconds,
               Location.Z*.01,State.LiquidGramsPerCubicMetre,State.LiquidOpticalRangeMetres);
        FScreenshotRequest::RequestScreenshot(Output/Name+TEXT(".png"),false,false);
    }
}
#endif
