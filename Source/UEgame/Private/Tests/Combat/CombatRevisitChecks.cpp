#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Combat/CombatWorldFixture.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"
#include "Misc/AutomationTest.h"

namespace
{
struct FRevisitFight
{
    FCombatWorldFixture F;
    TArray<UBoxComponent*> Contacts;
    int32 Batches{},Cuts{},Ignitions{};

    bool Start()
    {
        if (!F.Open({1300,0,0},{1700,0,0})) return false;
        F.Driver->StopRun();
        for (int32 I=1;I<F.Characters.Num();++I) F.Characters[I]->Destroy();
        F.Characters.SetNum(1);
        for (const auto Offset:{FVector(380,0,0),FVector(0,450,0)})
        {
            auto* Actor=F.World->SpawnActor<AActor>();
            if (!Actor) return false;
            Actor->SetCanBeDamaged(false);
            auto* Box=NewObject<UBoxComponent>(Actor);
            Contacts.Add(Box);
            Actor->SetRootComponent(Box);
            Box->SetBoxExtent({28,33,90});
            Box->SetCollisionObjectType(ECC_Pawn);
            Box->SetCollisionResponseToAllChannels(ECR_Block);
            Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Box->SetWorldLocation(F.Origin+Offset);
            Box->RegisterComponent();
        }
        return true;
    }

    FCombatWorldBindings Bindings()
    {
        FCombatWorldBindings In;
        In.PlayerKey=F.Keys[0];
        In.SwordEntity=20;
        In.bRevisit=true;
        In.Gameplay=[](){return true;};
        In.Clock=[this](){return std::optional{experiment::ExperimentMoment{F.Now,F.Now}};};
        In.ReserveProjectile=[this](){return F.Driver->GetCheckpointParticipant().NextProjectile();};
        In.CommitBatch=[this](const FCombatBatch&){++Batches;return false;};
        In.Environment.CutLimitCm=5.;
        In.Environment.PreparePrefix=[](const FCombatEnvironmentSpan& Span){return TOptional<double>(Span.Seconds);};
        In.Environment.AbortPrefix=[](){};
        In.Environment.CommitPrefix=[this](const FCombatEnvironmentSpan& Span)
        {
            Ignitions+=Span.Ignitions.Num();
            auto* Cut=Span.Cut;
            if (!Cut || !Cut->Entries.empty()) return true;
            using namespace experiment::material;
            const auto& A=Cut->Action;
            const ContactPrefix Prefix{Span.Run,Span.Recovery,2,2,Span.Step,Span.Group,1,1.,1.+Span.Seconds};
            const CutBudgetDelta Delta{A.source.entity,A.source.generation,A.serial,Cut->Revision,1000,7,3.};
            const MaterialTransfer Transfer{{Prefix,1},1,{},std::span<const CutBudgetDelta>(&Delta,1),{}};
            if (!Cut->ValidateCutBudget(Transfer)) return false;
            Cut->PublishCutBudgetNoFail(Transfer);
            ++Cuts;
            return true;
        };
        for (int32 I=0;I<Contacts.Num();++I)
        {
            auto K=In.PlayerKey;
            K.Entity=531+I;
            K.BindingRevision=1;
            In.Stories.Add({K,Contacts[I]});
        }
        return In;
    }

    bool Advance(float Dt)
    {
        F.Now+=Dt;
        F.Driver->TickComponent(Dt,LEVELTICK_All,&F.Driver->PrimaryComponentTick);
        return !Batches && F.Driver->IsCombatReady();
    }

    bool Rebind(uint64 Run,uint64 Generation)
    {
        auto& K=F.Keys[0];
        K={Run,1,Generation+1,F.Root->GetSpatialRevision(),Generation};
        auto* Data=F.Hero->GetPlayerConfig();
        return Data && F.Hero->ResetForRun(K,*F.Root,*Data,[]{return true;},[this](){return F.Now;}) &&
            F.Vital[0]->ResetForRun(K,experiment::CombatRole::Player,*F.Data) &&
            F.Driver->BindRun(*F.Hero,*F.Root,*F.Data,Bindings());
    }

