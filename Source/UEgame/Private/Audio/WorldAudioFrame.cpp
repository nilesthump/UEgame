#include "Audio/WorldAudioFrame.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Components/SceneComponent.h"

namespace
{
struct FCueSpec
{
    FName Id;
    bool bLoop;
};

const FCueSpec WorldCues[] = {
    {TEXT("SFX_FootstepForest"), false}, {TEXT("SFX_Jump"), false}, {TEXT("SFX_Land"), false},
    {TEXT("SFX_SwordSwing"), false}, {TEXT("SFX_Parry"), false}, {TEXT("SFX_Hit"), false},
    {TEXT("SFX_Defeat"), false}, {TEXT("SFX_Cast"), false}, {TEXT("SFX_ProjectileFlight"), true},
    {TEXT("SFX_WoodCut"), false}, {TEXT("SFX_TreeBreak"), false}, {TEXT("SFX_FallenImpact"), false},
    {TEXT("SFX_Fire"), true}, {TEXT("SFX_Rain"), true}, {TEXT("SFX_ForestBed"), true},
    {TEXT("SFX_TownBed"), true}
};
static_assert(UE_ARRAY_COUNT(WorldCues) == uint8(EWorldAudioCue::Count));

bool MatchesCue(FName Id, bool bLoop)
{
    for (const auto& Spec : WorldCues)
        if (Spec.Id == Id) return Spec.bLoop == bLoop;
    return false;
}
}

FName WorldAudioCueId(EWorldAudioCue Cue)
{
    return Cue < EWorldAudioCue::Count ? WorldCues[uint8(Cue)].Id : NAME_None;
}

bool IsWorldAudioLoop(EWorldAudioCue Cue)
{
    return Cue < EWorldAudioCue::Count && WorldCues[uint8(Cue)].bLoop;
}

bool UExperimentAudioWorldComponent::CommitFrame(const FWorldAudioFrame& Frame)
{
    if (!Config || Frame.World != Current || Frame.Serial <= FrameSerial || bFrozen) return false;
    FrameSerial = Frame.Serial;
    if (!Frame.bAudible) StopEffects();
    CommittedFrame.World = Current;
    CommittedFrame.Serial = FrameSerial;
    CommittedFrame.bAudible = Frame.bAudible;
    CommittedFrame.Sources.Reset();
    CommittedFrame.Events.Reset();
    CommittedFrame.Loops.Reset();

    // Explicit declarations take priority over late events from an older anchor.
    TSet<FWorldAudioSourceId> Live;
    const auto Declare = [&](const FWorldAudioSource& Source)
    {
        const auto Key = Source.Id();
        if (Live.Contains(Key) || !Source.Anchor.IsValid() || !Source.Anchor->IsRegistered() ||
            Source.Anchor->GetWorld() != GetWorld()) return;
        if (const auto* Old = Sources.Find(Key); Old && Source.BindingRevision > Old->Revision &&
            Key.Domain != EWorldAudioDomain::Projectile)
            RetireSource(Current, {Key.Entity, Old->Revision, Old->Anchor, Key.Domain});
        if (!RegisterSource(Current, Source)) return;
        Live.Add(Key);
        CommittedFrame.Sources.Add(Source);
    };
    for (const auto& Source : Frame.Sources) Declare(Source);
    for (const auto& Loop : Frame.Loops)
        if (MatchesCue(Loop.Cue, true)) Declare(Loop.Source);
    for (const auto& Event : Frame.Events)
        if (MatchesCue(Event.Cue, false)) Declare(Event.Source);

    // Forget expired projectile IDs even when the actor was already destroyed.
    // ReconcileLoops below will also stop every omitted or replaced loop.
    for (auto It = Sources.CreateIterator(); It; ++It)
    {
        if (Live.Contains(It.Key())) continue;
        if (It.Key().Domain == EWorldAudioDomain::Projectile)
        {
            RetiredProjectile = FMath::Max(RetiredProjectile, It.Key().Entity);
            It.RemoveCurrent();
        }
        else
        {
            It.Value().Anchor.Reset();
            It.Value().LastSerial.Reset();
        }
    }

    // Several domains can append to the same frame. Preserve both valid events
    // if a higher serial arrived first, while consuming duplicates only once.
    auto Ordered = Frame.Events;
    Ordered.StableSort([](const FWorldAudioEvent& A, const FWorldAudioEvent& B) {
        return A.Serial < B.Serial;
    });
    for (const auto& Event : Ordered)
        if (MatchesCue(Event.Cue, false) && ConsumeEvent(Event, Frame.bAudible))
            CommittedFrame.Events.Add(Event);
    if (!Frame.bAudible) return true;

    for (const auto& Loop : Frame.Loops)
    {
        if (!IsLiveSource(Loop.Source) || !MatchesCue(Loop.Cue, true) || Loop.Slot.IsNone() ||
            !FMath::IsFinite(Loop.Intensity) || Loop.Intensity <= 0.f) continue;
        if (!CommittedFrame.Loops.ContainsByPredicate([&](const FWorldAudioLoop& Existing) {
                return Existing.Source.Id() == Loop.Source.Id() && Existing.Slot == Loop.Slot;
            })) CommittedFrame.Loops.Add(Loop);
    }
    ReconcileLoops(Current, CommittedFrame.Loops);
    return true;
}
