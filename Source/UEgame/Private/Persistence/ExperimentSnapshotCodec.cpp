#include "Persistence/ExperimentSnapshotCodec.h"
#include "Persistence/ExperimentCheckpointStore.h"
#include "Persistence/ExperimentResultRecord.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include <algorithm>

namespace
{
using namespace experiment;
using namespace experiment::checkpoint;
constexpr uint32 Magic = 0x50435845; // EXCP, fixed little-endian format.
constexpr uint32 CurrentFormat = FCheckpointEnvelope::CurrentFormat;
constexpr int32 MaxBytes = 256 * 1024 * 1024;
constexpr uint32 MaxItems = 65536;

void Flag(FArchive& Ar, bool& Value)
{
    uint8 Raw = Value ? 1 : 0;
    Ar << Raw;
    if (Raw > 1) Ar.SetError();
    if (Ar.IsLoading()) Value = Raw == 1;
}
template<typename Enum>
void Tag(FArchive& Ar, Enum& Value, Enum Last)
{
    uint8 Raw = static_cast<uint8>(Value);
    Ar << Raw;
    if (Raw > static_cast<uint8>(Last)) Ar.SetError();
    if (Ar.IsLoading()) Value = static_cast<Enum>(Raw);
}
template<typename T, typename Transfer>
void Optional(FArchive& Ar, std::optional<T>& Value, Transfer Item)
{
    bool Set = Value.has_value();
    Flag(Ar, Set);
    if (Set && !Ar.IsError())
    {
        if (Ar.IsLoading()) Value.emplace();
        Item(Ar, *Value);
    }
    else if (Ar.IsLoading()) Value.reset();
}
void Number(FArchive& Ar, double& Value)
{
    Ar << Value;
    if (!FMath::IsFinite(Value) || Value < 0.) Ar.SetError();
}
void Moment(FArchive& Ar, ExperimentMoment& M) { Number(Ar, M.engineWorldSeconds); Number(Ar, M.realSeconds); }
void Context(FArchive& Ar, FactContext& V) { Ar << V.runId << V.sequence; Moment(Ar, V.occurredAt); Ar << V.recoveryGeneration; }
void Used(FArchive& Ar, ActionUsedFact& V) { Context(Ar,V.context); Ar << V.actionId; Tag(Ar,V.kind,ActionKind::Magic); }
void Delivery(FArchive& Ar, DeliveryRecord& V)
{
    Tag(Ar,V.mode,media::DeliveryMode::TextFallback);
    Ar << V.policyRevision << V.playbackGeneration << V.recoveryGeneration;
}
void Rescue(FArchive& Ar, RescueResult& V)
{
    Flag(Ar,V.succeeded); Flag(Ar,V.playerDied); Flag(Ar,V.childDied);
    Optional(Ar,V.method,[](FArchive& A, RescueMethod& M) { Tag(A,M,RescueMethod::Mixed); });
    Moment(Ar,V.closedAt); Optional(Ar,V.elapsedRealSeconds,Number);
}
bool Count(FArchive& Ar, uint32& N, uint32 Limit, uint32 MinimumWidth)
{
    Ar << N;
    if (Ar.IsError() || N > Limit || (Ar.IsLoading() && uint64(N) * MinimumWidth > uint64(Ar.TotalSize()-Ar.Tell())))
        Ar.SetError();
    return !Ar.IsError();
}
void IdSet(FArchive& Ar, std::unordered_set<uint64>& Set)
{
    uint32 N = static_cast<uint32>(Set.size());
    if (!Count(Ar,N,MaxItems,8)) return;
    if (Ar.IsSaving())
    {
        std::vector<uint64> Sorted(Set.begin(),Set.end());
        std::sort(Sorted.begin(), Sorted.end());
        for (auto Id : Sorted) Ar << Id;
    }
    else
    {
        uint64 Previous = 0;
        for (uint32 I=0; I<N; ++I)
        {
            uint64 Id = 0; Ar << Id;
            if (Id <= Previous) { Ar.SetError(); return; }
            Previous = Id; Set.insert(Id);
        }
    }
}
void Session(FArchive& Ar, ExperimentSessionCheckpoint& V,uint32 Version)
{
    Ar << V.source.run << V.source.generation << V.source.capture;
    auto& S = V.state;
    Ar << S.runId;
    Tag(Ar,S.phase,ExperimentPhase::Revisit);
    Optional(Ar,S.worldStartedAt,Moment); Optional(Ar,S.discovery,Context); Optional(Ar,S.firstAttack,Context);
    Optional(Ar,S.revisitStartedAt,Moment); Flag(Ar,S.crowdContentDelivered); Flag(Ar,S.teacherRecallDelivered);
    Optional(Ar,S.revisitCompletedAt,Moment); Flag(Ar,S.aftermathObserved); Optional(Ar,S.rescueResult,Rescue);
    Flag(Ar,S.swordUsed); Flag(Ar,S.magicUsed);
    IdSet(Ar,V.acceptedSequences); IdSet(Ar,V.directedActions);
    uint32 N = static_cast<uint32>(V.usedActions.size());
    if (!Count(Ar,N,MaxItems,49)) return;
    if (Ar.IsLoading()) V.usedActions.resize(N);
    for (auto& Action : V.usedActions) Used(Ar, Action);
    Ar << V.lastSettledBatch << V.latestFactSequence;
    Optional(Ar,V.latestFactMoment,Moment);
    Ar << V.lastPlaybackGeneration << V.nextRequestId;
    if (Version >= 2) Optional(Ar,S.technicallyEndedAt,Moment);
    if (Version >= 4)
    {
        Optional(Ar,S.crowdDelivery,Delivery);
        Optional(Ar,S.teacherDelivery,Delivery);
    }
}
void Bytes(FArchive& Ar, TArray<uint8>& Data, uint32 Limit)
{
    uint32 N = Data.Num();
    if (!Count(Ar,N,Limit,1)) return;
    if (Ar.IsLoading()) Data.SetNumUninitialized(N);
    if (N) Ar.Serialize(Data.GetData(),N);
}
void String(FArchive& Ar, FString& Text)
{
    TArray<uint8> Data;
    if (Ar.IsSaving())
    {
        const FTCHARToUTF8 Utf8(*Text,Text.Len());
        Data.Append(reinterpret_cast<const uint8*>(Utf8.Get()),Utf8.Length());
    }
    Bytes(Ar,Data,4096);
    if (Ar.IsLoading() && !Ar.IsError())
    {
        if (Data.IsEmpty() || Data.Contains(0)) { Ar.SetError(); return; }
        const FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Data.GetData()),Data.Num());
        Text = FString(Converted.Length(),Converted.Get());
        const FTCHARToUTF8 RoundTrip(*Text,Text.Len());
        if (RoundTrip.Length() != Data.Num() || FMemory::Memcmp(RoundTrip.Get(),Data.GetData(),Data.Num())) Ar.SetError();
    }
}
void Transfer(FArchive& Ar, FCheckpointEnvelope& V)
{
    uint32 M = Magic, Version = V.FormatVersion;
    Ar << M << Version;
    if (M != Magic || Version == 0 || Version > CurrentFormat) { Ar.SetError(); return; }
    if (Ar.IsLoading()) V.FormatVersion = Version;
    Ar << V.CommitId;
    Session(Ar,V.Session,Version);
    auto& B = V.Barrier;
    Ar << B.run << B.recoveryGeneration << B.captureId << B.freezeToken << B.stableBatch;
    Number(Ar,B.logicalWorldSeconds);
    Ar << V.SpatialRevision;
    Moment(Ar,V.BranchClock);
    Ar << V.RecoveryTiming.recoveries;
    Number(Ar,V.RecoveryTiming.knownDiscardedSeconds);
    Number(Ar,V.RecoveryTiming.knownRecoverySeconds); Flag(Ar,V.RecoveryTiming.missingInterval);
    if (Version >= 2) Ar << V.LatestRecoverySource;
    uint32 N = V.Entities.Num();
    if (!Count(Ar,N,MaxItems,18)) return;
    if (Ar.IsLoading()) V.Entities.SetNum(N);
    for (auto& E : V.Entities)
    {
        Ar << E.entity << E.generation; Tag(Ar,E.state,EntityState::Retired); Flag(Ar,E.initialEntity);
    }
    N = V.Domains.Num();
    if (!Count(Ar,N,9,29)) return;
    if (Ar.IsLoading()) V.Domains.SetNum(N);
    for (auto& D : V.Domains)
    {
        Tag(Ar,D.Version.domain,Domain::Audio);
        Ar << D.Version.schemaRevision << D.Version.configRevision << D.Version.stateRevision;
        Bytes(Ar,D.Data,MaxBytes);
    }
    N = V.Diagnostics.Num();
    if (!Count(Ar,N,128,5)) return;
    if (Ar.IsLoading()) V.Diagnostics.SetNum(N);
    for (auto& Diag : V.Diagnostics) String(Ar,Diag);
    Ar << V.ResultId;
    Bytes(Ar,V.CommittedResultLine,16384);
}
FString OptionalSeconds(const std::optional<double>& V) { return V ? FString::Printf(TEXT("%.17g"),*V) : TEXT("null"); }
TArray<uint8> ResultLine(const FCheckpointEnvelope& V)
{
    if (!V.CanRepresentSession()) return {};
    if (V.FormatVersion >= 3) return EncodeExperimentResultRecord(V);
    const auto& S = V.Session.state;
    const bool Technical = S.technicallyEndedAt.has_value();
    if (S.phase != ExperimentPhase::Ended || (!S.rescueResult && !Technical) ||
        !V.ResultId.IsValid() || !V.CommitId.IsValid()) return {};
    const auto& R = S.rescueResult;
    const TCHAR* Outcome = R && R->childDied ? TEXT("\"ChildDied\"") : TEXT("\"PlayerDied\"");
    if (Technical) Outcome = TEXT("null");
    else if (R->succeeded)
    {
        if (!R->method || !S.revisitStartedAt || !S.revisitCompletedAt) return {};
        switch (*R->method)
        {
        case RescueMethod::Sword: Outcome = TEXT("\"Sword\""); break;
        case RescueMethod::Magic: Outcome = TEXT("\"Magic\""); break;
        case RescueMethod::Mixed: Outcome = TEXT("\"Mixed\""); break;
        default: return {};
        }
    }
    std::optional<double> Revisit;
    if (S.revisitCompletedAt && S.revisitStartedAt)
        Revisit = S.revisitCompletedAt->realSeconds - S.revisitStartedAt->realSeconds;
    const auto& Ledger = V.RecoveryTiming;
    const FString Source = V.LatestRecoverySource.IsValid()
        ? FString::Printf(TEXT("\"%s\""),*V.LatestRecoverySource.ToString(EGuidFormats::Digits)) : TEXT("null");
    const FString RecoveryFields = V.FormatVersion == 1 ? FString() : FString::Printf(
        TEXT("\"RecoveryUsed\":%s,\"RecoverySource\":%s,\"TimingPolicy\":\"EffectiveBranch\","),
        Ledger.recoveries?TEXT("true"):TEXT("false"),*Source);
    const FString Text = FString::Printf(TEXT("{\"RunId\":\"%llu\",\"ResultId\":\"%s\",\"CommitId\":\"%s\",")
        TEXT("\"Outcome\":%s,\"Ending\":\"%s\",\"PlayerDied\":%s,\"ChildDied\":%s,")
        TEXT("\"RescueSeconds\":%s,\"RevisitSeconds\":%s,\"RecoveryCount\":%llu,\"KnownDiscardedSeconds\":%.17g,")
        TEXT("\"KnownRecoverySeconds\":%.17g,%s\"TimingCompleteness\":\"%s\"}\n"),
        static_cast<unsigned long long>(S.runId),*V.ResultId.ToString(EGuidFormats::Digits),*V.CommitId.ToString(EGuidFormats::Digits),
        Outcome,Technical?TEXT("TechnicalAbort"):TEXT("Normal"),
        Technical?TEXT("null"):(R->playerDied?TEXT("true"):TEXT("false")),
        Technical?TEXT("null"):(R->childDied?TEXT("true"):TEXT("false")),
        *OptionalSeconds(R ? R->elapsedRealSeconds : std::nullopt),*OptionalSeconds(Revisit),
        static_cast<unsigned long long>(Ledger.recoveries),Ledger.knownDiscardedSeconds,Ledger.knownRecoverySeconds,
        *RecoveryFields,Ledger.missingInterval?TEXT("Incomplete"):TEXT("Complete"));
    const FTCHARToUTF8 Utf8(*Text);
    return TArray<uint8>(reinterpret_cast<const uint8*>(Utf8.Get()),Utf8.Length());
}
bool Valid(const FCheckpointEnvelope& V)
{
    const auto& K = V.Session.source;
    if (!V.CommitId.IsValid() || !K.run || !K.capture || K.generation == UINT64_MAX ||
        V.Session.latestFactSequence == UINT64_MAX || V.Session.lastSettledBatch == UINT64_MAX ||
        V.Barrier.run != K.run || V.Barrier.recoveryGeneration != K.generation || V.Barrier.captureId != K.capture ||
        !V.Barrier.freezeToken || V.Barrier.stableBatch!=V.Session.lastSettledBatch ||
        !V.SpatialRevision || !V.RecoveryTiming.IsValid() || V.Domains.IsEmpty() ||
        !V.CanRepresentSession() ||
        (V.FormatVersion == 1 && (V.LatestRecoverySource.IsValid() || V.Session.state.technicallyEndedAt)) ||
        (V.FormatVersion >= 2 && V.LatestRecoverySource.IsValid() != (V.RecoveryTiming.recoveries > 0)) ||
        !FMath::IsFinite(V.BranchClock.realSeconds) || V.BranchClock.realSeconds < 0 ||
        !FMath::IsFinite(V.Barrier.logicalWorldSeconds) || V.Barrier.logicalWorldSeconds < 0 ||
        V.BranchClock.engineWorldSeconds != V.Barrier.logicalWorldSeconds) return false;
    const ExperimentSession Verifier(K.run);
    if (!Verifier.ValidateCheckpoint(V.Session,{K,K.generation+1,1})) return false;
    const auto InCut = [&](const std::optional<ExperimentMoment>& M) {
        return !M || (M->realSeconds <= V.BranchClock.realSeconds && M->engineWorldSeconds <= V.BranchClock.engineWorldSeconds);
    };
    if (!InCut(V.Session.latestFactMoment) || !InCut(V.Session.state.worldStartedAt) ||
        !InCut(V.Session.state.technicallyEndedAt) || !InCut(V.Session.state.revisitStartedAt) ||
        !InCut(V.Session.state.revisitCompletedAt) ||
        (V.Session.state.rescueResult && !InCut(V.Session.state.rescueResult->closedAt))) return false;
    TSet<uint8> SeenDomains;
    int64 TotalData = 0;
    for (const auto& D : V.Domains)
    {
        const uint8 Id = static_cast<uint8>(D.Version.domain);
        if (Id > static_cast<uint8>(Domain::Audio) || SeenDomains.Contains(Id) || !D.Version.schemaRevision ||
            !D.Version.configRevision || D.Data.IsEmpty()) return false;
        SeenDomains.Add(Id); TotalData += D.Data.Num();
    }
    if (TotalData > MaxBytes || V.Entities.Num() > int32(MaxItems) || V.Diagnostics.Num() > 128) return false;
    TSet<TPair<uint64,uint64>> SeenEntities;
    for (const auto& E : V.Entities)
    {
        const auto Key = MakeTuple(E.entity,E.generation);
        if (!E.entity || SeenEntities.Contains(Key)) return false;
        SeenEntities.Add(Key);
    }
    for (const auto& D : V.Diagnostics) if (D.IsEmpty() || D.Len() > 4096) return false;
    if (V.Session.state.phase == ExperimentPhase::Ended)
        return !V.CommittedResultLine.IsEmpty() && V.CommittedResultLine == ResultLine(V);
    return !V.ResultId.IsValid() && V.CommittedResultLine.IsEmpty();
}
}

