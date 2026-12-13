#pragma once

#include "CoreMinimal.h"
#include "EdGraph/EdGraphNode.h"
#include "BangoGraph.h"
#include "BangoGraphEdit.h"
#include "BangoGraphLayout.h"
#include "BangoCommand.h"
#include "Layout/SlateRect.h"
#include "BangoEdGraphNode.generated.h"

/** What's wrong with a node's default, for a command that keeps its default itself (DefaultWhenAllConditional). */
enum class EBangoDefaultProblem : uint8
{
	None,
	/** There's a default, but an enabled entry has no condition (an `entry:`, which always passes): it can never run. */
	Unreachable,
	/** Every enabled entry has a condition, but there's no default: if none passes, nothing runs. */
	Missing,
};

/** How the script instance being debugged is using a node (SBangoScriptEditor's Debug dropdown). Drawn as an outline. */
enum class EBangoNodeDebugState : uint8
{
	None,
	/** It's running or paused on this node. */
	Paused,
	/** A call under way on the way there (a call to the function it's in, or further out). */
	CallStack,
	/** It stopped with an error here. */
	Failed,
};

/** A declaration (FBangoGraphDecl), kept on an entry node so that editing it can be undone. */
USTRUCT()
struct FBangoEdDecl
{
	GENERATED_BODY()

	UPROPERTY()
	FString Type;
	UPROPERTY()
	FString Name;
	UPROPERTY()
	bool bHasValue = false;
	UPROPERTY()
	FString Value;
	UPROPERTY()
	FString Comment;
	UPROPERTY()
	bool bPersistent = false;

	static FBangoEdDecl From(const FBangoGraphDecl& Decl)
	{
		FBangoEdDecl Out;
		Out.Type = Decl.Type;
		Out.Name = Decl.Name;
		Out.bHasValue = Decl.bHasValue;
		Out.Value = Decl.Value;
		Out.Comment = Decl.Comment;
		Out.bPersistent = Decl.bPersistent;
		return Out;
	}

	FBangoGraphDecl ToGraphDecl() const
	{
		FBangoGraphDecl Out;
		Out.Type = Type;
		Out.Name = Name;
		Out.bHasValue = bHasValue;
		Out.Value = Value;
		Out.Comment = Comment;
		Out.bPersistent = bPersistent;
		return Out;
	}
};

/**
 * One statement of an entry drawn in its row (IBangoNodeDecorator::DrawsEntryStatements): it isn't a node of its own
 * in the graph editor, but it's still a node in the text, with its NodeID, kept here so undo, copy and paste carry it.
 */
USTRUCT()
struct FBangoEdStatement
{
	GENERATED_BODY()

	/** EBangoGraphNodeKind: Call, or BlockCall for one with a block of its own. */
	UPROPERTY()
	uint8 KindValue = (uint8)EBangoGraphNodeKind::Call;
	/** Its NodeID in the text; 0 until the editor gives it one (BangoScriptEditor::BuildDocument). */
	UPROPERTY()
	int64 NodeID = 0;
	UPROPERTY()
	FString Text;
	UPROPERTY()
	FString Comment;
	UPROPERTY()
	bool bDisabled = false;
	/** Its position in the text's metadata, in grid units (not shown: it's drawn in its row). */
	UPROPERTY()
	int32 X = 0;
	UPROPERTY()
	int32 Y = 0;
	/** For one with a block: its output pin on the node is UBangoEdGraphNode::GetStatementPinName(PinKey). */
	UPROPERTY()
	int32 PinKey = 0;

	/** How it's laid out (its fields), from Text; and its compile error. Not saved. */
	FBangoNodeLayout Layout;
	FString ErrorMessage;

	EBangoGraphNodeKind GetKind() const { return (EBangoGraphNodeKind)KindValue; }
	bool HasBlock() const { return GetKind() == EBangoGraphNodeKind::BlockCall; }
};

/** An entry of a command node: whether its statements are drawn in its row, and if so, the statements. */
USTRUCT()
struct FBangoEdEntryRow
{
	GENERATED_BODY()

	UPROPERTY()
	bool bInRow = false;
	UPROPERTY()
	TArray<FBangoEdStatement> Statements;
};

/**
 * One Bango statement in the graph editor. Mirrors an FBangoGraphNode: its kind, NodeID, text and comment.
 * Pins: an exec input (except on entry nodes), then the True/False or Body outputs, then the main output
 * (Then/Completed, or an unnamed exec out).
 */
UCLASS()
class UBangoEdGraphNode : public UEdGraphNode
{
	GENERATED_BODY()

public:
	static const FName InPinName;
	static const FName NextPinName;
	/** A switch's Default output (its last branch). Named apart from the cases, so adding a case doesn't rename it. */
	static const FName DefaultPinName;
	/**
	 * The name of an output that leads into a block: Branch0, Branch1, ... (If's Do and Else, a loop's Do, a sequence's
	 * Scope 0, Scope 1, ..., a switch's cases). A switch's last branch is DefaultPinName instead: use GetBranchPin.
	 */
	static FName GetBranchPinName(int32 Branch);

	/** EBangoGraphNodeKind, stored as a byte for reflection. */
	UPROPERTY()
	uint8 KindValue = (uint8)EBangoGraphNodeKind::Call;

	UPROPERTY()
	int64 NodeID = 0;

	/** The node's editable text (see FBangoGraphNode::Text). */
	UPROPERTY()
	FString Text;

