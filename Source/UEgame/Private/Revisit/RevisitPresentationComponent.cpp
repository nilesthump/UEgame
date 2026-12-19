#include "Revisit/RevisitPresentationComponent.h"
#include "Revisit/RevisitConfig.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Audio/RevisitVoiceComponent.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

using namespace experiment::media;

URevisitPresentationComponent::URevisitPresentationComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
}

bool URevisitPresentationComponent::BeginCover(uint64 Token, uint64 Generation)
{
    if (!Token || !Generation || FreezeToken || !GetWorld()) return false;
    if (Cover && SkipToken == Token && TransitionGeneration == Generation) return !bRevealing;
    const auto Target = FRevisitViewport::Capture(GetWorld());
    auto* Player = GetWorld()->GetFirstPlayerController();
    if (!Target.Viewport || !Player || !Player->IsLocalController()) return false;
    const bool bRebuilding = Cover != nullptr;
    CancelPresentation();
    Cover = CreateWidget<UTimeSkipWidget>(Player);
    if (!Cover) return false;
    TransitionView = Target;
    SkipToken = Token;
    TransitionGeneration = Generation;
    Fade = bRebuilding ? 1.f : 0.f;
    Cover->SetFade(Fade);
    Cover->AddToViewport(100000);
    SetComponentTickEnabled(true);
    return true;
}

bool URevisitPresentationComponent::IsCovered(uint64 Token, uint64 Generation) const
{
    return Cover && !bRevealing && SkipToken == Token && TransitionGeneration == Generation &&
        TransitionView == FRevisitViewport::Capture(GetWorld()) && Cover->HasPainted(1.f);
}

bool URevisitPresentationComponent::BeginReveal(uint64 Token, uint64 Generation)
{
    if (bRevealing) return Cover && SkipToken == Token && TransitionGeneration == Generation;
    if (!IsCovered(Token,Generation) || FreezeToken) return false;
    bRevealing = true;
    CoveredSince = MediaSeconds();
    return true;
}

bool URevisitPresentationComponent::IsRevealed(uint64 Token, uint64 Generation) const
{
    return Cover && bRevealing && SkipToken == Token && TransitionGeneration == Generation &&
        TransitionView == FRevisitViewport::Capture(GetWorld()) && Cover->HasPainted(0.f);
}

void URevisitPresentationComponent::TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Tick)
{
    Super::TickComponent(Delta, Type, Tick);
    if (!Cover || FreezeToken) return;
    const auto Target = FRevisitViewport::Capture(GetWorld());
    if (!Target.Viewport || TransitionView != Target)
    {
        // A replaced viewport cannot inherit reveal authority from the old window.
        bRevealing = false;
        Fade = 1.f;
        if (Target.Viewport) TransitionView = Target;
    }
    else if (!bRevealing) Fade = FMath::Min(1.f, Fade + Delta*2.5f);
    else if (MediaSeconds()-CoveredSince >= .9) Fade = FMath::Max(0.f, Fade - Delta*2.f);
    Cover->SetFade(Fade);
}

bool URevisitPresentationComponent::ValidateLayout(const URevisitConfig& Config, experiment::RescueMethod Branch) const
{
    const auto Target = FRevisitViewport::Capture(GetWorld());
    using Slot = experiment::RevisitSlot;
    for (const auto Role : {Slot::Teacher,Slot::Crowd,Slot::Nudge})
    {
        const auto* Line = Config.Resolve(Branch,Role);
        if (!Line || !URevisitDialogueWidget::CanFit(*Line,Target,false)) return false;
    }
    return true;
}

uint64 URevisitPresentationComponent::CaptureViewportGeneration()
{
    const auto Next = FRevisitViewport::Capture(GetWorld());
    if (Next != View)
    {
        ++ViewportGeneration;
        View = Next;
    }
    return View.Viewport && !Cover ? ViewportGeneration : 0;
}

URevisitDialogueWidget* URevisitPresentationComponent::ShowLine(const FRevisitLine& Line, bool bCard)
{
    auto* Player = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!Player || !Player->IsLocalController() || Cover || Subtitle || Display || FreezeToken ||
        !URevisitDialogueWidget::CanFit(Line,View,bCard)) return nullptr;
    auto* Widget = CreateWidget<URevisitDialogueWidget>(Player);
    if (Widget)
    {
        Widget->SetLine(Line,bCard);
        Widget->AddToViewport(5000);
    }
    return Widget;
}

#if WITH_DEV_AUTOMATION_TESTS
bool URevisitPresentationComponent::ShowDisplayForInspection(const FRevisitLine& Line)
{
    if (!CaptureViewportGeneration() || HasSegment() || Display) return false;
    Display = ShowLine(Line,true);
    return Display != nullptr;
}

