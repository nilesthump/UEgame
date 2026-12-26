#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "Tests/Combat/CombatPresentationProbe.h"
#include "Combat/CombatPresentationTrace.h"
#include "Combat/CombatDataMapper.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Combat/ExperimentProjectile.h"
#include "Combat/ExperimentWeapon.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UI/Player/PlayerAimWidget.h"
#include "UnrealClient.h"
#include "UObject/ObjectKey.h"
#include "UObject/UObjectIterator.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Player/PlayerAxisTrace.h"
#include "World/Spherical/SphericalWorldRoot.h"

FIntRect FCombatPresentationProbe::Region(EPlayerAttack Attack,bool bAimPress,FIntPoint Size)
{
    // Choose the region before input. Never search the resulting image for
    // whichever pixels changed. Arms are measured in chase view, casts at eye level.
    FIntPoint Center(Size.X/2,Size.Y/2);
    if (!bAimPress)
    {
        if (Attack==EPlayerAttack::Horizontal) Center=FIntPoint(2*Size.X/5,2*Size.Y/3);
        else if (Attack==EPlayerAttack::Vertical) Center.Y=2*Size.Y/5;
        else Center.Y=9*Size.Y/10;
    }
    if (Size.X<128 || Size.Y<128) return FIntRect(0,0,0,0);
    const int32 X=FMath::Clamp(Center.X,64,Size.X-64);
    const int32 Y=FMath::Clamp(Center.Y,64,Size.Y-64);
    return FIntRect(X-64,Y-64,X+64,Y+64);
}

// Two game-thread observations for a normal rock release. They do not
// assert any AI ticks, pixel visibility or presentation in between.
struct FCombatPresentationProbe::FLaunchLoad
{
    struct FRock
    {
        FObjectKey Actor;
        uint64 Entity;
        experiment::CombatActionKey Action;
        double Travelled;
    };

    struct FSnapshot
    {
        uint64 Begin{},End{};
        bool bRescue{},bReady{},bChild{},bUnique{true};
        int32 Enemies{};
        experiment::EncounterTarget Target{experiment::EncounterTarget::None};
        TArray<FRock,TInlineAllocator<8>> Rocks;

        bool FullEncounter() const
        {
            return bRescue && bReady && bChild && Enemies==5 && Target!=experiment::EncounterTarget::None;
        }