	/** A sequence's number of outputs (blocks): at least 1. Other kinds' outputs come from their kind. */
	UPROPERTY()
	int32 SequenceOutputs = 2;

	/**
	 * A switch's cases: each one's values as written, like `1, 2` (see FBangoGraphNode::CaseValues). One output each.
	 * A command node with entries (bEntries): each entry's condition, empty for `entry:`. One output each.
	 */
	UPROPERTY()
	TArray<FString> CaseValues;

	/** A command node whose block is an entry list (see FBangoGraphNode::bEntries): a row per entry, no Body. */
	UPROPERTY()
	bool bEntries = false;

	/** With bEntries: whether each entry is disabled. One per entry. */
	UPROPERTY()
	TArray<bool> EntryDisabled;

	/** Unused since slot entries (spec v0.156): the language has no `default:` entry. Always false; goes in stage 2. */
	UPROPERTY()
	bool bEntryDefault = false;

	/**
	 * With bEntries: each entry's slot number, ID (`ID:number`), `-> label` (empty for none) and flags
	 * (Bango::GraphEntryOnce, ...). One per entry. A slot stays with its row's place when rows move.
	 */
	UPROPERTY()
	TArray<int32> EntrySlots;
	UPROPERTY()
	TArray<int32> EntryIds;
	UPROPERTY()
	TArray<FString> EntryGotos;
	UPROPERTY()
	TArray<uint8> EntryFlags;
	/** Each entry's flags of its command's own (FBangoGraphNode::EntryCustomFlags): their names, a space between. */
	UPROPERTY()
	TArray<FString> EntryCustomFlags;
	/** An entry's command drawn as a node (FBangoGraphNode::bEntryCommand): laid out without the ID its entry line gives it. */
	UPROPERTY()
	bool bEntryCommand = false;
	/**
	 * Makes EntrySlots, EntryIds, EntryGotos and EntryFlags one per entry: an added one gets the next slot after the one
	 * before it and a new ID, or, if the command's entries are keyed by their text (NewEntriesAreKeyed), no ID.
	 */
	void SyncEntryData();
	/** Whether the entry has no `ID:`: its command takes its ID from its line's text key (Bango::GraphEntryKeyed). */
	bool IsKeyedEntry(int32 Entry) const { return EntryFlags.IsValidIndex(Entry) && (EntryFlags[Entry] & Bango::GraphEntryKeyed) != 0; }
	/** Whether a new entry of this command is keyed by its text: every command its entries may hold takes its ID so. */
	bool NewEntriesAreKeyed() const;
	/**
	 * Makes the entry keyed by its text, or not, as its command is (it has one): one that stops being keyed and has no ID
	 * gets a new one. Part of the change that gave the entry its command (call after Modify).
	 */
	void UpdateEntryKeyed(int32 Entry);
	/** An entry ID no entry of this graph's nodes has (the next after the highest). */
	int32 MakeNewEntryId() const;

	/**
	 * With bEntries: one per entry. An entry drawn in its row has its statements here (they aren't nodes), its own
	 * output is hidden and unwired, and each of its statements with a block has an output pin of its own.
	 */
	UPROPERTY()
	TArray<FBangoEdEntryRow> EntryRows;

	/** The next free key for a statement's output pin (FBangoEdStatement::PinKey). */
	UPROPERTY()
	int32 NextStatementPinKey = 1;

	/** True for nodes in a function's graph (a function graph's entry node's Text is the signature). */
	UPROPERTY()
	bool bInFunctionGraph = false;

	/**
	 * The section (`=== name ===`) it's in (FBangoGraphNode::SectionID): its Section node, in this graph; none for the
	 * main script's own code. Set reading the text, changed by Move to Section, written from here; not copied with the
	 * node (a pasted node is in the main script's own code). Use GetSectionNode.
	 */
	UPROPERTY(TextExportTransient, DuplicateTransient)
	TObjectPtr<UBangoEdGraphNode> SectionNode;

	/** A Section node's box, as last drawn (graph units; BangoSectionBoxes::GetBoxes): where a new node joins it. */
	FBox2f SectionBox = FBox2f(ForceInit);

	/** How the node is shown: title and fields (see BangoGraphLayout.h). Rebuilt whenever Text changes. */
	FBangoNodeLayout Layout;


	/**
	 * A Then jump (FBangoGraphNode::ThenGoto): the label its Then pin goes to, shown as a tag beside the pin. Empty for
	 * none. The pin isn't wired while it has one: wiring it takes the jump off, and setting one takes the wire off.
	 */
	UPROPERTY()
	FString ThenGoto;

	/**
	 * A label badge (FBangoGraphNode::InLabel): the label on its input pin, shown as a tag left of it. Empty for none.
	 * Made by wiring a second output into an input that already has one (UBangoEdGraphSchema::TryCreateConnection).
	 */
	UPROPERTY()
	FString InLabel;

	/**
	 * `<once:UID>` (FBangoGraphNode::bOnce, OnceUid): it runs only the first time it's reached, per owner. Shown and
	 * toggled by the once badge right of its title (SBangoGraphNode). OnceUid is unique across the project.
	 */
	UPROPERTY()
	bool bOnce = false;
	UPROPERTY()
	int64 OnceUid = 0;

