#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Combat/CombatWorldFixture.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatClosedCheck,"UEgame.B06.World.ClosedRescue",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCombatClosedCheck::RunTest(const FString&)
{
    using namespace experiment::checkpoint;
    FCombatWorldFixture F;
    if (!F.Open({110,0,0},{1600,0,0})) return false;
    F.Driver->StopRun();
    bool bClosed=false;
    auto& Space=F.Root->GetCheckpointParticipant();
    auto& Combat=F.Driver->GetCheckpointParticipant();
    auto Bind=[&]()
    {
        FCombatWorldBindings In;
        In.PlayerKey=F.Keys[0];
        In.SwordEntity=20;
        In.Gameplay=[&](){return !bClosed;};
        In.IsRescueClosed=[&](){return bClosed;};
        In.CommitBatch=[&](const FCombatBatch& Batch){F.Batches.Add(Batch);return true;};
        In.ReserveProjectile=[&](){return Combat.NextProjectile();};
        In.Clock=[&](){return std::optional{experiment::ExperimentMoment{F.Now,F.Now}};};
        for (int32 I=1;I<F.Keys.Num();++I)
            In.Participants.Add({F.Keys[I],F.Characters[I],I==1 ? uint64(0) : uint64(I+20)});
        return F.Driver->BindRun(*F.Hero,*F.Root,*F.Data,MoveTemp(In));
    };
    if (!TestTrue(TEXT("The rescue driver has advanced with an in-flight spell"),
        Bind() && F.Queue(EPlayerAttack::Rock,-FVector::ForwardVector) && F.Queue(EPlayerAttack::Horizontal) &&
        F.Step(.01f) && F.Step(.16f) && !F.Vital[2]->IsAlive())) return false;
    const CaptureBarrier B{81,0,21,22,0,F.Now};
    FreezeProof P,Q;
    if (!TestTrue(TEXT("An active rescue cannot discard the current session batch"),
        Space.FreezeForCapture(B,P)==StepResult::Done && Combat.FreezeForCapture(B,Q)==StepResult::Fault)) return false;
    bClosed=true;
    FCheckpointWorldInventory Roster;
    for (const auto& Key:F.Keys) Roster.Entities.Add({Key.Entity,1,EntityState::Present,true});
    for (uint64 Id=22;Id<=26;++Id) Roster.Entities.Add({Id,1,EntityState::Present,true});
    if (!TestTrue(TEXT("The unsealed time skip retains existing rescue bodies and weapons"),
        Combat.AppendInventory(nullptr,Roster) && Roster.Entities.Num()==14 &&
        Combat.FreezeForCapture(B,Q)==StepResult::Done)) return false;
    const DomainVersion Domains[]{Space.GetVersion(),Combat.GetVersion()};
    const CheckpointManifest M{B,F.Root->GetSpatialRevision(),Domains,
        std::span<const EntityVersion>(Roster.Entities.GetData(),Roster.Entities.Num())};
    const auto Spatial=Space.CaptureCheckpointValue(M,P);
    const auto V=Combat.CaptureCheckpointValue(M,Q);
    Combat.ReleaseFreeze(B);
    Space.ReleaseFreeze(B);
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Closed rescue retains the combat step despite session batch zero"),
        Spatial && V && V->Step==2 && V->bClosed && !V->IsRevisit() && V->Flights.Num()==1 &&
        FCombatCheckpointValue::Encode(*V,Bytes))) return false;
    const auto Saved=FCombatCheckpointValue::Decode(Bytes);
    const RestoreKey K{81,21,22,1,23};
    if (!Saved || !Combat.ValidateCheckpointValue(*Saved,M,K)) return false;
    auto Corrupt=*Saved;
    Corrupt.bClosed=false;
    if (!TestFalse(TEXT("An active rescue payload cannot bypass the batch check"),
        Combat.ValidateCheckpointValue(Corrupt,M,K))) return false;
    FCheckpointEnvelope Envelope;
    Envelope.Barrier=B;
    Envelope.SpatialRevision=M.spatialRevision;
    Envelope.Session.state.phase=experiment::ExperimentPhase::TimeSkip;
    Envelope.Domains.Add({Combat.GetVersion(),Bytes});
    FCheckpointWorldInventory Inventory,Invalid;
    if (!Combat.AppendInventory(&Envelope,Inventory)) return false;
    Envelope.Session.state.phase=experiment::ExperimentPhase::Rescue;
    if (!TestFalse(TEXT("Session phase must match the closed flag"),
        Combat.AppendInventory(&Envelope,Invalid))) return false;
    // Layout publication can retire the old cast before the next checkpoint
    // becomes durable. Recovery still targets the old time-skip ledger.
    Envelope.Session.state.phase=experiment::ExperimentPhase::TimeSkip;
    F.Driver->StopRun();
    FCheckpointWorldInventory Detached;
    if (!TestTrue(TEXT("A released rescue can be validated from its durable identities"),
        !Combat.AppendInventory(nullptr,Invalid) && Combat.AppendInventory(&Envelope,Detached) &&
        Detached.Entities==Inventory.Entities && Combat.ValidateCheckpointValue(*Saved,M,K))) return false;
    Corrupt=*Saved;
    Corrupt.Members[2].Weapon.Entity=2000002;
    if (!TestFalse(TEXT("A detached roster cannot substitute a projectile for a club"),
        Combat.ValidateCheckpointValue(Corrupt,M,K))) return false;
    if (Combat.CancelAndDrain(K)!=StepResult::Done || Combat.RestoreCheckpointValue(*Saved,M,K)!=StepResult::Done ||
        Space.CancelAndDrain(K)!=StepResult::Done || Space.RestoreCheckpointValue(*Spatial,M,K)!=StepResult::Done ||
        Space.RebuildBindings(K)!=StepResult::Done) return false;
    F.Driver->StopRun();
    auto* Config=F.Hero->GetPlayerConfig();
    for (int32 I=0;I<F.Keys.Num();++I)
    {
        auto& Key=F.Keys[I];
        ++Key.BindingRevision;
        ++Key.RecoveryGeneration;
        if (!I && (!Config || !F.Hero->ResetForRun(Key,*F.Root,*Config,[]{return true;},[&]{return F.Now;})))
            return false;
        if (!F.Vital[I]->ResetForRun(Key,Saved->Members[I].Life.State.role,*F.Data)) return false;
    }
    auto* Body=F.Characters[2]->GetCapsuleComponent();
    if (!TestTrue(TEXT("A new binding restores the living actor's original movement response"),
        F.Vital[2]->IsAlive() && Body->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Block)) return false;
    if (!Bind()) return false;
    auto* PlayerBody=F.Hero->GetCapsuleComponent();
    if (!TestFalse(TEXT("A player pose at the fallen actor is still clear before the combat restore pass"),
        F.World->OverlapBlockingTestByChannel(F.Characters[2]->GetActorLocation(),F.Hero->GetActorQuat(),
            PlayerBody->GetCollisionObjectType(),PlayerBody->GetCollisionShape(),
            FCollisionQueryParams(SCENE_QUERY_STAT(RestoredFallenPose),false,F.Hero),
            FCollisionResponseParams(PlayerBody->GetCollisionResponseToChannels())))) return false;
    if (!TestTrue(TEXT("Rebuild keeps the old encounter until its time skip seals"),
        Combat.RebuildBindings(K)==StepResult::Done && Combat.CaptureReadiness(K).has_value() &&
        !F.Vital[2]->IsAlive() && Body->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Ignore &&
        F.Driver->FindWeapon(F.Keys[2]) && Combat.NextProjectile()==1000001)) return false;
    F.Driver->TickComponent(.5f,LEVELTICK_All,&F.Driver->PrimaryComponentTick);
    const CaptureBarrier Continue{81,1,27,28,0,F.Now};
    auto Next=M;
    Next.barrier=Continue;
    if (Space.FreezeForCapture(Continue,P)!=StepResult::Done ||
        Combat.FreezeForCapture(Continue,Q)!=StepResult::Done) return false;
    const auto After=Combat.CaptureCheckpointValue(Next,Q);
    Combat.ReleaseFreeze(Continue);
    Space.ReleaseFreeze(Continue);
    return TestTrue(TEXT("Paused combat did not move the spell or emit a batch during time skip"),
        After && After->bClosed && After->Step==Saved->Step && F.Batches.Num()==2 &&
        After->Flights.Num()==1 && After->Flights[0].Travelled==Saved->Flights[0].Travelled);
}
#endif
