#include "SBangoEntryDragRow.h"

#include "BangoEdGraphNode.h"
#include "BangoNodeDecorator.h"
#include "Editor.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "BangoGraphEdit.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "EdGraph/EdGraph.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Layout/WidgetPath.h"
#include "SGraphNode.h"
#include "SGraphPanel.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "BangoEntryDragRow"

namespace BangoEntryDragRowPrivate
{
	/** The place the pointer picks now (its gap is brighter); unset when it's over no place. */
	static FBangoEntryDropPlace PickedPlace;
	/** The row whose half the pointer's over picked PickedPlace (so leaving it unpicks it). */
	static TWeakPtr<SBangoEntryDragRow> Picker;

	/** A node dragged on the graph over the rows (SBangoGraphNode): where it would go, and whether it can. */
	struct FNodeDrag
	{
		TWeakObjectPtr<UEdGraphNode> Dragged;
		TWeakObjectPtr<UEdGraphNode> Target;
		FBangoEntryDropPlace Place;
		bool bAllowed = false;
		FString Why;
	};
	static FNodeDrag NodeDrag;

	/** Every row there is, for a node dragged over them (it isn't a Slate drag, so they don't hear of it). */
	static TArray<TWeakPtr<SBangoEntryDragRow>> LiveRows;

	static void ReportError(const FString& Error)
	{
		if (Error.IsEmpty())
		{
			return;
		}
		FNotificationInfo Info(FText::FromString(Error));
		Info.ExpireDuration = 6.0f;
		Info.bUseSuccessFailIcons = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(SNotificationItem::CS_Fail);
		}
	}

	static bool IsGraphNodeWidget(const SWidget& Widget)
	{
		static const FName BangoGraphNodeType(TEXT("SBangoGraphNode"));
		static const FName GraphNodeType(TEXT("SGraphNode"));
		const FName Type = Widget.GetType();
		return Type == BangoGraphNodeType || Type == GraphNodeType;
	}

	static bool IsOwningNodeSelected(const TSharedPtr<const SWidget>& Widget)
	{
		const TSharedPtr<SGraphNode> Node = SBangoEntryDragRow::FindOwningNode(Widget);
		const TSharedPtr<SGraphPanel> Panel = Node.IsValid() ? Node->GetOwnerPanel() : nullptr;
		UEdGraphNode* Obj = Node.IsValid() ? Node->GetNodeObj() : nullptr;
		return Panel.IsValid() && Obj && Panel->SelectionManager.IsNodeSelected(Obj);
	}

	static void SelectOwningNode(const TSharedPtr<const SWidget>& Widget)
	{
		const TSharedPtr<SGraphNode> Node = SBangoEntryDragRow::FindOwningNode(Widget);
		const TSharedPtr<SGraphPanel> Panel = Node.IsValid() ? Node->GetOwnerPanel() : nullptr;
		UEdGraphNode* Obj = Node.IsValid() ? Node->GetNodeObj() : nullptr;
		if (Panel.IsValid() && Obj && !Panel->SelectionManager.IsNodeSelected(Obj))
		{
			Panel->SelectionManager.SelectSingleNode(Obj);
		}
	}

	/** Whether the node drag's place is Place (its gap is shown, in the node drag's colour). */
	static bool IsNodeDragPlace(const FBangoEntryDropPlace& Place)
	{
		return NodeDrag.Dragged.IsValid() && NodeDrag.Place.IsSet() && Place.IsSet() && Place == NodeDrag.Place;
	}

	/**
	 * The trash beside a dragged row: dropping that row on it removes it. It takes only its own row's drag; over it,
	 * no place is picked (no gap lights), and it takes on TrashOverColor.
	 */
	class SBangoEntryTrashTarget : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SBangoEntryTrashTarget) {}
			SLATE_ARGUMENT(TWeakPtr<SBangoEntryDragRow>, Row)
			SLATE_ARGUMENT(TFunction<void()>, OnTrash)
			SLATE_ARGUMENT(FBangoEntryDragStyle, Style)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Row = InArgs._Row;
			OnTrash = InArgs._OnTrash;
			const FBangoEntryDragStyle Style = InArgs._Style;
			ChildSlot
			[
				SNew(SBox)
				.WidthOverride(Style.TrashSize)
				.HeightOverride(Style.TrashSize)
				.ToolTipText(LOCTEXT("Trash", "Drop here to remove it"))
				[
					SNew(SBorder)
					.BorderImage(Style.TrashBrush)
					.BorderBackgroundColor_Lambda([this, Style]() { return FSlateColor(bOver ? Style.TrashOverColor : Style.TrashColor); })
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.Padding(0)
					[
						SNew(SImage)
						.Image(Style.TrashIcon)
						.DesiredSizeOverride(FVector2D(20, 20))
						.ColorAndOpacity_Lambda([this, Style]() { return FSlateColor(bOver ? Style.TrashIconOverColor : Style.TrashIconColor); })
					]
				]
			];
		}

		virtual void OnDragEnter(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override
		{
			bOver = IsOwnRows(DragDropEvent);
		}

		virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override
		{
			bOver = false;
		}

		virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override
		{
			if (!IsOwnRows(DragDropEvent))
			{
				return FReply::Unhandled();
			}
			bOver = true;
			SBangoEntryDragRow::ClearDropPlace();
			return FReply::Handled();
		}

		virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override
		{
			bOver = false;
			if (!IsOwnRows(DragDropEvent))
			{
				return FReply::Unhandled();
			}
			SBangoEntryDragRow::ClearDropPlace();
			// Kept alive while the node is drawn again (the row, and this, go).
			const TSharedRef<SWidget> Self = AsShared();
			if (OnTrash)
			{
				OnTrash();
			}
			return FReply::Handled();
		}

	private:
		bool IsOwnRows(const FDragDropEvent& DragDropEvent) const
		{
			const TSharedPtr<FBangoEntryDragOp> Op = DragDropEvent.GetOperationAs<FBangoEntryDragOp>();
			return Op.IsValid() && Row.IsValid() && Op->Source.Pin() == Row.Pin();
		}

		TWeakPtr<SBangoEntryDragRow> Row;
		TFunction<void()> OnTrash;
		bool bOver = false;
	};
}

// ---- The look ----

const FBangoEntryDragStyle& FBangoEntryDragStyle::GetDefault()
{
	static const FSlateRoundedBoxBrush RoundedWhite(FLinearColor::White, 3.0f);
	static const FBangoEntryDragStyle Default = []()
	{
		FBangoEntryDragStyle Out;
		Out.GapBrush = &RoundedWhite;
		Out.GripImage = FAppStyle::GetBrush("Icons.DragHandle");
		Out.GripBarBrush = &RoundedWhite;
		Out.TrashBrush = &RoundedWhite;
		Out.TrashIcon = FAppStyle::GetBrush("Icons.Delete");
		Out.VisualBrush = FAppStyle::GetBrush("Graph.Node.Body");
		Out.ControlButtonStyle = &FAppStyle::Get().GetWidgetStyle<FButtonStyle>("SimpleButton");
		Out.EnabledIcon = FAppStyle::GetBrush("Icons.Visible");
		Out.DisabledIcon = FAppStyle::GetBrush("Icons.Hidden");
		Out.InsertIcon = FAppStyle::GetBrush("Icons.Plus");
		return Out;
	}();
	return Default;
}

