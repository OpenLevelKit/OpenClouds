#include "CloudLabMode.h"

#include "Camera/CameraActor.h"
#include "CloudRoute.h"
#include "PallasVisibility.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
constexpr double ToolbarWidth = 1600;
constexpr double PanelHeight = 154;
constexpr double Margin = 30;
constexpr double ScrubLeft = 263;
constexpr double ScrubRight = ToolbarWidth-Margin;
constexpr int32 SkyPresets = int32(OpenClouds::Profiles.size());
constexpr int32 CloudButtons = 11;
constexpr double ButtonStep = (ToolbarWidth-2*Margin+10)/CloudButtons;
constexpr double ButtonY = 90;
constexpr double ButtonHeight = 48;
const FKey Shortcuts[] = {EKeys::Left,EKeys::Right,EKeys::R,EKeys::B,EKeys::N,EKeys::T,EKeys::SpaceBar,
                          EKeys::E,EKeys::F,EKeys::G,EKeys::H};
static_assert(UE_ARRAY_COUNT(Shortcuts)==CloudButtons);
int32 ButtonAt(double X, double Y)
{
    if (Y<ButtonY || Y>ButtonY+ButtonHeight || X<Margin) return -1;
    const int32 Index = int32((X-Margin)/ButtonStep);
    return Index<CloudButtons && X-Margin-Index*ButtonStep<ButtonStep-10 ? Index : -1;
}
}

void ACloudLabMode::AimCamera()
{
    if (Plane) Plane->SetActorHiddenInGame(!bFlight || !bWing);
    if (Airfield) Airfield->SetActorHiddenInGame(!bAirfield);
    if (bAirfield) AirfieldView();
    else if (bFlight)
    {
        Look = FRotator(CloudLab::EyePitch,CloudLab::EyeYaw,0);
        FlightView();
    }
    else if (bHighView)
        Camera->SetActorLocationAndRotation(CloudLab::TowerEye,CloudLab::TowerView);
    else
    {
        const double Hour = Weather->SampleWeather(Weather->GetActorLocation()).SolarHour;
        const FRotator Aim = (Hour<5 || Hour>20) ? FRotator(22,-177,0) :
                               (Hour>17 ? FRotator(13,-72,0) : FRotator(17,-119,0));
        Camera->SetActorLocationAndRotation(FVector(0,0,7000),Aim);
    }
}

void ACloudLabMode::Select(EOpenCloudsPreset Type, double Seconds, double Hour, bool HighView, bool Flying)
{
    FOpenCloudsForecast Settings;
    Settings.Preset = Type;
    Settings.StartHour = Hour;
    bFlight = Flying;
    bAirfield = Type==EOpenCloudsPreset::CoastalFog;
    bWing = true;
    HeldAltitude = -1;
    Weather->SetRate(Flying ? CloudLab::FlightRate : 14);
    Weather->SetForecast(Settings,Seconds);
    Weather->ObserverExposure = 1;
    Weather->bPaused = false;
    bHighView = HighView;
    AimCamera();
}

void ACloudLabMode::SelectBank(double Seconds)
{
    const double Hour = Weather->SampleWeather(Camera->GetActorLocation()).SolarHour;
    Select(EOpenCloudsPreset::CoastalFog,Seconds,Hour,false);
    auto F = Weather->Forecast;
    F.HeadingDegrees = 0;
    F.Liquid.FogBankCentreMetres = FVector2D(-880,0);
    F.Liquid.FogBankRadiusMetres = 260;
    F.Liquid.FogGramsPerCubicMetre = .095;
    F.Liquid.FogWindFraction = .075;
    Weather->SetForecast(F,Seconds);
}

