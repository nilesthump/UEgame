#include "Persistence/ExperimentResultRecord.h"
#include "Persistence/ExperimentSnapshotCodec.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonWriter.h"

namespace
{
using namespace experiment;
using FWriter=TJsonWriter<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>;
using Moment=std::optional<ExperimentMoment>;

const TCHAR* MethodName(RescueMethod Method)
{
    switch (Method)
    {
    case RescueMethod::Sword: return TEXT("Sword");
    case RescueMethod::Magic: return TEXT("Magic");
    case RescueMethod::Mixed: return TEXT("Mixed");
    }
    return nullptr;
}
void OptionalText(FWriter& Json,const TCHAR* Name,const TCHAR* Value)
{
    if (Value) Json.WriteValue(Name,Value);
    else Json.WriteNull(Name);
}
void WriteDelivery(FWriter& Json,const TCHAR* Name,const std::optional<DeliveryRecord>& Record)
{
    if (!Record)
    {
        Json.WriteNull(Name);
        return;
    }
    const TCHAR* Mode=nullptr;
    const TCHAR* Health=nullptr;
    switch (Record->mode)
    {
    case media::DeliveryMode::VoiceAndText: Mode=TEXT("VoiceAndText"); Health=TEXT("VoiceCompleted"); break;
    case media::DeliveryMode::TextOnlyChosen: Mode=TEXT("TextOnlyChosen"); Health=TEXT("NotRequested"); break;
    case media::DeliveryMode::TextFallback: Mode=TEXT("TextFallback"); Health=TEXT("Fault"); break;
    }
    Json.WriteObjectStart(Name);
    Json.WriteValue(TEXT("DeliveryMode"),Mode);
    Json.WriteValue(TEXT("MediaPolicyVersion"),LexToString(Record->policyRevision));
    Json.WriteValue(TEXT("PlaybackGeneration"),LexToString(Record->playbackGeneration));
    Json.WriteValue(TEXT("RecoveryGeneration"),LexToString(Record->recoveryGeneration));
    Json.WriteValue(TEXT("AudioHealth"),Health);
    Json.WriteObjectEnd();
}
void Stage(FWriter& Json,const TCHAR* StatusField,const TCHAR* SecondsField,const TCHAR* Missing,
    const Moment& Start,const Moment& Finish,const Moment& TechnicalEnd)
{
    if (!Start)
    {
        Json.WriteValue(StatusField,Missing);
        Json.WriteNull(SecondsField);
        return;
    }
    const auto& End=Finish ? Finish : TechnicalEnd;
    Json.WriteValue(StatusField,Finish ? TEXT("Completed") : TEXT("Interrupted"));
    Json.WriteValue(SecondsField,End->realSeconds-Start->realSeconds);
}
void RelativeBoundary(FWriter& Json,const TCHAR* Name,const Moment& Boundary,const Moment& WorldStart)
{
    if (Boundary && WorldStart) Json.WriteValue(Name,Boundary->realSeconds-WorldStart->realSeconds);
    else Json.WriteNull(Name);
}
}

