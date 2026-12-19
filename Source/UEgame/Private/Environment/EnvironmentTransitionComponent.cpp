#include "Environment/EnvironmentTransitionComponent.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "Environment/EnvironmentConfig.h"
#include "World/Trees/TreeWorldComponent.h"
#include "Components/PrimitiveComponent.h"

UEnvironmentTransitionComponent::UEnvironmentTransitionComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
}

bool UEnvironmentTransitionComponent::Matches(uint64 Token,uint64 Recovery) const
{
    return Token && Token==JobToken && Recovery==Driver.Recovery && OwnerWorld.IsValid() &&
        OwnerWorld->Runtime.Token==Token && OwnerWorld->Runtime.Lease==Driver &&
        Stage!=EEnvironmentStage::Cancelled && Stage!=EEnvironmentStage::Failed;
}

bool UEnvironmentTransitionComponent::Fail()
{
    Stage=EEnvironmentStage::Failed;
    Ready.Reset();
    return false;
}

void UEnvironmentTransitionComponent::CancelJob()
{
    if (OwnerWorld.IsValid() && OwnerWorld->Runtime.Lease==Driver && Stage!=EEnvironmentStage::Open)
        OwnerWorld->AbortAdvance(Driver);
    OwnerWorld.Reset();
    Supports.Reset();
    Ready.Reset();
    ExpectedNav.Reset();
    Stage=EEnvironmentStage::Cancelled;
    JobToken=0;
}

bool UEnvironmentTransitionComponent::BeginSettlement(UEnvironmentWorldComponent& World,uint64 Token,
    FEnvironmentDriverLease Lease,TConstArrayView<FCombatSupportSample> StationaryBodies)
{
    using namespace experiment;
    auto& Current=World.Runtime;
    if (Matches(Token,Lease.Recovery) && OwnerWorld.Get()==&World && Lease==Driver) return true;
    if (!Token || !World.IsEnvironmentReady() || World.Pending || World.bFrozen ||
        Current.Mode!=EEnvironmentMode::Live || Current.Clock.schedule!=RainSchedule::Rescue ||
        Current.Lease.Run!=Lease.Run || Current.Lease.Recovery!=Lease.Recovery ||
        Current.Lease.Epoch!=Lease.Epoch || Current.Lease.Generation>=Lease.Generation) return false;
    for (const auto& Body:StationaryBodies)
        if (Body.Key.Run!=Lease.Run || Body.Key.RecoveryGeneration!=Lease.Recovery || Body.Support.IsStale() ||
            Body.Begin.A!=Body.End.A || Body.Begin.B!=Body.End.B || Body.Begin.Radius!=Body.End.Radius) return false;
    double Limit=FMath::Max(300.,Current.Clock.seconds);
    for (const auto& Fuel:Current.Materials)
    {
        if (!EnvironmentRules::Valid(Fuel)) return false;
        Limit+=Fuel.remaining/Fuel.rate;
    }
    if (!FMath::IsFinite(Limit) || !World.Forest->BindDriver(Lease.Epoch,Lease.Generation)) return false;
    Current.Mode=EEnvironmentMode::Settling;
    Current.Lease=Lease;
    Current.Step=Current.Group=0;
    Current.Token=Token;
    Supports.Reset();
    Supports.Append(StationaryBodies);
    RescueEnd=Current.Clock.seconds;
    Bound=Limit+1.;
    OwnerWorld=&World;
    Driver=Lease;
    JobToken=Token;
    Ready.Reset();
    Stage=EEnvironmentStage::SettlingOldEra;
    return true;
}