FBangoEntryDragStyle FBangoEntryDragStyle::WithDefaults() const
{
	const FBangoEntryDragStyle& Default = GetDefault();
	FBangoEntryDragStyle Out = *this;
	Out.GapBrush = Out.GapBrush ? Out.GapBrush : Default.GapBrush;
	Out.GripImage = Out.GripImage ? Out.GripImage : Default.GripImage;
	Out.GripBarBrush = Out.GripBarBrush ? Out.GripBarBrush : Default.GripBarBrush;
	Out.TrashBrush = Out.TrashBrush ? Out.TrashBrush : Default.TrashBrush;
	Out.TrashIcon = Out.TrashIcon ? Out.TrashIcon : Default.TrashIcon;
	Out.VisualBrush = Out.VisualBrush ? Out.VisualBrush : Default.VisualBrush;
	Out.ControlButtonStyle = Out.ControlButtonStyle ? Out.ControlButtonStyle : Default.ControlButtonStyle;
	Out.EnabledIcon = Out.EnabledIcon ? Out.EnabledIcon : Default.EnabledIcon;
	Out.DisabledIcon = Out.DisabledIcon ? Out.DisabledIcon : Default.DisabledIcon;
	Out.InsertIcon = Out.InsertIcon ? Out.InsertIcon : Default.InsertIcon;
	return Out;
}

// ---- The drag ----

FBangoEntryDropPlace FBangoEntryDragOp::GetSourcePlace() const
{
	FBangoEntryDropPlace Place;
	Place.Kind = Kind;
	Place.Entry = Entry;
	Place.Index = Kind == EBangoEntryDragKind::Statement ? Index : 0;
	Place.Node = Node.Pin().Get();
	return Place;
}

TSharedRef<FBangoEntryDragOp> FBangoEntryDragOp::New(TFunctionRef<void(FBangoEntryDragOp&)> Fill)
{
	const TSharedRef<FBangoEntryDragOp> Op = MakeShared<FBangoEntryDragOp>();
	Fill(*Op);
	// A closed hand while it's dragged (an open one over the grab handles).
	Op->MouseCursor = EMouseCursor::GrabHandClosed;
	Op->Construct();
	return Op;
}

TSharedPtr<SWidget> FBangoEntryDragOp::GetDefaultDecorator() const
{
	if (!Visual.IsValid())
	{
		return SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("Graph.ConnectorFeedback.Border"))
			.Padding(FMargin(6, 3))
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			];
	}
	// The row's copy, at the graph's zoom, half see-through.
	return SNew(SDPIScaler)
		.DPIScale(Zoom)
		[
			SNew(SBorder)
			.BorderImage(Style.VisualBrush)
			.Padding(4)
			.RenderOpacity(Style.VisualOpacity)
			[
				Visual.ToSharedRef()
			]
		];
}

bool FBangoEntryDragOp::GetBareGraphPosition(const TSharedPtr<SWidget>& Panel, const FVector2f& ScreenPosition, FVector2f& OutGraphPosition)
{
	if (!Panel.IsValid())
	{
		return false;
	}
	// What's under the pointer, outermost first: the panel must be the innermost (it's under no node, nor anything over it).
	TArray<TSharedRef<SWindow>> Windows = FSlateApplication::Get().GetInteractiveTopLevelWindows();
	const FWidgetPath Path = FSlateApplication::Get().LocateWindowUnderMouse(FVector2D(ScreenPosition), Windows);
	if (!Path.IsValid() || Path.Widgets.Num() == 0)
	{
		return false;
	}
	const FArrangedWidget& Last = Path.Widgets.Last();
	if (&Last.Widget.Get() != Panel.Get())
	{
		return false;
	}
	const TSharedPtr<SNodePanel> NodePanel = StaticCastSharedPtr<SNodePanel>(Panel);
	const FVector2f Local = Last.Geometry.AbsoluteToLocal(ScreenPosition);
	OutGraphPosition = NodePanel->PanelCoordToGraphCoord(Local);
	return true;
}

void FBangoEntryDragOp::OnDrop(bool bDropWasHandled, const FPointerEvent& MouseEvent)
{
	using namespace BangoEntryDragRowPrivate;
	if (const TSharedPtr<SBangoEntryDragRow> Row = Source.Pin())
	{
		Row->SetDragging(false);
	}
	SBangoEntryDragRow::ClearDropPlace();
	// Let go where nothing took it: on the bare graph, it becomes a node there.
	UBangoEdGraphNode* From = Cast<UBangoEdGraphNode>(GraphNode.Get());
	const TSharedPtr<SGraphNode> NodeWidget = Node.Pin();
	FVector2f GraphPosition = FVector2f::ZeroVector;
	if (!bDropWasHandled && From && NodeWidget.IsValid()
		&& GetBareGraphPosition(NodeWidget->GetOwnerPanel(), FVector2f(MouseEvent.GetScreenSpacePosition()), GraphPosition))
	{
		FString Error;
		UBangoEdGraphNode* Made = Kind == EBangoEntryDragKind::Statement
			? From->MoveEntryStatementToGraph(Entry, Index, GraphPosition, Error)
			: From->MoveEntryToGraph(Entry, GraphPosition, Error);
		if (!Made)
		{
			ReportError(Error);
		}
	}
	FDragDropOperation::OnDrop(bDropWasHandled, MouseEvent);
}

// ---- The row ----

