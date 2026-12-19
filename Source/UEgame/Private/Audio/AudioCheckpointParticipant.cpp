#include "Audio/AudioCheckpointParticipant.h"
#include "Audio/ExperimentAudioConfig.h"
#include "Audio/RevisitVoiceComponent.h"
#include "Misc/PackageName.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

using namespace experiment::checkpoint;
namespace
{
constexpr uint32 AudioSchema = 1;
constexpr int32 MaxPath = 4096;
constexpr int32 HeaderBytes = sizeof(uint32) * 2 + sizeof(uint64) * 2;
}

bool FAudioCheckpointValue::Encode(const FAudioCheckpointValue& V,TArray<uint8>& Out)
{
    Out.Reset();
    if (!V.Epoch || !V.ConfigRevision || !FPackageName::IsValidObjectPath(V.ConfigPath)) return false;
    const FTCHARToUTF8 Text(*V.ConfigPath);
    if (Text.Length() <= 0 || Text.Length() > MaxPath) return false;
    FMemoryWriter Ar(Out,true);
    uint32 Format = AudioSchema, Length = Text.Length();
    uint64 Epoch = V.Epoch, Revision = V.ConfigRevision;
    Ar << Format << Epoch << Revision << Length;
    Out.Append(reinterpret_cast<const uint8*>(Text.Get()),Length);
    return !Ar.IsError();
}
std::optional<FAudioCheckpointValue> FAudioCheckpointValue::Decode(TConstArrayView<uint8> In)
{
    if (In.Num() <= HeaderBytes || In.Num() > HeaderBytes + MaxPath) return std::nullopt;
    TArray<uint8> Bytes(In);
    FMemoryReader Ar(Bytes,true);
    FAudioCheckpointValue V;
    uint32 Format{},Length{};
    Ar << Format << V.Epoch << V.ConfigRevision << Length;
    if (Ar.IsError() || Format != AudioSchema || !V.Epoch || !V.ConfigRevision ||
        Length != uint32(In.Num()-HeaderBytes)) return std::nullopt;
    const auto* Start = reinterpret_cast<const ANSICHAR*>(In.GetData()+HeaderBytes);
    const FUTF8ToTCHAR Text(Start,Length);
    V.ConfigPath = FString(Text.Length(),Text.Get());
    const FTCHARToUTF8 Check(*V.ConfigPath);
    if (uint32(Check.Length()) != Length || FMemory::Memcmp(Check.Get(),Start,Length) ||
        !FPackageName::IsValidObjectPath(V.ConfigPath)) return std::nullopt;
    return V;
}

