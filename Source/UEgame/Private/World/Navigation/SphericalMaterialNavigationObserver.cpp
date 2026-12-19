#include "World/Navigation/SphericalMaterialNavigationObserver.h"

void FSphericalMaterialNavigationObserver::GeometryCommitted(const experiment::material::TransactionKey& Transaction,
    std::span<const experiment::material::GeometryChange> Changes) noexcept
{
    Applied=false;
    if (!IsInGameThread() || !Owner.IsValid() || !Resolve || !Transaction.transactionSerial || Transaction.prefix.run!=Binding.Run ||
        Transaction.prefix.recoveryGeneration!=Binding.WorldGeneration || Owner->GetBinding()!=Binding || Changes.empty()) return;
    using FGeometryKey=experiment::material::GeometryKey;
    struct FChange { TOptional<FGeometryKey> Old,New; };
    TMap<uint64,FChange> ByEntity;
    for (const auto& Input:Changes)
    {
        if ((!Input.oldGeometry && !Input.installedGeometry) ||
            Input.oldGeometry.has_value()!=Input.oldWorldBounds.has_value() ||
            Input.installedGeometry.has_value()!=Input.newWorldBounds.has_value()) return;
        if (Input.oldGeometry)
        {
            const auto& Old=*Input.oldGeometry;
            auto& Slot=ByEntity.FindOrAdd(Old.entity);
            if (Slot.Old || !Owner->MatchesCommittedObstacle(Old.entity,Old.generation,Old.geometryRevision,Old.poseRevision)) return;
            Slot.Old=Old;
        }
        if (Input.installedGeometry)
        {
            const auto& New=*Input.installedGeometry;
            auto& Slot=ByEntity.FindOrAdd(New.entity);
            if (Slot.New) return;
            Slot.New=New;
        }
    }
    TArray<FSphericalObstacleUpdate> Updates;
    for (const auto& Pair:ByEntity)
    {
        const auto& Change=Pair.Value;
        FSphericalObstacleUpdate Update;
        if (Change.New && (!Resolve(*Change.New,Update) || !Update.Source)) return;
        const auto& Key=Change.New?*Change.New:*Change.Old;
        Update.Entity=Key.entity;
        Update.Generation=Key.generation;
        Update.GeometryRevision=Key.geometryRevision;
        Update.PoseRevision=Key.poseRevision;
        Updates.Add(MoveTemp(Update));
    }
    Applied=Owner->ApplyGeometry(Binding,Updates);
}
