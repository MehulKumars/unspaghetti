#pragma once

#include "CoreMinimal.h"

class UBlueprint;
class UEdGraph;

namespace UnspaghettiEd
{
/** The graph a person is working in, or null. */
UEdGraph* FocusedGraph();

/** A note in the corner of the editor, and a line in the log. File: adds a link that shows it. */
void Say(const FString& Text, bool bGood, float Seconds = 6, const FString& File = FString());
}