void ACloudLabMode::SelectPallas(double Seconds)
{
    const double Hour = Weather->SampleWeather(Camera->GetActorLocation()).SolarHour;
    Select(EOpenCloudsPreset::CoastalFog,Seconds,Hour,false);
    auto F = Weather->Forecast;
    F.Liquid.FogRangesMetres.Append(CloudLab::PallasRanges,UE_ARRAY_COUNT(CloudLab::PallasRanges));
    F.StormSeconds = F.Liquid.FogSampleSeconds * (F.Liquid.FogRangesMetres.Num()-1);
    Weather->SetForecast(F,Seconds);
}

void ACloudLabMode::Control(int32 Action)
{
    auto F = Weather->Forecast;
    const double Hour = Weather->SampleWeather(Weather->GetActorLocation()).SolarHour;
    switch (Action)
    {
        case 0:
        case 1:
            Select(EOpenCloudsPreset((int(F.Preset)+(Action?1:-1)+SkyPresets)%SkyPresets),0,Hour,false);
            break;
        case 2: Select(EOpenCloudsPreset::StormFront,F.StormSeconds*0.55,14,false); break;
        case 3:
            if (bAirfield)
            {
                if (F.Liquid.FogRangesMetres.IsEmpty()) SelectPallas(0);
                else Select(EOpenCloudsPreset::CoastalFog,0,Hour,false);
                break;
            }
            if (bFlight)
            {
                // Compare like for like at the same pose, including altitude hold.
                F.Liquid.Relief = F.Liquid.Relief>0 ? 0 : 1;
                Weather->SetForecast(F,Weather->WeatherSeconds);
                break;
            }
            if (!bHighView && F.Preset!=EOpenCloudsPreset::StormFront)
                Select(EOpenCloudsPreset::StormFront,F.StormSeconds*0.55,14,true);
            else { bHighView = !bHighView; AimCamera(); }
            break;
        case 4:
            F.DaySeconds = 0;
            F.StartHour = (Hour<5 || Hour>20) ? 15.5 : (Hour<17 ? 18.15 : 0);
            Weather->SetForecast(F,Weather->WeatherSeconds);
            bHighView = false;
            if (!bFlight) AimCamera();
            break;
        case 5:
            F.DaySeconds = F.DaySeconds>0 ? 0 : 1680;
            F.StartHour = F.DaySeconds>0 ?
                FMath::Fmod(24+Hour-FMath::Fmod(24*Weather->WeatherSeconds/F.DaySeconds,24.),24.) : Hour;
            Weather->SetForecast(F,Weather->WeatherSeconds);
            Weather->bPaused = false;
            break;
        case 6:
            if (!F.Liquid.FogRangesMetres.IsEmpty() && Weather->WeatherSeconds>=F.StormSeconds)
            {
                Weather->Seek(0);
                Weather->bPaused = false;
            }
            else Weather->bPaused = !Weather->bPaused;
            break;
        case 7:
            if (bFlight) bWing = !bWing;
            else if (bAirfield)
            {
                if (F.Liquid.FogBankRadiusMetres>0) Select(EOpenCloudsPreset::CoastalFog,0,Hour,false);
                else SelectBank(650);
            }
            else Weather->ObserverExposure = 1-Weather->ObserverExposure;
            break;
        case 8:
            Select(EOpenCloudsPreset::MarineLayer,0,Hour,false,!bFlight);
            break;
        case 9:
            if (F.Preset==EOpenCloudsPreset::CoastalFog)
            {
                F.Preset = EOpenCloudsPreset::Clear;
                F.Liquid.bSurfaceFog = false;
            }
            else F.Liquid.bSurfaceFog = !F.Liquid.bSurfaceFog;
            Weather->SetForecast(F,Weather->WeatherSeconds);
            break;
        case 10: bOverlay = !bOverlay; break;
        default: break;
    }
}

