#pragma once

#include "CoreMinimal.h"

class FSlateStyleSet;
struct FSlateBrush;

/**
 * Slate style for the Bango graph editor. Icons live in Plugins/BangoScripts/Resources/Icons as SVG files;
 * replace them there to restyle the editor (keep the file names).
 */
class FBangoEditorStyle
{
public:
	static void Initialize();
	static void Shutdown();

	/**
	 * The icon for a field's type ("int", "string[]", "any", ...) and the colour to tint it with.
	 * Arrays use the array icon tinted with their element type's colour. Returns null for an empty type.
	 */
	static const FSlateBrush* GetTypeIcon(const FString& TypeHint, FLinearColor& OutTint);

	/**
	 * The icon for a field that names a variable, `(x)`, tinted with its type's colour if the type is known
	 * (VariableType may be empty). Never null once the style is initialized.
	 */
	static const FSlateBrush* GetVariableIcon(const FString& VariableType, FLinearColor& OutTint);

	/** The icon and tint for a layout field: the variable icon for variable fields, else its type's icon (or null). */
	static const FSlateBrush* GetFieldIcon(const struct FBangoNodeField& Field, FLinearColor& OutTint);

	/** A pin circle with no wire: dark grey, so the pins still to be wired stand out from the ones that are. */
	static FLinearColor GetDisconnectedPinColor();

	/** An exec pin's circle: filled when connected, a ring when not. Never null once the style is initialized. */
	static const FSlateBrush* GetPinBrush(bool bConnected);

	/** A compact Go To node's knot (names that start with _): a diamond, filled when wired, an outline when not. Never null once the style is initialized. */
	static const FSlateBrush* GetDiamondKnotBrush(bool bConnected);

	/** A Then output's label, in place of the word: a dot with an arrow pointing away from it, white (tint it). Null before the style is initialized. */
	static const FSlateBrush* GetThenIcon();

	/** A Go To node's title button that shows its label: an arrow into a ring, white (tint it). Null before the style is initialized. */
	static const FSlateBrush* GetGotoLabelIcon();

	/**
	 * An entry flag's icon (Bango::GraphEntryOnce, GraphEntryFallback), 12 high, white (tint it); null for any other.
	 * In the style set by name too: Bango.Flag.Once, Bango.Flag.Fallback.
	 */
	static const FSlateBrush* GetEntryFlagIcon(uint8 Flag);

	/** A Bango script's icon (Resources/ClassIcons/Icon_Script.svg), 16x16, in its own colours. Never null. */
	static const FSlateBrush* GetScriptIcon();

	/** The inline script box's Edit button icon (Resources/ButtonIcons/Icon_EditScript.svg), 16x16, white to tint. Never null. */
	static const FSlateBrush* GetEditScriptIcon();

	/** The style set's name, and the script icon's brush name in it, for an FSlateIcon (like a menu entry's). */
	static FName GetStyleSetName();
	static FName GetScriptIconName();

	/** A plain white rectangle, to be tinted (like the script tabs' backgrounds). Never null. */
	static const FSlateBrush* GetWhiteBrush();

private:
	static TSharedPtr<FSlateStyleSet> StyleSet;
};
