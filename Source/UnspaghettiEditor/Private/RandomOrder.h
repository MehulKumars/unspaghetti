// The compiler works out independent values in an order that a new comment box can change (docs/LIMITS.md). That does not matter, except for random
// numbers: when a step reads two of them, they could change places.
#pragma once

#include "CoreMinimal.h"

class UEdGraph;

namespace UnspaghettiEd
{
/** Whether a new box in this graph could make two random numbers change places, here or in a graph that is compiled together with it. */
bool BoxCouldSwapRandomNumbers(const UEdGraph* Graph);
}