	/**
	 * Where each entry's goto line starts, as its anchor (FBangoNodeDecoratorContext::MakeEntryGotoAnchor) was last
	 * drawn: a point in the panel's draw space and the frame (GFrameCounter) it was drawn in. Not saved.
	 */
	struct FEntryGotoAnchor
	{
		FVector2f Point = FVector2f::ZeroVector;
		uint64 Frame = 0;
		/**
		 * Where it was last drawn on its node, from the node's top left, in graph units (set by the wire drawer): for its
		 * goto line while it isn't drawn (its node zoomed out to a summary, v0.247).
		 */
		mutable FVector2f NodeOffset = FVector2f::ZeroVector;
		mutable bool bHasNodeOffset = false;
		/** Its tag's whole box as last drawn (draw space), and on which frame (SBangoJumpTag's OnDrawn). */
		FSlateRect Rect;
		uint64 RectFrame = 0;
		/**
		 * That box from the node's top left, and its size, in the node's units (SBangoGraphNode::PaintTagPlaces, drawn
		 * in full): a see-through box is drawn there while the node is zoomed out (v0.249).
		 */
		FVector2f RectOffset = FVector2f::ZeroVector;
		FVector2f RectSize = FVector2f::ZeroVector;
		bool bHasRect = false;
	};
	TArray<FEntryGotoAnchor> EntryGotoAnchors;
	/** Where its Then jump's tag (SBangoGraphPin) was last drawn: its right side, halfway down. Not saved. */
	FEntryGotoAnchor ThenGotoAnchor;
	/** Where its label badge was last drawn: its left side, halfway down (where goto lines end). Not saved. */
	FEntryGotoAnchor InLabelAnchor;
	/**
	 * Where each of its pins was last drawn, by pin name (SBangoGraphPin::OnPaint): its top left from the node's top
	 * left, and its size, in graph units. The wire drawer ends wires there while the node is zoomed out to a summary
	 * and its pins aren't drawn (v0.247). Not saved.
	 */
	struct FPinPaintPlace
	{
		FVector2f Offset = FVector2f::ZeroVector;
		FVector2f Size = FVector2f::ZeroVector;
	};
	TMap<FName, FPinPaintPlace> PinPaintPlaces;

	/**
	 * BangoScripts' slot entry rows (FBangoSlotEntryRows): each entry's slot box as last built, and the entry whose box
	 * gets keyboard focus once it's drawn (Enter in a slot box moves on to the next entry's), or INDEX_NONE. Not saved.
	 */
	TArray<TWeakPtr<SWidget>> SlotEntryBoxes;
	/**
	 * Whether its graph is zoomed out to Medium detail or further (zoom -3 and out; set each frame its node widget is
	 * drawn, SBangoGraphNode::UpdateDetail): parts only for editing are hidden, keeping their space (spec v0.247). Not saved.
	 */
	bool bZoomedOut = false;
	int32 PendingSlotFocusEntry = INDEX_NONE;
	/** When it was asked for (FPlatformTime::Seconds): a rebuild much later (an edit with no rebuild, then another) doesn't take focus. */
	double PendingSlotFocusTime = 0.0;

	/** Commands and this script's functions, for layouts. Shared by all nodes of the open script. */
	TSharedPtr<const FBangoNodeLayoutContext> LayoutContext;

	/**
	 * The main Script Start node only: the script's `#TEXT_NAMESPACE "..."` line, edited in the SCRIPT CONFIG panel
	 * (SetLocNamespace). Kept here, not in Text, since it isn't part of the inputs line.
	 */
	UPROPERTY()
	bool bHasLocNamespace = false;
	UPROPERTY()
	FString LocNamespace;

	/**
	 * The main Script Start node only: the script's `#USES_GRAPH_EDITOR` line, so it's saved with its node metadata.
	 * Turned on once nodes are moved in a script with at least the project's Large Script Threshold of nodes.
	 */
	UPROPERTY()
	bool bUsesGraphEditor = false;

	/** Dragged in the graph editor since the script editor last looked (SBangoGraphNode::MoveTo). Not saved. */
	UPROPERTY(Transient)
	bool bMovedByUser = false;

	/** Entry nodes only: the script variables declared at the top of this graph (FBangoGraph::ScriptVars). Edited in the Script Variables list. */
	UPROPERTY()
	TArray<FBangoEdDecl> ScriptVars;

	/** The main Script Start node only: the file's globals (FBangoGraphDocument::Globals). Edited in the Globals list. */
	UPROPERTY()
	TArray<FBangoEdDecl> Globals;

	/**
	 * The main Script Start node only: the script's description, the comment lines the file starts with
	 * (FBangoGraphDocument::Description). Not shown on the node; edited in the Script Description box.
	 */
	UPROPERTY()
	FString Description;

	/** For the debugger: how the script instance being debugged is using this node. Set by the script editor; not saved. */
	EBangoNodeDebugState DebugState = EBangoNodeDebugState::None;
	/**
	 * A command with entries, while the debugger follows a copy of the script with its block open: which entries
	 * passed when last worked out, and the one running (-1 none). Not saved.
	 */
	bool bHasEntryDebug = false;
	TArray<bool> DebugEntryPassed;
	int32 DebugRunningEntry = -1;
	/** The statement drawn in a row the debugged copy is at, else -1 for both. Not saved. */
	int32 DebugStatementEntry = -1;
	int32 DebugStatementIndex = -1;
	/** The statement drawn in a row that was just inserted or moved, for its row to focus once, else -1 for both. Not saved. */
	int32 FocusStatementEntry = -1;
	int32 FocusStatementIndex = -1;
	/**
	 * What the node menu about to open is for (FBangoNodeDecoratorContext::SetMenuTarget): an entry, and a statement
	 * drawn in its row or -1 for the entry's own row; -1 for both, none. Read (and cleared) as the menu is made. Not saved.
	 */
	mutable int32 MenuTargetEntry = -1;
	mutable int32 MenuTargetStatement = -1;
	/** For the debugger's trail: when the script being debugged last ran this node (FPlatformTime::Seconds), or 0. Fades out. */
	double DebugPingTime = 0.0;

