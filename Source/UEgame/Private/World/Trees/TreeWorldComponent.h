#pragma once
#include "Audio/WorldAudioFrame.h"
#include "Components/ActorComponent.h"
#include "Combat/CombatWorldBindings.h"
#include "World/Trees/TreeWorldTypes.h"
#include "TreeWorldComponent.generated.h"

class ATreeMaterialActor;
class UTreeGeometryComponent;
class UTreeGeometryConfig;
class USphericalNavigationComponent;
struct FSphericalObstacleUpdate;
struct FPreparedTreeTransaction;
class FTreeCheckpointParticipant;

UCLASS()
class UTreeWorldComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    UTreeWorldComponent();
    bool ResetForest(uint64 Run,uint64 Recovery,FVector SphereCenterCm,double SphereRadiusCm,
        const UTreeGeometryConfig& Config,TConstArrayView<FTransform> BaseTransforms,
        TFunction<uint64()> ReserveTree,USphericalNavigationComponent* Nav);
    void ClearForest();
    bool IsForestReady() const;
    bool BindDriver(uint64 Epoch,uint64 Generation);
    bool RetireLogs();
    double GetCutLimitCm() const;
    uint64 GetNextTreeEntity() const;
    AActor* FindMaterialActor(uint64 Entity) const;
    bool ResolveObstacle(const experiment::material::GeometryKey& Key,FSphericalObstacleUpdate& Out) const;
    bool QueryWood(const FCombatWoodQuery& Query,TArray<FCombatWoodHit>& Out) const;
    bool PrepareMotionSpan(double Seconds,TConstArrayView<FCombatSupportSample> Bodies,FTreeMotionSpan& Out) const;
    TOptional<double> PrepareCutStep(const FCombatEnvironmentSpan& Input,const FTreeMotionSpan& Motion,
        const FTreeEnvironmentRequest& Request,experiment::material::EnvironmentParticipant& Participant);
    bool CommitPreparedStep(const FCombatEnvironmentSpan& Input);
    void AbortPreparedStep();
    void AppendAudioFrame(FWorldAudioFrame& Out);
    void DiscardPendingAudio();
    FTreeCheckpointParticipant& GetCheckpointParticipant();
#if WITH_DEV_AUTOMATION_TESTS
    void FailNextActivationForTest() { bFailActivation=true; }
    void FailNextNavigationForTest() { bFailNavigation=true; }
#endif
protected:
    void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    friend struct FPreparedTreeTransaction;
    friend class FTreeCheckpointParticipant;
    UPROPERTY() TObjectPtr<const UTreeGeometryConfig> Settings;
    UPROPERTY() TArray<TObjectPtr<ATreeMaterialActor>> Forest;
    UPROPERTY() TArray<TObjectPtr<ATreeMaterialActor>> NewActors;
    UPROPERTY() TArray<TObjectPtr<UTreeGeometryComponent>> Staged;
    TSharedPtr<FPreparedTreeTransaction> Pending;
    TArray<FWorldAudioEvent> PendingAudio;
    uint64 AudioSerial{},AudioBindingRevision{1};
    FWorldAudioSource AudioSource() const;
    void CollectCommittedAudio(const FPreparedTreeTransaction& Transaction);
    TSharedPtr<FTreeCheckpointParticipant> Checkpoint;
    TWeakObjectPtr<USphericalNavigationComponent> Navigation;
    TFunction<uint64()> Reserve;
    TArray<uint64> Retired;
    FVector Center{};
    double Radius{};
    uint64 RunId{},RecoveryId{},DriverEpoch{},DriverGeneration{},Serial{},NextRegion{},NextCut{},Revision{};
    bool bBarrier{},bReady{},bFrozen{},bFailActivation{},bFailNavigation{};
    uint64 ReserveMaterial();
    std::optional<experiment::material::ContactPrefix> LastPrefix;
    ATreeMaterialActor* SpawnMaterial(const FTransform& Pose);
    UTreeGeometryComponent* Stage(ATreeMaterialActor& Actor,const FTreeMaterialState& State);
    bool PublishInitialObstacles();
    bool PrepareMotionPrefix(const FTreeMotionSpan& Motion,const FCombatEnvironmentSpan& Input) const;
};
