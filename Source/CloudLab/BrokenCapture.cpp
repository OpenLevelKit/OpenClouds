#include "CloudLabMode.h"

#if WITH_EDITOR
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

namespace
{
FOpenCloudsForecast Deck(double Hour, double Cover)
{
    FOpenCloudsForecast Sky;
    Sky.Preset = EOpenCloudsPreset::Stratocumulus;
    Sky.StartHour = Hour;
    Sky.Broken.bEnabled = true;
    Sky.Broken.Cover = Cover;
    return Sky;
}

// Direct light on a 2 km gray plane, seen from below the cloud base.
constexpr int32 Side = 256;
constexpr double Height = 100000;
TArray<float> Photograph(USceneCaptureComponent2D* Meter)
{
    Meter->CaptureScene();
    TArray<FLinearColor> Pixels;
    TArray<float> Light;
    if (Meter->TextureTarget->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Pixels))
        for (const auto& C : Pixels) Light.Add(0.2126f*C.R+0.7152f*C.G+0.0722f*C.B);
    return Light;
}
}

namespace
{
// Opacity of the deck along camera rays, for the checker to compare with the
// picture of it. 192 by 108 from the top left.
void SaveExpected(const AOpenCloudSky& Sky, const UCameraComponent& Lens, const FString& File)
{
    OpenClouds::Frame F;
    if (!OpenClouds::Evaluate(Sky.Forecast.Settings(Sky.WeatherSeconds),Sky.WeatherSeconds,F)) return;
    const FVector Eye = (Lens.GetComponentLocation()-Sky.GetActorLocation())*.01;
    const double Wide = FMath::Tan(FMath::DegreesToRadians(Lens.FieldOfView*.5));
    constexpr int32 W = 192, H = 108;
    TArray<float> Map;
    for (int32 Y=0; Y<H; ++Y)
        for (int32 X=0; X<W; ++X)
        {
            const FVector D = Lens.GetComponentQuat().RotateVector(FVector(1,Wide*(2*(X+.5)/W-1),
                -Wide*H/W*(2*(Y+.5)/H-1)).GetSafeNormal());
            Map.Add(D.Z<.12 ? -1.f : float(1-FMath::Exp(-F.broken.SlantDepth(Eye.X,Eye.Y,Eye.Z,D.X,D.Y,D.Z))));
        }
    FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(Map.GetData()),
        Map.Num()*sizeof(float)),*File);
}

// Light that shade removes from the haze, against the forecast integrated along
// each ray. One unknown scale, the strength of the sun, is fitted per case.
void CheckShafts(AOpenCloudSky& Sky, USceneCaptureComponent2D& Meter, int32 Index, int32 Step)
{
    struct FCase { double Hour, Seconds, Turn; };
    static const FCase Cases[] = {{15.5,0,0},{15.5,0,0},{15.5,900,35},{17,300,-30}};
    static TArray<float> Open;
    const auto& Test = Cases[Index];
    if (Step==1 || Step==8)
    {
        Sky.bCloudShadows = Step==8;
        auto Input = Deck(Test.Hour,.6);
        Input.Broken.HazeRangeMetres = 20000;
        if (!Sky.SetForecast(Input,Test.Seconds)) UE_LOG(LogTemp,Fatal,TEXT("Invalid shaft test."));
        Sky.RefreshSky();
    }
    OpenClouds::Frame F;
    if (!OpenClouds::Evaluate(Sky.Forecast.Settings(Sky.WeatherSeconds),Sky.WeatherSeconds,F)) return;
    const FVector ToSun(F.sun.x,F.sun.y,F.sun.z);
    const FRotator Aim(32,ToSun.Rotation().Yaw+Test.Turn,0);
    Meter.SetWorldLocationAndRotation(Sky.GetActorLocation()+FVector(0,0,7000),Aim);
    // Only the haze changes between the two photographs.
    Sky.Clouds->SetVisibility(false);
    Sky.SkyDome->SetVisibility(false);
    if (Step==7) Open = Photograph(&Meter);
    if (Step) return;
    const auto Lit = Photograph(&Meter);
    constexpr int32 Block = 8, Count = 64;
    const auto& B = F.broken;
    TArray<double> Seen, Expected;
    double Cross = 0, Own = 0;
    for (int32 Y=0; Y<Side && Lit.Num()==Side*Side && Open.Num()==Lit.Num(); Y+=Block)
        for (int32 X=0; X<Side; X+=Block)
        {
            const FVector D = Aim.RotateVector(FVector(1,2*(X+.5*Block)/Side-1,1-2*(Y+.5*Block)/Side).GetSafeNormal());
            if (D.Z<.25) continue;
            double Change = 0, Through = 0;
            for (int32 K=0; K<Block*Block; ++K)
            {
                const int32 I = (Y+K/Block)*Side+X+K%Block;
                Change += (Open[I]-Lit[I])/(Block*Block);
            }
            const double Opacity = 1-FMath::Exp(-B.haze*(B.base-70)/D.Z);
            for (int32 K=0; K<Count; ++K)
            {
                const FVector P = FVector(0,0,70)-D*(FMath::Loge(1-Opacity*(K+.5)/Count)/B.haze);
                Through += B.SunTransmission(P.X,P.Y,P.Z,ToSun.X,ToSun.Y,ToSun.Z)/Count;
            }
            const double Model = Opacity*(1-Through)*FMath::Pow(1.4225-1.3*(D|ToSun),-1.5);
            Seen.Add(Change); Expected.Add(Model);
            Cross += Change*Model; Own += Model*Model;
        }
    const double Scale = Cross/FMath::Max(1.e-12,Own);
    double Error = 0, Power = 0, Spread = 0;
    for (int32 I=0; I<Seen.Num(); ++I)
    {
        Error += FMath::Square(Seen[I]-Scale*Expected[I]);
        Power += FMath::Square(Scale*Expected[I]);
    }
    // The same prediction reversed left to right would be a very poor fit.
    const int32 Row = Side/Block;
    for (int32 I=0; I+Row<=Seen.Num(); I+=Row)
        for (int32 K=0; K<Row; ++K) Spread += FMath::Square(Seen[I+K]-Scale*Expected[I+Row-1-K]);
    if (Index) UE_LOG(LogTemp,Display,TEXT("ShaftCheck %d blocks %d scale %.5f error %.4f reversed %.4f"),Index-1,Seen.Num(),
        Scale,FMath::Sqrt(Error/FMath::Max(1.e-12,Power)),FMath::Sqrt(Spread/FMath::Max(1.e-12,Power)));
}
}

