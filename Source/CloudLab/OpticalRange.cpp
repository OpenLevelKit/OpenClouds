#include "CloudLabMode.h"

#if WITH_EDITOR
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

namespace
{
using Preset = EOpenCloudsPreset;
struct FOpticalTest
{
    const TCHAR* Name;
    Preset Type;
    double Height;
    bool bLight;
    double Phase = 2;
    bool bBank = false;
    bool bDistant = false;
    bool bSun = false;
};

// Paired emissive targets in exactly the same pixels. Subtracting them removes
// in-scattered light, including the effect of changing the sky illumination.
const FOpticalTest Cases[] =
{
    {TEXT("Clear0"),   Preset::Clear,        2,false},
    {TEXT("Clear1"),   Preset::Clear,        2,true},
    {TEXT("Fog0"),     Preset::CoastalFog,   2,false},
    {TEXT("Fog1"),     Preset::CoastalFog,   2,true},
    {TEXT("Above0"),   Preset::CoastalFog, 204,false},
    {TEXT("Above1"),   Preset::CoastalFog, 204,true},
    {TEXT("Marine0"),  Preset::MarineLayer,390,false},
    {TEXT("Marine1"),  Preset::MarineLayer,390,true},
    {TEXT("Bank0"),    Preset::CoastalFog,   2,false,2,true},
    {TEXT("Bank1"),    Preset::CoastalFog,   2,true,2,true},
    {TEXT("Slant0"),   Preset::CoastalFog,  88,false,2,true},
    {TEXT("Slant1"),   Preset::CoastalFog,  88,true,2,true},
    {TEXT("Long0"),    Preset::Clear,       1996,false,2,false,true},
    {TEXT("Long1"),    Preset::Clear,       1996,true,2,false,true},
    {TEXT("Shelf0"),   Preset::CoastalFog,  1996,false,2,false,true},
    {TEXT("Shelf1"),   Preset::CoastalFog,  1996,true,2,false,true},
    {TEXT("Sun"),      Preset::Clear,        2,false,2,false,false,true}
};

const FOpticalTest ProjectionCases[] =
{
    {TEXT("Cap0"),Preset::MarineLayer,1699.8,false,2,false,true},
    {TEXT("Cap1"),Preset::MarineLayer,1699.8,true,2,false,true}
};

const FOpticalTest VolumeCases[] =
{
    {TEXT("Isotropic"),Preset::MarineLayer, 60,false,0},
    {TEXT("Positive"), Preset::MarineLayer, 60,false,0.85},
    {TEXT("Negative"), Preset::MarineLayer, 60,false,-0.85}
};

void Targets(ACameraActor* Camera, bool bLit, bool bVisible, bool bDistant)
{
    auto* Mesh = Camera->FindComponentByClass<UProceduralMeshComponent>();
    if (!Mesh)
    {
        Mesh = NewObject<UProceduralMeshComponent>(Camera);
        Mesh->SetupAttachment(Camera->GetCameraComponent());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCastShadow(false);
        Mesh->RegisterComponent();
        Mesh->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/CloudLab/M_Airframe.M_Airframe")));
    }
    Mesh->SetVisibility(bVisible);
    if (!bVisible) return;
    const double NearRanges[] = {2,12,36,75,160,336.36292,670};
    const double FarRanges[] = {2500,4000,7000,10000,14000,20000,30000};
    static_assert(UE_ARRAY_COUNT(NearRanges)==UE_ARRAY_COUNT(FarRanges));
    const auto& Ranges = bDistant ? FarRanges : NearRanges;
    const double Tan = FMath::Tan(FMath::DegreesToRadians(0.5*Camera->GetCameraComponent()->FieldOfView));
    TArray<FVector> P, N;
    TArray<int32> I;
    TArray<FColor> C;
    for (int32 K=0; K<UE_ARRAY_COUNT(Ranges); ++K)
    {
        const double Slope = (K-3)*0.28*Tan;
        const double X = Ranges[K]*100/FMath::Sqrt(1+Slope*Slope);
        const int32 A = P.Num();
        for (int32 J=0; J<4; ++J)
        {
            P.Emplace(X,X*(Slope+(J&1?1:-1)*0.105*Tan),X*(J&2?1:-1)*0.095*Tan);
            N.Add(-FVector::ForwardVector);
            C.Add(bLit ? FColor(104,104,104) : FColor::Black);
        }
        I.Append({A,A+1,A+2,A+1,A+3,A+2});
    }
    Mesh->CreateMeshSection(0,P,I,N,{},C,{},false);
}
}

