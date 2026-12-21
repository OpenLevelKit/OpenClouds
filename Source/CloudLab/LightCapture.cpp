#include "CloudLabMode.h"

#if WITH_EDITOR
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInterface.h"
#include "UnrealClient.h"
#include "Misc/FileHelper.h"

namespace
{
struct FReading
{
    const TCHAR* Name;
    double Hour;
    double Tau = 0;
    bool bBare = false;
    double Radius = 9.2;
    bool IsGrid() const { return !Name; }
    int32 Mode = 0;
    double Base = 193;
    double Depth = 377;
};

// A bounded batch of local retrievals. Only the geometric and optical
// inputs reach the renderer. Keep the independent meter observations out.
bool AppendColumn(const FString& Line, TArray<FReading>& Grid)
{
    TArray<FString> Fields;
    if (Line.ParseIntoArrayWS(Fields)!=5) return false;
    double Values[5];
    for (int32 I=0; I<5; ++I)
        if (!Fields[I].IsNumeric() || !LexTryParseString(Values[I],*Fields[I]) || !FMath::IsFinite(Values[I]))
            return false;

    const auto [Hour,Base,Depth,Path,Radius] = Values;
    if (!(Hour>=12 && Hour<=18 && Path>0 && OpenClouds::LiquidSettings{Base,Depth,Path,Radius}.Valid()))
        return false;
    Grid.Add({nullptr,Hour});
    for (int32 Mode=0; Mode<=1; ++Mode)
        Grid.Add({nullptr,Hour,1.5*Path/Radius,false,Radius,Mode,Base,Depth});
    return true;
}

// Equator on day 81 puts the noon sun directly over a horizontal card.
TArray<FReading> Stations(const FString& Folder)
{
    if (FParse::Param(FCommandLine::Get(),TEXT("CloudColumns")))
    {
        const FString Path = Folder/TEXT("columns.txt");
        TArray<FString> Lines;
        TArray<FReading> Grid;
        if (IFileManager::Get().FileSize(*Path)<=32768 &&
            FFileHelper::LoadFileToStringArray(Lines,*Path) && !Lines.IsEmpty() && Lines.Num()<=128)
        {
            for (const auto& Line : Lines)
                if (!AppendColumn(Line,Grid))
                {
                    UE_LOG(LogTemp,Error,TEXT("Invalid meter column."));
                    return {};
                }
            return Grid;
        }
        UE_LOG(LogTemp,Error,TEXT("Expected 1 to 128 meter columns."));
        return {};
    }

    if (!FParse::Param(FCommandLine::Get(),TEXT("CloudSweep")))
        return {
            {TEXT("BareSun"),12,0,true}, {TEXT("BareMoon"),0,0,true},
            {TEXT("Zenith"),12}, {TEXT("High"),14}, {TEXT("Mid"),16}, {TEXT("Low"),17.5},
            {TEXT("Deck"),12,1.5*85.5/9.2}, {TEXT("Moon"),0}, {TEXT("Repeat"),12}
        };

    // Different solar angles, radii and thicknesses for checking the result.
    const bool Holdout = FParse::Param(FCommandLine::Get(),TEXT("CloudHoldout"));
    const TArray<double> Hours = Holdout ? TArray<double>{13,15,17} : TArray<double>{12,14,16,17.5};
    const TArray<double> Radii = Holdout ? TArray<double>{4.5,12.,22.5} : TArray<double>{9.2};
    const TArray<double> Depths = Holdout ? TArray<double>{.6,2,5,10,20,35} : TArray<double>{.3,1,3,7,14,28};
    TArray<FReading> Grid;
    for (double Hour : Hours)
    {
        Grid.Add({nullptr,Hour});
        for (double Radius : Radii)
            for (double Tau : Depths)
                for (int32 Mode=0; Mode<(Holdout?2:3); ++Mode)
                    Grid.Add({nullptr,Hour,Tau,false,Radius,Mode});
    }
    return Grid;
}

// Test only. Mode 0 uses the active renderer. Mode 1 restores the original
// lower-face fill. Mode 2 adds one Lambertian unit of downward diffuse flux
// to that baseline, to measure the transfer through the capture pipeline.
void ReferenceFill(AOpenCloudSky* Weather, const FReading& Test)
{
    const auto State = Weather->SampleWeather(Weather->GetActorLocation());
    const double Mu = State.SunDirection.Z;
    const double Scale = Weather->EmissionScale(Mu)*std::sqrt(Mu);
    const double Unit = Test.Mode == 2 ? 120000*Mu/(UE_DOUBLE_PI*0.115*Scale) : 0;
    auto* Material = CastChecked<UMaterialInstanceDynamic>(Weather->Clouds->GetMaterial());
    Material->SetVectorParameterValue(TEXT("Transport"),
        FLinearColor(State.ColumnReflected,State.ColumnDiffuse*(1+Unit),Scale,State.Twilight));
}

USceneCaptureComponent2D* MakeMeter(ACameraActor* Camera)
{
    Camera->SetActorLocationAndRotation(FVector(0,0,320),FRotator(-90,0,0));
    auto* Card = NewObject<UStaticMeshComponent>(Camera);
    Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Card->SetCastShadow(false);
    Card->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")));
    Card->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Diagnostics/M_GrayCard.M_GrayCard")));
    Card->SetWorldLocation(FVector(0,0,200));
    Card->SetWorldScale3D(FVector(5));
    Card->RegisterComponent();

    auto* Meter = NewObject<USceneCaptureComponent2D>(Camera);
    Meter->SetupAttachment(Camera->GetCameraComponent());
    Meter->bCaptureEveryFrame = false;
    Meter->bCaptureOnMovement = false;
    Meter->CaptureSource = SCS_SceneColorHDR;
    Meter->ShowFlags.SetAmbientOcclusion(false);
    Meter->ShowFlags.SetScreenSpaceAO(false);
    Meter->TextureTarget = NewObject<UTextureRenderTarget2D>(Meter);
    Meter->TextureTarget->RenderTargetFormat = RTF_RGBA16f;
    Meter->TextureTarget->InitAutoFormat(64,64);
    Meter->RegisterComponent();
    return Meter;
}

// A one-shot readback for an editor test. No readback in plugin or game.
double Measure(USceneCaptureComponent2D* Meter, bool Sky)
{
    Meter->ShowFlags.SetSkyLighting(Sky);
    Meter->CaptureScene();
    auto* Target = Meter->TextureTarget->GameThread_GetRenderTargetResource();
    TArray<FLinearColor> Pixels;
    if (!Target->ReadLinearColorPixels(Pixels) || Pixels.Num()!=4096) return -1;
    double Luminance = 0;
    for (int32 Y=24; Y<40; ++Y)
        for (int32 X=24; X<40; ++X)
        {
            const FLinearColor& C = Pixels[Y*64+X];
            Luminance += 0.2126*C.R+0.7152*C.G+0.0722*C.B;
        }
    return Luminance/256;
}
}

