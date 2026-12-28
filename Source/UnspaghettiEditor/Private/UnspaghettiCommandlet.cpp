#include "UnspaghettiCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "EdGraph/EdGraph.h"
#include "Engine/Blueprint.h"
#include "FileHelpers.h"
#include "LogicCheck.h"
#include "Misc/FileHelper.h"
#include "Tidier.h"
#include "UnspaghettiSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogUnspaghettiRun, Display, All);

UUnspaghettiCommandlet::UUnspaghettiCommandlet() { IsClient = false; IsServer = false; IsEditor = true; LogToConsole = true; ShowErrorCount = false; }

int32 UUnspaghettiCommandlet::Main(const FString& Params)
{
	FString Path = TEXT("/Game"), Assets, ListFile, ReportFile; FParse::Value(*Params, TEXT("List="), ListFile); FParse::Value(*Params, TEXT("Path="), Path); FParse::Value(*Params, TEXT("Assets="), Assets, false); FParse::Value(*Params, TEXT("Report="), ReportFile);
	const bool bApply = FParse::Param(*Params, TEXT("Apply")), bDeep = FParse::Param(*Params, TEXT("Deep")), bSave = FParse::Param(*Params, TEXT("Save")); TArray<FString> Names;
	FParse::Value(*Params, TEXT("Gain="), GetMutableDefault<UUnspaghettiSettings>()->SmallestGain);      // for this run only, nothing is stored
	if (!ListFile.IsEmpty()) { if (!FFileHelper::LoadFileToStringArray(Names, *ListFile)) { UE_LOG(LogUnspaghettiRun, Error, TEXT("%s could not be read"), *ListFile); return 2; } Names.RemoveAll([](const FString& N) { return N.TrimStartAndEnd().IsEmpty(); }); }
	else if (!Assets.IsEmpty()) Assets.ParseIntoArray(Names, TEXT(","));
	else
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get(); Registry.SearchAllAssets(true); FARFilter Filter; Filter.PackagePaths.Add(*Path); Filter.bRecursivePaths = true; Filter.bRecursiveClasses = true; Filter.ClassPaths.Add(UBlueprint::StaticClass()->GetClassPathName());
		TArray<FAssetData> Found; Registry.GetAssets(Filter, Found); for (const FAssetData& A : Found) Names.Add(A.GetObjectPathString()); Names.Sort();
	}
	FString Csv = TEXT("blueprint,graph,nodes,wires,score before,score after,overlaps before,overlaps after,hidden before,hidden after,never run,seconds,logic,result\n"); int32 Bad = 0, Graphs = 0; TArray<UPackage*> Packages;
	auto InQuotes = [](const FString& Text) { return TEXT("\"") + Text.Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\""); };      // a function can have a comma in its name
	for (const FString& Name : Names)
	{
		UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, *Name); if (!Blueprint) { UE_LOG(LogUnspaghettiRun, Warning, TEXT("%s could not be loaded"), *Name); continue; }
		const FString Program = bApply && bDeep ? UnspaghettiEd::Disassemble(Blueprint) : FString(); bool bGood = true, bNew = false;
		for (UEdGraph* Graph : UnspaghettiEd::GraphsOf(Blueprint))
		{
			const FUnspaghettiReport R = bApply ? UnspaghettiEd::Tidy(Graph) : UnspaghettiEd::Check(Graph); ++Graphs; bNew |= R.bTidied; bGood &= R.bLogicSame && (R.bTidied || R.bLeftAlone || !bApply); UE_LOG(LogUnspaghettiRun, Display, TEXT("%s / %s"), *Blueprint->GetName(), *R.Message);
			Csv += FString::Printf(TEXT("%s,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%s,%s\n"), *Blueprint->GetOutermost()->GetName(), *InQuotes(Graph->GetName()), R.Nodes, R.Wires, R.ScoreBefore, R.ScoreAfter, R.OverlapsBefore, R.OverlapsAfter, R.HiddenWiresBefore, R.HiddenWiresAfter, R.NeverRuns, R.Seconds, R.bLogicSame ? TEXT("same") : TEXT("DIFFERENT"), !bApply ? TEXT("checked") : R.bTidied ? TEXT("tidied") : R.bLeftAlone ? TEXT("left as it is") : TEXT("failed"));
		}
		if (bApply && bDeep) { const UnspaghettiEd::FProgramCheck C = UnspaghettiEd::ComparePrograms(Blueprint, Program, UnspaghettiEd::Disassemble(Blueprint)); UE_LOG(LogUnspaghettiRun, Display, TEXT("%s / compiled program: %s"), *Blueprint->GetName(), *C.Text); bGood &= C.bSame; }
		if (!bGood) { ++Bad; UE_LOG(LogUnspaghettiRun, Warning, TEXT("%s is not saved"), *Name); } else if (bNew && bSave) Packages.Add(Blueprint->GetOutermost());
	}
	if (Packages.Num()) UEditorLoadingAndSavingUtils::SavePackages(Packages, true);
	if (!ReportFile.IsEmpty()) FFileHelper::SaveStringToFile(Csv, *ReportFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogUnspaghettiRun, Display, TEXT("%d Blueprints, %d graphs, %d with a problem"), Names.Num(), Graphs, Bad); return Bad ? 1 : 0;
}
