#include "Combat/CombatContactSampler.h"
#include "Components/CapsuleComponent.h"

FCombatSegment FCombatSegment::Body(const UCapsuleComponent& Capsule)
{
    const double R=Capsule.GetScaledCapsuleRadius();
    const auto Axis=Capsule.GetUpVector()*(Capsule.GetScaledCapsuleHalfHeight()-R);
    const auto At=Capsule.GetComponentLocation();
    return {At-Axis,At+Axis,R};
}

FCombatSegment FCombatSegment::Lerp(const FCombatSegment& To,double T) const
{
    return {FMath::Lerp(A,To.A,T),FMath::Lerp(B,To.B,T),FMath::Lerp(Radius,To.Radius,T)};
}

double FCombatSegment::TravelBound(const FCombatSegment& To) const
{
    return FMath::Max(FVector::Distance(A,To.A),FVector::Distance(B,To.B))+FMath::Abs(Radius-To.Radius);
}

double FCombatContactSampler::Separation(const FCombatSegment& A,const FCombatSegment& B)
{
    FVector P,Q;
    FMath::SegmentDistToSegmentSafe(A.A,A.B,B.A,B.B,P,Q);
    return FVector::Distance(P,Q)-A.Radius-B.Radius;
}

TOptional<double> FCombatContactSampler::RefineFirstContact(FSample A,FSample B,double TravelBoundCm,double ToleranceCm)
{
    auto Gap=[&](double T){return Separation(A(T),B(T));};
    const double Start=Gap(0);
    if (Start<=0) return 0.;
    if (!(TravelBoundCm>=Start) || !(ToleranceCm>0)) return {};
    struct FInterval { double Left,Right,LeftGap,RightGap; };
    TArray<FInterval,TInlineAllocator<32>> Stack;
    Stack.Add({0,1,Start,Gap(1)});
    while (!Stack.IsEmpty())
    {
        const auto It=Stack.Pop(EAllowShrinking::No);
        const double Span=TravelBoundCm*(It.Right-It.Left);
        if (It.LeftGap>Span || It.RightGap>Span) continue;
        const double Middle=(It.Left+It.Right)*.5;
        const double Center=Gap(Middle);
        if (Center>Span*.5) continue;
        if (Span<=ToleranceCm || Middle==It.Left || Middle==It.Right)
        {
            if (It.LeftGap<=0) return It.Left;
            if (Center<=0) return Middle;
            if (It.RightGap<=0) return It.Right;
            continue;
        }
        Stack.Add({Middle,It.Right,Center,It.RightGap});
        Stack.Add({It.Left,Middle,It.LeftGap,Center});
    }
    return {};
}

bool FCombatContactSampler::InExplosion(const FCombatSegment& Body,FVector Center,double Radius)
{
    return Separation(Body,{Center,Center,Radius})<=0;
}
