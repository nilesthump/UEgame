#include "World/Spherical/SphericalWorldRoot.h"
#include "World/Spherical/SphericalWorldConfig.h"
#include "World/Spherical/SphericalDataMapper.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Math/RotationMatrix.h"
#include "PhysicsEngine/BodySetup.h"

ASphericalWorldRoot::ASphericalWorldRoot()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SpatialOrigin")));
    RootComponent->SetMobility(EComponentMobility::Static);
    Surface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ActiveCap"));
    Surface->SetupAttachment(RootComponent);
    Surface->SetMobility(EComponentMobility::Static);
    Surface->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
    for (const TCHAR* Name : {TEXT("WestBoundary"), TEXT("EastBoundary"), TEXT("SouthBoundary"), TEXT("NorthBoundary")})
    {
        auto* Wall = CreateDefaultSubobject<UBoxComponent>(Name);
        Wall->SetupAttachment(RootComponent);
        Wall->SetMobility(EComponentMobility::Static);
        Wall->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
        Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Wall->SetHiddenInGame(true);
        Walls.Add(Wall);
    }
}

bool ASphericalWorldRoot::InitializeSpatial(USphericalWorldConfig* Config)
{
    if (BoundConfig) return Config == BoundConfig && GetResolvedFrame() != nullptr;
    if (!IsValid(Config) || Config->SpatialRevision <= 0 || !IsValid(Config->LocalSurfaceMesh) ||
        !Config->LocalSurfaceMesh->GetBodySetup() ||
        Config->LocalSurfaceMesh->GetBodySetup()->CollisionTraceFlag != CTF_UseComplexAsSimple ||
        !GetActorScale3D().Equals(FVector::OneVector, 1e-8)) return false;
    const auto& C = *Config;
    const FTransform Origin = GetActorTransform();
    using Mapper = FSphericalDataMapper;
    const auto Direction = [&Origin](FVector Axis) { return FSphericalDataMapper::Direction(Origin.TransformVectorNoScale(Axis)); };
    experiment::SphericalFrame Candidate{Mapper::Meters(Origin.TransformPosition(C.CenterLocalMeters * 100.0)),
        C.RadiusMeters, Direction(C.EastLocal), Direction(C.NorthLocal), Direction(C.UpLocal),
        Direction(C.NorthAxisLocal), Direction(C.PrimeMeridianLocal)};
    if (!experiment::SphericalMath::IsValid(Candidate) || !FMath::IsFinite(C.MeshRadiusMeters) || C.MeshRadiusMeters <= 0 ||
        C.MeshHalfSizeMeters.ContainsNaN() || C.MeshHalfSizeMeters.X <= 0 || C.MeshHalfSizeMeters.Y <= 0 ||
        C.MeshHalfSizeMeters.Size() >= C.MeshRadiusMeters || !FMath::IsFinite(C.WallThicknessMeters) || C.WallThicknessMeters <= 0 ||
        !FMath::IsFinite(C.WallHeightMeters) || C.WallHeightMeters <= 0) return false;

    const double Scale = C.RadiusMeters / C.MeshRadiusMeters;
    const FVector2D Half = C.MeshHalfSizeMeters * Scale;
    const FVector LocalTop = C.CenterLocalMeters + C.UpLocal*C.RadiusMeters;
    const FQuat Basis = FRotationMatrix::MakeFromXY(C.EastLocal,C.NorthLocal).ToQuat();
    const double Sag = C.RadiusMeters - FMath::Sqrt(C.RadiusMeters*C.RadiusMeters - Half.SizeSquared());
    const FBox AssetBox = C.LocalSurfaceMesh->GetBoundingBox();
    if (!AssetBox.IsValid || !AssetBox.Min.Equals(FVector(-C.MeshHalfSizeMeters.X*100,-C.MeshHalfSizeMeters.Y*100,-Sag/Scale*100), 1.0) ||
        !AssetBox.Max.Equals(FVector(C.MeshHalfSizeMeters.X*100,C.MeshHalfSizeMeters.Y*100,0), 1.0)) return false;
    const auto Anchor = [&](FVector2D P, FVector& Out) {
        if (P.ContainsNaN() || FMath::Abs(P.X) > Half.X || FMath::Abs(P.Y) > Half.Y) return false;
        const double Radial = FMath::Sqrt(C.RadiusMeters*C.RadiusMeters - P.SizeSquared());
        Out = Origin.TransformPosition((C.CenterLocalMeters + Basis.RotateVector(FVector(P.X,P.Y,Radial))) * 100.0);
        return !Out.ContainsNaN();
    };
    FSphericalPublicMapLayout NewLayout;
    NewLayout.TownColor = C.TownMapColor;
    NewLayout.ForestColor = C.ForestMapColor;
    const auto Outline = [&](const TArray<FVector2D>& Points, TArray<FVector>& Out) {
        if (Points.Num() < 3) return false;
        double TwiceArea = 0;
        for (int32 I = 0; I < Points.Num(); ++I)
        {
            const auto P = Points[I], Next = Points[(I+1)%Points.Num()];
            if (P == Next || !Anchor(P, Out.AddDefaulted_GetRef())) return false;
            TwiceArea += P.X*Next.Y - Next.X*P.Y;
        }
        return FMath::Abs(TwiceArea) > 1e-8;
    };
    if (!Anchor(C.TownGate,NewLayout.TownGate) || !Anchor(C.RoadMarker,NewLayout.RoadMarker) ||
        !Outline(C.TownOutline,NewLayout.TownOutline) || !Outline(C.ForestOutline,NewLayout.ForestOutline)) return false;
    // Configure the static collision before registering the body in a running world.
    Surface->UnregisterComponent();
    Surface->SetRelativeTransform(FTransform(Basis, LocalTop*100, FVector(Scale)));
    Surface->SetStaticMesh(C.LocalSurfaceMesh);
    Surface->RegisterComponent();
    // Side slabs overlap at every corner and extend below the lowest ground vertex.
    const double Width = C.WallThicknessMeters;
    const double Height = C.WallHeightMeters + Sag + Width;
    for (int32 I = 0; I < Walls.Num(); ++I)
    {
        const bool XSide = I < 2;
        const double Sign = I % 2 ? 1 : -1;
        const FVector Offset(XSide ? Sign*(Half.X-Width/2) : 0, XSide ? 0 : Sign*(Half.Y-Width/2),
                             C.WallHeightMeters-Height/2);
        auto* Wall = Walls[I].Get();
        Wall->UnregisterComponent();
        Wall->SetRelativeTransform(FTransform(Basis,(LocalTop + Basis.RotateVector(Offset))*100));
        Wall->SetBoxExtent((XSide ? FVector(Width/2,Half.Y,Height/2) : FVector(Half.X,Width/2,Height/2))*100);
        Wall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Wall->RegisterComponent();
    }
    BoundConfig = Config;
    ResolvedTransform = Origin;
    Frame = Candidate;
    Layout = MoveTemp(NewLayout);
    Revision = static_cast<uint64>(C.SpatialRevision);
    return GetResolvedFrame() != nullptr;
}

