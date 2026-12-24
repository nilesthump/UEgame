#include "Environment/EnvironmentWorldComponent.h"
#include "Audio/WorldAudioFrame.h"
#include "Components/SceneComponent.h"
#include "Environment/EnvironmentConfig.h"
#include "Environment/EnvironmentDataMapper.h"
#include "Environment/EnvironmentCheckpointParticipant.h"
#include "World/Trees/TreeWorldComponent.h"
#include "World/Trees/TreeMaterialActor.h"
#include "Engine/World.h"

UEnvironmentWorldComponent::UEnvironmentWorldComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
}

void UEnvironmentWorldComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ResetEnvironment();
    Super::EndPlay(Reason);
}

void UEnvironmentWorldComponent::ResetEnvironment()
{
    const auto Lease=Runtime.Lease;
    Runtime.Mode=EEnvironmentMode::Inactive;
    AbortAdvance(Lease);
    Runtime={};
    // The registered owner has component lifetime, including repeated runs.
    if (Checkpoint) Checkpoint->ResetForRun();
    bFrozen=false;
    Outcome.Reset();
    for (auto Patch:Patches) if (IsValid(Patch)) Patch->ResetForRun();
    Patches.Reset();
    Forest.Reset();
    Settings=nullptr;
    Space=0;
    ConfigRevision=0;
    RadiusCm=0;
}

bool UEnvironmentWorldComponent::IsEnvironmentReady() const
{
    return IsInGameThread() && GetWorld() && IsValid(Settings) && Settings->Revision==ConfigRevision &&
        Forest.IsValid() && Forest->IsForestReady() && Runtime.Mode!=EEnvironmentMode::Inactive &&
        Runtime.Materials.size()==Runtime.Bindings.size() && Runtime.Layout.Num()==Patches.Num() &&
        Runtime.Revision && Runtime.Lease.Run && Runtime.Lease.Epoch && Runtime.Lease.Generation && Space;
}

AGrassPatchActor* UEnvironmentWorldComponent::FindGrass(uint64 Entity) const
{
    const int32 I=Runtime.Layout.IndexOfByPredicate([Entity](const auto& Layout){ return Layout.Entity==Entity; });
    return Patches.IsValidIndex(I) ? Patches[I].Get() : nullptr;
}

void UEnvironmentWorldComponent::AppendAudioFrame(FWorldAudioFrame& Out) const
{
    const auto& Lease=Runtime.Lease;
    if (bFrozen || Pending || Runtime.Mode!=EEnvironmentMode::Live || !IsEnvironmentReady() ||
        Out.World!=FWorldAudioBinding{Lease.Run,Lease.Epoch,Lease.Recovery}) return;

    // One material actor may own many convex regions. Keep the strongest
    // flame on that body without multiplying gain when clipping a region.
    TMap<uint64,float> Heat;
    const int32 Start=Out.Sources.Num();
    for (size_t I=0;I<Runtime.Materials.size();++I)
    {
        const auto& Key=Runtime.Bindings[I].Key;
        const auto& Fuel=Runtime.Materials[I];
        const float Strength=float(Fuel.intensity);
        if (auto* Existing=Heat.Find(Key.entity))
        {
            *Existing=FMath::Max(*Existing,Strength);
            continue;
        }
        AActor* Owner=nullptr;
        if (Fuel.kind==experiment::FuelKind::Grass)
            Owner=FindGrass(Key.entity);
        else
        {
            auto* Wood=Cast<ATreeMaterialActor>(Forest->FindMaterialActor(Key.entity));
            if (IsValid(Wood) && Wood->CaptureMaterial().Key==Key) Owner=Wood;
        }
        auto* Anchor=IsValid(Owner) ? Owner->GetRootComponent() : nullptr;
        if (!IsValid(Anchor) || !Anchor->IsRegistered()) continue;
        // Geometry and pose revisions can change on every burn step. The
        // actor root survives those changes. A split creates a new entity.
        Out.Sources.Add({Key.entity,Key.generation,Anchor,EWorldAudioDomain::Environment});
        Heat.Add(Key.entity,Strength);
    }
    if (!Out.bAudible || Out.Sources.Num()==Start) return;
    for (int32 I=Start;I<Out.Sources.Num();++I)
    {
        const auto& Source=Out.Sources[I];
        const float Intensity=Heat.FindChecked(Source.Entity);
        if (Intensity>0.f)
            Out.Loops.Add({Source,TEXT("fire"),WorldAudioCueId(EWorldAudioCue::Fire),Intensity});
    }
    // Match the rain presentation's origin and the committed rain boundary.
    if (Runtime.Clock.schedule==experiment::RainSchedule::Rescue && Runtime.Clock.rainEvents==1)
        Out.Loops.Add({Out.Sources[Start],TEXT("rain"),WorldAudioCueId(EWorldAudioCue::Rain),1.f});
}

