#include "GraphReader.h"
#include "GraphKinds.h"

#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Framework/Application/SlateApplication.h"
#include "K2Node_BaseAsyncTask.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Event.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_Knot.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_Switch.h"
#include "K2Node_Timeline.h"
#include "K2Node_Tunnel.h"
#include "K2Node_VariableSet.h"
#include "Layout/ArrangedWidget.h"
#include "NodeFactory.h"
#include "ReroutePoints.h"
#include "SGraphNode.h"
#include "SGraphPin.h"
#include "UnspaghettiSettings.h"
#include "Untouched.h"

namespace UnspaghettiEd
{
namespace
{
constexpr uint32 MarkA = 0x554E5350, MarkD = 0x47455454;     // "UNSP", "GETT"

bool HasClass(const UObject* Object, const TCHAR* Name)
{
	for (const UClass* C = Object ? Object->GetClass() : nullptr; C; C = C->GetSuperClass()) if (C->GetName().Contains(Name)) return true;
	return false;
}

bool IsExec(const UEdGraphPin* Pin) { return Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec; }

/** Nodes whose outputs are things of their own, not one line that goes on: they are stacked like a list, each with a titled box. */
bool HasList(const UEdGraphNode* Node, unspaghetti::Rank Rank)
{
	if (Node->IsA<UK2Node_ExecutionSequence>() || Node->IsA<UK2Node_Switch>() || Rank == unspaghetti::Rank::Input) return true;
	// Timelines, montages and other nodes that report back later. With one output in use there is nothing to tell apart.
	if (!Node->IsA<UK2Node_Timeline>() && !Node->IsA<UK2Node_BaseAsyncTask>()) return false;
	int32 Used = 0; for (const UEdGraphPin* Pin : Node->Pins) Used += Pin->Direction == EGPD_Output && IsExec(Pin) && Pin->LinkedTo.Num() > 0; return Used > 1;
}

/** What the box of an output is called. */
FString OutputTitle(const UEdGraphPin* Pin)
{
	FString Label = Pin->GetDisplayName().ToString(); int32 Number = 0;
	if (Label.StartsWith(TEXT("Then ")) && LexTryParseString(Number, *Label.Mid(5))) return FString::Printf(TEXT("Step %d"), Number + 1);
	// The nameless output of a node that reports back later runs at once.
	return Label.IsEmpty() && IsExec(Pin) && Pin->GetOwningNode()->IsA<UK2Node_BaseAsyncTask>() ? TEXT("Right away") : Label;
}

/** Everything that changes how big a node is drawn. */
uint32 SizeKey(const UEdGraphNode* Node)
{
	uint32 H = GetTypeHash(Node->Pins.Num()) ^ GetTypeHash(int32(Node->AdvancedPinDisplay)) * 7 ^ GetTypeHash(int32(Node->GetDesiredEnabledState())) * 31 ^ uint32(Node->bHasCompilerMessage) * 127 ^ uint32(Node->bCommentBubbleVisible) * 8191;
	H = HashCombine(H, GetTypeHash(Node->NodeComment)); H = HashCombine(H, GetTypeHash(Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString()));
	for (const UEdGraphPin* P : Node->Pins) { H = HashCombine(H, (P->bHidden ? 1u : 0u) | (P->LinkedTo.Num() ? 2u : 0u) | (P->bOrphanedPin ? 4u : 0u)); if (!P->LinkedTo.Num()) H = HashCombine(H, GetTypeHash(P->DefaultValue)); H = HashCombine(H, GetTypeHash(P->PinName)); }
	return H;
}

float BubbleHeight(const UEdGraphNode* Node)
{
	if (!Node->bCommentBubbleVisible || Node->NodeComment.IsEmpty()) return 0;
	int32 Lines = 1; for (TCHAR C : Node->NodeComment) Lines += C == TEXT('\n'); return 34 + 16 * FMath::Max(Lines, Node->NodeComment.Len() / 45 + 1);
}

/** Without Slate (command line) nothing can be measured: a fair guess from titles and pins. */
FNodeSize Estimate(const UEdGraphNode* Node)
{
	FNodeSize S; S.bEstimated = true; const int32 Title = Node->GetNodeTitle(ENodeTitleType::ListView).ToString().Len(); int32 In = 0, Out = 0, WideIn = 0, WideOut = 0; bool bValue = false, bExec = false;
	for (const UEdGraphPin* P : Node->Pins)
	{
		if (P->bHidden) continue;
		const int32 L = P->GetDisplayName().ToString().Len(); bExec |= IsExec(P); if (P->Direction == EGPD_Input) { ++In; WideIn = FMath::Max(WideIn, L); bValue |= !P->LinkedTo.Num() && !P->DefaultValue.IsEmpty(); } else { ++Out; WideOut = FMath::Max(WideOut, L); }
	}
	const bool bSmall = !bExec && In == 0 && Out <= 1; float Top = 44;
	if (IsReroute(Node)) { S.Width = 42; S.Height = 24; Top = 12; }
	else if (bSmall) { S.Width = 48 + 8 * Title; S.Height = 36; Top = 18; }
	else { S.Width = FMath::Clamp<float>(FMath::Max(56 + 8.5f * Title, 72 + 7.5f * (WideIn + WideOut) + (bValue ? 70 : 0)), 130, 560); S.Height = 42 + 26 * FMath::Max3(In, Out, 1); }
	int32 I = 0, O = 0; for (const UEdGraphPin* P : Node->Pins) if (!P->bHidden) { int32& N = P->Direction == EGPD_Input ? I : O; S.Pins.Emplace(P->PinId, Top + 26 * N++); }
	return S;
}

/** Where the wanted widgets lie inside another one. */
void Locate(const TSharedRef<SWidget>& In, const FGeometry& At, const TSet<TSharedRef<SWidget>>& Wanted, TMap<TSharedRef<SWidget>, FGeometry>& Found)
{
	FArrangedChildren Children(EVisibility::Visible); In->ArrangeChildren(At, Children, true);
	for (int32 I = 0; I < Children.Num() && Found.Num() < Wanted.Num(); ++I) { if (Wanted.Contains(Children[I].Widget)) Found.Add(Children[I].Widget, Children[I].Geometry); else Locate(Children[I].Widget, Children[I].Geometry, Wanted, Found); }
}

bool Measure(UEdGraphNode* Node, FNodeSize& Out)
{
	if (IsRunningCommandlet() || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer()) return false;
	const FUntouched Guard(Node); const TSharedPtr<SGraphNode> Widget = FNodeFactory::CreateNodeWidget(Node); if (!Widget.IsValid()) return false;
	Widget->SlatePrepass(1.0f); const FVector2D Size(Widget->GetDesiredSize()); if (Size.X < 4 || Size.Y < 4) return false;
	TSet<TSharedRef<SWidget>> Pins; Widget->GetPins(Pins); TMap<TSharedRef<SWidget>, FGeometry> Found; if (Pins.Num()) Locate(Widget.ToSharedRef(), FGeometry::MakeRoot(Size, FSlateLayoutTransform()), Pins, Found);
	Out.Width = float(Size.X); Out.Height = float(Size.Y); Out.Pins.Reset(Found.Num());
	for (const TPair<TSharedRef<SWidget>, FGeometry>& F : Found)
		if (const UEdGraphPin* Pin = StaticCastSharedRef<SGraphPin>(F.Key)->GetPinObj()) Out.Pins.Emplace(Pin->PinId, float(F.Value.GetAbsolutePosition().Y + F.Value.GetLocalSize().Y * 0.5));
	return true;
}

unspaghetti::Rank RankOf(const UEdGraphNode* Node)
{
	using unspaghetti::Rank;
	if (Node->IsA<UK2Node_FunctionEntry>() || Node->IsA<UK2Node_Tunnel>()) return Rank::Start;
	if (Node->IsA<UK2Node_CustomEvent>()) return Rank::Custom;
	if (HasClass(Node, TEXT("BoundEvent"))) return Rank::Bound;
	if (HasClass(Node, TEXT("K2Node_Input")) || HasClass(Node, TEXT("EnhancedInput"))) return Rank::Input;
	const UK2Node_Event* Event = Cast<UK2Node_Event>(Node); if (!Event) return Rank::Other;
	const FString Name = Event->EventReference.GetMemberName().ToString();
	for (const TCHAR* W : {TEXT("BeginPlay"), TEXT("Construct"), TEXT("Init"), TEXT("Possess"), TEXT("ConstructionScript")}) if (Name.Contains(W)) return Rank::Start;
	for (const TCHAR* W : {TEXT("Tick"), TEXT("UpdateAnimation")}) if (Name.Contains(W)) return Rank::Tick;
	for (const TCHAR* W : {TEXT("Overlap"), TEXT("Hit"), TEXT("Damage"), TEXT("Perception"), TEXT("Destroyed"), TEXT("EndPlay"), TEXT("Landed")}) if (Name.Contains(W)) return Rank::Overlap;
	return Rank::Event;
}

FString ShortTitle(const UEdGraphNode* Node) { FString T = Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), Rest; if (T.Split(TEXT("\n"), &T, &Rest)) {} return T.TrimStartAndEnd(); }

/** What a step is called in a headline. Plumbing (branches, casts, plain getters) says nothing about the purpose. */
FString Gist(const UEdGraphNode* Node)
{
	if (const UK2Node_VariableSet* Set = Cast<UK2Node_VariableSet>(Node)) return TEXT("set ") + FName::NameToDisplayString(Set->GetVarNameString(), false);
	if (!Node->IsA<UK2Node_CallFunction>() && !Node->IsA<UK2Node_MacroInstance>()) return FString();
	FString T = ShortTitle(Node); if (!T.Contains(TEXT(" "))) T = FName::NameToDisplayString(T, false);      // SetVisibility -> Set Visibility, as it stands on the node
	for (const TCHAR* W : {TEXT("Get "), TEXT("Is Valid"), TEXT("For "), TEXT("Delay"), TEXT("Do Once"), TEXT("Gate"), TEXT("Flip Flop"), TEXT("Print "), TEXT("While "), TEXT("Branch"), TEXT("Parent:"), TEXT("Add to Viewport"), TEXT("Set Visibility")}) if (T.StartsWith(W)) return FString();
	return T.Left(28);
}

FString EventTitle(const UEdGraphNode* Node, unspaghetti::Rank R)
{
	const FString T = ShortTitle(Node);
	switch (R)
	{
	case unspaghetti::Rank::Start: return Node->IsA<UK2Node_Event>() ? TEXT("On start: ") + T : T;
	case unspaghetti::Rank::Tick: return TEXT("Every frame: ") + T;
	case unspaghetti::Rank::Overlap: case unspaghetti::Rank::Event: case unspaghetti::Rank::Bound: return TEXT("When it happens: ") + T;
	case unspaghetti::Rank::Input: return TEXT("Player input: ") + T;
	default: return T;
	}
}
}

