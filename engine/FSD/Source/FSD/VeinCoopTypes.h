// Declare stock player, mission status and inventory interfaces for the editor.
#pragma once

#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "VeinCoopTypes.generated.h"

// Reflected authoring declarations only. The running game owns the actual pickaxe and its RPC.
UCLASS(BlueprintType)
class APickaxeItem : public AActor
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable)
    void Server_DigBlock(FVector carvePos, FVector carveDirection, int32 TerrainMaterial, bool isSpecial) {}
};

UCLASS(BlueprintType)
class UInventoryComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintReadOnly)
    APickaxeItem* MiningItem = nullptr;
};

UCLASS(BlueprintType)
class AFSDPlayerState : public APlayerState
{
    GENERATED_BODY()

public:
    // Read the stock fields carried by this player's existing network identity.
    UPROPERTY(BlueprintReadOnly)
    FString LevelGenerationState;

    UPROPERTY(BlueprintReadOnly)
    float FractionLevelGenerated = 0.0f;

    UPROPERTY(BlueprintReadOnly)
    APawn* PlayerCharacter = nullptr;
};

UCLASS(BlueprintType)
class AFSDPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    // Send a status label over the calling player's stock owned connection.
    UFUNCTION(BlueprintCallable)
    void Server_SetGenerationStatus(const FString& Status, float Fraction) {}
};
