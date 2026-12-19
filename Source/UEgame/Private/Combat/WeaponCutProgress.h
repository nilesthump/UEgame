#pragma once
#include "Contracts/MaterialTransaction.h"
#include "experiment/Combat/CombatRules.h"

struct FWeaponCutEntry
{
    std::uint64_t Lineage{}, CutId{};
    double UsedCm{};
};
struct FWeaponCutProgress final : experiment::material::WeaponParticipant
{
    experiment::CombatActionKey Action;
    std::uint64_t Revision{1};
    double LimitCm{};
    std::optional<experiment::material::ContactPrefix> LastCommitted;
    std::vector<FWeaponCutEntry> Entries;
    double UsedDepth(std::uint64_t Lineage,std::uint64_t CutId) const;
    virtual bool ValidateCutBudget(const experiment::material::MaterialTransfer& Transfer) const noexcept override;
    virtual void PublishCutBudgetNoFail(const experiment::material::MaterialTransfer& Transfer) noexcept override;
};
