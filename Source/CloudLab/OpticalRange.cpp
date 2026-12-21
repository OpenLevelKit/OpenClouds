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
    {TEXT("Isotropic"),Preset::MarineLayer, 60,false,0},
    {TEXT("Positive"), Preset::MarineLayer, 60,false,0.85},
    {TEXT("Negative"), Preset::MarineLayer, 60,false,-0.85}
};

void Targets(ACameraActor* Camera, bool bLit, bool bVisible)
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
    const double Ranges[] = {2,12,36,75,160,336.36292,670};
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
    const int32 Count = UE_ARRAY_COUNT(Cases)-(Weather->UsesVolume()?0:3);
    if (Index >= Count)
    {
        if (Frame%Hold==8) FPlatformMisc::RequestExit(false);
        return;
    }
    const auto& Test = Cases[Index];
    if (Frame%Hold==1)
    {
        const bool bPhase = Test.Phase<=1;
        FOpenCloudsForecast Forecast;
        Forecast.Preset = Test.Type;
        Forecast.Liquid.Relief = 0;
        if (bPhase) Forecast.Liquid.PathGramsPerSquareMetre = 5;
        if (Test.bBank) Forecast.Liquid.FogBankRadiusMetres = 120;
        const bool bSlant = Test.bBank && Test.Height>2;
        Camera->SetActorLocationAndRotation(FVector(0,0,Test.Height*100),FRotator(bSlant?-22.:0.,0,0));
        if (!Weather->SetForecast(Forecast,0)) UE_LOG(LogTemp,Fatal,TEXT("Invalid optical test."));
        Targets(Camera,Test.bLight,!bPhase);
        if (bPhase)
        {
            Camera->SetActorRotation(Weather->SampleWeather(Camera->GetActorLocation()).SunDirection.Rotation());
            auto* Material = CastChecked<UMaterialInstanceDynamic>(Weather->Clouds->GetMaterial());
            Material->SetVectorParameterValue(TEXT("Phase"),FLinearColor(Test.Phase,0,0));
            Material->SetVectorParameterValue(TEXT("Transport"),FLinearColor::Transparent);
            Weather->Sun->SetIntensity(0.22f);
        }
    }
    if (Frame%Hold==0)
        FScreenshotRequest::RequestScreenshot(Output/Test.Name+TEXT(".png"),false,false);
}
#endif
