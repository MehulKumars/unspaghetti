// Unreal graph -> layout engine and back.
#pragma once

#include "CoreMinimal.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Misc/EngineVersionComparison.h"
#include "Unspaghetti/Core.h"

class UBlueprint;
class UEdGraphNode_Comment;
class UUnspaghettiSettings;

namespace UnspaghettiEd
{
/** Blueprints, animation graphs, materials, Niagara scripts, Sound Cues and MetaSounds. Not the graphs in which positions carry a meaning (behaviour trees), nor those that store them in a way of their own (PCG, Control Rig). */
bool Supports(const UEdGraph* Graph);

unspaghetti::Options ToOptions(const UUnspaghettiSettings& Settings);

/** Size of a node and the height of its pins, taken from the real widget. */
struct FNodeSize
{
	float Width = 0, Height = 0;
	float Above = 0;                          // comment bubble on top of the node
	TArray<TPair<FGuid, float>> Pins;         // middle of every pin that is shown
	uint32 Key = 0;                           // what the size depends on
	bool bEstimated = false;
};

/** Measured sizes. Building a widget costs about a millisecond, so every node is measured once and again only after it changed. */
class FNodeSizes
{
public:
	static FNodeSizes& Get();
	const FNodeSize& Find(UEdGraphNode* Node);
	bool IsKnown(UEdGraphNode* Node) const;
	void Forget();

private:
	TMap<TWeakObjectPtr<UEdGraphNode>, FNodeSize> Known;
};

bool IsReroute(const UEdGraphNode* Node);

/** A graph in the terms of the layout engine. Reroute points that this plugin has put in are left out. Nodes[i] and Pins[i] belong to Core.nodes[i] and Core.pins[i]. */
struct FGraphCopy
{
	unspaghetti::Graph Core;
	TArray<UEdGraphNode*> Nodes;
	TArray<UEdGraphPin*> Pins;
	TArray<float> Above;
	std::vector<unspaghetti::Route> Points;      // the reroute points that this plugin has put in, wire by wire
};
FGraphCopy Copy(UEdGraph* Graph, const TSet<UEdGraphNode*>* Only = nullptr, bool bTitles = true);

/** Comment boxes made by Unspaghetti carry a mark in their Guid. The mark holds a hash of the text: once a person edits the
 *  text the box is theirs, and so is a copy of it. */
/** The copy as plain text, the format that Tests/GraphFile.h reads. Without names it says nothing about the project. */
FString ToText(const FGraphCopy& Copy, bool bNames);

bool IsOurBox(const UEdGraphNode* Node);
void MarkAsOurs(UEdGraphNode_Comment* Box);
}
