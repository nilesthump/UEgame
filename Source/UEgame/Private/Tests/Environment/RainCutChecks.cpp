#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Environment/EnvironmentFixture.h"
#include "Components/BoxComponent.h"
#include <algorithm>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRainCutInheritanceCheck,"UEgame.B09.World.RainCutInheritance",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRainCutInheritanceCheck::RunTest(const FString&)
{
    using namespace experiment;
    FEnvironmentFixture F;
    // With the normal wood lifetime the fire survives both the fall and the
    // entire rain interval, and the remnant must keep its actual fuel deficit.
    constexpr double IgnitedAt=179.25,WoodLifetime=230.;
    if (!TestTrue(TEXT("A live tree and two grass patches"),F.Open(.25,WoodLifetime))) return false;
    auto& Forest=F.Forest;
    auto& Input=Forest.Input;
    auto& Sword=Forest.Weapon;
    const auto& State=F.World->ReadEnvironment();
    const auto Original=State.Materials.front();

    // The falling log needs a real supporting sweep. Keep the support clear
    // of the trunk and of the blade path.
    auto* Floor=NewObject<UBoxComponent>(Forest.Host);
    Floor->SetBoxExtent(FVector(220,120,10));
    Floor->SetWorldLocation(Forest.Origin+FVector(265,0,-10));
    Floor->SetCollisionProfileName(TEXT("BlockAll"));
    Floor->RegisterComponent();

    Input.Seconds=.25;
    for (int32 Step=0;Step<716;++Step)
        if (!F.Commit()) return TestTrue(TEXT("Rescue clock reaches the last dry second"),false);
    F.Fire(Forest.Origin+FVector(0,0,400));
    if (!TestTrue(TEXT("The dry trunk ignites before either cut"),F.Commit() && State.Clock.seconds==IgnitedAt &&
        !State.Clock.rainEvents && State.Materials.front().source==IgnitionSource::Fireball &&
        State.Materials.front().intensity>0 && State.Materials.front().remaining==Original.remaining)) return false;
    for (const double End:{-12.,4.})
    {
        Forest.Blade(-36,End);
        if (!TestTrue(TEXT("Each dry stroke spends its own allowance"),F.Commit() &&
            Sword.Entries.size()==1 && Sword.Entries[0].UsedCm>0 && Sword.Entries[0].UsedCm<=Sword.LimitCm))
            return false;
        Sword.Entries.clear();
        ++Sword.Action.serial;
    }
    Input.Cut=nullptr;
    Input.Seconds=.125;
    if (!TestTrue(TEXT("An intact burning trunk just before rain"),F.Commit() &&
        State.Clock.seconds==179.875 && !State.History.empty() && Forest.Find())) return false;

    // Negotiate the exact weather boundary before supplying the matching
    // stroke endpoint and the simultaneous impact on the distant grass.
    const auto Before=State;
    double BeforeCapacity=0.;
    for (const auto& Fuel:Before.Materials)
        if (Fuel.kind==FuelKind::Wood) BeforeCapacity+=Fuel.capacity;
    Input.Seconds=.25;
    const auto Limit=F.Port.PreparePrefix(Input);
    F.Port.AbortPrefix();
    if (!TestTrue(TEXT("A crossing proposal only offers the dry prefix"),
        Limit && *Limit==.125 && State==Before)) return false;
    Input.Seconds=*Limit;
    Forest.Blade(-36,20);
    Input.Ignitions.Add({{{17,25,1},13},9901,Forest.Origin+FVector(330,0,6),7});
    const auto OldKey=Forest.Find()->CaptureMaterial().Key;
    auto* OldBody=Forest.Find()->Geometry();
    const auto Budget=Sword.Revision;
    const auto Previous=Sword.LastCommitted;
    const auto Prepared=F.Port.PreparePrefix(Input);
    if (!Prepared || *Prepared!=Input.Seconds)
    {
        F.Port.AbortPrefix();
        return TestTrue(TEXT("The third stroke prepares a complete split at 180 seconds"),false);
    }
    Forest.Trees->FailNextActivationForTest();
    const bool bCommitted=F.Port.CommitPrefix(Input);
    F.Port.AbortPrefix();
    if (!TestTrue(TEXT("Rejected activation leaves the old hull, fire, weather, strike and impact intact"),
        !bCommitted && State==Before && Forest.Find() && Forest.Find()->CaptureMaterial().Key==OldKey &&
        Forest.Find()->Geometry()==OldBody && OldBody->IsQueryCollisionEnabled() &&
        Forest.Trees->GetNextTreeEntity()==OldKey.entity+1 && Sword.Revision==Budget &&
        Sword.LastCommitted==Previous && Sword.Entries.empty() && Input.Ignitions.Num()==1)) return false;
    if (!TestTrue(TEXT("Retry commits the rain boundary and blade budget exactly once"),
        F.Commit() && State.Revision==Before.Revision+1 && State.Clock.seconds==180 &&
        State.Clock.rainEvents==1 && Sword.LastCommitted && Sword.LastCommitted->endWorldSeconds==180 &&
        Sword.Revision==Budget+1 && Sword.Entries.size()==1 && Sword.Entries[0].UsedCm>0 &&
        Sword.Entries[0].UsedCm<=Sword.LimitCm && State.Bindings.size()==State.Materials.size())) return false;
    Input.Cut=nullptr;

    const double BurnAge=State.Clock.seconds-IgnitedAt;
    const double Strength=F.Config->IgnitionStrength+BurnAge*F.Config->GrowthPerSecond;
    double Capacity=0.,Remaining=0.;
    int32 Grass=0;
    uint64 LogEntity=0;
    bool bStump=false;
    for (size_t I=0;I<State.Materials.size();++I)
    {
        const auto& Fuel=State.Materials[I];
        const auto& Bind=State.Bindings[I];
        if (!TestTrue(TEXT("Every region is wet at the closed boundary"),Fuel.wetness==1)) return false;
        if (Fuel.kind==FuelKind::Grass)
        {
            ++Grass;
            if (!TestTrue(TEXT("The simultaneous fireball cannot ignite wet grass"),
                !Fuel.intensity && Fuel.remaining==Fuel.capacity)) return false;
            continue;
        }
        auto* Tree=Forest.Find(Bind.Key.entity);
        if (!TestTrue(TEXT("Each committed wood region keeps the original lineage, fire and elapsed burn time"),
            Tree && Tree->CaptureMaterial().Key==Bind.Key && Tree->Geometry()->IsQueryCollisionEnabled() &&
            Bind.Origin==Original.id && Fuel.id.lineage==Original.id.lineage &&
            Fuel.source==IgnitionSource::Fireball && FMath::IsNearlyEqual(Fuel.intensity,Strength,1.e-8) &&
            FMath::IsNearlyEqual(Fuel.charred,BurnAge/F.Config->WoodBurnSeconds,1.e-8) &&
            FMath::IsNearlyEqual(Fuel.remaining/Fuel.rate,F.Config->WoodBurnSeconds-BurnAge,1.e-6)))
            return false;
        Capacity+=Fuel.capacity;
        Remaining+=Fuel.remaining;
        if (Fuel.kind==FuelKind::Stump && Bind.Key.entity==OldKey.entity) bStump=true;
        else if (Fuel.kind==FuelKind::Log && Bind.Key.entity!=OldKey.entity &&
            (!LogEntity || LogEntity==Bind.Key.entity)) LogEntity=Bind.Key.entity;
        else return TestTrue(TEXT("Only one stump and one distinct fallen log own the split"),false);
    }
    if (!TestTrue(TEXT("The removed kerf and the consumed mass are both absent"),
        Grass==2 && bStump && LogEntity && Capacity<BeforeCapacity && Remaining>0 &&
        FMath::IsNearlyEqual(Remaining,Capacity*(1.-BurnAge/F.Config->WoodBurnSeconds),1.e-6))) return false;

    const auto Split=State.Materials;
    constexpr uint64 Token=81;
    if (!TestTrue(TEXT("Settlement inherits the committed rain and revokes combat"),
        F.Transition->BeginSettlement(*F.World,Token,{17,0,1,2},{}) &&
        !F.Port.PreparePrefix(Input))) return false;
    bool bSpread=false;
    for (int32 Step=0;Step<1024 && F.Transition->GetStage()==EEnvironmentStage::SettlingOldEra;++Step)
    {
        if (!F.Transition->PumpSettlement(Token,0))
        {
            AddError(FString::Printf(TEXT("Rain settlement stopped at %.9f"),State.Clock.seconds));
            return false;
        }
        // No more cuts occur. The split apportions both fuel and burn rate,
        // so each retained region has the same elapsed fraction of its life.
        const double Now=State.Clock.seconds;
        const double Spent=(Now-IgnitedAt)/WoodLifetime;
        for (const auto& Part:Split)
        {
            if (Part.kind==FuelKind::Grass) continue;
            const auto Current=std::find_if(State.Materials.begin(),State.Materials.end(),
                [&](const auto& Fuel){return Fuel.id==Part.id;});
            if (Current==State.Materials.end() || Current->kind!=Part.kind ||
                Current->wetness!=1 || Current->source!=IgnitionSource::Fireball ||
                !(Now<300 ? Current->intensity>0 : Now==300 && Current->intensity==0) ||
                !FMath::IsNearlyEqual(Current->capacity,Part.capacity,1.e-6) ||
                !FMath::IsNearlyEqual(Current->charred,Spent,1.e-8) ||
                !FMath::IsNearlyEqual(Current->remaining,Part.capacity*(1.-Spent),1.e-6))
            {
                AddError(FString::Printf(TEXT("Wet wood region %llu lost its burn history at %.9f seconds"),
                    Part.id.region,Now));
                return false;
            }
        }
        for (const auto& Fuel:State.Materials)
        {
            if (!Fuel.intensity) continue;
            if (!TestTrue(TEXT("Wet fire follows the shared rain cap"),
                State.Clock.rainEvents==1 && Fuel.wetness==1 &&
                Fuel.intensity<=EnvironmentRules::RainCap(State.Clock.seconds)+1.e-8)) return false;
            if (Fuel.kind==FuelKind::Grass)
            {
                if (!TestTrue(TEXT("The fallen log can spread flame to rain-soaked grass"),
                    Fuel.source==IgnitionSource::Flame)) return false;
                bSpread=true;
            }
        }
    }
    const auto* Outcome=F.World->ReadOutcome();
    if (!TestTrue(TEXT("Rain ends once and seals only the material damage actually committed"),
        bSpread && F.Transition->GetStage()==EEnvironmentStage::PreparingLayout &&
        State.Mode==EEnvironmentMode::Sealed && Outcome && Outcome->clock.seconds==300 &&
        Outcome->clock.rainEvents==2 && Outcome->key.token==Token && Outcome->key.revision==State.Revision &&
        Outcome->history==State.History && Outcome->materials==State.Materials && !Outcome->history.empty() &&
        Forest.Find(LogEntity) && Forest.Find(LogEntity)->Motion()->CaptureMotion().Mode==ETreeMotion::Settled))
        return false;
    const auto Plan=EnvironmentOutcomeRules::BuildRevisitPlan(*Outcome,Outcome->key,
        F.Config->GrassKg,F.Config->DamageCellCm*.01);
    if (!TestTrue(TEXT("A dry new era retains the old damage but retires log regions"),
        Plan && Plan->clock.schedule==RainSchedule::None && !Plan->clock.seconds && !Plan->clock.rainEvents &&
        !Plan->retired.empty() && !Plan->growth.empty())) return false;
    for (const auto& Old:Outcome->materials)
    {
        if (Old.kind==FuelKind::Log)
        {
            if (!TestTrue(TEXT("Each log region is retired"),
                std::find(Plan->retired.begin(),Plan->retired.end(),Old.id)!=Plan->retired.end())) return false;
            continue;
        }
        auto Dry=Old;
        Dry.wetness=0;
        if (!TestTrue(TEXT("Retained materials lose only wetness, never their char or fuel deficit"),
            !Old.intensity && std::find(Plan->preserved.begin(),Plan->preserved.end(),Dry)!=Plan->preserved.end()))
            return false;
    }
    bool bDeadwood=false;
    for (const auto& Shoot:Plan->growth)
    {
        if (!TestTrue(TEXT("Each regrowth location is a recorded local burn point"),
            Shoot.shootFuel==F.Config->GrassKg && std::any_of(Outcome->history.begin(),Outcome->history.end(),
                [&](const auto& Mark){return Mark.rootLocalMeters==Shoot.rootLocalMeters;}))) return false;
        bDeadwood|=Shoot.deadwood;
    }
    AddInfo(FString::Printf(TEXT("Rain cut %.2f kg retained, log %llu, %d burn locations, %d regrowth cells"),
        Remaining,LogEntity,int32(Outcome->history.size()),int32(Plan->growth.size())));
    return TestTrue(TEXT("Charred deadwood remains represented in the revisit plan"),bDeadwood);
}
#endif
