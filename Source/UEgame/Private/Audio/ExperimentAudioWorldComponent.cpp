#include "Audio/ExperimentAudioWorldComponent.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/RevisitVoiceComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundMix.h"
#include "Sound/SoundWave.h"

bool UExperimentAudioWorldComponent::Bind(FWorldAudioBinding World, UExperimentAudioConfig* InConfig,
                                           const FLocalAudioSettings& Levels)
{
    if (!World.Run || !World.Epoch || !IsValid(InConfig) || !InConfig->HasValidMix() ||
        !Levels.HasValidLevels() || !GetWorld()) return false;
    auto* Instance = GetWorld()->GetGameInstance();
    auto* Host = Instance ? Instance->GetSubsystem<UExperimentSubsystem>() : nullptr;
    if (!Host || !Host->IsCurrentBinding(Cast<AExperimentWorldDirector>(GetOwner()), World.Run)) return false;
    const auto View = Host->View();
    if (!View || View->recoveryGeneration != World.RecoveryGeneration ||
        (LastAccepted.Run == World.Run && LastAccepted.RecoveryGeneration == World.RecoveryGeneration &&
         World.Epoch < LastAccepted.Epoch)) return false;
    if (World != Current || Config != InConfig)
    {
        ResetForBinding();
        Current = World;
        LastAccepted = World;
        Config = InConfig;
        ++BindingSerial;
    }
    ApplyLocalLevels(Levels);
    return true;
}

bool UExperimentAudioWorldComponent::RestoreCheckpointBinding(FWorldAudioBinding World, UExperimentAudioConfig* InConfig)
{
    auto* Instance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    auto* Host = Instance ? Instance->GetSubsystem<UExperimentSubsystem>() : nullptr;
    return Host && Bind(World, InConfig, Host->GetAudioSettings());
}

void UExperimentAudioWorldComponent::ApplyLocalLevels(const FLocalAudioSettings& Levels)
{
    if (!Config || !Levels.HasValidLevels()) return;
    const auto Set = [&](USoundClass* Category, float Level) {
        UGameplayStatics::SetSoundMixClassOverride(this, Config->LevelsMix, Category, Level * Levels.Master, 1.f, 0.f, false);
    };
    Set(Config->EffectsClass, Levels.Effects);
    Set(Config->EnvironmentClass, Levels.Environment);
    Set(Config->VoiceClass, Levels.Voice);
    if (!bPushedLevels)
    {
        UGameplayStatics::PushSoundMixModifier(this, Config->LevelsMix);
        bPushedLevels = true;
    }
}

bool UExperimentAudioWorldComponent::OwnsVoiceRouting(const UExperimentAudioConfig& Candidate) const
{
    return IsValid(Config) && Config->HasValidMix() && IsValid(Config->VoiceConcurrency) &&
        Candidate.EffectsClass == Config->EffectsClass && Candidate.EnvironmentClass == Config->EnvironmentClass &&
        Candidate.VoiceClass == Config->VoiceClass && Candidate.VoiceConcurrency == Config->VoiceConcurrency &&
        Candidate.LevelsMix == Config->LevelsMix && Candidate.VoiceDuckMix == Config->VoiceDuckMix;
}

bool UExperimentAudioWorldComponent::RegisterSource(FWorldAudioBinding World, const FWorldAudioSource& Source)
{
    if (bFrozen || !Config || World != Current || !Source.Entity || !Source.BindingRevision || !Source.Anchor.IsValid() ||
        Source.Anchor->GetWorld() != GetWorld()) return false;
    if (auto* Existing = Sources.Find(Source.Entity))
    {
        if (Existing->Revision == Source.BindingRevision) return Existing->Anchor == Source.Anchor;
        if (Existing->Anchor.IsValid() || Source.BindingRevision < Existing->Revision) return false;
    }
    Sources.Add(Source.Entity, {Source.BindingRevision, 0, Source.Anchor});
    return true;
}