bool UEnvironmentWorldComponent::SpawnPatch(const FGrassLayout& Layout)
{
    if (!Layout.Transform.IsValid() || Layout.Entity<100000 || Layout.Entity>=1000000 ||
        Layout.Transform.GetUnitAxis(EAxis::Z).Dot((Layout.Transform.GetLocation()-Center).GetSafeNormal())<.9999)
        return false;
    FActorSpawnParameters Params;
    Params.Owner=GetOwner();
    Params.ObjectFlags|=RF_Transient;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Patch=GetWorld()->SpawnActor<AGrassPatchActor>(AGrassPatchActor::StaticClass(),Layout.Transform,Params);
    if (!Patch) return false;
    Patches.Add(Patch);
    return Patch->ApplyLayout(Layout,*Settings);
}

bool UEnvironmentWorldComponent::InstallInitial(const FTreeMotionSample& Body,bool bGrass)
{
    using namespace experiment;
    for (const auto& Region:Body.Regions)
    {
        FEnvironmentPath Path;
        if (!FEnvironmentDataMapper::Capture(Body,Region,Path)) return false;
        const double Kg=bGrass ? Settings->GrassKg : Settings->WoodKgPerM3*Path.Volume;
        const double Lifetime=bGrass ? Settings->GrassBurnSeconds : Settings->WoodBurnSeconds;
        const EnvironmentRegionId Id{Body.Lineage,Region.Region};
        for (const auto& Existing:Runtime.Materials) if (Existing.id==Id) return false;
        EnvironmentFuel Fuel{Id,bGrass ? FuelKind::Grass : FuelKind::Wood,Kg,Kg,Kg/Lifetime};
        if (!EnvironmentRules::Valid(Fuel)) return false;
        Runtime.Materials.push_back(Fuel);
        Runtime.Bindings.push_back({Body.Key,Id});
    }
    return true;
}

bool UEnvironmentWorldComponent::BeginEpoch(UTreeWorldComponent* Trees,UEnvironmentConfig* Config,
    FEnvironmentDriverLease Lease,FVector CenterCm,uint64 SpatialRevision,TConstArrayView<FTransform> Grass,
    uint64 FirstGrassEntity)
{
    if (!IsInGameThread() || !GetWorld() || !IsValid(Trees) || !Trees->IsForestReady() ||
        !IsValid(Config) || !Config->ValidateConfig() || !Lease.Run || Lease.Epoch!=1 || !Lease.Generation ||
        CenterCm.ContainsNaN() || !SpatialRevision || FirstGrassEntity<100000 || FirstGrassEntity>=1000000 ||
        FirstGrassEntity+Grass.Num()>1000000 || Pending || bFrozen) return false;
    if (Runtime.Mode!=EEnvironmentMode::Inactive)
        return Runtime.Lease==Lease && IsEnvironmentReady() && Settings==Config && Forest.Get()==Trees &&
            Space==SpatialRevision && Center.Equals(CenterCm);
    FTreeMotionSpan Initial;
    if (!Trees->PrepareMotionSpan(0,{},Initial) || Initial.Trees.IsEmpty()) return false;
    Settings=Config;
    ConfigRevision=Config->Revision;
    Forest=Trees;
    Space=SpatialRevision;
    Center=CenterCm;
    RadiusCm=FVector::Distance((Grass.IsEmpty() ? Initial.Trees[0].Begin : Grass[0]).GetLocation(),Center);
    Runtime.Lease=Lease;
    Runtime.Revision=1;
    Runtime.NextGrass=FirstGrassEntity;
    for (const auto& Body:Initial.Trees)
        if (!InstallInitial(Body,false)) { ResetEnvironment(); return false; }
    for (const auto& Transform:Grass)
    {
        FGrassLayout Layout{Runtime.NextGrass++,Transform};
        FTreeMotionSample Body;
        if (!SpawnPatch(Layout) || !Patches.Last()->CaptureFuelGeometry(Body) || !InstallInitial(Body,true))
        {
            ResetEnvironment();
            return false;
        }
        Runtime.Layout.Add(Layout);
    }
    if (!Trees->BindDriver(Lease.Epoch,Lease.Generation)) { ResetEnvironment(); return false; }
    Runtime.Mode=EEnvironmentMode::Live;
    return true;
}

