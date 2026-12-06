#include "SBangoGraphPin.h"

#include "BangoEditorSettings.h"
#include "BangoEditorStyle.h"
#include "BangoEdGraphNode.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SCanvas.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "SBangoJumpTag.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "CoreGlobals.h"

#define LOCTEXT_NAMESPACE "SBangoGraphPin"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SToolTip.h"

namespace BangoGraphPinStyle
{
	/** Space between the circle and its name. */
	static constexpr float LabelGap = 3.0f;
	/** Space between an unwired Then's circle and its end cap (SBangoGraphPin::OnPaint). */
	static constexpr float EndCapGap = 2.0f;
	/** How far the name sits above the wire, as a fraction of its height (a little over half: just clear of the wire). */
	static constexpr float LabelRaise = 0.6f;
	static const FLinearColor CircleColor(0.85f, 0.85f, 0.85f);
	static const FLinearColor HoveredCircleColor(1.0f, 1.0f, 1.0f);
}

void SBangoGraphPin::Construct(const FArguments& InArgs, UEdGraphPin* InPin)
{
	// Not SGraphPin::Construct: that builds a row with the pin's name and value beside the circle, inside a hover
	// border with padding, which would put the circle off the node's edge. This pin is the circle and nothing else.
	GraphPinObj = InPin;
	check(GraphPinObj);
	bShowLabel = false;
	SetCursor(EMouseCursor::Default);
	SetVisibility(MakeAttributeSP(this, &SBangoGraphPin::GetPinVisiblity));

	PinImage = SNew(SBox)
		.WidthOverride(PinSize)
		.HeightOverride(PinSize)
		[
			SNew(SImage)
			.Image(this, &SBangoGraphPin::GetCircleBrush)
			.ColorAndOpacity(this, &SBangoGraphPin::GetCircleColor)
		];
	PinImage->SetCursor(TAttribute<TOptional<EMouseCursor::Type>>::CreateSP(this, &SBangoGraphPin::GetPinCursor));

	// The circle sets the pin's size; a Then pin's jump tag hangs outside it, to its right (a canvas has no size).
	JumpTag = MakeJumpTag();
	SBorder::Construct(SBorder::FArguments()
		.BorderImage(FAppStyle::GetNoBrush())
		.Padding(0.0f)
		.OnMouseButtonDown(this, &SBangoGraphPin::OnPinNameMouseDown)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				PinImage.ToSharedRef()
			]
			+ SOverlay::Slot()
			[
				SNew(SCanvas)
				.Visibility(EVisibility::SelfHitTestInvisible)
				+ SCanvas::Slot()
				.Position(this, &SBangoGraphPin::GetJumpTagPosition)
				.Size(this, &SBangoGraphPin::GetJumpTagSlotSize)
				.HAlign(InPin->Direction == EGPD_Input ? HAlign_Right : HAlign_Left) // an input's badge hangs to its left
				.VAlign(VAlign_Center)
				[
					JumpTag.ToSharedRef()
				]
			]
		]);

	SetToolTip(SNew(SToolTip).Text(this, &SBangoGraphPin::GetTooltipText));
}

const FSlateBrush* SBangoGraphPin::GetCircleBrush() const
{
	// A Then with a jump is filled: it leads somewhere. So is an input with a label badge: jumps come in there.
	return FBangoEditorStyle::GetPinBrush(IsConnected() || !GetJumpLabel().IsEmpty() || GetBadgeNode() != nullptr);
}

namespace BangoGraphPinStyle
{
	/** Space for the end cap (OnPaint) before the jump tag, when the pin has one. */
	static constexpr float EndCapSpace = 4.0f;
}

UBangoEdGraphNode* SBangoGraphPin::GetJumpTagNode() const
{
	const UEdGraphPin* Pin = GetPinObj();
	UBangoEdGraphNode* Node = Pin ? Cast<UBangoEdGraphNode>(Pin->GetOwningNodeUnchecked()) : nullptr;
	if (!Node || Pin->PinName != UBangoEdGraphNode::NextPinName || Pin->Direction != EGPD_Output || Pin->LinkedTo.Num() > 0 || !Node->CanHaveThenJump())
	{
		return nullptr;
	}
	return Node;
}

