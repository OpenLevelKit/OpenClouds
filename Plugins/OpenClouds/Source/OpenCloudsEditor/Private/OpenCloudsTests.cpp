#include "OpenCloudSky.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Editor.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "ProceduralMeshComponent.h"
#include <limits>

namespace
{
AOpenCloudSky* SpawnTestSky()
{
    auto* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!World) return nullptr;
    FActorSpawnParameters Params;
    Params.ObjectFlags = RF_Transient;
    return World->SpawnActor<AOpenCloudSky>(FVector(96430,-689,2500),FRotator::ZeroRotator,Params);
}

// Time CPU queries only. Keep allocations out of the loop and alternate the
// order of the two paths. These measurements are diagnostic, never pass gates.
void MeasurePaths(const AOpenCloudSky& Sky, const FVector& Start, const TArray<FVector>& Targets)
{
    constexpr int32 Repeats = 250;
    TArray<FOpenCloudsPath> Paths;
    Paths.Reserve(Targets.Num());
    double Check = 0;
    const auto Measure = [&](bool bBatch)
    {
        const double Before = FPlatformTime::Seconds();
        for (int32 R=0; R<Repeats; ++R)
        {
            if (bBatch) Sky.SampleLiquidPaths(Start,Targets,Paths);
            else
            {
                Paths.Reset();
                for (const FVector& Target : Targets)
                    Paths.Add(Sky.SampleLiquidPath(Start,Target));
            }
            Check += Paths[R%Targets.Num()].DirectTransmission;
        }
        return 1.e6*(FPlatformTime::Seconds()-Before)/Repeats;
    };
    Measure(true);
    Measure(false);
    TArray<double> Scalar, Batch;
    for (int32 Pair=0; Pair<10; ++Pair)
    {
        if (Pair%2==0) Batch.Add(Measure(true));
        Scalar.Add(Measure(false));
        if (Pair%2==1) Batch.Add(Measure(true));
    }
    const auto Median = [](TArray<double>& Values)
    {
        Values.Sort();
        const int32 Mid = Values.Num()/2;
        return (Values[Mid-1]+Values[Mid])*0.5;
    };
    UE_LOG(LogTemp,Display,TEXT("CloudPathTiming rays=%d readings=%d scalar_us=%.4f batch_us=%.4f check=%.4f"),
        Targets.Num(),Sky.Forecast.Liquid.FogRangesMetres.Num(),Median(Scalar),Median(Batch),Check);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenCloudsOpticsTest,"OpenClouds.Runtime.Optics",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOpenCloudsOpticsTest::RunTest(const FString& Parameters)
{
    auto* Sky = SpawnTestSky();
    if (!TestNotNull(TEXT("Atmospheric rig"),Sky)) return false;
    ON_SCOPE_EXIT { Sky->Destroy(); };
    const FVector Sea = Sky->GetActorLocation(), High = Sea+FVector(0,0,80000);
    FOpenCloudsForecast Input;
    Input.Preset = EOpenCloudsPreset::MarineLayer;
    TestTrue(TEXT("Apply MASE reference"),Sky->SetForecast(Input,60));
    const auto Through = Sky->SampleLiquidPath(Sea,High);
    TestTrue(TEXT("Through layer"),Through.bValid && Through.bMarineLayer && !Through.bSurfaceFog);
    TestTrue(TEXT("Aircraft over 800 m segment"),FMath::IsNearlyEqual(Through.DistanceMetres,800.));
    TestTrue(TEXT("Optical thickness"),FMath::IsNearlyEqual(Through.OpticalDepth,13.940217391304348,1.e-7));
    TestEqual(TEXT("Direction independent"),Sky->SampleLiquidPath(High,Sea).OpticalDepth,Through.OpticalDepth);
    const auto Above = Sky->SampleWeather(High);
    TestEqual(TEXT("Clear above"),Above.LiquidGramsPerCubicMetre,0.);
    TestEqual(TEXT("Sun beam"),Above.LiquidSunTransmission,1.);
    TestTrue(TEXT("Optically thick deck"),Above.ColumnDirect<1.e-6 && Above.ColumnDiffuse>0);
    TestTrue(TEXT("Conserved flux"),FMath::IsNearlyEqual(Above.ColumnDiffuse+Above.ColumnReflected+Above.ColumnDirect,1.));
    TestTrue(TEXT("Observer inside"),Sky->SampleWeather(Sea+FVector(0,0,32000)).LiquidExtinctionPerMetre>0);
    Input.Liquid.bSurfaceFog = true;
    TestTrue(TEXT("Combined forecast"),Sky->SetForecast(Input,70));
    const auto Low = Sea+FVector(0,0,200);
    const auto Fog = Sky->SampleWeather(Low);
    TestTrue(TEXT("Fog visibility"),Fog.LiquidOpticalRangeMetres>336 && Fog.LiquidOpticalRangeMetres<337);
    const auto Path = Sky->SampleLiquidPath(Low,Low+FVector(Fog.LiquidOpticalRangeMetres*100,0,0));
    TestTrue(TEXT("Direct attenuation"),Path.bSurfaceFog && FMath::IsNearlyEqual(Path.DirectTransmission,0.05,1.e-8));
    TestEqual(TEXT("Zero length is clear"),Sky->SampleLiquidPath(Low,Low).DirectTransmission,1.);
    TestEqual(TEXT("Read-only"),Sky->WeatherSeconds,70.);
    Input.Liquid.FogRangesMetres = {100,200};
    TestTrue(TEXT("Fog track"),Sky->SetForecast(Input,70));
    TestTrue(TEXT("Hold the end"),FMath::IsNearlyEqual(Sky->SampleWeather(Low).LiquidOpticalRangeMetres,200.));
    FOpenCloudsSample Half;
    TestTrue(TEXT("Seek back"),Sky->SampleAt(30,Low,1,Half));
    TestTrue(TEXT("Interpolate extinction"),FMath::IsNearlyEqual(Half.LiquidOpticalRangeMetres,400./3));
    TestTrue(TEXT("Read-only path"),FMath::IsNearlyEqual(
        Sky->SampleLiquidPath(Low,Low+FVector(20000,0,0)).DirectTransmission,0.05,1.e-8));

    // A row of lights at 25 m intervals, a zero-length path, an elevated
    // target and an invalid target. Never drop or reorder a result.
    TArray<FVector> Targets;
    for (int32 I=1; I<=40; ++I) Targets.Add(Low+FVector(2500*I,0,0));
    const bool bTimePaths = FParse::Param(FCommandLine::Get(),TEXT("CloudPathBenchmark"));
    if (bTimePaths) MeasurePaths(*Sky,Low,Targets);
    TArray<FOpenCloudsPath> Paths;
    Sky->SampleLiquidPaths(Low,Targets,Paths);
    if (!TestEqual(TEXT("One path per target"),Paths.Num(),Targets.Num())) return false;
    TestTrue(TEXT("Light at 200 metres"),FMath::IsNearlyEqual(Paths[7].DirectTransmission,0.05,1.e-8));

    FOpenCloudsForecast Moving = Input;
    Moving.Liquid.FogBankCentreMetres = FVector2D(180,20);
    Moving.Liquid.FogBankRadiusMetres = 450;
    Moving.Liquid.FogWindFraction = 0.25;
    while (Moving.Liquid.FogRangesMetres.Num()<256)
        Moving.Liquid.FogRangesMetres.Add(600);
    TestTrue(TEXT("Animated bank"),Sky->SetForecast(Moving,70));
    if (bTimePaths) MeasurePaths(*Sky,Low,Targets);
    Targets.Add(Low);
    Targets.Add(Sea);
    Targets.Last().X = std::numeric_limits<double>::quiet_NaN();
    Targets.Add(High);
    Targets.Add(Low-FVector(5000,4000,0));
    Sky->SampleLiquidPaths(Low,Targets,Paths);
    if (!TestEqual(TEXT("Preserve target indices"),Paths.Num(),Targets.Num())) return false;
    TestTrue(TEXT("Zero length in batch"),Paths[40].bValid && Paths[40].DirectTransmission==1.);
    TestFalse(TEXT("Isolated invalid target"),Paths[41].bValid);
    for (int32 I=0; I<Targets.Num(); ++I)
    {
        if (I==41) continue;
        const auto Single = Sky->SampleLiquidPath(Low,Targets[I]);
        const auto& P = Paths[I];
        TestTrue(TEXT("Moving bank matches scalar"),Single.bValid && P.bValid &&
            P.bMarineLayer==Single.bMarineLayer && P.bSurfaceFog==Single.bSurfaceFog &&
            P.DistanceMetres==Single.DistanceMetres && P.OpticalDepth==Single.OpticalDepth &&
            P.DirectTransmission==Single.DirectTransmission);
    }
    Sky->SampleLiquidPaths(Targets[41],Targets,Paths);
    TestTrue(TEXT("Invalid observer clears every path"),Paths.Num()==Targets.Num() &&
        !Paths.ContainsByPredicate([](const FOpenCloudsPath& P){ return P.bValid || P.DirectTransmission!=0; }));
    // Simulate invalid properties from an external serialization source.
    Sky->Forecast.Liquid.FogRangesMetres.Last() = 0;
    Sky->SampleLiquidPaths(Low,Targets,Paths);
    TestTrue(TEXT("Invalid time series fails the whole batch"),Paths.Num()==Targets.Num() &&
        !Paths.ContainsByPredicate([](const FOpenCloudsPath& P){ return P.bValid; }));
    Sky->Forecast.Liquid.FogRangesMetres.Last() = 600;
    Sky->SampleLiquidPaths(Sea,{},Paths);
    TestTrue(TEXT("Empty query clears output"),Paths.IsEmpty());
    TestEqual(TEXT("Queries preserve time"),Sky->WeatherSeconds,70.);

    Input.Liquid.FogRangesMetres.Add(1);
    TestFalse(TEXT("Reject an impossible future range"),Sky->SetForecast(Input,0));
    Input.Liquid.FogRangesMetres.Reset();
    Input.Liquid.FogRadiusMicrons=0;
    TestFalse(TEXT("Invalid radius"),Sky->SetForecast(Input));
    TestFalse(TEXT("Bad optical query"),AOpenCloudSky::EvaluateLiquidPath(Input,Sea,Sea,High).bValid);
    TestEqual(TEXT("Failed update preserves time"),Sky->WeatherSeconds,70.);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenCloudsWeatherTest,"OpenClouds.Runtime.Weather",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOpenCloudsWeatherTest::RunTest(const FString& Parameters)
{
    auto* Sky = SpawnTestSky();
    if (!TestNotNull(TEXT("Weather actor"),Sky)) return false;
    ON_SCOPE_EXIT { Sky->Destroy(); };
    const FVector Origin = Sky->GetActorLocation();
    FOpenCloudsForecast Test;
    for (int32 I=0; I<int32(OpenClouds::Profiles.size()); ++I)
    {
        Test.Preset = EOpenCloudsPreset(I);
        const auto* Name = OpenClouds::Profiles[I].name;
        TestEqual(TEXT("Reflected profile"),StaticEnum<EOpenCloudsPreset>()->GetNameStringByValue(I),
            FString(UTF8_TO_TCHAR(Name)));
        TestTrue(TEXT("Load profile"),Sky->SetForecast(Test,990));
        const auto State = Sky->SampleWeather(Origin);
        TestTrue(TEXT("Base and top"),State.CloudTopKm>State.CloudBaseKm);
        TestTrue(TEXT("Sun direction is normalised"),State.SunDirection.IsNormalized());
    }
    Test.Preset = EOpenCloudsPreset::StormFront;
    TestTrue(TEXT("Load the storm"),Sky->SetForecast(Test,990));
    TestEqual(TEXT("Core rate"),Sky->SampleWeather(Origin).RainMmPerHour,36.);
    TestEqual(TEXT("Indoor rate"),Sky->SampleWeather(Origin,0).RainMmPerHour,0.);
    TestEqual(TEXT("Beyond the shower"),Sky->SampleWeather(Origin+FVector(0,600000,0)).RainMmPerHour,0.);
    TestEqual(TEXT("No falling streaks above base"),Sky->SampleWeather(Origin+FVector(0,0,100000)).RainMmPerHour,0.);
    auto* Roof = Sky->GetWorld()->SpawnActor<AActor>();
    if (!TestNotNull(TEXT("Test shelter"),Roof)) return false;
    ON_SCOPE_EXIT { Roof->Destroy(); };
    auto* Box = NewObject<UBoxComponent>(Roof);
    Roof->SetRootComponent(Box);
    Box->SetBoxExtent(FVector(500,500,15));
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionResponseToAllChannels(ECR_Ignore);
    Box->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    Box->SetWorldLocation(Origin+FVector(0,0,250));
    Box->RegisterComponent();
    TestTrue(TEXT("Roof blocks incoming rain"),Sky->IsRainSheltered(Origin));
    TestFalse(TEXT("Ignore local actor"),Sky->IsRainSheltered(Origin,Roof));
    TestTrue(TEXT("Pure forecast ignores local geometry"),Sky->SampleWeather(Origin).RainMmPerHour==36);
    Sky->ShelterHeightMetres=1;
    TestFalse(TEXT("Roof beyond test range"),Sky->IsRainSheltered(Origin));
    FOpenCloudsSample Later;
    TestTrue(TEXT("Look ahead"),Sky->SampleAt(1770,Origin,1,Later));
    TestEqual(TEXT("After the shower"),Later.RainMmPerHour,0.);
    TestEqual(TEXT("Queries leave time intact"),Sky->WeatherSeconds,990.);
    TestFalse(TEXT("Reject invalid exposure"),Sky->SampleAt(0,Origin,1.3,Later));
    Test.CellRadiusKm = 0;
    TestFalse(TEXT("Invalid settings refused"),Sky->SetForecast(Test,0));
    TestEqual(TEXT("Preserve last valid settings"),Sky->Forecast.CellRadiusKm,4.6);
    TestFalse(TEXT("Reject negative seek"),Sky->Seek(-1));
    TestFalse(TEXT("Reject invalid rate"),Sky->SetRate(-1));
    TestTrue(TEXT("Rate"),Sky->SetRate(3));
    Sky->Tick(0.25f);
    TestEqual(TEXT("Clock advances"),Sky->WeatherSeconds,990.75);
    Sky->bPaused = true;
    Sky->Tick(0.5f);
    TestEqual(TEXT("Clock pauses"),Sky->WeatherSeconds,990.75);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenCloudsLightTest,"OpenClouds.Runtime.EarthLight",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOpenCloudsLightTest::RunTest(const FString& Parameters)
{
    auto* Sky = SpawnTestSky();
    if (!TestNotNull(TEXT("Sun and atmosphere"),Sky)) return false;
    ON_SCOPE_EXIT { Sky->Destroy(); };
    TestFalse(TEXT("Opt in only"),Sky->UsesEarthLighting());
    FOpenCloudsForecast Input;
    Input.Preset = EOpenCloudsPreset::Clear;
    Input.DayOfYear = 81;
    Input.Latitude = 0;
    Input.StartHour = 12;
    TestTrue(TEXT("Noon"),Sky->SetForecast(Input));
    const float Default = Sky->Sun->Intensity;
    Sky->SetEarthLighting(true);
    TestTrue(TEXT("Earth native material"),Sky->UsesEarthLighting() && Sky->IsWeatherReady());
    TestEqual(TEXT("Clear noon lux"),Sky->Sun->Intensity,120000.f);
    TestEqual(TEXT("Sun diameter (deg)"),Sky->Sun->LightSourceAngle,.545f);
    Input.Preset = EOpenCloudsPreset::MarineLayer;
    TestTrue(TEXT("Cloud layer"),Sky->SetForecast(Input));
    TestEqual(TEXT("No second attenuation of shadow map"),Sky->Sun->Intensity,120000.f);
    Input.StartHour = 0;
    TestTrue(TEXT("Midnight"),Sky->SetForecast(Input));
    TestEqual(TEXT("No sun underground"),Sky->Sun->Intensity,0.f);
    TestEqual(TEXT("Full moon lux"),Sky->Moon->Intensity,.26f);
    TestEqual(TEXT("Moon diameter (deg)"),Sky->Moon->LightSourceAngle,.568f);
    Input.Preset = EOpenCloudsPreset::Clear;
    Input.StartHour = 12;
    Sky->SetForecast(Input);
    Sky->SetRenderer(EOpenCloudsRenderer::Projection,EOpenCloudsQuality::Balanced);
    TestFalse(TEXT("Projection fallback"),Sky->UsesEarthLighting());
    TestEqual(TEXT("Normal exposure on projection"),Sky->Sun->Intensity,Default);
    Sky->SetRenderer(EOpenCloudsRenderer::Volume,EOpenCloudsQuality::Balanced);
    TestTrue(TEXT("Restore request"),Sky->UsesEarthLighting());
    Sky->bManageSunAndSkyLight=false;
    Sky->RefreshSky();
    TestFalse(TEXT("Unmanaged lights"),Sky->UsesEarthLighting() || Sky->Sun->IsVisible());
    Sky->bManageSunAndSkyLight=true;
    Sky->SetEarthLighting(false);
    TestEqual(TEXT("Restore sun"),Sky->Sun->Intensity,Default);
    TestEqual(TEXT("Restore size"),Sky->Sun->LightSourceAngle,0.533f);
    // Under a storm the game dims streaks, and only with Earth lighting on.
    Input.Preset = EOpenCloudsPreset::StormFront;
    const auto Streak = [&](float Local)
    {
        Sky->LocalLight = Local;
        FLinearColor Tint = FLinearColor::Black;
        if (Sky->SetForecast(Input,990))
            if (auto* Material = Cast<UMaterialInstanceDynamic>(Sky->Streaks->GetMaterial(0)))
                Tint = Material->K2_GetVectorParameterValue(TEXT("Tint"));
        return Tint.G;
    };
    const float Artistic = Streak(1);
    TestTrue(TEXT("Rain streaks"),Artistic>0);
    TestEqual(TEXT("Local light needs Earth lighting"),Streak(.1f),Artistic);
    Sky->SetEarthLighting(true);
    const float Full = Streak(1), Dim = Streak(.1f);
    TestTrue(TEXT("Dim the rain with the ground"),Full>Artistic && FMath::IsNearlyEqual(Dim,.1f*Full,.02f*Full));
    TestEqual(TEXT("Clamp the local light"),Streak(4),Full);
    // Only the native sky has a cloud shadow map to finish shading the ground.
    Sky->SetEarthLighting(false);
    const auto Shaded = [&](EOpenCloudsRenderer Kind, bool bShadows)
    {
        Sky->bCloudShadows = bShadows;
        Sky->SetRenderer(Kind,EOpenCloudsQuality::Balanced);
        Sky->SetForecast(Input,990);
        const double Shade = Sky->SampleWeather(FVector::ZeroVector).CloudShade;
        TestTrue(TEXT("Storm overhead"),Shade>.7);
        Input.Preset = EOpenCloudsPreset::Clear;
        Sky->SetForecast(Input,990);
        const float Open = Sky->Sun->Intensity;
        Input.Preset = EOpenCloudsPreset::StormFront;
        Sky->SetForecast(Input,990);
        return FVector2D(Sky->Sun->Intensity/Open,Shade);
    };
    const auto Native = Shaded(EOpenCloudsRenderer::Volume,true);
    TestTrue(TEXT("Leave shade to the shadow map"),FMath::IsNearlyEqual(Native.X,1-.57*Native.Y,.02));
    for (const auto Drawn : {Shaded(EOpenCloudsRenderer::Volume,false),Shaded(EOpenCloudsRenderer::Projection,true)})
        TestTrue(TEXT("Shade the sun without a shadow map"),FMath::IsNearlyEqual(Drawn.X,1-Drawn.Y,.02));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenCloudsRenderTest,"OpenClouds.Runtime.Renderers",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOpenCloudsRenderTest::RunTest(const FString& Parameters)
{
    auto* Sky = SpawnTestSky();
    if (!TestNotNull(TEXT("Weather actor"),Sky)) return false;
    ON_SCOPE_EXIT { Sky->Destroy(); };
    TestTrue(TEXT("Projection"),Sky->SetRenderer(EOpenCloudsRenderer::Projection,EOpenCloudsQuality::Balanced));
    TestFalse(TEXT("No volume for projection"),Sky->UsesVolume() || Sky->Clouds->IsVisible());
    TestEqual(TEXT("Projected streak budget"),Sky->GetStreakBudget(),2048);
    for (auto Tier : {EOpenCloudsQuality::Economy,EOpenCloudsQuality::Balanced,EOpenCloudsQuality::High})
    {
        TestTrue(TEXT("Volume ready"),Sky->SetRenderer(EOpenCloudsRenderer::Volume,Tier));
        TestTrue(TEXT("Active native renderer"),Sky->UsesVolume() && Sky->Clouds->IsVisible());
        TestTrue(TEXT("Atmosphere enabled"),Sky->Air->IsVisible());
        const auto* Cloud = Sky->Clouds->GetMaterial();
        if (!TestNotNull(TEXT("Volume material"),Cloud)) return false;
        const auto* Parent = Cloud->GetMaterial();
        TestTrue(TEXT("Volume domain"),Parent->MaterialDomain==MD_Volume);
        TestTrue(TEXT("Cloud shader permutation"),Parent->GetUsageByFlag(MATUSAGE_VolumetricCloud));
        TestTrue(TEXT("Bounded streak field"),Sky->GetStreakBudget()<=8192);
    }
    // Economy marches towards the light except in a marine layer. Weather can change either way.
    const auto Volume = [&] { return Sky->Clouds->GetMaterial()->GetMaterial(); };
    FOpenCloudsForecast Changing;
    Changing.Preset = EOpenCloudsPreset::Cumulus;
    TestTrue(TEXT("Balanced cumulus"),Sky->SetForecast(Changing) && Sky->SetRenderer(EOpenCloudsRenderer::Volume,EOpenCloudsQuality::Balanced));
    const auto* Marched = Volume();
    TestTrue(TEXT("Economy cumulus"),Sky->SetRenderer(EOpenCloudsRenderer::Volume,EOpenCloudsQuality::Economy));
    TestTrue(TEXT("March cumulus at Economy"),Volume()==Marched);
    Changing.Preset = EOpenCloudsPreset::MarineLayer;
    TestTrue(TEXT("Marine at Economy"),Sky->SetForecast(Changing));
    TestTrue(TEXT("Shadow map for the marine layer"),Volume()!=Marched);
    Changing.Preset = EOpenCloudsPreset::Cumulonimbus;
    TestTrue(TEXT("Storm at Economy"),Sky->SetForecast(Changing));
    TestTrue(TEXT("March again after the marine layer"),Volume()==Marched);
    TestTrue(TEXT("Back to High"),Sky->SetRenderer(EOpenCloudsRenderer::Volume,EOpenCloudsQuality::High));
    FOpenCloudsForecast Clear;
    Clear.Preset = EOpenCloudsPreset::Clear;
    TestTrue(TEXT("Clear preset"),Sky->SetForecast(Clear));
    TestFalse(TEXT("Skip empty volume"),Sky->Clouds->IsVisible());
    TestFalse(TEXT("No liquid draw by default"),Sky->LiquidShell->IsVisible());
    Clear.Preset=EOpenCloudsPreset::MarineLayer;
    TestTrue(TEXT("Apply marine"),Sky->SetForecast(Clear));
    TestTrue(TEXT("Only one liquid volume"),Sky->Clouds->IsVisible() && !Sky->LiquidShell->IsVisible());
    Clear.Liquid.bSurfaceFog=true;
    TestTrue(TEXT("Add fog"),Sky->SetForecast(Clear));
    TestTrue(TEXT("Native plus fog"),Sky->Clouds->IsVisible() && Sky->LiquidShell->IsVisible());
    TestTrue(TEXT("Switch from marine volume"),Sky->SetRenderer(EOpenCloudsRenderer::Projection,EOpenCloudsQuality::Economy));
    TestTrue(TEXT("Portable liquid only"),!Sky->Clouds->IsVisible() && Sky->LiquidShell->IsVisible());
    Clear.Liquid.FogGramsPerCubicMetre=Clear.Liquid.PathGramsPerSquareMetre=0;
    TestTrue(TEXT("Dry clear column"),Sky->SetForecast(Clear));
    TestFalse(TEXT("Skip transparent draw"),Sky->LiquidShell->IsVisible());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenCloudsBrokenTest,"OpenClouds.Runtime.Broken",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOpenCloudsBrokenTest::RunTest(const FString& Parameters)
{
    auto* Sky = SpawnTestSky();
    if (!TestNotNull(TEXT("Weather actor"),Sky)) return false;
    ON_SCOPE_EXIT { Sky->Destroy(); };
    const FVector Origin = Sky->GetActorLocation();
    FOpenCloudsForecast Input;
    Input.Preset = EOpenCloudsPreset::Stratocumulus;
    Input.StartHour = 14;
    TestTrue(TEXT("Ordinary deck"),Sky->SetForecast(Input));
    TestFalse(TEXT("Opt in only"),Sky->SampleWeather(Origin).bBrokenDeck || Sky->Shafts->IsVisible());
    TestNull(TEXT("No light function by default"),Sky->Sun->LightFunctionMaterial.Get());
    const auto* Plain = Sky->Clouds->GetMaterial()->GetMaterial();
    const float Surface = Sky->Sun->CloudShadowOnSurfaceStrength;
    // A project can put its own light function on the sun.
    auto* Own = LoadObject<UMaterialInterface>(nullptr,TEXT("/OpenClouds/Native/M_SunBeams.M_SunBeams"));
    Sky->Sun->SetLightFunctionMaterial(Own);
    Sky->Sun->LightFunctionScale = FVector(77);
    Sky->Sun->LightFunctionFadeDistance = 4321;
    Sky->Sun->DisabledBrightness = .25f;
    Sky->RefreshSky();
    const auto Untouched = [&]
    {
        return Sky->Sun->LightFunctionMaterial.Get()==Own && Sky->Sun->LightFunctionScale==FVector(77) &&
            Sky->Sun->LightFunctionFadeDistance==4321.f && Sky->Sun->DisabledBrightness==.25f;
    };
    TestTrue(TEXT("Keep a project's light function"),Untouched());
    const float Daylight = Sky->Sun->Intensity;

    Input.Broken.bEnabled = true;
    Input.Broken.HazeRangeMetres = 40000;
    for (auto Mode : {EOpenCloudsRenderer::Volume,EOpenCloudsRenderer::Projection})
        for (auto Tier : {EOpenCloudsQuality::Economy,EOpenCloudsQuality::Balanced,EOpenCloudsQuality::High})
        {
            TestTrue(TEXT("Broken materials"),Sky->SetForecast(Input,60) && Sky->SetRenderer(Mode,Tier));
            const auto* Beam = Sky->Sun->LightFunctionMaterial.Get();
            if (!TestNotNull(TEXT("Light function"),Beam)) return false;
            TestTrue(TEXT("Light function domain"),Beam->GetMaterial()->MaterialDomain==MD_LightFunction);
            TestTrue(TEXT("Shafts"),Sky->Shafts->IsVisible());
        }
    // Low shadow quality turns light functions off. Shade must survive.
    auto* Tier = IConsoleManager::Get().FindConsoleVariable(TEXT("r.LightFunctionQuality"));
    const FString Saved = Tier->GetString();
    const float Portable = Sky->Sun->Intensity;
    Tier->SetWithCurrentPriority(0);
    TestTrue(TEXT("Low shadows"),Sky->Seek(60));
    TestTrue(TEXT("Mean light on the projection"),Sky->Sun->Intensity<.9f*Portable && Sky->Sun->Intensity>.1f*Portable);
    TestTrue(TEXT("Low shadows on the volume"),Sky->SetRenderer(EOpenCloudsRenderer::Volume,EOpenCloudsQuality::Balanced));
    TestEqual(TEXT("Shadow map takes over"),Sky->Sun->CloudShadowOnSurfaceStrength,1.f);
    Tier->SetWithCurrentPriority(*Saved);
    TestTrue(TEXT("Shadows return"),Sky->Seek(60) && Sky->Sun->LightFunctionMaterial!=nullptr);
    TestTrue(TEXT("Return to volume"),Sky->SetRenderer(EOpenCloudsRenderer::Volume,EOpenCloudsQuality::Balanced));
    TestTrue(TEXT("Different cloud"),Sky->Clouds->GetMaterial()->GetMaterial()!=Plain);
    TestEqual(TEXT("Only one ground shadow"),Sky->Sun->CloudShadowOnSurfaceStrength,0.f);
    TestTrue(TEXT("Sun is not dimmed as a whole"),Sky->Sun->Intensity>=Daylight);

    // The query spans sun and shade and follows the actor's origin.
    double Least = 1, Most = 0;
    for (int32 I=0; I<200; ++I)
    {
        const FVector P = Origin+FVector(I*9000.,I*-4000.,0);
        const auto State = Sky->SampleWeather(P);
        Least = FMath::Min(Least,State.CloudSunTransmission);
        Most = FMath::Max(Most,State.CloudSunTransmission);
        FOpenCloudsSample Moved;
        AOpenCloudSky::EvaluateWeather(Input,60,Origin+FVector(5,6,7),P+FVector(5,6,7),1,Moved);
        TestTrue(TEXT("Independent of the origin"),FMath::Abs(Moved.CloudSunTransmission-State.CloudSunTransmission)<1.e-6);
    }
    TestTrue(TEXT("Sun and shade"),Least<0.1 && Most>0.9);
    TestEqual(TEXT("Above the deck"),Sky->SampleWeather(Origin+FVector(0,0,300000)).CloudSunTransmission,1.);

    Input.Broken.HazeRangeMetres = 0;
    TestTrue(TEXT("Clear air"),Sky->SetForecast(Input,60));
    TestFalse(TEXT("Skip the haze draw"),Sky->Shafts->IsVisible());
    // A storm keeps its own cloud, and each switch restores the original state.
    auto Storm = Input;
    Storm.Preset = EOpenCloudsPreset::StormFront;
    TestTrue(TEXT("Storm"),Sky->SetForecast(Storm,60));
    TestFalse(TEXT("Storm keeps its cloud"),Sky->SampleWeather(Origin).bBrokenDeck);
    TestTrue(TEXT("Project light function restored"),Untouched());
    Input.Broken.bEnabled = false;
    TestTrue(TEXT("Restore"),Sky->SetForecast(Input));
    TestTrue(TEXT("Original cloud"),Sky->Clouds->GetMaterial()->GetMaterial()==Plain);
    TestEqual(TEXT("Original shadow strength"),Sky->Sun->CloudShadowOnSurfaceStrength,Surface);
    TestEqual(TEXT("Original sun"),Sky->Sun->Intensity,Daylight);

    Input.Broken.bEnabled = true;
    Input.Broken.Cover = 1.2;
    TestFalse(TEXT("Reject invalid cover"),Sky->SetForecast(Input));
    TestFalse(TEXT("Keep the last sky"),Sky->Forecast.Broken.bEnabled);
    Input.Broken.Cover = .6;
    Input.StartHour = 0;
    TestTrue(TEXT("Midnight"),Sky->SetForecast(Input));
    TestEqual(TEXT("No beam at night"),Sky->SampleWeather(Origin).CloudSunTransmission,0.);
    TestFalse(TEXT("No shafts at night"),Sky->Shafts->IsVisible());
    TestTrue(TEXT("Moonlight"),Sky->Moon->Intensity>0);
    return true;
}
#endif
