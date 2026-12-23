#pragma once
#include "GameFramework/Actor.h"
#include "World/Trees/TreeWorldTypes.h"
#include "GrassPatchActor.generated.h"

class UEnvironmentConfig;
class UStaticMeshComponent;

struct FGrassLayout
{
    uint64 Entity{};
    FTransform Transform=FTransform::Identity;
    bool bShoot{}, bDeadwood{};
    bool operator==(const FGrassLayout& Other) const
    {
        return Entity==Other.Entity && Transform.Equals(Other.Transform,0.) &&
            bShoot==Other.bShoot && bDeadwood==Other.bDeadwood;
    }
};

UCLASS()
class AGrassPatchActor final : public AActor
{
    GENERATED_BODY()
public:
    AGrassPatchActor();
    bool ApplyLayout(const FGrassLayout& Layout,const UEnvironmentConfig& Config);
    bool CaptureFuelGeometry(FTreeMotionSample& Out) const;
    UStaticMeshComponent* GetPatch() const { return Patch; }
    void ResetForRun();
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Patch;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Remnant;
    FGrassLayout Binding;
};
