#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Audio/AudioCheckpointParticipant.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/RevisitVoiceComponent.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAudioCheckpointChecks,"UEgame.B11.Audio.CheckpointBinding",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAudioCheckpointChecks::RunTest(const FString&)
{
    using namespace experiment;
    using namespace experiment::checkpoint;
    auto* Instance = NewObject<UGameInstance>(GEngine);
    Instance->InitializeStandalone();
    auto* World = Instance->GetWorld();
    auto* Host = Instance->GetSubsystem<UExperimentSubsystem>();
    auto* Director = World->SpawnActor<AExperimentWorldDirector>();
    ON_SCOPE_EXIT
    {
        Host->UnbindWorld(Director); Instance->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
    };
    const auto Run = Host->BindWorld(Director);
    auto* Audio = Director->GetWorldAudio();
    auto* Voice = Director->GetVoiceComponent();
    auto* Config = LoadObject<UExperimentAudioConfig>(nullptr,TEXT("/Game/UEgame/Audio/Runtime/DA_ExperimentAudio.DA_ExperimentAudio"));
    if (!TestTrue(TEXT("Live component bound to the authored sound configuration"),Run && Config && Audio &&
        Voice && Audio->GetCheckpointBinding().Run==Run)) return false;
    FAudioCheckpointParticipant Owner(*Audio,*Voice);
    Owner.BindForRun(Config);
    FWorldAudioFrame Before;
    Before.World=Audio->GetCheckpointBinding();
    Before.Serial=70;
    const FWorldAudioSource Source{17,1,Director->GetRootComponent(),EWorldAudioDomain::Environment};
    Before.Events.Add({Source,5,WorldAudioCueId(EWorldAudioCue::TreeBreak),Director->GetActorLocation()});
    Before.Loops.Add({Source,TEXT("weather"),WorldAudioCueId(EWorldAudioCue::Rain),.75f});
    const auto& Accepted=Audio->GetCommittedFrame();
    if (!TestTrue(TEXT("The active cut contains a short event and ongoing weather"),
        Audio->CommitFrame(Before) && Accepted.Events.Num()==1 && Accepted.Loops.Num()==1)) return false;
    const auto Version=Owner.GetVersion();
    const CaptureBarrier Cut{Run,0,4,5,0,0};
    const CheckpointManifest M{Cut,1,{&Version,1},{}};
    FreezeProof Proof;
    if (!TestTrue(TEXT("A healthy logical audio binding closes media admission"),Owner.FreezeForCapture(Cut,Proof)==StepResult::Done &&
        CanCapture(M,Proof,Version) && Audio->IsCheckpointMediaFrozen(Audio->GetCheckpointBinding()))) return false;
    ++Before.Serial;
    TestTrue(TEXT("A cut clears the frame receipt and rejects new world sounds"),
        !Accepted.Serial && !Audio->CommitFrame(Before) && Accepted.Loops.IsEmpty());
    const media::RevisitPlaybackKey OldPlayback{Run,1,0,1,1,1,1,"town","checkpoint-check",1,1};
    TestFalse(TEXT("A new voice cannot be admitted through the closed media gate"),
        Voice->PrepareVoice(OldPlayback,*Config,TEXT("unavailable-test-segment"),1).has_value());
    const auto Value=Owner.CaptureCheckpointValue(M,Proof);
    TArray<uint8> Bytes;
    if (!Value || !FAudioCheckpointValue::Encode(*Value,Bytes)) return false;
    const auto Decoded=FAudioCheckpointValue::Decode(Bytes);
    if (!TestTrue(TEXT("Round trip preserves logical epoch and authored config identity"),Decoded &&
        Decoded->Epoch==Audio->GetCheckpointBinding().Epoch && Decoded->ConfigPath==Config->GetPathName() &&
        Decoded->ConfigRevision==uint64(Config->CheckpointRevision))) return false;
    Bytes.Pop();
    TestFalse(TEXT("Truncated media section rejected"),FAudioCheckpointValue::Decode(Bytes).has_value());
    Owner.ReleaseFreeze(Cut);
    TestFalse(TEXT("Released barrier cannot recapture audio"),Owner.CaptureCheckpointValue(M,Proof).has_value());
    ++Before.Serial;
    TestTrue(TEXT("An ordinary thaw rebuilds weather without replaying the tree break"),
        Audio->CommitFrame(Before) && Accepted.Events.IsEmpty() && Accepted.Loops.Num()==1);
    const auto OldKey=Voice->PrepareVoice(OldPlayback,*Config,TEXT("unavailable-test-segment"),1);
    if (!OldKey) return false;
    const CaptureBarrier NextCut{Run,0,6,7,0,0};
    FreezeProof Deferred;
    TestTrue(TEXT("A pre-cut fault notice must drain before the new media barrier can close"),
        Owner.FreezeForCapture(NextCut,Deferred)==StepResult::Deferred);
    const auto OldNotices=Voice->CaptureVoiceStatus(*OldKey);
    TestTrue(TEXT("Before recovery a real rejected binding produces a fault notification"),OldNotices.Num()==1 &&
        OldNotices[0].kind==media::VoiceNoticeKind::Fault);
    if (!TestTrue(TEXT("Once the actual notice drains the same barrier can complete"),
        Owner.FreezeForCapture(NextCut,Deferred)==StepResult::Done)) return false;
    Owner.AbandonFreeze(NextCut);
    TestTrue(TEXT("A discarded cut keeps old world media closed and retires its voice key"),
        Audio->IsCheckpointMediaFrozen(Audio->GetCheckpointBinding()) &&
        Voice->CaptureVoiceStatus(*OldKey).IsEmpty() && !Voice->StartPreparedVoice(*OldKey));
    const RestoreKey Target{Run,Cut.captureId,8,1,9};
    auto WrongConfig=*Value; ++WrongConfig.ConfigRevision;
    if (!TestTrue(TEXT("Audio preflight binds the exact authored revision"),
        Owner.ValidateCheckpointValue(*Value,M,Target) && !Owner.ValidateCheckpointValue(WrongConfig,M,Target))) return false;
    const auto Core=Host->CaptureSession(Director,{Run,0,Cut.captureId});
    if (!Core || !Host->InstallSessionRestore(Director,*Core,{Core->source,1,8})) return false;
    if (!TestTrue(TEXT("Restore cancels prior media then binds the new generation"),
        Owner.CancelAndDrain(Target)==StepResult::Done && Owner.RestoreCheckpointValue(*Value,M,Target)==StepResult::Done &&
        Owner.RebuildBindings(Target)==StepResult::Done)) return false;
    const auto Ready=Owner.CaptureReadiness(Target);
    if (!TestTrue(TEXT("Current components and binding serial prove recovery readiness"),
        Ready && MatchesReadiness(*Ready,Target,Version,Audio->GetCheckpointBindingSerial()) &&
        Audio->GetCheckpointBinding().RecoveryGeneration==1 && Audio->GetCheckpointBinding().Epoch==Value->Epoch)) return false;
    TestTrue(TEXT("Old media keys and late notifications cannot resume or acquire a new duck lease"),
        Voice->CaptureVoiceStatus(*OldKey).IsEmpty() && !Voice->StartPreparedVoice(*OldKey) && !Audio->AcquireVoiceDuck(*OldKey));
    const auto RestoredBinding=Audio->GetCheckpointBinding();
    auto Restored=Before;
    Restored.World=RestoredBinding;
    Restored.Serial=1;
    Restored.Events.Reset();
    TestTrue(TEXT("The reconstructed generation stays silent until the continuation cut opens"),
        !Audio->CommitFrame(Restored) && !Accepted.Serial && Owner.CaptureReadiness(Target).has_value());
    Audio->ResumeMedia(RestoredBinding);
    ++Before.Serial;
    ++Restored.Serial;
    TestTrue(TEXT("A high serial from the previous world cannot replace the current cut"),
        !Audio->CommitFrame(Before) && Audio->CommitFrame(Restored) && Accepted.World==RestoredBinding &&
        Accepted.Events.IsEmpty() && Accepted.Loops.Num()==1);
    TestFalse(TEXT("A still-bound component that opened early cannot attest to a frozen continuation"),
        Owner.CaptureReadiness(Target).has_value());
    Audio->FreezeMedia(RestoredBinding);
    TestTrue(TEXT("Rechecking the actual closed media gate restores readiness"),Owner.CaptureReadiness(Target).has_value());
    Audio->ResetForBinding();
    TestTrue(TEXT("A released world cannot retain or accept frames"),
        !Accepted.Serial && !Audio->GetSourceCountForTest() && !Audio->CommitFrame(Restored));
    TestFalse(TEXT("Unbinding invalidates prior readiness immediately"),Owner.CaptureReadiness(Target).has_value());
    return true;
}
#endif
