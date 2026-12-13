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
	/**
	 * A wire dragged over an input that can have a label badge shows the badge (empty too), and says whether it's over
	 * the badge (UBangoEdGraphSchema::SetBadgeDropPin): dropped there, it jumps to the node's label; on the pin, it's a wire.
	 */
	virtual void OnDragEnter(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	/**
	 * A right-click on the half of the pin outside its node: the graph panel only looks for a node (and its pins) under
	 * the mouse inside a node's own rectangle, so it would offer the graph's menu there. The pin takes the click itself
	 * and opens its own menu, as a right-click on its inner half does.
	 */
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	//~ End SWidget

private:
	const FSlateBrush* GetCircleBrush() const;
	/** Its node's Then jump, if this is the Then pin of a node with one; else empty. */
	FString GetJumpLabel() const;

	/** Its node, if this is an unwired Then pin that can carry a jump (it shows the jump tag); else null. */
	class UBangoEdGraphNode* GetJumpTagNode() const;
	/** The jump tag beside a free Then pin, or (on an input) its node's label badge. */
	TSharedRef<SWidget> MakeJumpTag();
	/** Whether its node's graph is zoomed out to Medium detail or further (UBangoEdGraphNode::bZoomedOut): an empty tag hides. */
	bool IsOwnerZoomedOut() const;
	/** Its node, if this is the input of a node with a label badge; else null. */
	class UBangoEdGraphNode* GetBadgeNode() const;
	/** Its node, if this is the input of a node that can have a label badge (with one or not); else null. */
	class UBangoEdGraphNode* GetBadgeHostNode() const;
	/** An input's badge: shown with a label; empty (a pill to type a new label in) only while the input has no wire. */
	EVisibility GetInputTagVisibility() const;
	/** If this is an entry's pin (an entry drawn in its row, UBangoEdGraphNode::IsEntryJumpPin): the entry's `-> label`; else empty. */
	FString GetEntryJumpLabel() const;
	EVisibility GetJumpTagVisibility() const;
	FVector2D GetJumpTagPosition() const;
	FVector2D GetJumpTagSlotSize() const;

	TSharedPtr<SWidget> JumpTag;
	/** A wire is being dragged over this pin (or its badge), and it can have a badge. */
	bool bWireDragOver = false;
	/** ... and it's over the badge. */
	bool bWireOverBadge = false;
	/** Sets bWireOverBadge from where the drag is, telling the schema and the drag (its hint) when it changes. */
	void UpdateWireOverBadge(const FDragDropEvent& DragDropEvent);
	FSlateColor GetCircleColor() const;

	bool bPaintsLabel = true;
	/** The right button went down on the pin's half outside its node (OnMouseButtonDown): its menu opens when it's let go. */
	bool bRightPressOutsideNode = false;
};
