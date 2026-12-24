#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Environment/EnvironmentFixture.h"
#include "Components/StaticMeshComponent.h"
#include "Environment/EnvironmentCheckpointParticipant.h"
#include "World/Trees/TreeCheckpointParticipant.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnvironmentMaterialCheck,"UEgame.B09.World.MaterialAndWeather",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FEnvironmentMaterialCheck::RunTest(const FString&)
{
    FEnvironmentFixture F;
    if (!TestTrue(TEXT("Real shared tree and two nonblocking patches"),F.Open())) return false;
    auto& Wood=F.Forest;
    const auto& State=F.World->ReadEnvironment();
    auto* Patch=F.World->FindGrass(100000);
    if (!TestTrue(TEXT("Grass has fuel coverage without projectile or navigation collision"),
        Patch && !Patch->GetPatch()->IsQueryCollisionEnabled() && !Patch->GetPatch()->CanEverAffectNavigation() &&
        State.Materials.size()==3)) return false;
    const auto Before=State;
    F.Fire(Wood.Origin+FVector(0,0,400));
    Wood.Blade(-36,-12);
    Wood.Trees->FailNextActivationForTest();
    if (!TestTrue(TEXT("A collision rejection leaves fuel, accepted impacts, blade and cursor retryable"),
        !F.Commit() && Before==State && Wood.Weapon.Entries.empty() && !Wood.Input.Ignitions.IsEmpty())) return false;
    const auto Quiet=F.Audio();
    TestTrue(TEXT("A rejected cut retains quiet sources and never publishes the staged fire"),
        Quiet.Sources.Num()==3 && Quiet.Events.IsEmpty() && Quiet.Loops.IsEmpty() &&
        F.Audio({17,2,0}).Sources.IsEmpty());
    if (!TestTrue(TEXT("A retry publishes the old impact with the retained intersections and cut ledger"),
        F.Commit() && !Wood.Weapon.Entries.empty() && State.Revision==2 && State.Clock.seconds==.05)) return false;
    double Remaining=0;
    bool bBurning=false;
    for (const auto& Fuel:State.Materials)
    {
        if (Fuel.kind==experiment::FuelKind::Grass) continue;
        Remaining+=Fuel.remaining;
        if (Fuel.intensity>0) bBurning=true;
    }
    if (!TestTrue(TEXT("A cut did not duplicate wood mass"),bBurning && Remaining>0 &&
        Remaining<Before.Materials.front().remaining && F.Presentation->ApplyCommittedView(*F.World))) return false;
    const auto Flames=F.Audio();
    if (!TestTrue(TEXT("Clipped regions share a single live anchored fire"),
        Flames.Loops.Num()==1 && Flames.Sources.Num()==3 &&
        Flames.Loops[0].Source.Domain==EWorldAudioDomain::Environment &&
        Flames.Loops[0].Source.Anchor.Get()==Wood.Find()->GetRootComponent() &&
        Flames.Loops[0].Cue==WorldAudioCueId(EWorldAudioCue::Fire) && Flames.Loops[0].Intensity>0.f)) return false;
    Wood.Input.Cut=nullptr;
    F.Presentation->ClearEffects();
    if (!TestTrue(TEXT("Disabling the visual layer leaves the live fire and its committed damage history"),
        F.Commit() && !State.History.empty())) return false;
    const auto Updated=F.Audio();
    TestTrue(TEXT("Burning follows the material root across geometry updates"),
        Updated.Loops.Num()==1 && Updated.Loops[0].Source.Anchor==Flames.Loops[0].Source.Anchor &&
        Updated.Loops[0].Source.BindingRevision==Flames.Loops[0].Source.BindingRevision);
    const auto Published=State;
    --Wood.Input.Group;
    TestFalse(TEXT("A consumed group cannot be replayed"),F.Port.PreparePrefix(Wood.Input).IsSet());
    F.Port.AbortPrefix();
    if (!TestTrue(TEXT("No second integration"),State==Published)) return false;
    F.World->ResetEnvironment();
    F.Forest.Trees->ClearForest();
    FEnvironmentFixture Split;
    if (!TestTrue(TEXT("A fresh unburnt trunk"),Split.Open())) return false;
    for (const double End:{-12.,4.,20.})
    {
        Split.Forest.Blade(-36,End);
        if (!TestTrue(TEXT("A committed stroke preserves the mapped coverage"),Split.Commit())) return false;
        Split.Forest.Weapon.Entries.clear();
        ++Split.Forest.Weapon.Action.serial;
    }
    bool bStump=false,bLog=false;
    const auto& Cut=Split.World->ReadEnvironment();
    for (size_t I=0;I<Cut.Materials.size();++I)
    {
        const auto& Material=Cut.Materials[I];
        const auto Entity=Cut.Bindings[I].Key.entity;
        if (Entity==1000 && Material.kind==experiment::FuelKind::Stump) bStump=true;
        if (Entity==1001 && Material.kind==experiment::FuelKind::Log) bLog=true;
    }
    const auto SplitAudio=Split.Audio();
    return TestTrue(TEXT("Both material roles and distinct anchors publish at severance, before any motion step"),
        bStump && bLog && SplitAudio.Sources.Num()==4 && SplitAudio.Sources.ContainsByPredicate([&](const auto& S){
            return S.Entity==1001 && S.Anchor.Get()==Split.Forest.Find(1001)->GetRootComponent();
        }));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnvironmentEpochCheck,"UEgame.B09.World.EpochTransfer",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FEnvironmentEpochCheck::RunTest(const FString&)
{
    FEnvironmentFixture F;
    if (!TestTrue(TEXT("Real forest and grass geometry"),F.Open())) return false;
    F.Fire(F.Forest.Origin+FVector(240,0,6));
    const auto& State=F.World->ReadEnvironment();
    if (!TestTrue(TEXT("A small fireball hits only the first grass, initial flame overlap ignites the second"),
        F.Commit() && State.Materials[0].intensity==0 && State.Materials[1].intensity>0 &&
        State.Materials[2].source==experiment::IgnitionSource::Flame && State.Materials[2].intensity>0)) return false;
    const auto Grass=F.Audio();
    const auto Muted=F.Audio({17,1,0},false);
    TestTrue(TEXT("Two burning patches remain registered even while covered"),
        Grass.Loops.Num()==2 && Grass.Loops[0].Source.Entity!=Grass.Loops[1].Source.Entity &&
        Grass.Loops[0].Intensity==float(State.Materials[1].intensity) &&
        Muted.Loops.IsEmpty() && Muted.Sources.Num()==3);
    if (!TestTrue(TEXT("The higher driver generation revokes the combat lease"),
        F.Transition->BeginSettlement(*F.World,74,{17,0,1,2},{}) && !F.Port.PreparePrefix(F.Forest.Input) &&
        !F.Transition->PumpSettlement(73,0) && !F.Transition->PumpSettlement(74,1))) return false;
    bool bRain=false;
    for (int32 I=0;I<32 && F.Transition->GetStage()==EEnvironmentStage::SettlingOldEra;++I)
    {
        if (!TestTrue(TEXT("Per-frame work budget uses the same committed prefix"),
            F.Transition->PumpSettlement(74,0))) return false;
        if (State.Clock.seconds==180)
            bRain=State.Clock.rainEvents==1 && State.Materials[0].wetness==1 && F.Audio().Sources.IsEmpty() &&
                F.Presentation->ApplyCommittedView(*F.World);
    }
    const auto* Snapshot=F.World->ReadOutcome();
    if (!TestTrue(TEXT("Sealed after both weather events with actual local footprints"),bRain && Snapshot &&
        Snapshot->clock.seconds==300 && Snapshot->clock.rainEvents==2 && Snapshot->key.token==74 &&
        Snapshot->history.size()>=2 && F.Transition->GetStage()==EEnvironmentStage::PreparingLayout)) return false;
    auto* Unbound=NewObject<USphericalNavigationComponent>(F.Forest.Host);
    Unbound->RegisterComponent();
    if (!TestTrue(TEXT("An unbound navigation instance cannot prepare or open the new age"),
        !F.Transition->PrepareRevisit(74,{17,0,2,3},1,*Unbound) &&
        !F.Transition->PollEnvironmentReady(74,0,*Unbound) &&
        !F.Transition->OpenRevisit({17,0,74,2,Snapshot->key.revision,1,1},*Unbound))) return false;
    F.Transition->CancelJob();
    F.World->ResetEnvironment();
    F.Forest.Trees->ClearForest();
    if (!TestTrue(TEXT("Restart invalidates old tokens, old driver and outcome handle"),
        !F.Transition->PumpSettlement(74,0) && !F.Port.PreparePrefix(F.Forest.Input) &&
        !F.World->ReadOutcome() && !F.World->FindGrass(100000) && F.Audio().Sources.IsEmpty())) return false;

    FEnvironmentFixture Rain;
    if (!TestTrue(TEXT("A new rescue begins in dry weather"),Rain.Open(.25))) return false;
    Rain.Forest.Input.Seconds=.25;
    for (int32 I=1;I<=1200;++I)
    {
        if (!Rain.Commit()) return TestTrue(TEXT("Live rain sample failed to advance"),false);
        if (I!=719 && I!=720 && I!=1199 && I!=1200) continue;
        const auto Sample=Rain.Audio();
        const bool bWet=I>=720 && I<1200;
        if (!TestTrue(TEXT("Committed rain sounds only on the live interval [180,300)"),
            Sample.Sources.Num()==3 && Sample.Loops.Num()==int32(bWet) &&
            (!bWet || (Sample.Loops[0].Cue==WorldAudioCueId(EWorldAudioCue::Rain) &&
                Sample.Loops[0].Source.Anchor.Get()==Rain.Forest.Find()->GetRootComponent())))) return false;
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnvironmentRecoveryCheck,"UEgame.B09.World.CheckpointRecovery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FEnvironmentRecoveryCheck::RunTest(const FString&)
{
    using namespace experiment::checkpoint;
    FEnvironmentFixture F;
    if (!TestTrue(TEXT("Recovery fixture"),F.Open())) return false;
    F.Fire(F.Forest.Origin+FVector(240,0,6));
    if (!TestTrue(TEXT("A burning patch has spent part of its fuel"),F.Commit() && F.Commit())) return false;
    auto& Env=F.World->GetCheckpointParticipant();
    auto& Trees=F.Forest.Trees->GetCheckpointParticipant();
    const CaptureBarrier B{17,0,7,8,1,.1};
    const std::array Versions{Env.GetVersion(),Trees.GetVersion()};
    const std::array Entities{EntityVersion{1000,1,EntityState::Present,true},
        EntityVersion{100000,1,EntityState::Present,true},EntityVersion{100001,1,EntityState::Present,true}};
    const CheckpointManifest Manifest{B,6,Versions,Entities};
    FreezeProof ProofEnv,ProofTree;
    if (!TestTrue(TEXT("Both domains freeze on the same committed prefix"),
        Trees.FreezeForCapture(B,ProofTree)==StepResult::Done && Env.FreezeForCapture(B,ProofEnv)==StepResult::Done &&
        !F.Port.PreparePrefix(F.Forest.Input) && F.Audio().Sources.IsEmpty())) return false;
    const auto SavedEnv=Env.CaptureCheckpointValue(Manifest,ProofEnv);
    const auto SavedTree=Trees.CaptureCheckpointValue(Manifest,ProofTree);
    Env.ReleaseFreeze(B);
    Trees.ReleaseFreeze(B);
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Versioned owner payload and live hull capture"),
        SavedEnv && SavedTree && FEnvironmentCheckpointValue::Encode(*SavedEnv,Bytes))) return false;
    const auto Value=FEnvironmentCheckpointValue::Decode(Bytes);
    Bytes.Pop();
    if (!TestTrue(TEXT("Finite codec round trip rejects a truncated trailing field"),
        Value && Value->Runtime==SavedEnv->Runtime && !FEnvironmentCheckpointValue::Decode(Bytes))) return false;
    const RestoreKey K{17,7,9,1,10};
    auto Invalid=*Value;
    ++Invalid.Runtime.Bindings[1].Key.geometryRevision;
    if (!TestFalse(TEXT("A grass hull generation impossible to rebuild fails before teardown"),
        Env.ValidateCheckpointValue(Invalid,Manifest,K))) return false;
    Invalid=*Value;
    ++Invalid.Runtime.Bindings[1].Key.poseRevision;
    if (!TestFalse(TEXT("Unrestorable patch poses also fail preflight"),
        Env.ValidateCheckpointValue(Invalid,Manifest,K))) return false;
    Invalid=*Value;
    Invalid.Runtime.Materials[0].remaining*=2;
    if (!TestTrue(TEXT("Validate the full manifest before destructive load"),!Env.ValidateCheckpointValue(Invalid,Manifest,K) &&
        Env.ValidateCheckpointValue(*Value,Manifest,K) && Trees.ValidateCheckpointValue(*SavedTree,Manifest,K))) return false;
    if (!TestTrue(TEXT("Environment cannot bind before the restored tree collision is real"),
        Env.CancelAndDrain(K)==StepResult::Done && Trees.CancelAndDrain(K)==StepResult::Done &&
        Env.RestoreCheckpointValue(*Value,Manifest,K)==StepResult::Done &&
        Trees.RestoreCheckpointValue(*SavedTree,Manifest,K)==StepResult::Done &&
        Env.RebuildBindings(K)==StepResult::Deferred && Trees.RebuildBindings(K)==StepResult::Done &&
        Env.RebuildBindings(K)==StepResult::Done)) return false;
    const auto Ready=Env.CaptureReadiness(K);
    const auto& State=F.World->ReadEnvironment();
    if (!TestTrue(TEXT("Fresh bindings preserve clock, consumed ignition, char and history without BeginEpoch"),
        Ready && MatchesReadiness(*Ready,K,Versions[0],Env.GetRebuildSerial()) &&
        Env.RebuildBindings(K)==StepResult::Done && State.Lease.Recovery==1 &&
        State.Materials==Value->Runtime.Materials && State.Clock==Value->Runtime.Clock &&
        State.History==Value->Runtime.History && !State.History.empty() &&
        !F.Port.PreparePrefix(F.Forest.Input))) return false;
    const CaptureBarrier Continuation{17,1,11,12,1,.1};
    FCheckpointWorldInventory Inventory;
    if (!TestTrue(TEXT("The matching continuation freeze preserves live proofs and immutable inventory reads"),
        Env.FreezeForCapture(Continuation,ProofEnv)==StepResult::Done &&
        Trees.FreezeForCapture(Continuation,ProofTree)==StepResult::Done &&
        Env.AppendInventory(experiment::ExperimentPhase::Rescue,nullptr,Inventory) &&
        Inventory.Entities.Num()==2 && Env.CaptureReadiness(K).has_value() &&
        !Env.CaptureReadiness({17,7,9,2,10}))) return false;
    Trees.ReleaseFreeze(Continuation);
    Env.ReleaseFreeze(Continuation);
    const auto Rebound=F.Audio({17,1,1});
    TestTrue(TEXT("Only new-generation fire loops return after the continuation opens"),
        F.Audio().Sources.IsEmpty() && Rebound.Sources.Num()==3 && Rebound.Loops.Num()==2 &&
        Rebound.Events.IsEmpty());
    F.Forest.Input.Recovery=1;
    return TestTrue(TEXT("Only the rebound driver can consume another prefix"),
        F.World->BindCombat(F.Port) && F.Commit() && State.Clock.seconds>Value->Runtime.Clock.seconds);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnvironmentRainRecoveryCheck,"UEgame.B09.World.RainRecovery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FEnvironmentRainRecoveryCheck::RunTest(const FString&)
{
    using namespace experiment;
    using namespace experiment::checkpoint;
    constexpr double Step=.25,IgnitedAt=179.25,Lifetime=230.,DryAt=330.;
    FEnvironmentFixture F;
    if (!TestTrue(TEXT("A standing tree with enough fuel to outlast the storm"),
        F.Open(Step,Lifetime) && F.World->ReadEnvironment().Materials.size()==3))
        return false;
    auto& Input=F.Forest.Input;
    Input.Seconds=Step;
    const auto& State=F.World->ReadEnvironment();
    const auto Trunk=State.Materials.front();
    const auto Target=F.Forest.Origin+FVector(0,0,400);

    // Each accepted prefix must consume exactly the elapsed burn time. The
    // checkpoint and its uninterrupted reference both use this same live port.
    const auto AdvanceTo=[&](double Until)
    {
        for (double T=State.Clock.seconds+Step;T<=Until;T+=Step)
        {
            const unsigned Events=T<180 ? 0u : T<300 ? 1u : 2u;
            if (!F.Commit() || State.Clock.seconds!=T || State.Clock.schedule!=RainSchedule::Rescue ||
                State.Clock.rainEvents!=Events || State.Materials.size()!=3) return false;
            const double Wet=T<180 ? 0. : T<300 ? 1. : (DryAt-T)/(DryAt-300.);
            for (const auto& Material:State.Materials)
                if (!FMath::IsNearlyEqual(Material.wetness,Wet,1.e-8)) return false;
            const auto& Fuel=State.Materials.front();
            const double Burned=FMath::Clamp(T-IgnitedAt,0.,300.-IgnitedAt);
            const bool bBurning=T>=IgnitedAt && T<300;
            if (Fuel.id!=Trunk.id || Fuel.kind!=FuelKind::Wood || (Fuel.intensity>0)!=bBurning ||
                !FMath::IsNearlyEqual(Fuel.charred,Burned/Lifetime,1.e-8) ||
                !FMath::IsNearlyEqual(Fuel.remaining,Trunk.capacity*(1.-Burned/Lifetime),1.e-6)) return false;
        }
        return State.Clock.seconds==Until;
    };
    if (!TestTrue(TEXT("Dry lead-in"),AdvanceTo(IgnitedAt-Step))) return false;
    F.Fire(Target);
    if (!TestTrue(TEXT("The mid-storm cut contains the first rain event and real burn history"),
        AdvanceTo(240.) && State.Clock.rainEvents==1 && !State.History.empty() &&
        State.Materials.front().source==IgnitionSource::Fireball &&
        FMath::IsNearlyEqual(State.Materials.front().intensity,.5,1.e-8))) return false;

    auto& Env=F.World->GetCheckpointParticipant();
    auto& Trees=F.Forest.Trees->GetCheckpointParticipant();
    const CaptureBarrier Barrier{17,0,31,32,1,State.Clock.seconds};
    const std::array Versions{Env.GetVersion(),Trees.GetVersion()};
    const std::array Entities{EntityVersion{1000,1,EntityState::Present,true},
        EntityVersion{100000,1,EntityState::Present,true},EntityVersion{100001,1,EntityState::Present,true}};
    const CheckpointManifest Manifest{Barrier,6,Versions,Entities};
    FreezeProof EnvProof,TreeProof;
    if (!TestTrue(TEXT("Rain and fuel freeze on the same prefix as tree collision"),
        Trees.FreezeForCapture(Barrier,TreeProof)==StepResult::Done &&
        Env.FreezeForCapture(Barrier,EnvProof)==StepResult::Done && !F.Port.PreparePrefix(Input))) return false;
    const auto SavedEnv=Env.CaptureCheckpointValue(Manifest,EnvProof);
    const auto SavedTree=Trees.CaptureCheckpointValue(Manifest,TreeProof);
    Env.ReleaseFreeze(Barrier);
    Trees.ReleaseFreeze(Barrier);
    TArray<uint8> EnvBytes,TreeBytes;
    if (!TestTrue(TEXT("Encode the paired wet checkpoint"),SavedEnv && SavedTree &&
        FEnvironmentCheckpointValue::Encode(*SavedEnv,EnvBytes) && FTreeCheckpointValue::Encode(*SavedTree,TreeBytes)))
        return false;
    const auto Wet=FEnvironmentCheckpointValue::Decode(EnvBytes);
    const auto Tree=FTreeCheckpointValue::Decode(TreeBytes);
    const RestoreKey Key{17,31,33,1,34};
    if (!TestTrue(TEXT("The original timeline consumes the rain end once and extinguishes the fire"),
        Wet && Tree && Wet->Runtime==State && AdvanceTo(300.) && State.Clock.rainEvents==2)) return false;
    auto Uninterrupted=State;
    if (!TestTrue(TEXT("Restore the earlier wet prefix after the original timeline has stopped raining"),
        Env.ValidateCheckpointValue(*Wet,Manifest,Key) && Trees.ValidateCheckpointValue(*Tree,Manifest,Key) &&
        Env.CancelAndDrain(Key)==StepResult::Done && Trees.CancelAndDrain(Key)==StepResult::Done &&
        Env.RestoreCheckpointValue(*Wet,Manifest,Key)==StepResult::Done &&
        Trees.RestoreCheckpointValue(*Tree,Manifest,Key)==StepResult::Done &&
        Trees.RebuildBindings(Key)==StepResult::Done && Env.RebuildBindings(Key)==StepResult::Done &&
        Trees.CaptureReadiness(Key) && Env.CaptureReadiness(Key))) return false;

    // Recovery changes only the lease generation. A stale driver and an
    // already committed contact group must both be rejected before re-entry.
    auto Expected=Wet->Runtime;
    Expected.Lease.Recovery=Key.recoveryGeneration;
    Uninterrupted.Lease.Recovery=Key.recoveryGeneration;
    Input.Recovery=Key.recoveryGeneration;
    Input.Group=Expected.Group+1;
    if (!TestTrue(TEXT("The old combat port cannot advance the restored rain"),
        State==Expected && !F.Port.PreparePrefix(Input) && F.World->BindCombat(F.Port))) return false;
    --Input.Group;
    const auto Duplicate=F.Port.PreparePrefix(Input);
    F.Port.AbortPrefix();
    ++Input.Group;
    if (!TestTrue(TEXT("Neither a replayed group nor a second binding rebuild consumes weather or fuel"),
        !Duplicate && Env.RebuildBindings(Key)==StepResult::Done && State==Expected &&
        AdvanceTo(300.) && State==Uninterrupted)) return false;

    // At 300 the fire is out but the tree is still fully wet. Separate
    // projectile identities disambiguate the last wet hit from the dry one.
    if (!TestTrue(TEXT("The recovered tree dries gradually"),AdvanceTo(DryAt-2*Step))) return false;
    Input.Ignitions.Add({{{17,25,1},13},9901,Target,7});
    if (!TestTrue(TEXT("The last wet impact cannot restart the fire"),AdvanceTo(DryAt-Step) &&
        State.Materials.front().wetness>0 && State.History==Uninterrupted.History)) return false;
    Input.Ignitions.Add({{{17,25,1},14},9902,Target,7});
    const double Left=Lifetime-(300.-IgnitedAt);
    if (!TestTrue(TEXT("A fresh impact on the first dry boundary reignites only the remaining fuel"),
        F.Commit() && State.Clock.seconds==DryAt && State.Clock.rainEvents==2 &&
        !State.Materials.front().wetness && State.Materials.front().intensity>0 &&
        State.Materials.front().source==IgnitionSource::Fireball &&
        FMath::IsNearlyEqual(State.Materials.front().remaining/State.Materials.front().rate,Left,1.e-6)))
        return false;

    constexpr uint64 Token=92;
    if (!TestTrue(TEXT("A late success hands the live fire to settlement on the restored generation"),
        F.Transition->BeginSettlement(*F.World,Token,{17,1,1,2},{}) && !F.Port.PreparePrefix(Input) &&
        !F.Transition->PumpSettlement(Token,0) && !F.World->ReadOutcome())) return false;
    for (int32 I=0;I<512 && F.Transition->GetStage()==EEnvironmentStage::SettlingOldEra;++I)
    {
        if (!TestTrue(TEXT("No old rain event replays during late settlement"),
            F.Transition->PumpSettlement(Token,1) && State.Clock.rainEvents==2 &&
            State.Clock.schedule==RainSchedule::Rescue && !State.Materials.empty())) return false;
        const auto& Fuel=State.Materials.front();
        const double SecondsLeft=FMath::Max(0.,DryAt+Left-State.Clock.seconds);
        if (!TestTrue(TEXT("Settlement consumes only dry residual fuel, even across burn thinning"),
            Fuel.kind==FuelKind::Wood && Fuel.id.lineage==Trunk.id.lineage && Fuel.wetness==0 &&
            (SecondsLeft<=1.e-6 || Fuel.intensity>0) &&
            FMath::IsNearlyEqual(Fuel.remaining/Fuel.rate,SecondsLeft,1.e-6))) return false;
    }
    const auto* Outcome=F.World->ReadOutcome();
    if (!TestTrue(TEXT("The old era seals at fuel exhaustion and retains the second burn"),
        Outcome && F.Transition->GetStage()==EEnvironmentStage::PreparingLayout &&
        State.Mode==EEnvironmentMode::Sealed && Outcome->key.token==Token && Outcome->key.recovery==1 &&
        Outcome->clock==State.Clock && FMath::IsNearlyEqual(Outcome->clock.seconds,DryAt+Left,1.e-6) &&
        Outcome->materials==State.Materials && Outcome->history==State.History &&
        !Outcome->materials.front().remaining && !Outcome->materials.front().intensity &&
        Outcome->materials.front().charred==1 && F.Forest.Find() && F.Forest.Find()->Geometry() &&
        F.Forest.Find()->Geometry()->IsQueryCollisionEnabled()))
        return false;
    bool bLateDamage=false;
    for (const auto& Mark:Outcome->history)
        if (Mark.source==Trunk.id && Mark.severity==1 &&
            FMath::IsNearlyEqual(Mark.last,Outcome->clock.seconds,1.e-6)) bLateDamage=true;
    AddInfo(FString::Printf(TEXT("Rain restored at %.2fs, stopped at %.2fs, dry hit %.2fs, sealed %.6fs"),
        Expected.Clock.seconds,Uninterrupted.Clock.seconds,DryAt,Outcome->clock.seconds));
    return TestTrue(TEXT("Damage history includes fuel exhausted after the rain"),bLateDamage);
}
#endif
