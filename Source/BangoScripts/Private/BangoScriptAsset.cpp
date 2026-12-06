#include "BangoScriptAsset.h"

#include "UObject/Package.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "BangoGraphEdit.h"
#include "Bango.h"
#include "BangoCompiler.h"
#include "UObject/AssetRegistryTagsContext.h"
#endif

#if WITH_EDITORONLY_DATA
#include "BangoLocalization.h"
#include "BangoLog.h"
#include "BangoText.h"
#include "Serialization/PropertyLocalizationDataGathering.h"
#endif

FString UBangoScriptAsset::GetScriptName() const
{
	const UPackage* Package = GetOutermost();
	return Package ? Package->GetName() : GetName();
}

#if WITH_EDITORONLY_DATA
namespace BangoScriptAssetPrivate
{
	/**
	 * Localization gathering for Bango Script assets (spec section 15, Translation): the script's text isn't in text
	 * properties, so its LOCTEXTs are reported here, with their namespaces, keys and translator notes. This runs when
	 * the asset is saved (the result is kept in the package for "Gather from Packages"), and while gathering.
	 */
	void GatherBangoScriptForLocalization(const UObject* Object, FPropertyLocalizationDataGatherer& Gatherer, const EPropertyLocalizationGathererTextFlags GatherTextFlags)
	{
		Gatherer.GatherLocalizationDataFromObject(Object, GatherTextFlags); // its ordinary properties, as for any object

		const UBangoScriptAsset* Script = CastChecked<UBangoScriptAsset>(Object);
		const FString FileName = Script->GetScriptName() + TEXT(".bango");
		TArray<FBangoLocalizedTextInfo> Texts;
		FString Error;
		if (!Bango::GetLocalizedTexts(Script->Source, FileName, Texts, Error))
		{
			UE_LOG(LogBango, Warning, TEXT("%s doesn't read, so its texts weren't gathered for translation: %s"), *FileName, *Error);
			return;
		}
		for (const FBangoLocalizedTextInfo& Text : Texts)
		{
			Gatherer.GatherTextInstance(Bango::MakeLocalizedText(Text.Namespace, Text.Key, Text.Source, Text.Notes),
				FString::Printf(TEXT("%s(%d:%d)"), *FileName, Text.Line, Text.Column), /*bIsEditorOnly*/ false);
		}
	}

	static FAutoRegisterLocalizationDataGatheringCallback AutomaticRegistrationOfLocalizationGatherer(
		UBangoScriptAsset::StaticClass(), &GatherBangoScriptForLocalization);
}
#endif

#if WITH_EDITOR
const FName UBangoScriptAsset::EntryIdsTag(TEXT("BangoEntryIds"));
const FName UBangoScriptAsset::EntryKeysTag(TEXT("BangoEntryKeys"));
const FName UBangoScriptAsset::UniqueIdsTag(TEXT("BangoUniqueIds"));

void UBangoScriptAsset::GetAssetRegistryTags(FAssetRegistryTagsContext Context) const
{
	Super::GetAssetRegistryTags(Context);
	TArray<int32> Ids;
	Bango::FindEntryIds(Source, Ids);
	FString Joined;
	for (const int32 Id : Ids)
	{
		Joined += Joined.IsEmpty() ? FString::FromInt(Id) : TEXT(",") + FString::FromInt(Id);
	}
	Context.AddTag(FAssetRegistryTag(EntryIdsTag, Joined, FAssetRegistryTag::TT_Hidden));

	// The keys of its entries keyed by their text: one per line (a key may hold any character but a line break).
	TArray<FString> Keys;
	Bango::FindEntryTextKeys(Source, FBangoModule::Get().GetCommands(), Keys);
	Context.AddTag(FAssetRegistryTag(EntryKeysTag, FString::Join(Keys, TEXT("\n")), FAssetRegistryTag::TT_Hidden));

	// The UIDs of its UniqueId commands' calls (Once).
	TArray<int64> Uids;
	Bango::FindUniqueIds(Source, FBangoModule::Get().GetCommands(), Uids);
	FString JoinedUids;
	for (const int64 Uid : Uids)
	{
		if (!JoinedUids.IsEmpty())
		{
			JoinedUids += TEXT(",");
		}
		JoinedUids += FString::Printf(TEXT("%lld"), (long long)Uid);
	}
	Context.AddTag(FAssetRegistryTag(UniqueIdsTag, JoinedUids, FAssetRegistryTag::TT_Hidden));
}

