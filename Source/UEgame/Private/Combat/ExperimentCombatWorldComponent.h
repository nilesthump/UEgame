#pragma once
#include "Audio/WorldAudioFrame.h"
#include "Components/ActorComponent.h"
#include "Combat/CombatWorldBindings.h"
#include "Combat/CombatCheckpointParticipant.h"
#include "experiment/Combat/LatitudeTrajectory.h"
#include "ExperimentCombatWorldComponent.generated.h"

class AExperimentCharacter;
class ASphericalWorldRoot;
class UExperimentCombatConfig;
class AExperimentProjectile;
class FCombatCheckpointParticipant;
struct FCombatEvent;
struct FCombatSpan;

UCLASS()
class UExperimentCombatWorldComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    UExperimentCombatWorldComponent();
    bool BindRun(AExperimentCharacter& Player,ASphericalWorldRoot& Root,UExperimentCombatConfig& Config,
        FCombatWorldBindings In);
    void StopRun();
    bool IsCombatReady() const;
    bool IsAdvancingCombat() const { return bProcessing; }
    void AppendAudioFrame(FWorldAudioFrame& Out);
    void DiscardPendingAudio();
    FCombatCheckpointParticipant& GetCheckpointParticipant() { return Checkpoint; }
    bool EnqueueIntent(const FPlayerAttackIntent& Intent);
    FPlayerCombatSnapshot CaptureThreats(const FSphericalMotionKey& Key) const;
    FPlayerCombatStatus CaptureStatus(const FSphericalMotionKey& Key) const;
    bool BindUnarmed(FSphericalMotionKey Key,FCombatUnarmedPort Port);
    bool RegisterStoryParticipant(FSphericalMotionKey Key,UPrimitiveComponent& Contact);
    bool RequestNpcAttack(FSphericalMotionKey Key,FVector Aim,experiment::DodgeThreatKind Kind);
    bool RequestPickup(FSphericalMotionKey Key,double ReachCm);
    const AExperimentWeapon* FindWeapon(FSphericalMotionKey Key) const;
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTick) override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    friend class FCombatCheckpointParticipant;
    FCombatCheckpointParticipant Checkpoint{*this};
    struct FNpcIntent { FSphericalMotionKey Key; FVector Aim; experiment::DodgeThreatKind Kind; FCombatTarget Target; };
    UPROPERTY(Transient) TObjectPtr<UExperimentCombatConfig> Settings;
    // Retain authored limits after the old roster retires until this world
    // has finished previewing a possible rollback to the last durable save.
    UPROPERTY(Transient) TObjectPtr<UExperimentCombatConfig> RecoveryConfig;
    TWeakObjectPtr<AExperimentCharacter> Hero;
    TWeakObjectPtr<ASphericalWorldRoot> Spatial;
    FCombatWorldBindings Bindings;
    TArray<FCombatMember> Members;
    TArray<TWeakObjectPtr<AExperimentProjectile>> Flights;
    TSet<uint64> Reserved;
    TArray<FPlayerAttackIntent> Requests;
    TArray<FNpcIntent> NpcRequests;
    TArray<FWorldAudioEvent> PendingAudio;
    uint64 AudioSerial{}, AudioBindingRevision{};
    FWorldAudioSource AudioSource(const FCombatMember& Member) const;
    void StageAudio(const FCombatMember& Member,EWorldAudioCue Cue,FVector Position);
    experiment::SphericalFrame Frame;
    experiment::LaunchEnvelope Envelope;
    uint64 ConfigRevision{}, Step{}, Group{}, LastInput{};
    bool bReady{}, bProcessing{}, bStopPending{}, bFrozen{};
    bool RegisterMember(FSphericalMotionKey Key,ACharacter& Character,experiment::CombatRole Role,uint64 WeaponId);
    bool AddStoryMember(FSphericalMotionKey Key,UPrimitiveComponent& Contact);
    bool PrepareEnvelope();
    bool TickCombat(double Dt);
    bool StartPlayer(const FPlayerAttackIntent& Intent,FCombatBatch& Batch);
    bool StartNpc(const FNpcIntent& Intent);
    void CancelStaleWindups();
    bool AdvanceSpan(FCombatSpan Span,double* Advanced=nullptr);
    bool PrepareCommonSpan(FCombatSpan& Span,TArray<FCombatEvent>& Events,double& Travel);
    bool CollectEvents(const FCombatSpan& Span,TArray<FCombatEvent>& Events,double& TravelCm);
    bool CollectProjectile(const FCombatSpan& Span,AExperimentProjectile& Projectile,
        TArray<FCombatEvent>& Events,double& TravelCm);
    bool ResolveGroup(const FCombatSpan& Span,TArrayView<const FCombatEvent> GroupEvents);
    bool ApplyGroup(const experiment::CombatGroupSnapshot& Snapshot,const experiment::CombatPlan& Plan);
};
