#include "World/Trees/TreeGeometryComponent.h"
#include "World/Trees/TreeGeometryConfig.h"
#include "World/Trees/TreeMeshBuilder.h"
#include "World/Navigation/SphericalNavigationComponent.h"
#include "Chaos/Convex.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Physics/PhysicsInterfaceTypes.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/ConvexElem.h"

namespace TreeCollision
{
bool FreezeConvex(const FKConvexElem& Shape,const FTreeRegionSample& Source,
    double Tolerance,FTreeRegionSample& Out)
{
    const auto& Hull=Shape.GetChaosConvexMesh();
    if (!Hull || !Hull->HasStructureData() || Hull->NumVertices()<4 || Hull->NumPlanes()<4) return false;
    const auto Transform=Shape.GetTransform();
    Out.Region=Source.Region;
    for (int32 I=0;I<Hull->NumVertices();++I)
    {
        const auto Vertex=Transform.TransformPosition(FVector(Hull->GetVertex(I)));
        if (Vertex.ContainsNaN() || !Source.LocalCm.ContainsByPredicate(
            [&](FVector P){return Vertex.Equals(P,Tolerance);})) return false;
        Out.LocalCm.Add(Vertex);
    }
    // Cooking may merge almost coplanar contacts. Check both inclusions.
    for (int32 Face=0;Face<Hull->NumPlanes();++Face)
    {
        const auto Plane=Hull->GetPlane(Face);
        for (auto P:Source.LocalCm)
            if (Plane.SignedDistance(Chaos::FVec3(Transform.InverseTransformPosition(P)))>Tolerance) return false;
        const int32 Count=Hull->NumPlaneVertices(Face);
        if (Count<3) return false;
        for (int32 I=2;I<Count;++I)
        {
            int32 A=Hull->GetPlaneVertex(Face,0), B=Hull->GetPlaneVertex(Face,I-1), C=Hull->GetPlaneVertex(Face,I);
            if (!Out.LocalCm.IsValidIndex(A) || !Out.LocalCm.IsValidIndex(B) || !Out.LocalCm.IsValidIndex(C)) return false;
            const FVector N=FVector::CrossProduct(Out.LocalCm[B]-Out.LocalCm[A],Out.LocalCm[C]-Out.LocalCm[A]);
            if (N.IsNearlyZero(1.e-10)) return false;
            if (N.Dot(Transform.TransformVectorNoScale(Plane.Normal()))<0) Swap(B,C);
            Out.Indices.Append({A,B,C});
        }
    }
    return true;
}
}

UTreeGeometryComponent::UTreeGeometryComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
    SetMobility(EComponentMobility::Movable);
    SetCanEverAffectNavigation(false);
    SetGenerateOverlapEvents(false);
    bAlwaysCreatePhysicsState=true;
    bUseAsyncCooking=false;
    bEnableComplexCollision=false;
    CollisionType=CTF_UseSimpleAsComplex;
    SetCollisionObjectType(ECC_WorldDynamic);
    SetCollisionResponseToAllChannels(ECR_Block);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetSimulatePhysics(false);
    SetVisibility(false);
}

bool UTreeGeometryComponent::StageGeometry(const FTreeMaterialState& State,const UTreeGeometryConfig& Config)
{
    if (!IsInGameThread() || IsRegistered() || !GetAttachParent() || !State.Key.geometryRevision) return false;
    UE::Geometry::FDynamicMesh3 Mesh;
    FKAggregateGeom Collision;
    if (!FTreeMeshBuilder::BuildCandidate(State,Mesh,Collision,Regions)) return false;
    SetDeferredCollisionUpdatesEnabled(true,false);
    SetMesh(MoveTemp(Mesh));
    for (int32 I=0;I<2;++I)
    {
        auto* Surface=UMaterialInstanceDynamic::Create(Config.Material,this);
        if (!Surface) return false;
        Surface->SetVectorParameterValue(TEXT("Color"),
            I ? FLinearColor(.82f,.49f,.21f) : FLinearColor(.22f,.088f,.033f));
        SetMaterial(I,Surface);
    }
    SetSimpleCollisionShapes(Collision,false);
    SetDeferredCollisionUpdatesEnabled(false,false);
    UpdateCollision(false);
    RegisterComponent();
    if (!ValidateStagedBody(false)) return false;
    const auto& Convex=GetBodySetup()->AggGeom.ConvexElems;
    for (int32 I=0;I<Convex.Num();++I)
        if (!TreeCollision::FreezeConvex(Convex[I],Regions[I],Config.CollisionToleranceCm,
            Cooked.Hulls.AddDefaulted_GetRef())) return false;
    Cooked.Revision=State.Key.geometryRevision;
    return true;
}

bool UTreeGeometryComponent::ValidateStagedBody(bool bActive) const
{
    const auto* Setup=GetBodySetup();
    auto* Body=GetBodyInstance();
    if (!IsRegistered() || !Setup || !Setup->bCreatedPhysicsMeshes || Setup->bFailedToCreatePhysicsMeshes ||
        !IsPhysicsStateCreated() || !Body || !Body->IsValidBodyInstance() || IsSimulatingPhysics() ||
        GetCollisionEnabled()!=(bActive ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision) ||
        Regions.IsEmpty() || Setup->AggGeom.ConvexElems.Num()!=Regions.Num()) return false;
    bool bValid=false;
    FPhysicsCommand::ExecuteRead(Body->GetPhysicsActor(),[&](const FPhysicsActorHandle& Actor){
        PhysicsInterfaceTypes::FInlineShapeArray Shapes;
        FPhysicsInterface::GetAllShapes_AssumedLocked(Actor,Shapes);
        if (Shapes.Num()!=Regions.Num()) return;
        for (const auto& Shape:Shapes)
            if (FPhysicsInterface::GetShapeType(Shape)!=ECollisionShapeType::Convex ||
                FPhysicsInterface::IsQueryShape(Shape)!=bActive) return;
        bValid=true;
    });
    return bValid;
}

bool UTreeGeometryComponent::ActivatePreparedGeometry(bool bActive)
{
    SetCollisionEnabled(bActive ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
    return ValidateStagedBody(bActive);
}

bool UTreeGeometryComponent::ExportObstacle(const experiment::material::GeometryKey& Key,
    FSphericalObstacleUpdate& Out) const
{
    if (Key.geometryRevision!=Cooked.Revision || !ValidateStagedBody(true)) return false;
    Out={Key.entity,Key.generation,Key.geometryRevision,Key.poseRevision,
        const_cast<UTreeGeometryComponent*>(this),{},{}};
    for (const auto& Hull:Cooked.Hulls)
    {
        const int32 Base=Out.WorldVertices.Num();
        for (auto Vertex:Hull.LocalCm) Out.WorldVertices.Add(GetComponentTransform().TransformPosition(Vertex));
        // Recast receives engine winding, opposite to our outward cross products.
        for (int32 I=0;I<Hull.Indices.Num();I+=3)
            Out.Indices.Append({Base+Hull.Indices[I],Base+Hull.Indices[I+2],Base+Hull.Indices[I+1]});
    }
    return true;
}
