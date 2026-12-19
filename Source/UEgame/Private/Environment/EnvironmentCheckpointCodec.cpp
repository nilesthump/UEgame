#include "Environment/EnvironmentCheckpointParticipant.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace {
using namespace experiment;
constexpr uint32 Schema=1;
constexpr uint32 MaxRows=1000000;
constexpr int32 MaxBytes=128*1024*1024;

template<class Value,class Fn>
void Rows(FArchive& Ar,std::vector<Value>& Entries,uint32 MinBytes,Fn Fields)
{
    if (Ar.IsError() || Entries.size()>MaxRows) { Ar.SetError(); return; }
    uint32 Count=uint32(Entries.size());
    Ar << Count;
    if (Ar.IsError() || Count>MaxRows || (Ar.IsLoading() && int64(Count)*MinBytes>Ar.TotalSize()-Ar.Tell()))
    { Ar.SetError(); return; }
    if (Ar.IsLoading()) Entries.resize(Count);
    for (auto& Item:Entries)
    {
        Fields(Ar,Item);
        if (Ar.IsError()) break;
    }
}

template<class T>
void Tag(FArchive& Ar,T& Item,uint8 Max)
{
    uint8 Raw=uint8(Item);
    Ar << Raw;
    if (Raw>Max) Ar.SetError();
    Item=static_cast<T>(Raw);
}

void ClockFields(FArchive& Ar,EnvironmentClock& Value)
{
    Ar << Value.seconds;
    Tag(Ar,Value.schedule,1);
    Tag(Ar,Value.rainEvents,2);
    if (!EnvironmentRules::Valid(Value)) Ar.SetError();
}

void RegionFields(FArchive& Ar,EnvironmentRegionId& Id)
{
    uint64 A=Id.lineage,B=Id.region;
    Ar << A << B;
    Id={A,B};
    if (!A || !B) Ar.SetError();
}
void MaterialFields(FArchive& Ar,EnvironmentFuel& Fuel)
{
    RegionFields(Ar,Fuel.id);
    Tag(Ar,Fuel.kind,3);
    Ar << Fuel.capacity << Fuel.remaining << Fuel.rate << Fuel.intensity << Fuel.wetness << Fuel.charred;
    Tag(Ar,Fuel.source,1);
    if (!EnvironmentRules::Valid(Fuel)) Ar.SetError();
}
void BindingFields(FArchive& Ar,FEnvironmentRegionBinding& Binding)
{
    uint64 E=Binding.Key.entity,G=Binding.Key.generation,R=Binding.Key.geometryRevision,P=Binding.Key.poseRevision;
    Ar << E << G << R << P;
    Binding.Key={E,G,R,P};
    if (!E || !G || !R || !P) Ar.SetError();
    RegionFields(Ar,Binding.Origin);
}
void DamageFields(FArchive& Ar,EnvironmentDamage& Damage)
{
    RegionFields(Ar,Damage.source);
    uint64 Revision=Damage.spatialRevision;
    auto& P=Damage.rootLocalMeters;
    Ar << Revision << P.x << P.y << P.z << Damage.first << Damage.last << Damage.severity;
    Damage.spatialRevision=Revision;
    if (!Revision || !FMath::IsFinite(P.x) || !FMath::IsFinite(P.y) || !FMath::IsFinite(P.z) ||
        !(Damage.first>=0 && Damage.last>Damage.first && FMath::IsFinite(Damage.last) &&
        Damage.severity>0 && Damage.severity<=1)) Ar.SetError();
}

