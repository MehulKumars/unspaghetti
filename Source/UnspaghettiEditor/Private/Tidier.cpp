#include "Tidier.h"

#include "Dom/JsonObject.h"
#include "Editor.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "GraphKinds.h"
#include "GraphReader.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "LogicCheck.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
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

FString LayoutFolder(const UEdGraph* Graph)
{
	FString Path = StableName(Graph); for (TCHAR& C : Path) if (!FChar::IsAlnum(C) && C != TEXT('_')) C = TEXT('.');
	return FPaths::ProjectSavedDir() / TEXT("Unspaghetti") / Path;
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
FString Obstacle(const UEdGraph* Graph)
{
	if (!Graph) return TEXT("There is no graph.");
	if (!Supports(Graph)) return TEXT("This kind of graph cannot be tidied. Blueprints, animation graphs, materials, Niagara scripts and Sound Cues can.");
	if (GEditor && GEditor->PlayWorld) return TEXT("Stop Play first.");
	if (!Graph->bEditable) return TEXT("This graph is read-only.");
	return FString();
}

/** An event with everything that belongs to it: nothing outside is connected, so it may get its box. */
bool IsWholeEvent(const TSet<UEdGraphNode*>& Nodes, const FGraphCopy& C)
{
	bool bEvent = false; for (const unspaghetti::Node& N : C.Core.nodes) bEvent |= N.event;
	for (const UEdGraphNode* Node : Nodes) if (Node && !IsOurPoint(Node)) for (const UEdGraphPin* P : Node->Pins) for (const UEdGraphPin* To : Links(P)) if (!Nodes.Contains(To->GetOwningNodeUnchecked())) return false;
	return bEvent;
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

void Apply(UEdGraph* Graph, const FGraphCopy& C, const unspaghetti::Result& R, const UUnspaghettiSettings& S)
{
	Graph->Modify();
	for (int32 I = 0; I < C.Nodes.Num(); ++I)
	{
		UEdGraphNode* Node = C.Nodes[I]; if (C.Core.nodes[I].comment) continue;
		const int32 X = FMath::RoundToInt32(R.pos[I].x), Y = FMath::RoundToInt32(R.pos[I].y + C.Above[I]); if (Node->NodePosX == X && Node->NodePosY == Y) continue;
		Node->Modify(); Node->NodePosX = X; Node->NodePosY = Y; StorePosition(Node);
	}
	for (int32 I = 0; I < C.Nodes.Num(); ++I) if (C.Core.nodes[I].ours) { C.Nodes[I]->Modify(); Graph->RemoveNode(C.Nodes[I]); }
	// Big boxes lie under small ones.
	TArray<int32> Order; for (int32 I = 0; I < int32(R.boxes.size()); ++I) Order.Add(I); Order.StableSort([&R](int32 A, int32 B) { return R.boxes[A].r.w() * R.boxes[A].r.h() > R.boxes[B].r.w() * R.boxes[B].r.h(); });
	for (int32 K = 0; K < Order.Num(); ++K)
	{
		const unspaghetti::Box& B = R.boxes[Order[K]]; UEdGraphNode_Comment* Box = nullptr;
		if (B.comment >= 0) { Box = CastChecked<UEdGraphNode_Comment>(C.Nodes[B.comment]); Box->Modify(); }
		else
		{
			FGraphNodeCreator<UEdGraphNode_Comment> Maker(*Graph); Box = Maker.CreateNode(false); Maker.Finalize();
			Box->NodeComment = Str(B.title); Box->CommentColor = ColourOf(B.kind, S); Box->bCommentBubbleVisible = false; Box->bCommentBubblePinned = false; MarkAsOurs(Box);
		}
		Box->NodePosX = FMath::FloorToInt32(B.r.x0); Box->NodePosY = FMath::FloorToInt32(B.r.y0); Box->NodeWidth = FMath::CeilToInt32(B.r.w()); Box->NodeHeight = FMath::CeilToInt32(B.r.h()); Box->FontSize = FMath::Clamp(int32(B.font), 8, 200); Box->CommentDepth = K - 1 - Order.Num(); StorePosition(Box);
	}
	if (Graph->GetSchema()->IsA<UEdGraphSchema_K2>()) Graph->NotifyGraphChanged();      // the other editors would compile; they read positions anew with every frame
}

/** Options for this graph. New boxes are only drawn in Blueprints: materials, Niagara and sounds keep their comments in objects of their own. */
unspaghetti::Options OptionsFor(const UEdGraph* Graph, const UUnspaghettiSettings& S)
{
	unspaghetti::Options O = ToOptions(S); if (!Graph->GetSchema()->IsA<UEdGraphSchema_K2>()) O.neverRunsBox = false; if (!DrawsLanes(Graph)) O.wires = unspaghetti::Wires::Leave;
	// A graph that has points already gets new ones: somebody without the plugin may count on them.
	if (KindOf(Graph) != EGraphKind::Blueprint) { if (O.wires == unspaghetti::Wires::Points) O.wires = unspaghetti::Wires::Leave; } else if (HasOurPoints(Graph)) O.wires = unspaghetti::Wires::Points;
	return O;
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

FString IdleText(const FGraphCopy& C, int32 Count) { return !Count ? FString() : C.Core.flow ? FString::Printf(TEXT(" %d nodes lead to no output."), Count) : FString::Printf(TEXT(" %d nodes never run."), Count); }
}

TArray<UEdGraph*> GraphsOf(UBlueprint* Blueprint)
{
	TArray<UEdGraph*> All, Good; if (!Blueprint) return Good;
	Blueprint->GetAllGraphs(All); for (UEdGraph* G : All) if (Supports(G) && G->bEditable) Good.Add(G);
	return Good;
}

FUnspaghettiReport Check(UEdGraph* Graph)
{
	FUnspaghettiReport Report; if (!Graph || !Supports(Graph)) { Report.Message = Obstacle(Graph); return Report; }
	const double Start = FPlatformTime::Seconds(); const FGraphCopy C = Copy(Graph); const unspaghetti::Options O = OptionsFor(Graph, *GetDefault<UUnspaghettiSettings>()); unspaghetti::Result R = unspaghetti::tidy(C.Core, O); if (O.wires == unspaghetti::Wires::Points) OnlyPossible(C, R.routes);
	Fill(Report, unspaghetti::measure(C.Core, C.Points, unspaghetti::Wires::Points), unspaghetti::measure(unspaghetti::applied(C.Core, R), R.routes, O.wires)); for (char D : R.neverRuns) Report.NeverRuns += D != 0;
	Report.Graph = Graph->GetName(); Report.Seconds = float(FPlatformTime::Seconds() - Start);
	Report.Message = FString::Printf(TEXT("%s: score %d of 100, %d after a tidy. %d nodes, %d overlapping, %d of %d wires hidden behind nodes.%s"), *Report.Graph, Report.ScoreBefore, Report.ScoreAfter, Report.Nodes, Report.OverlapsBefore, Report.HiddenWiresBefore, Report.Wires, *IdleText(C, Report.NeverRuns));
	return Report;
}

/** bPart: one graph of several in the same undo step. Then the caller takes everything back when a check fails. */
static FUnspaghettiReport TidyOne(UEdGraph* Graph, const TSet<UEdGraphNode*>* Only, bool bPart)
{
	FUnspaghettiReport Report; Report.Message = Obstacle(Graph); if (!Report.Message.IsEmpty()) return Report;
	const UUnspaghettiSettings& S = *GetDefault<UUnspaghettiSettings>(); const double Start = FPlatformTime::Seconds(); Report.Graph = Graph->GetName();
	const FGraphCopy C = Copy(Graph, Only); if (!C.Nodes.Num()) { Report.Message = TEXT("There is nothing to tidy."); return Report; }
	unspaghetti::Options O = OptionsFor(Graph, S); if (Only) { O.eventBoxes &= IsWholeEvent(*Only, C); O.neverRunsBox = false; O.columns = 1; }
	unspaghetti::Result R = unspaghetti::tidy(C.Core, O); if (O.wires == unspaghetti::Wires::Points) OnlyPossible(C, R.routes); if (Only) StandFree(Graph, C, R);
	Fill(Report, unspaghetti::measure(C.Core, C.Points, unspaghetti::Wires::Points), unspaghetti::measure(unspaghetti::applied(C.Core, R), R.routes, O.wires)); for (char D : R.neverRuns) Report.NeverRuns += D != 0;

	const bool bPoints = O.wires == unspaghetti::Wires::Points; const FLogicPrint Before = S.bCheckLogic ? FLogicPrint::Take(Graph, bPoints) : FLogicPrint(); if (S.bKeepOldLayouts) SaveLayout(Graph);
	{
		const FScopedTransaction Transaction(LOCTEXT("Tidy", "Tidy Blueprint graph")); Apply(Graph, C, R, S);
		if (bPoints) { Report.ReroutePoints = Only ? RenewPoints(Graph, O) : RenewPoints(Graph, O, &C, &R); PointsChanged(Graph); }
	}
	if (S.bCheckLogic)
	{
		const FString Difference = Before.Compare(FLogicPrint::Take(Graph, bPoints));
		if (!Difference.IsEmpty())
		{
			Report.bLogicSame = false; if (bPart) { Report.Message = FString::Printf(TEXT("%s: the logic check found a difference (%s)."), *Report.Graph, *Difference); return Report; }
			const bool bBack = GEditor && GEditor->UndoTransaction(false) && Before.Compare(FLogicPrint::Take(Graph, bPoints)).IsEmpty();
			Report.Message = FString::Printf(TEXT("%s: the logic check found a difference (%s). %s"), *Report.Graph, *Difference, bBack ? TEXT("The tidy was taken back, nothing has changed.") : TEXT("Taking it back failed: close the Blueprint without saving."));
			return Report;
		}
	}
	Report.bTidied = true; Report.Seconds = float(FPlatformTime::Seconds() - Start);
	Report.Message = FString::Printf(TEXT("%s: %d nodes in %.2f s. Score %d -> %d. Overlaps %d -> %d, hidden wires %d -> %d.%s%s"), *Report.Graph, Report.Nodes, Report.Seconds, Report.ScoreBefore, Report.ScoreAfter, Report.OverlapsBefore, Report.OverlapsAfter, Report.HiddenWiresBefore, Report.HiddenWiresAfter, S.bCheckLogic ? TEXT(" Logic unchanged.") : TEXT(""), C.Core.flow ? *IdleText(C, Report.NeverRuns) : TEXT("")); if (Report.ReroutePoints) Report.Message += FString::Printf(TEXT(" %d reroute points."), Report.ReroutePoints);
	return Report;
}

FUnspaghettiReport SetPoints(UEdGraph* Graph, bool bIn)
{
	FUnspaghettiReport Report; Report.Message = Obstacle(Graph); if (!Report.Message.IsEmpty()) return Report;
	Report.Graph = Graph->GetName(); if (KindOf(Graph) != EGraphKind::Blueprint) { Report.Message = TEXT("Reroute points are only put into Blueprints."); return Report; }
	if (!bIn && !HasOurPoints(Graph)) { Report.Message = TEXT("There are no reroute points of Unspaghetti in this graph."); return Report; }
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
		const FScopedTransaction Transaction(LOCTEXT("TidyAll", "Tidy whole Blueprint"));
		for (UEdGraph* G : Graphs) { Reports.Add(TidyOne(G, nullptr, true)); if (!Reports.Last().bLogicSame) { bGood = false; break; } }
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
		const FScopedTransaction Transaction(LOCTEXT("Restore", "Restore old layout")); Graph->Modify(); TakePointsOut(Graph); TMap<FString, UEdGraphNode*> ById; TArray<UEdGraphNode*> Ours;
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

#undef LOCTEXT_NAMESPACE
