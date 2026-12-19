#include "Revisit/RevisitNarrativeComponent.h"
#include "Revisit/RevisitConfig.h"
#include "Revisit/RevisitDataMapper.h"
#include "Revisit/RevisitLayoutComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "Audio/ExperimentAudioConfig.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

namespace
{
constexpr uint64 RevisitMediaPolicy = 1;
}

bool URevisitNarrativeComponent::BindRevisit(URevisitLayoutComponent& Prepared,
    URevisitPresentationComponent& Presenter, UExperimentAudioConfig* Config, FDelivery OnDelivered)
{
    auto* Director = Cast<AExperimentWorldDirector>(GetOwner());
    auto* Instance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    auto* Session = Instance ? Instance->GetSubsystem<UExperimentSubsystem>() : nullptr;
    const auto* Scene = Prepared.CapturePreparedLayout();
    if (!Director || !Session || !Scene || !OnDelivered || &Prepared == Layout.Get() ||
        Prepared.GetOwner() != Director || Presenter.GetOwner() != Director) return false;
    const auto View = Session->View();
    if (!View || View->phase != experiment::ExperimentPhase::Revisit ||
        View->runId != Scene->Job.Run || View->recoveryGeneration != Scene->Job.Recovery ||
        Session->LockedRescueMethod(Director,Scene->Job.Run) != Scene->Job.Branch ||
        !Presenter.ValidateLayout(*Prepared.GetContent(),Scene->Job.Branch)) return false;
    ResetNarrative();
    Presenter.CancelPresentation();
    Host = Session;
    Layout = &Prepared;
    Presentation = &Presenter;
    BoundRun = Scene->Job.Run;
    BoundEpoch = Scene->Job.Epoch;
    BoundRecovery = Scene->Job.Recovery;
    BoundRevision = Scene->Job.Revision;
    Audio = Config;
    Delivered = MoveTemp(OnDelivered);
    Checkpoint.OnNarrativeBound();
    return true;
}

bool URevisitNarrativeComponent::BeginLine(const experiment::RevisitSample& World, experiment::RevisitSlot Slot,
    experiment::media::DeliveryMode Mode)
{
    using namespace experiment;
    if (Active || LastGeneration == MAX_uint64) return false;
    const auto* Line = Layout->GetContent()->Resolve(World.branch,Slot);
    const auto Tag = RevisitRules::Describe(World.branch,Slot);
    if (!Line || !Tag) return false;
    const auto& Actor = Slot == RevisitSlot::Crowd ? World.crowd : World.teacher;
    const media::RevisitPlaybackKey Key{World.run,World.epoch,World.recovery,Actor.entity,Actor.revision,
        World.pawn,World.viewport,std::string(Tag->scene),std::string(Tag->segment),Line->Revision,++LastGeneration};
    RevisitSegment Next{Slot,Line->Revision,{Key,Tag->keyContent,Mode,RevisitMediaPolicy,Line->MinimumSeconds,{},0.}};
    if (RevisitRules::EvaluateInterruption(World,Layout->GetContent()->Ranges(),Next) ||
        !Presentation->PresentSegment(Next.media,*Line,Audio)) return false;
    Active = MoveTemp(Next);
    return true;
}

void URevisitNarrativeComponent::AcceptReceipt(const experiment::RevisitSample& World,
    const FRevisitPresentationSample& Sample)
{
    using namespace experiment;
    using Mode = media::DeliveryMode;
    if (!Active) return;
    const auto Receipt = media::EvaluatePresentation(Active->media,Sample.Text,Sample.Voice);
    const auto Decision = RevisitRules::EvaluateDelivery(World,Layout->GetContent()->Ranges(),
        *Active,RevisitMediaPolicy,Receipt,Sample.Text,Sample.Voice);
    if (Decision == RevisitDecision::Wait) return;
    if (Decision == RevisitDecision::Complete)
    {
        std::optional<media::MediaJob> Closing{MoveTemp(Active->media)};
        Active.reset();
        auto Sealed = media::SealPresentedJob(Closing,Receipt,true,Sample.Text,Sample.Voice);
        Presentation->CancelSegment();
        if (Sealed && Sealed->keyContent && Delivered)
        {
            // Dispatch can synchronously end the run and unbind this component.
            const FDelivery Callback = Delivered;
            Callback(*Sealed,Sample.Occurred);
        }
        return;
    }
    const auto Slot = Active->slot;
    CancelCurrent();
    if (Decision == RevisitDecision::RestartAsTextFallback) BeginLine(World,Slot,Mode::TextFallback);
    else if (Decision == RevisitDecision::RestartAsTextOnly) BeginLine(World,Slot,Mode::TextOnlyChosen);
    else if (Decision == RevisitDecision::RestartWithVoice) BeginLine(World,Slot,Mode::VoiceAndText);
    else if (Decision == RevisitDecision::ContentFault)
        UE_LOG(LogTemp,Error,TEXT("B10 invalid content or timing policy"));
}

void URevisitNarrativeComponent::AdvanceNarrative()
{
    using namespace experiment;
    using Mode = media::DeliveryMode;
    if (bAdvancing || Checkpoint.IsFrozen()) return;
    TGuardValue<bool> Guard(bAdvancing,true);
    auto* Director = Cast<AExperimentWorldDirector>(GetOwner());
    const auto* Scene = Layout.IsValid() ? Layout->CapturePreparedLayout() : nullptr;
    if (!Director || !Scene || !Host.IsValid() || !Presentation.IsValid() || Scene->Job.Run != BoundRun ||
        Scene->Job.Recovery != BoundRecovery || Scene->Job.Epoch != BoundEpoch || Scene->Job.Revision != BoundRevision)
    {
        ResetNarrative();
        return;
    }
    const auto World = FRevisitDataMapper::Capture(*Host.Get(),*Director,*Scene,*Presentation.Get());
    const auto Ranges = Layout->GetContent()->Ranges();
    // World and input losses win over any Finish notification from the previous draw.
    if (Active && RevisitRules::EvaluateInterruption(World,Ranges,*Active)) CancelCurrent();
    const auto Opportunity = RevisitRules::EvaluateNudge(World,Ranges,Cursor,!Active);
    Cursor = Opportunity.next;
    const auto Candidate = RevisitRules::SelectNext(World,Ranges,Opportunity,
        Active ? std::optional<RevisitSlot>(Active->slot) : std::nullopt);
    if (Candidate)
    {
        CancelCurrent();
        BeginLine(World,*Candidate,World.voiceMuted ? Mode::TextOnlyChosen : Mode::VoiceAndText);
        return;
    }
    if (!Active) return;
    const auto ModeNow = Active->media.mode;
    if (World.voiceMuted != (ModeNow == Mode::TextOnlyChosen))
    {
        const auto Slot = Active->slot;
        CancelCurrent();
        BeginLine(World,Slot,World.voiceMuted ? Mode::TextOnlyChosen : Mode::VoiceAndText);
        return;
    }
    if (const auto Sample = Presentation->CapturePresentationSample()) AcceptReceipt(World,*Sample);
}

void URevisitNarrativeComponent::CancelCurrent()
{
    Active.reset();
    if (Presentation.IsValid()) Presentation->CancelSegment();
}

void URevisitNarrativeComponent::ResetNarrative()
{
    CancelCurrent();
    Delivered = {};
    Host.Reset();
    Layout.Reset();
    Presentation.Reset();
    Audio = nullptr;
    BoundRun = BoundEpoch = BoundRecovery = BoundRevision = 0;
    Cursor = {};
}

void URevisitNarrativeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ResetNarrative();
    Super::EndPlay(Reason);
}
