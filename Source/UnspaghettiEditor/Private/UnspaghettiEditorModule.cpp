#include "UnspaghettiEditorModule.h"

#include "BlueprintEditorContext.h"
#include "BlueprintEditorModule.h"
#include "Editor.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "EdGraphUtilities.h"
#include "Engine/Blueprint.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/Notifications/NotificationManager.h"
#include "GraphEditor.h"
#include "GraphKinds.h"
#include "GraphReader.h"
#include "ISettingsModule.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Modules/ModuleManager.h"
#include "Picture.h"
#include "ReroutePoints.h"
#include "SUnspaghettiOutline.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Tidier.h"
#include "Toolkits/AssetEditorToolkit.h"
#include "ToolMenus.h"
#include "UnspaghettiCommands.h"
#include "UnspaghettiSettings.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "WireLanes.h"

#define LOCTEXT_NAMESPACE "Unspaghetti"

DEFINE_LOG_CATEGORY_STATIC(LogUnspaghetti, Log, All);

void FUnspaghettiCommands::RegisterCommands()
{
	UI_COMMAND(TidyGraph, "Tidy graph", "Tidy the graph that is open. One Ctrl+Z takes it back.", EUserInterfaceActionType::Button, FInputChord(EModifierKey::Control | EModifierKey::Alt, EKeys::T));
	UI_COMMAND(TidySelection, "Tidy selection", "Tidy only the selected nodes. Everything else stays where it is.", EUserInterfaceActionType::Button, FInputChord(EModifierKey::Control | EModifierKey::Alt | EModifierKey::Shift, EKeys::T));
	UI_COMMAND(TidyEvent, "Tidy this event", "Tidy everything that is connected to the selected node, for example one event.", EUserInterfaceActionType::Button, FInputChord());
	UI_COMMAND(TidyBlueprint, "Tidy whole Blueprint", "Tidy every event graph, function and macro of this Blueprint.", EUserInterfaceActionType::Button, FInputChord());
	UI_COMMAND(CheckGraph, "Check graph", "Score the graph from 0 to 100 without changing it.", EUserInterfaceActionType::Button, FInputChord());
	UI_COMMAND(RestoreLayout, "Put the old layout back", "Return to the layout from before the last tidy, even days later. Your changes to the logic stay.", EUserInterfaceActionType::Button, FInputChord());
	UI_COMMAND(ToggleLanes, "Wires on lanes", "Lead wires round the nodes instead of behind them. Only drawn, nothing is added to the Blueprint.", EUserInterfaceActionType::ToggleButton, FInputChord(EModifierKey::Control | EModifierKey::Alt, EKeys::L));
	UI_COMMAND(PointsIn, "Put in reroute points", "For people who open this Blueprint without Unspaghetti: real reroute nodes lead the hidden wires round the nodes. Nothing else moves. Later tidies renew them.", EUserInterfaceActionType::Button, FInputChord());
	UI_COMMAND(PointsOut, "Take out reroute points", "Take out the reroute nodes that Unspaghetti has put in. Your own stay.", EUserInterfaceActionType::Button, FInputChord());
	UI_COMMAND(SavePicture, "Save a picture", "Draw the whole graph into a PNG file in Saved/Unspaghetti/Pictures.", EUserInterfaceActionType::Button, FInputChord());
	UI_COMMAND(ExportGraph, "Export for a bug report", "Write sizes, positions and connections into a text file in Saved/Unspaghetti/Pictures. No names are included.", EUserInterfaceActionType::Button, FInputChord());
	UI_COMMAND(OpenOutline, "Outline", "A list of all events and sections. Click one to go there.", EUserInterfaceActionType::Button, FInputChord());
}

#if WITH_EDITOR
void UUnspaghettiSettings::PostEditChangeProperty(FPropertyChangedEvent& Event) { Super::PostEditChangeProperty(Event); UnspaghettiEd::FLaneKeeper::Get().Forget(); }
#endif

