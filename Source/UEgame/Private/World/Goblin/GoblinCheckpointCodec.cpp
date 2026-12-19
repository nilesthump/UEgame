#include "World/Goblin/GoblinCheckpointParticipant.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
template<typename T>
void GoblinNumber(FArchive& Ar,T& Number)
{
    uint64 Bits=Number;
    Ar<<Bits;
    Number=Bits;
}

template<typename T>
void GoblinTag(FArchive& Ar,T& Item,uint8 Last)
{
    uint8 Value=uint8(Item);
    Ar<<Value;
    if (Value>Last) Ar.SetError();
    Item=T(Value);
}

void GoblinEntity(FArchive& Ar,experiment::CombatEntityKey& Key)
{
    GoblinNumber(Ar,Key.run);
    GoblinNumber(Ar,Key.entity);
    GoblinNumber(Ar,Key.generation);
}

bool GoblinFields(FArchive& Ar,FGoblinCheckpointValue& V)
{
    Ar<<V.Run<<V.Generation<<V.Capture<<V.SpatialRevision<<V.ConfigRevision<<V.LogicalSeconds;
    GoblinTag(Ar,V.Target.target,uint8(experiment::EncounterTarget::None));
    GoblinNumber(Ar,V.Target.revision);
    GoblinNumber(Ar,V.Target.lastDirected);
    GoblinTag(Ar,V.bStarted,1);
    if (Ar.IsLoading()) V.Members.SetNum(6);
    if (V.Members.Num()!=6) return false;
    for (auto& Item:V.Members)
    {
        Ar<<Item.Entity<<Item.Location<<Item.Rotation<<Item.Velocity<<Item.PendingLaunch<<Item.PendingImpulse
            <<Item.PendingForce<<Item.Movement<<Item.Behavior.GoalRevision;
        auto& Pickup=Item.Behavior.Pickup;
        auto& Cadence=Item.Behavior.Cadence;
        GoblinTag(Ar,Pickup.mode,uint8(experiment::PickupMode::Unarmed));
        GoblinNumber(Ar,Pickup.attempt);
        GoblinNumber(Ar,Pickup.obstacleRevision);
        Ar<<Pickup.bestMeters<<Pickup.progressAt<<Pickup.retryAt<<Cadence.eligibleAt;
        GoblinTag(Ar,Cadence.nextVertical,1);
        bool Active=Item.Punch.IsSet();
        GoblinTag(Ar,Active,1);
        if (Ar.IsError()) return false;
        if (!Active) continue;
        if (Ar.IsLoading()) Item.Punch.Emplace();
        auto& Punch=*Item.Punch;
        GoblinEntity(Ar,Punch.Action.source);
        GoblinNumber(Ar,Punch.Action.serial);
        Ar<<Punch.TargetRevision<<Punch.Aim<<Punch.Elapsed;
        int32 Hits=int32(Punch.Damaged.size());
        Ar<<Hits;
        if (Ar.IsError() || Hits<0 || Hits>2) return false;
        if (Ar.IsLoading()) Punch.Damaged.resize(Hits);
        for (auto& Hit:Punch.Damaged) GoblinEntity(Ar,Hit);
    }
    return !Ar.IsError();
}
}

bool FGoblinCheckpointValue::Encode(const FGoblinCheckpointValue& Value,TArray<uint8>& Bytes)
{
    auto V=Value;
    TArray<uint8> Buffer;
    FMemoryWriter Ar(Buffer,true);
    if (!GoblinFields(Ar,V)) return false;
    Bytes=MoveTemp(Buffer);
    return true;
}

std::optional<FGoblinCheckpointValue> FGoblinCheckpointValue::Decode(TConstArrayView<uint8> Bytes)
{
    TArray<uint8> Buffer(Bytes);
    FMemoryReader Ar(Buffer,true);
    FGoblinCheckpointValue Result;
    if (!GoblinFields(Ar,Result) || !Ar.AtEnd()) return {};
    return Result;
}
