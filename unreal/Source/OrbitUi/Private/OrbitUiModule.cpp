#include "Modules/ModuleManager.h"
#include "UiTexts.h"

class FOrbitUiModule : public IModuleInterface
{
	virtual void StartupModule() override { OrbitTexts::Register(); }
};

IMPLEMENT_MODULE(FOrbitUiModule, OrbitUi)
