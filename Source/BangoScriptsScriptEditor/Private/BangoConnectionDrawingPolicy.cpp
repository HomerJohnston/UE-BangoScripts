#include "BangoConnectionDrawingPolicy.h"

#include "BangoEdGraphSchema.h"
#include "BangoEdGraphNode.h"
#include "BangoEditorSettings.h"
#include "BangoEditorStyle.h"
#include "BangoSectionBoxes.h"
#include "CoreGlobals.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "GraphEditorSettings.h"
#include "Rendering/DrawElements.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "SGraphNode.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "SGraphPanel.h"
#include "BangoGraphDrawStats.h"
#include "SBangoGraphPin.h"
#include "SGraphPin.h"

namespace BangoConnectionDrawingPolicyPrivate
{
	/** Whether segments A1-A2 and B1-B2 cross (or touch). */
	static bool SegmentsIntersect(const FVector2f& A1, const FVector2f& A2, const FVector2f& B1, const FVector2f& B2)
	{
		auto Cross = [](const FVector2f& O, const FVector2f& P, const FVector2f& Q)
		{
			return (P.X - O.X) * (Q.Y - O.Y) - (P.Y - O.Y) * (Q.X - O.X);
		};
		const float D1 = Cross(B1, B2, A1);
		const float D2 = Cross(B1, B2, A2);
		const float D3 = Cross(A1, A2, B1);
		const float D4 = Cross(A1, A2, B2);
		return ((D1 > 0.0f) != (D2 > 0.0f) || D1 == 0.0f || D2 == 0.0f) && ((D3 > 0.0f) != (D4 > 0.0f) || D3 == 0.0f || D4 == 0.0f);
	}
}

FBangoConnectionDrawingPolicy::FBangoConnectionDrawingPolicy(int32 InBackLayerID, int32 InFrontLayerID, float InZoomFactor, const FSlateRect& InClippingRect, FSlateWindowElementList& InDrawElements)
	: FConnectionDrawingPolicy(InBackLayerID, InFrontLayerID, InZoomFactor, InClippingRect, InDrawElements)
{
	// No arrowhead at the input end (the default policy draws one, which ends up inside the node).
	ArrowImage = nullptr;
	ArrowRadius = FVector2D::ZeroVector;
}

void FBangoConnectionDrawingPolicy::DetermineWiringStyle(UEdGraphPin* OutputPin, UEdGraphPin* InputPin, FConnectionParams& Params)
{
	FConnectionDrawingPolicy::DetermineWiringStyle(OutputPin, InputPin, Params);
	GetWireStyle(OutputPin, Params.WireColor, Params.WireThickness);
	// From a default that can never run: red, as its pin.
	const UBangoEdGraphNode* From = OutputPin ? Cast<UBangoEdGraphNode>(OutputPin->GetOwningNodeUnchecked()) : nullptr;
	if (From && From->IsUnreachableDefaultPin(OutputPin))
	{
		Params.WireColor = FLinearColor(0.9f, 0.15f, 0.15f);
	}
}

bool FBangoConnectionDrawingPolicy::IsThenWire(const UEdGraphPin* OutputPin)
{
	// Through reroutes, the output the wire starts from: back through each reroute to what's wired into it.
	const UEdGraphPin* Origin = OutputPin;
	for (int32 Hops = 0; Origin && Hops < 64; ++Hops)
	{
		const UBangoEdGraphNode* Reroute = Cast<UBangoEdGraphNode>(Origin->GetOwningNodeUnchecked());
		const UEdGraphPin* RerouteIn = Reroute && Reroute->IsReroute() ? Reroute->GetInputPin() : nullptr;
		if (!RerouteIn || RerouteIn->LinkedTo.Num() == 0 || !RerouteIn->LinkedTo[0])
		{
			break;
		}
		Origin = RerouteIn->LinkedTo[0];
	}
	return !Origin || Origin->PinName == UBangoEdGraphNode::NextPinName;
}

void FBangoConnectionDrawingPolicy::GetWireStyle(const UEdGraphPin* OutputPin, FLinearColor& OutColor, float& OutThickness)
{
	const UBangoEditorSettings* Wires = GetDefault<UBangoEditorSettings>();
	const bool bThen = IsThenWire(OutputPin);
	OutThickness = bThen ? Wires->ThenWireThickness : Wires->BranchWireThickness;
	OutColor = (bThen ? Wires->ThenWireColor : Wires->BranchWireColor).CopyWithNewOpacity(1.0f);
}

float FBangoConnectionDrawingPolicy::GetKinkDistance(int32 Index, int32 Count, bool bPastLater, float Base, float Step)
{
	const int32 Last = FMath::Max(Count, 1) - 1;
	const int32 Clamped = FMath::Clamp(Index, 0, Last);
	const int32 PinsPassed = bPastLater ? Last - Clamped : Clamped;
	return Base + Step * (float)PinsPassed;
}

void FBangoConnectionDrawingPolicy::MakeWirePath(const FVector2f& Start, const FVector2f& End, float OutKink, float InKink, float BackDrop, TArray<FVector2f>& OutPoints,
	const FVector2f* InNodeSpan)
{
	OutPoints.Reset();
	OutPoints.Add(Start);
	const float Gap = End.X - Start.X;
	if (Gap >= 0.0f && FMath::Abs(End.Y - Start.Y) < 0.5f)
	{
		OutPoints.Add(End); // level, and ahead: straight across
		return;
	}
	const float OutX = Start.X + OutKink;
	const float InX = End.X - InKink;
	if (Gap > 0.0f)
	{
		if (InX >= OutX)
		{
			// Room for both kinks: across from the one to the other (straight down when they're in line).
			OutPoints.Add(FVector2f(OutX, Start.Y));
			OutPoints.Add(FVector2f(InX, End.Y));
		}
		else
		{
			// Too close for both: one turn down (or up), at the output's kink if the input leaves room for it.
			const float X = FMath::Max(Start.X, FMath::Min(OutX, End.X - FMath::Min(InKink, Gap * 0.5f)));
			OutPoints.Add(FVector2f(X, Start.Y));
			OutPoints.Add(FVector2f(X, End.Y));
		}
	}
	else
	{
		// Back to the left: out, down (or up), across to the left, up (or down), in. Across just past the node it goes
		// into: above it when it's lower than the start, below it when it's higher or level. Without the node (a wire
		// being dragged): between the two if they're far apart, else below both.
		const float Rise = FMath::Abs(End.Y - Start.Y);
		const float Y = InNodeSpan
			? (End.Y > Start.Y ? InNodeSpan->X - BackDrop : InNodeSpan->Y + BackDrop)
			: Rise >= BackDrop * 2.0f ? (Start.Y + End.Y) * 0.5f : FMath::Max(Start.Y, End.Y) + BackDrop;
		OutPoints.Add(FVector2f(OutX, Start.Y));
		OutPoints.Add(FVector2f(OutX, Y));
		OutPoints.Add(FVector2f(InX, Y));
		OutPoints.Add(FVector2f(InX, End.Y));
	}
	OutPoints.Add(End);
}

