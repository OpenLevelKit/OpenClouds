#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OpenCloudsForecast.h"
#include "OpenCloudOpticalTypes.h"
#include "OpenCloudSky.generated.h"

class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMeshComponent;
class UTexture2D;
class UTextureCube;
class UVolumetricCloudComponent;

UENUM(BlueprintType)
enum class EOpenCloudsPreset : uint8
{
    Clear, Cirrus, Cirrocumulus, Cirrostratus, Altocumulus, Altostratus,
    Nimbostratus, Stratocumulus, Stratus, Cumulus, Cumulonimbus, StormFront, MarineLayer, CoastalFog
};

UENUM(BlueprintType)
enum class EOpenCloudsRenderer : uint8
{
    Automatic, Volume, Projection
};

UENUM(BlueprintType)
enum class EOpenCloudsQuality : uint8
{
    Economy, Balanced, High
};

/** A dry, broken deck of water cloud with matching ground light and shafts.
 * Applies to every preset except Nimbostratus, Cumulonimbus, StormFront and MarineLayer. */
USTRUCT(BlueprintType)
struct OPENCLOUDS_API FOpenCloudsBroken
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds")
    bool bEnabled = false;
    /** Fraction of the plan area with a vertical optical depth of at least one. The sky looks fuller from the ground. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds", meta=(ClampMin="0", ClampMax="1"))
    double Cover = 0.60;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds", meta=(ClampMin="100", ClampMax="6000"))
    double BaseMetres = 1200;
    /** Thickness of the tallest cloud. Below about 30% cover every cloud is shallower. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds", meta=(ClampMin="50", ClampMax="1500"))
    double DepthMetres = 450;
    /** Vertical optical depth through the thickest cloud. Below about 30% cover every cloud is thinner. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds", meta=(ClampMin="2", ClampMax="80"))
    double OpticalDepth = 14;
    /** Distance at which the cloud pattern repeats. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds", meta=(ClampMin="4000", ClampMax="60000"))
    double RepeatMetres = 12000;
    /** Optical range of the haze below the cloud base, which makes the shafts visible.
     * Zero removes the haze. Other values below 2000 act as 2000. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds", meta=(ClampMin="0", ClampMax="200000"))
    double HazeRangeMetres = 50000;
};

/** Settings borrowed from the sun while a broken deck lights the ground. */
USTRUCT()
struct FOpenCloudsSunState
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UMaterialInterface> Function;
    UPROPERTY() FVector Scale = FVector::OneVector;
    UPROPERTY() FVector Place = FVector::ZeroVector;
    UPROPERTY() float Fade = 0;
    UPROPERTY() float Dim = 0;
    UPROPERTY() float Rays = 1;
};

USTRUCT(BlueprintType)
struct OPENCLOUDS_API FOpenCloudsForecast
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds")
    EOpenCloudsPreset Preset = EOpenCloudsPreset::Cumulus;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Sun", meta=(ClampMin="0", ClampMax="23.999"))
    double StartHour = 15.5;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Sun", meta=(ClampMin="0", ClampMax="315576000"))
    double DaySeconds = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Sun", meta=(ClampMin="-90", ClampMax="90"))
    double Latitude = 44;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Sun", meta=(ClampMin="1", ClampMax="366"))
    int32 DayOfYear = 125;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Sun", meta=(ClampMin="-360", ClampMax="360"))
    double NorthDegrees = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Wind", meta=(ClampMin="0", ClampMax="100"))
    double WindMetresPerSecond = 8;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Wind", meta=(ClampMin="-360", ClampMax="360"))
    double HeadingDegrees = 25;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Wind", meta=(ClampMin="-3", ClampMax="3"))
    double WindShear = 0.7;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Clouds")
    int32 Seed = 17;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Clouds", meta=(ClampMin="-1", ClampMax="1"))
    double CoverBias = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Clouds", meta=(ClampMin="0.2", ClampMax="2"))
    double AltitudeScale = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Clouds", meta=(ClampMin="0.25", ClampMax="2"))
    double DepthScale = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Clouds", meta=(ClampMin="0", ClampMax="3"))
    double HighCoverScale = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Rain", meta=(ClampMin="0", ClampMax="5"))
    double RainScale = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Rain", meta=(ClampMin="0.25", ClampMax="100"))
    double CellRadiusKm = 4.6;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Rain", meta=(ClampMin="1", ClampMax="315576000"))
    double StormSeconds = 1800;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Rain")
    bool bLightning = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Optics")
    FOpenCloudsLiquid Liquid;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Broken")
    FOpenCloudsBroken Broken;

    /** Resolve optional fog observations at the same time passed to Evaluate. */
    OpenClouds::Settings Settings(double Seconds = 0) const;
};

