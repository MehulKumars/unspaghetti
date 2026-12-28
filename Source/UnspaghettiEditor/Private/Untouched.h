// Unreal writes into a node when it builds the node's widget: a key pin without a value gets "None", an enum pin its first entry.
// Values like these are compiled, so measuring a graph or painting a picture of it would change the Blueprint.
#pragma once

#include "CoreMinimal.h"
#include "EdGraph/EdGraphPin.h"
#include "UObject/StrongObjectPtr.h"

class UBlueprint;
class UEdGraph;
class UEdGraphNode;

namespace UnspaghettiEd
{
/** Remembers the values of all pins and the "changed" marks, and puts them back when it goes out of scope. Declare it before the widgets, so that they are gone by then. */
class FUntouched
{
public:
	explicit FUntouched(UEdGraphNode* Node);
	explicit FUntouched(const UEdGraph* Graph);
	~FUntouched();
	FUntouched(const FUntouched&) = delete;
	FUntouched& operator=(const FUntouched&) = delete;

private:
	struct FValue { FEdGraphPinReference Pin; FString Value, Generated; TStrongObjectPtr<UObject> Object; FText Text; };
	void Remember(UEdGraphNode* Node);
	void RememberMarks(const UObject* In);

	TArray<FValue> Values;
	TWeakObjectPtr<UBlueprint> Blueprint;
	TWeakObjectPtr<UPackage> Package;
	uint8 Status = 0;
	bool bWasDirty = false;
};
}
