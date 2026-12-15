#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SMultiLineEditableTextBox;
class STextBlock;

class SPerfDashboard final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SPerfDashboard) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);

private:
    FReply OnAnalyzeTrace();
    FReply OnStartCapture();
    FReply OnStopCapture();
    FReply OnSetBaseline();
    FReply OnCompareBaseline();
    FReply OnExportReport();
    void RefreshSummary(const FString& OverrideStatus = FString());
    FString BuildSummaryText() const;

    TSharedPtr<STextBlock> StatusText;
    TSharedPtr<SMultiLineEditableTextBox> SummaryText;
    FString Status;
};