bool FBangoConnectionDrawingPolicy::IsOffScreen(const TArray<FVector2f>& Points, float Margin) const
{
	if (Points.Num() == 0)
	{
		return true;
	}
	// A rounded corner stays inside its corner's lines, so the corners' bounds hold the whole path.
	FVector2f Min = Points[0];
	FVector2f Max = Points[0];
	for (const FVector2f& Point : Points)
	{
		Min = FVector2f::Min(Min, Point);
		Max = FVector2f::Max(Max, Point);
	}
	return Max.X < ClippingRect.Left - Margin || Min.X > ClippingRect.Right + Margin
		|| Max.Y < ClippingRect.Top - Margin || Min.Y > ClippingRect.Bottom + Margin;
}

void FBangoConnectionDrawingPolicy::GetPinPlace(const UEdGraphPin* Pin, int32& OutIndex, int32& OutCount) const
{
	OutIndex = 0;
	OutCount = 1;
	const UEdGraphNode* Node = Pin ? Pin->GetOwningNodeUnchecked() : nullptr;
	if (!Node)
	{
		return;
	}
	// Worked out once a frame for each node's side, not for each wire end.
	const TPair<const UEdGraphNode*, int32> Key(Node, (int32)Pin->Direction);
	if (const TArray<const UEdGraphPin*>* Known = PinOrders.Find(Key))
	{
		OutCount = FMath::Max(Known->Num(), 1);
		OutIndex = FMath::Max(Known->IndexOfByKey(Pin), 0);
		return;
	}
	// The node's pins on Pin's side that are drawn, in the order they're drawn from the top (where they are on screen;
	// the node's pin order if some aren't on screen). A pin placed in a decorator's row counts where it's drawn.
	struct FSibling
	{
		const UEdGraphPin* Pin;
		float Y;
	};
	TArray<FSibling> Siblings;
	bool bAllPlaced = true;
	for (const UEdGraphPin* Each : Node->Pins)
	{
		if (!Each || Each->Direction != Pin->Direction || Each->bHidden)
		{
			continue;
		}
		float Y = 0.0f;
		const TSharedPtr<SGraphPin>* Widget = PinToPinWidgetMap.Find(const_cast<UEdGraphPin*>(Each));
		const FArrangedWidget* Arranged = nullptr;
		if (Widget && Widget->IsValid())
		{
			if (!(*Widget)->GetVisibility().IsVisible())
			{
				continue; // collapsed: not drawn (an entry drawn in its row)
			}
			Arranged = PinGeometries ? PinGeometries->Find(StaticCastSharedRef<SWidget>(Widget->ToSharedRef())) : nullptr;
		}
		if (Arranged)
		{
			Y = Arranged->Geometry.GetAbsolutePosition().Y;
		}
		else
		{
			bAllPlaced = false;
		}
		Siblings.Add({ Each, Y });
	}
	if (bAllPlaced)
	{
		Siblings.StableSort([](const FSibling& A, const FSibling& B) { return A.Y < B.Y; });
	}
	TArray<const UEdGraphPin*>& Order = PinOrders.Add(Key);
	Order.Reserve(Siblings.Num());
	for (const FSibling& Sibling : Siblings)
	{
		Order.Add(Sibling.Pin);
	}
	OutCount = FMath::Max(Order.Num(), 1);
	OutIndex = FMath::Max(Order.IndexOfByKey(Pin), 0);
}

void FBangoConnectionDrawingPolicy::DrawConnection(int32 LayerId, const FVector2f& InStart, const FVector2f& InEnd, const FConnectionParams& Params)
{
	FVector2f Start = InStart;
	FVector2f End = InEnd;
	// Which end is the output and which the input (dragging a new wire from a pin has only that pin).
	const UEdGraphPin* OutputPin = nullptr;
	const UEdGraphPin* InputPin = nullptr;
	for (const UEdGraphPin* Each : { Params.AssociatedPin1, Params.AssociatedPin2 })
	{
		if (Each)
		{
			(Each->Direction == EGPD_Output ? OutputPin : InputPin) = Each;
		}
	}
	// A pin of a node drawn zoomed out (a summary) isn't drawn: the panel gives where it last was, which needs its width.
	if (OutputPin && IsPinPlacedFromLast(OutputPin))
	{
		GetPinPoint(OutputPin, Start);
	}
	if (InputPin && IsPinPlacedFromLast(InputPin))
	{
		GetPinPoint(InputPin, End);
	}

	const UBangoEditorSettings* Wires = GetDefault<UBangoEditorSettings>();
	const bool bGoingDown = End.Y > Start.Y;
	float OutKink = Wires->KinkDistance;
	float InKink = Wires->KinkDistance;
	if (OutputPin)
	{
		int32 Index = 0;
		int32 Count = 1;
		GetPinPlace(OutputPin, Index, Count);
		OutKink = GetKinkDistance(Index, Count, /*bPastLater*/ bGoingDown, Wires->KinkDistance, Wires->KinkStep);
	}
	if (InputPin)
	{
		int32 Index = 0;
		int32 Count = 1;
		GetPinPlace(InputPin, Index, Count);
		InKink = GetKinkDistance(Index, Count, /*bPastLater*/ !bGoingDown, Wires->KinkDistance, Wires->KinkStep);
	}
	TArray<FVector2f> Points;
	if (Wires->IsStraightWire(Start, End, ZoomFactor))
	{
		// Very short (Straight Wire Distance): one straight line.
		Points.Add(Start);
		Points.Add(End);
	}
	else
	{
		const UEdGraphNode* InNode = InputPin ? InputPin->GetOwningNodeUnchecked() : nullptr;
		MakeWirePath(Start, End, OutKink * ZoomFactor, InKink * ZoomFactor, Wires->BackWireDrop * ZoomFactor, Points, InNode ? NodeSpans.Find(InNode) : nullptr);
	}

	// Off screen: nothing to draw, hover or slice (the slice line is on screen).
	if (IsOffScreen(Points, Params.WireThickness + Settings->SplineHoverTolerance + Settings->SplineCloseTolerance))
	{
		return;
	}
	bool bSliced = false;
	CheckPathOverlap(Points, Params, bSliced);
	FLinearColor WireColor = Params.WireColor;
	if (bSliced)
	{
		// Faded where the slice line crosses it, as the default wires are.
		WireColor.A *= SliceDeemphasisAlphaMultiplier;
		ConnectionsIntersectingSliceLine.Emplace(Params.AssociatedPin1, Params.AssociatedPin2);
	}

	DrawWirePath(LayerId, Points, Wires->KinkRadius * ZoomFactor, Params.WireThickness, WireColor);
}

