#include "World/Player/PlayerCheckpointParticipant.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerCameraManager.h"
#include "World/Player/ExperimentPlayerController.h"
#include "World/Player/PlayerDataMapper.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

using namespace experiment::checkpoint;

namespace
{
bool MatchesRoster(const CheckpointManifest& M,DomainVersion Required,const experiment::material::GeometryKey& Floor)
{
    const auto Player=FPlayerCheckpointParticipant::GetEntityVersion();
    if (std::count(M.versions.begin(),M.versions.end(),Required)!=1 ||
        std::count_if(M.versions.begin(),M.versions.end(),[](const auto& D){return D.domain==Domain::Player;})!=1 ||
        std::count(M.entities.begin(),M.entities.end(),Player)!=1 ||
        std::count_if(M.entities.begin(),M.entities.end(),[&](const auto& E){return E.entity==Player.entity;})!=1) return false;
    return !Floor.entity || std::count_if(M.entities.begin(),M.entities.end(),[&](const auto& E){
        return E.entity==Floor.entity && E.generation==Floor.generation && E.state==EntityState::Present;
    })==1;
}

bool ValidSettings(const FPlayerCheckpointValue& V,const UExperimentPlayerConfig& C)
{
    if (!V.IsWellFormed() || !C.IsConfigured() || C.CheckpointRevision<=0 ||
        V.ConfigPath!=C.GetPathName() || V.ConfigRevision!=uint64(C.CheckpointRevision) ||
        (V.MaxSpeed!=C.Locomotion.WalkSpeed && V.MaxSpeed!=C.Locomotion.JogSpeed && V.MaxSpeed!=C.Locomotion.RunSpeed))
        return false;
    if (!V.DodgeSerial) return true;
    const auto Params=FPlayerDataMapper::DodgeParameters(C);
    const auto Matches=[&](const experiment::DodgeMotion& Motion) {
        return V.WindowEnd==V.Started+Motion.protectedSeconds &&
            V.RemainingCm<=Motion.meters*100. && V.Speed==Motion.meters*100./Motion.movementSeconds;
    };
    return Matches(Params.quickstep) || Matches(Params.roll);
}

bool ValidLocation(const FPlayerCheckpointValue& V,const ASphericalWorldRoot& Root)
{
    const auto* Frame=Root.GetResolvedFrame();
    if (!Frame || V.SpatialRevision!=Root.GetSpatialRevision()) return false;
    const FVector Radius=V.Location-FSphericalDataMapper::Centimeters(Frame->centerMeters);
    const FVector Up=Radius.GetSafeNormal();
    if (!FMath::IsFinite(Radius.SizeSquared()) || Radius.Size()<Frame->radiusMeters*100. ||
        !V.Orientation.GetUpVector().Equals(Up,.002) || Up.Dot(FSphericalDataMapper::ToVector(Frame->up))<=0) return false;
    // Stay on the authored local cap, including when the target is airborne.
    const auto* Terrain=Root.GetSurface();
    if (!Terrain || !Terrain->GetStaticMesh()) return false;
    const auto Local=Terrain->GetComponentTransform().InverseTransformPosition(V.Location);
    const FBox Box=Terrain->GetStaticMesh()->GetBoundingBox();
    return Local.X>=Box.Min.X && Local.X<=Box.Max.X && Local.Y>=Box.Min.Y && Local.Y<=Box.Max.Y;
}

bool CapsuleClear(const AExperimentCharacter& Character,const FVector& Location,const FQuat& Orientation)
{
    const auto* Capsule=Character.GetCapsuleComponent();
    const auto* World=Character.GetWorld();
    return World && Capsule && !World->OverlapBlockingTestByChannel(Location,Orientation,
        Capsule->GetCollisionObjectType(),Capsule->GetCollisionShape(),
        FCollisionQueryParams(SCENE_QUERY_STAT(PlayerRestore),false,&Character),
        FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
}

bool ControlMatches(const FRotator& Control,const FPlayerCheckpointValue& V,float MaxPitchDegrees)
{
    if (Control.Equals(V.Control,.001)) return true;
    // Movement can finish after that frame's view update. A zero-input camera
    // tick then levels roll to the new radial horizon and clamps local pitch.
    const FVector Up=V.Orientation.GetUpVector();
    const FVector View=V.Control.Vector();
    const FVector Right=FVector::CrossProduct(Up,View).GetSafeNormal();
    if (Right.IsNearlyZero()) return false;
    const double Limit=FMath::DegreesToRadians(double(MaxPitchDegrees));
    const double Pitch=FMath::Clamp(FMath::Asin(FMath::Clamp(Up.Dot(View),-1.,1.)),-Limit,Limit);
    const FVector Aim=FVector::CrossProduct(Right,Up)*FMath::Cos(Pitch)+Up*FMath::Sin(Pitch);
    return Control.Equals(FRotationMatrix::MakeFromXY(Aim,Right).Rotator(),.001);
}
}

void FPlayerCheckpointParticipant::BeginBinding(FSphericalMotionKey Key,ASphericalWorldRoot& Space,UExperimentPlayerConfig& Settings)
{
    Binding=Key;
    Root=&Space;
    Config=&Settings;
    Frozen.reset();
    Target.reset();
    Installed.reset();
    ReadySerial=ViewRevision=0;
    IdentifySupport={};
}

DomainVersion FPlayerCheckpointParticipant::GetVersion() const
{
    return {Domain::Player,1,Config.IsValid() && Config->CheckpointRevision>0 ? uint64(Config->CheckpointRevision) : 0,1};
}
EntityVersion FPlayerCheckpointParticipant::GetEntityVersion()
{
    return {1,1,EntityState::Present,true};
}

bool FPlayerCheckpointParticipant::IsBound() const
{
    const auto* PC=Cast<AExperimentPlayerController>(Character.GetController());
    const auto* Capsule=Character.GetCapsuleComponent();
    return Binding.Run && Binding.Entity==GetEntityVersion().entity && Root.IsValid() && Config.IsValid() &&
        Character.GetPlayerConfig()==Config.Get() && Character.IsBoundToRoot(Root.Get()) &&
        Character.PlayerMovement()->GetMotionKey()==Binding && Capsule && Capsule->IsRegistered() &&
        Capsule->IsQueryCollisionEnabled() && Capsule->GetCollisionResponseToChannel(ECC_WorldStatic)==ECR_Block &&
        PC && PC->GetPawn()==&Character && PC->IsPlayerControlReady();
}

bool FPlayerCheckpointParticipant::ReadSupport(FGeometryKey& Out) const
{
    Out={};
    const auto* Move=Character.PlayerMovement();
    // An airborne body needs no floor, but its occupied volume must stay clear
    // even when a later domain finishes rebuilding colliders after ApplyPose.
    if (!CapsuleClear(Character,Character.GetActorLocation(),Character.GetActorQuat())) return false;
    if (Move->MovementMode==MOVE_Falling) return true;
    FFindFloorResult Floor;
    Move->FindFloor(Character.GetActorLocation(),Floor,false);
    const auto* Surface=Floor.HitResult.GetComponent();
    if (!Move->IsMotionGrounded() || !Floor.IsWalkableFloor() || !Surface ||
        !Surface->IsRegistered() || !Surface->IsQueryCollisionEnabled() ||
        Surface->GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Block) return false;
    if (Surface==Root->GetSurface()) return true;
    if (!IdentifySupport) return false;
    const auto Key=IdentifySupport(*Surface);
    if (!Key || !Key->entity || !Key->generation || !Key->geometryRevision) return false;
    Out=*Key;
    return true;
}

StepResult FPlayerCheckpointParticipant::FreezeForCapture(const CaptureBarrier& B,FreezeProof& P)
{
    if (!IsInGameThread() || !IsBound() || IsRestoring() || B.run!=Binding.Run ||
        B.recoveryGeneration!=Binding.RecoveryGeneration || !B.captureId || !B.freezeToken ||
        !FMath::IsFinite(B.logicalWorldSeconds) || B.logicalWorldSeconds<0 ||
        !Root->GetCheckpointParticipant().IsCaptureFrozen()) return StepResult::Fault;
    if ((Frozen && Frozen!=B) || Character.PlayerMovement()->IsMovementInProgress()) return StepResult::Deferred;
    if (!Frozen)
    {
        Frozen=B;
        // An unconsumed gesture is not a committed attack. Interrupt input only:
        // StopPlayerActions would also destroy the live displacement and window.
        CastChecked<AExperimentPlayerController>(Character.GetController())->InterruptPlayerInput(EPlayerInterruption::Phase);
    }
    P={B,GetVersion(),true,true,true};
    return StepResult::Done;
}

std::optional<FPlayerCheckpointValue> FPlayerCheckpointParticipant::CaptureCheckpointValue(
    const CheckpointManifest& M,const FreezeProof& P) const
{
    if (!IsInGameThread() || !IsBound() || !Frozen || Frozen!=M.barrier || !CanCapture(M,P,GetVersion()) ||
        !Root->GetCheckpointParticipant().IsCaptureFrozen() || M.spatialRevision!=Binding.SpatialRevision) return {};
    const auto* PC=CastChecked<AExperimentPlayerController>(Character.GetController());
    const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
    const auto* Move=Character.PlayerMovement();
    if (!Camera || Move->IsMovementInProgress() || (Move->MovementMode==MOVE_Custom && Move->CustomMovementMode!=1))
        return {};
    FPlayerCheckpointValue V;
    V.Run=Binding.Run;
    V.Generation=Binding.RecoveryGeneration;
    V.Capture=M.barrier.captureId;
    V.LogicalSeconds=M.barrier.logicalWorldSeconds;
    V.Entity=Binding.Entity;
    V.EntityGeneration=GetEntityVersion().generation;
    V.ConfigRevision=GetVersion().configRevision;
    V.ConfigPath=Config->GetPathName();
    V.SpatialRevision=Binding.SpatialRevision;
    V.Location=Character.GetActorLocation();
    V.Orientation=Character.GetActorQuat();
    V.Velocity=Move->Velocity;
    V.PendingLaunch=Move->PendingLaunchVelocity;
    V.PendingImpulse=Move->PendingImpulseToApply;
    V.PendingForce=Move->PendingForceToApply;
    V.Mode=uint8(Move->MovementMode.GetValue());
    V.JumpCount=Character.JumpCurrentCount;
    V.MaxSpeed=Move->MaxWalkSpeed;
    V.Control=PC->GetControlRotation();
    V.FirstPerson=Camera->bFirstPerson ? 1 : 0;
    V.LastOccurrence=Character.NextOccurrence;
    V.LastDodge=Move->NextDodge;
    const auto& D=Move->Dodge;
    if (D.Serial)
    {
        if (D.Key!=Binding) return {};
        V.DodgeSerial=D.Serial;
        V.StartOrder=D.Started.Order;
        V.Started=D.Started.Seconds;
        V.WindowEnd=D.WindowEnd;
        V.RemainingCm=D.RemainingCm;
        V.Speed=D.Speed;
        V.DodgeDirection=D.Direction;
    }
    if (!ReadSupport(V.Support) || !MatchesRoster(M,GetVersion(),V.Support) || V.JumpCount>Character.JumpMaxCount ||
        !ValidSettings(V,*Config.Get()) || !ValidLocation(V,*Root.Get())) return {};
    return V;
}

void FPlayerCheckpointParticipant::ReleaseFreeze(const CaptureBarrier& B) noexcept
{
    if (Frozen==B) Frozen.reset();
}

bool FPlayerCheckpointParticipant::ValidateCheckpointValue(const FPlayerCheckpointValue& V,
    const CheckpointManifest& M,const RestoreKey& K) const
{
    return IsInGameThread() && Root.IsValid() && Config.IsValid() && Binding.Run && K.run==Binding.Run &&
        Binding.Entity==GetEntityVersion().entity && K.sourceCaptureId==M.barrier.captureId && K.restoreId &&
        K.continuationId && K.recoveryGeneration>M.barrier.recoveryGeneration &&
        (Target==K || K.recoveryGeneration>Binding.RecoveryGeneration) &&
        K.run==M.barrier.run && V.Run==K.run && V.Capture==K.sourceCaptureId && V.Generation==M.barrier.recoveryGeneration &&
        V.LogicalSeconds==M.barrier.logicalWorldSeconds && V.SpatialRevision==M.spatialRevision &&
        V.JumpCount<=Character.JumpMaxCount && MatchesRoster(M,GetVersion(),V.Support) &&
        (!V.Support.entity || IdentifySupport) && ValidSettings(V,*Config.Get()) && ValidLocation(V,*Root.Get());
}

StepResult FPlayerCheckpointParticipant::CancelAndDrain(const RestoreKey& K)
{
    if (Target==K) return StepResult::Done;
    if (!IsInGameThread() || Frozen || !Root.IsValid() || !Config.IsValid() || !K.run || K.run!=Binding.Run ||
        !K.sourceCaptureId || !K.restoreId || !K.continuationId || K.recoveryGeneration<=Binding.RecoveryGeneration ||
        (Target && K.recoveryGeneration<=Target->recoveryGeneration)) return StepResult::Fault;
    if (Character.PlayerMovement()->IsMovementInProgress()) return StepResult::Deferred;
    Target=K;
    Installed.reset();
    ReadySerial=ViewRevision=0;
    Character.ReleasePlayerBinding();
    return StepResult::Done;
}

StepResult FPlayerCheckpointParticipant::RestoreCheckpointValue(const FPlayerCheckpointValue& V,
    const CheckpointManifest& M,const RestoreKey& K)
{
    if (Target!=K || !ValidateCheckpointValue(V,M,K)) return StepResult::Fault;
    if (Installed) return *Installed==V ? StepResult::Done : StepResult::Fault;
    Installed=V;
    return StepResult::Done;
}

bool FPlayerCheckpointParticipant::CanRebind(FSphericalMotionKey Key,const ASphericalWorldRoot& Space,
    const UExperimentPlayerConfig& Settings) const
{
    return IsInGameThread() && IsRestoring() && Installed && !ViewRevision && Config.Get()==&Settings &&
        Root.Get()==&Space && Key.Run==Target->run && Key.Entity==Installed->Entity &&
        Key.RecoveryGeneration==Target->recoveryGeneration && Key.BindingRevision>Binding.BindingRevision &&
        Key.SpatialRevision==Installed->SpatialRevision && ValidSettings(*Installed,Settings) &&
        Space.GetResolvedFrameForRun(Key.Run,Key.RecoveryGeneration,Key.SpatialRevision);
}

bool FPlayerCheckpointParticipant::ApplyPose(const FPlayerCheckpointValue& V)
{
    auto* PC=CastChecked<AExperimentPlayerController>(Character.GetController());
    auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
    auto* Move=Character.PlayerMovement();
    if (!Camera || Camera->Revision==MAX_uint64 || !ValidLocation(V,*Root.Get()) ||
        !CapsuleClear(Character,V.Location,V.Orientation)) return false;

    PC->InterruptPlayerInput(EPlayerInterruption::World);
    Move->SetGravityDirection(-V.Orientation.GetUpVector());
    Character.SetActorLocationAndRotation(V.Location,V.Orientation,false,nullptr,ETeleportType::TeleportPhysics);
    if (!Character.GetActorLocation().Equals(V.Location,.001) || !Character.GetActorQuat().Equals(V.Orientation,.0001))
        return false;
    Move->SetMovementMode(EMovementMode(V.Mode),V.Mode==MOVE_Custom ? 1 : 0);
    if (V.Mode!=MOVE_Falling)
    {
        Move->FindFloor(Character.GetActorLocation(),Move->CurrentFloor,false);
        if (!Move->CurrentFloor.IsWalkableFloor()) return false;
        if (V.Mode==MOVE_Walking) Move->SetBaseFromFloor(Move->CurrentFloor);
    }
    FGeometryKey Support;
    if (!ReadSupport(Support) || Support!=V.Support) return false;
    Character.JumpCurrentCount=Character.JumpCurrentCountPreJump=V.JumpCount;
    Move->Velocity=V.Velocity;
    Move->PendingLaunchVelocity=V.PendingLaunch;
    Move->PendingImpulseToApply=V.PendingImpulse;
    Move->PendingForceToApply=V.PendingForce;
    Move->MaxWalkSpeed=V.MaxSpeed;
    Move->UpdateComponentVelocity();
    Character.NextOccurrence=V.LastOccurrence;
    Move->NextDodge=V.LastDodge;
    Move->Dodge={};
    if (V.DodgeSerial) Move->Dodge={Binding,V.DodgeSerial,{V.Started,V.StartOrder},
        V.WindowEnd,V.RemainingCm,V.Speed,V.DodgeDirection};
    PC->SetControlRotation(V.Control);
    Camera->bFirstPerson=V.FirstPerson!=0;
    Camera->TangentHeading=FPlayerDataMapper::Tangent(V.Control.Vector(),-Move->GetGravityDirection(),Character.GetActorForwardVector());
    Camera->Aim.Reset();
    ViewRevision=++Camera->Revision;
    Camera->ApplyView(Character,false);
    return true;
}

bool FPlayerCheckpointParticipant::LivePoseReady() const
{
    if (!IsBound() || !Installed || !ViewRevision || Binding.RecoveryGeneration!=Target->recoveryGeneration) return false;
    const auto* PC=CastChecked<AExperimentPlayerController>(Character.GetController());
    const auto* Camera=Cast<AExperimentPlayerCameraManager>(PC->PlayerCameraManager);
    const auto* Move=Character.PlayerMovement();
    const auto& V=*Installed;
    const auto& Dodge=Move->Dodge;
    const auto Now=Character.SamplePlayerWorldSeconds();
    FGeometryKey Floor;
    return Camera && Camera->GetViewRevision()==ViewRevision && Camera->GetFinalAim() &&
        Camera->GetFinalAim()->Binding==Binding && Camera->GetFinalAim()->ViewRevision==ViewRevision &&
        Camera->GetFinalAim()->WorldSeconds==V.LogicalSeconds &&
        ControlMatches(PC->GetControlRotation(),V,Config->MaxPitchDegrees) &&
        Camera->GetFinalAim()->bFirstPerson==(V.FirstPerson!=0) && Now && *Now==V.LogicalSeconds &&
        Character.GetActorLocation().Equals(V.Location,.05) && Character.GetActorQuat().Equals(V.Orientation,.0001) &&
        Character.JumpCurrentCount==V.JumpCount && Move->MaxWalkSpeed==V.MaxSpeed &&
        Move->Velocity.Equals(V.Velocity,.001) && Move->MovementMode==EMovementMode(V.Mode) &&
        (V.Mode!=MOVE_Custom || Move->CustomMovementMode==1) &&
        Move->PendingLaunchVelocity==V.PendingLaunch && Move->PendingImpulseToApply==V.PendingImpulse &&
        Move->PendingForceToApply==V.PendingForce && Character.NextOccurrence==V.LastOccurrence &&
        Move->NextDodge==V.LastDodge && Dodge.Serial==V.DodgeSerial &&
        Dodge.Key==(V.DodgeSerial ? Binding : FSphericalMotionKey{}) &&
        Dodge.Started.Order==V.StartOrder && Dodge.Started.Seconds==V.Started && Dodge.WindowEnd==V.WindowEnd &&
        Dodge.RemainingCm==V.RemainingCm && Dodge.Speed==V.Speed && Dodge.Direction==V.DodgeDirection &&
        ReadSupport(Floor) && Floor==V.Support;
}

StepResult FPlayerCheckpointParticipant::RebuildBindings(const RestoreKey& K)
{
    if (Target!=K || !Installed) return StepResult::Fault;
    if (ReadySerial) return LivePoseReady() ? StepResult::Done : StepResult::Fault;
    if (Binding.RecoveryGeneration!=K.recoveryGeneration || !IsBound()) return StepResult::Deferred;
    if (!ViewRevision && !ApplyPose(*Installed)) return StepResult::Fault;
    const auto* Camera=Cast<AExperimentPlayerCameraManager>(CastChecked<AExperimentPlayerController>(
        Character.GetController())->PlayerCameraManager);
    if (!Camera || !Camera->GetFinalAim()) return StepResult::Deferred;
    if (!LivePoseReady()) return StepResult::Fault;
    ReadySerial=Binding.BindingRevision;
    return StepResult::Done;
}

std::optional<ReadinessProof> FPlayerCheckpointParticipant::CaptureReadiness(const RestoreKey& K) const
{
    if (Target!=K || !ReadySerial || ReadySerial!=Binding.BindingRevision || !LivePoseReady()) return {};
    return ReadinessProof{K,GetVersion(),ReadySerial,true};
}