	/** Text fields whose Key, Namespace and Notes rows are shown (see SBangoGraphNode). Not saved. */
	TSet<int32> ExpandedTextFields;

	/**
	 * For nodes: show the whole header as one Expression row even when it's a simple counting loop (the node's
	 * Expression toggle). Not saved.
	 */
	bool bShowExpression = false;

	/** True for the main graph's Script Start node, which shows the Loc Namespace row. */
	bool IsScriptEntry() const { return IsEntry() && !bInFunctionGraph; }

	/** The field the last compile error points at, or INDEX_NONE. */
	int32 ErrorField = INDEX_NONE;
	/** A switch's case the last compile error is on, or INDEX_NONE. */
	int32 ErrorCase = INDEX_NONE;

	/** Warnings from the last compile (like a placeholder with no value), each on a field. Shown in yellow. */
	TArray<Bango::FBangoFieldWarning> FieldWarnings;

	/** The warning on a field, or null. */
	const Bango::FBangoFieldWarning* FindFieldWarning(int32 FieldIndex) const
	{
		return FieldWarnings.FindByPredicate([FieldIndex](const Bango::FBangoFieldWarning& Warning) { return Warning.Field == FieldIndex; });
	}

	bool IsFunctionEntry() const { return IsEntry() && bInFunctionGraph; }

	/**
	 * Rebuilds Layout from Text. Clears any compile error, and shows a layout problem (like an unknown command)
	 * as an error on the node instead.
	 */
	void UpdateLayout();

	/**
	 * Sets one field (see Bango::SetNodeField) as an undoable edit. On failure nothing changes and OutError
	 * says why.
	 */
	bool SetFieldValue(int32 FieldIndex, const FString& Value, FString& OutError);
	/**
	 * Replaces a command node's whole text (FBangoNodeDecoratorContext::SetNodeText) as an undoable edit: still one
	 * call, of a command of the same kind (with a block or without), and the same command if its entries are drawn in
	 * their rows. On failure nothing changes and OutError says why.
	 */
	bool SetNodeText(const FString& NewText, FString& OutError);

	/**
	 * The main Script Start node only: sets the script's namespace (the #TEXT_NAMESPACE line) as an undoable
	 * edit, from what was typed in SCRIPT CONFIG (a name, without quotes). Spaces around it are dropped; empty removes the
	 * line. False if nothing changed.
	 */
	bool SetLocNamespace(const FString& Typed);


	/**
	 * Shows a compile error on the node, pointing at a field if FieldIndex isn't INDEX_NONE (or at a switch's case, if
	 * CaseIndex isn't). Replaces a warning banner.
	 */
	void SetCompileError(const FString& Message, int32 FieldIndex, int32 CaseIndex = INDEX_NONE);

	/**
	 * Finds this node's compile warnings (Bango::GetNodeWarnings) and shows them: a yellow outline on each field,
	 * and a WARNING! banner unless the node already shows an error. Returns how many there are.
	 */
	int32 UpdateCompileWarnings();

	EBangoGraphNodeKind GetKind() const { return (EBangoGraphNodeKind)KindValue; }
	bool IsEntry() const { return GetKind() == EBangoGraphNodeKind::Entry; }
	/** A bend in a wire: shown as a small dot with an input and an output, no title and no fields. */
	bool IsReroute() const { return GetKind() == EBangoGraphNodeKind::Reroute; }
	/**
	 * A Label, or a Go To, whose name starts with `_`: drawn as a small knot with its name above it, as a reroute is
	 * (SBangoGraphNode's compact form), not as a full node. Only the drawing differs.
	 */
	bool IsCompactJump() const
	{
		const EBangoGraphNodeKind Kind = GetKind();
		return (Kind == EBangoGraphNodeKind::Label || Kind == EBangoGraphNodeKind::Goto) && Text.TrimStart().StartsWith(TEXT("_"));
	}

	/**
	 * Every node but an entry, a reroute or a section's header can be turned off (Disable Node). It's kept in
	 * UEdGraphNode's EnabledState.
	 */
	bool CanBeDisabled() const { return !IsEntry() && !IsReroute() && GetKind() != EBangoGraphNodeKind::Section; }
	/** True if the node is off: it's written between slash-star and star-slash, and does nothing when the script runs. */
	bool IsDisabledNode() const { return CanBeDisabled() && GetDesiredEnabledState() != ENodeEnabledState::Enabled; }

	UEdGraphPin* GetInputPin() const { return FindPin(InPinName, EGPD_Input); }
	UEdGraphPin* GetNextPin() const { return FindPin(NextPinName, EGPD_Output); }
	UEdGraphPin* GetBranchPin(int32 Branch) const;
	/** How many outputs lead into blocks (see Bango::GetGraphNodeBranchCount): a sequence's or switch's own count. */
	int32 GetBranchCount() const;

	bool IsSequence() const { return GetKind() == EBangoGraphNodeKind::Sequence; }
	/** A sequence's Add pin: a new last output, as an undoable edit. */
	void AddSequenceOutput();
	/** A sequence's Remove pin: takes out one output (its wire goes too), moving the later ones up. Never the last one left. */
	void RemoveSequenceOutput(int32 Branch);
	bool CanRemoveSequenceOutput() const { return IsSequence() && GetBranchCount() > 1; }