        void Read(AExperimentPlayerController& PC,const FSphericalMotionKey& Key,
            UExperimentCombatWorldComponent* Expected)
        {
            // Inspect the delegate's binding only. Never invoke the attack delegate.
            const auto* Hero=Cast<AExperimentCharacter>(PC.GetPawn());
            if (!IsValid(Hero) || Hero->PlayerMovement()->GetMotionKey()!=Key || !Key.BindingRevision ||
                !IsValid(Expected) || !Hero->ConsumeAttack.IsBoundToObject(Expected)) return;
            const auto* Director=Cast<AExperimentWorldDirector>(Expected->GetOwner());
            auto* Instance=PC.GetGameInstance();
            const auto* Host=Instance ? Instance->GetSubsystem<UExperimentSubsystem>() : nullptr;
            if (!IsValid(Director) || Director->GetWorld()!=PC.GetWorld() || Director->GetCombatWorld()!=Expected ||
                !IsValid(Host) || !Host->IsCurrentBinding(Director,Key.Run)) return;
            const auto* Root=Director->GetSpatialRoot();
            const auto* Sphere=IsValid(Root) ?
                Root->GetResolvedFrameForRun(Key.Run,Key.RecoveryGeneration,Key.SpatialRevision) : nullptr;
            if (!Sphere || !Hero->IsBoundToRoot(Root)) return;
            const auto View=Host->View();
            bRescue=View && View->phase==experiment::ExperimentPhase::Rescue &&
                View->recoveryGeneration==Key.RecoveryGeneration;
            const auto* Encounter=Director->GetEncounter();
            if (IsValid(Encounter) && Encounter->GetOwner()==Director)
            {
                bReady=Encounter->IsReady();
                Target=Encounter->ReadTarget().target;
                // A possessed pawn's owner is its controller. Use the encounter
                // roster and combat bindings, not the pawn's owner or array index.
                const auto LivingId=[&](const ACharacter* Person,experiment::CombatRole Role) -> uint64
                {
                    if (!IsValid(Person) || Person->GetWorld()!=PC.GetWorld()) return 0;
                    const auto* Life=Person->FindComponentByClass<UExperimentCombatantComponent>();
                    if (!IsValid(Life) || !Life->IsAlive() || Life->CaptureState().State.role!=Role) return 0;
                    auto Member=Key;
                    Member.Entity=Life->GetBinding().Entity;
                    return Life->GetBinding()==Member ? Member.Entity : 0;
                };
                bChild=LivingId(Encounter->GetChild(),experiment::CombatRole::Child)==2;
                uint32 Seen=0;
                for (const auto* Agent:Encounter->GetGoblins())
                {
                    const auto Id=LivingId(Agent,experiment::CombatRole::Goblin);
                    if (Id<3 || Id>7 || (Seen & (1u<<Id))) continue;
                    Seen|=1u<<Id;
                    ++Enemies;
                }
            }

            // Flights are private. Query the projectile class index directly:
            // TActorIterator builds a whole-world actor list in editor builds.
            const auto Source=FCombatDataMapper::ToCore(Key);
            for (TObjectIterator<AExperimentProjectile> It;It;++It)
            {
                if (!IsValid(*It) || It->GetWorld()!=PC.GetWorld() ||
                    !It->HasActorBegunPlay() || It->IsActorBeingDestroyed()) continue;
                const auto& F=It->ReadFlight();
                if (F.bEnded || F.Move!=experiment::CombatMove::Rock || F.Action.source!=Source ||
                    F.SpatialRevision!=Key.SpatialRevision || F.Launch.frame!=*Sphere ||
                    !F.Entity || !F.Action.serial || !FMath::IsFinite(F.Travelled) || F.Travelled<0.) continue;
                if (Rocks.ContainsByPredicate([&](const FRock& R)
                    { return R.Entity==F.Entity || R.Action==F.Action; }))
                {
                    bUnique=false;
                    continue;
                }
                Rocks.Add(FRock{FObjectKey(*It),F.Entity,F.Action,F.Travelled});
            }
        }
    };

    FSnapshot Pre,Draw;
    TWeakObjectPtr<UExperimentCombatWorldComponent> Bound;
    FObjectKey CreatedActor;
    uint64 RawAt{};
    void Record(FAutomationTestBase& Test,int32 Sample,const FState& S) const;

    FLaunchLoad(AExperimentPlayerController& PC,const FSphericalMotionKey& Key)
    {
        // The simulated event already has a timestamp. InputKey has not been called.
        Pre.Begin=FPlatformTime::Cycles64();
        auto* Hero=Cast<AExperimentCharacter>(PC.GetPawn());
        Bound=IsValid(Hero) ? Cast<UExperimentCombatWorldComponent>(Hero->ConsumeAttack.GetUObject()) : nullptr;
        Pre.Read(PC,Key,Bound.Get());
        Pre.End=FPlatformTime::Cycles64();
    }

    void OnDraw(AExperimentPlayerController& PC,const FSphericalMotionKey& Key,
        UExperimentCombatWorldComponent* Observed,const AActor* Created)
    {
        Draw.Begin=FPlatformTime::Cycles64();
        CreatedActor=FObjectKey(Created);
        if (Bound.Get()==Observed) Draw.Read(PC,Key,Observed);
        Draw.End=FPlatformTime::Cycles64();
    }
};

struct FCombatPresentationProbe::FState
{
    using FInput=experiment::diagnostics::InputKey;
    TWeakObjectPtr<AExperimentPlayerController> Owner;
    TWeakObjectPtr<UExperimentCombatWorldComponent> Combat;
    TWeakObjectPtr<AActor> Actor;
    const EPlayerAttack Attack;
    const bool bAimPress,bSword;
    const uint64 Received,BaseFrame;
    FPlayerAimFrame Before{};
    FInput Input{};
    FPlayerAttackIntent Request{};
    experiment::CombatActionKey Action{};
    FTransform OldBlade=FTransform::Identity;
    FIntPoint Target{},Extent{};
    uint64 Epoch{},Queued{},Entered{},Created{},Settled{},Step{},Entity{},Frame{},Paint{},PaintFrame{};
    bool bUnexpected{},bCommitted{};
    uint64 Drawn{};
    TUniquePtr<FLaunchLoad> Load;

