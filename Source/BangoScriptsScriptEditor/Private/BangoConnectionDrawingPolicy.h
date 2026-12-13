#pragma once

#include "CoreMinimal.h"
#include "ConnectionDrawingPolicy.h"
#include "EdGraphUtilities.h"

/**
 * Draws Bango wires: no arrowheads; a Then wire and the others each in their own colour and thickness (GetWireStyle).
 * A wire is straight lines with sharp (or rounded) corners (spec section 12, Pins and wires): it leaves its output
 * going right, turns a short way out (its kink), runs straight to the kink before its input, and turns into the input. How far out each kink is depends on which way the
 * wire goes (up or down), on the pin's place among its node's pins on that side, and on how many there are, so the
 * wires leaving one node's outputs fan out without crossing.
 */
class FBangoConnectionDrawingPolicy : public FConnectionDrawingPolicy
{
public:
	FBangoConnectionDrawingPolicy(int32 InBackLayerID, int32 InFrontLayerID, float InZoomFactor, const FSlateRect& InClippingRect, FSlateWindowElementList& InDrawElements);

	virtual void DetermineWiringStyle(UEdGraphPin* OutputPin, UEdGraphPin* InputPin, /*inout*/ FConnectionParams& Params) override;
	virtual void DrawConnection(int32 LayerId, const FVector2f& InStart, const FVector2f& InEnd, const FConnectionParams& Params) override;
	/** The wires, then the goto lines (DrawGotoLines). */
	virtual void Draw(TMap<TSharedRef<SWidget>, FArrangedWidget>& InPinGeometries, FArrangedChildren& ArrangedNodes) override;

	/**
	 * Whether a wire from OutputPin is a Then wire (the script's main line, and a plain node's one output) rather than a
	 * block's, a case's or an entry's. Through reroutes, the output the wire starts from decides.
	 */
	static bool IsThenWire(const UEdGraphPin* OutputPin);
	/** The colour and thickness of a wire from OutputPin (the editor preferences' Graph Wires, by IsThenWire). */
	static void GetWireStyle(const UEdGraphPin* OutputPin, FLinearColor& OutColor, float& OutThickness);

	/**
	 * How far from its pin a wire's kink is: Base, and Step more for each of its node's pins on that side that the wire
	 * runs past after it turns, so their wires turn inside it and none cross (UBangoEditorSettings::KinkDistance and
	 * KinkStep). Index is the pin's place among Count pins on its side, from the top. bPastLater: it runs past the
	 * later (lower) pins: from an output, going down; into an input, coming up from below. So going down, the top
	 * output kinks furthest out and the bottom one nearest; coming down into a node, the top input kinks nearest.
	 */
	static float GetKinkDistance(int32 Index, int32 Count, bool bPastLater, float Base, float Step);

	/**
	 * The corners of a wire from Start (an output, left going right) to End (an input, entered going right): Start, the
	 * kinks, End. OutKink and InKink are the kinks' distances from their pins. A wire going back left runs across BackDrop
	 * from the node it goes into (InNodeSpan: that node's top and bottom): above it when it's lower than Start, below it
	 * when it's higher or level; without InNodeSpan, BackDrop below the lower end (or halfway, if they're far apart). All
	 * in panel units, after zoom.
	 */
	static void MakeWirePath(const FVector2f& Start, const FVector2f& End, float OutKink, float InKink, float BackDrop, TArray<FVector2f>& OutPoints,
		const FVector2f* InNodeSpan = nullptr);

	/**
	 * Draws the wire through Points (MakeWirePath's), its corners rounded to Radius (panel units; 0: sharp). A corner
	 * too tight for it gets the biggest curve that fits: the curve takes at most half of a piece between two corners,
	 * and all of a piece at a pin.
	 */
	void DrawWirePath(int32 LayerId, const TArray<FVector2f>& Points, float Radius, float Thickness, const FLinearColor& Color);

	/**
	 * Points along the path through Points with its corners rounded as DrawWirePath rounds them (Radius), so a dashed
	 * line (DrawDashedPath) has the wires' shape.
	 */
	static void MakeRoundedPoints(const TArray<FVector2f>& Points, float Radius, TArray<FVector2f>& OutPoints);

