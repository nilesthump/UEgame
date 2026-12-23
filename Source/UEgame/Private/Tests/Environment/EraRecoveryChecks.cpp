#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/AudioCheckpointParticipant.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Environment/EnvironmentCheckpointParticipant.h"
#include "Environment/EnvironmentTransitionComponent.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"
#include "Revisit/RevisitCheckpointParticipant.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Player/PlayerCheckpointParticipant.h"

bool QueueMagicRescueToSkip(FAutomationTestBase&,AExperimentWorldDirector&);
bool SelectStoredExperimentRunForTest(AExperimentPlayerController&,uint64);

namespace EraRecovery
{
using Phase=experiment::ExperimentPhase;
using Status=EExperimentRecoveryState;
using Domain=experiment::checkpoint::Domain;

FString RunsDirectory()
{
    return FPaths::ProjectSavedDir()/TEXT("Experiment/001/Runs");
}

template<class Value>
std::optional<Value> Section(const FCheckpointEnvelope& Source,Domain Owner)
{
    const auto* Part=Source.Domains.FindByPredicate([&](const auto& D){return D.Version.domain==Owner;});
    if (!Part) return {};
    return Value::Decode(Part->Data);
}

// The isolated run's next directory does not exist yet. Occupying that one
// name with a file blocks publication but leaves every committed generation
// readable, so all four probes can conclusively report NotCommitted.
bool BlockFirstTownCommit(UExperimentSubsystem& Host,AExperimentWorldDirector& Scene,
    UExperimentRecoveryCoordinator& Recovery,uint64 Run)
{
    const auto Id=Recovery.PendingCheckpointForTest();
    if (!Id.IsValid()) return false;
    const auto Blocker=RunsDirectory()/LexToString(Run)/TEXT("Checkpoints")/Id.ToString(EGuidFormats::Digits);
    auto& Files=IFileManager::Get();
    if (!FFileHelper::SaveStringToFile(TEXT("B09 isolated publication fault"),*Blocker,
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&Files,FILEWRITE_NoReplaceExisting)) return false;
    ON_SCOPE_EXIT { Files.Delete(*Blocker); };
    for (unsigned Attempt=0;Attempt<experiment::checkpoint::CheckpointRules::MaxAttempts;++Attempt)
    {
        if (Recovery.PendingCheckpointForTest()!=Id || Recovery.AllowsGameplay()) return false;
        Host.PumpCheckpoint(&Scene);
    }
    return Recovery.GetState()==Status::Restore && Recovery.GetCoverGeneration() &&
        !Recovery.AllowsGameplay() && !Recovery.GetLastDiagnostic().IsEmpty();
}

bool HasClosedRescue(UEncounterBehaviorComponent& AI)
{
    if (!AI.IsReady() || !AI.GetChild() || AI.GetGoblins().Num()!=5) return false;
    const auto* Child=AI.GetChild()->FindComponentByClass<UExperimentCombatantComponent>();
    if (!Child || !Child->IsAlive()) return false;
    for (auto* Actor:AI.GetGoblins())
    {
        const auto* Life=Actor ? Actor->FindComponentByClass<UExperimentCombatantComponent>() : nullptr;
        if (!Life || Life->IsAlive()) return false;
    }
    return true;
}

class FRestoreTown final : public IAutomationLatentCommand
{
public:
    FRestoreTown(FAutomationTestBase& In,AExperimentWorldDirector& Scene,FString Path,bool bFromDisk)
        : Test(In),Director(&Scene),Receipt(MoveTemp(Path)),bRead(bFromDisk) {}