FString SBangoGraphPin::GetJumpLabel() const
{
	const UBangoEdGraphNode* Node = GetJumpTagNode();
	return Node ? Node->ThenGoto.TrimStartAndEnd() : FString();
}

UBangoEdGraphNode* SBangoGraphPin::GetBadgeNode() const
{
	const UEdGraphPin* Pin = GetPinObj();
	UBangoEdGraphNode* Node = Pin && Pin->Direction == EGPD_Input ? Cast<UBangoEdGraphNode>(Pin->GetOwningNodeUnchecked()) : nullptr;
	return Node && Pin == Node->GetInputPin() && Node->CanHaveLabelBadge() && !Node->InLabel.TrimStartAndEnd().IsEmpty() ? Node : nullptr;
}

TSharedRef<SWidget> SBangoGraphPin::MakeJumpTag()
{
	if (GetPinObj() && GetPinObj()->Direction == EGPD_Input)
	{
		// An input: its node's label badge (made by merging a second wire into it: UBangoEdGraphSchema::TryCreateConnection).
		return SNew(SBangoJumpTag)
			.ForInput(true)
			.Visibility_Lambda([this]() { return GetBadgeNode() ? EVisibility::Visible : EVisibility::Collapsed; })
			.Label_Lambda([this]()
			{
				const UBangoEdGraphNode* Node = GetBadgeNode();
				return Node ? Node->InLabel.TrimStartAndEnd() : FString();
			})
			.LabelExists_Lambda([this]()
			{
				const UBangoEdGraphNode* Node = GetBadgeNode();
				return !Node || Node->CountGraphLabels(Node->InLabel) <= 1;
			})
			.OnSetLabel([this](const FString& NewLabel, FString& OutError)
			{
				UBangoEdGraphNode* Node = GetBadgeNode();
				if (!Node)
				{
					OutError = TEXT("This node has no label badge.");
					return false;
				}
				return Node->RenameInLabel(NewLabel, OutError);
			})
			.OnDrawn([this](const FVector2f& LineEnd)
			{
				if (UBangoEdGraphNode* Node = GetBadgeNode())
				{
					Node->InLabelAnchor.Point = LineEnd;
					Node->InLabelAnchor.Frame = GFrameCounter;
				}
			});
	}
	// The jump tag (SBangoJumpTag), bound to its node's Then jump; its goto line starts where it's drawn.
	return SNew(SBangoJumpTag)
		.Visibility(this, &SBangoGraphPin::GetJumpTagVisibility)
		.Label_Lambda([this]() { return GetJumpLabel(); })
		.LabelExists_Lambda([this]()
		{
			const UBangoEdGraphNode* Node = GetJumpTagNode();
			return !Node || Node->GraphHasLabel(GetJumpLabel());
		})
		.OnSetLabel([this](const FString& NewLabel, FString& OutError)
		{
			UBangoEdGraphNode* Node = GetJumpTagNode();
			if (!Node)
			{
				OutError = TEXT("This pin can't have a jump.");
				return false;
			}
			return Node->SetThenGoto(NewLabel, OutError);
		})
		.OnDrawn([this](const FVector2f& LineStart)
		{
			if (UBangoEdGraphNode* Node = GetJumpTagNode())
			{
				Node->ThenGotoAnchor.Point = LineStart;
				Node->ThenGotoAnchor.Frame = GFrameCounter;
			}
		})
		.EmptyToolTip(LOCTEXT("JumpTagEmptyTip", "Jump: type a label's name here to go there after this node (written '-> label' at the end of its line)."));
}

EVisibility SBangoGraphPin::GetJumpTagVisibility() const
{
	return GetJumpTagNode() ? EVisibility::Visible : EVisibility::Collapsed;
}

FVector2D SBangoGraphPin::GetJumpTagPosition() const
{
	using namespace BangoGraphPinStyle;
	if (GetPinObj() && GetPinObj()->Direction == EGPD_Input)
	{
		return FVector2D(-JumpTagGap, PinSize * 0.5f); // right-aligned: its right side this far left of the circle
	}
	float X = PinSize + JumpTagGap;
	// After the end cap, when there's one.
	const UBangoEdGraphNode* Node = GetJumpTagNode();
	if (Node && Node->bSectionChainEnd)
	{
		X += EndCapSpace;
	}
	return FVector2D(X, PinSize * 0.5f);
}

