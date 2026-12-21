#pragma once

#include "EditorSubsystem.h"
#include "OpenCloudSky.h"
#include "ToolsetCore/ToolsetProvider.h"
#include "OpenCloudsToolset.generated.h"

USTRUCT(BlueprintType)
struct FCloudReport
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") FString Error;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") FString Id;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") bool bPreview = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") bool bPlaying = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") bool bVolume = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") bool bEarthLighting = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double Seconds = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") FOpenCloudsSample Weather;
};

/** Plan, inspect and preview a weather clock in the active world. */
UCLASS()
class UOpenCloudsToolset : public UEditorSubsystem, public IToolsetProvider
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    /** Inspect live sky actors at their origins. Use the returned Id to target one. */
    UFUNCTION(BlueprintCallable, meta=(AICallable, AIAccessMode="Read"), Category="OpenClouds")
    static TArray<FCloudReport> ListClouds();

    /** Sample a proposed timeline without changing the editor. Offset is world cm relative to the weather origin. */
    UFUNCTION(BlueprintCallable, meta=(AICallable, AIAccessMode="Read"), Category="OpenClouds")
    static FCloudReport PlanClouds(const FOpenCloudsForecast& Forecast, double Seconds, FVector Offset, double Exposure=1);

    /** Direct light transmission through marine and fog layers. Endpoints in cm relative to origin.
     *  Excludes artistic clouds, texture relief and geometry. Check bValid. Leaves the level unchanged. */
    UFUNCTION(BlueprintCallable, meta=(AICallable, AIAccessMode="Read"), Category="OpenClouds")
    static FOpenCloudsPath PlanCloudPath(const FOpenCloudsForecast& Forecast, FVector StartCm, FVector EndCm, double Seconds = 0);

    /** Inspect a sky at an arbitrary time and world position in cm, without moving its clock. */
    UFUNCTION(BlueprintCallable, meta=(AICallable, AIAccessMode="Read"), Category="OpenClouds")
    static FCloudReport SampleClouds(const FString& Id, double Seconds, FVector Position, double Exposure=1);

    /** Show a transient sky in an empty editor scene. Does not save a map. */
    UFUNCTION(BlueprintCallable, meta=(AICallable, AIAccessMode="Write"), Category="OpenClouds")
    static FCloudReport PreviewClouds(const FOpenCloudsForecast& Forecast, double Seconds);

    /** Set a forecast and time on an existing editor sky by Id. Supports editor Undo for placed actors. */
    UFUNCTION(BlueprintCallable, meta=(AICallable, AIAccessMode="Write"), Category="OpenClouds")
    static FCloudReport ApplyClouds(const FString& Id, const FOpenCloudsForecast& Forecast, double Seconds);

    /** Toggle the native Earth sun and full moon by Id without changing the forecast or camera.
     *  Requires managed native lighting and a game camera prepared for daylight exposure. */
    UFUNCTION(BlueprintCallable, meta=(AICallable, AIAccessMode="Write"), Category="OpenClouds")
    static FCloudReport SetCloudLighting(const FString& Id, bool Enabled);

    /** Remove only the preview owned by these tools. */
    UFUNCTION(BlueprintCallable, meta=(AICallable, AIAccessMode="Write"), Category="OpenClouds")
    static bool DiscardClouds(const FString& Id);

private:
    TWeakObjectPtr<AOpenCloudSky> Preview;
    void ClearPreview();
    FCloudReport Describe(const AOpenCloudSky* Sky) const;
};
