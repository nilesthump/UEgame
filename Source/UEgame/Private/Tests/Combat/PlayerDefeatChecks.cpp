#if WITH_DEV_AUTOMATION_TESTS
#include "Combat/ExperimentCombatantComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "HAL/FileManager.h"
#include "InputAction.h"
#include "InputKeyEventArgs.h"
#include "InputMappingContext.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "World/Player/ExperimentPlayerController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerDefeatCheck,"UEgame.B06.World.PlayerDefeat",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
bool MatchesPlayerDefeat(const FString& Line,const experiment::ExperimentViewProjection& View)
{
    TSharedPtr<FJsonObject> Record;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line),Record) || !Record ||
        !View.worldStartedAt || !View.threatDiscoveredAt || !View.firstAttackAt) return false;
    const auto& Times=Record->GetObjectField(TEXT("SecondsFromWorldStart"));
    const auto& Reasons=Record->GetArrayField(TEXT("EndReasons"));
    const double First=View.firstAttackAt->realSeconds-View.worldStartedAt->realSeconds;
    const double Seen=View.threatDiscoveredAt->realSeconds-View.worldStartedAt->realSeconds;
    const double Duration=Record->GetNumberField(TEXT("RescueSeconds"));
    FGuid Commit,Result;
    return Record->GetStringField(TEXT("RunId"))==LexToString(View.runId) &&
        FGuid::ParseExact(Record->GetStringField(TEXT("CommitId")),EGuidFormats::Digits,Commit) && Commit.IsValid() &&
        FGuid::ParseExact(Record->GetStringField(TEXT("ResultId")),EGuidFormats::Digits,Result) && Result.IsValid() &&
        Record->GetStringField(TEXT("Ending"))==TEXT("Normal") &&
        Record->GetStringField(TEXT("Outcome"))==TEXT("PlayerDied") &&
        Record->GetStringField(TEXT("FinalBranch"))==TEXT("Unrescued") &&
        Record->GetStringField(TEXT("RescueOutcome"))==TEXT("Failed") &&
        Record->GetBoolField(TEXT("PlayerDied")) && !Record->GetBoolField(TEXT("ChildDied")) &&
        Reasons.Num()==1 && Reasons[0]->AsString()==TEXT("PlayerDied") &&
        Record->HasTypedField<EJson::Null>(TEXT("LockedTeacherBranch")) &&
        Record->GetBoolField(TEXT("SwordUsed")) && !Record->GetBoolField(TEXT("MagicUsed")) &&
        Record->GetStringField(TEXT("RescueStatus"))==TEXT("Completed") &&
        Record->GetStringField(TEXT("TimeSkipStatus"))==TEXT("NotOccurred") &&
        Record->GetStringField(TEXT("RevisitStatus"))==TEXT("NotOccurred") &&
        !Record->GetBoolField(TEXT("CrowdContentDelivered")) && !Record->GetBoolField(TEXT("TeacherRecallDelivered")) &&
        Times && Seen>=0. && First>=Seen && Duration>0. &&
        FMath::IsNearlyEqual(Times->GetNumberField(TEXT("ThreatDiscovered")),Seen,1.e-5) &&
        FMath::IsNearlyEqual(Times->GetNumberField(TEXT("FirstAttack")),First,1.e-5) &&
        FMath::IsNearlyEqual(Times->GetNumberField(TEXT("RescueClosed")),First+Duration,1.e-5) &&
        FMath::IsNearlyEqual(Times->GetNumberField(TEXT("AttemptEnded")),First+Duration,1.e-5);
}

// Use only viewport input. One swing out of reach should draw the group off the
// child. After that the player stands still through the actual enemy attacks.
class FPlayPlayerDefeat final : public IAutomationLatentCommand
{
    enum class EStep { Start, Approach, Swing, WaitForHits, Export };
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    const double Deadline=FPlatformTime::Seconds()+90.;
    EStep Step=EStep::Start;
    FKey Held,Sword;
    uint64 Run{};
    double Health{},ExportedAt{};
    int32 NonfatalHits{};
    FString FirstLine;