const experiment::SphericalFrame* ASphericalWorldRoot::GetResolvedFrame() const
{
    const auto IsBlocker=[](const UPrimitiveComponent* Component) {
        return IsValid(Component) && Component->IsRegistered() && Component->IsPhysicsStateCreated() &&
            Component->GetCollisionEnabled()==ECollisionEnabled::QueryAndPhysics &&
            Component->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Block &&
            Component->GetCollisionResponseToChannel(ECC_Visibility)==ECR_Block &&
            Component->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block;
    };
    if (!IsValid(BoundConfig) || IsActorBeingDestroyed() || Revision == 0 ||
        BoundConfig->SpatialRevision != static_cast<int64>(Revision) || !ResolvedTransform.Equals(GetActorTransform()) ||
        !IsBlocker(Surface) || Surface->GetStaticMesh() != BoundConfig->LocalSurfaceMesh) return nullptr;
    for (const auto& Wall : Walls)
        if (!IsBlocker(Wall)) return nullptr;
    return &Frame;
}

uint64 ASphericalWorldRoot::GetSpatialRevision() const { return GetResolvedFrame() ? Revision : 0; }
FString ASphericalWorldRoot::GetBoundConfigPath() const { return IsValid(BoundConfig) ? BoundConfig->GetPathName() : FString{}; }
const FSphericalPublicMapLayout* ASphericalWorldRoot::GetPublicMapLayout() const { return GetResolvedFrame() ? &Layout : nullptr; }
const UStaticMeshComponent* ASphericalWorldRoot::GetSurface() const { return GetResolvedFrame() ? Surface.Get() : nullptr; }

void ASphericalWorldRoot::GetAirWalls(TArray<const UBoxComponent*>& Out) const
{
    Out.Reset();
    if (GetResolvedFrame()) for (const auto& Wall : Walls) Out.Add(Wall.Get());
}
