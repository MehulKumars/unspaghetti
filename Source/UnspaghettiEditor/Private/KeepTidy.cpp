#include "KeepTidy.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "GraphKinds.h"
#include "ReroutePoints.h"
#include "Tidier.h"
#include "UnspaghettiEditorModule.h"
#include "UnspaghettiSettings.h"

namespace UnspaghettiEd
{
namespace
{
constexpr float Every = 0.2f;
constexpr float TooSlow = 0.4f;      // seconds. Longer than this and it is felt as a hitch
}

FKeepTidy& FKeepTidy::Get() { static FKeepTidy K; return K; }
void FKeepTidy::Start() { if (!Ticker.IsValid()) Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FKeepTidy::Look), Every); }
void FKeepTidy::Stop()
{
	if (Ticker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(Ticker); Ticker.Reset();
	if (bUndo && GEditor) GEditor->UnregisterForUndo(this); bUndo = false; Graph.Reset(); Known.Reset(); Fresh.Reset(); Saved.Reset(); Slow.Reset(); Refused.Reset();
}

FKeepTidy::FLinks FKeepTidy::LinksOf(const UEdGraph* Of, TSet<TWeakObjectPtr<UEdGraphNode>>* New, const FLinks* Before)
{
	FLinks All; if (!Of) return All;
	for (const UEdGraphNode* Node : Of->Nodes) if (Node && !IsOurPoint(Node)) for (const UEdGraphPin* Pin : Node->Pins) if (Pin && Pin->Direction == EGPD_Output && Pin->LinkedTo.Num()) for (const UEdGraphPin* To : Links(Pin))
	{
		UEdGraphNode* Next = To->GetOwningNodeUnchecked(); const TPair<const UEdGraphNode*, const UEdGraphNode*> Key(Node, Next); const int32 Count = ++All.FindOrAdd(Key);
		if (New && Before && Count > Before->FindRef(Key)) { New->Add(const_cast<UEdGraphNode*>(Node)); New->Add(Next); }
	}
	return All;
}

/** Somebody is in the middle of something: dragging, choosing from a menu, typing, playing. */
bool FKeepTidy::IsBusy()
{
	FSlateApplication& App = FSlateApplication::Get(); if (App.GetPressedMouseButtons().Num() || App.IsDragDropping() || App.AnyMenusVisible() || App.GetActiveModalWindow().IsValid() || GEditor->PlayWorld || GEditor->IsTransactionActive()) return true;
	const TSharedPtr<SWidget> Focus = App.GetKeyboardFocusedWidget(); return Focus.IsValid() && Focus->GetType().ToString().Contains(TEXT("EditableText"));
}

/** What is there now is nothing new. */
void FKeepTidy::Renew() { Known = LinksOf(Graph.Get()); Fresh.Reset(); }

bool FKeepTidy::Look(float)
{
	const UUnspaghettiSettings& S = *GetDefault<UUnspaghettiSettings>();
	if (!S.bTidyWhileIWork || !GEditor || !FSlateApplication::IsInitialized()) { Graph.Reset(); Known.Reset(); Fresh.Reset(); Slow.Reset(); Refused.Reset(); return true; }
	if (!bUndo) { GEditor->RegisterForUndo(this); bUndo = true; }
	UEdGraph* Now = FLastGraph::Get().Find(); if (Now && KindOf(Now) != EGraphKind::Blueprint) Now = nullptr;
	if (Now != Graph.Get()) { Graph = Now; Renew(); return true; }
	if (!Now || Refused.Contains(Now)) return true;

	const int32 Was = Fresh.Num(); TSet<TWeakObjectPtr<UEdGraphNode>> New; Known = LinksOf(Now, &New, &Known);
	if (New.Num()) { Fresh.Append(New); Since = FPlatformTime::Seconds(); return true; }
	if (Was && FPlatformTime::Seconds() - Since >= S.RestBeforeTidy && !IsBusy()) TidyNow(Now);
	return true;
}

void FKeepTidy::TidyNow(UEdGraph* Of)
{
	TSet<UEdGraphNode*> Nodes; for (const TWeakObjectPtr<UEdGraphNode>& Node : Fresh) if (Node.IsValid() && Node->GetGraph() == Of) Nodes.Add(Node.Get()); Fresh.Reset(); if (!Nodes.Num()) return;
	FWhileWorking Working; Working.Largest = GetDefault<UUnspaghettiSettings>()->LargestEventWhileIWork; Working.bSave = !Saved.Contains(Of);
	const FUnspaghettiReport R = TidyEvents(Of, Nodes, &Working); Renew(); if (R.bTidied) Saved.Add(Of);
	if (!R.bLogicSame) { Refused.Add(Of); Say(R.Message + TEXT(" This graph is not tidied any more while you work."), false, 12); return; }
	// The first time in a graph every node is measured, that does not count.
	if (R.bTidied && R.Seconds > TooSlow && ++Slow.FindOrAdd(Of) > 2) { Refused.Add(Of); Say(FString::Printf(TEXT("%s takes %.1f s, too long to tidy it while you work. Use \"Tidy this event\" here."), *R.Graph, R.Seconds), false, 12); }
}
}
