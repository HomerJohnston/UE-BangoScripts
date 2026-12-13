#include "SBangoGraphNode.h"

#include "BangoEdGraphNode.h"
#include "BangoEdGraphSchema.h"
#include "BangoEditorStyle.h"
#include "BangoEditorSettings.h"
#include "BangoSettings.h"
#include "BangoGraphEdit.h"
#include "BangoGraph.h"
#include "BangoGraphLayout.h"
#include "BangoText.h"
#include "BangoValueWidgets.h"
#include "CoreGlobals.h"
#include "Editor.h"
#include "EdGraph/EdGraph.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "HAL/PlatformTime.h"
#include "GraphEditorSettings.h"
#include "SBangoGraphPin.h"
#include "SBangoFlagToggle.h"
#include "SBangoJumpTag.h"
#include "SBangoEntryDragRow.h"
#include "BangoSectionBoxes.h"
#include "SGraphPanel.h"
#include "Containers/Ticker.h"
#include "SBangoRerouteNode.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Images/SImage.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Input/SMenuAnchor.h"
#include "BangoCommand.h"
#include "BangoNodeDecorator.h"
#include "BangoDefines.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Text/SInlineEditableTextBlock.h"
#include "Widgets/SOverlay.h"
#include "SCommentBubble.h"
#include "Slate/SRetainerWidget.h"
#include "BangoGraphDrawStats.h"
#include "Logging/TokenizedMessage.h"
#include "Widgets/Layout/SSpacer.h"

#define LOCTEXT_NAMESPACE "SBangoGraphNode"

namespace BangoGraphNodeStyle
{
	/**
	 * Value boxes stay on one line between these widths; longer values end in "..." (hover for the whole value).
	 * Wrapping made nodes change shape while typing.
	 */
	static constexpr float MinValueWidth = 40.0f;
	static constexpr float MaxValueWidth = 280.0f;

	/** Size of the type icon at the start of a row. */
	static constexpr float IconSize = 12.0f;

	/** Space between a pin column and the fields (the pin columns already reach half a circle into the body). */
	static constexpr float FieldsSideGap = 4.0f;
	/** Space above and below each pin: with the 10-pixel circle, pins are one grid square (16 pixels) apart. */
	static constexpr float PinRowGap = 3.0f;

	/**
	 * Extra space above the first pin, to put every pin's centre on a grid line (a whole number of grid squares
	 * below the node's top edge). Nodes snap to the grid, and so does a reroute's dot, so then a wire between a
	 * pin and a reroute at the same height runs straight. Tweak by eye: if the pins sit N pixels above the grid
	 * line, add N; if below, take N away (or add 16 - N). Changing it changes every node's height a little.
	 */
	static constexpr float PinGridOffset = 13.0f;

	/** A switch's case row: as tall as a plain pin's row (the circle and PinRowGap above and below), so pins stay on the grid. */
	static constexpr float CaseRowHeight = 10.0f + PinRowGap * 2.0f;
	/** Space above a node's fields (inside the fields area's own top gap of 2). */
	static constexpr float FieldsTopGap = 9.0f;
	/** The grid's gap above each value box. */
	static constexpr float ValueRowGap = 1.0f;

	static const FLinearColor LabelColor(0.75f, 0.75f, 0.75f);
	static const FLinearColor EmptyColor(0.45f, 0.45f, 0.45f);
	static const FLinearColor ErrorColor(0.9f, 0.15f, 0.15f);
	static const FLinearColor WarningColor(0.95f, 0.75f, 0.1f);
}

void SBangoGraphNode::Construct(const FArguments& InArgs, UBangoEdGraphNode* InNode)
{
	GraphNode = InNode;
	BangoNode = InNode;
	SetCursor(EMouseCursor::CardinalCross);
	
	TitleBorderMargin = FMargin(6.f, 4.f, 6.f, 2.f);
	
	UpdateGraphNode();
	bConstructed = true;
}

FReply SBangoGraphNode::OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && BangoNode)
	{
		BangoNode->MenuTargetEntry = INDEX_NONE;
		BangoNode->MenuTargetStatement = INDEX_NONE;
	}
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && BangoNode)
	{
		FBangoSectionDrag::Get().NotePressed(BangoNode); // the node a drag would grab (sections: joining by dragging)
	}
	return SGraphNode::OnPreviewMouseButtonDown(MyGeometry, MouseEvent);
}

void SBangoGraphNode::UpdateGraphNode()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Bango_UpdateGraphNode);
	// The form is picked each time the node is built: renaming a label or goto to or from a name with _ switches it.
	bCompact = BangoNode && BangoNode->IsCompactJump();
	if (bCompact)
	{
		UpdateCompactGraphNode();
	}
	else
	{
		RemoveSlot(ENodeZone::BottomCenter); // the compact form's name
		CompactName.Reset();
		CompactNameBox.Reset();
		CompactComment.Reset();
		SGraphNode::UpdateGraphNode();
	}
	WrapForDetail();
	OnceBadge = BangoNode && BangoNode->CanHaveOnce() ? MakeOnceBadge() : TSharedPtr<SWidget>();
	if (bConstructed)
	{
		// With the same layout scale (the graph's zoom) the node was last laid out with.
		MarkPrepassAsDirty();
		SlatePrepass(GetPrepassLayoutScaleMultiplier());
	}
}

void SBangoGraphNode::WrapForDetail()
{
	// The body in a switcher with its zoomed-out forms (spec v0.247): Slate measures and draws only the one shown.
	FullBody.Reset();
	DetailSwitcher.Reset();
	BodyHolder.Reset();
	BodyRetainer.Reset();
	RetainedPad.Reset();
	ShownDetail = EDetail::Full;
	bFullDrawnSinceBuild = false;
	FNodeSlot* Center = bCompact ? nullptr : GetSlot(ENodeZone::Center);
	const TSharedPtr<SWidget> Body = Center ? Center->DetachWidget() : TSharedPtr<SWidget>();
	if (!Body.IsValid())
	{
		return;
	}
	FullBody = Body;
	SAssignNew(DetailSwitcher, SWidgetSwitcher)
		.WidgetIndex((int32)EDetail::Full)
		+ SWidgetSwitcher::Slot()
		[
			// (Never hit itself: drawn from a cached image, it reaches past the body: SetRetained.)
			SAssignNew(BodyHolder, SBox)
			.Visibility(EVisibility::SelfHitTestInvisible)
			[
				Body.ToSharedRef()
			]
		]
		+ SWidgetSwitcher::Slot()
		[
			MakeSummary(/*bBlock*/ false)
		]
		+ SWidgetSwitcher::Slot()
		[
			MakeSummary(/*bBlock*/ true)
		];
	Center->AttachWidget(DetailSwitcher.ToSharedRef());
}

TSharedRef<SWidget> SBangoGraphNode::MakeSummary(bool bBlock)
{
	// The full node's size, as it was last measured (the switcher keeps it while another form is shown).
	const TAttribute<FOptionalSize> Width = TAttribute<FOptionalSize>::CreateLambda([this]()
	{
		const float FullWidth = FullBody.IsValid() ? (float)FullBody->GetDesiredSize().X : 0.0f;
		return FullWidth > 0.0f ? FOptionalSize(FullWidth) : FOptionalSize();
	});
	const TAttribute<FOptionalSize> Height = TAttribute<FOptionalSize>::CreateLambda([this]()
	{
		const float FullHeight = FullBody.IsValid() ? (float)FullBody->GetDesiredSize().Y : 0.0f;
		return FullHeight > 0.0f ? FOptionalSize(FullHeight) : FOptionalSize();
	});

	// Its title's first line, scaled to fill its space.
	FString TitleString = GraphNode ? GraphNode->GetNodeTitle(ENodeTitleType::FullTitle).ToString() : FString();
	int32 LineBreak = INDEX_NONE;
	if (TitleString.FindChar(TEXT('\n'), LineBreak))
	{
		TitleString.LeftInline(LineBreak);
	}
	const TSharedRef<SWidget> TitleText = SNew(SScaleBox)
		.Stretch(EStretch::ScaleToFit)
		.StretchDirection(EStretchDirection::Both)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TitleString))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
			.ColorAndOpacity(FLinearColor::White)
		];

	// The summary: a line per entry, its command as written (its slot first), each its row's height.
	const TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox);
	int32 LineCount = 0;
	if (!bBlock && BangoNode && BangoNode->IsEntries())
	{
		for (int32 Entry = 0; Entry < BangoNode->CaseValues.Num(); ++Entry)
		{
			const bool bDefault = BangoNode->IsDefaultEntry(Entry);
			FString Line = bDefault ? FString(TEXT("default"))
				: BangoNode->EntryRows.IsValidIndex(Entry) && BangoNode->EntryRows[Entry].Statements.Num() > 0 ? BangoNode->EntryRows[Entry].Statements[0].Text
				: BangoNode->CaseValues[Entry];
			int32 TextBreak = INDEX_NONE;
			if (Line.FindChar(TEXT('\n'), TextBreak))
			{
				Line.LeftInline(TextBreak);
			}
			if (!bDefault && BangoNode->EntrySlots.IsValidIndex(Entry))
			{
				Line = FString::Printf(TEXT("%02d  %s"), BangoNode->EntrySlots[Entry], *Line);
			}
			const bool bEntryOff = BangoNode->EntryDisabled.IsValidIndex(Entry) && BangoNode->EntryDisabled[Entry];
			Lines->AddSlot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(Line))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
					.ColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, bEntryOff ? 0.4f : 0.9f))
				];
			++LineCount;
		}
	}

	TSharedRef<SWidget> Content = TitleText;
	if (LineCount > 0)
	{
		Content = SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
				.BorderBackgroundColor_Lambda([this]() { return GetNodeTitleColor(); })
				.Padding(FMargin(6.0f, 2.0f))
				[
					SNew(SBox)
					// A quarter of the node, within reason: about its title bar's height, or more on a tall node.
					.HeightOverride_Lambda([this]()
					{
						const float FullHeight = FullBody.IsValid() ? (float)FullBody->GetDesiredSize().Y : 0.0f;
						return FOptionalSize(FMath::Clamp(FullHeight * 0.25f, 20.0f, 96.0f));
					})
					.HAlign(HAlign_Left)
					[
						TitleText
					]
				]
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			.Padding(FMargin(6.0f, 4.0f))
			[
				SNew(SScaleBox)
				.Stretch(EStretch::ScaleToFitY) // each line about its row's height; a long one is cut off
				.StretchDirection(EStretchDirection::Both)
				.HAlign(HAlign_Left)
				.VAlign(VAlign_Top)
				.Clipping(EWidgetClipping::ClipToBounds)
				[
					Lines
				]
			];
	}

	return SNew(SBox)
		.WidthOverride(Width)
		.HeightOverride(Height)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("Graph.Node.Body"))
			// A block is its title's colour; a node with a compile error, red.
			.BorderBackgroundColor_Lambda([this, bBlock]() -> FSlateColor
			{
				if (BangoNode && BangoNode->bHasCompilerMessage && BangoNode->ErrorType <= EMessageSeverity::Error)
				{
					return FSlateColor(BangoGraphNodeStyle::ErrorColor);
				}
				return bBlock ? GetNodeTitleColor() : GetNodeBodyColor();
			})
			.ColorAndOpacity_Lambda([this]()
			{
				return BangoNode && BangoNode->IsDisabledNode() ? FLinearColor(1.0f, 1.0f, 1.0f, 0.45f) : FLinearColor::White;
			})
			.Padding(bBlock || LineCount == 0 ? FMargin(8.0f) : FMargin(0.0f))
			.VAlign(bBlock || LineCount == 0 ? VAlign_Center : VAlign_Fill)
			[
				Content
			]
		];
}

void SBangoGraphNode::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	FBangoGraphDrawTimer StatsTimer(FBangoGraphDrawStats::Get().NodeTickSeconds);
	SGraphNode::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	UpdateDetail(AllottedGeometry);
}

/** SBangoNodeRetainer::HasBudget (the class is further down). */
static bool BangoNodeRetainerHasBudget();

void SBangoGraphNode::UpdateDetail(const FGeometry& NodeGeometry)
{
	const EGraphRenderingLOD::Type LOD = GetCurrentLOD();
	if (BangoNode)
	{
		BangoNode->bZoomedOut = LOD <= EGraphRenderingLOD::MediumDetail;
	}
	if (!DetailSwitcher.IsValid() || !FullBody.IsValid() || !BodyHolder.IsValid())
	{
		return;
	}
	// Zoomed far out (zoom -4 and further, v0.250: Unreal's Low detail starts at -6), by the editor preference Zoomed
	// Out Nodes: a cached image of the node, its simpler forms, or the node as it is.
	constexpr float FarOutZoom = 0.5f; // zoom -4
	const TSharedPtr<SGraphPanel> ZoomPanel = GetOwnerPanel();
	const bool bFarOut = LOD <= EGraphRenderingLOD::LowDetail
		|| (ZoomPanel.IsValid() && ZoomPanel->GetZoomAmount() <= FarOutZoom + KINDA_SMALL_NUMBER);
	EDetail Wanted = EDetail::Full;
	bool bWantRetained = false;
	// Not before the full node has been drawn once since it was built: its pins note where they are as they're drawn,
	// and the wires go there while they're hidden.
	if (bFarOut && bFullDrawnSinceBuild)
	{
		switch (GetDefault<UBangoEditorSettings>()->ZoomedOutNodes)
		{
		case EBangoZoomedOutNodes::Simplified:
			Wanted = LOD <= EGraphRenderingLOD::LowestDetail ? EDetail::Block : EDetail::Summary;
			break;
		case EBangoZoomedOutNodes::CachedImage:
			// Not while something in it has the keyboard (a value being typed): an image's widgets can't.
			bWantRetained = FSlateApplication::Get().GetRenderer() != nullptr && !HasFocusedDescendants();
			// A new image costs a full draw of the node: only so many a frame (the others stay as they are, drawn
			// live, till a later one), so zooming out to here doesn't pause.
			if (bWantRetained && !IsRetained() && !BangoNodeRetainerHasBudget())
			{
				bWantRetained = false;
			}
			break;
		default:
			break;
		}
	}
	bool bChanged = false;
	if (Wanted != ShownDetail)
	{
		ShownDetail = Wanted;
		DetailSwitcher->SetActiveWidgetIndex((int32)Wanted);
		bChanged = true;
	}
	if (bWantRetained != IsRetained())
	{
		SetRetained(bWantRetained);
		bChanged = true;
	}
	if (IsRetained())
	{
		RefreshRetained(NodeGeometry);
	}
	if (bChanged)
	{
		// Laid out at once, as after a rebuild (UpdateGraphNode), so the new form isn't drawn unsized for a frame.
		MarkPrepassAsDirty();
		SlatePrepass(GetPrepassLayoutScaleMultiplier());
	}
}

/**
 * A node's cached image (SBangoGraphNode::BodyRetainer). As SRetainerWidget, but its content is laid out only when
 * the image is about to be drawn again: when the layout scale (the graph's zoom) changes, and when asked (Redraw).
 *
 * SRetainerWidget's own CustomPrepass lays its whole content out every frame once it has been asked to draw again
 * (RequestRender leaves it needing its slow path, which only a paint clears, and it paints only when asked), and
 * otherwise still runs its content's attributes and volatile widgets every frame. For a graph of nodes that is most of
 * what drawing them live costs. Every draw here is a slow-path one (RequestRender, or a change of size), which needs
 * none of that bookkeeping.
 *
 * Drawing again is rationed (the editor preference Cached Node Redraw Budget): once this frame's images have taken
 * that long to draw (and at least two were drawn), the others wait for a later frame, drawn until then from the image
 * they have, stretched to their new size. So a change of zoom, which has every image drawn again, is spread over
 * several frames instead of pausing one. An image that hasn't been drawn yet never waits (it would show nothing).
 */
class SBangoNodeRetainer : public SRetainerWidget
{
public:
	/** Has the image drawn again, its content laid out first: when the retainer is next painted, or once there's time for it. */
	void Redraw()
	{
		if (!bHasImage)
		{
			return; // new: it's laid out, and draws itself as it's first painted
		}
		bRedrawWanted = true;
		RequestRender();
	}

	/** Whether there's still time this frame to draw an image (again, or a new one's first). */
	static bool HasBudget()
	{
		SyncFrame();
		const double Budget = (double)GetDefault<UBangoEditorSettings>()->CachedNodeRedrawBudgetMs * 0.001;
		return Budget <= 0.0 || FrameRedraws < 2 || FrameSeconds < Budget;
	}

protected:
	virtual bool CustomPrepass(float LayoutScaleMultiplier) override
	{
		if (!Advanced_IsInvalidationRoot())
		{
			return SRetainerWidget::CustomPrepass(LayoutScaleMultiplier); // not retaining (Slate.EnableRetainedRendering 0): as any widget
		}
		if (!bHasImage && LayoutScaleMultiplier != LaidOutScale)
		{
			LayOutContent(LayoutScaleMultiplier); // new: sized before it's first drawn (from then on, laid out as it's drawn: OnPaint)
		}
		return false;
	}

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
	{
		if (!Advanced_IsInvalidationRoot())
		{
			return SRetainerWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
		}
		SBangoNodeRetainer* MutableThis = const_cast<SBangoNodeRetainer*>(this);
		const double Start = FPlatformTime::Seconds();
		// Out of time this frame: SRetainerWidget is told it has done its frame's work, so it draws the image it has
		// (it compares the retainers drawn this frame, at least two by now, with the most it may draw: one).
		const bool bWait = bHasImage && !HasBudget();
		const float LayoutScale = GetPrepassLayoutScaleMultiplier();
		if (!bWait && (bRedrawWanted || LayoutScale != LaidOutScale))
		{
			// About to be drawn again (asked to, or the zoom changed, and so its size): laid out for it now.
			MutableThis->LayOutContent(LayoutScale);
			MutableThis->bRedrawWanted = false;
		}
		MutableThis->bDrewThisPaint = false;
		int32 MaxLayer = LayerId;
		{
			TGuardValue<int32> WorkGuard(SRetainerWidget::Shared_MaxRetainerWorkPerFrame, bWait ? 1 : 0);
			MaxLayer = SRetainerWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
		}
		if (bDrewThisPaint)
		{
			SyncFrame();
			++FrameRedraws;
			FrameSeconds += FPlatformTime::Seconds() - Start;
		}
		return MaxLayer;
	}