// Compare each pixel with the pure forecast query at the same place and time.
void ACloudLabMode::CaptureBeams()
{
    struct FCase { double Hour, Cover, Seconds, Base; };
    constexpr int32 Warm = 2; // These only load the shaders and textures.
    static const FCase Cases[] = {{15.5,.6,30,1200},{15.5,.6,40,1200},{15.5,.6,0,1200},{15.5,.6,960,1200},
        {15.5,.6,86400,1200},{12,.6,0,1200},{17.4,.6,1500,1200},{15.5,.3,1800,1200},{15.5,.85,1200,1200},{14,.6,3000,3500}};
    constexpr int32 Hold = 15;
    static TArray<float> Clear, Dark;
    const int32 Index = (Frame-1)/Hold;
    if (Index>=UE_ARRAY_COUNT(Cases))
    {
        constexpr int32 Shafts = 4;
        const int32 Next = Index-UE_ARRAY_COUNT(Cases);
        if (Next>=Shafts) { FPlatformMisc::RequestExit(false); return; }
        Weather->Air->SetVisibility(true);
        Weather->Sun->SetAtmosphereSunLight(Weather->UsesVolume());
        CheckShafts(*Weather,*Camera->FindComponentByClass<USceneCaptureComponent2D>(),Next,Frame%Hold);
        return;
    }
    if (Frame==1)
    {
        Camera->SetActorLocationAndRotation(FVector(0,0,Height),FRotator(-90,0,0));
        auto* Card = NewObject<UStaticMeshComponent>(Camera);
        Card->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")));
        Card->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Diagnostics/M_GrayCard.M_GrayCard")));
        Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Card->SetCastShadow(false);
        Card->SetWorldScale3D(FVector(6000,6000,1));
        Card->RegisterComponent();
        auto* Eye = NewObject<USceneCaptureComponent2D>(Camera);
        Eye->SetupAttachment(Camera->GetCameraComponent());
        Eye->bCaptureEveryFrame = Eye->bCaptureOnMovement = false;
        Eye->FOVAngle = 90;
        Eye->CaptureSource = SCS_SceneColorHDR;
        Eye->ShowFlags.SetAmbientOcclusion(false);
        Eye->ShowFlags.SetSkyLighting(false);
        Eye->ShowFlags.SetAntiAliasing(false);
        Eye->TextureTarget = NewObject<UTextureRenderTarget2D>(Eye);
        Eye->TextureTarget->RenderTargetFormat = RTF_RGBA16f;
        Eye->TextureTarget->InitAutoFormat(Side,Side);
        Eye->RegisterComponent();
    }
    const auto& Test = Cases[Index];
    const int32 Step = Frame%Hold;
    if (Step==1 || Step==9)
    {
        Weather->bCloudShadows = Step==9;
        auto Sky = Deck(Test.Hour,Test.Cover);
        Sky.Broken.BaseMetres = Test.Base;
        Sky.Broken.HazeRangeMetres = 0;
        if (!Weather->SetForecast(Sky,Test.Seconds)) UE_LOG(LogTemp,Fatal,TEXT("Invalid beam test."));
        Weather->RefreshSky();
        Weather->Air->SetVisibility(false);
        Weather->Sun->SetAtmosphereSunLight(false);
    }
    auto* Meter = Camera->FindComponentByClass<USceneCaptureComponent2D>();
    if (Step==5)
    {
        Clear = Photograph(Meter);
        Weather->Sun->SetVisibility(false);
    }
    if (Step==8)
    {
        // What remains without the sun is not part of the direct beam.
        Dark = Photograph(Meter);
        Weather->Sun->SetVisibility(true);
    }
    if (Step==0)
    {
        const auto Lit = Photograph(Meter);
        double Seen = 0, Expected = 0, Square = 0, Shaded = 0, Same = 0;
        TArray<double> Errors;
        TArray<float> Raw;
        for (int32 Y=0; Y<Side && Lit.Num()==Side*Side && Clear.Num()==Lit.Num() && Dark.Num()==Lit.Num(); ++Y)
            for (int32 X=0; X<Side; ++X)
            {
                const FVector P(Height*(1-2*(Y+.5)/Side),Height*(2*(X+.5)/Side-1),0);
                const int32 I = Y*Side+X;
                const double Beam = Clear[I]-Dark[I];
                const double A = Beam>1e-6 ? (Lit[I]-Dark[I])/Beam : -1;
                const double B = Weather->SampleWeather(P).CloudSunTransmission;
                Seen += A; Expected += B; Square += (A-B)*(A-B);
                Shaded += B<.5; Same += (A<.5)==(B<.5);
                Errors.Add(FMath::Abs(A-B));
                Raw.Add(float(A)); Raw.Add(float(B));
            }
        Errors.Sort();
        const double N = FMath::Max(1,Errors.Num());
        FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(Raw.GetData()),
            Raw.Num()*sizeof(float)),*(Output/FString::Printf(TEXT("Beam%d.raw"),Index)));
        if (Index>=Warm) UE_LOG(LogTemp,Display,TEXT("BeamCheck %d %.2f %.2f %.0f %.0f pixels %d rendered %.5f query %.5f rms %.5f p99 %.5f shaded %.4f same %.5f"),
            Index-Warm,Test.Hour,Test.Cover,Test.Seconds,Test.Base,Errors.Num(),Seen/N,Expected/N,FMath::Sqrt(Square/N),
            Errors.Num() ? Errors[int32(N*.99)] : -1.,Shaded/N,Same/N);
    }
}

