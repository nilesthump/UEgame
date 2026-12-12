#include "World/Navigation/SphericalNavGeometryComponent.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "AI/NavigationSystemHelpers.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Interfaces/Interface_CollisionDataProvider.h"
#include "PhysicsEngine/BodySetup.h"

namespace
{
struct FVertexPair { FVector World, Nav; };

bool MapVertex(const experiment::NavChartDomain& Chart, const FVector& World, FVertexPair& Out)
{
    auto Nav = experiment::NavChartMath::WorldToNav(Chart,FSphericalDataMapper::Meters(World));
    if (!Nav) return false;
    Out = {World,FSphericalDataMapper::Centimeters(*Nav)};
    return true;
}

// Split the longest physical edge. Its midpoint stays on the original
// collision triangle, so the export never invents support above a chord.
bool AppendTriangle(FSphericalNavGeometry& Mesh, const experiment::NavChartDomain& Domain,
    double Error, FVertexPair A, FVertexPair B, FVertexPair C, int32 Depth)
{
    const double AB = FVector::DistSquared(A.World,B.World);
    const double BC = FVector::DistSquared(B.World,C.World);
    const double CA = FVector::DistSquared(C.World,A.World);
    if (BC > AB && BC >= CA) { const auto OldA=A; A=B; B=C; C=OldA; }
    else if (CA > AB && CA > BC) { const auto OldA=A; A=C; C=B; B=OldA; }
    const FVector Origin=FSphericalDataMapper::Centimeters(Domain.frame.centerMeters);
    const FVector Up=FSphericalDataMapper::ToVector(Domain.frame.up);
    const double DA=(A.World-Origin).Dot(Up), DB=(B.World-Origin).Dot(Up), DC=(C.World-Origin).Dot(Up);
    const double Dmin=FMath::Min3(DA,DB,DC), Dmax=FMath::Max3(DA,DB,DC);
    if (!(Dmin>0)) return false;
    // Projective barycentric weights are proportional to each vertex's radial
    // depth along Up. Bound their variation over the whole face. For radial
    // height the Hessian of distance has operator norm <= 1/minimum radius.
    const double DiameterXY=FMath::Max3(FVector::Dist2D(A.Nav,B.Nav),FVector::Dist2D(B.Nav,C.Nav),FVector::Dist2D(C.Nav,A.Nav));
    const double HorizontalError=DiameterXY*((Dmax-Dmin)/Dmin);
    const double HeightError=FMath::Max3(AB,BC,CA)/(200*(Domain.frame.radiusMeters+Domain.minimumHeightMeters));
    if (FMath::Square(HorizontalError)+FMath::Square(HeightError)>FMath::Square(Error))
    {
        if (Depth >= 18) return false;
        FVertexPair M;
        if (!MapVertex(Domain,(A.World+B.World)*0.5,M)) return false;
        return AppendTriangle(Mesh,Domain,Error,A,M,C,Depth+1) &&
               AppendTriangle(Mesh,Domain,Error,M,B,C,Depth+1);
    }
    if (Mesh.Vertices.Num() >= 750000) return false;
    for (const FVector& V : {A.Nav,B.Nav,C.Nav})
    {
        Mesh.Indices.Add(Mesh.Vertices.Add(V));
        Mesh.Bounds += V;
    }
    return true;
}
}

TSharedPtr<const FSphericalNavGeometry> FSphericalNavGeometry::FromTriangles(
    TConstArrayView<FVector> WorldVertices, TConstArrayView<int32> SourceIndices,
    const experiment::NavChartDomain& Chart, double MaxErrorCm)
{
    if (!experiment::NavChartMath::ValidateDomain(Chart) || !FMath::IsFinite(MaxErrorCm) || MaxErrorCm <= 0 ||
        SourceIndices.IsEmpty() || SourceIndices.Num()%3) return nullptr;
    TArray<FVertexPair> Vertices;
    Vertices.SetNumUninitialized(WorldVertices.Num());
    for (int32 I=0; I<WorldVertices.Num(); ++I)
        if (!MapVertex(Chart,WorldVertices[I],Vertices[I])) return nullptr;
    auto Result = MakeShared<FSphericalNavGeometry>();
    const FVector Center=FSphericalDataMapper::Centimeters(Chart.frame.centerMeters);
    for (int32 I=0; I<SourceIndices.Num(); I+=3)
    {
        const int32 A=SourceIndices[I], B=SourceIndices[I+1], C=SourceIndices[I+2];
        if (!Vertices.IsValidIndex(A) || !Vertices.IsValidIndex(B) || !Vertices.IsValidIndex(C)) return nullptr;
        if ((Vertices[B].World-Vertices[A].World).Cross(Vertices[C].World-Vertices[A].World).IsNearlyZero()) continue;
        const FVector Nearest=FMath::ClosestPointOnTriangleToPoint(Center,Vertices[A].World,Vertices[B].World,Vertices[C].World);
        FVertexPair Near;
        if (!MapVertex(Chart,Nearest,Near)) return nullptr;
        if (!AppendTriangle(*Result,Chart,MaxErrorCm,Vertices[A],Vertices[B],Vertices[C],0)) return nullptr;
    }
    if (Result->Indices.IsEmpty()) return nullptr;
    Result->Bounds = Result->Bounds.ExpandBy(MaxErrorCm);
    return Result;
}

