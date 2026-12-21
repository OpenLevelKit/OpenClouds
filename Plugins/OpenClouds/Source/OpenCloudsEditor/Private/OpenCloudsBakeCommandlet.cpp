#include "OpenCloudsBakeCommandlet.h"

#include "AssetCompilingManager.h"
#include "CloudNoise.h"
#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

namespace
{
template<class T>
T* MakeTexture(const TCHAR* Folder, const TCHAR* Name)
{
    UPackage* Package = CreatePackage(*(FString(Folder)+Name));
    Package->FullyLoad();
    auto* Texture = NewObject<T>(Package,Name,RF_Public|RF_Standalone);
    Texture->PreEditChange(nullptr);
    return Texture;
}

bool WriteTexture(UTexture* Texture, TextureCompressionSettings Format)
{
    Texture->CompressionSettings = Format;
    Texture->SRGB = false;
    Texture->NeverStream = true;
    Texture->MipGenSettings = TMGS_SimpleAverage;
    Texture->PostEditChange();
    FAssetCompilingManager::Get().FinishAllCompilation();
    auto* Package = Texture->GetOutermost();
    const auto Path = FPackageName::LongPackageNameToFilename(Package->GetName(),FPackageName::GetAssetPackageExtension());
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public|RF_Standalone;
    return UPackage::SavePackage(Package,Texture,*Path,Args);
}
}

UOpenCloudsBakeCommandlet::UOpenCloudsBakeCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UOpenCloudsBakeCommandlet::Main(const FString& Params)
{
    using namespace OpenClouds::Noise;
    auto* Volume = MakeTexture<UVolumeTexture>(TEXT("/OpenClouds/Native/"),TEXT("T_Vapour"));
    TArray<Pixel> Pixels;
    Pixels.SetNumUninitialized(VolumeSize*VolumeSize*VolumeSize);
    for (int32 Z=0; Z<VolumeSize; ++Z)
    for (int32 Y=0; Y<VolumeSize; ++Y)
    for (int32 X=0; X<VolumeSize; ++X)
        Pixels[X+VolumeSize*(Y+Z*VolumeSize)] = Shape({(X+13.5)/VolumeSize,(Y+0.5)/VolumeSize,(Z+0.5)/VolumeSize});
    Volume->Source.Init(VolumeSize,VolumeSize,VolumeSize,1,TSF_BGRA8,reinterpret_cast<const uint8*>(Pixels.GetData()));
    if (!WriteTexture(Volume, TC_EditorIcon)) return 1;
    Pixels.SetNumUninitialized(MapSize*MapSize);
    for (int32 Y=0; Y<MapSize; ++Y)
    for (int32 X=0; X<MapSize; ++X)
        Pixels[X+Y*MapSize] = Weather({(X+0.5)/MapSize,(Y+0.5)/MapSize,0.346});
    auto* Map = MakeTexture<UTexture2D>(TEXT("/OpenClouds/Sky/"),TEXT("T_Weather"));
    Map->Source.Init(MapSize,MapSize,1,1,TSF_BGRA8,reinterpret_cast<const uint8*>(Pixels.GetData()));
    // Four independent linear fields. Keep all channels and use a quarter
    // of the RGBA8 memory on platforms with BC7 support.
    if (!WriteTexture(Map, TC_BC7)) return 1;
    UE_LOG(LogTemp,Display,TEXT("OpenClouds generated a %d^3 shape volume and %d^2 weather basis."),VolumeSize,MapSize);
    return 0;
}
