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
	FString Sound;             // a MetaSound keeps nodes, values and connections in a document of its own
	/** bThroughPoints: reroute points of this plugin are left out and the connections are followed through them. Then the order in which
	 *  one output lists its connections does not count, because points that are shared change it. */
	static FLogicPrint Take(const UEdGraph* Graph, bool bThroughPoints = false);
	/** Empty when both are the same, otherwise the first difference in words. */
	FString Compare(const FLogicPrint& Other) const;
};

/** Bytecode of a compiled Blueprint as text. */
FString Disassemble(UBlueprint* Blueprint);
}
