#include "Environment/EnvironmentPresentationComponent.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "Environment/EnvironmentConfig.h"
#include "Environment/EnvironmentContactQuery.h"
#include "Environment/EnvironmentDataMapper.h"
#include "World/Trees/TreeWorldComponent.h"
#include "World/Trees/TreeMaterialActor.h"
#include "World/Trees/TreeGeometryComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

UEnvironmentPresentationComponent::UEnvironmentPresentationComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
}

void UEnvironmentPresentationComponent::ClearEffects()
{
    for (auto Effect:Effects) if (IsValid(Effect)) Effect->DestroyComponent();
    Effects.Reset();
    if (IsValid(Fire)) Fire->DestroyComponent();
    if (IsValid(Rain)) Rain->DestroyComponent();
    Fire=Rain=nullptr;
    Surfaces.Reset();
    Bound={};
    LastRevision=0;
}

void UEnvironmentPresentationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearEffects();
    Super::EndPlay(Reason);
}

bool UEnvironmentPresentationComponent::RebindEpoch(const UEnvironmentWorldComponent& World)
{
    ClearEffects();
    const auto& Config=*World.GetSettings();
    const auto MakeLayer=[&](UStaticMesh* Mesh,FLinearColor Color)
    {
        auto* Layer=NewObject<UInstancedStaticMeshComponent>(GetOwner());
        Layer->SetStaticMesh(Mesh);
        Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Layer->SetGenerateOverlapEvents(false);
        Layer->SetCanEverAffectNavigation(false);
        Layer->SetCastShadow(false);
        Layer->RegisterComponent();
        if (auto* Material=Layer->CreateDynamicMaterialInstance(0,Config.Surface))
            Material->SetVectorParameterValue(TEXT("Color"),Color);
        return Layer;
    };
    Fire=MakeLayer(Config.FlameMesh,FLinearColor(1.f,.14f,.005f));
    Rain=MakeLayer(Config.PatchMesh,FLinearColor(.3f,.58f,1.f));
    Bound=World.ReadEnvironment().Lease;
    return Fire->IsRegistered() && Rain->IsRegistered();
}

