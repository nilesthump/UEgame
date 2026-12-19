#pragma once
#include "CoreMinimal.h"

struct FCheckpointEnvelope;

// Canonical result layout for schema 3. Older committed records retain their original layout.
TArray<uint8> EncodeExperimentResultRecord(const FCheckpointEnvelope& Cut);
