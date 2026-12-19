#pragma once
#include "Blueprint/UserWidget.h"
#include "Persistence/ExperimentCheckpointStore.h"
#include "ExperimentRecoveryWidget.generated.h"
class UExperimentRecoveryCoordinator;
class SRecoveryBackdrop;

UCLASS()
class UExperimentRecoveryWidget final : public UUserWidget
{
    GENERATED_BODY()
public:
    void Bind(UExperimentRecoveryCoordinator* Owner);
    bool HasCurrentCover(const UExperimentRecoveryCoordinator* Owner,uint64 Generation) const;
    using FRefreshRuns=TFunction<bool(TArray<FCheckpointRunEntry>&)>;
    void ShowRunSelection(TArray<FCheckpointRunEntry> Inventory,TFunction<bool(uint64)> Select,FRefreshRuns Refresh);
    void ReportRunOpenFailure() { bRunOpenFailed = true; }
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
    virtual FReply NativeOnFocusReceived(const FGeometry& Geometry,const FFocusEvent& Event) override;
private:
    UPROPERTY(Transient) TObjectPtr<UExperimentRecoveryCoordinator> Coordinator;
    TFunction<bool(uint64)> Choose;
    FRefreshRuns RefreshRuns;
    TArray<FCheckpointRunEntry> Runs;
    TSharedPtr<class SVerticalBox> RunList;
    TSharedPtr<SRecoveryBackdrop> Backdrop;
    TSharedPtr<class SButton> FirstChoice, ContinueButton, ExportButton, NextButton;
    bool bConfirmEnd{}, bRunOpenFailed{};
    void RebuildRunList();
    FReply SelectRun(uint64 Run);
    FReply RefreshSelection();
    FText StatusText() const;
    EVisibility PanelVisibility() const;
    EVisibility RecoverVisibility() const;
    EVisibility ExportVisibility() const;
    EVisibility NextRunVisibility() const;
    EVisibility EndVisibility() const;
    FReply EndRun();
    FText EndLabel() const;
    FReply ContinueRun();
    FReply RetryExport();
    FReply StartNextRun();
};
