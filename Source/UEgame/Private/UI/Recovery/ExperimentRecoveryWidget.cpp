#include "UI/Recovery/ExperimentRecoveryWidget.h"
#include "Persistence/ExperimentRecoveryCoordinator.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using Status = EExperimentRecoveryState;
class SRecoveryBackdrop final : public SBox
{
public:
    TWeakObjectPtr<UExperimentRecoveryCoordinator> Owner;

    bool IsCurrent(const UExperimentRecoveryCoordinator* Active,uint64 Generation) const
    {
        if (!Active || Active!=Owner.Get() || !Generation || Generation!=PaintedGeneration ||
            Active->GetCoverGeneration()!=Generation || !PaintedFrame || GFrameCounter>PaintedFrame+1) return false;
        const auto* World=Active->GetWorld();
        auto* Client=World ? World->GetGameViewport() : nullptr;
        return Client && Client->Viewport && Client->Viewport==PaintedViewport &&
            Client->GetWindow().Get()==PaintedWindow && Client->Viewport->GetSizeXY()==PaintedSize;
    }

    virtual int32 OnPaint(const FPaintArgs& Args,const FGeometry& Geometry,const FSlateRect& Clip,
        FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle& Style,bool bEnabled) const override
    {
        PaintedGeneration=0;
        const auto* Active=Owner.Get();
        const uint64 Generation=Active ? Active->GetCoverGeneration() : 0;
        if (Generation)
        {
            FSlateDrawElement::MakeBox(Elements,Layer++,Geometry.ToPaintGeometry(),
                FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")),ESlateDrawEffect::None,FLinearColor::Black);
            const auto* World=Active->GetWorld();
            auto* Client=World ? World->GetGameViewport() : nullptr;
            if (Client && Client->Viewport && bEnabled && Style.GetColorAndOpacityTint().A>=1.f &&
                Client->GetWindow() && Client->GetWindow().Get()==Elements.GetRenderWindow())
            {
                const auto Bounds=Geometry.GetRenderBoundingRect();
                const auto Size=Client->Viewport->GetSizeXY();
                if (Size.X>0 && Size.Y>0 && FMath::Abs(Bounds.Right-Bounds.Left-Size.X)<=1.f &&
                    FMath::Abs(Bounds.Bottom-Bounds.Top-Size.Y)<=1.f && Bounds.Left>=Clip.Left-.5f &&
                    Bounds.Top>=Clip.Top-.5f && Bounds.Right<=Clip.Right+.5f && Bounds.Bottom<=Clip.Bottom+.5f)
                {
                    PaintedGeneration=Generation;
                    PaintedFrame=GFrameCounter;
                    PaintedWindow=Elements.GetRenderWindow();
                    PaintedViewport=Client->Viewport;
                    PaintedSize=Size;
                }
            }
        }
        return SBox::OnPaint(Args,Geometry,Clip,Elements,Layer,Style,bEnabled);
    }
private:
    mutable uint64 PaintedGeneration{}, PaintedFrame{};
    mutable const FViewport* PaintedViewport{};
    mutable const SWindow* PaintedWindow{};
    mutable FIntPoint PaintedSize{};
};

bool UExperimentRecoveryWidget::HasCurrentCover(const UExperimentRecoveryCoordinator* Active,uint64 Generation) const
{
    return Coordinator==Active && IsInViewport() && IsVisible() && GetRenderOpacity()>=1.f &&
        Backdrop && Backdrop->IsCurrent(Active,Generation);
}

void UExperimentRecoveryWidget::Bind(UExperimentRecoveryCoordinator* Owner)
{
    if (Backdrop) Backdrop->Owner=Owner;
    Coordinator = Owner; Choose = {}; RefreshRuns = {}; Runs.Reset(); bConfirmEnd = false; bRunOpenFailed = false; RebuildRunList();
}
void UExperimentRecoveryWidget::ShowRunSelection(TArray<FCheckpointRunEntry> Inventory,TFunction<bool(uint64)> Select,FRefreshRuns Refresh)
{
    if (Backdrop) Backdrop->Owner.Reset();
    Coordinator = nullptr; Choose = MoveTemp(Select); RefreshRuns=MoveTemp(Refresh);
    Runs = MoveTemp(Inventory); bConfirmEnd = false; bRunOpenFailed = false;
    RebuildRunList();
}
void UExperimentRecoveryWidget::RebuildRunList()
{
    if (!RunList) return;
    RunList->ClearChildren();
    FirstChoice.Reset();
    if (!Choose) return;
    for (const auto& Entry : Runs)
    {
        const bool Verified = Entry.History == ECheckpointHistory::Verified;
        const TCHAR* Label = Verified ? (Entry.bTerminal ? TEXT("查看已结束轮次") : TEXT("继续轮次")) :
            (Entry.History == ECheckpointHistory::Empty ? TEXT("尚无存档") : TEXT("存档暂不可用"));
        auto Button=SNew(SButton).IsEnabled(Verified).Text(FText::FromString(FString::Printf(TEXT("%s  %llu"),Label,
            static_cast<unsigned long long>(Entry.Run)))).OnClicked_UObject(this,&UExperimentRecoveryWidget::SelectRun,Entry.Run);
        RunList->AddSlot().AutoHeight().Padding(0,3)[Button];
        if (Verified && !FirstChoice) FirstChoice=Button;
    }
    auto NewRun=SNew(SButton).Text(FText::FromString(TEXT("开始新的一轮"))).OnClicked_UObject(this,&UExperimentRecoveryWidget::SelectRun,uint64(0));
    RunList->AddSlot().AutoHeight().Padding(0,3)[NewRun];
    if (!FirstChoice) FirstChoice=NewRun;
    if (RefreshRuns)
        RunList->AddSlot().AutoHeight().Padding(0,3)[SNew(SButton).Text(FText::FromString(TEXT("重新检查存档")))
            .OnClicked_UObject(this,&UExperimentRecoveryWidget::RefreshSelection)];
}
FReply UExperimentRecoveryWidget::RefreshSelection()
{
    if (!Choose || !RefreshRuns) return FReply::Unhandled();
    TArray<FCheckpointRunEntry> Updated;
    bRunOpenFailed=!RefreshRuns(Updated);
    if (!bRunOpenFailed) Runs=MoveTemp(Updated);
    else Runs.Reset();
    RebuildRunList();
    return FirstChoice ? FReply::Handled().SetUserFocus(FirstChoice.ToSharedRef(),EFocusCause::Navigation) : FReply::Handled();
}
FReply UExperimentRecoveryWidget::SelectRun(uint64 Run)
{
    if (Choose)
    {
        const auto Select = Choose;
        if (Select(Run)) { Choose = {}; RebuildRunList(); }
        else ReportRunOpenFailure();
    }
    return FReply::Handled();
}
void UExperimentRecoveryWidget::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    Backdrop.Reset();
    RunList.Reset();
    FirstChoice.Reset(); ContinueButton.Reset(); ExportButton.Reset(); NextButton.Reset();
}
FReply UExperimentRecoveryWidget::NativeOnFocusReceived(const FGeometry& Geometry,const FFocusEvent& Event)
{
    TSharedPtr<SButton> Target;
    if (Choose) Target=FirstChoice;
    else if (RecoverVisibility()==EVisibility::Visible) Target=ContinueButton;
    else if (ExportVisibility()==EVisibility::Visible) Target=ExportButton;
    else if (NextRunVisibility()==EVisibility::Visible) Target=NextButton;
    return Target ? FReply::Handled().SetUserFocus(Target.ToSharedRef(),Event.GetCause()) :
        Super::NativeOnFocusReceived(Geometry,Event);
}
FText UExperimentRecoveryWidget::StatusText() const
{
    if (bRunOpenFailed) return FText::FromString(TEXT("无法打开存档目录或此轮存档。请检查存储位置，关闭占用此轮的游戏，然后重试。"));
    if (Choose) return FText::FromString(TEXT("选择轮次"));
    if (!Coordinator) return {};
    switch (Coordinator->GetState())
    {
    case Status::AwaitingContinue: return FText::FromString(TEXT("检测到未结束的一轮。继续将读取最近的存档。"));
    case Status::Capture:
    case Status::Commit: return FText::FromString(TEXT("正在保存当前进度"));
    case Status::Restore:
    case Status::Activate: return FText::FromString(TEXT("正在恢复世界和控制"));
    case Status::Export: return FText::FromString(TEXT("正在导出本轮结果"));
    case Status::Terminal: return FText::FromString(TEXT("本轮结果已保存并导出"));
    case Status::RecoveryPaused:
    case Status::ExportPaused: return FText::FromString(Coordinator->GetLastDiagnostic());
    default: return {};
    }
}
EVisibility UExperimentRecoveryWidget::PanelVisibility() const
{
    return Choose || (Coordinator && Coordinator->GetState() != Status::Detached && Coordinator->GetState() != Status::Idle)
        ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
}
EVisibility UExperimentRecoveryWidget::RecoverVisibility() const
{
    return Coordinator && (Coordinator->GetState()==Status::AwaitingContinue || Coordinator->GetState()==Status::RecoveryPaused)
        ? EVisibility::Visible : EVisibility::Collapsed;
}
EVisibility UExperimentRecoveryWidget::ExportVisibility() const
{
    return Coordinator && Coordinator->GetState()==Status::ExportPaused ? EVisibility::Visible : EVisibility::Collapsed;
}
EVisibility UExperimentRecoveryWidget::NextRunVisibility() const
{
    return Coordinator && Coordinator->CanBeginNewRun() ? EVisibility::Visible : EVisibility::Collapsed;
}
FReply UExperimentRecoveryWidget::ContinueRun()
{
    bConfirmEnd = false;
    if (Coordinator) Coordinator->RequestRecovery();
    return FReply::Handled();
}
EVisibility UExperimentRecoveryWidget::EndVisibility() const
{
    return Coordinator && Coordinator->GetState()==Status::RecoveryPaused ? EVisibility::Visible : EVisibility::Collapsed;
}
FText UExperimentRecoveryWidget::EndLabel() const
{
    return FText::FromString(bConfirmEnd ? TEXT("确认以技术中止结束本轮") : TEXT("结束故障轮次"));
}
FReply UExperimentRecoveryWidget::EndRun()
{
    if (!Coordinator || Coordinator->GetState()!=Status::RecoveryPaused)
    {
        bConfirmEnd = false;
        return FReply::Unhandled();
    }
    if (!bConfirmEnd) bConfirmEnd = true;
    else { bConfirmEnd = false; Coordinator->RequestTechnicalEnd(); }
    return FReply::Handled();
}
FReply UExperimentRecoveryWidget::RetryExport() { if (Coordinator) Coordinator->RetryExport(); return FReply::Handled(); }
FReply UExperimentRecoveryWidget::StartNextRun() { if (Coordinator) Coordinator->RequestNewRun(); return FReply::Handled(); }
TSharedRef<SWidget> UExperimentRecoveryWidget::RebuildWidget()
{
    SetIsFocusable(true);
    SAssignNew(RunList,SVerticalBox);
    RebuildRunList();
    ForceVolatile(true);
    SAssignNew(Backdrop,SRecoveryBackdrop).HAlign(HAlign_Center).VAlign(VAlign_Center)
        .Visibility_UObject(this,&UExperimentRecoveryWidget::PanelVisibility)
        [SNew(SBorder).Padding(16)
        [SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0,4)
            [SNew(STextBlock).AutoWrapText(true).Text_UObject(this,&UExperimentRecoveryWidget::StatusText)]
        + SVerticalBox::Slot().AutoHeight()[SNew(SBox).MaxDesiredHeight(350)
            [SNew(SScrollBox) + SScrollBox::Slot()[RunList.ToSharedRef()]]]
        + SVerticalBox::Slot().AutoHeight().Padding(0,4)
            [SAssignNew(ContinueButton,SButton).Text(FText::FromString(TEXT("继续或重试恢复")))
                .Visibility_UObject(this,&UExperimentRecoveryWidget::RecoverVisibility)
                .OnClicked_UObject(this,&UExperimentRecoveryWidget::ContinueRun)]
        + SVerticalBox::Slot().AutoHeight().Padding(0,4)
            [SAssignNew(ExportButton,SButton).Text(FText::FromString(TEXT("重试导出")))
                .Visibility_UObject(this,&UExperimentRecoveryWidget::ExportVisibility)
                .OnClicked_UObject(this,&UExperimentRecoveryWidget::RetryExport)]
        + SVerticalBox::Slot().AutoHeight().Padding(0,4)
            [SAssignNew(NextButton,SButton).Text(FText::FromString(TEXT("开始新的一轮")))
                .Visibility_UObject(this,&UExperimentRecoveryWidget::NextRunVisibility)
                .OnClicked_UObject(this,&UExperimentRecoveryWidget::StartNextRun)]
        + SVerticalBox::Slot().AutoHeight().Padding(0,4)
            [SNew(SButton).Text_UObject(this,&UExperimentRecoveryWidget::EndLabel)
                .Visibility_UObject(this,&UExperimentRecoveryWidget::EndVisibility)
                .OnClicked_UObject(this,&UExperimentRecoveryWidget::EndRun)]]];
    Backdrop->Owner=Coordinator.Get();
    return Backdrop.ToSharedRef();
}