bool FExperimentSnapshotCodec::BuildResultRecord(FCheckpointEnvelope& Value)
{
    Value.CommittedResultLine = ResultLine(Value);
    return !Value.CommittedResultLine.IsEmpty();
}
bool FExperimentSnapshotCodec::EncodeBundle(const FCheckpointEnvelope& Value, TArray<uint8>& Out)
{
    Out.Reset();
    if (!Valid(Value)) return false;
    FMemoryWriter Writer(Out,true);
    // UE's archive operators take mutable references in both directions.
    // This transfer performs no writes to a saving source.
    Transfer(Writer,const_cast<FCheckpointEnvelope&>(Value));
    if (Writer.IsError() || Out.Num() > MaxBytes) { Out.Reset(); return false; }
    return true;
}
bool FExperimentSnapshotCodec::DecodeAndValidate(const TArray<uint8>& BytesIn, FCheckpointEnvelope& Out)
{
    if (BytesIn.IsEmpty() || BytesIn.Num() > MaxBytes) return false;
    FMemoryReader Reader(BytesIn,true);
    FCheckpointEnvelope Candidate;
    Transfer(Reader,Candidate);
    if (Reader.IsError() || !Reader.AtEnd() || !Valid(Candidate)) return false;
    Out = MoveTemp(Candidate);
    return true;
}

bool FExperimentSnapshotCodec::DecodeVerified(const FVerifiedCommittedCheckpoint& Source, FCheckpointEnvelope& Out)
{
    FCheckpointEnvelope Candidate;
    const auto& V = Source.Get();
    if (!DecodeAndValidate(V.GetPayload(),Candidate) || Candidate.CommitId != V.GetCommitId() ||
        Candidate.Session.source.run != V.GetRunId() ||
        (Candidate.FormatVersion>=2 && V.GetRecoverySource().IsValid() && Candidate.LatestRecoverySource!=V.GetRecoverySource()) ||
        (Candidate.Session.state.phase == experiment::ExperimentPhase::Ended) != V.IsTerminal()) return false;
    Out = MoveTemp(Candidate);
    return true;
}
