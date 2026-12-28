// Tests inside the editor, with real editor windows and the real shortcuts:   UnrealEditor Project.uproject -ExecCmds="Automation RunTests Unspaghetti; Quit"
// Nothing is saved: the Blueprints and materials exist in memory only, and options that are switched are switched back.
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "BlueprintEditor.h"
#include "CompileOrder.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "Editor.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/InputKeyDelegateBinding.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Commands/UICommandList.h"
#include "Framework/Docking/TabManager.h"
#include "GameFramework/Actor.h"
#include "GraphEditor.h"
#include "GraphKinds.h"
#include "GraphReader.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_InputKey.h"
#include "K2Node_Knot.h"
#include "K2Node_MathExpression.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "LogicCheck.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "Picture.h"
#include "ReroutePoints.h"
#include "SGraphPanel.h"
#include "ScopedTransaction.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Tidier.h"
#include "ToolMenus.h"
#include "Toolkits/AssetEditorToolkit.h"
#include "UnspaghettiCommands.h"
#include "UnspaghettiSettings.h"
#include "UObject/UObjectIterator.h"
#include "WireLanes.h"

namespace UnspaghettiEd
{
namespace
{
typedef TMap<const UEdGraphNode*, FIntPoint> FPlaces;
FPlaces PlacesOf(const UEdGraph* Graph) { FPlaces P; for (const UEdGraphNode* N : Graph->Nodes) if (N && !IsOurBox(N) && !IsOurPoint(N)) P.Add(N, FIntPoint(int32(N->NodePosX), int32(N->NodePosY))); return P; }
bool Same(const FPlaces& A, const FPlaces& B) { return A.OrderIndependentCompareEqual(B); }
int32 BoxesIn(const UEdGraph* Graph) { int32 Count = 0; for (const UEdGraphNode* N : Graph->Nodes) Count += N && IsOurBox(N); return Count; }

/** An event with a row of steps, each with a value of its own, all of them on one pile. */
class FTestBlueprint
{
public:
	explicit FTestBlueprint(int32 Steps)
	{
		UPackage* Package = CreatePackage(*MakeUniqueObjectName(nullptr, UPackage::StaticClass(), TEXT("/Temp/UnspaghettiTest")).ToString()); Package->SetFlags(RF_Transient);
		Blueprint = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), Package, TEXT("BP_UnspaghettiTest"), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass()); Blueprint->AddToRoot();
		Graph = FBlueprintEditorUtils::FindEventGraph(Blueprint); if (!Graph) return;
		FGraphNodeCreator<UK2Node_Event> Maker(*Graph); Event = Maker.CreateNode(false); Event->EventReference.SetExternalMember(TEXT("ReceiveBeginPlay"), AActor::StaticClass()); Event->bOverrideFunction = true; Maker.Finalize();
		UEdGraphPin* From = Event->FindPin(UEdGraphSchema_K2::PN_Then); for (int32 I = 0; I < Steps; ++I) From = AddStep(From);
	}
	~FTestBlueprint() { Close(); Blueprint->ClearFlags(RF_Standalone); Blueprint->RemoveFromRoot(); }

	UK2Node_CallFunction* Call(const UClass* Class, const TCHAR* Name) const { FGraphNodeCreator<UK2Node_CallFunction> Maker(*Graph); UK2Node_CallFunction* N = Maker.CreateNode(false); N->SetFromFunction(Class->FindFunctionByName(Name)); Maker.Finalize(); return N; }
	/** Print String with a text that two other nodes make. */
	UEdGraphPin* AddStep(UEdGraphPin* From)
	{
		const UEdGraphSchema* Schema = Graph->GetSchema(); UK2Node_CallFunction* Print = Call(UKismetSystemLibrary::StaticClass(), TEXT("PrintString")); UK2Node_CallFunction* Join = Call(UKismetStringLibrary::StaticClass(), TEXT("Concat_StrStr")); UK2Node_CallFunction* Upper = Call(UKismetStringLibrary::StaticClass(), TEXT("ToUpper"));
		Schema->TryCreateConnection(Upper->GetReturnValuePin(), Join->FindPinChecked(TEXT("A"))); Schema->TryCreateConnection(Join->GetReturnValuePin(), Print->FindPinChecked(TEXT("InString")));
		if (From) Schema->TryCreateConnection(From, Print->GetExecPin()); Last = Print; return Print->GetThenPin();
	}
	/** Opens the Blueprint editor on the event graph, as if somebody had clicked into it. */
	TSharedPtr<FBlueprintEditor> Open() const
	{
		UAssetEditorSubsystem* Editors = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>(); Editors->OpenEditorForAsset(Blueprint); const TSharedPtr<IBlueprintEditor> Editor = FKismetEditorUtilities::GetIBlueprintEditorForObject(Blueprint, false); if (!Editor.IsValid()) return nullptr;
		const TSharedPtr<FBlueprintEditor> Full = StaticCastSharedPtr<FBlueprintEditor>(Editor); const TSharedPtr<SGraphEditor> View = Full->OpenGraphAndBringToFront(Graph, true); if (View.IsValid()) FSlateApplication::Get().SetKeyboardFocus(View); return Full;
	}
	void Close() const { if (UAssetEditorSubsystem* Editors = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr) Editors->CloseAllEditorsForAsset(Blueprint); }

