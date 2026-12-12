#include "Persistence/ExperimentLogWriter.h"
#include "Persistence/ExperimentSnapshotCodec.h"
#include "Persistence/ExperimentCheckpointStore.h"
#include "Persistence/CheckpointFilePublication.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Paths.h"

namespace
{
using experiment::checkpoint::CommitEvidence;
constexpr int64 MaxResultBytes = 16384;
bool Result(const FVerifiedCommittedCheckpoint& Source, FGuid Id, const FString& Root,
            FCheckpointEnvelope& V, FString& File)
{
    if (!Id.IsValid() || Root.IsEmpty() || !Source.Get().IsTerminal() ||
        !FExperimentSnapshotCodec::DecodeVerified(Source,V) || V.ResultId != Id) return false;
    File = FPaths::ConvertRelativePathToFull(Root) / (LexToString(Source.Get().GetRunId()) + TEXT(".jsonl"));
    return true;
}
}

CommitEvidence UExperimentLogWriter::ProbeExport(const FVerifiedCommittedCheckpoint& Source, FGuid Id, const FString& Root) const
{
    FCheckpointEnvelope V;
    FString File;
    return Result(Source,Id,Root,V,File) ? CheckpointFiles::Probe(File,V.CommittedResultLine,MaxResultBytes)
                                        : CommitEvidence::Conflict;
}
CommitEvidence UExperimentLogWriter::ExportCommittedResultOnce(const FVerifiedCommittedCheckpoint& Source,
                                                               FGuid Id, const FString& Root) const
{
    FCheckpointEnvelope V;
    FString File;
    if (!Result(Source,Id,Root,V,File)) return CommitEvidence::Conflict;
    if (!FPlatformFileManager::Get().GetPlatformFile().CreateDirectoryTree(*Root))
        return CheckpointFiles::Probe(File,V.CommittedResultLine,MaxResultBytes);
    return CheckpointFiles::Publish(File,V.CommittedResultLine,MaxResultBytes);
}
