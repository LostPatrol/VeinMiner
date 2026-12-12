// Declare stock player, mission status and inventory interfaces for the editor.
#pragma once

#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "VeinCoopTypes.generated.h"

UCLASS(BlueprintType)
class UResourceData : public UPrimaryDataAsset
{
    GENERATED_BODY()
};

// Stock pickups already have replicated classes on unmodified clients.
UCLASS()
class AResourceChunk : public AActor
{
    GENERATED_BODY()
};

UCLASS()
class ACaveWorm : public AActor
{
    GENERATED_BODY()

public:
    // Reuse the game's drop factory so fractional overflow remains collectible.
    UFUNCTION(BlueprintCallable, meta=(WorldContext="WorldContext"))
    static AResourceChunk* SpawnResource(UObject* WorldContext, UResourceData* Data, float Size,
        FTransform Transform, FVector Impulse, FVector DropOffset) { return nullptr; }
};

UCLASS(BlueprintType)
class UCappedResource : public UObject
{
    GENERATED_BODY()

public:
    // Preserve the original carrying limit and resource update notifications.
    UPROPERTY(BlueprintReadOnly)
    float currentAmount = 0.0f;

    UPROPERTY(BlueprintReadOnly)
    float MaxAmount = 0.0f;

    UFUNCTION(BlueprintCallable)
    float Add(float amount) { return 0.0f; }
};

UCLASS(BlueprintType)
class UResourcesComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    // Initialize the original inventory row on its authoritative copy.
    UFUNCTION(BlueprintCallable)
    UCappedResource* GetResource(UResourceData* Data, bool createIfAmountIsZero) { return nullptr; }
};

UCLASS(BlueprintType)
class UPlayerResourceComponent : public UResourcesComponent
{
    GENERATED_BODY()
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

    // Obtain the actual chain owner's backpack on the listen server.
    UFUNCTION(BlueprintCallable, BlueprintPure)
    UPlayerResourceComponent* GetPlayerResourceComponent() { return nullptr; }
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
