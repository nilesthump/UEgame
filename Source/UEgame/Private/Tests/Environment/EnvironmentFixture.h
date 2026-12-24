#pragma once
#if WITH_DEV_AUTOMATION_TESTS
#include "Audio/WorldAudioFrame.h"
#include "Tests/Trees/TreeWorldFixture.h"
#include "Environment/EnvironmentConfig.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "Environment/EnvironmentTransitionComponent.h"
#include "Environment/EnvironmentPresentationComponent.h"

namespace {
struct FEnvironmentFixture
{
    FTreeWorldFixture Forest;
    UEnvironmentWorldComponent* World{};
    UEnvironmentConfig* Config{};
    UEnvironmentTransitionComponent* Transition{};
    UEnvironmentPresentationComponent* Presentation{};
    FCombatEnvironmentPort Port;

    ~FEnvironmentFixture()
    {
        if (Transition) Transition->CancelJob();
        if (Presentation) Presentation->ClearEffects();
        if (World) World->ResetEnvironment();
    }

    bool Open(double MaxStep=.05,double WoodLifetime=1.)
    {
        if (!Forest.Open()) return false;
        World=NewObject<UEnvironmentWorldComponent>(Forest.Host);
        World->RegisterComponent();
        Transition=NewObject<UEnvironmentTransitionComponent>(Forest.Host);
        Transition->RegisterComponent();
        Presentation=NewObject<UEnvironmentPresentationComponent>(Forest.Host);
        Presentation->RegisterComponent();
        Config=NewObject<UEnvironmentConfig>(Forest.Host);
        Config->MaxStepSeconds=MaxStep;
        Config->GrassBurnSeconds=.1;
        Config->WoodBurnSeconds=WoodLifetime;
        Config->MaxThinning=.04;
        Config->StepsPerPump=1;
        TArray<FTransform> Grass{FTransform(Forest.Origin+FVector(240,0,0)),
                                 FTransform(Forest.Origin+FVector(330,0,0))};
        return World->BeginEpoch(Forest.Trees,Config,{17,0,1,1},Forest.Center,6,Grass) && World->BindCombat(Port);
    }
    void Fire(FVector At)
    {
        Forest.Input.Ignitions.Add({{{17,25,1},12},9900,At,7});
    }
    FWorldAudioFrame Audio(FWorldAudioBinding Binding={17,1,0},bool bAudible=true) const
    {
        FWorldAudioFrame Frame;
        Frame.World=Binding;
        Frame.bAudible=bAudible;
        World->AppendAudioFrame(Frame);
        return Frame;
    }
    bool Commit()
    {
        const auto& Input=Forest.Input;
        const auto T=Port.PreparePrefix(Input);
        if (!T || *T!=Input.Seconds || !Port.CommitPrefix(Input))
        {
            Port.AbortPrefix();
            return false;
        }
        ++Forest.Input.Group;
        Forest.Input.Ignitions.Reset();
        return true;
    }
};
}
#endif
