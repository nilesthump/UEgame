#include "World/Player/ExperimentCharacter.h"
#include "Combat/ExperimentCombatantComponent.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/SpringArmComponent.h"

AExperimentCharacter::AExperimentCharacter(const FObjectInitializer& Init)
    : Super(Init.SetDefaultSubobjectClass<UExperimentMovementComponent>(ACharacter::CharacterMovementComponentName))
{
    bUseControllerRotationPitch = bUseControllerRotationYaw = bUseControllerRotationRoll = false;
    Eye = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
    Combatant = CreateDefaultSubobject<UExperimentCombatantComponent>(TEXT("PlayerCombatant"));
    Eye->SetupAttachment(GetRootComponent());
    Eye->bUsePawnControlRotation = true;
    Eye->SetAutoActivate(false);
    Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("ThirdPersonArm"));
    Arm->SetupAttachment(GetRootComponent());
    Arm->bUsePawnControlRotation = true;
    Arm->bDoCollisionTest = true;
    Chase = CreateDefaultSubobject<UCameraComponent>(TEXT("ThirdPersonCamera"));
    Chase->SetupAttachment(Arm,USpringArmComponent::SocketName);
    CreateSilhouette();
}
UExperimentMovementComponent* AExperimentCharacter::PlayerMovement() const
{
    return CastChecked<UExperimentMovementComponent>(GetCharacterMovement());
}
bool AExperimentCharacter::ResetForRun(FSphericalMotionKey Key,ASphericalWorldRoot& Root,UExperimentPlayerConfig& Config,
    TFunction<bool()> InGameplay,TFunction<std::optional<double>()> InClock)
{
    if (!InGameplay || !InClock || !Config.IsConfigured() || Config.CheckpointRevision<=0 ||
        Checkpoint.IsFrozen() || Checkpoint.IsRestoring() || GetWorld() != Root.GetWorld() ||
        !Root.GetResolvedFrameForRun(Key.Run,Key.RecoveryGeneration,Key.SpatialRevision)) return false;
    const auto Current = PlayerMovement()->GetMotionKey();
    if (Current == Key && (SpatialRoot.Get() != &Root || PlayerConfig != &Config)) return false;
    if (Current != Key) {
        if (Current.Run == Key.Run && (Key.RecoveryGeneration < Current.RecoveryGeneration ||
            (Key.RecoveryGeneration == Current.RecoveryGeneration && Key.BindingRevision <= Current.BindingRevision))) return false;
        // Spatial recovery can revoke the motion key before this same Pawn is rebound.
        // The previous combat callbacks still belong to the old character binding.
        if (Current.Run || PlayerConfig) ReleasePlayerBinding();
        if (!PlayerMovement()->BindMotionContext(Key,Root,Config.Locomotion)) return false;
        DiscardPendingAudio();
        PlayerMovement()->ClearDodge();
        NextOccurrence = PlayerMovement()->NextDodge = 0;
        Checkpoint.BeginBinding(Key,Root,Config);
        if (auto* PC=Cast<AExperimentPlayerController>(Controller)) PC->InterruptPlayerInput(EPlayerInterruption::World);
    }
    SpatialRoot = &Root;
    PlayerConfig = &Config;
    Gameplay = MoveTemp(InGameplay);
    Clock = MoveTemp(InClock);
    Eye->SetRelativeLocation(FVector(0,0,Config.EyeHeightCm));
    Arm->TargetArmLength = Config.ArmLengthCm;
    Arm->ProbeSize = Config.EyeProbeCm;
    Arm->SetRelativeLocation(FVector(0,0,Config.EyeHeightCm));
    if (auto* PC=Cast<AExperimentPlayerController>(Controller)) PC->RefreshPlayerBindings();
    return true;
}
bool AExperimentCharacter::BindForRestore(FSphericalMotionKey Key,ASphericalWorldRoot& Root,UExperimentPlayerConfig& Config,
    TFunction<bool()> InGameplay,TFunction<std::optional<double>()> InClock)
{
    if (!InGameplay || !InClock || !Checkpoint.CanRebind(Key,Root,Config) ||
        !PlayerMovement()->BindMotionContext(Key,Root,Config.Locomotion)) return false;
    DiscardPendingAudio();
    SpatialRoot=&Root;
    PlayerConfig=&Config;
    Gameplay=MoveTemp(InGameplay);
    Clock=MoveTemp(InClock);
    Checkpoint.Binding=Key;
    if (auto* PC=Cast<AExperimentPlayerController>(Controller)) PC->RefreshPlayerBindings();
    return true;
}
void AExperimentCharacter::ReleasePlayerBinding()
{
    DiscardPendingAudio();
    Combatant->StopRun();
    if (auto* PC=Cast<AExperimentPlayerController>(Controller)) PC->InterruptPlayerInput(EPlayerInterruption::World);
    PlayerMovement()->ClearDodge();
    PlayerMovement()->ResetMotionContext();
    Gameplay = {};
    Clock = {};
    PlayerConfig = nullptr;
    RefreshSilhouette();
    SpatialRoot.Reset();
    SampleCombat.Unbind();
    SampleStatus.Unbind();
    ConsumeAttack.Unbind();
    ConsumeLanding.Unbind();
}
bool AExperimentCharacter::CanPlay() const
{
    const auto Key = PlayerMovement()->GetMotionKey();
    return Key.Run && !Checkpoint.IsFrozen() && !Checkpoint.IsRestoring() &&
        SpatialRoot.IsValid() && SpatialRoot->CanDriveMovement(Key.Run,Key.RecoveryGeneration) &&
        Gameplay && Gameplay();
}
bool AExperimentCharacter::IsBoundToRoot(const ASphericalWorldRoot* Root) const
{
    return Root && SpatialRoot.Get() == Root && PlayerMovement()->GetMotionKey().Run;
}
FPlayerCombatStatus AExperimentCharacter::GetCombatStatus() const
{
    const auto Key = PlayerMovement()->GetMotionKey();
    if (!Key.Run) return {};
    if (SampleStatus.IsBound()) return SampleStatus.Execute(Key);
    if (SampleCombat.IsBound()) {
        const auto State = SampleCombat.Execute(Key);
        return {State.bAlive,State.bStaggered};
    }
    return {true,false};
}
FPlayerOccurrence AExperimentCharacter::OrderOccurrence()
{
    if (Checkpoint.IsFrozen() || Checkpoint.IsRestoring() || NextOccurrence==MAX_uint64) return {};
    const auto Time = SamplePlayerWorldSeconds();
    return Time ? FPlayerOccurrence{*Time,++NextOccurrence} : FPlayerOccurrence{};
}
std::optional<double> AExperimentCharacter::SamplePlayerWorldSeconds() const
{
    if (!Clock || !PlayerMovement()->GetMotionKey().Run) return {};
    const auto Time = Clock();
    return Time && FMath::IsFinite(*Time) && *Time >= 0 ? Time : std::nullopt;
}
void AExperimentCharacter::ApplyPlayerView(bool bFirstPerson)
{
    Eye->SetActive(bFirstPerson);
    Chase->SetActive(!bFirstPerson);
    RefreshSilhouette();
}
void AExperimentCharacter::CalcCamera(float Delta,FMinimalViewInfo& View)
{
    if (!Eye->IsActive() || !PlayerConfig)
    {
        Super::CalcCamera(Delta,View);
        RefreshSilhouette(&View);
        return;
    }
    Eye->GetCameraView(Delta,View);
    FHitResult Hit;
    const FVector Start = GetActorLocation();
    if (GetWorld()->SweepSingleByChannel(Hit,Start,View.Location,FQuat::Identity,ECC_Camera,
        FCollisionShape::MakeSphere(PlayerConfig->EyeProbeCm),FCollisionQueryParams(SCENE_QUERY_STAT(PlayerEye),false,this)))
        View.Location = Hit.Location;
}
bool AExperimentCharacter::RequestDodge()
{
    if (!CanPlay() || !SampleCombat.IsBound()) return false;
    const auto Key = PlayerMovement()->GetMotionKey();
    const auto Snapshot = SampleCombat.Execute(Key);
    if (!CanPlay() || Key != PlayerMovement()->GetMotionKey()) return false;
    return PlayerMovement()->TryCommitDodge(Key,Snapshot,*PlayerConfig,GetActorForwardVector(),OrderOccurrence());
}
void AExperimentCharacter::StopVoluntaryMotionForStagger()
{
    StopPlayerActions(EPlayerInterruption::Stagger);
}
void AExperimentCharacter::StopPlayerActions(EPlayerInterruption Reason)
{
    if (auto* PC=Cast<AExperimentPlayerController>(Controller)) PC->InterruptPlayerInput(Reason);
    if (Reason == EPlayerInterruption::Phase || Reason == EPlayerInterruption::World) PlayerMovement()->ClearDodge();
    if (Reason == EPlayerInterruption::Stagger || Reason == EPlayerInterruption::Phase)
        PlayerMovement()->StopVoluntaryMotionForStagger();
    RefreshSilhouette();
}
void AExperimentCharacter::Landed(const FHitResult& Hit)
{
    QueueMovementCue(EWorldAudioCue::Land,Hit.ImpactPoint);
    const auto Key = PlayerMovement()->GetMotionKey();
    if (Key.Run && ConsumeLanding.IsBound())
    {
        const auto Occurred = OrderOccurrence();
        if (Occurred.Order) ConsumeLanding.Execute({Key,Occurred,GetVelocity(),-PlayerMovement()->GetGravityDirection(),Hit.ImpactPoint});
    }
    Super::Landed(Hit);
}
void AExperimentCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
    ReleasePlayerBinding();
    Super::EndPlay(Reason);
}
