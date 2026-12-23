#pragma once
#include "CoreMinimal.h"
#include "Contracts/MaterialTransaction.h"
#include "experiment/Trees/TreeCutRules.h"

struct FTreeMaterialState
{
    experiment::material::GeometryKey Key;
    experiment::TreeMaterial Wood;
    TArray<uint64> RegionIds;
};

struct FTreeRegionSample
{
    uint64 Region{};
    TArray<FVector> LocalCm;
    TArray<int32> Indices;
    double VolumeCm3{};
};

enum class ETreeMotion : uint8 { Stationary, Fall, Separate, Drop, Settled };
enum class ETreeBlock : uint8 { None, Supporting, Character, Obstacle, Unresolved };

struct FTreeMotionState
{
    ETreeMotion Mode{};
    ETreeBlock Block{};
    FVector Direction{};
    double Remaining{}, RetrySeconds{}; // radians during fall, cm during separation
};

struct FTreeMotionSample
{
    experiment::material::GeometryKey Key;
    FTransform Begin=FTransform::Identity, End=FTransform::Identity;
    uint64 Lineage{};
    TArray<FTreeRegionSample> Regions;
    FTransform Sample(double Alpha) const;
    double TravelCm{};
    FTreeMotionState Next;
    FVector PivotLocal{};
    bool bStump{}, bFallen{}, bUnresolved{}, bBlocked{};
    double BurnScale{1};
    FVector SupportPointCm{};
};

struct FTreeMotionSpan
{
    double Seconds{};
    TArray<FTreeMotionSample> Trees;
};

struct FTreeShapeChange
{
    experiment::material::GeometryKey Key;
    double Scale{1};
};

struct FTreeBurnVolume
{
    uint64 Lineage{}, Region{};
    double VolumeCm3{};
};

struct FTreeEnvironmentRequest
{
    experiment::material::ContactPrefix Prefix;
    uint64 Revision{};
    std::optional<uint64> PendingPatch;
    TArray<FTreeShapeChange> Burn;
    TArray<FTreeBurnVolume>* BurnVolumes{};
};
