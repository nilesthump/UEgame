#pragma once
#include "CoreMinimal.h"

struct FCheckpointEnvelope;

// Canonical result layouts for schemas 3 and 4. Older committed records retain their original layout.
TArray<uint8> EncodeExperimentResultRecord(const FCheckpointEnvelope& Cut);
