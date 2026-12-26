#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/CombatPresentationTrace.h"
#include "Combat/ExperimentCombatConfig.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/ExperimentProjectile.h"
#include "Combat/ExperimentWeapon.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "Combat/CombatSpan.h"
#include "experiment/Combat/AttackDirectionRules.h"

bool UExperimentCombatWorldComponent::EnqueueIntent(const FPlayerAttackIntent& Intent)
{
    if (!IsCombatReady() || bFrozen || !Bindings.Gameplay() || Intent.Aim.Binding!=Bindings.PlayerKey ||
        Intent.Input.run!=Bindings.PlayerKey.Run || Intent.Input.recoveryGeneration!=Bindings.PlayerKey.RecoveryGeneration ||
        !Intent.Input.controlEpoch || !Intent.Input.inputId || Intent.SourceOrder<=LastInput ||
        !Intent.Aim.ViewSerial || !Intent.Aim.ViewRevision || Intent.Aim.GameFrame!=GFrameCounter ||
        Intent.Aim.Direction.ContainsNaN() || !Intent.Aim.Direction.IsNormalized() ||
        Intent.Attack>EPlayerAttack::Rock || (Bindings.IsIntentCurrent && !Bindings.IsIntentCurrent(Intent))) return false;
    Requests.Add(Intent);
    LastInput=Intent.SourceOrder;
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    if (FCombatPresentationTrace::Observed().IsBound())
        FCombatPresentationTrace::Observed().Broadcast(*this,
            {FCombatPresentationTrace::EStage::Queued,FPlatformTime::Cycles64(),&Intent});
#endif
    return true;
}

FPlayerCombatStatus UExperimentCombatWorldComponent::CaptureStatus(const FSphericalMotionKey& Key) const
{
    if (Key!=Bindings.PlayerKey || !IsCombatReady()) return {};
    const auto Time=Bindings.Clock();
    if (!Time) return {};
    return {Members[0].Vital->IsAlive(),Members[0].Vital->IsStaggered(Time->engineWorldSeconds)};
}

FPlayerCombatSnapshot UExperimentCombatWorldComponent::CaptureThreats(const FSphericalMotionKey& Key) const
{
    const auto Status=CaptureStatus(Key);
    FPlayerCombatSnapshot Out{Status.bAlive,Status.bStaggered,false,{}};
    if (!Out.bAlive || bFrozen) return Out;
    for (const auto& M:Members)
    {
        if (!M.Weapon.IsValid() || !M.Vital->IsAlive()) continue;
        const auto& W=M.Weapon->ReadWeapon();
        if (!W.bClub) continue;
        using Kind=experiment::DodgeThreatKind;
        auto Add=[&](const auto& A,Kind Type,FCombatSegment S){
            Out.ActiveSweeps.Add({{A.source.run,A.source.entity,A.source.generation,A.serial,Type},S.A,S.B,S.Radius});
        };
        if (W.Swing && M.Weapon->Phase()!=ECombatAttackPhase::Recovery)
        {
            const double Left=Settings->ClubWindupSeconds+Settings->ClubSeconds-W.Swing->Elapsed;
            const int32 Count=FMath::Max(1,FMath::CeilToInt(Left/Settings->MaximumSubstepSeconds));
            for (int32 I=0;I<=Count;++I)
                Add(W.Swing->Action,W.Swing->bVertical ? Kind::Vertical : Kind::Horizontal,
                    M.Weapon->SampleMotion(M.Character->GetActorLocation(),Left*I/Count));
        }
        if (M.Unarmed.Capture && M.Unarmed.Phase()!=ECombatAttackPhase::Recovery)
            if (const auto Active=M.Unarmed.Capture())
                Add(Active->key,Kind::Unarmed,M.Unarmed.Sample(M.Character->GetActorLocation(),0));
    }
    Out.bComplete=true;
    return Out;
}

bool UExperimentCombatWorldComponent::RegisterStoryParticipant(FSphericalMotionKey Key,UPrimitiveComponent& Contact)
{
    return !Bindings.bRevisit && !bFrozen && !bProcessing && IsCombatReady() && AddStoryMember(Key,Contact);
}

