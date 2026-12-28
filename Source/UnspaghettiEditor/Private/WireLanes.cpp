#include "WireLanes.h"

#include "Async/Async.h"
#include "BlueprintConnectionDrawingPolicy.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Editor.h"
#include "GraphEditor.h"
#include "GraphEditorSettings.h"
#include "GraphKinds.h"
#include "GraphReader.h"
#include "Misc/App.h"
#include "NodeFactory.h"
#include "Rendering/DrawElements.h"
#include "SGraphNode.h"
#include "SGraphPanel.h"
#include "Styling/SlateBrush.h"
#include "UnspaghettiSettings.h"

namespace UnspaghettiEd
{
namespace
{
uint64 StateOf(const UEdGraph* Graph, uint32 Revision)
{
	uint64 H = 14695981039346656037ull ^ Revision; auto Mix = [&H](uint64 V) { H = (H ^ V) * 1099511628211ull; H ^= H >> 29; };
	for (const UEdGraphNode* Node : Graph->Nodes)
	{
		if (!Node) continue;
		Mix(reinterpret_cast<uint64>(Node)); Mix(uint64(uint32(Node->NodePosX)) << 32 | uint32(Node->NodePosY)); Mix(uint64(uint32(Node->NodeWidth)) << 32 | uint32(Node->NodeHeight)); Mix(uint64(Node->Pins.Num()) << 8 | uint64(Node->AdvancedPinDisplay));
		for (const UEdGraphPin* Pin : Node->Pins) if (Pin && Pin->Direction == EGPD_Output) for (const UEdGraphPin* To : Pin->LinkedTo) { Mix(reinterpret_cast<uint64>(Pin)); Mix(reinterpret_cast<uint64>(To)); }
	}
	return H;
}

/** Corner to corner line with round corners. */
void Round(const std::vector<unspaghetti::Point>& P, double Radius, TArray<FVector2f>& Out)
{
	auto Add = [&Out](double X, double Y) { Out.Emplace(float(X), float(Y)); }; Add(P[0].x, P[0].y);
	for (size_t I = 1; I + 1 < P.size(); ++I)
	{
		const FVector2D A(P[I - 1].x, P[I - 1].y), B(P[I].x, P[I].y), C(P[I + 1].x, P[I + 1].y); const double La = (A - B).Size(), Lc = (C - B).Size(), R = FMath::Min3(Radius, La / 2, Lc / 2);
		if (R < 1) { Add(B.X, B.Y); continue; }
		const FVector2D S = B + (A - B) * (R / La), E = B + (C - B) * (R / Lc); for (int32 K = 0; K <= 4; ++K) { const double T = K / 4.0; const FVector2D Q = S * (1 - T) * (1 - T) + B * 2 * T * (1 - T) + E * T * T; Add(Q.X, Q.Y); }
	}
	Add(P.back().x, P.back().y);
}

/** Set while the engine is asked how it would draw a graph without this plugin. */
bool bAskingEngine = false;

/** The wires of any other editor. Colour and thickness come from the object that the editor itself would have used. */
class FBorrowedPolicy : public FConnectionDrawingPolicy
{
public:
	FBorrowedPolicy(int32 BackLayer, int32 FrontLayer, float Zoom, const FSlateRect& Clip, FSlateWindowElementList& Elements, UEdGraph* Graph) : FConnectionDrawingPolicy(BackLayer, FrontLayer, Zoom, Clip, Elements), GraphObj(Graph)
	{
		{ const TGuardValue<bool> Guard(bAskingEngine, true); Own.Reset(FNodeFactory::CreateConnectionPolicy(Graph->GetSchema(), BackLayer, FrontLayer, Zoom, Clip, Elements, Graph)); }
		if (!Own.IsValid()) return;
		ArrowImage = Of(&FBorrowedPolicy::ArrowImage); MidpointImage = Of(&FBorrowedPolicy::MidpointImage); HoverDeemphasisDarkFraction = Of(&FBorrowedPolicy::HoverDeemphasisDarkFraction); ArrowRadius = Own->ArrowRadius; MidpointRadius = Own->MidpointRadius;
	}

