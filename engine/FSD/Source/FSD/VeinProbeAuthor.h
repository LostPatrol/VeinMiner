// Declare the editor commandlet that builds and packs the diagnostic Blueprint.
#pragma once

#include "Commandlets/Commandlet.h"
#include "VeinProbeAuthor.generated.h"

UCLASS()
class UVeinProbeAuthorCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    // Generate authored assets or filter the cooked asset registry.
    int32 Main(const FString& Params) override;
};