    bool Update() override
    {
        if (!Director.IsValid()) return Fail(TEXT("Director lost"));
        if (!Deadline) Deadline=FPlatformTime::Seconds()+120.;
        auto* Host=Director->GetGameInstance()->GetSubsystem<UExperimentSubsystem>();
        auto* PC=Cast<AExperimentPlayerController>(Director->GetWorld()->GetFirstPlayerController());
        auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        auto* Recovery=Host ? Host->GetRecoveryCoordinator() : nullptr;
        if (!Host || !Hero || !PC) return Fail(TEXT("Player missing"));
        if (bRead && !Stage)
        {
            if (Recovery || !ReadHead() || !SelectStoredExperimentRunForTest(*PC,Run))
                return Fail(TEXT("Cannot load the verified revisit through the normal menu"));
            Recovery=Host->GetRecoveryCoordinator();
            if (!Recovery || Recovery->GetState()!=Status::AwaitingContinue || Recovery->AllowsGameplay())
                return Fail(TEXT("The selected town was not initially gated"));
            ++Stage;
            return false;
        }
        if (!Recovery || !Host->View()) return Fail(TEXT("Missing recovery owner"));
        const auto State=Recovery->GetState();
        const auto View=Host->View().GetValue();
        auto* Environment=Director->GetEnvironment();
        auto* Era=Director->FindComponentByClass<UEnvironmentTransitionComponent>();
        auto* Layout=Director->GetRevisitLayout();
        auto* AI=Director->GetEncounter();
        auto* Combat=Director->GetCombatWorld();
        auto* Nav=Director->GetWorldNavigation();
        if (!Environment || !Era || !Layout || !AI || !Combat || !Nav) return Fail(TEXT("Missing world owner"));
        const auto& Live=Environment->ReadEnvironment();
        const auto* Outcome=Environment->ReadOutcome();
        const auto* Town=Layout->CapturePreparedLayout();
        if (!Run) Run=View.runId;
        if (View.runId!=Run || View.phase==Phase::Ended || State==Status::RecoveryPaused ||
            Era->GetStage()==EEnvironmentStage::Failed || FPlatformTime::Seconds()>Deadline)
            return Fail(FString::Printf(TEXT("phase=%d recovery=%d generation=%llu epoch=%llu mode=%d %s"),
                int32(View.phase),int32(State),View.recoveryGeneration,Live.Lease.Epoch,int32(Live.Mode),
                *Recovery->GetLastDiagnostic()));

        auto TownReady=[&]()
        {
            return View.phase==Phase::Revisit && View.revisitStartedAt && View.magicUsed && !View.swordUsed &&
                Town && Town->Job.Branch==experiment::RescueMethod::Magic && Town->Job.Run==Run &&
                Town->Job.Recovery==View.recoveryGeneration && Layout->ValidateBindings() &&
                Nav->GetPublishedRevision() && Nav->MatchesObstacle(531,1,1,1) && Nav->MatchesObstacle(532,1,1,1) &&
                Live.Mode==EEnvironmentMode::Live && Live.Lease.Epoch==2 && Live.Lease.Recovery==View.recoveryGeneration &&
                Live.Clock.schedule==experiment::RainSchedule::None && !Live.Clock.rainEvents &&
                Outcome && Outcome->key.run==Run && Outcome->key.recovery==View.recoveryGeneration &&
                Outcome->key.epoch==1 && Outcome->clock.rainEvents==2 && !AI->IsReady() && !AI->GetChild() &&
                AI->GetGoblins().IsEmpty() && Combat->IsCombatReady() && Hero->ConsumeAttack.IsBoundToObject(Combat) &&
                Combat->FindWeapon(Hero->PlayerMovement()->GetMotionKey());
        };

        if (!bRead && !Stage)
        {
            if (View.recoveryGeneration) return Fail(TEXT("Expected a fresh rescue"));
            if (View.phase==Phase::TimeSkip)
            {
                if (Hero->CanPlay()) return Fail(TEXT("Gameplay during time skip"));
                if (State==Status::Commit && Live.Lease.Epoch==1 && Live.Mode==EEnvironmentMode::Live &&
                    HasClosedRescue(*AI)) Skip=Live;
                return false;
            }
            if (!Skip || !TownReady()) return Fail(TEXT("Initial time skip or first town incomplete"));
            if (State!=Status::Commit) return false;
            OldTeacher=Town->TeacherActor;
            OldCrowd=Town->CrowdActor;
            OldToken=Town->Job.Token;
            if (!BlockFirstTownCommit(*Host,*Director.Get(),*Recovery,Run))
                return Fail(TEXT("No automatic rollback after four failed publications: ")+Recovery->GetLastDiagnostic());
            Test.AddInfo(TEXT("A failed first revisit commit automatically selected the preceding time skip"));
            ++Stage;
            return false;
        }
        if (Stage==1)
        {
            if (Recovery->AllowsGameplay() || Hero->CanPlay()) return Fail(TEXT("Control reopened before continuation"));
            if (State!=Status::Activate) return false;
            Generation=View.recoveryGeneration;
            if (!Generation || Live.Lease.Recovery!=Generation || !Environment->IsFrozen() ||
                Hero->PlayerMovement()->GetMotionKey().RecoveryGeneration!=Generation ||
                !Director->GetSnapshotComponent()->VerifyRestoredCut(true))
                return Fail(TEXT("Continuation not frozen and ready in a new generation"));
            if (bRead)
            {
                auto Expected=SavedTown->Layout;
                Expected.Recovery=Generation;
                const auto& Old=*SavedEnvironment->Outcome;
                if (!TownReady() || Town->Job!=Expected || Generation<=SavedTown->Layout.Recovery ||
                    !Hero->GetActorLocation().Equals(Player->Location,.05) ||
                    !SamePrefix(Live,SavedEnvironment->Runtime) || Outcome->key.token!=Old.key.token ||
                    Outcome->key.revision!=Old.key.revision || Outcome->clock!=Old.clock ||
                    Outcome->materials!=Old.materials || Outcome->blocked!=Old.blocked || Outcome->history!=Old.history)
                    return Fail(TEXT("The cold town differs from the verified disk cut"));
            }
            else
            {
                if (View.phase!=Phase::TimeSkip || View.revisitStartedAt || !HasClosedRescue(*AI) ||
                    !Combat->IsCombatReady() || !Nav->GetPublishedRevision() || !SamePrefix(Live,*Skip) ||
                    Outcome || Town || OldTeacher.IsValid() || OldCrowd.IsValid() ||
                    Nav->MatchesObstacle(531,1,1,1) || Nav->MatchesObstacle(532,1,1,1))
                    return Fail(TEXT("The frozen time skip retained town state or lost its closed rescue"));
                Test.AddInfo(TEXT("The pre-town cut restored all six rescue actors and removed both town obstacles"));
            }
            ++Stage;
            return false;
        }
        if (View.recoveryGeneration!=Generation) return Fail(TEXT("Unexpected second recovery"));
        if (!bRead && View.phase==Phase::TimeSkip)
        {
            if (Hero->CanPlay() || View.revisitStartedAt) return Fail(TEXT("Control returned during the replayed skip"));
            const auto* Presentation=Director->GetPresentation();
            if (!Presentation) return Fail(TEXT("No transition presentation"));
            if (Live.Token && Live.Token!=OldToken && Presentation->IsCovered(Live.Token,Generation+1))
                bCovered=true;
            if (bCovered && Live.Mode==EEnvironmentMode::Standby && Live.Lease.Epoch==2 && Outcome && Town &&
                Town->Job.Token==Live.Token && Town->Job.Recovery==Generation &&
                Era->GetStage()==EEnvironmentStage::Ready && !Presentation->IsCovered(Live.Token,Generation+1))
                bNewTown=true;
            return false;
        }
        if (!Recovery->AllowsGameplay() || !Hero->CanPlay() || !PC->HasGameplayControl()) return false;
        if (!TownReady() || Host->LockedRescueMethod(Director.Get(),Run)!=experiment::RescueMethod::Magic)
            return Fail(TEXT("Activated town lost the magic branch, combat binding or weather outcome"));
        if (bRead)
        {
            if (Live.Step<=SavedEnvironment->Runtime.Step || Live.Clock.seconds<=SavedEnvironment->Runtime.Clock.seconds)
                return false;
            Test.TestTrue(TEXT("A restarted town advances only after the verified continuation is released"),
                !Environment->IsFrozen() && Live.Revision>SavedEnvironment->Runtime.Revision);
            return true;
        }
        // Binding the narrative retires the transition cover. After opening,
        // the live viewport must be observable without that cover.
        if (!bNewTown || Era->GetStage()!=EEnvironmentStage::Open || Town->Job.Token==OldToken ||
            !Director->GetPresentation()->CaptureViewportGeneration())
            return Fail(TEXT("New town did not pass standby, reveal and open with a fresh token"));
        if (Stage==2)
        {
            if (!Live.Step || Live.Clock.seconds<=0.) return false;
            Revision=Live.Revision;
            if (!Recovery->RequestCheckpoint()) return Fail(TEXT("Cannot save replayed town"));
            ++Stage;
            return false;
        }
        const auto Marker=FString::Printf(TEXT("%u %llu %llu %llu"),
            FPlatformProcess::GetCurrentProcessId(),Run,Generation,Revision);
        Test.TestTrue(TEXT("The replayed town committed a playable checkpoint for another process"),
            FFileHelper::SaveStringToFile(Marker,*Receipt,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
                &IFileManager::Get(),FILEWRITE_NoReplaceExisting));
        return true;
    }
private:
    static bool SamePrefix(const FEnvironmentRuntime& Live,const FEnvironmentRuntime& Saved)
    {
        return Live.Lease.Run==Saved.Lease.Run && Live.Lease.Epoch==Saved.Lease.Epoch &&
            Live.Lease.Generation==Saved.Lease.Generation && Live.Clock==Saved.Clock && Live.Mode==Saved.Mode &&
            Live.Step==Saved.Step && Live.Group==Saved.Group && Live.Revision==Saved.Revision &&
            Live.Token==Saved.Token && Live.LayoutRevision==Saved.LayoutRevision && Live.Materials==Saved.Materials &&
            Live.Bindings==Saved.Bindings && Live.History==Saved.History && Live.NextGrass==Saved.NextGrass;
    }