bool UEnvironmentTransitionComponent::ResumeAfterRecovery(UEnvironmentWorldComponent& World,
    uint64 NewToken,FEnvironmentDriverLease Lease,TConstArrayView<FCombatSupportSample> StationaryBodies,
    USphericalNavigationComponent& Navigation)
{
    auto& State=World.Runtime;
    if (Matches(NewToken,Lease.Recovery) && Driver==Lease && OwnerWorld.Get()==&World) return true;
    if (!Lease.Recovery || !NewToken || !World.IsEnvironmentReady() || World.Pending || World.bFrozen ||
        Lease.Run!=State.Lease.Run || Lease.Recovery!=State.Lease.Recovery ||
        Lease.Epoch!=State.Lease.Epoch || Lease.Generation<=State.Lease.Generation) return false;
    if (State.Mode==EEnvironmentMode::Live && State.Clock.schedule==experiment::RainSchedule::Rescue)
        return BeginSettlement(World,NewToken,Lease,StationaryBodies);
    if (State.Mode==EEnvironmentMode::Settling)
    {
        // The old combat owner is already gone. Reuse its last committed
        // position, including rain event consumption and every retained region.
        State.Mode=EEnvironmentMode::Live;
        if (BeginSettlement(World,NewToken,Lease,StationaryBodies)) return true;
        State.Mode=EEnvironmentMode::Settling;
        return false;
    }
    const bool bInstalled=State.Mode==EEnvironmentMode::Standby ||
        (State.Mode==EEnvironmentMode::Live && State.Clock.schedule==experiment::RainSchedule::None);
    const auto Binding=Navigation.GetBinding();
    if (!World.Outcome || (!bInstalled && State.Mode!=EEnvironmentMode::Sealed) ||
        Binding.Run!=Lease.Run || Binding.WorldGeneration!=Lease.Recovery ||
        Binding.SpatialRevision!=World.Space || !Binding.Epoch ||
        !World.Forest->BindDriver(Lease.Epoch,Lease.Generation)) return false;
    auto Rebound=MakeShared<experiment::EnvironmentOutcome>(*World.Outcome);
    Rebound->key.token=NewToken;
    Rebound->key.recovery=Lease.Recovery;
    World.Outcome=Rebound;
    State.Lease=Lease;
    State.Token=NewToken;
    if (bInstalled) State.Mode=EEnvironmentMode::Standby;
    Driver=Lease;
    JobToken=NewToken;
    OwnerWorld=&World;
    Supports.Reset();
    BuildKey=Binding;
    ExpectedNav=&Navigation;
    Ready.Reset();
    Stage=bInstalled ? EEnvironmentStage::WaitingReady : EEnvironmentStage::PreparingLayout;
    return true;
}

bool UEnvironmentTransitionComponent::PumpSettlement(uint64 Token,uint64 Recovery)
{
    using namespace experiment;
    if (!Matches(Token,Recovery)) return false;
    if (Stage!=EEnvironmentStage::SettlingOldEra) return Stage==EEnvironmentStage::PreparingLayout;
    auto& World=*OwnerWorld.Get();
    if (!World.IsEnvironmentReady() || World.bFrozen) return Fail();
    const auto& Current=World.Runtime;
    const auto Policy=World.Settings->Policy();
    for (const auto& Body:Supports)
        if (Body.Support.IsStale() || (Body.Support.IsValid() &&
            (!Body.Support->IsRegistered() || !Body.Support->IsQueryCollisionEnabled()))) return Fail();
    for (int32 Count=0;Count<World.Settings->StepsPerPump;++Count)
    {
        if (EnvironmentRules::CanSealOldEra(Current.Clock,{RescueEnd,false,World.Pending.IsValid()},Current.Materials))
        {
            if (!World.CaptureOutcome(RescueEnd,Supports)) return Fail();
            Stage=EEnvironmentStage::PreparingLayout;
            return true;
        }
        FTreeMotionSpan Motion;
        if (!World.Forest->PrepareMotionSpan(0,Supports,Motion)) return Fail();
        bool bMoving=false;
        for (const auto& Path:Motion.Trees)
        {
            if (Path.bUnresolved) return Fail();
            if (Path.Next.Mode!=ETreeMotion::Stationary && Path.Next.Mode!=ETreeMotion::Settled) bMoving=true;
        }
        const auto Limit=EnvironmentRules::NextBoundary(Current.Clock,Policy,Current.Materials,Bound,bMoving);
        if (!Limit || *Limit<=Current.Clock.seconds) return Fail();
        FCombatEnvironmentSpan Input;
        Input.Run=Driver.Run;
        Input.Recovery=Driver.Recovery;
        Input.Step=Current.Step+1;
        Input.Group=1;
        Input.Seconds=*Limit-Current.Clock.seconds;
        Input.Bodies=Supports;
        for (;;)
        {
            const auto Accepted=World.PrepareAdvance(Driver,Input,true);
            if (Accepted && *Accepted==Input.Seconds)
            {
                if (World.CommitAdvance(Driver,Input)) break;
                World.AbortAdvance(Driver);
                return Fail();
            }
            World.AbortAdvance(Driver);
            if (!Accepted || !(*Accepted>0 && *Accepted<Input.Seconds)) return Fail();
            Input.Seconds=*Accepted;
        }
    }
    return true;
}