	/** Draws the path through Points as dashes Dash long with Gap between them (panel units), sharp at its corners. */
	void DrawDashedPath(int32 LayerId, const TArray<FVector2f>& Points, float Dash, float Gap, float Thickness, const FLinearColor& Color);
	/** An arrowhead (a solid chevron, Size across) halfway along Points, pointing the way the path goes. */
	void DrawMidArrow(int32 LayerId, const TArray<FVector2f>& Points, float Size, float Thickness, const FLinearColor& Color);

	/**
	 * A faint dashed line from each enabled Go To node to each enabled Label node with its name, behind the nodes
	 * (UBangoEditorSettings: Goto Lines), from the goto's Then pin to the label's input pin (a compact one's knot). Longer
	 * than GotoLineCurveDistance, a curve as Blueprint's wires are (ComputeSplineTangent); shorter, shaped as a Bango
	 * wire is (MakeWirePath, MakeRoundedPoints).
	 */
	void DrawGotoLines(FArrangedChildren& ArrangedNodes);

	/**
	 * Each section's box (=== name ===, spec section 12, Sections; BangoSectionBoxes::GetBoxes): around its Section node
	 * and the nodes in it, 24 graph units larger on every side, behind the wires and nodes (above comment boxes). Worked
	 * out from the graph's nodes, not only those on screen, so a section partly in view is drawn whole.
	 */
	void DrawSectionBoxes(FArrangedChildren& ArrangedNodes);

	/** Where Pin is drawn (as the wires' ends are: its right side's middle for an output, its left's for an input). */
	bool GetPinPoint(const UEdGraphPin* Pin, FVector2f& OutPoint) const;
	/** The middle of where Pin is drawn: a compact label's or goto's knot (its input pin, under its output). */
	bool GetPinCenter(const UEdGraphPin* Pin, FVector2f& OutPoint) const;

	/** Points along the curve Slate draws for a spline from Start to End with those tangents, Start and End included. */
	static void MakeSplinePoints(const FVector2f& Start, const FVector2f& StartTangent, const FVector2f& End, const FVector2f& EndTangent, TArray<FVector2f>& OutPoints);

private:
	/** Each node's top and bottom as drawn (panel units), for a wire going back into it (Draw fills it). */
	TMap<const UEdGraphNode*, FVector2f> NodeSpans;
	/** Each node's top left as drawn (panel units) and its scale (Draw fills it): for the pins of a node zoomed out to a summary. */
	TMap<const UEdGraphNode*, TPair<FVector2f, float>> NodeOrigins;
	/**
	 * A pin of a node zoomed out to a summary: where it was last drawn on its node (UBangoEdGraphNode::PinPaintPlaces),
	 * put on the node as it's drawn now: its top left and size, in panel units. False if it hasn't been drawn.
	 */
	bool GetPinPaintPlace(const UEdGraphPin* Pin, FVector2f& OutTopLeft, FVector2f& OutSize) const;
	/** Each node's drawn pins on each side, top first, worked out once a frame (a policy is made for each paint), for GetPinPlace. */
	mutable TMap<TPair<const UEdGraphNode*, int32>, TArray<const UEdGraphPin*>> PinOrders;
	/**
	 * Whether Pin's place this frame was made up by the panel, from where it was last drawn (a zero-size geometry): its
	 * node is drawn zoomed out, as a summary, or is off screen. Its point is then the pin's left side, halfway down.
	 */
	bool IsPinPlacedFromLast(const UEdGraphPin* Pin) const;
	/** Whether a path, with Margin round it, is wholly outside the panel's visible rectangle (ClippingRect), so needn't be drawn. */
	bool IsOffScreen(const TArray<FVector2f>& Points, float Margin) const;
	/** Pin's place among its node's visible pins on its side (by where they're drawn, top first), and how many. */
	void GetPinPlace(const UEdGraphPin* Pin, int32& OutIndex, int32& OutCount) const;
	/** As CheckSplineConnectionOverlapWithCursor, for a wire of straight lines: hovering it, and the slice line. */
	void CheckPathOverlap(const TArray<FVector2f>& Points, const FConnectionParams& Params, bool& bOutSliced);
};

/** Gives graphs that use the Bango schema the Bango wire drawer. */
struct FBangoConnectionDrawingPolicyFactory : public FGraphPanelPinConnectionFactory
{
	virtual FConnectionDrawingPolicy* CreateConnectionPolicy(const UEdGraphSchema* Schema, int32 InBackLayerID, int32 InFrontLayerID, float ZoomFactor, const FSlateRect& InClippingRect, FSlateWindowElementList& InDrawElements, UEdGraph* InGraphObj) const override;
};