bool UExperimentCombatWorldComponent::AddStoryMember(FSphericalMotionKey Key,UPrimitiveComponent& Contact)
{
    const auto& K=Bindings.PlayerKey;
    if (!Key.Entity || !Key.BindingRevision ||
        Key.Run!=K.Run || Key.SpatialRevision!=K.SpatialRevision || Key.RecoveryGeneration!=K.RecoveryGeneration ||
        Reserved.Contains(Key.Entity) || !IsValid(&Contact) || Contact.GetWorld()!=GetWorld() ||
        !Contact.IsRegistered() || !Contact.IsQueryCollisionEnabled() || !IsValid(Contact.GetOwner()) ||
        Members.ContainsByPredicate([&](const auto& M){
            return M.StoryContact.Get()==&Contact || M.Character.Get()==Contact.GetOwner() ||
                (M.StoryContact.IsValid() && M.StoryContact->GetOwner()==Contact.GetOwner());
        })) return false;
    auto& M=Members.Emplace_GetRef();
    M.Key=Key;
    M.bStory=true;
    M.StoryContact=&Contact;
    M.StoryTransform=Contact.GetComponentTransform();
    Reserved.Add(Key.Entity);
    return true;
}

bool UExperimentCombatWorldComponent::BindUnarmed(FSphericalMotionKey Key,FCombatUnarmedPort Port)
{
    if (!IsCombatReady() || bFrozen || bProcessing || !Port.Component.IsValid() || !Port.TryStart ||
        !Port.Capture || !Port.Sample || !Port.TravelBound || !Port.CommitHit || !Port.Advance || !Port.Cancel ||
        !Port.Phase || !Port.PhaseRemaining || !Port.TargetRevision) return false;
    for (auto& M:Members)
        if (M.Key==Key && M.Weapon.IsValid() && M.Weapon->ReadWeapon().bClub &&
            Port.Component->GetOwner()==M.Character.Get() && !M.Unarmed.Capture)
        {
            M.Unarmed=MoveTemp(Port);
            return true;
        }
    return false;
}

const AExperimentWeapon* UExperimentCombatWorldComponent::FindWeapon(FSphericalMotionKey Key) const
{
    for (const auto& M:Members) if (M.Key==Key) return M.Weapon.Get();
    return nullptr;
}

bool UExperimentCombatWorldComponent::RequestPickup(FSphericalMotionKey Key,double ReachCm)
{
    if (bFrozen || bProcessing || !IsCombatReady() || !Bindings.Gameplay() || !FMath::IsFinite(ReachCm)) return false;
    for (auto& M:Members)
        if (M.Key==Key && M.Weapon.IsValid() && M.Weapon->ReadWeapon().bClub && M.Vital->IsAlive() &&
            !M.Vital->IsAirborneAfterParry() && (!M.Unarmed.Capture || !M.Unarmed.Capture()))
        {
            const auto& Club=M.Weapon->ReadWeapon();
            if (!Club.bResting || !M.Character->GetCharacterMovement()->IsMovingOnGround()) return false;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(CombatPickup),true,M.Character.Get());
            if (GetWorld()->LineTraceTestByObjectType(M.Character->GetActorLocation(),M.Weapon->GetActorLocation(),
                FCollisionObjectQueryParams::AllObjects,Query)) return false;
            return M.Weapon->TryAttach(*M.Character,ReachCm);
        }
    return false;
}

bool UExperimentCombatWorldComponent::RequestNpcAttack(FSphericalMotionKey Key,FVector Aim,experiment::DodgeThreatKind Kind)
{
    if (bFrozen || !IsCombatReady() || !Bindings.Gameplay() || !Aim.IsNormalized() || Aim.ContainsNaN() ||
        Kind>experiment::DodgeThreatKind::Unarmed || NpcRequests.ContainsByPredicate([&](const auto& R){return R.Key==Key;}))
        return false;
    const auto* W=FindWeapon(Key);
    if (!W || !W->ReadWeapon().bClub) return false;
    const auto& AI=Bindings.Encounter;
    const auto Target=AI.Current ? AI.Current() : FCombatTarget{};
    if (AI.Current && (!Target.Revision || !Target.Key.Entity)) return false;
    NpcRequests.Add({Key,Aim,Kind,Target});
    return true;
}

