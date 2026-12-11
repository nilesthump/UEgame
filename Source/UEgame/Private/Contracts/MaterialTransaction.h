#pragma once

#include "experiment/Session/ExperimentSession.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace experiment::material {

// All owners use the same interval within this ordered combat/environment step.
struct ContactPrefix {
    RunId run{};
    std::uint64_t recoveryGeneration{}, epoch{}, driverGeneration{};
    std::uint64_t stepSerial{}, contactGroup{}, boundaryOrder{};
    double beginWorldSeconds{}, endWorldSeconds{};
    bool operator==(const ContactPrefix&) const = default;
};

struct TransactionKey {
    ContactPrefix prefix;
    std::uint64_t transactionSerial{};
    bool operator==(const TransactionKey&) const = default;
};

// Geometry identities are scoped to the run in the transaction.
struct GeometryKey {
    std::uint64_t entity{}, generation{}, geometryRevision{}, poseRevision{};
    bool operator==(const GeometryKey&) const = default;
};

using PointCm = std::array<double, 3>;
struct BoundsCm { PointCm minimum, maximum; };
struct MappedVertex { PointCm sourceLocal, targetLocal; };
struct RetainedRegion {
    GeometryKey source, target;
    std::uint64_t materialLineage{}, sourceRegion{}, targetRegion{};
    // Indexed closed surface of the retained intersection in both local frames.
    std::span<const MappedVertex> vertices;
    std::span<const std::array<std::uint32_t, 3>> triangles;
};

struct CutBudgetDelta {
    std::uint64_t attacker{}, attackerGeneration{}, actionSerial{}, expectedBudgetRevision{};
    std::uint64_t materialLineage{}, cutId{};
    double additionalDepthCm{};
};

struct GeometryChange {
    std::optional<GeometryKey> oldGeometry, installedGeometry;
    std::optional<BoundsCm> oldWorldBounds, newWorldBounds;
};
struct PreparedGeometryChanges {
    TransactionKey key;
    std::vector<GeometryChange> changes;
};

struct MaterialTransfer {
    TransactionKey key;
    std::uint64_t expectedEnvironmentRevision{};
    // Views are immutable through completion of the synchronous barrier.
    std::span<const RetainedRegion> retained;
    std::span<const CutBudgetDelta> cutBudget;
    // Optional pre-integrated environment step. Pure cutting still calls prepare.
    std::optional<std::uint64_t> pendingPatch;
};

// B09 owns candidates and all fire/wet state. A successful preparation binds
// exactly one private patch to this transaction key until abort or publication.
class EnvironmentParticipant {
public:
    virtual bool PrepareMaterialTransfer(const MaterialTransfer&) = 0;
    virtual bool ValidatePreparedPatch(const MaterialTransfer&) const noexcept = 0;
    virtual void PublishPreparedPatchNoFail(const TransactionKey&) noexcept = 0;
    virtual void AbortPreparedPatch(const TransactionKey&) noexcept = 0;
    virtual ~EnvironmentParticipant() = default;
};

// B06 Weapon owns the ledger indexed by action, lineage and CutId even after
// splitting a log. The caller has finished combat arbitration before commit.
class WeaponParticipant {
public:
    virtual bool ValidateCutBudget(const MaterialTransfer&) const noexcept = 0;
    virtual void PublishCutBudgetNoFail(const MaterialTransfer&) noexcept = 0;
    virtual ~WeaponParticipant() = default;
};

enum class CollisionActivation { Installed, OldGroupRestored, RestorationFault };
class TreeParticipant {
public:
    virtual bool ValidateStagedGeometry(const MaterialTransfer&, const PreparedGeometryChanges&) const noexcept = 0;
    // B08 holds its non-reentrant barrier here. On failure, disable the whole
    // new group, recheck the old group, and distinguish a failed restoration.
    virtual CollisionActivation ActivatePreparedCollision(const PreparedGeometryChanges&) noexcept = 0;
    virtual void PublishGeometryAndPoseNoFail(const TransactionKey&) noexcept = 0;
    virtual ~TreeParticipant() = default;
};