FVector2D SBangoGraphPin::GetJumpTagSlotSize() const
{
	return JumpTag.IsValid() ? JumpTag->GetDesiredSize() : FVector2D(1.0f, 1.0f);
}

FSlateColor SBangoGraphPin::GetCircleColor() const
{
	// A default that can never run (its command keeps it only while every entry has a condition): red, as an orphaned pin.
	const UEdGraphPin* Pin = GetPinObj();
	const UBangoEdGraphNode* Node = Pin ? Cast<UBangoEdGraphNode>(Pin->GetOwningNodeUnchecked()) : nullptr;
	if (Node && Node->IsUnreachableDefaultPin(Pin))
	{
		return FSlateColor(FLinearColor(0.9f, 0.15f, 0.15f));
	}
	if (IsHovered())
	{
		return FSlateColor(BangoGraphPinStyle::HoveredCircleColor);
	}
	return FSlateColor(IsConnected() ? BangoGraphPinStyle::CircleColor : FBangoEditorStyle::GetDisconnectedPinColor());
}

int32 SBangoGraphPin::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace BangoGraphPinStyle;
	int32 MaxLayer = SGraphPin::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const UEdGraphPin* Pin = GetPinObj();

	// An unwired Then that ends its chain in a block with labelled sections (it means done;): a short bar beside the
	// circle, as an end cap, so it's clear the script doesn't run on into the next section.
	const UBangoEdGraphNode* CapNode = Pin ? Cast<UBangoEdGraphNode>(Pin->GetOwningNodeUnchecked()) : nullptr;
	if (CapNode && CapNode->bSectionChainEnd && Pin->PinName == UBangoEdGraphNode::NextPinName && GetDirection() == EGPD_Output && !IsConnected())
	{
		const FVector2f PinExtent = AllottedGeometry.GetLocalSize();
		const FVector2f CapSize(2.0f, PinExtent.Y + 4.0f);
		FSlateDrawElement::MakeBox(OutDrawElements, MaxLayer + 1,
			AllottedGeometry.ToPaintGeometry(CapSize, FSlateLayoutTransform(FVector2f(PinExtent.X + EndCapGap, -2.0f))),
			FAppStyle::GetBrush("WhiteBrush"), ESlateDrawEffect::None,
			InWidgetStyle.GetColorAndOpacityTint() * FBangoEditorStyle::GetDisconnectedPinColor() * 2.0f);
		MaxLayer = MaxLayer + 1;
	}

	if (!bPaintsLabel || !Pin || !Pin->GetOwningNodeUnchecked() || UseLowDetailPinNames() || !FSlateApplication::IsInitialized())
	{
		return MaxLayer;
	}
	const FText Label = Pin->GetOwningNodeUnchecked()->GetPinDisplayName(Pin);
	if (Label.IsEmpty())
	{
		return MaxLayer;
	}

	// A Then output (beside other outputs) shows no label: its wire's colour, and its jump tag, say what it is. Its
	// name is still in its tooltip.
	if (Pin->PinName == UBangoEdGraphNode::NextPinName && GetDirection() == EGPD_Output)
	{
		return MaxLayer;
	}
	const FVector2f Size = AllottedGeometry.GetLocalSize();

	// Outside the circle, in the circle's own (unscaled) units: Slate scales it with the graph's zoom.
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 8);
	const auto Measured = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Label, Font);
	const FVector2f TextSize((float)Measured.X, (float)Measured.Y);
	const float X = GetDirection() == EGPD_Input ? -LabelGap - TextSize.X : Size.X + LabelGap;
	const float Y = Size.Y * 0.5f - TextSize.Y * (0.5f + LabelRaise);

	FSlateDrawElement::MakeText(OutDrawElements, MaxLayer + 1,
		AllottedGeometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(FVector2f(X, Y))),
		Label, Font, ESlateDrawEffect::None,
		InWidgetStyle.GetColorAndOpacityTint() * FLinearColor::White); // white, so it stands out from the grey wires it can overlap
	return MaxLayer + 1;
}

#undef LOCTEXT_NAMESPACE