bool IsReroute(const UEdGraphNode* Node) { int32 In = 0, Out = 0; return Node->IsA<UK2Node_Knot>() || HasClass(Node, TEXT("GraphNode_Knot")) || HasClass(Node, TEXT("NodeReroute")) || Node->ShouldDrawNodeAsControlPointOnly(In, Out); }

bool Supports(const UEdGraph* Graph)
{
	return KindOf(Graph) != EGraphKind::None;
}

unspaghetti::Options ToOptions(const UUnspaghettiSettings& S)
{
	unspaghetti::Options O; O.gapX = S.GapBetweenSteps; O.gapY = S.GapBetweenBranches; O.wrap = S.LongestRow; O.columns = S.Columns; O.grid = FMath::Max(1, S.Grid);
	O.eventBoxes = S.bEventBoxes; O.sectionBoxes = S.bStepBoxes; O.sectionDepth = S.StepBoxDepth; O.sectionMinNodes = S.SmallestStepBox; O.neverRunsBox = S.bNeverRunsBox; O.keepComments = S.bKeepMyComments;
	O.wires = S.Lanes == EUnspaghettiLanes::Off ? unspaghetti::Wires::Leave : S.Lanes == EUnspaghettiLanes::Curved ? unspaghetti::Wires::Curves : S.Lanes == EUnspaghettiLanes::Points ? unspaghetti::Wires::Points : unspaghetti::Wires::Straight; O.allWiresStraight = S.bEveryWireStraight; O.laneGap = FMath::Max(4, S.LaneGap);
	return O;
}

