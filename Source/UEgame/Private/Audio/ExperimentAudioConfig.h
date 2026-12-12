#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ExperimentAudioConfig.generated.h"

class USoundAttenuation;
class USoundClass;
class USoundConcurrency;
class USoundMix;
class USoundWave;

UENUM()
enum class EExperimentSoundCategory : uint8 { Effect, Environment };

USTRUCT()
struct FAudioCueBinding
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName CueId;
    UPROPERTY(EditAnywhere) int32 AudioRevision = 1;
    UPROPERTY(EditAnywhere) TObjectPtr<USoundWave> Wave;
    UPROPERTY(EditAnywhere) EExperimentSoundCategory Category = EExperimentSoundCategory::Effect;
    UPROPERTY(EditAnywhere) bool bLoop = false;
    UPROPERTY(EditAnywhere) float Gain = 1.f;
    UPROPERTY(EditAnywhere) TObjectPtr<USoundAttenuation> Attenuation;
    UPROPERTY(EditAnywhere) TObjectPtr<USoundConcurrency> Concurrency;
};

USTRUCT()
struct FVoiceAssetBinding
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName SegmentId;
    UPROPERTY(EditAnywhere) int32 ContentRevision = 1;
    UPROPERTY(EditAnywhere) FString TextDigest;
    UPROPERTY(EditAnywhere) int32 AudioRevision = 1;
    UPROPERTY(EditAnywhere) int32 AudioTextValidationRevision = 0;
    UPROPERTY(EditAnywhere) float ValidatedDuration = 0.f;
    UPROPERTY(EditAnywhere) TObjectPtr<USoundWave> Wave;
};

UCLASS()
class UExperimentAudioConfig final : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, meta=(ClampMin="1")) int32 CheckpointRevision = 1;
    UPROPERTY(EditAnywhere) TArray<FAudioCueBinding> Cues;
    UPROPERTY(EditAnywhere) TArray<FVoiceAssetBinding> Voices;
    UPROPERTY(EditAnywhere) TObjectPtr<USoundConcurrency> VoiceConcurrency;
    UPROPERTY(EditAnywhere) TObjectPtr<USoundClass> EffectsClass;
    UPROPERTY(EditAnywhere) TObjectPtr<USoundClass> EnvironmentClass;
    UPROPERTY(EditAnywhere) TObjectPtr<USoundClass> VoiceClass;
    UPROPERTY(EditAnywhere) TObjectPtr<USoundMix> LevelsMix;
    UPROPERTY(EditAnywhere) TObjectPtr<USoundMix> VoiceDuckMix;
    UPROPERTY(EditAnywhere) float BackgroundWhileSpeaking = 0.45f;
    UPROPERTY(EditAnywhere) float VoiceStartupTimeout = 2.f;
    UPROPERTY(EditAnywhere) float VoiceEndGrace = 0.5f;
    const FAudioCueBinding* ResolveCue(FName CueId) const;
    const FVoiceAssetBinding* ResolveVoice(FName SegmentId, uint64 Revision, const FString& TextDigest) const;
    bool HasValidMix() const;
};
