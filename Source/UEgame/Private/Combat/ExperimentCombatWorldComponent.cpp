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

UExperimentCombatWorldComponent::UExperimentCombatWorldComponent()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.bStartWithTickEnabled=false;
    PrimaryComponentTick.TickGroup=TG_PostUpdateWork;
}

bool UExperimentCombatWorldComponent::PrepareEnvelope()
{
    TArray<const UBoxComponent*> Walls;
    Spatial->GetAirWalls(Walls);
    if (Walls.Num()!=4 || !Spatial->GetSurface()) return false;
    const FVector Up=FCombatDataMapper::ToVector(Frame.up);
    const FVector Center=FCombatDataMapper::Centimeters(Frame.centerMeters);
    double MinHeight=TNumericLimits<double>::Max(),MaxRadius=0,Side=0;
    for (const auto* Wall:Walls)
    {
        if (!IsValid(Wall) || !Wall->IsQueryCollisionEnabled()) return false;
        for (int32 I=0;I<8;++I)
        {
            const auto Corner=Wall->GetUnscaledBoxExtent()*FVector(I&1?1:-1,I&2?1:-1,I&4?1:-1);
            const auto Point=(Wall->GetComponentTransform().TransformPosition(Corner)-Center)/100.;
            MinHeight=FMath::Min(MinHeight,FVector::DotProduct(Up,Point));
            MaxRadius=FMath::Max(MaxRadius,Point.Size());
            Side=FMath::Max(Side,FVector::VectorPlaneProject(Point,Up).Size());
        }
    }
    // Enclose the full playable prism, including airborne launches, and pad
    // every side for the muzzle even if the player's centre touches a wall.
    const double Padding=(Settings->MuzzleForwardCm+FMath::Abs(Settings->MuzzleHeightCm))/100.;
    const auto Axis=FCombatDataMapper::ToVector(Frame.northAxis);
    const double Cap=FMath::Abs(FMath::Asin(FVector::DotProduct(Up,Axis)))+
        FMath::Atan2(Side+Padding,MinHeight-Padding);
    Envelope={MinHeight-Padding,MaxRadius+Padding,Cap,Settings->ProjectileRangeMeters,
        Settings->ProjectileRadiusCm/100.,(Settings->ChordErrorCm+Settings->ContactToleranceCm)/100.,1.,1.55};
    return experiment::LatitudeTrajectory::ValidateLaunchDomain(Frame,Envelope);
}

bool UExperimentCombatWorldComponent::RegisterMember(FSphericalMotionKey Key,ACharacter& Character,
    experiment::CombatRole Role,uint64 WeaponId)
{
    const auto& K=Bindings.PlayerKey;
    if (!Key.Run || Key.Run!=K.Run || Key.RecoveryGeneration!=K.RecoveryGeneration ||
        Key.SpatialRevision!=K.SpatialRevision || !Key.Entity || !Key.BindingRevision ||
        Reserved.Contains(Key.Entity) || Character.GetWorld()!=GetWorld() || !Character.GetCapsuleComponent() ||
        !Character.GetCapsuleComponent()->IsQueryCollisionEnabled() ||
        Members.ContainsByPredicate([&](const auto& M){return M.Character.Get()==&Character;})) return false;
    auto* Vital=Character.FindComponentByClass<UExperimentCombatantComponent>();
    if (!Vital || Vital->GetBinding()!=Key || Vital->CaptureState().State.role!=Role) return false;
    Reserved.Add(Key.Entity);
    auto& M=Members.Emplace_GetRef();
    M.Key=Key;
    M.Character=&Character;
    M.Vital=Vital;
    M.Current=M.Previous=FCombatSegment::Body(*Character.GetCapsuleComponent());
    AddTickPrerequisiteComponent(Character.GetCharacterMovement());
    if (WeaponId)
    {
        if (Reserved.Contains(WeaponId)) return false;
        Reserved.Add(WeaponId);
        auto* Weapon=GetWorld()->SpawnActor<AExperimentWeapon>();
        M.Weapon=Weapon;
        return Weapon && Weapon->InitializeWeapon(WeaponId,FCombatDataMapper::ToCore(Key),Character,*Settings,
            Role==experiment::CombatRole::Goblin);
    }
    return true;
}

