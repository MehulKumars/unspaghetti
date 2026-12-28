#include "CompileOrder.h"

#include "Algo/Reverse.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Composite.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_Knot.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_Timeline.h"
#include "K2Node_Tunnel.h"
#include "GraphReader.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "LogicCheck.h"

DEFINE_LOG_CATEGORY_STATIC(LogUnspaghettiOrder, Log, All);

namespace UnspaghettiEd
{
namespace
{
bool IsExec(const UEdGraphPin* P) { return P && P->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec; }
bool HasExec(const UEdGraphNode* Node) { return Node->Pins.ContainsByPredicate([](const UEdGraphPin* P) { return IsExec(P); }); }
bool HasInput(const UEdGraphNode* Node) { return Node->Pins.ContainsByPredicate([](const UEdGraphPin* P) { return P && P->Direction == EGPD_Input; }); }

/** The graph behind a macro or a collapsed node. */
const UEdGraph* Inside(const UEdGraphNode* Node) { if (const UK2Node_MacroInstance* M = Cast<UK2Node_MacroInstance>(Node)) return M->GetMacroGraph(); const UK2Node_Composite* C = Cast<UK2Node_Composite>(Node); return C ? C->BoundGraph.Get() : nullptr; }

/** An event for a key, a button or an action. They are bound in the order of the list. Unreal calls them in that order when several answer the same key, when
 *  several actions of Enhanced Input come in the same frame, and for axes. Two different keys are always handled in the order in which they were pressed. */
bool IsInputEvent(const UEdGraphNode* Node) { return Node && Node->GetClass()->GetName().Contains(TEXT("Input")) && HasExec(Node) && !Node->Pins.ContainsByPredicate([](const UEdGraphPin* P) { return IsExec(P) && P->Direction == EGPD_Input; }); }

/** The list of nodes as the compiler builds it. */
class FNodeList
{
public:
	explicit FNodeList(const UEdGraph* InGraph) : Graph(InGraph)
	{
		const UBlueprint* Blueprint = FBlueprintEditorUtils::FindBlueprintForGraph(Graph); const UEdGraph* Top = Graph; while (const UEdGraph* Outer = Top->GetTypedOuter<UEdGraph>()) Top = Outer;
		if (!Blueprint) return;
		if (Blueprint->FunctionGraphs.Contains(Top)) All = Flat(Top);
		else
		{
			for (const UEdGraph* Page : Blueprint->UbergraphPages) if (Page) { TArray<FItem> Nodes = Flat(Page); Algo::Reverse(Nodes); All.Append(Nodes); }       // moved to the big graph one by one, the last one first
			TSet<FName> Known; for (const FItem& I : All) if (const UK2Node_Event* E = Cast<UK2Node_Event>(I.Node)) Known.Add(E->EventReference.GetMemberName());
			for (const FBPInterfaceDescription& Interface : Blueprint->ImplementedInterfaces) for (TFieldIterator<UFunction> It(Interface.Interface, EFieldIteratorFlags::IncludeSuper); It; ++It)
				if (UEdGraphSchema_K2::FunctionCanBePlacedAsEvent(*It) && UEdGraphSchema_K2::CanKismetOverrideFunction(*It) && !Known.Contains(It->GetFName()) && !Interface.Graphs.ContainsByPredicate([&It](const UEdGraph* G) { return G && G->GetFName() == It->GetFName(); })) All.Emplace();
			All.Emplace();      // the entry of the event graph
		}
		for (int32 I = 0; I < All.Num() && All.Num() < 100000; ++I) if (const UK2Node_MacroInstance* Macro = Cast<UK2Node_MacroInstance>(All[I].Node)) if (const UEdGraph* G = Macro->GetMacroGraph()) { TArray<FItem> Nodes = Flat(G, true); All.Append(Nodes); }
		Judge(); for (int32 I = 0; I < All.Num(); ++I) All[I].Id = I;
	}

