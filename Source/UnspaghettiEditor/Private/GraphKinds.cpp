#include "GraphKinds.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "GraphEditor.h"
#include "Layout/WidgetPath.h"
#include "MaterialGraph/MaterialGraph.h"
#include "MaterialGraph/MaterialGraphNode.h"
#include "MaterialGraph/MaterialGraphNode_Comment.h"
#include "MaterialGraph/MaterialGraphNode_Root.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialExpressionComment.h"
#include "SGraphNode.h"
#include "SGraphPanel.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "UObject/UnrealType.h"

namespace UnspaghettiEd
{
namespace
{
/** By name, so that the plugin does not need the Niagara, audio and MetaSound editors to be there. */
bool IsKindOf(const UClass* Class, const TCHAR* Name)
{
	for (; Class; Class = Class->GetSuperClass()) if (Class->GetName() == Name) return true;
	return false;
}
bool IsKindOf(const UObject* Object, const TCHAR* Name) { return Object && IsKindOf(Object->GetClass(), Name); }

SGraphPanel* PanelOf(const UEdGraph* Graph)
{
	const TSharedPtr<SGraphEditor> Editor = Graph && FSlateApplication::IsInitialized() ? SGraphEditor::FindGraphEditorForGraph(Graph) : nullptr; return Editor.IsValid() ? Editor->GetGraphPanel() : nullptr;
}

/** A comment box of a MetaSound is made anew whenever its editor opens. This id stays. */
FGuid CommentId(const UEdGraphNode* Node)
{
	const FStructProperty* Id = FindFProperty<FStructProperty>(Node->GetClass(), TEXT("CommentID")); return Id && Id->Struct == TBaseStructure<FGuid>::Get() ? *Id->ContainerPtrToValuePtr<FGuid>(Node) : Node->NodeGuid;
}
}

EGraphKind KindOf(const UEdGraph* Graph)
{
	const UEdGraphSchema* Schema = Graph ? Graph->GetSchema() : nullptr; if (!Schema) return EGraphKind::None;
	static TMap<TWeakObjectPtr<const UClass>, EGraphKind> Known; if (const EGraphKind* Found = Known.Find(Schema->GetClass())) return *Found;
	EGraphKind Kind = EGraphKind::None; const UClass* Class = Schema->GetClass();
	if (IsKindOf(Class, TEXT("AnimationGraphSchema"))) Kind = EGraphKind::Animation;
	else if (Schema->IsA<UEdGraphSchema_K2>()) Kind = EGraphKind::Blueprint;
	else if (IsKindOf(Class, TEXT("MaterialGraphSchema"))) Kind = EGraphKind::Material;
	else if (IsKindOf(Class, TEXT("EdGraphSchema_Niagara"))) Kind = EGraphKind::Niagara;
	else if (IsKindOf(Class, TEXT("SoundCueGraphSchema"))) Kind = EGraphKind::Sound;
	else if (IsKindOf(Class, TEXT("MetasoundEditorGraphSchema"))) Kind = EGraphKind::MetaSound;
	return Known.Add(Class, Kind);
}

bool DrawsLanes(const UEdGraph* Graph) { const EGraphKind K = KindOf(Graph); return K == EGraphKind::Blueprint || K == EGraphKind::Animation || K == EGraphKind::Material; }

UObject* DataOf(const UEdGraphNode* Node)
{
	if (const UMaterialGraphNode* Material = Cast<UMaterialGraphNode>(Node)) return Material->MaterialExpression;
	if (const FObjectPropertyBase* Sound = Node ? FindFProperty<FObjectPropertyBase>(Node->GetClass(), TEXT("SoundNode")) : nullptr) return Sound->GetObjectPropertyValue_InContainer(Node);
	return nullptr;
}

bool IsOutput(const UEdGraphNode* Node)
{
	if (Node->IsA<UMaterialGraphNode_Root>()) return true;
	// A named reroute is read by its name, a custom output by the renderer.
	const UObject* Data = DataOf(Node); for (const TCHAR* Name : {TEXT("MaterialExpressionNamedRerouteDeclaration"), TEXT("MaterialExpressionCustomOutput"), TEXT("MaterialExpressionFunctionOutput")}) if (IsKindOf(Data, Name)) return true;
	bool bIn = false; for (const UEdGraphPin* Pin : Node->Pins) { if (Pin->bHidden) continue; if (Pin->Direction == EGPD_Output) return false; bIn = true; }
	return bIn;
}

FString CannotStore(const UEdGraph* Graph)
{
	if (KindOf(Graph) != EGraphKind::MetaSound) return FString();
	const SGraphPanel* Panel = PanelOf(Graph); if (!Panel) return TEXT("Open the MetaSound first.");
	if (!Panel->IsGraphEditable()) return TEXT("This MetaSound is read-only. A preset has no graph of its own.");
	for (const UEdGraphNode* Node : Graph->Nodes) if (Node) { const TSharedPtr<SGraphNode> Widget = Panel->GetNodeWidgetFromGuid(Node->NodeGuid); if (!Widget.IsValid() || Widget->GetNodeObj() != Node) return TEXT("The MetaSound editor has not drawn every node yet. Try again."); }
	return FString();
}

void StorePosition(UEdGraphNode* Node)
{
	if (KindOf(Node->GetGraph()) == EGraphKind::MetaSound)
	{
		// The document of the sound holds the positions, and only its editor can write them. This is the same call as dragging the node with the
		// mouse. The node stands at its new place already, so the distance is zero and a comment box has nothing to take along.
		const SGraphPanel* Panel = PanelOf(Node->GetGraph()); const TSharedPtr<SGraphNode> Widget = Panel ? Panel->GetNodeWidgetFromGuid(Node->NodeGuid) : nullptr;
		if (Widget.IsValid()) { SNodePanel::SNode::FNodeSet Moved; Widget->MoveTo(FWirePoint(Node->NodePosX, Node->NodePosY), Moved); }
		if (Node->IsA<UEdGraphNode_Comment>()) { FPropertyChangedEvent Anything(nullptr); Node->PostEditChangeProperty(Anything); }      // size and font of a box
		return;
	}
	// The same as dragging the node in the material editor does. UObject::Modify skips the preview that a changed expression would build.
	if (UMaterialGraphNode_Root* Root = Cast<UMaterialGraphNode_Root>(Node))
	{
		if (UMaterial* Material = Root->Material) { Material->SetFlags(RF_Transactional); Material->UObject::Modify(); Material->EditorX = Root->NodePosX; Material->EditorY = Root->NodePosY; if (const UMaterialGraph* Graph = Cast<UMaterialGraph>(Root->GetGraph())) Graph->MaterialDirtyDelegate.ExecuteIfBound(); }
	}
	else if (UMaterialGraphNode_Comment* Box = Cast<UMaterialGraphNode_Comment>(Node))
	{
		if (UMaterialExpressionComment* E = Box->MaterialExpressionComment) { E->SetFlags(RF_Transactional); E->UObject::Modify(); E->MaterialExpressionEditorX = Box->NodePosX; E->MaterialExpressionEditorY = Box->NodePosY; E->SizeX = Box->NodeWidth; E->SizeY = Box->NodeHeight; E->FontSize = Box->FontSize; Box->MaterialDirtyDelegate.ExecuteIfBound(); }
	}
	else if (UMaterialGraphNode* Material = Cast<UMaterialGraphNode>(Node))
	{
		if (UMaterialExpression* E = Material->MaterialExpression) { E->SetFlags(RF_Transactional); E->UObject::Modify(); E->MaterialExpressionEditorX = Material->NodePosX; E->MaterialExpressionEditorY = Material->NodePosY; Material->MaterialDirtyDelegate.ExecuteIfBound(); }
	}
}

FString SoundOf(const UEdGraph* Graph)
{
	const UObject* Sound = KindOf(Graph) == EGraphKind::MetaSound ? Graph->GetOutermostObject() : nullptr; if (!Sound) return FString();
	FString All, Rest; for (TFieldIterator<FStructProperty> It(Sound->GetClass()); It; ++It) if (It->Struct && It->Struct->GetName() == TEXT("MetasoundFrontendDocument")) It->ExportText_InContainer(0, All, Sound, nullptr, nullptr, PPF_None);
	// Every "Style=(...)" goes: positions, comments, colours. Brackets inside a text in quotes do not count.
	bool bText = false; Rest.Reserve(All.Len()); auto Look = [&All, &bText](int32& I) { if (All[I] == TEXT('"')) bText = !bText; else if (bText && All[I] == TEXT('\\')) ++I; };
	for (int32 I = 0; I < All.Len(); ++I)
	{
		if (!bText && I && (All[I - 1] == TEXT('(') || All[I - 1] == TEXT(',')) && FCString::Strncmp(*All + I, TEXT("Style=("), 7) == 0)
		{
			int32 Depth = 0; for (I += 6; I < All.Len(); ++I) { Look(I); if (bText || I >= All.Len()) continue; Depth += (All[I] == TEXT('(')) - (All[I] == TEXT(')')); if (!Depth) break; }
			continue;
		}
		const int32 From = I; Look(I); Rest.Append(*All + From, FMath::Min(I, All.Len() - 1) - From + 1);
	}
	return Rest;
}

FString StableName(const UEdGraphNode* Node)
{
	if (KindOf(Node->GetGraph()) == EGraphKind::MetaSound) return (Node->IsA<UEdGraphNode_Comment>() ? CommentId(Node) : Node->NodeGuid).ToString();
	if (const UMaterialGraphNode_Comment* Box = Cast<UMaterialGraphNode_Comment>(Node)) return Box->MaterialExpressionComment ? Box->MaterialExpressionComment->GetName() : Node->GetName();
	const UObject* Data = DataOf(Node); return Data ? Data->GetName() : Node->IsA<UMaterialGraphNode_Root>() ? FString(TEXT("Root")) : Node->GetName();
}

FString StableName(const UEdGraph* Graph)
{
	if (KindOf(Graph) == EGraphKind::MetaSound) return Graph->GetOutermostObject()->GetPathName();      // newer versions build the graph anew with every start
	const UMaterialGraph* Material = Cast<UMaterialGraph>(Graph); if (!Material || Material->OriginalMaterialFullName.IsEmpty()) return Graph->GetPathName();
	// The editor shows a copy that only knows the name of its material. The material itself is among the open assets.
	FString Name = Material->OriginalMaterialFullName; int32 Found = 0;
	if (UAssetEditorSubsystem* Editors = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr) for (const UObject* Asset : Editors->GetAllEditedAssets()) if (Asset && Asset->GetName() == Material->OriginalMaterialFullName && IsKindOf(Asset, Material->MaterialFunction ? TEXT("MaterialFunction") : TEXT("Material"))) { ++Found; Name = Asset->GetPathName(); }
	if (Found != 1) Name = Graph->GetPathName();
	return Name + (Material->SubgraphExpression ? TEXT(".") + Material->SubgraphExpression->GetName() : FString());
}

void Record(UEdGraph* Graph)
{
	Graph->SetFlags(RF_Transactional); for (UEdGraphNode* Node : Graph->Nodes) if (Node) Node->SetFlags(RF_Transactional);
	Graph->Modify();
}

FLastGraph& FLastGraph::Get() { static FLastGraph L; return L; }
void FLastGraph::Start()
{
	if (!FSlateApplication::IsInitialized() || Handle.IsValid()) return;
	Handle = FSlateApplication::Get().OnFocusChanging().AddLambda([](const FFocusEvent&, const FWeakWidgetPath&, const TSharedPtr<SWidget>&, const FWidgetPath& Path, const TSharedPtr<SWidget>&)
	{
		static const FName Panel(TEXT("SGraphPanel"));
		for (int32 I = Path.Widgets.Num() - 1; I >= 0; --I) if (Path.Widgets[I].Widget->GetType() == Panel) { Get().Graph = StaticCastSharedRef<SGraphPanel>(Path.Widgets[I].Widget)->GetGraphObj(); return; }
	});
}
void FLastGraph::Stop() { if (Handle.IsValid() && FSlateApplication::IsInitialized()) FSlateApplication::Get().OnFocusChanging().Remove(Handle); Handle.Reset(); }
}
