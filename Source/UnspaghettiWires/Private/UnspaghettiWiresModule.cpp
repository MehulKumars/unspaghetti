#include "UnspaghettiWires.h"

#include "Modules/ModuleManager.h"

namespace UnspaghettiEd
{
namespace
{
TSharedPtr<FGraphPanelPinConnectionFactory> Real;

struct FStandIn : public FGraphPanelPinConnectionFactory
{
	virtual FConnectionDrawingPolicy* CreateConnectionPolicy(const UEdGraphSchema* Schema, int32 BackLayer, int32 FrontLayer, float Zoom, const FSlateRect& Clip, FSlateWindowElementList& Elements, UEdGraph* Graph) const override
	{
		return Real.IsValid() ? Real->CreateConnectionPolicy(Schema, BackLayer, FrontLayer, Zoom, Clip, Elements, Graph) : nullptr;
	}
};

class FUnspaghettiWiresModule : public IModuleInterface
{
public:
	virtual void StartupModule() override { StandIn = MakeShared<FStandIn>(); FEdGraphUtilities::RegisterVisualPinConnectionFactory(StandIn); }
	virtual void ShutdownModule() override { FEdGraphUtilities::UnregisterVisualPinConnectionFactory(StandIn); StandIn.Reset(); Real.Reset(); }

private:
	TSharedPtr<FGraphPanelPinConnectionFactory> StandIn;
};
}

void SetWireFactory(const TSharedPtr<FGraphPanelPinConnectionFactory>& Factory) { Real = Factory; }
}

IMPLEMENT_MODULE(UnspaghettiEd::FUnspaghettiWiresModule, UnspaghettiWires)