	virtual int32 PaintSlowPath(const FSlateInvalidationContext& Context) override
	{
		bDrewThisPaint = true;
		bHasImage = true;
		if (FBangoGraphDrawStats::IsOn())
		{
			++FBangoGraphDrawStats::Get().ImageRedraws;
		}
		return SRetainerWidget::PaintSlowPath(Context);
	}

private:
	/** This frame's images drawn (by any node's retainer), and how long they took; reset when the frame changes. */
	static inline uint64 BudgetFrame = 0;
	static inline int32 FrameRedraws = 0;
	static inline double FrameSeconds = 0.0;
	static void SyncFrame()
	{
		if (BudgetFrame != GFrameCounter)
		{
			BudgetFrame = GFrameCounter;
			FrameRedraws = 0;
			FrameSeconds = 0.0;
		}
	}

	/** Its image has been drawn at least once; the paint under way drew it; Redraw asked, and it hasn't been laid out for it yet. */
	bool bHasImage = false;
	bool bDrewThisPaint = false;
	bool bRedrawWanted = false;

	void LayOutContent(float LayoutScaleMultiplier)
	{
		LaidOutScale = LayoutScaleMultiplier;
		Prepass_ChildLoop(LayoutScaleMultiplier, SCompoundWidget::GetChildren());
		if (FBangoGraphDrawStats::IsOn())
		{
			++FBangoGraphDrawStats::Get().ImageLayouts;
		}
	}

	/** The layout scale its content was last laid out with. */
	float LaidOutScale = -1.0f;
};

static bool BangoNodeRetainerHasBudget()
{
	return SBangoNodeRetainer::HasBudget();
}

void SBangoGraphNode::SetRetained(bool bRetained)
{
	if (bRetained == IsRetained() || !BodyHolder.IsValid() || !FullBody.IsValid())
	{
		return;
	}
	const TSharedRef<SWidget> Body = FullBody.ToSharedRef();
	if (!bRetained)
	{
		// The body goes back where it was, and the retainer (its texture with it) is dropped.
		RetainedPad->SetContent(SNullWidget::NullWidget);
		BodyHolder->SetPadding(FMargin(0.0f));
		BodyHolder->SetContent(Body);
		BodyRetainer.Reset();
		RetainedPad.Reset();
		return;
	}
	// The image is as large as the retainer and cut off at its edges, so the retainer reaches past the body by the
	// margins (negative padding outside it, the same padding inside it: the body stays where it was). It's drawn only
	// when asked (RefreshRetained) or when its size on screen changes (the zoom), not every so many frames. Its
	// widgets can't be clicked: a click goes to the node, to select or move it.
	const FMargin Margin(RetainedMarginX, RetainedMarginY);
	BodyHolder->SetContent(SNullWidget::NullWidget);
	BodyRetainer = SNew(SBangoNodeRetainer)
		.RenderOnPhase(false)
		.RenderOnInvalidation(false)
		.bWarnOnInvalidSize(false)
		.Visibility(EVisibility::HitTestInvisible)
		[
			SAssignNew(RetainedPad, SBox)
			.Padding(Margin)
			[
				Body
			]
		];
	BodyHolder->SetPadding(Margin * -1.0f);
	BodyHolder->SetContent(BodyRetainer.ToSharedRef());
	// Drawn as it's first shown (a new retainer draws itself); from then on, RefreshRetained. Each node's next
	// routine redraw is at its own time, so they don't all come in one frame.
	RetainedLook = GetRetainedLook();
	RetainedVisibleArea = FBox2f(ForceInit);
	RetainedScale = 0.0f;
	NextRetainedRefresh = FPlatformTime::Seconds() + (double)GetDefault<UBangoEditorSettings>()->CachedNodeRefreshSeconds * (1.0 + (double)FMath::FRand());
}

uint32 SBangoGraphNode::GetRetainedLook() const
{
	uint32 Look = GetTypeHash(GetNodeTitleColor().GetSpecifiedColor());
	Look = HashCombineFast(Look, GetTypeHash(GetNodeBodyColor().GetSpecifiedColor()));
	if (BangoNode)
	{
		Look = HashCombineFast(Look, GetTypeHash((int32)BangoNode->DebugState));
		Look = HashCombineFast(Look, GetTypeHash(BangoNode->ErrorType));
		const int32 Flags = (BangoNode->IsDisabledNode() ? 1 : 0) | (BangoNode->bHasCompilerMessage ? 2 : 0) | (BangoNode->bOnce ? 4 : 0);
		Look = HashCombineFast(Look, GetTypeHash(Flags));
	}
	return Look;
}

FBox2f SBangoGraphNode::GetRetainedVisibleArea(const FGeometry& NodeGeometry) const
{
	const FVector2f Margin(RetainedMarginX, RetainedMarginY);
	const FBox2f Whole(-Margin, FVector2f(NodeGeometry.GetLocalSize()) + Margin);
	const TSharedPtr<SGraphPanel> Panel = GetOwnerPanel();
	if (!Panel.IsValid())
	{
		return Whole;
	}
	// The panel's rectangle in the node's own units (both geometries are tick-space ones, of this frame).
	const FGeometry& PanelGeometry = Panel->GetTickSpaceGeometry();
	const FVector2f PanelMin = NodeGeometry.AbsoluteToLocal(FVector2f(PanelGeometry.GetAbsolutePosition()));
	const FVector2f PanelMax = NodeGeometry.AbsoluteToLocal(FVector2f(PanelGeometry.GetAbsolutePosition()) + FVector2f(PanelGeometry.GetAbsoluteSize()));
	FBox2f Visible(FVector2f::Max(Whole.Min, PanelMin), FVector2f::Min(Whole.Max, PanelMax));
	if (Visible.Max.X <= Visible.Min.X || Visible.Max.Y <= Visible.Min.Y)
	{
		Visible = FBox2f(Whole.Min, Whole.Min); // none of it
	}
	return Visible;
}

void SBangoGraphNode::RefreshRetained(const FGeometry& NodeGeometry)
{
	if (!BodyRetainer.IsValid())
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	const double Period = (double)GetDefault<UBangoEditorSettings>()->CachedNodeRefreshSeconds;
	const uint32 Look = GetRetainedLook();
	const FBox2f Visible = GetRetainedVisibleArea(NodeGeometry);
	// What's outside the panel isn't drawn into the image: drawn again when more of the node is inside than was then.
	constexpr float Slack = 0.5f;
	const bool bMoreVisible = !RetainedVisibleArea.bIsValid
		|| Visible.Min.X < RetainedVisibleArea.Min.X - Slack || Visible.Min.Y < RetainedVisibleArea.Min.Y - Slack
		|| Visible.Max.X > RetainedVisibleArea.Max.X + Slack || Visible.Max.Y > RetainedVisibleArea.Max.Y + Slack;
	// (The retainer draws again by itself when the zoom changes; what's visible then is noted here.)
	const bool bScaled = !FMath::IsNearlyEqual(NodeGeometry.Scale, RetainedScale, 1.e-4f);
	const bool bDue = Period > 0.0 && Now >= NextRetainedRefresh;
	if (Look == RetainedLook && !bMoreVisible && !bScaled && !bDue)
	{
		return;
	}
	RetainedLook = Look;
	RetainedVisibleArea = Visible;
	RetainedScale = NodeGeometry.Scale;
	NextRetainedRefresh = Now + Period;
	BodyRetainer->Redraw();
}

bool SBangoGraphNode::IsHidingPinWidgets() const
{
	// (A cached image's pins aren't widgets the panel can find either.)
	return ShownDetail != EDetail::Full || IsRetained();
}

TSharedRef<SWidget> SBangoGraphNode::MakeOnceBadge()
{
	const TWeakObjectPtr<UBangoEdGraphNode> WeakNode(BangoNode);
	return SNew(SBangoFlagToggle)
		.Icon(Bango::GetEntryFlagIcon(Bango::GraphEntryOnce))
		.IsOn_Lambda([WeakNode]()
		{
			const UBangoEdGraphNode* Node = WeakNode.Get();
			return Node && Node->bOnce;
		})
		.OnToggled_Lambda([WeakNode](bool bNowOn)
		{
			if (UBangoEdGraphNode* Node = WeakNode.Get())
			{
				Node->SetOnce(bNowOn);
			}
		})
		.ToolTipText_Lambda([WeakNode]()
		{
			const UBangoEdGraphNode* Node = WeakNode.Get();
			if (Node && Node->bOnce)
			{
				return FText::Format(LOCTEXT("OnceBadgeOn", "Once (on): runs only the first time it's reached, for each actor; kept with the game's save. UID {0}.\nClick to run it every time."),
					FText::AsNumber(Node->OnceUid, &FNumberFormattingOptions::DefaultNoGrouping()));
			}
			return LOCTEXT("OnceBadgeOff", "Once (off): runs every time it's reached.\nClick to run it only the first time, for each actor (<once:UID>, with a new UID).");
		});
}

TArray<FOverlayWidgetInfo> SBangoGraphNode::GetOverlayWidgets(bool bSelected, const FVector2f& WidgetSize) const
{
	if (ShownDetail != EDetail::Full)
	{
		return {}; // zoomed out to a summary or a block
	}
	TArray<FOverlayWidgetInfo> Widgets = SGraphNode::GetOverlayWidgets(bSelected, WidgetSize);
	if (!OnceBadge.IsValid() || !BangoNode || !BangoNode->CanHaveOnce())
	{
		return Widgets;
	}
	// Shown while it's on; off, only while the node is selected and no game plays in the editor, as an entry row's
	// controls are (SBangoEntryDragRow::AreControlsShown).
	// (The panel asks again when it arranges its children for clicks, then without the selection: look it up.)
	const TSharedPtr<SGraphPanel> Panel = GetOwnerPanel();
	const bool bNodeSelected = bSelected || (Panel.IsValid() && Panel->SelectionManager.IsNodeSelected(GraphNode));
	const bool bPlaying = GEditor && GEditor->PlayWorld;
	if (BangoNode->bOnce || (bNodeSelected && !bPlaying && !BangoNode->bZoomedOut)) // off, it's only for editing
	{
		FOverlayWidgetInfo& Info = Widgets.Emplace_GetRef(OnceBadge);
		Info.OverlayOffset = FVector2f(WidgetSize.X + 2.0f, 2.0f); // just right of the title bar, outside the node
	}
	return Widgets;
}

TSharedRef<SWidget> SBangoGraphNode::CreateNodeContentArea()
{
	using namespace BangoGraphNodeStyle;
	// The pin columns hang half a circle outside the body, so each circle's centre is on the body's edge: their
	// slots have negative padding of that much (less any space the editor settings leave between the body and the
	// node's edge). The pin columns are never narrower than what's left inside the body, so the fields start
	// at the same place on nodes with no input pin (Script Start).
	const FMargin BodyInset = GetDefault<UGraphEditorSettings>()->GetNonPinNodeBodyPadding();
	const float HalfPin = SBangoGraphPin::PinSize * 0.5f;
	// A switch's case boxes are made with their pins (AddPin), which comes after this; so are statement pins.
	StatementPinWidgets.Reset();
	PlacedStatementPins.Reset();
	CaseEditBoxes.Reset();
	CaseViewWriters.Reset();
	CaseEditBoxes.SetNum(BangoNode && BangoNode->HasCaseRows() ? BangoNode->CaseValues.Num() : 0);
	EditingCase = INDEX_NONE;
	// The decorator's areas are made now, before the pins: the pins it places go in slots (PinSlots) filled by AddPin.
	PinSlots.Reset();
	RowsArea.Reset();
	PrepareDecorator();
	bMakingAreas = true;
	const TSharedRef<SWidget> Fields = MakeFieldsAndExtras();
	RowsArea = Decorator.IsValid() ? Decorator->MakeRowsArea(*DecoratorContext) : nullptr;
	bMakingAreas = false;
	if (RowsArea.IsValid() && BangoNode)
	{
		BangoNode->FocusStatementEntry = INDEX_NONE; // told once
		BangoNode->FocusStatementIndex = INDEX_NONE;
	}
	// A disabled node: SGraphNode fades the title and the body and adds the Disabled banner; this fades the fields
	// and the pins to match.
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetNoBrush())
		.Padding(FMargin(0.0f, 3.0f))
		.ColorAndOpacity_Lambda([this]()
		{
			return BangoNode && BangoNode->IsDisabledNode() ? FLinearColor(1.0f, 1.0f, 1.0f, 0.45f) : FLinearColor::White;
		})
		[
			SNew(SVerticalBox)
			// The band: the input pins, the fields, the output pins.
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.MinDesiredWidth(BodyInset.Left + HalfPin)
					[
						SAssignNew(LeftNodeBox, SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(SBox).HeightOverride(PinGridOffset)
						]
					]
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.Padding(FieldsSideGap, 2.0f, FieldsSideGap, 6.0f)
				[
					Fields
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.MinDesiredWidth(BodyInset.Right + HalfPin)
					[
						SAssignNew(RightNodeBox, SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(SBox).HeightOverride(PinGridOffset)
						]
					]
				]
			]
			// The decorator's rows, the node's whole width: reaching half a pin past the body on each side, as the pin
			// columns do, so a pin at a row's end has its circle's centre on the node's edge.
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(RowsArea.IsValid() ? FMargin(BodyInset.Left - HalfPin, 0.0f, BodyInset.Right - HalfPin, 4.0f) : FMargin(0.0f))
			[
				RowsArea.IsValid() ? RowsArea.ToSharedRef() : SNullWidget::NullWidget
			]
		];
}

TSharedRef<SWidget> SBangoGraphNode::MakePinSlot(FName Name)
{
	UEdGraphPin* Pin = bMakingAreas && BangoNode ? BangoNode->FindDecoratorPin(Name) : nullptr;
	if (!Pin || PinSlots.Contains(Pin->PinName))
	{
		return SNullWidget::NullWidget;
	}
	const TSharedRef<SBox> PinSlot = SNew(SBox);
	PinSlots.Add(Pin->PinName, PinSlot);
	return PinSlot;
}

/**
 * An entry's goto anchor (FBangoNodeDecoratorContext::MakeEntryGotoAnchor): draws its content, and notes on the node
 * where the entry's goto line starts each time it's drawn: the content's right side, halfway down, render transforms
 * and all (its own, or the anchor's).
 */
class SBangoEntryGotoAnchor : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBangoEntryGotoAnchor) {}
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UBangoEdGraphNode* InNode, int32 InEntry)
	{
		AnchorNode = InNode;
		AnchorEntry = InEntry;
		ChildSlot[ InArgs._Content.Widget ];
	}

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
	{
		UBangoEdGraphNode* Node = AnchorNode.Get();
		if (Node && AnchorEntry >= 0)
		{
			if (Node->EntryGotoAnchors.Num() <= AnchorEntry)
			{
				Node->EntryGotoAnchors.SetNum(AnchorEntry + 1);
			}
			// Where the content is drawn, its render transform included (as a badge moved past the node's edge is).
			FArrangedChildren Arranged(EVisibility::Visible);
			ArrangeChildren(AllottedGeometry, Arranged);
			const FSlateRect Bounds = (Arranged.Num() > 0 ? Arranged[0].Geometry : AllottedGeometry).GetRenderBoundingRect();
			UBangoEdGraphNode::FEntryGotoAnchor& Anchor = Node->EntryGotoAnchors[AnchorEntry];
			Anchor.Point = FVector2f(Bounds.Right, (Bounds.Top + Bounds.Bottom) * 0.5f);
			Anchor.Frame = GFrameCounter;
		}
		return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	}

private:
	TWeakObjectPtr<UBangoEdGraphNode> AnchorNode;
	int32 AnchorEntry = INDEX_NONE;
};

/**
 * A sequence's or switch's Add pin button, drawn like a pin: a dark grey ring (an unwired pin's circle) on the node's
 * edge, with a "+" just inside the node to its left. Clicking either adds an output.
 */
class SBangoAddPinButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBangoAddPinButton) {}
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		OnClicked = InArgs._OnClicked;
		SetCursor(EMouseCursor::Hand);
		// The "+" and the circle are both part of the button. It's a whole pin row tall (the circle and the gap above
		// and below it), so it stays on the grid and is easy to hit.
		ChildSlot
		[
			SNew(SBox)
			.HeightOverride(SBangoGraphPin::PinSize + BangoGraphNodeStyle::PinRowGap * 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 3.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(FText::AsCultureInvariant(TEXT("+")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity_Lambda([this]() { return GetColor(); })
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
					.WidthOverride(SBangoGraphPin::PinSize)
					.HeightOverride(SBangoGraphPin::PinSize)
					[
						SNew(SImage)
						.Image(FBangoEditorStyle::GetPinBrush(/*bConnected*/ false)) // a ring, like an unwired pin
						.ColorAndOpacity_Lambda([this]() { return GetColor(); })
					]
				]
			]
		];
	}

	FSlateColor GetColor() const
	{
		return IsHovered() ? FSlateColor(FLinearColor(0.5f, 0.5f, 0.5f)) : FSlateColor(FLinearColor(0.05f, 0.05f, 0.05f));
	}

	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override
	{
		if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
		{
			return FReply::Unhandled();
		}
		return FReply::Handled().CaptureMouse(AsShared()); // so a click doesn't start dragging the node
	}

	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override
	{
		if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !HasMouseCapture())
		{
			return FReply::Unhandled();
		}
		if (Geometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
		{
			OnClicked.ExecuteIfBound();
		}
		return FReply::Handled().ReleaseMouseCapture();
	}

private:
	FSimpleDelegate OnClicked;
};

void SBangoGraphNode::CreateOutputSideAddButton(TSharedPtr<SVerticalBox> OutputBox)
{
	// A sequence's or switch's Add pin goes under all its outputs (Then is the first of them); with Then last, it was
	// put above Then already (CreatePinWidgets).
	if (!HasRowsArea() && !bThenPinLast)
	{
		AddAddPinButton(OutputBox);
	}
}

