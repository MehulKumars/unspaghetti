#include "GraphKinds.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "MaterialGraph/MaterialGraph.h"
#include "MaterialGraph/MaterialGraphNode.h"
#include "MaterialGraph/MaterialGraphNode_Comment.h"
#include "MaterialGraph/MaterialGraphNode_Root.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialExpressionComment.h"
#include "SGraphPanel.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "UObject/UnrealType.h"

namespace UnspaghettiEd
{
namespace
{
/** By name, so that the plugin does not need the Niagara and audio editors to be there. */
bool IsKindOf(const UClass* Class, const TCHAR* Name)
{
	for (; Class; Class = Class->GetSuperClass()) if (Class->GetName() == Name) return true;
	return false;
}
bool IsKindOf(const UObject* Object, const TCHAR* Name) { return Object && IsKindOf(Object->GetClass(), Name); }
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

void StorePosition(UEdGraphNode* Node)
{
	// The same as dragging the node in the material editor does. UObject::Modify skips the preview that a changed expression would build.
	if (UMaterialGraphNode_Root* Root = Cast<UMaterialGraphNode_Root>(Node))
	{
		if (UMaterial* Material = Root->Material) { Material->UObject::Modify(); Material->EditorX = Root->NodePosX; Material->EditorY = Root->NodePosY; if (const UMaterialGraph* Graph = Cast<UMaterialGraph>(Root->GetGraph())) Graph->MaterialDirtyDelegate.ExecuteIfBound(); }
	}
	else if (UMaterialGraphNode_Comment* Box = Cast<UMaterialGraphNode_Comment>(Node))
	{
		if (UMaterialExpressionComment* E = Box->MaterialExpressionComment) { E->UObject::Modify(); E->MaterialExpressionEditorX = Box->NodePosX; E->MaterialExpressionEditorY = Box->NodePosY; E->SizeX = Box->NodeWidth; E->SizeY = Box->NodeHeight; E->FontSize = Box->FontSize; Box->MaterialDirtyDelegate.ExecuteIfBound(); }
	}
	else if (UMaterialGraphNode* Material = Cast<UMaterialGraphNode>(Node))
	{
		if (UMaterialExpression* E = Material->MaterialExpression) { E->UObject::Modify(); E->MaterialExpressionEditorX = Material->NodePosX; E->MaterialExpressionEditorY = Material->NodePosY; Material->MaterialDirtyDelegate.ExecuteIfBound(); }
	}
}

FString StableName(const UEdGraphNode* Node)
{
	if (const UMaterialGraphNode_Comment* Box = Cast<UMaterialGraphNode_Comment>(Node)) return Box->MaterialExpressionComment ? Box->MaterialExpressionComment->GetName() : Node->GetName();
	const UObject* Data = DataOf(Node); return Data ? Data->GetName() : Node->IsA<UMaterialGraphNode_Root>() ? FString(TEXT("Root")) : Node->GetName();
}

FString StableName(const UEdGraph* Graph)
{
	const UMaterialGraph* Material = Cast<UMaterialGraph>(Graph); if (!Material || Material->OriginalMaterialFullName.IsEmpty()) return Graph->GetPathName();
	// The editor shows a copy that only knows the name of its material. The material itself is among the open assets.
	FString Name = Material->OriginalMaterialFullName; int32 Found = 0;
	if (UAssetEditorSubsystem* Editors = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr) for (const UObject* Asset : Editors->GetAllEditedAssets()) if (Asset && Asset->GetName() == Material->OriginalMaterialFullName && IsKindOf(Asset, Material->MaterialFunction ? TEXT("MaterialFunction") : TEXT("Material"))) { ++Found; Name = Asset->GetPathName(); }
	if (Found != 1) Name = Graph->GetPathName();
	return Name + (Material->SubgraphExpression ? TEXT(".") + Material->SubgraphExpression->GetName() : FString());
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
