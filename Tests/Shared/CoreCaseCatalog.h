#pragma once
#include "Contracts/VoiceNoticeChecks.h"
#include "Contracts/SessionCheckpointChecks.h"
#include "Contracts/MaterialTransactionChecks.h"
#include "Contracts/CheckpointParticipantChecks.h"
#include "Contracts/MediaPresentationChecks.h"
#include "Contracts/InputFeedbackChecks.h"
#include "Spherical/SphericalMathChecks.h"
#include "Navigation/NavChartChecks.h"
#include "Player/DodgeRuleChecks.h"
#include "Combat/CombatRuleChecks.h"
#include "Combat/TrajectoryChecks.h"
#include "Checkpoint/CheckpointCommitChecks.h"
#include "Checkpoint/CheckpointClockChecks.h"
#include "Checkpoint/CheckpointTerminalChecks.h"
#include "Session/WorldReadyChecks.h"
#include "Session/IndependentStartsChecks.h"
#include "Session/SettlementChecks.h"
#include "Session/EffectChecks.h"
#include "Session/TimeSkipChecks.h"
#include "Session/RevisitContentChecks.h"
#include <array>
#include <string_view>
namespace experiment::checks {
struct CoreCase { std::string_view id; bool (*run)(); };
inline constexpr std::array<CoreCase, 29> Catalog{{
    {"B01.Session.WorldReady", &WorldReadyBoundary},
    {"B01.Session.IndependentStarts", &IndependentStarts},
    {"B01.Session.FactIdentityAndDelivery", &FactIdentityAndDelivery},
    {"B01.Session.StableBatchDeathPriority", &StableBatchDeathPriority},
    {"B01.Session.AftermathAndMissingMethod", &AftermathAndMissingMethod},
    {"B01.Session.EffectEligibility", &EffectEligibility},
    {"B01.Session.TimeSkipReceipts", &TimeSkipReceipts},
    {"B01.Session.RevisitContentReceipts", &RevisitContentReceipts},
    {"B02.Media.VoiceNoticeIdentity", &VoiceNoticeIdentity},
    {"B02.Media.VoiceNoticeOrdering", &VoiceNoticeOrdering},
    {"B02.Contracts.SessionCheckpoint", &SessionCheckpointChecks},
    {"B02.Contracts.MaterialTransaction", &MaterialTransactionChecks},
    {"B02.Contracts.CheckpointParticipant", &CheckpointParticipantChecks},
    {"B02.Contracts.MediaPresentation", &MediaPresentationChecks},
    {"B02.Contracts.InputFeedbackCorrelation", &InputFeedbackCorrelation},
    {"B03.Spherical.SpatialProjection", &SpatialProjection},
    {"B12.Checkpoint.CommitRules", &CheckpointCommitRules},
    {"B12.Checkpoint.ClockMapping", &CheckpointClockChecks},
    {"B12.Checkpoint.TerminalRecovery", &CheckpointTerminalChecks},
    {"B04.Navigation.ChartRoundTrip", &NavChartRoundTrip},
    {"B04.Navigation.ChartScaleBounds", &NavChartScaleBounds},
    {"B05.Player.DodgeThreatSelection", &DodgeThreatSelection},
    {"B05.Player.DodgeEligibility", &DodgeEligibility},
    {"B06.Combat.LatitudePath", &LatitudePath},
    {"B06.Combat.LaunchDomain", &LaunchDomain},
    {"B06.Combat.AttackDirection", &AttackDirection},
    {"B06.Combat.ContactGroup", &ContactGroup},
    {"B06.Combat.DamageAndLanding", &DamageAndLanding},
    {"B06.Combat.ProjectileOrder", &ProjectileOrder}
}};
}