bool UEnvironmentPresentationComponent::ApplyCommittedView(const UEnvironmentWorldComponent& World)
{
    using Mapper=FEnvironmentDataMapper;
    if (!World.IsEnvironmentReady()) return false;
    const auto& State=World.ReadEnvironment();
    if (Bound!=State.Lease && !RebindEpoch(World)) return false;
    if (LastRevision==State.Revision) return true;
    FEnvironmentBoundary Frame;
    if (!World.CapturePaths(Frame,{},0.)) return false;
    const auto& Config=*World.GetSettings();
    const FVector Center=World.GetSphereCenter();
    const FEnvironmentContactQuery Query{Center,Config};
    Fire->ClearInstances();
    Rain->ClearInstances();
    int32 Active=0;
    const auto Emit=[&](UNiagaraSystem* Asset,FVector At,FVector Up,double Radius,double Strength)
    {
        if (Active==Effects.Num())
        {
            auto* Effect=NewObject<UNiagaraComponent>(GetOwner());
            Effect->SetAutoActivate(false);
            Effect->SetAutoDestroy(false);
            Effect->RegisterComponent();
            Effects.Add(Effect);
        }
        auto* Effect=Effects[Active++].Get();
        if (Effect->GetAsset()!=Asset) Effect->SetAsset(Asset);
        Effect->SetWorldLocation(At);
        Effect->SetVariableVec3(TEXT("User.Up"),Up);
        Effect->SetVariableFloat(TEXT("User.Strength"),float(Strength));
        Effect->SetVariableFloat(TEXT("User.RadiusCm"),float(Radius));
        if (!Effect->IsActive()) Effect->Activate(true);
    };
    Surfaces.RemoveAll([&](const auto& Slot){
        if (!Slot.Mesh.IsValid() || !Slot.Tint.IsValid() || Slot.Mesh->GetMaterial(0)!=Slot.Tint.Get()) return true;
        for (const auto& Binding:State.Bindings)
            if (Binding.Key.entity==Slot.Key.entity && Binding.Key.generation==Slot.Key.generation &&
                Binding.Key.geometryRevision==Slot.Key.geometryRevision) return false;
        return true;
    });
    struct FTintSample
    {
        double Weight{},Bright{};
        bool bGrass{};
    };
    TMap<uint64,FTintSample> Samples;
    for (size_t I=0;I<State.Materials.size();++I)
    {
        const auto& Fuel=State.Materials[I];
        const auto& Path=Frame.Paths[I];
        const auto& Key=State.Bindings[I].Key;
        const bool bGrass=Fuel.kind==experiment::FuelKind::Grass;
        auto* Slot=Surfaces.FindByPredicate([&](const auto& Item){return Item.Key.entity==Key.entity;});
        if (!Slot)
        {
            UMeshComponent* Mesh=nullptr;
            if (bGrass)
            {
                if (auto* Grass=World.FindGrass(Key.entity)) Mesh=Grass->GetPatch();
            }
            else if (auto* Actor=Cast<ATreeMaterialActor>(World.GetForest()->FindMaterialActor(Key.entity)))
                Mesh=Actor->Geometry();
            if (!IsValid(Mesh)) return false;
            auto* Material=Mesh->CreateDynamicMaterialInstance(0,Config.Surface);
            if (!Material) return false;
            Slot=&Surfaces.Add_GetRef({Key,Mesh,Material});
        }
        // Multiple clipped convex regions can share a material slot. Blend
        // only the displayed tint, keeping their rule values independent.
        auto& Sample=Samples.FindOrAdd(Key.entity);
        Sample.Weight+=Path.Volume;
        Sample.Bright+=Path.Volume*(1.-.55*Fuel.wetness)*(1.-.94*Fuel.charred);
        Sample.bGrass=bGrass;
        if (Fuel.intensity<=0) continue;
        const auto Balls=Query.Flames(Path,0,Fuel.intensity);
        if (!Balls) return false;
        for (const auto& Ball:*Balls)
        {
            const FVector At=Mapper::Cm(Ball.center);
            const FVector Up=(At-Center).GetSafeNormal();
            if (Config.Fire) Emit(Config.Fire,At,Up,Ball.radius*100.,Fuel.intensity);
            else Fire->AddInstance(FTransform(FRotationMatrix::MakeFromZ(Up).ToQuat(),At,FVector(2.*Ball.radius)),true);
        }
    }
    for (const auto& Slot:Surfaces)
    {
        const auto* Sample=Samples.Find(Slot.Key.entity);
        if (!Sample || Sample->Weight<=0) return false;
        const auto Tone=Sample->bGrass ? FLinearColor(.17f,.50f,.06f) : FLinearColor(.35f,.16f,.05f);
        Slot.Tint->SetVectorParameterValue(TEXT("Color"),Tone*float(Sample->Bright/Sample->Weight));
    }
    if (State.Clock.rainEvents==1 && !Frame.Paths.empty())
    {
        const auto Origin=Frame.Paths[0].Body->Begin.GetLocation();
        const FVector Up=(Origin-Center).GetSafeNormal();
        if (Config.Rain) Emit(Config.Rain,Origin,Up,2600,1.);
        else
        {
            FVector East,North;
            Up.FindBestAxisVectors(East,North);
            for (int32 I=0;I<420;++I)
            {
                const auto XY=East*double((I*7919)%5003-2500)+North*double((I*4639)%4999-2500);
                const auto LocalUp=(Origin+XY-Center).GetSafeNormal();
                const double Height=900.-FMath::Fmod(State.Clock.seconds*1150.+I*131.,900.);
                const auto At=Center+LocalUp*((Origin-Center).Size()+Height);
                Rain->AddInstance(FTransform(FRotationMatrix::MakeFromZ(LocalUp).ToQuat(),At,FVector(.008,.008,.24)),true);
            }
        }
    }
    while (Effects.Num()>Active) Effects.Pop()->DestroyComponent();
    LastRevision=State.Revision;
    return true;
}
