// What differs between a Blueprint and the other graphs of Unreal: where positions are stored, what an output is, who draws the wires.
#pragma once

#include "CoreMinimal.h"
#include "Misc/EngineVersionComparison.h"

class UEdGraph;
class UEdGraphNode;

namespace UnspaghettiEd
{
#if UE_VERSION_OLDER_THAN(5, 6, 0)
using FWirePoint = FVector2D;       // Slate went from double to float vectors in 5.6
#else
using FWirePoint = FVector2f;
#endif

enum class EGraphKind : uint8 { None, Blueprint, Animation, Material, Niagara, Sound, MetaSound };

EGraphKind KindOf(const UEdGraph* Graph);

/** The plugin can draw the wires of this graph on lanes. Niagara, Sound Cues and MetaSounds draw theirs themselves. */
bool DrawsLanes(const UEdGraph* Graph);

/** Everything in front of this node counts as used: the result of a material, an animation pose, a sound. */
bool IsOutput(const UEdGraphNode* Node);

/** The object that holds the values of a node outside of the graph: a material expression, a sound node. Or nothing. */
UObject* DataOf(const UEdGraphNode* Node);

/** Why positions cannot be stored right now, or nothing. A MetaSound needs its open editor for that. */
FString CannotStore(const UEdGraph* Graph);

/** A material and a MetaSound keep their own copy of every position. Call it after a node was moved, inside the same transaction. */
void StorePosition(UEdGraphNode* Node);

/** The document of a MetaSound as text, without what only says how its graph looks. Empty for every other graph. */
FString SoundOf(const UEdGraph* Graph);

/** Records the graph for the undo step that is open. Nodes made by scripts and AI tools often lack the mark that lets Unreal undo
 *  what happens to them, and would stay behind on Ctrl+Z. They get it here, as Unreal gives it to every node that a person places. */
void Record(UEdGraph* Graph);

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
