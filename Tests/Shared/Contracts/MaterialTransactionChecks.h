#pragma once

#include "../../../Source/UEgame/Private/Contracts/MaterialTransaction.h"
#include <limits>

namespace experiment::checks {
namespace material_checks {
using namespace material;
// Each call records only the participant's own private state or notification.
struct Participants final : TreeParticipant, EnvironmentParticipant, WeaponParticipant, NavigationObserver {
    bool treeValid{true}, patchValid{true}, budgetValid{true};
    CollisionActivation collision{CollisionActivation::Installed};
    int treePublishes{}, environmentPublishes{}, budgetPublishes{}, aborts{}, activations{}, notices{};
    std::optional<TransactionKey> patch;
    std::uint64_t notifiedGeometryRevision{}, notifiedTransactionSerial{};

    bool PrepareMaterialTransfer(const MaterialTransfer& transfer) override {
        if (patch) return false;
        patch = transfer.key;
        return true;
    }
    bool ValidatePreparedPatch(const MaterialTransfer& transfer) const noexcept override {
        return patchValid && patch == transfer.key;
    }
    void PublishPreparedPatchNoFail(const TransactionKey&) noexcept override {
        ++environmentPublishes;
        patch.reset();
    }
    void AbortPreparedPatch(const TransactionKey& key) noexcept override {
        if (patch == key) { ++aborts; patch.reset(); }
    }
    bool ValidateStagedGeometry(const MaterialTransfer&, const PreparedGeometryChanges&) const noexcept override {
        return treeValid;
    }
    CollisionActivation ActivatePreparedCollision(const PreparedGeometryChanges&) noexcept override {
        ++activations;
        return collision;
    }
    void PublishGeometryAndPoseNoFail(const TransactionKey&) noexcept override { ++treePublishes; }
    bool ValidateCutBudget(const MaterialTransfer&) const noexcept override { return budgetValid; }
    void PublishCutBudgetNoFail(const MaterialTransfer&) noexcept override { ++budgetPublishes; }
    void GeometryCommitted(const TransactionKey& key, std::span<const GeometryChange> changes) noexcept override {
        ++notices;
        notifiedTransactionSerial = key.transactionSerial;
        notifiedGeometryRevision = changes.front().installedGeometry->geometryRevision;
    }
};
}

inline bool MaterialTransactionChecks() {
    using namespace material_checks;
    const ContactPrefix prefix{5, 3, 1, 1, 8, 4, 2, 1.0, 1.1};
    CutBudgetDelta cut{17, 1, 3, 2, 18, 6, 0.4};
    MaterialTransfer transfer{{prefix, 9}, 6, {}, {&cut, 1}, {}};
    const GeometryChange change{GeometryKey{5, 1, 1, 1}, GeometryKey{5, 1, 2, 1},
        BoundsCm{{0,0,0},{1,1,1}}, BoundsCm{{0,0,0},{1,1,1}}};
    auto exerciseCommit = [&](Participants& p, ContactPrefix current, CommitResult expected, bool cancel,
                     WeaponParticipant* weapon, bool wrongGeometryGroup = false) {
        if (!p.PrepareMaterialTransfer(transfer)) return false;
        auto geometryKey = transfer.key;
        if (wrongGeometryGroup) ++geometryKey.transactionSerial;
        PreparedGeometryChanges source{geometryKey, {change}};
        PreparedMaterialCommit candidate(transfer, source);
        source.changes.front().installedGeometry->geometryRevision = 98;
        source.changes.clear();
        candidate.NotifyNavigationAfterBarrier(p);
        if (p.notices != 0) return false;
        if (cancel) candidate.Cancel(p);
        const auto first = candidate.CommitPreparedStep(current, p, p, weapon);
        candidate.Cancel(p);
        const auto retry = candidate.CommitPreparedStep(current, p, p, weapon);
        if (first != expected || retry != expected || p.notices != 0 || p.patch) return false;
        candidate.NotifyNavigationAfterBarrier(p);
        candidate.NotifyNavigationAfterBarrier(p);
        const bool committed = expected == CommitResult::Committed;
        return p.treePublishes == int(committed) && p.environmentPublishes == int(committed) &&
            p.budgetPublishes == int(committed && !transfer.cutBudget.empty()) && p.notices == int(committed) &&
            p.aborts == int(!committed) && p.activations == int(expected != CommitResult::Stale) &&
            (!committed || (p.notifiedGeometryRevision == 2 && p.notifiedTransactionSerial == 9));
    };
    Participants valid;
    if (!exerciseCommit(valid, prefix, CommitResult::Committed, false, &valid)) return false;
    Participants wrongGroup, negativeTime;
    if (!exerciseCommit(wrongGroup, prefix, CommitResult::Stale, false, &wrongGroup, true)) return false;
    transfer.key.prefix.beginWorldSeconds = -1.0;
    if (!exerciseCommit(negativeTime, transfer.key.prefix, CommitResult::Stale, false, &negativeTime)) return false;
    transfer.key.prefix = prefix;
    for (auto badDepth : {-1.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()}) {
        cut.additionalDepthCm = badDepth;
        Participants invalidCut;
        if (!exerciseCommit(invalidCut, prefix, CommitResult::Stale, false, &invalidCut)) return false;
    }
    cut.additionalDepthCm = 0.4;
    for (auto invalid : {&Participants::treeValid, &Participants::patchValid, &Participants::budgetValid}) {
        Participants p;
        p.*invalid = false;
        if (!exerciseCommit(p, prefix, CommitResult::Stale, false, &p)) return false;
    }
    Participants stale, shortPrefix, canceled, missingWeapon, rejected, fault, motionOnly;
    auto oldGeneration = prefix;
    --oldGeneration.recoveryGeneration;
    auto shorter = prefix;
    shorter.endWorldSeconds = prefix.beginWorldSeconds;
    rejected.collision = CollisionActivation::OldGroupRestored;
    fault.collision = CollisionActivation::RestorationFault;
    if (!exerciseCommit(stale, oldGeneration, CommitResult::Stale, false, &stale) ||
        !exerciseCommit(shortPrefix, shorter, CommitResult::Stale, false, &shortPrefix) ||
        !exerciseCommit(canceled, prefix, CommitResult::Stale, true, &canceled) ||
        !exerciseCommit(missingWeapon, prefix, CommitResult::Stale, false, nullptr) ||
        !exerciseCommit(rejected, prefix, CommitResult::CollisionRejected, false, &rejected) ||
        !exerciseCommit(fault, prefix, CommitResult::RestorationFault, false, &fault)) return false;
    transfer.cutBudget = {};
    return exerciseCommit(motionOnly, prefix, CommitResult::Committed, false, nullptr);
}
}
