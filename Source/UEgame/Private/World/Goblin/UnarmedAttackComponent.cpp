#include "World/Goblin/UnarmedAttackComponent.h"
#include "World/Goblin/GoblinConfig.h"
#include "Combat/CombatDataMapper.h"

ECombatAttackPhase UUnarmedAttackComponent::Phase() const
{
    if (!Runtime) return ECombatAttackPhase::Idle;
    if (Runtime->Elapsed<Config->PunchWindupSeconds) return ECombatAttackPhase::Windup;
    if (Runtime->Elapsed<Config->PunchWindupSeconds+Config->PunchActiveSeconds) return ECombatAttackPhase::Active;
    return ECombatAttackPhase::Recovery;
}

double UUnarmedAttackComponent::PhaseEnd() const
{
    const double ActiveEnd=Config->PunchWindupSeconds+Config->PunchActiveSeconds;
    switch (Phase())
    {
    case ECombatAttackPhase::Windup: return Config->PunchWindupSeconds;
    case ECombatAttackPhase::Active: return ActiveEnd;
    case ECombatAttackPhase::Recovery: return ActiveEnd+Config->PunchRecoverySeconds;
    default: return 0.;
    }
}

void UUnarmedAttackComponent::Advance(double Dt)
{
    if (!Runtime) return;
    const double End=PhaseEnd();
    const double Next=Runtime->Elapsed+Dt;
    if (Next+1.e-10<End) { Runtime->Elapsed=Next; return; }
    // CombatWorld splits every interval at the nearest phase end.
    if (Phase()==ECombatAttackPhase::Recovery) Runtime.Reset();
    else Runtime->Elapsed=End;
}

FCombatSegment UUnarmedAttackComponent::Sample(FVector Center,double Dt) const
{
    if (!Runtime) return {};
    const double T=Runtime->Elapsed+Dt-Config->PunchWindupSeconds;
    const double Extension=FMath::Clamp(T/Config->PunchActiveSeconds,0.,1.)-
        FMath::Clamp((T-Config->PunchActiveSeconds)/Config->PunchRecoverySeconds,0.,1.);
    // A straight telescoping arm. The same tip drives the visible fist.
    return {Center+Runtime->Aim*24.,Center+Runtime->Aim*FMath::Lerp(35.,Config->PunchLengthCm,Extension),
        Config->FistRadiusCm};
}

FCombatUnarmedPort UUnarmedAttackComponent::Bind(FSphericalMotionKey Key,UGoblinConfig& Data)
{
    Config=&Data;
    Runtime.Reset();
    FCombatUnarmedPort Port;
    Port.Component=this;
    Port.TryStart=[this,Key](experiment::CombatActionKey Action,FVector Aim,uint64 Revision)
    {
        if (Runtime || !Action.serial || !Revision || Action.source!=FCombatDataMapper::ToCore(Key) ||
            Aim.ContainsNaN() || !Aim.IsNormalized()) return false;
        Runtime.Emplace(FGoblinPunch{Action,Revision,Aim,0.,{}});
        return true;
    };
    Port.Phase=[this](){return Phase();};
    Port.TargetRevision=[this](){return Runtime ? Runtime->TargetRevision : 0;};
    Port.PhaseRemaining=[this](){return Runtime ? PhaseEnd()-Runtime->Elapsed : 0.;};
    Port.Capture=[this]()->TOptional<experiment::ActiveAttack>
    {
        if (!Runtime) return {};
        return experiment::ActiveAttack{Runtime->Action,experiment::CombatMove::Punch,Runtime->Damaged};
    };
    Port.Sample=[this](FVector Center,double Dt){return Sample(Center,Dt);};
    Port.TravelBound=[this](double Dt){return Dt*(Config->PunchLengthCm-35.)/Config->PunchActiveSeconds;};
    Port.CommitHit=[this](experiment::CombatEntityKey Hit)
    {
        if (Runtime && std::find(Runtime->Damaged.begin(),Runtime->Damaged.end(),Hit)==Runtime->Damaged.end())
            Runtime->Damaged.push_back(Hit);
    };
    Port.Advance=[this](double Dt){Advance(Dt);};
    Port.Cancel=[this](){Runtime.Reset();};
    return Port;
}