    ~FRevisitFight()
    {
        if (F.Driver) F.Driver->StopRun();
        for (auto* Box:Contacts) if (IsValid(Box)) Box->GetOwner()->Destroy();
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatRevisitCheck,"UEgame.B06.World.RevisitCombat",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCombatRevisitCheck::RunTest(const FString&)
{
    using namespace experiment::checkpoint;
    FRevisitFight Scene;
    auto& F=Scene.F;
    if (!TestTrue(TEXT("Transition away from the rescue combat roster"),Scene.Start())) return false;
    auto Missing=Scene.Bindings();
    Missing.Stories.Pop();
    if (!TestFalse(TEXT("An incomplete story roster cannot start"),
        F.Driver->BindRun(*F.Hero,*F.Root,*F.Data,MoveTemp(Missing)))) return false;
    auto Wrong=Scene.Bindings();
    Wrong.Stories[1].Key.Entity=3;
    if (!TestFalse(TEXT("A revoked rescue identity cannot supply a story member"),
        F.Driver->BindRun(*F.Hero,*F.Root,*F.Data,MoveTemp(Wrong)))) return false;
    if (!TestTrue(TEXT("One player and two physical story contacts can use the blade and two spells"),
        F.Driver->BindRun(*F.Hero,*F.Root,*F.Data,Scene.Bindings()) &&
        !F.Driver->RegisterStoryParticipant(F.Keys[2],*Scene.Contacts[0]) &&
        F.Queue(EPlayerAttack::Rock) && F.Queue(EPlayerAttack::Rock,-FVector::ForwardVector) &&
        F.Queue(EPlayerAttack::Horizontal) && Scene.Advance(.01f) && Scene.Advance(.16f) &&
        Scene.Cuts==1 && Scene.Batches==0)) return false;

    FWorldAudioFrame Town;
    Town.World={81,2,0};
    F.Driver->AppendAudioFrame(Town);
    if (!TestTrue(TEXT("Town story contacts stay quiet while the two casts and swing sound once"),
        Town.Sources.Num()==3 && Town.Events.Num()==3 &&
        Town.Events[0].Cue==WorldAudioCueId(EWorldAudioCue::Cast) &&
        Town.Events[1].Cue==Town.Events[0].Cue && Town.Events[2].Cue==WorldAudioCueId(EWorldAudioCue::SwordSwing) &&
        Town.Loops.Num()==1 && Town.Loops[0].Source.Entity==2000001)) return false;
    const CaptureBarrier B{81,0,44,45,0,F.Now};
    auto& Space=F.Root->GetCheckpointParticipant();
    auto& Combat=F.Driver->GetCheckpointParticipant();
    FCheckpointWorldInventory Roster;
    Roster.Entities={{1,1,EntityState::Present,true},{531,1,EntityState::Present,false},
        {532,1,EntityState::Present,false}};
    if (!TestTrue(TEXT("Ledger includes the sword, one retired shot and one active flight"),
        Combat.AppendInventory(nullptr,Roster) && Roster.Entities.Num()==6 &&
        Roster.Entities.Contains(EntityVersion{2000000,1,EntityState::Retired,false}) &&
        Roster.Entities.Contains(EntityVersion{2000001,1,EntityState::Present,false}))) return false;
    const DomainVersion Domains[]{Space.GetVersion(),Combat.GetVersion()};
    const CheckpointManifest M{B,F.Root->GetSpatialRevision(),Domains,
        std::span<const EntityVersion>(Roster.Entities.GetData(),Roster.Entities.Num())};
    FreezeProof P,Q;
    if (!TestTrue(TEXT("Session batch remains zero while combat retains its own step"),
        Space.FreezeForCapture(B,P)==StepResult::Done && Combat.FreezeForCapture(B,Q)==StepResult::Done)) return false;
    FWorldAudioFrame Frozen;
    Frozen.World=Town.World;
    F.Driver->AppendAudioFrame(Frozen);
    if (!TestTrue(TEXT("No audio frame escapes a frozen combat cut"),
        Frozen.Sources.IsEmpty() && Frozen.Events.IsEmpty() && Frozen.Loops.IsEmpty())) return false;
    const auto Spatial=Space.CaptureCheckpointValue(M,P);
    const auto V=Combat.CaptureCheckpointValue(M,Q);
    Combat.ReleaseFreeze(B);
    Space.ReleaseFreeze(B);
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Capture the in-flight projectile and current cut cursor"),
        Spatial && V && V->IsRevisit() && !V->bClosed && V->Step==2 && V->Flights.Num()==1 &&
        V->Flights[0].Travelled>0 && V->Members[0].Weapon.Swing &&
        FCombatCheckpointValue::Encode(*V,Bytes))) return false;
    const auto Saved=FCombatCheckpointValue::Decode(Bytes);
    if (!Saved) return false;
    FCheckpointEnvelope Envelope;
    Envelope.Session.state.phase=experiment::ExperimentPhase::Revisit;
    Envelope.Barrier=B;
    Envelope.SpatialRevision=M.spatialRevision;
    Envelope.Domains.Add({Combat.GetVersion(),Bytes});
    const RestoreKey K{81,44,46,1,47};

