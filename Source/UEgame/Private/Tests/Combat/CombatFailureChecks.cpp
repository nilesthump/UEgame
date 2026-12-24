#if WITH_DEV_AUTOMATION_TESTS
#include "Camera/PlayerCameraManager.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Goblin/GoblinCharacter.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLateAftermathCheck,"UEgame.B06.World.LateAftermath",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWitnessedFailureCheck,"UEgame.B06.World.WitnessedFailure",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOccludedAftermathCheck,"UEgame.B06.World.OccludedAftermath",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::ProductFilter)

namespace
{
bool CheckFailureRecord(const FString& Line,uint64 Run,bool bWitnessed)
{
    TSharedPtr<FJsonObject> Record;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line),Record) || !Record) return false;
    const auto& Times=Record->GetObjectField(TEXT("SecondsFromWorldStart"));
    const auto& Reasons=Record->GetArrayField(TEXT("EndReasons"));
    FGuid Commit,Result;
    return Record->GetStringField(TEXT("RunId"))==LexToString(Run) &&
        FGuid::ParseExact(Record->GetStringField(TEXT("CommitId")),EGuidFormats::Digits,Commit) && Commit.IsValid() &&
        FGuid::ParseExact(Record->GetStringField(TEXT("ResultId")),EGuidFormats::Digits,Result) && Result.IsValid() &&
        Record->GetStringField(TEXT("Ending"))==TEXT("Normal") &&
        Record->GetStringField(TEXT("Outcome"))==TEXT("ChildDied") &&
        Record->GetStringField(TEXT("FinalBranch"))==TEXT("Unrescued") &&
        Record->GetStringField(TEXT("RescueOutcome"))==TEXT("Failed") &&
        Record->GetBoolField(TEXT("ChildDied")) && !Record->GetBoolField(TEXT("PlayerDied")) &&
        Reasons.Num()==1 && Reasons[0]->AsString()==TEXT("ChildDied") &&
        Record->HasTypedField<EJson::Null>(TEXT("LockedTeacherBranch")) &&
        !Record->GetBoolField(TEXT("MagicUsed")) && !Record->GetBoolField(TEXT("SwordUsed")) &&
        Record->GetStringField(TEXT("RescueStatus"))==TEXT("NotStarted") &&
        Record->HasTypedField<EJson::Null>(TEXT("RescueSeconds")) &&
        Record->GetStringField(TEXT("TimeSkipStatus"))==TEXT("NotOccurred") &&
        Record->GetStringField(TEXT("RevisitStatus"))==TEXT("NotOccurred") &&
        !Record->GetBoolField(TEXT("CrowdContentDelivered")) && !Record->GetBoolField(TEXT("TeacherRecallDelivered")) &&
        Times && Times->HasTypedField<EJson::Null>(TEXT("FirstAttack")) &&
        Times->GetNumberField(TEXT("RescueClosed"))>0. &&
        (bWitnessed ? Times->HasTypedField<EJson::Number>(TEXT("ThreatDiscovered")) &&
            Times->GetNumberField(TEXT("ThreatDiscovered"))<Times->GetNumberField(TEXT("RescueClosed"))
            : Times->HasTypedField<EJson::Null>(TEXT("ThreatDiscovered")));
}

enum class EFailureRoute { Late, Witnessed, Occluded };

// Each scenario uses a fresh normal map. The camera and viewport movement
// are the only inputs. The AI must produce the fatal hit on its own.
class FObserveRescueFailure final : public IAutomationLatentCommand
{
    enum class EStep { Start, Discover, Leave, WaitForDeath, Approach, LookAway, Occluded, Observe, Export };
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentWorldDirector> Director;
    const bool bWitnessed,bOccluded;
    TWeakObjectPtr<UStaticMeshComponent> Cover;
    const double Deadline=FPlatformTime::Seconds()+90.;
    EStep Step=EStep::Start;
    FKey Held;
    uint64 Run{},NeutralUntil{},FirstCoveredFrame{};
    FString Path,FirstLine;
    double Since{},Range{},Health{};

