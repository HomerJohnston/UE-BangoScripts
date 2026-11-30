#pragma once

#include "CoreMinimal.h"
#include "Input/DragAndDrop.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "Widgets/SCompoundWidget.h"

class SGraphNode;
struct FButtonStyle;
class SBangoEntryDragRow;
class UEdGraphNode;
class UBangoEdGraphNode;

/** What a row of a command with entries is, and what a drag of one carries: a statement drawn in an entry's row, or a whole entry. */
enum class EBangoEntryDragKind : uint8
{
	Statement,
	Entry,
};

/**
 * How the row drag looks (SBangoEntryDragRow): its drop gaps, grab handles, trash and the copy of a row under the
 * pointer. GetDefault() is the editor's look; a decorator passes its own to keep its rows' look (BangoYap's colours).
 * Brushes must outlive the rows (a style set's, or static ones).
 */
struct BANGOSCRIPTSSCRIPTEDITOR_API FBangoEntryDragStyle
{
	/** A drop gap: drawn tinted GapColor, at GapOpacity, or PickedGapOpacity where the pointer picks. */
	const FSlateBrush* GapBrush = nullptr;
	FLinearColor GapColor = FLinearColor(0.35f, 0.65f, 1.0f);
	float GapOpacity = 0.35f;
	float PickedGapOpacity = 0.95f;
	/** A node dragged over a place it can't go (CanMoveNodeIntoEntry says why). */
	FLinearColor RefusedGapColor = FLinearColor(0.9f, 0.15f, 0.1f);
	/** A drop gap's height, drawn in the middle of its space (RowGapSpace), which every row keeps above it (the first entry) and below it, drag or not. */
	float DropGapHeight = 4.0f;
	float RowGapSpace = 8.0f;

	/** A grab handle (MakeGrip): its image and tint, and, full height, the bar under it. */
	const FSlateBrush* GripImage = nullptr;
	FLinearColor GripColor = FLinearColor(0.6f, 0.6f, 0.6f);
	const FSlateBrush* GripBarBrush = nullptr;
	FLinearColor GripBarColor = FLinearColor(0.08f, 0.08f, 0.08f);
	float GripWidth = 14.0f;

	/** The trash shown at a dragged row's left, outside the node: its box and icon, and their tints, and over it. */
	const FSlateBrush* TrashBrush = nullptr;
	const FSlateBrush* TrashIcon = nullptr;
	FLinearColor TrashColor = FLinearColor(0.08f, 0.08f, 0.08f);
	FLinearColor TrashOverColor = FLinearColor(0.9f, 0.15f, 0.1f);
	FLinearColor TrashIconColor = FLinearColor(0.6f, 0.6f, 0.6f);
	FLinearColor TrashIconOverColor = FLinearColor::White;
	float TrashSize = 32.0f;
	/** The room between the trash and the row's left. */
	float TrashGap = 40.0f;

	/** Behind the copy of a row shown under the pointer, at VisualOpacity. */
	const FSlateBrush* VisualBrush = nullptr;
	float VisualOpacity = 0.7f;

	/**
	 * The rows' controls, outside the node at its left while it's selected (not while a game plays in the editor):
	 * a statement's grab handle with its disable toggle on its middle, an entry's disable toggle and grab handle on its
	 * header, and an insert-here + in the gaps between statements. Their buttons' style (null: the editor's simple
	 * button), the toggle's icons (enabled, disabled), the +'s, and their tint.
	 */
	const FButtonStyle* ControlButtonStyle = nullptr;
	const FSlateBrush* EnabledIcon = nullptr;
	const FSlateBrush* DisabledIcon = nullptr;
	const FSlateBrush* InsertIcon = nullptr;
	FSlateColor ControlIconColor = FSlateColor::UseForeground();
	/** A control's width (and a toggle's height), and the room between an entry's toggle and its grab handle. */
	float ButtonSize = 16.0f;
	float ButtonSpacing = 2.0f;
	/** From the controls' right edge (a statement's column, an entry's grab handle) to the node's left edge. */
	float ControlsGap = 6.0f;
	/** The + 's height: centred on its gap row, overhanging it. */
	float InsertButtonHeight = 12.0f;
	/** A statement's column, this far in from its row's top and bottom. */
	float ColumnInset = 8.0f;
	/** How far statements are indented inside the node's edge (their rows' default EdgeOffset). */
	float StatementIndent = 12.0f;
	/** An entry's controls' holder reaches this far past them on each side, so the pointer can cross to them. */
	float ControlsHoverMargin = 6.0f;