    FState(AExperimentPlayerController& PC,EPlayerAttack InAttack,bool bAim,uint64 Time)
        : Owner(&PC),Attack(InAttack),bAimPress(bAim),
          bSword(Attack==EPlayerAttack::Horizontal || Attack==EPlayerAttack::Vertical),
          Received(Time),BaseFrame(GFrameCounter)
    {
        const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC.PlayerCameraManager);
        if (Camera && Camera->GetFinalAim()) Before=*Camera->GetFinalAim();
        const bool Fire=PC.IsAiming(EPlayerAttack::Fireball);
        const bool Rock=PC.IsAiming(EPlayerAttack::Rock);
        bUnexpected=(bSword && bAimPress) || Before.GameFrame!=BaseFrame || !Received ||
            !PC.HasGameplayControl() || Fire!=(!bAim && Attack==EPlayerAttack::Fireball) ||
            Rock!=(!bAim && Attack==EPlayerAttack::Rock);
        if (!bAimPress && Attack==EPlayerAttack::Rock)
            Load=MakeUnique<FLaunchLoad>(PC,Before.Binding);
        FPlayerAxisTrace::Observed().AddRaw(this,&FState::OnRaw);
        FCombatPresentationTrace::Observed().AddRaw(this,&FState::OnCombat);
        UPlayerAimWidget::OnAimPaint().AddRaw(this,&FState::OnPaint);
    }
    ~FState()
    {
        UPlayerAimWidget::OnAimPaint().RemoveAll(this);
        FCombatPresentationTrace::Observed().RemoveAll(this);
        FPlayerAxisTrace::Observed().RemoveAll(this);
    }

    void OnRaw(AExperimentPlayerController& PC,const FPlayerAxisTrace& Event)
    {
        if (Frame || Owner.Get()!=&PC) return;
        if (Event.Point==FPlayerAxisTrace::EPoint::Interrupted) bUnexpected=true;
        if (Event.Point!=FPlayerAxisTrace::EPoint::Raw || !Event.Raw || Event.Raw->EventTimestamp!=Received ||
            Event.Raw->Event!=(bSword || bAimPress ? IE_Pressed : IE_Released)) return;
        if (Epoch || !Event.Raw->IsSimulatedInput() || !PC.GetWorld()->GetGameViewport() ||
            Event.Raw->Viewport!=PC.GetWorld()->GetGameViewport()->Viewport) bUnexpected=true;
        if (Load) Load->RawAt=FPlatformTime::Cycles64();
        Epoch=Event.Epoch;
    }

    void OnCombat(UExperimentCombatWorldComponent& World,const FCombatPresentationTrace& Trace)
    {
        if (Frame || !Owner.IsValid() || World.GetWorld()!=Owner->GetWorld()) return;
        if (GFrameCounter!=BaseFrame+1 || Settled || (Combat.IsValid() && Combat.Get()!=&World))
            bUnexpected=true;
        Combat=&World;
        using Stage=FCombatPresentationTrace::EStage;
        if (Trace.Stage==Stage::Settled)
        {
            Settled=Trace.Cycles;
            bCommitted=Trace.bCommitted && Trace.Step && (bAimPress || Trace.Step==Step);
            Step=Trace.Step;
            return;
        }
        const auto* Intent=Trace.Intent;
        if (bAimPress || !Intent || Intent->ReceivedCycles!=Received || Intent->Attack!=Attack ||
            Intent->SourceOrder!=Intent->Input.inputId || Intent->Input.controlEpoch!=Epoch)
        {
            bUnexpected=true;
            return;
        }
        if (Trace.Stage==Stage::Queued)
        {
            if (Queued || Created) bUnexpected=true;
            Request=*Intent;
            Queued=Trace.Cycles;
            if (bSword)
            {
                const auto* Weapon=World.FindWeapon(Intent->Aim.Binding);
                if (!IsValid(Weapon) || Weapon->ReadWeapon().Swing) bUnexpected=true;
                else OldBlade=Weapon->GetActorTransform();
            }
            return;
        }
        if (!Queued || Created || Request.Input!=Intent->Input || Request.Aim.Binding!=Intent->Aim.Binding ||
            Request.Aim.ViewSerial!=Intent->Aim.ViewSerial || Request.Aim.GameFrame!=Intent->Aim.GameFrame ||
            Request.Aim.ViewRevision!=Intent->Aim.ViewRevision || Request.Aim.Direction!=Intent->Aim.Direction ||
            Request.Aim.Origin!=Intent->Aim.Origin) bUnexpected=true;
        Step=Trace.Step;
        Entered=Trace.Entered;
        Created=Trace.Cycles;
        Action=Trace.Action;
        Actor=Trace.Actor;
        Entity=Trace.Entity;
    }

    void OnPaint(const UPlayerAimWidget& Widget,const FSlateRect& Bounds,bool bVisible)
    {
        if (!Owner.IsValid() || Widget.GetOwningPlayer()!=Owner.Get() || GFrameCounter!=BaseFrame+1) return;
        if (!bAimPress || !bVisible || Paint || !Drawn) bUnexpected=true;
        Paint=FPlatformTime::Cycles64();
        PaintFrame=GFrameCounter;
        Target=FIntPoint(FMath::RoundToInt((Bounds.Left+Bounds.Right)*.5f),
            FMath::RoundToInt((Bounds.Top+Bounds.Bottom)*.5f));
    }

    bool ProjectFeedback(AExperimentPlayerController& PC,const FPlayerAimFrame& Aim)
    {
        auto* Object=Actor.Get();
        if (!Object || Object->IsHidden() || Object->GetWorld()!=PC.GetWorld() || !Entity || !Action.serial ||
            Action.source!=FCombatDataMapper::ToCore(Aim.Binding)) return false;
        const auto* Mesh=Cast<UStaticMeshComponent>(Object->GetRootComponent());
        if (!IsValid(Mesh) || !IsValid(Mesh->GetStaticMesh()) || !Mesh->IsRegistered() ||
            !Mesh->IsRenderStateCreated() || !Mesh->ShouldRender() || !Mesh->bRenderInMainPass) return false;
        FVector Point;
        if (bSword)
        {
            const auto* Sword=Cast<AExperimentWeapon>(Object);
            if (!Sword || Sword!=Combat->FindWeapon(Aim.Binding) || OldBlade.Equals(Object->GetActorTransform())) return false;
            const auto& W=Sword->ReadWeapon();
            const auto& S=W.Segment;
            if (W.Entity!=Entity || W.bClub || W.bDropped || W.Bearer!=Action.source || !W.Swing ||
                W.Swing->Action!=Action || W.Swing->Elapsed!=0. || W.Swing->Aim!=Aim.Direction ||
                W.Swing->bVertical!=(Attack==EPlayerAttack::Vertical) ||
                !Mesh->GetComponentLocation().Equals((S.A+S.B)*.5,.01) ||
                !Mesh->GetForwardVector().Equals((S.B-S.A).GetSafeNormal(),1.e-5)) return false;
            // The outer blade is displaced from the silhouette on the first swing pose.
            Point=FMath::Lerp(S.A,S.B,Attack==EPlayerAttack::Vertical ? .80 : .65);
        }
        else
        {
            const auto* Projectile=Cast<AExperimentProjectile>(Object);
            if (!Projectile) return false;
            const auto& Flight=Projectile->ReadFlight();
            const auto Muzzle=Projectile->SamplePath(0.);
            const auto Kind=Attack==EPlayerAttack::Fireball ? experiment::CombatMove::Fireball : experiment::CombatMove::Rock;
            if (Flight.Entity!=Entity || Flight.Action!=Action || Flight.Move!=Kind || Flight.bEnded ||
                Flight.SpatialRevision!=Aim.Binding.SpatialRevision || Flight.Travelled!=0. || !Muzzle ||
                !Mesh->GetComponentLocation().Equals(*Muzzle,.01)) return false;
            Point=*Muzzle;
        }
        FVector2D Pixel;
        if (!PC.ProjectWorldLocationToScreen(Point,Pixel,true) || Pixel.ContainsNaN()) return false;
        Target=FIntPoint(FMath::RoundToInt(Pixel.X),FMath::RoundToInt(Pixel.Y));
        return Region(Attack,bAimPress,Extent).Contains(Target);
    }

    void Draw(const FInput& Edge,const FPlayerAimFrame& Aim,const TCHAR*& Failure)
    {
        if (Failure) return;
        auto* PC=Owner.Get();
        auto* View=PC ? PC->GetWorld()->GetGameViewport() : nullptr;
        const auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        if (bUnexpected || Frame || !View || !View->Viewport || !Hero || !PC->HasGameplayControl() ||
            !Epoch || Edge.controlEpoch!=Epoch || !Edge.inputId || Edge.run!=Before.Binding.Run ||
            Edge.recoveryGeneration!=Before.Binding.RecoveryGeneration || Before.Binding!=Aim.Binding ||
            Hero->PlayerMovement()->GetMotionKey()!=Aim.Binding || Before.ViewRevision!=Aim.ViewRevision ||
            Before.ViewSerial>=Aim.ViewSerial || Aim.GameFrame!=GFrameCounter || GFrameCounter!=BaseFrame+1 ||
            !Before.Origin.Equals(Aim.Origin,.1) || !Before.Direction.Equals(Aim.Direction,1.e-5))
        {
            Failure=TEXT("Wrong action edge, interrupted gesture, moving camera or missing first draw");
            return;
        }
        Frame=GFrameCounter;
        Input=Edge;
        Extent=View->Viewport->GetSizeXY();
        if (!Combat.IsValid() || !bCommitted || !Combat->IsCombatReady() || Settled<Received ||
            PC->IsAiming(EPlayerAttack::Fireball)!=(bAimPress && Attack==EPlayerAttack::Fireball) ||
            PC->IsAiming(EPlayerAttack::Rock)!=(bAimPress && Attack==EPlayerAttack::Rock))
        {
            Failure=TEXT("Combat step did not commit or the expected aim state was lost");
            return;
        }
        if (bAimPress)
        {
            if (Queued || Created) Failure=TEXT("Aiming must not create an attack");
            // NativePaint must follow this synchronous game-thread callback.
            // The host also checks its own ViewProbe.Drawn taken just after return.
            Drawn=FPlatformTime::Cycles64();
            return;
        }
        if (Input!=Request.Input || Queued<Received || Entered<Queued || Created<Entered || Settled<Created ||
            Request.Aim.GameFrame!=Frame || Request.Aim.Binding!=Aim.Binding ||
            Request.Aim.ViewRevision!=Aim.ViewRevision || Request.Aim.ViewSerial!=Aim.ViewSerial ||
            Request.Aim.Origin!=Aim.Origin || Request.Aim.Direction!=Aim.Direction ||
            Request.Aim.bFirstPerson!=Aim.bFirstPerson)
            Failure=TEXT("Missing actual action, rejected release or mismatched input and final aim");
        else if (!ProjectFeedback(*PC,Aim))
            Failure=TEXT("No live matching blade or projectile in the planned first-frame region");
        else if (Load)
            Load->OnDraw(*PC,Aim.Binding,Combat.Get(),Actor.Get());
    }
};

