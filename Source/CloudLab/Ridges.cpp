#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace CloudLab
{
namespace
{
double Height(FVector2D P)
{
    const double R = P.Size();
    const auto Band = [P](double Km) { return 1-FMath::Abs(FMath::PerlinNoise2D(P/Km)); };
    double Rise = FMath::SmoothStep(1.5,8.,R);
    Rise *= 1.0-FMath::SmoothStep(14.0,26.,R);
    const double Peak = 0.49*Band(4.0)+0.24*Band(1.7)+0.15*Band(0.9)+0.085*Band(0.33)+0.035*Band(0.15);
    const double Mountain = Rise*(1.61*FMath::Pow(Peak,3.4)-0.12)*(0.9+0.33*FMath::PerlinNoise2D(P/6.13));
    const double Hill = 0.09*FMath::PerlinNoise2D(P*1.4)+0.015*FMath::PerlinNoise2D(P*4.3);
    const double Foothills = FMath::SmoothStep(18.0,28.0,R)*(1.-FMath::SmoothStep(43.0,61.0,R));
    const double FarRidge = Foothills*(0.2+FMath::Pow(.67*Band(13.0)+.33*Band(4.1),4.)*1.75);
    return Mountain+Hill+FarRidge-0.032;
}
}

UMaterialInstanceDynamic* BuildRidges(UWorld* World)
{
    auto* Actor = World->SpawnActor<AActor>();
    auto* Mesh = NewObject<UProceduralMeshComponent>(Actor);
    Actor->SetRootComponent(Mesh);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->RegisterComponent();
    TArray<FVector> P, Normals;
    TArray<FVector2D> UV;
    TArray<int32> Indices;
    constexpr int32 Steps = 640;
    constexpr int32 Rows = 144;
    for (int32 V=0; V<=Rows; ++V)
    {
        const double Radius = V==Rows ? 160.0 : V<120 ?
            0.002+21.0*FMath::Pow(double(V)/120,1.26) :
            21.01+0.41*(V-120)+.061*FMath::Square(double(V-120));
        for (int32 U=0; U<Steps; ++U)
        {
            const double Angle = U*(2*UE_DOUBLE_PI/Steps);
            const FVector2D XY = Radius*FVector2D(FMath::Cos(Angle),FMath::Sin(Angle));
            const double Diff = FMath::Clamp(Radius*0.004,0.008,0.045);
            const FVector2D X(Diff,0), Y(0,Diff);
            P.Add(FVector(XY,Height(XY))*100000);
            UV.Add(XY);
            Normals.Add(FVector(Height(XY-X)-Height(XY+X),Height(XY-Y)-Height(XY+Y),2*Diff).GetSafeNormal());
            if (V==Rows) continue;
            const int32 A=V*Steps+U, B=V*Steps+(U+1)%Steps;
            Indices.Append({A,B,B+Steps,A,B+Steps,A+Steps});
        }
    }
    Mesh->CreateMeshSection(0,P,Indices,Normals,UV,{},{},false);
    return Mesh->CreateDynamicMaterialInstance(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/CloudLab/M_Ridge.M_Ridge")));
}
}
