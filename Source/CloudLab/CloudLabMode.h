#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "OpenCloudSky.h"
#include "CloudLabMode.generated.h"

class AOpenCloudSky;
class ACameraActor;

namespace CloudLab
{
inline const FVector TowerEye(-1470000,1390000,306000);
inline const FRotator TowerView(8,-43,0);
}

UCLASS()
class ACloudLabMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ACloudLabMode();
    virtual void Tick(float Seconds) override;
    void Draw(UCanvas& Canvas);
private:
    UPROPERTY(Transient) TObjectPtr<AOpenCloudSky> Weather;
    UPROPERTY(Transient) TObjectPtr<ACameraActor> Camera;
    UPROPERTY(Transient) TObjectPtr<AActor> Plane;
    UPROPERTY(Transient) TObjectPtr<AActor> Airfield;
    bool bFlight = false;
    bool bAirfield = false;
    TArray<FVector> RunwayTargets;
    TArray<FOpenCloudsPath> RunwayBeams;
    bool bWing = true;
    double HeldAltitude = -1;
    FRotator Look = FRotator::ZeroRotator;
    FVector LastSun = FVector::ZeroVector;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Terrain;
    FString Output;
    int32 Frame = 0;
    bool bOverlay = true;
    bool bHighView = false;
    bool bScrubbing = false;
    bool bDragging = false;
    int32 Hover = -1;
    FVector2D Cursor = FVector2D::ZeroVector;
    void Select(EOpenCloudsPreset Type, double Seconds, double Hour, bool HighView, bool Flying = false);
    void FlightView();
    void AirfieldView();
    void SelectBank(double Seconds);
    void SelectPallas(double Seconds);
    void AimCamera();
    void Setup(APlayerController* Player);
    void Control(int32 Action);
    void Input(APlayerController* Player, float Seconds);
    void ApplyExposure(APlayerController* Player, const FOpenCloudsSample& State, FLinearColor& Climate);
    void Capture();
#if WITH_EDITOR
    bool bRange = false;
    bool bMeter = false;
    bool bBeams = false;
    void CaptureLight();
    void CaptureRange();
    void CaptureSplit();
    void CaptureFlight(bool Sequence);
    void CaptureGrain();
    void CaptureBeams();
    void CaptureBroken();
#endif
};

UCLASS()
class ACloudLabHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};
