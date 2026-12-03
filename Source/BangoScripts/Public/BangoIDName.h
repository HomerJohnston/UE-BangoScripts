#pragma once

#include "CoreMinimal.h"
#include "BangoIDName.generated.h"

/**
 * A Bango ID name, as scripts write it after an '@' (`@john`): an FName, in a struct of its own only so the details
 * panel can show it with an '@' in front (FBangoIDNameCustomization). It converts to an FName implicitly. The same
 * whatever its case, like the names themselves.
 */
USTRUCT(BlueprintType, meta = (DisplayName = "Bango ID Name"))
struct BANGOSCRIPTS_API FBangoIDName
{
	GENERATED_BODY()

	FBangoIDName() = default;
	FBangoIDName(FName InName) : Name(InName) {}
	FBangoIDName(const TCHAR* InName) : Name(InName) {}

	/** The name, without the '@'. Letters, digits and '_', not starting with a digit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bango")
	FName Name;

	operator FName() const { return Name; }
	bool IsNone() const { return Name.IsNone(); }

	friend bool operator==(const FBangoIDName& A, const FBangoIDName& B) { return A.Name == B.Name; }
	friend bool operator!=(const FBangoIDName& A, const FBangoIDName& B) { return A.Name != B.Name; }
	friend uint32 GetTypeHash(const FBangoIDName& IDName) { return GetTypeHash(IDName.Name); }
};
