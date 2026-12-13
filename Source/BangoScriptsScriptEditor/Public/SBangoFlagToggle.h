#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

struct FBangoEntryFlagInfo;
struct FSlateBrush;

/**
 * The flag badge (spec section 12, Once badges; BangoYap request 25): a small dark rounded badge holding a toggle with
 * a flag's icon (or its label, with none), bright when on and dim when off; red, at full strength, when it's set where
 * it doesn't belong (to be turned off); dim and not clickable while it can't be changed (a game playing in the editor).
 * A node's once badge is one; a decorator can make its own (FBangoNodeDecoratorContext::MakeEntryFlagToggle binds one to
 * an entry's flag) and decide where it goes and when it shows (the once badge: while on; off, only while its node is
 * selected, SBangoEntryDragRow::AreControlsShown; or on hover, FBangoHoverReveal).
 *
 * OnToggled is called on the next tick, not while the click is handled, so a change that draws the node again (and
 * makes this widget anew) is safe.
 */
class BANGOSCRIPTSSCRIPTEDITOR_API SBangoFlagToggle : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnToggled, bool /*bNowOn*/);

	SLATE_BEGIN_ARGS(SBangoFlagToggle)
		: _Icon(nullptr)
		, _IsOn(false)
		, _Warning(false)
		{}
		/** The flag's icon (Bango::GetEntryFlagIcon); null: Label is shown instead. */
		SLATE_ARGUMENT(const FSlateBrush*, Icon)
		SLATE_ARGUMENT(FText, Label)
		SLATE_ATTRIBUTE(bool, IsOn)
		/** Drawn red: the flag is set where it doesn't belong (a misplaced fallback or tailOnly, a flag the command doesn't declare). */
		SLATE_ATTRIBUTE(bool, Warning)
		/** False: dim and not clickable. Unset, it's false only while a game plays in the editor. */
		SLATE_ATTRIBUTE(bool, IsEditable)
		/** Clicked: the flag's state wanted now, on the next tick. */
		SLATE_EVENT(FOnToggled, OnToggled)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	FSlateColor GetContentColor() const;

	TAttribute<bool> IsOn;
	TAttribute<bool> Warning;
	TAttribute<bool> IsEditable;
	FOnToggled OnToggled;
};

/**
 * Shows something while an area is hovered and for a moment after (Linger seconds), so the pointer can cross a gap to
 * it. Call Update as it's drawn (or arranged). (A node's once badge doesn't use it any more: off, it shows only while
 * its node is selected, as an entry row's controls do, SBangoEntryDragRow::AreControlsShown.)
 */
class BANGOSCRIPTSSCRIPTEDITOR_API FBangoHoverReveal
{
public:
	static constexpr double DefaultLinger = 0.4;

	explicit FBangoHoverReveal(double InLinger = DefaultLinger) : Linger(InLinger) {}

	/** Whether to show, now: bHoveredNow is whether the area (and what's shown, if it can be hovered) is hovered. */
	bool Update(bool bHoveredNow) const;

private:
	double Linger;
	mutable double LastHoverTime = -1.0;
};

namespace Bango
{
	/** The icon of the built-in entry flag Flag (Bango::GraphEntryOnce, GraphEntryFallback or GraphEntryTailOnly, BangoGraph.h), or null. */
	BANGOSCRIPTSSCRIPTEDITOR_API const FSlateBrush* GetEntryFlagIcon(uint8 Flag);
	/** The icon a command's own entry flag names (FBangoEntryFlagInfo::IconStyle and IconBrush), or null: none, or not found. */
	BANGOSCRIPTSSCRIPTEDITOR_API const FSlateBrush* GetEntryFlagIcon(const FBangoEntryFlagInfo& Info);
}
