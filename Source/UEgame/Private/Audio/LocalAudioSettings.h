#pragma once
#include "CoreMinimal.h"

struct FLocalAudioSettings
{
    float Master = 1.f;
    float Effects = 1.f;
    float Environment = 1.f;
    float Voice = 1.f;
    uint64 Revision = 1;

    bool IsVoiceMuted() const { return Master == 0.f || Voice == 0.f; }
    bool HasValidLevels() const
    {
        for (float Gain : {Master, Effects, Environment, Voice})
            if (!FMath::IsFinite(Gain) || Gain < 0.f || Gain > 1.f) return false;
        return true;
    }
};
