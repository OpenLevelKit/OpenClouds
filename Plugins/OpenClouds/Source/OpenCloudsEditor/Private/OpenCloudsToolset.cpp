#include "OpenCloudsToolset.h"

#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ScopedTransaction.h"
#include "ToolsetRegistry/UToolsetRegistry.h"

namespace
{
FCloudReport WeatherError(const TCHAR* Message)
{
    FCloudReport Report;
    Report.Error = Message;
    return Report;
}

UWorld* WeatherWorld()
{
    if (!GEditor) return nullptr;
    return GEditor->PlayWorld ? GEditor->PlayWorld.Get() : GEditor->GetEditorWorldContext().World();
}

AOpenCloudSky* FindSky(const FString& Id)
{
    if (auto* World = WeatherWorld())
        for (TActorIterator<AOpenCloudSky> It(World); It; ++It)
            if (It->GetPathName()==Id) return *It;
    return nullptr;
}
}

void UOpenCloudsToolset::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    UToolsetRegistry::RegisterToolsetClass(StaticClass());
}

void UOpenCloudsToolset::Deinitialize()
{
    ClearPreview();
    UToolsetRegistry::UnregisterToolsetClass(StaticClass());
    Super::Deinitialize();
}

void UOpenCloudsToolset::ClearPreview()
{
    if (Preview.IsValid()) Preview->Destroy();
    Preview.Reset();
}

FCloudReport UOpenCloudsToolset::Describe(const AOpenCloudSky* Sky) const
{
    FCloudReport Result;
    Result.Id = Sky->GetPathName();
    Result.bPlaying = GEditor && GEditor->PlayWorld;
    Result.bPreview = Preview.Get()==Sky;
    Result.bVolume = Sky->UsesVolume();
    Result.bEarthLighting = Sky->UsesEarthLighting();
    Result.Seconds = Sky->WeatherSeconds;
    Result.Weather = Sky->SampleWeather(Sky->GetActorLocation());
    return Result;
}

TArray<FCloudReport> UOpenCloudsToolset::ListClouds()
{
    TArray<FCloudReport> Results;
    if (auto* World = WeatherWorld())
        if (auto* Tool = GEditor->GetEditorSubsystem<UOpenCloudsToolset>())
            for (TActorIterator<AOpenCloudSky> It(World); It; ++It)
                Results.Add(Tool->Describe(*It));
    return Results;
}

FCloudReport UOpenCloudsToolset::PlanClouds(const FOpenCloudsForecast& Forecast, double Seconds,
                                            FVector Offset, double Exposure)
{
    FCloudReport Result;
    if (!AOpenCloudSky::EvaluateWeather(Forecast,Seconds,FVector::ZeroVector,Offset,Exposure,Result.Weather))
        return WeatherError(TEXT("Check forecast, seconds, centimetre offset and exposure between 0 and 1."));
    Result.Seconds = Seconds;
    return Result;
}

FOpenCloudsPath UOpenCloudsToolset::PlanCloudPath(const FOpenCloudsForecast& Forecast,
                                                  FVector StartCm, FVector EndCm, double Seconds)
{
    return AOpenCloudSky::EvaluateLiquidPath(Forecast,FVector::ZeroVector,StartCm,EndCm,Seconds);
}

FCloudReport UOpenCloudsToolset::SampleClouds(const FString& Id, double Seconds, FVector Position, double Exposure)
{
    auto* Sky = FindSky(Id);
    auto* Tool = GEditor ? GEditor->GetEditorSubsystem<UOpenCloudsToolset>() : nullptr;
    if (!Sky || !Tool) return WeatherError(TEXT("List skies in the active world first."));
    auto Result = Tool->Describe(Sky);
    if (!Sky->SampleAt(Seconds,Position,Exposure,Result.Weather))
        return WeatherError(TEXT("Check position, seconds and exposure between 0 and 1."));
    Result.Seconds = Seconds;
    return Result;
}