bool URevisitPresentationComponent::IsDisplayPainted() const
{
    return Display && !Subtitle && Display->HasPainted();
}
#endif

bool URevisitPresentationComponent::PresentSegment(MediaJob& Job, const FRevisitLine& Line,
    const UExperimentAudioConfig* AudioConfig)
{
    const auto& Playback = Job.key;
    if (Key || Display || Job.voice || !Playback.viewportGeneration ||
        Playback.viewportGeneration != CaptureViewportGeneration() || Playback.contentRevision != Line.Revision ||
        Line.Id != UTF8_TO_TCHAR(Playback.segmentId.c_str()) || Line.Scene != UTF8_TO_TCHAR(Playback.contentId.c_str()) ||
        Job.minimumReadSeconds != Line.MinimumSeconds) return false;
    Subtitle = ShowLine(Line,false);
    if (!Subtitle) return false;
    Key = Playback;
    OfferedAt = MediaSeconds();
    if (Job.mode == DeliveryMode::VoiceAndText)
    {
        auto* Director = Cast<AExperimentWorldDirector>(GetOwner());
        Speaker = Director ? Director->GetVoiceComponent() : nullptr;
        auto* WorldAudio = Director ? Director->GetWorldAudio() : nullptr;
        if (Speaker.IsValid() && WorldAudio && AudioConfig && Line.Status == TEXT("final"))
        {
            Job.voice = Speaker->PrepareVoice(Playback,*AudioConfig,Line.TextDigest,WorldAudio->GetCheckpointBindingSerial());
            if (Job.voice)
            {
                Notices = VoiceNoticeCursor{*Job.voice,0};
                Voice = VoiceEvidence{*Job.voice,{},{},false,{}};
                const auto* Binding = AudioConfig->ResolveVoice(FName(*Line.Id),Line.Revision,Line.TextDigest);
                Job.minimumVoiceSeconds = Binding ? Binding->ValidatedDuration : 0.;
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("B10 subtitle begin %s generation=%llu mode=%d"),
        *Line.Id, uint64(Playback.playbackGeneration), int32(Job.mode));
    return true;
}

double URevisitPresentationComponent::MediaSeconds() const
{
    return (FreezeToken ? FrozenAt : FPlatformTime::Seconds()) - FrozenDuration;
}

void URevisitPresentationComponent::DrainVoice()
{
    // A verified end may precede the read deadline. An empty queue before that
    // end is trustworthy only while both the mix and the precise voice still exist.
    if (!Voice || Voice->fault || Voice->endedAt) return;
    const auto* Director = Cast<AExperimentWorldDirector>(GetOwner());
    const auto* WorldAudio = Director ? Director->GetWorldAudio() : nullptr;
    const auto& Instance = Voice->instance;
    const auto& Playback = Instance.playback;
    if (!WorldAudio || WorldAudio->GetCheckpointBindingSerial() != Instance.deviceBindingRevision ||
        WorldAudio->GetCheckpointBinding() != FWorldAudioBinding{Playback.runId,Playback.environmentEpoch,Playback.recoveryGeneration} ||
        !Speaker.IsValid() || !Speaker->OwnsVoiceInstance(Instance))
    {
        Voice->fault = true;
        return;
    }
    for (const auto& Event : Speaker->CaptureVoiceStatus(Instance))
    {
        if (!ConsumeVoiceNotice(Notices,Event)) continue;
        const double At = Event.observedRealSeconds - FrozenDuration;
        if (Event.kind == VoiceNoticeKind::PlayingObserved) Voice->firstPlayingAt = At;
        else if (Event.kind == VoiceNoticeKind::EndCandidate) Voice->endedAt = At;
        else
        {
            Voice->fault = true;
            UE_LOG(LogTemp, Display, TEXT("B10 voice fault: %s"), UTF8_TO_TCHAR(Event.reason.c_str()));
        }
    }
    if (!Voice->endedAt && !Speaker->OwnsVoiceInstance(Instance)) Voice->fault = true;
}

std::optional<FRevisitPresentationSample> URevisitPresentationComponent::CapturePresentationSample()
{
    using namespace experiment;
    if (!Subtitle || !Key || FreezeToken) return {};
    const auto Invalid = [&]()
    {
        return FRevisitPresentationSample{{*Key,Read.serial,Read.began,MediaSeconds(),false,Read.interval},Voice,{}};
    };
    if (CaptureViewportGeneration() != Key->viewportGeneration) return Invalid();
    if (!Subtitle->HasPainted())
    {
        if (!Read.serial && MediaSeconds()-OfferedAt < RevisitMaximumPaintAge) return {};
        return Invalid();
    }
    const auto& Paint = Subtitle->GetFrame();
    if (Read.serial == Paint.Serial) return {};
    const double At = Paint.DrawnAt-FrozenDuration;
    if (At < OfferedAt) return {};
    const auto Next = RevisitRules::AdvanceRead(Read,{Paint.Serial,ViewportGeneration,At,true},RevisitMaximumPaintAge);
    if (!Next || (Read.serial && Read.interval != Next->interval)) return Invalid();
    Read = *Next;
    Read.interval += PriorReadInterval;
    PriorReadInterval = 0;
    if (LastFrozenPaint && Voice && Voice->beforeSave)
    {
        // Only adjacent draws can bridge the resumed voice across the verified pause.
        // This prefix supplies no credit toward the new subtitle read duration.
        if (Paint.Serial != LastFrozenPaint+1 || At-OfferedAt > RevisitMaximumPaintAge) return Invalid();
        Voice->beforeSave->coveredUntil = At;
        Voice->beforeSave->readInterval = Read.interval;
        LastFrozenPaint = 0;
    }
    if (Voice && !bStarted)
    {
        bStarted = true;
        if (!Speaker.IsValid() || !Speaker->StartPreparedVoice(Voice->instance)) Voice->fault = true;
    }
    DrainVoice();
    // A newly observed end may postdate the last paint. Await the frame which covers it.
    if (Voice && !Voice->fault && Voice->endedAt && *Voice->endedAt > At) return {};
    return FRevisitPresentationSample{{*Key,Read.serial,Read.began,At,true,Read.interval},Voice,*Subtitle->LastMoment()};
}

experiment::checkpoint::StepResult URevisitPresentationComponent::FreezeForSave(uint64 Token)
{
    using Step = experiment::checkpoint::StepResult;
    if (!Token || (FreezeToken && FreezeToken != Token)) return Step::Fault;
    if (FreezeToken) return Step::Done;
    DrainVoice();
    if (Speaker.IsValid() && Voice && !Voice->endedAt && Speaker->OwnsVoiceInstance(Voice->instance))
    {
        // B11's pause barrier is idempotent for the same token. Drain any notice it
        // produced here: the later audio domain cannot drain the narrative queue.
        const auto State = Speaker->FreezeForCheckpoint(Token);
        DrainVoice();
        if (State != Step::Done) return State;
    }
    FrozenAt = FPlatformTime::Seconds();
    FreezeToken = Token;
    if (Voice && Voice->firstPlayingAt && !Voice->fault)
    {
        if (Subtitle && Subtitle->HasPainted() && Read.serial)
        {
            const auto Start = Voice->beforeSave ? Voice->beforeSave->coveredFrom : Read.began;
            Voice->beforeSave = ResumedVoiceCoverage{Voice->instance,Read.interval+1,Start,MediaSeconds()};
        }
        else Voice->fault = true;
    }
    return Step::Done;
}

void URevisitPresentationComponent::ReleaseSave(uint64 Token)
{
    if (!Token || (FreezeToken && FreezeToken != Token)) return;
    if (Speaker.IsValid()) Speaker->ReleaseCheckpointFreeze(Token);
    if (!FreezeToken) return;
    FrozenDuration += FPlatformTime::Seconds()-FrozenAt;
    FreezeToken = 0;
    if (Voice && Voice->beforeSave && !Voice->fault)
    {
        if (Subtitle && Subtitle->HasPainted()) LastFrozenPaint = Subtitle->GetFrame().Serial;
        else Voice->fault = true;
    }
    // Only the voice prefix can survive an ordinary save. Subtitle time starts afresh.
    PriorReadInterval = Read.interval;
    Read = {};
    OfferedAt = MediaSeconds();
}

void URevisitPresentationComponent::CancelSegment()
{
    Key.reset();
    Notices.reset();
    LastFrozenPaint = PriorReadInterval = 0;
    Read = {};
    bStarted = false;
    if (Voice && Speaker.IsValid()) Speaker->CancelVoice(Voice->instance);
    Voice.reset();
    Speaker.Reset();
    if (Subtitle) Subtitle->RemoveFromParent();
    Subtitle = nullptr;
    if (Display) Display->RemoveFromParent();
    Display = nullptr;
}

void URevisitPresentationComponent::CancelPresentation()
{
    CancelSegment();
    if (Cover) Cover->RemoveFromParent();
    Cover = nullptr;
    SkipToken = TransitionGeneration = 0;
    bRevealing = false;
    Fade = 0.f;
    SetComponentTickEnabled(false);
}

void URevisitPresentationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    CancelPresentation();
    Super::EndPlay(Reason);
}
