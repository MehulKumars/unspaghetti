#pragma once

#include "CoreMinimal.h"

class UEdGraph;

namespace UnspaghettiEd
{
/** Draws a whole graph with the editor's own widgets into an image file. No window is opened. The longest side is at most 8192 pixels. */
bool SavePicture(UEdGraph* Graph, const FString& File, float Scale);
/** Saved/Unspaghetti/Pictures/<Blueprint>.<graph>.png */
FString PictureFile(const UEdGraph* Graph);
}
