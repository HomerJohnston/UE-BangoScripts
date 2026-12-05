#include "SBangoRerouteNode.h"

#include "BangoConnectionDrawingPolicy.h"
#include "BangoEdGraphNode.h"
#include "BangoEditorStyle.h"
#include "BangoGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "GraphEditorSettings.h"
#include "Rendering/DrawElements.h"
#include "SCommentBubble.h"
#include "Styling/AppStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

void SBangoRerouteNode::Construct(const FArguments& InArgs, UBangoEdGraphNode* InNode)
{
	SGraphNodeKnot::Construct(SGraphNodeKnot::FArguments(), InNode);
}

float SBangoRerouteNode::GetSize()
{
	return 2.0f * BangoGraphGridSize;
}

void SBangoRerouteNode::UpdateGraphNode()
{
	// SGraphNodeKnot::UpdateGraphNode, with a square grab area and the dot in its middle (not at its top).
	InputPins.Empty();
	OutputPins.Empty();
	RightNodeBox.Reset();
	LeftNodeBox.Reset();
	SetupErrorReporting();

	GetOrAddSlot(ENodeZone::Center)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				// The area to grab to move the node
				SNew(SBox)
				.WidthOverride(GetSize())
				.HeightOverride(GetSize())
				.Visibility(EVisibility::Visible)
				.Cursor(EMouseCursor::CardinalCross)
			]
			+ SOverlay::Slot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				// The input and output pins, one on top of the other
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SAssignNew(LeftNodeBox, SVerticalBox)
				]
				+ SOverlay::Slot()
				[
					SAssignNew(RightNodeBox, SVerticalBox)
				]
			]
			+ SOverlay::Slot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Bottom)
			[
				ErrorReporting->AsWidget()
			]
		];

	SAssignNew(CommentBubble, SCommentBubble)
		.GraphNode(GraphNode)
		.Text(this, &SBangoRerouteNode::GetNodeComment)
		.OnTextCommitted(this, &SBangoRerouteNode::OnCommentTextCommitted)
		.EnableTitleBarBubble(true)
		.EnableBubbleCtrls(true)
		.AllowPinning(true)
		.ColorAndOpacity(GetDefault<UGraphEditorSettings>()->DefaultCommentNodeTitleColor)
		.GraphLOD(this, &SBangoRerouteNode::GetCurrentLOD)
		.IsGraphNodeHovered(this, &SBangoRerouteNode::IsHovered)
		.OnToggled(this, &SBangoRerouteNode::OnCommentBubbleToggled);

	GetOrAddSlot(ENodeZone::TopCenter)
		.SlotOffset2f(TAttribute<FVector2f>(this, &SBangoRerouteNode::GetCommentOffset))
		.SlotSize2f(TAttribute<FVector2f>(CommentBubble.Get(), &SCommentBubble::GetSize2f))
		.AllowScaling(TAttribute<bool>(CommentBubble.Get(), &SCommentBubble::IsScalingAllowed))
		.VAlign(VAlign_Top)
		[
			CommentBubble.ToSharedRef()
		];

	CreatePinWidgets();
}

TSharedPtr<SGraphPin> SBangoRerouteNode::CreatePinWidget(UEdGraphPin* Pin) const
{
	return SNew(SBangoReroutePin, Pin);
}

void SBangoReroutePin::Construct(const FArguments& InArgs, UEdGraphPin* InPin)
{
	SGraphPinKnot::Construct(SGraphPinKnot::FArguments(), InPin);
}

const FSlateBrush* SBangoReroutePin::GetPinIcon() const
{
	return FBangoEditorStyle::GetPinBrush(IsConnected());
}

void SBangoJumpKnotPin::Construct(const FArguments& InArgs, UEdGraphPin* InPin)
{
	SBangoReroutePin::Construct(SBangoReroutePin::FArguments(), InPin);
}

bool SBangoJumpKnotPin::IsGoto() const
{
	const UEdGraphPin* Pin = GetPinObj();
	const UBangoEdGraphNode* Node = Pin ? Cast<UBangoEdGraphNode>(Pin->GetOwningNodeUnchecked()) : nullptr;
	return Node && Node->GetKind() == EBangoGraphNodeKind::Goto;
}

