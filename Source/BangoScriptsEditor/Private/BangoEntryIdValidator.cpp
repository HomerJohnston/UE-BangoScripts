#include "BangoEntryIdValidator.h"

#include "BangoGraphEdit.h"
#include "BangoScriptAsset.h"
#include "Misc/DataValidation.h"

#define LOCTEXT_NAMESPACE "BangoEntryIdValidator"

bool UBangoEntryIdValidator::CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const
{
	return InObject != nullptr && InObject->IsA<UBangoScriptAsset>();
}

EDataValidationResult UBangoEntryIdValidator::ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context)
{
	const UBangoScriptAsset* Script = CastChecked<UBangoScriptAsset>(InAsset);
	const FString Name = Script->GetScriptName();
	TArray<int32> Ids;
	TArray<int32> Lines;
	Bango::FindEntryIds(Script->Source, Ids, &Lines);
	if (Ids.Num() > 0)
	{
		// Where each ID is used in the other scripts.
		TArray<FBangoEntryIdUse> Uses;
		Bango::CollectProjectEntryIds(Uses);
		TMap<int32, const FBangoEntryIdUse*> Elsewhere;
		for (const FBangoEntryIdUse& Use : Uses)
		{
			if (Use.Script != Name && !Elsewhere.Contains(Use.Id))
			{
				Elsewhere.Add(Use.Id, &Use);
			}
		}
		TMap<int32, int32> Seen; // ID -> its first line here
		for (int32 Index = 0; Index < Ids.Num(); ++Index)
		{
			const int32 Id = Ids[Index];
			if (const int32* FirstLine = Seen.Find(Id))
			{
				AssetMessage(InAssetData, EMessageSeverity::Error, FText::Format(
					LOCTEXT("Twice", "Bango: entry ID {0} is used twice in {1}, on lines {2} and {3}. Every entry needs an ID of its own."),
					FText::AsNumber(Id, &FNumberFormattingOptions::DefaultNoGrouping()), FText::FromString(Name), FText::AsNumber(*FirstLine), FText::AsNumber(Lines[Index])));
				continue;
			}
			Seen.Add(Id, Lines[Index]);
			if (const FBangoEntryIdUse* const* Other = Elsewhere.Find(Id))
			{
				const FString Where = (*Other)->Line > 0 ? FString::Printf(TEXT("%s (line %d)"), *(*Other)->Script, (*Other)->Line) : (*Other)->Script;
				AssetMessage(InAssetData, EMessageSeverity::Error, FText::Format(
					LOCTEXT("Elsewhere", "Bango: entry ID {0} (line {1} of {2}) is also used in {3}. Entry IDs are unique across the project: give one of them another (a new entry in the graph editor gets a free one)."),
					FText::AsNumber(Id, &FNumberFormattingOptions::DefaultNoGrouping()), FText::AsNumber(Lines[Index]), FText::FromString(Name), FText::FromString(Where)));
			}
		}
	}
	if (GetValidationResult() != EDataValidationResult::Invalid)
	{
		AssetPasses(InAsset);
	}
	return GetValidationResult();
}

#undef LOCTEXT_NAMESPACE
