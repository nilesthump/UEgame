#if WITH_DEV_AUTOMATION_TESTS
#include "Dom/JsonObject.h"
#include "Misc/AutomationTest.h"
#include "Persistence/ExperimentSnapshotCodec.h"
#include "Serialization/JsonSerializer.h"

namespace
{
using namespace experiment;
enum class Ending { NormalSuccess, BothDied, RescueFault, SkipFault, RevisitFault };

TSharedPtr<FJsonObject> RecordedOutcome(Ending Which)
{
    constexpr RunId Run=82;
    ExperimentSession Session(Run);
    if (!Session.NotifyWorldReady({Run,{0,2}}) ||
        !Session.NotifyThreatDiscovered({{Run,1,{1,4}}}) ||
        !Session.NotifyActionUsed({{Run,2,{2,6}},3,ActionKind::Sword}) ||
        !Session.NotifyAttackAtGoblin({{Run,3,{3,7}},3})) return nullptr;
    auto Consume=[&](const ExperimentStepEffects& Effects)
    {
        if (!Effects.accepted) return false;
        for (const auto& Effect:Effects.commands) if (!Session.TryConsumeEffect(Effect)) return false;
        return true;
    };
    if (Which==Ending::RescueFault)
    {
        if (!Session.EndForTechnicalFault({6,11})) return nullptr;
    }
    else
    {
        const bool Survived=Which!=Ending::BothDied;
        const auto Settled=Session.NotifyBatchSettled({{Run,4,{10,20}},1,true},{Run,1,true,Survived,Survived,true});
        if (!Consume(Settled)) return nullptr;
        if (Which==Ending::SkipFault)
        {
            if (!Session.EndForTechnicalFault({14,25})) return nullptr;
        }
        else if (Survived)
        {
            if (Settled.commands.size()!=2) return nullptr;
            const auto Token=Settled.commands[1].requestId;
            if (!Session.NotifySkipReady({Run,5,{12,22}},Token,SkipMilestone::EnvironmentSettled).accepted ||
                !Session.NotifySkipReady({Run,6,{14,24}},Token,SkipMilestone::TownPrepared).accepted ||
                !Consume(Session.NotifySkipReady({Run,7,{16,26}},Token,SkipMilestone::TransitionFinished)) ||
                !Session.NotifyControlRestored({Run,8,{20,30}},Token) ||
                !Consume(Session.NotifyRevisitContentDelivered({Run,9,{22,32}},RevisitContentId::CrowdSword,1))) return nullptr;
            if (Which==Ending::RevisitFault)
            {
                if (!Session.EndForTechnicalFault({24,35})) return nullptr;
            }
            else if (!Consume(Session.NotifyRevisitContentDelivered({Run,10,{27,38}},RevisitContentId::TeacherSword,2))) return nullptr;
        }
    }
    const auto Logical=Session.CaptureCheckpoint({Run,0,1});
    if (!Logical) return nullptr;
    FCheckpointEnvelope Cut;
    Cut.Session=*Logical;
    Cut.CommitId=FGuid::NewGuid();
    Cut.ResultId=FGuid::NewGuid();
    Cut.Barrier={Run,0,1,1,Logical->lastSettledBatch,28};
    Cut.BranchClock={28,40};
    Cut.SpatialRevision=2;
    Cut.Domains.Add({{checkpoint::Domain::Spherical,1,1,1},{7}});
    TArray<uint8> Bytes;
    FCheckpointEnvelope Readback;
    if (!FExperimentSnapshotCodec::BuildResultRecord(Cut) || !FExperimentSnapshotCodec::EncodeBundle(Cut,Bytes) ||
        !FExperimentSnapshotCodec::DecodeAndValidate(Bytes,Readback) || Cut.CommittedResultLine!=Readback.CommittedResultLine) return nullptr;
    const auto& Line=Readback.CommittedResultLine;
    const FUTF8ToTCHAR UTF8(reinterpret_cast<const ANSICHAR*>(Line.GetData()),Line.Num());
    const auto Reader=TJsonReaderFactory<>::Create(FString(UTF8.Length(),UTF8.Get()));
    TSharedPtr<FJsonObject> Result;
    return FJsonSerializer::Deserialize(Reader,Result) ? Result : nullptr;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckpointResultChecks,"UEgame.B12.Checkpoint.ResultSemantics",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCheckpointResultChecks::RunTest(const FString&)
{
    const auto Success=RecordedOutcome(Ending::NormalSuccess);
    if (!TestTrue(TEXT("Success retains the locked branch, both deliveries and three actual stage intervals"),Success &&
        Success->GetStringField(TEXT("GameplayOutcome"))==TEXT("Succeeded") && Success->GetStringField(TEXT("FinalBranch"))==TEXT("Sword") &&
        Success->GetBoolField(TEXT("SwordUsed")) && !Success->GetBoolField(TEXT("MagicUsed")) &&
        Success->GetBoolField(TEXT("CrowdContentDelivered")) && Success->GetBoolField(TEXT("TeacherRecallDelivered")) &&
        Success->GetNumberField(TEXT("RescueSeconds"))==13 && Success->GetNumberField(TEXT("TimeSkipSeconds"))==10 &&
        Success->GetNumberField(TEXT("RevisitSeconds"))==8)) return false;
    const auto Failed=RecordedOutcome(Ending::BothDied);
    if (!TestTrue(TEXT("An unsuccessful rescue preserves the attempted sword use and both simultaneous reasons"),Failed &&
        Failed->GetStringField(TEXT("FinalBranch"))==TEXT("Unrescued") && Failed->GetBoolField(TEXT("SwordUsed")) &&
        Failed->GetBoolField(TEXT("PlayerDied")) && Failed->GetBoolField(TEXT("ChildDied")) &&
        Failed->GetArrayField(TEXT("EndReasons")).Num()==2 && Failed->HasTypedField<EJson::Null>(TEXT("TimeSkipSeconds")) &&
        Failed->HasTypedField<EJson::Null>(TEXT("RevisitSeconds")))) return false;
    const auto Rescue=RecordedOutcome(Ending::RescueFault);
    const auto Skip=RecordedOutcome(Ending::SkipFault);
    const auto Revisit=RecordedOutcome(Ending::RevisitFault);
    return TestTrue(TEXT("Technical endings preserve completed stages and label only the actual interrupted interval"),Rescue && Skip && Revisit &&
        Rescue->HasTypedField<EJson::Null>(TEXT("RescueOutcome")) && Rescue->HasTypedField<EJson::Null>(TEXT("PlayerDied")) &&
        Rescue->GetStringField(TEXT("RescueStatus"))==TEXT("Interrupted") && Rescue->GetNumberField(TEXT("RescueSeconds"))==4 &&
        Skip->GetStringField(TEXT("RescueOutcome"))==TEXT("Succeeded") && Skip->GetStringField(TEXT("LockedTeacherBranch"))==TEXT("Sword") &&
        Skip->HasTypedField<EJson::Null>(TEXT("FinalBranch")) && Skip->GetStringField(TEXT("TimeSkipStatus"))==TEXT("Interrupted") &&
        Skip->GetNumberField(TEXT("TimeSkipSeconds"))==5 && Revisit->HasTypedField<EJson::Null>(TEXT("GameplayOutcome")) &&
        Revisit->GetBoolField(TEXT("CrowdContentDelivered")) && !Revisit->GetBoolField(TEXT("TeacherRecallDelivered")) &&
        Revisit->GetStringField(TEXT("RevisitStatus"))==TEXT("Interrupted") && Revisit->GetNumberField(TEXT("RevisitSeconds"))==5);
}
#endif
