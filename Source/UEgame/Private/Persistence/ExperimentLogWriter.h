#pragma once
#include "CoreMinimal.h"
#include "experiment/Checkpoint/CheckpointRules.h"
#include "ExperimentLogWriter.generated.h"

class FVerifiedCommittedCheckpoint;

UCLASS()
class UExperimentLogWriter final : public UObject
{
    GENERATED_BODY()
public:
    experiment::checkpoint::CommitEvidence ProbeExport(const FVerifiedCommittedCheckpoint& Source,
        FGuid ResultId, const FString& ResultsRoot) const;
    experiment::checkpoint::CommitEvidence ExportCommittedResultOnce(const FVerifiedCommittedCheckpoint& Source,
        FGuid ResultId, const FString& ResultsRoot) const;
};
