#pragma once

#include "CoreMinimal.h"
#include "OpenCloudsOptics.h"
#include "OpenCloudOpticalTypes.generated.h"

/** SI inputs for the Marine Layer and for fog on any sky. */
USTRUCT(BlueprintType)
struct OPENCLOUDS_API FOpenCloudsLiquid
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Marine Layer", meta=(ClampMin="0",ClampMax="6000"))
    double BaseMetres = 193;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Marine Layer", meta=(ClampMin="50",ClampMax="3000"))
    double DepthMetres = 377;
    /** Vertical integral of liquid mass. Limit is also 1.5 times depth in metres. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Marine Layer", meta=(ClampMin="0",ClampMax="600"))
    double PathGramsPerSquareMetre = 85.5;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Marine Layer", meta=(ClampMin="3",ClampMax="30"))
    double EffectiveRadiusMicrons = 9.2;
    /** Set to zero for a smooth layer matching the analytic reference column. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Marine Layer", meta=(ClampMin="0",ClampMax="1"))
    double Relief = 1;
    /** Add fog to any profile. The CoastalFog preset always enables this layer. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog")
    bool bSurfaceFog = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog", meta=(ClampMin="0",ClampMax="0.5"))
    double FogGramsPerCubicMetre = 0.038;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog", meta=(ClampMin="3",ClampMax="30"))
    double FogRadiusMicrons = 6.4;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog", meta=(ClampMin="10",ClampMax="2000"))
    double FogDepthMetres = 120;

    /** Horizontal radius in metres. Zero covers the entire landscape. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog", meta=(ClampMin="0",ClampMax="50000"))
    double FogBankRadiusMetres = 0;
    /** Centre at time zero in world XY metres relative to the sky origin. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog")
    FVector2D FogBankCentreMetres = FVector2D::ZeroVector;
    /** Advection speed as a fraction of the forecast wind. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog", meta=(ClampMin="0",ClampMax="1"))
    double FogWindFraction = 0;

    /** Optional 5% optical ranges at the centre and base of the fog, in metres.
     * One entry holds a constant range. Up to 256 samples override fog mass
     * and interpolate extinction. Empty uses FogGramsPerCubicMetre. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog")
    TArray<double> FogRangesMetres;
    /** Spacing between entries in weather seconds. The last reading holds. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog", meta=(ClampMin="1",ClampMax="86400"))
    double FogSampleSeconds = 60;

    OpenClouds::LiquidSettings Settings(double Seconds) const
    {
        OpenClouds::LiquidSettings Result{BaseMetres, DepthMetres, PathGramsPerSquareMetre, EffectiveRadiusMicrons,
                Relief, bSurfaceFog, FogGramsPerCubicMetre, FogRadiusMicrons, FogDepthMetres,
                FogBankRadiusMetres, FogBankCentreMetres.X, FogBankCentreMetres.Y, FogWindFraction};
        Result.fogGramsM3 = Result.FogMassAt(Seconds, FogRangesMetres.GetData(), FogRangesMetres.Num(), FogSampleSeconds);
        return Result;
    }
};

/** A reference path through liquid layers. Excludes artistic decks, texture relief and opaque geometry. */
USTRUCT(BlueprintType)
struct OPENCLOUDS_API FOpenCloudsPath
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") bool bValid = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") bool bMarineLayer = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") bool bSurfaceFog = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double DistanceMetres = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double OpticalDepth = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenClouds") double DirectTransmission = 0;
};