	bool IsSwitch() const { return GetKind() == EBangoGraphNodeKind::Switch; }
	/** A switch's Add pin: a new case (with no value yet) after the others, before Default, as an undoable edit. */
	void AddSwitchCase();
	/** Takes out one case and its output (its wire goes too), moving the later ones up. Default stays. */
	void RemoveSwitchCase(int32 Case);
	/** Sets a case's values (see Bango::ValidateCaseValues; empty is allowed while it's being filled in) as an undoable edit. */
	bool SetCaseValues(int32 Case, const FString& Values, FString& OutError);
	/** Slot entries (FBangoNodeDecoratorContext::SetEntrySlot, SetEntryGoto, SetEntryFlag): each one undoable change; false, with why, if refused. */
	bool SetEntrySlot(int32 Entry, int32 Slot, FString& OutError);
	bool SetEntryGoto(int32 Entry, const FString& Label, FString& OutError);
	bool SetEntryFlag(int32 Entry, uint8 Flag, bool bOn, FString& OutError);
	/** Whether its Then pin can carry a jump (`-> label`): a node with a Then that doesn't already jump away, not an entry's command. */
	bool CanHaveThenJump() const;
	/**
	 * The Section node of the section it's in (SectionNode, while that's still a Section node in this graph), or null for
	 * the main script's own code. A Section node is in its own section, but this gives null for it. GraphNodes: its
	 * graph's nodes, as a set, for a caller asking for many nodes (else Graph->Nodes is searched, each call).
	 */
	UBangoEdGraphNode* GetSectionNode(const TSet<const UEdGraphNode*>* GraphNodes = nullptr) const;
	/** Whether it can be moved into a section: a node of the main graph that isn't an entry or a Section node. */
	bool CanBeInSection() const;
	/**
	 * Moves Nodes, and every node wired after each of them (and in their blocks), into Section's section (null: the main
	 * script's own code), as one undoable change (spec section 12, Sections).
	 */
	static void MoveNodesToSection(const TArray<UBangoEdGraphNode*>& Nodes, UBangoEdGraphNode* Section);
	/**
	 * The section whose box (as last drawn, SectionBox) holds Point in Graph: of several, the one whose Section node is
	 * nearest. Null for none. Where a node made from the menu, or pasted, joins (spec section 12, Sections).
	 */
	static UBangoEdGraphNode* FindSectionBoxAt(const UEdGraph* Graph, const FVector2f& Point);
	/** Sets or (empty) removes its Then jump as one undoable change; a jump takes the Then pin's wire off. False, with why, if refused. */
	bool SetThenGoto(const FString& Label, FString& OutError);
	/**
	 * Whether its graph has a label named Name (a Label node, or a node's badge): a jump to another is shown in red. For
	 * drawing: the graph's labels are gathered once a frame (and again if its node count changes).
	 */
	bool GraphHasLabel(const FString& Name) const;
	/** How many labels named Name its graph has (Label nodes and badges): more than one is a compile error. */
	int32 CountGraphLabels(const FString& Name) const;
	/** The label it is: a Label node's name, or its badge (InLabel, if it can have one); empty for none. */
	FString GetLabelName() const;
	/** Whether it can have a label badge (Bango::CanHaveLabelBadge, and not an entry's command or a compact knot). */
	bool CanHaveLabelBadge() const;
	/** Whether it can be `<once:UID>`: a call (a command's or a function's, or a command with a block), not an entry's command. */
	bool CanHaveOnce() const;
	/** Turns `<once:UID>` on (with a new random free UID: MakeRandomUniqueId) or off, as one undoable change. */
	void SetOnce(bool bOn);
	/**
	 * Renames its badge, and every jump to it in its graph (gotos, Then jumps, entries' `->`), as one undoable change.
	 * Empty takes the badge off, if nothing jumps to it. False, with why, if refused.
	 */
	bool RenameInLabel(const FString& NewName, FString& OutError);
	/** Split into Label Node: its badge becomes a Label node wired into its input (the wires into it move to the Label). */
	UBangoEdGraphNode* SplitLabelBadge(FString& OutError);
	/**
	 * Collapse Label: for an enabled Label node whose Then is wired into a node that can have a badge, has none, and
	 * has no other wire into it: that node. Else null.
	 */
	UBangoEdGraphNode* GetLabelCollapseTarget() const;
	/** Collapse Label: this Label node becomes that node's badge, and is deleted; the wires into it go into that node. */
	bool CollapseLabel(FString& OutError);
	/** Renames label OldName (Label nodes and badges) and every jump to it in Graph, without a transaction of its own. */
	static void RenameLabelInGraph(UEdGraph* Graph, const FString& OldName, const FString& NewName);
	/** A label name nothing in Graph uses yet: `_001`, `_002`, ... (Bango::IsAutoLabelName) */
	static FString MakeAutoLabelName(const UEdGraph* Graph);
	/** An explicit label name nothing in Graph uses yet: `L001`, `L002`, ... (for a full Go To node). */
	static FString MakeExplicitLabelName(const UEdGraph* Graph);
	/** A label name nothing in Graph uses yet: Prefix and 3 digits, the first free one. */
	static FString MakeFreeLabelName(const UEdGraph* Graph, const TCHAR* Prefix);
	/** Whether anything in Graph jumps to Name: a Go To node, a Then jump or an entry's `->`. */
	static bool HasJumpsTo(const UEdGraph* Graph, const FString& Name);
	/**
	 * After a jump to Name was taken off: if Name is one the editor made (IsGeneratedLabelName: `_001` or `L001`) and
	 * nothing jumps to it any more, the badges with that name go too (they only stood for the connection). No
	 * transaction of its own.
	 */
	static void RemoveUnusedAutoBadge(UEdGraph* Graph, const FString& Name);
	/**
	 * Whether Name is a label name the editor makes: automatic (`_001`, Bango::IsAutoLabelName) or explicit (`L001`,
	 * MakeExplicitLabelName): `L` and only digits. Such a label goes when nothing jumps to it any more.
	 */
	static bool IsGeneratedLabelName(const FString& Name);
	/** The labels this node jumps to (a Go To node's, its Then jump, its entries' `->`), for RemoveUnusedAutoBadge once it's deleted. */
	TArray<FString> GetJumpLabels() const;
	/**
	 * Wiring an entry's pin (spec v0.208): entry Entry jumps to Target instead: to its label (a Label node's name, or
	 * its badge), giving it an automatic badge (`_001`) if it has neither. No transaction of its own. False if Target
	 * can't be jumped to.
	 */
	bool JumpEntryTo(int32 Entry, UBangoEdGraphNode* Target);
	/** Whether Pin is the output of an entry drawn in its row: wiring it makes the entry jump (JumpEntryTo). */
	bool IsEntryJumpPin(const UEdGraphPin* Pin, int32* OutEntry = nullptr) const;

