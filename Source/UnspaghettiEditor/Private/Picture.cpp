#include "Picture.h"

#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GraphEditor.h"
#include "GraphReader.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "SGraphPanel.h"
#include "Slate/WidgetRenderer.h"
#include "TextureResource.h"
#include "UObject/StrongObjectPtr.h"
#include "Untouched.h"
#include "WireLanes.h"

namespace UnspaghettiEd
{
namespace
{
/** Newer engines take a float vector here, older ones only a double vector. Whatever this engine has is used. */
template <typename T> auto LookAt(T& Editor, const FVector2f& Corner, int) -> decltype(void(static_cast<void (T::*)(const FVector2f&, float, const FGuid&)>(&T::SetViewLocation))) { Editor.SetViewLocation(Corner, 1.0f); }
template <typename T> void LookAt(T& Editor, const FVector2f& Corner, long) { Editor.SetViewLocation(FVector2D(Corner), 1.0f); }
}

FString PictureFile(const UEdGraph* Graph)
{
	const UObject* Blueprint = Graph->GetOuter(); while (Blueprint && Blueprint->GetOuter() && !Blueprint->GetOuter()->IsA<UPackage>()) Blueprint = Blueprint->GetOuter();
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Unspaghetti/Pictures") / FPaths::MakeValidFileName((Blueprint ? Blueprint->GetName() + TEXT(".") : FString()) + Graph->GetName(), TEXT('_')) + TEXT(".png"));
}

bool SavePicture(UEdGraph* Graph, const FString& File, float Scale)
{
	if (!Graph || File.IsEmpty() || IsRunningCommandlet() || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer()) return false;
	FBox2D Box(ForceInit); const FGraphCopy C = Copy(Graph, nullptr, false); for (const unspaghetti::Node& N : C.Core.nodes) { Box += FVector2D(N.x, N.y); Box += FVector2D(N.x + N.w, N.y + N.h); }
	if (!Box.bIsValid) return false;
	Box = Box.ExpandBy(60); const FVector2D Size = Box.GetSize(); Scale = float(FMath::Clamp(double(Scale), 0.02, 8192.0 / FMath::Max(Size.X, Size.Y))); const FIntPoint Pixels(FMath::Max(1, FMath::FloorToInt32(Size.X * Scale)), FMath::Max(1, FMath::FloorToInt32(Size.Y * Scale)));
	FLaneKeeper::Get().Now(Graph);

	const FUntouched Guard(Graph); const TSharedRef<SGraphEditor> Editor = SNew(SGraphEditor).GraphToEdit(Graph).IsEditable(true).ShowGraphStateOverlay(false);
	SGraphPanel* Panel = Editor->GetGraphPanel(); if (!Panel) return false;
	Panel->Update(); LookAt(*Editor, FVector2f(Box.Min), 0);      // a new panel is empty until it is told to look at its graph
	FWidgetRenderer Painter(true, true); const TStrongObjectPtr<UTextureRenderTarget2D> Target(FWidgetRenderer::CreateTargetFor(FVector2D(Pixels), TF_Bilinear, true)); if (!Target.IsValid()) return false;
	// The first rounds lay the nodes out, the last one has everything in place.
	for (int32 I = 0; I < 4; ++I) { Painter.DrawWidget(Target.Get(), Editor, Scale, FVector2D(Pixels), 0.1f); FlushRenderingCommands(); }
	TArray<FColor> Colours; FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource(); if (!Resource || !Resource->ReadPixels(Colours) || Colours.Num() != Pixels.X * Pixels.Y) return false;
	for (FColor& P : Colours) P.A = 255;
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true); return FImageUtils::SaveImageByExtension(*File, FImageView(Colours.GetData(), Pixels.X, Pixels.Y));
}
}
