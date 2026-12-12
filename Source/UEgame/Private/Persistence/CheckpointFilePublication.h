#pragma once
#include "CoreMinimal.h"
#include "experiment/Checkpoint/CheckpointRules.h"

namespace CheckpointFiles
{
    experiment::checkpoint::CommitEvidence Probe(const FString& Path, const TArray<uint8>& Expected, int64 Limit);
    experiment::checkpoint::CommitEvidence Publish(const FString& Target, const TArray<uint8>& Bytes, int64 Limit);
}