void SBangoGraphNode::AddAddPinButton(const TSharedPtr<SVerticalBox>& OutputBox)
{
	using namespace BangoGraphNodeStyle;
	if (!BangoNode || !(BangoNode->IsSequence() || BangoNode->HasCaseRows()) || !OutputBox.IsValid())
	{
		return;
	}
	AddOutputGap();
	// Placed like an output pin, in a row of its own: its circle's centre on the node's right edge.
	const FMargin BodyInset = GetDefault<UGraphEditorSettings>()->GetNonPinNodeBodyPadding();
	const float HalfPin = SBangoGraphPin::PinSize * 0.5f;
	const FText Tip = BangoNode->IsEntries()
		? LOCTEXT("AddEntryPinTooltip", "Add pin: adds an entry after the others (above the default, if there's one). Type its condition in its box, or leave it empty for one that always passes. (To remove, move or disable one, right-click its pin; to add a default, right-click the node.)")
		: BangoNode->IsSwitch()
		? LOCTEXT("AddSwitchPinTooltip", "Add pin: adds a case after the others, before Default. Type its value (or values, separated by commas) in its box. (To remove one, right-click its pin.)")
		: LOCTEXT("AddSequencePinTooltip", "Add pin: adds a scope after the others: another block, run after them and before Then. (To remove one, right-click it.)");
	OutputBox->AddSlot()
		.AutoHeight()
		.HAlign(HAlign_Right)
		.Padding(0.0f, 0.0f, BodyInset.Right - HalfPin, 0.0f) // the button is a whole pin row tall
		[
			SNew(SBangoAddPinButton)
			.Visibility_Lambda([this]() { return BangoNode && BangoNode->bZoomedOut ? EVisibility::Hidden : EVisibility::Visible; })
			.ToolTipText(Tip)
			.OnClicked_Lambda([this]() { OnAddPin(); })
		];
}

FReply SBangoGraphNode::OnAddPin()
{
	if (BangoNode && BangoNode->IsSequence())
	{
		BangoNode->AddSequenceOutput();
	}
	else if (BangoNode && BangoNode->HasCaseRows())
	{
		// The new case's (or entry's) box opens for typing once the node has rebuilt.
		BangoNode->AddSwitchCase();
		PendingCaseEdit = BangoNode->CaseValues.Num() - (BangoNode->HasDefaultEntry() ? 2 : 1); // above the default
		RefreshSoon();
	}
	return FReply::Handled();
}

void SBangoGraphNode::AddOutputGap()
{
	if (!BangoNode || HasRowsArea() || !RightNodeBox.IsValid() || OutputPins.Num() == 0)
	{
		return;
	}
	// A grid square between outputs: a sequence's or switch's, and any built-in control node's with more than one
	// (If's Then and Else, a loop's Do and Then, ...), so they all space their pins alike. Not a command's.
	int32 Outputs = 0;
	for (const UEdGraphPin* Pin : BangoNode->Pins)
	{
		Outputs += Pin && Pin->Direction == EGPD_Output ? 1 : 0;
	}
	const bool bControl = BangoNode->GetKind() != EBangoGraphNodeKind::Call && BangoNode->GetKind() != EBangoGraphNodeKind::Entry && Outputs > 1;
	if (BangoNode->IsSequence() || BangoNode->HasCaseRows() || bControl)
	{
		RightNodeBox->AddSlot()
			.AutoHeight()
			[
				SNew(SBox).HeightOverride((float)BangoGraphGridSize)
			];
	}
}

void SBangoGraphNode::CreatePinWidgets()
{
	// Then is a node's first output (made first, AllocateDefaultPins), beside its input; with Then Pins On Top off, its
	// widget is made last instead, so it's drawn under the other outputs.
	UEdGraphPin* Then = BangoNode && !bCompact && !GetDefault<UBangoSettings>()->bThenPinsOnTop ? BangoNode->GetNextPin() : nullptr;
	bThenPinLast = Then != nullptr;
	if (!Then)
	{
		SGraphNode::CreatePinWidgets();
		return;
	}
	for (UEdGraphPin* Pin : GraphNode->Pins)
	{
		if (Pin && Pin != Then && !Pin->bHidden)
		{
			CreateStandardPinWidget(Pin);
		}
	}
	// A sequence's or switch's Add pin goes under its scopes or cases, above Then.
	if (!HasRowsArea())
	{
		AddAddPinButton(RightNodeBox);
	}
	if (!Then->bHidden)
	{
		CreateStandardPinWidget(Then);
	}
}

void SBangoGraphNode::AddPin(const TSharedRef<SGraphPin>& PinToAdd)
{
	using namespace BangoGraphNodeStyle;
	PinToAdd->SetOwner(SharedThis(this));
	if (bCompact)
	{
		// As a reroute's (SGraphNodeKnot::AddPin): the input and the output one on top of the other. A goto's output
		// is there only while something is wired from it.
		PinToAdd->SetShowLabel(false);
		if (PinToAdd->GetDirection() == EGPD_Input)
		{
			LeftNodeBox->AddSlot().AutoHeight().HAlign(HAlign_Left).VAlign(VAlign_Center)[ PinToAdd ];
			InputPins.Add(PinToAdd);
		}
		else
		{
			const TWeakObjectPtr<UBangoEdGraphNode> WeakNode = BangoNode;
			PinToAdd->SetVisibility(TAttribute<EVisibility>::CreateLambda([WeakNode]()
			{
				return SBangoJumpKnotPin::ShowsOutput(WeakNode.Get()) ? EVisibility::Visible : EVisibility::Collapsed;
			}));
			RightNodeBox->AddSlot().AutoHeight().HAlign(HAlign_Right).VAlign(VAlign_Center)[ PinToAdd ];
			OutputPins.Add(PinToAdd);
		}
		return;
	}
	const FMargin BodyInset = GetDefault<UGraphEditorSettings>()->GetNonPinNodeBodyPadding();
	const float HalfPin = SBangoGraphPin::PinSize * 0.5f;
	if (const TSharedPtr<SBox>* PinSlot = PinToAdd->GetPinObj() ? PinSlots.Find(PinToAdd->GetPinObj()->PinName) : nullptr)
	{
		// Placed by the decorator: in its slot, without its label (the decorator draws one if it wants).
		if (PinToAdd->GetPinObj()->PinType.PinCategory == UBangoEdGraphSchema::PC_BangoExec)
		{
			StaticCastSharedRef<SBangoGraphPin>(PinToAdd)->SetPaintsLabel(false);
		}
		(*PinSlot)->SetContent(PinToAdd);
		(PinToAdd->GetDirection() == EGPD_Input ? InputPins : OutputPins).Add(PinToAdd);
		return;
	}
	int32 StatementEntry = INDEX_NONE;
	int32 StatementIndex = INDEX_NONE;
	if (!HasRowsArea() && BangoNode && BangoNode->FindStatementOfPin(PinToAdd->GetPinObj(), StatementEntry, StatementIndex))
	{
		// A statement's output, for its entry's row to place (MakeCaseRow, from its entry's pin, which comes later).
		StatementPinWidgets.Add(PinToAdd->GetPinObj()->PinName, PinToAdd);
		OutputPins.Add(PinToAdd);
		return;
	}
	if (PinToAdd->GetDirection() == EGPD_Output)
	{
		AddOutputGap();
	}
	if (PinToAdd->GetDirection() == EGPD_Input)
	{
		LeftNodeBox->AddSlot()
			.AutoHeight()
			.HAlign(HAlign_Left)
			.Padding(BodyInset.Left - HalfPin, PinRowGap, 0.0f, PinRowGap)
			[
				PinToAdd
			];
		InputPins.Add(PinToAdd);
	}
	else if (const int32 Case = BangoNode ? BangoNode->GetCaseOfPin(PinToAdd->GetPinObj()) : INDEX_NONE;
		!HasRowsArea() && ((Case != INDEX_NONE && CaseEditBoxes.IsValidIndex(Case)) || IsSwitchDefaultPin(PinToAdd->GetPinObj())))
	{
		// (Default gets a row like a case's, with a box that can't be edited.)
		// A switch's case: its values in a box just inside the node, then the pin. The row is exactly as tall as a
		// plain pin's (PinRowGap above and below the circle), so the pins stay on the grid. A decorator's entry row
		// holding its statements is as tall as they are.
		bDecoratedRow = false;
		const TSharedRef<SWidget> RowContent = Case != INDEX_NONE ? MakeCaseRow(Case) : MakeDefaultCaseBox();
		if (Case != INDEX_NONE && BangoNode->IsEntryInRow(Case))
		{
			PinToAdd->SetVisibility(EVisibility::Collapsed); // its statements follow it, in the row: nothing is wired to it
		}
		RightNodeBox->AddSlot()
			.AutoHeight()
			.HAlign(HAlign_Right)
			.Padding(0.0f, 0.0f, BodyInset.Right - HalfPin, 0.0f)
			[
				SNew(SBox)
				.HeightOverride(bDecoratedRow ? FOptionalSize() : FOptionalSize(CaseRowHeight))
				[
					SNew(SHorizontalBox)
					// "Case" before the first case's box.
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, Case == 0 ? 6.0f : 0.0f, 0.0f)
					[
						Case == 0
							? StaticCastSharedRef<SWidget>(SNew(STextBlock)
								.Text(BangoNode->IsEntries() ? LOCTEXT("EntriesLabel", "Entries") : LOCTEXT("CaseLabel", "Case"))
								.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
								.ColorAndOpacity(FSlateColor(LabelColor)))
							: SNullWidget::NullWidget
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Fill) // the box fills its row (16 high)
					.Padding(0.0f, 0.0f, 4.0f, 0.0f)
					[
						RowContent
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						PinToAdd
					]
				]
			];
		OutputPins.Add(PinToAdd);
	}
	else
	{
		// With a rows area, an entry's pin the decorator didn't place is an ordinary output here (hidden for an entry
		// drawn in its row: nothing is wired to it).
		if (HasRowsArea() && BangoNode && BangoNode->IsEntryInRow(BangoNode->GetCaseOfPin(PinToAdd->GetPinObj())))
		{
			PinToAdd->SetVisibility(EVisibility::Collapsed);
		}
		RightNodeBox->AddSlot()
			.AutoHeight()
			.HAlign(HAlign_Right)
			.Padding(0.0f, PinRowGap, BodyInset.Right - HalfPin, PinRowGap)
			[
				PinToAdd
			];
		OutputPins.Add(PinToAdd);
	}
}

bool SBangoGraphNode::IsSwitchDefaultPin(const UEdGraphPin* Pin) const
{
	return BangoNode && BangoNode->IsSwitch() && Pin && Pin->Direction == EGPD_Output && Pin->PinName == UBangoEdGraphNode::DefaultPinName;
}

TSharedRef<SWidget> SBangoGraphNode::MakeDefaultCaseBox(bool bEntry) const
{
	using namespace BangoGraphNodeStyle;
	// Looks like a case's box, greyed out: Default has no values (or condition) to type.
	const bool bDisabled = bEntry && BangoNode && BangoNode->EntryDisabled.IsValidIndex(BangoNode->CaseValues.Num() - 1) && BangoNode->EntryDisabled.Last();
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("NoBorder"))
		.Padding(FMargin(4.0f, 0.0f, 3.0f, 0.0f))
		.ColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, bDisabled ? 0.3f : 0.6f))
		.ToolTipText(bEntry
			? (bDisabled ? LOCTEXT("DefaultEntryDisabledTip", "Disabled: the default is left out.\n\nDefault: passes when none of the other entries does. Right-click the pin to remove or disable it.")
				: LOCTEXT("DefaultEntryTip", "Default: passes when none of the other entries does. Right-click the pin to remove or disable it."))
			: LOCTEXT("DefaultCaseTip", "Default: runs when no case's value matches. It's only written to the script when something is wired to it."))
		[
			SNew(SBox)
			.MinDesiredWidth(28.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("DefaultCase", "Default"))
				.Font(FCoreStyle::GetDefaultFontStyle("Italic", 8))
				.ColorAndOpacity(FSlateColor(EmptyColor))
			]
		];
}

TSharedRef<SWidget> SBangoGraphNode::MakeCaseRow(int32 Case)
{
	TSharedPtr<SWidget> Row;
	if (BangoNode && BangoNode->IsEntryInRow(Case))
	{
		Row = MakeRowStatements(Case);
		bDecoratedRow = true; // as tall as its statements
		// Any statement pin the row didn't place goes at its right, so no wire is lost.
		TSharedRef<SVerticalBox> Unplaced = SNew(SVerticalBox);
		bool bAnyUnplaced = false;
		for (int32 Index = 0; Index < BangoNode->EntryRows[Case].Statements.Num(); ++Index)
		{
			const UEdGraphPin* Pin = BangoNode->GetStatementPin(Case, Index);
			if (Pin && !PlacedStatementPins.Contains(Pin->PinName) && StatementPinWidgets.Contains(Pin->PinName))
			{
				Unplaced->AddSlot().AutoHeight().Padding(0.0f, 2.0f)[TakeStatementPinWidget(Case, Index)];
				bAnyUnplaced = true;
			}
		}
		if (bAnyUnplaced)
		{
			Row = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Row.ToSharedRef()]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.0f, 0.0f, 0.0f, 0.0f)[Unplaced];
		}
		if (BangoNode->FocusStatementEntry == Case)
		{
			BangoNode->FocusStatementEntry = INDEX_NONE; // told once
			BangoNode->FocusStatementIndex = INDEX_NONE;
		}
	}
	const TSharedRef<SWidget> Content = Row.IsValid() ? Row.ToSharedRef()
		: BangoNode && BangoNode->IsDefaultEntry(Case) ? MakeDefaultCaseBox(/*bEntry*/ true) : MakeCaseValueBox(Case);
	if (!BangoNode || !BangoNode->IsEntries() || !BangoNode->bHasEntryDebug)
	{
		return Content;
	}
	// The debugger follows a copy of the script with this block open.
	const bool bPassed = BangoNode->DebugEntryPassed.IsValidIndex(Case) && BangoNode->DebugEntryPassed[Case];
	const bool bRunning = BangoNode->DebugRunningEntry == Case;
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(bRunning ? "WhiteBrush" : "NoBorder"))
		.BorderBackgroundColor(FSlateColor(FLinearColor(1.0f, 0.72f, 0.1f)))
		.Padding(bRunning ? FMargin(1.0f) : FMargin(0.0f))
		.ColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, bPassed || bRunning ? 1.0f : 0.4f))
		.ToolTipText(bRunning ? LOCTEXT("EntryRunningTip", "Running now.") : bPassed ? LOCTEXT("EntryPassedTip", "Its condition passed when last worked out.")
			: LOCTEXT("EntryNotPassedTip", "Its condition didn't pass when last worked out."))
		[
			Content
		];
}

TSharedRef<SWidget> SBangoGraphNode::TakeStatementPinWidget(int32 Entry, int32 Index)
{
	const UEdGraphPin* Pin = BangoNode ? BangoNode->GetStatementPin(Entry, Index) : nullptr;
	const TSharedPtr<SGraphPin>* Widget = Pin ? StatementPinWidgets.Find(Pin->PinName) : nullptr;
	if (!Widget || !Widget->IsValid() || PlacedStatementPins.Contains(Pin->PinName))
	{
		return SNullWidget::NullWidget;
	}
	PlacedStatementPins.Add(Pin->PinName);
	return Widget->ToSharedRef();
}

TSharedRef<SWidget> SBangoGraphNode::MakeRowStatements(int32 Entry)
{
	using namespace BangoGraphNodeStyle;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
		[
			BangoNode->IsDefaultEntry(Entry) ? MakeDefaultCaseBox(/*bEntry*/ true) : MakeCaseValueBox(Entry)
		];
	const TArray<FBangoEdStatement>& Statements = BangoNode->EntryRows[Entry].Statements;
	for (int32 Index = 0; Index < Statements.Num(); ++Index)
	{
		const FBangoEdStatement& Statement = Statements[Index];
		const bool bRunning = BangoNode->DebugStatementEntry == Entry && BangoNode->DebugStatementIndex == Index;
		const FLinearColor Color = !Statement.ErrorMessage.IsEmpty() ? BangoGraphNodeStyle::ErrorColor : bRunning ? FLinearColor(1.0f, 0.72f, 0.1f) : FLinearColor::White;
		Box->AddSlot()
			.AutoHeight()
			.HAlign(HAlign_Right)
			.Padding(0.0f, 2.0f, 0.0f, 0.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Statement.bDisabled ? FString(TEXT("/* ")) + Statement.Text + TEXT(" */") : Statement.Text))
					.Font(FCoreStyle::GetDefaultFontStyle("Mono", 8))
					.ColorAndOpacity(FSlateColor(Color.CopyWithNewOpacity(Statement.bDisabled ? 0.45f : 1.0f)))
					.ToolTipText(FText::FromString(!Statement.ErrorMessage.IsEmpty() ? Statement.ErrorMessage : Statement.Comment))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(4.0f, 0.0f, 0.0f, 0.0f)
				[
					TakeStatementPinWidget(Entry, Index)
				]
			];
	}
	return Box;
}

TSharedRef<SWidget> SBangoGraphNode::MakeCaseValueBox(int32 Case, const FBangoConditionView* View)
{
	using namespace BangoGraphNodeStyle;
	// With a view, the part of the condition it shows (and, as it's committed, how it's written back).
	const FString Values = View ? View->Shown : BangoNode->CaseValues.IsValidIndex(Case) ? BangoNode->CaseValues[Case] : FString();
	if (View && View->Write)
	{
		CaseViewWriters.Add(Case, View->Write);
	}
	else
	{
		CaseViewWriters.Remove(Case);
	}
	const bool bEmpty = Values.IsEmpty();
	const bool bHasError = BangoNode->ErrorCase == Case;
	const bool bEntry = BangoNode->IsEntries();
	const bool bEntryDisabled = bEntry && BangoNode->EntryDisabled.IsValidIndex(Case) && BangoNode->EntryDisabled[Case];
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Mono", 8);

	TSharedRef<SEditableText> Edit = SNew(SEditableText)
		.Text(FText::FromString(Values))
		.Font(Font)
		.SelectAllTextWhenFocused(true)
		.RevertTextOnEscape(true)
		.OnTextCommitted(this, &SBangoGraphNode::OnCaseCommitted, Case)
		.OnKeyDownHandler(this, &SBangoGraphNode::OnCaseKeyDown, Case);
	CaseEditBoxes[Case] = Edit;

	const FText Tip = bHasError ? FText::FromString(BangoNode->ErrorMsg)
		: bEntry ? FText::Format(LOCTEXT("EntryConditionTip", "{0}This entry's condition: worked out when the block opens. The command chooses which entries run, and may check them again.\nEmpty: the entry always passes (entry:).\nRight-click the pin to remove, move or disable the entry."),
			bEntryDisabled ? LOCTEXT("EntryDisabledTipPrefix", "Disabled: this entry is left out.\n\n") : FText::GetEmpty())
		: LOCTEXT("CaseValuesTip", "This case's values: the switch runs this output when its value equals one of them.\nAn int like 3, a string like \"north\" or a Bango ID like @guard; separate several with commas, like 1, 2.\nRight-click the pin to remove the case.");
	TSharedRef<SBorder> Box = SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(bHasError ? "WhiteBrush" : "NoBorder"))
		.BorderBackgroundColor(FSlateColor(BangoGraphNodeStyle::ErrorColor))
		.Padding(bHasError ? FMargin(1.0f) : FMargin(0.0f))
		.ToolTipText(Tip)
		.ColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, bEntryDisabled ? 0.45f : 1.0f))
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("NoBorder"))
			.Padding(FMargin(4.0f, 0.0f, 3.0f, 0.0f))
			[
				SNew(SBox)
				.MinDesiredWidth(28.0f)
				.MaxDesiredWidth(MaxValueWidth * 0.6f)
				.VAlign(VAlign_Center)
				[
					SNew(SWidgetSwitcher)
					.WidgetIndex_Lambda([this, Case]() { return EditingCase == Case ? 1 : 0; })
					+ SWidgetSwitcher::Slot()
					[
						SNew(STextBlock)
						.Text(bEmpty ? (View && View->HintText.IsSet() ? View->HintText.GetValue() // the decorator's hint (empty: none)
							: bEntry ? LOCTEXT("EntryAlways", "Always") : LOCTEXT("CaseValueMissing", "value")) : FText::FromString(Values))
						.Font(bEmpty ? FCoreStyle::GetDefaultFontStyle("Italic", 8) : Font)
						.ColorAndOpacity(bEmpty ? FSlateColor(EmptyColor) : FSlateColor::UseForeground())
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]
					+ SWidgetSwitcher::Slot()
					[
						Edit
					]
				]
			]
		];
	Box->SetCursor(EMouseCursor::TextEditBeam);
	Box->SetOnMouseButtonDown(FPointerEventHandler::CreateLambda([this, Case](const FGeometry&, const FPointerEvent& MouseEvent)
	{
		if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
		{
			return FReply::Unhandled();
		}
		BeginEditingCase(Case);
		return FReply::Handled();
	}));
	return Box;
}

