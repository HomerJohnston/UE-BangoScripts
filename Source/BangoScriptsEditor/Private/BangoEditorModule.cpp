#include "Modules/ModuleManager.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "BangoIDLabels.h"
#include "BangoLog.h"
#include "BangoScriptAsset.h"
#include "BangoSettings.h"

class ITargetPlatform;
#include "GameDelegates.h"

namespace BangoEditorModulePrivate
{
	/**
	 * At the start of a cook (packaging): every Bango Script asset is cooked, with Package Every Script on (spec
	 * section 11, Script files), since a script run by a path isn't referred to by anything the cook follows.
	 */
	static void AddScriptsToCook(TConstArrayView<const ITargetPlatform*> TargetPlatforms, TArray<FName>& InOutPackagesToCook, TArray<FName>& InOutPackagesToNeverCook)
	{
		if (!GetDefault<UBangoSettings>()->bPackageEveryScript)
		{
			return;
		}
		IAssetRegistry* Registry = IAssetRegistry::Get();
		if (!Registry)
		{
			return;
		}
		Registry->WaitForCompletion();
		TArray<FAssetData> Scripts;
		Registry->GetAssetsByClass(UBangoScriptAsset::StaticClass()->GetClassPathName(), Scripts, /*bSearchSubClasses*/ true);
		int32 Added = 0;
		for (const FAssetData& Script : Scripts)
		{
			if (!InOutPackagesToNeverCook.Contains(Script.PackageName) && !InOutPackagesToCook.Contains(Script.PackageName))
			{
				InOutPackagesToCook.Add(Script.PackageName);
				++Added;
			}
		}
		UE_LOG(LogBango, Display, TEXT("Bango: packaging every Bango Script asset (Project Settings > Bango > Package Every Script): %d found, %d added to the cook."), Scripts.Num(), Added);
	}
}

// Editor-only support for Bango: the Spawn Bango Script Blueprint node, the Bango ID labels in the level viewport, and
// packaging every script.
class FBangoScriptsEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		BangoIDLabels::Register();
		ModifyCookHandle = FGameDelegates::Get().GetModifyCookDelegate().AddStatic(&BangoEditorModulePrivate::AddScriptsToCook);
	}

	virtual void ShutdownModule() override
	{
		FGameDelegates::Get().GetModifyCookDelegate().Remove(ModifyCookHandle);
		BangoIDLabels::Unregister();
	}

private:
	FDelegateHandle ModifyCookHandle;
};

IMPLEMENT_MODULE(FBangoScriptsEditorModule, BangoScriptsEditor)
