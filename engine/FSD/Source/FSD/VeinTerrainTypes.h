// Declare the stock FSD fields used by the probe. These editor stand-ins never ship.
#pragma once

#include "Engine/DataAsset.h"
#include "GameFramework/Actor.h"
#include "VeinCSGTypes.h"
#include "VeinCoopTypes.h"
#include "VeinTerrainTypes.generated.h"

class UStaticMesh;

UENUM(BlueprintType)
enum class ELandscapeCellFilter : uint8
{
    Any, Empty, Filled, Diggable, NotDiggable, Collidable, NotCollidable, Rubble, NotRubble
};

USTRUCT(BlueprintType)
struct FCSGRaycastHitInfo
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite)
    FVector Position = FVector::ZeroVector;

    UPROPERTY(BlueprintReadWrite)
    FVector Normal = FVector::ZeroVector;

    UPROPERTY(BlueprintReadWrite)
    int32 Material = 0;
};

USTRUCT(BlueprintType)
struct FPickaxeDigOperationData
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite)
    int32 OperationNumber = 0;

    UPROPERTY(BlueprintReadWrite)
    FVector HitPos = FVector::ZeroVector;

    UPROPERTY(BlueprintReadWrite)
    FVector Dir = FVector::ZeroVector;

    UPROPERTY(BlueprintReadWrite)
    float DigSize = 0;

    UPROPERTY(BlueprintReadWrite)
    AActor* Miner = nullptr;
};

USTRUCT(BlueprintType)
struct FTerrainLateJoinData
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite, Transient)
    TArray<FPickaxeDigOperationData> PickAxe;

    UPROPERTY(BlueprintReadWrite, Transient)
    int32 OperationCount = 0;
};

UCLASS(BlueprintType)
class UTerrainMaterial : public UTerrainMaterialCore
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintReadWrite)
    int32 HitsNeededToMine = 0;

    // Match the terrain material to the original inventory row.
    UPROPERTY(BlueprintReadOnly)
    UResourceData* ResourceData = nullptr;
};

UCLASS(BlueprintType)
class UTerrainMaterialsCollection : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintReadOnly)
    TArray<UTerrainMaterial*> Materials;
};

UCLASS(Blueprintable)
class ADeepCSGWorld : public AActor
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintReadWrite, Transient)
    FTerrainLateJoinData LateJoinData;

    // Use live material identities instead of hard references to editor placeholders.
    UPROPERTY(BlueprintReadOnly)
    UTerrainMaterialsCollection* TerrainMaterials = nullptr;

    // Read the first CSG cell matching the requested terrain filter.
    UFUNCTION(BlueprintCallable, BlueprintPure)
    bool Raycast(FVector Start, FVector Direction, float MaxDistance, FCSGRaycastHitInfo& HitInfo,
        ELandscapeCellFilter Filter) const { return false; }

    // Resolve a CSG material handle to its stock data asset.
    UFUNCTION(BlueprintCallable, BlueprintPure)
    UTerrainMaterial* BPGetTerrainMaterial(int32 Handle) const { return nullptr; }

    // Test whether a point lies inside solid terrain.
    UFUNCTION(BlueprintCallable, BlueprintPure)
    bool IsPointInsideTerrain(const FVector& Pos) const { return false; }

    // Resolve readiness before using the original player status channel.
    UFUNCTION(BlueprintCallable, BlueprintPure)
    bool InitialGenerationDone() const { return false; }

    // Report the amount of this ore that still occupies the generated terrain.
    UFUNCTION(BlueprintCallable)
    float FindTotalVolumeOfMaterialInWorld(UTerrainMaterial* Material) { return 0.0f; }

    // Commit queued terrain edits before another game-thread operation can enter.
    UFUNCTION(BlueprintCallable)
    void BaseLayerCommit(bool blocking, bool scheduleTesselation) {}

    // Apply a stock CSG builder operation using the supplied class and transform.
    UFUNCTION(BlueprintCallable)
    void CarveWithCSGBuild(TSubclassOf<ACSGBuilder> CSGModel, const FTransform& Transform) {}

    // Submit a synchronized stock collider carve with the finest stock cell size.
    UFUNCTION(BlueprintCallable)
    void CarveWithMeshUsingTransform(UStaticMesh* StaticMesh, UTerrainMaterial* Material,
        ECarveFilterType CarveFilter, const FTransform& Transform, float ExpensiveNoise,
        EPreciousMaterialOptions Precious, CarveOptionsCellSize CarverSize) {}
};
