#pragma once
#include "experiment/Session/ExperimentSession.h"
#include <variant>

namespace experiment {
struct StableEncounterReceipt { SettlementCompletedFact settled; EncounterSnapshot encounter; };
struct SkipReadyReceipt { FactContext context; std::uint64_t token; SkipMilestone milestone; };
struct ControlRestoredReceipt { FactContext context; std::uint64_t token; };
struct DeliveredContentReceipt {
    FactContext context;
    RevisitContentId content;
    std::uint64_t playbackGeneration;
    std::optional<DeliveryRecord> delivery{};
};
// Each producer retains its observation's original occurrence, run and generation.
// The host verifies the Director, then Session verifies the observation itself.
using WorldReceipt = std::variant<WorldReadyFact, ThreatDiscoveredFact, ActionUsedFact,
    AttackDirectedAtGoblinFact, AftermathObservedFact, StableEncounterReceipt,
    SkipReadyReceipt, ControlRestoredReceipt, DeliveredContentReceipt>;
}