	virtual void Draw(TMap<TSharedRef<SWidget>, FArrangedWidget>& Pins, FArrangedChildren& Nodes) override
	{
		// Once with nothing to draw: that is where an animation graph works out the weight of every pose, which it shows as the thickness of the wire.
		if (Own.IsValid()) { TMap<TSharedRef<SWidget>, FArrangedWidget> NoPins; FArrangedChildren NoNodes(EVisibility::Visible); Own->Draw(NoPins, NoNodes); }
		if (Own.IsValid()) { Of(&FBorrowedPolicy::HoveredPins) = HoveredPins; Of(&FBorrowedPolicy::LastHoverTimeEvent) = LastHoverTimeEvent; Of(&FBorrowedPolicy::PinGeometries) = &Pins; (Own.Get()->*&FBorrowedPolicy::BuildPinToPinWidgetMap)(Pins); }
		FConnectionDrawingPolicy::Draw(Pins, Nodes);
	}
	virtual void DetermineWiringStyle(UEdGraphPin* Out, UEdGraphPin* In, FConnectionParams& Params) override { if (Own.IsValid()) Own->DetermineWiringStyle(Out, In, Params); else FConnectionDrawingPolicy::DetermineWiringStyle(Out, In, Params); }
	/** A wire without a lane. The editor may draw more than the line itself, such as the attributes of a pose beside it. */
	virtual void DrawConnection(int32 Layer, const FWirePoint& Start, const FWirePoint& End, const FConnectionParams& Params) override
	{
		if (!Own.IsValid()) { FConnectionDrawingPolicy::DrawConnection(Layer, Start, End, Params); return; }
#if UE_VERSION_OLDER_THAN(5, 8, 0)
		Of(&FBorrowedPolicy::LocalMousePosition) = LocalMousePosition;
#else
		Of(&FBorrowedPolicy::AbsoluteMousePosition) = AbsoluteMousePosition;
#endif
		Of(&FBorrowedPolicy::SplineOverlapResult) = SplineOverlapResult; Own->DrawConnection(Layer, Start, End, Params); SplineOverlapResult = Of(&FBorrowedPolicy::SplineOverlapResult);
	}
	virtual TSharedPtr<IToolTip> GetConnectionToolTip(const SGraphPanel& Panel, const FGraphSplineOverlapResult& Overlap) const override { return Own.IsValid() ? Own->GetConnectionToolTip(Panel, Overlap) : FConnectionDrawingPolicy::GetConnectionToolTip(Panel, Overlap); }

protected:
	UEdGraph* GraphObj;

private:
	TUniquePtr<FConnectionDrawingPolicy> Own;
	template <typename T> T& Of(T FConnectionDrawingPolicy::* Member) { return Own.Get()->*Member; }
};

/** Draws the wires that have a lane, and leaves all others to the policy it is built on. */
template <class Super>
class TWires : public Super
{
	using Super::GraphObj; using Super::ZoomFactor; using Super::ClippingRect; using Super::DrawElementsList; using Super::Settings; using Super::SplineOverlapResult; using Super::BubbleImage; using Super::ArrowImage; using Super::ArrowRadius;
public:
	TWires(int32 BackLayer, int32 FrontLayer, float Zoom, const FSlateRect& Clip, FSlateWindowElementList& Elements, UEdGraph* Graph) : Super(BackLayer, FrontLayer, Zoom, Clip, Elements, Graph) {}