void Bango::CollectProjectUniqueIds(TArray<FBangoUniqueIdUse>& OutUses)
{
	OutUses.Reset();
	IAssetRegistry* Registry = IAssetRegistry::Get();
	if (!Registry)
	{
		return;
	}
	TArray<FAssetData> Assets;
	Registry->GetAssetsByClass(UBangoScriptAsset::StaticClass()->GetClassPathName(), Assets, /*bSearchSubClasses*/ true);
	for (const FAssetData& Data : Assets)
	{
		const FString Script = Data.PackageName.ToString();
		if (const UBangoScriptAsset* Loaded = Cast<UBangoScriptAsset>(Data.FastGetAsset(/*bLoad*/ false)))
		{
			TArray<int64> Ids;
			TArray<int32> Lines;
			FindUniqueIds(Loaded->Source, FBangoModule::Get().GetCommands(), Ids, &Lines);
			for (int32 Index = 0; Index < Ids.Num(); ++Index)
			{
				FBangoUniqueIdUse& Use = OutUses.AddDefaulted_GetRef();
				Use.Id = Ids[Index];
				Use.Script = Script;
				Use.Line = Lines[Index];
			}
			continue;
		}
		FString Value;
		if (!Data.GetTagValue(UBangoScriptAsset::UniqueIdsTag, Value) || Value.IsEmpty())
		{
			continue;
		}
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","));
		for (const FString& Part : Parts)
		{
			FBangoUniqueIdUse& Use = OutUses.AddDefaulted_GetRef();
			Use.Id = FCString::Atoi64(*Part);
			Use.Script = Script;
		}
	}
}

void Bango::CollectProjectEntryKeys(TArray<FBangoEntryKeyUse>& OutUses)
{
	OutUses.Reset();
	IAssetRegistry* Registry = IAssetRegistry::Get();
	if (!Registry)
	{
		return;
	}
	TArray<FAssetData> Assets;
	Registry->GetAssetsByClass(UBangoScriptAsset::StaticClass()->GetClassPathName(), Assets, /*bSearchSubClasses*/ true);
	for (const FAssetData& Data : Assets)
	{
		const FString Script = Data.PackageName.ToString();
		if (const UBangoScriptAsset* Loaded = Cast<UBangoScriptAsset>(Data.FastGetAsset(/*bLoad*/ false)))
		{
			TArray<FString> Keys;
			TArray<int32> Lines;
			FindEntryTextKeys(Loaded->Source, FBangoModule::Get().GetCommands(), Keys, &Lines);
			for (int32 Index = 0; Index < Keys.Num(); ++Index)
			{
				FBangoEntryKeyUse& Use = OutUses.AddDefaulted_GetRef();
				Use.Key = Keys[Index];
				Use.Script = Script;
				Use.Line = Lines[Index];
			}
			continue;
		}
		FString Value;
		if (!Data.GetTagValue(UBangoScriptAsset::EntryKeysTag, Value) || Value.IsEmpty())
		{
			continue;
		}
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT("\n"));
		for (const FString& Part : Parts)
		{
			FBangoEntryKeyUse& Use = OutUses.AddDefaulted_GetRef();
			Use.Key = Part;
			Use.Script = Script;
		}
	}
}

void Bango::CollectProjectEntryIds(TArray<FBangoEntryIdUse>& OutUses)
{
	OutUses.Reset();
	IAssetRegistry* Registry = IAssetRegistry::Get();
	if (!Registry)
	{
		return;
	}
	TArray<FAssetData> Assets;
	Registry->GetAssetsByClass(UBangoScriptAsset::StaticClass()->GetClassPathName(), Assets, /*bSearchSubClasses*/ true);
	for (const FAssetData& Data : Assets)
	{
		const FString Script = Data.PackageName.ToString();
		if (const UBangoScriptAsset* Loaded = Cast<UBangoScriptAsset>(Data.FastGetAsset(/*bLoad*/ false)))
		{
			TArray<int32> Ids;
			TArray<int32> Lines;
			FindEntryIds(Loaded->Source, Ids, &Lines);
			for (int32 Index = 0; Index < Ids.Num(); ++Index)
			{
				FBangoEntryIdUse& Use = OutUses.AddDefaulted_GetRef();
				Use.Id = Ids[Index];
				Use.Script = Script;
				Use.Line = Lines[Index];
			}
			continue;
		}
		FString Value;
		if (!Data.GetTagValue(UBangoScriptAsset::EntryIdsTag, Value) || Value.IsEmpty())
		{
			continue;
		}
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(","));
		for (const FString& Part : Parts)
		{
			FBangoEntryIdUse& Use = OutUses.AddDefaulted_GetRef();
			Use.Id = FCString::Atoi(*Part);
			Use.Script = Script;
		}
	}
}
#endif