	/**
	 * Unique IDs (spec section 7): gives the UniqueId commands' calls in this node's texts (its text, case values and
	 * row statements) a random free UID (MakeRandomUniqueId): those with none yet (`Once()`), or, with bReplaceAll (a
	 * pasted or duplicated copy), every one. No transaction of its own; the caller has one. True if anything changed.
	 */
	bool FillUniqueIds(bool bReplaceAll);
	/**
	 * A random UID of 6 digits (100000 to 999999) that's in no Bango Script asset of the project (as last saved, or as
	 * it is if loaded: Bango::CollectProjectUniqueIds), no node of Graph, and not in Taken; it's added to Taken.
	 */
	static int64 MakeRandomUniqueId(const UEdGraph* Graph, const IBangoCommandLookup& Commands, TSet<int64>& Taken);
	/** Merge into Jump: this Go To node, wired from one node's Then, becomes that node's Then jump (and is deleted). */
	UBangoEdGraphNode* GetMergeableJumpSource() const;
	bool MergeIntoJump(FString& OutError);
	/** Split into Go To Node: its Then jump becomes a Go To node wired after it. */
	UBangoEdGraphNode* SplitThenJump(FString& OutError);
	/** Turns a flag of the command's own (FBangoCommandSignature::EntryFlag) on or off; on turns off those it excludes. */
	bool SetEntryCustomFlag(int32 Entry, const FString& Name, bool bOn, FString& OutError);
	/** The command's own entry flags (FBangoCommandSignature::EntryFlags), or none. */
	const TArray<FBangoEntryFlagInfo>& GetEntryFlagInfos() const;
	/** Whether entry Entry has the command's own flag Name. */
	bool HasEntryCustomFlag(int32 Entry, const FString& Name) const;
	/**
	 * Whether entries with these slots and flags are in a right order (slots going up, fallbacks last in a slot of their
	 * own), as the compiler checks; for showing a warning only, not for refusing an edit (v0.245).
	 */
	static bool CheckEntryOrder(const TArray<int32>& Slots, const TArray<uint8>& Flags, FString& OutError);
	/**
	 * Whether entry Entry's <tailOnly>, if it has one, is where it can be (not on a fallback, and with an entry that
	 * isn't disabled above it), as the compiler checks; for showing a warning only, not for refusing an edit.
	 */
	static bool CheckEntryTailOnly(const TArray<uint8>& Flags, const TArray<bool>& Disabled, int32 Entry, FString& OutError);
	/** The case (or entry) an output pin is for, or INDEX_NONE (Default, Then, the input, or neither kind of node). */
	int32 GetCaseOfPin(const UEdGraphPin* Pin) const;