	UBlueprint* Blueprint = nullptr;
	UEdGraph* Graph = nullptr;
	UK2Node_Event* Event = nullptr;
	UK2Node_CallFunction* Last = nullptr;
};
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnspaghettiCommandsTest, "Unspaghetti.Editor.Commands", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FUnspaghettiCommandsTest::RunTest(const FString&)
{
	using namespace UnspaghettiEd;
	FTestBlueprint Test(6); if (!TestNotNull(TEXT("event graph"), Test.Graph)) return false;
	const TSharedPtr<FBlueprintEditor> Editor = Test.Open(); if (!TestTrue(TEXT("the Blueprint editor opens"), Editor.IsValid())) return false;
	if (!TestEqual(TEXT("the graph that has the focus"), Editor->GetFocusedGraph(), Test.Graph)) return false;
	const FUnspaghettiCommands& C = FUnspaghettiCommands::Get(); const TSharedRef<FUICommandList> Keys = Editor->GetToolkitCommands(); UEdGraph* Graph = Test.Graph;
	auto Press = [&Keys](const FKey& Key, bool bShift) { return Keys->ProcessCommandBindings(Key, FModifierKeysState(bShift, false, true, false, true, false, false, false, false), false); };
	auto Do = [&Keys](const TSharedPtr<FUICommandInfo>& Command) { return Keys->CanExecuteAction(Command.ToSharedRef()) && Keys->ExecuteAction(Command.ToSharedRef()); };
	const FPlaces Pile = PlacesOf(Graph); const FString Program = Disassemble(Test.Blueprint); auto SameProgram = [&](const TCHAR* After) { const FProgramCheck R = ComparePrograms(Test.Blueprint, Program, Disassemble(Test.Blueprint)); TestTrue(FString::Printf(TEXT("the program after %s: %s"), After, *R.Text), R.bSame); };

	// Ctrl+Alt+T
	TestTrue(TEXT("nothing to put back yet"), !Do(C.RestoreLayout)); TestTrue(TEXT("Ctrl+Alt+T is known"), Press(EKeys::T, false)); const FPlaces Tidy1 = PlacesOf(Graph); const int32 Boxes = BoxesIn(Graph);
	TestFalse(TEXT("Ctrl+Alt+T moves the nodes"), Same(Pile, Tidy1)); TestTrue(TEXT("Ctrl+Alt+T draws a box"), Boxes > 0); TestEqual(TEXT("nodes on top of each other"), Check(Graph).OverlapsBefore, 0); SameProgram(TEXT("a tidy"));
	TestTrue(TEXT("undo"), GEditor->UndoTransaction()); TestTrue(TEXT("undo puts every node back"), Same(PlacesOf(Graph), Pile)); TestEqual(TEXT("undo takes the boxes away"), BoxesIn(Graph), 0);
	TestTrue(TEXT("redo"), GEditor->RedoTransaction()); TestTrue(TEXT("redo tidies again"), Same(PlacesOf(Graph), Tidy1)); TestEqual(TEXT("redo brings the boxes"), BoxesIn(Graph), Boxes);
	TestTrue(TEXT("the old layout"), Do(C.RestoreLayout)); TestTrue(TEXT("the old layout is the pile"), Same(PlacesOf(Graph), Pile)); TestEqual(TEXT("and has no boxes"), BoxesIn(Graph), 0); SameProgram(TEXT("the old layout"));

	// Ctrl+Alt+Shift+T, with three nodes selected
	if (const TSharedPtr<SGraphEditor> View = SGraphEditor::FindGraphEditorForGraph(Graph))
	{
		View->ClearSelectionSet(); TSet<const UEdGraphNode*> Chosen = {Test.Last}; for (const UEdGraphPin* P : Test.Last->Pins) if (P->Direction == EGPD_Input && P->LinkedTo.Num()) Chosen.Add(P->LinkedTo[0]->GetOwningNode()); for (const UEdGraphNode* N : Chosen) View->SetNodeSelection(const_cast<UEdGraphNode*>(N), true);
		TestTrue(TEXT("Ctrl+Alt+Shift+T is known"), Press(EKeys::T, true)); int32 Moved = 0, Others = 0; const FPlaces Now = PlacesOf(Graph); for (const auto& P : Pile) (Chosen.Contains(P.Key) ? Moved : Others) += Now.FindRef(P.Key) != P.Value;
		TestTrue(TEXT("the selected nodes move"), Moved > 0); TestEqual(TEXT("the others stay"), Others, 0); GEditor->UndoTransaction();
		View->ClearSelectionSet(); View->SetNodeSelection(Test.Last, true); TestTrue(TEXT("tidy this event"), Do(C.TidyEvent)); TestFalse(TEXT("the event is tidy"), Same(PlacesOf(Graph), Pile)); GEditor->UndoTransaction(); View->ClearSelectionSet();
	}
	else AddError(TEXT("no view of the graph"));

	// The toolbar and the rest of the menu
	UToolMenu* Bar = UToolMenus::Get()->FindMenu(TEXT("AssetEditor.BlueprintEditor.ToolBar")); FToolMenuSection* Section = Bar ? Bar->FindSection(TEXT("Unspaghetti")) : nullptr;
	TestTrue(TEXT("the button and its menu"), Section && Section->FindEntry(TEXT("UnspaghettiTidy")) && Section->FindEntry(TEXT("UnspaghettiMore")));
	TestTrue(TEXT("tidy whole Blueprint"), Do(C.TidyBlueprint)); TestFalse(TEXT("the whole Blueprint is tidy"), Same(PlacesOf(Graph), Pile)); const FPlaces Tidy2 = PlacesOf(Graph);
	TestTrue(TEXT("check"), Do(C.CheckGraph)); TestTrue(TEXT("a check moves nothing"), Same(PlacesOf(Graph), Tidy2));
	UUnspaghettiSettings* S = GetMutableDefault<UUnspaghettiSettings>(); const bool bLanes = S->AreLanesDrawn(), bKeep = S->bTidyWhileIWork;
	TestTrue(TEXT("Ctrl+Alt+L is known"), Press(EKeys::L, false)); TestEqual(TEXT("Ctrl+Alt+L switches the lanes"), S->AreLanesDrawn(), !bLanes); Press(EKeys::L, false); TestEqual(TEXT("and back"), S->AreLanesDrawn(), bLanes);
	TestTrue(TEXT("tidy while I work"), Do(C.ToggleKeep)); TestEqual(TEXT("it is switched"), S->bTidyWhileIWork, !bKeep); Do(C.ToggleKeep); TestEqual(TEXT("and back again"), S->bTidyWhileIWork, bKeep);
	TestTrue(TEXT("reroute points"), Do(C.PointsIn)); TestTrue(TEXT("reroute points move nothing"), Same(PlacesOf(Graph), Tidy2)); SameProgram(TEXT("reroute points")); if (HasOurPoints(Graph)) Do(C.PointsOut); TestFalse(TEXT("reroute points are out"), HasOurPoints(Graph));
	const FString Picture = PictureFile(Graph), Text = FPaths::ChangeExtension(Picture, TEXT("txt")); IFileManager& Files = IFileManager::Get(); Files.Delete(*Picture); Files.Delete(*Text);
	TestTrue(TEXT("export"), Do(C.ExportGraph)); TestTrue(TEXT("the export is there"), Files.FileSize(*Text) > 0); Files.Delete(*Text);
	if (FApp::CanEverRender())
	{
		// The background of a graph is a dark grey, 38 of 255. A colour that is corrected twice comes out at about 105, one that is not corrected at 5.
		TestTrue(TEXT("picture"), Do(C.SavePicture)); FImage Image; if (TestTrue(TEXT("the picture is there"), FImageUtils::LoadImage(*Picture, Image))) { Image.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB); const int32 Grey = Image.AsBGRA8()[0].G; TestTrue(FString::Printf(TEXT("the picture has the colours of the editor, its corner is %d"), Grey), Grey > 20 && Grey < 60); }
		Files.Delete(*Picture);
	}
	TestTrue(TEXT("outline"), Do(C.OpenOutline)); const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->FindExistingLiveTab(FTabId(TEXT("UnspaghettiOutline"))); if (TestTrue(TEXT("the outline is open"), Tab.IsValid())) Tab->RequestCloseTab();
	SameProgram(TEXT("everything")); return true;
}