    bool ReadHead()
    {
        FString Record;
        TArray<FString> Fields;
        uint32 Pid{};
        uint64 SavedGeneration{};
        if (IFileManager::Get().FileSize(*Receipt)>128 || !FFileHelper::LoadFileToString(Record,*Receipt) ||
            Record.ParseIntoArrayWS(Fields)!=4 || !LexTryParseString(Pid,*Fields[0]) || !Pid ||
            Pid==FPlatformProcess::GetCurrentProcessId() || !LexTryParseString(Run,*Fields[1]) || !Run ||
            !LexTryParseString(SavedGeneration,*Fields[2]) || !SavedGeneration ||
            !LexTryParseString(Revision,*Fields[3]) || !Revision) return false;
        FExperimentCheckpointStore Store;
        TOptional<FVerifiedCommittedCheckpoint> Head,Previous;
        FCheckpointEnvelope Revisit,Rollback;
        if (!Store.AcquireExistingRunLease(RunsDirectory(),Run) ||
            Store.LoadVerified({},Head)!=ECheckpointHistory::Verified || !Head || Head->Get().IsTerminal() ||
            !FExperimentSnapshotCodec::DecodeVerified(*Head,Revisit) || Revisit.Barrier.run!=Run ||
            Revisit.Barrier.recoveryGeneration!=SavedGeneration || Revisit.Session.state.phase!=Phase::Revisit ||
            !Revisit.LatestRecoverySource.IsValid() || Revisit.RecoveryTiming.recoveries!=1 ||
            Store.LoadVerified(Revisit.LatestRecoverySource,Previous)!=ECheckpointHistory::Verified ||
            !Previous || !FExperimentSnapshotCodec::DecodeVerified(*Previous,Rollback) ||
            Rollback.Barrier.run!=Run || Rollback.Barrier.recoveryGeneration ||
            Rollback.Session.state.phase!=Phase::TimeSkip) return false;
        const auto Before=Section<FCombatCheckpointValue>(Rollback,Domain::Combat);
        const auto After=Section<FCombatCheckpointValue>(Revisit,Domain::Combat);
        const auto Audio=Section<FAudioCheckpointValue>(Revisit,Domain::Audio);
        SavedEnvironment=Section<FEnvironmentCheckpointValue>(Revisit,Domain::Environment);
        SavedTown=Section<FRevisitCheckpointValue>(Revisit,Domain::Revisit);
        Player=Section<FPlayerCheckpointValue>(Revisit,Domain::Player);
        return Audio && Audio->Epoch==2 && Before && Before->bClosed && Before->Members.Num()==7 && After && After->IsRevisit() &&
            !After->bClosed && SavedEnvironment && SavedEnvironment->Outcome && SavedTown && Player &&
            Audio->Epoch==SavedEnvironment->Runtime.Lease.Epoch &&
            SavedEnvironment->Runtime.Revision>=Revision && SavedEnvironment->Runtime.Clock.seconds>0. &&
            SavedTown->Layout.Recovery==SavedGeneration && SavedTown->Capture==Revisit.Barrier.captureId &&
            SavedEnvironment->Capture==SavedTown->Capture && Player->Capture==SavedTown->Capture;
    }