void SBangoEntryDragRow::Construct(const FArguments& InArgs)
{
	Kind = InArgs._Kind;
	GraphNode = InArgs._GraphNode;
	Entry = InArgs._Entry;
	Index = InArgs._Index;
	Style = InArgs._Style.WithDefaults();
	MakeDragVisual = InArgs._MakeDragVisual;
	OnRightClick = InArgs._OnRightClick;
	ExtraCanDrop = InArgs._CanDrop;
	const UBangoEdGraphNode* Node = GetBangoNode();
	// The default entry stays last: it isn't dragged.
	bCanDrag = InArgs._bCanDrag && Node && !(Kind == EBangoEntryDragKind::Entry && Node->IsDefaultEntry(Entry));
	// The first entry has a gap row above it too (the place before it); every row has one below.
	bGapAbove = Kind == EBangoEntryDragKind::Entry && Entry == 0;
	DragLabel = !InArgs._DragLabel.IsEmpty() ? InArgs._DragLabel
		: Kind == EBangoEntryDragKind::Statement ? LOCTEXT("MoveLine", "Move line")
		: FText::Format(LOCTEXT("MoveEntry", "Move entry {0}"), FText::AsNumber(Entry + 1));
	EdgeOffset = InArgs._EdgeOffset.Get(Kind == EBangoEntryDragKind::Statement ? Style.StatementIndent : -Bango::NodePins::EdgeInset);
	GripToolTip = !InArgs._GripToolTip.IsEmpty() ? InArgs._GripToolTip : LOCTEXT("Grip", "Drag to move it");
	const bool bControls = InArgs._bShowsControls;
	BangoEntryDragRowPrivate::LiveRows.Add(SharedThis(this));

	const auto PlaceAbove = [this]() { const TSharedPtr<FBangoEntryDragOp> Op = GetActiveDrag(); return Op.IsValid() ? GetPlace(Op->Kind, true) : FBangoEntryDropPlace(); };
	const auto PlaceBelow = [this]() { const TSharedPtr<FBangoEntryDragOp> Op = GetActiveDrag(); return Op.IsValid() ? GetPlace(Op->Kind, false) : FBangoEntryDropPlace(); };
	const auto SourcePlace = [this]() { const TSharedPtr<FBangoEntryDragOp> Op = GetActiveDrag(); return Op.IsValid() ? Op->GetSourcePlace() : FBangoEntryDropPlace(); };
	const auto NoNodePlace = []() { return FBangoEntryDropPlace(); };
	const auto NodePlaceBelow = [this]() { return GetNodeGapPlace(); };

	// The space above (the first entry only), the row, and the space below it (each a gap row: its drop gap drawn
	// while a drag is going). While it's dragged, the row is hidden but keeps its size, and a drop gap fills it
	// (dropping there changes nothing).
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (bGapAbove)
	{
		Box->AddSlot()
		.AutoHeight()
		[
			MakeDropGap([this]() { return ShowsGap(true); }, PlaceAbove, NoNodePlace, Style)
		];
	}
	const bool bTrash = InArgs._bShowsTrash && bCanDrag;
	Box->AddSlot()
	.AutoHeight()
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return bDragging ? EVisibility::Hidden : EVisibility::Visible; })
			[
				// An entry's header first (its controls on it), then the rest.
				Kind == EBangoEntryDragKind::Entry && InArgs._Header.IsValid()
					? StaticCastSharedRef<SWidget>(SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							bControls ? MakeHeaderWithControls(InArgs._Header.ToSharedRef()) : InArgs._Header.ToSharedRef()
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							InArgs._Content.Widget
						])
					: InArgs._Content.Widget
			]
		]
		// A statement's controls: a column outside the node at its left.
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Fill)
		.Padding(-(Style.ButtonSize + Style.ControlsGap + EdgeOffset), 0, 0, 0)
		[
			Kind == EBangoEntryDragKind::Statement && bControls ? MakeStatementColumn() : SNullWidget::NullWidget
		]
		+ SOverlay::Slot()
		[
			MakeDropGapFill([this]() { return bDragging; }, SourcePlace, NoNodePlace, Style)
		]
		// While it's dragged, the trash, outside the node at its left (TrashGap from the row): dropping it there removes it.
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Center)
		.Padding(-(Style.TrashGap + Style.TrashSize), 0, 0, 0)
		[
			bTrash
				? StaticCastSharedRef<SWidget>(SNew(SBox)
					.Visibility_Lambda([this]() { return bDragging ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						SNew(BangoEntryDragRowPrivate::SBangoEntryTrashTarget)
						.Row(SharedThis(this))
						.OnTrash([this]() { Trash(); })
						.Style(Style)
					])
				: SNullWidget::NullWidget
		]
	];
	Box->AddSlot()
	.AutoHeight()
	[
		MakeGapRow(MakeDropGap([this]() { return ShowsGap(false); }, PlaceBelow, NodePlaceBelow, Style),
			// A statement's insert here, after it, over its gap row (and the decorator's own GapBelow).
			Kind == EBangoEntryDragKind::Statement && InArgs._bShowsInsert
				? TSharedPtr<SWidget>(SNew(SOverlay)
					+ SOverlay::Slot()
					[
						InArgs._GapBelow.IsValid() ? InArgs._GapBelow.ToSharedRef() : SNullWidget::NullWidget
					]
					+ SOverlay::Slot()
					[
						MakeInsertHere(SharedThis(this), GraphNode, Entry, Index + 1, EdgeOffset, Style)
					])
				: InArgs._GapBelow)
	];
	ChildSlot
	[
		Box
	];
}

bool SBangoEntryDragRow::AreControlsShown(const TSharedPtr<const SWidget>& Widget)
{
	const bool bPlaying = GEditor && GEditor->PlayWorld;
	if (bPlaying || !Widget.IsValid() || !BangoEntryDragRowPrivate::IsOwningNodeSelected(Widget))
	{
		return false;
	}
	// Not zoomed out (Medium detail and further, v0.247): they're only for editing.
	const TSharedPtr<SGraphNode> OwningNode = FindOwningNode(Widget);
	return !OwningNode.IsValid() || OwningNode->GetCurrentLOD() > EGraphRenderingLOD::MediumDetail;
}

TSharedRef<SWidget> SBangoEntryDragRow::MakeControlButton(const FSlateBrush* Icon, const FText& ToolTipText, TFunction<void()> OnClicked, float IconSize,
	const FBangoEntryDragStyle& InStyle)
{
	TSharedPtr<SButton> Button;
	SAssignNew(Button, SButton)
		.Cursor(EMouseCursor::Default)
		.ButtonStyle(InStyle.ControlButtonStyle)
		.ContentPadding(0)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.ToolTipText(ToolTipText)
		[
			SNew(SImage)
			.Image(Icon)
			.DesiredSizeOverride(FVector2D(IconSize, IconSize))
			.ColorAndOpacity(InStyle.ControlIconColor)
		];
	// Clicking one selects its node first, so the controls stay shown on the node drawn again after the change.
	const TWeakPtr<SButton> WeakButton = Button;
	Button->SetOnClicked(FOnClicked::CreateLambda([OnClicked, WeakButton]()
	{
		BangoEntryDragRowPrivate::SelectOwningNode(WeakButton.Pin());
		if (OnClicked)
		{
			OnClicked();
		}
		return FReply::Handled();
	}));
	return Button.ToSharedRef();
}

TSharedRef<SWidget> SBangoEntryDragRow::MakeStatementColumn()
{
	const UBangoEdGraphNode* Node = GetBangoNode();
	const bool bOff = Node && Node->IsEntryInRow(Entry) && Node->EntryRows[Entry].Statements.IsValidIndex(Index) && Node->EntryRows[Entry].Statements[Index].bDisabled;
	const TWeakObjectPtr<UEdGraphNode> WeakNode = GraphNode;
	const int32 InEntry = Entry;
	const int32 InIndex = Index;
	const TSharedRef<SWidget> Toggle = MakeControlButton(bOff ? Style.DisabledIcon : Style.EnabledIcon,
		bOff ? LOCTEXT("Statement_Enable", "Enable") : LOCTEXT("Statement_Disable", "Disable (it's skipped)"),
		[WeakNode, InEntry, InIndex, bOff]()
		{
			FString Error;
			UBangoEdGraphNode* ToChange = Cast<UBangoEdGraphNode>(WeakNode.Get());
			if (ToChange && !ToChange->SetEntryStatementDisabled(InEntry, InIndex, !bOff, Error))
			{
				BangoEntryDragRowPrivate::ReportError(Error);
			}
		}, Style.ButtonSize, Style);
	const TWeakPtr<SWidget> WeakThis = SharedThis(this);
	// As tall as the row (ColumnInset in from its top and bottom), ButtonSize wide, ControlsGap left of the node's edge;
	// its holder covers the way on to the row, so the pointer can cross. Hidden while the row's dragged.
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetNoBrush())
		.Padding(FMargin(0, 0, FMath::Max(0.0f, Style.ControlsGap + EdgeOffset), 0))
		.Cursor(EMouseCursor::Default)
		.Visibility_Lambda([this, WeakThis]()
		{
			return !bDragging && AreControlsShown(WeakThis.Pin()) ? EVisibility::Visible : EVisibility::Collapsed;
		})
		[
			SNew(SBox)
			.WidthOverride(Style.ButtonSize)
			.Padding(0, Style.ColumnInset, 0, Style.ColumnInset)
			[
				bCanDrag
					? MakeGrip(WeakThis, GripToolTip, /*bFullHeight*/ true, Toggle, Style.ButtonSize, Style)
					: StaticCastSharedRef<SWidget>(SNew(SBox).VAlign(VAlign_Center).HeightOverride(Style.ButtonSize)[Toggle])
			]
		];
}