USTRUCT(BlueprintType)
struct OPENCLOUDS_API FOpenCloudsSample
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") EOpenCloudsPreset Preset = EOpenCloudsPreset::Clear;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double SolarHour = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") FVector SunDirection = FVector::UpVector;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") FVector WindMetresPerSecond = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double Daylight = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double Twilight = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double CloudBaseKm = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double CloudTopKm = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double Coverage = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double Anvil = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double CloudShade = 0;
    /** A broken deck is active, so CloudSunTransmission varies with position. */
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") bool bBrokenDeck = false;
    /** Direct beam through the broken deck towards the sun, zero to one. Zero below the horizon.
     * Stays at one by day without a broken deck. Excludes liquid layers, haze and geometry. */
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double CloudSunTransmission = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double RainMmPerHour = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") FVector CellCentreCm = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double Lightning = 0;
    /** Local properties of the reference marine and fog layers, without texture detail. */
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double LiquidGramsPerCubicMetre = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double LiquidExtinctionPerMetre = 0;
    /** Range at 5% direct transmission in homogeneous liquid. Zero denotes no finite limit. */
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double LiquidOpticalRangeMetres = 0;
    /** Direct beam through liquid towards the sun. Zero when below the horizon. */
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double LiquidSunTransmission = 0;
    /** Flux fractions for the vertical column at the sample XY, down to the sky datum.
     * These sum to one during the day and all vanish below the horizon. */
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double ColumnReflected = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double ColumnDirect = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double ColumnDiffuse = 0;
};

USTRUCT()
struct FOpenCloudsRainView
{
    GENERATED_BODY()
    TWeakObjectPtr<APlayerController> Player;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Mesh;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material;
    TArray<TWeakObjectPtr<APlayerController>> HiddenFor;
};

/** One weather origin with its own atmosphere and light rig. Place at sea level. */
UCLASS(BlueprintType)
class OPENCLOUDS_API AOpenCloudSky : public AActor
{
    GENERATED_BODY()
public:
    AOpenCloudSky();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    /** Scale the local streaks for one player from zero to one. One clears the override. */
    UFUNCTION(BlueprintCallable, Category="OpenClouds|Rain")
    bool SetPlayerRainExposure(APlayerController* Player, double Exposure);
    virtual void Tick(float DeltaSeconds) override;
#if WITH_EDITOR
    virtual void PostEditUndo() override;
#endif
    static bool EvaluateWeather(const FOpenCloudsForecast& Input, double Seconds, FVector OriginCm,
                                FVector PositionCm, double Exposure, FOpenCloudsSample& Sample);

    static FOpenCloudsPath EvaluateLiquidPath(const FOpenCloudsForecast& Input, FVector OriginCm,
                                              FVector StartCm, FVector EndCm, double Seconds = 0);
    /** Segment in world cm through the reference column. A pure query, independent of the camera. */
    UFUNCTION(BlueprintPure, Category="OpenClouds")
    FOpenCloudsPath SampleLiquidPath(FVector StartCm, FVector EndCm) const;

