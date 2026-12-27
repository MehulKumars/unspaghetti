// What differs between a Blueprint and the other graphs of Unreal: where positions are stored, what an output is, who draws the wires.
#pragma once

#include "CoreMinimal.h"

class UEdGraph;
class UEdGraphNode;

namespace UnspaghettiEd
{
enum class EGraphKind : uint8 { None, Blueprint, Animation, Material, Niagara, Sound };

EGraphKind KindOf(const UEdGraph* Graph);

/** The plugin can draw the wires of this graph on lanes. Niagara and Sound Cues draw theirs themselves. */
bool DrawsLanes(const UEdGraph* Graph);

/** Everything in front of this node counts as used: the result of a material, an animation pose, a sound. */
bool IsOutput(const UEdGraphNode* Node);

/** The object that holds the values of a node outside of the graph: a material expression, a sound node. Or nothing. */
UObject* DataOf(const UEdGraphNode* Node);

/** A material keeps its own copy of every position. Call it after a node was moved, inside the same transaction. */
void StorePosition(UEdGraphNode* Node);

/** Names that stay the same when an editor builds its graph anew. */
FString StableName(const UEdGraphNode* Node);
FString StableName(const UEdGraph* Graph);

/** The graph that a person clicked into last, whatever editor it is in. */
class FLastGraph
{
public:
	static FLastGraph& Get();
	void Start();
	void Stop();
	UEdGraph* Find() const { return Graph.Get(); }

private:
	TWeakObjectPtr<UEdGraph> Graph;
	FDelegateHandle Handle;
};
}
