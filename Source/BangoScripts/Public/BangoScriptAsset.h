#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "BangoScriptAsset.generated.h"

struct FBangoScriptCompiled;

/**
 * A Bango script (Bango spec section 15): an asset anywhere in Content, named by its asset path ("/Game/Quests/Intro").
 *
 * Embedded: Source is the script. Linked (bLinked): the script is the .bango file next to this asset, with the same
 * name (Intro.uasset and Intro.bango), and the file always wins: Source is a copy of it, kept for packaged games and
 * the runtime, refreshed by the editor whenever the file changes.
 */
UCLASS(BlueprintType, meta = (DisplayName = "Bango Script"))
class BANGOSCRIPTS_API UBangoScriptAsset : public UObject
{
	GENERATED_BODY()

public:
	/** The script's text (for a linked script, a copy of its .bango file). Compiled when the script is first spawned. */
	UPROPERTY()
	FString Source;

	/** The script's name: its asset path, like "/Game/Quests/Intro". */
	FString GetScriptName() const;

	/**
	 * FBangoScriptCache's: what this script was last compiled as, or null, so spawning it again unchanged compares its
	 * text instead of looking it up by name. Not saved. Checked against the asset each time it's used.
	 */
	mutable TSharedPtr<const FBangoScriptCompiled> LastCompiled;

#if WITH_EDITORONLY_DATA
	/** The script is the .bango file next to this asset (same folder, same name), and Source is a copy of it. */
	UPROPERTY(VisibleAnywhere, AssetRegistrySearchable, Category = "Bango")
	bool bLinked = false;

	/** A hash of the linked file's text as last read or written, so a real change to the file can be told from the editor's own save. */
	UPROPERTY(AssetRegistrySearchable)
	FString SourceFileHash;
#endif

#if WITH_EDITOR
	/** The asset registry tag with the entry IDs in its text (EntryIdsTag: "56,123457,..."), for finding them across the project unloaded. */
	virtual void GetAssetRegistryTags(FAssetRegistryTagsContext Context) const override;
	static const FName EntryIdsTag;
	/** The asset registry tag with the keys of its entries keyed by their text (one per line), as EntryIdsTag. */
	static const FName EntryKeysTag;
	/** The asset registry tag with the UIDs of its UniqueId commands' calls (`Once(482913)`: "482913,-7,..."), as EntryIdsTag. */
	static const FName UniqueIdsTag;
#endif
};

#if WITH_EDITOR
/** Where an entry key is used (Bango::CollectProjectEntryKeys). */
struct FBangoEntryKeyUse
{
	FString Key;
	/** The script's name (its asset path, as UBangoScriptAsset::GetScriptName). */
	FString Script;
	/** Its line, from 1; 0 if it was read from the asset's tag (an asset that isn't loaded). */
	int32 Line = 0;
};

/** Where a UID is used (Bango::CollectProjectUniqueIds). */
struct FBangoUniqueIdUse
{
	int64 Id = 0;
	/** The script's name (its asset path, as UBangoScriptAsset::GetScriptName). */
	FString Script;
	/** Its line, from 1; 0 if it was read from the asset's tag (an asset that isn't loaded). */
	int32 Line = 0;
};

/** Where an entry ID is used (Bango::CollectProjectEntryIds). */
struct FBangoEntryIdUse
{
	int32 Id = 0;
	/** The script's name (its asset path, as UBangoScriptAsset::GetScriptName). */
	FString Script;
	/** Its line, from 1; 0 if it was read from the asset's tag (an asset that isn't loaded). */
	int32 Line = 0;
};

namespace Bango
{
	/**
	 * Every entry ID in the project's Bango Script assets (spec section 7, Commands with entries: IDs are meant to be
	 * unique across the project): a loaded asset's from its text as it is; any other's from its asset registry tag,
	 * as of its last save. Inline scripts aren't included.
	 */
	BANGOSCRIPTS_API void CollectProjectEntryIds(TArray<FBangoEntryIdUse>& OutUses);

	/**
	 * Every entry key in the project's Bango Script assets: the keys of entries keyed by their text (spec section 7,
	 * Entries keyed by their text), as CollectProjectEntryIds, with the commands registered now (Bango::FindEntryTextKeys).
	 */
	BANGOSCRIPTS_API void CollectProjectEntryKeys(TArray<FBangoEntryKeyUse>& OutUses);

	/**
	 * Every UID in the project's Bango Script assets (spec section 7, Unique IDs: UniqueId commands' calls, like
	 * `Once(482913)`), as CollectProjectEntryIds, with the commands registered now (Bango::FindUniqueIds).
	 */
	BANGOSCRIPTS_API void CollectProjectUniqueIds(TArray<FBangoUniqueIdUse>& OutUses);
}
#endif
