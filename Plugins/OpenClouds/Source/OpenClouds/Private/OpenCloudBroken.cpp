#include "OpenCloudSky.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/Float16.h"
#include "OpenCloudParameters.h"
#include "TextureResource.h"

using OpenClouds::Private::Four;

namespace
{
// Every sky shares one immutable copy. The forecast reads the same numbers.
UTexture2D* SunFieldMap()
{
    static TWeakObjectPtr<UTexture2D> Shared;
    if (auto* Existing = Shared.Get()) return Existing;
    constexpr int32 Size = OpenClouds::SunField::Size;
    auto* Map = UTexture2D::CreateTransient(Size,Size,PF_R16F,TEXT("OpenCloudsSunField"));
    if (!Map) return nullptr;
    Map->SRGB = false;
    Map->Filter = TF_Trilinear;
    Map->AddressX = Map->AddressY = TA_Wrap;
    Map->NeverStream = true;
    const auto& Field = OpenClouds::SunField::Get();
    TArray<float> Level;
    Level.SetNumUninitialized(Size*Size);
    for (int32 Y=0; Y<Size; ++Y)
        for (int32 X=0; X<Size; ++X) Level[Y*Size+X] = float(Field.Texel(X,Y));
    // Level zero is exact and lights the ground. The projected sky filters
    // distant cloud with the others.
    auto& Mips = Map->GetPlatformData()->Mips;
    for (int32 N=Size, I=0; N>=16; N/=2, ++I)
    {
        if (I>0)
        {
            Mips.Add(new FTexture2DMipMap(N,N,1));
            for (int32 Y=0; Y<N; ++Y)
                for (int32 X=0; X<N; ++X)
                    Level[Y*N+X] = 0.25f*(Level[4*Y*N+2*X]+Level[4*Y*N+2*X+1]+
                        Level[(4*Y+2)*N+2*X]+Level[(4*Y+2)*N+2*X+1]);
        }
        auto& Bulk = Mips[I].BulkData;
        Bulk.Lock(LOCK_READ_WRITE);
        auto* Out = reinterpret_cast<FFloat16*>(Bulk.Realloc(int64(N)*N*sizeof(FFloat16)));
        for (int32 K=0; K<N*N; ++K) Out[K] = FFloat16(Level[K]);
        Bulk.Unlock();
    }
    Map->UpdateResource();
    Shared = Map;
    return Map;
}

// Low shadow quality turns every light function off.
bool LightFunctionsEnabled()
{
    static const auto* Tier = IConsoleManager::Get().FindTConsoleVariableDataInt(TEXT("r.LightFunctionQuality"));
    return !Tier || Tier->GetValueOnGameThread()>0;
}

UMaterialInstanceDynamic* Load(AActor* Owner, const TCHAR* Path)
{
    auto* Parent = LoadObject<UMaterialInterface>(nullptr,Path);
    if (!Parent) UE_LOG(LogTemp,Error,TEXT("OpenClouds missing material %s. Check the cook directories."),Path);
    return Parent ? UMaterialInstanceDynamic::Create(Parent,Owner) : nullptr;
}
}

double AOpenCloudSky::SunWindowCm() const
{
    const float Metres = FMath::IsFinite(SunlightWindowMetres) ? FMath::Clamp(SunlightWindowMetres,0.f,32768.f) : 0.f;
    return 100.*(Metres>0 ? FMath::Max(Metres,512.f) :
        GetWorld()->GetFeatureLevel()>=ERHIFeatureLevel::SM5 ? 0. : 4096.);
}