void SBangoGraphNode::BeginEditingCase(int32 Case)
{
	if (!CaseEditBoxes.IsValidIndex(Case) || !CaseEditBoxes[Case].IsValid())
	{
		return;
	}
	EditingCase = Case;
	TWeakPtr<SEditableText> WeakBox = CaseEditBoxes[Case];
	// As with fields: the box shows on the next frame, so it gets keyboard focus then.
	RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateLambda([WeakBox](double, float)
	{
		if (TSharedPtr<SEditableText> Box = WeakBox.Pin())
		{
			FSlateApplication::Get().SetKeyboardFocus(Box, EFocusCause::SetDirectly);
		}
		return EActiveTimerReturnType::Stop;
	}));
}

void SBangoGraphNode::OnCaseCommitted(const FText& NewText, ETextCommit::Type CommitType, int32 Case)
{
	if (EditingCase != Case)
	{
		return; // not being edited
	}
	EditingCase = INDEX_NONE;
	if (CommitType == ETextCommit::OnCleared || !BangoNode)
	{
		PendingCaseEdit = INDEX_NONE;
		return; // Escape: keep the old values
	}
	FString Error;
	const TFunction<FString(const FString&)>* Writer = CaseViewWriters.Find(Case);
	const FString Typed = NewText.ToString();
	if (!BangoNode->SetCaseValues(Case, Writer && *Writer ? (*Writer)(Typed) : Typed, Error))
	{
		PendingCaseEdit = INDEX_NONE;
		FNotificationInfo Info(FText::FromString(Error));
		Info.ExpireDuration = 6.0f;
		Info.bUseSuccessFailIcons = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(SNotificationItem::CS_Fail);
		}
	}
	RefreshSoon();
}

FReply SBangoGraphNode::OnCaseKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent, int32 Case)
{
	const FKey Key = KeyEvent.GetKey();
	if ((Key != EKeys::Enter && Key != EKeys::Tab) || KeyEvent.IsControlDown() || KeyEvent.IsAltDown() || KeyEvent.IsCommandDown()
		|| EditingCase != Case || !CaseEditBoxes.IsValidIndex(Case) || !CaseEditBoxes[Case].IsValid())
	{
		return FReply::Unhandled();
	}
	// (A default's row has no box to type in.)
	const int32 Num = BangoNode && BangoNode->HasDefaultEntry() ? FMath::Max(CaseEditBoxes.Num() - 1, 1) : CaseEditBoxes.Num();
	int32 Next = Case + (KeyEvent.IsShiftDown() ? -1 : 1);
	if (Next < 0 || Next >= Num)
	{
		Next = Key == EKeys::Tab ? ((Next % Num) + Num) % Num : INDEX_NONE;
	}
	PendingCaseEdit = Next == Case ? INDEX_NONE : Next;
	OnCaseCommitted(CaseEditBoxes[Case]->GetText(), ETextCommit::OnEnter, Case); // and the node rebuilds on the next frame
	return FReply::Handled();
}

void SBangoGraphNode::PrepareDecorator()
{
	// A decorator (another module's, for its commands) is asked again each time the node is drawn again.
	Decorator = BangoNode ? BangoNode->GetNodeDecorator() : nullptr;
	DecoratorContext.Reset();
	if (!Decorator.IsValid())
	{
		return;
	}
	DecoratorContext = MakeShared<FBangoNodeDecoratorContext>(BangoNode->MakeDecoratorContext());
	const TWeakPtr<SBangoGraphNode> WeakThis = StaticCastSharedRef<SBangoGraphNode>(AsShared());
	// A field set from the decorator's widget draws the node again, as one typed in does.
	TFunction<bool(int32, const FString&, FString&)> SetOnNode = DecoratorContext->SetFieldValue;
	DecoratorContext->SetFieldValue = [WeakThis, SetOnNode](int32 FieldIndex, const FString& Value, FString& OutError)
	{
		const bool bSet = SetOnNode && SetOnNode(FieldIndex, Value, OutError);
		if (TSharedPtr<SBangoGraphNode> This = WeakThis.Pin())
		{
			This->RefreshSoon();
		}
		return bSet;
	};
	// So does its whole text replaced (a Say made a SayM): the node may be the new command's decorator's now.
	if (const TFunction<bool(const FString&, FString&)> SetTextOnNode = DecoratorContext->SetNodeText)
	{
		DecoratorContext->SetNodeText = [WeakThis, SetTextOnNode](const FString& NewText, FString& OutError)
		{
			const bool bSet = SetTextOnNode(NewText, OutError);
			if (TSharedPtr<SBangoGraphNode> This = WeakThis.Pin())
			{
				This->RefreshSoon();
			}
			return bSet;
		};
	}
	// What works only while the areas are made (bMakingAreas).
	DecoratorContext->MakeDefaultFieldsArea = [WeakThis]() -> TSharedRef<SWidget>
	{
		const TSharedPtr<SBangoGraphNode> This = WeakThis.Pin();
		return This.IsValid() && This->bMakingAreas ? This->MakeFieldsArea() : SNullWidget::NullWidget;
	};
	DecoratorContext->MakePinWidget = [WeakThis](FName Name) -> TSharedRef<SWidget>
	{
		const TSharedPtr<SBangoGraphNode> This = WeakThis.Pin();
		return This.IsValid() ? This->MakePinSlot(Name) : SNullWidget::NullWidget;
	};
	DecoratorContext->MakeEntryConditionWidget = [WeakThis](int32 Entry) -> TSharedRef<SWidget>
	{
		const TSharedPtr<SBangoGraphNode> This = WeakThis.Pin();
		if (!This.IsValid() || !This->bMakingAreas || !This->BangoNode || !This->CaseEditBoxes.IsValidIndex(Entry))
		{
			return SNullWidget::NullWidget;
		}
		return This->BangoNode->IsDefaultEntry(Entry) ? This->MakeDefaultCaseBox(/*bEntry*/ true) : This->MakeCaseValueBox(Entry);
	};
	DecoratorContext->MakeEntryGotoAnchor = [WeakThis](int32 Entry, const TSharedRef<SWidget>& Content) -> TSharedRef<SWidget>
	{
		const TSharedPtr<SBangoGraphNode> This = WeakThis.Pin();
		if (!This.IsValid() || !This->BangoNode)
		{
			return Content;
		}
		return SNew(SBangoEntryGotoAnchor, This->BangoNode, Entry)[ Content ];
	};
	DecoratorContext->MakeEntryJumpTag = [WeakThis](int32 Entry) -> TSharedRef<SWidget>
	{
		const TSharedPtr<SBangoGraphNode> This = WeakThis.Pin();
		if (!This.IsValid() || !This->BangoNode)
		{
			return SNullWidget::NullWidget;
		}
		const TWeakObjectPtr<UBangoEdGraphNode> WeakNode = This->BangoNode;
		const auto GetGoto = [WeakNode, Entry]() -> FString
		{
			const UBangoEdGraphNode* EdNode = WeakNode.Get();
			return EdNode && EdNode->EntryGotos.IsValidIndex(Entry) ? EdNode->EntryGotos[Entry].TrimStartAndEnd() : FString();
		};
		TSharedPtr<SBangoJumpTag> Tag;
		SAssignNew(Tag, SBangoJumpTag)
			.HideWhenEmpty_Lambda([WeakNode]()
			{
				const UBangoEdGraphNode* Zoomed = WeakNode.Get();
				return Zoomed && Zoomed->bZoomedOut;
			})
			.Label_Lambda(GetGoto)
			.LabelExists_Lambda([WeakNode, GetGoto]()
			{
				const UBangoEdGraphNode* EdNode = WeakNode.Get();
				return !EdNode || EdNode->GraphHasLabel(GetGoto());
			})
			.OnSetLabel([WeakNode, Entry](const FString& NewLabel, FString& OutError)
			{
				UBangoEdGraphNode* EdNode = WeakNode.Get();
				if (!EdNode)
				{
					OutError = TEXT("The node is gone.");
					return false;
				}
				return EdNode->SetEntryGoto(Entry, NewLabel, OutError);
			})
			.OnDrawn([WeakNode, Entry](const FVector2f& LineStart, const FSlateRect& Bounds)
			{
				UBangoEdGraphNode* EdNode = WeakNode.Get();
				if (EdNode && Entry >= 0)
				{
					if (EdNode->EntryGotoAnchors.Num() <= Entry)
					{
						EdNode->EntryGotoAnchors.SetNum(Entry + 1);
					}
					EdNode->EntryGotoAnchors[Entry].Point = LineStart;
					EdNode->EntryGotoAnchors[Entry].Frame = GFrameCounter;
					EdNode->EntryGotoAnchors[Entry].Rect = Bounds;
					EdNode->EntryGotoAnchors[Entry].RectFrame = GFrameCounter;
				}
			})
			.EmptyToolTip(LOCTEXT("EntryJumpTagEmptyTip", "Where the script goes after this entry: type a label's name (the block closes, then it goes there). Empty: the command decides what's next."));
		return Tag.ToSharedRef();
	};
	DecoratorContext->MakeEntryFlagToggle = [WeakThis](int32 Entry, const FString& FlagName) -> TSharedRef<SWidget>
	{
		const TSharedPtr<SBangoGraphNode> This = WeakThis.Pin();
		if (!This.IsValid() || !This->BangoNode)
		{
			return SNullWidget::NullWidget;
		}
		const TWeakObjectPtr<UBangoEdGraphNode> WeakNode = This->BangoNode;
		// `once`, `fallback` and `tailOnly` are bits; any other name is a flag the command declares (or, set anyway, one it doesn't).
		const uint8 Bit = FlagName == TEXT("once") ? Bango::GraphEntryOnce : FlagName == TEXT("fallback") ? Bango::GraphEntryFallback
			: FlagName == TEXT("tailOnly") ? Bango::GraphEntryTailOnly : uint8(0);
		const FBangoEntryFlagInfo* FlagInfo = Bit != 0 ? nullptr
			: This->BangoNode->GetEntryFlagInfos().FindByPredicate([&FlagName](const FBangoEntryFlagInfo& Each) { return Each.Name == FlagName; });
		const auto IsSet = [WeakNode, Entry, Bit, FlagName]()
		{
			const UBangoEdGraphNode* EdNode = WeakNode.Get();
			if (!EdNode)
			{
				return false;
			}
			return Bit != 0 ? EdNode->EntryFlags.IsValidIndex(Entry) && (EdNode->EntryFlags[Entry] & Bit) != 0 : EdNode->HasEntryCustomFlag(Entry, FlagName);
		};
		const bool bDeclared = Bit != 0 || FlagInfo != nullptr;
		FText FlagToolTip;
		if (Bit == Bango::GraphEntryOnce)
		{
			FlagToolTip = LOCTEXT("EntryOnceTip", "Once: this entry is offered only until it's used, for each actor (kept with the game's save).");
		}
		else if (Bit == Bango::GraphEntryFallback)
		{
			FlagToolTip = LOCTEXT("EntryFallbackTip", "Fallback: offered only when no other entry is (last, in a slot of its own).");
		}
		else if (Bit == Bango::GraphEntryTailOnly)
		{
			FlagToolTip = LOCTEXT("EntryTailOnlyTip", "Tail only: offered only when an entry above it is, or has run (not the first entry, and not a fallback).");
		}
		else if (FlagInfo)
		{
			FlagToolTip = FlagInfo->ToolTip.IsEmpty() ? FText::FromString(FString::Printf(TEXT("<%s>"), *FlagName)) : FlagInfo->ToolTip;
		}
		else
		{
			FlagToolTip = FText::Format(LOCTEXT("EntryUndeclaredFlagTip", "<{0}> isn't a flag of this command's entries: click to take it off."), FText::FromString(FlagName));
		}
		return SNew(SBangoFlagToggle)
			// Zoomed out (Medium detail and further), only for editing: hidden, its space kept.
			.Visibility_Lambda([WeakNode]()
			{
				const UBangoEdGraphNode* Zoomed = WeakNode.Get();
				return Zoomed && Zoomed->bZoomedOut ? EVisibility::Hidden : EVisibility::Visible;
			})
			.Icon(Bit != 0 ? Bango::GetEntryFlagIcon(Bit) : FlagInfo ? Bango::GetEntryFlagIcon(*FlagInfo) : nullptr)
			.Label(FlagInfo && !FlagInfo->Label.IsEmpty() ? FlagInfo->Label : FText::FromString(FlagName))
			.IsOn_Lambda(IsSet)
			.Warning_Lambda([WeakNode, IsSet, Bit, bDeclared, Entry]()
			{
				const UBangoEdGraphNode* EdNode = WeakNode.Get();
				if (!EdNode || !IsSet())
				{
					return false;
				}
				if (!bDeclared)
				{
					return true;
				}
				FString OrderError;
				if (Bit == Bango::GraphEntryTailOnly)
				{
					return !UBangoEdGraphNode::CheckEntryTailOnly(EdNode->EntryFlags, EdNode->EntryDisabled, Entry, OrderError);
				}
				return Bit == Bango::GraphEntryFallback && !UBangoEdGraphNode::CheckEntryOrder(EdNode->EntrySlots, EdNode->EntryFlags, OrderError);
			})
			.ToolTipText(FlagToolTip)
			.OnToggled_Lambda([WeakNode, Entry, Bit, FlagName](bool bNowOn)
			{
				UBangoEdGraphNode* EdNode = WeakNode.Get();
				if (!EdNode)
				{
					return;
				}
				FString FlagError;
				const bool bSet = Bit != 0 ? EdNode->SetEntryFlag(Entry, Bit, bNowOn, FlagError) : EdNode->SetEntryCustomFlag(Entry, FlagName, bNowOn, FlagError);
				if (!bSet)
				{
					FNotificationInfo Note(FText::FromString(FlagError));
					Note.ExpireDuration = 6.0f;
					Note.bUseSuccessFailIcons = true;
					if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Note))
					{
						Item->SetCompletionState(SNotificationItem::CS_Fail);
					}
				}
			});
	};
	DecoratorContext->MakeEntryConditionWidgetWithView = [WeakThis](int32 Entry, const FBangoConditionView& View) -> TSharedRef<SWidget>
	{
		const TSharedPtr<SBangoGraphNode> This = WeakThis.Pin();
		if (!This.IsValid() || !This->bMakingAreas || !This->BangoNode || !This->CaseEditBoxes.IsValidIndex(Entry))
		{
			return SNullWidget::NullWidget;
		}
		return This->BangoNode->IsDefaultEntry(Entry) ? This->MakeDefaultCaseBox(/*bEntry*/ true) : This->MakeCaseValueBox(Entry, &View);
	};
	// A new entry's condition box opens for typing once the node has rebuilt, as from the Add pin button.
	if (DecoratorContext->AddEntry)
	{
		DecoratorContext->AddEntry = [WeakThis]()
		{
			const TSharedPtr<SBangoGraphNode> This = WeakThis.Pin();
			if (This.IsValid())
			{
				This->OnAddPin();
			}
		};
	}
	if (const TFunction<void()> AddDefault = DecoratorContext->AddDefaultEntry)
	{
		DecoratorContext->AddDefaultEntry = [WeakThis, AddDefault]()
		{
			AddDefault();
			if (const TSharedPtr<SBangoGraphNode> This = WeakThis.Pin())
			{
				This->RefreshSoon();
			}
		};
	}
}

TSharedRef<SWidget> SBangoGraphNode::MakeFieldsAndExtras()
{
	EditBoxes.Reset();
	EditingField = INDEX_NONE;
	if (Decorator.IsValid())
	{
		if (const TSharedPtr<SWidget> Area = Decorator->MakeFieldsArea(*DecoratorContext))
		{
			return Area.ToSharedRef();
		}
	}
	return MakeFieldsArea();
}

