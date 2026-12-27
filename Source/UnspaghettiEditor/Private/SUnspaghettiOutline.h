// A list of everything that happens in the open graph. Click an entry to go there.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

class UBlueprint;
class UEdGraph;
class UEdGraphNode;

struct FOutlineEntry
{
	FString Title;
	int32 Level = 0;
	int32 Steps = 0;
	FLinearColor Colour = FLinearColor::White;
	TWeakObjectPtr<UEdGraphNode> Node;
};

class SUnspaghettiOutline : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SUnspaghettiOutline) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);

private:
	EActiveTimerReturnType Refresh(double, float);
	void Rebuild();
	void Go(TSharedPtr<FOutlineEntry> Entry, ESelectInfo::Type How);
	TSharedRef<ITableRow> Row(TSharedPtr<FOutlineEntry> Entry, const TSharedRef<STableViewBase>& Table);

	TArray<TSharedPtr<FOutlineEntry>> All, Shown;
	TSharedPtr<SListView<TSharedPtr<FOutlineEntry>>> List;
	TWeakObjectPtr<UEdGraph> Graph;
	uint32 State = 0;
	FString Filter;
	FText Heading;
};