// Called while the light is about to be recreated. Everything that moves
// afterwards is a material parameter or the transform, which is cheap.
void AOpenCloudSky::ConfigureBroken()
{
    Shafts->SetVisibility(false);
    BeamMaterial = nullptr;
    if (!bBroken)
    {
        if (!bSunBorrowed) return; // Never touch a project's own light function.
        bSunBorrowed = false;
        Sun->SetLightFunctionMaterial(SunState.Function);
        Sun->LightFunctionScale = SunState.Scale;
        Sun->LightFunctionFadeDistance = SunState.Fade;
        Sun->DisabledBrightness = SunState.Dim;
        Sun->CloudShadowRaySampleCountScale = SunState.Rays;
        Sun->SetRelativeLocation(SunState.Place);
        SunState = {};
        return;
    }
    if (!bSunBorrowed)
    {
        bSunBorrowed = true;
        // A level saved or copied with a broken deck still holds our values.
        const auto* Old = Cast<UMaterialInstanceDynamic>(Sun->LightFunctionMaterial);
        const bool Ours = Old && Old->Parent && Old->Parent->GetPathName().StartsWith(TEXT("/OpenClouds/"));
        const auto* From = Ours ? GetDefault<UDirectionalLightComponent>() : Sun.Get();
        SunState.Function = From->LightFunctionMaterial;
        SunState.Scale = From->LightFunctionScale;
        SunState.Fade = From->LightFunctionFadeDistance;
        SunState.Dim = From->DisabledBrightness;
        SunState.Rays = From->CloudShadowRaySampleCountScale;
        SunState.Place = From->GetRelativeLocation();
    }
    bLightFunctions = LightFunctionsEnabled();
    const bool Beams = bCloudShadows && bLightFunctions;
    Sun->CloudShadowRaySampleCountScale = 1.f;
    Sun->SetRelativeLocation(FVector::ZeroVector);

    SunFieldTexture = SunFieldMap();
    const double Window = SunWindowCm();
    BeamMaterial = Load(this,Window>0 ? TEXT("/OpenClouds/Sky/M_SunWindow.M_SunWindow") :
                                       TEXT("/OpenClouds/Native/M_SunBeams.M_SunBeams"));
    ShaftMaterial = Load(this,bNative ? TEXT("/OpenClouds/Native/M_SunShafts.M_SunShafts") :
                                        TEXT("/OpenClouds/Sky/M_SunShafts.M_SunShafts"));
    Shafts->SetStaticMesh(SkyDome->GetStaticMesh());
    Shafts->SetMaterial(0,ShaftMaterial);
    auto* Cloud = bNative ? VolumeMaterial.Get() : SkyMaterial.Get();
    for (auto* M : {BeamMaterial.Get(),ShaftMaterial.Get(),Cloud})
        if (M) M->SetTextureParameterValue(TEXT("SunField"),SunFieldTexture);
    Sun->SetLightFunctionMaterial(Beams ? BeamMaterial.Get() : nullptr);
    Sun->LightFunctionScale = FVector(Window>0 ? Window : 1024.);
    // A window repeats past its edge. Fade to the mean light before that,
    // allowing for the steps in which the window follows the observer.
    Sun->LightFunctionFadeDistance = Window>0 ? float(Window*(0.5-1./32)) : 2.e7f;
    MeanBeam = -1.f;
    Sun->DisabledBrightness = 1.f;
    // The light function shades the ground at the resolution of the field.
    // The coarse map then only reaches the atmosphere and economy clouds.
    // Without light functions it is the only shade the ground can get.
    Sun->CloudShadowOnSurfaceStrength = bLightFunctions ? 0.f : 1.f;
    Sun->CloudShadowOnAtmosphereStrength = 1.f;
}

// Average light through the deck. Returns true after a visible change.
bool AOpenCloudSky::RefreshMeanBeam(const OpenClouds::Frame& F)
{
    const auto& B = F.broken;
    const FVector4 Key(F.sun.z,B.threshold,B.extinction,B.depth/B.repeat);
    if (F.sun.z<=0 || !bCloudShadows || (MeanBeam>=0 && FMath::Abs(Key.X-MeanKey.X)<=0.02 &&
        Key.Y==MeanKey.Y && Key.Z==MeanKey.Z && Key.W==MeanKey.W)) return false;
    MeanKey = Key;
    const float Mean = float(B.MeanTransmission(F.sun.x,F.sun.y,F.sun.z));
    if (FMath::Abs(Mean-MeanBeam)<=0.03f) return false;
    MeanBeam = Mean;
    return true;
}

