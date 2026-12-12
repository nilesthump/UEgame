#include "Audio/ExperimentAudioConfig.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "Sound/SoundWave.h"

const FAudioCueBinding* UExperimentAudioConfig::ResolveCue(FName Id) const
{
    if (Id.IsNone()) return nullptr;
    const FAudioCueBinding* Found = nullptr;
    for (const auto& Cue : Cues)
    {
        if (Cue.CueId != Id) continue;
        if (Found || !IsValid(Cue.Wave) || Cue.AudioRevision <= 0 || Cue.bLoop != bool(Cue.Wave->bLooping) ||
            !FMath::IsFinite(Cue.Gain) || Cue.Gain < 0.f) return nullptr;
        Found = &Cue;
    }
    return Found;
}

const FVoiceAssetBinding* UExperimentAudioConfig::ResolveVoice(FName Id, uint64 Revision, const FString& Digest) const
{
    if (Id.IsNone() || Revision == 0 || Digest.IsEmpty()) return nullptr;
    const FVoiceAssetBinding* Found = nullptr;
    for (const auto& Voice : Voices)
    {
        if (Voice.SegmentId != Id) continue;
        if (Found || Voice.ContentRevision <= 0 || uint64(Voice.ContentRevision) != Revision ||
            !Voice.TextDigest.Equals(Digest, ESearchCase::CaseSensitive) || !IsValid(Voice.Wave) ||
            Voice.Wave->bLooping || Voice.AudioRevision <= 0 || Voice.AudioTextValidationRevision <= 0 ||
            !FMath::IsFinite(Voice.ValidatedDuration) || Voice.ValidatedDuration <= 0.f ||
            !FMath::IsNearlyEqual(Voice.Wave->GetDuration(), Voice.ValidatedDuration, 0.001f)) return nullptr;
        Found = &Voice;
    }
    return Found;
}

bool UExperimentAudioConfig::HasValidMix() const
{
    return IsValid(EffectsClass) && IsValid(EnvironmentClass) && IsValid(VoiceClass) &&
        EffectsClass != EnvironmentClass && EffectsClass != VoiceClass && EnvironmentClass != VoiceClass &&
        IsValid(LevelsMix) && IsValid(VoiceDuckMix) && LevelsMix != VoiceDuckMix &&
        FMath::IsFinite(BackgroundWhileSpeaking) && BackgroundWhileSpeaking >= 0.f && BackgroundWhileSpeaking <= 1.f;
}
