#pragma once

#include "../../../Source/UEgame/Private/Contracts/CheckpointParticipant.h"
#include <array>

namespace experiment::checks {
namespace checkpoint_checks {
using namespace checkpoint;
struct ExampleValue { unsigned savedProgress{}; };

// Fixture for one domain adapter. No IO, navigation builds or gameplay facts.
class ExampleOwner final : public CheckpointParticipant<ExampleValue> {
public:
    DomainVersion version{Domain::Trees, 2, 3, 9};
    unsigned progress{4};
    std::optional<CaptureBarrier> frozen;
    std::optional<RestoreKey> draining, loaded, rebuilt;

    StepResult FreezeForCapture(const CaptureBarrier& b, FreezeProof& proof) override {
        frozen = b;
        proof = {b, version, true, true, true};
        return StepResult::Done;
    }
    std::optional<ExampleValue> CaptureCheckpointValue(const CheckpointManifest& manifest,
                                                       const FreezeProof& proof) const override {
        if (frozen != manifest.barrier || !CanCapture(manifest, proof, version)) return std::nullopt;
        return ExampleValue{progress};
    }
    void ReleaseFreeze(const CaptureBarrier& b) noexcept override {
        if (frozen == b) frozen.reset();
    }
    bool ValidateCheckpointValue(const ExampleValue&, const CheckpointManifest& manifest,
                                 const RestoreKey& key) const override {
        return CanRestoreWorld(manifest, key, 4, ExperimentPhase::Rescue) &&
            std::count(manifest.versions.begin(), manifest.versions.end(), version) == 1;
    }
    StepResult CancelAndDrain(const RestoreKey& key) override {
        draining = key;
        return StepResult::Done;
    }
    StepResult RestoreCheckpointValue(const ExampleValue& value, const CheckpointManifest& manifest,
                                     const RestoreKey& key) override {
        if (draining != key || !ValidateCheckpointValue(value, manifest, key)) return StepResult::Fault;
        loaded = key;
        progress = value.savedProgress;
        return StepResult::Done;
    }
    StepResult RebuildBindings(const RestoreKey& key) override {
        if (loaded != key) return StepResult::Fault;
        rebuilt = key;
        return StepResult::Done;
    }
    std::optional<ReadinessProof> CaptureReadiness(const RestoreKey& key) const override {
        if (rebuilt != key) return std::nullopt;
        return ReadinessProof{key, version, 31, true};
    }
};
}

inline bool CheckpointParticipantChecks() {
    using namespace checkpoint_checks;
    ExampleOwner owner;
    const std::array domains{DomainVersion{Domain::Combat, 3, 1, 7}, owner.version};
    const std::array entities{EntityVersion{12, 1, EntityState::Present, true},
                              EntityVersion{14, 1, EntityState::Retired, false}};
    const CaptureBarrier barrier{1, 2, 30, 7, 17, 6.0};
    CheckpointManifest manifest{barrier, 4, domains, entities};
    if (!MatchesManifest(manifest, 4, domains, entities) || MatchesManifest(manifest, 5, domains, entities)) return false;
    auto differentDomains = domains;
    ++differentDomains[0].configRevision;
    if (MatchesManifest(manifest, 4, differentDomains, entities)) return false;
    differentDomains[0] = domains[1];
    if (MatchesManifest(manifest, 4, differentDomains, entities)) return false;
    auto missingEntity = entities;
    missingEntity[1] = entities[0];
    if (MatchesManifest(manifest, 4, domains, missingEntity)) return false;
    FreezeProof proof;
    if (owner.FreezeForCapture(barrier, proof) != StepResult::Done) return false;
    auto invalidTime = manifest;
    invalidTime.barrier.logicalWorldSeconds = -1.0;
    auto negativeProof = proof;
    negativeProof.barrier = invalidTime.barrier;
    if (CanCapture(invalidTime, negativeProof, owner.version)) return false;
    auto wrong = proof;
    ++wrong.barrier.stableBatch;
    if (owner.CaptureCheckpointValue(manifest, wrong)) return false;
    for (auto gate : {&FreezeProof::admissionClosed, &FreezeProof::callbacksDrained, &FreezeProof::writersFrozen}) {
        wrong = proof;
        wrong.*gate = false;
        if (owner.CaptureCheckpointValue(manifest, wrong)) return false;
    }
    const auto value = owner.CaptureCheckpointValue(manifest, proof);
    owner.ReleaseFreeze(barrier);
    if (!value || owner.CaptureCheckpointValue(manifest, proof)) return false;
    const RestoreKey target{1, 30, 11, 5, 2};
    if (CanRestoreWorld(manifest, target, 5, ExperimentPhase::Revisit) ||
        CanRestoreWorld(manifest, target, 4, ExperimentPhase::Ended) ||
        !owner.ValidateCheckpointValue(*value, manifest, target)) return false;
    owner.progress = 99;
    if (owner.RestoreCheckpointValue(*value, manifest, target) != StepResult::Fault || owner.progress != 99 ||
        owner.RebuildBindings(target) != StepResult::Fault || owner.CaptureReadiness(target)) return false;
    if (owner.CancelAndDrain(target) != StepResult::Done ||
        owner.RestoreCheckpointValue(*value, manifest, target) != StepResult::Done ||
        owner.RestoreCheckpointValue(*value, manifest, target) != StepResult::Done ||
        owner.progress != 4 || owner.CaptureReadiness(target) ||
        owner.RebuildBindings(target) != StepResult::Done) return false;
    const auto ready = owner.CaptureReadiness(target);
    if (!ready || !MatchesReadiness(*ready, target, owner.version, 31) ||
        MatchesReadiness(*ready, target, owner.version, 32)) return false;
    auto newer = target;
    ++newer.recoveryGeneration;
    return !MatchesReadiness(*ready, newer, owner.version, 31) && !owner.CaptureReadiness(newer);
}
}
