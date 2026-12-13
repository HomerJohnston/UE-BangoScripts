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
#include "SGraphNode.h"
#include "SGraphPanel.h"
#include "BangoEdGraphSchema.h"
#include "GraphEditorDragDropAction.h"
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
	/** How far the name sits above the wire, as a fraction of its height (a little over half: just clear of the wire). */
	static constexpr float LabelRaise = 0.6f;

	static constexpr float JumpTagMaxWidth = 100.0f;
	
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
			.Padding(InPin->Direction == EGPD_Input ? FMargin(-BangoGraphPinStyle::JumpTagMaxWidth - 10, -10, 10, -10) : FMargin(10, -10, -BangoGraphPinStyle::JumpTagMaxWidth - 10, -10))
			.HAlign(InPin->Direction == EGPD_Input ? HAlign_Right : HAlign_Left)
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.MaxDesiredWidth(BangoGraphPinStyle::JumpTagMaxWidth)
				.HAlign(InPin->Direction == EGPD_Input ? HAlign_Right : HAlign_Left)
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
	// An entry's pin with a jump too: it goes on there.
	return FBangoEditorStyle::GetPinBrush(IsConnected() || !GetJumpLabel().IsEmpty() || GetBadgeNode() != nullptr || !GetEntryJumpLabel().IsEmpty());
}

FString SBangoGraphPin::GetEntryJumpLabel() const
{
	const UEdGraphPin* Pin = GetPinObj();
	const UBangoEdGraphNode* Node = Pin ? Cast<UBangoEdGraphNode>(Pin->GetOwningNodeUnchecked()) : nullptr;
	int32 Entry = INDEX_NONE;
	return Node && Node->IsEntryJumpPin(Pin, &Entry) && Node->EntryGotos.IsValidIndex(Entry) ? Node->EntryGotos[Entry].TrimStartAndEnd() : FString();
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

UBangoEdGraphNode* SBangoGraphPin::GetBadgeHostNode() const
{
	const UEdGraphPin* Pin = GetPinObj();
	UBangoEdGraphNode* Node = Pin && Pin->Direction == EGPD_Input ? Cast<UBangoEdGraphNode>(Pin->GetOwningNodeUnchecked()) : nullptr;
	return Node && Pin == Node->GetInputPin() && Node->CanHaveLabelBadge() ? Node : nullptr;
}

void SBangoGraphPin::OnDragEnter(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	SGraphPin::OnDragEnter(MyGeometry, DragDropEvent);
	const TSharedPtr<FDragDropOperation> Operation = DragDropEvent.GetOperation();
	bWireDragOver = Operation.IsValid() && Operation->IsOfType<FGraphEditorDragDropAction>() && GetBadgeHostNode() != nullptr;
	UpdateWireOverBadge(DragDropEvent);
}

void SBangoGraphPin::OnDragLeave(const FDragDropEvent& DragDropEvent)
{
	bWireDragOver = false;
	UpdateWireOverBadge(DragDropEvent);
	SGraphPin::OnDragLeave(DragDropEvent);
}

FReply SBangoGraphPin::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	UpdateWireOverBadge(DragDropEvent);
	return SGraphPin::OnDragOver(MyGeometry, DragDropEvent);
}

FReply SBangoGraphPin::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const TSharedPtr<SGraphNode> OwnerNode = OwnerNodePtr.Pin();
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && OwnerNode.IsValid()
		&& !OwnerNode->GetCachedGeometry().IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
	{
		bRightPressOutsideNode = true;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	return SGraphPin::OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SBangoGraphPin::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::RightMouseButton || !bRightPressOutsideNode)
	{
		return SGraphPin::OnMouseButtonUp(MyGeometry, MouseEvent);
	}
	bRightPressOutsideNode = false;
	FReply Reply = FReply::Handled().ReleaseMouseCapture();
	const TSharedPtr<SGraphNode> OwnerNode = OwnerNodePtr.Pin();
	const TSharedPtr<SGraphPanel> Panel = OwnerNode.IsValid() ? OwnerNode->GetOwnerPanel() : TSharedPtr<SGraphPanel>();
	UEdGraphPin* Pin = GetPinObj();
	if (!Panel.IsValid() || !Pin || !Pin->GetOwningNode() || !MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
	{
		return Reply; // let go somewhere else: no menu
	}
	// As the panel does for a right-click on a node: its node is selected (unless it already is), then the pin's menu.
	UEdGraphNode* Node = Pin->GetOwningNode();
	if (!Panel->SelectionManager.IsNodeSelected(Node))
	{
		Panel->SelectionManager.SelectSingleNode(Node);
	}
	const FVector2f Where(MouseEvent.GetScreenSpacePosition());
	const FVector2f InGraph(Panel->PanelCoordToGraphCoord(Panel->GetTickSpaceGeometry().AbsoluteToLocal(Where)));
	if (const TSharedPtr<SWidget> Menu = Panel->SummonContextMenu(Where, InGraph, Node, Pin, TArray<UEdGraphPin*>()))
	{
		Reply.SetUserFocus(Menu.ToSharedRef(), EFocusCause::SetDirectly);
	}
	return Reply;
}

FReply SBangoGraphPin::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	UpdateWireOverBadge(DragDropEvent); // where it's dropped decides (TryCreateConnection reads it)
	const FReply Reply = SGraphPin::OnDrop(MyGeometry, DragDropEvent);
	bWireDragOver = false;
	bWireOverBadge = false;
	UBangoEdGraphSchema::SetBadgeDropPin(nullptr);
	return Reply;
}