	/** The editor's look (its brushes filled in). */
	static const FBangoEntryDragStyle& GetDefault();
	/** This style with any brush left null taken from GetDefault(). */
	FBangoEntryDragStyle WithDefaults() const;
};

/**
 * A place a dragged row could go: a statement before Index in entry Entry (Statement), or an entry before entry Entry
 * (Entry; Index unused), in Node (the node widget it's in). Two rows' gaps that stand for the same place have the same
 * key (the gap below line 2 is the gap above line 3), so whichever row's gap shows it lights up.
 */
struct FBangoEntryDropPlace
{
	EBangoEntryDragKind Kind = EBangoEntryDragKind::Statement;
	int32 Entry = INDEX_NONE;
	int32 Index = 0;
	const void* Node = nullptr;

	bool IsSet() const { return Entry != INDEX_NONE; }
	bool operator==(const FBangoEntryDropPlace& Other) const { return Kind == Other.Kind && Entry == Other.Entry && Index == Other.Index && Node == Other.Node; }
};

/**
 * Dragging a row (SBangoEntryDragRow): a statement (within its entry, to another entry drawn in its row, or to another
 * node whose entries hold it) or a whole entry (to another place in its list, or to another node of the same command).
 * Let go on the bare graph, a statement becomes a node of its own there, and an entry the one entry of a new node of
 * the same command (UBangoEdGraphNode::MoveEntryStatementToGraph, MoveEntryToGraph).
 */
class BANGOSCRIPTSSCRIPTEDITOR_API FBangoEntryDragOp : public FDragDropOperation
{
public:
	DRAG_DROP_OPERATOR_TYPE(FBangoEntryDragOp, FDragDropOperation)

	EBangoEntryDragKind Kind = EBangoEntryDragKind::Statement;
	/** The entry it came from (or that's dragged), and the statement in it (Statement only). */
	int32 Entry = 0;
	int32 Index = 0;
	/** The node widget it came from, and its node. */
	TWeakPtr<SGraphNode> Node;
	TWeakObjectPtr<UEdGraphNode> GraphNode;
	/** What's shown under the pointer: Label, or a copy of the row (Visual) at the graph's zoom. */
	FText Label;
	TSharedPtr<SWidget> Visual;
	float Zoom = 1.0f;
	/** The row being dragged: a drop gap in its place until the drag ends. */
	TWeakPtr<SBangoEntryDragRow> Source;
	/** Whether it can go into another node (of its command, for an entry; whose entries hold it, for a statement). */
	bool bCanLeaveNode = false;
	/** The look, for its copy. */
	FBangoEntryDragStyle Style;

	/** Set by the row it's over: whether that row is in the node it came from (places in another node count in that node). */
	mutable bool bOverSourceNode = true;

	/** Where it is now: dropping it there changes nothing. */
	FBangoEntryDropPlace GetSourcePlace() const;

	/** A new drag, filled in by Fill, then made (its cursor a closed hand, and what's shown under the pointer). */
	static TSharedRef<FBangoEntryDragOp> New(TFunctionRef<void(FBangoEntryDragOp&)> Fill);

	virtual TSharedPtr<SWidget> GetDefaultDecorator() const override;
	/** The drag ended: the row comes back; let go on the bare graph (nothing took it), it becomes a node there. */
	virtual void OnDrop(bool bDropWasHandled, const FPointerEvent& MouseEvent) override;

	/** Whether ScreenPosition is over Panel's bare graph (not a node, nor anything over the panel); its graph position if so. */
	static bool GetBareGraphPosition(const TSharedPtr<SWidget>& Panel, const FVector2f& ScreenPosition, FVector2f& OutGraphPosition);
};

