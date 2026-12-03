#include "BangoEntryIdValidator.h"

#include "BangoGraphEdit.h"
#include "Bango.h"
#include "BangoCompiler.h"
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
	// The keys of its entries keyed by their text: unique across the project too, whatever their namespace.
	TArray<FString> Keys;
	TArray<int32> KeyLines;
	Bango::FindEntryTextKeys(Script->Source, FBangoModule::Get().GetCommands(), Keys, &KeyLines);
	if (Keys.Num() > 0)
	{
		TArray<FBangoEntryKeyUse> KeyUses;
		Bango::CollectProjectEntryKeys(KeyUses);
		TMap<FString, const FBangoEntryKeyUse*> KeyElsewhere;
		for (const FBangoEntryKeyUse& Use : KeyUses)
		{
			if (Use.Script != Name && !KeyElsewhere.Contains(Use.Key))
			{
				KeyElsewhere.Add(Use.Key, &Use);
			}
		}
		TMap<FString, int32> KeySeen; // key -> its first line here
		for (int32 Index = 0; Index < Keys.Num(); ++Index)
		{
			const FString& Key = Keys[Index];
			if (const int32* FirstLine = KeySeen.Find(Key))
			{
				AssetMessage(InAssetData, EMessageSeverity::Error, FText::Format(
					LOCTEXT("KeyTwice", "Bango: entry key {0} is used twice in {1}, on lines {2} and {3}. Every entry needs a key of its own."),
					FText::FromString(Key), FText::FromString(Name), FText::AsNumber(*FirstLine), FText::AsNumber(KeyLines[Index])));
				continue;
			}
			KeySeen.Add(Key, KeyLines[Index]);
			if (const FBangoEntryKeyUse* const* Other = KeyElsewhere.Find(Key))
			{
				const FString Where = (*Other)->Line > 0 ? FString::Printf(TEXT("%s (line %d)"), *(*Other)->Script, (*Other)->Line) : (*Other)->Script;
				AssetMessage(InAssetData, EMessageSeverity::Error, FText::Format(
					LOCTEXT("KeyElsewhere", "Bango: entry key {0} (line {1} of {2}) is also used in {3}. An entry keyed by its text has its line's key as its ID, unique across the project whatever its namespace: give one of them a new key."),
					FText::FromString(Key), FText::AsNumber(KeyLines[Index]), FText::FromString(Name), FText::FromString(Where)));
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