/** Two keys in one graph: reroute points would change the order in which Unreal binds them, so there are none, and the message says why. One key alone has no order. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnspaghettiInputOrderTest, "Unspaghetti.Editor.InputOrder", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FUnspaghettiInputOrderTest::RunTest(const FString&)
{
	using namespace UnspaghettiEd;
	FTestBlueprint Test(6); UEdGraph* Graph = Test.Graph; if (!TestNotNull(TEXT("event graph"), Graph)) return false;
	UUnspaghettiSettings* S = GetMutableDefault<UUnspaghettiSettings>(); const TGuardValue<bool> Keep(S->bKeepOrder, true); const TGuardValue<EUnspaghettiLanes> Lanes(S->Lanes, EUnspaghettiLanes::Points);
	auto Key = [&Test, Graph](const FKey& Which) { FGraphNodeCreator<UK2Node_InputKey> Maker(*Graph); UK2Node_InputKey* N = Maker.CreateNode(false); N->InputKey = Which; Maker.Finalize(); Test.AddStep(N->GetPressedPin()); };
	auto Bound = [&Test] { FString Keys; FKismetEditorUtilities::CompileBlueprint(Test.Blueprint); if (const UBlueprintGeneratedClass* Class = Cast<UBlueprintGeneratedClass>(Test.Blueprint->GeneratedClass)) for (const UDynamicBlueprintBinding* B : Class->DynamicBindingObjects) if (const UInputKeyDelegateBinding* K = Cast<UInputKeyDelegateBinding>(B)) for (const FBlueprintInputKeyDelegateBinding& D : K->InputKeyDelegateBindings) Keys += D.InputChord.Key.ToString() + TEXT(" "); return Keys; };
	Key(EKeys::F); TestFalse(TEXT("one key has no order"), PointsMoveInputs(Graph));
	Key(EKeys::G); Key(EKeys::H); TestTrue(TEXT("three keys have one"), PointsMoveInputs(Graph)); const FString Before = Bound(); TestEqual(TEXT("three keys are bound"), Before.Len(), 6);
	const FUnspaghettiReport In = SetPoints(Graph, true); TestTrue(TEXT("no points on demand"), In.bLeftAlone && !HasOurPoints(Graph)); TestTrue(TEXT("and the reason"), In.Message.Contains(TEXT("input events")));
	const FUnspaghettiReport Tidied = Tidy(Graph); TestTrue(TEXT("it is tidied all the same"), Tidied.bTidied); TestFalse(TEXT("no points from a tidy"), HasOurPoints(Graph)); TestTrue(TEXT("and the reason again"), Tidied.Message.Contains(TEXT("input events"))); TestEqual(TEXT("the keys are bound in the same order"), Bound(), Before);
	// The reason for all this: what one reroute node does that somebody puts in by hand.
	for (UEdGraphNode* N : TArray<UEdGraphNode*>(Graph->Nodes)) if (UK2Node_InputKey* First = Cast<UK2Node_InputKey>(N); First && First->InputKey == EKeys::F)
	{
		UEdGraphPin* From = First->GetPressedPin(); UEdGraphPin* To = From->LinkedTo[0]; FGraphNodeCreator<UK2Node_Knot> Maker(*Graph); UK2Node_Knot* Knot = Maker.CreateNode(false); Maker.Finalize();
		From->BreakLinkTo(To); Graph->GetSchema()->TryCreateConnection(From, Knot->GetInputPin()); Graph->GetSchema()->TryCreateConnection(Knot->GetOutputPin(), To); const FString Now = Bound(); TestEqual(TEXT("three keys are still bound"), Now.Len(), Before.Len());
		AddInfo(FString::Printf(TEXT("keys bound as %s, with one reroute node as %s"), *Before, *Now)); break;
	}
	const UEdGraph* Function = FBlueprintEditorUtils::CreateNewGraph(Test.Blueprint, TEXT("Other"), UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass()); FBlueprintEditorUtils::AddFunctionGraph<UClass>(Test.Blueprint, const_cast<UEdGraph*>(Function), true, nullptr);
	TestFalse(TEXT("a function is a list of its own"), PointsMoveInputs(Function));
	// Two random numbers in one step. One alone cannot swap with anything.
	FTestBlueprint Dice(3); const UEdGraphSchema* Schema = Dice.Graph->GetSchema(); UK2Node_CallFunction* Sum = Dice.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeVector2D")); UK2Node_CallFunction* Text = Dice.Call(UKismetStringLibrary::StaticClass(), TEXT("Conv_Vector2dToString"));
	Schema->TryCreateConnection(Sum->GetReturnValuePin(), Text->FindPinChecked(TEXT("InVec"))); UEdGraphPin* Into = Dice.Last->FindPinChecked(TEXT("InString")); Into->BreakAllPinLinks(); Schema->TryCreateConnection(Text->GetReturnValuePin(), Into);
	auto Roll = [&Dice, Schema, Sum](const TCHAR* Pin) { Schema->TryCreateConnection(Dice.Call(UKismetMathLibrary::StaticClass(), TEXT("RandomFloat"))->GetReturnValuePin(), Sum->FindPinChecked(Pin)); };
	Roll(TEXT("X")); TestFalse(TEXT("one random number"), ReadsTwoRandomNumbers(Dice.Graph)); Roll(TEXT("Y")); TestTrue(TEXT("two random numbers"), ReadsTwoRandomNumbers(Dice.Graph));
	const FUnspaghettiReport No = SetPoints(Dice.Graph, true); TestTrue(TEXT("no points for two random numbers, and the reason"), No.bLeftAlone && !HasOurPoints(Dice.Graph) && No.Message.Contains(TEXT("random numbers"))); return true;
}

/** The inside of a Math Expression node belongs to its formula: it is no graph to tidy, and it gets no reroute points. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnspaghettiFormulaTest, "Unspaghetti.Editor.Formula", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FUnspaghettiFormulaTest::RunTest(const FString&)
{
	using namespace UnspaghettiEd;
	FTestBlueprint Test(3); UEdGraph* Graph = Test.Graph; if (!TestNotNull(TEXT("event graph"), Graph)) return false;
	FGraphNodeCreator<UK2Node_MathExpression> Maker(*Graph); UK2Node_MathExpression* Node = Maker.CreateNode(false); Maker.Finalize(); Node->OnRenameNode(TEXT("(a + b) * (a - b) / 2")); UEdGraph* Inside = Node->BoundGraph;
	if (!TestNotNull(TEXT("the inside"), Inside)) return false;
	TestTrue(TEXT("Unreal has built nodes from the formula"), Inside->Nodes.Num() > 3); TestTrue(TEXT("the event graph is on the list"), GraphsOf(Test.Blueprint).Contains(Graph)); TestFalse(TEXT("the inside is not"), GraphsOf(Test.Blueprint).Contains(Inside));
	const FPlaces Was = PlacesOf(Inside); const FUnspaghettiReport In = SetPoints(Inside, true), Tidied = Tidy(Inside); TestTrue(TEXT("no points, and the reason"), !In.bTidied && In.Message.Contains(TEXT("formula"))); TestTrue(TEXT("no tidy, and the reason"), !Tidied.bTidied && Tidied.Message.Contains(TEXT("formula")));
	TestTrue(TEXT("nothing has moved"), Same(PlacesOf(Inside), Was)); TestTrue(TEXT("the event graph is tidied all the same"), Tidy(Graph).bTidied); return true;
}

/** UE 5.9 logs an error whenever a change in a material function is undone, also when somebody cut one wire by hand. Its data is still there. */
class FTestWithoutMaterialLog : public FAutomationTestBase
{
public:
	using FAutomationTestBase::FAutomationTestBase;
	virtual bool ShouldCaptureLogCategory(const FName& Category) const override { return Category != TEXT("LogMaterial"); }
};

