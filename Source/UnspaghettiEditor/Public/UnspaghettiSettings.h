// Editor Preferences > Plugins > Unspaghetti. Stored per user, never in the project's own files.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UnspaghettiSettings.generated.h"

UENUM(BlueprintType)
enum class EUnspaghettiLanes : uint8
{
	/** The editor's own curves. */
	Off,
	/** Curves that bend round the nodes. */
	Curved,
	/** Level and upright lines with round corners. */
	Straight,
	/** Real reroute nodes, put in by every tidy. People without this plugin see them too. The only choice that adds nodes to a Blueprint. */
	Points UMETA(DisplayName = "Reroute points")
};

UCLASS(config = EditorPerProjectUserSettings, meta = (DisplayName = "Unspaghetti"))
class UNSPAGHETTIEDITOR_API UUnspaghettiSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetContainerName() const override { return TEXT("Editor"); }
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/** Free space between one step and the next, in graph units. */
	UPROPERTY(config, EditAnywhere, Category = "Spacing", meta = (ClampMin = 32, ClampMax = 400))
	int32 GapBetweenSteps = 76;

	/** Free space between a branch and what stands above it. */
	UPROPERTY(config, EditAnywhere, Category = "Spacing", meta = (ClampMin = 24, ClampMax = 400))
	int32 GapBetweenBranches = 56;

	/** A row longer than this continues on the next line. 0 = never. */
	UPROPERTY(config, EditAnywhere, Category = "Spacing", meta = (ClampMin = 0, ClampMax = 60000))
	int32 LongestRow = 6400;

	/** Columns of events. 0 = as many as fit a screen best. */
	UPROPERTY(config, EditAnywhere, Category = "Spacing", meta = (ClampMin = 0, ClampMax = 12))
	int32 Columns = 0;

	/** Every node lands on this grid. 1 = no grid. */
	UPROPERTY(config, EditAnywhere, Category = "Spacing", meta = (ClampMin = 1, ClampMax = 64))
	int32 Grid = 16;

	/** A titled box round every event: "On start", "Every frame", "Player input"... */
	UPROPERTY(config, EditAnywhere, Category = "Boxes")
	bool bEventBoxes = true;

	/** A titled box round every output of a Sequence, a Switch, a Timeline, an input event, or a node that reports back later such as Play Montage. */
	UPROPERTY(config, EditAnywhere, Category = "Boxes")
	bool bStepBoxes = true;

	/** How deep step boxes may be nested. */
	UPROPERTY(config, EditAnywhere, Category = "Boxes", meta = (ClampMin = 1, ClampMax = 6, EditCondition = "bStepBoxes"))
	int32 StepBoxDepth = 2;

	/** Outputs with fewer nodes than this get no box. */
	UPROPERTY(config, EditAnywhere, Category = "Boxes", meta = (ClampMin = 1, ClampMax = 50, EditCondition = "bStepBoxes"))
	int32 SmallestStepBox = 4;

	/** Everything that no event reaches goes into one red box at the end. */
	UPROPERTY(config, EditAnywhere, Category = "Boxes")
	bool bNeverRunsBox = true;

	/** Your own comment boxes are fitted round their nodes again. Their text is never changed. */
	UPROPERTY(config, EditAnywhere, Category = "Boxes")
	bool bKeepMyComments = true;

	/** A comment box with this word in its text keeps everything inside exactly as it is. */
	UPROPERTY(config, EditAnywhere, Category = "Boxes")
	FString LockWord = TEXT("[Lock]");

	UPROPERTY(config, EditAnywhere, Category = "Boxes|Colours") FLinearColor StartColour = FLinearColor(0.10f, 0.31f, 0.11f);
	UPROPERTY(config, EditAnywhere, Category = "Boxes|Colours") FLinearColor EveryFrameColour = FLinearColor(0.55f, 0.23f, 0.03f);
	UPROPERTY(config, EditAnywhere, Category = "Boxes|Colours") FLinearColor InputColour = FLinearColor(0.07f, 0.22f, 0.49f);
	UPROPERTY(config, EditAnywhere, Category = "Boxes|Colours") FLinearColor EventColour = FLinearColor(0.23f, 0.16f, 0.44f);
	UPROPERTY(config, EditAnywhere, Category = "Boxes|Colours") FLinearColor CustomEventColour = FLinearColor(0.16f, 0.17f, 0.22f);
	UPROPERTY(config, EditAnywhere, Category = "Boxes|Colours") FLinearColor NeverRunsColour = FLinearColor(0.31f, 0.05f, 0.05f);
	UPROPERTY(config, EditAnywhere, Category = "Boxes|Colours") FLinearColor StepColour = FLinearColor(0.30f, 0.34f, 0.39f);

	/** Wires that would run behind nodes take a free lane instead. Curved and straight lanes are only drawn: nothing is added to the Blueprint. */
	UPROPERTY(config, EditAnywhere, Category = "Wires")
	EUnspaghettiLanes Lanes = EUnspaghettiLanes::Straight;

	/** Straight lanes for every wire, not only for the ones that would be hidden. */
	UPROPERTY(config, EditAnywhere, Category = "Wires", meta = (EditCondition = "Lanes == EUnspaghettiLanes::Straight"))
	bool bEveryWireStraight = false;

	/** Lanes in materials and animation graphs too, not only in Blueprints. Niagara, Sound Cues and MetaSounds draw their wires themselves. */
	UPROPERTY(config, EditAnywhere, Category = "Wires")
	bool bLanesInOtherGraphs = true;

	/** Distance between two lanes side by side. */
	UPROPERTY(config, EditAnywhere, Category = "Wires", meta = (ClampMin = 6, ClampMax = 40))
	int32 LaneGap = 14;

	UPROPERTY(config, EditAnywhere, Category = "Wires", meta = (ClampMin = 0, ClampMax = 40))
	int32 CornerRadius = 8;

	/** Select a node: its wires stand out, all others fade. */
	UPROPERTY(config, EditAnywhere, Category = "Wires")
	bool bFollowSelection = true;

	UPROPERTY(config, EditAnywhere, Category = "Wires", meta = (ClampMin = 0.05, ClampMax = 1.0, EditCondition = "bFollowSelection"))
	float FadedWires = 0.22f;

	/** After every new wire, the event it belongs to is tidied, and what would be in its way makes room. An undo step of its own. Blueprints only. */
	UPROPERTY(config, EditAnywhere, Category = "While you work")
	bool bTidyWhileIWork = false;

	/** Seconds without a new wire before the event is tidied. Never while a mouse button is down, a menu is open or you are typing. */
	UPROPERTY(config, EditAnywhere, Category = "While you work", meta = (ClampMin = 0.2, ClampMax = 30.0, EditCondition = "bTidyWhileIWork"))
	float RestBeforeTidy = 0.8f;

	/** Events with more nodes than this are left alone while you work. */
	UPROPERTY(config, EditAnywhere, Category = "While you work", meta = (ClampMin = 2, ClampMax = 5000, EditCondition = "bTidyWhileIWork"))
	int32 LargestEventWhileIWork = 300;

	/** A whole graph keeps its layout when a tidy would raise its score by fewer points than this, unless nodes lie on top of each other. 0 = always tidy. */
	UPROPERTY(config, EditAnywhere, Category = "Safety", meta = (ClampMin = 0, ClampMax = 100))
	int32 SmallestGain = 0;

	/** Compare every node, pin, value and connection before and after a tidy, and take the tidy back if anything differs. */
	UPROPERTY(config, EditAnywhere, Category = "Safety")
	bool bCheckLogic = true;

	/** No new boxes in a graph in which they would make two input events or two random numbers change places, and no reroute points where they could do that. Unreal's compiler closes the gap that such a node leaves with another one. */
	UPROPERTY(config, EditAnywhere, Category = "Safety")
	bool bKeepOrder = true;

	/** Keep the layout from before every tidy in Saved/Unspaghetti, so it can be put back days later. */
	UPROPERTY(config, EditAnywhere, Category = "Safety")
	bool bKeepOldLayouts = true;

	UPROPERTY(config, EditAnywhere, Category = "Safety", meta = (ClampMin = 1, ClampMax = 200, EditCondition = "bKeepOldLayouts"))
	int32 OldLayoutsPerGraph = 20;

	/** Lanes that are drawn, not put into the graph. */
	bool AreLanesDrawn() const { return Lanes == EUnspaghettiLanes::Curved || Lanes == EUnspaghettiLanes::Straight; }

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif
};
