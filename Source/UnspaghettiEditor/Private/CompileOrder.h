// Unreal's compiler puts the nodes of all event graphs into one list, takes out what is not needed, and closes every gap with the last node of the list.
// Comment boxes are such gaps. So a new box can change the order of the nodes behind it, and with it the order of independent values, of random numbers
// and of input events. Here the same steps are done with the list of nodes, to find a place at which new boxes change nothing (docs/LIMITS.md).
#pragma once

#include "CoreMinimal.h"

class UEdGraph;

namespace UnspaghettiEd
{
struct FBoxPlace
{
	int32 At = 0;                  // where in the list of nodes, the boxes of this plugin not counted
	bool bSame = true;             // the compiler ends up with the same list as without the boxes
	bool bInputsSame = true;       // at least the input events keep their order
};

/** The best place for this many boxes, all next to each other. The boxes that this plugin has drawn there before are taken as gone. */
FBoxPlace PlaceForBoxes(const UEdGraph* Graph, int32 Count);

/** Whether a step reads two random numbers, here or in a graph that is compiled together with it. They could change places when the list is not the same. */
bool ReadsTwoRandomNumbers(const UEdGraph* Graph);
}