bool SBangoJumpKnotPin::ShowsOutput(const UEdGraphNode* Node)
{
	const UBangoEdGraphNode* BangoNode = Cast<UBangoEdGraphNode>(Node);
	if (!BangoNode || BangoNode->GetKind() != EBangoGraphNodeKind::Goto)
	{
		return true;
	}
	const UEdGraphPin* Next = BangoNode->GetNextPin();
	return Next && Next->LinkedTo.Num() > 0;
}

const FSlateBrush* SBangoJumpKnotPin::GetPinIcon() const
{
	return IsGoto() ? FBangoEditorStyle::GetDiamondKnotBrush(IsConnected()) : FBangoEditorStyle::GetPinBrush(IsConnected());
}

FSlateColor SBangoJumpKnotPin::GetPinColor() const
{
	const UEdGraphPin* Pin = GetPinObj();
	const UBangoEdGraphNode* Node = Pin ? Cast<UBangoEdGraphNode>(Pin->GetOwningNodeUnchecked()) : nullptr;
	if (!Pin || !Node)
	{
		return FLinearColor::Transparent;
	}
	// The input is under the output, drawn only when the output isn't (a goto with nothing wired from it).
	if (Pin->Direction == EGPD_Input && ShowsOutput(Node))
	{
		return FLinearColor::Transparent;
	}
	FLinearColor Color;
	if (Node->bHasCompilerMessage && Node->ErrorType <= EMessageSeverity::Error)
	{
		Color = FLinearColor(0.95f, 0.2f, 0.15f);
	}
	else if (IsHovered())
	{
		Color = FLinearColor::White;
	}
	else
	{
		const bool bAnyWire = Node->Pins.ContainsByPredicate([](const UEdGraphPin* Each) { return Each && Each->LinkedTo.Num() > 0; });
		if (!bAnyWire)
		{
			Color = FBangoEditorStyle::GetDisconnectedPinColor();
		}
		else
		{
			float Thickness = 0.0f;
			FBangoConnectionDrawingPolicy::GetWireStyle(Node->GetNextPin(), Color, Thickness);
		}
	}
	if (Node->IsDisabledNode())
	{
		Color.A *= 0.35f;
	}
	return Color;
}

int32 SBangoJumpKnotPin::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 MaxLayer = SBangoReroutePin::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	// A label's unwired output where its section's chain ends (it means done;): a short bar just right of the knot,
	// as an unwired Then pin's end cap (SBangoGraphPin::OnPaint).
	const UEdGraphPin* Pin = GetPinObj();
	const UBangoEdGraphNode* Node = Pin ? Cast<UBangoEdGraphNode>(Pin->GetOwningNodeUnchecked()) : nullptr;
	if (Node && Node->bSectionChainEnd && Pin->Direction == EGPD_Output && !IsConnected())
	{
		const FVector2f Extent = AllottedGeometry.GetLocalSize();
		const FVector2f CapSize(2.0f, Extent.Y + 4.0f);
		FSlateDrawElement::MakeBox(OutDrawElements, MaxLayer + 1,
			AllottedGeometry.ToPaintGeometry(CapSize, FSlateLayoutTransform(FVector2f(Extent.X + 2.0f, -2.0f))),
			FAppStyle::GetBrush("WhiteBrush"), ESlateDrawEffect::None,
			InWidgetStyle.GetColorAndOpacityTint() * FBangoEditorStyle::GetDisconnectedPinColor() * 2.0f);
		MaxLayer = MaxLayer + 1;
	}
	return MaxLayer;
}

FSlateColor SBangoReroutePin::GetPinColor() const
{
	const UEdGraphPin* Pin = GetPinObj();
	if (!Pin || Pin->Direction == EGPD_Input)
	{
		return FLinearColor::Transparent; // under the output dot; drawing both would double the colour
	}
	if (IsHovered())
	{
		return FLinearColor::White;
	}
	// The dot is both the input and the output: dark only when neither side has a wire; else the colour of its wires
	// (a Then wire's, or a block's, by the output they start from).
	const UEdGraphNode* Node = Pin->GetOwningNodeUnchecked();
	const bool bAnyWire = Node && Node->Pins.ContainsByPredicate([](const UEdGraphPin* Each) { return Each && Each->LinkedTo.Num() > 0; });
	if (!bAnyWire)
	{
		return FBangoEditorStyle::GetDisconnectedPinColor();
	}
	FLinearColor Color;
	float Thickness = 0.0f;
	FBangoConnectionDrawingPolicy::GetWireStyle(Pin, Color, Thickness);
	return Color;
}