bool UEnvironmentWorldComponent::CapturePaths(FEnvironmentBoundary& Out,TConstArrayView<FCombatSupportSample> Bodies,
                                                double Seconds) const
{
    if (!IsEnvironmentReady() || !Out.Paths.empty() ||
        !Forest->PrepareMotionSpan(Seconds,Bodies,Out.Motion)) return false;
    Out.Grass.Reserve(Patches.Num());
    for (auto Patch:Patches)
        if (!IsValid(Patch) || !Patch->CaptureFuelGeometry(Out.Grass.AddDefaulted_GetRef())) return false;
    Out.Paths.resize(Runtime.Materials.size());
    const auto AddBody=[&](const FTreeMotionSample& Body)
    {
        for (const auto& Region:Body.Regions)
        {
            const experiment::EnvironmentRegionId Id{Body.Lineage,Region.Region};
            size_t I=0;
            while (I<Runtime.Materials.size() && Runtime.Materials[I].id!=Id) ++I;
            if (I==Runtime.Materials.size() || Out.Paths[I].Body || Runtime.Bindings[I].Key!=Body.Key ||
                !FEnvironmentDataMapper::Capture(Body,Region,Out.Paths[I])) return false;
        }
        return true;
    };
    for (const auto& Body:Out.Motion.Trees) if (!AddBody(Body)) return false;
    for (const auto& Body:Out.Grass) if (!AddBody(Body)) return false;
    for (const auto& Path:Out.Paths) if (!Path.Body) return false;
    return true;
}

bool UEnvironmentWorldComponent::BindCombat(FCombatEnvironmentPort& Port)
{
    if (!IsEnvironmentReady() || (Runtime.Mode!=EEnvironmentMode::Live && Runtime.Mode!=EEnvironmentMode::Standby))
        return false;
    const auto Lease=Runtime.Lease;
    const TWeakObjectPtr<UEnvironmentWorldComponent> Owner(this);
    Port.CutLimitCm=Forest->GetCutLimitCm();
    Port.PreparePrefix=[Owner,Lease](const auto& Input)->TOptional<double>
    {
        return Owner.IsValid() ? Owner->PrepareAdvance(Lease,Input) : TOptional<double>{};
    };
    Port.CommitPrefix=[Owner,Lease](const auto& Input){ return Owner.IsValid() && Owner->CommitAdvance(Lease,Input); };
    Port.AbortPrefix=[Owner,Lease]{ if (Owner.IsValid()) Owner->AbortAdvance(Lease); };
    Port.QueryWood=[Owner,Lease](const auto& Query,auto& Hits)
    {
        return Owner.IsValid() && Owner->IsEnvironmentReady() && !Owner->bFrozen && Owner->Runtime.Lease==Lease &&
            Owner->Runtime.Mode==EEnvironmentMode::Live && Owner->Forest->QueryWood(Query,Hits);
    };
    return Port.CutLimitCm>0;
}
