#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "UnspaghettiCommandlet.generated.h"

/**
 * Checks or tidies many Blueprints without opening the editor.
 *   UnrealEditor-Cmd Project.uproject -run=Unspaghetti -Path=/Game/Blueprints [-Report=C:/out.csv]     scores only, changes nothing
 *   ... -Assets=/Game/A,/Game/B   or   -List=C:/names.txt     only these, one asset per line in the file
 *   ... -Apply              tidies in memory and runs the logic check
 *   ... -Apply -Deep        also compiles before and after and compares the bytecode
 *   ... -Apply -Save        writes the assets
 * The exit code is 1 when a logic check failed, so a build server can use it.
 */
UCLASS()
class UUnspaghettiCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UUnspaghettiCommandlet();
	virtual int32 Main(const FString& Params) override;
};
