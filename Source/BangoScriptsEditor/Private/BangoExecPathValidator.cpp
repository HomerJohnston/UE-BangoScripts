#include "BangoExecPathValidator.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "BangoScriptAsset.h"
#include "BangoScriptPath.h"
#include "Misc/DataValidation.h"

#define LOCTEXT_NAMESPACE "BangoExecPathValidator"

bool UBangoExecPathValidator::CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const
{
	return InObject != nullptr && InObject->IsA<UBangoScriptAsset>();
}

EDataValidationResult UBangoExecPathValidator::ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context)
{
	const UBangoScriptAsset* Script = CastChecked<UBangoScriptAsset>(InAsset);
	const FString Name = Script->GetScriptName();
	TArray<Bango::FBangoWrittenScriptPath> Paths;
	Bango::FindExecPaths(Script->Source, Paths);
	IAssetRegistry* Registry = IAssetRegistry::Get();
	for (const Bango::FBangoWrittenScriptPath& Written : Paths)
	{
		FString PackagePath;
		FString Error;
		if (!Bango::ResolveScriptPath(Written.Path, Bango::GetScriptPathFolder(Name), PackagePath, Error))
		{
			AssetMessage(InAssetData, EMessageSeverity::Error, FText::Format(
				LOCTEXT("BadPath", "Bango: Exec(\"{0}\") on line {1} of {2} isn't a script path: {3}"),
				FText::FromString(Written.Path), FText::AsNumber(Written.Line), FText::FromString(Name), FText::FromString(Error)));
			continue;
		}
		bool bFound = false;
		if (Registry)
		{
			TArray<FAssetData> Assets;
			Registry->GetAssetsByPackageName(FName(*PackagePath), Assets);
			for (const FAssetData& Asset : Assets)
			{
				bFound |= Asset.AssetClassPath == UBangoScriptAsset::StaticClass()->GetClassPathName();
			}
		}
		if (!bFound)
		{
			AssetMessage(InAssetData, EMessageSeverity::Error, FText::Format(
				LOCTEXT("NotFound", "Bango: Exec(\"{0}\") on line {1} of {2} runs {3}, but there's no Bango Script asset there. Check the path (it's relative to the script's folder unless it starts with /), or make the script."),
				FText::FromString(Written.Path), FText::AsNumber(Written.Line), FText::FromString(Name), FText::FromString(PackagePath)));
		}
	}
	if (GetValidationResult() != EDataValidationResult::Invalid)
	{
		AssetPasses(InAsset);
	}
	return GetValidationResult();
}

#undef LOCTEXT_NAMESPACE
