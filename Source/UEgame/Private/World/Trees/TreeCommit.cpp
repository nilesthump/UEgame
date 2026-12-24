#include "World/Trees/PreparedTreeTransaction.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeGeometryComponent.h"
#include "World/Trees/TreeMotionComponent.h"
#include "World/Navigation/SphericalMaterialNavigationObserver.h"

bool FPreparedTreeTransaction::Matches(const FCombatEnvironmentSpan& Current) const
{
    auto Same=[](const FCombatSegment& A,const FCombatSegment& B){
        return A.A==B.A && A.B==B.B && A.Radius==B.Radius;
    };
    if (Current.Run!=Input.Run || Current.Recovery!=Input.Recovery || Current.Step!=Input.Step ||
        Current.Group!=Input.Group || Current.Seconds!=Input.Seconds || Current.Cut!=Input.Cut ||
        Current.bVertical!=Input.bVertical || Current.LockedForward!=Input.LockedForward ||
        !Same(Current.SwordStart,Input.SwordStart) || !Same(Current.SwordEnd,Input.SwordEnd) ||
        Current.Bodies.Num()!=Input.Bodies.Num() || Current.Ignitions.Num()!=Input.Ignitions.Num()) return false;
    for (int32 I=0;I<Input.Bodies.Num();++I)
    {
        const auto& A=Input.Bodies[I];
        const auto& B=Current.Bodies[I];
        if (A.Key!=B.Key || A.Support.IsStale() || A.Support!=B.Support || !Same(A.Begin,B.Begin) || !Same(A.End,B.End))
            return false;
    }
    for (int32 I=0;I<Input.Ignitions.Num();++I)
    {
        const auto& A=Input.Ignitions[I];
        const auto& B=Current.Ignitions[I];
        if (A.Action!=B.Action || A.ProjectileEntity!=B.ProjectileEntity || A.Center!=B.Center || A.RadiusCm!=B.RadiusCm)
            return false;
    }
    return !Current.Cut || (Current.Cut->Action==Action && Current.Cut->Revision==WeaponRevision);
}

bool FPreparedTreeTransaction::ValidateStagedGeometry(const FTransfer& Transfer,const FChanges& Changes) const noexcept
{
    if (!World.bBarrier || Changes.key!=Key || Transfer.key!=Key || !World.bReady ||
        World.DriverEpoch!=Key.prefix.epoch || World.DriverGeneration!=Key.prefix.driverGeneration ||
        World.Forest.Num()!=Sources.Num() || World.Navigation.IsStale()) return false;
    for (const auto& S:Sources)
        if (!IsValid(S.Tree) || !IsValid(S.Body) || S.Tree->CaptureMaterial().Key!=S.Key ||
            S.Tree->Geometry()!=S.Body || !S.Tree->GetActorTransform().Equals(S.Pose) ||
            !S.Body->GetComponentTransform().Equals(S.Pose) || !S.Body->IsQueryCollisionEnabled() ||
            (S.bReplace && !S.Body->ValidateStagedBody(true))) return false;
    for (const auto& T:Targets)
        if (!IsValid(T.Tree) || !IsValid(T.Body) || (T.bGeometry && !T.Body->ValidateStagedBody(false))) return false;
    return true;
}

FPreparedTreeTransaction::FActivation FPreparedTreeTransaction::ActivatePreparedCollision(const FChanges&) noexcept
{
    auto Restore=[&](){
        bool bGood=true;
        for (auto Body:World.Staged) bGood&=Body->ActivatePreparedGeometry(false);
        for (const auto& S:Sources)
            if (S.bReplace) bGood&=S.Body->ActivatePreparedGeometry(true);
        return bGood ? FActivation::OldGroupRestored : FActivation::RestorationFault;
    };
    for (auto Body:World.Staged)
    {
        if (!Body->ActivatePreparedGeometry(true)) return Restore();
#if WITH_DEV_AUTOMATION_TESTS
        if (World.bFailActivation) { World.bFailActivation=false; return Restore(); }
#endif
    }
    for (const auto& S:Sources)
        if (S.bReplace && !S.Body->ActivatePreparedGeometry(false)) return Restore();
    return FActivation::Installed;
}

void FPreparedTreeTransaction::PublishGeometryAndPoseNoFail(const FTransactionKey&) noexcept
{
    World.Forest.Reset();
    for (const auto& S:Sources)
    {
        if (S.bReplace) S.Body->SetVisibility(false);
        if (S.bRetire) World.Retired.Add(S.Key.entity);
    }
    for (auto& T:Targets)
    {
        if (!T.Tree->GetActorTransform().Equals(T.Pose,0.))
            T.Tree->SetActorTransform(T.Pose,false,nullptr,ETeleportType::TeleportPhysics);
        if (T.bGeometry) T.Tree->ApplyPreparedMaterial(MoveTemp(T.Material),T.Body);
        else T.Tree->PublishPose(T.Material.Key.poseRevision);
        T.Tree->Motion()->CommitMotionSegment(T.Motion);
        World.Forest.Add(T.Tree);
    }
    ++World.Revision;
    World.LastPrefix=Key.prefix;
}

