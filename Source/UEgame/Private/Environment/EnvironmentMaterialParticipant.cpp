#include "Environment/EnvironmentWorldComponent.h"
#include "Environment/EnvironmentConfig.h"
#include "Environment/EnvironmentDataMapper.h"
#include "Environment/EnvironmentContactQuery.h"

bool FEnvironmentMaterialParticipant::PrepareMaterialTransfer(const experiment::material::MaterialTransfer& Transfer)
{
    using namespace experiment;
    const auto& Current=World.Runtime;
    if (!World.Pending || World.bFrozen || World.Pending->Transaction || !Transfer.key.transactionSerial ||
        Transfer.key.prefix!=World.Pending->Prefix || Transfer.expectedEnvironmentRevision!=Current.Revision ||
        Transfer.pendingPatch!=World.Pending->Next.Revision) return false;
    auto& Patch=*World.Pending;
    auto& Next=Patch.Next;
    const FEnvironmentContactQuery Query{World.Center,*World.Settings};
    const auto Finish=[&](const std::vector<FEnvironmentPath>& FinalPaths)
    {
        std::vector<EnvironmentIgnition> Hits;
        if (!Patch.Impacts.IsEmpty() && (!Query.CaptureFireballTargets(Next,FinalPaths,Patch.Impacts,Hits) ||
            !EnvironmentRules::EvaluateIgnitions(Next.Clock,World.Settings->Policy(),Next.Materials,Hits))) return false;
        if (!Query.Spread(Next,FinalPaths,1)) return false;
        Patch.Transaction=Transfer.key;
        Patch.Retained=Transfer.retained.data();
        Patch.Count=Transfer.retained.size();
        return true;
    };
    if (Transfer.retained.empty())
    {
        for (const auto& Path:Patch.Paths) if (Path.Body->TravelCm>0) return false;
        return Patch.Volumes.IsEmpty() && Finish(Patch.Paths);
    }
    const auto Before=MoveTemp(Next.Materials);
    Next.Materials.clear();
    Next.Bindings.clear();
    std::vector<FEnvironmentPath> Paths;
    size_t Used=0;
    for (size_t I=0;I<Before.size();++I)
    {
        const auto& Source=Before[I];
        const auto& Binding=Current.Bindings[I];
        const auto& Path=Patch.Paths[I];
        const bool bChanged=std::any_of(Transfer.retained.begin(),Transfer.retained.end(),
            [&](const auto& Entry){return Entry.source==Binding.Key;});
        if (!bChanged)
        {
            if (Path.Body->TravelCm>0) return false;
            Next.Materials.push_back(Source);
            Next.Bindings.push_back(Binding);
            Paths.push_back(Path);
            continue;
        }
        if (Source.kind==FuelKind::Grass) return false;
        const auto* Burn=Patch.Volumes.FindByPredicate([&](const FTreeBurnVolume& Item){
            return Item.Lineage==Source.id.lineage && Item.Region==Source.id.region;
        });
        const double Denominator=Burn ? Burn->VolumeCm3*1.e-6 : Path.Volume;
        if (Denominator>Path.Volume*1.000001) return false;
        std::vector<RetainedCoverage> Parts;
        for (const auto& Part:Transfer.retained)
        {
            if (Part.source!=Binding.Key || Part.sourceRegion!=Source.id.region) continue;
            FEnvironmentPath Child;
            if (!FEnvironmentDataMapper::Intersect(Path,Part,Child)) return false;
            Parts.push_back({{Part.materialLineage,Part.targetRegion},Child.Volume});
            Paths.push_back(MoveTemp(Child));
            Next.Bindings.push_back({Part.target,Binding.Origin});
            ++Used;
        }
        const auto Result=EnvironmentGeometry::PartitionCoverage(Source,Denominator,Parts,1.e-6);
        if (!Result) return false;
        const bool bSevered=Source.kind==FuelKind::Wood &&
            std::any_of(Transfer.retained.begin(),Transfer.retained.end(),[&](const auto& Item){
                return Item.source==Binding.Key && Item.target.entity!=Binding.Key.entity;
            });
        for (auto Child:Result->retained)
        {
            for (const auto& Prior:Next.Materials) if (Prior.id==Child.id) return false;
            if (bSevered)
                Child.kind=Next.Bindings[Next.Materials.size()].Key.entity==Binding.Key.entity ?
                    FuelKind::Stump : FuelKind::Log;
            Next.Materials.push_back(Child);
        }
    }
    if (Used!=Transfer.retained.size() || Paths.size()!=Next.Materials.size() ||
        Next.Bindings.size()!=Next.Materials.size()) return false;
    // The candidate shapes are retained intersections in the old source
    // frame. A concurrent cut cannot broadcast one impact to distant children.
    return Finish(Paths);
}

bool FEnvironmentMaterialParticipant::ValidatePreparedPatch(
    const experiment::material::MaterialTransfer& Transfer) const noexcept
{
    const auto* Patch=World.Pending.Get();
    return Patch && !Patch->bPublished && !World.bFrozen && Patch->Transaction &&
        *Patch->Transaction==Transfer.key && Patch->Prefix==Transfer.key.prefix &&
        Transfer.expectedEnvironmentRevision==World.Runtime.Revision &&
        World.Runtime.Lease==Patch->Next.Lease && Transfer.pendingPatch==Patch->Next.Revision &&
        Patch->Retained==Transfer.retained.data() && Patch->Count==Transfer.retained.size() &&
        World.Settings && World.ConfigRevision==World.Settings->Revision;
}

void FEnvironmentMaterialParticipant::PublishPreparedPatchNoFail(
    const experiment::material::TransactionKey& Key) noexcept
{
    auto* Patch=World.Pending.Get();
    if (!Patch || Patch->bPublished || !Patch->Transaction || *Patch->Transaction!=Key) return;
    Swap(World.Runtime,Patch->Next);
    Patch->bPublished=true;
}

void FEnvironmentMaterialParticipant::AbortPreparedPatch(
    const experiment::material::TransactionKey& Key) noexcept
{
    auto* Patch=World.Pending.Get();
    if (Patch && !Patch->bPublished && Patch->Transaction && *Patch->Transaction==Key)
        Patch->Transaction.Reset();
}
