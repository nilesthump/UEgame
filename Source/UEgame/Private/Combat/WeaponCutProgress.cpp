#include "Combat/WeaponCutProgress.h"
#include <limits>

double FWeaponCutProgress::UsedDepth(std::uint64_t Lineage,std::uint64_t CutId) const
{
    for (const auto& Entry:Entries)
        if (Entry.Lineage==Lineage && Entry.CutId==CutId) return Entry.UsedCm;
    return 0;
}

bool FWeaponCutProgress::ValidateCutBudget(const experiment::material::MaterialTransfer& Transfer) const noexcept
{
    const auto& Prefix=Transfer.key.prefix;
    if (Prefix.run!=Action.source.run || !Prefix.run || !Action.serial || !Transfer.key.transactionSerial ||
        !Revision || Revision==std::numeric_limits<std::uint64_t>::max() || !std::isfinite(LimitCm) ||
        LimitCm<=0 || Transfer.cutBudget.empty() || LastCommitted==Prefix) return false;
    for (const auto& Delta:Transfer.cutBudget)
    {
        if (Delta.attacker!=Action.source.entity || Delta.attackerGeneration!=Action.source.generation ||
            Delta.actionSerial!=Action.serial || Delta.expectedBudgetRevision!=Revision ||
            !Delta.materialLineage || !Delta.cutId || !std::isfinite(Delta.additionalDepthCm) ||
            Delta.additionalDepthCm<0) return false;
        double Total=UsedDepth(Delta.materialLineage,Delta.cutId);
        for (const auto& Part:Transfer.cutBudget)
            if (Part.materialLineage==Delta.materialLineage && Part.cutId==Delta.cutId)
                Total+=Part.additionalDepthCm;
        if (Total>LimitCm) return false;
    }
    return true;
}

void FWeaponCutProgress::PublishCutBudgetNoFail(const experiment::material::MaterialTransfer& Transfer) noexcept
{
    for (const auto& Delta:Transfer.cutBudget)
    {
        auto Entry=std::find_if(Entries.begin(),Entries.end(),[&](const auto& E){
            return E.Lineage==Delta.materialLineage && E.CutId==Delta.cutId;
        });
        if (Entry==Entries.end()) Entries.push_back({Delta.materialLineage,Delta.cutId,Delta.additionalDepthCm});
        else Entry->UsedCm+=Delta.additionalDepthCm;
    }
    LastCommitted=Transfer.key.prefix;
    ++Revision;
}
