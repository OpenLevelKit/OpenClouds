#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "CloudLabMode.generated.h"

class AOpenCloudSky;
class ACameraActor;

UCLASS()
class ACloudLabMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ACloudLabMode();
    virtual void Tick(float Seconds) override;
    void Draw(UCanvas& Canvas) const;
private:
    UPROPERTY(Transient) TObjectPtr<AOpenCloudSky> Weather;
    UPROPERTY(Transient) TObjectPtr<ACameraActor> Camera;
    FString Output;
    int32 Frame = 0;
    bool bOverlay = true;
    void Setup(APlayerController* Player);
    void Input(APlayerController* Player, float Seconds);
    void Capture();
};

UCLASS()
class ACloudLabHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};