TSharedRef<SWidget> SBangoEntryDragRow::MakeHeaderWithControls(const TSharedRef<SWidget>& Header)
{
	const UBangoEdGraphNode* Node = GetBangoNode();
	const bool bOff = Node && Node->EntryDisabled.IsValidIndex(Entry) && Node->EntryDisabled[Entry];
	const TWeakObjectPtr<UEdGraphNode> WeakNode = GraphNode;
	const int32 InEntry = Entry;
	const TSharedRef<SWidget> Toggle = MakeControlButton(bOff ? Style.DisabledIcon : Style.EnabledIcon,
		bOff ? LOCTEXT("Entry_Enable", "Enable the entry") : LOCTEXT("Entry_Disable", "Disable the entry (it's left out)"),
		[WeakNode, InEntry, bOff]()
		{
			if (UBangoEdGraphNode* ToChange = Cast<UBangoEdGraphNode>(WeakNode.Get()))
			{
				ToChange->SetEntryDisabled(InEntry, !bOff);
			}
		}, Style.ButtonSize, Style);

	// The toggle, then (not for the default, which stays last) the grab handle, its right edge ControlsGap left of
	// the node's edge, as a statement's column's is; vertically centred on the header. Their holder reaches
	// ControlsHoverMargin past them each side, and on to the row, so the pointer can cross.
	const float GripRoom = bCanDrag ? Style.ButtonSpacing + Style.ButtonSize : 0.0f;
	const float ControlsWidth = Style.ButtonSize + GripRoom;
	const float ToRow = FMath::Max(0.0f, Style.ControlsGap + EdgeOffset);
	const float Reach = ControlsWidth + Style.ControlsGap + EdgeOffset + Style.ControlsHoverMargin;
	TSharedPtr<SOverlay> HeaderOverlay;
	SAssignNew(HeaderOverlay, SOverlay)
		+ SOverlay::Slot()
		[
			Header
		];
	const TWeakPtr<SWidget> WeakHeader = HeaderOverlay;
	HeaderOverlay->AddSlot()
	.HAlign(HAlign_Left)
	.VAlign(VAlign_Center)
	.Padding(-Reach, 0, 0, 0)
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetNoBrush())
		.Padding(FMargin(Style.ControlsHoverMargin, 0, ToRow + Style.ControlsHoverMargin, 0))
		.Cursor(EMouseCursor::Default)
		.Visibility_Lambda([this, WeakHeader]()
		{
			return !bDragging && AreControlsShown(WeakHeader.Pin()) ? EVisibility::Visible : EVisibility::Collapsed;
		})
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox)
				.WidthOverride(Style.ButtonSize)
				.HeightOverride(Style.ButtonSize)
				[
					Toggle
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Fill)
			.Padding(bCanDrag ? Style.ButtonSpacing : 0.0f, 0, 0, 0)
			[
				bCanDrag
					? StaticCastSharedRef<SWidget>(SNew(SBox)
						.WidthOverride(Style.ButtonSize)
						[
							MakeGrip(WeakHeader, GripToolTip, /*bFullHeight*/ true, nullptr, Style.ButtonSize, Style)
						])
					: SNullWidget::NullWidget
			]
		]
	];
	return HeaderOverlay.ToSharedRef();
}

TSharedRef<SWidget> SBangoEntryDragRow::MakeInsertHere(const TWeakPtr<SWidget>& Owner, const TWeakObjectPtr<UEdGraphNode>& InGraphNode, int32 InEntry, int32 At,
	float InEdgeOffset, const FBangoEntryDragStyle& InStyle)
{
	// The decorator's new statement, made when it's clicked (with a new line ID, say); its tooltip asked once, when first shown.
	const auto Insert = [InGraphNode, InEntry, At]()
	{
		UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(InGraphNode.Get());
		const TSharedPtr<IBangoNodeDecorator> Decorator = Node ? Node->GetNodeDecorator() : nullptr;
		if (!Decorator.IsValid())
		{
			return;
		}
		const FBangoNodeDecoratorContext Context = Node->MakeDecoratorContext();
		const FString Statement = Decorator->MakeNewStatement(Context, InEntry, At);
		FString Error;
		if (!Statement.IsEmpty() && !Node->InsertEntryStatement(InEntry, At, Statement, Error))
		{
			BangoEntryDragRowPrivate::ReportError(Error);
		}
	};
	const TSharedRef<TOptional<FText>> Tip = MakeShared<TOptional<FText>>();
	const auto GetTip = [InGraphNode, InEntry, At, Tip]()
	{
		if (!Tip->IsSet())
		{
			const UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(InGraphNode.Get());
			const TSharedPtr<IBangoNodeDecorator> Decorator = Node ? Node->GetNodeDecorator() : nullptr;
			FText Text = Decorator.IsValid() ? Decorator->GetInsertStatementTooltip(Node->MakeDecoratorContext(), InEntry, At) : FText::GetEmpty();
			*Tip = Text.IsEmpty() ? LOCTEXT("InsertHere", "Insert one here") : Text;
		}
		return Tip->GetValue();
	};

	// InsertButtonHeight tall, centred on the gap row (it overhangs it, asking for no room: a graph node doesn't
	// clip), in the controls' column; shown with the controls, but not while a row's dragged (the drop gaps show then).
	const float Overhang = (InStyle.InsertButtonHeight - InStyle.RowGapSpace) * 0.5f;
	TSharedRef<SWidget> Button = MakeControlButton(InStyle.InsertIcon, FText::GetEmpty(), Insert, InStyle.InsertButtonHeight, InStyle);
	Button->SetToolTipText(TAttribute<FText>::CreateLambda(GetTip));
	return SNew(SBox)
		.HeightOverride(InStyle.RowGapSpace)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			.HAlign(HAlign_Left)
			.VAlign(VAlign_Fill)
			.Padding(-(InStyle.ButtonSize + InStyle.ControlsGap + InEdgeOffset), -Overhang, 0, -Overhang)
			[
				SNew(SBox)
				.WidthOverride(InStyle.ButtonSize)
				.HeightOverride(InStyle.InsertButtonHeight)
				.Visibility_Lambda([Owner]()
				{
					return AreControlsShown(Owner.Pin()) && !FSlateApplication::Get().IsDragDropping() ? EVisibility::Visible : EVisibility::Hidden;
				})
				[
					Button
				]
			]
		];
}

TSharedRef<SWidget> SBangoEntryDragRow::MakeFirstStatementGap(const TWeakPtr<SWidget>& Owner, UEdGraphNode* InGraphNode, int32 InEntry,
	const FBangoEntryDragStyle& InStyle, bool bShowsInsert)
{
	const FBangoEntryDragStyle GapStyle = InStyle.WithDefaults();
	FBangoEntryDropPlace FirstLine;
	FirstLine.Kind = EBangoEntryDragKind::Statement;
	FirstLine.Entry = InEntry;
	FirstLine.Index = 0;
	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			MakePlaceGap(Owner, FirstLine, EBangoEntryDragKind::Statement, GapStyle)
		]
		+ SOverlay::Slot()
		[
			bShowsInsert ? MakeInsertHere(Owner, InGraphNode, InEntry, 0, GapStyle.StatementIndent, GapStyle) : SNullWidget::NullWidget
		];
}