namespace UnspaghettiEd
{
namespace
{
const FName OutlineTab(TEXT("UnspaghettiOutline"));

UEdGraph* FocusedGraphOf(UBlueprint* Blueprint)
{
	if (!Blueprint) return nullptr;
	const TSharedPtr<IBlueprintEditor> Editor = FKismetEditorUtilities::GetIBlueprintEditorForObject(Blueprint, false); return Editor.IsValid() ? Editor->GetFocusedGraph() : nullptr;
}

void Say(const FString& Text, bool bGood, float Seconds = 6, const FString& File = FString())
{
	UE_LOG(LogUnspaghetti, Log, TEXT("%s"), *Text); FNotificationInfo Info(FText::FromString(Text)); Info.ExpireDuration = Seconds; Info.bUseLargeFont = false; Info.WidthOverride = 460.0f;
	if (!File.IsEmpty()) { Info.Hyperlink = FSimpleDelegate::CreateLambda([File] { FPlatformProcess::ExploreFolder(*File); }); Info.HyperlinkText = LOCTEXT("ShowFile", "Show the file"); }
	if (const TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info)) Item->SetCompletionState(bGood ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
}

TSet<UEdGraphNode*> SelectedIn(const UEdGraph* Graph)
{
	TSet<UEdGraphNode*> Set; if (const TSharedPtr<SGraphEditor> Editor = Graph ? SGraphEditor::FindGraphEditorForGraph(Graph) : nullptr) for (UObject* O : Editor->GetSelectedNodes()) if (UEdGraphNode* Node = Cast<UEdGraphNode>(O)) Set.Add(Node);
	return Set;
}

/** Everything that hangs together with the selected nodes, and the comment boxes that hold nothing else. */
TSet<UEdGraphNode*> Connected(const TSet<UEdGraphNode*>& From)
{
	TSet<UEdGraphNode*> Set; TArray<UEdGraphNode*> Next = From.Array();
	while (Next.Num()) { UEdGraphNode* Node = Next.Pop(); if (Set.Contains(Node)) continue; Set.Add(Node); for (const UEdGraphPin* P : Node->Pins) for (const UEdGraphPin* To : P->LinkedTo) if (To && To->GetOwningNodeUnchecked()) Next.Add(To->GetOwningNode()); }
	const UEdGraph* Graph = Set.Num() ? (*Set.CreateConstIterator())->GetGraph() : nullptr; if (!Graph) return Set;
	TArray<UEdGraphNode*> Boxes;
	for (UEdGraphNode* Box : Graph->Nodes)
	{
		if (!Box || !Box->IsA<UEdGraphNode_Comment>()) continue;
		int32 In = 0, Foreign = 0; for (const UEdGraphNode* N : Graph->Nodes) if (N && !N->IsA<UEdGraphNode_Comment>() && N->NodePosX >= Box->NodePosX && N->NodePosY >= Box->NodePosY && N->NodePosX < Box->NodePosX + Box->NodeWidth && N->NodePosY < Box->NodePosY + Box->NodeHeight) ++(Set.Contains(N) ? In : Foreign);
		if (In && !Foreign) Boxes.Add(Box);
	}
	Set.Append(Boxes); return Set;
}

void TidySome(UEdGraph* Graph, bool bConnected)
{
	TSet<UEdGraphNode*> Nodes = SelectedIn(Graph); if (bConnected) Nodes = Connected(Nodes);
	int32 Real = 0; for (const UEdGraphNode* Node : Nodes) Real += !Node->IsA<UEdGraphNode_Comment>() && !IsOurPoint(Node); if (Real < 2) { Say(TEXT("Select at least two nodes first."), false); return; }
	const FUnspaghettiReport R = Tidy(Graph, &Nodes); Say(R.Message, R.bTidied);
}

/** Materials, Niagara and sounds have no common way to ask for the open graph: it is the one that was clicked last. */
bool HasOtherGraph(const UObject* Asset)
{
	for (const UClass* C = Asset ? Asset->GetClass() : nullptr; C; C = C->GetSuperClass()) for (const TCHAR* Name : {TEXT("Material"), TEXT("MaterialFunction"), TEXT("SoundCue"), TEXT("NiagaraScript")}) if (C->GetName() == Name) return true;
	return false;
}

/** Without a Blueprint the commands work on the graph that was clicked last. */
void Bind(const TSharedRef<FUICommandList>& List, UBlueprint* Of)
{
	const TWeakObjectPtr<UBlueprint> Blueprint(Of); const bool bOther = !Of;
	const FUnspaghettiCommands& C = FUnspaghettiCommands::Get(); auto Graph = [Blueprint, bOther]() -> UEdGraph* { return bOther ? FLastGraph::Get().Find() : FocusedGraphOf(Blueprint.Get()); }; auto Ready = [Graph] { return Supports(Graph()); };
	List->MapAction(C.TidyGraph, FExecuteAction::CreateLambda([Graph] { const FUnspaghettiReport R = Tidy(Graph()); Say(R.Message, R.bTidied); }), FCanExecuteAction::CreateLambda(Ready));
	List->MapAction(C.TidySelection, FExecuteAction::CreateLambda([Graph] { TidySome(Graph(), false); }), FCanExecuteAction::CreateLambda(Ready));
	List->MapAction(C.TidyEvent, FExecuteAction::CreateLambda([Graph] { TidySome(Graph(), true); }), FCanExecuteAction::CreateLambda(Ready));
	if (!bOther) List->MapAction(C.TidyBlueprint, FExecuteAction::CreateLambda([Blueprint]
	{
		int32 Done = 0, Nodes = 0, Before = 0, After = 0; float Seconds = 0; FString Trouble; const TArray<FUnspaghettiReport> All = TidyAll(Blueprint.Get());
		for (const FUnspaghettiReport& R : All) { if (!R.bTidied) { Trouble += TEXT("\n") + R.Message; continue; } ++Done; Nodes += R.Nodes; Before += R.HiddenWiresBefore; After += R.HiddenWiresAfter; Seconds += R.Seconds; }
		Say(FString::Printf(TEXT("%d of %d graphs tidied, %d nodes in %.1f s. Hidden wires %d -> %d.%s"), Done, All.Num(), Nodes, Seconds, Before, After, *Trouble), Trouble.IsEmpty(), 10);
	}));
	List->MapAction(C.CheckGraph, FExecuteAction::CreateLambda([Graph] { Say(Check(Graph()).Message, true, 12); }), FCanExecuteAction::CreateLambda(Ready));
	List->MapAction(C.RestoreLayout, FExecuteAction::CreateLambda([Graph] { const bool bDone = RestoreLayout(Graph()); Say(bDone ? TEXT("The old layout is back.") : TEXT("The old layout could not be put back."), bDone); }), FCanExecuteAction::CreateLambda([Graph] { return HasOldLayout(Graph()); }));
	List->MapAction(C.ToggleLanes, FExecuteAction::CreateLambda([]
	{
		static EUnspaghettiLanes Last = EUnspaghettiLanes::Straight; UUnspaghettiSettings* S = GetMutableDefault<UUnspaghettiSettings>(); if (!S->AreLanesDrawn()) S->Lanes = Last; else { Last = S->Lanes; S->Lanes = EUnspaghettiLanes::Off; }
		S->SaveConfig(); FLaneKeeper::Get().Forget();
	}), FCanExecuteAction(), FIsActionChecked::CreateLambda([] { return GetDefault<UUnspaghettiSettings>()->AreLanesDrawn(); }));
	List->MapAction(C.PointsIn, FExecuteAction::CreateLambda([Graph] { const FUnspaghettiReport R = SetPoints(Graph(), true); Say(R.Message, R.bTidied); }), FCanExecuteAction::CreateLambda([Graph] { return KindOf(Graph()) == EGraphKind::Blueprint; }));
	List->MapAction(C.PointsOut, FExecuteAction::CreateLambda([Graph] { const FUnspaghettiReport R = SetPoints(Graph(), false); Say(R.Message, R.bTidied); }), FCanExecuteAction::CreateLambda([Graph] { return HasOurPoints(Graph()); }));
	List->MapAction(C.SavePicture, FExecuteAction::CreateLambda([Graph] { UEdGraph* G = Graph(); const FString File = PictureFile(G); const bool bDone = SavePicture(G, File, 1); Say(bDone ? TEXT("Picture saved.") : TEXT("The picture could not be saved."), bDone, 10, bDone ? File : FString()); }), FCanExecuteAction::CreateLambda(Ready));
	List->MapAction(C.ExportGraph, FExecuteAction::CreateLambda([Graph] { UEdGraph* G = Graph(); const FString File = FPaths::ChangeExtension(PictureFile(G), TEXT("txt")); const bool bDone = UUnspaghettiLibrary::ExportGraph(G, File, false); Say(bDone ? TEXT("Graph exported without names.") : TEXT("The graph could not be exported."), bDone, 10, bDone ? File : FString()); }), FCanExecuteAction::CreateLambda(Ready));
	List->MapAction(C.OpenOutline, FExecuteAction::CreateLambda([] { FGlobalTabmanager::Get()->TryInvokeTab(OutlineTab); }));
}

UBlueprint* BlueprintOf(const FToolMenuContext& Context) { const UBlueprintEditorToolMenuContext* C = Context.FindContext<UBlueprintEditorToolMenuContext>(); return C ? C->GetBlueprintObj() : nullptr; }

void FillMenu(UToolMenu* Menu)
{
	const TSharedRef<FUICommandList> List = MakeShared<FUICommandList>(); Bind(List, BlueprintOf(Menu->Context)); const FUnspaghettiCommands& C = FUnspaghettiCommands::Get();
	FToolMenuSection& Do = Menu->AddSection("Tidy", LOCTEXT("TidySection", "Tidy")); for (const TSharedPtr<FUICommandInfo>& I : {C.TidyGraph, C.TidySelection, C.TidyEvent, C.TidyBlueprint}) if (I != C.TidyBlueprint || BlueprintOf(Menu->Context)) Do.AddMenuEntryWithCommandList(I, List);
	FToolMenuSection& Look = Menu->AddSection("Look", LOCTEXT("LookSection", "Look")); for (const TSharedPtr<FUICommandInfo>& I : {C.CheckGraph, C.OpenOutline, C.ToggleLanes, C.SavePicture, C.ExportGraph}) Look.AddMenuEntryWithCommandList(I, List);
	if (BlueprintOf(Menu->Context)) { FToolMenuSection& Share = Menu->AddSection("Share", LOCTEXT("ShareSection", "For people without the plugin")); Share.AddMenuEntryWithCommandList(C.PointsIn, List); Share.AddMenuEntryWithCommandList(C.PointsOut, List); }
	FToolMenuSection& Back = Menu->AddSection("Back", LOCTEXT("BackSection", "Undo and options")); Back.AddMenuEntryWithCommandList(C.RestoreLayout, List);
	Back.AddMenuEntry("Options", LOCTEXT("Options", "Options..."), LOCTEXT("OptionsTip", "Spacing, boxes, colours, wires, safety."), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([] { FModuleManager::LoadModuleChecked<ISettingsModule>("Settings").ShowViewer("Editor", "Plugins", GetDefault<UUnspaghettiSettings>()->GetSectionName()); })));
}

class FUnspaghettiEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		if (IsRunningCommandlet() || !GIsEditor) return;
		FUnspaghettiCommands::Register(); FLastGraph::Get().Start();
		// The first factory that answers wins. Plugins start before the engine loads its animation, material and sound editors, so this one is asked
		// before theirs and can build the lanes on top of what they draw. That is why the module has to stay in the Default loading phase.
		Wires = MakeShared<FWireFactory>(); FEdGraphUtilities::RegisterVisualPinConnectionFactory(Wires);
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(OutlineTab, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&) { return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SUnspaghettiOutline)]; })).SetDisplayName(LOCTEXT("OutlineTab", "Unspaghetti Outline")).SetMenuType(ETabSpawnerMenuType::Hidden);
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FUnspaghettiEditorModule::AddMenus));
		// Shortcuts work wherever a Blueprint editor has the focus.
		FAssetEditorExtender Extender = FAssetEditorExtender::CreateLambda([](const TSharedRef<FUICommandList> List, const TArray<UObject*> Objects) { for (UObject* O : Objects) if (UBlueprint* Blueprint = Cast<UBlueprint>(O)) { Bind(List, Blueprint); break; } return MakeShared<FExtender>(); });
		ExtenderHandle = Extender.GetHandle(); FModuleManager::LoadModuleChecked<FBlueprintEditorModule>("Kismet").GetMenuExtensibilityManager()->GetExtenderDelegates().Add(MoveTemp(Extender));
		FAssetEditorExtender Others = FAssetEditorExtender::CreateLambda([](const TSharedRef<FUICommandList> List, const TArray<UObject*> Objects) { for (const UObject* O : Objects) if (HasOtherGraph(O)) { Bind(List, nullptr); break; } return MakeShared<FExtender>(); });
		OthersHandle = Others.GetHandle(); FAssetEditorToolkit::GetSharedMenuExtensibilityManager()->GetExtenderDelegates().Add(MoveTemp(Others));
	}

	virtual void ShutdownModule() override
	{
		if (!Wires.IsValid()) return;
		FLaneKeeper::Get().Stop(); FLastGraph::Get().Stop(); FEdGraphUtilities::UnregisterVisualPinConnectionFactory(Wires); Wires.Reset(); UToolMenus::UnRegisterStartupCallback(this); UToolMenus::UnregisterOwner(this);
		if (FSlateApplication::IsInitialized()) FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(OutlineTab);
		if (FBlueprintEditorModule* Kismet = FModuleManager::GetModulePtr<FBlueprintEditorModule>("Kismet")) if (Kismet->GetMenuExtensibilityManager().IsValid()) Kismet->GetMenuExtensibilityManager()->GetExtenderDelegates().RemoveAll([this](const FAssetEditorExtender& E) { return E.GetHandle() == ExtenderHandle; });
		if (const TSharedPtr<FExtensibilityManager> Shared = FAssetEditorToolkit::GetSharedMenuExtensibilityManager()) Shared->GetExtenderDelegates().RemoveAll([this](const FAssetEditorExtender& E) { return E.GetHandle() == OthersHandle; });
		FUnspaghettiCommands::Unregister();
	}

