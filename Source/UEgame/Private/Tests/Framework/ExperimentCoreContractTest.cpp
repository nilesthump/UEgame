#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "CoreCaseCatalog.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FExperimentCoreContractTest, "UEgame.CoreContract",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

void FExperimentCoreContractTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
    for (const auto& Entry : experiment::checks::Catalog)
    {
        const FString Id(UTF8_TO_TCHAR(Entry.id.data()));
        Names.Add(Id);
        Commands.Add(Id);
    }
}

bool FExperimentCoreContractTest::RunTest(const FString& Id)
{
    for (const auto& Entry : experiment::checks::Catalog)
        if (Id == UTF8_TO_TCHAR(Entry.id.data())) return TestTrue(*Id, Entry.run());
    AddError(TEXT("Unknown shared CaseId: ") + Id);
    return false;
}
#endif