void ACloudLabMode::CaptureLight()
{
    static const TArray<FReading> Samples = Stations(Output);
    constexpr int32 Hold = 95;
    const int32 Index = (Frame-1)/Hold;
    if (Index>=Samples.Num())
    {
        if (Frame%Hold==6) FPlatformMisc::RequestExit(false);
        return;
    }
    const auto& Test = Samples[Index];
    if (Frame==1)
    {
        if (!Weather->UsesEarthLighting()) UE_LOG(LogTemp,Fatal,TEXT("Meter requires native Earth lighting."));
        MakeMeter(Camera);
    }
    if (Frame%Hold==1)
    {
        Weather->Air->SetVisibility(!Test.bBare);
        Weather->Sun->SetAtmosphereSunLight(!Test.bBare);
        Weather->Moon->SetAtmosphereSunLight(!Test.bBare);
        FOpenCloudsForecast Sky;
        Sky.Preset = Test.Tau>0 ? EOpenCloudsPreset::MarineLayer : EOpenCloudsPreset::Clear;
        Sky.Liquid.Relief = 0;
        Sky.Liquid.BaseMetres = Test.Base;
        Sky.Liquid.DepthMetres = Test.Depth;
        Sky.Liquid.EffectiveRadiusMicrons = Test.Radius;
        Sky.Liquid.PathGramsPerSquareMetre = Test.Tau*Test.Radius/1.5;
        Sky.StartHour = Test.Hour;
        Sky.DayOfYear = 81;
        Sky.Latitude = 0;
        if (!Weather->SetForecast(Sky)) UE_LOG(LogTemp,Fatal,TEXT("Invalid light test."));
        if (Test.Mode>0) ReferenceFill(Weather,Test);
    }
    if (Frame%Hold==0)
    {
        auto* Meter = Camera->FindComponentByClass<USceneCaptureComponent2D>();
        const double Beam = Measure(Meter,false);
        const double Total = Measure(Meter,true);
        if (Test.IsGrid())
        {
            const auto State = Weather->SampleWeather(Weather->GetActorLocation());
            UE_LOG(LogTemp,Display,TEXT("LightGrid %.9f %.9f %.9f %d %.7f %.7f %.7f %.7f %.9f %.9f"),
                   Test.Hour,Test.Radius,Test.Tau,Test.Mode,Beam,Total,State.ColumnDirect,State.ColumnDiffuse,
                   Test.Base,Test.Depth);
            return;
        }
        // How much source illuminance does this atmosphere need for one lux on
        // a normal receiver? The reciprocal predicts direct clear-air transmission.
        const FVector Direction = Weather->SampleWeather(Camera->GetActorLocation()).SunDirection;
        const double Source = Test.bBare ? 1.0 : Weather->Air->GetAtmosphericLightToMatchIlluminanceOnGround(
            Test.Hour == 0 ? -Direction : Direction,1.f);
        UE_LOG(LogTemp,Display,TEXT("LightSample %s %.7f %.7f %.7f"),Test.Name,Beam,Total,Source);
    }
}
#endif
