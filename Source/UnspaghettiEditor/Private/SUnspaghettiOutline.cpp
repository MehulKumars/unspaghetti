#include "SUnspaghettiOutline.h"

#include "EdGraphNode_Comment.h"
#include "GraphEditor.h"
#include "GraphReader.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "ReroutePoints.h"
#include "Styling/AppStyle.h"
#include "UnspaghettiEditorModule.h"
#include "UnspaghettiSettings.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "Unspaghetti"

void SUnspaghettiOutline::Construct(const FArguments& Args)
{
	Heading = LOCTEXT("NoGraph", "Click into a Blueprint graph.");
	ChildSlot
	[
		SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder")).Padding(6)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(2, 2, 2, 6)[SNew(STextBlock).Text_Lambda([this] { return Heading; }).AutoWrapText(true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SSearchBox).HintText(LOCTEXT("Search", "Search events and steps")).OnTextChanged_Lambda([this](const FText& T) { Filter = T.ToString(); Rebuild(); })]
			+ SVerticalBox::Slot().FillHeight(1)[SAssignNew(List, SListView<TSharedPtr<FOutlineEntry>>).ListItemsSource(&Shown).SelectionMode(ESelectionMode::Single).OnGenerateRow(this, &SUnspaghettiOutline::Row).OnSelectionChanged(this, &SUnspaghettiOutline::Go)]
		]
	];
	RegisterActiveTimer(0.5f, FWidgetActiveTimerDelegate::CreateSP(this, &SUnspaghettiOutline::Refresh));
}

EActiveTimerReturnType SUnspaghettiOutline::Refresh(double, float)
{
	UEdGraph* Now = UnspaghettiEd::FocusedGraph(); if (!Now) return EActiveTimerReturnType::Continue;      // keep the last graph while this panel has the focus
	uint32 S = GetTypeHash(Now->Nodes.Num()); for (const UEdGraphNode* N : Now->Nodes) if (N) S = HashCombine(S, HashCombine(GetTypeHash(N->Pins.Num()), GetTypeHash(N->NodeComment))); for (const UEdGraphNode* N : Now->Nodes) if (N) for (const UEdGraphPin* P : N->Pins) S = HashCombine(S, GetTypeHash(P->LinkedTo.Num()));
	if (Now == Graph.Get() && S == State) return EActiveTimerReturnType::Continue;
	Graph = Now; State = S; All.Reset();
	if (UnspaghettiEd::Supports(Now))
	{
		// The same reading of the graph that a tidy uses, without moving anything.
		const UUnspaghettiSettings& Set = *GetDefault<UUnspaghettiSettings>(); const UnspaghettiEd::FGraphCopy C = UnspaghettiEd::Copy(Now); unspaghetti::Options O = UnspaghettiEd::ToOptions(Set); O.wires = unspaghetti::Wires::Leave; O.eventBoxes = O.sectionBoxes = O.neverRunsBox = true; O.columns = 1; O.keepComments = false;
		const unspaghetti::Result R = unspaghetti::tidy(C.Core, O); TArray<int32> Order; for (int32 I = 0; I < int32(R.boxes.size()); ++I) Order.Add(I);
		Order.StableSort([&R](int32 A, int32 B) { return R.boxes[A].r.y0 < R.boxes[B].r.y0; });
		for (int32 I : Order)
		{
			const unspaghetti::Box& B = R.boxes[I]; const TSharedRef<FOutlineEntry> E = MakeShared<FOutlineEntry>(); E->Title = UTF8_TO_TCHAR(B.title.c_str()); E->Level = B.kind == 6 ? FMath::Max(1, B.level - 1) : 0; int32 First = -1;
			for (int32 K = 0; K < C.Nodes.Num(); ++K) { const unspaghetti::Node& N = C.Core.nodes[K]; if (N.comment || R.pos[K].x < B.r.x0 || R.pos[K].y < B.r.y0 || R.pos[K].x + N.w > B.r.x1 || R.pos[K].y + N.h > B.r.y1) continue; ++E->Steps; if (First < 0 || R.pos[K].x < R.pos[First].x) First = K; }
			if (B.kind != 6 && B.head >= 0) First = B.head;
			if (First >= 0) E->Node = C.Nodes[First];
			E->Colour = B.kind == 0 ? Set.StartColour : B.kind == 1 ? Set.EveryFrameColour : B.kind == 2 ? Set.InputColour : B.kind == 3 ? Set.EventColour : B.kind == 4 ? Set.CustomEventColour : B.kind == 5 ? Set.NeverRunsColour : Set.StepColour; All.Add(E);
		}
	}
	int32 Count = 0; for (const UEdGraphNode* N : Now->Nodes) Count += N && !N->IsA<UEdGraphNode_Comment>() && !UnspaghettiEd::IsOurPoint(N);      // as in the message after a tidy
	Heading = FText::Format(LOCTEXT("Heading", "{0}: {1} nodes, {2} events and sections"), FText::FromString(Now->GetName()), Count, All.Num()); Rebuild(); return EActiveTimerReturnType::Continue;
}

void SUnspaghettiOutline::Rebuild() { Shown.Reset(); for (const TSharedPtr<FOutlineEntry>& E : All) if (Filter.IsEmpty() || E->Title.Contains(Filter)) Shown.Add(E); if (List.IsValid()) List->RequestListRefresh(); }

void SUnspaghettiOutline::Go(TSharedPtr<FOutlineEntry> Entry, ESelectInfo::Type How)
{
	if (!Entry.IsValid() || How == ESelectInfo::Direct) return;
	if (const UEdGraphNode* Node = Entry->Node.Get()) FKismetEditorUtilities::BringKismetToFocusAttentionOnObject(Node);
	List->ClearSelection();
}

TSharedRef<ITableRow> SUnspaghettiOutline::Row(TSharedPtr<FOutlineEntry> Entry, const TSharedRef<STableViewBase>& Table)
{
	return SNew(STableRow<TSharedPtr<FOutlineEntry>>, Table).Padding(FMargin(2 + 16 * Entry->Level, 3, 2, 3))
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(8).HeightOverride(16)[SNew(SImage).Image(FAppStyle::GetBrush("WhiteBrush")).ColorAndOpacity(Entry->Colour * 1.8f)]]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Entry->Title)).ToolTipText(FText::FromString(Entry->Title)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 4, 0)[SNew(STextBlock).Text(FText::AsNumber(Entry->Steps)).ColorAndOpacity(FSlateColor::UseSubduedForeground())]
	];
}

#undef LOCTEXT_NAMESPACE
