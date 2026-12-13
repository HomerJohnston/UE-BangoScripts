#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SEditableText;

/**
 * The jump tag (spec section 12, Then jumps): where a Then pin or an entry jumps to a label, as a text box. Empty, it's
 * a faint solid grey pill; in use (a label typed, or being typed), it's a small dark tag, `-> name` (an arrow), in the goto lines'
 * colour, red when the graph has no such label. Click it to type: Enter or clicking away puts it in, Esc goes back, and
 * emptying it removes the jump. A name that's refused is reported in a notification, and the box goes back.
 *
 * SBangoGraphPin puts one beside each free Then pin; FBangoNodeDecoratorContext::MakeEntryJumpTag makes one for an
 * entry's `->` (BangoScripts' own slot entry rows use it, and so can a decorator's).
 */
class BANGOSCRIPTSSCRIPTEDITOR_API SBangoJumpTag : public SCompoundWidget
{
public:
	/** Sets the jump (empty: none) as one undoable change; false, with why, if it's refused. */
	using FSetLabel = TFunction<bool(const FString& Label, FString& OutError)>;
	/**
	 * Each time it's drawn with a jump: its right side, halfway down (where its goto line starts), and its whole box, in
	 * the panel's draw space (for the box drawn in its place while its node is zoomed out, v0.249).
	 */
	using FOnDrawn = TFunction<void(const FVector2f& LineStart, const FSlateRect& Bounds)>;

	SLATE_BEGIN_ARGS(SBangoJumpTag)
		: _ForInput(false)
		{}
		/** The label it jumps to; empty for none. */
		SLATE_ATTRIBUTE(FString, Label)
		/** Whether the graph has a label with that name (when there's one): if not, the tag is red. */
		SLATE_ATTRIBUTE(bool, LabelExists)
		SLATE_ARGUMENT(FSetLabel, OnSetLabel)
		SLATE_ARGUMENT(FOnDrawn, OnDrawn)
		/** Its tooltip while empty (else one that says what it does). */
		SLATE_ARGUMENT(FText, EmptyToolTip)
		/**
		 * A label badge on an input pin (spec v0.188), not a jump: `name →`, the arrow after the name, pointing into the
		 * pin; red when LabelExists is false (for a badge: when the name isn't the graph's only label of that name);
		 * OnDrawn gives its left side (where goto lines end).
		 */
		SLATE_ARGUMENT(bool, ForInput)
		/** Show it empty even with Show Empty Label Badges off (a label badge while a wire is dragged over its pin). */
		SLATE_ATTRIBUTE(bool, ShowWhenEmpty)
		/**
		 * While true, an empty one shown by Show Empty Label Badges is hidden, its space kept (the graph zoomed out to
		 * Medium detail, v0.247). ShowWhenEmpty still shows it.
		 */
		SLATE_ATTRIBUTE(bool, HideWhenEmpty)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Whether it shows a jump: it has one, or one is being typed. */
	bool IsInUse() const;

	/**
	 * Whether the name shows beside the arrow: not an automatic one (`_001`) while the editor setting Collapse
	 * Automatic Labels is on, unless it's being typed in (clicking the arrow opens it).
	 */
	bool IsNameShown() const;

	//~ Begin SWidget
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	//~ End SWidget

private:
	FString GetLabel() const;
	bool IsMissing() const;
	FLinearColor GetTextColor() const;
	FSlateColor GetOutlineColor() const;
	FSlateColor GetFillColor() const;
	float GetMinWidth() const;
	FText GetTagToolTip() const;
	void OnCommitted(const FText& Text, ETextCommit::Type Commit);

	TAttribute<FString> Label;
	TAttribute<bool> LabelExists;
	FSetLabel OnSetLabel;
	FOnDrawn OnDrawn;
	FText EmptyToolTip;
	bool bForInput = false;
	TAttribute<bool> ShowWhenEmpty;
	TAttribute<bool> HideWhenEmpty;
	TSharedPtr<SEditableText> TextBox;
};
