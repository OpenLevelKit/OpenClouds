#include "CloudLabMode.h"

#include "Camera/CameraActor.h"
#include "CloudRoute.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
// A tapered, cambered starboard wing. Local coordinates are centimetres.
// U is distance along the chord and V is the fraction of the half-span.
FVector Wing(double U, double V, int Side)
{
    const double Tip = FMath::SmoothStep(.88,1.04,V);
    const double Chord = 237-138*V-35*Tip;
    const double Sweep = 59+97*V+58*Tip;
    const double Arch = 0.6*(.2969*FMath::Sqrt(U)-U*(.126+U*(.3516-U*(.2843-.1036*U))));
    const double Z = Chord*(.076*U*(1-U)+Side*Arch-0.031*(U-.3)*(1-V));
    return {-Sweep-U*Chord,28+823*V-Z*Tip*0.82,-117+52*V+103*Tip+Z*(1-.48*Tip)};
}

struct WingMesh
{
    TArray<FVector> Positions, Normals;
    TArray<FColor> Paint;
    TArray<int32> Indices;

    void Vertex(double U,double V,int Side,FColor Coat,double Raise)
    {
        const FVector Along = Wing(U,V+.0001,Side)-Wing(U,V-.0001,Side);
        const FVector Across = Wing(FMath::Min(1.,U+.0001),V,Side)-Wing(FMath::Max(0.,U-.0001),V,Side);
        const FVector N = FVector::CrossProduct(Along,Across).GetSafeNormal()*Side;
        Positions.Add(Wing(U,V,Side)+N*Raise);
        Normals.Add(N);
        Paint.Add(Coat);
    }

    void Patch(double A,double B,double C,double D,FColor Coat,int Side=1,double Raise=0)
    {
        const int32 I = Positions.Num();
        Vertex(A,C,Side,Coat,Raise);
        Vertex(B,C,Side,Coat,Raise);
        Vertex(B,D,Side,Coat,Raise);
        Vertex(A,D,Side,Coat,Raise);
        if (Side>0) Indices.Append({I,I+1,I+2,I,I+2,I+3});
        else Indices.Append({I,I+2,I+1,I,I+3,I+2});
    }

    void Build()
    {
        constexpr double Chord[] = {0,.0009,.004,.01,.02,.04,.075,.12,.174,.177,.25,.33,.44,.57,.71,.719,
                                     .79,.87,.94,1};
        constexpr double Span[] = {0,.2,.201,.34,.341,.48,.481,.545,.547,.695,.696,.81,.821,.832,.858,.862,
                                   .87,.88,.895,.914,.93,.945,.956,.97,.985,1};
        const FColor PaintWhite(186,201,211,0), Joint(48,61,72,0), Gap(9,14,23,0);
        const FColor Flame(241,43,6,0), Ink(4,19,41,0);
        for (int Side : {-1,1})
        {
            for (int32 I=1; I<UE_ARRAY_COUNT(Span); ++I)
            {
                const double V = Span[I-1], End = Span[I];
                for (int32 J=1; J<UE_ARRAY_COUNT(Chord); ++J)
                {
                    const double U = Chord[J-1], Aft = Chord[J];
                    const bool Flap = U>=.719 && V<.858;
                    const bool Break = (V==.545 || V==.858) && U>=.71;
                    FColor Colour = Flap ? FColor(142,162,177,0) : PaintWhite;
                    if (U<.174) Colour = FColor(125,152,174,0);
                    if (V==.81 || V==.832 || V>=.914) Colour = Flame;
                    if ((V>=.87 && V<.914) || V>=.985) Colour = Ink;
                    if ((End-V<.003 && !Flap) || U==.174) Colour = Joint;
                    if (Break || (U==.71 && V<.858)) Colour = Gap;
                    if (V>=.93 && V<.97 && U<.12) Colour = FColor(34,255,117);
                    Patch(U,Aft,V,End,Colour,Side);
                }
            }
        }
        // Access plates and fasteners are opaque geometry. A close detail that
        // should remain sharp when the mountains disappear into the cloud.
        for (double V : {.248,.388,.595})
        {
            Patch(.407,.552,V,V+.022,Joint,1,.18);
            Patch(.413,.546,V+.001,V+.021,PaintWhite,1,.22);
            Patch(.458,.50,V+.017,V+.020,Gap,1,.27);
        }
        for (int J=0; J<54; ++J)
        {
            const double V = .139+.011*J;
            Patch(.184,.191,V,V+.00125,Joint,1,.14);
            Patch(.694,.701,V,V+.00125,Joint,1,.14);
        }
    }
};

AActor* BuildWing(UWorld* World)
{
    auto* Plane = World->SpawnActor<AActor>();
    auto* Mesh = NewObject<UProceduralMeshComponent>(Plane);
    Plane->SetRootComponent(Mesh);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetAffectDistanceFieldLighting(false);
    Mesh->RegisterComponent();
    WingMesh Wing;
    Wing.Build();
    Mesh->CreateMeshSection(0,Wing.Positions,Wing.Indices,Wing.Normals,{},Wing.Paint,{},false);
    auto* Material = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/CloudLab/M_Airframe.M_Airframe"));
    if (!Material) UE_LOG(LogTemp,Fatal,TEXT("Missing CloudLab wing material."));
    Mesh->SetMaterial(0,Material);
    return Plane;
}
}

void ACloudLabMode::FlightView()
{
    if (!Plane) Plane = BuildWing(GetWorld());
    Plane->SetActorHiddenInGame(!bWing);
    const auto P = CloudLab::Fly(Weather->WeatherSeconds,HeldAltitude);
    const FVector Eye = FVector(P.X,P.Y,P.Height)*100;
    const FQuat Attitude = FRotator(P.Climb,P.Heading,P.Bank).Quaternion();
    Plane->SetActorLocationAndRotation(Eye,Attitude);
    Camera->SetActorLocationAndRotation(Eye,Attitude*Look.Quaternion());
}
