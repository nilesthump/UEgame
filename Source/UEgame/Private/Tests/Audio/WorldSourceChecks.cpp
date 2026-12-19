#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Misc/ScopeExit.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundWaveProcedural.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldAudioSourceChecks, "UEgame.B11.Audio.WorldSources",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FWorldAudioSourceChecks::RunTest(const FString&)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game) World = Context.World();
    if (!World || !World->GetGameInstance()) return TestTrue(TEXT("Needs the running game world"), false);
    auto* Host = World->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
    const auto View = Host->View();
    if (!View.IsSet()) return TestTrue(TEXT("Needs a current run"), false);

    AExperimentWorldDirector* Director = nullptr;
    for (TActorIterator<AExperimentWorldDirector> It(World); It; ++It)
        if (Host->IsCurrentBinding(*It, View->runId)) Director = *It;
    if (!Director || !World->GetAudioDeviceRaw()) return TestTrue(TEXT("Needs bound Director and real audio device"), false);
    auto* Audio = Director->GetWorldAudio();
    auto* Authored = LoadObject<UExperimentAudioConfig>(nullptr,
        TEXT("/Game/UEgame/Audio/Runtime/DA_ExperimentAudio.DA_ExperimentAudio"));
    if (!Authored) return TestTrue(TEXT("Authored audio config exists"), false);
    const auto Binding = Audio->GetCheckpointBinding();
    const auto Levels = Host->GetAudioSettings();
    auto Invalid = Binding;
    Invalid.Epoch = 0;
    TestFalse(TEXT("A missing environment identity cannot replace the current world"), Audio->Bind(Invalid, Authored, Levels));
    Invalid = Binding;
    ++Invalid.RecoveryGeneration;
    TestFalse(TEXT("An uninstalled generation cannot claim the sound world"), Audio->Bind(Invalid, Authored, Levels));
    Invalid = Binding;
    ++Invalid.Run;
    TestFalse(TEXT("Another run cannot take over this director's audio"), Audio->Bind(Invalid, Authored, Levels));
    TestTrue(TEXT("Rejected binding preserves the active environment"), Audio->GetCheckpointBinding() == Binding);
    auto* Config = DuplicateObject<UExperimentAudioConfig>(Authored, Director);
    Config->Cues.Reset();
    FAudioCueBinding Hit;
    Hit.CueId = TEXT("FixtureHit");
    Hit.Wave = LoadObject<USoundWave>(nullptr, TEXT("/Engine/EditorSounds/Notifications/CompileSuccess.CompileSuccess"));
    Hit.Attenuation = NewObject<USoundAttenuation>(Config);
    Hit.Concurrency = NewObject<USoundConcurrency>(Config);
    Hit.Gain = 0.05f;
    auto* LoopWave = NewObject<USoundWaveProcedural>(Config);
    LoopWave->SetSampleRate(48000);
    LoopWave->NumChannels = 1;
    LoopWave->bLooping = true;
    LoopWave->Duration = INDEFINITELY_LOOPING_DURATION;
    TArray<uint8> Pcm;
    Pcm.SetNumZeroed(96000);
    LoopWave->QueueAudio(Pcm.GetData(), Pcm.Num());
    FAudioCueBinding Loop = Hit;
    Loop.CueId = TEXT("FixtureBed");
    Loop.Wave = LoopWave;
    Loop.bLoop = true;
    Config->Cues = {Hit, Loop};
    if (!Hit.Wave || !Audio->Bind(Binding, Config, Levels)) return TestTrue(TEXT("Fixture bindings load"), false);
    ON_SCOPE_EXIT { Audio->Bind(Binding, Authored, Levels); };

    const FVector Position = Director->GetActorLocation();
    const FWorldAudioSource Source{410, 1, Director->GetRootComponent()};
    if (!TestTrue(TEXT("Attach the logical entity to the real world"), Audio->RegisterSource(Binding, Source))) return false;
    auto Playing = [Director](USoundWave* Sound) {
        TArray<UAudioComponent*> Result;
        TInlineComponentArray<UAudioComponent*> Components(Director);
        for (auto* Item : Components)
            if (IsValid(Item) && Item->Sound == Sound && Item->IsPlaying()) Result.Add(Item);
        return Result;
    };

    FWorldAudioEvent Event{Source, 1, Hit.CueId, Position};
    Audio->ConsumeCommittedEvents(Binding, MakeArrayView(&Event, 1), false);
    Audio->ConsumeCommittedEvents(Binding, MakeArrayView(&Event, 1), true);
    TestTrue(TEXT("An inaudible committed hit cannot replay when the cover lifts"), Playing(Hit.Wave).IsEmpty());
    ++Event.Serial;
    Audio->ConsumeCommittedEvents(Binding, MakeArrayView(&Event, 1), true);
    Audio->ConsumeCommittedEvents(Binding, MakeArrayView(&Event, 1), true);
    auto Hits = Playing(Hit.Wave);
    TestTrue(TEXT("A committed hit plays once at the event position"),
        Hits.Num() == 1 && Hits[0]->GetComponentLocation().Equals(Position));

    FWorldAudioLoop Desired{Source, TEXT("bed"), Loop.CueId, 0.5f};
    Audio->ReconcileLoops(Binding, MakeArrayView(&Desired, 1));
    const auto First = Playing(LoopWave);
    if (!TestTrue(TEXT("A live loop follows the entity anchor"),
        First.Num() == 1 && First[0]->GetAttachParent() == Source.Anchor.Get())) return false;
    Desired.Intensity = 0.25f;
    Audio->ReconcileLoops(Binding, MakeArrayView(&Desired, 1));
    const auto Reconciled = Playing(LoopWave);
    TestTrue(TEXT("A level change updates the same component"),
        Reconciled == First && FMath::IsNearlyEqual(First[0]->VolumeMultiplier, Loop.Gain * Desired.Intensity));
    Audio->RetireSource(Binding, Source);
    TestTrue(TEXT("Retiring an entity stops its loop"), Playing(LoopWave).IsEmpty());
    TestFalse(TEXT("Late registration of the retired revision is ignored"), Audio->RegisterSource(Binding, Source));
    ++Event.Serial;
    Audio->ConsumeCommittedEvents(Binding, MakeArrayView(&Event, 1), true);
    TestEqual(TEXT("Retired source cannot emit another one-shot"), Playing(Hit.Wave).Num(), 1);
    auto Rebound = Source;
    ++Rebound.BindingRevision;
    TestTrue(TEXT("New revision may bind the entity again"), Audio->RegisterSource(Binding, Rebound));
    Desired.Source = Rebound;
    Audio->ReconcileLoops(Binding, MakeArrayView(&Desired, 1));
    TestEqual(TEXT("New revision builds a loop"), Playing(LoopWave).Num(), 1);
    Audio->FreezeMedia(Binding);
    TestTrue(TEXT("Freeze releases every live component"), Playing(Hit.Wave).IsEmpty() && Playing(LoopWave).IsEmpty());
    return true;
}
#endif
