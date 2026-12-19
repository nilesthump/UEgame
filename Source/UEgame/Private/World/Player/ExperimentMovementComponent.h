#pragma once
#include "World/Movement/SphericalCharacterMovementComponent.h"
#include "World/Player/PlayerCombatInput.h"
#include "ExperimentMovementComponent.generated.h"

class UExperimentPlayerConfig;
UCLASS()
class UExperimentMovementComponent final : public USphericalCharacterMovementComponent
{
    GENERATED_BODY()
public:
    bool TryCommitDodge(FSphericalMotionKey Key, const FPlayerCombatSnapshot& Snapshot,
        const UExperimentPlayerConfig& Config, FVector ViewForward, FPlayerOccurrence Occurred);
    FPlayerDodgeProtection CaptureDodgeProtection(FSphericalMotionKey Key,FPlayerOccurrence Occurred) const;
    void StopVoluntaryMotionForStagger();
    void ClearDodge();
protected:
    virtual void PhysCustom(float DeltaSeconds, int32 Iterations) override;
private:
    friend class FPlayerCheckpointParticipant;
    friend class AExperimentCharacter;
    struct FDodgeRuntime
    {
        FSphericalMotionKey Key;
        uint64 Serial{};
        FPlayerOccurrence Started;
        double WindowEnd{}, RemainingCm{}, Speed{};
        FVector Direction{};
    };
    FDodgeRuntime Dodge;
    uint64 NextDodge{};
    void EndDisplacement(uint64 Serial);
};