/** Graphs without a Blueprint, from the engine's own content: materials, sounds, Niagara modules, MetaSounds. Each one is opened in its editor, tidied with the shortcut and put back. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FUnspaghettiOtherGraphsTest, FTestWithoutMaterialLog, "Unspaghetti.Editor.OtherGraphs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FUnspaghettiOtherGraphsTest::RunTest(const FString&)
{
	using namespace UnspaghettiEd;
	TestTrue(TEXT("lanes are switched on, also outside Blueprints"), GetDefault<UUnspaghettiSettings>()->AreLanesDrawn() && GetDefault<UUnspaghettiSettings>()->bLanesInOtherGraphs);
	UAssetEditorSubsystem* Editors = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>(); TSet<EGraphKind> Kinds; TSet<const UEdGraph*> Seen;
	for (const TCHAR* Path : {TEXT("/Engine/EngineSky/M_Sky_Panning_Clouds2"), TEXT("/Engine/MapTemplates/Sky/M_Procedural_Sky_MASTER02"), TEXT("/Engine/OpenWorldTemplate/LandscapeMaterial/M_ProcGrid"), TEXT("/Engine/Functions/Engine_MaterialFunctions01/Texturing/WorldAlignedTexture"), TEXT("/Engine/Functions/Engine_MaterialFunctions01/Texturing/ParallaxOcclusionMapping"),
		TEXT("/Engine/Functions/Engine_MaterialFunctions02/Texturing/FlipBook"), TEXT("/Engine/EditorSounds/GamePreview/StartPlayInEditor_Cue"), TEXT("/Engine/EditorSounds/Notifications/CompileSuccess_Cue"), TEXT("/Niagara/Modules/Solvers/SolveForcesAndVelocity"), TEXT("/Niagara/Modules/Spawn/Location/CurlNoiseLocation"), TEXT("/Metasound/DefaultAssets/Sources/MSS_PlayRandom_Loop")})
	{
		const FString Name = FPackageName::GetShortName(Path); UObject* Asset = FPackageName::DoesPackageExist(Path) ? LoadObject<UObject>(nullptr, *(FString(Path) + TEXT(".") + Name)) : nullptr; if (!Asset) { AddInfo(Name + TEXT(" is not in this engine")); continue; }
		auto Is = [&](const TCHAR* What) { return FString::Printf(TEXT("%s: %s"), *Name, What); };
		const bool bWasDirty = Asset->GetPackage()->IsDirty(); Editors->OpenEditorForAsset(Asset); IAssetEditorInstance* Open = Editors->FindEditorForAsset(Asset, false); if (!TestNotNull(Is(TEXT("its editor opens")), Open)) continue;
		// The material editor works on a copy of the material, so its graph is found by the window that shows it. (The default materials of the engine are not in the list: Unreal asks a question before it opens one.)
		UEdGraph* Graph = nullptr; TSharedPtr<SGraphEditor> View; for (TObjectIterator<UEdGraph> It; It && !Graph; ++It) if (IsValid(*It) && !Seen.Contains(*It) && KindOf(*It) != EGraphKind::Blueprint && Supports(*It)) if ((View = SGraphEditor::FindGraphEditorForGraph(*It)).IsValid()) Graph = *It;
		if (TestNotNull(Is(TEXT("its graph is open")), Graph))
		{
			Seen.Add(Graph); Kinds.Add(KindOf(Graph)); FSlateApplication::Get().Tick(); FSlateApplication::Get().SetKeyboardFocus(StaticCastSharedRef<SWidget>(View->GetGraphPanel()->AsShared())); TestTrue(Is(TEXT("the graph that was clicked last")), FLastGraph::Get().Find() == Graph);
			// Unreal asks its own editors for the wires too. Being asked at all is not a matter of course.
			FWireFactory::LastDrawn = nullptr; FSlateApplication::Get().Tick(); TestEqual(Is(TEXT("wires on lanes")), FWireFactory::LastDrawn.Get() == Graph, DrawsLanes(Graph));
			const FUnspaghettiReport Now = Check(Graph); const FPlaces Was = PlacesOf(Graph); const TSharedRef<FUICommandList> Keys = static_cast<FAssetEditorToolkit*>(Open)->GetToolkitCommands();
			TestTrue(Is(TEXT("Ctrl+Alt+T is known")), Keys->ProcessCommandBindings(EKeys::T, FModifierKeysState(false, false, true, false, true, false, false, false, false), false));
			const FPlaces Tidy1 = PlacesOf(Graph); const FUnspaghettiReport Then = Check(Graph); AddInfo(FString::Printf(TEXT("%s: %d nodes, score %d -> %d, overlaps %d -> %d, hidden wires %d -> %d"), *Name, Now.Nodes, Now.ScoreBefore, Then.ScoreBefore, Now.OverlapsBefore, Then.OverlapsBefore, Now.HiddenWiresBefore, Then.HiddenWiresBefore));
			TestEqual(Is(TEXT("nodes on top of each other")), Then.OverlapsBefore, 0); TestEqual(Is(TEXT("nodes")), Tidy1.Num(), Was.Num()); TestEqual(Is(TEXT("wires")), Then.Wires, Now.Wires); TestTrue(Is(TEXT("the score is hardly worse")), Then.ScoreBefore + 5 >= Now.ScoreBefore); TestEqual(Is(TEXT("the score that was promised")), Then.ScoreBefore, Now.ScoreAfter);
			if (!Same(Was, Tidy1))
			{
				// A frame in between, as when somebody presses the keys: an undo builds the nodes on the screen anew, and a MetaSound can only be moved by them.
				TestTrue(Is(TEXT("undo")), GEditor->UndoTransaction() && Same(PlacesOf(Graph), Was)); FSlateApplication::Get().Tick(); TestTrue(Is(TEXT("redo")), GEditor->RedoTransaction() && Same(PlacesOf(Graph), Tidy1)); FSlateApplication::Get().Tick();
				TestTrue(Is(TEXT("the old layout can be put back")), RestoreLayout(Graph)); TestTrue(Is(TEXT("the old layout")), Same(PlacesOf(Graph), Was)); TestEqual(Is(TEXT("boxes after that")), BoxesIn(Graph), 0);
			}
		}
		Asset->GetPackage()->SetDirtyFlag(bWasDirty); Open->CloseWindow(EAssetEditorCloseReason::AssetForceDeleted);
	}
	TestTrue(TEXT("materials were tidied"), Kinds.Contains(EGraphKind::Material)); TestTrue(TEXT("sounds were tidied"), Kinds.Contains(EGraphKind::Sound)); return true;
}

/** The lanes of an animation graph. Unreal watches the preview in it from the start, and shows the weight of every pose on the wires. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnspaghettiAnimationTest, "Unspaghetti.Editor.Animation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FUnspaghettiAnimationTest::RunTest(const FString&)
{
	using namespace UnspaghettiEd;
	UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, TEXT("/Engine/Tutorial/SubEditors/TutorialAssets/Character/TutorialTPP_AnimBlueprint.TutorialTPP_AnimBlueprint")); if (!Blueprint) { AddInfo(TEXT("this engine has no animation Blueprint of its own")); return true; }
	UAssetEditorSubsystem* Editors = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>(); const bool bWasDirty = Blueprint->GetPackage()->IsDirty(); Editors->OpenEditorForAsset(Blueprint);
	TArray<UEdGraph*> Graphs; Blueprint->GetAllGraphs(Graphs); UEdGraph** Graph = Graphs.FindByPredicate([](const UEdGraph* G) { return KindOf(G) == EGraphKind::Animation && Supports(G); });
	if (const TSharedPtr<IBlueprintEditor> Editor = FKismetEditorUtilities::GetIBlueprintEditorForObject(Blueprint, false); TestTrue(TEXT("its editor opens"), Editor.IsValid()) && TestNotNull(TEXT("an animation graph"), Graph))
	{
		StaticCastSharedPtr<FBlueprintEditor>(Editor)->OpenGraphAndBringToFront(*Graph, true); FWireFactory::LastDrawn = nullptr; FSlateApplication::Get().Tick();
		AddInfo(FString::Printf(TEXT("%s: %d nodes, being watched: %s"), *(*Graph)->GetName(), (*Graph)->Nodes.Num(), *GetNameSafe(Blueprint->GetObjectBeingDebugged()))); TestTrue(TEXT("wires on lanes"), FWireFactory::LastDrawn.Get() == *Graph);
	}
	Blueprint->GetPackage()->SetDirtyFlag(bWasDirty); Editors->CloseAllEditorsForAsset(Blueprint); return true;
}

/** Tidy while I work, with real time passing: a wire sets it off after a moment of rest, a node without a wire and an undo do not. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnspaghettiWhileYouWorkTest, "Unspaghetti.Editor.WhileYouWork", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FUnspaghettiWhileYouWorkTest::RunTest(const FString&)
{
	using namespace UnspaghettiEd;
	struct FState { FTestBlueprint Test{4}; bool bWas = GetDefault<UUnspaghettiSettings>()->bTidyWhileIWork; FPlaces Tidy, Added, Again; FString Program; ~FState() { GetMutableDefault<UUnspaghettiSettings>()->bTidyWhileIWork = bWas; } };
	const TSharedRef<FState> State = MakeShared<FState>(); UEdGraph* Graph = State->Test.Graph; if (!TestNotNull(TEXT("event graph"), Graph) || !TestTrue(TEXT("the Blueprint editor opens"), State->Test.Open().IsValid())) return false;
	const TSharedPtr<SGraphEditor> View = SGraphEditor::FindGraphEditorForGraph(Graph); if (!TestTrue(TEXT("a view of the graph"), View.IsValid())) return false;
	TestTrue(TEXT("the graph is tidy at the start"), UnspaghettiEd::Tidy(Graph).bTidied); State->Tidy = PlacesOf(Graph); FSlateApplication::Get().Tick(); FSlateApplication::Get().SetKeyboardFocus(StaticCastSharedRef<SWidget>(View->GetGraphPanel()->AsShared()));
	TestTrue(TEXT("the graph that was clicked last"), FLastGraph::Get().Find() == Graph); GetMutableDefault<UUnspaghettiSettings>()->bTidyWhileIWork = true; const float Rest = GetDefault<UUnspaghettiSettings>()->RestBeforeTidy + 1.5f;
	auto Then = [this](float Seconds, TFunction<void()> Do) { AddCommand(new FDelayedFunctionLatentCommand(MoveTemp(Do), Seconds)); };

	// A node without a wire says nothing about where it belongs.
	Then(1, [this, State, Graph] { const FScopedTransaction Transaction(INVTEXT("a new node")); Graph->Modify(); State->Test.Call(UKismetSystemLibrary::StaticClass(), TEXT("GetGameName")); State->Added = PlacesOf(Graph); });
	Then(Rest, [this, State, Graph]
	{
		TestTrue(TEXT("a node without a wire sets nothing off"), Same(PlacesOf(Graph), State->Added));
		// One more step at the end of the event: three nodes that all start at 0, 0.
		{ const FScopedTransaction Transaction(INVTEXT("a new step")); Graph->Modify(); State->Test.Last->Modify(); State->Test.AddStep(State->Test.Last->GetThenPin()); } State->Added = PlacesOf(Graph); State->Program = Disassemble(State->Test.Blueprint);
	});
	Then(Rest, [this, State, Graph]
	{
		State->Again = PlacesOf(Graph); TestFalse(TEXT("the new step is tidied by itself"), Same(State->Again, State->Added)); TestTrue(TEXT("the first node of the event stays"), State->Again.FindRef(State->Test.Event) == State->Tidy.FindRef(State->Test.Event));
		TestTrue(TEXT("the new step has left its first place"), State->Again.FindRef(State->Test.Last) != State->Added.FindRef(State->Test.Last)); TestTrue(TEXT("it stands right of the event"), State->Again.FindRef(State->Test.Last).X > State->Again.FindRef(State->Test.Event).X);
		const FProgramCheck R = ComparePrograms(State->Test.Blueprint, State->Program, Disassemble(State->Test.Blueprint)); TestTrue(FString::Printf(TEXT("the program: %s"), *R.Text), R.bSame);
		TestTrue(TEXT("undo"), GEditor->UndoTransaction()); TestTrue(TEXT("one undo takes the tidy back"), Same(PlacesOf(Graph), State->Added));
	});
	Then(Rest, [this, State, Graph] { TestTrue(TEXT("and it does not come back by itself"), Same(PlacesOf(Graph), State->Added)); GetMutableDefault<UUnspaghettiSettings>()->bTidyWhileIWork = State->bWas; State->Test.Close(); });
	return true;
}

#endif
