#include "World/Trees/PreparedTreeTransaction.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeMotionComponent.h"
#include "Components/SceneComponent.h"
#include <algorithm>

namespace
{
constexpr int32 MaxTreeSounds=64;
}

void FPreparedTreeTransaction::StageAudio(const FSource& Source,const FTreeMotionSample& Path,
    const experiment::TreeCutPlan& Plan)
{
    using Decision=experiment::TreeCutDecision;
    const bool bSplit=Plan.decision==Decision::Severed;
    if (Sounds.Num()>=MaxTreeSounds) return;
    if (Input.Cut && (bSplit || Plan.decision==Decision::Carved))
    {
        const auto& Wood=Source.Tree->CaptureMaterial().Wood;
        FVector Blade,Axis;
        FMath::SegmentDistToSegmentSafe(Input.SwordEnd.A,Input.SwordEnd.B,
            Path.End.TransformPosition(FVector(0,0,Wood.base*100)),
            Path.End.TransformPosition(FVector(0,0,Wood.top*100)),Blade,Axis);
        // The blade ledger survives substeps and checkpoint restoration. Sibling
        // sections of a log can also be cut together before that ledger publishes.
        const auto& Prior=Input.Cut->Entries;
        if (std::none_of(Prior.begin(),Prior.end(),[&](const auto& Entry){return Entry.Lineage==Wood.lineage;}) &&
            !Sounds.ContainsByPredicate([&](const FSound& Sound){return Sound.Lineage==Wood.lineage;}))
            Sounds.Add({EWorldAudioCue::WoodCut,Axis,Wood.lineage});
        if (bSplit && Sounds.Num()<MaxTreeSounds) Sounds.Add({EWorldAudioCue::TreeBreak,Axis});
    }
    if (!bSplit && Path.Next.Mode==ETreeMotion::Settled &&
        Source.Tree->Motion()->CaptureMotion().Mode==ETreeMotion::Drop && Sounds.Num()<MaxTreeSounds)
        Sounds.Add({EWorldAudioCue::FallenImpact,Path.SupportPointCm});
}

FWorldAudioSource UTreeWorldComponent::AudioSource() const
{
    // The owner outlives individual sections and their replaceable collision bodies.
    return {RunId,AudioBindingRevision,GetOwner()->GetRootComponent(),EWorldAudioDomain::Trees};
}

void UTreeWorldComponent::CollectCommittedAudio(const FPreparedTreeTransaction& Transaction)
{
    if (Transaction.Sounds.IsEmpty()) return;
    const auto Source=AudioSource();
    for (const auto& Sound:Transaction.Sounds)
    {
        if (PendingAudio.Num()>=MaxTreeSounds || AudioSerial==MAX_uint64) break;
        PendingAudio.Add({Source,++AudioSerial,WorldAudioCueId(Sound.Cue),Sound.Position});
    }
}

void UTreeWorldComponent::AppendAudioFrame(FWorldAudioFrame& Out)
{
    if (!IsForestReady() || bFrozen || !DriverEpoch ||
        Out.World!=FWorldAudioBinding{RunId,DriverEpoch,RecoveryId}) return;
    Out.Sources.Add(AudioSource());
    Out.Events.Append(PendingAudio);
    PendingAudio.Reset();
}

void UTreeWorldComponent::DiscardPendingAudio()
{
    PendingAudio.Reset();
    if (AudioBindingRevision!=MAX_uint64) ++AudioBindingRevision;
}
