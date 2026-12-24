#if WITH_DEV_AUTOMATION_TESTS
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Spherical/SphericalMinimapRig.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerInputCheck, "UEgame.B05.World.PlayerInput",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace
{
bool HasPlayerSilhouette(const AExperimentCharacter& Pawn,bool bVisible)
{
    const auto* Body=Pawn.GetSilhouetteForTest();
    if (!Body || !Body->IsRegistered() || Body->GetAttachParent()!=Pawn.GetCapsuleComponent() ||
        Body->IsVisible()!=bVisible || Body->GetNumChildrenComponents()<8) return false;
    for (int32 I=0;I<Body->GetNumChildrenComponents();++I)
    {
        const auto* Piece=Cast<UStaticMeshComponent>(Body->GetChildComponent(I));
        if (!Piece || !Piece->IsRegistered() || !Piece->GetStaticMesh() || !Piece->GetMaterial(0) ||
            Piece->IsVisible()!=bVisible || Piece->GetGenerateOverlapEvents() || Piece->CanEverAffectNavigation() ||
            Piece->GetCollisionEnabled()!=ECollisionEnabled::NoCollision) return false;
    }
    return true;
}

class FDrivePlayerInput final : public IAutomationLatentCommand
{
public:
    FDrivePlayerInput(FAutomationTestBase& TestIn,AExperimentPlayerController& ControllerIn)
        : Test(TestIn),Controller(&ControllerIn),Deadline(FPlatformTime::Seconds()+50.) {}
    ~FDrivePlayerInput()
    {
        if (BoomStop.IsValid()) BoomStop->DestroyComponent();
        if (!Controller.IsValid()) return;
        if (Step>30) Controller->SetControlRotation(BeforePitch);
        CancelHeldKeys();
        Axis(EKeys::Gamepad_LeftX,0);
        Axis(EKeys::Gamepad_RightX,0);
        if (Character.IsValid())
        {
            Character->SampleCombat = MoveTemp(OriginalSample);
            Character->SampleStatus = MoveTemp(OriginalStatus);
            Character->ConsumeAttack = MoveTemp(OriginalConsumer);
            Character->ConsumeLanding = MoveTemp(OriginalLanding);
        }
    }
    bool Update() override
    {
        if (!Controller.IsValid() || FPlatformTime::Seconds()>Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Timed out or lost normal control in player input stage %d"),Step));
            return true;
        }
        if (GFrameCounter < NextFrame || Controller->GetWorld()->GetTimeSeconds() < MapUpdateTime) return false;
        auto* PC = Controller.Get();
        if (!Step) {
            if (!PC->IsPlayerControlReady()) return false;
            auto* C = Cast<AExperimentCharacter>(PC->GetPawn());
            if (!C || !C->CanPlay() || !C->PlayerMovement()->IsMotionGrounded()) return false;
            auto* V = C->GetWorld()->GetGameViewport();
            if (!Test.TestTrue(TEXT("The real game viewport routes simulated keys to this local player"),
                V && V->Viewport && GEngine->GetLocalPlayerFromInputDevice(V,Device)==PC->GetLocalPlayer())) return true;
            TArray<AExperimentCharacter*> Actors;
            for (TActorIterator<AExperimentCharacter> It(C->GetWorld());It;++It) Actors.Add(*It);
            TInlineComponentArray<UCharacterMovementComponent*> Movement;
            C->GetComponents(Movement);
            Test.TestTrue(TEXT("Normal GameMode owns one possessed character and one capsule movement component"),
                Actors.Num()==1 && Movement.Num()==1 &&
                C->PlayerMovement()->UpdatedComponent==C->GetCapsuleComponent());
            Test.TestTrue(TEXT("The initial third-person body is visible and entirely cosmetic"),
                HasPlayerSilhouette(*C,true));
            Character = C;
            OriginalSample = C->SampleCombat;
            OriginalStatus = C->SampleStatus;
            OriginalConsumer = C->ConsumeAttack;
            OriginalLanding = C->ConsumeLanding;
            C->SampleCombat.BindLambda([this](const FSphericalMotionKey&) { return FPlayerCombatSnapshot{true,bStagger,true,{}}; });
            C->SampleStatus.BindLambda([this](const FSphericalMotionKey&) { return FPlayerCombatStatus{true,bStagger}; });
            C->ConsumeAttack.BindLambda([this](const FPlayerAttackIntent& Intent) {
                Attacks.Add(Intent);
                const auto* Camera=Cast<AExperimentPlayerCameraManager>(Controller->PlayerCameraManager);
                const auto& POV=Camera->GetCameraCacheView();
                Test.TestTrue(TEXT("Every emitted request uses the final rendered viewpoint and current local binding"),
                    Intent.Input.run==Intent.Aim.Binding.Run && Intent.Input.inputId!=0 && Intent.ReceivedCycles &&
                    Intent.Aim.GameFrame==GFrameCounter && Intent.Aim.ViewSerial==Camera->GetViewSerial() &&
                    Intent.Aim.Origin.Equals(POV.Location,.01) && Intent.Aim.Direction.Equals(POV.Rotation.Vector(),.0001));
                return true;
            });
            C->ConsumeLanding.BindLambda([this](const FPlayerLanding& L) { Landings.Add(L); });
            Start = C->GetActorLocation();
            Send(EKeys::W,true);
        } else if (Step==1) {
            if (FVector::Dist(Character->GetActorLocation(),Start)<12.) return false;
            Test.TestEqual(TEXT("Keyboard defaults to the configured jog"),Character->PlayerMovement()->MaxWalkSpeed,
                Character->GetPlayerConfig()->Locomotion.JogSpeed);
            Send(EKeys::W,false);
            Send(EKeys::V,true);
            Send(EKeys::LeftMouseButton,true);
        } else if (Step==2) {
            if (!Test.TestTrue(TEXT("Keyboard view switch followed by sword uses the newly active first-person camera"),
                Attacks.Num()==1 && Attacks[0].Attack==EPlayerAttack::Horizontal && Attacks[0].Aim.bFirstPerson)) return true;
            Test.TestTrue(TEXT("First-person aiming hides all body pieces"),HasPlayerSilhouette(*Character.Get(),false));
            Send(EKeys::V,false);
            Send(EKeys::LeftMouseButton,false);
            Send(EKeys::One,true);
            Send(EKeys::Gamepad_LeftShoulder,true);
            Send(EKeys::Gamepad_RightShoulder,true);
        } else if (Step==3) {
            Test.TestTrue(TEXT("Both independent gestures aim while held, without emitting an attack"),
                PC->IsAiming(EPlayerAttack::Fireball) && PC->IsAiming(EPlayerAttack::Rock) && Attacks.Num()==1);
            Send(EKeys::One,false);
            Send(EKeys::Gamepad_RightShoulder,false);
        } else if (Step==4) {
            if (!Test.TestTrue(TEXT("Only the spell whose final source was released fires"),
                Attacks.Num()==2 && Attacks.Last().Attack==EPlayerAttack::Rock && PC->IsAiming(EPlayerAttack::Fireball))) return true;
            Send(EKeys::Gamepad_RightThumbstick,true);
            Send(EKeys::Gamepad_LeftShoulder,false);
        } else if (Step==5) {
            if (!Test.TestTrue(TEXT("Gamepad release after switching back is one shot with the new third-person ray"),
                Attacks.Num()==3 && Attacks.Last().Attack==EPlayerAttack::Fireball && !Attacks.Last().Aim.bFirstPerson &&
                Attacks[1].SourceOrder<Attacks[2].SourceOrder)) return true;
            Test.TestTrue(TEXT("Third-person aiming reveals the body again"),HasPlayerSilhouette(*Character.Get(),true));
            Send(EKeys::Gamepad_RightThumbstick,false);
            Send(EKeys::One,true);
            Send(EKeys::One,false);
        } else if (Step==6) {
            if (!Test.TestTrue(TEXT("Press and release between input evaluations preserves one short spell"),Attacks.Num()==4)) return true;
            Send(EKeys::Two,true);
        } else if (Step==7) {
            Test.TestTrue(TEXT("Rock gesture precedes map interruption"),PC->IsAiming(EPlayerAttack::Rock));
            Send(EKeys::M,true);
        } else if (Step==8) {
            Test.TestTrue(TEXT("Map inspect cancels aim and keeps world running"),PC->IsMapInspecting() && !PC->IsPaused() &&
                !PC->IsAiming(EPlayerAttack::Rock));
            Send(EKeys::M,false);
            Send(EKeys::Two,false);
            Send(EKeys::LeftMouseButton,true);
            Send(EKeys::LeftMouseButton,false);
            Send(EKeys::Gamepad_Special_Left,true);
        } else if (Step==9) {
            if (!Test.TestTrue(TEXT("Map exit accepts gamepad toggle and does not leak gameplay clicks"),
                PC->HasGameplayControl() && Attacks.Num()==4)) return true;
            Send(EKeys::Gamepad_Special_Left,false);
            Send(EKeys::Two,true);
        } else if (Step==10) {
            Test.TestTrue(TEXT("Rearmed gesture is live before engine focus flush"),PC->IsAiming(EPlayerAttack::Rock));
            auto* Viewport = PC->GetWorld()->GetGameViewport();
            Viewport->LostFocus(Viewport->Viewport);
            Viewport->ReceivedFocus(Viewport->Viewport);
            Send(EKeys::Two,true);
            Send(EKeys::Two,false);
        } else if (Step==11) {
            if (!Test.TestTrue(TEXT("Engine flush, held-key rebuild and subsequent release produce no attack"),
                Attacks.Num()==4 && !PC->IsAiming(EPlayerAttack::Rock))) return true;
            Send(EKeys::Gamepad_RightTrigger,true);
        } else if (Step==12) {
            Test.TestTrue(TEXT("Gamepad sword maps to the same combat intent as keyboard"),Attacks.Num()==5 && Attacks.Last().Attack==EPlayerAttack::Horizontal);
            Send(EKeys::Gamepad_RightTrigger,false);
            Send(EKeys::Two,true);
        } else if (Step==13) {
            bStagger = true;
            Character->StopVoluntaryMotionForStagger();
            Send(EKeys::Two,false);
        } else if (Step==14) {
            Test.TestTrue(TEXT("Combat interruption cannot turn a held spell into an attack"),Attacks.Num()==5);
            bStagger = false;
            Axis(EKeys::Gamepad_LeftX,.85f);
            Start=Character->GetActorLocation();
        } else if (Step==15) {
            Axis(EKeys::Gamepad_LeftX,.85f);
            if (FVector::Dist(Character->GetActorLocation(),Start)<12.) return false;
            Axis(EKeys::Gamepad_LeftX,0);
            Send(EKeys::Gamepad_FaceButton_Bottom,true);
        } else if (Step==16) {
            Send(EKeys::Gamepad_FaceButton_Bottom,false);
            if (Landings.IsEmpty()) return false;
            const auto& Hit=Landings.Last();
            Test.TestTrue(TEXT("Landing delivers pre-impact inward velocity with the current actor and ordered occurrence"),
                Hit.Binding==Character->PlayerMovement()->GetMotionKey() && Hit.Occurred.Order &&
                FVector::DotProduct(Hit.IncomingVelocity,Hit.Up)<-30.);
            for (int32 I=1; I<Attacks.Num(); ++I) Test.TestTrue(TEXT("Attack identities are strictly ordered"),
                Attacks[I].SourceOrder>Attacks[I-1].SourceOrder);
            Send(EKeys::W,true);
            Send(EKeys::LeftAlt,true);
        } else if (Step==17) {
            Test.TestEqual(TEXT("Walk modifier selects the authored walking speed"),Character->PlayerMovement()->MaxWalkSpeed,
                Character->GetPlayerConfig()->Locomotion.WalkSpeed);
            Send(EKeys::LeftAlt,false);
            Send(EKeys::LeftShift,true);
        } else if (Step==18) {
            Test.TestEqual(TEXT("Run modifier selects the authored running speed"),Character->PlayerMovement()->MaxWalkSpeed,
                Character->GetPlayerConfig()->Locomotion.RunSpeed);
            Send(EKeys::W,false);
            Send(EKeys::LeftShift,false);
            Send(EKeys::M,true);
            Send(EKeys::LeftMouseButton,true);
        } else if (Step==19) {
            Send(EKeys::M,false);
            for (TActorIterator<ASphericalMinimapRig> It(PC->GetWorld());It;++It) {
                if (!It->GetRenderedTarget()) continue;
                if (auto* Part=It->FindComponentByClass<UInstancedStaticMeshComponent>()) Globe=Part->GetAttachParent();
            }
            if (!Test.TestTrue(TEXT("Inspect mode is bound to the rendered map"),PC->IsMapInspecting() && Globe.IsValid())) return true;
            MapBefore=Globe->GetComponentQuat();
            Axis(EKeys::MouseX,40.f);
            // The map samples input at 30 Hz even on a much faster game viewport.
            // Give both the blocked and the fresh drag the same render opportunity.
            MapUpdateTime=PC->GetWorld()->GetTimeSeconds()+.1;
        } else if (Step==20) {
            Test.TestTrue(TEXT("Holding a gameplay mouse button across context change cannot start a map drag"),
                Globe.IsValid() && Globe->GetComponentQuat().Equals(MapBefore));
            Send(EKeys::LeftMouseButton,false);
        } else if (Step==21) {
            Send(EKeys::LeftMouseButton,true);
            Axis(EKeys::MouseX,40.f);
            MapUpdateTime=PC->GetWorld()->GetTimeSeconds()+.1;
        } else if (Step==22) {
            Test.TestTrue(TEXT("A fresh drag and mouse motion rotate the actual minimap without a sword attack"),
                Globe.IsValid() && !Globe->GetComponentQuat().Equals(MapBefore) && Attacks.Num()==5);
            Send(EKeys::LeftMouseButton,false);
            Send(EKeys::M,true);
        } else if (Step==23) {
            Send(EKeys::M,false);
            Test.TestFalse(TEXT("The map returns to gameplay"),PC->IsMapInspecting());
            LookBefore=PC->GetControlRotation().Vector();
            Axis(EKeys::Gamepad_RightX,.05f);
        } else if (Step==24) {
            Test.TestTrue(TEXT("The stick dead zone suppresses tiny look input"),PC->GetControlRotation().Vector().Equals(LookBefore,.001));
            Axis(EKeys::Gamepad_RightX,.9f);
        } else if (Step==25) {
            Test.TestTrue(TEXT("A full analog look rotates the active camera"),!PC->GetControlRotation().Vector().Equals(LookBefore,.001));
            Axis(EKeys::Gamepad_RightX,0);
            if (!Character->PlayerMovement()->IsMotionGrounded()) return false;
            Landings.Reset();
            Send(EKeys::SpaceBar,true);
            Send(EKeys::SpaceBar,false);
        } else if (Step==26) {
            if (Character->PlayerMovement()->IsFalling()) bSawJump=true;
            if (Landings.IsEmpty()) return false;
            Test.TestTrue(TEXT("A same-batch keyboard jump takes off and lands exactly once"),
                bSawJump && Landings.Num()==1 && Landings[0].Binding==Character->PlayerMovement()->GetMotionKey());
            Send(EKeys::One,true);
        } else if (Step==27) {
            if (!Test.TestTrue(TEXT("A live gesture precedes a rebuild"),PC->IsAiming(EPlayerAttack::Fireball))) return true;
            auto* Host=ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer());
            if (!Test.TestNotNull(TEXT("Local mapping subsystem"),Host)) return true;
            Host->RequestRebuildControlMappings();
        } else if (Step==28) {
            Test.TestFalse(TEXT("Rebuilding mappings cancels the old gesture"),PC->IsAiming(EPlayerAttack::Fireball));
            Send(EKeys::One,false);
        } else if (Step==29) {
            Test.TestEqual(TEXT("Releasing the stale gesture fires nothing"),Attacks.Num(),5);
            Send(EKeys::One,true);
            Send(EKeys::One,false);
        } else if (Step==30) {
            Test.TestTrue(TEXT("Fresh same-batch input fires exactly once after the rebuild"),
                Attacks.Num()==6 && Attacks.Last().Attack==EPlayerAttack::Fireball);
            BeforePitch=PC->GetControlRotation();
            const FVector Up=Character->GetActorUpVector();
            Level=FVector::VectorPlaneProject(BeforePitch.Vector(),Up).GetSafeNormal();
            Downward=.5*Level-FMath::Sqrt(.75)*Up;
            PC->SetControlRotation(FRotationMatrix::MakeFromXZ(Downward,Up).Rotator());
        } else if (Step==31) {
            if (!Test.TestTrue(TEXT("At 60 degrees down the full-length third-person ray crosses the hidden hood"),
                CheckSight(*PC,Downward,250.,400.,true,false))) return true;
            // Retract the real spring arm via a camera-only obstacle. Neither
            // the configured arm length nor the gameplay collision is changed.
            BoomStop=NewObject<UBoxComponent>(PC);
            BoomStop->SetCanEverAffectNavigation(false);
            BoomStop->SetGenerateOverlapEvents(false);
            BoomStop->SetBoxExtent(FVector(12.,50.,50.));
            BoomStop->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            BoomStop->SetCollisionResponseToAllChannels(ECR_Ignore);
            BoomStop->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
            BoomStop->SetWorldLocationAndRotation(EyePivot()-Downward*180.,Downward.Rotation());
            BoomStop->RegisterComponent();
        } else if (Step==32) {
            if (!Test.TestTrue(TEXT("A retracted camera still hides the hood on the same sightline"),
                CheckSight(*PC,Downward,120.,190.,true,false))) return true;
            PC->SetControlRotation(FRotationMatrix::MakeFromXZ(Level,Character->GetActorUpVector()).Rotator());
            BoomStop->SetWorldLocationAndRotation(EyePivot()-Level*55.,Level.Rotation());
        } else if (Step==33) {
            if (!Test.TestTrue(TEXT("A collapsed boom hides the body even with a clear level sightline"),
                CheckSight(*PC,Level,15.,45.,false,false))) return true;
            BoomStop->DestroyComponent();
            BoomStop.Reset();
        } else if (Step==34) {
            Test.TestTrue(TEXT("A clear level sightline restores all pieces after camera obstruction"),
                CheckSight(*PC,Level,250.,400.,false,true));
            Send(EKeys::Gamepad_RightShoulder,true);
        } else if (Step==35) {
            if (!Test.TestTrue(TEXT("The simulated shoulder button is holding a live rock gesture"),
                PC->IsInputKeyDown(EKeys::Gamepad_RightShoulder) && PC->IsAiming(EPlayerAttack::Rock) &&
                Attacks.Num()==6)) return true;
            CancelHeldKeys();
        } else if (Step==36) {
            if (!Test.TestTrue(TEXT("Cleanup released the held gamepad key without committing a cast"),
                !PC->IsInputKeyDown(EKeys::Gamepad_RightShoulder) && PC->HasGameplayControl() &&
                !PC->IsAiming(EPlayerAttack::Rock) && Attacks.Num()==6)) return true;
            Test.AddInfo(FString::Printf(TEXT("Simulated rock canceled, shoulder released, intents=%d"),Attacks.Num()));
            Send(EKeys::Gamepad_RightShoulder,true);
        } else if (Step==37) {
            if (!Test.TestTrue(TEXT("The same shoulder button can arm a new rock gesture"),
                PC->IsAiming(EPlayerAttack::Rock) && Attacks.Num()==6)) return true;
            Send(EKeys::Gamepad_RightShoulder,false);
        } else if (Step==38) {
            if (Test.TestTrue(TEXT("Only the new normal release emits a rock intent in the new control epoch"),
                !PC->IsAiming(EPlayerAttack::Rock) && Attacks.Num()==7 && Attacks.Last().Attack==EPlayerAttack::Rock &&
                Attacks.Last().Input.controlEpoch>Attacks[5].Input.controlEpoch))
                Test.AddInfo(FString::Printf(TEXT("Fresh shoulder release, intents=%d, control epoch=%llu"),
                    Attacks.Num(),uint64(Attacks.Last().Input.controlEpoch)));
            return true;
        }
        ++Step;
        NextFrame=GFrameCounter+4;
        return false;
    }
private:
    void CancelHeldKeys()
    {
        Controller->InterruptPlayerInput(EPlayerInterruption::Focus);
        for (const auto Key : Down.Array()) Send(Key,false);
    }

    FVector EyePivot() const
    {
        return Character->GetActorLocation()+Character->GetActorUpVector()*Character->GetPlayerConfig()->EyeHeightCm;
    }
    bool CheckSight(AExperimentPlayerController& PC,FVector Direction,double MinArm,double MaxArm,
        bool bCrossesHood,bool bShow) const
    {
        const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC.PlayerCameraManager);
        if (!Camera || !Camera->GetFinalAim() || !Character.IsValid() ||
            !HasPlayerSilhouette(*Character.Get(),bShow)) return false;
        const auto& Ray=Camera->GetFinalAim().GetValue();
        if (Ray.bFirstPerson || !Ray.Direction.Equals(Direction,.01) ||
            !FMath::IsWithinInclusive(FVector::Dist(EyePivot(),Ray.Origin),MinArm,MaxArm)) return false;
        const auto* Hood=Character->GetDefaultSubobjectByName(TEXT("TravelHood"));
        const auto* Part=Cast<UStaticMeshComponent>(Hood);
        if (!Part) return false;
        const FVector Offset=Part->GetComponentLocation()-Ray.Origin;
        const double Depth=Offset.Dot(Ray.Direction);
        const auto Scale=Part->GetComponentTransform().GetScale3D();
        // Independently bound the actual hood between world-space spheres.
        const double Gap=(Offset-Ray.Direction*Depth).Size();
        return Depth>0. && (bCrossesHood ? Gap<50.*Scale.GetMin() : Gap>50.*Scale.GetMax());
    }
    void Send(FKey Key,bool bPressed)
    {
        if (!Controller.IsValid()) return;
        auto* V=Controller->GetWorld()->GetGameViewport();
        if (!V || !V->Viewport) return;
        if (bPressed) Down.Add(Key); else Down.Remove(Key);
        V->InputKey(FInputKeyEventArgs::CreateSimulated(Key,bPressed?IE_Pressed:IE_Released,bPressed?1.f:0.f,0,Device,false,V->Viewport));
    }
    void Axis(FKey Key,float Value)
    {
        if (!Controller.IsValid()) return;
        auto* V=Controller->GetWorld()->GetGameViewport();
        if (!V || !V->Viewport) return;
        auto Args=FInputKeyEventArgs::CreateSimulated(Key,IE_Axis,Value,1,Device,false,V->Viewport);
        Args.DeltaTime=Controller->GetWorld()->GetDeltaSeconds();
        V->InputAxis(Args);
    }
    FAutomationTestBase& Test;
    TWeakObjectPtr<AExperimentPlayerController> Controller;
    TWeakObjectPtr<AExperimentCharacter> Character;
    TWeakObjectPtr<UBoxComponent> BoomStop;
    FRotator BeforePitch{};
    FVector Level{},Downward{};
    TWeakObjectPtr<USceneComponent> Globe;
    FSamplePlayerCombat OriginalSample;
    FSamplePlayerStatus OriginalStatus;
    FConsumePlayerAttack OriginalConsumer;
    FConsumePlayerLanding OriginalLanding;
    FInputDeviceId Device = FInputDeviceId::CreateFromInternalId(0);
    TSet<FKey> Down;
    TArray<FPlayerAttackIntent> Attacks;
    TArray<FPlayerLanding> Landings;
    FVector Start{}, LookBefore{};
    FQuat MapBefore = FQuat::Identity;
    double Deadline{}, MapUpdateTime{};
    uint64 NextFrame{};
    int32 Step{};
    bool bStagger{}, bSawJump{};
};
}
bool FPlayerInputCheck::RunTest(const FString&)
{
    for (const auto& Context:GEngine->GetWorldContexts())
        if (Context.WorldType==EWorldType::Game && Context.World())
            if (auto* PC=Cast<AExperimentPlayerController>(Context.World()->GetFirstPlayerController())) {
                ADD_LATENT_AUTOMATION_COMMAND(FDrivePlayerInput(*this,*PC));
                return true;
            }
    AddError(TEXT("The normal game map requires the configured local player controller"));
    return false;
}
#endif
