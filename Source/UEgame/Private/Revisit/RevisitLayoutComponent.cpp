#include "Revisit/RevisitLayoutComponent.h"
#include "Revisit/RevisitConfig.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Spherical/SphericalDataMapper.h"

bool URevisitLayoutComponent::PrepareLayout(const FRevisitLayoutJob& Job, ASphericalWorldRoot& Root,
    URevisitConfig& Config)
{
    using experiment::RevisitSlot;
    if (Prepared.Job.Run)
        return Job == Prepared.Job && Spatial.Get() == &Root && Content == &Config && ValidateBindings();
    if (!Job.Run || !Job.Token || !Job.Epoch || !Job.Revision || !Job.ChildStory ||
        !Job.TeacherEntity || !Job.CrowdEntity || Job.TeacherEntity == Job.CrowdEntity ||
        !Config.ValidateContentSet() || !Config.Resolve(Job.Branch, RevisitSlot::Teacher) ||
        !GetWorld() || GetWorld() != Root.GetWorld()) return false;
    const auto* Frame = Root.GetResolvedFrameForRun(Job.Run, Job.Recovery, Root.GetSpatialRevision());
    const auto* Map = Root.GetPublicMapLayout();
    const auto* Surface = Root.GetSurface();
    if (!Frame || !Map || !Surface) return false;
    const FVector Center = FSphericalDataMapper::Centimeters(Frame->centerMeters);
    const FVector Up = (Map->TownGate - Center).GetSafeNormal();
    const FVector Forward = FVector::VectorPlaneProject(Map->TownGate - Map->RoadMarker, Up).GetSafeNormal();
    if (Forward.IsNearlyZero()) return false;
    const FVector Right = FVector::CrossProduct(Up, Forward);
    // Trace the authored cap itself. A point on an ideal sphere is not evidence of support.
    auto Anchor = [&](FVector2D Offset, bool bPlayer, FTransform& Feet)
    {
        const FVector Approx = Map->TownGate + (Forward*Offset.X + Right*Offset.Y)*100.;
        const FVector Normal = (Approx-Center).GetSafeNormal();
        const FVector Target = Center + Normal*Frame->radiusMeters*100.;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RevisitStand), true);
        // On restore the possessed pawn can already occupy its own arrival point.
        // It must still block all participant anchors; never ignore other occupants.
        if (bPlayer)
        {
            const auto* Local = GetWorld()->GetFirstPlayerController();
            if (Local && Local->IsLocalController() && Local->GetPawn()) Query.AddIgnoredActor(Local->GetPawn());
        }
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByChannel(Hit, Target + Normal*50., Target - Normal*100., ECC_Visibility, Query) ||
            Hit.GetComponent() != Surface || Hit.ImpactNormal.Dot(Normal) < .95) return false;
        const FVector Facing = bPlayer ? Forward : Map->TownGate-Hit.ImpactPoint;
        const auto Rotation = FRotationMatrix::MakeFromZX(Normal,Facing).ToQuat();
        const auto Box = FCollisionShape::MakeBox(bPlayer ? FVector(43.,43.,96.) : FVector(28.,33.,90.));
        if (GetWorld()->OverlapBlockingTestByChannel(Hit.ImpactPoint+Normal*(bPlayer ? 99. : 93.),
            Rotation, ECC_Pawn, Box, Query)) return false;
        Feet = FTransform(Rotation,Hit.ImpactPoint);
        return true;
    };
    FTransform Player, Teacher, Crowd;
    if (!Anchor(FVector2D::ZeroVector,true,Player) || !Anchor(Config.TeacherMeters,false,Teacher) ||
        !Anchor(Config.CrowdMeters,false,Crowd) ||
        FVector::Dist(Teacher.GetLocation(), Crowd.GetLocation()) < 130.) return false;
    Prepared.Job = Job;
    Prepared.SpatialRevision = Root.GetSpatialRevision();
    Prepared.ContentRevision = Config.ContentRevision();
    Prepared.PlayerFeet = Player;
    Prepared.Teacher = {Job.ChildStory,Job.TeacherEntity,Job.Epoch,Job.Revision,RevisitSlot::Teacher};
    Prepared.Crowd = {0,Job.CrowdEntity,Job.Epoch,Job.Revision,RevisitSlot::Crowd};
    Spatial = &Root;
    Content = &Config;
    auto Place = [&](FTransform Feet, const FRevisitParticipantBinding& Binding,
                     TWeakObjectPtr<ARevisitParticipantActor>& Out)
    {
        Feet.AddToTranslation(Feet.GetUnitAxis(EAxis::Z)*90.);
        FActorSpawnParameters Params;
        Params.Owner = GetOwner();
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Out = GetWorld()->SpawnActor<ARevisitParticipantActor>(ARevisitParticipantActor::StaticClass(), Feet, Params);
        return Out.IsValid() && Out->BindParticipant(Binding, Job.Branch, Config);
    };
    if (Place(Teacher,Prepared.Teacher,Prepared.TeacherActor) &&
        Place(Crowd,Prepared.Crowd,Prepared.CrowdActor) && ValidateBindings()) return true;
    ResetLayout();
    return false;
}

bool URevisitLayoutComponent::ResumeTransition(const FRevisitLayoutJob& Expected, uint64 NewToken)
{
    if (!NewToken || !Expected.Token || !Expected.Recovery || Expected!=Prepared.Job || !ValidateBindings())
        return false;
    // The recovered navigation proof already references these actors. Only
    // the request that owns this transition changes after the continuation.
    Prepared.Job.Token=NewToken;
    return true;
}

bool URevisitLayoutComponent::ValidateBindings() const
{
    const auto& Job = Prepared.Job;
    FVector Anchor;
    return Job.Run && Spatial.IsValid() &&
        Spatial->GetResolvedFrameForRun(Job.Run,Job.Recovery,Prepared.SpatialRevision) &&
        IsValid(Content) && Content->ContentRevision() == Prepared.ContentRevision &&
        Prepared.TeacherActor.IsValid() && Prepared.CrowdActor.IsValid() &&
        Prepared.TeacherActor->CaptureAnchor(Prepared.Teacher,Anchor) &&
        Prepared.CrowdActor->CaptureAnchor(Prepared.Crowd,Anchor);
}

const FPreparedRevisitLayout* URevisitLayoutComponent::CapturePreparedLayout() const
{
    return ValidateBindings() ? &Prepared : nullptr;
}

bool URevisitLayoutComponent::AppendObstacles(TArray<FSphericalObstacleUpdate>& Out) const
{
    if (!ValidateBindings()) return false;
    const auto Append = [&](const FRevisitParticipantBinding& Binding, ARevisitParticipantActor* Actor)
    {
        Out.Add(FSphericalObstacleUpdate{Binding.Entity,Binding.Revision,Prepared.Job.Revision,
            Prepared.Job.Revision,Actor->ContactProxy(),{},{}});
    };
    Append(Prepared.Teacher,Prepared.TeacherActor.Get());
    Append(Prepared.Crowd,Prepared.CrowdActor.Get());
    return true;
}

void URevisitLayoutComponent::ResetLayout()
{
    if (Prepared.TeacherActor.IsValid()) Prepared.TeacherActor->Retire();
    if (Prepared.CrowdActor.IsValid()) Prepared.CrowdActor->Retire();
    Content = nullptr;
    Spatial.Reset();
    Prepared = {};
}

void URevisitLayoutComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ResetLayout();
    Super::EndPlay(Reason);
}