UAudioComponent* UExperimentAudioWorldComponent::Play(const FAudioCueBinding& Cue, USceneComponent* Anchor,
                                                      FVector Location, float Intensity)
{
    if (!IsValid(Cue.Attenuation) || !IsValid(Cue.Concurrency) || !GetWorld()->GetAudioDeviceRaw()) return nullptr;
    auto* Audio = NewObject<UAudioComponent>(GetOwner());
    Audio->bAutoActivate = false;
    Audio->bAutoDestroy = true;
    Audio->bStopWhenOwnerDestroyed = true;
    Audio->bAllowSpatialization = true;
    Audio->bSuppressSubtitles = true;
    Audio->SoundClassOverride = Cue.Category == EExperimentSoundCategory::Effect ? Config->EffectsClass : Config->EnvironmentClass;
    Audio->SetSound(Cue.Wave);
    Audio->SetVolumeMultiplier(Cue.Gain * Intensity);
    Audio->SetAttenuationSettings(Cue.Attenuation);
    Audio->ConcurrencySet.Add(Cue.Concurrency);
    if (Anchor) Audio->SetupAttachment(Anchor);
    else Audio->SetWorldLocation(Location);
    Audio->RegisterComponent();
    Playing.RemoveAll([](const TObjectPtr<UAudioComponent>& Item) { return !IsValid(Item) || !Item->IsPlaying(); });
    Playing.Add(Audio);
    Audio->Play();
    return Audio;
}

void UExperimentAudioWorldComponent::ConsumeCommittedEvents(FWorldAudioBinding World,
    TConstArrayView<FWorldAudioEvent> Ordered, bool bAudible)
{
    if (!Config || Current != World || bFrozen) return;
    for (const auto& Event : Ordered)
    {
        auto* Source = Sources.Find(Event.Source.Entity);
        if (!Source || !Source->Anchor.IsValid() || Source->Revision != Event.Source.BindingRevision ||
            Source->Anchor != Event.Source.Anchor || Event.Serial <= Source->LastSerial) continue;
        Source->LastSerial = Event.Serial;
        if (!bAudible || Event.Position.ContainsNaN()) continue;
        const auto* Cue = Config->ResolveCue(Event.Cue);
        if (Cue && !Cue->bLoop) Play(*Cue, nullptr, Event.Position, 1.f);
    }
}

void UExperimentAudioWorldComponent::Stop(UAudioComponent* Audio)
{
    Playing.Remove(Audio);
    if (!IsValid(Audio)) return;
    Audio->Stop();
    if (IsValid(Audio)) Audio->DestroyComponent();
}

void UExperimentAudioWorldComponent::ReconcileLoops(FWorldAudioBinding World, TConstArrayView<FWorldAudioLoop> Desired)
{
    if (!Config || Current != World || bFrozen) return;
    TArray<FLoopInstance> Next;
    for (const auto& Loop : Desired)
    {
        const auto* Source = Sources.Find(Loop.Source.Entity);
        if (!Source || !Source->Anchor.IsValid() || Source->Anchor != Loop.Source.Anchor ||
            Source->Revision != Loop.Source.BindingRevision || Loop.Slot.IsNone() ||
            !FMath::IsFinite(Loop.Intensity) || Loop.Intensity <= 0.f) continue;
        const auto* Cue = Config->ResolveCue(Loop.Cue);
        if (!Cue || !Cue->bLoop) continue;
        const auto SameSlot = [&](const FLoopInstance& Existing) {
            return Existing.Loop.Source.Entity == Loop.Source.Entity && Existing.Loop.Slot == Loop.Slot;
        };
        if (Next.ContainsByPredicate(SameSlot)) continue;
        const int32 Index = Loops.IndexOfByPredicate(SameSlot);
        UAudioComponent* Audio = nullptr;
        if (Index != INDEX_NONE)
        {
            const FLoopInstance Previous = Loops[Index];
            Loops.RemoveAtSwap(Index);
            const bool bSameSource = Previous.Loop.Source.BindingRevision == Loop.Source.BindingRevision &&
                Previous.Loop.Source.Anchor == Loop.Source.Anchor;
            if (bSameSource && Previous.Loop.Cue == Loop.Cue && Previous.Audio.IsValid() && Previous.Audio->IsPlaying())
            {
                Audio = Previous.Audio.Get();
                Audio->SetVolumeMultiplier(Cue->Gain * Loop.Intensity);
            }
            else Stop(Previous.Audio.Get());
        }
        if (!Audio) Audio = Play(*Cue, Source->Anchor.Get(), FVector::ZeroVector, Loop.Intensity);
        if (Audio) Next.Add({Loop, Audio});
    }
    for (const auto& Removed : Loops) Stop(Removed.Audio.Get());
    Loops = MoveTemp(Next);
}

