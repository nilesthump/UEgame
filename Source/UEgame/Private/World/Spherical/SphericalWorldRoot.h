#pragma once
#include "GameFramework/Actor.h"
#include "experiment/Spherical/SphericalMath.h"
#include "World/Spherical/SphericalCheckpointParticipant.h"
#include "SphericalWorldRoot.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class USphericalWorldConfig;

struct FSphericalPublicMapLayout
{
    FVector TownGate, RoadMarker;
    TArray<FVector> TownOutline, ForestOutline;
    FLinearColor TownColor, ForestColor;
};

UCLASS()
class ASphericalWorldRoot final : public AActor
{
    GENERATED_BODY()
public:
    ASphericalWorldRoot();
    bool InitializeSpatial(USphericalWorldConfig* Config);
    const experiment::SphericalFrame* GetResolvedFrame() const;
    const experiment::SphericalFrame* GetResolvedFrameForRun(uint64 Run, uint64 Generation, uint64 SpatialRevision) const
    {
        return Revision == SpatialRevision && Checkpoint.IsCurrentWorld(Run, Generation) ? GetResolvedFrame() : nullptr;
    }
    void SetMotionAdmission(TFunction<bool(uint64, uint64)> InAdmission) { MotionAdmission = MoveTemp(InAdmission); }
    bool CanDriveMovement(uint64 Run, uint64 Generation) const
    {
        if (!Checkpoint.IsCurrentWorld(Run, Generation) || Checkpoint.IsCaptureFrozen()) return false;
        return MotionAdmission ? MotionAdmission(Run, Generation) : !Checkpoint.HasRecoveryOperation();
    }
    uint64 GetSpatialRevision() const;
    const FSphericalPublicMapLayout* GetPublicMapLayout() const;
    const UStaticMeshComponent* GetSurface() const;
    FSphericalCheckpointParticipant& GetCheckpointParticipant() { return Checkpoint; }
    void BindCheckpointRun(uint64 RunId,uint64 Generation) { Checkpoint.BindRun(RunId,Generation); }
    FString GetBoundConfigPath() const;
    void GetAirWalls(TArray<const UBoxComponent*>& Out) const;

private:
    UPROPERTY() TObjectPtr<USphericalWorldConfig> BoundConfig;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Surface;
    UPROPERTY() TArray<TObjectPtr<UBoxComponent>> Walls;
    FTransform ResolvedTransform;
    experiment::SphericalFrame Frame{};
    FSphericalPublicMapLayout Layout;
    uint64 Revision = 0;
    FSphericalCheckpointParticipant Checkpoint{*this};
    TFunction<bool(uint64, uint64)> MotionAdmission;
};