bool UExperimentCombatWorldComponent::BindRun(AExperimentCharacter& Player,ASphericalWorldRoot& Root,
    UExperimentCombatConfig& Config,FCombatWorldBindings In)
{
    const auto& K=In.PlayerKey;
    if (Settings || bProcessing || !Config.ValidateValues() || !In.Gameplay || !In.ReserveProjectile ||
        !In.Clock || !In.SwordEntity ||
        !Player.IsBoundToRoot(&Root) || Player.PlayerMovement()->GetMotionKey()!=K ||
        Player.ConsumeAttack.IsBound() || Player.SampleCombat.IsBound() || Player.SampleStatus.IsBound()) return false;
    const auto& E=In.Environment;
    const auto& AI=In.Encounter;
    if (In.bRevisit)
    {
        if (K.Entity!=1 || In.SwordEntity!=20 || !In.Participants.IsEmpty() || In.Stories.Num()!=2 ||
            AI.Current || AI.OnDirected || AI.CanStart || AI.Resolved) return false;
        In.Stories.Sort([](const auto& A,const auto& B){return A.Key.Entity<B.Key.Entity;});
        for (int32 I=0;I<In.Stories.Num();++I)
            if (!IsValid(In.Stories[I].Contact) || In.Stories[I].Key.Entity!=uint64(531+I) ||
                In.Stories[I].Key.BindingRevision!=1) return false;
    }
    else if (!In.CommitBatch || In.Participants.Num()!=6 || !In.Stories.IsEmpty()) return false;
    if ((AI.Current || AI.OnDirected || AI.CanStart || AI.Resolved) &&
        (!AI.Current || !AI.OnDirected || !AI.CanStart || !AI.Resolved)) return false;
    if ((E.PreparePrefix || E.CommitPrefix || E.AbortPrefix || E.QueryWood) &&
        (!E.PreparePrefix || !E.CommitPrefix || !E.AbortPrefix || !FMath::IsFinite(E.CutLimitCm) || E.CutLimitCm<=0)) return false;
    const auto* Resolved=Root.GetResolvedFrameForRun(K.Run,K.RecoveryGeneration,K.SpatialRevision);
    if (!Resolved || !K.Run || !K.SpatialRevision) return false;
    Frame=*Resolved;
    Settings=&Config;
    ConfigRevision=uint64(Config.Revision);
    Spatial=&Root;
    Hero=&Player;
    Bindings=MoveTemp(In);
    if (!PrepareEnvelope() || !RegisterMember(Bindings.PlayerKey,Player,experiment::CombatRole::Player,Bindings.SwordEntity))
    {
        StopRun();
        return false;
    }
    int32 Children=0;
    Bindings.Participants.Sort([](const auto& A,const auto& B){return A.Key.Entity<B.Key.Entity;});
    for (const auto& N:Bindings.Participants)
    {
        if (!N.ClubEntity) ++Children;
        const auto Role=N.ClubEntity ? experiment::CombatRole::Goblin : experiment::CombatRole::Child;
        if (!IsValid(N.Character) || !RegisterMember(N.Key,*N.Character,Role,N.ClubEntity))
        {
            StopRun();
            return false;
        }
    }
    Bindings.Participants.Reset();
    if (Children!=(Bindings.bRevisit ? 0 : 1)) { StopRun(); return false; }
    for (const auto& Story:Bindings.Stories)
        if (!AddStoryMember(Story.Key,*Story.Contact)) { StopRun(); return false; }
    Bindings.Stories.Reset();
    if (!Checkpoint.ConfigureRun(Bindings.PlayerKey.Run,Bindings.PlayerKey.SpatialRevision,Config,&Root,
        Bindings.Environment.CutLimitCm)) { StopRun(); return false; }
    Checkpoint.BeginBinding(Bindings.PlayerKey);
    Player.ConsumeAttack.BindUObject(this,&UExperimentCombatWorldComponent::EnqueueIntent);
    Player.SampleCombat.BindUObject(this,&UExperimentCombatWorldComponent::CaptureThreats);
    Player.SampleStatus.BindUObject(this,&UExperimentCombatWorldComponent::CaptureStatus);
    if (auto* PC=Player.GetController()) AddTickPrerequisiteActor(PC);
    if (AudioBindingRevision!=MAX_uint64) ++AudioBindingRevision;
    bReady=true;
    SetComponentTickEnabled(true);
    return true;
}

