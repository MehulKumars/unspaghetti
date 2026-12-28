#include "Tidier.h"

#include "CompileOrder.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "GraphKinds.h"
#include "GraphReader.h"
#include "HAL/FileManager.h"
#include "K2Node_MathExpression.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "LogicCheck.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Picture.h"
#include "ReroutePoints.h"
#include "ScopedTransaction.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnspaghettiSettings.h"

#define LOCTEXT_NAMESPACE "Unspaghetti"

namespace UnspaghettiEd
{
namespace
{
FString Str(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

/** Windows stops at 260 characters for a whole path, and the names of collapsed graphs get long. So a long name is cut and gets a checksum. */
FString LayoutFolder(const UEdGraph* Graph)
{
	FString Path = StableName(Graph); for (TCHAR& C : Path) if (!FChar::IsAlnum(C) && C != TEXT('_')) C = TEXT('.');
	Path += TEXT('_');      // Windows drops a dot at the end of a folder name, and graph names may end with a space
	const FString All = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Unspaghetti"));
	if (Path.Len() > 72 && !IFileManager::Get().DirectoryExists(*(All / Path)))      // folders from before names were cut stay in use
	{
		const FTCHARToUTF8 Name(*StableName(Graph)); uint8 Sum[16]; FMD5 Hash; Hash.Update(reinterpret_cast<const uint8*>(Name.Get()), Name.Length()); Hash.Final(Sum);
		Path = BytesToHex(Sum, 8) + TEXT(".") + Path.Right(48);
	}
	return All / Path;
}
TArray<FString> OldLayouts(const UEdGraph* Graph) { TArray<FString> Files; IFileManager::Get().FindFiles(Files, *(LayoutFolder(Graph) / TEXT("*.json")), true, false); Files.Sort(); return Files; }

const FLinearColor& ColourOf(int32 Kind, const UUnspaghettiSettings& S)
{
	switch (Kind) { case 0: return S.StartColour; case 1: return S.EveryFrameColour; case 2: return S.InputColour; case 3: return S.EventColour; case 4: return S.CustomEventColour; case 5: return S.NeverRunsColour; default: return S.StepColour; }
}

void Fill(FUnspaghettiReport& R, const unspaghetti::Metrics& A, const unspaghetti::Metrics& B)
{
	R.Nodes = A.nodes; R.Wires = A.wires; R.ScoreBefore = A.score; R.ScoreAfter = B.score; R.OverlapsBefore = A.overlaps; R.OverlapsAfter = B.overlaps; R.HiddenWiresBefore = A.hidden; R.HiddenWiresAfter = B.hidden; R.CrossingsBefore = A.crossings; R.CrossingsAfter = B.crossings;
}

/** Why a graph cannot be tidied right now, or nothing. */
/** The inside of a Math Expression node. Unreal builds it from the formula, with new nodes every time. */
bool IsFormula(const UEdGraph* Graph) { return Graph && Graph->GetTypedOuter<UK2Node_MathExpression>() != nullptr; }

FString Obstacle(const UEdGraph* Graph)
{
	if (!Graph) return TEXT("There is no graph.");
	if (!Supports(Graph)) return TEXT("This kind of graph cannot be tidied. Blueprints, animation graphs, materials, Niagara scripts, Sound Cues and MetaSounds can.");
	if (IsFormula(Graph)) return TEXT("Unreal builds this graph from the formula of its Math Expression node and builds it anew by itself, so a layout would not last.");
	if (GEditor && GEditor->PlayWorld) return TEXT("Stop Play first.");
	if (!Graph->bEditable) return TEXT("This graph is read-only.");
	return CannotStore(Graph);
}

/** An event with everything that belongs to it: nothing outside is connected, so it may get its box. */
bool IsWholeEvent(const TSet<UEdGraphNode*>& Nodes, const FGraphCopy& C)
{
	bool bEvent = false; for (const unspaghetti::Node& N : C.Core.nodes) bEvent |= N.event;
	for (const UEdGraphNode* Node : Nodes) if (Node && !IsOurPoint(Node)) for (const UEdGraphPin* P : Node->Pins) for (const UEdGraphPin* To : Links(P)) if (!Nodes.Contains(To->GetOwningNodeUnchecked())) return false;
	return bEvent;
}

bool HasOthers(const UEdGraph* Graph, const TSet<UEdGraphNode*>& Nodes) { return Graph->Nodes.ContainsByPredicate([&Nodes](const UEdGraphNode* N) { return N && !N->IsA<UEdGraphNode_Comment>() && !IsOurPoint(N) && !Nodes.Contains(N); }); }

/** Boxes of an earlier tidy that hold nothing but these nodes belong to them: they are drawn anew, not a second time. */
TSet<UEdGraphNode*> WithOwnBoxes(const UEdGraph* Graph, const TSet<UEdGraphNode*>& Nodes)
{
	TSet<UEdGraphNode*> All(Nodes);
	for (UEdGraphNode* Box : Graph->Nodes)
	{
		if (!IsOurBox(Box) || Nodes.Contains(Box)) continue;
		int32 In = 0, Foreign = 0; for (const UEdGraphNode* N : Graph->Nodes) if (N && !N->IsA<UEdGraphNode_Comment>() && !IsOurPoint(N) && N->NodePosX >= Box->NodePosX && N->NodePosY >= Box->NodePosY && N->NodePosX < Box->NodePosX + Box->NodeWidth && N->NodePosY < Box->NodePosY + Box->NodeHeight) ++(Nodes.Contains(N) ? In : Foreign);
		if (In && !Foreign) All.Add(Box);
	}
	return All;
}

/** Where these nodes are in the copy. A comment box stands for what it holds, a reroute point of ours for the nodes at its ends. */
std::vector<int> IndicesOf(const FGraphCopy& C, const TSet<UEdGraphNode*>& Nodes)
{
	TSet<const UEdGraphNode*> Meant; for (const UEdGraphNode* Node : Nodes) if (Node) { if (!IsOurPoint(Node)) Meant.Add(Node); else for (const UEdGraphPin* P : Node->Pins) for (const UEdGraphPin* To : Links(P)) Meant.Add(To->GetOwningNodeUnchecked()); }
	std::vector<int> All;
	for (int32 I = 0; I < C.Nodes.Num(); ++I) if (Meant.Contains(C.Nodes[I]))
	{
		const unspaghetti::Node& B = C.Core.nodes[I]; if (!B.comment) { All.push_back(I); continue; }
		for (int32 K = 0; K < C.Nodes.Num(); ++K) { const unspaghetti::Node& N = C.Core.nodes[K]; if (!N.comment && N.x >= B.x && N.y >= B.y && N.x + N.w <= B.x + B.w && N.y + N.h <= B.y + B.h) All.push_back(K); }
	}
	return All;
}

/** Selected nodes that would land on others move down, as a whole, until they stand free. */
void StandFree(const UEdGraph* Graph, const FGraphCopy& C, unspaghetti::Result& R)
{
	const FGraphCopy All = Copy(const_cast<UEdGraph*>(Graph), nullptr, false); const TSet<UEdGraphNode*> Mine(C.Nodes); TArray<FBox2D> Others;
	for (int32 I = 0; I < All.Nodes.Num(); ++I) if (!All.Core.nodes[I].comment && !Mine.Contains(All.Nodes[I])) { const unspaghetti::Node& N = All.Core.nodes[I]; Others.Emplace(FVector2D(N.x - 16, N.y - 16), FVector2D(N.x + N.w + 16, N.y + N.h + 16)); }
	// Neighbouring boxes too, but not one that has always been round some of these nodes.
	TArray<FBox2D> Ours; for (const unspaghetti::Box& B : R.boxes) Ours.Emplace(FVector2D(B.r.x0, B.r.y0), FVector2D(B.r.x1, B.r.y1));
	for (int32 I = 0; I < C.Nodes.Num(); ++I) if (!C.Core.nodes[I].comment) { const unspaghetti::Node& N = C.Core.nodes[I]; Ours.Emplace(FVector2D(R.pos[I].x, R.pos[I].y), FVector2D(R.pos[I].x + N.w, R.pos[I].y + N.h)); }
	if (R.boxes.size()) for (int32 I = 0; I < All.Nodes.Num(); ++I)
	{
		const unspaghetti::Node& B = All.Core.nodes[I]; if (!B.comment || Mine.Contains(All.Nodes[I])) continue;
		bool bRound = false; for (const unspaghetti::Node& N : C.Core.nodes) bRound |= !N.comment && N.x >= B.x && N.y >= B.y && N.x + N.w <= B.x + B.w && N.y + N.h <= B.y + B.h;
		if (!bRound) Others.Emplace(FVector2D(B.x - 32, B.y - 32), FVector2D(B.x + B.w + 32, B.y + B.h + 32));
	}
	double Down = 0;
	for (int32 Turn = 0; Turn < 500; ++Turn)
	{
		double Need = 0;
		for (const FBox2D& M : Ours)
		{
			const FBox2D B(M.Min + FVector2D(0, Down), M.Max + FVector2D(0, Down)); for (const FBox2D& O : Others) if (B.Intersect(O)) Need = FMath::Max(Need, O.Max.Y - B.Min.Y);
		}
		if (Need <= 0) break;
		Down += FMath::CeilToDouble((Need + 1) / 16) * 16;
	}
	if (Down <= 0) return;
	for (unspaghetti::Point& P : R.pos) P.y += Down;
	for (unspaghetti::Box& B : R.boxes) { B.r.y0 += Down; B.r.y1 += Down; }
	for (unspaghetti::Route& W : R.routes) for (unspaghetti::Point& P : W.points) P.y += Down;
}

/** One node looks different. Older engines only know how to draw the whole graph anew. */
void Redraw(UEdGraph* Graph, const UEdGraphNode* Node)
{
#if UE_VERSION_OLDER_THAN(5, 5, 0)
	Graph->NotifyGraphChanged();
#else
	Graph->NotifyNodeChanged(Node);
#endif
}

int32 CountOurs(const UEdGraph* Graph) { int32 N = 0; for (const UEdGraphNode* Node : Graph->Nodes) N += IsOurBox(Node); return N; }

/** Puts our boxes at the place in the list of nodes where the compiler does not notice them. */
void HideFromCompiler(UEdGraph* Graph)
{
	TArray<UEdGraphNode*> Boxes; for (UEdGraphNode* Node : Graph->Nodes) if (IsOurBox(Node)) Boxes.Add(Node); if (!Boxes.Num()) return;
	int32 At = PlaceForBoxes(Graph, Boxes.Num()).At; Graph->Nodes.RemoveAll([](const UEdGraphNode* Node) { return IsOurBox(Node); }); for (UEdGraphNode* Box : Boxes) Graph->Nodes.Insert(Box, At++);
}

/** Moves the nodes and draws the boxes. What is in its place already is not touched. bPart: most of the graph stays as it is, so only what changed is drawn anew. */
bool Apply(UEdGraph* Graph, const FGraphCopy& C, const unspaghetti::Result& R, const UUnspaghettiSettings& S, bool bPart)
{
	bool bChanged = false, bCount = false; auto Touch = [Graph, &bChanged](UEdGraphNode* Node) { if (!bChanged) Record(Graph); bChanged = true; if (Node) Node->Modify(); };
	for (int32 I = 0; I < C.Nodes.Num(); ++I)
	{
		UEdGraphNode* Node = C.Nodes[I]; if (C.Core.nodes[I].comment) continue;
		const int32 X = FMath::RoundToInt32(R.pos[I].x), Y = FMath::RoundToInt32(R.pos[I].y + C.Above[I]); if (Node->NodePosX == X && Node->NodePosY == Y) continue;
		Touch(Node); Node->NodePosX = X; Node->NodePosY = Y; StorePosition(Node);
	}
	struct FPlace { int32 X, Y, W, H, Font; }; TArray<FPlace> Places; TArray<UEdGraphNode_Comment*> Stands; TSet<const UEdGraphNode*> Used;
	for (const unspaghetti::Box& B : R.boxes)
	{
		const FPlace& P = Places.Add_GetRef({FMath::FloorToInt32(B.r.x0), FMath::FloorToInt32(B.r.y0), FMath::CeilToInt32(B.r.w()), FMath::CeilToInt32(B.r.h()), FMath::Clamp(int32(B.font), 8, 200)}); UEdGraphNode_Comment* Box = B.comment >= 0 ? CastChecked<UEdGraphNode_Comment>(C.Nodes[B.comment]) : nullptr;
		if (!Box) for (int32 I = 0; I < C.Nodes.Num() && !Box; ++I) if (C.Core.nodes[I].ours && !Used.Contains(C.Nodes[I]))      // the same box as before
		{
			UEdGraphNode_Comment* Old = CastChecked<UEdGraphNode_Comment>(C.Nodes[I]); if (Old->NodePosX == P.X && Old->NodePosY == P.Y && Old->NodeWidth == P.W && Old->NodeHeight == P.H && Old->FontSize == P.Font && Old->CommentColor == ColourOf(B.kind, S) && Old->NodeComment == Str(B.title)) Box = Old;
		}
		Stands.Add(Box); if (Box) Used.Add(Box);
	}
	for (int32 I = 0; I < C.Nodes.Num(); ++I) if (C.Core.nodes[I].ours && !Used.Contains(C.Nodes[I])) { Touch(C.Nodes[I]); Graph->RemoveNode(C.Nodes[I]); bCount = true; }
	for (int32 I = 0; I < Places.Num(); ++I)
	{
		const unspaghetti::Box& B = R.boxes[I]; const FPlace& P = Places[I]; UEdGraphNode_Comment* Box = Stands[I]; const bool bNew = !Box;
		const int32 Depth = -1 - FMath::RoundToInt32(FMath::Sqrt(double(P.W) * P.H));      // big boxes lie under small ones
		if (bNew)
		{
			bCount = true; Touch(nullptr); FGraphNodeCreator<UEdGraphNode_Comment> Maker(*Graph); Box = Maker.CreateNode(false); Maker.Finalize();
			Box->NodeComment = Str(B.title); Box->CommentColor = ColourOf(B.kind, S); Box->bCommentBubbleVisible = false; Box->bCommentBubblePinned = false; MarkAsOurs(Box);
		}
		else if (Box->NodePosX == P.X && Box->NodePosY == P.Y && Box->NodeWidth == P.W && Box->NodeHeight == P.H && Box->FontSize == P.Font && (bPart || Box->CommentDepth == Depth)) continue;
		else Touch(Box);
		const bool bSize = !bNew && (Box->NodeWidth != P.W || Box->NodeHeight != P.H || Box->CommentDepth != Depth);
		Box->NodePosX = P.X; Box->NodePosY = P.Y; Box->NodeWidth = P.W; Box->NodeHeight = P.H; Box->FontSize = P.Font; Box->CommentDepth = Depth; StorePosition(Box);
		if (bPart && bSize && Graph->GetSchema()->IsA<UEdGraphSchema_K2>()) Redraw(Graph, Box);
	}
	if (bCount && KindOf(Graph) == EGraphKind::Blueprint) HideFromCompiler(Graph);
	if (bChanged && !bPart && Graph->GetSchema()->IsA<UEdGraphSchema_K2>()) Graph->NotifyGraphChanged();      // the other editors would compile; they read positions anew with every frame
	return bChanged;
}

/** A layout with boxes, or without any when boxes would change an order that matters. Says why there are none. */
template <typename TMake> const TCHAR* Solve(const UEdGraph* Graph, const FGraphCopy& C, const UUnspaghettiSettings& S, unspaghetti::Options& O, unspaghetti::Result& R, TMake Make)
{
	R = Make(O); if (!S.bKeepOrder || KindOf(Graph) != EGraphKind::Blueprint) return TEXT("");
	int32 Count = CountOurs(Graph); for (const unspaghetti::Node& N : C.Core.nodes) Count -= N.ours; for (const unspaghetti::Box& B : R.boxes) Count += B.comment < 0 || C.Core.nodes[B.comment].ours; if (!Count) return TEXT("");
	const FBoxPlace Place = PlaceForBoxes(Graph, Count); if (Place.bSame || (Place.bInputsSame && !ReadsTwoRandomNumbers(Graph))) return TEXT("");
	O.eventBoxes = O.sectionBoxes = O.neverRunsBox = false; R = Make(O); return Place.bInputsSame ? TEXT(" No new boxes: a step reads two random numbers, and a box could swap them.") : TEXT(" No new boxes: they would change the order in which input events are bound.");
}

/** Why this graph gets no points: they could change an order that matters. Null when it can have them. A graph that has points already keeps them. */
const TCHAR* NoPointsHere(const UEdGraph* Graph, const UUnspaghettiSettings& S)
{
	if (!S.bKeepOrder || KindOf(Graph) != EGraphKind::Blueprint || HasOurPoints(Graph)) return nullptr;
	if (PointsMoveInputs(Graph)) return TEXT(" No reroute points: they could change the order in which input events are bound.");
	return ReadsTwoRandomNumbers(Graph) ? TEXT(" No reroute points: a step reads two random numbers, and they could swap.") : nullptr;
}
const TCHAR* PointsNote(const UEdGraph* Graph, const UUnspaghettiSettings& S) { const TCHAR* Why = S.Lanes == EUnspaghettiLanes::Points ? NoPointsHere(Graph, S) : nullptr; return Why ? Why : TEXT(""); }

/** Options for this graph. New boxes are only drawn in Blueprints: materials, Niagara and sounds keep their comments in objects of their own. */
unspaghetti::Options OptionsFor(const UEdGraph* Graph, const UUnspaghettiSettings& S)
{
	unspaghetti::Options O = ToOptions(S); if (!Graph->GetSchema()->IsA<UEdGraphSchema_K2>()) O.neverRunsBox = false; if (!DrawsLanes(Graph)) O.wires = unspaghetti::Wires::Leave;
	// A graph that has points already gets new ones: somebody without the plugin may count on them.
	if (KindOf(Graph) != EGraphKind::Blueprint) { if (O.wires == unspaghetti::Wires::Points) O.wires = unspaghetti::Wires::Leave; } else if (HasOurPoints(Graph)) O.wires = unspaghetti::Wires::Points;
	else if (O.wires == unspaghetti::Wires::Points && NoPointsHere(Graph, S)) O.wires = unspaghetti::Wires::Leave;
	O.plainWires = O.wires == unspaghetti::Wires::Leave; return O;
}

/** Reroute points for the positions the nodes have now. Known: the lanes, when they have been worked out already. */
int32 RenewPoints(UEdGraph* Graph, const unspaghetti::Options& O, const FGraphCopy* C = nullptr, const unspaghetti::Result* Known = nullptr)
{
	TakePointsOut(Graph); int32 Count = 0;
	if (C && Known) Count = PutPointsIn(Graph, *C, unspaghetti::applied(C->Core, *Known), Known->routes);
	else { const FGraphCopy Now = Copy(Graph, nullptr, false); std::vector<unspaghetti::Route> Lanes = unspaghetti::route(Now.Core, O); OnlyPossible(Now, Lanes); Count = PutPointsIn(Graph, Now, Now.Core, Lanes); }
	return Count;
}

/** After points came or went. Unreal does the same after a double-click on a wire: the Blueprint wants to be compiled. */
void PointsChanged(UEdGraph* Graph) { Graph->NotifyGraphChanged(); if (UBlueprint* Blueprint = FBlueprintEditorUtils::FindBlueprintForGraph(Graph)) FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint); }

/** What the graph looks like now. Before a tidy that is Unreal's own curves. A graph that has its layout already is measured with the lanes that are drawn in it, or a check would call it worse than the tidy did. */
unspaghetti::Metrics MeasureNow(const FGraphCopy& C, const unspaghetti::Result& R, const unspaghetti::Options& O, const unspaghetti::Metrics& After)
{
	bool bHas = O.wires == unspaghetti::Wires::Straight || O.wires == unspaghetti::Wires::Curves;
	for (size_t I = 0; I < C.Core.nodes.size() && bHas; ++I) { const unspaghetti::Node& N = C.Core.nodes[I]; bHas = N.comment || (FMath::Abs(N.x - R.pos[I].x) < 1 && FMath::Abs(N.y - R.pos[I].y) < 1); }
	return bHas ? After : unspaghetti::measure(C.Core, C.Points, unspaghetti::Wires::Points);
}

FString IdleText(const FGraphCopy& C, int32 Count) { return !Count ? FString() : C.Core.flow ? FString::Printf(TEXT(" %d nodes lead to no output."), Count) : FString::Printf(TEXT(" %d nodes never run."), Count); }
}

TArray<UEdGraph*> GraphsOf(UBlueprint* Blueprint)
{
	TArray<UEdGraph*> All, Good; if (!Blueprint) return Good;
	Blueprint->GetAllGraphs(All); for (UEdGraph* G : All) if (Supports(G) && G->bEditable && !IsFormula(G)) Good.Add(G);
	return Good;
}

FUnspaghettiReport Check(UEdGraph* Graph)
{
	FUnspaghettiReport Report; if (!Graph || !Supports(Graph)) { Report.Message = Obstacle(Graph); return Report; }
	const double Start = FPlatformTime::Seconds(); const FGraphCopy C = Copy(Graph); const UUnspaghettiSettings& S = *GetDefault<UUnspaghettiSettings>(); unspaghetti::Options O = OptionsFor(Graph, S); unspaghetti::Result R; const TCHAR* const NoBoxes = Solve(Graph, C, S, O, R, [&C](const unspaghetti::Options& Now) { return unspaghetti::tidy(C.Core, Now); }); if (O.wires == unspaghetti::Wires::Points) OnlyPossible(C, R.routes);
	const unspaghetti::Metrics After = unspaghetti::measure(unspaghetti::applied(C.Core, R), R.routes, O.wires); Fill(Report, MeasureNow(C, R, O, After), After); for (char D : R.neverRuns) Report.NeverRuns += D != 0;
	Report.Graph = Graph->GetName(); Report.Seconds = float(FPlatformTime::Seconds() - Start);
	Report.Message = FString::Printf(TEXT("%s: score %d of 100, %d after a tidy. %d nodes, %d overlapping, %d of %d wires hidden behind nodes.%s"), *Report.Graph, Report.ScoreBefore, Report.ScoreAfter, Report.Nodes, Report.OverlapsBefore, Report.HiddenWiresBefore, Report.Wires, *IdleText(C, Report.NeverRuns)); Report.Message += NoBoxes; Report.Message += PointsNote(Graph, S);
	return Report;
}

/** The state that the logic check compares with. It has to be taken before anything else is done with the graph, measuring included. */
static FLogicPrint Fingerprint(UEdGraph* Graph, const UUnspaghettiSettings& S) { return S.bCheckLogic ? FLogicPrint::Take(Graph, OptionsFor(Graph, S).wires == unspaghetti::Wires::Points) : FLogicPrint(); }

/** Puts a new layout into the graph: one undo step, checked, and taken back when anything but positions changed. bInAll: one graph of several
 *  in the same undo step, then the caller takes everything back. False: see the message. */
enum class EPart : uint8 { Whole, Selection, Events };      // Selection: the copy holds nothing else, so points for the other wires have to be worked out anew
static bool PutIn(UEdGraph* Graph, const FGraphCopy& C, const unspaghetti::Result& R, const unspaghetti::Options& O, EPart Part, bool bInAll, const FLogicPrint& Before, FUnspaghettiReport& Report)
{
	const UUnspaghettiSettings& S = *GetDefault<UUnspaghettiSettings>(); const bool bPoints = O.wires == unspaghetti::Wires::Points;
	{
		FScopedTransaction Transaction(Part == EPart::Whole ? LOCTEXT("Tidy", "Tidy Blueprint graph") : LOCTEXT("TidyPart", "Tidy part of a graph")); const bool bChanged = Apply(Graph, C, R, S, Part != EPart::Whole);
		if (bPoints) { Report.ReroutePoints = Part == EPart::Selection ? RenewPoints(Graph, O) : RenewPoints(Graph, O, &C, &R); PointsChanged(Graph); } else if (!bChanged && !bInAll) Transaction.Cancel();
	}
	const FString Difference = S.bCheckLogic ? Before.Compare(FLogicPrint::Take(Graph, bPoints)) : FString(); if (Difference.IsEmpty()) return true;
	Report.bLogicSame = false; Report.Message = FString::Printf(TEXT("%s: the logic check found a difference (%s)."), *Report.Graph, *Difference); if (bInAll) return false;
	const bool bBack = GEditor && GEditor->UndoTransaction(false) && Before.Compare(FLogicPrint::Take(Graph, bPoints)).IsEmpty(); Report.Message += bBack ? TEXT(" The tidy was taken back, nothing has changed.") : TEXT(" Taking it back failed: close the Blueprint without saving."); return false;
}

/** Fills in the numbers of a report. False: the new layout is not worth moving everything. */
static bool Compare(FUnspaghettiReport& Report, const FGraphCopy& C, const unspaghetti::Result& R, const unspaghetti::Options& O, int32 Gain = 0)
{
	const unspaghetti::Metrics After = unspaghetti::measure(unspaghetti::applied(C.Core, R), R.routes, O.wires), Before = MeasureNow(C, R, O, After);
	Fill(Report, Before, After); for (char D : R.neverRuns) Report.NeverRuns += D != 0;
	return unspaghetti::worthIt(Before, After, Gain);
}
static FString Scores(const FUnspaghettiReport& R)
{
	return FString::Printf(TEXT("Score %d -> %d. Overlaps %d -> %d, hidden wires %d -> %d.%s"), R.ScoreBefore, R.ScoreAfter, R.OverlapsBefore, R.OverlapsAfter, R.HiddenWiresBefore, R.HiddenWiresAfter, GetDefault<UUnspaghettiSettings>()->bCheckLogic ? TEXT(" Logic unchanged.") : TEXT(""));
}

static const TCHAR* const NotKept = TEXT(" The old layout could not be saved in Saved/Unspaghetti, so only undo brings it back.");

static FUnspaghettiReport TidyOne(UEdGraph* Graph, const TSet<UEdGraphNode*>* Selected, bool bInAll)
{
	FUnspaghettiReport Report; Report.Message = Obstacle(Graph); if (!Report.Message.IsEmpty()) return Report;
	const UUnspaghettiSettings& S = *GetDefault<UUnspaghettiSettings>(); const double Start = FPlatformTime::Seconds(); Report.Graph = Graph->GetName(); const FLogicPrint Before = Fingerprint(Graph, S);
	const TSet<UEdGraphNode*> Only = Selected ? WithOwnBoxes(Graph, *Selected) : TSet<UEdGraphNode*>(); const FGraphCopy C = Copy(Graph, Selected ? &Only : nullptr); if (!C.Nodes.Num()) { Report.bLeftAlone = true; Report.Message = TEXT("There is nothing to tidy."); return Report; }
	unspaghetti::Options O = OptionsFor(Graph, S); const bool bPoints = O.wires == unspaghetti::Wires::Points; if (Selected) { const bool bWhole = IsWholeEvent(Only, C); O.part = bWhole && HasOthers(Graph, Only); O.eventBoxes &= bWhole; O.neverRunsBox = false; O.columns = 1; }
	unspaghetti::Result R; const TCHAR* const NoBoxes = Solve(Graph, C, S, O, R, [&C](const unspaghetti::Options& Now) { return unspaghetti::tidy(C.Core, Now); }); if (bPoints) OnlyPossible(C, R.routes); if (Selected) StandFree(Graph, C, R);
	if (!Compare(Report, C, R, O, Selected ? 0 : S.SmallestGain))
	{
		Report.bLeftAlone = true; Report.Seconds = float(FPlatformTime::Seconds() - Start); Report.Message = FString::Printf(TEXT("%s: left as it is. A tidy would change its score from %d to %d, and the options ask for %d points more."), *Report.Graph, Report.ScoreBefore, Report.ScoreAfter, S.SmallestGain); return Report;
	}
	const bool bKept = !S.bKeepOldLayouts || SaveLayout(Graph);
	if (!PutIn(Graph, C, R, O, Selected ? EPart::Selection : EPart::Whole, bInAll, Before, Report)) return Report;
	Report.bTidied = true; Report.Seconds = float(FPlatformTime::Seconds() - Start);
	Report.Message = FString::Printf(TEXT("%s: %d nodes in %.2f s. %s%s"), *Report.Graph, Report.Nodes, Report.Seconds, *Scores(Report), C.Core.flow ? *IdleText(C, Report.NeverRuns) : TEXT("")); if (Report.ReroutePoints) Report.Message += FString::Printf(TEXT(" %d reroute points."), Report.ReroutePoints); Report.Message += NoBoxes; Report.Message += PointsNote(Graph, S); if (!bKept) Report.Message += NotKept;
	return Report;
}

FUnspaghettiReport TidyEvents(UEdGraph* Graph, const TSet<UEdGraphNode*>& Nodes, const FWhileWorking* Working)
{
	FUnspaghettiReport Report; Report.Message = Obstacle(Graph); if (!Report.Message.IsEmpty()) return Report;
	const UUnspaghettiSettings& S = *GetDefault<UUnspaghettiSettings>(); const double Start = FPlatformTime::Seconds(); Report.Graph = Graph->GetName(); const FLogicPrint Before = Fingerprint(Graph, S);
	const FGraphCopy C = Copy(Graph); const std::vector<int> From = IndicesOf(C, Nodes); if (From.empty()) { Report.Message = TEXT("Select a node first."); return Report; }
	unspaghetti::Options O = OptionsFor(Graph, S); const bool bPoints = O.wires == unspaghetti::Wires::Points; if (Working && !bPoints) O.wires = unspaghetti::Wires::Leave;      // nobody asks for the score, and lanes are worked out when they are drawn
	unspaghetti::Result R; const TCHAR* const NoBoxes = Solve(Graph, C, S, O, R, [&C, &From](const unspaghetti::Options& Now) { return unspaghetti::tidyEvents(C.Core, From, Now); }); if (bPoints) OnlyPossible(C, R.routes);
	if (!R.again) { Report.Message = TEXT("Nothing to tidy: no event leads to these nodes, or a locked box holds them."); return Report; }
	if (Working && R.again > Working->Largest) { Report.Message = FString::Printf(TEXT("%s: %d nodes are more than the options allow while you work."), *Report.Graph, R.again); return Report; }
	if (!Working) Compare(Report, C, R, O); const bool bKept = !S.bKeepOldLayouts || (Working && !Working->bSave) || SaveLayout(Graph);
	if (!PutIn(Graph, C, R, O, EPart::Events, false, Before, Report)) return Report;
	Report.bTidied = true; Report.Nodes = R.again; Report.Seconds = float(FPlatformTime::Seconds() - Start);
	Report.Message = FString::Printf(TEXT("%s: %d nodes tidied in %.2f s, the others only made room."), *Report.Graph, R.again, Report.Seconds); if (!Working) Report.Message += TEXT(" Whole graph: ") + Scores(Report) + NoBoxes + PointsNote(Graph, S); if (!bKept) Report.Message += NotKept;
	return Report;
}

FUnspaghettiReport SetPoints(UEdGraph* Graph, bool bIn)
{
	FUnspaghettiReport Report; Report.Message = Obstacle(Graph); if (!Report.Message.IsEmpty()) return Report;
	Report.Graph = Graph->GetName(); if (KindOf(Graph) != EGraphKind::Blueprint) { Report.Message = TEXT("Reroute points are only put into Blueprints."); return Report; }
	if (!bIn && !HasOurPoints(Graph)) { Report.Message = TEXT("There are no reroute points of Unspaghetti in this graph."); return Report; }
	if (const TCHAR* Why = bIn ? NoPointsHere(Graph, *GetDefault<UUnspaghettiSettings>()) : nullptr) { Report.bLeftAlone = true; Report.Message = Report.Graph + TEXT(":") + Why; return Report; }
	const double Start = FPlatformTime::Seconds(); unspaghetti::Options O = ToOptions(*GetDefault<UUnspaghettiSettings>()); O.wires = unspaghetti::Wires::Points; const FLogicPrint Before = FLogicPrint::Take(Graph, true);
	{
		const FScopedTransaction Transaction(bIn ? LOCTEXT("PointsIn", "Put in reroute points") : LOCTEXT("PointsOut", "Take out reroute points"));
		if (bIn) Report.ReroutePoints = RenewPoints(Graph, O); else TakePointsOut(Graph);
		PointsChanged(Graph);
	}
	const FString Difference = Before.Compare(FLogicPrint::Take(Graph, true)); Report.Seconds = float(FPlatformTime::Seconds() - Start);
	if (!Difference.IsEmpty())
	{
		Report.bLogicSame = false; Report.ReroutePoints = 0; const bool bBack = GEditor && GEditor->UndoTransaction(false) && Before.Compare(FLogicPrint::Take(Graph, true)).IsEmpty();
		Report.Message = FString::Printf(TEXT("%s: the logic check found a difference (%s). %s"), *Report.Graph, *Difference, bBack ? TEXT("Everything was taken back, nothing has changed.") : TEXT("Taking it back failed: close the Blueprint without saving.")); return Report;
	}
	Report.bTidied = true; Report.Message = !bIn ? FString::Printf(TEXT("%s: the reroute points are out again."), *Report.Graph) : Report.ReroutePoints ? FString::Printf(TEXT("%s: %d reroute points put in. Logic unchanged."), *Report.Graph, Report.ReroutePoints) : FString::Printf(TEXT("%s: no wire needs a reroute point."), *Report.Graph);
	return Report;
}

FUnspaghettiReport Tidy(UEdGraph* Graph, const TSet<UEdGraphNode*>* Only) { return TidyOne(Graph, Only, false); }

TArray<FUnspaghettiReport> TidyAll(UBlueprint* Blueprint)
{
	TArray<FUnspaghettiReport> Reports; const TArray<UEdGraph*> Graphs = GraphsOf(Blueprint); if (!Graphs.Num()) return Reports;
	TArray<FLogicPrint> Before; for (const UEdGraph* G : Graphs) Before.Add(FLogicPrint::Take(G));
	bool bGood = true;
	{
		FScopedTransaction Transaction(LOCTEXT("TidyAll", "Tidy whole Blueprint"));
		for (UEdGraph* G : Graphs) { Reports.Add(TidyOne(G, nullptr, true)); if (!Reports.Last().bLogicSame) { bGood = false; break; } }
		if (bGood && !Reports.ContainsByPredicate([](const FUnspaghettiReport& R) { return R.bTidied; })) Transaction.Cancel();      // nothing to undo
	}
	if (bGood) return Reports;
	bool bBack = GEditor && GEditor->UndoTransaction(false); for (int32 I = 0; I < Graphs.Num(); ++I) bBack &= Before[I].Compare(FLogicPrint::Take(Graphs[I])).IsEmpty();
	for (FUnspaghettiReport& R : Reports) R.bTidied = false;
	Reports.Last().Message += bBack ? TEXT(" The whole tidy was taken back, nothing has changed.") : TEXT(" Taking it back failed: close the Blueprint without saving."); return Reports;
}

bool HasOldLayout(const UEdGraph* Graph) { return Graph && OldLayouts(Graph).Num() > 0; }

bool SaveLayout(const UEdGraph* Graph)
{
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>(); TArray<TSharedPtr<FJsonValue>> Nodes; Root->SetStringField(TEXT("graph"), Graph->GetPathName()); if (HasOurPoints(Graph)) Root->SetBoolField(TEXT("points"), true);
	for (const UEdGraphNode* Node : Graph->Nodes)
	{
		if (!Node || IsOurPoint(Node)) continue;
		const TSharedRef<FJsonObject> N = MakeShared<FJsonObject>(); N->SetStringField(TEXT("id"), StableName(Node));      // unique in a graph; generated nodes often share a guid or have none
		N->SetNumberField(TEXT("x"), Node->NodePosX); N->SetNumberField(TEXT("y"), Node->NodePosY);
		if (const UEdGraphNode_Comment* Box = Cast<UEdGraphNode_Comment>(Node))
		{
			N->SetNumberField(TEXT("w"), Box->NodeWidth); N->SetNumberField(TEXT("h"), Box->NodeHeight); N->SetNumberField(TEXT("font"), Box->FontSize); N->SetNumberField(TEXT("depth"), Box->CommentDepth);
			if (IsOurBox(Box)) { N->SetStringField(TEXT("ours"), Box->NodeComment); N->SetStringField(TEXT("colour"), Box->CommentColor.ToString()); }
		}
		Nodes.Add(MakeShared<FJsonValueObject>(N));
	}
	Root->SetArrayField(TEXT("nodes"), Nodes); FString Text; const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text); if (!FJsonSerializer::Serialize(Root, Writer)) return false;
	const FString Folder = LayoutFolder(Graph); if (!FFileHelper::SaveStringToFile(Text, *(Folder / FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S-%s")) + TEXT(".json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) return false;
	TArray<FString> Files = OldLayouts(Graph); for (int32 I = 0; I < Files.Num() - GetDefault<UUnspaghettiSettings>()->OldLayoutsPerGraph; ++I) IFileManager::Get().Delete(*(Folder / Files[I]));
	return true;
}

bool RestoreLayout(UEdGraph* Graph)
{
	if (!Obstacle(Graph).IsEmpty()) return false;
	const TArray<FString> Files = OldLayouts(Graph); if (!Files.Num()) return false;
	const FString File = LayoutFolder(Graph) / Files.Last(); FString Text; TSharedPtr<FJsonObject> Root; if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return false;
	const bool bHad = HasOurPoints(Graph), bPoints = Root->HasField(TEXT("points")); const FLogicPrint Before = FLogicPrint::Take(Graph, bHad || bPoints);
	{
		const FScopedTransaction Transaction(LOCTEXT("Restore", "Restore old layout")); Record(Graph); TakePointsOut(Graph); TMap<FString, UEdGraphNode*> ById; TArray<UEdGraphNode*> Ours;
		for (UEdGraphNode* Node : Graph->Nodes) if (Node) { if (IsOurBox(Node)) Ours.Add(Node); else ById.Add(StableName(Node), Node); }
		for (UEdGraphNode* Node : Ours) { Node->Modify(); Graph->RemoveNode(Node); }
		for (const TSharedPtr<FJsonValue>& V : Root->GetArrayField(TEXT("nodes")))
		{
			const TSharedPtr<FJsonObject> N = V->AsObject(); FString Title; UEdGraphNode* Node = nullptr;
			if (N->TryGetStringField(TEXT("ours"), Title)) { FGraphNodeCreator<UEdGraphNode_Comment> Maker(*Graph); UEdGraphNode_Comment* Box = Maker.CreateNode(false); Maker.Finalize(); Box->NodeComment = Title; Box->CommentColor.InitFromString(N->GetStringField(TEXT("colour"))); Box->bCommentBubbleVisible = false; MarkAsOurs(Box); Node = Box; }
			else if (UEdGraphNode** Found = ById.Find(N->GetStringField(TEXT("id")))) { Node = *Found; Node->Modify(); }
			if (!Node) continue;
			Node->NodePosX = int32(N->GetNumberField(TEXT("x"))); Node->NodePosY = int32(N->GetNumberField(TEXT("y")));
			if (UEdGraphNode_Comment* Box = Cast<UEdGraphNode_Comment>(Node)) if (N->HasField(TEXT("w"))) { Box->NodeWidth = int32(N->GetNumberField(TEXT("w"))); Box->NodeHeight = int32(N->GetNumberField(TEXT("h"))); Box->FontSize = int32(N->GetNumberField(TEXT("font"))); Box->CommentDepth = int32(N->GetNumberField(TEXT("depth"))); }
			StorePosition(Node);
		}
		if (KindOf(Graph) == EGraphKind::Blueprint) HideFromCompiler(Graph);
		if (bPoints) { unspaghetti::Options O = ToOptions(*GetDefault<UUnspaghettiSettings>()); O.wires = unspaghetti::Wires::Points; RenewPoints(Graph, O); }
		if (bHad || bPoints) PointsChanged(Graph); else if (Graph->GetSchema()->IsA<UEdGraphSchema_K2>()) Graph->NotifyGraphChanged();
	}
	if (!Before.Compare(FLogicPrint::Take(Graph, bHad || bPoints)).IsEmpty()) { if (GEditor) GEditor->UndoTransaction(false); return false; }
	IFileManager::Get().Delete(*File);      // the next restore goes one step further back
	return true;
}
}

FUnspaghettiReport UUnspaghettiLibrary::TidyGraph(UEdGraph* Graph) { return UnspaghettiEd::Tidy(Graph); }
FUnspaghettiReport UUnspaghettiLibrary::TidyNodes(UEdGraph* Graph, const TArray<UEdGraphNode*>& Nodes) { const TSet<UEdGraphNode*> Set(Nodes); return UnspaghettiEd::Tidy(Graph, &Set); }
FUnspaghettiReport UUnspaghettiLibrary::TidyEvents(UEdGraph* Graph, const TArray<UEdGraphNode*>& Nodes) { const TSet<UEdGraphNode*> Set(Nodes); return UnspaghettiEd::TidyEvents(Graph, Set); }
TArray<FUnspaghettiReport> UUnspaghettiLibrary::TidyBlueprint(UBlueprint* Blueprint) { return UnspaghettiEd::TidyAll(Blueprint); }
FUnspaghettiReport UUnspaghettiLibrary::CheckGraph(UEdGraph* Graph) { return UnspaghettiEd::Check(Graph); }
FUnspaghettiReport UUnspaghettiLibrary::AddReroutePoints(UEdGraph* Graph) { return UnspaghettiEd::SetPoints(Graph, true); }
FUnspaghettiReport UUnspaghettiLibrary::RemoveReroutePoints(UEdGraph* Graph) { return UnspaghettiEd::SetPoints(Graph, false); }
bool UUnspaghettiLibrary::RestoreLayout(UEdGraph* Graph) { return UnspaghettiEd::RestoreLayout(Graph); }
bool UUnspaghettiLibrary::SavePicture(UEdGraph* Graph, const FString& File, float Scale) { return UnspaghettiEd::SavePicture(Graph, File, Scale); }
bool UUnspaghettiLibrary::ExportGraph(UEdGraph* Graph, const FString& File, bool bWithNames) { return Graph && !File.IsEmpty() && FFileHelper::SaveStringToFile(UnspaghettiEd::ToText(UnspaghettiEd::Copy(Graph), bWithNames), *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM); }
TArray<UEdGraph*> UUnspaghettiLibrary::GetGraphs(UBlueprint* Blueprint) { return UnspaghettiEd::GraphsOf(Blueprint); }
UEdGraph* UUnspaghettiLibrary::GetOpenGraph() { return UnspaghettiEd::FLastGraph::Get().Find(); }
FString UUnspaghettiLibrary::GetProgram(UBlueprint* Blueprint) { return UnspaghettiEd::Disassemble(Blueprint); }
FString UUnspaghettiLibrary::CompareProgram(UBlueprint* Blueprint, const FString& Before) { return UnspaghettiEd::ComparePrograms(Blueprint, Before, UnspaghettiEd::Disassemble(Blueprint)).Text; }

#undef LOCTEXT_NAMESPACE