void FBangoConnectionDrawingPolicy::DrawWirePath(int32 LayerId, const TArray<FVector2f>& Points, float Radius, float Thickness, const FLinearColor& Color)
{
	// A straight piece is a spline whose tangents are its own direction.
	auto DrawLine = [this, LayerId, Thickness, &Color](const FVector2f& From, const FVector2f& To)
	{
		const FVector2f Direction = To - From;
		if (!Direction.IsNearlyZero())
		{
			FSlateDrawElement::MakeDrawSpaceSpline(DrawElementsList, LayerId, From, Direction, To, Direction, Thickness, ESlateDrawEffect::None, Color);
		}
	};
	const int32 Last = Points.Num() - 1;
	FVector2f From = Points.Num() > 0 ? Points[0] : FVector2f::ZeroVector;
	for (int32 Corner = 1; Corner < Last; ++Corner)
	{
		const FVector2f In = Points[Corner] - Points[Corner - 1];
		const FVector2f Out = Points[Corner + 1] - Points[Corner];
		const float InLength = In.Size();
		const float OutLength = Out.Size();
		float Cut = 0.0f;
		float Turn = 0.0f;
		if (Radius > 0.0f && InLength > KINDA_SMALL_NUMBER && OutLength > KINDA_SMALL_NUMBER)
		{
			// How far the corner turns, and how much of each piece a curve of Radius takes (at most half a piece
			// between two corners, all of one at a pin).
			Turn = FMath::Acos(FMath::Clamp(FVector2f::DotProduct(In / InLength, Out / OutLength), -1.0f, 1.0f));
			if (Turn > 0.01f && Turn < UE_PI - 0.01f)
			{
				const float MaxIn = Corner - 1 == 0 ? InLength : InLength * 0.5f;
				const float MaxOut = Corner + 1 == Last ? OutLength : OutLength * 0.5f;
				Cut = FMath::Min3(Radius * FMath::Tan(Turn * 0.5f), MaxIn, MaxOut);
			}
		}
		if (Cut <= 0.0f)
		{
			DrawLine(From, Points[Corner]); // sharp
			From = Points[Corner];
			continue;
		}
		// A circular arc from where the curve leaves the piece coming in to where it joins the one going out: a cubic
		// whose tangents are 4 tan(turn / 4) times the radius long (a close fit to the circle).
		const FVector2f InDirection = In / InLength;
		const FVector2f OutDirection = Out / OutLength;
		const FVector2f ArcStart = Points[Corner] - InDirection * Cut;
		const FVector2f ArcEnd = Points[Corner] + OutDirection * Cut;
		const float FittedRadius = Cut / FMath::Tan(Turn * 0.5f);
		const float TangentLength = 4.0f * FMath::Tan(Turn * 0.25f) * FittedRadius;
		DrawLine(From, ArcStart);
		FSlateDrawElement::MakeDrawSpaceSpline(DrawElementsList, LayerId, ArcStart, InDirection * TangentLength, ArcEnd, OutDirection * TangentLength,
			Thickness, ESlateDrawEffect::None, Color);
		From = ArcEnd;
	}
	if (Last > 0)
	{
		DrawLine(From, Points[Last]);
	}
}

void FBangoConnectionDrawingPolicy::MakeRoundedPoints(const TArray<FVector2f>& Points, float Radius, TArray<FVector2f>& OutPoints)
{
	// DrawWirePath's corners, the same cuts and arcs, sampled into points instead of drawn.
	OutPoints.Reset();
	const int32 Last = Points.Num() - 1;
	if (Last < 0)
	{
		return;
	}
	OutPoints.Add(Points[0]);
	for (int32 Corner = 1; Corner < Last; ++Corner)
	{
		const FVector2f In = Points[Corner] - Points[Corner - 1];
		const FVector2f Out = Points[Corner + 1] - Points[Corner];
		const float InLength = In.Size();
		const float OutLength = Out.Size();
		float Cut = 0.0f;
		float Turn = 0.0f;
		if (Radius > 0.0f && InLength > KINDA_SMALL_NUMBER && OutLength > KINDA_SMALL_NUMBER)
		{
			Turn = FMath::Acos(FMath::Clamp(FVector2f::DotProduct(In / InLength, Out / OutLength), -1.0f, 1.0f));
			if (Turn > 0.01f && Turn < UE_PI - 0.01f)
			{
				const float MaxIn = Corner - 1 == 0 ? InLength : InLength * 0.5f;
				const float MaxOut = Corner + 1 == Last ? OutLength : OutLength * 0.5f;
				Cut = FMath::Min3(Radius * FMath::Tan(Turn * 0.5f), MaxIn, MaxOut);
			}
		}
		if (Cut <= 0.0f)
		{
			OutPoints.Add(Points[Corner]);
			continue;
		}
		const FVector2f InDirection = In / InLength;
		const FVector2f OutDirection = Out / OutLength;
		const FVector2f ArcStart = Points[Corner] - InDirection * Cut;
		const FVector2f ArcEnd = Points[Corner] + OutDirection * Cut;
		const float FittedRadius = Cut / FMath::Tan(Turn * 0.5f);
		const float TangentLength = 4.0f * FMath::Tan(Turn * 0.25f) * FittedRadius;
		// The arc as the cubic Slate would draw for that spline: control points a third of each tangent in.
		const FVector2f P0 = ArcStart;
		const FVector2f P1 = ArcStart + InDirection * (TangentLength / 3.0f);
		const FVector2f P2 = ArcEnd - OutDirection * (TangentLength / 3.0f);
		const FVector2f P3 = ArcEnd;
		constexpr int32 ArcPieces = 8;
		for (int32 i = 0; i <= ArcPieces; ++i)
		{
			const float T = (float)i / (float)ArcPieces;
			const float U = 1.0f - T;
			OutPoints.Add(P0 * (U * U * U) + P1 * (3.0f * U * U * T) + P2 * (3.0f * U * T * T) + P3 * (T * T * T));
		}
	}
	if (Last > 0)
	{
		OutPoints.Add(Points[Last]);
	}
}

