// Everything the menu does, for editor Python and editor Blueprints.
//   import unreal
//   bp = unreal.load_asset("/Game/MyBlueprint")
//   for r in unreal.UnspaghettiLibrary.tidy_blueprint(bp): print(r.message)
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "UnspaghettiLibrary.generated.h"

class UBlueprint;
class UEdGraph;
class UEdGraphNode;

USTRUCT(BlueprintType)
struct FUnspaghettiReport
{
	GENERATED_BODY()

	/** The graph was changed and the logic check passed. False for a check without changes, and when a tidy was taken back. */
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") bool bTidied = false;
	/** The graph is empty, or neat enough already and keeps its layout, see the option Smallest Gain. */
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") bool bLeftAlone = false;
	/** Nodes, pins, values and connections are the same as before. */
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") bool bLogicSame = true;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") FString Graph;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") FString Message;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") int32 Nodes = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") int32 Wires = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") int32 ScoreBefore = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") int32 ScoreAfter = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") int32 OverlapsBefore = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") int32 OverlapsAfter = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") int32 HiddenWiresBefore = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") int32 HiddenWiresAfter = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") int32 CrossingsBefore = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") int32 CrossingsAfter = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") int32 NeverRuns = 0;
	/** Reroute nodes that were put in. */
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") int32 ReroutePoints = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Unspaghetti") float Seconds = 0;
};

UCLASS()
class UNSPAGHETTIEDITOR_API UUnspaghettiLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Tidies one graph. One undo step. Does not save and does not compile. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static FUnspaghettiReport TidyGraph(UEdGraph* Graph);
	/** Tidies only these nodes and leaves the others where they are. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static FUnspaghettiReport TidyNodes(UEdGraph* Graph, const TArray<UEdGraphNode*>& Nodes);
	/** Tidies the events that these nodes belong to. They keep their place, and what would be in their way makes room. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static FUnspaghettiReport TidyEvents(UEdGraph* Graph, const TArray<UEdGraphNode*>& Nodes);
	/** Tidies every event graph, function and macro of a Blueprint. One undo step. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static TArray<FUnspaghettiReport> TidyBlueprint(UBlueprint* Blueprint);
	/** What a tidy would do, without doing it. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static FUnspaghettiReport CheckGraph(UEdGraph* Graph);
	/** Leads wires that hide behind nodes round them with real reroute nodes. No other node moves. Later tidies renew them. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static FUnspaghettiReport AddReroutePoints(UEdGraph* Graph);
	/** Takes out the reroute nodes that this plugin has put in, and no others. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static FUnspaghettiReport RemoveReroutePoints(UEdGraph* Graph);
	/** Puts back the layout from before the last tidy that is still kept in Saved/Unspaghetti. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static bool RestoreLayout(UEdGraph* Graph);
	/** Draws the whole graph into an image file (.png or .jpg) without opening a window. Scale 1 = one pixel per unit, at most 8192 pixels wide or high. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static bool SavePicture(UEdGraph* Graph, const FString& File, float Scale = 1.0f);
	/** Writes sizes, positions and connections of a graph into a text file, for unspaghetti_tool or a bug report. Without names it says nothing about your project. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static bool ExportGraph(UEdGraph* Graph, const FString& File, bool bWithNames = false);
	/** The graphs of a Blueprint that can be tidied, nested ones included. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static TArray<UEdGraph*> GetGraphs(UBlueprint* Blueprint);
	/** The graph that was clicked last, in whatever editor. The graph of an open material or Niagara script can only be reached this way. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static UEdGraph* GetOpenGraph();
	/** Compiles the Blueprint and returns its bytecode as text. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static FString GetProgram(UBlueprint* Blueprint);
	/** Compiles the Blueprint and compares it with an earlier text of GetProgram by what runs after what. Says in what way it is the same, or starts with DIFFERENT and says where. NOT COMPARED: the Blueprint does not compile. */
	UFUNCTION(BlueprintCallable, Category = "Unspaghetti") static FString CompareProgram(UBlueprint* Blueprint, const FString& Before);
};