void UExperimentAudioWorldComponent::RetireSource(FWorldAudioBinding World, const FWorldAudioSource& Source)
{
    const auto* Existing = Sources.Find(Source.Entity);
    if (World != Current || !Existing || Existing->Revision != Source.BindingRevision || Existing->Anchor != Source.Anchor) return;
    Loops.RemoveAll([&](const FLoopInstance& Loop) {
        if (Loop.Loop.Source.Entity != Source.Entity) return false;
        Stop(Loop.Audio.Get());
        return true;
    });
    // Keep the retired revision until world teardown. A late registration or
    // event cannot revive the same source after its loop handles were released.
    Sources.FindChecked(Source.Entity).Anchor.Reset();
}

std::optional<FVoiceDuckLease> UExperimentAudioWorldComponent::AcquireVoiceDuck(const experiment::media::VoiceInstanceKey& Voice)
{
    if (!Config || bFrozen || !Voice.audioInstanceGeneration || Voice.playback.runId != Current.Run ||
        Voice.playback.environmentEpoch != Current.Epoch || Voice.playback.recoveryGeneration != Current.RecoveryGeneration)
        return std::nullopt;
    if (Duck) return Duck->Voice == Voice ? Duck : std::nullopt;
    for (auto* Category : {Config->EffectsClass.Get(), Config->EnvironmentClass.Get()})
        UGameplayStatics::SetSoundMixClassOverride(this, Config->VoiceDuckMix, Category, Config->BackgroundWhileSpeaking, 1.f, 0.f, false);
    UGameplayStatics::PushSoundMixModifier(this, Config->VoiceDuckMix);
    Duck = FVoiceDuckLease{Current, Voice, ++LeaseSerial};
    return Duck;
}

void UExperimentAudioWorldComponent::ReleaseVoiceDuck(const FVoiceDuckLease& Lease)
{
    if (!Duck || *Duck != Lease) return;
    Duck.reset();
    for (auto* Category : {Config->EffectsClass.Get(), Config->EnvironmentClass.Get()})
        UGameplayStatics::ClearSoundMixClassOverride(this, Config->VoiceDuckMix, Category, 0.f);
    UGameplayStatics::PopSoundMixModifier(this, Config->VoiceDuckMix);
}

void UExperimentAudioWorldComponent::StopWorldSounds()
{
    auto Previous = MoveTemp(Playing);
    Loops.Reset();
    for (auto& Audio : Previous) Stop(Audio);
    if (Duck) ReleaseVoiceDuck(*Duck);
}

void UExperimentAudioWorldComponent::FreezeMedia(FWorldAudioBinding World)
{
    if (World != Current) return;
    bFrozen = true;
    StopWorldSounds();
}

void UExperimentAudioWorldComponent::ResumeMedia(FWorldAudioBinding World)
{
    if (World == Current) bFrozen = false;
}

void UExperimentAudioWorldComponent::ResetForBinding()
{
    if (auto* Director = Cast<AExperimentWorldDirector>(GetOwner()))
        if (auto* Voice = Director->GetVoiceComponent()) Voice->RevokeWorldVoice();
    StopWorldSounds();
    if (Config && bPushedLevels)
    {
        for (auto* Category : {Config->EffectsClass.Get(), Config->EnvironmentClass.Get(), Config->VoiceClass.Get()})
            UGameplayStatics::ClearSoundMixClassOverride(this, Config->LevelsMix, Category, 0.f);
        UGameplayStatics::PopSoundMixModifier(this, Config->LevelsMix);
    }
    bPushedLevels = false;
    bFrozen = false;
    Config = nullptr;
    Current = {};
    Sources.Reset();
}

void UExperimentAudioWorldComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ResetForBinding();
    Super::EndPlay(Reason);
}
