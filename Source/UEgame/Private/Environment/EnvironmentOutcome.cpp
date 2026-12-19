#include "Environment/EnvironmentWorldComponent.h"
#include "Environment/EnvironmentConfig.h"
#include "Environment/EnvironmentDataMapper.h"
#include "World/Trees/TreeWorldComponent.h"

bool UEnvironmentWorldComponent::CaptureOutcome(double RescueEnd,TConstArrayView<FCombatSupportSample> Bodies)
{
    using namespace experiment;
    if (Runtime.Mode!=EEnvironmentMode::Settling || !Runtime.Token || Pending || bFrozen || Outcome ||
        !EnvironmentRules::CanSealOldEra(Runtime.Clock,{RescueEnd},Runtime.Materials)) return false;
    FEnvironmentBoundary Current;
    if (!CapturePaths(Current,Bodies,0.)) return false;
    auto Value=MakeShared<EnvironmentOutcome>();
    Value->key={Runtime.Lease.Run,Runtime.Lease.Recovery,Runtime.Lease.Epoch,Runtime.Revision,Runtime.Token};
    Value->clock=Runtime.Clock;
    Value->spatialRevision=Space;
    Value->history=Runtime.History;
    Value->materials=Runtime.Materials;
    for (size_t I=0;I<Current.Paths.size();++I)
    {
        auto& Fuel=Value->materials[I];
        const auto& Body=*Current.Paths[I].Body;
        if (Body.bUnresolved) return false;
        if (Fuel.kind!=FuelKind::Grass)
            Fuel.kind=Body.bStump ? FuelKind::Stump : Body.bFallen ? FuelKind::Log : FuelKind::Wood;
        if (Body.bBlocked && Body.bFallen) Value->blocked.push_back(Fuel.id);
    }
    Outcome=Value;
    Runtime.Mode=EEnvironmentMode::Sealed;
    return true;
}

bool UEnvironmentWorldComponent::InstallRevisit(FEnvironmentDriverLease Lease,uint64 LayoutRevision)
{
    using namespace experiment;
    if (!IsEnvironmentReady() || !Outcome || Runtime.Mode!=EEnvironmentMode::Sealed || Pending ||
        bFrozen || !LayoutRevision || Runtime.Revision==MAX_uint64 || Lease.Run!=Runtime.Lease.Run ||
        Lease.Recovery!=Runtime.Lease.Recovery || Lease.Epoch!=Runtime.Lease.Epoch+1 ||
        Lease.Generation<=Runtime.Lease.Generation) return false;
    const auto Plan=EnvironmentOutcomeRules::BuildRevisitPlan(*Outcome,
        {Lease.Run,Lease.Recovery,Runtime.Lease.Epoch,Runtime.Revision,Runtime.Token},
        Settings->GrassKg,Settings->DamageCellCm*.01);
    if (!Plan || Runtime.NextGrass+Plan->growth.size()>1000000) return false;

    FEnvironmentRuntime Next;
    Next.Lease=Lease;
    Next.Mode=EEnvironmentMode::Standby;
    Next.Revision=Runtime.Revision+1;
    Next.LayoutRevision=LayoutRevision;
    Next.Token=Runtime.Token;
    Next.Clock=Plan->clock;
    Next.Layout=Runtime.Layout;
    Next.NextGrass=Runtime.NextGrass;
    Next.Materials=Plan->preserved;
    for (const auto& Material:Next.Materials)
    {
        size_t I=0;
        while (I<Runtime.Materials.size() && Runtime.Materials[I].id!=Material.id) ++I;
        if (I==Runtime.Materials.size()) return false;
        Next.Bindings.push_back(Runtime.Bindings[I]);
    }
    const int32 Keep=Patches.Num();
    const auto Cancel=[&]{
        while (Patches.Num()>Keep)
        {
            auto Patch=Patches.Pop();
            if (IsValid(Patch)) Patch->ResetForRun();
        }
        return false;
    };
    for (const auto& Growth:Plan->growth)
    {
        const FVector Up=FEnvironmentDataMapper::Cm(Growth.rootLocalMeters).GetSafeNormal();
        const FTransform Pose(FRotationMatrix::MakeFromZ(Up).ToQuat(),Center+Up*RadiusCm);
        FGrassLayout Layout{Next.NextGrass++,Pose,true,Growth.deadwood};
        FTreeMotionSample Geometry;
        if (!SpawnPatch(Layout) || !Patches.Last()->CaptureFuelGeometry(Geometry)) return Cancel();
        Next.Layout.Add(Layout);
        const EnvironmentRegionId Id{Layout.Entity,1};
        Next.Materials.push_back({Id,FuelKind::Grass,Growth.shootFuel,Growth.shootFuel,
            Growth.shootFuel/Settings->GrassBurnSeconds});
        Next.Bindings.push_back({Geometry.Key,Id});
    }
    if (!Forest->RetireLogs() || !Forest->BindDriver(Lease.Epoch,Lease.Generation)) return Cancel();
    Runtime=MoveTemp(Next);
    return true;
}