FNodeSizes& FNodeSizes::Get() { static FNodeSizes S; return S; }
void FNodeSizes::Forget() { Known.Reset(); }
bool FNodeSizes::IsKnown(UEdGraphNode* Node) const { const FNodeSize* S = Known.Find(Node); return S && S->Key == SizeKey(Node); }
const FNodeSize& FNodeSizes::Find(UEdGraphNode* Node)
{
	const uint32 Key = SizeKey(Node); FNodeSize& S = Known.FindOrAdd(Node); if (S.Key == Key && S.Width > 0) return S;
	if (Known.Num() > 20000) { Known.Reset(); return Find(Node); }
	FNodeSize New; if (!Measure(Node, New)) New = Estimate(Node);
	New.Key = Key; New.Above = BubbleHeight(Node); S = MoveTemp(New); return S;
}

FGraphCopy Copy(UEdGraph* Graph, const TSet<UEdGraphNode*>* Only, bool bTitles)
{
	FGraphCopy C; TMap<const UEdGraphPin*, int32> PinAt; TMap<FName, int32> EventAt; const FString LockWord = GetDefault<UUnspaghettiSettings>()->LockWord;
	auto Text = [](const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); };
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (!Node || (Only && !Only->Contains(Node)) || IsOurPoint(Node)) continue;
		unspaghetti::Node N; N.x = Node->NodePosX; N.y = Node->NodePosY; float Above = 0; const UEdGraphNode_Comment* Box = Cast<UEdGraphNode_Comment>(Node);
		if (Box)
		{
			N.comment = true; N.ours = IsOurBox(Node); N.w = FMath::Max(Box->NodeWidth, 60); N.h = FMath::Max(Box->NodeHeight, 40); N.font = Box->GetFontSize(); N.title = Text(Box->NodeComment); N.locked = !LockWord.IsEmpty() && Box->NodeComment.Contains(LockWord);
			C.Core.addNode(N); C.Nodes.Add(Node); C.Above.Add(0); continue;
		}
		const FNodeSize& Size = FNodeSizes::Get().Find(Node); Above = Size.Above; N.y -= Above; N.w = Size.Width; N.h = Size.Height + Above; N.reroute = IsReroute(Node);
		const UK2Node_Tunnel* Tunnel = ExactCast<UK2Node_Tunnel>(Node); N.entry = Node->IsA<UK2Node_FunctionEntry>() || (Tunnel && Tunnel->bCanHaveOutputs); N.rank = RankOf(Node);
		N.event = !N.entry && (Node->IsA<UK2Node_Event>() || N.rank == unspaghetti::Rank::Input || N.rank == unspaghetti::Rank::Bound); if (Tunnel && !N.entry) N.rank = unspaghetti::Rank::Other;
		N.splitter = HasList(Node, N.rank);
		if (bTitles) { if (N.event) { N.title = Text(EventTitle(Node, N.rank)); FString S = ShortTitle(Node); S.RemoveFromStart(TEXT("Event ")); N.gist = Text(S); } else N.gist = Text(Gist(Node)); }
		if (const UK2Node_CustomEvent* Custom = Cast<UK2Node_CustomEvent>(Node)) EventAt.Add(Custom->CustomFunctionName, C.Nodes.Num());
		const int32 At = C.Core.addNode(N); C.Nodes.Add(Node); C.Above.Add(Above);
		// Pins that are not shown (hidden, or folded away) still carry connections: they start in the middle of the title.
		TArray<TPair<float, UEdGraphPin*>, TInlineAllocator<16>> Order;
		for (UEdGraphPin* Pin : Node->Pins) { float Y = -1; for (const TPair<FGuid, float>& P : Size.Pins) if (P.Key == Pin->PinId) { Y = P.Value; break; } Order.Emplace(Y, Pin); }
		Order.StableSort([](const TPair<float, UEdGraphPin*>& A, const TPair<float, UEdGraphPin*>& B) { return A.Key < B.Key; });
		for (const TPair<float, UEdGraphPin*>& P : Order)
		{
			const bool bShown = P.Key >= 0; const FString Label = bTitles && N.splitter && P.Value->Direction == EGPD_Output ? OutputTitle(P.Value) : FString();
			const int32 I = C.Core.addPin(At, P.Value->Direction == EGPD_Output, IsExec(P.Value), Above + (bShown ? P.Key : FMath::Min(14.0f, Size.Height / 2)), Text(Label));
			C.Core.pins[I].hidden = !bShown || P.Value->PinName == TEXT("OutputDelegate"); C.Pins.Add(P.Value); PinAt.Add(P.Value, I);
		}
	}
	// Without an execution line the graph is read from its outputs: a material, an animation pose, a sound, a calculation.
	C.Core.flow = true; for (const unspaghetti::Node& N : C.Core.nodes) if (N.event || N.entry) C.Core.flow = false;
	for (const unspaghetti::Pin& P : C.Core.pins) if (P.exec) C.Core.flow = false;
	if (C.Core.flow && KindOf(Graph) != EGraphKind::Blueprint) for (int32 I = 0; I < C.Nodes.Num(); ++I) if (!C.Core.nodes[I].comment) C.Core.nodes[I].entry = IsOutput(C.Nodes[I]);
	for (int32 I = 0; I < C.Pins.Num(); ++I) if (C.Pins[I]->Direction == EGPD_Output) for (const UEdGraphPin* To : Links(C.Pins[I])) if (const int32* At = PinAt.Find(To))
	{
		unspaghetti::Route Way; Way.wire = C.Core.addWire(I, *At); Way.points = PointsBetween(C.Pins[I], To); if (!Way.points.empty()) C.Points.push_back(MoveTemp(Way));
	}
	if (bTitles) for (int32 I = 0; I < C.Nodes.Num(); ++I) if (const UK2Node_CallFunction* Call = Cast<UK2Node_CallFunction>(C.Nodes[I])) if (Call->FunctionReference.IsSelfContext()) if (const int32* At = EventAt.Find(Call->FunctionReference.GetMemberName())) C.Core.nodes[I].calls = *At;
	return C;
}

