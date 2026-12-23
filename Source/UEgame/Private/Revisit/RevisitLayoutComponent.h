#pragma once

#include "Components/ActorComponent.h"
#include "Revisit/RevisitParticipantActor.h"
#include "RevisitLayoutComponent.generated.h"

class ASphericalWorldRoot;
class URevisitConfig;
struct FSphericalObstacleUpdate;

struct FRevisitLayoutJob
{
    uint64 Run{}, Token{}, Epoch{}, Recovery{}, Revision{}, ChildStory{}, TeacherEntity{}, CrowdEntity{};
    experiment::RescueMethod Branch{};
    bool operator==(const FRevisitLayoutJob&) const = default;
};

struct FPreparedRevisitLayout
{
    FRevisitLayoutJob Job;
    uint64 SpatialRevision{}, ContentRevision{};
    FTransform PlayerFeet;
    FRevisitParticipantBinding Teacher, Crowd;
    TWeakObjectPtr<ARevisitParticipantActor> TeacherActor, CrowdActor;
};

UCLASS()
class URevisitLayoutComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    bool PrepareLayout(const FRevisitLayoutJob& Job, ASphericalWorldRoot& Root, URevisitConfig& Config);
    bool ResumeTransition(const FRevisitLayoutJob& Expected, uint64 NewToken);
    const FPreparedRevisitLayout* CapturePreparedLayout() const;
    bool ValidateBindings() const;
    bool AppendObstacles(TArray<FSphericalObstacleUpdate>& Out) const;
    const URevisitConfig* GetContent() const { return Content; }
    void ResetLayout();
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    FPreparedRevisitLayout Prepared;
    UPROPERTY(Transient) TObjectPtr<URevisitConfig> Content;
    TWeakObjectPtr<ASphericalWorldRoot> Spatial;
};
