#pragma once

#include "CoreMinimal.h"
#include "EdGraphUtilities.h"
#include "SGraphNode.h"
#include "BangoCompletion.h"
#include "SBangoFlagToggle.h"

class SBox;
class SEditableText;
class SEditableTextBox;
class SMenuAnchor;
class SVerticalBox;
class UBangoEdGraphNode;
struct FBangoNodeField;
struct FBangoTextLiteral;

/**
 * A Bango node: the title, then a body in three parts (the band): the input pin on the left, the fields in the middle
 * and the output pins on the right; then, for a command whose decorator gives one, its rows area, the node's whole
 * width (BangoNodeDecorator.h). A decorator can also replace the fields, and place any pin in either area. The pins are circles centred on the node's edges, with their names outside the node
 * (SBangoGraphPin). The fields are in columns, like the details panel: type icons, names, then values.
 *
 * Clicking a value edits it in place. Enter or clicking elsewhere applies the change (if it's valid; otherwise
 * a notification says why and the value stays as it was); Escape cancels.
 *
 * A localized text field (type text, written as TEXT(...) or TEXT_INV(...)) shows its source text, plus an arrow
 * that opens a Translated checkbox and, for a translated text, Key, Namespace and Notes rows under it, like an FText
 * property's advanced options.
 *
 * Typing a name in a field opens an autocomplete list under it, like the script text pane's: the variables the node
 * can see, this script's functions, the commands and the built-ins. Up/Down pick, Enter or Tab accept (each if its editor preference is on), Escape closes it,
 * Ctrl+Space opens it.
 *
 * A For node has a (Simple) / (Complex) toggle right after its title: lit, as (Complex), while the whole header is shown as one row.
 * A simple counting loop can switch between that and Var / First / Last; any other header always shows it.
 */
class SBangoGraphNode : public SGraphNode
{
public:
	SLATE_BEGIN_ARGS(SBangoGraphNode) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UBangoEdGraphNode* InNode);