    void Press(FKey Key=FKey())
    {
        if (Held==Key || !Director.IsValid()) return;
        auto* V=Director->GetWorld()->GetGameViewport();
        if (!V || !V->Viewport) return;
        const auto Send=[V](FKey Button,bool Down)
        {
            V->InputKey(FInputKeyEventArgs::CreateSimulated(Button,Down ? IE_Pressed : IE_Released,
                Down ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,V->Viewport));
        };
        if (Held.IsValid()) Send(Held,false);
        Held=Key;
        if (Held.IsValid()) Send(Held,true);
    }

    bool Fail(const FString& Message)
    {
        Press();
        Test.AddError(FString::Printf(TEXT("Player defeat run=%llu stage=%d health=%.1f nonfatal=%d %s"),
            Run,int32(Step),Health,NonfatalHits,*Message));
        return true;
    }

public:
    FPlayPlayerDefeat(FAutomationTestBase& In,AExperimentWorldDirector& World) : Test(In),Director(&World) {}
    ~FPlayPlayerDefeat() { Press(); }

    bool Update() override
    {
        using Phase=experiment::ExperimentPhase;
        using Target=experiment::EncounterTarget;
        using Storage=EExperimentRecoveryState;
        auto* D=Director.Get();
        auto* Host=D ? D->GetGameInstance()->GetSubsystem<UExperimentSubsystem>() : nullptr;
        auto* Save=Host ? Host->GetRecoveryCoordinator() : nullptr;
        auto* PC=D ? Cast<AExperimentPlayerController>(D->GetWorld()->GetFirstPlayerController()) : nullptr;
        auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        auto* AI=D ? D->GetEncounter() : nullptr;
        if (!Hero || !Save || !AI || !Host->View()) return Fail(TEXT("Missing world bindings"));
        const auto View=Host->View().GetValue();
        const auto State=Save->GetState();
        const double Now=FPlatformTime::Seconds();
        if (Now>Deadline || State==Storage::RecoveryPaused || State==Storage::ExportPaused)
            return Fail(FString::Printf(TEXT("phase=%d storage=%d target=%d %s"),
                int32(View.phase),int32(State),int32(AI->ReadTarget().target),*Save->GetLastDiagnostic()));
        if ((Run && Run!=View.runId) || View.recoveryGeneration || View.magicUsed ||
            View.phase==Phase::TimeSkip || View.phase==Phase::Revisit || View.revisitStartedAt ||
            View.crowdContentDelivered || View.teacherRecallDelivered || Host->LockedRescueMethod(D,View.runId))
            return Fail(TEXT("Unexpected restart, magic or town transition"));
        if (Step==EStep::Start && (!Hero->CanPlay() || !PC->HasGameplayControl() ||
            !Hero->PlayerMovement()->IsMotionGrounded())) return false;
        auto* Child=AI->GetChild();
        const auto* Life=Hero->FindComponentByClass<UExperimentCombatantComponent>();
        const auto* ChildLife=Child ? Child->FindComponentByClass<UExperimentCombatantComponent>() : nullptr;
        if (!Life || !ChildLife || !ChildLife->IsAlive()) return Fail(TEXT("Expected the child to survive"));
        if (View.phase==Phase::Ended)
        {
            Press();
            if ((Step!=EStep::WaitForHits && Step!=EStep::Export) || Life->IsAlive() || !NonfatalHits ||
                !View.firstAttackAt || !View.swordUsed || Hero->CanPlay())
                return Fail(TEXT("Expected enemy damage followed by a fatal hit and disabled gameplay"));
            if (State!=Storage::Terminal) return false;
            const FString Folder=FPaths::ProjectSavedDir()/TEXT("Experiment/001/Results");
            TArray<FString> Files,Lines;
            IFileManager::Get().FindFiles(Files,*(Folder/TEXT("*.jsonl")),true,false);
            if (Save->AllowsGameplay() || !Save->CanBeginNewRun() || Files.Num()!=1 ||
                Files[0]!=LexToString(Run)+TEXT(".jsonl") ||
                !FFileHelper::LoadFileToStringArray(Lines,*(Folder/Files[0])) || Lines.Num()!=1)
                return Fail(TEXT("Expected one result file containing one record"));
            if (Step!=EStep::Export)
            {
                if (!MatchesPlayerDefeat(Lines[0],View)) return Fail(TEXT("Incorrect failure, method or timing"));
                FirstLine=Lines[0];
                ExportedAt=Now;
                Step=EStep::Export;
                return false;
            }
            if (FirstLine!=Lines[0]) return Fail(TEXT("Terminal record changed"));
            if (Now-ExportedAt<.5) return false;
            Test.AddInfo(FString::Printf(TEXT("Run %llu sustained %d nonfatal health drops, then one stable PlayerDied result"),
                Run,NonfatalHits));
            return true;
        }
        if (Step==EStep::Export || View.phase!=Phase::Rescue || !AI->IsReady())
            return Fail(TEXT("Lost the active rescue or automatically restarted"));
        const double Current=Life->CaptureState().State.health;
        if (Step==EStep::Start)
        {
            if (!View.runId || View.threatDiscoveredAt || View.firstAttackAt || View.swordUsed ||
                !Life->IsAlive() || AI->GetGoblins().Num()!=5 || AI->ReadTarget().target!=Target::Child)
                return Fail(TEXT("Expected a fresh five-enemy encounter"));
            Run=View.runId;
            Health=Current;
            const auto* Config=Hero->GetPlayerConfig();
            if (!Config || !Config->Gameplay) return Fail(TEXT("Missing gameplay mapping"));
            for (const auto& Mapping:Config->Gameplay->GetMappings())
                if (!Mapping.Key.IsGamepadKey() && Mapping.Action==Config->Action(TEXT("Horizontal")))
                    Sword=Mapping.Key;
            if (!Sword.IsValid()) return Fail(TEXT("Missing horizontal swing mapping"));
            Step=EStep::Approach;
        }
        if (Step==EStep::Approach)
        {
            if (!Save->AllowsGameplay() || !PC->HasGameplayControl()) { Press(); return false; }
            if (!View.threatDiscoveredAt) { Press(EKeys::W); return false; }
            if (View.firstAttackAt || View.swordUsed || Current!=Health)
                return Fail(TEXT("Expected discovery before the first attack and any damage"));
            Press(Sword);
            Step=EStep::Swing;
            return false;
        }
        Press();
        if (Step==EStep::Swing)
        {
            if (!View.swordUsed) return false;
            if (!View.firstAttackAt || AI->ReadTarget().target!=Target::Player || !AI->ReadTarget().lastDirected)
                return Fail(TEXT("Directed swing did not start the timer and draw the group"));
            Step=EStep::WaitForHits;
        }
        for (auto* Enemy:AI->GetGoblins())
        {
            const auto* EnemyLife=Enemy->FindComponentByClass<UExperimentCombatantComponent>();
            if (!EnemyLife || !EnemyLife->IsAlive()) return Fail(TEXT("The opening sword swing must miss"));
        }
        if (Current>Health || !View.firstAttackAt || !View.swordUsed || AI->ReadTarget().target!=Target::Player)
            return Fail(TEXT("Lost the directed attack, target or damage history"));
        if (Current<Health && Current>0.) ++NonfatalHits;
        Health=Current;
        return false;
    }
};
}

bool FPlayerDefeatCheck::RunTest(const FString&)
{
    FString Dir;
    if (!FParse::Value(FCommandLine::Get(),TEXT("UserDir="),Dir) || Dir.IsEmpty() ||
        !FPaths::IsUnderDirectory(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()),
            FPaths::ConvertRelativePathToFull(Dir)))
    {
        AddError(TEXT("The defeat test requires an isolated save directory"));
        return false;
    }
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || Context.WorldType!=EWorldType::Game || !World->GetGameViewport()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
        {
            ADD_LATENT_AUTOMATION_COMMAND(FPlayPlayerDefeat(*this,**It));
            return true;
        }
    }
    AddError(TEXT("A normal gameplay viewport is required"));
    return false;
}
#endif