TSharedRef<SWidget> SBangoGraphNode::MakeFieldsArea()
{
	EditBoxes.Reset();
	EditingField = INDEX_NONE;
	if (Decorator.IsValid() && BangoNode)
	{
		// A decorated node whose fields are all left out (or that has none) draws its own content: no room is kept
		// for fields it doesn't show, not even the gap that keeps the first field in line with the pins.
		bool bAnyShown = false;
		for (int32 FieldIndex = 0; FieldIndex < BangoNode->Layout.Fields.Num() && !bAnyShown; ++FieldIndex)
		{
			bAnyShown = !Decorator->HidesField(*DecoratorContext, FieldIndex);
		}
		if (!bAnyShown)
		{
			return SNullWidget::NullWidget;
		}
	}
	if (!BangoNode || BangoNode->Layout.Fields.Num() == 0)
	{
		return SNew(SSpacer).Size(29);
	}
	EditBoxes.SetNum(BangoNode->Layout.Fields.Num());
	CompletionAnchors.Reset();
	CompletionAnchors.SetNum(BangoNode->Layout.Fields.Num());
	CloseCompletion();

	// Like the details panel, with each row's type icon first: icons, then names, then values filling the rest.
	// The icon column is left out when no row has an icon (like a For node's Init, Condition and Step).
	bool bAnyIcon = false;
	for (const FBangoNodeField& Field : BangoNode->Layout.Fields)
	{
		FLinearColor Tint;
		bAnyIcon |= FBangoEditorStyle::GetFieldIcon(Field, Tint) != nullptr;
	}
	const int32 LabelColumn = bAnyIcon ? 1 : 0;
	const int32 ValueColumn = LabelColumn + 1;

	TSharedRef<SGridPanel> Grid = SNew(SGridPanel).FillColumn(ValueColumn, 1.0f);
	// Rows and fields differ once a text field is expanded (its Key / Namespace / Notes rows follow it).
	int32 Row = 0;
	// The widest heading: the grid is kept at least this wide, since headings don't ask the grid for width.
	float HeadingWidth = 0.0f;
	for (int32 FieldIndex = 0; FieldIndex < BangoNode->Layout.Fields.Num(); ++FieldIndex, ++Row)
	{
		const FBangoNodeField& Field = BangoNode->Layout.Fields[FieldIndex];
		if (Decorator.IsValid() && Decorator->HidesField(*DecoratorContext, FieldIndex))
		{
			--Row; // left out: the next field takes this row
			continue;
		}
		if (!Field.SectionHeader.IsEmpty())
		{
			// A heading row across all the columns, with a little space above it unless it's the first row.
			// The grid shares a spanning cell's width out among the columns it spans, which would widen the icon
			// and name columns; so the heading asks for no width here, and the grid's box below makes room for it.
			const FSlateFontInfo HeadingFont = FCoreStyle::GetDefaultFontStyle("Bold", 9);
			if (FSlateApplication::IsInitialized())
			{
				const auto HeadingSize = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Field.SectionHeader, HeadingFont);
				HeadingWidth = FMath::Max(HeadingWidth, (float)HeadingSize.X);
			}
			Grid->AddSlot(0, Row)
				.ColumnSpan(ValueColumn + 1)
				.VAlign(VAlign_Fill)
				.Padding(0.0f, Row > 0 ? 12.0f : 0.0f, 0.0f, 2.0f)
				[
					SNew(SBox)
					.MaxDesiredWidth(0.0f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Field.SectionHeader))
						.Font(HeadingFont)
					]
				];
			++Row;
		}
		if (bAnyIcon)
		{
			Grid->AddSlot(0, Row)
				.VAlign(VAlign_Fill)
				.Padding(0.0f, 1.0f, 5.0f, 1.0f)
				[
					MakeFieldIcon(Field)
				];
		}
		if (Field.bHideLabel)
		{
			// No label: the value takes the label's column too.
			Grid->AddSlot(LabelColumn, Row)
				.ColumnSpan(ValueColumn - LabelColumn + 1)
				.VAlign(VAlign_Fill)
				.Padding(0.0f, 1.0f)
				[
					MakeFieldValue(FieldIndex)
				];
		}
		else
		{
			Grid->AddSlot(LabelColumn, Row)
				.VAlign(VAlign_Fill)
				.Padding(0.0f, 1.0f, 8.0f, 1.0f)
				[
					MakeFieldLabel(Field)
				];
			TSharedRef<SWidget> Value = MakeFieldValue(FieldIndex);
			if (!Field.ValueSuffix.IsEmpty() || !Field.ValueSuffixItalic.IsEmpty())
			{
				// Text after the value that isn't part of it, like a Spawn's "= New Handle".
				Value = SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					[
						Value
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(6.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Field.ValueSuffix))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						.ColorAndOpacity(FSlateColor(BangoGraphNodeStyle::LabelColor))
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Field.ValueSuffixItalic))
						.Font(FCoreStyle::GetDefaultFontStyle("Italic", 9))
						.ColorAndOpacity(FSlateColor(BangoGraphNodeStyle::LabelColor))
					];
			}
			Grid->AddSlot(ValueColumn, Row)
				.VAlign(VAlign_Fill)
				.Padding(0.0f, 1.0f)
				[
					Value
				];
		}
		if (BangoNode->ExpandedTextFields.Contains(FieldIndex))
		{
			Row = AddTextPartRows(Grid, Row + 1, LabelColumn, ValueColumn, FieldIndex) - 1;
		}
	}

	// A switch's Var row starts where its first case row does (that row is PinGridOffset below the top, like the
	// first pin), so the Var box and the first case box line up.
	using namespace BangoGraphNodeStyle;
	const float TopGap = BangoNode->IsSwitch() ? PinGridOffset - 2.0f - ValueRowGap : FieldsTopGap;
	return SNew(SBox)
		.MinDesiredWidth(HeadingWidth)
		.Padding(2.0f, TopGap, 2.0f, 2.0f)
		[
			Grid
		];
}

TSharedRef<SWidget> SBangoGraphNode::MakeFieldLabel(const FBangoNodeField& Field) const
{
	// The grid's slots fill their row; the name sits in the middle of it.
	return SNew(SBox)
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Field.Label))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(FSlateColor(BangoGraphNodeStyle::LabelColor))
		];
}

TSharedRef<SWidget> SBangoGraphNode::MakeFieldIcon(const FBangoNodeField& Field) const
{
	using namespace BangoGraphNodeStyle;
	FLinearColor IconTint;
	const FSlateBrush* TypeIcon = FBangoEditorStyle::GetFieldIcon(Field, IconTint);
	// A variable field's tooltip says so, with its type if known: "variable (int)".
	const FString IconTip = Field.bVariable
		? (Field.VariableType.IsEmpty() ? FString(TEXT("variable")) : FString::Printf(TEXT("variable (%s)"), *Field.VariableType))
		: Field.TypeHint;
	// Always the same width, so the names line up when some rows have no icon.
	// The grid's slot fills its cell, which can be wider than the icon (a heading spanning the columns can widen the
	// icon column) as well as taller, so the icon keeps exactly its own size here: at the left, in line with the
	// headings, and centred top to bottom.
	return SNew(SBox)
		.WidthOverride(IconSize)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Center)
		.ToolTipText(FText::FromString(IconTip))
		[
			SNew(SBox)
			.WidthOverride(IconSize)
			.HeightOverride(IconSize)
			[
				TypeIcon
					? StaticCastSharedRef<SWidget>(SNew(SImage).Image(TypeIcon).ColorAndOpacity(FSlateColor(IconTint)))
					: SNullWidget::NullWidget
			]
		];
}

/**
 * The height of one line of a value, in whichever of the value fonts is tallest. Code shows in the fixed-width font
 * and text in the regular one, and their lines aren't the same height, so without this a row's height (and the gap
 * above it) depends on what's in it.
 */
static float GetValueLineHeight()
{
	if (!FSlateApplication::IsInitialized())
	{
		return 0.0f;
	}
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	return (float)FMath::Max3(
		(int32)Measure->GetMaxCharacterHeight(FCoreStyle::GetDefaultFontStyle("Regular", 9)),
		(int32)Measure->GetMaxCharacterHeight(FCoreStyle::GetDefaultFontStyle("Italic", 9)),
		(int32)Measure->GetMaxCharacterHeight(FCoreStyle::GetDefaultFontStyle("Mono", 9)));
}

TSharedRef<SWidget> SBangoGraphNode::MakeFieldValue(int32 FieldIndex)
{
	using namespace BangoGraphNodeStyle;
	const FBangoNodeField& Field = BangoNode->Layout.Fields[FieldIndex];

	if (!Field.bHasValue)
	{
		// A row that only shows information (like a function parameter): its icon and name say it all.
		return SNullWidget::NullWidget;
	}
	if (Decorator.IsValid())
	{
		// Another module's widget for this value (its edits come back through DecoratorContext->SetFieldValue).
		if (const TSharedPtr<SWidget> Custom = Decorator->MakeFieldValueWidget(*DecoratorContext, FieldIndex))
		{
			return Custom.ToSharedRef();
		}
	}

	const bool bEditable = Bango::CanEditField(BangoNode->Layout, FieldIndex);
	// A string field shows (and is typed as) plain text, without quotes or escapes; see Bango::IsTextField.
	const bool bTextField = Bango::IsTextField(Field);
	const FString DisplayString = Bango::GetFieldDisplayText(Field);
	FString LiteralValue;
	FBangoTextLiteral TextLiteral;
	const bool bLocalized = Bango::IsLocalizedTextField(Field);
	const bool bLiteralText = bTextField && Field.bPresent && (bLocalized
		? Bango::ParseTextLiteral(Field.Text, TextLiteral)
		: Bango::TryGetStringLiteral(Field.Text, LiteralValue));
	if (bLocalized && bLiteralText)
	{
		LiteralValue = TextLiteral.Source;
	}
	const bool bEmptyText = bLiteralText && LiteralValue.IsEmpty();
	const bool bEmpty = !Field.bPresent || bEmptyText;
	// One line: line breaks and tabs in a text show as \n and \t (as they're typed).
	const FString OneLine = DisplayString.Replace(TEXT("\n"), TEXT("\\n"), ESearchCase::CaseSensitive).Replace(TEXT("\t"), TEXT("\\t"), ESearchCase::CaseSensitive);
	FText ValueText = FText::FromString(OneLine);
	if (bEmptyText)
	{
		ValueText = LOCTEXT("EmptyText", "empty text");
	}
	else if (!Field.bPresent)
	{
		ValueText = Field.bLocked ? LOCTEXT("Locked", "fill in the values above first")
			: Field.bReadOnly ? LOCTEXT("Required", "required") // a script parameter without a default
			: Field.bOptional ? LOCTEXT("NotSet", "not set") : LOCTEXT("Missing", "missing");
	}
	// Text reads like text; code (and an expression in a text field) in a fixed-width font.
	const FSlateFontInfo ValueFont = bLiteralText || (bTextField && !Field.bPresent)
		? FCoreStyle::GetDefaultFontStyle("Regular", 9)
		: FCoreStyle::GetDefaultFontStyle("Mono", 9);

	// What's shown when not editing: the value on one line, cut off with "..." if it's too long.
	TSharedRef<SWidget> Display = SNew(STextBlock)
		.Text(ValueText)
		.Font(bEmpty ? FCoreStyle::GetDefaultFontStyle("Italic", 9) : ValueFont)
		.ColorAndOpacity(bEmpty ? FSlateColor(EmptyColor) : FSlateColor::UseForeground())
		.OverflowPolicy(ETextOverflowPolicy::Ellipsis);

	// A field with a compile error gets a red outline, with the error as its tooltip; a field with a warning
	// gets a yellow one. The error wins if a field has both.
	const bool bHasError = BangoNode->ErrorField == FieldIndex;
	const Bango::FBangoFieldWarning* Warning = bHasError ? nullptr : BangoNode->FindFieldWarning(FieldIndex);
	const bool bOutlined = bHasError || Warning;
	const FText TextFieldTip = bLocalized
		? LOCTEXT("LocTextFieldTip", "Localized text: type it without quotes; quotes inside it are fine. \\n is a line break.\nThe arrow shows its Key, Namespace and Notes for translators.\nStart with = to use a variable or expression instead, like =ToText(_name).")
		: LOCTEXT("TextFieldTip", "Type the text without quotes; quotes inside it are fine. \\n is a line break.\nStart with = to use a variable or expression instead, like =_name.");
	// Otherwise the tooltip shows the parameter's description if it has one (like Sleep's "Seconds"), or else the
	// whole value (which may be cut off); text fields add how to type a text.
	FString ValueTip = !Field.Description.IsEmpty() ? Field.Description
		: Field.bPresent && !bEmptyText ? DisplayString : FString();
	if (bTextField && bEditable)
	{
		ValueTip += (ValueTip.IsEmpty() ? FString() : FString(TEXT("\n\n"))) + TextFieldTip.ToString();
	}
	if (Field.bReadOnly)
	{
		ValueTip += (ValueTip.IsEmpty() ? FString() : FString(TEXT("\n\n"))) + LOCTEXT("ReadOnlyDefaultTip", "Edit parameters and their defaults in the SCRIPT INPUTS panel.").ToString();
	}
	const FText OutlineTip = bHasError ? FText::FromString(BangoNode->ErrorMsg)
		: Warning ? FText::FromString(Warning->Message)
		: FText::FromString(ValueTip);
	TSharedRef<SBorder> DisplayBox = SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(bOutlined ? "WhiteBrush" : "NoBorder"))
		.BorderBackgroundColor(FSlateColor(bHasError ? BangoGraphNodeStyle::ErrorColor : WarningColor))
		.Padding(bOutlined ? FMargin(1.0f) : FMargin(0.0f))
		.ToolTipText(OutlineTip)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
			.Padding(FMargin(4.0f, 1.0f, 3.0f, 1.0f))
			[
				// Every value line is the same height, whatever its font.
				SNew(SBox)
				.MinDesiredHeight(GetValueLineHeight())
				.VAlign(VAlign_Center)
				[
					Display
				]
			]
		];

	// A switch's Var box is as tall as its case boxes, beside it.
	const TSharedRef<SWidget> ShownBox = BangoNode->IsSwitch()
		? StaticCastSharedRef<SWidget>(SNew(SBox).HeightOverride(CaseRowHeight)[ DisplayBox ])
		: StaticCastSharedRef<SWidget>(DisplayBox);
	TSharedRef<SWidget> Content = ShownBox;
	if (bEditable)
	{
		DisplayBox->SetOnMouseButtonDown(FPointerEventHandler::CreateSP(this, &SBangoGraphNode::OnValueClicked, FieldIndex));
		DisplayBox->SetCursor(EMouseCursor::TextEditBeam);

		TSharedRef<SEditableTextBox> EditBox = SNew(SEditableTextBox)
			.Text(FText::FromString(Bango::GetFieldEditText(Field)))
			.Font(ValueFont)
			.SelectAllTextWhenFocused(true)
			.RevertTextOnEscape(true)
			.OnTextCommitted(this, &SBangoGraphNode::OnValueCommitted, FieldIndex)
			// Autocomplete: typing may open the list; moving the cursor off the word closes it.
			.OnTextChanged_Lambda([this, FieldIndex](const FText&)
			{
				if (!bCompletionAccepting)
				{
					QueueCompletionUpdate(FieldIndex, true);
				}
			})
			.OnCursorMovedWithSelection_Lambda([this, FieldIndex](const FTextLocation& Location, const FTextSelection&)
			{
				CompletionCursor = Location.GetOffset();
				if (IsCompletionOpen() && !bCompletionAccepting)
				{
					QueueCompletionUpdate(FieldIndex, false);
				}
			})
			.OnKeyDownHandler(this, &SBangoGraphNode::OnEditBoxKeyDown, FieldIndex);
		EditBoxes[FieldIndex] = EditBox;

		TSharedRef<SMenuAnchor> Anchor = SNew(SMenuAnchor)
			.Placement(MenuPlacement_BelowAnchor)
			.Method(EPopupMethod::UseCurrentWindow) // drawn in this window, so clicking an entry doesn't move focus off the box
			[
				EditBox
			];
		CompletionAnchors[FieldIndex] = Anchor;

		Content = SNew(SWidgetSwitcher)
			.WidgetIndex_Lambda([this, FieldIndex]() { return EditingField == FieldIndex ? 1 : 0; })
			+ SWidgetSwitcher::Slot()
			[
				ShownBox
			]
			+ SWidgetSwitcher::Slot()
			[
				Anchor
			];
	}

	// A localized text literal gets an arrow for its Key / Namespace / Notes rows.
	if (bLocalized && bLiteralText && bEditable)
	{
		const bool bExpanded = BangoNode->ExpandedTextFields.Contains(FieldIndex);
		Content = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				Content
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(2.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SButton)
				.Cursor(EMouseCursor::Default)
				.ButtonStyle(FAppStyle::Get(), "NoBorder")
				.ContentPadding(FMargin(1.0f, 0.0f))
				.ToolTipText(bExpanded ? LOCTEXT("HideTextParts", "Hide the key, namespace and notes")
					: LOCTEXT("ShowTextParts", "Show the key, namespace and notes"))
				.OnClicked(this, &SBangoGraphNode::OnToggleTextExpanded, FieldIndex)
				[
					SNew(SImage)
					.Image(FAppStyle::GetBrush(bExpanded ? "Icons.ChevronDown" : "Icons.ChevronRight"))
					.ColorAndOpacity(FSlateColor::UseForeground())
					.DesiredSizeOverride(FVector2D(IconSize, IconSize))
				]
			];
	}

	// An entity's value (a command's target, an entity argument) gets an actor picker: it writes the @name of an
	// actor in the open level that has a named Bango ID.
	const bool bActorPicker = bEditable && !Field.bVariable && Field.TypeHint == TEXT("entity");
	if (bActorPicker)
	{
		Content = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				Content
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(2.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SBangoActorNamePicker)
				.OnActorNamePicked_Lambda([this, FieldIndex](const FString& Name)
				{
					// As if @name had been typed into the field's box and entered.
					EditingField = FieldIndex;
					OnValueCommitted(FText::FromString(FString(TEXT("@")) + Name), ETextCommit::OnEnter, FieldIndex);
				})
			];
	}

	return SNew(SBox)
		.MinDesiredWidth(MinValueWidth)
		.MaxDesiredWidth(MaxValueWidth + (bLocalized ? IconSize + 4.0f : 0.0f) + (bActorPicker ? 2.0f * IconSize + 8.0f : 0.0f))
		[
			Content
		];
}