void ACloudLabMode::Input(APlayerController* Player, float Seconds)
{
    auto Hit = [Player](FKey Key){ return Player->WasInputKeyJustPressed(Key); };
    auto Axis = [Player](FKey Positive,FKey Negative){
        return int(Player->IsInputKeyDown(Positive))-int(Player->IsInputKeyDown(Negative));
    };
    int32 Width,Height;
    Player->GetViewportSize(Width,Height);
    const double Scale = Width/ToolbarWidth;
    float MouseX = 0, MouseY = 0;
    const bool Inside = Player->GetMousePosition(MouseX,MouseY) &&
        MouseX>=0 && MouseX<Width && MouseY>=0 && MouseY<Height;
    const double X = MouseX/Scale, Y = (MouseY-Height)/Scale+PanelHeight;
    const bool Press = Inside && Hit(EKeys::LeftMouseButton);
    const bool Held = Inside && (Press || Player->IsInputKeyDown(EKeys::LeftMouseButton));
    Hover = bOverlay && Inside ? ButtonAt(X,Y) : -1;
    if (Press)
    {
        bScrubbing = bOverlay && Y>=44 && Y<ButtonY && X>=ScrubLeft-10 && X<=ScrubRight+10;
        bDragging = !bOverlay || Y<0;
        if (bScrubbing) Weather->bPaused = true;
    }
    int32 Action = Press ? Hover : -1;
    for (int32 I=0; I<CloudButtons; ++I)
        if (Hit(Shortcuts[I])) Action = I;
    if (!bOverlay && Press && X<172 && Y>=ButtonY) { Action = 10; bDragging = false; }
    if (!Held) bDragging = bScrubbing = false;

    // Avoid copying any recorded samples in frames with no weather edit.
    if (Action>=0) Control(Action);
    const auto& F = Weather->Forecast;
    if (bAirfield && !F.Liquid.FogRangesMetres.IsEmpty() && Weather->WeatherSeconds>=F.StormSeconds)
    {
        if (Weather->WeatherSeconds>F.StormSeconds) Weather->Seek(F.StormSeconds);
        Weather->bPaused = true;
    }
    if (Hit(EKeys::V)) Weather->SetRenderer(Weather->UsesVolume()?EOpenCloudsRenderer::Projection :
                                           EOpenCloudsRenderer::Volume,Weather->Quality);
    if (Hit(EKeys::Q)) Weather->SetRenderer(Weather->Renderer,EOpenCloudsQuality((int(Weather->Quality)+1)%3));
    const int32 Skip = Axis(EKeys::Up,EKeys::Down);
    if (Skip && bFlight)
    {
        if (HeldAltitude<0) HeldAltitude = CloudLab::Fly(Weather->WeatherSeconds).Height;
        HeldAltitude = FMath::Clamp(HeldAltitude+Seconds*146*Skip,70.,2600.);
    }
    if (Skip && !bFlight)
        Weather->Seek(FMath::Clamp(Weather->WeatherSeconds+Seconds*270*Skip,0.,F.StormSeconds));
    if (Hit(EKeys::Home) || bScrubbing) HeldAltitude = -1;
    if (bScrubbing)
        Weather->Seek(FMath::Clamp((X-ScrubLeft)/(ScrubRight-ScrubLeft),0.,1.)*
                      (bFlight ? CloudLab::LapSeconds-0.001 : F.StormSeconds));
    FRotator Aim = bFlight ? Look : Camera->GetActorRotation();
    const FVector2D Now(X,Y);
    const auto Delta = bDragging && !Press ? Now-Cursor : FVector2D::ZeroVector;
    Cursor = Now;
    Aim.Yaw += 42*Seconds*Axis(EKeys::D,EKeys::A)-0.11*Delta.X;
    Aim.Pitch = FMath::Clamp(Aim.Pitch+42*Seconds*Axis(EKeys::W,EKeys::S)+0.11*Delta.Y,bFlight?-85.:-35.,89.);
    if (bFlight)
    {
        Look = Aim;
        FlightView();
    }
    else Camera->SetActorRotation(Aim);
}

