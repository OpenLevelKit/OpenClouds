#include "CloudLabMode.h"

#include "Camera/CameraActor.h"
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
constexpr int32 CloudButtons = 9;
constexpr double ButtonStep = (ToolbarWidth-2*Margin+10)/CloudButtons;
constexpr double ButtonY = 90;
constexpr double ButtonHeight = 48;
const FKey Shortcuts[] = {EKeys::Left,EKeys::Right,EKeys::R,EKeys::B,EKeys::N,EKeys::T,EKeys::SpaceBar,
                          EKeys::E,EKeys::H};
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
    if (bHighView)
        Camera->SetActorLocationAndRotation(FVector(-1720000,-806000,294000),FRotator(10,25,0));
    else
    {
        const double Hour = Weather->SampleWeather(Weather->GetActorLocation()).SolarHour;
        const FRotator Aim = (Hour<5 || Hour>20) ? FRotator(22,-177,0) :
                               (Hour>17 ? FRotator(13,-72,0) : FRotator(17,-119,0));
        Camera->SetActorLocationAndRotation(FVector(0,0,7000),Aim);
    }
}

void ACloudLabMode::Select(EOpenCloudsPreset Type, double Seconds, double Hour, bool HighView)
{
    FOpenCloudsForecast Settings;
    Settings.Preset = Type;
    Settings.StartHour = Hour;
    Weather->SetForecast(Settings,Seconds);
    Weather->ObserverExposure = 1;
    Weather->bPaused = false;
    bHighView = HighView;
    AimCamera();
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
    if (!bOverlay && Press && X<172 && Y>=ButtonY) { Action = 8; bDragging = false; }
    if (!Held) bDragging = bScrubbing = false;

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
            if (!bHighView && F.Preset!=EOpenCloudsPreset::StormFront)
                Select(EOpenCloudsPreset::StormFront,F.StormSeconds*0.55,14,true);
            else { bHighView = !bHighView; AimCamera(); }
            break;
        case 4:
            F.DaySeconds = 0;
            F.StartHour = (Hour<5 || Hour>20) ? 15.5 : (Hour<17 ? 18.15 : 0);
            Weather->SetForecast(F,Weather->WeatherSeconds);
            bHighView = false;
            AimCamera();
            break;
        case 5:
            F.DaySeconds = F.DaySeconds>0 ? 0 : 1680;
            F.StartHour = F.DaySeconds>0 ?
                FMath::Fmod(24+Hour-FMath::Fmod(24*Weather->WeatherSeconds/F.DaySeconds,24.),24.) : Hour;
            Weather->SetForecast(F,Weather->WeatherSeconds);
            Weather->bPaused = false;
            break;
        case 6: Weather->bPaused = !Weather->bPaused; break;
        case 7: Weather->ObserverExposure = 1-Weather->ObserverExposure; break;
        case 8: bOverlay = !bOverlay; break;
        default: break;
    }
    if (Hit(EKeys::V)) Weather->SetRenderer(Weather->UsesVolume()?EOpenCloudsRenderer::Projection :
                                           EOpenCloudsRenderer::Volume,Weather->Quality);
    if (Hit(EKeys::Q)) Weather->SetRenderer(Weather->Renderer,EOpenCloudsQuality((int(Weather->Quality)+1)%3));
    const int32 Skip = Axis(EKeys::Up,EKeys::Down);
    if (Skip) Weather->Seek(FMath::Clamp(Weather->WeatherSeconds+Seconds*270*Skip,0.,F.StormSeconds));
    if (bScrubbing)
        Weather->Seek(FMath::Clamp((X-ScrubLeft)/(ScrubRight-ScrubLeft),0.,1.)*F.StormSeconds);
    FRotator Aim = Camera->GetActorRotation();
    const FVector2D Now(X,Y);
    const auto Delta = bDragging && !Press ? Now-Cursor : FVector2D::ZeroVector;
    Cursor = Now;
    Aim.Yaw += 42*Seconds*Axis(EKeys::D,EKeys::A)-0.11*Delta.X;
    Aim.Pitch = FMath::Clamp(Aim.Pitch+42*Seconds*Axis(EKeys::W,EKeys::S)+0.11*Delta.Y,-35.,89.);
    Camera->SetActorRotation(Aim);
}

void ACloudLabHUD::DrawHUD()
{
    Super::DrawHUD();
    if (Canvas)
        if (auto* Mode = GetWorld()->GetAuthGameMode<ACloudLabMode>()) Mode->Draw(*Canvas);
}

void ACloudLabMode::Draw(UCanvas& Canvas) const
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
    Text(UTF8_TO_TCHAR(Name),ScrubLeft,32,25,FLinearColor::White);
    Text(FString::Printf(TEXT("%02d:%02d       %.1f - %.1f km       %.1f mm/h"),
        Minutes/60,Minutes%60,State.CloudBaseKm,State.CloudTopKm,State.RainMmPerHour),548,32,21,Muted);
    const double Duration = Weather->Forecast.StormSeconds;
    const double Fraction = FMath::Clamp(Weather->WeatherSeconds/Duration,0.,1.);
    const int32 Elapsed = int32(Fraction*Duration);
    Text(FString::Printf(TEXT("%s     %02d:%02d / 30:00     Drag to seek"),
        Weather->bPaused ? TEXT("Paused") : TEXT("14x"),Elapsed/60,Elapsed%60),1190,32,19,Accent);
    Rect(ScrubLeft,60,ScrubRight-ScrubLeft,5,FLinearColor(FColor(49,76,95)));
    Rect(ScrubLeft,60,(ScrubRight-ScrubLeft)*Fraction,5,Accent);
    Rect(ScrubLeft+(ScrubRight-ScrubLeft)*Fraction-6,52,12,21,FLinearColor::White);
    const TCHAR* Labels[] = {TEXT("Previous"),TEXT("Next"),TEXT("Rain"),bHighView?TEXT("Valley"):TEXT("Tower"),
        TEXT("Light"),TEXT("Day cycle"),Weather->bPaused?TEXT("Play"):TEXT("Pause"),TEXT("Shelter"),TEXT("Hide")};
    for (int32 I=0; I<CloudButtons; ++I)
    {
        const bool Active = (I==2 && State.RainMmPerHour>0) || (I==3 && bHighView) ||
            (I==5 && Weather->Forecast.DaySeconds>0) || (I==6 && Weather->bPaused) ||
            (I==7 && Weather->ObserverExposure==0);
        const double Start = Margin+I*ButtonStep;
        Rect(Start,ButtonY,ButtonStep-10,ButtonHeight,Active ? Accent :
             FLinearColor(Hover==I ? FColor(53,88,115) : FColor(28,51,70)));
        Text(Labels[I],Start+(ButtonStep-10)*0.5,ButtonY+24,20,Active ? Dark : FLinearColor::White,true);
    }
}
