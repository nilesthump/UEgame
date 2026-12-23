#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class USceneComponent;

enum class EWorldAudioCue : uint8
{
    FootstepForest, Jump, Land, SwordSwing, Parry, Hit, Defeat, Cast, ProjectileFlight,
    WoodCut, TreeBreak, FallenImpact, Fire, Rain, ForestBed, TownBed, Count
};

FName WorldAudioCueId(EWorldAudioCue Cue);
bool IsWorldAudioLoop(EWorldAudioCue Cue);

enum class EWorldAudioDomain : uint8 { World, Movement, Combat, Projectile, Trees, Environment };

struct FWorldAudioBinding
{
    uint64 Run{}, Epoch{}, RecoveryGeneration{};
    bool operator==(const FWorldAudioBinding&) const = default;
};

struct FWorldAudioSourceId
{
    uint64 Entity{};
    EWorldAudioDomain Domain{};
    bool operator==(const FWorldAudioSourceId&) const = default;
    friend uint32 GetTypeHash(const FWorldAudioSourceId& Key)
    {
        return HashCombineFast(GetTypeHash(Key.Entity), GetTypeHash(uint8(Key.Domain)));
    }
};

struct FWorldAudioSource
{
    uint64 Entity{}, BindingRevision{};
    TWeakObjectPtr<USceneComponent> Anchor;
    EWorldAudioDomain Domain = EWorldAudioDomain::World;
    FWorldAudioSourceId Id() const { return {Entity, Domain}; }
};

struct FWorldAudioEvent
{
    FWorldAudioSource Source;
    uint64 Serial{};
    FName Cue;
    FVector Position = FVector::ZeroVector;
};

struct FWorldAudioLoop
{
    FWorldAudioSource Source;
    FName Slot, Cue;
    float Intensity = 1.f;
};

// One committed world cut. Include quiet owners in Sources to retain their event
// watermarks. Events and Loops also declare their owners. Loops is exhaustive.
struct FWorldAudioFrame
{
    FWorldAudioBinding World;
    uint64 Serial{};
    bool bAudible = true;
    TArray<FWorldAudioSource> Sources;
    TArray<FWorldAudioEvent> Events;
    TArray<FWorldAudioLoop> Loops;
};
