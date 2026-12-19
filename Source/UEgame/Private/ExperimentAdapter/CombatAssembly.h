#pragma once
#include "CoreMinimal.h"
#include "experiment/Session/ExperimentSession.h"

struct FCombatBatch;

// The session owns the settled batch cursor, including its rollback on restore.
experiment::ExperimentStepEffects ApplyCombatFacts(experiment::ExperimentSession& Session,
    uint64& NextSequence,const FCombatBatch& Batch,experiment::ExperimentMoment Now);
