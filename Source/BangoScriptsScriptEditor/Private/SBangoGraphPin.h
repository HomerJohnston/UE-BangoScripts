#pragma once

#include "CoreMinimal.h"
#include "SGraphPin.h"

/**
 * A Bango exec pin: a circle (filled when connected, a ring when not) that sits centred on the edge of its node,
 * with its name painted outside the node, a little above the wire: to the left of an input (right-aligned) and to
 * the right of an output (left-aligned). The name takes no space in the node and doesn't catch the mouse.
 */
class SBangoGraphPin : public SGraphPin
{
public:
	SLATE_BEGIN_ARGS(SBangoGraphPin) {}
	SLATE_END_ARGS()

	/** The circle's width and height. SBangoGraphNode uses it to put the circle's centre on the node's edge. */
	static constexpr float PinSize = 10.0f;

	void Construct(const FArguments& InArgs, UEdGraphPin* InPin);

	/**
	 * Space between the Then pin and its jump tag (SBangoJumpTag): just right of an unwired Then pin that can carry a
	 * jump (UBangoEdGraphNode::ThenGoto). FBangoConnectionDrawingPolicy starts the jump's goto line at its right side
	 * (UBangoEdGraphNode::ThenGotoAnchor).
	 */
	static constexpr float JumpTagGap = 3.0f;

	/** Whether its name is painted beside it (not for a pin a node decorator placed: it draws its own, if any). */
	void SetPaintsLabel(bool bInPaintsLabel) { bPaintsLabel = bInPaintsLabel; }

	//~ Begin SWidget
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	//~ End SWidget

private:
	const FSlateBrush* GetCircleBrush() const;
	/** Its node's Then jump, if this is the Then pin of a node with one; else empty. */
	FString GetJumpLabel() const;

	/** Its node, if this is an unwired Then pin that can carry a jump (it shows the jump tag); else null. */
	class UBangoEdGraphNode* GetJumpTagNode() const;
	/** The jump tag beside a free Then pin, or (on an input) its node's label badge. */
	TSharedRef<SWidget> MakeJumpTag();
	/** Its node, if this is the input of a node with a label badge; else null. */
	class UBangoEdGraphNode* GetBadgeNode() const;
	EVisibility GetJumpTagVisibility() const;
	FVector2D GetJumpTagPosition() const;
	FVector2D GetJumpTagSlotSize() const;

	TSharedPtr<SWidget> JumpTag;
	FSlateColor GetCircleColor() const;

	bool bPaintsLabel = true;
};
