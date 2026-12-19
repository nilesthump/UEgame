#pragma once
#include "Components/ActorComponent.h"
#include "NavigationData.h"
#include "World/Navigation/SphericalNavCheckpointParticipant.h"
#include "World/Navigation/SphericalNavGeometryComponent.h"
#include "SphericalNavigationComponent.generated.h"

class ANavMeshBoundsVolume;
class ARecastNavMesh;
class ASphericalWorldRoot;
class USphericalNavigationConfig;

struct FSphericalNavBinding
{
    uint64 Run{}, WorldGeneration{}, SpatialRevision{}, ConfigRevision{}, Epoch{};
    bool operator==(const FSphericalNavBinding&) const = default;
};

enum class ESphericalNavResult : uint8 { Ready, PendingBuild, NoPath, InvalidBinding, InvalidGeometry, Suspended };

struct FSphericalRoute
{
    FSphericalNavBinding Binding;
    uint64 Entity{}, EntityGeneration{}, GoalRevision{}, Serial{}, NavRevision{};
    FVector WorldGoal;
    FNavPathSharedPtr WorldPath;
};

// B08 supplies frozen collision triangles after its commit barrier. A null source
// retires the key. An empty triangle list derives supported shapes from live collision.
struct FSphericalObstacleUpdate
{
    uint64 Entity{}, Generation{}, GeometryRevision{}, PoseRevision{};
    UPrimitiveComponent* Source{};
    TArray<FVector> WorldVertices;
    TArray<int32> Indices;
};

UCLASS()
class USphericalNavigationComponent final : public UActorComponent
{
    GENERATED_BODY()
public:
    USphericalNavigationComponent();
    bool PrepareNavigation(uint64 Run, uint64 WorldGeneration, ASphericalWorldRoot& Root,
                           const USphericalNavigationConfig& Configuration);
    void CancelAndDrain();
    FSphericalNavCheckpointParticipant& GetCheckpointParticipant() { return Checkpoint; }
    const FSphericalNavGoalValue* GetRestoredGoal(uint64 Entity) const { return RestoredGoals.Find(Entity); }
    ESphericalNavResult GetBuildStatus() const;
    // Revisions are scoped to a binding. Pending geometry has no published
    // route revision for pickup retries, even if an old backend still exists.
    uint64 GetPublishedRevision() const { return GetBuildStatus()==ESphericalNavResult::Ready ? PublishedRevision : 0; }
    FSphericalNavBinding GetBinding() const { return Binding; }
    bool AllowsNavigationMove() const;
    uint64 GetCaptureSerial() const;
    ESphericalNavResult FindRoute(const FSphericalNavBinding& Expected, uint64 Entity, uint64 EntityGeneration, uint64 GoalRevision,
                                  FVector StartFeetWorld, FVector GoalFeetWorld, FSphericalRoute& Route,
                                  const AActor* MovingAgent=nullptr);
    bool ApplyGeometry(const FSphericalNavBinding& Expected, TConstArrayView<FSphericalObstacleUpdate> Updates);
    bool MatchesObstacle(uint64 Entity,uint64 Generation,uint64 GeometryRevision,uint64 PoseRevision) const;
    bool IsRouteCurrent(const FSphericalRoute& Route) const;
    bool CanAcceptRoute(const FSphericalRoute& Route,const AActor& Agent,uint64 BindingRevision) const;
    bool AcceptRouteIntent(const FSphericalRoute& Route,const AActor& Agent,uint64 BindingRevision);
    void ReleaseRoute(const FSphericalRoute& Route);
    FVector GetSphereCenterCm() const;
    void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
protected:
    void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    friend class FSphericalNavCheckpointParticipant;
    friend class FSphericalMaterialNavigationObserver;
    bool MatchesCommittedObstacle(uint64 Entity,uint64 Generation,uint64 GeometryRevision,uint64 PoseRevision) const;
    FSphericalNavCheckpointParticipant Checkpoint{*this};
    TMap<uint64,FSphericalNavGoalValue> RestoredGoals;
    struct FRequestOrder { uint64 Generation{}, GoalRevision{}, Serial{}; };
    TMap<uint64,FRequestOrder> AcceptedOrder;
    bool PrepareNavigationInternal(uint64 Run,uint64 WorldGeneration,ASphericalWorldRoot& Root,
                                   const USphericalNavigationConfig& Configuration);
    struct FSource
    {
        TWeakObjectPtr<UPrimitiveComponent> Original;
        TWeakObjectPtr<USphericalNavGeometryComponent> Proxy;
        FTransform SourceTransform=FTransform::Identity;
        FBox SourceBounds{ForceInit};
        bool OriginalContributed{},Present{};
        uint64 Generation{}, GeometryRevision{}, PoseRevision{};
    };
    struct FRouteRecord
    {
        FNavPathSharedPtr Native, World;
        FSphericalNavGoalValue Goal;
        TWeakObjectPtr<const AActor> Agent;
        uint64 AgentBindingRevision{}, NavRevision{};
        bool Accepted{};
    };
    UPROPERTY() TObjectPtr<const USphericalNavigationConfig> Config;
    TWeakObjectPtr<ASphericalWorldRoot> SpatialRoot;
    TWeakObjectPtr<ANavMeshBoundsVolume> BoundsVolume;
    TWeakObjectPtr<ARecastNavMesh> Backend;
    FSphericalNavBinding Binding;
    experiment::NavChartDomain Chart{};
    ESphericalNavResult Status = ESphericalNavResult::InvalidBinding;
    TArray<FSource> Baseline;
    TMap<uint64,FSource> Obstacles;
    TMap<uint64,FRouteRecord> Routes;
    TArray<FBox> Dirty;
    TArray<FVector> Coverage;
    uint64 Epoch{}, NextRoute{}, PublishedRevision{}, DirtyFrame{};
    bool GenerationFinished = false;
    UFUNCTION() void OnGenerationFinished(ANavigationData* Data);
    bool IsBound() const;
    bool ApplyGeometryInternal(const FSphericalNavBinding& Expected,TConstArrayView<FSphericalObstacleUpdate> Updates);
    bool BackendSupportsDomain() const;
    bool HasLiveSources() const;
    bool VerifyCoverage() const;
    bool RouteCrossesDirty(const FNavigationPath& NativePath) const;
    bool ProjectWorldRoute(const FNavigationPath& NativePath, FNavigationPath& WorldPath, const AActor* MovingAgent) const;
    FSource Install(UPrimitiveComponent& Source, TSharedPtr<const FSphericalNavGeometry> Snapshot);
    void Withdraw(FSource& Source);
};