bool UEnvironmentTransitionComponent::PrepareRevisit(uint64 Token,FEnvironmentDriverLease Standby,
    uint64 LayoutRevision,USphericalNavigationComponent& Navigation)
{
    if (!Matches(Token,Standby.Recovery)) return false;
    if (Stage==EEnvironmentStage::WaitingReady || Stage==EEnvironmentStage::Ready)
        return Standby==Driver && LayoutRevision==OwnerWorld->Runtime.LayoutRevision && ExpectedNav.Get()==&Navigation;
    if (Stage!=EEnvironmentStage::PreparingLayout || !LayoutRevision || Standby.Run!=Driver.Run ||
        Standby.Generation<=Driver.Generation || Standby.Epoch!=Driver.Epoch+1) return false;
    const auto Binding=Navigation.GetBinding();
    if (Binding.Run!=Driver.Run || Binding.WorldGeneration!=Driver.Recovery ||
        Binding.SpatialRevision!=OwnerWorld->Space || !Binding.Epoch) return false;
    if (!OwnerWorld->InstallRevisit(Standby,LayoutRevision)) return Fail();
    BuildKey=Navigation.GetBinding();
    ExpectedNav=&Navigation;
    Driver=Standby;
    Stage=EEnvironmentStage::WaitingReady;
    return true;
}

TOptional<FEnvironmentReady> UEnvironmentTransitionComponent::PollEnvironmentReady(
    uint64 Token,uint64 Recovery,USphericalNavigationComponent& Navigation)
{
    if (!Matches(Token,Recovery) || ExpectedNav.Get()!=&Navigation ||
        (Stage!=EEnvironmentStage::WaitingReady && Stage!=EEnvironmentStage::Ready)) return {};
    const auto& State=OwnerWorld->Runtime;
    const auto Revision=Navigation.GetPublishedRevision();
    FEnvironmentBoundary Layout;
    if (Navigation.GetBinding()!=BuildKey || !Revision || !OwnerWorld->Outcome ||
        State.Mode!=EEnvironmentMode::Standby || OwnerWorld->bFrozen || OwnerWorld->Pending ||
        !OwnerWorld->CapturePaths(Layout,{},0))
    {
        Ready.Reset();
        Stage=EEnvironmentStage::WaitingReady;
        return {};
    }
    for (const auto& Body:Layout.Motion.Trees)
    {
        const auto& K=Body.Key;
        if (!Navigation.MatchesObstacle(K.entity,K.generation,K.geometryRevision,K.poseRevision))
        {
            Ready.Reset();
            Stage=EEnvironmentStage::WaitingReady;
            return {};
        }
    }
    Ready=FEnvironmentReady{Driver.Run,Recovery,Token,Driver.Epoch,OwnerWorld->Outcome->key.revision,
        State.LayoutRevision,Revision};
    Stage=EEnvironmentStage::Ready;
    return Ready;
}

bool UEnvironmentTransitionComponent::OpenRevisit(const FEnvironmentReady& Receipt,
    USphericalNavigationComponent& Navigation)
{
    const auto Live=PollEnvironmentReady(Receipt.Token,Receipt.Recovery,Navigation);
    if (!Live || Receipt!=*Live) return false;
    OwnerWorld->Runtime.Mode=EEnvironmentMode::Live;
    Stage=EEnvironmentStage::Open;
    return true;
}
