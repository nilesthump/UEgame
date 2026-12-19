#pragma once

#include "Engine/DataAsset.h"
#include "experiment/Revisit/RevisitRules.h"
#include "RevisitConfig.generated.h"

class UStaticMesh;
class UMaterialInterface;

struct FRevisitLine
{
    FString Id, Scene, Speaker, Status, TextDigest;
    FText Body;
    uint64 Revision{};
    double MinimumSeconds{};
};

UCLASS()
class URevisitConfig final : public UDataAsset
{
    GENERATED_BODY()
public:
    URevisitConfig();
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UMaterialInterface> Material;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UStaticMesh> BodyMesh;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UStaticMesh> HeadMesh;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UStaticMesh> PropMesh;
    UPROPERTY(EditDefaultsOnly) double TeacherEnterMeters = 3.5;
    UPROPERTY(EditDefaultsOnly) double TeacherExitMeters = 4.5;
    UPROPERTY(EditDefaultsOnly) double NudgeExitMeters = 9.;
    UPROPERTY(EditDefaultsOnly) double CrowdEnterMeters = 4.;
    UPROPERTY(EditDefaultsOnly) double CrowdExitMeters = 5.;
    UPROPERTY(EditDefaultsOnly) double NudgeRetrySeconds = 10.;
    UPROPERTY(EditDefaultsOnly) bool bMaintainSight = false;
    UPROPERTY(EditDefaultsOnly) double CharactersPerSecond = 6.;
    UPROPERTY(EditDefaultsOnly) double MinimumReadSeconds = 2.5;
    // Tangent offsets from the gate, x into town and y to the right.
    UPROPERTY(EditDefaultsOnly) FVector2D TeacherMeters = FVector2D(13., 3.);
    UPROPERTY(EditDefaultsOnly) FVector2D CrowdMeters = FVector2D(7., -2.);
    bool ImportSource(bool bAllowDraft);
    bool ValidateContentSet() const;
    const FRevisitLine* Resolve(experiment::RescueMethod Branch, experiment::RevisitSlot Slot) const;
    experiment::RevisitRanges Ranges() const;
    uint64 ContentRevision() const { return 2; }
private:
    TArray<FRevisitLine> Lines;
};
