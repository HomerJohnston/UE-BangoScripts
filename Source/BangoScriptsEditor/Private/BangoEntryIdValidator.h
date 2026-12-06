#pragma once

#include "CoreMinimal.h"
#include "EditorValidatorBase.h"
#include "BangoEntryIdValidator.generated.h"

/**
 * Also checks its UIDs (spec section 7, Unique IDs: Once(482913) and other UniqueId commands' calls), the same way,
 * among UIDs only (Bango::CollectProjectUniqueIds).
 *
 * Checks a Bango Script asset's entry IDs (spec section 7, Commands with entries), which are meant to be unique across
 * the project: an ID used twice in the script, or also used in another Bango Script asset, is an error naming where.
 * Other scripts are read as they are if loaded, else from their saved tag (Bango::CollectProjectEntryIds). Inline
 * scripts aren't checked.
 *
 * Runs wherever Unreal's data validation does: on save, on Validate Assets, and in a cook run with
 * `-RunAssetValidation`.
 */
UCLASS()
class UBangoEntryIdValidator : public UEditorValidatorBase
{
	GENERATED_BODY()

protected:
	virtual bool CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const override;
	virtual EDataValidationResult ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context) override;
};
