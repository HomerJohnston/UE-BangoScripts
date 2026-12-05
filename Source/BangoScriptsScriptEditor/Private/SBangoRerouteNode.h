#pragma once

#include "CoreMinimal.h"
#include "SGraphNodeKnot.h"

class UBangoEdGraphNode;

/**
 * A Bango reroute node, drawn like Blueprint's: one dot that is both the input and the output, with a
 * larger area around it to grab and move it. Drag from the dot to the left to wire its input, or to the
 * right to wire its output; Ctrl-drag moves it. The dot is grey, like the wires.
 *
 * Unlike Blueprint's, the grab area is two grid squares each way with the dot in its middle, so the dot sits
 * on a grid line, level with the pins of other nodes (SBangoGraphNode keeps those on grid lines too).
 */
class SBangoRerouteNode : public SGraphNodeKnot
{
public:
	SLATE_BEGIN_ARGS(SBangoRerouteNode) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UBangoEdGraphNode* InNode);

	//~ Begin SGraphNode
	virtual void UpdateGraphNode() override;
	virtual TSharedPtr<SGraphPin> CreatePinWidget(UEdGraphPin* Pin) const override;
	//~ End SGraphNode

	/** Width and height of the grab area: two grid squares, so its middle is on a grid line. */
	static float GetSize();
};

/** A reroute's dot. The input sits under the output and is drawn invisible, as in Blueprint. */
class SBangoReroutePin : public SGraphPinKnot
{
public:
	SLATE_BEGIN_ARGS(SBangoReroutePin) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UEdGraphPin* InPin);

protected:
	//~ Begin SGraphPin
	virtual FSlateColor GetPinColor() const override;
	/** The same circle as other Bango pins, at the same size (SBangoGraphPin::PinSize). */
	virtual const FSlateBrush* GetPinIcon() const override;
	//~ End SGraphPin
};

/**
 * The knot of a compact label or goto (a name that starts with _; SBangoGraphNode's compact form). A label's is a
 * reroute's dot. A goto's is a diamond, and only its input is drawn, unless something is wired from its output. Red
 * with a compile error, faded while disabled; an end cap on a label's unwired output where its section's chain ends.
 */
class SBangoJumpKnotPin : public SBangoReroutePin
{
public:
	SLATE_BEGIN_ARGS(SBangoJumpKnotPin) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UEdGraphPin* InPin);

	/** Whether the knot's output is drawn: a label's always, a goto's only while something is wired from it. */
	static bool ShowsOutput(const UEdGraphNode* Node);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

protected:
	//~ Begin SGraphPin
	virtual FSlateColor GetPinColor() const override;
	virtual const FSlateBrush* GetPinIcon() const override;
	//~ End SGraphPin

private:
	bool IsGoto() const;
};
