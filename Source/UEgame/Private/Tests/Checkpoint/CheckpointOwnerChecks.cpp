#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Persistence/ExperimentWorldSnapshotComponent.h"

namespace
{
using namespace experiment;
using namespace experiment::checkpoint;
struct FNativeCheckpointOwner final : CheckpointParticipant<uint8>
{
    DomainVersion Version;
    uint8 Value{5};
    bool bFrozen{},bInvalid{},bDeferCancel{};
    unsigned Installs{},Rebuilds{};
    uint64 Serial{};
    explicit FNativeCheckpointOwner(Domain Id) : Version{Id,1,3,2} {}
    StepResult FreezeForCapture(const CaptureBarrier& B,FreezeProof& P) override
    {
        bFrozen = true; P = {B,Version,true,true,true}; return StepResult::Done;
    }
    std::optional<uint8> CaptureCheckpointValue(const CheckpointManifest& M,const FreezeProof& P) const override
    { return bFrozen && CanCapture(M,P,Version) ? std::optional<uint8>(Value) : std::nullopt; }
    void ReleaseFreeze(const CaptureBarrier&) noexcept override { bFrozen=false; }
    bool ValidateCheckpointValue(const uint8& V,const CheckpointManifest&,const RestoreKey&) const override
    { return !bInvalid && V>0; }
    StepResult CancelAndDrain(const RestoreKey&) override
    {
        if (bDeferCancel) { bDeferCancel=false; return StepResult::Deferred; }
        return StepResult::Done;
    }
    StepResult RestoreCheckpointValue(const uint8& V,const CheckpointManifest&,const RestoreKey&) override
    { Value=V; ++Installs; return StepResult::Done; }
    StepResult RebuildBindings(const RestoreKey&) override { ++Rebuilds; ++Serial; return StepResult::Done; }
    std::optional<ReadinessProof> CaptureReadiness(const RestoreKey& K) const override
    { return ReadinessProof{K,Version,Serial,Rebuilds>0}; }
    static bool Encode(const uint8& V,TArray<uint8>& Out) { Out={V}; return true; }
    static std::optional<uint8> Decode(TConstArrayView<uint8> Bytes)
    { return Bytes.Num()==1 ? std::optional<uint8>(Bytes[0]) : std::nullopt; }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckpointOwnerChecks,"UEgame.B12.Checkpoint.FreezeRestore",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCheckpointOwnerChecks::RunTest(const FString&)
{
    auto* World = NewObject<UExperimentWorldSnapshotComponent>();
    UObject* Lifetime = World;
    FNativeCheckpointOwner First(Domain::Spherical), Second(Domain::Navigation);
    auto Register = [&](auto& Owner)
    {
        return World->RegisterParticipant(Owner.Version.domain,*Lifetime,Owner,&FNativeCheckpointOwner::Encode,&FNativeCheckpointOwner::Decode);
    };
    if (!Register(First) || !World->SetInventoryResolver([&](ExperimentPhase,const FCheckpointEnvelope*,FCheckpointWorldInventory& I)
    {
        I.SpatialRevision=5; I.Domains={First.Version,Second.Version}; I.Entities={{12,0,EntityState::Present,true}};
        return true;
    })) return false;
    const CaptureBarrier B{7,0,1,1,0,3};
    TestTrue(TEXT("An unbound required owner refuses the full freeze"),World->TryFreezeBoundary(ExperimentPhase::Rescue,B)==StepResult::Fault && !First.bFrozen);
    if (!Register(Second) || World->TryFreezeBoundary(ExperimentPhase::Rescue,B)!=StepResult::Done) return false;
    auto Value = MakeShared<FCheckpointEnvelope>();
    Value->Session.state.phase = ExperimentPhase::Rescue; Value->Barrier=B;
    if (!TestTrue(TEXT("Every owner captured at one stable boundary"), World->CaptureWorld(*Value) && Value->Domains.Num()==2 &&
        First.bFrozen && Second.bFrozen)) return false;
    World->ReleaseFreeze();
    TestTrue(TEXT("Freeze releases through original owners"),!First.bFrozen && !Second.bFrozen);
    const RestoreKey K{7,1,2,1,3};
    Second.bInvalid=true;
    TestFalse(TEXT("One invalid domain rejects the complete preflight"),World->PrepareRestore(Value,K,0));
    TestTrue(TEXT("Preflight failure does not install either owner"),!First.Installs && !Second.Installs);
    Second.bInvalid=false; Second.bDeferCancel=true;
    First.Value=8; Second.Value=9;
    if (!World->PrepareRestore(Value,K,0)) return false;
    StepResult Progress=StepResult::Deferred;
    for(int I=0; I<20 && Progress==StepResult::Deferred; ++I) Progress=World->ApplyNextRestoreStep();
    if (!TestTrue(TEXT("Deferred cancel resumes without repeating owner installation"),
        Progress==StepResult::Done && First.Installs==1 && Second.Installs==1 && First.Value==5 && Second.Value==5 &&
        First.Rebuilds==1 && Second.Rebuilds==1 && World->VerifyRestoredCut(false))) return false;
    TestTrue(TEXT("Actual readiness matches the cut"), World->VerifyRestoredCut(true));
    ++First.Serial;
    TestFalse(TEXT("Replaced binding invalidates the original activation proof"), World->VerifyRestoredCut(true));
    TestTrue(TEXT("Fresh actual readiness can be checked again"), World->VerifyRestoredCut(false) && World->VerifyRestoredCut(true));
    World->FinishRestore(); World->CancelForWorld();
    return true;
}
#endif