int32 SBangoGraphNode::AddTextPartRows(const TSharedRef<SGridPanel>& Grid, int32 Row, int32 LabelColumn, int32 ValueColumn, int32 FieldIndex)
{
	using namespace BangoGraphNodeStyle;
	FBangoTextLiteral Literal;
	if (!BangoNode->Layout.Fields.IsValidIndex(FieldIndex) || !Bango::ParseTextLiteral(BangoNode->Layout.Fields[FieldIndex].Text, Literal))
	{
		return Row; // no longer a literal (like after typing =expression); nothing to show
	}

	// Translated: a TEXT (and the like) is gathered for translators; a TEXT_INV is shown as it is in every language.
	{
		const FText TranslatedTip = LOCTEXT("TranslatedTip", "Checked: translators translate this text (TEXT), and it has a key, a namespace and notes.\nUnchecked: it's shown as it is in every language (TEXT_INV), like a name or a debug message.");
		Grid->AddSlot(LabelColumn, Row)
			.VAlign(VAlign_Fill)
			.Padding(10.0f, 1.0f, 8.0f, 1.0f)
			[
				SNew(SBox)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("TranslatedLabel", "Translated"))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
					.ColorAndOpacity(FSlateColor(LabelColor))
					.ToolTipText(TranslatedTip)
				]
			];
		Grid->AddSlot(ValueColumn, Row)
			.VAlign(VAlign_Center)
			.Padding(0.0f, 1.0f)
			[
				SNew(SCheckBox)
				.Cursor(EMouseCursor::Default)
				.IsChecked(Literal.bInvariant ? ECheckBoxState::Unchecked : ECheckBoxState::Checked)
				.ToolTipText(TranslatedTip)
				.OnCheckStateChanged(this, &SBangoGraphNode::OnTextTranslatedChanged, FieldIndex)
			];
		++Row;
	}
	if (Literal.bInvariant)
	{
		return Row; // no key, namespace or notes
	}

	struct FPartRow
	{
		ETextPart Part;
		FText Label;
		FString Value;
		FText Hint;
		FText Tip;
	};
	const FPartRow Parts[] =
	{
		{ ETextPart::Key, LOCTEXT("KeyLabel", "Key"), Literal.Key, FText(),
			LOCTEXT("KeyTip", "Identifies this text for translators. Made up for you when the text is first typed; change it to something readable if you like.\nEach key can be used for only one text in its namespace.") },
		{ ETextPart::Namespace, LOCTEXT("NamespaceLabel", "Namespace"), Literal.bHasNamespace ? Literal.Namespace : FString(), LOCTEXT("NamespaceHint", "script's namespace"),
			LOCTEXT("NamespaceTip", "Leave empty to use the script's namespace (Namespace in the SCRIPT CONFIG panel). Fill in to use another one (TEXT_NS).") },
		{ ETextPart::Notes, LOCTEXT("NotesLabel", "Notes"), Literal.Notes, LOCTEXT("NotesHint", "none"),
			LOCTEXT("NotesTip", "Shown to translators with this text, like who's speaking or where it appears (TEXT).") },
	};
	for (const FPartRow& Part : Parts)
	{
		Grid->AddSlot(LabelColumn, Row)
			.VAlign(VAlign_Fill)
			.Padding(10.0f, 1.0f, 8.0f, 1.0f)
			[
				SNew(SBox)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(Part.Label)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
					.ColorAndOpacity(FSlateColor(LabelColor))
					.ToolTipText(Part.Tip)
				]
			];
		Grid->AddSlot(ValueColumn, Row)
			.VAlign(VAlign_Fill)
			.Padding(0.0f, 1.0f)
			[
				SNew(SBox)
				.MinDesiredWidth(MinValueWidth)
				.MaxDesiredWidth(MaxValueWidth)
				[
					SNew(SEditableTextBox)
					.Text(FText::FromString(Part.Value))
					.HintText(Part.Hint)
					.ToolTipText(Part.Tip)
					.Font(FCoreStyle::GetDefaultFontStyle(Part.Part == ETextPart::Key ? "Mono" : "Regular", 8))
					.SelectAllTextWhenFocused(true)
					.RevertTextOnEscape(true)
					.OnTextCommitted(this, &SBangoGraphNode::OnTextPartCommitted, FieldIndex, Part.Part)
				]
			];
		++Row;
	}
	return Row;
}

int32 SBangoGraphNode::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Bango_PaintNode); // the node and all its widgets
	FBangoGraphDrawTimer StatsTimer(FBangoGraphDrawStats::Get().NodeDrawSeconds);
	if (FBangoGraphDrawStats::IsOn())
	{
		++FBangoGraphDrawStats::Get().NodesDrawn;
		FBangoGraphDrawStats::Get().CachedNodesDrawn += IsRetained() ? 1 : 0;
	}
	const EBangoNodeDebugState DebugState = BangoNode ? BangoNode->DebugState : EBangoNodeDebugState::None;
	static const FSlateRoundedBoxBrush OutlineBrush(FLinearColor::Transparent, 10.0f, FLinearColor::White, 3.0f);
	if (ShownDetail == EDetail::Full && !IsRetained())
	{
		bFullDrawnSinceBuild = true; // (its pins, drawn now, note where they are)
	}
	else if (ShownDetail == EDetail::Block || (IsRetained() && GetCurrentLOD() <= EGraphRenderingLOD::LowestDetail))
	{
		// Zoomed all the way out the panel draws no selection glow: a selected block gets an orange rim, 3 px on screen.
		const TSharedPtr<SGraphPanel> SelectionPanel = GetOwnerPanel();
		if (SelectionPanel.IsValid() && GraphNode && SelectionPanel->SelectionManager.IsNodeSelected(GraphNode))
		{
			const float Rim = 3.0f / FMath::Max(AllottedGeometry.Scale, KINDA_SMALL_NUMBER);
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToInflatedPaintGeometry(FVector2D(Rim, Rim)),
				FAppStyle::GetBrush("WhiteBrush"), ESlateDrawEffect::None, FLinearColor(1.0f, 0.6f, 0.1f, 1.0f));
		}
	}

	// The trail: a node the script just ran gets a pale blue outline that fades out over a second.
	constexpr double PingSeconds = 1.0;
	const double SincePing = BangoNode && BangoNode->DebugPingTime > 0.0 ? FPlatformTime::Seconds() - BangoNode->DebugPingTime : PingSeconds;
	if (SincePing < PingSeconds)
	{
		const float Fade = 1.0f - (float)(SincePing / PingSeconds);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToInflatedPaintGeometry(FVector2D(5.0f, 5.0f)), &OutlineBrush,
			ESlateDrawEffect::None, FLinearColor(0.55f, 0.85f, 1.0f, 0.9f * Fade * Fade));
	}
	if (DebugState == EBangoNodeDebugState::None)
	{
		const int32 NodeLayer = SGraphNode::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
		return PaintTagPlaces(AllottedGeometry, OutDrawElements, NodeLayer);
	}

	// An outline a little outside the node: pulsing yellow where it is (like Blueprint's), a dim one along the calls on
	// the way there, red where it failed.
	FLinearColor Color;
	switch (DebugState)
	{
	case EBangoNodeDebugState::Paused:
	{
		const float Pulse = 0.5f + 0.5f * FMath::Sin((float)FPlatformTime::Seconds() * 5.0f);
		Color = FLinearColor(1.0f, 0.85f, 0.1f, 0.55f + 0.45f * Pulse);
		break;
	}
	case EBangoNodeDebugState::CallStack:
		Color = FLinearColor(1.0f, 0.85f, 0.1f, 0.4f);
		break;
	default:
		Color = FLinearColor(1.0f, 0.2f, 0.15f, 1.0f);
		break;
	}
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToInflatedPaintGeometry(FVector2D(5.0f, 5.0f)), &OutlineBrush, ESlateDrawEffect::None, Color);
	const int32 MaxLayer = SGraphNode::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
	return PaintTagPlaces(AllottedGeometry, OutDrawElements, MaxLayer);
}

int32 SBangoGraphNode::PaintTagPlaces(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements, int32 MaxLayer) const
{
	if (!BangoNode || IsRetained())
	{
		return MaxLayer; // (a cached image has its tags in it: nothing to note, no boxes to draw)
	}
	// Drawn in full: each jump tag and label badge with a label, drawn just now, is noted on the node (its box, in the
	// node's own units, from its top left). Zoomed out (a summary or a block), where its tags aren't drawn: a
	// see-through box in each one's place (v0.249), red for a label the graph hasn't got, as the tag is.
	static const FSlateRoundedBoxBrush TagBrush(FLinearColor::White, 4.0f);
	const bool bFull = ShownDetail == EDetail::Full;
	int32 TopLayer = MaxLayer;
	auto PlaceTag = [&](UBangoEdGraphNode::FEntryGotoAnchor& TagAnchor, const FString& TagLabel)
	{
		if (bFull)
		{
			if (TagAnchor.RectFrame == GFrameCounter)
			{
				TagAnchor.RectOffset = UE::Slate::CastToVector2f(AllottedGeometry.AbsoluteToLocal(UE::Slate::CastToVector2f(TagAnchor.Rect.GetTopLeft())));
				TagAnchor.RectSize = UE::Slate::CastToVector2f(AllottedGeometry.AbsoluteToLocal(UE::Slate::CastToVector2f(TagAnchor.Rect.GetBottomRight()))) - TagAnchor.RectOffset;
				TagAnchor.bHasRect = true;
			}
			return;
		}
		if (!TagAnchor.bHasRect || TagLabel.TrimStartAndEnd().IsEmpty())
		{
			return;
		}
		const FLinearColor Fill = BangoNode->GraphHasLabel(TagLabel)
			? GetDefault<UBangoEditorSettings>()->GotoLineColor.CopyWithNewOpacity(0.35f)
			: BangoGraphNodeStyle::ErrorColor.CopyWithNewOpacity(0.5f);
		FSlateDrawElement::MakeBox(OutDrawElements, MaxLayer + 1,
			AllottedGeometry.ToPaintGeometry(TagAnchor.RectSize, FSlateLayoutTransform(TagAnchor.RectOffset)),
			&TagBrush, ESlateDrawEffect::None, Fill);
		TopLayer = MaxLayer + 1;
	};
	PlaceTag(BangoNode->ThenGotoAnchor, BangoNode->ThenGoto);
	PlaceTag(BangoNode->InLabelAnchor, BangoNode->InLabel);
	for (int32 Entry = 0; Entry < BangoNode->EntryGotoAnchors.Num(); ++Entry)
	{
		PlaceTag(BangoNode->EntryGotoAnchors[Entry], BangoNode->EntryGotos.IsValidIndex(Entry) ? BangoNode->EntryGotos[Entry] : FString());
	}
	return TopLayer;
}

void SBangoGraphNode::MoveTo(const FVector2f& NewPosition, FNodeSet& NodeFilter, bool bMarkDirty)
{
	if (BangoNode && BangoNode->IsEntry())
	{
		return; // always node 0 at (0,0); the rest of the graph moves around it
	}
	// Joining and leaving sections by dragging (spec section 12, Sections): a drag's start, and, once let go, the
	// section it chose, put in the panel's move transaction.
	if (const TSharedPtr<SGraphPanel> DragPanel = BangoNode ? GetOwnerPanel() : TSharedPtr<SGraphPanel>())
	{
		FBangoSectionDrag::Get().OnNodeMoving(*DragPanel, BangoNode, bMarkDirty);
	}
	const int32 OldX = GraphNode ? GraphNode->NodePosX : 0;
	const int32 OldY = GraphNode ? GraphNode->NodePosY : 0;
	SGraphNode::MoveTo(NewPosition, NodeFilter, bMarkDirty);
	if (BangoNode)
	{
		BangoNode->bMovedByUser = true; // for the script editor: a moved node can turn on #USES_GRAPH_EDITOR
	}
	// A Section node moves its section's nodes with it (those not selected: the panel moves those itself), as a
	// comment box moves the nodes under it (spec section 12, Sections).
	const TSharedPtr<SGraphPanel> OwnerPanel = GetOwnerPanel();
	if (BangoNode && BangoNode->GetKind() == EBangoGraphNodeKind::Section && OwnerPanel.IsValid() && BangoNode->GetGraph()
		&& (BangoNode->NodePosX != OldX || BangoNode->NodePosY != OldY))
	{
		const int32 DeltaX = BangoNode->NodePosX - OldX;
		const int32 DeltaY = BangoNode->NodePosY - OldY;
		TSet<const UEdGraphNode*> GraphNodes;
		for (const UEdGraphNode* Each : BangoNode->GetGraph()->Nodes)
		{
			GraphNodes.Add(Each);
		}
		for (UEdGraphNode* Each : BangoNode->GetGraph()->Nodes)
		{
			UBangoEdGraphNode* Member = Cast<UBangoEdGraphNode>(Each);
			if (!Member || Member->GetSectionNode(&GraphNodes) != BangoNode || OwnerPanel->SelectionManager.IsNodeSelected(Member))
			{
				continue;
			}
			const TSharedPtr<SGraphNode> MemberWidget = OwnerPanel->GetNodeWidgetFromGuid(Member->NodeGuid);
			if (MemberWidget.IsValid())
			{
				const TSharedRef<SNodePanel::SNode> MemberRef = MemberWidget.ToSharedRef();
				if (NodeFilter.Contains(MemberRef))
				{
					continue;
				}
				NodeFilter.Add(MemberRef);
			}
			Member->Modify(bMarkDirty);
			Member->NodePosX += DeltaX;
			Member->NodePosY += DeltaY;
			Member->bMovedByUser = true;
		}
	}
	// Dragged by hand, alone (the button still down, the panel moving it): a call over an entry drawn in its row shows
	// where it would go in. Not while the panel puts nodes back or finishes a move (the button's up then).
	const TSharedPtr<SGraphPanel> Panel = GetOwnerPanel();
	const bool bCall = BangoNode && (BangoNode->GetKind() == EBangoGraphNodeKind::Call || (BangoNode->GetKind() == EBangoGraphNodeKind::BlockCall && !BangoNode->bEntries));
	if (bCall && Panel.IsValid() && Panel->HasMouseCapture() && FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton)
		&& Panel->SelectionManager.GetSelectedNodes().Num() == 1 && Panel->SelectionManager.IsNodeSelected(BangoNode))
	{
		SBangoEntryDragRow::UpdateNodeDrag(BangoNode, FVector2f(FSlateApplication::Get().GetCursorPos()));
	}
}

void SBangoGraphNode::EndUserInteraction() const
{
	SGraphNode::EndUserInteraction();
	UEdGraphNode* Target = nullptr;
	int32 Entry = INDEX_NONE;
	int32 Index = 0;
	bool bAllowed = false;
	FString Why;
	const bool bEntryDrop = SBangoEntryDragRow::TakeNodeDrop(BangoNode, Target, Entry, Index, bAllowed, Why);
	// Sections (spec section 12, Sections): the box it's let go on, if it didn't go into an entry's row.
	if (const TSharedPtr<SGraphPanel> DropPanel = BangoNode ? GetOwnerPanel() : TSharedPtr<SGraphPanel>())
	{
		FBangoSectionDrag::Get().OnDrop(*DropPanel, BangoNode, bEntryDrop && bAllowed);
	}
	if (!bEntryDrop)
	{
		return;
	}
	if (!bAllowed)
	{
		if (!Why.IsEmpty())
		{
			FNotificationInfo Info(FText::FromString(Why));
			Info.ExpireDuration = 6.0f;
			Info.bUseSuccessFailIcons = true;
			if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
			{
				Item->SetCompletionState(SNotificationItem::CS_Fail);
			}
		}
		return;
	}
	// The panel is still finishing the move (its transaction, putting the node where it was let go): the node goes
	// in on the next tick, as an undoable change of its own.
	const TWeakObjectPtr<UBangoEdGraphNode> WeakTarget = Cast<UBangoEdGraphNode>(Target);
	const TWeakObjectPtr<UBangoEdGraphNode> WeakDragged = BangoNode;
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakTarget, WeakDragged, Entry, Index](float)
	{
		UBangoEdGraphNode* ToNode = WeakTarget.Get();
		UBangoEdGraphNode* Dragged = WeakDragged.Get();
		FString Error;
		if (ToNode && Dragged && !ToNode->MoveNodeIntoEntry(Dragged, Entry, Index, Error) && !Error.IsEmpty())
		{
			FNotificationInfo Info(FText::FromString(Error));
			Info.ExpireDuration = 6.0f;
			Info.bUseSuccessFailIcons = true;
			if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
			{
				Item->SetCompletionState(SNotificationItem::CS_Fail);
			}
		}
		return false; // once
	}));
}

TSharedRef<SWidget> SBangoGraphNode::CreateTitleWidget(TSharedPtr<SNodeTitle> NodeTitle)
{
	const TSharedRef<SWidget> Title = SGraphNode::CreateTitleWidget(NodeTitle);
	if (BangoNode && (BangoNode->GetKind() == EBangoGraphNodeKind::Goto || BangoNode->GetKind() == EBangoGraphNodeKind::Visit))
	{
		// Its button (to its label, or a Visit's section) sits right after the title, as the For node's toggle does.
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				Title
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(6.0f, 0.0f, 0.0f, 0.0f)
			[
				MakeGotoLabelButton()
			];
	}
	if (!BangoNode || BangoNode->GetKind() != EBangoGraphNodeKind::For)
	{
		return Title;
	}
	// The toggle sits right after the title, so it stays put when the node gets wider or narrower.
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			Title
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(6.0f, 0.0f, 0.0f, 0.0f)
		[
			MakeExpressionToggle()
		];
}

TSharedPtr<SGraphPin> SBangoGraphNode::CreatePinWidget(UEdGraphPin* Pin) const
{
	if (bCompact)
	{
		return SNew(SBangoJumpKnotPin, Pin);
	}
	return SGraphNode::CreatePinWidget(Pin);
}

const FSlateBrush* SBangoGraphNode::GetShadowBrush(bool bSelected) const
{
	if (bCompact)
	{
		return bSelected ? FAppStyle::GetBrush(TEXT("Graph.Node.ShadowSelected")) : FAppStyle::GetNoBrush();
	}
	return SGraphNode::GetShadowBrush(bSelected);
}