bool UExperimentCombatWorldComponent::IsCombatReady() const
{
    if (!bReady || bStopPending || !IsValid(Settings) || uint64(Settings->Revision)!=ConfigRevision ||
        !Hero.IsValid() || !Spatial.IsValid() || (Bindings.bRevisit ? Members.Num()!=3 : Members.Num()<7) ||
        Hero->PlayerMovement()->GetMotionKey()!=Bindings.PlayerKey) return false;
    const auto& K=Bindings.PlayerKey;
    const auto* Current=Spatial->GetResolvedFrameForRun(K.Run,K.RecoveryGeneration,K.SpatialRevision);
    if (!Current || *Current!=Frame) return false;
    for (const auto& M:Members)
    {
        if (M.bStory)
        {
            if (!M.StoryContact.IsValid() || !M.StoryContact->IsRegistered() ||
                !M.StoryContact->IsQueryCollisionEnabled() ||
                !M.StoryTransform.Equals(M.StoryContact->GetComponentTransform())) return false;
            continue;
        }
        if (!M.Character.IsValid() || !M.Character->GetCapsuleComponent()) return false;
        if (!M.Vital.IsValid() || M.Vital->GetBinding()!=M.Key ||
            (M.Vital->CaptureState().State.role!=experiment::CombatRole::Child && !M.Weapon.IsValid()) ||
            (M.Unarmed.Capture && !M.Unarmed.Component.IsValid())) return false;
    }
    for (const auto& P:Flights) if (!P.IsValid()) return false;
    return true;
}

void UExperimentCombatWorldComponent::StopRun()
{
    DiscardPendingAudio();
    bReady=false;
    SetComponentTickEnabled(false);
    if (bProcessing) { bStopPending=true; return; }
    if (Hero.IsValid())
    {
        if (auto* PC=Hero->GetController()) RemoveTickPrerequisiteActor(PC);
        if (Hero->SampleStatus.IsBoundToObject(this)) Hero->SampleStatus.Unbind();
        if (Hero->SampleCombat.IsBoundToObject(this)) Hero->SampleCombat.Unbind();
        if (Hero->ConsumeAttack.IsBoundToObject(this)) Hero->ConsumeAttack.Unbind();
    }
    for (auto& M:Members)
    {
        if (M.Character.IsValid()) RemoveTickPrerequisiteComponent(M.Character->GetCharacterMovement());
        if (M.Weapon.IsValid()) M.Weapon->Destroy();
        if (M.Unarmed.Component.IsValid() && M.Unarmed.Cancel) M.Unarmed.Cancel();
    }
    for (auto& P:Flights) if (P.IsValid()) P->Destroy();
    Requests.Reset();
    NpcRequests.Reset();
    Members.Reset();
    Flights.Reset();
    Reserved.Reset();
    Hero.Reset();
    Spatial.Reset();
    Bindings={};
    ConfigRevision=Step=Group=LastInput=0;
    bStopPending=bFrozen=false;
    Settings=nullptr;
}

void UExperimentCombatWorldComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    StopRun();
    Super::EndPlay(Reason);
}

void UExperimentCombatWorldComponent::TickComponent(float DeltaTime,ELevelTick TickType,
    FActorComponentTickFunction* ThisTick)
{
    Super::TickComponent(DeltaTime,TickType,ThisTick);
    if (!bReady || bProcessing || bFrozen || DeltaTime<=0 || GetWorld()->IsPaused()) return;
    bProcessing=true;
    // A recovery can retire the spatial binding before this participant is
    // drained. Closed frames discard requests and must not simulate that cut.
    const bool bGameplay=Bindings.Gameplay && Bindings.Gameplay();
    const bool bValid=Bindings.Gameplay && (!bGameplay || (IsCombatReady() && TickCombat(DeltaTime)));
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
    if (FCombatPresentationTrace::Observed().IsBound())
        FCombatPresentationTrace::Observed().Broadcast(*this,
            {FCombatPresentationTrace::EStage::Settled,FPlatformTime::Cycles64(),nullptr,Step,0,{},nullptr,0,
                bGameplay && bValid && !bStopPending});
#endif
    if (!bGameplay || !bValid || bStopPending) DiscardPendingAudio();
    Requests.Reset();
    NpcRequests.Reset();
    bProcessing=false;
    if (!bValid && !bStopPending)
    {
        UE_LOG(LogTemp,Error,TEXT("Combat step %llu lost a required binding or failed validation"),Step);
        bReady=false;
        SetComponentTickEnabled(false);
    }
    if (bStopPending) StopRun();
}