TSharedPtr<const FSphericalNavGeometry> FSphericalNavGeometry::FromCollision(
    const UPrimitiveComponent& Source, const experiment::NavChartDomain& Chart, double MaxErrorCm)
{
    if (!IsInGameThread() || !Source.IsRegistered() || !Source.IsQueryCollisionEnabled() ||
        Source.GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Block) return nullptr;
    TArray<FVector> Vertices;
    TArray<int32> Indices;
    const auto Transform = Source.GetComponentTransform();
    if (const auto* Box = Cast<UBoxComponent>(&Source))
    {
        const FVector E = Box->GetUnscaledBoxExtent();
        for (int32 I=0; I<8; ++I)
            Vertices.Add(Transform.TransformPosition(FVector(I&1?E.X:-E.X,I&2?E.Y:-E.Y,I&4?E.Z:-E.Z)));
        Indices = {0,1,3,0,3,2, 4,7,5,4,6,7, 0,2,6,0,6,4, 1,5,7,1,7,3,
                   0,4,5,0,5,1, 2,3,7,2,7,6};
    }
    else if (auto* Component = Cast<UStaticMeshComponent>(&Source))
    {
        UStaticMesh* Mesh = Component->GetStaticMesh();
        if (!Mesh || !Mesh->GetBodySetup() || Mesh->GetBodySetup()->GetCollisionTraceFlag()!=CTF_UseComplexAsSimple)
            return nullptr;
        FTriMeshCollisionData Collision;
        if (!Mesh->GetPhysicsTriMeshData(&Collision,false)) return nullptr;
        for (const auto& V : Collision.Vertices) Vertices.Add(Transform.TransformPosition(FVector(V)));
        for (const auto& Tri : Collision.Indices) { Indices.Add(Tri.v0); Indices.Add(Tri.v1); Indices.Add(Tri.v2); }
    }
    else return nullptr;
    if (Transform.GetDeterminant()<0)
        for (int32 I=0; I<Indices.Num(); I+=3) Swap(Indices[I],Indices[I+2]);
    return FromTriangles(Vertices,Indices,Chart,MaxErrorCm);
}

USphericalNavGeometryComponent::USphericalNavGeometryComponent()
{
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetHiddenInGame(true);
    SetCanEverAffectNavigation(true);
    SetCustomNavigableGeometry(EHasCustomNavigableGeometry::EvenIfNotCollidable);
}

bool USphericalNavGeometryComponent::SetSnapshot(TSharedPtr<const FSphericalNavGeometry> Frozen)
{
    if (IsRegistered() || Snapshot || !Frozen || !Frozen->Bounds.IsValid) return false;
    Snapshot = MoveTemp(Frozen);
    return true;
}

FBox USphericalNavGeometryComponent::GetNavigationBounds() const { return Snapshot ? Snapshot->Bounds : FBox(ForceInit); }
bool USphericalNavGeometryComponent::IsNavigationRelevant() const { return Snapshot.IsValid() && CanEverAffectNavigation(); }
FBoxSphereBounds USphericalNavGeometryComponent::CalcBounds(const FTransform&) const
{
    return Snapshot ? FBoxSphereBounds(Snapshot->Bounds) : FBoxSphereBounds(ForceInit);
}
bool USphericalNavGeometryComponent::DoCustomNavigableGeometryExport(FNavigableGeometryExport& Export) const
{
    if (Snapshot)
        Export.ExportCustomMesh(Snapshot->Vertices.GetData(),Snapshot->Vertices.Num(),
            Snapshot->Indices.GetData(),Snapshot->Indices.Num(),FTransform::Identity);
    return false;
}