FString ToText(const FGraphCopy& Copy, bool bNames)
{
	FString T = Copy.Core.flow ? TEXT("graph flow\n") : TEXT("graph\n"); auto Name = [bNames](const std::string& S, const TCHAR* Instead, int32 I) { return bNames ? FString(UTF8_TO_TCHAR(S.c_str())).Replace(TEXT("\t"), TEXT(" ")).Replace(TEXT("\r"), TEXT("")).Replace(TEXT("\n"), TEXT(" ")) : S.empty() ? FString() : FString::Printf(TEXT("%s %d"), Instead, I); };
	int32 I = 0;
	for (const unspaghetti::Node& N : Copy.Core.nodes)
	{
		FString Flags; for (const TPair<bool, TCHAR>& F : {TPair<bool, TCHAR>(N.comment, 'c'), {N.event, 'e'}, {N.entry, 'f'}, {N.splitter, 's'}, {N.reroute, 'r'}, {N.locked, 'l'}, {N.ours, 'o'}}) if (F.Key) Flags += F.Value;
		T += FString::Printf(TEXT("node %.1f %.1f %.1f %.1f %s %d %d %.0f\t%s\t%s\n"), N.x, N.y, N.w, N.h, Flags.IsEmpty() ? TEXT("-") : *Flags, int32(N.rank), N.calls, N.font, *Name(N.title, N.comment ? TEXT("Comment") : TEXT("Event"), I), *Name(N.gist, TEXT("Step"), I)); ++I;
	}
	for (const unspaghetti::Pin& P : Copy.Core.pins)
	{
		FString Flags; if (P.out) Flags += 'o'; if (P.exec) Flags += 'x'; if (P.hidden) Flags += 'h';
		T += FString::Printf(TEXT("pin %d %s %.1f\t%s\n"), P.node, Flags.IsEmpty() ? TEXT("-") : *Flags, P.y, *Name(P.label, TEXT("Output"), P.node));
	}
	for (const unspaghetti::Wire& W : Copy.Core.wires) T += FString::Printf(TEXT("wire %d %d\n"), W.from, W.to);
	return T + TEXT("end\n");
}

bool IsOurBox(const UEdGraphNode* Node) { return Node && Node->IsA<UEdGraphNode_Comment>() && Node->NodeGuid.A == MarkA && Node->NodeGuid.D == MarkD && Node->NodeGuid.B == FCrc::StrCrc32(*Node->NodeComment); }
void MarkAsOurs(UEdGraphNode_Comment* Box) { Box->NodeGuid = FGuid(MarkA, FCrc::StrCrc32(*Box->NodeComment), FGuid::NewGuid().C, MarkD); }
}