void SBangoGraphNode::UpdateCompactGraphNode()
{
	// SBangoRerouteNode::UpdateGraphNode, with the name above the knot and the statement as the tooltip.
	InputPins.Empty();
	OutputPins.Empty();
	RightNodeBox.Reset();
	LeftNodeBox.Reset();
	EditBoxes.Reset();
	EditingField = INDEX_NONE;
	SetupErrorReporting();

	const TWeakObjectPtr<UBangoEdGraphNode> WeakNode = BangoNode;
	const float Size = SBangoRerouteNode::GetSize();
	GetOrAddSlot(ENodeZone::Center)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SOverlay)
			.ToolTipText(this, &SBangoGraphNode::GetCompactToolTip)
			+ SOverlay::Slot()
			[
				// The area to grab to move the node: two grid squares, so the knot in its middle is on a grid line.
				SNew(SBox)
				.WidthOverride(Size)
				.HeightOverride(Size)
				.Visibility(EVisibility::Visible)
				.Cursor(EMouseCursor::CardinalCross)
			]
			+ SOverlay::Slot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[ SAssignNew(LeftNodeBox, SVerticalBox) ]
				+ SOverlay::Slot()[ SAssignNew(RightNodeBox, SVerticalBox) ]
			]
		];

	// The name, centred just above the knot, as written (with its _): a goto's after an arrow. It takes no room in
	// the node (a slot of its own, placed by GetCompactNameOffset), so the knot stays on the grid. Double-click it to
	// rename the label or goto.
	SAssignNew(CompactName, SInlineEditableTextBlock)
		.Text_Lambda([WeakNode]()
		{
			const UBangoEdGraphNode* Node = WeakNode.Get();
			return Node ? FText::FromString(Node->Text.TrimStartAndEnd()) : FText::GetEmpty();
		})
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
		.ColorAndOpacity_Lambda([WeakNode]()
		{
			const UBangoEdGraphNode* Node = WeakNode.Get();
			const bool bError = Node && Node->bHasCompilerMessage && Node->ErrorType <= EMessageSeverity::Error;
			FLinearColor Color = bError ? FLinearColor(0.95f, 0.35f, 0.3f) : FLinearColor(0.75f, 0.75f, 0.75f);
			if (Node && Node->IsDisabledNode())
			{
				Color.A *= 0.35f;
			}
			return FSlateColor(Color);
		})
		.OnVerifyTextChanged(this, &SBangoGraphNode::OnCompactNameVerify)
		.OnTextCommitted(this, &SBangoGraphNode::OnCompactNameCommitted)
		.IsReadOnly_Lambda([this]() { return !IsEditable.Get(); });
	const bool bGoto = BangoNode->GetKind() == EBangoGraphNodeKind::Goto;
	// An automatic name (`_001`) with Collapse Automatic Labels on isn't shown, except while it's being renamed: a goto
	// is its arrow alone, a label nothing. The name's box is then 0 wide but still there, so editing can still focus it.
	const TFunction<bool()> IsNameShown = [this, WeakNode]()
	{
		const UBangoEdGraphNode* Node = WeakNode.Get();
		return !Node || UBangoEditorSettings::ShowsLabelName(Node->Text) || (CompactName.IsValid() && CompactName->IsInEditMode());
	};
	CompactNameBox = SNew(SBorder)
			.BorderImage(FAppStyle::GetNoBrush())
			.Padding(0.0f)
			.ToolTipText(this, &SBangoGraphNode::GetCompactToolTip)
			.OnMouseDoubleClick_Lambda([this](const FGeometry&, const FPointerEvent&)
			{
				if (CompactName.IsValid() && IsEditable.Get())
				{
					CompactName->EnterEditingMode();
				}
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Visibility(bGoto ? EVisibility::Visible : EVisibility::Collapsed)
					.Text_Lambda([IsNameShown]() { return FText::AsCultureInvariant(IsNameShown() ? TEXT("\u2192 ") : TEXT("\u2192")); })
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
					.ColorAndOpacity(FLinearColor(0.75f, 0.75f, 0.75f, 0.8f))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
					.WidthOverride_Lambda([IsNameShown]() { return IsNameShown() ? FOptionalSize() : FOptionalSize(0.0f); })
					.Clipping(EWidgetClipping::ClipToBounds)
					[
						CompactName.ToSharedRef()
					]
				]
			];
	GetOrAddSlot(ENodeZone::BottomCenter)
		.SlotOffset2f(TAttribute<FVector2f>(this, &SBangoGraphNode::GetCompactNameOffset))
		.SlotSize2f(TAttribute<FVector2f>(this, &SBangoGraphNode::GetCompactNameSize))
		[
			CompactNameBox.ToSharedRef()
		];

	SAssignNew(CompactComment, SCommentBubble)
		.GraphNode(GraphNode)
		.Text(this, &SBangoGraphNode::GetNodeComment)
		.OnTextCommitted(this, &SBangoGraphNode::OnCommentTextCommitted)
		.EnableTitleBarBubble(true)
		.EnableBubbleCtrls(true)
		.AllowPinning(true)
		.ColorAndOpacity(GetDefault<UGraphEditorSettings>()->DefaultCommentNodeTitleColor)
		.GraphLOD(this, &SBangoGraphNode::GetCurrentLOD)
		.IsGraphNodeHovered(this, &SBangoGraphNode::IsHovered)
		.OnToggled(this, &SBangoGraphNode::OnCommentBubbleToggled);
	GetOrAddSlot(ENodeZone::TopCenter)
		.SlotOffset2f(TAttribute<FVector2f>(this, &SBangoGraphNode::GetCompactCommentOffset))
		.SlotSize2f(TAttribute<FVector2f>(CompactComment.Get(), &SCommentBubble::GetSize2f))
		.AllowScaling(TAttribute<bool>(CompactComment.Get(), &SCommentBubble::IsScalingAllowed))
		.VAlign(VAlign_Top)
		[
			CompactComment.ToSharedRef()
		];

	CreatePinWidgets();
}

FVector2f SBangoGraphNode::GetCompactNameSize() const
{
	return CompactNameBox.IsValid() ? FVector2f(CompactNameBox->GetDesiredSize()) : FVector2f::ZeroVector;
}

FVector2f SBangoGraphNode::GetCompactNameOffset() const
{
	// Centred on the knot, its bottom a little above the knot's top.
	const float Size = SBangoRerouteNode::GetSize();
	const FVector2f NameSize = GetCompactNameSize();
	const float KnotTop = Size * 0.5f - SBangoGraphPin::PinSize * 0.5f;
	return FVector2f((Size - NameSize.X) * 0.5f, KnotTop - 2.0f - NameSize.Y);
}

FVector2f SBangoGraphNode::GetCompactCommentOffset() const
{
	const FVector2f Bubble = CompactComment.IsValid() ? CompactComment->GetSize2f() : FVector2f::ZeroVector;
	const float Size = SBangoRerouteNode::GetSize();
	return FVector2f((Size - Bubble.X) * 0.5f, GetCompactNameOffset().Y - 2.0f - Bubble.Y);
}

FText SBangoGraphNode::GetCompactToolTip() const
{
	if (!BangoNode)
	{
		return FText::GetEmpty();
	}
	FString Tip = FString::Printf(TEXT("%s %s;"), BangoNode->GetKind() == EBangoGraphNodeKind::Goto ? TEXT("goto") : TEXT("label"), *BangoNode->Text.TrimStartAndEnd());
	if (!BangoNode->NodeComment.IsEmpty())
	{
		Tip += TEXT("\n\n") + BangoNode->NodeComment;
	}
	if (BangoNode->bHasCompilerMessage && !BangoNode->ErrorMsg.IsEmpty())
	{
		Tip += TEXT("\n\n") + BangoNode->ErrorMsg;
	}
	return FText::FromString(Tip);
}

bool SBangoGraphNode::OnCompactNameVerify(const FText& NewText, FText& OutError)
{
	// A name: letters, digits and _, not starting with a digit (the same check as typing it in a full node's field).
	const FString Name = NewText.ToString().TrimStartAndEnd();
	bool bValid = !Name.IsEmpty() && !FChar::IsDigit(Name[0]);
	for (const TCHAR Char : Name)
	{
		bValid = bValid && (FChar::IsAlnum(Char) || Char == TEXT('_'));
	}
	if (!bValid)
	{
		OutError = LOCTEXT("CompactNameInvalid", "A label's name is letters, digits and _, and doesn't start with a digit.");
	}
	return bValid;
}

void SBangoGraphNode::OnCompactNameCommitted(const FText& NewText, ETextCommit::Type CommitType)
{
	if (!BangoNode || CommitType == ETextCommit::OnCleared)
	{
		return;
	}
	// As editing a full node's field: one undoable change. A name without _ turns the node back into a full one (the
	// node is built again, and picks its form).
	FString Error;
	if (!BangoNode->SetFieldValue(0, NewText.ToString().TrimStartAndEnd(), Error) && !Error.IsEmpty())
	{
		FNotificationInfo Info(FText::FromString(Error));
		Info.ExpireDuration = 6.0f;
		Info.bUseSuccessFailIcons = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(SNotificationItem::CS_Fail);
		}
		return;
	}
	RefreshSoon();
}

TSharedRef<SWidget> SBangoGraphNode::MakeGotoLabelButton()
{
	const FString Label = BangoNode->Text.TrimStartAndEnd();
	return SNew(SButton)
		.Cursor(EMouseCursor::Default)
		.ButtonStyle(FAppStyle::Get(), "SimpleButton")
		.ContentPadding(FMargin(1.0f))
		.IsEnabled(!Label.IsEmpty())
		.ToolTipText(Label.IsEmpty()
			? LOCTEXT("GotoLabelNoneTip", "Go to its label (it names none yet)")
			: FText::Format(LOCTEXT("GotoLabelTip", "Go to label {0}: selects its node and shows it"), FText::FromString(Label)))
		.OnClicked(this, &SBangoGraphNode::OnGotoLabelClicked)
		[
			SNew(SImage)
			.Image(FBangoEditorStyle::GetGotoLabelIcon())
			.ColorAndOpacity(FSlateColor::UseForeground())
		];
}

FReply SBangoGraphNode::OnGotoLabelClicked()
{
	const TSharedPtr<SGraphPanel> Panel = GetOwnerPanel();
	const UEdGraph* Graph = BangoNode ? BangoNode->GetGraph() : nullptr;
	if (!Panel.IsValid() || !Graph)
	{
		return FReply::Handled();
	}
	// The Label nodes with its name, in this graph, top to bottom (then left to right).
	const FString Name = BangoNode->Text.TrimStartAndEnd();
	TArray<UBangoEdGraphNode*> Labels;
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		UBangoEdGraphNode* Label = Cast<UBangoEdGraphNode>(Node);
		if (Label && Label->GetLabelName().Equals(Name, ESearchCase::CaseSensitive))
		{
			Labels.Add(Label);
		}
	}
	if (Labels.Num() == 0)
	{
		FNotificationInfo Info(FText::Format(LOCTEXT("GotoLabelMissing", "There's no label {0} in this graph."), FText::FromString(Name)));
		Info.ExpireDuration = 4.0f;
		Info.bUseSuccessFailIcons = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(SNotificationItem::CS_Fail);
		}
		return FReply::Handled();
	}
	Labels.Sort([](const UBangoEdGraphNode& A, const UBangoEdGraphNode& B)
	{
		return A.NodePosY != B.NodePosY ? A.NodePosY < B.NodePosY : A.NodePosX < B.NodePosX;
	});
	// With several (a mistake the compiler reports), each click goes on to the next after the one selected.
	int32 Next = 0;
	for (int32 i = 0; i < Labels.Num(); ++i)
	{
		if (Panel->SelectionManager.IsNodeSelected(Labels[i]))
		{
			Next = (i + 1) % Labels.Num();
			break;
		}
	}
	Panel->JumpToNode(Labels[Next], /*bRequestRename*/ false, /*bSelectNode*/ true);
	return FReply::Handled();
}

TSharedRef<SWidget> SBangoGraphNode::MakeExpressionToggle()
{
	const FBangoNodeLayout& Layout = BangoNode->Layout;
	return SNew(SBox)
		.VAlign(VAlign_Center)
		[
			SNew(SCheckBox)
			.Cursor(EMouseCursor::Default)
			.Style(FAppStyle::Get(), "ToggleButtonCheckbox")
			.IsChecked(Layout.bShowsExpression ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
			.IsEnabled(Layout.bHasSimpleForm)
			.OnCheckStateChanged(this, &SBangoGraphNode::OnShowExpressionChanged)
			.ToolTipText(Layout.bHasSimpleForm
				? LOCTEXT("ShowExpressionTip", "Simple: First and Last. Complex: the whole loop header in one row, to write a loop that isn't a simple count.")
				: LOCTEXT("ExpressionOnlyTip", "This loop isn't a simple count (int _i = First; _i <= Last; _i++, or >= with --), so it's shown as its whole header."))
			.Padding(FMargin(4.0f, 1.0f))
			[
				SNew(STextBlock)
				.Text(Layout.bShowsExpression ? LOCTEXT("ComplexFor", "(Complex)") : LOCTEXT("SimpleFor", "(Simple)"))
				.Font(FCoreStyle::GetDefaultFontStyle("Italic", 8))
			]
		];
}

void SBangoGraphNode::OnShowExpressionChanged(ECheckBoxState NewState)
{
	if (BangoNode)
	{
		BangoNode->bShowExpression = NewState == ECheckBoxState::Checked;
		BangoNode->UpdateLayout();
		RefreshSoon();
	}
}

FReply SBangoGraphNode::OnToggleTextExpanded(int32 FieldIndex)
{
	if (BangoNode)
	{
		if (BangoNode->ExpandedTextFields.Remove(FieldIndex) == 0)
		{
			BangoNode->ExpandedTextFields.Add(FieldIndex);
		}
		RefreshSoon();
	}
	return FReply::Handled();
}

void SBangoGraphNode::OnTextPartCommitted(const FText& NewText, ETextCommit::Type CommitType, int32 FieldIndex, ETextPart Part)
{
	FBangoTextLiteral Literal;
	if (CommitType == ETextCommit::OnCleared || !BangoNode || !BangoNode->Layout.Fields.IsValidIndex(FieldIndex)
		|| !Bango::ParseTextLiteral(BangoNode->Layout.Fields[FieldIndex].Text, Literal))
	{
		return;
	}

	const FString Typed = NewText.ToString();
	FString Error;
	switch (Part)
	{
	case ETextPart::Key:
		if (Typed.TrimStartAndEnd().IsEmpty())
		{
			Error = TEXT("A text's key can't be empty.");
		}
		Literal.Key = Typed.TrimStartAndEnd();
		break;
	case ETextPart::Namespace:
		Literal.bHasNamespace = !Typed.TrimStartAndEnd().IsEmpty();
		Literal.Namespace = Typed.TrimStartAndEnd();
		break;
	case ETextPart::Notes:
		Literal.Notes = Typed;
		Literal.bHasNotes = !Typed.IsEmpty();
		break;
	}

	SetTextLiteral(FieldIndex, Literal, Error);
}

void SBangoGraphNode::OnTextTranslatedChanged(ECheckBoxState NewState, int32 FieldIndex)
{
	FBangoTextLiteral Literal;
	if (!BangoNode || !BangoNode->Layout.Fields.IsValidIndex(FieldIndex) || !Bango::ParseTextLiteral(BangoNode->Layout.Fields[FieldIndex].Text, Literal))
	{
		return;
	}
	const bool bTranslated = NewState == ECheckBoxState::Checked;
	if (bTranslated == !Literal.bInvariant)
	{
		return;
	}
	FBangoTextLiteral NewLiteral;
	NewLiteral.Source = Literal.Source;
	NewLiteral.bInvariant = !bTranslated;
	if (bTranslated)
	{
		NewLiteral.Key = Bango::MakeTextKey(); // a text that's newly translated needs a key of its own
	}
	SetTextLiteral(FieldIndex, NewLiteral, FString());
}

void SBangoGraphNode::SetTextLiteral(int32 FieldIndex, const FBangoTextLiteral& Literal, FString Error)
{
	const FString Value = Bango::MakeTextLiteral(Literal);
	if (Error.IsEmpty() && Value.Equals(BangoNode->Layout.Fields[FieldIndex].Text, ESearchCase::CaseSensitive))
	{
		return; // unchanged (like focus just moving on)
	}
	if (Error.IsEmpty())
	{
		BangoNode->SetFieldValue(FieldIndex, Value, Error);
	}
	if (!Error.IsEmpty())
	{
		FNotificationInfo Info(FText::FromString(Error));
		Info.ExpireDuration = 6.0f;
		Info.bUseSuccessFailIcons = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(SNotificationItem::CS_Fail);
		}
	}
	RefreshSoon();
}

FReply SBangoGraphNode::OnValueClicked(const FGeometry& Geometry, const FPointerEvent& MouseEvent, int32 FieldIndex)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !EditBoxes.IsValidIndex(FieldIndex) || !EditBoxes[FieldIndex].IsValid())
	{
		return FReply::Unhandled();
	}

	BeginEditingField(FieldIndex);
	return FReply::Handled();
}

void SBangoGraphNode::BeginEditingField(int32 FieldIndex)
{
	if (!EditBoxes.IsValidIndex(FieldIndex) || !EditBoxes[FieldIndex].IsValid())
	{
		return;
	}
	EditingField = FieldIndex;
	TWeakPtr<SEditableTextBox> WeakBox = EditBoxes[FieldIndex];
	// The edit box only becomes visible on the next frame; give it keyboard focus then. (Its text is all selected
	// when it gets focus, so typing replaces it.)
	RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateLambda([WeakBox](double, float)
	{
		if (TSharedPtr<SEditableTextBox> Box = WeakBox.Pin())
		{
			FSlateApplication::Get().SetKeyboardFocus(Box, EFocusCause::SetDirectly);
		}
		return EActiveTimerReturnType::Stop;
	}));
}

int32 SBangoGraphNode::FindEditableField(int32 From, int32 Step, bool bWrap) const
{
	const int32 Num = EditBoxes.Num();
	for (int32 Offset = 1; Offset <= Num; ++Offset)
	{
		int32 Index = From + Step * Offset;
		if (Index < 0 || Index >= Num)
		{
			if (!bWrap)
			{
				return INDEX_NONE;
			}
			Index = ((Index % Num) + Num) % Num;
		}
		if (EditBoxes[Index].IsValid())
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

FReply SBangoGraphNode::CommitAndMoveOn(int32 FieldIndex, int32 Step, bool bWrap)
{
	const TSharedPtr<SEditableTextBox> Box = EditBoxes.IsValidIndex(FieldIndex) ? EditBoxes[FieldIndex] : nullptr;
	if (!Box.IsValid() || EditingField != FieldIndex)
	{
		return FReply::Unhandled();
	}
	// The edit can change which fields the node has (like a call's command), so the next one is found after the
	// node has rebuilt itself for it.
	PendingEditFrom = FieldIndex;
	PendingEditStep = Step;
	bPendingEditWrap = bWrap;
	OnValueCommitted(Box->GetText(), ETextCommit::OnEnter, FieldIndex); // and the node rebuilds on the next frame
	return FReply::Handled();
}

void SBangoGraphNode::ResumePendingEdit()
{
	const int32 From = PendingEditFrom;
	PendingEditFrom = INDEX_NONE;
	if (From == INDEX_NONE)
	{
		return;
	}
	const int32 Next = FindEditableField(From, PendingEditStep, bPendingEditWrap);
	if (Next != INDEX_NONE && Next != From)
	{
		BeginEditingField(Next);
	}
}

void SBangoGraphNode::OnValueCommitted(const FText& NewText, ETextCommit::Type CommitType, int32 FieldIndex)
{
	if (EditingField != FieldIndex)
	{
		return; // not being edited (focus left a box that was never opened)
	}
	EditingField = INDEX_NONE;
	CloseCompletion();
	if (CommitType == ETextCommit::OnCleared || !BangoNode)
	{
		return; // Escape: keep the old value
	}

	// What was typed, as the field's code: a text field's plain text becomes a quoted, escaped string.
	const FString Typed = NewText.ToString();
	const FString Value = BangoNode->Layout.Fields.IsValidIndex(FieldIndex) ? Bango::GetFieldValueFromTyped(BangoNode->Layout.Fields[FieldIndex], Typed) : Typed;
	FString Error;
	if (!BangoNode->SetFieldValue(FieldIndex, Value, Error))
	{
		FNotificationInfo Info(FText::FromString(Error));
		Info.ExpireDuration = 6.0f;
		Info.bUseSuccessFailIcons = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(SNotificationItem::CS_Fail);
		}
	}
	RefreshSoon();
}

void SBangoGraphNode::RefreshSoon()
{
	TWeakPtr<SBangoGraphNode> WeakThis = StaticCastSharedRef<SBangoGraphNode>(AsShared());
	RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateLambda([WeakThis](double, float)
	{
		if (TSharedPtr<SBangoGraphNode> This = WeakThis.Pin())
		{
			This->UpdateGraphNode();
			This->ResumePendingEdit(); // Enter or Tab: on to the next field
			if (This->PendingCaseEdit != INDEX_NONE)
			{
				const int32 Case = This->PendingCaseEdit;
				This->PendingCaseEdit = INDEX_NONE;
				This->BeginEditingCase(Case);
			}
		}
		return EActiveTimerReturnType::Stop;
	}));
}