	/** What is left of the list, when this many boxes stand at one of the slots. Id -> which node. */
	TArray<int32> Left(int32 Slot, int32 Count) const
	{
		TArray<FItem> L; L.Reserve(All.Num() + Count); for (const FItem& I : All) if (I.Slot == INDEX_NONE) L.Add(I); else if (I.Slot == Slot) for (int32 B = 0; B < Count; ++B) { FItem Box; Box.Out = Isolated; L.Add(Box); }
		for (const uint8 Turn : {NeverRuns, Isolated, NotUsed}) for (int32 I = 0; I < L.Num(); ++I) if (L[I].Out == Turn) { L[I] = L.Last(); L.Pop(); --I; }
		TArray<int32> Ids; Ids.Reserve(L.Num()); for (const FItem& I : L) Ids.Add(I.Id); return Ids;
	}
	TArray<int32> Inputs(const TArray<int32>& Ids) const { return Ids.FilterByPredicate([this](int32 Id) { return Id != INDEX_NONE && All[Id].bInput; }); }

private:
	enum : uint8 { Stays, NeverRuns, Isolated, NotUsed };       // in the order in which the compiler takes them out
	struct FItem { const UEdGraphNode* Node = nullptr; int32 Id = INDEX_NONE, Slot = INDEX_NONE; uint8 Out = Stays; bool bInput = false; };

	/** The nodes of a graph and of everything that is collapsed in it. In the graph in question there is a slot before every node and one at the end. */
	TArray<FItem> Flat(const UEdGraph* Of, bool bReversed = false) const
	{
		TArray<FItem> L; int32 Slot = 0; auto AddSlot = [&] { if (Of == Graph) { FItem I; I.Slot = Slot++; L.Add(I); } };
		for (const UEdGraphNode* Node : Of->Nodes) if (Of != Graph || !IsOurBox(Node)) { AddSlot(); FItem I; I.Node = Node; L.Add(I); }
		AddSlot(); if (bReversed) Algo::Reverse(L);
		for (const UEdGraph* Child : Of->SubGraphs) { const UEdGraphNode* Owner = Child ? Cast<UEdGraphNode>(Child->GetOuter()) : nullptr; if (Child && (!Owner || Owner->ShouldMergeChildGraphs()) && Child->GetSchema()->IsA<UEdGraphSchema_K2>()) L.Append(Flat(Child, true)); }
		return L;
	}

	/** What the compiler takes out, and in which of its three turns. */
	void Judge()
	{
		TSet<const UEdGraphNode*> Runs, Read, Linked; TArray<const UEdGraphNode*> Roots, Todo;
		for (const FItem& I : All)
		{
			const UK2Node* N = Cast<UK2Node>(I.Node); if (!N || Runs.Contains(N)) continue;
			if (N->IsA<UK2Node_Event>() || N->IsA<UK2Node_FunctionEntry>() || N->IsA<UK2Node_Timeline>() || N->IsNodeRootSet() || (!N->IsNodePure() && !HasInput(N) && !N->IsA<UK2Node_Tunnel>())) { Runs.Add(N); Roots.Add(N); }
		}
		auto Tunnel = [](const UEdGraph* G, bool bEntry) { const UEdGraphNode* Found = nullptr; for (const UEdGraphNode* N : G->Nodes) if (N && N->GetClass() == UK2Node_Tunnel::StaticClass() && CastChecked<UK2Node_Tunnel>(N)->bCanHaveOutputs == bEntry) Found = N; return Found; };
		auto Add = [&Todo](TSet<const UEdGraphNode*>& Set, const UEdGraphNode* N) { if (N && !Set.Contains(N)) { Set.Add(N); Todo.Add(N); } };
		Todo = Roots; while (Todo.Num())
		{
			const UEdGraphNode* N = Todo.Pop(); for (const UEdGraphPin* P : N->Pins) if (IsExec(P) && P->Direction == EGPD_Output) for (const UEdGraphPin* To : P->LinkedTo) if (To) Add(Runs, To->GetOwningNodeUnchecked());
			if (const UEdGraph* G = Inside(N)) Add(Runs, Tunnel(G, true));
		}
		for (const UEdGraphNode* N : Runs) { Read.Add(N); Linked.Add(N); } Todo = Runs.Array(); while (Todo.Num())
		{
			const UEdGraphNode* N = Todo.Pop(); for (const UEdGraphPin* P : N->Pins) if (P && !IsExec(P) && P->Direction == EGPD_Input) for (const UEdGraphPin* To : P->LinkedTo) if (To) Add(Read, To->GetOwningNodeUnchecked());
			if (const UEdGraph* G = Inside(N)) Add(Read, Tunnel(G, false));
		}
		auto Goes = [&Runs](const UEdGraphNode* N) { const UK2Node* K = Cast<UK2Node>(N); return K && !K->IsNodePure() && HasExec(K) && !Runs.Contains(K); };
		Todo = Runs.Array(); while (Todo.Num())
		{
			const UEdGraphNode* N = Todo.Pop(); for (const UEdGraphPin* P : N->Pins) if (P) for (const UEdGraphPin* To : P->LinkedTo) if (To && !Goes(To->GetOwningNodeUnchecked())) Add(Linked, To->GetOwningNodeUnchecked());
			if (const UEdGraph* G = Inside(N)) { Add(Linked, Tunnel(G, true)); Add(Linked, Tunnel(G, false)); }
		}
		for (FItem& I : All)
		{
			const UK2Node* N = Cast<UK2Node>(I.Node); if (!I.Node) continue; I.bInput = IsInputEvent(I.Node);
			if (!N) I.Out = Isolated;
			else if (N->IsA<UK2Node_Tunnel>() && N->ShouldMergeChildGraphs()) I.Out = HasInput(N) ? NeverRuns : Stays;      // nothing is connected to it any more once its inside is there
			else if (!N->IsNodePure()) I.Out = Runs.Contains(N) ? Stays : HasExec(N) ? NeverRuns : Linked.Contains(N) ? Stays : Isolated;
			else if (!Linked.Contains(N)) I.Out = Isolated;
			else if (!Read.Contains(N) && !N->IsA<UK2Node_Knot>()) I.Out = NotUsed;
		}
	}

