#include "ReroutePoints.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "GraphKinds.h"
#include "GraphReader.h"
#include "K2Node_Knot.h"
#include "Kismet2/BlueprintEditorUtils.h"

namespace UnspaghettiEd
{
namespace
{
constexpr uint32 MarkA = 0x554E5350, MarkB = 0x504F494E, MarkD = 0x47455454;     // "UNSP", "POIN", "GETT"
constexpr int32 HalfWidth = 21, HalfHeight = 12;                                 // SGraphNodeKnot.cpp: a reroute node is 42 x 24, its pins lie in the middle

void Follow(const UEdGraphPin* Pin, TArray<UEdGraphPin*>& Ends, TSet<const UEdGraphNode*>& Seen)
{
	for (UEdGraphPin* To : Pin->LinkedTo)
	{
		const UEdGraphNode* Node = To ? To->GetOwningNodeUnchecked() : nullptr; if (!Node) continue;
		if (!IsOurPoint(Node)) { Ends.AddUnique(To); continue; }
		bool bSeen = false; Seen.Add(Node, &bSeen); if (!bSeen) for (const UEdGraphPin* Next : Node->Pins) if (Next && Next->Direction == Pin->Direction) Follow(Next, Ends, Seen);
	}
}

bool Collect(const UEdGraphPin* From, const UEdGraphPin* At, std::vector<unspaghetti::Point>& Way, int32 Depth)
{
	if (Depth > 500) return false;
	for (const UEdGraphPin* Back : At->LinkedTo)
	{
		if (Back == From) return true;
		const UEdGraphNode* Node = Back ? Back->GetOwningNodeUnchecked() : nullptr; if (!IsOurPoint(Node)) continue;
		for (const UEdGraphPin* Next : Node->Pins) if (Next && Next->Direction == EGPD_Input && Collect(From, Next, Way, Depth + 1)) { Way.push_back(unspaghetti::Point{double(Node->NodePosX + HalfWidth), double(Node->NodePosY + HalfHeight)}); return true; }
	}
	return false;
}

/** Some nodes look at the very next node instead of the type of the connection: delegates, and pins that have no type yet. Their wires stay as they are. */
bool MayTakePoint(const UEdGraphPin* Pin)
{
	const FName& Type = Pin->PinType.PinCategory; return Type != UEdGraphSchema_K2::PC_Wildcard && Type != UEdGraphSchema_K2::PC_Delegate && Type != UEdGraphSchema_K2::PC_MCDelegate && !Pin->bOrphanedPin && !Pin->bNotConnectable;
}
}

bool IsOurPoint(const UEdGraphNode* Node) { return Node && Node->NodeGuid.A == MarkA && Node->NodeGuid.B == MarkB && Node->NodeGuid.D == MarkD && Node->NodeComment.IsEmpty() && Node->IsA<UK2Node_Knot>(); }
bool HasOurPoints(const UEdGraph* Graph) { return Graph && Graph->Nodes.ContainsByPredicate([](const UEdGraphNode* Node) { return IsOurPoint(Node); }); }

TArray<UEdGraphPin*> Links(const UEdGraphPin* Pin) { TArray<UEdGraphPin*> Ends; TSet<const UEdGraphNode*> Seen; Follow(Pin, Ends, Seen); return Ends; }

std::vector<unspaghetti::Point> PointsBetween(const UEdGraphPin* From, const UEdGraphPin* To) { std::vector<unspaghetti::Point> Way; if (!To->LinkedTo.Contains(From)) Collect(From, To, Way, 0); return Way; }

void TakePointsOut(UEdGraph* Graph)
{
	TArray<UEdGraphNode*> Points; for (UEdGraphNode* Node : Graph->Nodes) if (IsOurPoint(Node)) Points.Add(Node);
	if (!Points.Num()) return;
	Record(Graph);
	for (UEdGraphNode* Node : TArray<UEdGraphNode*>(Graph->Nodes))
	{
		if (!Node || IsOurPoint(Node)) continue;
		for (UEdGraphPin* Pin : Node->Pins) if (Pin && Pin->Direction == EGPD_Output && Pin->LinkedTo.ContainsByPredicate([](const UEdGraphPin* To) { return To && IsOurPoint(To->GetOwningNodeUnchecked()); })) for (UEdGraphPin* To : Links(Pin)) Pin->MakeLinkTo(To);
	}
	for (UEdGraphNode* Node : Points) { Node->Modify(); for (UEdGraphPin* Pin : Node->Pins) if (Pin) Pin->BreakAllPinLinks(); }
	for (UEdGraphNode* Node : Points) Graph->RemoveNode(Node);
}

void OnlyPossible(const FGraphCopy& C, std::vector<unspaghetti::Route>& Lanes)
{
	for (size_t I = Lanes.size(); I-- > 0;) { const unspaghetti::Wire& W = C.Core.wires[Lanes[I].wire]; if (!MayTakePoint(C.Pins[W.from]) || !MayTakePoint(C.Pins[W.to])) Lanes.erase(Lanes.begin() + I); }
}

int32 PutPointsIn(UEdGraph* Graph, const FGraphCopy& C, const unspaghetti::Graph& Placed, const std::vector<unspaghetti::Route>& Lanes)
{
	const unspaghetti::Knots K = unspaghetti::knots(Placed, Lanes); TArray<UK2Node_Knot*> Made; if (K.points.empty()) return 0;
	Record(Graph);
	for (const unspaghetti::Knot& P : K.points)
	{
		FGraphNodeCreator<UK2Node_Knot> Maker(*Graph); UK2Node_Knot* Point = Maker.CreateNode(false); Point->NodePosX = FMath::RoundToInt32(P.at.x) - HalfWidth; Point->NodePosY = FMath::RoundToInt32(P.at.y) - HalfHeight; Maker.Finalize();
		Point->NodeGuid = FGuid(MarkA, MarkB, FGuid::NewGuid().C, MarkD);
		// With the type set beforehand the node has nothing to pass on, so no other node is told to rebuild itself.
		UEdGraphPin* From = P.before < 0 ? C.Pins[P.pin] : Made[P.before]->GetOutputPin(); Point->GetInputPin()->PinType = From->PinType; Point->GetOutputPin()->PinType = From->PinType;
		if (P.before >= 0) From->MakeLinkTo(Point->GetInputPin());
		Made.Add(Point);
	}
	for (int32 I = 0; I < int32(K.last.size()); ++I)
	{
		if (K.last[I] < 0) continue;
		UEdGraphPin *From = C.Pins[Placed.wires[I].from], *To = C.Pins[Placed.wires[I].to]; From->BreakLinkTo(To); Made[K.last[I]]->GetOutputPin()->MakeLinkTo(To);
	}
	// Last, because an execution pin has room for one connection only.
	for (int32 I = 0; I < Made.Num(); ++I) if (K.points[I].before < 0) C.Pins[K.points[I].pin]->MakeLinkTo(Made[I]->GetInputPin());
	// The compiler takes reroute nodes out again and closes each gap with the last node of its list. At the end of that list a gap moves nothing that has an order.
	// It turns the list of a graph round, except that of a function, so there the end is the start (CompileOrder.h).
	const UBlueprint* Blueprint = FBlueprintEditorUtils::FindBlueprintForGraph(Graph);
	if (!Blueprint || !Blueprint->FunctionGraphs.Contains(Graph)) { Graph->Nodes.RemoveAll([](const UEdGraphNode* Node) { return IsOurPoint(Node); }); for (int32 I = 0; I < Made.Num(); ++I) Graph->Nodes.Insert(Made[I], I); }
	return Made.Num();
}
}
