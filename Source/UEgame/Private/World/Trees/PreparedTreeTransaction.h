#pragma once
#include "World/Trees/TreeWorldComponent.h"

struct FPreparedTreeTransaction final : experiment::material::TreeParticipant
{
    using FKey=experiment::material::GeometryKey;
    using FTransfer=experiment::material::MaterialTransfer;
    using FChanges=experiment::material::PreparedGeometryChanges;
    using FActivation=experiment::material::CollisionActivation;
    using FTransactionKey=experiment::material::TransactionKey;
    using FCommit=experiment::material::PreparedMaterialCommit;

    struct FSource
    {
        ATreeMaterialActor* Tree{};
        UTreeGeometryComponent* Body{};
        FKey Key;
        FTransform Pose;
        bool bReplace{},bRetire{};
    };
    struct FTarget
    {
        ATreeMaterialActor* Tree{};
        UTreeGeometryComponent* Body{};
        FTreeMaterialState Material;
        FTreeMotionState Motion;
        FTransform Pose;
        bool bGeometry{};
    };
    struct FMapping
    {
        std::vector<experiment::material::MappedVertex> Vertices;
        std::vector<std::array<std::uint32_t,3>> Triangles;
    };
    struct FSound
    {
        EWorldAudioCue Cue;
        FVector Position;
        uint64 Lineage{};
    };
    TArray<FSound> Sounds;
    void StageAudio(const FSource& Source,const FTreeMotionSample& Path,const experiment::TreeCutPlan& Plan);

    UTreeWorldComponent& World;
    experiment::material::EnvironmentParticipant& Environment;
    FCombatEnvironmentSpan Input;
    FTransactionKey Key;
    FChanges Geometry;
    TArray<FSource> Sources;
    TArray<FTarget> Targets;
    std::vector<FMapping> Mappings;
    std::vector<experiment::material::RetainedRegion> Retained;
    std::vector<experiment::material::CutBudgetDelta> Budget;
    TUniquePtr<FCommit> Receipt;
    uint64 WeaponRevision{};
    experiment::CombatActionKey Action;

    FPreparedTreeTransaction(UTreeWorldComponent& Owner,experiment::material::EnvironmentParticipant& Participant,
        const FCombatEnvironmentSpan& In,FTransactionKey Id);
    bool Matches(const FCombatEnvironmentSpan& Current) const;
    TOptional<double> Prepare(const FTreeMotionSpan& Motion,const FTreeEnvironmentRequest& Request);
    bool StageTargets(const FSource& Source,const FTreeMotionSample& Path,experiment::TreeCutPlan& Plan);
    bool MapRegions(const FSource& Source,const FTarget& Target);
    bool ValidateStagedGeometry(const FTransfer&,const FChanges&) const noexcept override;
    FActivation ActivatePreparedCollision(const FChanges&) noexcept override;
    void PublishGeometryAndPoseNoFail(const FTransactionKey&) noexcept override;
};
