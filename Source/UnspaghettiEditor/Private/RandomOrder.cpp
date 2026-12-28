#include "RandomOrder.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Composite.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_Tunnel.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "LogicCheck.h"

namespace UnspaghettiEd
{
namespace
{
class FRandomNumbers
{
public:
	/** A step of this graph reads two random numbers of which neither needs the other. */
	bool TwoAtOnce(const UEdGraph* Graph)
	{
		for (const UEdGraphNode* Node : Graph->Nodes)
		{
			// Values are worked out right before the step that reads them, or handed out of a macro.
			if (!Node || (!HasExec(Node) && !Node->IsA<UK2Node_Tunnel>())) continue;
			TSet<const UEdGraphNode*> Behind; Collect(Node, Behind); TArray<const UEdGraphNode*> Random; for (const UEdGraphNode* B : Behind) if (IsRandom(B)) Random.Add(B);
			for (int32 I = 0; I < Random.Num(); ++I) for (int32 K = I + 1; K < Random.Num(); ++K) if (!Needs(Random[I], Random[K]) && !Needs(Random[K], Random[I])) return true;
		}
		return false;
	}

private:
	static bool HasExec(const UEdGraphNode* Node) { return Node->Pins.ContainsByPredicate([](const UEdGraphPin* P) { return P && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec; }); }
	static const UEdGraph* Inside(const UEdGraphNode* Node) { if (const UK2Node_MacroInstance* M = Cast<UK2Node_MacroInstance>(Node)) return M->GetMacroGraph(); const UK2Node_Composite* C = Cast<UK2Node_Composite>(Node); return C ? C->BoundGraph.Get() : nullptr; }

	/** All value nodes that are worked out for this one. What comes out of another step is known by then, unless that step is a collapsed graph or a macro. */
	static void Collect(const UEdGraphNode* Node, TSet<const UEdGraphNode*>& All)
	{
		TArray<const UEdGraphNode*> Todo = {Node};
		while (Todo.Num())
		{
			const UEdGraphNode* N = Todo.Pop();
			for (const UEdGraphPin* P : N->Pins) if (P && P->Direction == EGPD_Input && P->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec) for (const UEdGraphPin* To : P->LinkedTo)
			{
				const UEdGraphNode* From = To ? To->GetOwningNodeUnchecked() : nullptr; if (!From || All.Contains(From)) continue;
				const bool bStep = HasExec(From); if (bStep && !Inside(From)) continue;
				All.Add(From); if (!bStep) Todo.Add(From);
			}
		}
	}
	static bool Needs(const UEdGraphNode* Node, const UEdGraphNode* Other) { TSet<const UEdGraphNode*> Behind; Collect(Node, Behind); return Behind.Contains(Other); }

	bool IsRandom(const UEdGraphNode* Node)
	{
		if (const bool* Found = Known.Find(Node)) return *Found;
		Known.Add(Node, false); bool bRandom = false;
		if (const UK2Node_CallFunction* Call = Cast<UK2Node_CallFunction>(Node)) bRandom = Call->IsNodePure() && GivesRandomNumbers(Call->GetTargetFunction());
		else if (const UEdGraph* Graph = Inside(Node)) bRandom = Graph->Nodes.ContainsByPredicate([this](const UEdGraphNode* N) { return N && IsRandom(N); });
		return Known.Add(Node, bRandom);
	}

	TMap<const UEdGraphNode*, bool> Known;
};

/** The graph itself with everything collapsed inside of it. */
void WithInner(const UEdGraph* Graph, TArray<const UEdGraph*>& All) { if (!Graph || All.Contains(Graph)) return; All.Add(Graph); for (const UEdGraph* G : Graph->SubGraphs) WithInner(G, All); }
}

bool BoxCouldSwapRandomNumbers(const UEdGraph* Graph)
{
	const UBlueprint* Blueprint = Graph ? FBlueprintEditorUtils::FindBlueprintForGraph(Graph) : nullptr; if (!Blueprint) return false;
	const UEdGraph* Top = Graph; while (const UEdGraph* Outer = Top->GetTypedOuter<UEdGraph>()) Top = Outer;
	// All event graphs are compiled as one, a function by itself, and a macro wherever it is used.
	TArray<const UEdGraph*> Together; WithInner(Top, Together); for (const UEdGraph* G : Blueprint->MacroGraphs) WithInner(G, Together);
	if (!Blueprint->FunctionGraphs.Contains(Top)) for (const UEdGraph* G : Blueprint->UbergraphPages) WithInner(G, Together);
	if (Blueprint->MacroGraphs.Contains(Top)) for (const UEdGraph* G : Blueprint->FunctionGraphs) WithInner(G, Together);
	FRandomNumbers Numbers; return Together.ContainsByPredicate([&Numbers](const UEdGraph* G) { return Numbers.TwoAtOnce(G); });
}
}