TSharedPtr<SGraphNode> FBangoGraphNodeFactory::CreateNode(UEdGraphNode* Node) const
{
	if (UBangoEdGraphNode* BangoNode = Cast<UBangoEdGraphNode>(Node))
	{
		if (BangoNode->IsReroute())
		{
			return SNew(SBangoRerouteNode, BangoNode);
		}
		return SNew(SBangoGraphNode, BangoNode);
	}
	return nullptr;
}

// ---- Autocomplete in node fields ----

namespace BangoNodeCompletionPrivate
{
	static FLinearColor KindColor(EBangoCompletionKind Kind)
	{
		switch (Kind)
		{
		case EBangoCompletionKind::Parameter:
		case EBangoCompletionKind::Local:    return FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("9CDCFE")));
		case EBangoCompletionKind::Global:   return FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("4FC1FF")));
		case EBangoCompletionKind::Function: return FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("DCDCAA")));
		case EBangoCompletionKind::Define:   return FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("56B6C2")));
		case EBangoCompletionKind::Keyword:  return FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("569CD6")));
		case EBangoCompletionKind::Entity:   return FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("C586C0")));
		default:                             return FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("4EC9B0")));
		}
	}

	static const TCHAR* KindLetter(EBangoCompletionKind Kind)
	{
		switch (Kind)
		{
		case EBangoCompletionKind::Parameter: return TEXT("P");
		case EBangoCompletionKind::Local:     return TEXT("L");
		case EBangoCompletionKind::Global:    return TEXT("G");
		case EBangoCompletionKind::Define:    return TEXT("D");
		case EBangoCompletionKind::Function:  return TEXT("F");
		case EBangoCompletionKind::Keyword:   return TEXT("K");
		case EBangoCompletionKind::Entity:    return TEXT("@");
		default:                              return TEXT("C");
		}
	}
}

bool SBangoGraphNode::FieldTakesCompletion(int32 FieldIndex, const FString& Typed) const
{
	if (!BangoNode || !BangoNode->Layout.Fields.IsValidIndex(FieldIndex))
	{
		return false;
	}
	const FBangoNodeField& Field = BangoNode->Layout.Fields[FieldIndex];
	// A text field's box holds the plain text being shown, unless it starts with = (then it's an expression).
	return !Bango::IsTextField(Field) || Typed.StartsWith(TEXT("="));
}

void SBangoGraphNode::QueueCompletionUpdate(int32 FieldIndex, bool bMayOpen)
{
	bCompletionMayOpen |= bMayOpen;
	if (bCompletionQueued)
	{
		return;
	}
	bCompletionQueued = true;
	// Next frame: by then the box's cursor has moved for the change too.
	RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateLambda([this, FieldIndex](double, float)
	{
		bCompletionQueued = false;
		const bool bOpen = bCompletionMayOpen;
		bCompletionMayOpen = false;
		UpdateCompletion(FieldIndex, bOpen);
		return EActiveTimerReturnType::Stop;
	}));
}

void SBangoGraphNode::UpdateCompletion(int32 FieldIndex, bool bMayOpen)
{
	const TSharedPtr<SEditableTextBox> Box = EditBoxes.IsValidIndex(FieldIndex) ? EditBoxes[FieldIndex] : nullptr;
	const TSharedPtr<SMenuAnchor> Anchor = CompletionAnchors.IsValidIndex(FieldIndex) ? CompletionAnchors[FieldIndex] : nullptr;
	if (!Box.IsValid() || !Anchor.IsValid() || EditingField != FieldIndex || !Box->HasKeyboardFocus())
	{
		CloseCompletion();
		return;
	}
	const FString Typed = Box->GetText().ToString();
	const int32 CursorColumn = FMath::Clamp(CompletionCursor, 0, Typed.Len());
	int32 WordStart = INDEX_NONE;
	if (!FieldTakesCompletion(FieldIndex, Typed))
	{
		CloseCompletion();
		return;
	}
	// After `@`: entity names; anywhere else, the usual names.
	const bool bEntities = FBangoCompletion::FindEntityWordBeforeCursor(Typed, CursorColumn, WordStart);
	if (!bEntities && !FBangoCompletion::FindWordBeforeCursor(Typed, CursorColumn, WordStart))
	{
		CloseCompletion();
		return;
	}
	const bool bSameWord = IsCompletionOpen() && CompletionWordStart == WordStart;
	if (!bSameWord && !bMayOpen)
	{
		CloseCompletion();
		return;
	}
	if (!IsCompletionOpen() || bCompletionForEntities != bEntities)
	{
		GatherCompletionItems(bEntities);
	}

	const FString Prefix = Typed.Mid(WordStart, CursorColumn - WordStart);
	const int32 WasSelected = CompletionShown.IsValidIndex(CompletionSelected) ? CompletionShown[CompletionSelected] : INDEX_NONE;
	FBangoCompletion::Filter(CompletionItems, Prefix, CompletionShown);
	// Nothing to offer, or the name is already typed in full: no list.
	if (CompletionShown.Num() == 0 || (CompletionShown.Num() == 1 && CompletionItems[CompletionShown[0]].Name.Equals(Prefix, ESearchCase::CaseSensitive)))
	{
		CloseCompletion();
		return;
	}
	CompletionSelected = FMath::Max(0, CompletionShown.IndexOfByKey(WasSelected));
	CompletionTop = FMath::Clamp(CompletionTop, FMath::Max(0, CompletionSelected - CompletionVisibleRows + 1), CompletionSelected);
	CompletionWordStart = WordStart;
	if (!Anchor->IsOpen())
	{
		Anchor->SetMenuContent(MakeCompletionPopup(FieldIndex));
		Anchor->SetIsOpen(true, /*bFocusMenu*/ false);
	}
	RebuildCompletionRows();
}

void SBangoGraphNode::GatherCompletionItems(bool bEntities)
{
	CompletionItems.Reset();
	CompletionShown.Reset();
	CompletionSelected = 0;
	CompletionTop = 0;
	bCompletionForEntities = bEntities;
	if (bEntities)
	{
		SBangoActorNamePicker::GetEntityCompletionItems(CompletionItems);
		return;
	}
	if (!BangoNode)
	{
		return;
	}
	TSet<FString> Seen;
	auto AddItem = [this, &Seen](const FBangoCompletionItem& Item)
	{
		if (!Seen.Contains(Item.Name))
		{
			Seen.Add(Item.Name);
			CompletionItems.Add(Item);
		}
	};

	const FBangoNodeLayoutContext* Context = BangoNode->LayoutContext.Get();
	if (Context)
	{
		// The variables this node can see: its graph's parameters and locals (named _x) and the file's globals.
		if (const TMap<FString, FString>* Visible = Context->VisibleVariables.Find(BangoNode->NodeID))
		{
			for (const TPair<FString, FString>& Variable : *Visible)
			{
				FBangoCompletionItem Item;
				Item.Name = Variable.Key;
				Item.Detail = Variable.Value;
				Item.Kind = Variable.Key.StartsWith(TEXT("_")) ? EBangoCompletionKind::Local : EBangoCompletionKind::Global;
				AddItem(Item);
			}
		}
		// The project's defines (spec section 4, Defines).
		for (const FBangoDefineEntry& Define : Bango::GetDefines())
		{
			FBangoCompletionItem Item;
			Item.Name = Define.Name;
			Item.Detail = Define.TypeName + TEXT(" = ") + Define.ValueText;
			Item.Description = Define.Description;
			Item.Kind = EBangoCompletionKind::Define;
			AddItem(Item);
		}
		for (const FBangoCommandSignature& Function : Context->Functions)
		{
			FBangoCompletionItem Item;
			Item.Name = Function.Name;
			Item.Detail = Function.ToString();
			Item.Kind = EBangoCompletionKind::Function;
			Item.bCallable = true;
			Item.bNoArgs = Function.Params.IsEmpty() && !Function.bVariadic;
			AddItem(Item);
		}
		if (Context->Commands)
		{
			TArray<FString> Names;
			Context->Commands->GetCommandNames(Names);
			for (const FString& Name : Names)
			{
				FBangoCompletionItem Item;
				Item.Name = Name;
				Item.Kind = EBangoCompletionKind::Command;
				Item.bCallable = true;
				if (const FBangoCommandSignature* Signature = Context->Commands->FindCommand(Name))
				{
					Item.Detail = Signature->ToString();
					Item.Description = Signature->CommandDescription;
					Item.bNoArgs = Signature->Params.IsEmpty() && !Signature->bVariadic;
				}
				AddItem(Item);
			}
		}
	}
	TArray<FBangoCompletionItem> ValueKeywords;
	FBangoCompletion::GetKeywordItems(ValueKeywords, /*bValuesOnly*/ true); // true, false, nil, isNil: a field holds an expression
	for (const FBangoCompletionItem& Item : ValueKeywords)
	{
		AddItem(Item);
	}
	CompletionItems.Sort([](const FBangoCompletionItem& A, const FBangoCompletionItem& B)
	{
		const int32 IgnoringCase = A.Name.Compare(B.Name, ESearchCase::IgnoreCase);
		return IgnoringCase != 0 ? IgnoringCase < 0 : A.Name.Compare(B.Name, ESearchCase::CaseSensitive) < 0;
	});
}

void SBangoGraphNode::CloseCompletion()
{
	CompletionWordStart = INDEX_NONE;
	CompletionShown.Reset();
	for (const TSharedPtr<SMenuAnchor>& Anchor : CompletionAnchors)
	{
		if (Anchor.IsValid() && Anchor->IsOpen())
		{
			Anchor->SetIsOpen(false, false);
		}
	}
}

void SBangoGraphNode::MoveCompletionSelection(int32 Delta)
{
	if (CompletionShown.Num() == 0)
	{
		return;
	}
	CompletionSelected = FMath::Clamp(CompletionSelected + Delta, 0, CompletionShown.Num() - 1);
	if (CompletionSelected < CompletionTop)
	{
		CompletionTop = CompletionSelected;
	}
	else if (CompletionSelected >= CompletionTop + CompletionVisibleRows)
	{
		CompletionTop = CompletionSelected - CompletionVisibleRows + 1;
	}
	RebuildCompletionRows();
}

void SBangoGraphNode::AcceptCompletion(int32 FieldIndex)
{
	const TSharedPtr<SEditableTextBox> Box = EditBoxes.IsValidIndex(FieldIndex) ? EditBoxes[FieldIndex] : nullptr;
	if (!Box.IsValid() || !IsCompletionOpen() || !CompletionShown.IsValidIndex(CompletionSelected))
	{
		CloseCompletion();
		return;
	}
	const FBangoCompletionItem& Item = CompletionItems[CompletionShown[CompletionSelected]];
	const FString Typed = Box->GetText().ToString();
	const int32 CursorColumn = FMath::Clamp(CompletionCursor, CompletionWordStart, Typed.Len());
	// The word typed so far becomes the whole name; commands and functions get their ( too, unless one's there, and
	// their ) if they take no arguments.
	const FString Insert = FBangoCompletion::MakeInsert(Item, Typed, CursorColumn).Text;
	const FString NewText = Typed.Left(CompletionWordStart) + Insert + Typed.Mid(CursorColumn);
	const int32 NewCursor = CompletionWordStart + Insert.Len();
	CloseCompletion();

	bCompletionAccepting = true;
	Box->SetText(FText::FromString(NewText));
	Box->GoTo(FTextLocation(0, NewCursor));
	bCompletionAccepting = false;
	CompletionCursor = NewCursor;
}

void SBangoGraphNode::RebuildCompletionRows()
{
	using namespace BangoNodeCompletionPrivate;
	if (!CompletionRows.IsValid())
	{
		return;
	}
	CompletionRows->ClearChildren();
	const FSlateFontInfo NameFont = FCoreStyle::GetDefaultFontStyle("Mono", 9);
	const FSlateFontInfo DetailFont = FCoreStyle::GetDefaultFontStyle("Regular", 8);
	const int32 End = FMath::Min(CompletionShown.Num(), CompletionTop + CompletionVisibleRows);
	for (int32 Row = CompletionTop; Row < End; ++Row)
	{
		const FBangoCompletionItem& Item = CompletionItems[CompletionShown[Row]];
		const bool bSelected = Row == CompletionSelected;
		const int32 FieldIndex = EditingField;
		CompletionRows->AddSlot()
		.AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(bSelected ? "WhiteBrush" : "NoBorder"))
			.BorderBackgroundColor(bSelected ? FAppStyle::GetSlateColor("SelectionColor") : FSlateColor(FLinearColor::Transparent))
			.Padding(0.0f)
			[
				SNew(SButton)
				.Cursor(EMouseCursor::Default)
				.ButtonStyle(FAppStyle::Get(), "NoBorder")
				.IsFocusable(false) // the field keeps keyboard focus
				.ContentPadding(FMargin(4.0f, 1.0f))
				.OnClicked_Lambda([this, Row, FieldIndex]()
				{
					CompletionSelected = Row;
					AcceptCompletion(FieldIndex);
					return FReply::Handled();
				})
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 6.0f, 0.0f)
					[
						SNew(SBox)
						.WidthOverride(10.0f)
						[
							SNew(STextBlock)
							.Text(FText::FromString(KindLetter(Item.Kind)))
							.Font(DetailFont)
							.ColorAndOpacity(FSlateColor(KindColor(Item.Kind)))
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Item.Name))
						.Font(NameFont)
						.ColorAndOpacity(FSlateColor(KindColor(Item.Kind)))
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					.Padding(10.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Item.Detail))
						.Font(DetailFont)
						.ColorAndOpacity(FSlateColor::UseSubduedForeground())
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]
				]
			]
		];
	}
	// The selected entry's description, if it has one, and how many more there are.
	const FBangoCompletionItem* Selected = CompletionShown.IsValidIndex(CompletionSelected) ? &CompletionItems[CompletionShown[CompletionSelected]] : nullptr;
	FString Footer = Selected ? Selected->Description : FString();
	if (CompletionShown.Num() > CompletionVisibleRows)
	{
		Footer += FString::Printf(TEXT("%s%d of %d"), Footer.IsEmpty() ? TEXT("") : TEXT("\n"), CompletionSelected + 1, CompletionShown.Num());
	}
	if (!Footer.IsEmpty())
	{
		CompletionRows->AddSlot()
		.AutoHeight()
		.Padding(FMargin(6.0f, 3.0f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(Footer))
			.AutoWrapText(true)
			.Font(DetailFont)
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
		];
	}
}

TSharedRef<SWidget> SBangoGraphNode::MakeCompletionPopup(int32 FieldIndex)
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("Menu.Background"))
		.Padding(FMargin(2.0f))
		[
			SNew(SBox)
			.WidthOverride(380.0f)
			[
				SAssignNew(CompletionRows, SVerticalBox)
			]
		];
}

FReply SBangoGraphNode::OnEditBoxKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent, int32 FieldIndex)
{
	const FKey Key = KeyEvent.GetKey();
	if (Key == EKeys::SpaceBar && KeyEvent.IsControlDown())
	{
		QueueCompletionUpdate(FieldIndex, true); // Ctrl+Space: open the list for the word at the cursor
		return FReply::Handled();
	}
	if (KeyEvent.IsControlDown() || KeyEvent.IsAltDown() || KeyEvent.IsCommandDown())
	{
		return FReply::Unhandled();
	}
	if (!IsCompletionOpen())
	{
		// Enter applies what's typed and moves on to the next field (after the last, editing ends); Tab does the
		// same but wraps around to the first, and Shift goes back instead.
		if (Key == EKeys::Enter || Key == EKeys::Tab)
		{
			return CommitAndMoveOn(FieldIndex, KeyEvent.IsShiftDown() ? -1 : 1, Key == EKeys::Tab);
		}
		return FReply::Unhandled();
	}
	if (Key == EKeys::Up || Key == EKeys::Down)
	{
		MoveCompletionSelection(Key == EKeys::Up ? -1 : 1);
		return FReply::Handled();
	}
	if (Key == EKeys::PageUp || Key == EKeys::PageDown)
	{
		MoveCompletionSelection(Key == EKeys::PageUp ? -CompletionVisibleRows : CompletionVisibleRows);
		return FReply::Handled();
	}
	if (Key == EKeys::Enter || Key == EKeys::Tab)
	{
		// Each key puts in the entry if its editor preference is on; otherwise it closes the list and does what it does
		// without one (applies the field and moves on).
		const UBangoEditorSettings* BangoSettings = GetDefault<UBangoEditorSettings>();
		if (Key == EKeys::Enter ? BangoSettings->bAcceptCompletionWithEnter : BangoSettings->bAcceptCompletionWithTab)
		{
			AcceptCompletion(FieldIndex); // and the field stays open for more typing; Enter again applies it
			return FReply::Handled();
		}
		CloseCompletion();
		return CommitAndMoveOn(FieldIndex, KeyEvent.IsShiftDown() ? -1 : 1, Key == EKeys::Tab);
	}
	if (Key == EKeys::Escape)
	{
		CloseCompletion(); // just the list: a second Escape cancels the edit, as before
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

#undef LOCTEXT_NAMESPACE
