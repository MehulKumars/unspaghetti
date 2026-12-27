// Proof that a tidy only moved things.
#pragma once

#include "CoreMinimal.h"

class UBlueprint;
class UEdGraph;

namespace UnspaghettiEd
{
/** Everything in a graph that means something: nodes in their order, all their properties, pins, values, connections.
 *  Positions, sizes and comment boxes are left out. */
struct FLogicPrint
{
	TArray<FString> Nodes;     // one hash per node, in the order of the graph
	TArray<FString> Names;
	static FLogicPrint Take(const UEdGraph* Graph);
	/** Empty when both are the same, otherwise the first difference in words. */
	FString Compare(const FLogicPrint& Other) const;
};

/** Bytecode of a compiled Blueprint as text. */
FString Disassemble(UBlueprint* Blueprint);
}
