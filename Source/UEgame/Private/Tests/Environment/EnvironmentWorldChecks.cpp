#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Audio/WorldAudioFrame.h"
#include "Tests/Trees/TreeWorldFixture.h"
#include "Environment/EnvironmentConfig.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "Environment/EnvironmentTransitionComponent.h"
#include "Environment/EnvironmentPresentationComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Environment/EnvironmentCheckpointParticipant.h"
#include "World/Trees/TreeCheckpointParticipant.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"

namespace {
struct FEnvironmentFixture
{
    FTreeWorldFixture Forest;
    UEnvironmentWorldComponent* World{};
    UEnvironmentConfig* Config{};
    UEnvironmentTransitionComponent* Transition{};
    UEnvironmentPresentationComponent* Presentation{};
    FCombatEnvironmentPort Port;

    ~FEnvironmentFixture()
    {
        if (Transition) Transition->CancelJob();
        if (Presentation) Presentation->ClearEffects();
        if (World) World->ResetEnvironment();
    }

    bool Open(double MaxStep=.05)
    {
        if (!Forest.Open()) return false;
        World=NewObject<UEnvironmentWorldComponent>(Forest.Host);
        World->RegisterComponent();
        Transition=NewObject<UEnvironmentTransitionComponent>(Forest.Host);
        Transition->RegisterComponent();
        Presentation=NewObject<UEnvironmentPresentationComponent>(Forest.Host);
        Presentation->RegisterComponent();
        Config=NewObject<UEnvironmentConfig>(Forest.Host);
        Config->MaxStepSeconds=MaxStep;
        Config->GrassBurnSeconds=.1;
        Config->WoodBurnSeconds=1.;
        Config->MaxThinning=.04;
        Config->StepsPerPump=1;
        TArray<FTransform> Grass{FTransform(Forest.Origin+FVector(240,0,0)),
                                 FTransform(Forest.Origin+FVector(330,0,0))};
        return World->BeginEpoch(Forest.Trees,Config,{17,0,1,1},Forest.Center,6,Grass) && World->BindCombat(Port);
    }
    void Fire(FVector At)
    {
        Forest.Input.Ignitions.Add({{{17,25,1},12},9900,At,7});
    }
    FWorldAudioFrame Audio(FWorldAudioBinding Binding={17,1,0},bool bAudible=true) const
    {
        FWorldAudioFrame Frame;
        Frame.World=Binding;
        Frame.bAudible=bAudible;
        World->AppendAudioFrame(Frame);
        return Frame;
    }
    bool Commit()
    {
        const auto& Input=Forest.Input;
        const auto T=Port.PreparePrefix(Input);
        if (!T || *T!=Input.Seconds || !Port.CommitPrefix(Input))
        {
            Port.AbortPrefix();
            return false;
        }
        ++Forest.Input.Group;
        Forest.Input.Ignitions.Reset();
        return true;
    }
};
}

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
#endif
