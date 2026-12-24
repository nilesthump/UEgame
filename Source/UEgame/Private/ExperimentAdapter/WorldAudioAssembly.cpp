#include "ExperimentAdapter/ExperimentWorldDirector.h"
#include "ExperimentAdapter/ExperimentSubsystem.h"
#include "Audio/ExperimentAudioWorldComponent.h"
#include "Combat/ExperimentCombatWorldComponent.h"
#include "Environment/EnvironmentWorldComponent.h"
#include "World/Player/ExperimentCharacter.h"
#include "World/Player/ExperimentMovementComponent.h"
#include "World/Trees/TreeWorldComponent.h"

void AExperimentWorldDirector::PublishWorldAudio()
{
    if (!UsesEncounter()) return;
    auto* Hero=PlayerCharacter.Get();
    const auto State=Adapter->View();
    using Phase=experiment::ExperimentPhase;
    const auto Binding=WorldAudio->GetCheckpointBinding();
    const auto& Runtime=Environment->ReadEnvironment();
    const bool bTown=State && State->phase==Phase::Revisit;
    const bool bCurrent=State && Binding.Run==BindingRun &&
        Binding.RecoveryGeneration==State->recoveryGeneration;
    const bool bLive=bCurrent && Adapter->AllowsGameplay() && Hero && Hero->CanPlay() &&
        (State->phase==Phase::Rescue || (bTown && TransitionStep==ETransitionStep::Complete)) &&
        Binding.Epoch==(bTown ? 2u : 1u) && Runtime.Mode==EEnvironmentMode::Live &&
        Runtime.Lease.Run==Binding.Run && Runtime.Lease.Recovery==Binding.RecoveryGeneration &&
        Runtime.Lease.Epoch==Binding.Epoch && !WorldAudio->IsCheckpointMediaFrozen(Binding);
    if (!bLive)
    {
        if (Hero) Hero->DiscardPendingAudio();
        CombatWorld->DiscardPendingAudio();
        Forest->DiscardPendingAudio();
        // A normal checkpoint pauses and owns its existing mix. Only discard
        // the old era's effects on the transition to fast-forward.
        const auto& Previous=WorldAudio->GetCommittedFrame();
        if (bCurrent && State->phase==Phase::TimeSkip && Adapter->AllowsGameplay() &&
            Previous.World==Binding && Previous.bAudible && AudioFrameSerial!=MAX_uint64)
        {
            FWorldAudioFrame Silent;
            Silent.World=Binding;
            Silent.Serial=++AudioFrameSerial;
            Silent.bAudible=false;
            WorldAudio->CommitFrame(Silent);
        }
        return;
    }
    if (AudioFrameSerial==MAX_uint64) return;
    FWorldAudioFrame Frame;
    Frame.World=Binding;
    Frame.Serial=++AudioFrameSerial;
    const auto Key=Hero->PlayerMovement()->GetMotionKey();
    Frame.Loops.Add({{Key.Entity,Key.BindingRevision,Hero->GetRootComponent(),EWorldAudioDomain::World},
        TEXT("region"),WorldAudioCueId(bTown ? EWorldAudioCue::TownBed : EWorldAudioCue::ForestBed),1.f});
    Hero->AppendAudioFrame(Frame);
    CombatWorld->AppendAudioFrame(Frame);
    Forest->AppendAudioFrame(Frame);
    Environment->AppendAudioFrame(Frame);
    WorldAudio->CommitFrame(Frame);
}