SBangoEntryDragRow::~SBangoEntryDragRow()
{
	BangoEntryDragRowPrivate::LiveRows.RemoveAll([this](const TWeakPtr<SBangoEntryDragRow>& Row) { return !Row.IsValid() || Row.Pin().Get() == this; });
}

UBangoEdGraphNode* SBangoEntryDragRow::GetBangoNode() const
{
	return Cast<UBangoEdGraphNode>(GraphNode.Get());
}

TSharedPtr<SGraphNode> SBangoEntryDragRow::FindOwningNode(const TSharedPtr<const SWidget>& Widget)
{
	for (TSharedPtr<const SWidget> Current = Widget; Current.IsValid(); Current = Current->GetParentWidget())
	{
		if (BangoEntryDragRowPrivate::IsGraphNodeWidget(*Current))
		{
			return StaticCastSharedPtr<SGraphNode>(ConstCastSharedPtr<SWidget>(Current));
		}
	}
	return nullptr;
}

void SBangoEntryDragRow::ClearDropPlace()
{
	BangoEntryDragRowPrivate::PickedPlace = FBangoEntryDropPlace();
	BangoEntryDragRowPrivate::Picker.Reset();
}

TSharedRef<SWidget> SBangoEntryDragRow::MakeGapRow(TSharedRef<SWidget> DropGap, const TSharedPtr<SWidget>& Content)
{
	if (!Content.IsValid())
	{
		return DropGap;
	}
	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			DropGap
		]
		+ SOverlay::Slot()
		[
			Content.ToSharedRef()
		];
}

TSharedRef<SWidget> SBangoEntryDragRow::MakeDropGap(TFunction<bool()> IsShown, TFunction<FBangoEntryDropPlace()> GetGapPlace,
	TFunction<FBangoEntryDropPlace()> GetNodeGapPlace, const FBangoEntryDragStyle& InStyle)
{
	// Its space always kept; the gap drawn in its middle while it's shown.
	return SNew(SBox)
		.HeightOverride(InStyle.RowGapSpace)
		.VAlign(VAlign_Center)
		.Visibility(EVisibility::HitTestInvisible)
		[
			MakeDropGapFill(MoveTemp(IsShown), MoveTemp(GetGapPlace), MoveTemp(GetNodeGapPlace), InStyle, InStyle.DropGapHeight)
		];
}

TSharedRef<SWidget> SBangoEntryDragRow::MakeDropGapFill(TFunction<bool()> IsShown, TFunction<FBangoEntryDropPlace()> GetGapPlace,
	TFunction<FBangoEntryDropPlace()> GetNodeGapPlace, const FBangoEntryDragStyle& InStyle, float Height)
{
	using namespace BangoEntryDragRowPrivate;
	const FBangoEntryDragStyle GapStyle = InStyle;
	TSharedRef<SBorder> Fill = SNew(SBorder)
		.BorderImage(GapStyle.GapBrush)
		.BorderBackgroundColor_Lambda([GetGapPlace, GetNodeGapPlace, GapStyle]()
		{
			// A node dragged here: bright, or red where it can't go.
			if (GetNodeGapPlace && IsNodeDragPlace(GetNodeGapPlace()))
			{
				return FSlateColor(NodeDrag.bAllowed ? GapStyle.GapColor.CopyWithNewOpacity(GapStyle.PickedGapOpacity) : GapStyle.RefusedGapColor);
			}
			// Brighter where the pointer picks.
			const bool bPicked = PickedPlace.IsSet() && GetGapPlace() == PickedPlace;
			return FSlateColor(GapStyle.GapColor.CopyWithNewOpacity(bPicked ? GapStyle.PickedGapOpacity : GapStyle.GapOpacity));
		})
		.Padding(0)
		.Visibility_Lambda([IsShown, GetNodeGapPlace]()
		{
			const bool bNodeHere = GetNodeGapPlace && IsNodeDragPlace(GetNodeGapPlace());
			return IsShown() || bNodeHere ? EVisibility::HitTestInvisible : EVisibility::Hidden;
		});
	if (Height > 0.0f)
	{
		Fill->SetContent(SNew(SBox).HeightOverride(Height));
	}
	return Fill;
}

bool SBangoEntryDragRow::CanComeTo(const FBangoEntryDragOp& Op, const TSharedPtr<SGraphNode>& Node)
{
	if (!Node.IsValid())
	{
		return false;
	}
	Op.bOverSourceNode = Op.Node.Pin() == Node;
	if (Op.bOverSourceNode)
	{
		return true;
	}
	// Another node: of the same graph; for an entry, of the same command; for a statement, one with entries (its
	// rows say whether they hold it).
	const UBangoEdGraphNode* From = Cast<UBangoEdGraphNode>(Op.GraphNode.Get());
	const UBangoEdGraphNode* To = Cast<UBangoEdGraphNode>(Node->GetNodeObj());
	if (!Op.bCanLeaveNode || !From || !To || !To->IsEntries() || From->GetGraph() != To->GetGraph())
	{
		return false;
	}
	return Op.Kind == EBangoEntryDragKind::Statement || To->Layout.CallName.Equals(From->Layout.CallName, ESearchCase::CaseSensitive);
}

bool SBangoEntryDragRow::IsSourcePlace(const FBangoEntryDragOp& Op, const FBangoEntryDropPlace& Place)
{
	// Right above the dragged row, or right below it: either way it stays where it is.
	const FBangoEntryDropPlace Source = Op.GetSourcePlace();
	if (Place.Kind != Source.Kind || Place.Node != Source.Node || !Place.IsSet())
	{
		return false;
	}
	if (Op.Kind == EBangoEntryDragKind::Statement)
	{
		return Place.Entry == Source.Entry && (Place.Index == Source.Index || Place.Index == Source.Index + 1);
	}
	return Place.Entry == Source.Entry || Place.Entry == Source.Entry + 1;
}

TSharedRef<SWidget> SBangoEntryDragRow::MakePlaceGap(const TWeakPtr<SWidget>& Owner, const FBangoEntryDropPlace& InPlace, EBangoEntryDragKind ForKind,
	const FBangoEntryDragStyle& InStyle)
{
	// The place, in Owner's node.
	const auto GetGapPlace = [Owner, InPlace]()
	{
		FBangoEntryDropPlace Place = InPlace;
		const TSharedPtr<SWidget> Pinned = Owner.Pin();
		Place.Node = Pinned.IsValid() ? FindOwningNode(Pinned).Get() : nullptr;
		return Place;
	};
	// The drag going on now, if it's of ForKind and may come to Owner's node.
	const auto IsShown = [Owner, ForKind, GetGapPlace]()
	{
		if (!FSlateApplication::Get().IsDragDropping())
		{
			return false;
		}
		const TSharedPtr<FDragDropOperation> Dragging = FSlateApplication::Get().GetDragDroppingContent();
		if (!Dragging.IsValid() || !Dragging->IsOfType<FBangoEntryDragOp>())
		{
			return false;
		}
		const TSharedPtr<FBangoEntryDragOp> Op = StaticCastSharedPtr<FBangoEntryDragOp>(Dragging);
		const TSharedPtr<SWidget> Pinned = Owner.Pin();
		const TSharedPtr<SGraphNode> Node = Pinned.IsValid() ? FindOwningNode(Pinned) : nullptr;
		return Op->Kind == ForKind && CanComeTo(*Op, Node) && !IsSourcePlace(*Op, GetGapPlace());
	};
	// A node dragged on the graph goes in as a statement.
	const auto GetNodeGapPlace = [ForKind, GetGapPlace]() { return ForKind == EBangoEntryDragKind::Statement ? GetGapPlace() : FBangoEntryDropPlace(); };
	return MakeDropGap(IsShown, GetGapPlace, GetNodeGapPlace, InStyle.WithDefaults());
}