void SBangoGraphPin::UpdateWireOverBadge(const FDragDropEvent& DragDropEvent)
{
	const bool bWasOver = bWireOverBadge;
	bWireOverBadge = bWireDragOver && JumpTag.IsValid() && JumpTag->GetVisibility().IsVisible()
		&& JumpTag->GetTickSpaceGeometry().IsUnderLocation(DragDropEvent.GetScreenSpacePosition());
	if (bWireOverBadge == bWasOver)
	{
		return;
	}
	UBangoEdGraphSchema::SetBadgeDropPin(bWireOverBadge ? GetPinObj() : nullptr);
	// The drag's hint (CanCreateConnection's) is worked out as it comes onto a pin: come onto it again to update it.
	const TSharedPtr<FGraphEditorDragDropAction> Operation = DragDropEvent.GetOperationAs<FGraphEditorDragDropAction>();
	if (Operation.IsValid() && bWireDragOver)
	{
		Operation->SetHoveredPin(nullptr);
		Operation->SetHoveredPin(GetPinObj());
	}
}

EVisibility SBangoGraphPin::GetInputTagVisibility() const
{
	const UBangoEdGraphNode* Node = GetBadgeHostNode();
	if (!Node)
	{
		return EVisibility::Collapsed;
	}
	const FString BadgeLabel = Node->InLabel.TrimStartAndEnd();
	if (JumpTag.IsValid() && JumpTag->HasFocusedDescendants())
	{
		return EVisibility::Visible;
	}
	if (!BadgeLabel.IsEmpty() || bWireDragOver)
	{
		return EVisibility::Visible;
	}
	// The empty pill: only on an input with no wire, as a Then pin's is only on one with no wire.
	return GetPinObj()->LinkedTo.Num() == 0 ? EVisibility::Visible : EVisibility::Collapsed;
}

bool SBangoGraphPin::IsOwnerZoomedOut() const
{
	const UEdGraphPin* PinObj = GetPinObj();
	const UBangoEdGraphNode* Owner = PinObj ? Cast<UBangoEdGraphNode>(PinObj->GetOwningNodeUnchecked()) : nullptr;
	return Owner && Owner->bZoomedOut;
}

TSharedRef<SWidget> SBangoGraphPin::MakeJumpTag()
{
	if (GetPinObj() && GetPinObj()->Direction == EGPD_Input)
	{
		// An input: its node's label badge (typed in, or made by merging a second wire into it:
		// UBangoEdGraphSchema::TryCreateConnection). Empty, it's the faint pill: type a name to put a label here.
		return SNew(SBangoJumpTag)
			.ForInput(true)
			.Visibility(this, &SBangoGraphPin::GetInputTagVisibility)
			.ShowWhenEmpty_Lambda([this]() { return bWireDragOver; }) // to drop a wire on, for a jump
			.HideWhenEmpty_Lambda([this]() { return IsOwnerZoomedOut(); })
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
				UBangoEdGraphNode* Node = GetBadgeHostNode();
				if (!Node)
				{
					OutError = TEXT("This node can't have a label badge.");
					return false;
				}
				return Node->RenameInLabel(NewLabel, OutError);
			})
			.EmptyToolTip(LOCTEXT("LabelBadgeEmptyTip", "Label: type a name here to put a label just before this node (written 'label name;' on the line before it), so gotos, Then jumps and entries' -> can come here."))
			.OnDrawn([this](const FVector2f& LineEnd, const FSlateRect& Bounds)
			{
				if (UBangoEdGraphNode* Node = GetBadgeNode())
				{
					Node->InLabelAnchor.Point = LineEnd;
					Node->InLabelAnchor.Frame = GFrameCounter;
					Node->InLabelAnchor.Rect = Bounds;
					Node->InLabelAnchor.RectFrame = GFrameCounter;
				}
			});
	}
	// The jump tag (SBangoJumpTag), bound to its node's Then jump; its goto line starts where it's drawn.
	return SNew(SBangoJumpTag)
		.Visibility(this, &SBangoGraphPin::GetJumpTagVisibility)
		.HideWhenEmpty_Lambda([this]() { return IsOwnerZoomedOut(); })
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
		.OnDrawn([this](const FVector2f& LineStart, const FSlateRect& Bounds)
		{
			if (UBangoEdGraphNode* Node = GetJumpTagNode())
			{
				Node->ThenGotoAnchor.Point = LineStart;
				Node->ThenGotoAnchor.Frame = GFrameCounter;
				Node->ThenGotoAnchor.Rect = Bounds;
				Node->ThenGotoAnchor.RectFrame = GFrameCounter;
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
	return FVector2D(PinSize + JumpTagGap, PinSize * 0.5f);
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

	// Where it's drawn on its node (graph units), for its wires while the node is zoomed out and it isn't (v0.247).
	const TSharedPtr<SGraphNode> PaintOwner = OwnerNodePtr.Pin();
	UBangoEdGraphNode* PlaceNode = Pin ? Cast<UBangoEdGraphNode>(Pin->GetOwningNodeUnchecked()) : nullptr;
	// Both in paint space (the node's, from its paint this frame, before its pins'): its tick-space position (Unreal's
	// GetUnscaledPosition) is on the desktop, not the window, so it can't be mixed with a paint position.
	const FGeometry* OwnerPaint = PaintOwner.IsValid() ? &PaintOwner->GetPaintSpaceGeometry() : nullptr;
	if (OwnerPaint && PlaceNode && OwnerPaint->Scale > KINDA_SMALL_NUMBER)
	{
		UBangoEdGraphNode::FPinPaintPlace& Place = PlaceNode->PinPaintPlaces.FindOrAdd(Pin->PinName);
		Place.Offset = (FVector2f(AllottedGeometry.GetAbsolutePosition()) - FVector2f(OwnerPaint->GetAbsolutePosition())) / OwnerPaint->Scale;
		Place.Size = FVector2f(AllottedGeometry.GetAbsoluteSize()) / OwnerPaint->Scale;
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
