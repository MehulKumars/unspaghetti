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
template <typename T> auto LookAt(T& Editor, const FVector2f& Corner, float Zoom, int) -> decltype(void(static_cast<void (T::*)(const FVector2f&, float, const FGuid&)>(&T::SetViewLocation))) { Editor.SetViewLocation(Corner, Zoom); }
template <typename T> void LookAt(T& Editor, const FVector2f& Corner, float Zoom, long) { Editor.SetViewLocation(FVector2D(Corner), Zoom); }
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
	// The panel compares nodes with its size in pixels. Drawn smaller from the outside, it takes many nodes for out of sight, so most of the way goes over its own zoom levels.
	float Zoom = 0.1f; for (const float Level : {0.125f, 0.15f, 0.175f, 0.2f, 0.225f, 0.25f, 0.375f, 0.5f, 0.675f, 0.75f, 0.875f, 1.0f}) if (Level <= Scale * 1.2f) Zoom = Level;
	Panel->Update(); LookAt(*Editor, FVector2f(Box.Min), Zoom, 0); Zoom = Panel->GetZoomAmount();      // a new panel is empty until it is told to look at its graph
	FWidgetRenderer Painter(true, true); const TStrongObjectPtr<UTextureRenderTarget2D> Target(FWidgetRenderer::CreateTargetFor(FVector2D(Pixels), TF_Bilinear, true)); if (!Target.IsValid()) return false;
	// The first rounds lay the nodes out, the last one has everything in place.
	for (int32 I = 0; I < 4; ++I) { Painter.DrawWidget(Target.Get(), Editor, Scale / Zoom, FVector2D(Pixels), 0.1f); FlushRenderingCommands(); }
	TArray<FColor> Colours; FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource(); if (!Resource || !Resource->ReadPixels(Colours) || Colours.Num() != Pixels.X * Pixels.Y) return false;
	for (FColor& P : Colours) P.A = 255;
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true); return FImageUtils::SaveImageByExtension(*File, FImageView(Colours.GetData(), Pixels.X, Pixels.Y));
}
}
