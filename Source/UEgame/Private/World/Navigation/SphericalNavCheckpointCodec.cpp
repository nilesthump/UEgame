#include "World/Navigation/SphericalNavCheckpointParticipant.h"
#include "Misc/PackageName.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
constexpr uint32 FormatVersion=1;
constexpr int32 MaxPath=4096, MaxEntries=65536;
constexpr int32 HeaderSize=sizeof(uint32)+2*sizeof(uint64)+3*sizeof(int32);
constexpr int32 GeometrySize=4*sizeof(uint64)+sizeof(uint8);
constexpr int32 GoalSize=3*sizeof(uint64)+3*sizeof(double);

bool Valid(const FSphericalNavCheckpointValue& V)
{
    if (!V.ConfigRevision || !V.SpatialRevision || !FPackageName::IsValidObjectPath(V.ConfigPath) ||
        V.Geometry.Num()>MaxEntries || V.Goals.Num()>MaxEntries) return false;
    uint64 Last{};
    for (const auto& G:V.Geometry)
    {
        if (G.Key.entity<=Last || !G.Key.generation || !G.Key.geometryRevision) return false;
        Last=G.Key.entity;
    }
    Last=0;
    for (const auto& G:V.Goals)
    {
        if (G.Entity<=Last || !G.Generation || !G.GoalRevision || G.WorldGoal.ContainsNaN()) return false;
        Last=G.Entity;
    }
    return true;
}

void GeometryFields(FArchive& Ar,FSphericalNavObstacleValue& Value)
{
    auto& K=Value.Key;
    uint64 E=K.entity,G=K.generation,R=K.geometryRevision,P=K.poseRevision;
    uint8 Present=Value.Present?1:0;
    Ar << E << G << R << P << Present;
    if (Present>1) Ar.SetError();
    Value={{E,G,R,P},Present!=0};
}
void GoalFields(FArchive& Ar,FSphericalNavGoalValue& G)
{
    Ar << G.Entity << G.Generation << G.GoalRevision << G.WorldGoal.X << G.WorldGoal.Y << G.WorldGoal.Z;
}
}

bool FSphericalNavCheckpointValue::Encode(const FSphericalNavCheckpointValue& V,TArray<uint8>& Out)
{
    if (!Valid(V)) return false;
    const FTCHARToUTF8 Path(*V.ConfigPath);
    int32 Length=Path.Length(),GeometryCount=V.Geometry.Num(),GoalCount=V.Goals.Num();
    if (Length<=0 || Length>MaxPath) return false;
    TArray<uint8> Bytes;
    FMemoryWriter Ar(Bytes,true);
    uint32 Version=FormatVersion;
    uint64 C=V.ConfigRevision,S=V.SpatialRevision;
    Ar << Version << C << S << Length << GeometryCount << GoalCount;
    Ar.Serialize(const_cast<ANSICHAR*>(Path.Get()),Length);
    for (auto G:V.Geometry) GeometryFields(Ar,G);
    for (auto G:V.Goals) GoalFields(Ar,G);
    if (Ar.IsError()) return false;
    Out=MoveTemp(Bytes);
    return true;
}

std::optional<FSphericalNavCheckpointValue> FSphericalNavCheckpointValue::Decode(TConstArrayView<uint8> In)
{
    if (In.Num()<=HeaderSize || In.Num()>HeaderSize+MaxPath+MaxEntries*(GeometrySize+GoalSize)) return std::nullopt;
    TArray<uint8> Bytes(In);
    FMemoryReader Ar(Bytes,true);
    FSphericalNavCheckpointValue V;
    uint32 Version{};
    int32 Length{},GeometryCount{},GoalCount{};
    Ar << Version << V.ConfigRevision << V.SpatialRevision << Length << GeometryCount << GoalCount;
    if (Version!=FormatVersion || Length<=0 || Length>MaxPath || GeometryCount<0 || GeometryCount>MaxEntries ||
        GoalCount<0 || GoalCount>MaxEntries || In.Num()!=HeaderSize+Length+GeometryCount*GeometrySize+GoalCount*GoalSize)
        return std::nullopt;
    const auto* Raw=reinterpret_cast<const ANSICHAR*>(Bytes.GetData()+Ar.Tell());
    const FUTF8ToTCHAR Path(Raw,Length);
    V.ConfigPath=FString(Path.Length(),Path.Get());
    const FTCHARToUTF8 Checked(*V.ConfigPath);
    if (Checked.Length()!=Length || FMemory::Memcmp(Raw,Checked.Get(),Length)) return std::nullopt;
    Ar.Seek(Ar.Tell()+Length);
    V.Geometry.SetNum(GeometryCount);
    V.Goals.SetNum(GoalCount);
    for (auto& G:V.Geometry) GeometryFields(Ar,G);
    for (auto& G:V.Goals) GoalFields(Ar,G);
    if (Ar.IsError() || !Ar.AtEnd() || !Valid(V)) return std::nullopt;
    return V;
}
