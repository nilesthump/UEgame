#include "Combat/CombatCheckpointParticipant.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
template<class T>
void CombatUInt(FArchive& Ar,T& N)
{
    uint64 Value=N;
    Ar<<Value;
    N=Value;
}

void CombatBool(FArchive& Ar,bool& Flag)
{
    uint8 B=Flag ? 1 : 0;
    Ar<<B;
    if (B>1) Ar.SetError();
    Flag=B==1;
}

void Entity(FArchive& Ar,experiment::CombatEntityKey& K)
{
    CombatUInt(Ar,K.run);
    CombatUInt(Ar,K.entity);
    CombatUInt(Ar,K.generation);
}

void Action(FArchive& Ar,experiment::CombatActionKey& K)
{
    Entity(Ar,K.source);
    CombatUInt(Ar,K.serial);
}

void Vector(FArchive& Ar,FVector& V) { Ar<<V.X<<V.Y<<V.Z; }
void Point(FArchive& Ar,experiment::Vec3d& V) { Ar<<V.x<<V.y<<V.z; }

bool ListCount(FArchive& Ar,int32& N,int32 MinimumBytes)
{
    Ar<<N;
    return !Ar.IsError() && N>=0 && (!Ar.IsLoading() || N<=(Ar.TotalSize()-Ar.Tell())/MinimumBytes);
}

bool Swing(FArchive& Ar,FWeaponSwingRuntime& S)
{
    Action(Ar,S.Action);
    Vector(Ar,S.Aim);
    Vector(Ar,S.Axis);
    Ar<<S.Elapsed<<S.TargetRevision;
    CombatBool(Ar,S.bVertical);
    int32 N=int32(S.Damaged.size());
    if (!ListCount(Ar,N,24)) return false;
    if (Ar.IsLoading()) S.Damaged.resize(N);
    for (auto& Target:S.Damaged) Entity(Ar,Target);
    auto& C=S.Cut;
    Action(Ar,C.Action);
    CombatUInt(Ar,C.Revision);
    Ar<<C.LimitCm;
    bool bPrefix=C.LastCommitted.has_value();
    CombatBool(Ar,bPrefix);
    if (bPrefix)
    {
        if (Ar.IsLoading()) C.LastCommitted.emplace();
        auto& P=*C.LastCommitted;
        CombatUInt(Ar,P.run);
        CombatUInt(Ar,P.recoveryGeneration);
        CombatUInt(Ar,P.epoch);
        CombatUInt(Ar,P.driverGeneration);
        CombatUInt(Ar,P.stepSerial);
        CombatUInt(Ar,P.contactGroup);
        CombatUInt(Ar,P.boundaryOrder);
        Ar<<P.beginWorldSeconds<<P.endWorldSeconds;
    }
    N=int32(C.Entries.size());
    if (!ListCount(Ar,N,24)) return false;
    if (Ar.IsLoading()) C.Entries.resize(N);
    for (auto& E:C.Entries)
    {
        CombatUInt(Ar,E.Lineage);
        CombatUInt(Ar,E.CutId);
        Ar<<E.UsedCm;
    }
    return !Ar.IsError();
}

bool Member(FArchive& Ar,FCombatSavedMember& M)
{
    auto& L=M.Life;
    Entity(Ar,L.State.key);
    uint8 Role=uint8(L.State.role);
    Ar<<Role;
    if (Role>uint8(experiment::CombatRole::StoryParticipant)) return false;
    L.State.role=experiment::CombatRole(Role);
    CombatUInt(Ar,L.State.revision);
    Ar<<L.State.health<<L.StaggerUntil<<L.LaunchSerial<<L.ConsumedLaunch<<M.LastAction;
    auto& W=M.Weapon;
    Ar<<W.Entity;
    if (!W.Entity) return true;
    Entity(Ar,W.Bearer);
    CombatBool(Ar,W.bClub);
    CombatBool(Ar,W.bDropped);
    CombatBool(Ar,W.bResting);
    Vector(Ar,W.DropVelocity);
    Vector(Ar,W.Segment.A);
    Vector(Ar,W.Segment.B);
    Ar<<W.Segment.Radius;
    bool bSwing=W.Swing.IsSet();
    CombatBool(Ar,bSwing);
    if (!bSwing) return !Ar.IsError();
    if (Ar.IsLoading()) W.Swing.Emplace();
    return Swing(Ar,*W.Swing);
}

bool Fields(FArchive& Ar,FCombatCheckpointValue& V)
{
    uint32 Schema=2;
    Ar<<Schema;
    if (Schema!=1 && Schema!=2) return false;
    Ar<<V.Run<<V.Generation<<V.Capture<<V.SpatialRevision<<V.ConfigRevision<<V.Step<<V.LogicalSeconds;
    if (Schema==2) CombatBool(Ar,V.bClosed);
    int32 N=V.Members.Num();
    if (!ListCount(Ar,N,81) || (N<7 && (N!=3 || Schema!=2 || V.bClosed))) return false;
    if (Ar.IsLoading()) V.Members.SetNum(N);
    for (auto& M:V.Members) if (!Member(Ar,M)) return false;
    N=V.Flights.Num();
    if (!ListCount(Ar,N,200)) return false;
    if (Ar.IsLoading()) V.Flights.SetNum(N);
    for (auto& P:V.Flights)
    {
        Ar<<P.Entity<<P.SpatialRevision<<P.ConfigRevision;
        Action(Ar,P.Action);
        uint8 Move=uint8(P.Move);
        Ar<<Move;
        P.Move=experiment::CombatMove(Move);
        if (P.Move!=experiment::CombatMove::Fireball && P.Move!=experiment::CombatMove::Rock) return false;
        auto& F=P.Launch.frame;
        Point(Ar,F.centerMeters);
        Ar<<F.radiusMeters;
        Point(Ar,F.east);
        Point(Ar,F.north);
        Point(Ar,F.up);
        Point(Ar,F.northAxis);
        Point(Ar,F.primeMeridian);
        Point(Ar,P.Launch.muzzleMeters);
        Point(Ar,P.Launch.direction);
        Ar<<P.Launch.rangeMeters<<P.Travelled;
        CombatBool(Ar,P.bEnded);
    }
    N=V.Reserved.Num();
    if (!ListCount(Ar,N,8)) return false;
    if (Ar.IsLoading()) V.Reserved.SetNum(N);
    for (auto& Key:V.Reserved) Ar<<Key;
    return !Ar.IsError() && V.Run && V.Capture && V.ConfigRevision && V.SpatialRevision &&
        FMath::IsFinite(V.LogicalSeconds) && V.LogicalSeconds>=0;
}
}

bool FCombatCheckpointValue::Encode(const FCombatCheckpointValue& Value,TArray<uint8>& Bytes)
{
    auto Copy=Value;
    TArray<uint8> Buffer;
    FMemoryWriter Ar(Buffer,true);
    if (!Fields(Ar,Copy)) return false;
    Bytes=MoveTemp(Buffer);
    return true;
}

std::optional<FCombatCheckpointValue> FCombatCheckpointValue::Decode(TConstArrayView<uint8> Bytes)
{
    TArray<uint8> Buffer(Bytes);
    FMemoryReader Ar(Buffer,true);
    FCombatCheckpointValue Result;
    if (!Fields(Ar,Result) || !Ar.AtEnd()) return {};
    return Result;
}