/**
 * A row of a command with entries that can be dragged and dropped on (BangoScripts owns the drag; a decorator wraps
 * each row it draws in one): an entry's own row (its header, with its lines under it, if it likes) or a statement's.
 * It works out what it can take and does the move itself, through the node: within the node, to another node, onto the
 * bare graph, or onto the trash at its left. While a drag of its node's rows (or one that may come to it) is going:
 * - the dragged row is a drop gap in its place (dropping there changes nothing);
 * - every other place it could go shows a drop gap (each row the one below it; the first entry the one above it too;
 *   an empty entry's first-line place is MakePlaceGap's, under its header);
 * - the place the pointer picks (the top or bottom half of the row it's over) has its gap brighter. Nothing moves.
 * A node dragged on the graph over a row shows the place it would go into (red if it can't go there), and goes there
 * when let go (SBangoGraphNode, UBangoEdGraphNode::MoveNodeIntoEntry).
 * A click on it (on a part that doesn't take the click itself) selects the node and starts the drag; a right-click
 * tells the node what its menu is for (an entry, or a statement).
 */
class BANGOSCRIPTSSCRIPTEDITOR_API SBangoEntryDragRow : public SCompoundWidget
{
public:
	/** Whether a drag can be dropped above (or below) this row: to narrow what the row takes (BangoScripts' own rules still hold). */
	using FCanDrop = TFunction<bool(const FBangoEntryDragOp& Op, bool bAbove)>;
	/** Makes the copy of the row shown under the pointer while it's dragged. */
	using FMakeVisual = TFunction<TSharedRef<SWidget>()>;

	SLATE_BEGIN_ARGS(SBangoEntryDragRow)
		: _Kind(EBangoEntryDragKind::Statement)
		, _GraphNode(nullptr)
		, _Entry(0)
		, _Index(0)
		, _bCanDrag(true)
		, _bShowsTrash(true)
		, _bShowsControls(true)
		, _bShowsInsert(true)
		, _Style(FBangoEntryDragStyle::GetDefault())
	{}
		SLATE_DEFAULT_SLOT(FArguments, Content)
		/** An entry's own row, or a statement's (Index in entry Entry). */
		SLATE_ARGUMENT(EBangoEntryDragKind, Kind)
		/** The command node it's in (FBangoNodeDecoratorContext::GraphNode). */
		SLATE_ARGUMENT(UEdGraphNode*, GraphNode)
		SLATE_ARGUMENT(int32, Entry)
		SLATE_ARGUMENT(int32, Index)
		/** Whether it can be dragged (the default entry never is). */
		SLATE_ARGUMENT(bool, bCanDrag)
		/** Under the pointer while it's dragged (default: "Move line", "Move entry 2"), or a copy of the row. */
		SLATE_ARGUMENT(FText, DragLabel)
		SLATE_ARGUMENT(FMakeVisual, MakeDragVisual)
		/** Drawn in the gap row below it (RowGapSpace tall, over its drop gap): a statement's insert here, say. */
		SLATE_ARGUMENT(TSharedPtr<SWidget>, GapBelow)
		/** Called as a right-click goes down on it, after it tells the node what the menu is for. */
		SLATE_ARGUMENT(TFunction<void()>, OnRightClick)
		/** Whether a trash shows at its left while it's dragged: dropping it there removes it (with its lines, an entry). */
		SLATE_ARGUMENT(bool, bShowsTrash)
		/** Narrows what it takes (optional). */
		SLATE_ARGUMENT(FCanDrop, CanDrop)
		/**
		 * An entry's: its own row (the condition, say), drawn first, with the entry's controls on it; the slot's content
		 * (its statements) goes under it. Without it, an entry's row has no controls.
		 */
		SLATE_ARGUMENT(TSharedPtr<SWidget>, Header)
		/**
		 * How far right of the node's left edge this row starts (default: a statement's, Style.StatementIndent; an
		 * entry's, -Bango::NodePins::EdgeInset, a row of the whole rows area), to put the controls outside the node.
		 */
		SLATE_ARGUMENT(TOptional<float>, EdgeOffset)
		/** Whether it draws its controls (a statement's column, an entry's on its Header), and a statement's + below it. */
		SLATE_ARGUMENT(bool, bShowsControls)
		SLATE_ARGUMENT(bool, bShowsInsert)
		/** The grab handle's tooltip (default: "Drag to move it"). */
		SLATE_ARGUMENT(FText, GripToolTip)
		SLATE_ARGUMENT(FBangoEntryDragStyle, Style)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SBangoEntryDragRow() override;

	/** Whether it's being dragged (its place, its own height, is a drop gap). */
	void SetDragging(bool bInDragging) { bDragging = bInDragging; }