void FBangoConnectionDrawingPolicy::DrawDashedPath(int32 LayerId, const TArray<FVector2f>& Points, float Dash, float Gap, float Thickness, const FLinearColor& Color)
{
	const float Period = Dash + Gap;
	if (Dash <= 0.0f || Period <= 0.0f)
	{
		return;
	}
	// The dashes run on round the corners: dash K covers [K * Period, K * Period + Dash] of the whole path, and each
	// piece draws the parts of the dashes that fall on it. Counting dashes (not stepping by distance) always ends,
	// however the floats round; MaxDashes keeps a long line zoomed far out cheap.
	constexpr int32 MaxDashes = 2048;
	float Along = 0.0f;
	int32 Drawn = 0;
	for (int32 i = 0; i + 1 < Points.Num() && Drawn < MaxDashes; ++i)
	{
		const FVector2f Piece = Points[i + 1] - Points[i];
		const float Length = Piece.Size();
		if (Length <= KINDA_SMALL_NUMBER)
		{
			continue;
		}
		// A piece off screen gets no dashes (a long line across the graph would make thousands).
		if (IsOffScreen({ Points[i], Points[i + 1] }, Thickness))
		{
			Along += Length;
			continue;
		}
		const FVector2f Direction = Piece / Length;
		const int32 FirstDash = FMath::FloorToInt32(Along / Period);
		const int32 LastDash = FMath::FloorToInt32((Along + Length) / Period);
		for (int32 K = FirstDash; K <= LastDash && Drawn < MaxDashes; ++K)
		{
			const float DashStart = FMath::Max((float)K * Period - Along, 0.0f);
			const float DashEnd = FMath::Min((float)K * Period + Dash - Along, Length);
			if (DashEnd > DashStart)
			{
				const FVector2f From = Points[i] + Direction * DashStart;
				const FVector2f To = Points[i] + Direction * DashEnd;
				FSlateDrawElement::MakeDrawSpaceSpline(DrawElementsList, LayerId, From, To - From, To, To - From, Thickness, ESlateDrawEffect::None, Color);
				++Drawn;
			}
		}
		Along += Length;
	}
}

bool FBangoConnectionDrawingPolicy::IsPinPlacedFromLast(const UEdGraphPin* Pin) const
{
	const TSharedPtr<SGraphPin>* Widget = Pin ? PinToPinWidgetMap.Find(const_cast<UEdGraphPin*>(Pin)) : nullptr;
	const FArrangedWidget* Arranged = Widget && Widget->IsValid() && PinGeometries ? PinGeometries->Find(StaticCastSharedRef<SWidget>(Widget->ToSharedRef())) : nullptr;
	return Arranged && Arranged->Geometry.GetLocalSize().IsNearlyZero();
}

bool FBangoConnectionDrawingPolicy::GetPinPaintPlace(const UEdGraphPin* Pin, FVector2f& OutTopLeft, FVector2f& OutSize) const
{
	const UBangoEdGraphNode* Owner = Pin ? Cast<UBangoEdGraphNode>(Pin->GetOwningNodeUnchecked()) : nullptr;
	const UBangoEdGraphNode::FPinPaintPlace* Place = Owner ? Owner->PinPaintPlaces.Find(Pin->PinName) : nullptr;
	const TPair<FVector2f, float>* Origin = Owner ? NodeOrigins.Find(Owner) : nullptr;
	if (!Place || !Origin)
	{
		return false;
	}
	OutTopLeft = Origin->Key + Place->Offset * Origin->Value;
	OutSize = Place->Size * Origin->Value;
	return true;
}

bool FBangoConnectionDrawingPolicy::GetPinPoint(const UEdGraphPin* Pin, FVector2f& OutPoint) const
{
	const TSharedPtr<SGraphPin>* Widget = Pin ? PinToPinWidgetMap.Find(const_cast<UEdGraphPin*>(Pin)) : nullptr;
	if (!Widget || !Widget->IsValid() || !(*Widget)->GetVisibility().IsVisible() || !PinGeometries)
	{
		return false;
	}
	const FArrangedWidget* Arranged = PinGeometries->Find(StaticCastSharedRef<SWidget>(Widget->ToSharedRef()));
	if (!Arranged)
	{
		return false;
	}
	const FVector2f Position(Arranged->Geometry.GetAbsolutePosition());
	if (Arranged->Geometry.GetLocalSize().IsNearlyZero())
	{
		// Not drawn (its node zoomed out to a summary, or off screen): where it was last drawn on its node, as the node
		// is placed now; else as the panel placed it (its left side, halfway down, with the width last measured).
		FVector2f TopLeft;
		FVector2f PlaceSize;
		if (GetPinPaintPlace(Pin, TopLeft, PlaceSize))
		{
			OutPoint = FVector2f(Pin->Direction == EGPD_Output ? TopLeft.X + PlaceSize.X : TopLeft.X, TopLeft.Y + PlaceSize.Y * 0.5f);
			return true;
		}
		const float Width = (float)(*Widget)->GetDesiredSize().X * ZoomFactor;
		OutPoint = FVector2f(Pin->Direction == EGPD_Output ? Position.X + Width : Position.X, Position.Y);
		return true;
	}
	const FVector2f Size(Arranged->Geometry.GetAbsoluteSize());
	OutPoint = FVector2f(Pin->Direction == EGPD_Output ? Position.X + Size.X : Position.X, Position.Y + Size.Y * 0.5f);
	return true;
}

bool FBangoConnectionDrawingPolicy::GetPinCenter(const UEdGraphPin* Pin, FVector2f& OutPoint) const
{
	const TSharedPtr<SGraphPin>* Widget = Pin ? PinToPinWidgetMap.Find(const_cast<UEdGraphPin*>(Pin)) : nullptr;
	if (!Widget || !Widget->IsValid() || !PinGeometries)
	{
		return false;
	}
	const FArrangedWidget* Arranged = PinGeometries->Find(StaticCastSharedRef<SWidget>(Widget->ToSharedRef()));
	if (!Arranged)
	{
		return false;
	}
	if (Arranged->Geometry.GetLocalSize().IsNearlyZero())
	{
		// Not drawn (GetPinPoint): where it was last drawn on its node; else as the panel placed it.
		FVector2f TopLeft;
		FVector2f PlaceSize;
		if (GetPinPaintPlace(Pin, TopLeft, PlaceSize))
		{
			OutPoint = TopLeft + PlaceSize * 0.5f;
			return true;
		}
		OutPoint = FVector2f(Arranged->Geometry.GetAbsolutePosition()) + FVector2f((float)(*Widget)->GetDesiredSize().X * ZoomFactor * 0.5f, 0.0f);
		return true;
	}
	OutPoint = FVector2f(Arranged->Geometry.GetAbsolutePosition()) + FVector2f(Arranged->Geometry.GetAbsoluteSize()) * 0.5f;
	return true;
}

