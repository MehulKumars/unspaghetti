// Lanes as real reroute nodes, for people who open the Blueprint without this plugin.
// Unreal takes reroute nodes out when it compiles, so they are connections, not logic. Everything else in this plugin
// (reading, layout, logic check) sees straight through the ones it has put in itself.
#pragma once

#include "CoreMinimal.h"
#include "Unspaghetti/Core.h"

class UEdGraph;
class UEdGraphNode;
class UEdGraphPin;

namespace UnspaghettiEd
{
struct FGraphCopy;

/** A reroute node that this plugin has put in. Once a person writes a comment on it or copies it, it is theirs. */
bool IsOurPoint(const UEdGraphNode* Node);
bool HasOurPoints(const UEdGraph* Graph);

/** The pins at the other end of a pin, through our points. */
TArray<UEdGraphPin*> Links(const UEdGraphPin* Pin);

/** Our points on the way from an output to an input, in the units of the graph. */
std::vector<unspaghetti::Point> PointsBetween(const UEdGraphPin* From, const UEdGraphPin* To);

/** Connects everything directly again and removes our points. */
void TakePointsOut(UEdGraph* Graph);

/** Leaves out the lanes of wires that cannot take a reroute node. */
void OnlyPossible(const FGraphCopy& C, std::vector<unspaghetti::Route>& Lanes);

/** Adds the points of these lanes. Placed is C.Core with the positions the nodes have now. Returns how many. */
int32 PutPointsIn(UEdGraph* Graph, const FGraphCopy& C, const unspaghetti::Graph& Placed, const std::vector<unspaghetti::Route>& Lanes);
}