TSharedRef<SWidget> SBangoEntryDragRow::MakeGrip(const TWeakPtr<SWidget>& Owner, const FText& ToolTipText, bool bFullHeight,
	const TSharedPtr<SWidget>& Middle, float MiddleSize, const FBangoEntryDragStyle& InStyle)
{
	const FBangoEntryDragStyle GripStyle = InStyle.WithDefaults();
	const auto MakeGripImage = [&GripStyle]()
	{
		return SNew(SImage)
			.Image(GripStyle.GripImage)
			.DesiredSizeOverride(FVector2D(16, 16))
			.ColorAndOpacity(GripStyle.GripColor);
	};
	const bool bHasMiddle = bFullHeight && Middle.IsValid();

	TSharedRef<SWidget> Grip = MakeGripImage();
	if (bHasMiddle)
	{
		// A grip in the middle of the top third and of the bottom third; the middle (Middle's room) left to it.
		Grip = SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				MakeGripImage()
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox)
				.HeightOverride(MiddleSize)
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				MakeGripImage()
			];
	}
	if (bFullHeight)
	{
		// A bar as tall as its slot, the grip (or grips) on it.
		Grip = SNew(SBorder)
			.BorderImage(GripStyle.GripBarBrush)
			.BorderBackgroundColor(GripStyle.GripBarColor)
			.HAlign(bHasMiddle ? HAlign_Fill : HAlign_Center)
			.VAlign(bHasMiddle ? VAlign_Fill : VAlign_Center)
			.Padding(0)
			[
				Grip
			];
	}

	// A full-height bar is as wide as its slot; just the grip is GripWidth.
	const TSharedRef<SWidget> Handle = SNew(SBox)
		.WidthOverride(bFullHeight ? FOptionalSize() : FOptionalSize(GripStyle.GripWidth))
		.HAlign(bFullHeight ? HAlign_Fill : HAlign_Center)
		.VAlign(bFullHeight ? VAlign_Fill : VAlign_Center)
		.Cursor(EMouseCursor::GrabHand)
		.ToolTipText(ToolTipText)
		.Visibility_Lambda([Owner]()
		{
			const TSharedPtr<SWidget> Pinned = Owner.Pin();
			return Pinned.IsValid() && BangoEntryDragRowPrivate::IsOwningNodeSelected(Pinned) ? EVisibility::Visible : EVisibility::Hidden;
		})
		[
			Grip
		];
	if (!bHasMiddle)
	{
		return Handle;
	}
	// Middle over the bar's middle.
	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			Handle
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.HeightOverride(MiddleSize)
			.Cursor(EMouseCursor::Default)
			[
				Middle.ToSharedRef()
			]
		];
}

FBangoEntryDropPlace SBangoEntryDragRow::GetPlace(EBangoEntryDragKind ForKind, bool bAbove) const
{
	const UBangoEdGraphNode* Node = GetBangoNode();
	FBangoEntryDropPlace Place;
	Place.Kind = ForKind;
	Place.Node = FindOwningNode(SharedThis(this)).Get();
	if (!Node)
	{
		return FBangoEntryDropPlace();
	}
	if (ForKind == EBangoEntryDragKind::Statement)
	{
		if (Kind == EBangoEntryDragKind::Statement)
		{
			// Before this line, or after it.
			Place.Entry = Entry;
			Place.Index = bAbove ? Index : Index + 1;
		}
		else if (Node->IsEntryInRow(Entry))
		{
			// An entry's: first in it, or last.
			Place.Entry = Entry;
			Place.Index = bAbove ? 0 : Node->EntryRows[Entry].Statements.Num();
		}
	}
	else if (Kind == EBangoEntryDragKind::Entry)
	{
		// Before this entry, or after it.
		Place.Entry = bAbove ? Entry : Entry + 1;
	}
	return Place; // a line's row has no place for an entry: unset
}

FBangoEntryDropPlace SBangoEntryDragRow::GetNodeGapPlace() const
{
	// A statement's gap below is the place after it; an entry's gaps aren't statement places.
	return Kind == EBangoEntryDragKind::Statement ? GetPlace(EBangoEntryDragKind::Statement, false) : FBangoEntryDropPlace();
}

bool SBangoEntryDragRow::HasRoomFor(const FBangoEntryDragOp& Op) const
{
	const UBangoEdGraphNode* Node = GetBangoNode();
	FBangoEntryHold Hold;
	if (!Node || !Node->IsEntryInRow(Entry) || !Node->GetEntryHold(Hold))
	{
		return false;
	}
	if (Op.bOverSourceNode && Op.Entry == Entry)
	{
		return true; // within its own entry
	}
	if (!Op.bOverSourceNode)
	{
		// From another node: this node's entries must hold its command.
		const UBangoEdGraphNode* From = Cast<UBangoEdGraphNode>(Op.GraphNode.Get());
		if (!From || !From->IsEntryInRow(Op.Entry) || !From->EntryRows[Op.Entry].Statements.IsValidIndex(Op.Index))
		{
			return false;
		}
		FBangoGraphNode AsNode;
		AsNode.Kind = From->EntryRows[Op.Entry].Statements[Op.Index].GetKind();
		AsNode.Text = From->EntryRows[Op.Entry].Statements[Op.Index].Text;
		const FString Name = Bango::GetNodeCommandName(AsNode);
		if (!Hold.Commands.ContainsByPredicate([&Name](const FString& Held) { return Held.Equals(Name, ESearchCase::CaseSensitive); }))
		{
			return false;
		}
	}
	return Hold.bMany || Node->EntryRows[Entry].Statements.Num() == 0;
}

bool SBangoEntryDragRow::CanTake(const FBangoEntryDragOp& Op, bool bAbove) const
{
	const UBangoEdGraphNode* Node = GetBangoNode();
	if (!Node || !Node->IsEntries() || !Node->CaseValues.IsValidIndex(Entry))
	{
		return false;
	}
	bool bTakes = false;
	if (Kind == EBangoEntryDragKind::Statement)
	{
		// A line or option: above or below this one. Not onto itself, nor where it already is.
		const bool bSame = Op.bOverSourceNode && Op.Entry == Entry
			&& (Op.Index == Index || (bAbove && Op.Index == Index - 1) || (!bAbove && Op.Index == Index + 1));
		bTakes = Op.Kind == EBangoEntryDragKind::Statement && !bSame && HasRoomFor(Op);
	}
	else if (Op.Kind == EBangoEntryDragKind::Statement)
	{
		// Over an entry's own row (its lines take their own): first in it from its top half, last from its bottom
		// half; anywhere over an empty entry, as its first line. Not where it already is.
		const int32 Count = Node->IsEntryInRow(Entry) ? Node->EntryRows[Entry].Statements.Num() : 0;
		const bool bAlreadyThere = Op.bOverSourceNode && Op.Entry == Entry && Count > 0 && (bAbove ? Op.Index == 0 : Op.Index == Count - 1);
		bTakes = Node->IsEntryInRow(Entry) && !bAlreadyThere && HasRoomFor(Op);
	}
	else if (!(Node->IsDefaultEntry(Entry) && !bAbove)) // nothing goes below the default
	{
		if (!Op.bOverSourceNode)
		{
			bTakes = true; // from another node: anywhere above the default (the node it goes to says if it can't)
		}
		else
		{
			// Where it would end up, counted without it: not where it is now.
			const int32 LastMovable = Node->CaseValues.Num() - 1 - (Node->HasDefaultEntry() ? 1 : 0);
			int32 To = bAbove ? Entry : Entry + 1;
			if (Op.Entry < To)
			{
				--To;
			}
			bTakes = FMath::Min(To, LastMovable) != Op.Entry;
		}
	}
	return bTakes && (!ExtraCanDrop || ExtraCanDrop(Op, bAbove));
}

