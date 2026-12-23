#pragma once
#include "GameFramework/Actor.h"
#include "World/Trees/TreeWorldTypes.h"
#include "TreeMaterialActor.generated.h"

class UTreeGeometryComponent;
class UTreeMotionComponent;

UCLASS()
class ATreeMaterialActor final : public AActor
{
    GENERATED_BODY()
public:
    ATreeMaterialActor();
    const FTreeMaterialState& CaptureMaterial() const { return Material; }
    UTreeGeometryComponent* Geometry() const { return Active.Get(); }
    UTreeMotionComponent* Motion() const { return MotionDriver.Get(); }
    void ApplyPreparedMaterial(FTreeMaterialState&& State,UTreeGeometryComponent* Installed);
    void PublishPose(uint64 Revision) { Material.Key.poseRevision=Revision; }
    void ResetForRun();
private:
    UPROPERTY() TObjectPtr<UTreeGeometryComponent> Active;
    UPROPERTY() TObjectPtr<UTreeMotionComponent> MotionDriver;
    FTreeMaterialState Material;
};