// B04 Navigation receives installed/retired bounds and versions only AFTER
// TreeWorld releases its barrier. It reads installed collision snapshots.
class NavigationObserver {
public:
    virtual void GeometryCommitted(const TransactionKey&, std::span<const GeometryChange>) noexcept = 0;
    virtual ~NavigationObserver() = default;
};

enum class CommitResult { Committed, Stale, CollisionRejected, RestorationFault };

// A receipt belongs to exactly one prepared group, owned by B08 TreeWorld.
// Idempotence lasts for that group's lifetime; a retired key cannot prepare again.
class PreparedMaterialCommit {
public:
    PreparedMaterialCommit(MaterialTransfer transfer, PreparedGeometryChanges geometry)
        : transfer_(transfer), geometry_(std::move(geometry)) {}
    PreparedMaterialCommit(const PreparedMaterialCommit&) = delete;
    PreparedMaterialCommit& operator=(const PreparedMaterialCommit&) = delete;

    // Called inside the tree barrier after B09 preparation succeeded. B08
    // discards all staged tree resources on rejection and retains the old safe
    // sword prefix. Only the first Committed transition permits notification.
    CommitResult CommitPreparedStep(const ContactPrefix& current, TreeParticipant& trees,
            EnvironmentParticipant& environment, WeaponParticipant* weapon) noexcept {
        if (result_) return *result_;
        const auto& key = transfer_.key;
        if (key.transactionSerial == 0 || current.run == 0 || current != key.prefix || key != geometry_.key ||
            !std::isfinite(current.beginWorldSeconds) || !std::isfinite(current.endWorldSeconds) ||
            current.beginWorldSeconds < 0.0 || current.endWorldSeconds < current.beginWorldSeconds ||
            !std::all_of(transfer_.cutBudget.begin(), transfer_.cutBudget.end(), ValidCutDelta) ||
            !trees.ValidateStagedGeometry(transfer_, geometry_) || !environment.ValidatePreparedPatch(transfer_) ||
            (!transfer_.cutBudget.empty() && (!weapon || !weapon->ValidateCutBudget(transfer_)))) {
            return Reject(environment, CommitResult::Stale);
        }
        const auto activation = trees.ActivatePreparedCollision(geometry_);
        if (activation != CollisionActivation::Installed) {
            return Reject(environment, activation == CollisionActivation::OldGroupRestored
                ? CommitResult::CollisionRejected : CommitResult::RestorationFault);
        }
        trees.PublishGeometryAndPoseNoFail(key);
        environment.PublishPreparedPatchNoFail(key);
        if (!transfer_.cutBudget.empty()) weapon->PublishCutBudgetNoFail(transfer_);
        result_ = CommitResult::Committed;
        return *result_;
    }

    void Cancel(EnvironmentParticipant& environment) noexcept {
        if (!result_) Reject(environment, CommitResult::Stale);
    }

    void NotifyNavigationAfterBarrier(NavigationObserver& navigation) noexcept {
        if (result_ != CommitResult::Committed || notified_ || geometry_.changes.empty()) return;
        notified_ = true;
        navigation.GeometryCommitted(geometry_.key, geometry_.changes);
    }

private:
    static bool ValidCutDelta(const CutBudgetDelta& cut) noexcept {
        return cut.attacker != 0 && cut.actionSerial != 0 && cut.materialLineage != 0 && cut.cutId != 0 &&
            std::isfinite(cut.additionalDepthCm) && cut.additionalDepthCm >= 0.0;
    }
    CommitResult Reject(EnvironmentParticipant& environment, CommitResult reason) noexcept {
        result_ = reason;
        environment.AbortPreparedPatch(transfer_.key);
        return reason;
    }
    MaterialTransfer transfer_;
    PreparedGeometryChanges geometry_;
    std::optional<CommitResult> result_;
    bool notified_{};
};

}