void ACloudLabMode::CaptureBroken()
{
    struct FView { const TCHAR* Name; double Hour, Seconds, Cover; FVector Place; double Pitch, Yaw; bool bShade = true; double Haze = 50000; };
    static const FView Views[] = {
        {TEXT("Toward"),15.5,0,.6,{0,0,7000},17,-119},
        {TEXT("TowardOpen"),15.5,0,.6,{0,0,7000},17,-119,false},
        {TEXT("Across"),15.5,0,.6,{0,0,7000},8,-60},
        {TEXT("Away"),15.5,0,.6,{0,0,7000},8,61},
        {TEXT("Ridge"),15.5,0,.6,{0,0,90000},-14,-119},
        {TEXT("RidgeLater"),15.5,60,.6,{0,0,90000},-14,-119},
        {TEXT("RidgeOpen"),15.5,60,.6,{0,0,90000},-14,-119,false},
        {TEXT("LowSun"),17.4,0,.6,{0,0,7000},8,-90},
        {TEXT("Sparse"),15.5,0,.3,{0,0,7000},17,-119},
        {TEXT("Above"),15.5,0,.6,{0,0,260000},-12,-119},
        {TEXT("Zenith"),15.5,0,.6,{0,0,7000},80,-119,true,0}};
    constexpr int32 Hold = 51;
    const int32 Index = (Frame-1)/Hold;
    if (Index>=UE_ARRAY_COUNT(Views))
    {
        if (Frame%Hold==8) FPlatformMisc::RequestExit(false);
        return;
    }
    const auto& View = Views[Index];
    if (Frame%Hold==1)
    {
        bOverlay = false;
        Camera->SetActorLocationAndRotation(View.Place,FRotator(View.Pitch,View.Yaw,0));
        const bool Changed = Weather->bCloudShadows!=View.bShade;
        Weather->bCloudShadows = View.bShade;
        auto Sky = Deck(View.Hour,View.Cover);
        Sky.Broken.HazeRangeMetres = View.Haze;
        if (!Weather->SetForecast(Sky,View.Seconds)) UE_LOG(LogTemp,Fatal,TEXT("Invalid test sky."));
        if (Changed) Weather->RefreshSky();
    }
    if (Frame%Hold==0)
    {
        if (Index==10) SaveExpected(*Weather,*Camera->GetCameraComponent(),Output/View.Name+TEXT(".expected"));
        UE_LOG(LogTemp,Display,TEXT("BrokenView %s ready %d"),View.Name,int32(Weather->IsWeatherReady()));
        FScreenshotRequest::RequestScreenshot(Output/View.Name+TEXT(".png"),false,false);
    }
}
#endif