void FAudioCheckpointParticipant::BindForRun(UExperimentAudioConfig* InConfig)
{
    const auto Live = World.GetCheckpointBinding();
    // A bind notification for the same active run cannot reset a restore or a pending freeze.
    if (Run && Run == Live.Run && Config.Get()==InConfig) return;
    Run = Live.Run; Generation = Live.RecoveryGeneration; Config.Reset(InConfig);
    Frozen.reset(); Restore.reset(); Installed = {}; FrozenWorld = {}; ReadySerial = 0;
}
DomainVersion FAudioCheckpointParticipant::GetVersion() const
{
    const auto* Asset = Config.Get();
    const uint64 Revision = Asset && Asset->CheckpointRevision > 0 ? uint64(Asset->CheckpointRevision) : 0;
    return {Domain::Audio,AudioSchema,Revision,1};
}
StepResult FAudioCheckpointParticipant::FreezeForCapture(const Barrier& B,Proof& P)
{
    const auto Live = World.GetCheckpointBinding();
    if (!Config.IsValid() || !GetVersion().configRevision || !Run || Live.Run != Run || !Live.Epoch ||
        Live.RecoveryGeneration != Generation || B.run != Run || B.recoveryGeneration != Generation ||
        !B.captureId || !B.freezeToken || !std::isfinite(B.logicalWorldSeconds) || B.logicalWorldSeconds<0 ||
        (Restore && !ReadySerial)) return Step::Fault;
    if (Frozen && (*Frozen != B || FrozenWorld != Live)) return Step::Fault;
    Frozen = B; FrozenWorld = Live;
    const auto VoiceResult = Voice.FreezeForCheckpoint(B.freezeToken);
    if (VoiceResult != Step::Done) return VoiceResult;
    World.FreezeMedia(Live);
    if (!World.IsCheckpointMediaFrozen(Live)) return Step::Fault;
    P = {B,GetVersion(),true,true,true};
    return Step::Done;
}
std::optional<FAudioCheckpointValue> FAudioCheckpointParticipant::CaptureCheckpointValue(
    const Manifest& M,const Proof& P) const
{
    const auto* Asset = Config.Get();
    if (!Asset || !Frozen || *Frozen != P.barrier || !CanCapture(M,P,GetVersion()) ||
        !World.IsCheckpointMediaFrozen(FrozenWorld) || World.GetCheckpointBinding()!=FrozenWorld) return std::nullopt;
    return FAudioCheckpointValue{FrozenWorld.Epoch,GetVersion().configRevision,Asset->GetPathName()};
}
void FAudioCheckpointParticipant::ReleaseFreeze(const Barrier& B) noexcept
{
    if (!Frozen || *Frozen!=B) return;
    if (World.GetCheckpointBinding()==FrozenWorld) World.ResumeMedia(FrozenWorld);
    Voice.ReleaseCheckpointFreeze(B.freezeToken);
    Frozen.reset(); FrozenWorld = {};
}
void FAudioCheckpointParticipant::AbandonFreeze(const Barrier& B) noexcept
{
    if (!Frozen || *Frozen!=B) return;
    if (World.GetCheckpointBinding()==FrozenWorld)
    {
        Voice.ResetForBinding();
        World.FreezeMedia(FrozenWorld);
    }
    Frozen.reset(); FrozenWorld={};
}
bool FAudioCheckpointParticipant::ValidateCheckpointValue(const FAudioCheckpointValue& V,const Manifest& M,const Key& K) const
{
    const auto Version = GetVersion();
    return Config.IsValid() && Run && K.run==Run && M.barrier.run==Run && K.sourceCaptureId==M.barrier.captureId &&
        K.sourceCaptureId && K.restoreId && K.continuationId && K.recoveryGeneration>M.barrier.recoveryGeneration &&
        (Restore==K || K.recoveryGeneration>Generation) && V.Epoch && Version.configRevision &&
        V.ConfigRevision==Version.configRevision && Config->GetPathName()==V.ConfigPath &&
        std::count(M.versions.begin(),M.versions.end(),Version)==1 &&
        std::count_if(M.versions.begin(),M.versions.end(),[](const auto& D){return D.domain==Domain::Audio;})==1;
}
StepResult FAudioCheckpointParticipant::CancelAndDrain(const Key& K)
{
    if (Restore==K) return Step::Done;
    if (!Run || K.run!=Run || !K.sourceCaptureId || !K.restoreId || !K.continuationId ||
        K.recoveryGeneration<=Generation || !Config.IsValid()) return Step::Fault;
    Restore=K; Generation=K.recoveryGeneration; Installed={}; ReadySerial=0;
    // Revoke stale instance keys and callbacks before resetting the world mix.
    Voice.ResetForBinding(); World.ResetForBinding(); Frozen.reset(); FrozenWorld={};
    return Step::Done;
}
StepResult FAudioCheckpointParticipant::RestoreCheckpointValue(const FAudioCheckpointValue& V,const Manifest& M,const Key& K)
{
    if (Restore!=K || !ValidateCheckpointValue(V,M,K)) return Step::Fault;
    const FWorldAudioBinding Target{Run,V.Epoch,Generation};
    if (Installed==Target) return World.GetCheckpointBinding()==Target ? Step::Done : Step::Fault;
    if (!World.RestoreCheckpointBinding(Target,Config.Get())) return Step::Fault;
    World.FreezeMedia(Target);
    if (!World.IsCheckpointMediaFrozen(Target)) return Step::Fault;
    Installed=Target;
    return Step::Done;
}
StepResult FAudioCheckpointParticipant::RebuildBindings(const Key& K)
{
    if (Restore!=K || !Installed.Run || World.GetCheckpointBinding()!=Installed ||
        !World.IsCheckpointMediaFrozen(Installed) || !World.IsRegistered() || !Voice.IsRegistered() ||
        World.GetOwner()!=Voice.GetOwner() || !World.GetWorld() || Voice.GetWorld()!=World.GetWorld()) return Step::Fault;
    ReadySerial=World.GetCheckpointBindingSerial();
    return ReadySerial ? Step::Done : Step::Fault;
}
std::optional<ReadinessProof> FAudioCheckpointParticipant::CaptureReadiness(const Key& K) const
{
    if (Restore!=K || !ReadySerial || !World.IsCheckpointMediaFrozen(Installed) || World.GetCheckpointBindingSerial()!=ReadySerial ||
        World.GetCheckpointBinding()!=Installed || !World.IsRegistered() || !Voice.IsRegistered() ||
        !Config.IsValid() || !World.GetWorld() || Voice.GetWorld()!=World.GetWorld()) return std::nullopt;
    return ReadinessProof{K,GetVersion(),ReadySerial,true};
}