private:
	void AddMenus()
	{
		const FToolMenuOwnerScoped Owner(this);
		for (const TCHAR* Name : {TEXT("AssetEditor.BlueprintEditor.ToolBar"), TEXT("AssetEditor.WidgetBlueprintEditor.ToolBar"), TEXT("AssetEditor.AnimationBlueprintEditor.ToolBar"), TEXT("AssetEditor.MaterialEditor.ToolBar"), TEXT("AssetEditor.SoundCueEditor.ToolBar"), TEXT("AssetEditor.NiagaraScriptEditor.ToolBar")})
		{
			FToolMenuSection& Section = UToolMenus::Get()->ExtendMenu(Name)->FindOrAddSection("Unspaghetti");
			Section.AddEntry(FToolMenuEntry::InitToolBarButton("UnspaghettiTidy", FToolUIActionChoice(FToolMenuExecuteAction::CreateLambda([](const FToolMenuContext& Context) { UBlueprint* Blueprint = BlueprintOf(Context); const FUnspaghettiReport R = Tidy(Blueprint ? FocusedGraphOf(Blueprint) : FLastGraph::Get().Find()); Say(R.Message, R.bTidied); })), LOCTEXT("Tidy", "Unspaghetti"), LOCTEXT("TidyTip", "Tidy the open graph (Ctrl+Alt+T). One Ctrl+Z takes it back."), FSlateIcon(FAppStyle::GetAppStyleSetName(), "GraphEditor.AlignNodesLeft")));
			Section.AddEntry(FToolMenuEntry::InitComboButton("UnspaghettiMore", FUIAction(), FNewToolMenuDelegate::CreateStatic(&FillMenu), LOCTEXT("More", "Unspaghetti options"), LOCTEXT("MoreTip", "Tidy a selection or the whole Blueprint, check, restore, options."), FSlateIcon(), true));
		}
		// Blueprint nodes share a menu of their own, all others only the one of every graph.
		for (const TCHAR* Name : {TEXT("GraphEditor.GraphNodeContextMenu.K2Node"), TEXT("GraphEditor.GraphContextMenu.Common")}) UToolMenus::Get()->ExtendMenu(Name)->FindOrAddSection("Unspaghetti").AddDynamicEntry("Unspaghetti", FNewToolMenuSectionDelegate::CreateLambda([bBlueprints = FCString::Strstr(Name, TEXT("K2Node")) != nullptr](FToolMenuSection& Section)
		{
			const UGraphNodeContextMenuContext* C = Section.FindContext<UGraphNodeContextMenuContext>(); if (!C || !C->Node || !C->Graph || !Supports(C->Graph) || C->Graph->GetSchema()->IsA<UEdGraphSchema_K2>() != bBlueprints) return;
			const TWeakObjectPtr<UEdGraph> Graph(const_cast<UEdGraph*>(C->Graph.Get()));
			Section.AddMenuEntry("TidySelection", LOCTEXT("TidySel", "Tidy selection"), LOCTEXT("TidySelTip", "Tidy only the selected nodes."), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([Graph] { TidySome(Graph.Get(), false); })));
			Section.AddMenuEntry("TidyEvent", bBlueprints ? LOCTEXT("TidyEv", "Tidy this event") : LOCTEXT("TidyAllOf", "Tidy everything connected"), LOCTEXT("TidyEvTip", "Tidy everything connected to this node."), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([Graph] { TidySome(Graph.Get(), true); })));
		}));
	}

	TSharedPtr<FWireFactory> Wires;
	FDelegateHandle ExtenderHandle, OthersHandle;
};
}

UEdGraph* FocusedGraph()
{
	if (!GEditor) return nullptr;
	UEdGraph* Latest = nullptr; double When = -1;
	UAssetEditorSubsystem* Editors = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>(); if (!Editors) return nullptr;
	for (UObject* Asset : Editors->GetAllEditedAssets()) if (UBlueprint* Blueprint = Cast<UBlueprint>(Asset)) if (IAssetEditorInstance* Editor = Editors->FindEditorForAsset(Blueprint, false)) if (Editor->GetLastActivationTime() > When) if (UEdGraph* Graph = FocusedGraphOf(Blueprint)) { When = Editor->GetLastActivationTime(); Latest = Graph; }
	return Latest;
}
}

IMPLEMENT_MODULE(UnspaghettiEd::FUnspaghettiEditorModule, UnspaghettiEditor)

#undef LOCTEXT_NAMESPACE