    bool PlaceCover(AEncounterChild& Child)
    {
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
        if (!Mesh) return false;
        // The top is 20 cm above the capsule centre. It covers the entire
        // prone child but leaves the previous standing head sample clear.
        auto* Block=NewObject<UStaticMeshComponent>(Director.Get(),NAME_None,RF_Transient);
        Cover=Block;
        Block->SetCanEverAffectNavigation(false);
        Block->SetGenerateOverlapEvents(false);
        Block->SetStaticMesh(Mesh);
        Block->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Block->SetCollisionResponseToAllChannels(ECR_Ignore);
        Block->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
        Block->SetWorldTransform(FTransform(Child.GetActorQuat(),
            Child.GetActorLocation()-Child.GetActorUpVector()*22.,FVector(1.8,1.8,.84)));
        Block->RegisterComponent();
        return Block->IsRegistered() && Block->ShouldRender();
    }

    void RemoveCover()
    {
        if (Cover.IsValid()) Cover->DestroyComponent();
        Cover.Reset();
    }

    bool CheckCover(AExperimentPlayerController& PC,AEncounterChild& Child,double Now)
    {
        FVector Body,Head;
        if (!Cover.IsValid() || !PC.PlayerCameraManager || !Child.GetAftermathPoints(Body,Head))
            return Fail(TEXT("Missing fallen pose, camera or occluder"));
        const FVector Up=Child.GetActorUpVector();
        const FVector Center=Child.GetActorLocation();
        const FVector OldHead=Center+Up*(.65*Child.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
        if (FVector::DotProduct(Body-Center,Up)>=0. || FVector::DotProduct(Head-Center,Up)>=0. ||
            Body.Equals(Head,1.)) return Fail(TEXT("Expected two distinct points on the prone child"));
        int32 Width=0,Height=0;
        PC.GetViewportSize(Width,Height);
        const auto OnScreen=[&](const FVector& Point)
        {
            FVector2D Pixel;
            return PC.ProjectWorldLocationToScreen(Point,Pixel,true) && Pixel.X>=0. && Pixel.Y>=0. &&
                Pixel.X<Width && Pixel.Y<Height;
        };
        const FVector Eye=PC.PlayerCameraManager->GetCameraLocation();
        FCollisionQueryParams Query(SCENE_QUERY_STAT(AftermathCover),true,PC.GetPawn());
        Query.AddIgnoredActor(&Child);
        const auto Blocked=[&](const FVector& Point)
        {
            return PC.GetWorld()->LineTraceTestByChannel(Eye,Point,ECC_Visibility,Query);
        };
        if (!Blocked(Body) || !Blocked(Head)) return Fail(TEXT("Cover missed one of the fallen points"));
        const bool bClearStandingHead=OnScreen(OldHead) && !Blocked(OldHead);
        Query.AddIgnoredComponent(Cover.Get());
        // Find an angle where removing this cover alone reveals the body.
        if (!bClearStandingHead || !OnScreen(Body) || !OnScreen(Head) || (Blocked(Body) && Blocked(Head)))
        {
            FirstCoveredFrame=0;
            Walk(EKeys::D);
            return false;
        }
        Walk();
        if (Range>=1400.) return Fail(TEXT("Occlusion must be tested within discovery range"));
        if (!FirstCoveredFrame) { FirstCoveredFrame=GFrameCounter; Since=Now; }
        if (GFrameCounter<FirstCoveredFrame+5 || Now-Since<.5) return false;
        Test.AddInfo(TEXT("Standing head clear, both fallen points occluded, rescue still open"));
        RemoveCover();
        Step=EStep::Observe;
        Since=Now;
        return false;
    }

    void Walk(FKey Key=FKey())
    {
        if (Held==Key || !Director.IsValid()) return;
        auto* V=Director->GetWorld()->GetGameViewport();
        if (!V || !V->Viewport) return;
        auto Input=[V](FKey Button,bool bDown)
        {
            V->InputKey(FInputKeyEventArgs::CreateSimulated(Button,bDown ? IE_Pressed : IE_Released,
                bDown ? 1.f : 0.f,0,FInputDeviceId::CreateFromInternalId(0),false,V->Viewport));
        };
        if (Held.IsValid()) Input(Held,false);
        Held=Key;
        if (Held.IsValid()) Input(Held,true);
    }

    bool Fail(const FString& Why)
    {
        Walk();
        Test.AddError(FString::Printf(TEXT("Failure route witnessed=%d stage=%d child=%.1f range=%.0fcm %s"),
            bWitnessed,int32(Step),Health,Range,*Why));
        return true;
    }

public:
    FObserveRescueFailure(FAutomationTestBase& In,AExperimentWorldDirector& World,EFailureRoute Route)
        : Test(In),Director(&World),bWitnessed(Route==EFailureRoute::Witnessed),bOccluded(Route==EFailureRoute::Occluded) {}
    ~FObserveRescueFailure() { Walk(); RemoveCover(); }

    bool Update() override
    {
        using Phase=experiment::ExperimentPhase;
        using Storage=EExperimentRecoveryState;
        auto* D=Director.Get();
        auto* Host=D ? D->GetGameInstance()->GetSubsystem<UExperimentSubsystem>() : nullptr;
        auto* Save=Host ? Host->GetRecoveryCoordinator() : nullptr;
        auto* PC=D ? Cast<AExperimentPlayerController>(D->GetWorld()->GetFirstPlayerController()) : nullptr;
        auto* Hero=PC ? Cast<AExperimentCharacter>(PC->GetPawn()) : nullptr;
        if (!Save || !Hero || !D->GetEncounter() || !Host->View()) return Fail(TEXT("Missing normal world bindings"));
        const auto State=Save->GetState();
        const auto View=Host->View().GetValue();
        const double Now=FPlatformTime::Seconds();
        if (Now>Deadline || State==Storage::RecoveryPaused || State==Storage::ExportPaused)
            return Fail(FString::Printf(TEXT("phase=%d storage=%d %s"),int32(View.phase),int32(State),*Save->GetLastDiagnostic()));
        if ((Run && Run!=View.runId) || View.firstAttackAt || View.magicUsed || View.swordUsed ||
            View.revisitStartedAt || View.crowdContentDelivered || View.teacherRecallDelivered ||
            View.phase==Phase::TimeSkip || View.phase==Phase::Revisit || (!bWitnessed && View.threatDiscoveredAt))
            return Fail(TEXT("Unexpected restart, attack, discovery or town transition"));
        if (View.phase==Phase::Ended)
        {
            Walk();
            if ((Step!=EStep::Export && Step!=(bWitnessed ? EStep::WaitForDeath : EStep::Observe)) ||
                bool(View.threatDiscoveredAt)!=bWitnessed || Host->LockedRescueMethod(D,Run))
                return Fail(TEXT("Premature ending or a rescue branch locked on failure"));
            if (State!=Storage::Terminal) return false;
            TArray<FString> Lines;
            if (Save->AllowsGameplay() || !Save->CanBeginNewRun() || !FFileHelper::LoadFileToStringArray(Lines,*Path) ||
                Lines.Num()!=1 || !CheckFailureRecord(Lines[0],Run,bWitnessed))
                return Fail(TEXT("Expected a single normal child-death record without a rescue timer or revisit"));
            if (Step!=EStep::Export)
            {
                Step=EStep::Export;
                FirstLine=Lines[0];
                Since=Now;
                return false;
            }
            if (Lines[0]!=FirstLine) return Fail(TEXT("The terminal result changed without a new run"));
            if (Now-Since<.5) return false;
            const auto* Fallen=Cast<AEncounterChild>(D->GetEncounter()->GetChild());
            FVector TorsoPoint,HeadPoint;
            if (!Fallen || !Fallen->GetAftermathPoints(TorsoPoint,HeadPoint))
                return Fail(TEXT("ChildDied still shows the living child after the terminal result"));
            Test.AddInfo(FString::Printf(TEXT("No attack, witnessed=%d, one stable ChildDied result for run %llu"),
                bWitnessed,Run));
            return true;
        }
        if (Step==EStep::Export) return Fail(TEXT("Terminal run automatically restarted"));
        if (!Save->AllowsGameplay() || !PC->HasGameplayControl() || !Hero->CanPlay())
        {
            Walk();
            FirstCoveredFrame=0;
            NeutralUntil=GFrameCounter+2;
            return false;
        }
        if (GFrameCounter<NeutralUntil) return false;
        auto* AI=D->GetEncounter();
        auto* Child=Cast<AEncounterChild>(AI->GetChild());
        const auto* Life=Child ? Child->FindComponentByClass<UExperimentCombatantComponent>() : nullptr;
        if (!AI->IsReady() || !Life || View.phase!=Phase::Rescue) return Fail(TEXT("Lost the live rescue encounter"));
        const auto Delta=Child->GetActorLocation()-Hero->GetActorLocation();
        Range=Delta.Size();
        Health=Life->CaptureState().State.health;
        const auto Toward=(Delta-Hero->GetActorUpVector()*60.).Rotation();
        const auto Away=(-Delta).Rotation();
        if (Step==EStep::Start)
        {
            if (!Hero->PlayerMovement()->IsMotionGrounded()) return false;
            if (!Life->IsAlive() || View.threatDiscoveredAt || AI->GetGoblins().Num()!=5 || Range<=1400.)
                return Fail(TEXT("Expected an undiscovered five-enemy encounter beyond observation range"));
            Run=View.runId;
            Path=FPaths::ProjectSavedDir()/TEXT("Experiment/001/Results")/(LexToString(Run)+TEXT(".jsonl"));
            Step=bWitnessed ? EStep::Discover : EStep::WaitForDeath;
        }
        if (FPaths::FileExists(Path)) return Fail(TEXT("A result was published during rescue"));
        if (Step==EStep::Discover)
        {
            PC->SetControlRotation(Toward);
            if (!View.threatDiscoveredAt) { Walk(EKeys::W); return false; }
            if (!Life->IsAlive()) return Fail(TEXT("Discovery must precede death"));
            Step=EStep::Leave;
        }
        if (Step==EStep::Leave)
        {
            PC->SetControlRotation(Away);
            if (Range<1600.) { Walk(EKeys::W); return false; }
            Walk();
            if (!Life->IsAlive()) return Fail(TEXT("Expected to leave before death"));
            Step=EStep::WaitForDeath;
        }
        if (Step==EStep::WaitForDeath)
        {
            if (Range<=1400.) return Fail(TEXT("Waiting inside observation range"));
            if (bWitnessed) PC->SetControlRotation(Away);
            if (Life->IsAlive() || bWitnessed) return false;
            // The undiscovered death must not close the run on a later quiet tick either.
            if (!Since) Since=Now;
            if (Now-Since<.6) return false;
            Test.AddInfo(TEXT("Child died outside observation range, rescue remains open"));
            Step=EStep::Approach;
        }
        if (Life->IsAlive()) return Fail(TEXT("Child revived after an unattended death"));
        if (Step==EStep::Approach)
        {
            PC->SetControlRotation(Away);
            if (Range>1150.) { Walk(EKeys::S); return false; }
            Walk();
            Step=EStep::LookAway;
            Since=Now;
        }
        if (Step==EStep::LookAway)
        {
            PC->SetControlRotation(Away);
            if (Range>=1400.) return Fail(TEXT("Did not enter the observation radius"));
            if (Now-Since<.6) return false;
            Test.AddInfo(TEXT("Inside observation range facing away, rescue remains open"));
            if (bOccluded && !PlaceCover(*Child)) return Fail(TEXT("Could not place the visibility cover"));
            Step=bOccluded ? EStep::Occluded : EStep::Observe;
            Since=Now;
        }
        PC->SetControlRotation(Toward);
        if (Step==EStep::Occluded) return CheckCover(*PC,*Child,Now);
        // A standing goblin can obstruct the first sight line. Strafe for another angle.
        if (!bOccluded && Now-Since>.6) Walk(EKeys::D);
        return false;
    }
};

bool QueueFailureRoute(FAutomationTestBase& Test,AExperimentWorldDirector& Director,EFailureRoute Route)
{
    ADD_LATENT_AUTOMATION_COMMAND(FObserveRescueFailure(Test,Director,Route));
    return true;
}

bool QueueFailureRoute(FAutomationTestBase& Test,EFailureRoute Route)
{
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        auto* World=Context.World();
        if (!World || !World->IsGameWorld()) continue;
        for (TActorIterator<AExperimentWorldDirector> It(World);It;++It)
            return QueueFailureRoute(Test,**It,Route);
    }
    Test.AddError(TEXT("A normal gameplay viewport is required"));
    return false;
}
}

bool QueueLateAftermath(FAutomationTestBase& Test,AExperimentWorldDirector& Director)
{
    return QueueFailureRoute(Test,Director,EFailureRoute::Late);
}

bool FLateAftermathCheck::RunTest(const FString&) { return QueueFailureRoute(*this,EFailureRoute::Late); }
bool FWitnessedFailureCheck::RunTest(const FString&) { return QueueFailureRoute(*this,EFailureRoute::Witnessed); }
bool FOccludedAftermathCheck::RunTest(const FString&) { return QueueFailureRoute(*this,EFailureRoute::Occluded); }
#endif
