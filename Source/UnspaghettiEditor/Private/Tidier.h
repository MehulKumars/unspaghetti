// Applies a layout: one undo step, checked, and taken back when anything but positions changed.
#pragma once

#include "CoreMinimal.h"
#include "UnspaghettiLibrary.h"

namespace UnspaghettiEd
{
FUnspaghettiReport Tidy(UEdGraph* Graph, const TSet<UEdGraphNode*>* Only = nullptr);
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