	virtual void Draw(TMap<TSharedRef<SWidget>, FArrangedWidget>& Pins, FArrangedChildren& Nodes) override
	{
		const UUnspaghettiSettings& S = *GetDefault<UUnspaghettiSettings>(); const TSharedPtr<SGraphEditor> Editor = GraphObj ? SGraphEditor::FindGraphEditorForGraph(GraphObj) : nullptr; const SGraphPanel* Panel = Editor.IsValid() ? Editor->GetGraphPanel() : nullptr;
		if (Panel)
		{
			Origin = FVector2f(Panel->GetPaintSpaceGeometry().LocalToAbsolute(FVector2D(Panel->GetViewOffset()) * -Panel->GetZoomAmount()));
			// The nodes that are drawn right now know it better: the same graph can be open in two tabs.
			for (int32 I = 0; I < Nodes.Num(); ++I) if (const UEdGraphNode* Node = StaticCastSharedRef<SGraphNode>(Nodes[I].Widget)->GetNodeObj()) { Origin = FVector2f(Nodes[I].Geometry.GetAbsolutePosition()) - FVector2f(float(Node->NodePosX), float(Node->NodePosY)) * ZoomFactor; break; }
			if (S.AreLanesDrawn()) Lanes = FLaneKeeper::Get().Find(GraphObj);
			if (S.bFollowSelection) { Faded = S.FadedWires; for (UObject* O : Editor->GetSelectedNodes()) if (UEdGraphNode* Node = Cast<UEdGraphNode>(O)) if (!Node->IsA<UEdGraphNode_Comment>()) { bFollow = true; for (const UEdGraphPin* Pin : Node->Pins) if (Pin) Follow(Pin); } }
		}
		Super::Draw(Pins, Nodes);
	}

	virtual void DetermineWiringStyle(UEdGraphPin* Out, UEdGraphPin* In, FConnectionParams& Params) override
	{
		Super::DetermineWiringStyle(Out, In, Params); if (!bFollow || !Out || !In || Params.bDrawBubbles) return;
		if (Followed.Contains({Out, In})) Params.WireThickness *= 1.6f; else Params.WireColor.A *= Faded;
	}

	/** The end points of a wire say nothing about where its lane runs, so the lane itself decides (see DrawConnection). */
	virtual bool IsConnectionCulled(const FArrangedWidget& Start, const FArrangedWidget& End) const override { return Lanes.IsValid() && Lanes->Lanes.Num() ? false : Super::IsConnectionCulled(Start, End); }

	virtual void DrawConnection(int32 Layer, const FWirePoint& Start, const FWirePoint& End, const FConnectionParams& Params) override
	{
		const FLane* Lane = Lanes.IsValid() && Params.AssociatedPin1 && Params.AssociatedPin2 ? Lanes->Lanes.Find({Params.AssociatedPin1, Params.AssociatedPin2}) : nullptr;
		if (!Lane) { if (InView(FBox2f(FVector2f(FMath::Min(Start.X, End.X), FMath::Min(Start.Y, End.Y)), FVector2f(FMath::Max(Start.X, End.X), FMath::Max(Start.Y, End.Y))), 420 * ZoomFactor)) Super::DrawConnection(Layer, Start, End, Params); return; }
		const FVector2f A(Start), B(End), From = OnScreen(Lane->Line[0]), To = OnScreen(Lane->Line.Last());
		// A node that is being dragged is not where its lane begins: the plain curve until the new lane is ready.
		const bool bStart = Fits(A, From), bEnd = Fits(B, To); if ((!bStart && !Away(Params.AssociatedPin1, A)) || (!bEnd && !Away(Params.AssociatedPin2, B))) { Super::DrawConnection(Layer, Start, End, Params); return; }
		if (!InView(FBox2f(OnScreen(Lane->Bounds.Min), OnScreen(Lane->Bounds.Max)), 8)) return;
		TArray<FVector2f> P; P.Reserve(Lane->Line.Num()); for (const FVector2f& Q : Lane->Line) P.Add(OnScreen(Q));
		// The first and last stretch are exactly level with the pin as it is drawn.
		if (bStart) { const float Y = P[0].Y; for (int32 I = 0; I < P.Num() && FMath::Abs(P[I].Y - Y) < 0.5f; ++I) P[I].Y = A.Y; P[0].X = A.X; }
		if (bEnd) { const float Y = P.Last().Y; for (int32 I = P.Num() - 1; I >= 0 && FMath::Abs(P[I].Y - Y) < 0.5f; --I) P[I].Y = B.Y; P.Last().X = B.X; }
		Hover(P, Params); FSlateDrawElement::MakeLines(DrawElementsList, Layer, FPaintGeometry(), P, ESlateDrawEffect::None, Params.WireColor, true, Params.WireThickness); if (Params.bDrawBubbles && BubbleImage) Bubbles(P, Layer, Params);
	}

private:
	TSharedPtr<const FGraphLanes> Lanes; FVector2f Origin = FVector2f::ZeroVector; TSet<TPair<const UEdGraphPin*, const UEdGraphPin*>> Followed; bool bFollow = false; float Faded = 1;

