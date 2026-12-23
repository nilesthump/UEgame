#include "World/Trees/TreeCheckpointParticipant.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace TreeArchive
{
constexpr int32 ByteLimit=64*1024*1024;

int32 Count(FArchive& Ar,int32 CountIn,int32 Limit,int32 MinimumBytes)
{
    Ar << CountIn;
    if (Ar.IsError() || CountIn<0 || CountIn>Limit ||
        (Ar.IsLoading() && int64(CountIn)*MinimumBytes>Ar.TotalSize()-Ar.Tell()))
    {
        Ar.SetError();
        return 0;
    }
    return CountIn;
}

void Polygon(FArchive& Ar,experiment::TreePolygon& Points)
{
    const int32 N=Count(Ar,int32(Points.size()),4096,24);
    if (Ar.IsLoading()) Points.resize(N);
    for (auto& P:Points) Ar << P.x << P.y << P.z;
}

void Cells(FArchive& Ar,std::vector<experiment::TreeCell>& CellsIn)
{
    const int32 N=Count(Ar,int32(CellsIn.size()),8192,4);
    if (Ar.IsLoading()) CellsIn.resize(N);
    for (auto& Cell:CellsIn)
    {
        const int32 Faces=Count(Ar,int32(Cell.faces.size()),4096,4);
        if (Ar.IsLoading()) Cell.faces.resize(Faces);
        for (auto& Face:Cell.faces) Polygon(Ar,Face);
    }
}

void Entry(FArchive& Ar,FTreeCheckpointEntry& E)
{
    auto& State=E.State;
    auto& K=State.Key;
    auto& Wood=State.Wood;
    auto& M=E.Motion;
    uint8 Kind=uint8(Wood.kind),Mode=uint8(M.Mode),Block=uint8(M.Block);
    uint64 Entity=K.entity,Generation=K.generation,Geometry=K.geometryRevision,Pose=K.poseRevision,Lineage=Wood.lineage;
    auto P=E.Pose.GetLocation();
    auto Q=E.Pose.GetRotation();
    Ar << Entity << Generation << Geometry << Pose << Lineage << Kind << Mode << Block
       << P.X << P.Y << P.Z << Q.X << Q.Y << Q.Z << Q.W
       << M.Direction.X << M.Direction.Y << M.Direction.Z << M.Remaining << M.RetrySeconds
       << Wood.base << Wood.top;
    if (Ar.IsError() || Kind>uint8(experiment::TimberKind::Log) || Mode>uint8(ETreeMotion::Settled) ||
        Block>uint8(ETreeBlock::Unresolved) || !Q.IsNormalized() || P.ContainsNaN() || M.Direction.ContainsNaN() ||
        !FMath::IsFinite(M.Remaining) || !FMath::IsFinite(M.RetrySeconds) ||
        M.Remaining<0 || M.RetrySeconds<0 || !Entity || !Generation || !Geometry || !Pose || !Lineage)
    {
        Ar.SetError();
        return;
    }
    E.Pose=FTransform(Q,P);
    K={Entity,Generation,Geometry,Pose};
    Wood.lineage=Lineage;
    Wood.kind=experiment::TimberKind(Kind);
    M.Mode=ETreeMotion(Mode);
    M.Block=ETreeBlock(Block);
    Polygon(Ar,Wood.outline);
    Cells(Ar,Wood.solid);
    const int32 Regions=Count(Ar,State.RegionIds.Num(),8192,8);
    if (Ar.IsLoading()) State.RegionIds.SetNum(Regions);
    for (auto& Id:State.RegionIds) Ar << Id;
    const int32 Cuts=Count(Ar,int32(Wood.cuts.size()),8192,20);
    if (Ar.IsLoading()) Wood.cuts.resize(Cuts);
    for (auto& Cut:Wood.cuts)
    {
        uint64 Id=Cut.id;
        Ar << Id << Cut.anchor;
        Cut.id=Id;
        Cells(Ar,Cut.removed);
    }
    if (Ar.IsError() || size_t(Regions)!=Wood.solid.size() ||
        !experiment::TreeCutGeometry::ValidateMaterial(Wood,1.e-14)) Ar.SetError();
}

void Fields(FArchive& Ar,FTreeCheckpointValue& V)
{
    uint32 Schema=1;
    Ar << Schema << V.ConfigRevision << V.Revision << V.Epoch << V.Generation << V.LastRegion << V.LastCut
        << V.Serial << V.Center.X << V.Center.Y << V.Center.Z << V.Radius
        << V.Run << V.Recovery << V.Capture << V.SpatialRevision << V.LogicalSeconds;
    const int32 Removed=Count(Ar,V.Retired.Num(),65536,8);
    if (Ar.IsLoading()) V.Retired.SetNum(Removed);
    for (auto& Id:V.Retired) Ar << Id;
    const int32 Trees=Count(Ar,V.Trees.Num(),65536,128);
    if (Schema!=1 || !V.ConfigRevision || !V.Revision || !V.Epoch || !V.Generation || !V.LastRegion ||
        !V.Run || !V.Capture || !V.SpatialRevision || !FMath::IsFinite(V.LogicalSeconds) || V.LogicalSeconds<0 ||
        V.Center.ContainsNaN() || !(V.Radius>0) || !FMath::IsFinite(V.Radius) || Trees<=0)
    {
        Ar.SetError();
        return;
    }
    if (Ar.IsLoading()) V.Trees.SetNum(Trees);
    for (auto& Item:V.Trees)
    {
        Entry(Ar,Item);
        if (Ar.IsError() || Ar.Tell()>ByteLimit) { Ar.SetError(); return; }
    }
}
}

bool FTreeCheckpointValue::Encode(const FTreeCheckpointValue& In,TArray<uint8>& Out)
{
    FTreeCheckpointValue V=In;
    TArray<uint8> Bytes;
    FMemoryWriter Ar(Bytes,true);
    TreeArchive::Fields(Ar,V);
    if (Ar.IsError()) return false;
    Out=MoveTemp(Bytes);
    return true;
}

std::optional<FTreeCheckpointValue> FTreeCheckpointValue::Decode(TConstArrayView<uint8> Bytes)
{
    if (Bytes.IsEmpty() || Bytes.Num()>TreeArchive::ByteLimit) return {};
    TArray<uint8> Buffer(Bytes);
    FMemoryReader Ar(Buffer,true);
    FTreeCheckpointValue V;
    TreeArchive::Fields(Ar,V);
    if (Ar.IsError() || !Ar.AtEnd()) return {};
    return V;
}