void FBangoConnectionDrawingPolicy::DrawMidArrow(int32 LayerId, const TArray<FVector2f>& Points, float Size, float Thickness, const FLinearColor& Color)
{
	float Length = 0.0f;
	for (int32 i = 1; i < Points.Num(); ++i)
	{
		Length += FVector2f::Distance(Points[i - 1], Points[i]);
	}
	if (Points.Num() < 2 || Length < Size * 2.0f)
	{
		return;
	}
	// Halfway along the path, and the way the path goes there.
	float Left = Length * 0.5f;
	for (int32 i = 1; i < Points.Num(); ++i)
	{
		const FVector2f Segment = Points[i] - Points[i - 1];
		const float SegmentLength = Segment.Size();
		if (SegmentLength <= KINDA_SMALL_NUMBER || Left > SegmentLength)
		{
			Left -= SegmentLength;
			continue;
		}
		const FVector2f Along = Segment / SegmentLength;
		const FVector2f Across(-Along.Y, Along.X);
		const FVector2f Middle = Points[i - 1] + Along * Left;
		const FVector2f Tip = Middle + Along * (Size * 0.5f);
		const FVector2f Back = Middle - Along * (Size * 0.5f);
		const FVector2f Wings[2] = { Back + Across * (Size * 0.5f), Back - Across * (Size * 0.5f) };
		for (const FVector2f& Wing : Wings)
		{
			FSlateDrawElement::MakeDrawSpaceSpline(DrawElementsList, LayerId, Wing, Tip - Wing, Tip, Tip - Wing, Thickness, ESlateDrawEffect::None, Color);
		}
		return;
	}
}

void FBangoConnectionDrawingPolicy::MakeSplinePoints(const FVector2f& Start, const FVector2f& StartTangent, const FVector2f& End, const FVector2f& EndTangent, TArray<FVector2f>& OutPoints)
{
	// Slate draws a spline as the cubic Bezier through these control points.
	const FVector2f P0 = Start;
	const FVector2f P1 = Start + StartTangent / 3.0f;
	const FVector2f P2 = End - EndTangent / 3.0f;
	const FVector2f P3 = End;
	// Enough pieces that it looks curved: about one per 8 units of its control polygon, 8 to 64.
	const float Rough = (P1 - P0).Size() + (P2 - P1).Size() + (P3 - P2).Size();
	const int32 Pieces = FMath::Clamp(FMath::CeilToInt32(Rough / 8.0f), 8, 64);
	OutPoints.Reset(Pieces + 1);
	for (int32 i = 0; i <= Pieces; ++i)
	{
		const float T = (float)i / (float)Pieces;
		const float U = 1.0f - T;
		OutPoints.Add(P0 * (U * U * U) + P1 * (3.0f * U * U * T) + P2 * (3.0f * U * T * T) + P3 * (T * T * T));
	}
}

void FBangoConnectionDrawingPolicy::Draw(TMap<TSharedRef<SWidget>, FArrangedWidget>& InPinGeometries, FArrangedChildren& ArrangedNodes)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Bango_DrawConnections);
	FBangoGraphDrawStats::Get().EndFrame(); // (the nodes were ticked and drawn before the wires)
	FBangoGraphDrawTimer StatsTimer(FBangoGraphDrawStats::Get().WireSeconds);
	DrawSectionBoxes(ArrangedNodes);
	NodeSpans.Reset();
	NodeOrigins.Reset();
	for (int32 Index = 0; Index < ArrangedNodes.Num(); ++Index)
	{
		const FArrangedWidget& Arranged = ArrangedNodes[Index];
		if (Arranged.Geometry.GetLocalSize().IsNearlyZero())
		{
			continue; // the panel's second, made-up entry for a node off screen or zoomed out (its real one is there too)
		}
		if (const UEdGraphNode* Node = StaticCastSharedRef<SGraphNode>(Arranged.Widget)->GetNodeObj())
		{
			const float Top = (float)Arranged.Geometry.GetAbsolutePosition().Y;
			NodeSpans.Add(Node, FVector2f(Top, Top + (float)Arranged.Geometry.GetAbsoluteSize().Y));
			NodeOrigins.Add(Node, TPair<FVector2f, float>(FVector2f(Arranged.Geometry.GetAbsolutePosition()), Arranged.Geometry.Scale));
		}
	}
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Bango_DrawWires);
		FConnectionDrawingPolicy::Draw(InPinGeometries, ArrangedNodes);
	}
	DrawGotoLines(ArrangedNodes);
}