    /** One observer to many targets in world cm at the current weather time.
     * Replaces Paths in input order. Check bValid for each target. */
    UFUNCTION(BlueprintCallable, BlueprintPure=false, Category="OpenClouds")
    void SampleLiquidPaths(FVector StartCm, const TArray<FVector>& EndpointsCm, TArray<FOpenCloudsPath>& Paths) const;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenClouds")
    FOpenCloudsForecast Forecast;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenClouds", meta=(ClampMin="0", ClampMax="315576000"))
    double WeatherSeconds = 0;
    /** Weather seconds per real second. Rain streaks keep a separate physical clock. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenClouds", meta=(ClampMin="0", ClampMax="7200"))
    double Rate = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds")
    bool bPaused = false;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenClouds|Rendering")
    EOpenCloudsRenderer Renderer = EOpenCloudsRenderer::Automatic;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenClouds|Rendering")
    EOpenCloudsQuality Quality = EOpenCloudsQuality::Balanced;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenClouds|Rendering")
    bool bCloudShadows = true;
    /** Width of the area lit through a broken deck when the light function atlas supplies it.
     * Zero uses exact world positions on desktop and 4096 m on mobile.
     * Shade is exact to 0.375 of the width from the camera and becomes the mean light at 0.47.
     * Only for ground below the cloud base. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenClouds|Rendering", meta=(ClampMin="0", ClampMax="32768"))
    float SunlightWindowMetres = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenClouds|Rendering")
    bool bManageSunAndSkyLight = true;
    /** Native managed lights only. Requires an HDR exposure range in the game camera. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenClouds|Rendering", meta=(EditCondition="bManageSunAndSkyLight"))
    bool bEarthLighting = false;
    /** Optional fixed reflection source. Leave empty for real-time capture on desktop. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenClouds|Rendering")
    TObjectPtr<UTextureCube> ReflectionSource;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenClouds|Rendering", meta=(ClampMin="0",ClampMax="10"))
    float AmbientScale = 1.0f;
    /** Earth lighting only. Fraction of clear-sky light that reaches the ground here, supplied by the game. Dims rain streaks and ground fog under cloud. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Rendering", meta=(ClampMin="0",ClampMax="1"))
    float LocalLight = 1.0f;
    /** Apply to visible streaks at the observer. Pass exposure explicitly for other locations. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Rain", meta=(ClampMin="0",ClampMax="1"))
    float ObserverExposure = 1.0f;
    /** One visibility test upwind from the active camera while it is raining. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Rain")
    bool bCheckRainShelter = false;
    /** Vertical extent of the shelter trace. Zero disables the test. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenClouds|Rain", meta=(ClampMin="0",ClampMax="500"))
    float ShelterHeightMetres = 30;
    /** Query local geometry explicitly. SampleWeather and SampleAt are trace-free. */
    UFUNCTION(BlueprintCallable, Category="OpenClouds|Rain")
    bool IsRainSheltered(FVector WorldPositionCm, AActor* IgnoreActor = nullptr) const;

    UFUNCTION(BlueprintCallable, Category="OpenClouds")
    bool SetForecast(const FOpenCloudsForecast& NewForecast, double Seconds = 0);
    UFUNCTION(BlueprintCallable, Category="OpenClouds")
    bool Seek(double Seconds);
    UFUNCTION(BlueprintCallable, Category="OpenClouds")
    bool SetRate(double NewRate);
    UFUNCTION(BlueprintCallable, Category="OpenClouds")
    bool SetRenderer(EOpenCloudsRenderer Mode, EOpenCloudsQuality Detail);
    /** Opt in to Epic's Earth sun and full moon. Preserves the request on projection. */
    UFUNCTION(BlueprintCallable, Category="OpenClouds")
    void SetEarthLighting(bool Enabled);
    UFUNCTION(BlueprintPure, Category="OpenClouds")
    bool UsesEarthLighting() const { return bEarthLighting && bManageSunAndSkyLight && bNative; }
    /** Match artistic emissive effects to this sky. Use the sampled SunDirection.Z. */
    UFUNCTION(BlueprintPure, Category="OpenClouds")
    double EmissionScale(double SunHeight) const;
    UFUNCTION(BlueprintCallable, Category="OpenClouds")
    void RefreshSky();

