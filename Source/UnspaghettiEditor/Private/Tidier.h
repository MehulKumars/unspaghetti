// Applies a layout: one undo step, checked, and taken back when anything but positions changed.
#pragma once

#include "CoreMinimal.h"
#include "UnspaghettiLibrary.h"

namespace UnspaghettiEd
{
FUnspaghettiReport Tidy(UEdGraph* Graph, const TSet<UEdGraphNode*>* Only = nullptr);
/** The events that these nodes belong to. They keep their place, and what would be in their way makes room.
 *  Working: somebody is editing right now, so it has to be quick. No score, and nothing at all when an event is bigger than allowed. */
struct FWhileWorking { int32 Largest = 300; bool bSave = true; };
FUnspaghettiReport TidyEvents(UEdGraph* Graph, const TSet<UEdGraphNode*>& Nodes, const FWhileWorking* Working = nullptr);
TArray<FUnspaghettiReport> TidyAll(UBlueprint* Blueprint);
FUnspaghettiReport Check(UEdGraph* Graph);
/** Reroute points for the positions the nodes have now, or none any more. */
FUnspaghettiReport SetPoints(UEdGraph* Graph, bool bIn);
TArray<UEdGraph*> GraphsOf(UBlueprint* Blueprint);

/** Layouts from before a tidy, one small file each in Saved/Unspaghetti. */
bool SaveLayout(const UEdGraph* Graph);
bool RestoreLayout(UEdGraph* Graph);
bool HasOldLayout(const UEdGraph* Graph);
}
