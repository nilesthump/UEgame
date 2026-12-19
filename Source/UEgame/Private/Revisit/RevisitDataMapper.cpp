#include "Revisit/RevisitDataMapper.h"
#include "Revisit/RevisitLayoutComponent.h"
#include "Revisit/RevisitPresentationComponent.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Player/ExperimentPlayerConfig.h"
#include "World/Player/ExperimentPlayerController.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "UnrealClient.h"

experiment::RevisitSample FRevisitDataMapper::Capture(UExperimentSubsystem& Host, AExperimentWorldDirector& Director,
    const FPreparedRevisitLayout& Layout, URevisitPresentationComponent& Presentation)
{
    auto* World = Director.GetWorld();
    auto* Controller = World ? Cast<AExperimentPlayerController>(World->GetFirstPlayerController()) : nullptr;
    const auto* Pawn = Controller ? Cast<AExperimentCharacter>(Controller->GetPawn()) : nullptr;
    const auto& Job = Layout.Job;
    const auto State = Host.View();
    if (!Pawn || !Pawn->PlayerMovement() || !Pawn->GetPlayerConfig() || !State || !Host.AllowsGameplay() ||
        !Host.IsCurrentBinding(&Director,Job.Run) || State->runId != Job.Run ||
        State->recoveryGeneration != Job.Recovery || Host.LockedRescueMethod(&Director, Job.Run) != Job.Branch) return {};
    const auto Binding = Pawn->PlayerMovement()->GetMotionKey();
    if (Binding.Run != Job.Run || Binding.RecoveryGeneration != Job.Recovery ||
        Binding.SpatialRevision != Layout.SpatialRevision || !Binding.Entity) return {};
    FVector Teacher, Crowd;
    if (!Layout.TeacherActor.IsValid() || !Layout.CrowdActor.IsValid() ||
        !Layout.TeacherActor->CaptureAnchor(Layout.Teacher,Teacher) ||
        !Layout.CrowdActor->CaptureAnchor(Layout.Crowd,Crowd)) return {};
    const uint64 Viewport = Presentation.CaptureViewportGeneration();
    const FVector Eye = Pawn->GetActorLocation()+Pawn->GetActorUpVector()*Pawn->GetPlayerConfig()->EyeHeightCm;
    FVector2D Screen;
    const FIntPoint Pixels = Viewport ? World->GetGameViewport()->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
    FCollisionQueryParams Sight(SCENE_QUERY_STAT(RevisitTeacherSight),false,Pawn);
    Sight.AddIgnoredActor(Layout.TeacherActor.Get());
    const bool bSeen = Viewport && Controller->ProjectWorldLocationToScreen(Teacher,Screen) &&
        Screen.X >= 0. && Screen.Y >= 0. && Screen.X < Pixels.X && Screen.Y < Pixels.Y &&
        !World->LineTraceTestByChannel(Eye,Teacher,ECC_Visibility,Sight);
    return {Job.Run,Job.Epoch,Job.Recovery,Binding.BindingRevision,Viewport,Job.Branch,
        State->phase == experiment::ExperimentPhase::Revisit,Controller->HasGameplayControl(),
        Viewport && !Controller->IsMapInspecting(),bSeen,State->crowdContentDelivered,
        State->teacherRecallDelivered,Host.GetAudioSettings().IsVoiceMuted(),
        {Layout.Teacher.Entity,Layout.Teacher.Revision,FVector::Dist(Eye,Teacher)/100.},
        {Layout.Crowd.Entity,Layout.Crowd.Revision,FVector::Dist(Eye,Crowd)/100.},
        Presentation.MediaSeconds()};
}