	/** Every stretch of the wires at this pin, on through reroute nodes to the next real node. */
	void Follow(const UEdGraphPin* Pin)
	{
		for (const UEdGraphPin* To : Pin->LinkedTo)
		{
			const UEdGraphNode* Node = To ? To->GetOwningNodeUnchecked() : nullptr; if (!Node) continue;
			const bool bOut = Pin->Direction == EGPD_Output; bool bKnown = false; Followed.Add({bOut ? Pin : To, bOut ? To : Pin}, &bKnown);
			if (!bKnown && IsReroute(Node)) for (const UEdGraphPin* Next : Node->Pins) if (Next && Next->Direction == Pin->Direction) Follow(Next);
		}
	}

	FVector2f OnScreen(const FVector2f& P) const { return Origin + P * ZoomFactor; }
	bool Fits(const FVector2f& Drawn, const FVector2f& Lane) const { return FMath::Abs(Drawn.X - Lane.X) < 26 * ZoomFactor + 3 && FMath::Abs(Drawn.Y - Lane.Y) < 7 * ZoomFactor + 2; }
	/** The editor does not lay out nodes outside the view and lets their wires begin at a corner. */
	bool Away(const UEdGraphPin* Pin, const FVector2f& Drawn) const
	{
		const UEdGraphNode* Node = Pin->GetOwningNodeUnchecked(); if (!Node) return false;
		const FVector2f Corner = OnScreen(FVector2f(float(Node->NodePosX), float(Node->NodePosY))); return !ClippingRect.ContainsPoint(FWirePoint(Drawn)) && FMath::Abs(Drawn.X - Corner.X) < 40 + 40 * ZoomFactor && FMath::Abs(Drawn.Y - Corner.Y) < 6 + 6 * ZoomFactor;
	}
	bool InView(const FBox2f& B, float Margin) const { return B.Max.X > ClippingRect.Left - Margin && B.Min.X < ClippingRect.Right + Margin && B.Max.Y > ClippingRect.Top - Margin && B.Min.Y < ClippingRect.Bottom + Margin; }

	/** Hovering, alt-click and double-click on a lane work as on the editor's own wires. */
	void Hover(const TArray<FVector2f>& P, const FConnectionParams& Params)
	{
		if (!Settings->bTreatSplinesLikePins) return;
#if UE_VERSION_OLDER_THAN(5, 8, 0)
		const FVector2f Mouse(this->LocalMousePosition);
#else
		const FVector2f Mouse = this->AbsoluteMousePosition;
#endif
		const float Near = FMath::Square(Settings->SplineHoverTolerance + Params.WireThickness * 0.5f), Close = FMath::Square(FMath::Sqrt(Near) + Settings->SplineCloseTolerance); float Best = FLT_MAX; FVector2f At = Mouse;
		for (int32 I = 0; I + 1 < P.Num(); ++I)
		{
			const FVector2f D = P[I + 1] - P[I]; const float L = D.SizeSquared(), T = L > 0 ? FMath::Clamp(FVector2f::DotProduct(Mouse - P[I], D) / L, 0.0f, 1.0f) : 0; const FVector2f Q = P[I] + D * T; const float Distance = (Mouse - Q).SizeSquared(); if (Distance < Best) { Best = Distance; At = Q; }
		}
		if (Best < Near) { if (Best < SplineOverlapResult.GetDistanceSquared()) SplineOverlapResult = FGraphSplineOverlapResult(Params.AssociatedPin1, Params.AssociatedPin2, Best, (P[0] - At).SizeSquared(), (P.Last() - At).SizeSquared(), true); }
		else if (Best < Close) SplineOverlapResult.SetCloseToSpline(true);
	}

