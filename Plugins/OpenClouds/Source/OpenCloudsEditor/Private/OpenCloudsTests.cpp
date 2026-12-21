#include "OpenCloudSky.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Editor.h"
#include "Engine/World.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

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
    TestEqual(TEXT("Restore size"),Sky->Sun->LightSourceAngle,1.15f);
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
#endif