void FCombatPresentationProbe::FLaunchLoad::Record(FAutomationTestBase& Test,int32 Sample,const FState& S) const
{
    // Compare immutable observations here, after the timed draw and Present.
    bool bUnique=Pre.bUnique && Draw.bUnique;
    bool bNew=false;
    int32 Advanced=0;
    for (const auto& Live:Draw.Rocks)
    {
        const auto* Prior=Pre.Rocks.FindByPredicate([&](const FRock& R)
            { return R.Entity==Live.Entity || R.Action==Live.Action || R.Actor==Live.Actor; });
        if (Prior && (Prior->Actor!=Live.Actor || Prior->Entity!=Live.Entity || Prior->Action!=Live.Action))
        {
            bUnique=false;
            continue;
        }
        if (Live.Actor==CreatedActor && Live.Entity==S.Entity && Live.Action==S.Action)
            bNew=!Prior && Live.Travelled==0.;
        else if (Prior && Live.Travelled>Prior->Travelled)
            ++Advanced;
    }
    const auto& Key=S.Before.Binding;
    const bool bConcurrent=bUnique && bNew && Advanced>0;
    const bool bLoaded=bConcurrent && Pre.FullEncounter() && Draw.FullEncounter();
    Test.AddInfo(FString::Printf(TEXT("LaunchLoad Sample=%d PID=%u Run=%llu Generation=%llu Control=%llu Input=%llu ")
        TEXT("InputFrame=%llu Frame=%llu Binding=%llu Spatial=%llu PreBegin=%llu PreEnd=%llu RawAt=%llu ")
        TEXT("DrawBegin=%llu DrawEnd=%llu RescueBefore=%d Rescue=%d ReadyBefore=%d Ready=%d ")
        TEXT("EnemiesBefore=%d Enemies=%d ChildBefore=%d Child=%d TargetBefore=%d Target=%d ")
        TEXT("PreExisting=%d Live=%d Advanced=%d NewRock=%d Unique=%d Concurrent=%d Loaded=%d"),
        Sample,FPlatformProcess::GetCurrentProcessId(),Key.Run,Key.RecoveryGeneration,uint64(S.Input.controlEpoch),
        uint64(S.Input.inputId),S.BaseFrame,S.Frame,Key.BindingRevision,Key.SpatialRevision,
        Pre.Begin,Pre.End,RawAt,Draw.Begin,Draw.End,int32(Pre.bRescue),int32(Draw.bRescue),
        int32(Pre.bReady),int32(Draw.bReady),Pre.Enemies,Draw.Enemies,int32(Pre.bChild),int32(Draw.bChild),
        int32(Pre.Target),int32(Draw.Target),Pre.Rocks.Num(),Draw.Rocks.Num(),Advanced,
        int32(bNew),int32(bUnique),int32(bConcurrent),int32(bLoaded)));
}

