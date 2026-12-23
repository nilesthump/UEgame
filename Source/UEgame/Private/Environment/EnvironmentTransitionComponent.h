#pragma once
#include "Components/ActorComponent.h"
#include "Environment/EnvironmentTypes.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "EnvironmentTransitionComponent.generated.h"

class UEnvironmentWorldComponent;

UCLASS()
class UEnvironmentTransitionComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    UEnvironmentTransitionComponent();
    bool BeginSettlement(UEnvironmentWorldComponent& World,uint64 Token,FEnvironmentDriverLease Lease,
                         TConstArrayView<FCombatSupportSample> StationaryBodies);
    bool ResumeAfterRecovery(UEnvironmentWorldComponent& World,uint64 NewToken,FEnvironmentDriverLease Lease,
                             TConstArrayView<FCombatSupportSample> StationaryBodies,
                             USphericalNavigationComponent& Navigation);
    bool PumpSettlement(uint64 Token,uint64 Recovery);
    bool PrepareRevisit(uint64 Token,FEnvironmentDriverLease Standby,uint64 LayoutRevision,
                        USphericalNavigationComponent& Navigation);
    TOptional<FEnvironmentReady> PollEnvironmentReady(uint64 Token,uint64 Recovery,
                                                     USphericalNavigationComponent& Navigation);
    bool OpenRevisit(const FEnvironmentReady& Receipt,USphericalNavigationComponent& Navigation);
    void CancelJob();
    EEnvironmentStage GetStage() const { return Stage; }
private:
    TWeakObjectPtr<UEnvironmentWorldComponent> OwnerWorld;
    TArray<FCombatSupportSample> Supports;
    FEnvironmentDriverLease Driver;
    uint64 JobToken{};
    double RescueEnd{}, Bound{};
    EEnvironmentStage Stage=EEnvironmentStage::Idle;
    TWeakObjectPtr<USphericalNavigationComponent> ExpectedNav;
    FSphericalNavBinding BuildKey;
    TOptional<FEnvironmentReady> Ready;
    bool Matches(uint64 Token,uint64 Recovery) const;
    bool Fail();
};