void FBangoConnectionDrawingPolicy::DrawSectionBoxes(FArrangedChildren& ArrangedNodes)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Bango_DrawSectionBoxes);
	if (ArrangedNodes.Num() == 0)
	{
		return;
	}
	// Graph space to the panel's: from any node on screen (its graph position and where it's drawn).
	const FArrangedWidget& Reference = ArrangedNodes[0];
	const TSharedRef<SGraphNode> ReferenceWidget = StaticCastSharedRef<SGraphNode>(Reference.Widget);
	const UEdGraphNode* ReferenceNode = ReferenceWidget->GetNodeObj();
	const TSharedPtr<SGraphPanel> Panel = ReferenceWidget->GetOwnerPanel();
	const UEdGraph* Graph = Panel.IsValid() ? Panel->GetGraphObj() : nullptr;
	if (!ReferenceNode || !Graph)
	{
		return;
	}
	const float Scale = Reference.Geometry.Scale;
	const FVector2f Origin = FVector2f(Reference.Geometry.GetAbsolutePosition()) - FVector2f((float)ReferenceNode->NodePosX, (float)ReferenceNode->NodePosY) * Scale;

	// Each section's box, in graph units (as a drag in progress has it, BangoSectionBoxes::GetBoxes).
	TMap<UBangoEdGraphNode*, FBox2f> Boxes;
	BangoSectionBoxes::GetBoxes(*Panel, Boxes);

	const FLinearColor Teal(0.10f, 0.45f, 0.45f, 1.0f);
	// Nodes outside every section being dragged: the boxes they could be let go on have thick dashed borders.
	// So do they while a section's nodes are dragged with Shift held, to take them out.
	const FBangoSectionDrag& Drag = FBangoSectionDrag::Get();
	const bool bDashed = Drag.ShowsDashedBoxes();
	// The one they'd join if let go now is green; the one they'd leave, red.
	const UBangoEdGraphNode* JoinTarget = bDashed ? Drag.FindJoinTarget(*Panel) : nullptr;
	const UBangoEdGraphNode* LeaveSource = bDashed ? Drag.FindLeaveSource(*Panel) : nullptr;
	const FLinearColor Green(0.15f, 0.65f, 0.20f, 1.0f);
	const FLinearColor Red(0.80f, 0.15f, 0.15f, 1.0f);
	for (const TPair<UBangoEdGraphNode*, FBox2f>& Pair : Boxes)
	{
		if (!Pair.Value.bIsValid)
		{
			continue;
		}
		const bool bSelected = Panel->SelectionManager.IsNodeSelected(Pair.Key);
		const FVector2f Min = Origin + Pair.Value.Min * Scale;
		const FVector2f Size = (Pair.Value.Max - Pair.Value.Min) * Scale;
		// One rounded box each. MakeBox fills a rounded box with the tint it's given (the brush's own fill colour isn't
		// used), and draws its outline in the brush's outline colour (the tint doesn't change it). So the fill's colour
		// is the tint, and the outline's is in the brush. Kept (static): the draw elements refer to them until drawn.
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 8.0f, Teal.CopyWithNewOpacity(0.5f), 1.5f);
		static const FSlateRoundedBoxBrush SelectedBrush(FLinearColor::White, 8.0f, Teal.CopyWithNewOpacity(0.9f), 2.0f);
		static const FSlateRoundedBoxBrush FillOnlyBrush(FLinearColor::White, 8.0f);
		const FSlateBrush* BoxBrush = bDashed ? &FillOnlyBrush : bSelected ? &SelectedBrush : &Brush;
		const FLinearColor& BoxColor = Pair.Key == JoinTarget ? Green : Pair.Key == LeaveSource ? Red : Teal;
		FSlateDrawElement::MakeBox(DrawElementsList, WireLayerID - 1, FPaintGeometry(Min, Size, 1.0f), BoxBrush,
			ESlateDrawEffect::None, BoxColor.CopyWithNewOpacity(0.05f));
		if (bDashed)
		{
			// Square-cornered, just inside the box's edge.
			const float Thickness = FMath::Max(3.0f * Scale, 1.5f);
			const FVector2f A = Min + FVector2f(Thickness, Thickness) * 0.5f;
			const FVector2f B = Min + Size - FVector2f(Thickness, Thickness) * 0.5f;
			const TArray<FVector2f> Points = { A, FVector2f(B.X, A.Y), B, FVector2f(A.X, B.Y), A };
			DrawDashedPath(WireLayerID - 1, Points, 12.0f * Scale, 8.0f * Scale, Thickness, BoxColor.CopyWithNewOpacity(0.9f));
		}
	}
}