void ACloudLabHUD::DrawHUD()
{
    Super::DrawHUD();
    if (Canvas)
        if (auto* Mode = GetWorld()->GetAuthGameMode<ACloudLabMode>()) Mode->Draw(*Canvas);
}

void ACloudLabMode::Draw(UCanvas& Canvas)
{
    if (!Weather || (!bOverlay && (!Output.IsEmpty() || !FApp::CanEverRender() ||
        FParse::Param(FCommandLine::Get(),TEXT("CloudStudy"))))) return;
    const double S = Canvas.SizeX/ToolbarWidth;
    const double Top = Canvas.SizeY-PanelHeight*S;
    const FLinearColor Accent(FColor(151,223,255)), Muted(FColor(171,193,209)), Dark(FColor(11,23,35));
    auto Rect = [&](double X,double Y,double W,double H,FLinearColor Colour)
    {
        FCanvasTileItem Tile(FVector2D(X*S,Top+Y*S),FVector2D(W*S,H*S),Colour);
        Canvas.DrawItem(Tile);
    };
    auto Text = [&](const FString& Label,double X,double Y,int Size,FLinearColor Colour,bool Centre=false)
    {
        FSlateFontInfo Font(UEngine::GetMediumFont(),FMath::Max(7.0,Size*S*0.75),TEXT("Bold"));
        FCanvasTextItem Item(FVector2D(X*S,Top+Y*S),FText::FromString(Label),Font,Colour);
        Item.bCentreY = true;
        Item.bCentreX = Centre;
        Canvas.DrawItem(Item);
    };
    if (!bOverlay)
    {
        Rect(Margin,ButtonY,130,ButtonHeight,Dark);
        Text(TEXT("Controls"),Margin+65,ButtonY+24,18,Accent,true);
        return;
    }
    const auto State = Weather->SampleWeather(Camera->GetActorLocation(),Weather->ObserverExposure);
    const auto* Name = OpenClouds::Profiles[int(State.Preset)].name;
    const int Minutes = int(State.SolarHour*60);
    const TCHAR* Tiers[] = {TEXT("Economy"),TEXT("Balanced"),TEXT("High")};
    Rect(0,0,ToolbarWidth,PanelHeight,Dark);
    Text(TEXT("CloudLab"),Margin,31,31,Accent);
    Text(Weather->UsesVolume() ? FString::Printf(TEXT("Volume  /  %s"),Tiers[int(Weather->Quality)]) :
         TEXT("Sky projection"),Margin,65,17,Muted);
    const bool Pallas = !Weather->Forecast.Liquid.FogRangesMetres.IsEmpty();
    Text(bFlight ? TEXT("Deck flight") : Pallas ? TEXT("Pallas replay") : bAirfield ? TEXT("Airstrip") : UTF8_TO_TCHAR(Name),ScrubLeft,32,25,FLinearColor::White);
    const bool Fog = State.Preset==EOpenCloudsPreset::CoastalFog || Weather->Forecast.Liquid.bSurfaceFog;
    const double MOR = State.LiquidOpticalRangeMetres;
    const FString Range = MOR<=0 ? TEXT("Locally clear") : MOR>10000 ? TEXT("Local >10 km") :
        FString::Printf(TEXT("Local %.0f m"),MOR);
    if (bAirfield)
    {
        Weather->SampleLiquidPaths(Camera->GetActorLocation(),RunwayTargets,RunwayBeams);
        Text(Range,465,32,20,FLinearColor::White);
        Text(TEXT("Direct light"),625,32,19,Muted);
        for (int32 I=0; I<RunwayBeams.Num(); ++I)
        {
            const auto& Beam = RunwayBeams[I];
            const double Percent = Beam.DirectTransmission*100;
            const FString Value = !Beam.bValid ? TEXT("N/A") : Percent<0.1 ? TEXT("<0.1%") :
                FString::Printf(TEXT("%.1f%%"),Percent);
            const double X = 748+I*146;
            Text(FString::Printf(TEXT("%.0f m"),Beam.DistanceMetres),X,32,19,Muted);
            Text(Value,X+65,32,19,Accent);
        }
    }
    else if (bFlight || Fog || State.Preset==EOpenCloudsPreset::MarineLayer)
    {
        const bool Textured = State.Preset==EOpenCloudsPreset::MarineLayer && Weather->Forecast.Liquid.Relief>0;
        Text(FString::Printf(TEXT("%02d:%02d    %.0f m %s    %s   %.3f g/m3    %s"),
            Minutes/60,Minutes%60,Camera->GetActorLocation().Z*.01,HeldAltitude>=0?TEXT("HOLD"):TEXT("ALT"),
            Textured?TEXT("Flat profile"):TEXT("Liquid"),State.LiquidGramsPerCubicMetre,*Range),500,32,20,Muted);
    }
    else
        Text(FString::Printf(TEXT("%02d:%02d       %.1f - %.1f km       %.1f mm/h"),
            Minutes/60,Minutes%60,State.CloudBaseKm,State.CloudTopKm,State.RainMmPerHour),548,32,21,Muted);
    const double Duration = bFlight ? CloudLab::LapSeconds : Weather->Forecast.StormSeconds;
    const double Fraction = bFlight ? FMath::Fmod(Weather->WeatherSeconds,Duration)/Duration :
        FMath::Clamp(Weather->WeatherSeconds/Duration,0.,1.);
    const int32 Elapsed = int32(Fraction*Duration);
    Text(FString::Printf(TEXT("%s     %02d:%02d / %02d:%02d     Drag to seek"),
        Weather->bPaused ? TEXT("Paused") : (bFlight ? TEXT("3x") : TEXT("14x")),
        Elapsed/60,Elapsed%60,int32(Duration)/60,int32(Duration)%60),1190,32,19,Accent);
    Rect(ScrubLeft,60,ScrubRight-ScrubLeft,5,FLinearColor(FColor(49,76,95)));
    Rect(ScrubLeft,60,(ScrubRight-ScrubLeft)*Fraction,5,Accent);
    Rect(ScrubLeft+(ScrubRight-ScrubLeft)*Fraction-6,52,12,21,FLinearColor::White);
    const TCHAR* Labels[] = {TEXT("Previous"),TEXT("Next"),TEXT("Rain"),
        bFlight?TEXT("Billows"):bAirfield?TEXT("Pallas"):bHighView?TEXT("Valley"):TEXT("Tower"),
        TEXT("Light"),TEXT("Day cycle"),Weather->bPaused?TEXT("Play"):TEXT("Pause"),
        bFlight ? TEXT("Wing") : bAirfield ? TEXT("Fog bank") : TEXT("Shelter"),bFlight ? TEXT("Land") : TEXT("Flight"),TEXT("Fog"),TEXT("Hide")};
    for (int32 I=0; I<CloudButtons; ++I)
    {
        const bool Active = (I==2 && State.RainMmPerHour>0) || (I==3 && (bFlight ? Weather->Forecast.Liquid.Relief>0 : Pallas || bHighView)) ||
            (I==5 && Weather->Forecast.DaySeconds>0) || (I==6 && Weather->bPaused) ||
            (I==7 && (bFlight ? bWing : bAirfield ? Weather->Forecast.Liquid.FogBankRadiusMetres>0 :
                      Weather->ObserverExposure==0)) || (I==8 && bFlight) || (I==9 && Fog);
        const double Start = Margin+I*ButtonStep;
        Rect(Start,ButtonY,ButtonStep-10,ButtonHeight,Active ? Accent :
             FLinearColor(Hover==I ? FColor(53,88,115) : FColor(28,51,70)));
        Text(Labels[I],Start+(ButtonStep-10)*0.5,ButtonY+24,20,Active ? Dark : FLinearColor::White,true);
    }
}