void UExperimentCombatWorldComponent::CancelStaleWindups()
{
    const auto& Port=Bindings.Encounter;
    if (!Port.Current) return;
    const auto Target=Port.Current();
    for (auto& M:Members)
    {
        if (M.Weapon.IsValid() && M.Weapon->Phase()==ECombatAttackPhase::Windup &&
            M.Weapon->Runtime.Swing->TargetRevision!=Target.Revision) M.Weapon->Runtime.Swing.Reset();
        if (M.Unarmed.Phase && M.Unarmed.Phase()==ECombatAttackPhase::Windup &&
            M.Unarmed.TargetRevision()!=Target.Revision) M.Unarmed.Cancel();
    }
}

bool UExperimentCombatWorldComponent::StartNpc(const FNpcIntent& Intent)
{
    for (auto& M:Members)
    {
        if (M.Key!=Intent.Key) continue;
        const auto& AI=Bindings.Encounter;
        if (AI.Current && (AI.Current()!=Intent.Target || !M.Character->GetCharacterMovement()->IsMovingOnGround() ||
            !Members.ContainsByPredicate([&](const auto& Target){
                return Target.Key==Intent.Target.Key && !Target.bStory && Target.Vital->IsAlive() &&
                    Target.Vital->CaptureState().State.role!=experiment::CombatRole::Goblin;
            }) || !AI.CanStart(M.Key,Intent.Target,Intent.Aim,Intent.Kind))) return false;
        if (!M.Vital->IsAlive() || M.Vital->IsAirborneAfterParry() || M.Weapon->ReadWeapon().Swing ||
            (M.Unarmed.Capture && M.Unarmed.Capture()) || M.LastAction==MAX_uint64) return false;
        const experiment::CombatActionKey Key{FCombatDataMapper::ToCore(M.Key),++M.LastAction};
        if (Intent.Kind==experiment::DodgeThreatKind::Unarmed)
            return M.Weapon->ReadWeapon().bDropped && M.Unarmed.TryStart &&
                M.Unarmed.TryStart(Key,Intent.Aim,Intent.Target.Revision);
        return M.Weapon->TryStartSwing(Key,Intent.Aim,M.Character->GetActorUpVector(),
            Intent.Kind==experiment::DodgeThreatKind::Vertical,0.,Intent.Target.Revision);
    }
    return false;
}

