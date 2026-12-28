// Draws wires on lanes that keep clear of the nodes. Nothing is written into the graph: the lanes are worked out in the
// background from the positions the graph has right now, so they work on every Blueprint and follow a node that is dragged.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphUtilities.h"

namespace UnspaghettiEd
{
struct FLane
{
	TArray<FVector2f> Line;      // from pin to pin in graph units, corners already rounded
	FBox2f Bounds = FBox2f(ForceInit);
};

struct FGraphLanes
{
	TMap<TPair<const UEdGraphPin*, const UEdGraphPin*>, FLane> Lanes;      // the pins are names only, never followed
	uint64 Key = 0;              // state of the graph the lanes belong to
	uint64 Wanted = 0;
	double WantedSince = 0, LastSeen = 0;
	bool bRunning = false;
};

class FLaneKeeper
{
public:
	static FLaneKeeper& Get();
	/** Lanes of a graph as far as they are ready. Asking keeps them up to date. */
	TSharedPtr<const FGraphLanes> Find(UEdGraph* Graph);
	void Forget();
	/** Works out the lanes at once instead of in the background. */
	void Now(UEdGraph* Graph);
	void Stop();

private:
	bool Tick(float);
	void Launch(UEdGraph* Graph, const TSharedPtr<FGraphLanes>& Lanes);
	TMap<TWeakObjectPtr<UEdGraph>, TSharedPtr<FGraphLanes>> Graphs;
	FTSTicker::FDelegateHandle Ticker;
	uint32 Revision = 1;
};

struct FWireFactory : public FGraphPanelPinConnectionFactory
{
	virtual FConnectionDrawingPolicy* CreateConnectionPolicy(const UEdGraphSchema* Schema, int32 BackLayer, int32 FrontLayer, float Zoom, const FSlateRect& Clip, FSlateWindowElementList& Elements, UEdGraph* Graph) const override;
	/** The last graph this was allowed to draw. For the tests. */
	static TWeakObjectPtr<UEdGraph> LastDrawn;
};
}
