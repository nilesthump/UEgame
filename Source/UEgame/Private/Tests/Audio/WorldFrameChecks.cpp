#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundWaveProcedural.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldAudioFrameChecks, "UEgame.B11.Audio.WorldFrame",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FWorldAudioFrameChecks::RunTest(const FString&)
{
    using Cue = EWorldAudioCue;
    using Domain = EWorldAudioDomain;
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game) World = Context.World();
    if (!World || !World->GetGameInstance() || !World->GetAudioDeviceRaw())
        return TestTrue(TEXT("A gameplay world and audio device are required"), false);
    auto* Host = World->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
    AExperimentWorldDirector* Director = nullptr;
    for (TActorIterator<AExperimentWorldDirector> It(World); It; ++It)
        if (Host && Host->View() && Host->IsCurrentBinding(*It, Host->View()->runId)) Director = *It;
    if (!Director) return TestTrue(TEXT("Expected an active Director"), false);
    const auto Initial = Host->View().GetValue();
    auto* Audio = Director->GetWorldAudio();
    const auto Binding = Audio->GetCheckpointBinding();
    const auto Levels = Host->GetAudioSettings();
    auto* Authored = LoadObject<UExperimentAudioConfig>(nullptr,
        TEXT("/Game/UEgame/Audio/Runtime/DA_ExperimentAudio.DA_ExperimentAudio"));
    if (!Authored) return TestTrue(TEXT("Expected the authored audio configuration"), false);
    auto* Config = DuplicateObject<UExperimentAudioConfig>(Authored, Director);
    Config->Cues.Reset();
    if (!Audio->Bind(Binding, Config, Levels)) return TestTrue(TEXT("Binding rejected"), false);
    ON_SCOPE_EXIT { Audio->Bind(Binding, Authored, Levels); };

    auto* Root = Director->GetRootComponent();
    const FWorldAudioSource Moving{1, 1, Root, Domain::Movement};
    const FWorldAudioSource Fighting{1, 1, Root, Domain::Combat};
    FWorldAudioFrame Frame;
    Frame.World = Binding;
    Frame.Serial = 1;
    Frame.Sources = {Moving, Fighting};
    const auto& Seen = Audio->GetCommittedFrame();
    const FVector At = Director->GetActorLocation();
    for (uint8 I = 0; I < uint8(Cue::Count); ++I)
    {
        const auto Id = WorldAudioCueId(Cue(I));
        if (IsWorldAudioLoop(Cue(I))) Frame.Loops.Add({Moving, Id, Id, .5f});
        else Frame.Events.Add({Moving, 1, Id, At});
    }
    const auto Hit = WorldAudioCueId(Cue::Hit);
    Frame.Events.Append({{Fighting, 2, Hit, At}, {Fighting, 1, Hit, At}, {Fighting, 2, Hit, At}});
    Frame.Events.Add({Moving, 3, TEXT("Unlisted"), At});
    Frame.Events.Add({Moving, 4, WorldAudioCueId(Cue::Rain), At});
    Frame.Events.Add({{8, 1, {}, Domain::Trees}, 1, Hit, At});
    Frame.Events.Add({{1, 2, Root, Domain::Movement}, 6, Hit, At});
    Frame.Loops.Add({Moving, TEXT("invalid"), Hit, .5f});
    Frame.Loops.Add({Moving, TEXT("zero"), WorldAudioCueId(Cue::Rain), 0.f});
    TestTrue(TEXT("All 16 logical cues survive missing waves, independent owners and a duplicate"),
        Audio->CommitFrame(Frame) && Seen.Events.Num() == 13 && Seen.Loops.Num() == 5 && Seen.Sources.Num() == 2);
    TestFalse(TEXT("One stable cut cannot be submitted twice"), Audio->CommitFrame(Frame));
    ++Frame.Serial;
    ++Frame.World.RecoveryGeneration;
    TestTrue(TEXT("A stale binding has no effect"), !Audio->CommitFrame(Frame) && Seen.Serial == 1);
    Frame.World = Binding;
    ++Frame.World.Epoch;
    TestTrue(TEXT("A future epoch cannot claim a current cut"), !Audio->CommitFrame(Frame) && Seen.Serial == 1);
    Frame.World = Binding;
    TestTrue(TEXT("One-shots do not repeat while loops remain desired"),
        Audio->CommitFrame(Frame) && Seen.Events.IsEmpty() && Seen.Loops.Num() == 5);
    const auto After = Host->View();
    TestTrue(TEXT("Rejected media and missing waves cannot manufacture gameplay or change the session"),
        After && After->runId == Initial.runId && After->phase == Initial.phase &&
        After->recoveryGeneration == Initial.recoveryGeneration &&
        After->firstAttackAt.has_value() == Initial.firstAttackAt.has_value() &&
        After->magicUsed == Initial.magicUsed && After->swordUsed == Initial.swordUsed);

    Frame.Events.Reset();
    Frame.Loops.Reset();
    Frame.Sources.Reset();
    const auto Flight = WorldAudioCueId(Cue::ProjectileFlight);
    const FWorldAudioSource First{100, 1, Root, Domain::Projectile};
    Frame.Loops.Add({First, Flight, Flight});
    for (uint64 Id = 101; Id < 1101; ++Id)
    {
        ++Frame.Serial;
        Frame.Loops.SetNum(1);
        Frame.Loops.Add({{Id, 1, Root, Domain::Projectile}, Flight, Flight});
        if (!Audio->CommitFrame(Frame) || Seen.Loops.Num() != 2 || Audio->GetSourceCountForTest() > 4)
            return TestTrue(TEXT("Expired projectiles must not accumulate or silence an earlier live flight"), false);
    }
    ++Frame.Serial;
    Frame.Loops.SetNum(1);
    Frame.Loops.Add({{900, 1, Root, Domain::Projectile}, Flight, Flight});
    TestTrue(TEXT("A delayed loop cannot revive a retired flight"),
        Audio->CommitFrame(Frame) && Seen.Loops.Num() == 1 && Seen.Loops[0].Source.Entity == First.Entity);

    auto* Wave = NewObject<USoundWaveProcedural>(Config);
    Wave->SetSampleRate(48000);
    Wave->NumChannels = 1;
    Wave->Duration = INDEFINITELY_LOOPING_DURATION;
    Wave->bLooping = true;
    TArray<uint8> Pcm;
    Pcm.SetNumZeroed(96000);
    Wave->QueueAudio(Pcm.GetData(), Pcm.Num());
    FAudioCueBinding Loop;
    Loop.CueId = Flight;
    Loop.Wave = Wave;
    Loop.bLoop = true;
    Loop.Attenuation = NewObject<USoundAttenuation>(Config);
    Loop.Concurrency = NewObject<USoundConcurrency>(Config);
    Config->Cues.Add(Loop);
    const auto Active = [&]() {
        TInlineComponentArray<UAudioComponent*> Components(Director);
        for (auto* Item : Components)
            if (IsValid(Item) && Item->Sound == Wave && Item->IsPlaying()) return Item;
        return static_cast<UAudioComponent*>(nullptr);
    };
    Frame.Loops.SetNum(1);
    ++Frame.Serial;
    if (!TestTrue(TEXT("A configured loop follows its owner"), Audio->CommitFrame(Frame) &&
        Active() && Active()->GetAttachParent() == Root)) return false;
    auto* Playing = Active();
    Audio->FreezeMedia(Binding);
    ++Frame.Serial;
    TestTrue(TEXT("Frozen media admits no new frame and releases playback"),
        !Audio->CommitFrame(Frame) && !Active() && !Seen.Serial);
    Audio->ResumeMedia(Binding);
    ++Frame.Serial;
    TestTrue(TEXT("Resume rebuilds the current flight only"),
        Audio->CommitFrame(Frame) && Active() && Active() != Playing);
    Frame.bAudible = false;
    ++Frame.Serial;
    Frame.Events.Add({First, 1, Hit, At});
    TestTrue(TEXT("Covered settlement consumes events silently and stops current loops"),
        Audio->CommitFrame(Frame) && Seen.Events.Num() == 1 && !Seen.bAudible && Seen.Loops.IsEmpty() && !Active());
    Frame.bAudible = true;
    ++Frame.Serial;
    TestTrue(TEXT("Opening does not replay settlement events"),
        Audio->CommitFrame(Frame) && Seen.Events.IsEmpty() && Active());
    ++Frame.Serial;
    Frame.Loops.Reset();
    Frame.Events.Reset();
    TestTrue(TEXT("An empty current frame retires the last flight"),
        Audio->CommitFrame(Frame) && !Active() && !Audio->RegisterSource(Binding, First));
    return true;
}
#endif