    // A new combat owner must preflight before B10 can publish new contact
    // components. No reference from the previous world is available here.
    F.Driver->StopRun();
    F.Driver->DestroyComponent();
    F.Driver=NewObject<UExperimentCombatWorldComponent>(F.Root);
    F.Driver->RegisterComponent();
    auto& Fresh=F.Driver->GetCheckpointParticipant();
    FCheckpointWorldInventory Restored;
    if (!TestTrue(TEXT("Preflight from the saved roster before rebinding story actors"),
        Fresh.ConfigureRun(81,M.spatialRevision,*F.Data,F.Root,5.) && Fresh.AppendInventory(&Envelope,Restored) &&
        Restored.Entities.Num()==3 && Fresh.ValidateCheckpointValue(*Saved,M,K))) return false;
    auto Bad=*Saved;
    Bad.Members[1].Life.State.key.entity=3;
    if (!TestFalse(TEXT("A changed story identity fails without touching the world"),
        Fresh.ValidateCheckpointValue(Bad,M,K))) return false;
    Bad=*Saved;
    Bad.Flights[0].Launch.frame.radiusMeters+=1.;
    if (!TestFalse(TEXT("A projectile from a different sphere cannot resume"),
        Fresh.ValidateCheckpointValue(Bad,M,K))) return false;
    if (!TestTrue(TEXT("Wait for the new story binding before rebuilding live attacks"),
        Fresh.CancelAndDrain(K)==StepResult::Done && Fresh.RestoreCheckpointValue(*Saved,M,K)==StepResult::Done &&
        Fresh.RebuildBindings(K)==StepResult::Deferred && Space.CancelAndDrain(K)==StepResult::Done &&
        Space.RestoreCheckpointValue(*Spatial,M,K)==StepResult::Done && Space.RebuildBindings(K)==StepResult::Done &&
        Scene.Rebind(81,1) && Fresh.RebuildBindings(K)==StepResult::Done && Fresh.CaptureReadiness(K))) return false;
    F.Driver->AppendAudioFrame(Frozen);
    if (!TestTrue(TEXT("The old audio generation cannot acquire any restored source"),
        Frozen.Sources.IsEmpty() && Frozen.Events.IsEmpty() && Frozen.Loops.IsEmpty())) return false;
    FWorldAudioFrame Resumed;
    Resumed.World={81,2,1};
    F.Driver->AppendAudioFrame(Resumed);
    if (!TestTrue(TEXT("Only the continuing flight restarts on a fresh anchor, without past cast or impact sounds"),
        Resumed.Sources.Num()==3 && Resumed.Events.IsEmpty() && Resumed.Loops.Num()==1 &&
        Resumed.Loops[0].Source.Entity==2000001 && Resumed.Loops[0].Source.Anchor.IsValid() &&
        !Town.Loops[0].Source.Anchor.IsValid())) return false;
    const auto& Sword=F.Driver->FindWeapon(F.Keys[0])->ReadWeapon();
    if (!TestTrue(TEXT("Continuation preserves blade depth, actor immunity and projectile allocation"),
        Sword.Swing && Sword.Swing->Cut.UsedDepth(1000,7)==3. && Fresh.NextProjectile()==2000002 &&
        Scene.Advance(.2f) && Scene.Cuts==1)) return false;
    // .16f + twenty .008 s substeps leave a tiny remainder at the .32 s
    // blade boundary. The projectile must accrue every substep exactly once.
    bool bFlightAdvanced=false;
    for (TActorIterator<AExperimentProjectile> It(F.World);It;++It)
    {
        const auto& Flight=It->ReadFlight();
        if (Flight.Entity!=2000001 || Flight.Action.source!=FCombatDataMapper::ToCore(F.Keys[0])) continue;
        const double Expected=Saved->Flights[0].Travelled+double(.2f)*F.Data->ProjectileSpeedCmPerSecond/100.;
        const auto Pose=It->SamplePath(Expected);
        bFlightAdvanced=Pose && It->GetActorLocation().Equals(*Pose) &&
            FMath::IsNearlyEqual(Flight.Travelled,Expected,1.e-10);
    }
    if (!TestTrue(TEXT("An in-flight spell advances through the exact sword end time"),bFlightAdvanced)) return false;
    const FPlayerAimFrame View{F.Keys[0],1,4,GFrameCounter,F.Now,F.Origin,FVector::ForwardVector,false};
    if (!TestTrue(TEXT("A fresh cast can ignite at a story box without reporting a rescue fact"),
        F.Hero->ConsumeAttack.Execute({EPlayerAttack::Fireball,{81,1,1,4},4,1,View}) &&
        Scene.Advance(.01f) && Scene.Advance(.2f) && Scene.Ignitions==1 && Scene.Batches==0 &&
        !Scene.Contacts[0]->GetOwner()->CanBeDamaged())) return false;
    F.Driver->StopRun();
    auto Pending=K;
    ++Pending.recoveryGeneration;
    ++Pending.restoreId;
    if (!TestTrue(TEXT("A new roster with the same motion key cannot attest the previous restored weapons"),
        Scene.Rebind(81,1) && !Fresh.CaptureReadiness(K) && Fresh.NextProjectile()==2000000 &&
        Fresh.RebuildBindings(K)==StepResult::Fault && Fresh.CancelAndDrain(Pending)==StepResult::Done)) return false;
    F.Driver->StopRun();
    F.Root->BindCheckpointRun(82,0);
    auto Next=K;
    Next.run=82;
    return TestTrue(TEXT("A reused owner rejects the previous run and accepts the new first recovery"),
        Scene.Rebind(82,0) && !Fresh.CaptureReadiness(K) && Fresh.NextProjectile()==2000000 &&
        Fresh.CancelAndDrain(K)==StepResult::Fault && Fresh.CancelAndDrain(Next)==StepResult::Done);
}
#endif
