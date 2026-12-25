#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ShaderCore.h"

class FOrbitShadersModule : public IModuleInterface
{
	virtual void StartupModule() override
	{
		const FString Folder = FPaths::Combine(FPaths::ProjectDir(), TEXT("Shaders"));
		if (FPaths::DirectoryExists(Folder))                     // a finished game holds compiled shaders only
		{
			AddShaderSourceDirectoryMapping(TEXT("/Orbit"), Folder);
		}
	}
};

IMPLEMENT_MODULE(FOrbitShadersModule, OrbitShaders);