bool UExperimentCombatWorldComponent::StartPlayer(const FPlayerAttackIntent& Intent,FCombatBatch& Batch)
{
    using namespace experiment;
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    const uint64 Entered=FCombatPresentationTrace::Observed().IsBound() ? FPlatformTime::Cycles64() : 0;
#endif
    auto& Player=Members[0];
    const auto Time=Bindings.Clock();
    if (!Time || !Player.Vital->IsAlive() || Player.Vital->IsStaggered(Time->engineWorldSeconds) ||
        Intent.Aim.GameFrame!=GFrameCounter || Player.LastAction==MAX_uint64 ||
        (Bindings.IsIntentCurrent && !Bindings.IsIntentCurrent(Intent))) return false;
    const CombatActionKey Key{FCombatDataMapper::ToCore(Player.Key),++Player.LastAction};
    const auto Aim=Intent.Aim.Direction;
    const auto Up=Hero->GetActorUpVector();
    const auto Center=Hero->GetActorLocation();
    const bool bSword=Intent.Attack==EPlayerAttack::Horizontal || Intent.Attack==EPlayerAttack::Vertical;
    const auto Origin=bSword ? Center : Center+Up*Settings->MuzzleHeightCm+Aim*Settings->MuzzleForwardCm;
    const auto Move=bSword ? CombatMove::Sword :
        (Intent.Attack==EPlayerAttack::Fireball ? CombatMove::Fireball : CombatMove::Rock);
    std::vector<GoblinReference> Targets;
    for (const auto& M:Members)
        if (!M.bStory && M.Vital->CaptureState().State.role==CombatRole::Goblin)
            Targets.push_back({M.Key.Entity,M.Key.BindingRevision,FCombatDataMapper::Meters(M.Character->GetActorLocation()),
                M.Vital->IsAlive()});
    const auto Directed=Bindings.bRevisit ? std::optional<bool>{false} :
        AttackDirectionRules::EvaluateTowardGoblin({Frame,FCombatDataMapper::Meters(Origin),
        FCombatDataMapper::Direction(Aim),bSword ? AttackAxis::Swing : AttackAxis::Projectile,
        FMath::DegreesToRadians(Settings->DirectedHalfAngleDegrees),Targets,5});
    if (!Directed)
    {
        UE_LOG(LogTemp,Error,TEXT("Invalid combat direction snapshot"));
        return false;
    }
    if (bSword)
    {
        if (!Player.Weapon->TryStartSwing(Key,Aim,Up,Intent.Attack==EPlayerAttack::Vertical,
            Bindings.Environment.CutLimitCm)) return false;
    }
    else
    {
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(CombatMuzzle),true,Hero.Get());
        // Match the flight sampler: a retired standing capsule cannot block
        // only the first few centimetres of a shot over a fallen character.
        for (const auto& M:Members)
            if (!M.bStory && !M.Vital->IsAlive()) Params.AddIgnoredActor(M.Character.Get());
        const auto Shape=FCollisionShape::MakeSphere(float(Settings->ProjectileRadiusCm));
        const auto Mask=FCollisionObjectQueryParams::AllObjects;
        if (GetWorld()->SweepSingleByObjectType(Hit,Center,Origin,FQuat::Identity,Mask,Shape,Params) && Hit.Time<1.f)
            return false;
        const LatitudeLaunch Launch{Frame,FCombatDataMapper::Meters(Origin),FCombatDataMapper::Direction(Aim),
            Settings->ProjectileRangeMeters};
        const auto Start=LatitudeTrajectory::SampleAtDistance(Launch,0);
        if (!Start || Start->radiusMeters<Envelope.minimumMuzzleRadiusMeters ||
            Start->radiusMeters>Envelope.maximumMuzzleRadiusMeters ||
            FMath::Abs(Start->latitudeRadians)>Envelope.maximumAbsLatitudeRadians) return false;
        const uint64 Entity=Bindings.ReserveProjectile();
        if (!Entity || Reserved.Contains(Entity)) return false;
        Reserved.Add(Entity);
        auto* P=GetWorld()->SpawnActor<AExperimentProjectile>();
        if (!P) return false;
        if (!P->InitializeLaunch({Entity,Player.Key.SpatialRevision,ConfigRevision,Key,Move,Launch,0,false},*Settings))
        {
            P->Destroy();
            return false;
        }
        Flights.Add(P);
    }
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    if (Entered)
    {
        const auto Created=FPlatformTime::Cycles64();
        AActor* Actor=bSword ? static_cast<AActor*>(Player.Weapon.Get()) : Flights.Last().Get();
        const uint64 Entity=bSword ? Player.Weapon->ReadWeapon().Entity : Flights.Last()->ReadFlight().Entity;
        FCombatPresentationTrace::Observed().Broadcast(*this,
            {FCombatPresentationTrace::EStage::Created,Created,&Intent,Step,Entered,Key,Actor,Entity});
    }
#endif
    StageAudio(Player,bSword ? EWorldAudioCue::SwordSwing : EWorldAudioCue::Cast,Origin);
    if (Bindings.bRevisit) return true;
    Batch.Executions.Add({*Time,Key.serial,*CombatRules::PlayerMethod(Move),*Directed,Intent.Input});
    if (*Directed && Bindings.Encounter.OnDirected)
    {
        Bindings.Encounter.OnDirected(Batch.Executions.Last());
        CancelStaleWindups();
    }
    return true;
}
