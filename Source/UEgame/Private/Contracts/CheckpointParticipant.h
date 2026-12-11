#pragma once

#include "experiment/Session/ExperimentSession.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>

namespace experiment::checkpoint {

// B12 assembles an explicit roster for the saved phase. Domain values remain
// typed and owned by their existing B03-B11 adapters.
enum class Domain { Spherical, Navigation, Player, Combat, Encounter, Trees, Environment, Revisit, Audio };
struct DomainVersion {
    Domain domain{};
    std::uint64_t schemaRevision{}, configRevision{}, stateRevision{};
    bool operator==(const DomainVersion&) const = default;
};
enum class EntityState { Present, Retired };
struct EntityVersion {
    std::uint64_t entity{}, generation{};
    EntityState state{};
    bool initialEntity{};
    bool operator==(const EntityVersion&) const = default;
};
struct CaptureBarrier {
    RunId run{};
    std::uint64_t recoveryGeneration{}, captureId{}, freezeToken{}, stableBatch{};
    double logicalWorldSeconds{};
    bool operator==(const CaptureBarrier&) const = default;
};
struct CheckpointManifest {
    CaptureBarrier barrier;
    std::uint64_t spatialRevision{};
    std::span<const DomainVersion> versions;
    std::span<const EntityVersion> entities;
};
struct FreezeProof {
    CaptureBarrier barrier;
    DomainVersion participant;
    bool admissionClosed{}, callbacksDrained{}, writersFrozen{};
};

// Check the complete roster derived from the verified phase/config and entity
// ledger. Reordering is harmless; duplicated logical identities are ambiguous.
inline bool MatchesManifest(const CheckpointManifest& manifest, std::uint64_t spatialRevision,
                            std::span<const DomainVersion> expectedDomains,
                            std::span<const EntityVersion> expectedEntities) noexcept {
    if (manifest.spatialRevision != spatialRevision || expectedDomains.empty() ||
        manifest.versions.size() != expectedDomains.size() || manifest.entities.size() != expectedEntities.size())
        return false;
    for (const auto& expected : expectedDomains) {
        const auto sameDomain = [&](const DomainVersion& item) { return item.domain == expected.domain; };
        if (std::count_if(expectedDomains.begin(), expectedDomains.end(), sameDomain) != 1 ||
            std::count(manifest.versions.begin(), manifest.versions.end(), expected) != 1) return false;
    }
    for (const auto& expected : expectedEntities) {
        const auto sameEntity = [&](const EntityVersion& item) {
            return item.entity == expected.entity && item.generation == expected.generation;
        };
        if (expected.entity == 0 || std::count_if(expectedEntities.begin(), expectedEntities.end(), sameEntity) != 1 ||
            std::count(manifest.entities.begin(), manifest.entities.end(), expected) != 1) return false;
    }
    return true;
}

inline bool CanCapture(const CheckpointManifest& manifest, const FreezeProof& proof,
                       const DomainVersion& required) noexcept {
    const auto& b = manifest.barrier;
    return b.run != 0 && b.captureId != 0 && b.freezeToken != 0 && std::isfinite(b.logicalWorldSeconds) &&
        b.logicalWorldSeconds >= 0.0 &&
        proof.barrier == b && proof.participant == required &&
        std::count(manifest.versions.begin(), manifest.versions.end(), required) == 1 &&
        std::count_if(manifest.versions.begin(), manifest.versions.end(),
            [&](const DomainVersion& v) { return v.domain == required.domain; }) == 1 &&
        proof.admissionClosed && proof.callbacksDrained && proof.writersFrozen;
}

struct RestoreKey {
    RunId run{};
    std::uint64_t sourceCaptureId{}, restoreId{}, recoveryGeneration{}, continuationId{};
    bool operator==(const RestoreKey&) const = default;
};

// B12 takes the source from the verified checkpoint and the revoked generation
// from the live Director. Rollback within a run must invalidate BOTH timelines.
inline bool CanRestoreWorld(const CheckpointManifest& manifest, const RestoreKey& target,
                            std::uint64_t revokedGeneration, ExperimentPhase savedPhase) noexcept {
    return savedPhase != ExperimentPhase::Ended && target.run != 0 && target.run == manifest.barrier.run &&
        target.sourceCaptureId != 0 && target.sourceCaptureId == manifest.barrier.captureId &&
        target.restoreId != 0 && target.continuationId != 0 &&
        target.recoveryGeneration > revokedGeneration && target.recoveryGeneration > manifest.barrier.recoveryGeneration;
}

enum class StepResult { Deferred, Done, Fault };
struct ReadinessProof {
    RestoreKey target;
    DomainVersion installed;
    // A fresh serial identifies an owner-verified rebuild for the target.
    // B12 rechecks the live serial after the continuation is committed.
    std::uint64_t rebuildSerial{};
    bool actualBindingsReady{};
};

inline bool MatchesReadiness(const ReadinessProof& proof, const RestoreKey& target,
                             const DomainVersion& expected, std::uint64_t liveSerial) noexcept {
    return target.run != 0 && target.sourceCaptureId != 0 && target.restoreId != 0 &&
        target.continuationId != 0 && target.recoveryGeneration != 0 &&
        proof.target == target && proof.installed == expected && liveSerial != 0 &&
        proof.rebuildSerial == liveSerial && proof.actualBindingsReady;
}

// Implemented by a concrete adapter for ONE domain's native checkpoint value.
// B12 freezes the full roster before capturing. It discards a partial envelope
// on any failure and releases the barrier through its original owners.
template<class Value>
class CheckpointParticipant {
public:
    virtual StepResult FreezeForCapture(const CaptureBarrier&, FreezeProof& proof) = 0;
    virtual std::optional<Value> CaptureCheckpointValue(const CheckpointManifest&, const FreezeProof&) const = 0;
    virtual void ReleaseFreeze(const CaptureBarrier&) noexcept = 0;

    // Read-only preflight includes the whole manifest: referenced entities,
    // config/space versions and this domain's authoritative payload. B12 must
    // finish preflight for every required owner before any destructive load.
    virtual bool ValidateCheckpointValue(const Value&, const CheckpointManifest&, const RestoreKey&) const = 0;
    virtual StepResult CancelAndDrain(const RestoreKey&) = 0;
    // Idempotent for the same restore target. Failure keeps the game paused;
    // restored actions, sounds and hits are not replayed as new events.
    virtual StepResult RestoreCheckpointValue(const Value&, const CheckpointManifest&, const RestoreKey&) = 0;
    virtual StepResult RebuildBindings(const RestoreKey&) = 0;
    // Returns fresh evidence from actual collision/navigation/input/media
    // bindings. A saved Ready flag never proves that the new world is ready.
    virtual std::optional<ReadinessProof> CaptureReadiness(const RestoreKey&) const = 0;
    virtual ~CheckpointParticipant() = default;
};
}