FCloudReport UOpenCloudsToolset::PreviewClouds(const FOpenCloudsForecast& Forecast, double Seconds)
{
    if (!GEditor || GEditor->PlayWorld) return WeatherError(TEXT("Preview outside Play."));
    auto* Tool = GEditor->GetEditorSubsystem<UOpenCloudsToolset>();
    auto* World = WeatherWorld();
    if (!Tool || !World) return WeatherError(TEXT("An active editor world is required."));
    const auto Plan = PlanClouds(Forecast,Seconds,FVector::ZeroVector);
    if (!Plan.Error.IsEmpty()) return Plan;
    for (TActorIterator<AOpenCloudSky> It(World); It; ++It)
        if (*It!=Tool->Preview.Get()) return WeatherError(TEXT("Preview in a world without a placed OpenCloudSky."));
    FActorSpawnParameters Params;
    Params.ObjectFlags = RF_Transient | RF_DuplicateTransient;
    Params.bTemporaryEditorActor = true;
    auto* Sky = World->SpawnActor<AOpenCloudSky>(Params);
    if (!Sky) return WeatherError(TEXT("Could not spawn preview."));
    if (!Sky->IsWeatherReady() || !Sky->SetForecast(Forecast,Seconds))
    {
        Sky->Destroy();
        return WeatherError(TEXT("Check sky materials and settings."));
    }
    Tool->ClearPreview();
    Tool->Preview = Sky;
    return Tool->Describe(Sky);
}

FCloudReport UOpenCloudsToolset::ApplyClouds(const FString& Id, const FOpenCloudsForecast& Forecast, double Seconds)
{
    if (!GEditor || GEditor->PlayWorld) return WeatherError(TEXT("Apply outside Play."));
    auto* Tool = GEditor->GetEditorSubsystem<UOpenCloudsToolset>();
    auto* Sky = FindSky(Id);
    if (!Tool || !Sky) return WeatherError(TEXT("List skies in the active editor world first."));
    const auto Plan = PlanClouds(Forecast,Seconds,FVector::ZeroVector);
    if (!Plan.Error.IsEmpty()) return Plan;
    const bool bPlaced = !Sky->HasAnyFlags(RF_Transient);
    FScopedTransaction Undo(NSLOCTEXT("OpenClouds","ChangeSky","Set OpenClouds forecast"),bPlaced);
    if (bPlaced) Sky->Modify();
    if (!Sky->SetForecast(Forecast,Seconds)) return WeatherError(TEXT("Invalid forecast."));
    GEditor->RedrawLevelEditingViewports();
    return Tool->Describe(Sky);
}

FCloudReport UOpenCloudsToolset::SetCloudLighting(const FString& Id, bool Enabled)
{
    if (!GEditor || GEditor->PlayWorld) return WeatherError(TEXT("Change lighting outside Play."));
    auto* Tool = GEditor->GetEditorSubsystem<UOpenCloudsToolset>();
    auto* Sky = FindSky(Id);
    if (!Tool || !Sky) return WeatherError(TEXT("List skies in the active editor world first."));
    if (Enabled && (!Sky->UsesVolume() || !Sky->bManageSunAndSkyLight))
        return WeatherError(TEXT("Earth lighting requires managed lights on the native renderer."));
    if (Sky->bEarthLighting == Enabled) return Tool->Describe(Sky);
    const bool bPlaced = !Sky->HasAnyFlags(RF_Transient);
    FScopedTransaction Undo(NSLOCTEXT("OpenClouds","LightSky","Set OpenClouds lighting"),bPlaced);
    if (bPlaced) Sky->Modify();
    Sky->SetEarthLighting(Enabled);
    GEditor->RedrawLevelEditingViewports();
    return Tool->Describe(Sky);
}

bool UOpenCloudsToolset::DiscardClouds(const FString& Id)
{
    if (!GEditor || GEditor->PlayWorld) return false;
    auto* Tool = GEditor->GetEditorSubsystem<UOpenCloudsToolset>();
    if (!Tool || !Tool->Preview.IsValid() || Tool->Preview.Get()!=FindSky(Id)) return false;
    Tool->ClearPreview();
    return true;
}
