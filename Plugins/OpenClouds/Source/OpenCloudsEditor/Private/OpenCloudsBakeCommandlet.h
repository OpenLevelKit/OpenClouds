#pragma once

#include "Commandlets/Commandlet.h"
#include "OpenCloudsBakeCommandlet.generated.h"

/** Regenerate the built-in cloud noise textures in a disposable authoring checkout. */
UCLASS()
class UOpenCloudsBakeCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UOpenCloudsBakeCommandlet();
    virtual int32 Main(const FString& Params) override;
};
