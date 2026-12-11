// Declare the reflected stock CSG settings used to author a material-masked probe.
#pragma once

#include "Components/SceneComponent.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Actor.h"
#include "VeinCSGTypes.generated.h"

UCLASS(BlueprintType)
class FSDENGINE_API UTerrainMaterialCore : public UPrimaryDataAsset
{
    GENERATED_BODY()
};

UENUM(BlueprintType)
enum class EBinaryComb : uint8 { Empty, Unchanged, Replace, Burn, BiomeRock };

UENUM(BlueprintType)
enum class EEmptyBinaryComb : uint8 { Empty, Replace };

UENUM(BlueprintType)
enum class EPattern : uint8 { Specific, Precious };

// Keep the serialized enum names used by stock collider operations.
UENUM(BlueprintType)
enum class ECarveFilterType : uint8 { ReplaceAll, ReplaceEmpty, ReplaceSolid, ReplaceEphemeral };

UENUM(BlueprintType)
enum class EPreciousMaterialOptions : uint8 { TurnIntoGems, LeaveUntouched, Ignore };

UENUM(BlueprintType)
enum class CarveOptionsCellSize : uint8 { CARVE_CELL_SIZE_25, CARVE_CELL_SIZE_50, CARVE_CELL_SIZE_100, CARVE_CELL_SIZE_200 };

USTRUCT(BlueprintType)
struct FBinaryMatProperties
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere)
    EBinaryComb Result = EBinaryComb::Unchanged;

    UPROPERTY(EditAnywhere)
    UTerrainMaterialCore* Material = nullptr;
};

USTRUCT(BlueprintType)
struct FEmptyBinaryMatProperties
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere)
    EEmptyBinaryComb Result = EEmptyBinaryComb::Empty;

    UPROPERTY(EditAnywhere)
    UTerrainMaterialCore* Material = nullptr;
};

USTRUCT(BlueprintType)
struct FBinaryMatPatterns
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere)
    EPattern PatternType = EPattern::Specific;

    UPROPERTY(EditAnywhere)
    UTerrainMaterialCore* PatternMaterial = nullptr;

    UPROPERTY(EditAnywhere)
    FBinaryMatProperties ReplaceWith;
};

USTRUCT(BlueprintType)
struct FBinaryTerrainMaterialCombiner
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere)
    FEmptyBinaryMatProperties IfEmpty;

    UPROPERTY(EditAnywhere)
    FBinaryMatProperties IfSolid;

    UPROPERTY(EditAnywhere)
    TArray<FBinaryMatPatterns> Patterns;
};

USTRUCT(BlueprintType)
struct FMeshBoxProperties
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere)
    FVector HalfSize = FVector::ZeroVector;

    UPROPERTY(EditAnywhere)
    int32 BevelSegments = 0;

    UPROPERTY(EditAnywhere)
    float BevelSize = 0;
};

USTRUCT(BlueprintType)
struct FMeshBaseProperties
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere)
    bool Enabled = true;
};

USTRUCT(BlueprintType)
struct FConvexNoiseProperties
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere)
    float Amplitude = 0;

    UPROPERTY(EditAnywhere)
    float GridSize = 0;

    UPROPERTY(EditAnywhere)
    int32 Seed = 0;
};

UCLASS(Blueprintable, meta=(BlueprintSpawnableComponent))
class FSDENGINE_API UCSGBuilderBaseSceneComponent : public USceneComponent
{
    GENERATED_BODY()
};

UCLASS(Blueprintable, meta=(BlueprintSpawnableComponent))
class FSDENGINE_API UCSGBaseComponent : public UCSGBuilderBaseSceneComponent
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere)
    FMeshBaseProperties BaseProperties;
};

UCLASS(Blueprintable, meta=(BlueprintSpawnableComponent))
class FSDENGINE_API UCSGGroupComponent : public UCSGBaseComponent
{
    GENERATED_BODY()
};

UCLASS(Abstract, Blueprintable, meta=(BlueprintSpawnableComponent))
class FSDENGINE_API USimpleMeshWithCachedTreeComponent : public UCSGBaseComponent
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere)
    FBinaryTerrainMaterialCombiner Materials;

    UPROPERTY(EditAnywhere)
    bool InvertCSG = false;
};

UCLASS(Blueprintable, meta=(BlueprintSpawnableComponent))
class FSDENGINE_API UConvexMeshWithCachedTreeComponent : public USimpleMeshWithCachedTreeComponent
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere)
    FConvexNoiseProperties Noise;
};

UCLASS(Blueprintable, meta=(BlueprintSpawnableComponent))
class FSDENGINE_API UCSGBoxComponent : public UConvexMeshWithCachedTreeComponent
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere)
    FMeshBoxProperties Properties;
};

UCLASS(Blueprintable)
class FSDENGINE_API ACSGBuilder : public AActor
{
    GENERATED_BODY()

public:
    // Give the author a native group for attaching the diagnostic box template.
    ACSGBuilder();

    UPROPERTY(EditAnywhere, Instanced)
    UCSGGroupComponent* CSGRoot;
};
