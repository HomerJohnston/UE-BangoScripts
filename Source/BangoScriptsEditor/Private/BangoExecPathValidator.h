#pragma once

#include "CoreMinimal.h"
#include "EditorValidatorBase.h"
#include "BangoExecPathValidator.generated.h"

/**
 * Checks the script paths a Bango Script asset runs with Exec (spec section 7, Exec): each `Exec("...")` whose path is
 * written as a string (Bango::FindExecPaths) must be a script path, and lead to a Bango Script asset (relative to the
 * script's folder, or full), or it's an error naming the line. A path worked out while running isn't checked.
 *
 * Runs wherever Unreal's data validation does: on save, on Validate Assets, and in a cook run with
 * `-RunAssetValidation`.
 */
UCLASS()
class UBangoExecPathValidator : public UEditorValidatorBase
{
	GENERATED_BODY()

protected:
	virtual bool CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const override;
	virtual EDataValidationResult ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context) override;
};
