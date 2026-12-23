#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentProjectile.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Character.h"

FWorldAudioSource UExperimentCombatWorldComponent::AudioSource(const FCombatMember& Member) const
{
    USceneComponent* Anchor=Member.bStory ? Member.StoryContact.Get() : Member.Character->GetRootComponent();
    return {Member.Key.Entity,AudioBindingRevision,Anchor,EWorldAudioDomain::Combat};
}

void UExperimentCombatWorldComponent::StageAudio(const FCombatMember& Member,EWorldAudioCue Cue,FVector Position)
{
    if (AudioSerial==MAX_uint64 || bStopPending) return;
    const auto Source=AudioSource(Member);
    if (Source.Anchor.IsValid())
        PendingAudio.Add({Source,++AudioSerial,WorldAudioCueId(Cue),Position});
}

void UExperimentCombatWorldComponent::DiscardPendingAudio()
{
    PendingAudio.Reset();
}

void UExperimentCombatWorldComponent::AppendAudioFrame(FWorldAudioFrame& Out)
{
    // Session and environment callbacks run inside the step. No intermediate
    // contact or uncommitted shot may escape, including on a failed batch.
    if (bProcessing || bFrozen || !IsCombatReady()) return;
    const auto& Key=Bindings.PlayerKey;
    if (Out.World!=FWorldAudioBinding{Key.Run,Bindings.bRevisit ? 2ull : 1ull,Key.RecoveryGeneration}) return;
    for (const auto& Member:Members) Out.Sources.Add(AudioSource(Member));
    Out.Events.Append(PendingAudio);
    DiscardPendingAudio();
    // Loops follow the current roster even when there were no new events.
    // A restored flight gets its live anchor without re-emitting the cast.
    for (const auto& Flight:Flights)
    {
        const auto& State=Flight->ReadFlight();
        if (State.bEnded) continue;
        Out.Loops.Add({{State.Entity,1,Flight->GetRootComponent(),EWorldAudioDomain::Projectile},
            TEXT("flight"),WorldAudioCueId(EWorldAudioCue::ProjectileFlight),1.f});
    }
}
