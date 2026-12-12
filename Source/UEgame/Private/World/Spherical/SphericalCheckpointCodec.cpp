#include "World/Spherical/SphericalCheckpointParticipant.h"


#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Misc/PackageName.h"

namespace
{
constexpr uint32 SphericalFormat=1;
constexpr int32 MaxPathBytes=4096;
void SerializeVector(FArchive& Ar,experiment::Vec3d& V)
{
    Ar << V.x << V.y << V.z;
}
void SerializeFrame(FArchive& Ar,experiment::SphericalFrame& F)
{
    SerializeVector(Ar,F.centerMeters);
    Ar << F.radiusMeters;
    SerializeVector(Ar,F.east);
    SerializeVector(Ar,F.north);
    SerializeVector(Ar,F.up);
    SerializeVector(Ar,F.northAxis);
    SerializeVector(Ar,F.primeMeridian);
}
}
bool FSphericalCheckpointValue::Encode(const FSphericalCheckpointValue& V,TArray<uint8>& Out)
{
    if (!V.SpatialRevision || !FPackageName::IsValidObjectPath(V.ConfigPath) ||
        !experiment::SphericalMath::IsValid(V.Frame)) return false;
    FTCHARToUTF8 Path(*V.ConfigPath);
    if (Path.Length()<=0 || Path.Length()>MaxPathBytes) return false;
    TArray<uint8> Bytes;
    FMemoryWriter Ar(Bytes,true);
    uint32 Format=SphericalFormat;
    int32 Length=Path.Length();
    uint64 Revision=V.SpatialRevision;
    Ar << Format << Revision << Length;
    Ar.Serialize(const_cast<void*>(static_cast<const void*>(Path.Get())), Length);
    auto Frame=V.Frame;
    SerializeFrame(Ar,Frame);
    if (Ar.IsError()) return false;
    Out=MoveTemp(Bytes);
    return true;
}
std::optional<FSphericalCheckpointValue> FSphericalCheckpointValue::Decode(TConstArrayView<uint8> In)
{
    constexpr int32 FixedSize=sizeof(uint32)+sizeof(uint64)+sizeof(int32)+19*sizeof(double);
    if (In.Num()<=FixedSize || In.Num()>FixedSize+MaxPathBytes) return std::nullopt;
    TArray<uint8> Bytes(In);
    FMemoryReader Ar(Bytes,true);
    uint32 Format=0;
    int32 Length=0;
    FSphericalCheckpointValue Result;
    Ar << Format << Result.SpatialRevision << Length;
    if (Format!=SphericalFormat || !Result.SpatialRevision || Length!=In.Num()-FixedSize) return std::nullopt;
    const auto* Text=reinterpret_cast<const ANSICHAR*>(Bytes.GetData()+Ar.Tell());
    FUTF8ToTCHAR Path(Text,Length);
    Result.ConfigPath=FString(Path.Length(),Path.Get());
    FTCHARToUTF8 Checked(*Result.ConfigPath);
    if (Checked.Length()!=Length || FMemory::Memcmp(Text,Checked.Get(),Length) ||
        !FPackageName::IsValidObjectPath(Result.ConfigPath)) return std::nullopt;
    Ar.Seek(Ar.Tell()+Length);
    SerializeFrame(Ar,Result.Frame);
    if (Ar.IsError() || !Ar.AtEnd() || !experiment::SphericalMath::IsValid(Result.Frame)) return std::nullopt;
    return Result;
}