FCombatPresentationProbe::FCombatPresentationProbe(AExperimentPlayerController& PC,EPlayerAttack Attack,
    bool bAimPress,uint64 Received)
    :State(MakeUnique<FState>(PC,Attack,bAimPress,Received)) {}

FCombatPresentationProbe::~FCombatPresentationProbe()=default;

void FCombatPresentationProbe::OnDrawn(const experiment::diagnostics::InputKey& Input,const FPlayerAimFrame& Aim,
    const TCHAR*& Failure)
{
    State->Draw(Input,Aim,Failure);
}

bool FCombatPresentationProbe::Record(FAutomationTestBase& Test,int32 Sample) const
{
    const auto& S=*State;
    const bool bPaint=S.bAimPress ?
        S.Drawn>=S.Received && S.Paint>=S.Drawn && S.PaintFrame==S.Frame &&
        FMath::Abs(S.Target.X-S.Extent.X/2)<=2 && FMath::Abs(S.Target.Y-S.Extent.Y/2)<=2 :
        !S.Paint;
    if (!S.Frame || S.bUnexpected || !bPaint)
    {
        Test.AddError(TEXT("Invalid or missing first-frame reticle paint or unexpected combat observations"));
        return false;
    }
    // Coordinates identify a candidate in the rendered view. They cannot
    // establish occlusion, changed pixels, presentation or monitor scanout.
    const auto& Key=S.Action.source;
    Test.AddInfo(FString::Printf(TEXT("CombatProbe Sample=%d PID=%u Input=%llu Attack=%d Hold=%d Frame=%llu ")
        TEXT("Received=%llu Queued=%llu Entered=%llu Created=%llu Settled=%llu Step=%llu ")
        TEXT("ActionRun=%llu Source=%llu SourceGeneration=%llu ActionSerial=%llu Entity=%llu ")
        TEXT("Paint=%llu X=%d Y=%d"),
        Sample,FPlatformProcess::GetCurrentProcessId(),uint64(S.Input.inputId),int32(S.Attack),int32(S.bAimPress),S.Frame,
        S.Received,S.Queued,S.Entered,S.Created,S.Settled,S.Step,uint64(Key.run),uint64(Key.entity),
        uint64(Key.generation),uint64(S.Action.serial),S.Entity,S.Paint,S.Target.X,S.Target.Y));
    if (S.Load) S.Load->Record(Test,Sample,S);
    return true;
}
#endif