void ACloudLabMode::CaptureRange()
{
    constexpr int32 Hold = 85;
    const int32 Index = (Frame-1)/Hold;
    const TConstArrayView<FOpticalTest> Extra = Weather->UsesVolume()
        ? MakeConstArrayView(VolumeCases) : MakeConstArrayView(ProjectionCases);
    constexpr int32 Common = UE_ARRAY_COUNT(Cases);
    const int32 Count = Common+Extra.Num();
    if (Index >= Count)
    {
        if (Frame%Hold==8) FPlatformMisc::RequestExit(false);
        return;
    }
    const auto& Test = Index<Common ? Cases[Index] : Extra[Index-Common];
    if (Frame%Hold==1)
    {
        const bool bPhase = Test.Phase<=1;
        FOpenCloudsForecast Forecast;
        Forecast.Preset = Test.Type;
        Forecast.Liquid.Relief = 0;
        if (bPhase) Forecast.Liquid.PathGramsPerSquareMetre = 5;
        if (Test.bBank) Forecast.Liquid.FogBankRadiusMetres = 120;
        // A telephoto camera resolves the sky immediately around the
        // horizon. Use the far panels for shallow, long optical paths.
        Camera->GetCameraComponent()->SetFieldOfView(Test.bDistant ? 1.5f : Test.bSun ? 4.f : 82.f);
        if (Test.bDistant)
        {
            // Moonlight keeps forward scatter and the bright target in range.
            Forecast.StartHour = 0;
            Forecast.Liquid.FogDepthMetres = 2000;
            Forecast.Liquid.FogGramsPerCubicMetre = 0.5;
            Forecast.Liquid.FogRadiusMicrons = 3;
            Forecast.Liquid.BaseMetres = 200;
            Forecast.Liquid.DepthMetres = 1500;
            Forecast.Liquid.PathGramsPerSquareMetre = 600;
            Forecast.Liquid.EffectiveRadiusMicrons = 3;
        }
        const bool bSlant = Test.bBank && Test.Height>2;
        Camera->SetActorLocationAndRotation(FVector(0,0,Test.Height*100),FRotator(bSlant?-22.:0.,0,0));
        if (!Weather->SetForecast(Forecast,0)) UE_LOG(LogTemp,Fatal,TEXT("Invalid optical test."));
        Targets(Camera,Test.bLight,!bPhase && !Test.bSun,Test.bDistant);
        // Four stops down, the glow around the disc is far below white.
        auto& Post = Camera->GetCameraComponent()->PostProcessSettings;
        Post.bOverride_AutoExposureMethod = Post.bOverride_AutoExposureBias =
            Post.bOverride_AutoExposureApplyPhysicalCameraExposure = Test.bSun;
        Post.AutoExposureMethod = AEM_Manual;
        Post.AutoExposureApplyPhysicalCameraExposure = false;
        Post.AutoExposureBias = -4;
        if (Test.bSun) Camera->SetActorRotation(Weather->SampleWeather(Camera->GetActorLocation()).SunDirection.Rotation());
        if (bPhase)
        {
            Camera->SetActorRotation(Weather->SampleWeather(Camera->GetActorLocation()).SunDirection.Rotation());
            auto* Material = CastChecked<UMaterialInstanceDynamic>(Weather->Clouds->GetMaterial());
            Material->SetVectorParameterValue(TEXT("Phase"),FLinearColor(Test.Phase,0,0,0));
            Material->SetVectorParameterValue(TEXT("Transport"),FLinearColor::Transparent);
            Weather->Sun->SetIntensity(0.22f);
        }
    }
    if (Frame%Hold==0)
        FScreenshotRequest::RequestScreenshot(Output/Test.Name+TEXT(".png"),false,false);
}
#endif
