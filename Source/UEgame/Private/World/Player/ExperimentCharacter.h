#pragma once
#include "GameFramework/Character.h"
#include "Audio/WorldAudioFrame.h"
#include "World/Player/PlayerCombatInput.h"
#include "World/Player/PlayerCheckpointParticipant.h"
#include "ExperimentCharacter.generated.h"

class UCameraComponent;
class USpringArmComponent;
class ASphericalWorldRoot;
class UExperimentPlayerConfig;
class UExperimentMovementComponent;
class UExperimentCombatantComponent;

UCLASS()
class AExperimentCharacter final : public ACharacter
{
    GENERATED_BODY()
public:
    explicit AExperimentCharacter(const FObjectInitializer& Init);
    bool ResetForRun(FSphericalMotionKey Key, ASphericalWorldRoot& Root, UExperimentPlayerConfig& Config,
        TFunction<bool()> InGameplay, TFunction<std::optional<double>()> InClock);
    bool BindForRestore(FSphericalMotionKey Key, ASphericalWorldRoot& Root, UExperimentPlayerConfig& Config,
        TFunction<bool()> InGameplay, TFunction<std::optional<double>()> InClock);
    FPlayerCheckpointParticipant& GetCheckpointParticipant() { return Checkpoint; }
    void ReleasePlayerBinding();
    bool CanPlay() const;
    bool IsBoundToRoot(const ASphericalWorldRoot* Root) const;
    UExperimentPlayerConfig* GetPlayerConfig() const { return PlayerConfig; }
    UExperimentMovementComponent* PlayerMovement() const;
    FPlayerOccurrence OrderOccurrence();
    std::optional<double> SamplePlayerWorldSeconds() const;
    void ApplyPlayerView(bool bFirstPerson);
    void StopVoluntaryMotionForStagger();
    void StopPlayerActions(EPlayerInterruption Reason);
    bool RequestDodge();
    FSamplePlayerCombat SampleCombat;
    FSamplePlayerStatus SampleStatus;
    FPlayerCombatStatus GetCombatStatus() const;
    FConsumePlayerAttack ConsumeAttack;
    FConsumePlayerLanding ConsumeLanding;
    virtual void CalcCamera(float DeltaSeconds, FMinimalViewInfo& OutResult) override;
    virtual void Landed(const FHitResult& Hit) override;
    virtual void OnJumped_Implementation() override;
    void AppendAudioFrame(FWorldAudioFrame& Out);
    void DiscardPendingAudio();
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    friend class FPlayerCheckpointParticipant;
    FPlayerCheckpointParticipant Checkpoint{*this};
    UPROPERTY() TObjectPtr<UCameraComponent> Eye;
    UPROPERTY() TObjectPtr<USpringArmComponent> Arm;
    UPROPERTY() TObjectPtr<UCameraComponent> Chase;
    UPROPERTY() TObjectPtr<UExperimentCombatantComponent> Combatant;
    UPROPERTY(Transient) TObjectPtr<UExperimentPlayerConfig> PlayerConfig;
    TWeakObjectPtr<ASphericalWorldRoot> SpatialRoot;
    TFunction<bool()> Gameplay;
    TFunction<std::optional<double>()> Clock;
    uint64 NextOccurrence{};
    void QueueMovementCue(EWorldAudioCue Cue,FVector At);
    TArray<FWorldAudioEvent> PendingMovement;
    uint64 MovementSerial{};
    TWeakObjectPtr<UPrimitiveComponent> LastSupport;
    FVector LastSupportPosition=FVector::ZeroVector;
    double StrideCm{};
};
