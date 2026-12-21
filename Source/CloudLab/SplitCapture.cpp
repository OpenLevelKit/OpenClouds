#include "CloudLabMode.h"

#if WITH_EDITOR
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

void ACloudLabMode::CaptureSplit()
{
    constexpr int32 Hold = 63;
    const TCHAR* Names[] = {TEXT("Dry"),TEXT("First"),TEXT("Second"),TEXT("Both"),TEXT("Distant"),
                            TEXT("DistantCovered"),TEXT("Single"),TEXT("SingleCovered")};
    const int32 Index = (Frame-1)/Hold;
    if (Index>=UE_ARRAY_COUNT(Names))
    {
        if (Frame%Hold==8) FPlatformMisc::RequestExit(false);
        return;
    }
    UWorld* World = GetWorld();
    APlayerController* Primary = UGameplayStatics::GetPlayerController(World,0);
    APlayerController* Second = UGameplayStatics::GetPlayerController(World,1);
    if (Frame%Hold==1)
    {
        if (!Index)
        {
            bOverlay = false;
            Second = UGameplayStatics::CreatePlayer(World,-1,true);
            if (!Second) UE_LOG(LogTemp,Fatal,TEXT("Missing second local controller."));
            Second->bAutoManageActiveCameraTarget = false;
            Second->SetViewTarget(Camera);
            Second->bShowMouseCursor = false;
            Select(EOpenCloudsPreset::StormFront,990,14,false);
            Weather->bPaused = true;
            if (Weather->SetPlayerRainExposure(Second,-1) || Weather->SetPlayerRainExposure(nullptr,.5))
                UE_LOG(LogTemp,Fatal,TEXT("Invalid per-player rain setting accepted."));
        }
        if (Index==4)
        {
            auto* Far = World->SpawnActor<ACameraActor>(FVector(790000,0,7000),Camera->GetActorRotation());
            Far->GetCameraComponent()->bConstrainAspectRatio = false;
            Far->GetCameraComponent()->SetFieldOfView(82);
            Second->SetViewTarget(Far);
        }
        if (Index==6)
        {
            UGameplayStatics::RemovePlayer(Second,false);
            Second = nullptr;
        }
        if (!Weather->SetPlayerRainExposure(Primary,Index==1 || (Index>=3 && Index<=6) ? 1 : 0))
            UE_LOG(LogTemp,Fatal,TEXT("Primary exposure failed."));
        if (Second && !Weather->SetPlayerRainExposure(Second,Index>=2 && Index<=4 ? 1 : 0))
            UE_LOG(LogTemp,Fatal,TEXT("Second exposure failed."));
    }
    if (Frame%Hold==0)
    {
        TInlineComponentArray<UProceduralMeshComponent*> Fields(Weather);
        int32 Visible = 0;
        for (const auto* Field : Fields) Visible += int32(Field->IsVisible());
        const int32 Active[] = {0,1,1,2,1,1,1,0};
        if (Fields.Num()!=(Index<6 ? 2 : 1) || Visible!=Active[Index])
            UE_LOG(LogTemp,Fatal,TEXT("Incorrect number of local rain fields at view %d."),Index);
        FScreenshotRequest::RequestScreenshot(Output/Names[Index]+TEXT(".png"),false,false);
    }
}
#endif
