#include "LogicCheck.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphNode_Comment.h"
#include "GraphKinds.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/SecureHash.h"
#include "ReroutePoints.h"
#include "ScriptDisassembler.h"
#include "UObject/UnrealType.h"
#if __has_include("Misc/StringOutputDevice.h")      // up to 5.5 this class lives in UnrealString.h
#include "Misc/StringOutputDevice.h"
#endif

namespace UnspaghettiEd
{
static FString HashOf(const FString& T) { return FMD5::HashAnsiString(*FString::FromInt(T.Len())) + FMD5::HashBytes(reinterpret_cast<const uint8*>(*T), uint64(T.Len()) * sizeof(TCHAR)); }

FLogicPrint FLogicPrint::Take(const UEdGraph* Graph, bool bThroughPoints)
{
	static const TSet<FName> Looks = {TEXT("NodePosX"), TEXT("NodePosY"), TEXT("NodeWidth"), TEXT("NodeHeight"), TEXT("MaterialExpressionEditorX"), TEXT("MaterialExpressionEditorY")};
	FLogicPrint Print;
	auto Values = [](const UObject* Object, FString& T)
	{
		T += Object->GetClass()->GetPathName();
		for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
		{
			if (Looks.Contains(It->GetFName()) || It->HasAnyPropertyFlags(CPF_Transient)) continue;
			for (int32 I = 0; I < It->ArrayDim; ++I) { FString Value; It->ExportText_InContainer(I, Value, Object, nullptr, nullptr, PPF_None); T += TEXT("\n") + It->GetName() + TEXT("=") + Value; }
		}
	};
	for (const UEdGraphNode* Node : Graph->Nodes)
	{
		if (!Node || Node->IsA<UEdGraphNode_Comment>() || (bThroughPoints && IsOurPoint(Node))) continue;
		FString T; Values(Node, T); if (const UObject* Data = DataOf(Node)) { T += TEXT("\n"); Values(Data, T); }      // a material expression or a sound node carries the values and the real connections
		for (const UEdGraphPin* Pin : Node->Pins)
		{
			const FEdGraphPinType& Type = Pin->PinType;
			T += FString::Printf(TEXT("\npin %s %s %d type %s %s %s %d %d%d%d value %s | %s | %s flags %d%d%d%d"), *Pin->PinId.ToString(), *Pin->PinName.ToString(), int32(Pin->Direction), *Type.PinCategory.ToString(), *Type.PinSubCategory.ToString(), *GetPathNameSafe(Type.PinSubCategoryObject.Get()), int32(Type.ContainerType),
				Type.bIsReference, Type.bIsConst, Type.bIsWeakPointer, *Pin->DefaultValue, *GetPathNameSafe(Pin->DefaultObject), *Pin->DefaultTextValue.ToString(), Pin->bHidden, Pin->bNotConnectable, Pin->bOrphanedPin, Pin->bAdvancedView);
			TArray<FString> Ends; auto End = [&Ends](const UEdGraphPin* To) { Ends.Add(To && To->GetOwningNodeUnchecked() ? To->GetOwningNodeUnchecked()->GetName() + TEXT(" ") + To->PinId.ToString() : FString(TEXT("nothing"))); };
			if (bThroughPoints) { for (const UEdGraphPin* To : Links(Pin)) End(To); Ends.Sort(); } else for (const UEdGraphPin* To : Pin->LinkedTo) End(To);
			for (const FString& Text : Ends) T += TEXT("\n  to ") + Text;
		}
		Print.Nodes.Add(HashOf(T)); Print.Names.Add(Node->GetName());
	}
	if (const FString Sound = SoundOf(Graph); !Sound.IsEmpty()) Print.Sound = HashOf(Sound);
	return Print;
}

FString FLogicPrint::Compare(const FLogicPrint& Other) const
{
	if (Nodes.Num() != Other.Nodes.Num()) return FString::Printf(TEXT("%d nodes became %d"), Nodes.Num(), Other.Nodes.Num());
	for (int32 I = 0; I < Nodes.Num(); ++I) { if (Names[I] != Other.Names[I]) return FString::Printf(TEXT("%s stands where %s was"), *Other.Names[I], *Names[I]); if (Nodes[I] != Other.Nodes[I]) return FString::Printf(TEXT("%s is not the same as before"), *Names[I]); }
	return Sound == Other.Sound ? FString() : FString(TEXT("the sound is not the same as before"));
}

FString Disassemble(UBlueprint* Blueprint)
{
	if (!Blueprint) return FString();
	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection | EBlueprintCompileOptions::SkipSave);
	const UClass* Class = Blueprint->GeneratedClass; if (!Class) return FString();
	TArray<UFunction*> Functions; for (TFieldIterator<UFunction> It(Class, EFieldIteratorFlags::ExcludeSuper); It; ++It) Functions.Add(*It);
	Functions.Sort([](const UFunction& A, const UFunction& B) { return A.GetName() < B.GetName(); });
	FStringOutputDevice Out; Out.SetAutoEmitLineTerminator(true); FKismetBytecodeDisassembler Reader(Out);
	for (UFunction* F : Functions) { Out.Logf(TEXT("== %s, %d bytes"), *F->GetName(), F->Script.Num()); if (F->Script.Num()) Reader.DisassembleStructure(F); }
	return MoveTemp(Out);
}
}