protected:
	//~ Begin SGraphNode
	virtual TSharedRef<SWidget> CreateNodeContentArea() override;
	/**
	 * SGraphNode's, then (once the node has been drawn) lays the new widgets out at once, as SGraphPanel::AddNode does
	 * for a new node: a rebuild during a paint (an active timer's, as RefreshSoon's) comes after the frame's layout,
	 * so the new widgets would be drawn unsized for a frame, wires and all, and the node would flash.
	 */
	virtual void UpdateGraphNode() override;
	virtual void AddPin(const TSharedRef<SGraphPin>& PinToAdd) override;
	/** As SGraphNode's, but with Then last, under the other outputs, unless the project setting Then Pins On Top. */
	virtual void CreatePinWidgets() override;
	/** Then's widget is made last (CreatePinWidgets): a sequence's or switch's Add pin goes above it, not under it. */
	bool bThenPinLast = false;
	/** A compact label's or goto's knot pins (SBangoJumpKnotPin); else as usual. */
	virtual TSharedPtr<SGraphPin> CreatePinWidget(UEdGraphPin* Pin) const override;
	/** A compact label or goto: a reroute's selection glow; else as usual. */
	virtual const FSlateBrush* GetShadowBrush(bool bSelected) const override;
	/** Does nothing: a sequence's or switch's Add pin goes above Then instead (AddAddPinButton, from AddPin). */
	virtual void CreateOutputSideAddButton(TSharedPtr<SVerticalBox> OutputBox) override;
	/** A sequence's or switch's Add pin (a "+" pin-like button), as a row of OutputBox. Nothing for other nodes. */
	void AddAddPinButton(const TSharedPtr<SVerticalBox>& OutputBox);
	/** Sequence and switch nodes spread their outputs out: a grid square (16 px) between rows, after the first. */
	void AddOutputGap();
	virtual FReply OnAddPin() override;
	/** A right-click on the node clears its menu target (the rows a decorator draws set it again, after this: they're inside). */
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual TSharedRef<SWidget> CreateTitleWidget(TSharedPtr<SNodeTitle> NodeTitle) override;
	/** Entry nodes (Script Start, a function's start) stay at (0,0): they're never moved, even with other nodes. */
	virtual void MoveTo(const FVector2f& NewPosition, FNodeSet& NodeFilter, bool bMarkDirty = true) override;
	/**
	 * The node, dragged alone, was let go: over a place in an entry drawn in its row (SBangoEntryDragRow::UpdateNodeDrag,
	 * from MoveTo), it goes in there (UBangoEdGraphNode::MoveNodeIntoEntry), once the graph panel has finished the move.
	 */
	virtual void EndUserInteraction() const override;
	/** The once badge (MakeOnceBadge), right of the title bar, outside the node: while it's on; off, only while the node is selected (not while a game plays). */
	virtual TArray<FOverlayWidgetInfo> GetOverlayWidgets(bool bSelected, const FVector2f& WidgetSize) const override;
	//~ End SGraphNode

	/** Picks the node's detail for the graph's zoom (UpdateDetail), after SGraphNode's. */
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	/** Drawn as a summary or a block (zoomed out), its pins aren't drawn: the panel draws wires to where they last were. */
	virtual bool IsHidingPinWidgets() const override;

	/** Draws the debugger's outline (see EBangoNodeDebugState) behind the node. */
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	UBangoEdGraphNode* BangoNode = nullptr;

	/**
	 * How the node is drawn for the graph's zoom (spec section 12, Zoomed out; v0.247): in full (Default and Medium
	 * detail; at Medium, the parts only for editing are hidden: UBangoEdGraphNode::bZoomedOut), as a summary (Low: its
	 * title and a line per entry), or as a block (Lowest: its title). The summary and the block take the full node's
	 * size, so nothing moves as the zoom changes. Values are DetailSwitcher's slot indices.
	 *
	 * The summary and the block are only for the editor preference Zoomed Out Nodes: Simplified. With Cached Image
	 * (the default) the node stays Full at Low and Lowest, drawn from a cached image (IsRetained); with Live, Full as it is.
	 */
	enum class EDetail : uint8 { Full, Summary, Block };
	EDetail ShownDetail = EDetail::Full;
	/** The full node has been drawn since it was built: its pins know where they are, for the wires while they're hidden. */
	mutable bool bFullDrawnSinceBuild = false;
	/** The node's body (SGraphNode's centre slot, title and all), its summary and its block; and that body. Null for a compact node. */
	TSharedPtr<class SWidgetSwitcher> DetailSwitcher;
	TSharedPtr<SWidget> FullBody;
	/** Puts the body SGraphNode::UpdateGraphNode made in DetailSwitcher, with its summary and block forms. */
	void WrapForDetail();
	/** Notes the zoom on the node (bZoomedOut) and shows the form for it. NodeGeometry: the node's, from Tick. */
	void UpdateDetail(const FGeometry& NodeGeometry);

	// ---- Zoomed out, drawn from a cached image (UBangoEditorSettings::ZoomedOutNodes: Cached Image) ----

	/**
	 * How far the cached image reaches past the body, sideways and up and down (graph units): the pins' outer halves and
	 * their jump tags and label badges are drawn out there, and an image is cut off at its edges.
	 */
	static constexpr float RetainedMarginX = 128.0f;
	static constexpr float RetainedMarginY = 16.0f;
	/** DetailSwitcher's first slot: holds the body, or (zoomed out, cached) BodyRetainer with the body in it. */
	TSharedPtr<SBox> BodyHolder;
	/**
	 * Made only while the node is drawn from a cached image, and dropped when it's drawn in full again, so zoomed in
	 * the node's widgets are just as they'd be without it. It draws the body to a texture the size it is on screen,
	 * and from then on draws that texture; while it does, the body's widgets aren't laid out, drawn, ticked or clicked.
	 */
	TSharedPtr<class SBangoNodeRetainer> BodyRetainer;
	/** Inside BodyRetainer: makes room for the margins round the body. */
	TSharedPtr<SBox> RetainedPad;
	bool IsRetained() const { return BodyRetainer.IsValid(); }
	/** Puts the body in a new BodyRetainer, or takes it out and drops the retainer. */
	void SetRetained(bool bRetained);
	/** Has the cached image drawn again if what it shows may have changed (see the members below). */
	void RefreshRetained(const FGeometry& NodeGeometry);
	/** What of the node's state the image shows that can change without the node being rebuilt, hashed. */
	uint32 GetRetainedLook() const;
	/**
	 * The part of the image's area (the node's own units) that is inside the graph panel: what's outside isn't drawn
	 * into the image, so when more comes into view the image is drawn again.
	 */
	FBox2f GetRetainedVisibleArea(const FGeometry& NodeGeometry) const;
	/** As the image was last drawn: GetRetainedLook, GetRetainedVisibleArea, the node's scale; and when it's next drawn anyway. */
	uint32 RetainedLook = 0;
	FBox2f RetainedVisibleArea = FBox2f(ForceInit);
	float RetainedScale = 0.0f;
	double NextRetainedRefresh = 0.0;
	/**
	 * Drawn in full, notes where its jump tags and label badge were drawn; zoomed out, draws a see-through box in each
	 * one's place (v0.249). Gives the top layer drawn.
	 */
	int32 PaintTagPlaces(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements, int32 MaxLayer) const;
	/** The summary (a line per entry, under the title) or the block (the title, filling it), at the full node's size. */
	TSharedRef<SWidget> MakeSummary(bool bBlock);

	/**
	 * `<once:UID>` (spec section 8, once): a small toggle with the once icon, bright when on (UBangoEdGraphNode::SetOnce).
	 * Made by UpdateGraphNode for a node that can have it (CanHaveOnce); null otherwise.
	 */
	TSharedPtr<SWidget> OnceBadge;
	TSharedRef<SWidget> MakeOnceBadge();

	/** The field being edited, or INDEX_NONE. */
	int32 EditingField = INDEX_NONE;
	/** One edit box per field (null for fields that can't be edited). */
	TArray<TSharedPtr<SEditableTextBox>> EditBoxes;
	/**
	 * Enter or Tab in a field: the field it was pressed in, and which way to move on (1 next, -1 previous; Tab wraps
	 * around, Enter stops after the last). The node rebuilds itself after the edit, so the next field is found and
	 * opened then. INDEX_NONE when there's nowhere to move on to.
	 */
	int32 PendingEditFrom = INDEX_NONE;
	int32 PendingEditStep = 1;
	bool bPendingEditWrap = false;

	// ---- Autocomplete in the field being edited (FBangoCompletion) ----

	/** One per edit box: where the list opens, under the box. */
	TArray<TSharedPtr<SMenuAnchor>> CompletionAnchors;
	/** Everything the field can use, sorted by name; gathered when the list opens. */
	TArray<FBangoCompletionItem> CompletionItems;
	/** The items that start with the word being typed (indices into CompletionItems). */
	TArray<int32> CompletionShown;
	/** Into CompletionShown, and the first one shown (the list shows CompletionVisibleRows at a time). */
	int32 CompletionSelected = 0;
	int32 CompletionTop = 0;
	/** Where the word being typed starts in the box's text, or INDEX_NONE while the list is closed. */
	int32 CompletionWordStart = INDEX_NONE;
	/** The edit box's cursor column, from its cursor-moved event. */
	int32 CompletionCursor = 0;
	/** The rows, rebuilt when the shown items or the selection change. */
	TSharedPtr<SVerticalBox> CompletionRows;
	/** An update is queued for the next frame (the cursor may move after the text changes). */
	bool bCompletionQueued = false;
	bool bCompletionMayOpen = false;
	/** Set while accepting, so the text change it makes doesn't reopen the list. */
	bool bCompletionAccepting = false;
	static constexpr int32 CompletionVisibleRows = 8;

	bool IsCompletionOpen() const { return CompletionWordStart != INDEX_NONE; }
	/** True for a field whose box holds code: not a plain string or text being typed (one that starts with = is code). */
	bool FieldTakesCompletion(int32 FieldIndex, const FString& Typed) const;
	void QueueCompletionUpdate(int32 FieldIndex, bool bMayOpen);
	void UpdateCompletion(int32 FieldIndex, bool bMayOpen);
	/** bEntities: the names that can follow `@`, not the usual names (bCompletionForEntities). */
	void GatherCompletionItems(bool bEntities);
	/** What the open list holds: entity names (after `@`), or the usual names. */
	bool bCompletionForEntities = false;
	void CloseCompletion();
	void MoveCompletionSelection(int32 Delta);
	void AcceptCompletion(int32 FieldIndex);
	void RebuildCompletionRows();
	TSharedRef<SWidget> MakeCompletionPopup(int32 FieldIndex);
	FReply OnEditBoxKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent, int32 FieldIndex);

	/** Which part of a text literal a Key / Namespace / Notes row edits. */
	enum class ETextPart : uint8 { Key, Namespace, Notes };

	/** The fields, for the middle of the body (an empty widget for a node with no fields). */
	TSharedRef<SWidget> MakeFieldsArea();
	/** The middle of the band: the decorator's fields area (IBangoNodeDecorator::MakeFieldsArea), or MakeFieldsArea. */
	TSharedRef<SWidget> MakeFieldsAndExtras();
	/** Finds the node's decorator, and makes what it's told, with the node widget's own functions in it. */
	void PrepareDecorator();
	/** The node's decorator (BangoNodeDecorator.h) and what it's told, made by PrepareDecorator; null if none. */
	TSharedPtr<class IBangoNodeDecorator> Decorator;
	TSharedPtr<struct FBangoNodeDecoratorContext> DecoratorContext;

	// ---- The decorator's areas, and the pins it places ----

	/** The decorator's rows area (IBangoNodeDecorator::MakeRowsArea), or null; made with the body, before the pins. */
	TSharedPtr<SWidget> RowsArea;
	bool HasRowsArea() const { return RowsArea.IsValid(); }
	/** Set while the decorator's areas are made: its MakePinWidget, MakeEntryConditionWidget and MakeDefaultFieldsArea work only then. */
	bool bMakingAreas = false;
	/** The slots of the pins the decorator placed, by the pin's own name: AddPin (after the body is made) puts each pin in its slot. */
	TMap<FName, TSharedPtr<SBox>> PinSlots;
	/** A slot for the pin the decorator calls Name (Bango::NodePins), or the null widget (no such pin, or placed already). */
	TSharedRef<SWidget> MakePinSlot(FName Name);

	/**
	 * Adds the rows of an expanded text field, from row Row on: Translated (TEXT or TEXT_INV), then, for a translated
	 * one, Key, Namespace and Notes. Returns the next free row.
	 */
	int32 AddTextPartRows(const TSharedRef<class SGridPanel>& Grid, int32 Row, int32 LabelColumn, int32 ValueColumn, int32 FieldIndex);
	void OnTextPartCommitted(const FText& NewText, ETextCommit::Type CommitType, int32 FieldIndex, ETextPart Part);
	/** The Translated checkbox: makes the text a TEXT (with a new key) or a TEXT_INV. */
	void OnTextTranslatedChanged(ECheckBoxState NewState, int32 FieldIndex);
	/** Sets a text field to Literal, or shows why it can't be. */
	void SetTextLiteral(int32 FieldIndex, const FBangoTextLiteral& Literal, FString Error);
	FReply OnToggleTextExpanded(int32 FieldIndex);
	/** A For node's Simple / Complex toggle, shown after its title. */
	TSharedRef<SWidget> MakeExpressionToggle();

	// ---- The compact form: a label or goto whose name starts with _ (UBangoEdGraphNode::IsCompactJump) ----

	/** Whether the node is drawn compact now (set by UpdateGraphNode, which picks the form each time it builds). */
	bool bCompact = false;
	/** The compact form's name above the knot, edited in place by double-clicking it. */
	TSharedPtr<class SInlineEditableTextBlock> CompactName;
	/** What holds the name (its size places it), and the comment bubble over it. */
	TSharedPtr<SWidget> CompactNameBox;
	TSharedPtr<class SCommentBubble> CompactComment;
	/** Builds the compact form: a reroute-sized grab area with the knot in its middle, the name above it. */
	void UpdateCompactGraphNode();
	/** The name's place above the knot (relative to the node), and its size. */
	FVector2f GetCompactNameOffset() const;
	FVector2f GetCompactNameSize() const;
	/** The comment bubble's place: above the name. */
	FVector2f GetCompactCommentOffset() const;
	/** What hovering the knot shows: the statement, the comment, and any error. */
	FText GetCompactToolTip() const;
	void OnCompactNameCommitted(const FText& NewText, ETextCommit::Type CommitType);
	bool OnCompactNameVerify(const FText& NewText, FText& OutError);
	/** A Go To node's title button: selects its label's node and brings it into view (the next one, each click, if there are several). */
	TSharedRef<SWidget> MakeGotoLabelButton();
	FReply OnGotoLabelClicked();
	void OnShowExpressionChanged(ECheckBoxState NewState);

	/** The name, for the column after the icons. */
	TSharedRef<SWidget> MakeFieldLabel(const FBangoNodeField& Field) const;
	/** The row's type icon (with the type as its tooltip), or an empty space of the same size. */
	TSharedRef<SWidget> MakeFieldIcon(const FBangoNodeField& Field) const;
	/** The value box (nothing for rows without a value), for the last column. */
	TSharedRef<SWidget> MakeFieldValue(int32 FieldIndex);

	FReply OnValueClicked(const FGeometry& Geometry, const FPointerEvent& MouseEvent, int32 FieldIndex);
	/** Opens FieldIndex's edit box and gives it keyboard focus (on the next frame, once the box is showing). */
	void BeginEditingField(int32 FieldIndex);
	/** The next field (by Step) that has an edit box, after From; wrapping around if bWrap. INDEX_NONE if none. */
	int32 FindEditableField(int32 From, int32 Step, bool bWrap) const;
	/** Enter or Tab: applies what's typed, then (once the node has rebuilt) opens the next field. */
	FReply CommitAndMoveOn(int32 FieldIndex, int32 Step, bool bWrap);
	/** After a rebuild: opens the field Enter or Tab moved on to, if any. */
	void ResumePendingEdit();
	void OnValueCommitted(const FText& NewText, ETextCommit::Type CommitType, int32 FieldIndex);
	/** Rebuilds the node's widgets on the next frame (never from inside one of its own callbacks). */
	void RefreshSoon();

	// ---- A switch's case values: a box beside each case's output pin ----

	/** One edit box per case (see MakeCaseValueBox). */
	TArray<TSharedPtr<SEditableText>> CaseEditBoxes;
	/** The case being edited, or INDEX_NONE. */
	int32 EditingCase = INDEX_NONE;
	/** Enter or Tab in a case box: the case to open once the node has rebuilt, or INDEX_NONE. */
	int32 PendingCaseEdit = INDEX_NONE;

	/**
	 * The case's values, shown on one line beside its pin; clicking edits them in place. With a View (an entry's, from a
	 * decorator): it shows and edits View->Shown, and writes View->Write(what's typed).
	 */
	TSharedRef<SWidget> MakeCaseValueBox(int32 Case, const struct FBangoConditionView* View = nullptr);
	/** Each case box's View.Write, for a box made with a view (applied as it's committed). */
	TMap<int32, TFunction<FString(const FString&)>> CaseViewWriters;
	/** The box beside a switch's Default output: like a case's, but greyed out and not editable. */
	TSharedRef<SWidget> MakeDefaultCaseBox(bool bEntry = false) const;
	/**
	 * What goes beside a case's (or entry's) pin, for a node without a rows area: its box, or for an entry drawn in its
	 * row, the box and its statements; while the debugger follows the script, an entry that didn't pass is dimmed and
	 * the one running is outlined.
	 */
	TSharedRef<SWidget> MakeCaseRow(int32 Case);
	/** Set by MakeCaseRow: the row it made holds statements, so it isn't held to a pin row's height. */
	bool bDecoratedRow = false;

	// ---- Entries drawn in their rows (statements that aren't nodes) ----

	/** The statements' output pins, made before their rows (AddPin), by pin name; and those a row has placed. */
	TMap<FName, TSharedPtr<SGraphPin>> StatementPinWidgets;
	TSet<FName> PlacedStatementPins;
	/** Statement Index's pin of entry Entry, for its row to place (once), or an empty widget. */
	TSharedRef<SWidget> TakeStatementPinWidget(int32 Entry, int32 Index);
	/** An entry drawn in its row, in the output column: its condition box, then a line per statement with its pin. */
	TSharedRef<SWidget> MakeRowStatements(int32 Entry);
	bool IsSwitchDefaultPin(const UEdGraphPin* Pin) const;
	void BeginEditingCase(int32 Case);
	void OnCaseCommitted(const FText& NewText, ETextCommit::Type CommitType, int32 Case);
	/** Enter applies and moves on to the next case (editing ends after the last); Tab wraps around; Shift goes back. */
	FReply OnCaseKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent, int32 Case);

	/** Set once Construct has made the widget: UpdateGraphNode lays out a rebuild only after that. */
	bool bConstructed = false;
};

/** Creates SBangoGraphNode widgets for Bango nodes. */
struct FBangoGraphNodeFactory : public FGraphPanelNodeFactory
{
	virtual TSharedPtr<SGraphNode> CreateNode(UEdGraphNode* Node) const override;
};
