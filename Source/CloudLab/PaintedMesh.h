#pragma once

#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace CloudLab
{
// Opaque paint and luminous markers share a vertex-colour material. Alpha
// selects the luminous fraction. One section per independently visible actor.
struct PaintedMesh
{
    TArray<FVector> Positions, Normals;
    TArray<FColor> Paint;
    TArray<int32> Indices;

    AActor* Spawn(UWorld* World) const
    {
        auto* Actor = World->SpawnActor<AActor>();
        auto* Mesh = NewObject<UProceduralMeshComponent>(Actor);
        Actor->SetRootComponent(Mesh);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetAffectDistanceFieldLighting(false);
        Mesh->RegisterComponent();
        Mesh->CreateMeshSection(0,Positions,Indices,Normals,{},Paint,{},false);
        auto* Material = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/CloudLab/M_Airframe.M_Airframe"));
        if (!Material) UE_LOG(LogTemp,Fatal,TEXT("Missing CloudLab sample material."));
        Mesh->SetMaterial(0,Material);
        return Actor;
    }
};
}