	/** A command node whose block is an entry list: its rows are like a switch's cases (CaseValues), without Default. */
	bool IsEntries() const { return GetKind() == EBangoGraphNodeKind::BlockCall && bEntries; }
	/** A switch, or a command with entries: a box beside each of its outputs (CaseValues). */
	bool HasCaseRows() const { return IsSwitch() || IsEntries(); }
	/** The command takes entries (FBangoCommandSignature::Entries), and whether they're optional (it can also have an ordinary block). */
	bool TakesEntries() const;
	bool TakesOptionalEntries() const;
	/** Moves an entry (its condition, whether it's disabled, and its wire) up (Delta -1) or down (+1), as an undoable edit. */
	void MoveEntry(int32 Entry, int32 Delta);
	/** Disables or enables one entry, as an undoable edit. */
	void SetEntryDisabled(int32 Entry, bool bDisabled);
	/** A command with optional entries and an ordinary block: its block becomes one `entry:` holding what was in it. */
	void UseEntries();
	/** The other way, for one entry with no condition. */
	void UsePlainBlock();
	bool CanUsePlainBlock() const { return IsEntries() && !bEntryDefault && TakesOptionalEntries() && CaseValues.Num() == 1 && CaseValues[0].IsEmpty() && !(EntryDisabled.IsValidIndex(0) && EntryDisabled[0])
		&& !(IsEntryInRow(0) && EntryRows[0].Statements.Num() > 0); }
	/** The entries end with `default:`, and whether Entry is it. */
	bool HasDefaultEntry() const { return IsEntries() && bEntryDefault && CaseValues.Num() > 0; }
	bool IsDefaultEntry(int32 Entry) const { return HasDefaultEntry() && Entry == CaseValues.Num() - 1; }
	/** Adds `default:` at the end, as an undoable edit. Not with an enabled `entry:`, which always passes (the default would never run). */
	void AddDefaultEntry();
	bool CanAddDefaultEntry() const;
	/**
	 * Whether its command keeps its default itself (FBangoCommandSignature::DefaultWhenAllConditional): there exactly
	 * when every enabled entry has a condition (ApplyDefaultRule, after every edit of the entries).
	 */
	bool AddsDefaultItself() const;
	/** For such a command: what's wrong with the default as it is (None for any other), and why, for its mark and warning. */
	EBangoDefaultProblem GetDefaultProblem(FString& OutReason) const;
	/** Whether the default holds nothing: nothing wired to its pin, no statements in its row. */
	bool IsDefaultEmpty() const;
	/** Whether Pin is the output of a default that can never run (GetDefaultProblem's Unreachable): it and its wire are drawn red. */
	bool IsUnreachableDefaultPin(const UEdGraphPin* Pin) const;
	/**
	 * For a command that keeps its default itself: adds an empty default when every enabled entry has a condition and
	 * there's none; removes it, if it holds nothing, when an enabled entry has no condition. Done at the end of each
	 * edit of the entries (inside its undoable change); kept, and marked, when the default isn't empty.
	 */
	void ApplyDefaultRule();
	/** How many edits of the entries are under way (the outermost applies the default rule as it ends). */
	int32 DefaultRuleDepth = 0;
	/** (In an edit that's under way:) adds a row at the end, with its output pin above Then (or Default); swaps two entries' rows, wires and all. */
	void AddCaseRow();
	void SwapEntryRows(int32 Entry, int32 Other);

	// ---- Entries drawn in their rows (IBangoNodeDecorator::DrawsEntryStatements) ----

	/** The output pin name of a statement drawn in a row. */
	static FName GetStatementPinName(int32 PinKey);
	/** Whether entry Entry's statements are drawn in its row. */
	bool IsEntryInRow(int32 Entry) const { return IsEntries() && EntryRows.IsValidIndex(Entry) && EntryRows[Entry].bInRow; }
	/** What the command's entries may hold (its signature's EntriesHold); false if it doesn't say. */
	bool GetEntryHold(FBangoEntryHold& OutHold) const;
	/** Whether a new, empty entry Entry would be drawn in its row: the command says what its entries hold, and its decorator asks. */
	bool WouldDrawEntryInRow(int32 Entry) const;
	/** The statement whose output Pin is, or false. */
	bool FindStatementOfPin(const UEdGraphPin* Pin, int32& OutEntry, int32& OutIndex) const;
	/** The output pin of a statement drawn in a row (one with a block), or null. */
	UEdGraphPin* GetStatementPin(int32 Entry, int32 Index) const;
	/** A decorator's name for Pin (Bango::NodePins: In, Then, Body, Entry2, Default, Entry0.Statement1), or NAME_None. */
	FName GetDecoratorPinName(const UEdGraphPin* Pin) const;
	/** The pin a decorator calls Name, or null. */
	UEdGraphPin* FindDecoratorPin(FName Name) const;
	/** The statement drawn in a row whose NodeID is NodeID, or false. */
	bool FindStatement(int64 NodeID, int32& OutEntry, int32& OutIndex) const;
	/** Shows a compile error on a statement drawn in a row (and on the node, as for any error). */
	void SetStatementError(int32 Entry, int32 Index, const FString& Message);
	/** The statement edits a row makes (FBangoNodeDecoratorContext): each an undoable change. False, with why, if refused. */
	bool InsertEntryStatement(int32 Entry, int32 Index, const FString& Statement, FString& OutError);
	bool RemoveEntryStatement(int32 Entry, int32 Index, FString& OutError);
	bool MoveEntryStatement(int32 FromEntry, int32 FromIndex, int32 ToEntry, int32 ToIndex, FString& OutError);
	/**
	 * Moves a statement drawn in a row to an entry drawn in its row of another node of the graph whose entries hold it
	 * (or of this one), as one undoable change: its comment, ID, disabled state, block and the wire on its pin go with it.
	 */
	bool MoveEntryStatementToNode(int32 FromEntry, int32 FromIndex, UBangoEdGraphNode* ToNode, int32 ToEntry, int32 ToIndex, FString& OutError);
	/**
	 * Moves entry Entry (its condition, whether it's disabled, its statements, and the wires on its pins) to become entry
	 * ToEntry of ToNode, a node of the same command in the graph, or of this node (to any place, in one change), as one
	 * undoable change. Entries stay above a default; a default goes last, to a node without one.
	 */
	bool MoveEntryToNode(int32 Entry, UBangoEdGraphNode* ToNode, int32 ToEntry, FString& OutError);
	/**
	 * Takes a statement drawn in a row out of its entry, to be a node of its own on the graph at GraphPosition (snapped
	 * to the grid), as one undoable change: its ID, comment and disabled state go with it, and the wire on an option's
	 * pin moves to the new node's Body. Its In and Then are unwired. The new node, or null (OutError says why).
	 */
	UBangoEdGraphNode* MoveEntryStatementToGraph(int32 Entry, int32 Index, const FVector2f& GraphPosition, FString& OutError);
	/**
	 * Takes entry Entry out, to be the one entry of a new node of the same command at GraphPosition, with this node's
	 * text (its arguments) copied: its condition, disabled state, statements and the wires on its pins go with it.
	 * One undoable change. The new node, or null.
	 */
	UBangoEdGraphNode* MoveEntryToGraph(int32 Entry, const FVector2f& GraphPosition, FString& OutError);
	/**
	 * Whether Node, a node of the same graph, can go into entry Entry, drawn in its row, as a statement: one call of a
	 * command the entry holds (of its kind: with a block or without), with room for it, and with nothing wired to its
	 * In or Then (only its Body may be wired).
	 */
	bool CanMoveNodeIntoEntry(const UBangoEdGraphNode* Node, int32 Entry, FString& OutError) const;
	/**
	 * Moves Node into entry Entry, before statement Index, as one undoable change: it stops being a node, its ID,
	 * comment and disabled state going with it, and the wire on its Body moving to the statement's pin.
	 */
	bool MoveNodeIntoEntry(UBangoEdGraphNode* Node, int32 Entry, int32 Index, FString& OutError);
	/** A new entry, with no condition, put at Entry (0 first; below the others, above the default, at most), as an undoable edit. */
	bool InsertEntryAt(int32 Entry, FString& OutError);
	/**
	 * Splits entry Entry, drawn in its row, at statement FromStatement: a new entry, with no condition, just below it,
	 * takes its statements from that one on (none, for its count), with their comments, blocks and wires. An undoable edit.
	 */
	bool SplitEntry(int32 Entry, int32 FromStatement, FString& OutError);
	/**
	 * Whether entry Entry's statements can move up into the entry above it (MergeEntryUp): both drawn in their rows,
	 * Entry not the first, and room for them there (an entry of a command whose entries hold one holds just one).
	 */
	bool CanMergeEntryUp(int32 Entry) const;
	/**
	 * Deletes entry Entry, moving its statements to the end of the entry above it, in their order, with their
	 * comments, blocks and wires (they take on that entry's disabled state). One undoable edit.
	 */
	bool MergeEntryUp(int32 Entry, FString& OutError);
	/**
	 * The menu's Delete Entry: deletes entry Entry with what it holds, except that if it isn't the first and holds
	 * lines, it first asks (a modal dialog) whether to delete them too or move them up (MergeEntryUp), or cancel.
	 */
	void DeleteEntryAsking(int32 Entry);
	bool SetEntryStatementDisabled(int32 Entry, int32 Index, bool bDisabled, FString& OutError);
	bool SetStatementFieldValue(int32 Entry, int32 Index, int32 FieldIndex, const FString& Value, FString& OutError);
	/** Replaces a statement's whole text in its entry's row: one its entry holds, of the same kind (with a block or without). */
	bool SetEntryStatementText(int32 Entry, int32 Index, const FString& NewText, FString& OutError);
	/** (In an edit:) puts a new output pin for a statement just after the input, where statement pins go. */
	UEdGraphPin* CreateStatementPin(int32 PinKey);
	/** (In an edit:) takes out a statement's output pin, its wire too (the nodes on it stay). */
	void RemoveStatementPin(int32 PinKey);