void FBangoConnectionDrawingPolicy::DrawGotoLines(FArrangedChildren& ArrangedNodes)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Bango_DrawGotoLines);
	const UBangoEditorSettings* Wires = GetDefault<UBangoEditorSettings>();
	if (!Wires->bDrawGotoLines)
	{
		return;
	}
	// Each label: its name, where its line ends. Each jump (a Go To node, or an entry's `->`): its label's name, where
	// its line starts.
	// Top and Bottom: the node's, for a line going back to the left to pass above, below or between them.
	struct FLabelEnd
	{
		FString Name;
		FVector2f End;
		/** Where a wire into it ends: its input pin (a compact label's knot). Wired jumps (below) end here. */
		float Top = 0.0f;
		float Bottom = 0.0f;
		bool bSelected = false;
	};
	struct FJumpStart
	{
		FString Name;
		FVector2f Start;
		float Top = 0.0f;
		float Bottom = 0.0f;
		bool bSelected = false;
		/** Hide Goto Node Connections: a full Go To node's line, drawn only while it or its label's node is selected. */
		bool bOnlyWhenSelected = false;
	};
	TArray<FLabelEnd> Labels;
	TArray<FJumpStart> Jumps;
	for (int32 i = 0; i < ArrangedNodes.Num(); ++i)
	{
		const FArrangedWidget& Arranged = ArrangedNodes[i];
		if (Arranged.Geometry.GetLocalSize().IsNearlyZero())
		{
			continue; // the panel's second, made-up entry for a node off screen or zoomed out (its real one is there too)
		}
		const TSharedRef<SGraphNode> Widget = StaticCastSharedRef<SGraphNode>(Arranged.Widget);
		const UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(Widget->GetNodeObj());
		// A selected end draws its lines light blue (Goto Line Selected Color).
		const TSharedPtr<SGraphPanel> Panel = Widget->GetOwnerPanel();
		const bool bNodeSelected = Node && Panel.IsValid() && Panel->SelectionManager.IsNodeSelected(const_cast<UBangoEdGraphNode*>(Node));
		if (!Node || Node->IsDisabledNode())
		{
			continue;
		}
		const FVector2f Position(Arranged.Geometry.GetAbsolutePosition());
		const FVector2f Size(Arranged.Geometry.GetAbsoluteSize());
		const FVector2f RightMiddle(Position.X + Size.X, Position.Y + Size.Y * 0.5f);
		const EBangoGraphNodeKind Kind = Node->GetKind();
		// A tag or badge drawn this frame or the last: where it was drawn (noted on its node, from its top left). Not
		// drawn (its node zoomed out to a summary, v0.247), where it was last drawn on its node; else OutAt is left as is.
		const float NodeScale = FMath::Max(Arranged.Geometry.Scale, KINDA_SMALL_NUMBER);
		auto FromAnchor = [&Position, NodeScale](const UBangoEdGraphNode::FEntryGotoAnchor& AnchorAt, FVector2f& OutAt)
		{
			// Only a point drawn this frame is noted against the node: one from the frame before is where the node was
			// then (zoomed or moved since), which would put the line in the wrong place from then on.
			if (AnchorAt.Frame == GFrameCounter)
			{
				OutAt = AnchorAt.Point;
				AnchorAt.NodeOffset = (AnchorAt.Point - Position) / NodeScale;
				AnchorAt.bHasNodeOffset = true;
			}
			else if (AnchorAt.bHasNodeOffset)
			{
				OutAt = Position + AnchorAt.NodeOffset * NodeScale;
			}
			else if (GFrameCounter - AnchorAt.Frame <= 1)
			{
				OutAt = AnchorAt.Point;
			}
		};
		if (Kind != EBangoGraphNodeKind::Label && Node->CanHaveLabelBadge() && !Node->InLabel.TrimStartAndEnd().IsEmpty())
		{
			// A label badge: its goto lines end at the badge's left side, where it was drawn this frame or the last
			// (else the node's input pin).
			FLabelEnd& Label = Labels.AddDefaulted_GetRef();
			Label.bSelected = bNodeSelected;
			Label.Top = Position.Y;
			Label.Bottom = Position.Y + Size.Y;
			Label.Name = Node->InLabel.TrimStartAndEnd();
			Label.End = FVector2f(Position.X, Position.Y + Size.Y * 0.5f);
			GetPinPoint(Node->GetInputPin(), Label.End);
			FromAnchor(Node->InLabelAnchor, Label.End);
		}
		if (Kind == EBangoGraphNodeKind::Label)
		{
			// Its input pin, where a wire into it ends (else its left side, halfway down); a compact label's knot.
			FLabelEnd& Label = Labels.AddDefaulted_GetRef();
			Label.bSelected = bNodeSelected;
			Label.Top = Position.Y;
			Label.Bottom = Position.Y + Size.Y;
			Label.Name = Node->Text.TrimStartAndEnd();
			Label.End = FVector2f(Position.X, Position.Y + Size.Y * 0.5f);
			if (Node->IsCompactJump())
			{
				Label.End = Position + Size * 0.5f;
				GetPinCenter(Node->GetInputPin(), Label.End);
			}
			else
			{
				GetPinPoint(Node->GetInputPin(), Label.End);
			}
		}
		else if (Kind == EBangoGraphNodeKind::Section)
		{
			// A section's header (=== name ===): it has no input, so its lines end at its left side, halfway down.
			FLabelEnd& Label = Labels.AddDefaulted_GetRef();
			Label.bSelected = bNodeSelected;
			Label.Top = Position.Y;
			Label.Bottom = Position.Y + Size.Y;
			Label.Name = Node->Text.TrimStartAndEnd();
			Label.End = FVector2f(Position.X, Position.Y + Size.Y * 0.5f);
		}
		else if (Kind == EBangoGraphNodeKind::Visit)
		{
			// `visit name;` carries on from its Then pin, so its line to the section starts at its right side, by its
			// title (above the Then pin's wire).
			FJumpStart& Jump = Jumps.AddDefaulted_GetRef();
			Jump.bSelected = bNodeSelected;
			Jump.Top = Position.Y;
			Jump.Bottom = Position.Y + Size.Y;
			Jump.Name = Node->Text.TrimStartAndEnd();
			Jump.Start = FVector2f(Position.X + Size.X, Position.Y + FMath::Min(12.0f, Size.Y * 0.25f));
		}
		else if (Kind == EBangoGraphNodeKind::Goto)
		{
			// Its Then pin, where a wire from it starts (else its right side, halfway down); a compact goto's knot.
			FJumpStart& Jump = Jumps.AddDefaulted_GetRef();
			Jump.bSelected = bNodeSelected;
			// Hide Goto Node Connections: a full Go To node's line only while it or its label's node is selected (a
			// compact one's always).
			Jump.bOnlyWhenSelected = !Node->IsCompactJump() && GetDefault<UBangoEditorSettings>()->bHideGotoNodeConnections;
			Jump.Top = Position.Y;
			Jump.Bottom = Position.Y + Size.Y;
			Jump.Name = Node->Text.TrimStartAndEnd();
			Jump.Start = RightMiddle;
			if (Node->IsCompactJump())
			{
				Jump.Start = Position + Size * 0.5f;
				GetPinCenter(Node->GetInputPin(), Jump.Start);
			}
			else
			{
				GetPinPoint(Node->GetNextPin(), Jump.Start);
			}
		}
		else if (Node->IsEntries())
		{
			// Each enabled entry with a `->`: from its anchor, where it was drawn this frame or the last; else the
			// node's right side, halfway down.
			for (int32 Entry = 0; Entry < Node->EntryGotos.Num(); ++Entry)
			{
				const FString Name = Node->EntryGotos[Entry].TrimStartAndEnd();
				if (Name.IsEmpty() || (Node->EntryDisabled.IsValidIndex(Entry) && Node->EntryDisabled[Entry]))
				{
					continue;
				}
				FJumpStart& Jump = Jumps.AddDefaulted_GetRef();
				Jump.bSelected = bNodeSelected;
				Jump.Top = Position.Y;
				Jump.Bottom = Position.Y + Size.Y;
				Jump.Name = Name;
				Jump.Start = RightMiddle;
				if (Node->EntryGotoAnchors.IsValidIndex(Entry))
				{
					FromAnchor(Node->EntryGotoAnchors[Entry], Jump.Start);
				}
			}
		}
		const UEdGraphPin* ThenPin = Node->GetNextPin();
		const FString ThenJump = Node->ThenGoto.TrimStartAndEnd();
		if (!ThenJump.IsEmpty() && Node->CanHaveThenJump() && ThenPin && ThenPin->LinkedTo.Num() == 0)
		{
			// A Then jump: from the right side of its tag, just right of the Then pin (SBangoGraphPin), where it was
			// drawn this frame or the last; else from the pin.
			FJumpStart& Jump = Jumps.AddDefaulted_GetRef();
			Jump.bSelected = bNodeSelected;
			Jump.Top = Position.Y;
			Jump.Bottom = Position.Y + Size.Y;
			Jump.Name = ThenJump;
			Jump.Start = RightMiddle;
			GetPinPoint(ThenPin, Jump.Start);
			FromAnchor(Node->ThenGotoAnchor, Jump.Start);
		}
	}

	// The labels by name (case matters), so each jump finds its own without comparing every label.
	TMap<FString, TArray<int32>> LabelsByName; // (FString keys ignore case: each found one is checked below)
	for (int32 Index = 0; Index < Labels.Num(); ++Index)
	{
		LabelsByName.FindOrAdd(Labels[Index].Name).Add(Index);
	}
	const float Kink = Wires->KinkDistance * ZoomFactor;
	TArray<FVector2f> Points;
	// Two passes: the lines of selected gotos and labels (light blue) last, so they're drawn over the others.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	for (const FJumpStart& Jump : Jumps)
	{
		const TArray<int32>* Named = Jump.Name.IsEmpty() ? nullptr : LabelsByName.Find(Jump.Name);
		if (!Named)
		{
			continue;
		}
		for (const int32 LabelIndex : *Named)
		{
			const FLabelEnd& Label = Labels[LabelIndex];
			const bool bSelected = Jump.bSelected || Label.bSelected;
			if (!Label.Name.Equals(Jump.Name, ESearchCase::CaseSensitive) || bSelected != (Pass == 1) || (Jump.bOnlyWhenSelected && !bSelected))
			{
				continue;
			}
			// Far apart (more than Goto Line Curve Distance, in graph units): curved as Blueprint's wires are. Near:
			// shaped as Bango's wires are.
			const float GraphDistance = FVector2f::Distance(Jump.Start, Label.End) / FMath::Max(ZoomFactor, KINDA_SMALL_NUMBER);
			const bool bStraight = Wires->IsStraightWire(Jump.Start, Label.End, ZoomFactor);
			const bool bCurved = !bStraight && GraphDistance > Wires->GotoLineCurveDistance;
			if (bStraight)
			{
				// Very short (Straight Wire Distance): one straight line.
				Points.Reset();
				Points.Add(Jump.Start);
				Points.Add(Label.End);
			}
			else if (bCurved)
			{
				// A Blueprint wire's curve, whichever way it goes (going back, it loops round as Blueprint's do).
				const FVector2f Tangent = ComputeSplineTangent(Jump.Start, Label.End);
				MakeSplinePoints(Jump.Start, Tangent, Label.End, Tangent, Points);
			}
			else if (Label.End.X < Jump.Start.X + Kink * 2.0f)
			{
				// The label is to the left (back): out of the goto to the right, sharply up or down, across clear of
				// both nodes, and down or up into the label from its left. Between the nodes when there's room;
				// otherwise above them both.
				const float Turn = Kink;
				float Y;
				if (Jump.Bottom + Kink * 2.0f <= Label.Top)
				{
					Y = (Jump.Bottom + Label.Top) * 0.5f;
				}
				else if (Label.Bottom + Kink * 2.0f <= Jump.Top)
				{
					Y = (Label.Bottom + Jump.Top) * 0.5f;
				}
				else
				{
					Y = FMath::Min(Jump.Top, Label.Top) - Kink;
				}
				TArray<FVector2f> Corners;
				Corners.Add(Jump.Start);
				Corners.Add(FVector2f(Jump.Start.X + Turn, Jump.Start.Y));
				Corners.Add(FVector2f(Jump.Start.X + Turn, Y));
				Corners.Add(FVector2f(Label.End.X - Turn, Y));
				Corners.Add(FVector2f(Label.End.X - Turn, Label.End.Y));
				Corners.Add(Label.End);
				MakeRoundedPoints(Corners, Wires->KinkRadius * ZoomFactor, Points);
			}
			else
			{
				// Shaped as a wire is (DrawConnection): its kinks and its rounded corners.
				TArray<FVector2f> Corners;
				const FVector2f LabelSpan(Label.Top, Label.Bottom);
				MakeWirePath(Jump.Start, Label.End, Kink, Kink, Wires->BackWireDrop * ZoomFactor, Corners, &LabelSpan);
				MakeRoundedPoints(Corners, Wires->KinkRadius * ZoomFactor, Points);
			}
			// Light blue while the goto (or the entry's node) or the label is selected. A curved (far) line is drawn at
			// half its colour's opacity, so long lines across the graph stay in the background.
			if (IsOffScreen(Points, Wires->GotoLineThickness + 8.0f * ZoomFactor))
			{
				continue; // nothing of it shows (nor its arrow)
			}
			FLinearColor LineColor = bSelected ? Wires->GotoLineSelectedColor : Wires->GotoLineColor;
			if (bCurved)
			{
				LineColor.A *= 0.5f;
			}
			DrawDashedPath(WireLayerID, Points, Wires->GotoLineDash * ZoomFactor, Wires->GotoLineGap * ZoomFactor,
				Wires->GotoLineThickness, LineColor);
			// Which way it goes: an arrow halfway along.
			DrawMidArrow(WireLayerID, Points, 8.0f * ZoomFactor, Wires->GotoLineThickness * 1.5f, LineColor);
		}
	}
}

