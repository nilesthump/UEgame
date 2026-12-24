#pragma once
#include "Combat/ExperimentCombatantComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "World/Goblin/EncounterBehaviorComponent.h"
#include "World/Goblin/GoblinCharacter.h"

struct FChildPoseChecks
{
    static bool Seated(const AEncounterChild& Child)
    {
        // The live observation rays must still land on the cylinder and sphere
        // under the spherical world's actual orientation.
        const auto* Capsule=Child.GetCapsuleComponent();
        const FVector Origin=Child.GetActorLocation();
        const FVector High=Origin+Child.GetActorUpVector()*(.65*Capsule->GetScaledCapsuleHalfHeight());
        const FVector Body=Child.Torso->GetComponentTransform().InverseTransformPosition(Origin);
        FVector T,H;
        if (!Child.Life->IsAlive() || Child.GetAftermathPoints(T,H) ||
            Capsule->GetUnscaledCapsuleHalfHeight()!=56 || Capsule->GetUnscaledCapsuleRadius()!=24 ||
            Body.Size2D()>50 || FMath::Abs(Body.Z)>50 ||
            Child.Head->GetComponentTransform().InverseTransformPosition(High).Size()>50 ||
            Child.Hips->GetRelativeLocation().Z>-35.) return false;
        for (int32 I=0;I<2;++I)
        {
            const auto Hand=Child.HeadPivot->GetComponentTransform().InverseTransformPosition(
                Child.Hands[I]->GetComponentLocation());
            if (!Child.Tears[I]->IsVisible() || Hand.Z<5 || (I ? Hand.Y : -Hand.Y)<12 ||
                Hand.Size()<15 || Hand.Size()>20 ||
                Child.Thighs[I]->GetRelativeLocation().Z<=Child.Hips->GetRelativeLocation().Z ||
                Child.Shins[I]->GetRelativeLocation().Z<=Child.Shoes[I]->GetRelativeLocation().Z ||
                Child.Shoes[I]->GetRelativeLocation().Z>-48) return false;
        }
        return true;
    }

    static bool Still(UEncounterBehaviorComponent& AI)
    {
        const auto& Child=*CastChecked<AEncounterChild>(AI.GetChild());
        const double Elapsed=Child.BreathSeconds;
        const auto Head=Child.Head->GetComponentTransform();
        AI.TickComponent(.21f,LEVELTICK_All,&AI.PrimaryComponentTick);
        return Elapsed==Child.BreathSeconds && Head.Equals(Child.Head->GetComponentTransform());
    }

    static bool InMotion(const AEncounterChild& Child)
    {
        return FMath::Abs(Child.HeadPivot->GetRelativeRotation().Pitch+18.)>.2;
    }

    static bool Cycle(AEncounterChild& Child)
    {
        TInlineComponentArray<UStaticMeshComponent*> Parts;
        Child.GetComponents(Parts);
        for (const auto* Part:Parts)
            if (!Part->IsRegistered() || !Part->GetStaticMesh() || Part->CanEverAffectNavigation() ||
                Part->GetGenerateOverlapEvents() || Part->GetCollisionEnabled()!=ECollisionEnabled::NoCollision) return false;
        if (!Seated(Child) || InMotion(Child)) return false;
        const auto Key=Child.Life->GetBinding();
        const auto Root=Child.GetActorTransform();
        const auto Head=Child.Head->GetComponentTransform();
        const auto Arm=Child.UpperArm[0]->GetComponentTransform();
        const auto Forearm=Child.Forearm[0]->GetComponentTransform();
        const auto Foot=Child.Shoes[0]->GetComponentTransform();
        // Sample both catches, the long exhale and the next cycle boundary.
        for (const float Step:{.21f,.44f,.76f})
        {
            Child.ShowCondition(Step);
            const double Travel=FVector::Dist(Head.GetLocation(),Child.Head->GetComponentLocation());
            if (!Seated(Child) || !InMotion(Child) || Travel<.5 || Travel>5. ||
                Arm.Equals(Child.UpperArm[0]->GetComponentTransform()) ||
                Forearm.Equals(Child.Forearm[0]->GetComponentTransform()) ||
                !Foot.Equals(Child.Shoes[0]->GetComponentTransform()) ||
                !Root.Equals(Child.GetActorTransform()) || Child.Life->GetBinding()!=Key) return false;
        }
        Child.ShowCondition(.69f);
        return Seated(Child) && Head.Equals(Child.Head->GetComponentTransform(),.001) &&
            Arm.Equals(Child.UpperArm[0]->GetComponentTransform(),.001);
    }

    static bool Fallen(AEncounterChild& Child)
    {
        FVector T,H;
        if (!Child.GetAftermathPoints(T,H) || !T.Equals(Child.Torso->GetComponentLocation()) ||
            !H.Equals(Child.Head->GetComponentLocation()) ||
            Child.GetActorTransform().InverseTransformPosition(H).Z>-25.) return false;
        for (int32 I=0;I<2;++I)
            if (Child.Tears[I]->IsVisible() || FVector::Dist(Child.Hands[I]->GetComponentLocation(),H)<40.) return false;
        const auto Hand=Child.Hands[0]->GetComponentTransform();
        Child.ShowCondition(.21f);
        FVector T2,H2;
        return Child.BreathSeconds==0. && Child.GetAftermathPoints(T2,H2) &&
            T.Equals(T2) && H.Equals(H2) && Hand.Equals(Child.Hands[0]->GetComponentTransform());
    }
};