void AOpenCloudSky::UpdateBroken(const OpenClouds::Frame& F, const FVector& Eye)
{
    if (!IsWeatherReady()) return;
    if (bLightFunctions!=LightFunctionsEnabled())
    {
        RefreshSky(); // The shadow quality changed.
        return;
    }
    const auto& B = F.broken;
    const FVector Origin = GetActorLocation();
    const auto Layer = Four(B.base,B.depth,1/B.repeat,B.extinction);
    const auto Rank = Four(B.threshold,OpenClouds::BrokenDeck::Rim,B.driftX,B.driftY);
    const auto Solar = Four(F.sun.x,F.sun.y,F.sun.z,F.daylight);
    const double Samples = Quality==EOpenCloudsQuality::Economy ? 12 : Quality==EOpenCloudsQuality::High ? 40 : 24;
    auto* Cloud = bNative ? VolumeMaterial.Get() : SkyMaterial.Get();
    for (auto* M : {BeamMaterial.Get(),ShaftMaterial.Get(),Cloud})
    {
        M->SetVectorParameterValue(TEXT("Layer"),Layer);
        M->SetVectorParameterValue(TEXT("Rank"),Rank);
        M->SetVectorParameterValue(TEXT("Sun"),Solar);
        M->SetVectorParameterValue(TEXT("OriginCm"),Four(Origin.X,Origin.Y,Origin.Z,Samples));
    }
    if (const double Window = SunWindowCm(); Window>0)
    {
        // Light function UVs measure the light's Z and Y axes. Put the light at
        // the corner so the atlas tile covers one window centred on the observer.
        // The step keeps the texels at the same places in the world.
        const FQuat Turn = Sun->GetComponentQuat();
        const FVector U = Turn.GetAxisZ(), V = Turn.GetAxisY();
        const FVector Local = Eye-Origin;
        const double Step = Window/16;
        const double A = (FMath::RoundToDouble((Local|U)/Step)-8)*Step;
        const double C = (FMath::RoundToDouble((Local|V)/Step)-8)*Step;
        const FVector Corner = A*U+C*V;
        Sun->SetWorldLocation(Origin+Corner);
        // This recreates the light, so it ignores small changes.
        if (bLightFunctions && RefreshMeanBeam(F)) Sun->SetLightFunctionDisabledBrightness(MeanBeam);
        // The tile holds one value per ray and cannot tell what is above the
        // deck. Clear it as the observer climbs through. Distant ground keeps its mean.
        const double Inside = FMath::Clamp((Local.Z*.01-B.base)/B.depth,0.,1.);
        BeamMaterial->SetVectorParameterValue(TEXT("Layer"),Four(B.base,B.depth,1/B.repeat,B.extinction*(1-Inside)));
        BeamMaterial->SetVectorParameterValue(TEXT("Corner"),Four(Corner.X*.01,Corner.Y*.01,Corner.Z*.01));
        BeamMaterial->SetVectorParameterValue(TEXT("AxisU"),Four(U.X*Window*.01,U.Y*Window*.01,U.Z*Window*.01));
        BeamMaterial->SetVectorParameterValue(TEXT("AxisV"),Four(V.X*Window*.01,V.Y*Window*.01,V.Z*Window*.01));
    }
    const bool Lit = B.haze>0 && F.sun.z>-0.1 && Eye.Z-Origin.Z<100*B.base;
    Shafts->SetVisibility(Lit);
    if (Lit)
    {
        const FLinearColor Beam = PortableSun(F); // The native material reads the atmosphere.
        ShaftMaterial->SetVectorParameterValue(TEXT("Beam"),Four(Beam.R,Beam.G,Beam.B,bCloudShadows ? 1 : 0));
        // Mean radiance of the projected sky, in the units of its horizon.
        const auto Sky = [&](double Night, double Day, double Dusk)
        {
            const double Clear = Night+(Day-Night)*F.daylight;
            return 0.55*(Clear+(Dusk-Clear)*F.twilight);
        };
        ShaftMaterial->SetVectorParameterValue(TEXT("Ambient"),
            Four(Sky(.020,.51,.45),Sky(.034,.74,.24),Sky(.067,.93,.18)));
        ShaftMaterial->SetVectorParameterValue(TEXT("Haze"),Four(B.haze,0.95,0.65,F.twilight));
        ShaftMaterial->SetVectorParameterValue(TEXT("Gain"),Four(1,1));
    }
}