	/** The decorator another module registered for the command this node calls (Bango::RegisterNodeDecorator), or null. */
	TSharedPtr<class IBangoNodeDecorator> GetNodeDecorator() const;
	/** What a decorator is told about this node; SetFieldValue sets a field as an undoable edit (SetFieldValue, below). */
	struct FBangoNodeDecoratorContext MakeDecoratorContext() const;

	//~ Begin UEdGraphNode
	virtual void AllocateDefaultPins() override;
	/** A decorated command's icon, if its decorator gives one. */
	virtual FSlateIcon GetIconAndTint(FLinearColor& OutColor) const override;
	virtual bool ShowPaletteIconOnNode() const override;
	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FLinearColor GetNodeTitleColor() const override;
	virtual FText GetTooltipText() const override;
	virtual FText GetPinDisplayName(const UEdGraphPin* Pin) const override;
	/** A default that can never run says why on its pin. */
	virtual void GetPinHoverText(const UEdGraphPin& Pin, FString& HoverTextOut) const override;
	/** A reroute is drawn like Blueprint's: one point that is both its input (pin 0) and its output (pin 1). */
	virtual bool ShouldDrawNodeAsControlPointOnly(int32& OutInputPinIndex, int32& OutOutputPinIndex) const override;
	virtual bool CanUserDeleteNode() const override { return !IsEntry(); }
	virtual bool CanDuplicateNode() const override { return !IsEntry(); }
	/** Bango nodes only go in Bango graphs (pasting them into a Blueprint, or Blueprint nodes into a Bango graph, is refused). */
	virtual bool CanCreateUnderSpecifiedSchema(const UEdGraphSchema* Schema) const override;
	/** An entry node is never pasted: each graph has exactly one. */
	virtual bool CanPasteHere(const UEdGraph* TargetGraph) const override;
	virtual void PostEditUndo() override;
	/** Wiring its Then pin takes its Then jump off (in the same change). */
	virtual void PinConnectionListChanged(UEdGraphPin* Pin) override;
	/** Disable Node / Enable Node (FBangoGraphCommands), for the node's right-click menu. */
	virtual void GetNodeContextMenuActions(class UToolMenu* Menu, class UGraphNodeContextMenuContext* Context) const override;
	//~ End UEdGraphNode
};