    UFUNCTION(BlueprintPure, Category="OpenClouds")
    FOpenCloudsSample SampleWeather(FVector WorldPositionCm, double Exposure = 1) const;
    UFUNCTION(BlueprintPure, Category="OpenClouds")
    bool SampleAt(double Seconds, FVector WorldPositionCm, double Exposure, FOpenCloudsSample& Sample) const;
    UFUNCTION(BlueprintPure, Category="OpenClouds")
    bool UsesVolume() const { return bNative; }
    UFUNCTION(BlueprintPure, Category="OpenClouds")
    bool IsWeatherReady() const;
    UFUNCTION(BlueprintPure, Category="OpenClouds")
    int32 GetStreakBudget() const;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="OpenClouds")
    TObjectPtr<UVolumetricCloudComponent> Clouds;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="OpenClouds")
    TObjectPtr<USkyAtmosphereComponent> Air;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="OpenClouds")
    TObjectPtr<UDirectionalLightComponent> Sun;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="OpenClouds")
    TObjectPtr<UDirectionalLightComponent> Moon;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="OpenClouds")
    TObjectPtr<USkyLightComponent> SkyLight;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="OpenClouds")
    TObjectPtr<UStaticMeshComponent> SkyDome;
    /** Composites surface fog and portable liquid decks to opaque scene depth. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="OpenClouds")
    TObjectPtr<UStaticMeshComponent> LiquidShell;
    /** Sunlit and shaded haze below a broken deck, up to the first opaque surface. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="OpenClouds")
    TObjectPtr<UStaticMeshComponent> Shafts;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="OpenClouds")
    TObjectPtr<UProceduralMeshComponent> Streaks;

private:
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SkyMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> VolumeMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RainMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LiquidMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BeamMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ShaftMaterial;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> SunFieldTexture;
    bool bBroken = false;
    bool bMarine = false;
    bool bLightFunctions = true;
    bool bSunBorrowed = false;
    UPROPERTY(Transient) FOpenCloudsSunState SunState;
    float MeanBeam = 1;
    FVector4 MeanKey = FVector4(0,0,0,0);
    double DropSeconds = 0;
    UPROPERTY(Transient) TArray<FOpenCloudsRainView> SplitRain;
    TMap<TWeakObjectPtr<APlayerController>,double> PlayerExposure;
    bool bNative = false;
    double PreviousSkyGain = 1;
    double StaleSkyGain = 1;
    uint64 RestoreSkyFrame = 0;
    float LiveAmbient(double Gain);
    FVector Observer() const;
    bool TraceRoof(FVector PositionCm, FVector DropVelocity, AActor* IgnoreActor) const;
    void UpdateWeather();
    double SunWindowCm() const;
    void ConfigureBroken();
    bool RefreshMeanBeam(const OpenClouds::Frame& Frame);
    static FLinearColor PortableSun(const OpenClouds::Frame& Frame);
    void UpdateBroken(const OpenClouds::Frame& Frame, const FVector& Eye);
    void UpdateLight(const OpenClouds::Frame& Frame, double Shade);
    void UpdateStreaks(const OpenClouds::Frame& Frame, const FVector& Eye);
    static void ConfigureSkyMesh(UPrimitiveComponent* Mesh);
    static void ConfigureStreaks(UProceduralMeshComponent* Mesh);
    void RenderRain(const OpenClouds::Frame& Frame, const FVector& Eye, APlayerController* Player,
                    UProceduralMeshComponent* Mesh, UMaterialInstanceDynamic* Material);
    void BuildStreaks(UProceduralMeshComponent* Mesh);
    void ClearSplitRain();
};
