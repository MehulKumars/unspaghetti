#pragma once

#include "CoreMinimal.h"
#include "Framework/Commands/Commands.h"
#include "Styling/AppStyle.h"

/** Shortcuts. Change them in Editor Preferences > Keyboard Shortcuts > Unspaghetti. */
class FUnspaghettiCommands : public TCommands<FUnspaghettiCommands>
{
public:
	FUnspaghettiCommands() : TCommands(TEXT("Unspaghetti"), NSLOCTEXT("Unspaghetti", "Name", "Unspaghetti"), NAME_None, FAppStyle::GetAppStyleSetName()) {}
	virtual void RegisterCommands() override;

	TSharedPtr<FUICommandInfo> TidyGraph, TidySelection, TidyEvent, TidyBlueprint, ToggleKeep, CheckGraph, RestoreLayout, ToggleLanes, PointsIn, PointsOut, OpenOutline, SavePicture, ExportGraph;
};
