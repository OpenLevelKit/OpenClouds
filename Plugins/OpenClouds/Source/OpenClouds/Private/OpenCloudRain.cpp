#include "OpenCloudSky.h"

#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

#include "OpenCloudParameters.h"

using OpenClouds::Private::Four;
using OpenClouds::Private::Wrap;

int32 AOpenCloudSky::GetStreakBudget() const
{
    if (Quality==EOpenCloudsQuality::Economy) return 1024;
    if (!bNative) return 2048;
    return Quality==EOpenCloudsQuality::High ? 8192 : 4096;
}

void AOpenCloudSky::BuildStreaks(UProceduralMeshComponent* Mesh)
{
    const int32 Count = GetStreakBudget();
    const auto* Section = Mesh->GetProcMeshSection(0);
    if (Section && Section->ProcVertexBuffer.Num()==Count*4) return;
    TArray<FVector> Points;
    TArray<int32> Indices;
    TArray<FVector2D> Tex;
    TArray<FColor> Seeds;
    Points.Reserve(4*Count);
    Tex.Reserve(4*Count);
    Indices.Reserve(6*Count);
    Seeds.Reserve(4*Count);
    FRandomStream Rng(40861);
    for (int32 I=0; I<Count; ++I)
    {
        const int32 Start = Points.Num();
        const uint32 Bits = Rng.GetUnsignedInt();
        const FColor Seed(uint8(Bits>>24),uint8(Bits>>16),uint8(Bits>>8),uint8(Bits));
        for (int32 J=0; J<4; ++J)
        {
            const double U = J&1, V = J>>1;
            Points.Emplace(U-0.5,0,V-0.5);
            Tex.Emplace(U,V);
            Seeds.Add(Seed);
        }
        Indices.Append({Start,Start+2,Start+1,Start+1,Start+2,Start+3});
    }
    Mesh->CreateMeshSection(0,Points,Indices,{},Tex,Seeds,{},false);
}

void AOpenCloudSky::ConfigureStreaks(UProceduralMeshComponent* Mesh)
{
    ConfigureSkyMesh(Mesh);
    Mesh->SetBoundsScale(4100);
    Mesh->SetAbsolute(false,true,true);
    Mesh->bVisibleInReflectionCaptures = false;
    Mesh->bVisibleInRealTimeSkyCaptures = false;
}

bool AOpenCloudSky::SetPlayerRainExposure(APlayerController* Player, double Exposure)
{
    if (!IsValid(Player) || Player->GetWorld()!=GetWorld() || !Player->IsLocalPlayerController() ||
        !(Exposure>=0 && Exposure<=1)) return false;
    for (auto It=PlayerExposure.CreateIterator(); It; ++It)
        if (!It.Key().IsValid()) It.RemoveCurrent();
    if (Exposure<1) PlayerExposure.Add(Player,Exposure);
    else PlayerExposure.Remove(Player);
    return true;
}

void AOpenCloudSky::ClearSplitRain()
{
    for (const FOpenCloudsRainView& Slot : SplitRain)
    {
        // Remove only the entries installed here. Controllers can hide other
        // objects for unrelated reasons, including this sky's primary field.
        for (const TWeakObjectPtr<APlayerController>& Controller : Slot.HiddenFor)
            if (Controller.IsValid()) Controller->HiddenPrimitiveComponents.RemoveSingleSwap(Slot.Mesh.Get());
        if (Slot.Mesh!=Streaks && IsValid(Slot.Mesh)) Slot.Mesh->DestroyComponent();
    }
    SplitRain.Reset();
}

void AOpenCloudSky::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearSplitRain();
    PlayerExposure.Reset();
    Super::EndPlay(Reason);
}

