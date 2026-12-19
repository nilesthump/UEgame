#pragma once
#include "Contracts/MaterialTransaction.h"
#include "World/Navigation/SphericalNavigationComponent.h"

// The material owner calls this synchronous B02 receiver after retiring the
// old collision group. Resolve reads only the newly installed collision body.
class FSphericalMaterialNavigationObserver final : public experiment::material::NavigationObserver
{
public:
    using FResolve = TFunction<bool(const experiment::material::GeometryKey&,FSphericalObstacleUpdate&)>;
    FSphericalMaterialNavigationObserver(USphericalNavigationComponent& Owner,FSphericalNavBinding Binding,FResolve Resolve)
        : Owner(&Owner), Binding(Binding), Resolve(MoveTemp(Resolve)) {}
    void GeometryCommitted(const experiment::material::TransactionKey& Transaction,
        std::span<const experiment::material::GeometryChange> Changes) noexcept override;
    bool WasApplied() const { return Applied; }
private:
    TWeakObjectPtr<USphericalNavigationComponent> Owner;
    FSphericalNavBinding Binding;
    FResolve Resolve;
    bool Applied{};
};
