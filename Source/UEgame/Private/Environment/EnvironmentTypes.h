#pragma once
#include "Combat/CombatWorldBindings.h"
#include "Environment/GrassPatchActor.h"
#include "experiment/Environment/EnvironmentOutcomeRules.h"

struct FEnvironmentDriverLease
{
    uint64 Run{}, Recovery{}, Epoch{}, Generation{};
    bool operator==(const FEnvironmentDriverLease&) const = default;
};

struct FEnvironmentReady
{
    uint64 Run{}, Recovery{}, Token{}, Epoch{}, OutcomeRevision{}, LayoutRevision{}, NavRevision{};
    bool operator==(const FEnvironmentReady&) const = default;
};

enum class EEnvironmentMode : uint8 { Inactive, Live, Settling, Sealed, Standby };
enum class EEnvironmentStage : uint8 { Idle, SettlingOldEra, PreparingLayout, WaitingReady, Ready, Open, Failed, Cancelled };

struct FEnvironmentRegionBinding
{
    experiment::material::GeometryKey Key;
    experiment::EnvironmentRegionId Origin;
    bool operator==(const FEnvironmentRegionBinding&) const = default;
};

struct FEnvironmentRuntime
{
    FEnvironmentDriverLease Lease;
    experiment::EnvironmentClock Clock;
    EEnvironmentMode Mode{};
    uint64 Step{}, Group{}, Revision{}, Token{}, LayoutRevision{};
    std::vector<experiment::EnvironmentFuel> Materials;
    std::vector<FEnvironmentRegionBinding> Bindings;
    std::vector<experiment::EnvironmentDamage> History;
    TArray<FGrassLayout> Layout;
    uint64 NextGrass{};
    bool operator==(const FEnvironmentRuntime&) const = default;
};

// Local shape and paths are borrowed only for one immutable candidate span.
struct FEnvironmentPath
{
    const FTreeMotionSample* Body{};
    experiment::EnvironmentCoverage Hull;
    double Volume{};
    FTransform Pose(double Alpha) const;
};

struct FEnvironmentBoundary
{
    experiment::material::ContactPrefix Prefix;
    TArray<FTreeMotionSample> Grass;
    FTreeMotionSpan Motion;
    TArray<FTreeBurnVolume> Volumes;
    std::vector<FEnvironmentPath> Paths;
    TArray<FCombatIgnition> Impacts;
    TOptional<experiment::material::TransactionKey> Transaction;
    const experiment::material::RetainedRegion* Retained{};
    size_t Count{};
    FEnvironmentRuntime Next;
    bool bPublished{};
};
