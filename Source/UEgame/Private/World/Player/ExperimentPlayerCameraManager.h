#pragma once
#include "Camera/PlayerCameraManager.h"
#include "World/Player/PlayerCombatInput.h"
#include "ExperimentPlayerCameraManager.generated.h"

class AExperimentCharacter;
UCLASS()
class AExperimentPlayerCameraManager final : public APlayerCameraManager
{
    GENERATED_BODY()
public:
    void ResetForNewRun(AExperimentCharacter& Character);
    void ApplyView(AExperimentCharacter& Character,bool bToggle);
    uint64 GetViewRevision() const { return Revision; }
    uint64 GetViewSerial() const { return Serial; }
    const TOptional<FPlayerAimFrame>& GetFinalAim() const { return Aim; }
    virtual void ProcessViewRotation(float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot) override;
protected:
    virtual void DoUpdateCamera(float DeltaTime) override;
private:
    friend class FPlayerCheckpointParticipant;
    bool bFirstPerson{};
    uint64 Revision{1}, Serial{};
    FVector TangentHeading{FVector::ForwardVector};
    TOptional<FPlayerAimFrame> Aim;
};