void FBangoConnectionDrawingPolicy::CheckPathOverlap(const TArray<FVector2f>& Points, const FConnectionParams& Params, bool& bOutSliced)
{
	bOutSliced = false;
	if (!Settings->bTreatSplinesLikePins || Points.Num() < 2)
	{
		return; // as the default wires: no hovering, and no slicing
	}
	if (SliceLine.IsValid())
	{
		const FVector2f SliceStart(SliceLine.StartPoint);
		const FVector2f SliceEnd(SliceLine.EndPoint);
		for (int32 i = 0; i + 1 < Points.Num() && !bOutSliced; ++i)
		{
			bOutSliced = BangoConnectionDrawingPolicyPrivate::SegmentsIntersect(SliceStart, SliceEnd, Points[i], Points[i + 1]);
		}
	}

	// The same distances as the default wires' (CheckSplineConnectionOverlapWithCursor).
	const float TriggerSquared = FMath::Square(Settings->SplineHoverTolerance + Params.WireThickness * 0.5f);
	const float CloseSquared = FMath::Square(FMath::Sqrt(TriggerSquared) + Settings->SplineCloseTolerance);
	FVector2f Closest = Points[0];
	float ClosestSquared = FLT_MAX;
	for (int32 i = 0; i + 1 < Points.Num(); ++i)
	{
		const FVector2f OnSegment = FMath::ClosestPointOnSegment2D(AbsoluteMousePosition, Points[i], Points[i + 1]);
		const float DistanceSquared = (AbsoluteMousePosition - OnSegment).SizeSquared();
		if (DistanceSquared < ClosestSquared)
		{
			ClosestSquared = DistanceSquared;
			Closest = OnSegment;
		}
	}
	if (ClosestSquared < TriggerSquared)
	{
		if (ClosestSquared < SplineOverlapResult.GetDistanceSquared())
		{
			const float ToPin1Squared = Params.AssociatedPin1 ? (Points[0] - Closest).SizeSquared() : FLT_MAX;
			const float ToPin2Squared = Params.AssociatedPin2 ? (Points.Last() - Closest).SizeSquared() : FLT_MAX;
			SplineOverlapResult = FGraphSplineOverlapResult(Params.AssociatedPin1, Params.AssociatedPin2, ClosestSquared, ToPin1Squared, ToPin2Squared, true);
		}
	}
	else if (ClosestSquared < CloseSquared)
	{
		SplineOverlapResult.SetCloseToSpline(true);
	}
}

FConnectionDrawingPolicy* FBangoConnectionDrawingPolicyFactory::CreateConnectionPolicy(const UEdGraphSchema* Schema, int32 InBackLayerID, int32 InFrontLayerID, float ZoomFactor, const FSlateRect& InClippingRect, FSlateWindowElementList& InDrawElements, UEdGraph* InGraphObj) const
{
	if (Schema && Schema->IsA(UBangoEdGraphSchema::StaticClass()))
	{
		return new FBangoConnectionDrawingPolicy(InBackLayerID, InFrontLayerID, ZoomFactor, InClippingRect, InDrawElements);
	}
	return nullptr;
}
