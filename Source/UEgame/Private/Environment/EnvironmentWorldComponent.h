#pragma once
#include "Components/ActorComponent.h"
#include "Environment/EnvironmentTypes.h"
#include "EnvironmentWorldComponent.generated.h"

class UEnvironmentWorldComponent;
class UEnvironmentConfig;
class UTreeWorldComponent;
class FEnvironmentCheckpointParticipant;
class UEnvironmentTransitionComponent;
struct FWorldAudioFrame;

class FEnvironmentMaterialParticipant final : public experiment::material::EnvironmentParticipant
{
public:
    explicit FEnvironmentMaterialParticipant(UEnvironmentWorldComponent& InWorld) : World(InWorld) {}
    bool PrepareMaterialTransfer(const experiment::material::MaterialTransfer&) override;
    bool ValidatePreparedPatch(const experiment::material::MaterialTransfer&) const noexcept override;
    void PublishPreparedPatchNoFail(const experiment::material::TransactionKey&) noexcept override;
    void AbortPreparedPatch(const experiment::material::TransactionKey&) noexcept override;
private:
    UEnvironmentWorldComponent& World;
};

UCLASS()
class UEnvironmentWorldComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    UEnvironmentWorldComponent();
    bool BeginEpoch(UTreeWorldComponent* Trees,UEnvironmentConfig* Config,FEnvironmentDriverLease Lease,
        FVector CenterCm,uint64 SpatialRevision,TConstArrayView<FTransform> Grass,uint64 FirstGrassEntity=100000);
    bool BindCombat(FCombatEnvironmentPort& Port);
    void AppendAudioFrame(FWorldAudioFrame& Out) const;
    void ResetEnvironment();
    const FEnvironmentRuntime& ReadEnvironment() const { return Runtime; }
    const experiment::EnvironmentOutcome* ReadOutcome() const { return Outcome.Get(); }
    const UEnvironmentConfig* GetSettings() const { return Settings; }
    UTreeWorldComponent* GetForest() const { return Forest.Get(); }
    FVector GetSphereCenter() const { return Center; }
    AGrassPatchActor* FindGrass(uint64 Entity) const;
    bool CapturePaths(FEnvironmentBoundary& Out,TConstArrayView<FCombatSupportSample> Bodies,double Seconds) const;
    experiment::material::EnvironmentParticipant& GetParticipant() { return Participant; }
    FEnvironmentCheckpointParticipant& GetCheckpointParticipant();
    bool IsEnvironmentReady() const;
    bool IsFrozen() const { return bFrozen; }
protected:
    void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    friend class FEnvironmentMaterialParticipant;
    friend class FEnvironmentCheckpointParticipant;
    friend class UEnvironmentTransitionComponent;
    FEnvironmentMaterialParticipant Participant{*this};
    TSharedPtr<FEnvironmentCheckpointParticipant> Checkpoint;
    UPROPERTY() TObjectPtr<UEnvironmentConfig> Settings;
    UPROPERTY() TArray<TObjectPtr<AGrassPatchActor>> Patches;
    TWeakObjectPtr<UTreeWorldComponent> Forest;
    FVector Center{};
    double RadiusCm{};
    uint64 Space{};
    int64 ConfigRevision{};
    bool bFrozen{};
    FEnvironmentRuntime Runtime;
    TUniquePtr<FEnvironmentBoundary> Pending;
    TSharedPtr<const experiment::EnvironmentOutcome> Outcome;
    bool SpawnPatch(const FGrassLayout&);
    bool InstallInitial(const FTreeMotionSample& Body,bool bGrass);
    bool CaptureOutcome(double RescueEnd,TConstArrayView<FCombatSupportSample> Bodies);
    bool InstallRevisit(FEnvironmentDriverLease Lease,uint64 LayoutRevision);
    TOptional<double> PrepareAdvance(FEnvironmentDriverLease Lease,const FCombatEnvironmentSpan& Input,bool bSettlement=false);
    bool CommitAdvance(FEnvironmentDriverLease Lease,const FCombatEnvironmentSpan& Input);
    void AbortAdvance(FEnvironmentDriverLease Lease);
    bool StageIgnitionBatch(const FCombatEnvironmentSpan& Input);
};
