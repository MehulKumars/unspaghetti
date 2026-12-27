// Tidying while somebody works. Off unless it is switched on in the options.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "EditorUndoClient.h"

class UEdGraph;
class UEdGraphNode;

namespace UnspaghettiEd
{
/** Looks at the connections of the graph that was clicked last, a few times a second. After a new one, and a moment of rest, the event it
 *  belongs to is tidied. Wires that go, moved nodes and undo set nothing off. */
class FKeepTidy : public FEditorUndoClient
{
public:
	static FKeepTidy& Get();
	void Start();
	void Stop();
	virtual void PostUndo(bool) override { Renew(); }
	virtual void PostRedo(bool) override { Renew(); }

private:
	/** How many wires run from one node to another. The addresses are only compared, never followed. */
	typedef TMap<TPair<const UEdGraphNode*, const UEdGraphNode*>, int32> FLinks;
	static FLinks LinksOf(const UEdGraph* Graph, TSet<TWeakObjectPtr<UEdGraphNode>>* New = nullptr, const FLinks* Before = nullptr);
	static bool IsBusy();
	void Renew();
	bool Look(float);
	void TidyNow(UEdGraph* Of);

	TWeakObjectPtr<UEdGraph> Graph;
	FLinks Known;
	TSet<TWeakObjectPtr<UEdGraphNode>> Fresh;      // both ends of the new wires
	double Since = 0;
	TSet<TWeakObjectPtr<UEdGraph>> Saved;          // the layout from before the first of these tidies is kept, not one per wire
	TMap<TWeakObjectPtr<UEdGraph>, int32> Slow;
	TSet<TWeakObjectPtr<UEdGraph>> Refused;
	FTSTicker::FDelegateHandle Ticker;
	bool bUndo = false;
};
}