TOptional<double> UTreeWorldComponent::PrepareCutStep(const FCombatEnvironmentSpan& Input,const FTreeMotionSpan& Motion,
    const FTreeEnvironmentRequest& Request,experiment::material::EnvironmentParticipant& Participant)
{
    const auto& P=Request.Prefix;
    if (!IsForestReady() || bFrozen || Pending || !DriverEpoch || Input.Run!=RunId || Input.Recovery!=RecoveryId ||
        P.run!=RunId || P.recoveryGeneration!=RecoveryId || P.epoch!=DriverEpoch ||
        P.driverGeneration!=DriverGeneration || P.stepSerial!=Input.Step || P.contactGroup!=Input.Group ||
        !FMath::IsFinite(P.beginWorldSeconds) || !FMath::IsFinite(P.endWorldSeconds) || P.beginWorldSeconds<0 ||
        P.endWorldSeconds<P.beginWorldSeconds || !FMath::IsFinite(Input.Seconds) || Input.Seconds<0 ||
        !FMath::IsNearlyEqual(P.endWorldSeconds-P.beginWorldSeconds,Input.Seconds,1.e-7) ||
        (LastPrefix && (P.beginWorldSeconds<LastPrefix->endWorldSeconds || P.stepSerial<LastPrefix->stepSerial ||
            (P.stepSerial==LastPrefix->stepSerial && P.contactGroup<=LastPrefix->contactGroup))) ||
        (Input.Cut && (Input.Cut->Action.source.run!=RunId || Input.Cut->LimitCm!=GetCutLimitCm() ||
            !Input.Cut->Action.serial || !(Input.SwordStart.Radius>0) || Input.SwordStart.Radius!=Input.SwordEnd.Radius ||
            Input.SwordStart.A.ContainsNaN() || Input.SwordStart.B.ContainsNaN() ||
            Input.SwordEnd.A.ContainsNaN() || Input.SwordEnd.B.ContainsNaN())) ||
        !PrepareMotionPrefix(Motion,Input) || Serial==MAX_uint64) return {};
    Pending=MakeShared<FPreparedTreeTransaction>(*this,Participant,Input,experiment::material::TransactionKey{P,++Serial});
    const auto Accepted=Pending->Prepare(Motion,Request);
    if (!Accepted || !Pending->Receipt) AbortPreparedStep();
    return Accepted;
}

void UTreeWorldComponent::AbortPreparedStep()
{
    if (bBarrier) return;
    TGuardValue<bool> Guard(bBarrier,true);
    if (Pending && Pending->Receipt) Pending->Receipt->Cancel(Pending->Environment);
    Pending.Reset();
    for (auto Body:Staged) if (IsValid(Body)) Body->DestroyComponent();
    for (auto Tree:NewActors) if (IsValid(Tree)) Tree->Destroy();
    Staged.Reset();
    NewActors.Reset();
}

bool UTreeWorldComponent::CommitPreparedStep(const FCombatEnvironmentSpan& Input)
{
    using namespace experiment::material;
    if (!IsForestReady() || bFrozen || !Pending || !Pending->Receipt) return false;
    if (!Pending->Matches(Input)) { AbortPreparedStep(); return false; }
    CommitResult Result;
    {
        TGuardValue<bool> Guard(bBarrier,true);
        Result=Pending->Receipt->CommitPreparedStep(Pending->Key.prefix,*Pending,Pending->Environment,Input.Cut);
    }
    if (Result!=CommitResult::Committed)
    {
        if (Result==CommitResult::RestorationFault) bReady=false;
        AbortPreparedStep();
        return false;
    }
    Staged.Reset();
    NewActors.Reset();
    if (Navigation.IsValid())
    {
        FSphericalMaterialNavigationObserver Observer(*Navigation,Navigation->GetBinding(),
            [this](const auto& K,auto& Update){return ResolveObstacle(K,Update);});
        Pending->Receipt->NotifyNavigationAfterBarrier(Observer);
        if (!Pending->Retained.empty() && !Observer.WasApplied()) bReady=false;
    }
#if WITH_DEV_AUTOMATION_TESTS
    if (bFailNavigation && !Pending->Retained.empty()) { bFailNavigation=false; bReady=false; }
#endif
    for (const auto& S:Pending->Sources)
    {
        if (S.bRetire) S.Tree->Destroy();
        else if (S.bReplace) S.Body->DestroyComponent();
    }
    CollectCommittedAudio(*Pending);
    Pending.Reset();
    // A navigation publication fault closes future admission. The prefix,
    // environment patch and blade ledger above have already been committed.
    return true;
}