void AOpenCloudSky::UpdateStreaks(const OpenClouds::Frame& F, const FVector& Eye)
{
    if (F.peak<=0.01 || ObserverExposure<=0)
    {
        Streaks->SetVisibility(false);
        if (!SplitRain.IsEmpty()) ClearSplitRain();
        return;
    }
    const auto* World = GetWorld();
    const auto* Game = World->GetGameInstance();
    TArray<APlayerController*,TInlineAllocator<4>> Players;
    if (Game)
    {
        for (const auto* Player : Game->GetLocalPlayers())
        {
            auto* PC = Player ? Player->GetPlayerController(World) : nullptr;
            if (PC) Players.Add(PC);
        }
    }
    if (Players.Num()<=1)
    {
        if (!SplitRain.IsEmpty()) ClearSplitRain();
        RenderRain(F,Eye,Players.IsEmpty()?nullptr:Players[0],Streaks,RainMaterial);
        return;
    }

    // A split game still has a single sky. Isolate only the small near-camera
    // fields. Allocate on a change of local roster, never on a camera move.
    bool Same = SplitRain.Num()==Players.Num();
    for (int32 I=0; Same && I<Players.Num(); ++I) Same = SplitRain[I].Player==Players[I];
    if (!Same)
    {
        ClearSplitRain();
        for (int32 I=0; I<Players.Num(); ++I)
        {
            FOpenCloudsRainView& Slot = SplitRain.Emplace_GetRef();
            Slot.Player = Players[I];
            Slot.Mesh = Streaks;
            Slot.Material = RainMaterial;
            if (I>0)
            {
                Slot.Mesh = NewObject<UProceduralMeshComponent>(this,NAME_None,RF_Transient);
                Slot.Mesh->SetupAttachment(RootComponent);
                ConfigureStreaks(Slot.Mesh);
                Slot.Material = UMaterialInstanceDynamic::Create(RainMaterial->Parent,this);
                Slot.Mesh->SetMaterial(0,Slot.Material);
                Slot.Mesh->RegisterComponent();
            }
            for (auto* Other : Players)
            {
                if (Other==Players[I] || Other->HiddenPrimitiveComponents.Contains(Slot.Mesh.Get())) continue;
                Other->HiddenPrimitiveComponents.Add(Slot.Mesh.Get());
                Slot.HiddenFor.Add(Other);
            }
        }
    }

    for (const FOpenCloudsRainView& Slot : SplitRain)
    {
        FVector Position;
        FRotator Rotation;
        Slot.Player->GetPlayerViewPoint(Position,Rotation);
        if (Position.ContainsNaN()) Slot.Mesh->SetVisibility(false);
        else RenderRain(F,Position,Slot.Player.Get(),Slot.Mesh,Slot.Material);
    }
}

void AOpenCloudSky::RenderRain(const OpenClouds::Frame& F, const FVector& Eye, APlayerController* Player,
                                UProceduralMeshComponent* Mesh, UMaterialInstanceDynamic* Material)
{
    const FVector Local = (Eye-GetActorLocation())*1.e-5;
    const double* Scale = PlayerExposure.IsEmpty() ? nullptr : PlayerExposure.Find(Player);
    double Amount = F.RainBelow(Local.X,Local.Y,Local.Z,ObserverExposure*(Scale?*Scale:1));
    const auto Velocity = F.DropVelocity();
    const FVector Speed(Velocity.x,Velocity.y,Velocity.z);
    if (bCheckRainShelter && Amount>0.01 && TraceRoof(Eye,Speed,Player ? Player->GetPawn() : nullptr))
        Amount = 0;
    Mesh->SetVisibility(Amount>0.01);
    if (Amount<=0.01) return;
    BuildStreaks(Mesh);
    Mesh->SetWorldLocation(Eye);
    const double Intensity = std::sqrt(OpenClouds::Saturate(Amount/38));
    const double Box = bNative ? 2220 : 1620;
    const FVector Shift = (Speed*(100*DropSeconds)-Eye)/Box;
    Material->SetVectorParameterValue(TEXT("Travel"),Four(Wrap(Shift.X),Wrap(Shift.Y),Wrap(Shift.Z)));
    Material->SetVectorParameterValue(TEXT("Box"),Four(Box,Box,Box));
    Material->SetVectorParameterValue(TEXT("Drizzle"),Four(Speed.X,Speed.Y,Speed.Z,Intensity));
    const double GroundLight = UsesEarthLighting() ? FMath::Clamp(LocalLight,0.f,1.f) : 1.;
    const double Brightness = ((0.16+F.daylight*0.74)*GroundLight+F.flash)*(bNative ? EmissionScale(F.sun.z) : 1.33);
    Material->SetVectorParameterValue(TEXT("Tint"),Four(0.53*Brightness,0.69*Brightness,
        0.86*Brightness,0.13+(bNative ? 0.19 : 0.33)*Intensity));
}