	/** The running dots while a Blueprint is debugged. */
	void Bubbles(const TArray<FVector2f>& P, int32 Layer, const FConnectionParams& Params)
	{
		const float Spacing = 64 * ZoomFactor; const FVector2f Size = FVector2f(BubbleImage->ImageSize) * ZoomFactor * 0.2f * Params.WireThickness; float Next = FMath::Fmod(float(FPlatformTime::Seconds() - GStartTime) * 192 * ZoomFactor, Spacing);
		for (int32 I = 0; I + 1 < P.Num(); ++I) { const FVector2f D = P[I + 1] - P[I]; const float L = D.Size(); for (; Next < L; Next += Spacing) FSlateDrawElement::MakeBox(DrawElementsList, Layer, FPaintGeometry(FWirePoint(P[I] + D * (Next / L) - Size * 0.5f), FWirePoint(Size), ZoomFactor), BubbleImage, ESlateDrawEffect::None, Params.WireColor); Next -= L; }
	}
};
}

TWeakObjectPtr<UEdGraph> FWireFactory::LastDrawn;

FConnectionDrawingPolicy* FWireFactory::CreateConnectionPolicy(const UEdGraphSchema* Schema, int32 BackLayer, int32 FrontLayer, float Zoom, const FSlateRect& Clip, FSlateWindowElementList& Elements, UEdGraph* Graph) const
{
	const UUnspaghettiSettings& S = *GetDefault<UUnspaghettiSettings>(); if (bAskingEngine || (!S.AreLanesDrawn() && !S.bFollowSelection) || !DrawsLanes(Graph) || Graph->GetSchema() != Schema) return nullptr;
	const EGraphKind Kind = KindOf(Graph); if (Kind == EGraphKind::Blueprint) { LastDrawn = Graph; return new TWires<FKismetConnectionDrawingPolicy>(BackLayer, FrontLayer, Zoom, Clip, Elements, Graph); }
	if (!S.bLanesInOtherGraphs) return nullptr;
	LastDrawn = Graph; return new TWires<FBorrowedPolicy>(BackLayer, FrontLayer, Zoom, Clip, Elements, Graph);
}

FLaneKeeper& FLaneKeeper::Get() { static FLaneKeeper K; return K; }
void FLaneKeeper::Forget() { ++Revision; }
void FLaneKeeper::Stop() { if (Ticker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(Ticker); Ticker.Reset(); Graphs.Reset(); }

TSharedPtr<const FGraphLanes> FLaneKeeper::Find(UEdGraph* Graph)
{
	TSharedPtr<FGraphLanes>& L = Graphs.FindOrAdd(Graph); if (!L.IsValid()) L = MakeShared<FGraphLanes>();
	const double Now = FPlatformTime::Seconds(); L->LastSeen = Now; const uint64 State = StateOf(Graph, Revision); if (State != L->Wanted) { L->Wanted = State; L->WantedSince = Now; }
	if (L->Key != L->Wanted && !Ticker.IsValid()) Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FLaneKeeper::Tick));
	return L;
}

bool FLaneKeeper::Tick(float)
{
	const double Start = FPlatformTime::Seconds(); bool bWork = false;
	for (auto It = Graphs.CreateIterator(); It; ++It)
	{
		UEdGraph* Graph = It.Key().Get(); const TSharedPtr<FGraphLanes>& L = It.Value(); if (!Graph || Start - L->LastSeen > 600) { if (!L->bRunning) It.RemoveCurrent(); continue; }
		if (L->Key == L->Wanted) continue;
		bWork = true; if (L->bRunning || Start - L->WantedSince < 0.12) continue;      // wait until a drag comes to rest
		// Sizes come from real widgets. A few milliseconds per frame, so opening a big graph does not hang.
		bool bReady = true; for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (!Node || Node->IsA<UEdGraphNode_Comment>() || FNodeSizes::Get().IsKnown(Node)) continue;
			if (FPlatformTime::Seconds() - Start > 0.006) { bReady = false; break; }
			FNodeSizes::Get().Find(Node);
		}
		if (bReady) Launch(Graph, L);
	}
	if (!bWork) Ticker.Reset();
	return bWork;
}