TArray<uint8> EncodeExperimentResultRecord(const FCheckpointEnvelope& Cut)
{
    const auto& S=Cut.Session.state;
    const auto& R=S.rescueResult;
    const auto& End=S.technicallyEndedAt;
    if (Cut.FormatVersion<3 || !Cut.CanRepresentSession() ||
        (S.crowdDelivery && !S.crowdDelivery->IsValid()) || (S.teacherDelivery && !S.teacherDelivery->IsValid())) return {};
    if (S.phase!=ExperimentPhase::Ended || !S.runId || !Cut.CommitId.IsValid() || !Cut.ResultId.IsValid() ||
        (!End && !R) || (R && R->succeeded && !R->method) ||
        (!End && R->succeeded && (!S.revisitStartedAt || !S.revisitCompletedAt))) return {};
    const TCHAR* Branch=R && R->method ? MethodName(*R->method) : nullptr;
    const TCHAR* Outcome=End ? nullptr : (R->succeeded ? Branch : (R->childDied ? TEXT("ChildDied") : TEXT("PlayerDied")));
    const Moment RescueClosed=R ? Moment(R->closedAt) : std::nullopt;
    const Moment FirstAttack=S.firstAttack ? Moment(S.firstAttack->occurredAt) : std::nullopt;
    const Moment TimeSkipStarted=R && R->succeeded ? RescueClosed : std::nullopt;
    const auto ValidStage=[&](const Moment& Start,const Moment& Finish)
    {
        if (!Start) return true;
        const auto& Bound=Finish ? Finish : End;
        return Bound && FMath::IsFinite(Bound->realSeconds) && FMath::IsFinite(Start->realSeconds) &&
            Bound->realSeconds>=Start->realSeconds;
    };
    if (!ValidStage(FirstAttack,RescueClosed) || !ValidStage(TimeSkipStarted,S.revisitStartedAt) ||
        !ValidStage(S.revisitStartedAt,S.revisitCompletedAt)) return {};
    const auto& Timing=Cut.RecoveryTiming;
    FString Text;
    const auto Json=TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
    Json->WriteObjectStart();
    Json->WriteValue(TEXT("SchemaVersion"),static_cast<int32>(Cut.FormatVersion));
    Json->WriteValue(TEXT("RunId"),LexToString(S.runId));
    Json->WriteValue(TEXT("ResultId"),Cut.ResultId.ToString(EGuidFormats::Digits));
    Json->WriteValue(TEXT("CommitId"),Cut.CommitId.ToString(EGuidFormats::Digits));
    Json->WriteValue(TEXT("Ending"),End ? TEXT("TechnicalAbort") : TEXT("Normal"));
    OptionalText(*Json,TEXT("Outcome"),Outcome);
    OptionalText(*Json,TEXT("GameplayOutcome"),End ? nullptr : (R->succeeded ? TEXT("Succeeded") : TEXT("Failed")));
    OptionalText(*Json,TEXT("FinalBranch"),End ? nullptr : (R->succeeded ? Branch : TEXT("Unrescued")));
    OptionalText(*Json,TEXT("RescueOutcome"),R ? (R->succeeded ? TEXT("Succeeded") : TEXT("Failed")) : nullptr);
    OptionalText(*Json,TEXT("LockedTeacherBranch"),Branch);
    Json->WriteValue(TEXT("SwordUsed"),S.swordUsed);
    Json->WriteValue(TEXT("MagicUsed"),S.magicUsed);
    if (R)
    {
        Json->WriteValue(TEXT("PlayerDied"),R->playerDied);
        Json->WriteValue(TEXT("ChildDied"),R->childDied);
    }
    else
    {
        Json->WriteNull(TEXT("PlayerDied"));
        Json->WriteNull(TEXT("ChildDied"));
    }
    Json->WriteArrayStart(TEXT("EndReasons"));
    if (End) Json->WriteValue(TEXT("TechnicalAbort"));
    else if (R->succeeded) Json->WriteValue(TEXT("RevisitCompleted"));
    else
    {
        if (R->playerDied) Json->WriteValue(TEXT("PlayerDied"));
        if (R->childDied) Json->WriteValue(TEXT("ChildDied"));
    }
    Json->WriteArrayEnd();
    Stage(*Json,TEXT("RescueStatus"),TEXT("RescueSeconds"),TEXT("NotStarted"),FirstAttack,RescueClosed,End);
    Stage(*Json,TEXT("TimeSkipStatus"),TEXT("TimeSkipSeconds"),TEXT("NotOccurred"),TimeSkipStarted,S.revisitStartedAt,End);
    Stage(*Json,TEXT("RevisitStatus"),TEXT("RevisitSeconds"),TEXT("NotOccurred"),S.revisitStartedAt,S.revisitCompletedAt,End);
    Json->WriteValue(TEXT("CrowdContentDelivered"),S.crowdContentDelivered);
    Json->WriteValue(TEXT("TeacherRecallDelivered"),S.teacherRecallDelivered);
    if (Cut.FormatVersion>=4)
    {
        WriteDelivery(*Json,TEXT("CrowdDelivery"),S.crowdDelivery);
        WriteDelivery(*Json,TEXT("TeacherDelivery"),S.teacherDelivery);
    }
    Json->WriteObjectStart(TEXT("SecondsFromWorldStart"));
    RelativeBoundary(*Json,TEXT("ThreatDiscovered"),S.discovery ? Moment(S.discovery->occurredAt) : std::nullopt,S.worldStartedAt);
    RelativeBoundary(*Json,TEXT("FirstAttack"),FirstAttack,S.worldStartedAt);
    RelativeBoundary(*Json,TEXT("RescueClosed"),RescueClosed,S.worldStartedAt);
    RelativeBoundary(*Json,TEXT("RevisitStarted"),S.revisitStartedAt,S.worldStartedAt);
    RelativeBoundary(*Json,TEXT("AttemptEnded"),End ? End : (S.revisitCompletedAt ? S.revisitCompletedAt : RescueClosed),S.worldStartedAt);
    Json->WriteObjectEnd();
    Json->WriteValue(TEXT("RecoveryUsed"),Timing.recoveries!=0);
    Json->WriteValue(TEXT("RecoveryCount"),LexToString(Timing.recoveries));
    if (Cut.LatestRecoverySource.IsValid()) Json->WriteValue(TEXT("RecoverySource"),Cut.LatestRecoverySource.ToString(EGuidFormats::Digits));
    else Json->WriteNull(TEXT("RecoverySource"));
    Json->WriteValue(TEXT("KnownDiscardedSeconds"),Timing.knownDiscardedSeconds);
    Json->WriteValue(TEXT("KnownRecoverySeconds"),Timing.knownRecoverySeconds);
    Json->WriteValue(TEXT("TimingPolicy"),TEXT("EffectiveBranch"));
    Json->WriteValue(TEXT("TimingCompleteness"),Timing.missingInterval ? TEXT("Incomplete") : TEXT("Complete"));
    Json->WriteValue(TEXT("SpatialRevision"),LexToString(Cut.SpatialRevision));
    Json->WriteArrayStart(TEXT("DomainVersions"));
    for (const auto& Section:Cut.Domains)
    {
        const auto& V=Section.Version;
        Json->WriteObjectStart();
        Json->WriteValue(TEXT("Domain"),static_cast<int32>(V.domain));
        Json->WriteValue(TEXT("Schema"),LexToString(V.schemaRevision));
        Json->WriteValue(TEXT("Config"),LexToString(V.configRevision));
        Json->WriteValue(TEXT("State"),LexToString(V.stateRevision));
        Json->WriteObjectEnd();
    }
    Json->WriteArrayEnd();
    Json->WriteObjectEnd();
    if (!Json->Close()) return {};
    Text.AppendChar(TEXT('\n'));
    const FTCHARToUTF8 Utf8(*Text);
    return TArray<uint8>(reinterpret_cast<const uint8*>(Utf8.Get()),Utf8.Length());
}
