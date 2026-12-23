#pragma once
#include "Components/ActorComponent.h"
#include "Environment/EnvironmentTypes.h"
#include "EnvironmentPresentationComponent.generated.h"

class UEnvironmentWorldComponent;
class UNiagaraComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMeshComponent;

struct FEnvironmentSurface
{
    experiment::material::GeometryKey Key;
    TWeakObjectPtr<UMeshComponent> Mesh;
    TWeakObjectPtr<UMaterialInstanceDynamic> Tint;
};

UCLASS()
class UEnvironmentPresentationComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    UEnvironmentPresentationComponent();
    bool ApplyCommittedView(const UEnvironmentWorldComponent& World);
    void ClearEffects();
protected:
    void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    FEnvironmentDriverLease Bound;
    uint64 LastRevision{};
    TArray<FEnvironmentSurface> Surfaces;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Fire;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Rain;
    UPROPERTY() TArray<TObjectPtr<UNiagaraComponent>> Effects;
    bool RebindEpoch(const UEnvironmentWorldComponent& World);
};
