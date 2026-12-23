#include "Environment/EnvironmentContactQuery.h"
#include "Environment/EnvironmentConfig.h"
#include "Environment/EnvironmentDataMapper.h"

namespace {
using namespace experiment;
using Mapper=FEnvironmentDataMapper;

std::optional<double> GapTo(const FEnvironmentPath& Target,double Alpha,std::span<const FlameVolume> Balls,
                            double ProbeMeters)
{
    const FTransform Pose=Target.Pose(Alpha);
    FBox Box(ForceInit);
    for (auto P:Target.Hull.points) Box+=Mapper::Cm(P);
    double Best=MAX_dbl;
    for (auto Ball:Balls)
    {
        const FVector Local=Pose.InverseTransformPosition(Mapper::Cm(Ball.center));
        // An enclosing box is sufficient only to reject a pair, never to ignite.
        const double Lower=FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(Local))*.01-Ball.radius;
        if (Lower>ProbeMeters)
        {
            Best=FMath::Min(Best,Lower);
            continue;
        }
        Ball.center=Mapper::Meters(Local);
        const auto Gap=EnvironmentGeometry::GapOnFrozenHull(Ball,Target.Hull);
        if (!Gap) return {};
        Best=FMath::Min(Best,*Gap);
    }
    return Best;
}
}

std::optional<std::vector<experiment::FlameVolume>> FEnvironmentContactQuery::Flames(
    const FEnvironmentPath& Path,double Alpha,double Intensity) const
{
    std::vector<experiment::Vec3d> Anchors;
    const FTransform Pose=Path.Pose(Alpha);
    Anchors.reserve(Path.Hull.points.size()+1);
    Anchors.push_back(Mapper::Centroid(Path,Alpha));
    for (auto P:Path.Hull.points) Anchors.push_back(Mapper::Meters(Pose.TransformPosition(Mapper::Cm(P))));
    return experiment::EnvironmentGeometry::BuildFlameVolumes(Anchors,Mapper::Meters(CenterCm),
        Intensity,Config.FlameReachCm*.01);
}

bool FEnvironmentContactQuery::CaptureFireballTargets(const FEnvironmentRuntime& State,
    const std::vector<FEnvironmentPath>& Paths,TConstArrayView<FCombatIgnition> Impacts,
    std::vector<experiment::EnvironmentIgnition>& Hits) const
{
    if (Paths.size()!=State.Materials.size()) return false;
    const double Tolerance=Config.ContactToleranceCm*.01;
    for (const auto& Impact:Impacts)
    {
        const experiment::FlameVolume Ball{Mapper::Meters(Impact.Center),Impact.RadiusCm*.01};
        for (size_t I=0;I<Paths.size();++I)
        {
            const auto Gap=GapTo(Paths[I],1,{&Ball,1},Tolerance);
            if (!Gap) return false;
            if (*Gap<=Tolerance) Hits.push_back({State.Materials[I].id,experiment::IgnitionSource::Fireball});
        }
    }
    return true;
}

bool FEnvironmentContactQuery::Spread(FEnvironmentRuntime& State,const std::vector<FEnvironmentPath>& Paths,
                                       double Alpha) const
{
    using namespace experiment;
    const auto Policy=Config.Policy();
    if (Paths.size()!=State.Materials.size()) return false;
    if (std::none_of(State.Materials.begin(),State.Materials.end(),[](const auto& Fuel){return Fuel.intensity>0;}))
        return true;
    const double Tolerance=Config.ContactToleranceCm*.01;
    std::vector<bool> Seen(Paths.size());
    for (size_t Pass=0;Pass<=Paths.size();++Pass)
    {
        std::vector<EnvironmentIgnition> Hits;
        for (size_t I=0;I<Paths.size();++I)
        {
            if (Seen[I] || State.Materials[I].intensity<=0) continue;
            Seen[I]=true;
            const auto Balls=Flames(Paths[I],Alpha,State.Materials[I].intensity);
            if (!Balls) return false;
            for (size_t J=0;J<Paths.size();++J)
            {
                if (!EnvironmentRules::CanIgnite(State.Clock,State.Materials[J],IgnitionSource::Flame)) continue;
                const auto Gap=GapTo(Paths[J],Alpha,*Balls,Tolerance);
                if (!Gap) return false;
                if (*Gap<=Tolerance) Hits.push_back({State.Materials[J].id,IgnitionSource::Flame});
            }
        }
        if (Hits.empty()) return true;
        const auto Changed=EnvironmentRules::EvaluateIgnitions(State.Clock,Policy,State.Materials,Hits);
        if (!Changed || !*Changed) return false;
    }
    return false;
}

TOptional<double> FEnvironmentContactQuery::FindEarliestFlameContacts(const FEnvironmentRuntime& State,
    const std::vector<FEnvironmentPath>& Paths,double Seconds) const
{
    using namespace experiment;
    const auto Policy=Config.Policy();
    if (Paths.size()!=State.Materials.size()) return {};
    const double Tolerance=Config.ContactToleranceCm*.01;
    double Earliest=Seconds;
    for (size_t I=0;I<Paths.size();++I)
    {
        if (State.Materials[I].intensity<=0) continue;
        for (size_t J=0;J<Paths.size();++J)
        {
            if (!EnvironmentRules::CanIgnite(State.Clock,State.Materials[J],IgnitionSource::Flame)) continue;
            const double DeltaIntensity=Seconds*FMath::Max3(Policy.growthPerSecond,Policy.rainDecay,1./120.);
            // TravelCm includes angular arc lengths. The extra source term
            // bounds rotation of the short radial offset above the surface.
            const double Travel=(2*Paths[I].Body->TravelCm+Paths[J].Body->TravelCm+
                1.5*Config.FlameReachCm*DeltaIntensity)*.01;
            const auto Sample=[&](double Alpha)->std::optional<double>
            {
                auto Clock=State.Clock;
                auto Fuel=State.Materials[I];
                if (!EnvironmentRules::Integrate(Clock,Policy,{&Fuel,1},Clock.seconds+Alpha*Seconds)) return {};
                if (Fuel.intensity<=0) return MAX_dbl;
                const auto Balls=Flames(Paths[I],Alpha,Fuel.intensity);
                if (!Balls) return {};
                return GapTo(Paths[J],Alpha,*Balls,Travel+Tolerance);
            };
            const auto First=EnvironmentGeometry::FindContactPrefix(Sample,Travel,Tolerance);
            if (!First) return {};
            if (First->hit) Earliest=FMath::Min(Earliest,First->alpha*Seconds);
        }
    }
    return Earliest;
}
