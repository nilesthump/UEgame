#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Combat/CombatWorldBindings.h"
#include "ExperimentAdapter/CombatAssembly.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatBranchCheck,"UEgame.B06.World.BatchRollback",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

bool FCombatBranchCheck::RunTest(const FString&)
{
    using namespace experiment;
    ExperimentSession Session(23);
    uint64 Sequence=1;
    FCombatBatch Batch;
    auto Submit=[&](uint64 Step,uint64 Generation)
    {
        Batch.Encounter={23,Step,true,true,true,false,Generation};
        return ApplyCombatFacts(Session,Sequence,Batch,{20.,20.}).accepted;
    };
    if (!TestTrue(TEXT("Rescue reached the checkpoint batch"),Session.NotifyWorldReady({23,{1.,1.},0}) &&
        Submit(80,0))) return false;
    ExperimentSession Idle=Session;
    uint64 Cursor=Sequence;
    for (uint64 I=81;I<=65617;++I)
    {
        Batch.Encounter.batchId=I;
        if (!ApplyCombatFacts(Idle,Cursor,Batch,{21.,21.}).accepted)
        {
            AddError(TEXT("A complete idle frame failed"));
            return false;
        }
    }
    const auto LongRun=Idle.CaptureCheckpoint({23,0,2});
    TestTrue(TEXT("65537 idle batches preserve a restorable cut without filling the sequence ledger"),
        Cursor==Sequence && LongRun && LongRun->acceptedSequences.size()==1 && LongRun->lastSettledBatch==65617 &&
        Idle.ValidateCheckpoint(*LongRun,{LongRun->source,1,2}));
    const SessionCaptureKey Cut{23,0,1};
    const auto Saved=Session.CaptureCheckpoint(Cut);
    const SessionRestoreKey Key{Cut,1,1};
    if (!TestTrue(TEXT("Roll back a later settlement in the same session"),Saved && Submit(100,0) &&
        Session.CommitCheckpointRestore(*Saved,Key) && Session.ActivateRecoveredCheckpoint(Key).accepted)) return false;
    const uint64 Before=Sequence;
    Batch.Executions.Add(FCombatExecution{{20.,20.},7,ActionKind::Sword,true,{}});
    TestFalse(TEXT("Reject abandoned future"),Submit(101,0));
    TestFalse(TEXT("Reject a replay at the saved boundary"),Submit(80,1));
    const auto Duplicate=Batch.Executions[0];
    Batch.Executions.Add(Duplicate);
    TestFalse(TEXT("Reject a duplicate execution without staging partial usage"),Submit(81,1));
    TestTrue(TEXT("Failed transactions retain the cursor and first-attack state"),
        Sequence==Before && !Session.View().firstAttackAt);
    Batch.Executions.SetNum(1);
    TestTrue(TEXT("The first post-restore batch may precede the abandoned future"),
        Submit(81,1) && Session.View().firstAttackAt && !Session.View().swordUsed);
    TestTrue(TEXT("Discovery after that attack cannot credit the earlier sword"),
        Session.NotifyThreatDiscovered({{23,Sequence++,{20.,20.},1}}) && !Session.View().swordUsed);
    Batch.Executions.Reset();
    Batch.Executions.Add(FCombatExecution{{20.,20.},8,ActionKind::Magic,true,{}});
    Batch.Encounter={23,82,true,true,true,true,1};
    const auto Result=ApplyCombatFacts(Session,Sequence,Batch,{20.,20.});
    const auto Outcome=Session.RescueOutcome();
    TestTrue(TEXT("Clearing five threats issues stop and time skip in order, with magic alone"),
        Result.accepted && Result.commands.size()==2 && Result.commands[0].kind==EffectKind::StopRescue &&
        Result.commands[1].kind==EffectKind::BeginTimeSkip && Outcome && Outcome->method==RescueMethod::Magic);
    return true;
}
#endif