void Fields(FArchive& Ar,FEnvironmentCheckpointValue& Value)
{
    auto& State=Value.Runtime;
    auto& Lease=State.Lease;
    uint32 Version=Schema;
    Ar << Version << Value.Capture << Value.LogicalSeconds << Value.ConfigRevision << Value.SpatialRevision
        << Value.Center << Value.RadiusCm
        << Lease.Run << Lease.Recovery << Lease.Epoch << Lease.Generation;
    if (Version!=Schema || !Value.Capture || !FMath::IsFinite(Value.LogicalSeconds) || Value.LogicalSeconds<0 ||
        !Value.ConfigRevision || !Value.SpatialRevision || Value.Center.ContainsNaN() ||
        !(Value.RadiusCm>0 && FMath::IsFinite(Value.RadiusCm)) || !Lease.Run || !Lease.Epoch || !Lease.Generation)
    { Ar.SetError(); return; }
    ClockFields(Ar,State.Clock);
    Tag(Ar,State.Mode,uint8(EEnvironmentMode::Standby));
    Ar << State.Step << State.Group << State.Revision << State.Token << State.LayoutRevision << State.NextGrass;
    if (!State.Revision || State.Mode==EEnvironmentMode::Inactive || State.NextGrass<100000 || State.NextGrass>1000000)
    { Ar.SetError(); return; }
    Rows(Ar,State.Materials,66,MaterialFields);
    Rows(Ar,State.Bindings,48,BindingFields);
    Rows(Ar,State.History,72,DamageFields);
    uint32 Count=State.Layout.Num();
    Ar << Count;
    if (Ar.IsError() || Count>MaxRows || State.Materials.empty() || State.Materials.size()!=State.Bindings.size() ||
        (Ar.IsLoading() && int64(Count)*90>Ar.TotalSize()-Ar.Tell())) { Ar.SetError(); return; }
    if (Ar.IsLoading()) State.Layout.SetNum(int32(Count));
    for (auto& Layout:State.Layout)
    {
        Ar << Layout.Entity << Layout.Transform;
        Tag(Ar,Layout.bShoot,1);
        Tag(Ar,Layout.bDeadwood,1);
        if (!Layout.Transform.IsValid() || !Layout.Transform.GetScale3D().Equals(FVector::OneVector) ||
            Layout.Entity<100000 || Layout.Entity>=State.NextGrass) { Ar.SetError(); return; }
    }
    bool bOutcome=Value.Outcome.has_value();
    Tag(Ar,bOutcome,1);
    if (bOutcome)
    {
        if (Ar.IsLoading()) Value.Outcome.emplace();
        auto& Old=*Value.Outcome;
        uint64 Run=Old.key.run,Recovery=Old.key.recovery,Epoch=Old.key.epoch,Revision=Old.key.revision,
            Token=Old.key.token,Space=Old.spatialRevision;
        Ar << Run << Recovery << Epoch << Revision << Token << Space;
        Old.key={Run,Recovery,Epoch,Revision,Token};
        Old.spatialRevision=Space;
        ClockFields(Ar,Old.clock);
        Rows(Ar,Old.materials,66,MaterialFields);
        Rows(Ar,Old.history,72,DamageFields);
        Rows(Ar,Old.blocked,16,RegionFields);
        if (Run!=Lease.Run || Recovery!=Lease.Recovery || Token!=State.Token || Space!=Value.SpatialRevision ||
            !EnvironmentRules::CanSealOldEra(Old.clock,{},Old.materials)) Ar.SetError();
    }
}
}

bool FEnvironmentCheckpointValue::Encode(const FEnvironmentCheckpointValue& Value,TArray<uint8>& Out)
{
    auto Copy=Value;
    TArray<uint8> Bytes;
    FMemoryWriter Writer(Bytes,true);
    Fields(Writer,Copy);
    if (Writer.IsError() || Bytes.Num()>MaxBytes) return false;
    Out=MoveTemp(Bytes);
    return true;
}

std::optional<FEnvironmentCheckpointValue> FEnvironmentCheckpointValue::Decode(TConstArrayView<uint8> In)
{
    if (In.Num()<120 || In.Num()>MaxBytes) return {};
    TArray<uint8> Bytes(In);
    FMemoryReader Reader(Bytes,true);
    FEnvironmentCheckpointValue Value;
    Fields(Reader,Value);
    if (Reader.IsError() || Reader.Tell()!=Reader.TotalSize()) return {};
    return Value;
}
