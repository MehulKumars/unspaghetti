// Tests inside the editor, with real editor windows and the real shortcuts:   UnrealEditor Project.uproject -ExecCmds="Automation RunTests Unspaghetti; Quit"
// Nothing is saved: the Blueprints and materials exist in memory only, and options that are switched are switched back.
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "BlueprintEditor.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "Editor.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Commands/UICommandList.h"
#include "Framework/Docking/TabManager.h"
#include "GameFramework/Actor.h"
#include "GraphEditor.h"
#include "GraphKinds.h"
#include "GraphReader.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "LogicCheck.h"
#include "Misc/App.h"
#include "Picture.h"
#include "ReroutePoints.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Tidier.h"
#include "ToolMenus.h"
#include "UnspaghettiCommands.h"
#include "UnspaghettiSettings.h"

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
	if (FApp::CanEverRender()) { TestTrue(TEXT("picture"), Do(C.SavePicture)); TestTrue(TEXT("the picture is there"), Files.FileSize(*Picture) > 0); Files.Delete(*Picture); }
	TestTrue(TEXT("outline"), Do(C.OpenOutline)); const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->FindExistingLiveTab(FTabId(TEXT("UnspaghettiOutline"))); if (TestTrue(TEXT("the outline is open"), Tab.IsValid())) Tab->RequestCloseTab();
	SameProgram(TEXT("everything")); return true;
}

#endif
