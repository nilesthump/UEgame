#include "World/Player/PlayerCheckpointParticipant.h"
#include "Misc/PackageName.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
constexpr uint32 Schema=1;
constexpr int32 MaxPathBytes=4096;

void VectorFields(FArchive& Ar,FVector& V)
{
    Ar << V.X << V.Y << V.Z;
}
void Fields(FArchive& Ar,FPlayerCheckpointValue& V)
{
    Ar << V.ConfigRevision << V.SpatialRevision << V.Run << V.Generation << V.Capture << V.Entity << V.EntityGeneration
       << V.LogicalSeconds;
    VectorFields(Ar,V.Location);
    VectorFields(Ar,V.Velocity);
    VectorFields(Ar,V.PendingLaunch);
    VectorFields(Ar,V.PendingImpulse);
    VectorFields(Ar,V.PendingForce);
    Ar << V.Orientation.X << V.Orientation.Y << V.Orientation.Z << V.Orientation.W
       << V.Control.Pitch << V.Control.Yaw << V.Control.Roll << V.Mode << V.FirstPerson << V.JumpCount << V.MaxSpeed;
    const auto& S=V.Support;
    uint64 Entity=S.entity,Gen=S.generation,Geometry=S.geometryRevision,Pose=S.poseRevision;
    Ar << Entity << Gen << Geometry << Pose;
    V.Support={Entity,Gen,Geometry,Pose};
    Ar << V.LastOccurrence << V.LastDodge << V.DodgeSerial << V.StartOrder
       << V.Started << V.WindowEnd << V.RemainingCm << V.Speed;
    VectorFields(Ar,V.DodgeDirection);
}
}
bool FPlayerCheckpointValue::IsWellFormed() const
{
    const auto& V=*this;
    if (!FPackageName::IsValidObjectPath(V.ConfigPath) || !V.ConfigRevision || !V.SpatialRevision ||
        !V.Run || !V.Capture || V.Entity!=1 || V.EntityGeneration!=1 || V.Generation==MAX_uint64 ||
        !FMath::IsFinite(V.LogicalSeconds) || V.LogicalSeconds<0 || V.Location.ContainsNaN() || V.Velocity.ContainsNaN() ||
        V.PendingForce.ContainsNaN() || V.PendingImpulse.ContainsNaN() || V.PendingLaunch.ContainsNaN() ||
        V.Orientation.ContainsNaN() || !V.Orientation.IsNormalized() || V.Control.ContainsNaN() ||
        V.FirstPerson>1 || V.JumpCount<0 || !FMath::IsFinite(V.MaxSpeed) || V.MaxSpeed<=0 ||
        (V.Mode!=MOVE_Falling && V.Mode!=MOVE_Walking && V.Mode!=MOVE_Custom) ||
        V.LastOccurrence==MAX_uint64 || V.LastDodge==MAX_uint64) return false;
    if (V.Support!=experiment::material::GeometryKey{} &&
        (V.Mode==MOVE_Falling || !V.Support.entity || V.Support.entity==V.Entity ||
         !V.Support.generation || !V.Support.geometryRevision)) return false;
    if (!V.DodgeSerial)
        return V.Mode!=MOVE_Custom && !V.StartOrder && V.Started==0 && V.WindowEnd==0 &&
            V.RemainingCm==0 && V.Speed==0 && V.DodgeDirection.IsZero();
    return V.DodgeSerial==V.LastDodge && V.StartOrder && V.StartOrder<=V.LastOccurrence &&
        FMath::IsFinite(V.Started) && V.Started>=0 && V.Started<=V.LogicalSeconds &&
        FMath::IsFinite(V.WindowEnd) && V.WindowEnd>V.Started &&
        FMath::IsFinite(V.Speed) && V.Speed>0 && FMath::IsFinite(V.RemainingCm) &&
        V.RemainingCm>=0 && (V.Mode==MOVE_Custom)==(V.RemainingCm>0) &&
        !V.DodgeDirection.ContainsNaN() && (V.DodgeDirection.IsNormalized() || (!V.RemainingCm && V.DodgeDirection.IsZero()));
}

bool FPlayerCheckpointValue::Encode(const FPlayerCheckpointValue& Value,TArray<uint8>& Out)
{
    if (!Value.IsWellFormed()) return false;
    const FTCHARToUTF8 Raw(*Value.ConfigPath);
    int32 Size=Raw.Length();
    if (Size<=0 || Size>MaxPathBytes) return false;
    TArray<uint8> Bytes;
    FMemoryWriter Ar(Bytes,true);
    uint32 Version=Schema;
    Ar << Version << Size;
    Ar.Serialize(const_cast<ANSICHAR*>(Raw.Get()),Size);
    auto Copy=Value;
    Fields(Ar,Copy);
    if (Ar.IsError()) return false;
    Out=MoveTemp(Bytes);
    return true;
}
std::optional<FPlayerCheckpointValue> FPlayerCheckpointValue::Decode(TConstArrayView<uint8> In)
{
    if (In.Num()<=8 || In.Num()>MaxPathBytes+512) return {};
    TArray<uint8> Bytes(In);
    FMemoryReader Ar(Bytes,true);
    uint32 Version{};
    int32 Size{};
    Ar << Version << Size;
    if (Ar.IsError() || Version!=Schema || Size<=0 || Size>MaxPathBytes || Size>Ar.TotalSize()-Ar.Tell()) return {};
    const auto* Raw=reinterpret_cast<const ANSICHAR*>(Bytes.GetData()+Ar.Tell());
    const FUTF8ToTCHAR Path(Raw,Size);
    FPlayerCheckpointValue V;
    V.ConfigPath=FString(Path.Length(),Path.Get());
    const FTCHARToUTF8 Checked(*V.ConfigPath);
    if (Checked.Length()!=Size || FMemory::Memcmp(Raw,Checked.Get(),Size)) return {};
    Ar.Seek(Ar.Tell()+Size);
    Fields(Ar,V);
    if (Ar.IsError() || !Ar.AtEnd() || !V.IsWellFormed()) return {};
    return V;
}