	const UEdGraph* Graph;
	TArray<FItem> All;
};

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

FBoxPlace PlaceForBoxes(const UEdGraph* Graph, int32 Count)
{
	FBoxPlace Best; if (!Graph || Count <= 0) return Best;
	const FNodeList List(Graph); const TArray<int32> Without = List.Left(INDEX_NONE, 0), Inputs = List.Inputs(Without); int32 Slots = 1; for (const UEdGraphNode* N : Graph->Nodes) Slots += !IsOurBox(N);
	// Every place can be tried: that takes a few milliseconds. The likely ones first: the end of a function, and the start of an event graph, because its nodes are turned round.
	const UBlueprint* Blueprint = FBlueprintEditorUtils::FindBlueprintForGraph(Graph); const bool bFromEnd = Blueprint && Blueprint->FunctionGraphs.Contains(Graph); int32 Fewest = MAX_int32; const int32 Step = FMath::Max(1, int32(int64(Slots) * (Without.Num() + Count) / 8000000));
	for (int32 Turn = 0; Turn < Slots && Fewest; Turn += Step)
	{
		const int32 Slot = bFromEnd ? Slots - 1 - Turn : Turn; const TArray<int32> With = List.Left(Slot, Count); int32 Moved = FMath::Abs(With.Num() - Without.Num()); for (int32 I = 0; I < FMath::Min(With.Num(), Without.Num()); ++I) Moved += With[I] != Without[I];
		const bool bInputs = !Moved || Inputs.Num() < 2 || List.Inputs(With) == Inputs; const int32 Cost = Moved + (bInputs ? 0 : 1 << 24); if (Cost < Fewest) { Fewest = Cost; Best.At = Slot; Best.bSame = !Moved; Best.bInputsSame = bInputs; }
	}
	UE_LOG(LogUnspaghettiOrder, Verbose, TEXT("%s: %d boxes at %d of %d, %d of %d nodes in another place, %d input events%s"), *Graph->GetPathName(), Count, Best.At, Slots - 1, Best.bInputsSame ? Fewest : Fewest - (1 << 24), Without.Num(), Inputs.Num(), Best.bInputsSame ? TEXT("") : TEXT(" in another order")); return Best;
}

bool PointsMoveInputs(const UEdGraph* Graph)
{
	const UBlueprint* Blueprint = Graph ? FBlueprintEditorUtils::FindBlueprintForGraph(Graph) : nullptr; if (!Blueprint) return false;
	// Everything that ends up in the one list of the event graphs: collapsed graphs too, and macros that are used there.
	TArray<const UEdGraph*> Together; for (const UEdGraph* G : Blueprint->UbergraphPages) WithInner(G, Together);
	for (int32 I = 0; I < Together.Num(); ++I) for (const UEdGraphNode* N : TArray<UEdGraphNode*>(Together[I]->Nodes)) if (const UK2Node_MacroInstance* Macro = Cast<UK2Node_MacroInstance>(N)) WithInner(Macro->GetMacroGraph(), Together);
	if (!Together.Contains(Graph)) return false;
	int32 Bound = 0; for (const UEdGraph* G : Together) for (const UEdGraphNode* N : G->Nodes) if (IsInputEvent(N)) for (const UEdGraphPin* P : N->Pins) Bound += IsExec(P) && P->LinkedTo.Num() > 0;      // pressed and released are two events
	return Bound > 1;
}

bool ReadsTwoRandomNumbers(const UEdGraph* Graph)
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