void SBangoEntryDragRow::TakeDrop(const FBangoEntryDragOp& Op, bool bAbove)
{
	using namespace BangoEntryDragRowPrivate;
	UBangoEdGraphNode* Node = GetBangoNode();
	UBangoEdGraphNode* From = Cast<UBangoEdGraphNode>(Op.GraphNode.Get());
	if (!Node || !From)
	{
		return;
	}
	SelectOwningNode(SharedThis(this));
	FString Error;
	bool bDone = true;
	const int32 Count = Node->IsEntryInRow(Entry) ? Node->EntryRows[Entry].Statements.Num() : 0;
	if (Op.Kind == EBangoEntryDragKind::Statement)
	{
		// Where it goes, counted with it still there: before this line or after it; first or last in this entry.
		int32 To = Kind == EBangoEntryDragKind::Statement ? (bAbove ? Index : Index + 1) : (bAbove ? 0 : Count);
		if (Op.bOverSourceNode)
		{
			if (Op.Entry == Entry && Op.Index < To)
			{
				--To; // MoveEntryStatement counts without it
			}
			if (Op.Entry == Entry && Op.Index == To)
			{
				return;
			}
			bDone = Node->MoveEntryStatement(Op.Entry, Op.Index, Entry, To, Error);
		}
		else
		{
			bDone = From->MoveEntryStatementToNode(Op.Entry, Op.Index, Node, Entry, To, Error);
		}
	}
	else
	{
		int32 To = bAbove ? Entry : Entry + 1;
		if (Op.bOverSourceNode && Op.Entry < To)
		{
			--To; // counted without it
		}
		if (Op.bOverSourceNode && To == Op.Entry)
		{
			return;
		}
		bDone = From->MoveEntryToNode(Op.Entry, Node, To, Error);
	}
	if (!bDone)
	{
		ReportError(Error);
	}
}

void SBangoEntryDragRow::Trash()
{
	UBangoEdGraphNode* Node = GetBangoNode();
	if (!Node)
	{
		return;
	}
	FString Error;
	if (Kind == EBangoEntryDragKind::Statement)
	{
		if (!Node->RemoveEntryStatement(Entry, Index, Error))
		{
			BangoEntryDragRowPrivate::ReportError(Error);
		}
	}
	else
	{
		Node->RemoveSwitchCase(Entry);
	}
}

TSharedPtr<FBangoEntryDragOp> SBangoEntryDragRow::GetActiveDrag() const
{
	if (!FSlateApplication::Get().IsDragDropping())
	{
		return nullptr;
	}
	const TSharedPtr<FDragDropOperation> Dragging = FSlateApplication::Get().GetDragDroppingContent();
	if (!Dragging.IsValid() || !Dragging->IsOfType<FBangoEntryDragOp>())
	{
		return nullptr;
	}
	const TSharedPtr<FBangoEntryDragOp> Op = StaticCastSharedPtr<FBangoEntryDragOp>(Dragging);
	return IsThisNodes(*Op) ? Op : nullptr;
}

TSharedPtr<FBangoEntryDragOp> SBangoEntryDragRow::GetEventDrag(const FDragDropEvent& DragDropEvent) const
{
	const TSharedPtr<FBangoEntryDragOp> Op = DragDropEvent.GetOperationAs<FBangoEntryDragOp>();
	return Op.IsValid() && IsThisNodes(*Op) ? Op : nullptr;
}

bool SBangoEntryDragRow::IsThisNodes(const FBangoEntryDragOp& Op) const
{
	return CanComeTo(Op, FindOwningNode(SharedThis(this)));
}

bool SBangoEntryDragRow::ShowsGap(bool bAbove) const
{
	const TSharedPtr<FBangoEntryDragOp> Op = GetActiveDrag();
	return Op.IsValid() && ShowsGapFor(*Op, bAbove);
}

bool SBangoEntryDragRow::ShowsGapFor(const FBangoEntryDragOp& Op, bool bAbove) const
{
	if (bDragging || (bAbove && !bGapAbove))
	{
		return false; // the dragged row shows its own gap (its fill); a row has a gap above only if it's the first entry
	}
	// A line or option: the places shown are its lines' own (an empty entry's is MakePlaceGap's, under its header).
	if (Kind == EBangoEntryDragKind::Entry && Op.Kind == EBangoEntryDragKind::Statement)
	{
		return false;
	}
	const FBangoEntryDropPlace Place = GetPlace(Op.Kind, bAbove);
	return Place.IsSet() && !IsSourcePlace(Op, Place) && CanTake(Op, bAbove);
}

bool SBangoEntryDragRow::IsInTopHalf(const FGeometry& MyGeometry, const FVector2f& ScreenPosition) const
{
	// The top or bottom half of its content (the gaps it keeps left out).
	const FVector2f Local = MyGeometry.AbsoluteToLocal(ScreenPosition);
	const float GapAbove = bGapAbove ? Style.RowGapSpace : 0.0f;
	const float ContentHeight = MyGeometry.GetLocalSize().Y - GapAbove - Style.RowGapSpace;
	return (Local.Y - GapAbove) < ContentHeight * 0.5f;
}

bool SBangoEntryDragRow::PickPlace(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent, FBangoEntryDropPlace& OutPlace, bool& bOutAbove) const
{
	// The event's drag (during the drop, Slate has already ended it, so GetActiveDrag can't be used here).
	const TSharedPtr<FBangoEntryDragOp> Op = GetEventDrag(DragDropEvent);
	if (!Op.IsValid())
	{
		return false; // not ours, or one that can't come here
	}
	if (bDragging)
	{
		// Over the dragged row's own gap: where it is (dropping changes nothing).
		OutPlace = Op->GetSourcePlace();
		bOutAbove = true;
		return true;
	}
	bOutAbove = IsInTopHalf(MyGeometry, FVector2f(DragDropEvent.GetScreenSpacePosition()));
	if (!CanTake(*Op, bOutAbove))
	{
		return false;
	}
	OutPlace = GetPlace(Op->Kind, bOutAbove);
	return OutPlace.IsSet();
}

FReply SBangoEntryDragRow::OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Seen on the way down, outermost first (the node clears its menu target, then an entry's row sets it, then a
	// line's row in it): the innermost row under the pointer is what's kept. A part taking the click doesn't hide it.
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		if (const UBangoEdGraphNode* Node = GetBangoNode())
		{
			Node->MenuTargetEntry = Entry;
			Node->MenuTargetStatement = Kind == EBangoEntryDragKind::Statement ? Index : INDEX_NONE;
		}
		if (OnRightClick)
		{
			OnRightClick();
		}
	}
	return FReply::Unhandled();
}