static TMap<TPair<const UEdGraphPin*, const UEdGraphPin*>, FLane> Work(const FGraphCopy& C, const unspaghetti::Options& O, double Radius)
{
	TMap<TPair<const UEdGraphPin*, const UEdGraphPin*>, FLane> Found;
	for (const unspaghetti::Route& R : unspaghetti::route(C.Core, O))
	{
		const unspaghetti::Wire& W = C.Core.wires[R.wire]; FLane Lane; const unspaghetti::Point A = unspaghetti::wireStart(C.Core, W), B = unspaghetti::wireEnd(C.Core, W);
		if (O.wires == unspaghetti::Wires::Straight) { std::vector<unspaghetti::Point> P{A}; P.insert(P.end(), R.points.begin(), R.points.end()); P.push_back(B); Round(P, Radius, Lane.Line); }
		else for (const unspaghetti::Point& P : unspaghetti::drawn(A, B, R.points, O.wires)) Lane.Line.Emplace(float(P.x), float(P.y));
		for (const FVector2f& P : Lane.Line) Lane.Bounds += P;
		Found.Add({C.Pins[W.from], C.Pins[W.to]}, MoveTemp(Lane));
	}
	return Found;
}

void FLaneKeeper::Now(UEdGraph* Graph)
{
	const UUnspaghettiSettings& S = *GetDefault<UUnspaghettiSettings>(); if (!S.AreLanesDrawn() || !DrawsLanes(Graph)) return;
	TSharedPtr<FGraphLanes>& L = Graphs.FindOrAdd(Graph); if (!L.IsValid()) L = MakeShared<FGraphLanes>();
	const uint64 State = StateOf(Graph, Revision); L->LastSeen = FPlatformTime::Seconds(); L->Wanted = State; if (L->Key == State) return;
	L->Lanes = Work(Copy(Graph, nullptr, false), ToOptions(S), S.CornerRadius); L->Key = State;
}

void FLaneKeeper::Launch(UEdGraph* Graph, const TSharedPtr<FGraphLanes>& L)
{
	const UUnspaghettiSettings& S = *GetDefault<UUnspaghettiSettings>(); L->bRunning = true;
	TSharedRef<FGraphCopy> C = MakeShared<FGraphCopy>(Copy(Graph, nullptr, false)); C->Nodes.Reset(); const unspaghetti::Options O = ToOptions(S); const double Radius = S.CornerRadius; const uint64 Key = L->Wanted; const TWeakObjectPtr<UEdGraph> Weak(Graph); const TWeakPtr<FGraphLanes> Target(L);
	Async(EAsyncExecution::ThreadPool, [C, O, Radius, Key, Weak, Target]()
	{
		TMap<TPair<const UEdGraphPin*, const UEdGraphPin*>, FLane> Found = Work(*C, O, Radius);
		AsyncTask(ENamedThreads::GameThread, [Found = MoveTemp(Found), Key, Weak, Target]() mutable
		{
			const TSharedPtr<FGraphLanes> Lanes = Target.Pin(); if (!Lanes.IsValid()) return;
			Lanes->bRunning = false; Lanes->Lanes = MoveTemp(Found); Lanes->Key = Key;
			if (UEdGraph* Shown = Weak.Get()) if (const TSharedPtr<SGraphEditor> Editor = SGraphEditor::FindGraphEditorForGraph(Shown)) if (SGraphPanel* Panel = Editor->GetGraphPanel()) Panel->Invalidate(EInvalidateWidgetReason::Paint);
		});
	});
}
}
