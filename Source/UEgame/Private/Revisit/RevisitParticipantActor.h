#pragma once

#include "GameFramework/Actor.h"
#include "experiment/Revisit/RevisitRules.h"
#include "RevisitParticipantActor.generated.h"

class UBoxComponent;
class URevisitConfig;
class UStaticMeshComponent;

struct FRevisitParticipantBinding
{
    uint64 StoryPerson{}, Entity{}, Epoch{}, Revision{};
    experiment::RevisitSlot Role{};
    bool operator==(const FRevisitParticipantBinding&) const = default;
};

UCLASS()
class ARevisitParticipantActor final : public AActor
{
    GENERATED_BODY()
public:
    ARevisitParticipantActor();
    bool BindParticipant(const FRevisitParticipantBinding& Binding, experiment::RescueMethod Branch,
        const URevisitConfig& Config);
    bool CaptureAnchor(const FRevisitParticipantBinding& Binding, FVector& Out) const;
    UBoxComponent* ContactProxy() const { return Contact; }
    void Retire();
private:
    UPROPERTY() TObjectPtr<UBoxComponent> Contact;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
    FRevisitParticipantBinding Current;
    FTransform BoundTransform;
};