    bool Fail(const FString& Detail)
    {
        Test.AddError(FString::Printf(TEXT("Era recovery stage %d: %s"),Stage,*Detail));
        return true;
    }

    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    FString Receipt;
    bool bRead{},bCovered{},bNewTown{};
    double Deadline{};
    uint64 Run{},Generation{},Revision{},OldToken{};
    int32 Stage{};
    TWeakObjectPtr<ARevisitParticipantActor> OldTeacher,OldCrowd;
    std::optional<FEnvironmentRuntime> Skip;
    std::optional<FEnvironmentCheckpointValue> SavedEnvironment;
    std::optional<FRevisitCheckpointValue> SavedTown;
    std::optional<FPlayerCheckpointValue> Player;
};

// Capture after both town obstacles have joined the same navigation build,
// then fail the first live town commit. The previous durable cut now has a
// town but no active combat or rescue cast.
class FRestoreStandby final : public IAutomationLatentCommand
{
public:
    FRestoreStandby(FAutomationTestBase& In,AExperimentWorldDirector& D) : Test(In),Director(&D) {}

    bool Update() override
    {
        if (Test.HasAnyErrors()) return true;
        auto* D=Director.Get();
        auto* Host=D ? D->GetGameInstance()->GetSubsystem<UExperimentSubsystem>() : nullptr;
        auto* Save=Host ? Host->GetRecoveryCoordinator() : nullptr;
        auto* PC=D ? Cast<AExperimentPlayerController>(D->GetWorld()->GetFirstPlayerController()) : nullptr;
        auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        auto* Era=D ? D->FindComponentByClass<UEnvironmentTransitionComponent>() : nullptr;
        if (!Hero || !Save || !Era || !Host->View() || !D->GetEnvironment() || !D->GetWorldAudio())
            return Fail(TEXT("Missing world bindings"));
        if (!Deadline) Deadline=FPlatformTime::Seconds()+120.;
        const auto View=Host->View().GetValue();
        const auto State=Save->GetState();
        const auto& Live=D->GetEnvironment()->ReadEnvironment();
        const auto* Result=D->GetEnvironment()->ReadOutcome();
        const auto* Town=D->GetRevisitLayout()->CapturePreparedLayout();
        const auto Sound=D->GetWorldAudio()->GetCheckpointBinding();
        if (!Run) Run=View.runId;
        if (Run!=View.runId || View.phase==Phase::Ended || State==Status::RecoveryPaused ||
            Era->GetStage()==EEnvironmentStage::Failed || FPlatformTime::Seconds()>Deadline)
            return Fail(FString::Printf(TEXT("phase=%d state=%d epoch=%llu mode=%d token=%llu %s"),
                int32(View.phase),int32(State),Live.Lease.Epoch,int32(Live.Mode),Live.Token,*Save->GetLastDiagnostic()));
        if (View.phase==Phase::TimeSkip && (Hero->CanPlay() || View.revisitStartedAt))
            return Fail(TEXT("The skip admitted gameplay"));

        // During domain installation both old bindings may be absent. At
        // activation the continuation must already contain the matching mix.
        if (Stage==2 && State!=Status::Activate)
        {
            if (Save->AllowsGameplay() || Hero->CanPlay()) return Fail(TEXT("Early activation"));
            return false;
        }
        if (!Stage && Live.Lease.Epoch==1) return false;
        if (Live.Lease.Epoch!=2 || Live.Lease.Run!=Run || Live.Lease.Recovery!=View.recoveryGeneration ||
            Sound!=FWorldAudioBinding{Run,Live.Lease.Epoch,Live.Lease.Recovery})
            return Fail(FString::Printf(TEXT("Town and audio clocks differ: epoch=%llu audio=%llu"),
                Live.Lease.Epoch,Sound.Epoch));
        if (!Town || !Result || !Live.Token || Town->Job.Token!=Live.Token || Result->key.token!=Live.Token ||
            Town->Job.Run!=Run || Town->Job.Recovery!=View.recoveryGeneration || Town->Job.Epoch!=2 ||
            Town->Job.Revision!=Live.LayoutRevision || Town->Job.Branch!=experiment::RescueMethod::Magic ||
            Result->key.run!=Run || Result->key.recovery!=View.recoveryGeneration || Result->key.epoch!=1 ||
            D->GetEncounter()->GetChild() || !D->GetEncounter()->GetGoblins().IsEmpty())
            return Fail(TEXT("Town, outcome and environment do not identify one transition"));
        auto* Nav=D->GetWorldNavigation();
        if (!Stage)
        {
            if (View.phase!=Phase::TimeSkip || View.recoveryGeneration || Live.Mode!=EEnvironmentMode::Standby)
                return Fail(TEXT("Missed the initial standby interval"));
            if (Era->GetStage()!=EEnvironmentStage::Ready || !Save->AllowsGameplay()) return false;
            if (!Nav->GetPublishedRevision() || !Nav->MatchesObstacle(531,1,1,1) || !Nav->MatchesObstacle(532,1,1,1))
                return Fail(TEXT("Standby town obstacles not ready"));
            Original=*Town;
            Prefix=Live;
            Sealed=*Result;
            if (!Save->RequestCheckpoint()) return Fail(TEXT("Standby capture refused"));
            ++Stage;
            return false;
        }
        if (Stage==1)
        {
            if (View.phase==Phase::TimeSkip)
            {
                if (State==Status::Commit && Live.Mode==EEnvironmentMode::Standby && D->GetEnvironment()->IsFrozen())
                    bCommittedStandby=true;
                return false;
            }
            if (!bCommittedStandby || View.phase!=Phase::Revisit || Live.Mode!=EEnvironmentMode::Live)
                return Fail(TEXT("No frozen standby checkpoint before the first town"));
            if (State!=Status::Commit) return false;
            if (!BlockFirstTownCommit(*Host,*D,*Save,Run))
                return Fail(TEXT("Automatic standby recovery failed: ")+Save->GetLastDiagnostic());
            ++Stage;
            return false;
        }
        if (Result->key.revision!=Sealed.key.revision || Result->clock!=Sealed.clock ||
            Result->materials!=Sealed.materials || Result->history!=Sealed.history || Result->blocked!=Sealed.blocked ||
            !Nav->GetPublishedRevision() || !Nav->MatchesObstacle(531,1,1,1) || !Nav->MatchesObstacle(532,1,1,1))
            return Fail(TEXT("Recovered town lost its sealed outcome or navigation"));
        if (View.phase==Phase::TimeSkip && (Live.Mode!=EEnvironmentMode::Standby || Live.Step!=Prefix.Step ||
            Live.Clock!=Prefix.Clock || Live.Revision!=Prefix.Revision || Live.Materials!=Prefix.Materials ||
            Live.Bindings!=Prefix.Bindings || Live.History!=Prefix.History))
            return Fail(TEXT("Restoring the installed town advanced or repeated settlement"));
        if (Stage==2)
        {
            Generation=View.recoveryGeneration;
            if (!Generation || View.phase!=Phase::TimeSkip || Live.Token!=Prefix.Token ||
                Original.TeacherActor.IsValid() || Original.CrowdActor.IsValid() ||
                !D->GetEnvironment()->IsFrozen() || !D->GetWorldAudio()->IsCheckpointMediaFrozen(Sound) ||
                !D->GetSnapshotComponent()->VerifyRestoredCut(true))
                return Fail(TEXT("Restored standby was not frozen with fresh actors"));
            Rebuilt=*Town;
            Test.AddInfo(TEXT("Automatic recovery restored a frozen standby town, including its epoch-two audio"));
            ++Stage;
            return false;
        }
        if (View.recoveryGeneration!=Generation || Rebuilt.TeacherActor!=Town->TeacherActor ||
            Rebuilt.CrowdActor!=Town->CrowdActor || !D->GetRevisitLayout()->ValidateBindings())
            return Fail(TEXT("Opening the restored town replaced its actors"));
        if (View.phase==Phase::TimeSkip)
        {
            if (Live.Token!=Prefix.Token && Live.Lease.Generation>Prefix.Lease.Generation &&
                Era->GetStage()==EEnvironmentStage::Ready) ReboundToken=Live.Token;
            return false;
        }
        if (View.phase!=Phase::Revisit || !ReboundToken || ReboundToken!=Live.Token ||
            Live.Mode!=EEnvironmentMode::Live || Era->GetStage()!=EEnvironmentStage::Open)
            return Fail(TEXT("Revisit did not consume a renewed standby receipt"));
        if (!Save->AllowsGameplay() || !Hero->CanPlay() || !PC->HasGameplayControl() || Live.Step<=Prefix.Step)
            return false;
        Test.TestTrue(TEXT("The restored town opens once under the new token and live audio binding"),
            D->GetPresentation()->CaptureViewportGeneration() && D->GetCombatWorld()->IsCombatReady() &&
            Hero->ConsumeAttack.IsBoundToObject(D->GetCombatWorld()) && !D->GetWorldAudio()->IsCheckpointMediaFrozen(Sound) &&
            Host->LockedRescueMethod(D,Run)==experiment::RescueMethod::Magic);
        return true;
    }
private:
    bool Fail(const FString& Why)
    {
        Test.AddError(FString::Printf(TEXT("Standby stage %d: %s"),Stage,*Why));
        return true;
    }
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    double Deadline{};
    int32 Stage{};
    uint64 Run{},Generation{},ReboundToken{};
    bool bCommittedStandby{};
    FPreparedRevisitLayout Original,Rebuilt;
    FEnvironmentRuntime Prefix;
    experiment::EnvironmentOutcome Sealed;
};

bool Start(FAutomationTestBase& Test,bool bRead,bool bStandby=false)
{
    FString Id,UserDir;
    FGuid Token;
    const auto Saved=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir());
    if (!FParse::Value(FCommandLine::Get(),TEXT("ExperimentTestRun="),Id) ||
        !FGuid::ParseExact(Id,EGuidFormats::Digits,Token) || !Token.IsValid() ||
        !FParse::Value(FCommandLine::Get(),TEXT("UserDir="),UserDir) || UserDir.IsEmpty() ||
        !FPaths::IsUnderDirectory(Saved,FPaths::ConvertRelativePathToFull(UserDir))) return false;
    const auto Receipt=Saved/(TEXT("Town-")+Id+TEXT(".txt"));
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || Context.WorldType!=EWorldType::Game || !World->GetGameViewport()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
        {
            if (!bRead && !QueueMagicRescueToSkip(Test,**It)) return false;
            if (bStandby)
            {
                ADD_LATENT_AUTOMATION_COMMAND(FRestoreStandby(Test,**It));
            }
            else
            {
                ADD_LATENT_AUTOMATION_COMMAND(FRestoreTown(Test,**It,Receipt,bRead));
            }
            return true;
        }
    }
    return false;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRollbackFirstRevisit,"UEgame.B09.EraRecovery.Rollback",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
bool FRollbackFirstRevisit::RunTest(const FString&) { return EraRecovery::Start(*this,false); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FColdRevisit,"UEgame.B09.EraRecovery.Resume",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
bool FColdRevisit::RunTest(const FString&) { return EraRecovery::Start(*this,true); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStandbyRevisit,"UEgame.B09.EraRecovery.Standby",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
bool FStandbyRevisit::RunTest(const FString&) { return EraRecovery::Start(*this,false,true); }
#endif
