#include "Revisit/RevisitCheckpointParticipant.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
constexpr uint32 RevisitSchema = 1;
void Fields(FArchive& Ar, FRevisitCheckpointValue& Value)
{
    auto& Job = Value.Layout;
    uint8 Branch = uint8(Job.Branch);
    Ar << Job.Run << Job.Token << Job.Epoch << Job.Recovery << Job.Revision << Job.ChildStory
       << Job.TeacherEntity << Job.CrowdEntity << Branch << Value.Capture << Value.Spatial << Value.Content
       << Value.NextGeneration << Value.Approach << Value.RetryRemaining << Value.Met
       << Value.NearCrowd << Value.InterruptedSlot;
    if (Ar.IsLoading()) Job.Branch = experiment::RescueMethod(Branch);
}
}

bool FRevisitCheckpointValue::IsWellFormed() const
{
    const auto& Job = Layout;
    if (!Job.Run || !Capture || !Spatial || !Content || !NextGeneration || NextGeneration == MAX_uint64 ||
        Approach == MAX_uint64 || !FMath::IsFinite(RetryRemaining) || RetryRemaining < 0. || Met > 1 ||
        NearCrowd > 1 || InterruptedSlot > 3 || (Met && !Approach)) return false;
    if (!Job.Token)
        return !Job.Epoch && !Job.Revision && !Job.ChildStory && !Job.TeacherEntity && !Job.CrowdEntity &&
            Job.Branch == experiment::RescueMethod::Sword && !Met && !NearCrowd && !Approach &&
            !InterruptedSlot && RetryRemaining == 0.;
    return Job.Epoch && Job.Revision && Job.ChildStory && Job.TeacherEntity && Job.CrowdEntity &&
        Job.TeacherEntity != Job.CrowdEntity && experiment::RevisitRules::Describe(Job.Branch,
        experiment::RevisitSlot::Teacher).has_value();
}

bool FRevisitCheckpointValue::Encode(const FRevisitCheckpointValue& Value, TArray<uint8>& Out)
{
    if (!Value.IsWellFormed()) return false;
    TArray<uint8> Bytes;
    FMemoryWriter Ar(Bytes,true);
    uint32 Schema = RevisitSchema;
    Ar << Schema;
    auto Copy = Value;
    Fields(Ar,Copy);
    if (Ar.IsError()) return false;
    Out = MoveTemp(Bytes);
    return true;
}

std::optional<FRevisitCheckpointValue> FRevisitCheckpointValue::Decode(TConstArrayView<uint8> Input)
{
    if (Input.Num() != int32(sizeof(uint32)+13*sizeof(uint64)+sizeof(double)+4*sizeof(uint8))) return {};
    TArray<uint8> Bytes(Input);
    FMemoryReader Ar(Bytes,true);
    uint32 Schema{};
    Ar << Schema;
    FRevisitCheckpointValue Value;
    Fields(Ar,Value);
    if (Ar.IsError() || !Ar.AtEnd() || Schema != RevisitSchema || !Value.IsWellFormed()) return {};
    return Value;
}
