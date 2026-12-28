// The first place among those who may draw wires.
//
// Unreal asks its wire factories one after the other, in the order they were registered, and the first one that answers draws. Its sound editor, and in
// newer versions its material editor too, register theirs before any plugin of the usual loading phase starts. A factory that comes later is never asked about
// their graphs. So this module starts in PostConfigInit, registers a stand-in, and passes every question on to the plugin once that is there.
#pragma once

#include "EdGraphUtilities.h"

namespace UnspaghettiEd
{
/** Whom the stand-in asks. Null: it has no answer, and Unreal draws as it would without the plugin. */
UNSPAGHETTIWIRES_API void SetWireFactory(const TSharedPtr<FGraphPanelPinConnectionFactory>& Factory);
}