	/**
	 * A drop gap that stands for Place, put anywhere in a row (an empty entry's, under its header, where its first line
	 * would go): its space (RowGapSpace) kept always; drawn while a drag of kind ForKind that may come to Owner's node is
	 * going, or a node is dragged to it; brighter while Place is the place picked. It takes no drops itself: the row it's
	 * in picks Place for the pointer over it.
	 */
	static TSharedRef<SWidget> MakePlaceGap(const TWeakPtr<SWidget>& Owner, const FBangoEntryDropPlace& Place, EBangoEntryDragKind ForKind,
		const FBangoEntryDragStyle& Style = FBangoEntryDragStyle::GetDefault());

	/**
	 * A grab handle for a row, to go in its controls: shown while the node Owner is in is selected (it keeps its room
	 * otherwise). It takes no clicks itself, so pressing it starts the row's drag; the pointer is a grabbing hand over
	 * it. bFullHeight: a bar (GripBarBrush) as tall and wide as its slot, the grip in its middle; otherwise just the
	 * grip, GripWidth wide. Middle (a full-height bar's only): a widget on the bar's middle (MiddleSize tall), a grip in
	 * each of the thirds above and below it; it's shown whenever the handle's holder is, and takes its own clicks.
	 */
	static TSharedRef<SWidget> MakeGrip(const TWeakPtr<SWidget>& Owner, const FText& ToolTipText, bool bFullHeight = false,
		const TSharedPtr<SWidget>& Middle = nullptr, float MiddleSize = 16.0f, const FBangoEntryDragStyle& Style = FBangoEntryDragStyle::GetDefault());

	/**
	 * The place before an entry's first statement, for under its header: a drop gap (MakePlaceGap's) with an
	 * insert-here + over it (unless bShowsInsert is false). Put it where the entry's statements start (its left
	 * Style.StatementIndent right of the node's edge). Owner: any widget in the node (its header, say).
	 */
	static TSharedRef<SWidget> MakeFirstStatementGap(const TWeakPtr<SWidget>& Owner, UEdGraphNode* GraphNode, int32 Entry,
		const FBangoEntryDragStyle& Style = FBangoEntryDragStyle::GetDefault(), bool bShowsInsert = true);

	/** Whether Op may come to a row of the node widget Node: from that node, or from another its row can go into. Sets Op.bOverSourceNode. */
	static bool CanComeTo(const FBangoEntryDragOp& Op, const TSharedPtr<SGraphNode>& Node);
	/** Whether Place is where Op's row is already (dropping there changes nothing): its gap isn't shown. */
	static bool IsSourcePlace(const FBangoEntryDragOp& Op, const FBangoEntryDropPlace& Place);
	/** The node widget a widget is in, or null. */
	static TSharedPtr<SGraphNode> FindOwningNode(const TSharedPtr<const SWidget>& Widget);
	/** No place is picked any more (the drag ended). */
	static void ClearDropPlace();

	/**
	 * For the node widget (SBangoGraphNode), as a node is dragged on the graph: the place among the rows under
	 * ScreenPosition it would go into, if any, and whether it can (shown on that place's gap). Dragged null: none.
	 */
	static void UpdateNodeDrag(UEdGraphNode* Dragged, const FVector2f& ScreenPosition);
	/**
	 * When the dragged node is let go: the place it's over (cleared now), if it was being dragged over one. False if
	 * none; bOutAllowed false (OutWhy says why) if it can't go there.
	 */
	static bool TakeNodeDrop(const UEdGraphNode* Dragged, UEdGraphNode*& OutTarget, int32& OutEntry, int32& OutIndex, bool& bOutAllowed, FString& OutWhy);

	virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;

private:
	/** The node it's in, as a Bango node (null if it's gone). */
	UBangoEdGraphNode* GetBangoNode() const;
	/** The place above (or below) this row, for a drag of kind ForKind. */
	FBangoEntryDropPlace GetPlace(EBangoEntryDragKind ForKind, bool bAbove) const;
	/** BangoScripts' rules (and CanDrop, if given): whether Op can be dropped above (or below) this row. */
	bool CanTake(const FBangoEntryDragOp& Op, bool bAbove) const;
	/** Whether Op's statement has room in this row's entry (it's from that entry, or the entry holds many, or none yet). */
	bool HasRoomFor(const FBangoEntryDragOp& Op) const;
	/** Moves Op's row to the place above (or below) this row. */
	void TakeDrop(const FBangoEntryDragOp& Op, bool bAbove);
	/** Removes this row (the trash). */
	void Trash();
	/** The drag going on now, if it may come to this row (for drawing: Slate ends the drag before it sends the drop). */
	TSharedPtr<FBangoEntryDragOp> GetActiveDrag() const;
	/** The event's drag, if it may come to this row. */
	TSharedPtr<FBangoEntryDragOp> GetEventDrag(const FDragDropEvent& DragDropEvent) const;
	bool IsThisNodes(const FBangoEntryDragOp& Op) const;
	/** Whether a gap shows above (or below) it now. */
	bool ShowsGap(bool bAbove) const;
	bool ShowsGapFor(const FBangoEntryDragOp& Op, bool bAbove) const;
	/** Whether this row stops a drag over it going on to the row around it (a row of the dragged one's kind). */
	bool StopsDrag(const FDragDropEvent& DragDropEvent) const;
	/** Whether a drop above (or below) it, under the pointer, picks a place: its own (it's the dragged row), or one it takes. */
	bool PickPlace(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent, FBangoEntryDropPlace& OutPlace, bool& bOutAbove) const;
	/** Whether ScreenPosition, over this row, is in its top half (the gaps it keeps left out). */
	bool IsInTopHalf(const FGeometry& MyGeometry, const FVector2f& ScreenPosition) const;
	/** The place a node dragged to its gap below would go into (a statement's row: after it), or unset. */
	FBangoEntryDropPlace GetNodeGapPlace() const;

	/** An entry's controls on its header: its disable toggle, then its grab handle (not the default's). */
	TSharedRef<SWidget> MakeHeaderWithControls(const TSharedRef<SWidget>& Header);
	/** A statement's column of controls: a full-height grab handle with its disable toggle on its middle. */
	TSharedRef<SWidget> MakeStatementColumn();
	/** A control's button: Icon filling it, IconSize; clicking selects the node first. */
	static TSharedRef<SWidget> MakeControlButton(const FSlateBrush* Icon, const FText& ToolTipText, TFunction<void()> OnClicked, float IconSize, const FBangoEntryDragStyle& InStyle);
	/** An insert-here + in a gap row (RowGapSpace tall), the controls' column's place for a row EdgeOffset in from the node's edge. */
	static TSharedRef<SWidget> MakeInsertHere(const TWeakPtr<SWidget>& Owner, const TWeakObjectPtr<UEdGraphNode>& InGraphNode, int32 InEntry, int32 At,
		float InEdgeOffset, const FBangoEntryDragStyle& InStyle);
	/** Whether the controls show for a widget in a node: it's selected, and no game plays in the editor. */
	static bool AreControlsShown(const TSharedPtr<const SWidget>& Widget);

	/** A drop gap in its kept space: drawn while IsShown, or a node is dragged to GetNodeGapPlace; brighter while GetGapPlace is picked. */
	static TSharedRef<SWidget> MakeDropGap(TFunction<bool()> IsShown, TFunction<FBangoEntryDropPlace()> GetGapPlace,
		TFunction<FBangoEntryDropPlace()> GetNodeGapPlace, const FBangoEntryDragStyle& Style);
	static TSharedRef<SWidget> MakeGapRow(TSharedRef<SWidget> DropGap, const TSharedPtr<SWidget>& Content);
	/** The drop gap itself: Height tall (0: as tall as its slot, filling the dragged row's place); hidden, but keeping its size, while not shown. */
	static TSharedRef<SWidget> MakeDropGapFill(TFunction<bool()> IsShown, TFunction<FBangoEntryDropPlace()> GetGapPlace,
		TFunction<FBangoEntryDropPlace()> GetNodeGapPlace, const FBangoEntryDragStyle& Style, float Height = 0.0f);

	EBangoEntryDragKind Kind = EBangoEntryDragKind::Statement;
	TWeakObjectPtr<UEdGraphNode> GraphNode;
	int32 Entry = 0;
	int32 Index = 0;
	bool bCanDrag = true;
	bool bGapAbove = false;
	FText DragLabel;
	FMakeVisual MakeDragVisual;
	TFunction<void()> OnRightClick;
	FCanDrop ExtraCanDrop;
	FBangoEntryDragStyle Style;
	float EdgeOffset = 0.0f;
	FText GripToolTip;

	/** While it's dragged. */
	bool bDragging = false;
};