FReply SBangoEntryDragRow::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Only clicks its parts didn't take reach here (buttons, text boxes take theirs). Taking it stops the graph from
	// dragging the node from a row: a row drags itself; the node is dragged by its title and header.
	if (bCanDrag && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		BangoEntryDragRowPrivate::SelectOwningNode(SharedThis(this));
		return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
	}
	return FReply::Unhandled();
}

FReply SBangoEntryDragRow::OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const UBangoEdGraphNode* Node = GetBangoNode();
	if (!bCanDrag || !Node)
	{
		return FReply::Unhandled();
	}
	const TSharedPtr<SGraphNode> NodeWidget = FindOwningNode(SharedThis(this));
	const TSharedRef<SBangoEntryDragRow> Self = SharedThis(this);
	const TSharedRef<FBangoEntryDragOp> Op = FBangoEntryDragOp::New([this, Node, &NodeWidget, &Self](FBangoEntryDragOp& Made)
	{
		Made.Kind = Kind;
		Made.Entry = Entry;
		Made.Index = Index;
		Made.Node = NodeWidget;
		Made.GraphNode = GraphNode;
		Made.Label = DragLabel;
		Made.Visual = MakeDragVisual ? TSharedPtr<SWidget>(MakeDragVisual()) : nullptr;
		Made.Style = Style;
		Made.Source = Self;
		Made.bCanLeaveNode = !(Kind == EBangoEntryDragKind::Entry && Node->IsDefaultEntry(Entry));
		if (NodeWidget.IsValid())
		{
			if (const TSharedPtr<SGraphPanel> Panel = NodeWidget->GetOwnerPanel())
			{
				Made.Zoom = Panel->GetZoomAmount();
			}
		}
	});
	bDragging = true;
	return FReply::Handled().BeginDragDrop(Op);
}

bool SBangoEntryDragRow::StopsDrag(const FDragDropEvent& DragDropEvent) const
{
	const TSharedPtr<FBangoEntryDragOp> Op = GetEventDrag(DragDropEvent);
	return Op.IsValid() && Op->Kind == Kind;
}

FReply SBangoEntryDragRow::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	using namespace BangoEntryDragRowPrivate;
	FBangoEntryDropPlace Place;
	bool bAbove = false;
	if (PickPlace(MyGeometry, DragDropEvent, Place, bAbove))
	{
		PickedPlace = Place;
		Picker = SharedThis(this);
		return FReply::Handled();
	}
	// A row of the dragged one's kind: nothing's picked here, and it goes no further.
	if (StopsDrag(DragDropEvent))
	{
		ClearDropPlace();
		return FReply::Handled();
	}
	// Not here: the entry around it may take it (innermost first); if nothing does, nothing's picked.
	if (Picker.Pin().Get() == this)
	{
		ClearDropPlace();
	}
	return FReply::Unhandled();
}

void SBangoEntryDragRow::OnDragLeave(const FDragDropEvent& DragDropEvent)
{
	if (BangoEntryDragRowPrivate::Picker.Pin().Get() == this)
	{
		ClearDropPlace();
	}
}

FReply SBangoEntryDragRow::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	FBangoEntryDropPlace Place;
	bool bAbove = false;
	const bool bPicked = PickPlace(MyGeometry, DragDropEvent, Place, bAbove);
	ClearDropPlace();
	if (!bPicked)
	{
		// A row of the dragged one's kind takes the drop as nothing, so it doesn't go on to the entry around it.
		return StopsDrag(DragDropEvent) ? FReply::Handled() : FReply::Unhandled();
	}
	const TSharedPtr<FBangoEntryDragOp> Op = GetEventDrag(DragDropEvent);
	if (!Op.IsValid() || bDragging || Place == Op->GetSourcePlace())
	{
		return FReply::Handled(); // where it is already: nothing changes
	}
	// Kept alive while the node is drawn again.
	const TSharedRef<SWidget> Self = AsShared();
	TakeDrop(*Op, bAbove);
	return FReply::Handled();
}

// ---- A node dragged on the graph, into an entry ----

void SBangoEntryDragRow::UpdateNodeDrag(UEdGraphNode* Dragged, const FVector2f& ScreenPosition)
{
	using namespace BangoEntryDragRowPrivate;
	NodeDrag = FNodeDrag();
	const UBangoEdGraphNode* DraggedNode = Cast<UBangoEdGraphNode>(Dragged);
	if (!DraggedNode)
	{
		return;
	}
	NodeDrag.Dragged = Dragged;

	// The row under the pointer, of another node of its graph: a statement's before an entry's (they're in it), the
	// smallest if several are.
	TSharedPtr<SBangoEntryDragRow> Best;
	float BestArea = 0.0f;
	LiveRows.RemoveAll([](const TWeakPtr<SBangoEntryDragRow>& Row) { return !Row.IsValid(); });
	for (const TWeakPtr<SBangoEntryDragRow>& Weak : LiveRows)
	{
		const TSharedPtr<SBangoEntryDragRow> Row = Weak.Pin();
		const UBangoEdGraphNode* Node = Row.IsValid() ? Row->GetBangoNode() : nullptr;
		if (!Node || Node == DraggedNode || Node->GetGraph() != DraggedNode->GetGraph() || !Row->GetVisibility().IsVisible())
		{
			continue;
		}
		const FGeometry& Geometry = Row->GetTickSpaceGeometry();
		if (!Geometry.IsUnderLocation(ScreenPosition))
		{
			continue;
		}
		const FVector2f Size = Geometry.GetAbsoluteSize();
		const float Area = Size.X * Size.Y;
		const bool bBetter = !Best.IsValid()
			|| (Row->Kind == EBangoEntryDragKind::Statement && Best->Kind == EBangoEntryDragKind::Entry)
			|| (Row->Kind == Best->Kind && Area < BestArea);
		if (bBetter)
		{
			Best = Row;
			BestArea = Area;
		}
	}
	if (!Best.IsValid())
	{
		return;
	}
	const bool bAbove = Best->IsInTopHalf(Best->GetTickSpaceGeometry(), ScreenPosition);
	const FBangoEntryDropPlace Place = Best->GetPlace(EBangoEntryDragKind::Statement, bAbove);
	UBangoEdGraphNode* Target = Best->GetBangoNode();
	if (!Place.IsSet() || !Target)
	{
		return;
	}
	NodeDrag.Target = Target;
	NodeDrag.Place = Place;
	NodeDrag.bAllowed = Target->CanMoveNodeIntoEntry(DraggedNode, Place.Entry, NodeDrag.Why);
}

bool SBangoEntryDragRow::TakeNodeDrop(const UEdGraphNode* Dragged, UEdGraphNode*& OutTarget, int32& OutEntry, int32& OutIndex, bool& bOutAllowed, FString& OutWhy)
{
	using namespace BangoEntryDragRowPrivate;
	const FNodeDrag Taken = NodeDrag;
	NodeDrag = FNodeDrag();
	if (!Dragged || Taken.Dragged.Get() != Dragged || !Taken.Target.IsValid() || !Taken.Place.IsSet())
	{
		return false;
	}
	OutTarget = Taken.Target.Get();
	OutEntry = Taken.Place.Entry;
	OutIndex = Taken.Place.Index;
	bOutAllowed = Taken.bAllowed;
	OutWhy = Taken.Why;
	return true;
}

#undef LOCTEXT_NAMESPACE
