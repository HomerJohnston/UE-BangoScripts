#include "SBangoGraphPin.h"

#include "BangoEditorSettings.h"
#include "BangoEditorStyle.h"
#include "BangoEdGraphNode.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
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

	SBorder::Construct(SBorder::FArguments()
		.BorderImage(FAppStyle::GetNoBrush())
		.Padding(0.0f)
		.OnMouseButtonDown(this, &SBangoGraphPin::OnPinNameMouseDown)
		[
			PinImage.ToSharedRef()
		]);

	SetToolTip(SNew(SToolTip).Text(this, &SBangoGraphPin::GetTooltipText));
}

const FSlateBrush* SBangoGraphPin::GetCircleBrush() const
{
	return FBangoEditorStyle::GetPinBrush(IsConnected());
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

	// A Then output (beside other outputs: a plain node's one output has no label) shows an icon in place of its name:
	// a dot with an arrow pointing away from it, in the Then wires' colour. Its name is still in its tooltip.
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FSlateBrush* ThenIcon = Pin->PinName == UBangoEdGraphNode::NextPinName && GetDirection() == EGPD_Output ? FBangoEditorStyle::GetThenIcon() : nullptr;
	if (ThenIcon)
	{
		const FVector2f IconSize(ThenIcon->ImageSize);
		const FLinearColor IconColor = GetDefault<UBangoEditorSettings>()->ThenWireColor.CopyWithNewOpacity(1.0f);
		FSlateDrawElement::MakeBox(OutDrawElements, MaxLayer + 1,
			AllottedGeometry.ToPaintGeometry(IconSize, FSlateLayoutTransform(FVector2f(Size.X + LabelGap, Size.Y * 0.5f - IconSize.Y * (0.5f + LabelRaise)))),
			ThenIcon, ESlateDrawEffect::None, InWidgetStyle.GetColorAndOpacityTint() * IconColor);
		return MaxLayer + 1;
	}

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
