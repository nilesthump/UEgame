#include "Environment/EnvironmentConfig.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

UEnvironmentConfig::UEnvironmentConfig()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Basic(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    PatchMesh=Cube.Object;
    FlameMesh=Sphere.Object;
    Surface=Basic.Object;
    GrassSitesMeters={{6,-2.4},{6,-1.7},{9.5,-6},{13,7.2},{16,-7.4},{17,-7.4},{23.6,-4},
        {24.3,-4},{24,7.4},{27,3.6},{28,3.4},{29,9.4},{28,-8},{33,-14.4},{34,4.6},
        {36,14.4},{40,-2.4},{41,8.6}};
}

experiment::EnvironmentPolicy UEnvironmentConfig::Policy() const
{
    return {DrySeconds,RainDecay,GrowthPerSecond,IgnitionStrength,MaxStepSeconds};
}

bool UEnvironmentConfig::ValidateConfig() const
{
    if (GrassSitesMeters.IsEmpty() || GrassSitesMeters.Num()>900000) return false;
    for (const auto& Site:GrassSitesMeters) if (Site.ContainsNaN()) return false;
    const auto ValidEffect=[](UNiagaraSystem* System)
    {
        if (!System) return true;
        if (!IsValid(System)) return false;
        const auto& Parameters=System->GetExposedParameters();
        return Parameters.IndexOf(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(),TEXT("User.Up")))!=INDEX_NONE &&
            Parameters.IndexOf(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.Strength")))!=INDEX_NONE &&
            Parameters.IndexOf(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(),TEXT("User.RadiusCm")))!=INDEX_NONE;
    };
    return Revision>0 && experiment::EnvironmentRules::Valid(Policy()) && MaxStepSeconds<=.25 &&
        DrySeconds<=3600 && GrowthPerSecond<=100 && WoodKgPerM3>0 && WoodKgPerM3<=5000 &&
        WoodBurnSeconds>0 && WoodBurnSeconds<=3600 && GrassKg>0 && GrassKg<100 &&
        GrassBurnSeconds>0 && GrassBurnSeconds<=3600 && FlameReachCm>=1 && FlameReachCm<=500 &&
        ContactToleranceCm>0 && ContactToleranceCm<.25 && GrassWidthCm>=10 && GrassWidthCm<=200 &&
        GrassHeightCm>=1 && GrassHeightCm<=50 && DamageCellCm>=10 && DamageCellCm<=500 &&
        MaxThinning>=0 && MaxThinning<.8 && BurnStep>0 && BurnStep<=1 &&
        StepsPerPump>=1 && StepsPerPump<=1024 && IsValid(PatchMesh) && IsValid(FlameMesh) &&
        IsValid(Surface) && ValidEffect(Fire) && ValidEffect(Rain);
}
