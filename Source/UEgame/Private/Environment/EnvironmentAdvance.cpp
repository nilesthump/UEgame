#include "Environment/EnvironmentWorldComponent.h"
#include "Environment/EnvironmentConfig.h"
#include "Environment/EnvironmentContactQuery.h"
#include "Environment/EnvironmentDataMapper.h"
#include "World/Trees/TreeWorldComponent.h"

bool UEnvironmentWorldComponent::StageIgnitionBatch(const FCombatEnvironmentSpan& Input)
{
    for (const auto& Hit:Input.Ignitions)
    {
        if (Hit.Action.source.run!=Input.Run || !Hit.Action.source.entity || !Hit.Action.source.generation ||
            !Hit.Action.serial || !Hit.ProjectileEntity || Hit.Center.ContainsNaN() ||
            !FMath::IsFinite(Hit.RadiusCm) || Hit.RadiusCm<=0) return false;
        if (const auto* Seen=Pending->Impacts.FindByPredicate([&](const auto& Item)
            {return Item.ProjectileEntity==Hit.ProjectileEntity;}))
        {
            if (Seen->Action!=Hit.Action || Seen->Center!=Hit.Center || Seen->RadiusCm!=Hit.RadiusCm) return false;
            continue;
        }
        Pending->Impacts.Add(Hit);
    }
    return true;
}

TOptional<double> UEnvironmentWorldComponent::PrepareAdvance(
    FEnvironmentDriverLease Lease,const FCombatEnvironmentSpan& Input,bool bSettlement)
{
    using namespace experiment;
    if (bFrozen || Pending || !IsEnvironmentReady() || Lease!=Runtime.Lease ||
        Runtime.Mode!=(bSettlement ? EEnvironmentMode::Settling : EEnvironmentMode::Live) ||
        Lease.Run!=Input.Run || Lease.Recovery!=Input.Recovery || !Input.Step || !Input.Group ||
        Input.Step<Runtime.Step || (Input.Step==Runtime.Step && Input.Group<=Runtime.Group) ||
        !FMath::IsFinite(Input.Seconds) || Input.Seconds<0 || Runtime.Revision==MAX_uint64 ||
        (bSettlement && (Input.Cut || !Input.Ignitions.IsEmpty()))) return {};
    const double Begin=Runtime.Clock.seconds;
    const double End=Begin+Input.Seconds;
    const auto Policy=Settings->Policy();
    const auto Limit=EnvironmentRules::NextBoundary(Runtime.Clock,Policy,Runtime.Materials,End,!bSettlement);
    if (!Limit) return {};
    if (*Limit<End) return *Limit-Begin;

    Pending=MakeUnique<FEnvironmentBoundary>();
    auto& Patch=*Pending;
    Patch.Prefix={Lease.Run,Lease.Recovery,Lease.Epoch,Lease.Generation,Input.Step,Input.Group,
        Runtime.Revision+1,Begin,End};
    if (!CapturePaths(Patch,Input.Bodies,Input.Seconds) || !StageIgnitionBatch(Input)) return {};
    auto& Next=Patch.Next;
    Next=Runtime;
    Next.Step=Input.Step;
    Next.Group=Input.Group;
    ++Next.Revision;
    const FEnvironmentContactQuery Query{Center,*Settings};
    if (!Query.Spread(Next,Patch.Paths,0)) return {};
    if (Input.Seconds>0)
    {
        const auto Contact=Query.FindEarliestFlameContacts(Next,Patch.Paths,Input.Seconds);
        if (!Contact || *Contact<=0) return {};
        if (*Contact<Input.Seconds && End-Begin>0 && Begin+*Contact<End) return *Contact;
    }
    if (!EnvironmentRules::Integrate(Next.Clock,Policy,Next.Materials,End)) return {};
    FTreeEnvironmentRequest Request{Patch.Prefix,Runtime.Revision,Next.Revision,{},&Patch.Volumes};
    for (size_t I=0;I<Next.Materials.size();++I)
    {
        auto& Fuel=Next.Materials[I];
        const auto& Path=Patch.Paths[I];
        const auto& Body=*Path.Body;
        if (Fuel.kind!=FuelKind::Grass)
            Fuel.kind=Body.bStump ? FuelKind::Stump : Body.bFallen ? FuelKind::Log : FuelKind::Wood;
        if (Fuel.remaining>=Runtime.Materials[I].remaining || !(End>Begin)) continue;
        // Record only a point on the material actually consuming fuel during
        // this interval. Keep its root-local position after a split or retirement.
        const auto Mid=FEnvironmentDataMapper::Centroid(Path,.5);
        const auto Local=FEnvironmentDataMapper::Meters(FEnvironmentDataMapper::Cm(Mid)-Center);
        if (!EnvironmentOutcomeRules::RecordDamage(Next.History,{Runtime.Bindings[I].Origin,
            Space,Local,Begin,End,Fuel.charred},Settings->DamageCellCm*.01)) return {};
    }
    for (const auto& Tree:Patch.Motion.Trees)
    {
        double Capacity=0.,Consumed=0.;
        for (size_t I=0;I<Next.Materials.size();++I)
        {
            if (Patch.Paths[I].Body!=&Tree) continue;
            const auto& Fuel=Next.Materials[I];
            Capacity+=Fuel.capacity;
            Consumed+=Fuel.capacity*Fuel.charred;
        }
        if (Capacity<=0 || Tree.BurnScale<=0) return {};
        const double Desired=1.-Settings->MaxThinning*Consumed/Capacity;
        if (Desired<Tree.BurnScale && (Tree.BurnScale-Desired>=Settings->BurnStep ||
            FMath::IsNearlyEqual(Capacity,Consumed,1.e-9)))
            Request.Burn.Add({Tree.Key,Desired/Tree.BurnScale});
    }
    return Forest->PrepareCutStep(Input,Patch.Motion,Request,Participant);
}

bool UEnvironmentWorldComponent::CommitAdvance(FEnvironmentDriverLease Lease,const FCombatEnvironmentSpan& Input)
{
    if (bFrozen || !Pending || !IsEnvironmentReady() || Lease!=Runtime.Lease ||
        !Pending->Transaction || !Forest->CommitPreparedStep(Input) || !Pending->bPublished) return false;
    Pending.Reset();
    return true;
}

void UEnvironmentWorldComponent::AbortAdvance(FEnvironmentDriverLease Lease)
{
    if (Lease!=Runtime.Lease || !Pending) return;
    if (Forest.IsValid()) Forest->AbortPreparedStep();
    Pending.Reset();
}
