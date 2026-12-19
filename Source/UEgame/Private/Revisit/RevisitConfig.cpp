#include "Revisit/RevisitConfig.h"
#include "ExperimentAdapter/BootstrapTextPreview.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
FString RevisitString(std::string_view Text)
{
    const FUTF8ToTCHAR Converted(Text.data(), int32(Text.size()));
    return FString(Converted.Length(), Converted.Get());
}

FString VoiceTextDigest(const FString& Text)
{
    FTCHARToUTF8 Encoded(*Text);
    uint8 Bytes[20];
    FSHA1::HashBuffer(Encoded.Get(), Encoded.Length(), Bytes);
    return BytesToHex(Bytes, UE_ARRAY_COUNT(Bytes)).ToLower();
}
}

URevisitConfig::URevisitConfig()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Basic(TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
    Material = Basic.Object;
    BodyMesh = Cylinder.Object;
    HeadMesh = Sphere.Object;
    PropMesh = Cube.Object;
}

experiment::RevisitRanges URevisitConfig::Ranges() const
{
    return {TeacherEnterMeters, TeacherExitMeters, NudgeExitMeters, CrowdEnterMeters,
            CrowdExitMeters, NudgeRetrySeconds, bMaintainSight};
}

bool URevisitConfig::ImportSource(bool bAllowDraft)
{
    using namespace experiment;
    // Imported records are immutable throughout this layout's life.
    if (!Lines.IsEmpty()) return false;
#if UE_BUILD_SHIPPING
    if (bAllowDraft) return false;
#endif
    FString Csv;
    if (!FFileHelper::LoadFileToString(Csv, *(FPaths::ProjectDir() / TEXT("spec/contracts/narrative/TEXT.csv"))))
        return false;
    TArray<FRevisitLine> Imported;
    for (const auto Method : {RescueMethod::Sword, RescueMethod::Magic, RescueMethod::Mixed})
    {
        for (const auto Slot : {RevisitSlot::Crowd, RevisitSlot::Teacher, RevisitSlot::Nudge})
        {
            if (Slot == RevisitSlot::Nudge && Method != RescueMethod::Sword) continue;
            const auto Descriptor = RevisitRules::Describe(Method, Slot);
            if (!Descriptor) return false;
            FBootstrapTextEntry Row;
            if (!LoadBootstrapTextEntry(Csv, *RevisitString(Descriptor->segment), *RevisitString(Descriptor->scene), Row) ||
                (!bAllowDraft && Row.Status != TEXT("final")) || Row.Text.TrimStartAndEnd().IsEmpty() ||
                (Slot == RevisitSlot::Crowd ? !Row.Speaker.StartsWith(TEXT("镇民")) : Row.Speaker != TEXT("教师")))
                return false;
            Imported.Add(FRevisitLine{Row.Id, Row.Scene, Row.Speaker, Row.Status, VoiceTextDigest(Row.Text),
                FText::AsCultureInvariant(Row.Text), Slot == RevisitSlot::Nudge ? 1ULL : ContentRevision(),
                FMath::Max(MinimumReadSeconds, double(Row.Text.Len()) / CharactersPerSecond)});
        }
    }
    Lines = MoveTemp(Imported);
    if (ValidateContentSet()) return true;
    Lines.Reset();
    return false;
}

const FRevisitLine* URevisitConfig::Resolve(experiment::RescueMethod Branch, experiment::RevisitSlot Slot) const
{
    const auto Descriptor = experiment::RevisitRules::Describe(Branch, Slot);
    if (!Descriptor) return nullptr;
    const FString Id = RevisitString(Descriptor->segment);
    const FString Scene = RevisitString(Descriptor->scene);
    return Lines.FindByPredicate([&](const FRevisitLine& Line) { return Line.Id == Id && Line.Scene == Scene; });
}

bool URevisitConfig::ValidateContentSet() const
{
    using namespace experiment;
    if (!RevisitRules::ValidRanges(Ranges()) || !IsValid(Material) || !IsValid(BodyMesh) || !IsValid(HeadMesh) || !IsValid(PropMesh) ||
        TeacherMeters.ContainsNaN() || CrowdMeters.ContainsNaN() || TeacherMeters.Size() <= TeacherEnterMeters ||
        CrowdMeters.Size() <= CrowdEnterMeters || !FMath::IsFinite(CharactersPerSecond) || CharactersPerSecond <= 0. ||
        !FMath::IsFinite(MinimumReadSeconds) || MinimumReadSeconds <= 0. || Lines.Num() != 7) return false;
    for (const auto Method : {RescueMethod::Sword, RescueMethod::Magic, RescueMethod::Mixed})
        for (const auto Slot : {RevisitSlot::Crowd, RevisitSlot::Teacher, RevisitSlot::Nudge})
        {
            const auto* Entry = Resolve(Method, Slot);
            if (!Entry || !Entry->Revision || Entry->Body.IsEmpty() || Entry->Speaker.IsEmpty() ||
                !FMath::IsFinite(Entry->MinimumSeconds) || Entry->MinimumSeconds <= 0.) return false;
        }
    return true;
}
