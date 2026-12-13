#pragma once

#include "CoreMinimal.h"
#include "Textures/SlateIcon.h"
#include "BangoCommand.h"

class SWidget;
class UEdGraphNode;
struct FBangoCommandSignature;
struct FBangoNodeLayout;

/**
 * Lets another editor module change how the graph editor draws the nodes of its commands (spec section 15, Node
 * decorators): their title, its colour and icon, the widget for any of their fields' values (a speaker list, a big
 * box for a line of dialogue), the whole middle of the node in place of its fields (MakeFieldsArea), rows under it
 * the node's whole width (MakeRowsArea: a row per entry, with its lines or options), and where any of its pins go
 * (FBangoNodeDecoratorContext::MakePinWidget, by name: Bango::NodePins). Everything else stays the graph editor's:
 * the pins' wiring, editing by typing, undo, errors and the debugger's outline.
 *
 * A node is drawn as its title, then the band (the input pin column, the fields, the output pin column), then the
 * decorator's rows, if it gives any:
 *
 *     | Title                                 |
 *     | (In) | fields area           | (Then) |
 *     | rows area                             |
 *     |   entry 1: condition, line, line  (o) |
 *
 * The node's text is still what's saved: a decorator's widget changes a field through the context's SetFieldValue,
 * which edits the text as typing in the field would (one undoable change), and the node is drawn again from it.
 *
 * Register one per command name when the module starts, and unregister it when it shuts down (before the module's
 * code is gone):
 *
 *     Bango::RegisterNodeDecorator(TEXT("SpeechLine"), MakeShared<FMySpeechLineDecorator>());
 *     ...
 *     Bango::UnregisterNodeDecorator(TEXT("SpeechLine"));
 *
 * It's used for nodes that call the command: a command's node or a block command's (the command's name is
 * FBangoNodeLayout::CallName). Nodes already on screen pick a new decorator up when they're next drawn again.
 */


/** What an entry's condition box shows, and how what's typed in it is written (FBangoNodeDecoratorContext::MakeEntryConditionWidgetWithView). */
struct FBangoConditionView
{
	/** The text shown and edited (all selected when the box is focused). */
	FString Shown;
	/** The condition to write for the text typed, as SetEntryCondition takes it (empty: `entry:`); unbound: as typed. */
	TFunction<FString(const FString& Typed)> Write;
	/**
	 * Shown in the box while it's empty (and not being typed in). Unset: the usual "Always". Set empty: no hint, the box
	 * is blank (for a row that already says what an empty condition means, as a "Say:" button).
	 */
	TOptional<FText> HintText;
};

/** What a decorator is told about one node. */
struct FBangoNodeDecoratorContext
{
	/** The command the node calls. */
	FString CommandName;
	/** The node's layout: its fields, with their text as written (BangoGraphLayout.h, in the BangoScripts module). */
	const FBangoNodeLayout* Layout = nullptr;
	/** The node's statement, as written in the script. */
	FString NodeText;
	/** True for a block command's node (it has Body and Then outputs). */
	bool bBlock = false;
	/** True if the node is disabled (commented out). */
	bool bDisabled = false;
	/**
	 * Sets field FieldIndex (an index into Layout->Fields) to Value, written as it would be in the script
	 * (`"Happy"`, `TEXT("UXA010", "Hello")`, `2`; Bango::GetFieldValueFromTyped, in BangoGraphEdit.h, makes that from what a person
	 * typed), as one undoable change, and draws the node again. False, with why, if it can't be set. Empty (unbound)
	 * where the node can't be changed, as for a title.
	 */
	TFunction<bool(int32 FieldIndex, const FString& Value, FString& OutError)> SetFieldValue;
	/**
	 * Replaces the node's (or, in EntryStatements, the statement's) whole text with NewText, as written in the script
	 * (`"santa" SayM(TEXT("XMS010", "Hi"), TEXT("XMS010_ChildSafe", "Hi"), "Happy")`; a statement with a block without
	 * it, or with an empty `{ }`), as one undoable change, and draws the node again: for changing the command and its
	 * arguments together (a Say into a SayM). It keeps its comment, ID, position, disabled state and wires. False,
	 * with why, if it's refused: it must still be one call of a command, of the same kind (a command with a block for
	 * one with a block, so its pin and wire stay); a statement in a row must be one its entry holds; and a node whose
	 * entries are drawn in their rows keeps its command. Its decorator is the new command's, if it has one.
	 */
	TFunction<bool(const FString& NewText, FString& OutError)> SetNodeText;
	/**
	 * The node itself (a statement's context: its node's), as the graph panel's SGraphNode::GetNodeObj gives it: for
	 * telling another node's MoveEntryStatementToNode or MoveEntryToNode where to move to (a drag from one node to another).
	 */
	UEdGraphNode* GraphNode = nullptr;
	/** Its comment (the `//` lines above it, without the slashes; lines separated by '\n'), or empty. */
	FString Comment;
	/** Its compile error, from the last Compile, or empty (a row can outline its line in red). */
	FString ErrorMessage;
	/**
	 * Whether the graph is zoomed out to Medium detail or further (zoom -3 and out, v0.247): a decorator can hide the
	 * parts of its rows that are only for editing (toggles, buttons, faint IDs), keeping their space (EVisibility::Hidden,
	 * not Collapsed) so the node's size doesn't change with the zoom. Ask it each frame (in a Visibility attribute).
	 * Further out still (zoom -6 and out), the plugin draws the node as a summary, without the decorator's rows.
	 */
	TFunction<bool()> IsZoomedOut;

	// ---- The node's areas, and its pins ----

	/**
	 * In MakeFieldsArea only: the fields the node would show (MakeFieldValueWidget and HidesField still apply to
	 * them; clicking, typing, Tab and the autocomplete work as usual), to put in the decorator's area. Call it once.
	 * With no field shown (none, or HidesField leaves them all out) it's the null widget, taking no room: the gap
	 * above the first field, which keeps it in line with the pins, is there only when there's a field.
	 */
	TFunction<TSharedRef<SWidget>()> MakeDefaultFieldsArea;
	/** The decorator's names of the node's pins (Bango::NodePins), in the order the node would draw them. */
	TArray<FName> PinNames;
	/**
	 * In MakeFieldsArea and MakeRowsArea only: the pin named Name (Bango::NodePins: Then, Entry(2), ...), to place
	 * there; a wire is drawn to its circle wherever it's put. The null widget if the node has no such pin, or it's
	 * placed already. Call it once per pin; don't keep it. A pin that isn't placed is drawn where it would be (the
	 * input on the left, the outputs in the right-hand column, in their order). A placed pin's label (Then, Body)
	 * isn't drawn: the decorator draws one if it wants.
	 *
	 * The rows area reaches half a pin past the node's body on each side, so a pin at the right end of a row has its
	 * circle's centre on the node's right edge, as the output column's have, and one at a row's left start is on the
	 * left edge. Keep a row's other content half a pin (Bango::NodePins::EdgeInset) in from its ends.
	 */
	TFunction<TSharedRef<SWidget>(FName Name)> MakePinWidget;

	// ---- A command with entries (its block is an entry list: a row per entry, each with its condition) ----

	/** True if the node's block is an entry list. */
	bool bEntries = false;
	/** Each entry's condition, as written; empty for `entry:`, which always passes. */
	TArray<FString> EntryConditions;
	/** Whether each entry is disabled. */
	TArray<bool> EntryDisabled;
	/**
	 * Each entry's slot number, ID (`ID:number`), `-> label` (empty for none) and flags (Bango::GraphEntryOnce,
	 * GraphEntryFallback, GraphEntryTailOnly, in BangoGraph.h). One per entry.
	 */
	TArray<int32> EntrySlots;
	TArray<int32> EntryIds;
	TArray<FString> EntryGotos;
	TArray<uint8> EntryFlags;
	/**
	 * Each entry's text key, for one keyed by its text (Bango::GraphEntryKeyed in its flags: it has no `ID:`, and its
	 * ID is its line's key, FBangoCommandSignature::EntryIdFromTextKey); empty for any other, or one whose command
	 * has no keyed text yet. One per entry.
	 */
	TArray<FString> EntryKeys;
	/**
	 * Sets entry Entry's slot number (any: slots out of order, or a fallback out of its place, are compile errors, not
	 * refused), its `->` label (empty for none; a name), or turns one of its flags on or off (turning <once> or
	 * <showOnce> on turns the other off), each one undoable change, and draws the node again. False, with why, if it's
	 * refused.
	 */
	TFunction<bool(int32 Entry, int32 Slot, FString& OutError)> SetEntrySlot;
	TFunction<bool(int32 Entry, const FString& Label, FString& OutError)> SetEntryGoto;
	TFunction<bool(int32 Entry, uint8 Flag, bool bOn, FString& OutError)> SetEntryFlag;
	/**
	 * The command's own entry flags (FBangoCommandSignature::EntryFlag), in order: each one's name, label, tooltip,
	 * icon and the flags it excludes. And each entry's of them, their names with a space between (empty for none).
	 */
	TArray<FBangoEntryFlagInfo> EntryFlagInfos;
	TArray<FString> EntryCustomFlags;
	/**
	 * Turns a flag of the command's own on or off on entry Entry, one undoable change; on turns off the flags it
	 * excludes and those that exclude it (once, fallback and tailOnly too). False, with why, if it can't.
	 */
	TFunction<bool(int32 Entry, const FString& Name, bool bOn, FString& OutError)> SetEntryCustomFlag;
	/** The `default:` entry (the last; its condition is empty), which passes when none of the others does, or -1. */
	int32 DefaultEntry = -1;
	/**
	 * Sets entry Entry's condition to Condition, written as it would be in the script (empty for `entry:`), as one
	 * undoable change, as SetFieldValue does. False, with why, if it can't be set.
	 */
	TFunction<bool(int32 Entry, const FString& Condition, FString& OutError)> SetEntryCondition;
	/**
	 * In MakeFieldsArea and MakeRowsArea only: the box the node would show for entry Entry's condition (typing in it,
	 * Tab and Shift+Tab to the next and last, the hint "Always" when it's empty, the red outline for an error), to put
	 * wherever the row wants it; for the default, the box saying Default. Call it once per entry; don't keep it.
	 */
	TFunction<TSharedRef<SWidget>(int32 Entry)> MakeEntryConditionWidget;
	/**
	 * As MakeEntryConditionWidget, but the box shows and edits View.Shown (when it's empty, View.HintText if set, else the hint "Always"), and what's
	 * typed is written as View.Write(Typed) (unbound: as typed): for a row that stands for part of the condition
	 * itself, as a "Skip if:" button for the `!( )` around it. Everything else about the box is as usual.
	 */
	TFunction<TSharedRef<SWidget>(int32 Entry, const struct FBangoConditionView& View)> MakeEntryConditionWidgetWithView;
	/**
	 * Content, wrapped so that entry Entry's goto line (to the label its `->` names; spec section 12, Pins and wires)
	 * starts at its right side, halfway down, where it's drawn: render transforms count, so it can hang outside the
	 * node. Use it in MakeRowsArea or MakeFieldsArea, once per entry, around what shows the entry's `->`. An entry
	 * whose anchor isn't placed (or isn't drawn) has its line start at the node's right edge, halfway down.
	 */
	TFunction<TSharedRef<SWidget>(int32 Entry, const TSharedRef<SWidget>& Content)> MakeEntryGotoAnchor;
	/**
	 * The jump tag (SBangoJumpTag, as a Then pin's: spec v0.184) for entry Entry's `-> label`: bound to EntryGotos[Entry]
	 * and SetEntryGoto, red when the graph has no such label, and the entry's goto anchor itself (no MakeEntryGotoAnchor
	 * around it; render transforms count, so it can hang outside the node). For MakeRowsArea or MakeFieldsArea, once
	 * per entry; the decorator places it, and decides whether it shows.
	 */
	TFunction<TSharedRef<SWidget>(int32 Entry)> MakeEntryJumpTag;
	/**
	 * The flag badge (SBangoFlagToggle, as a node's once badge: BangoYap request 25) for entry Entry's flag FlagName:
	 * `once`, `fallback` or `tailOnly` (EntryFlags' bits), or a flag the command declares (EntryFlagInfos). Bound to it: bright when
	 * it's set; red when it's set where it doesn't belong (a fallback or tailOnly out of place, or a flag the command doesn't
	 * declare), to be taken off; clicked, it's set or cleared (SetEntryFlag, SetEntryCustomFlag: turning one on turns
	 * off those it excludes) as one undoable change, and a refusal is reported in a notification. Not clickable while a
	 * game plays in the editor. For MakeRowsArea or MakeFieldsArea; the decorator places it, and decides when it shows
	 * (a node's once badge: while on; off, only while the node is selected, SBangoEntryDragRow::AreControlsShown).
	 */
	TFunction<TSharedRef<SWidget>(int32 Entry, const FString& FlagName)> MakeEntryFlagToggle;
	/**
	 * While a game plays in the editor and the debugger follows a copy of the script with this node's block open:
	 * true, with whether each entry passed when its conditions were last worked out, and the entry running (-1 none).
	 * The node is drawn again when they change.
	 */
	bool bHasEntryDebug = false;
	TArray<bool> DebugEntryPassed;
	int32 DebugRunningEntry = -1;
	/** Remove entry Entry (its wire goes; the nodes on it stay), move it up (Delta -1) or down (+1), disable or enable it: each one undoable change, as the entry's menu does. */
	TFunction<void(int32 Entry)> RemoveEntry;
	TFunction<void(int32 Entry, int32 Delta)> MoveEntry;
	TFunction<void(int32 Entry, bool bDisabled)> SetEntryDisabled;
	/**
	 * Add an entry (after the others, above the default; its condition box opens for typing), or the default, as
	 * the Add pin button and the node's menu do: each one undoable change. A node whose decorator gives a rows area
	 * has no Add pin button: its rows give their own.
	 */
	TFunction<void()> AddEntry;
	/**
	 * Says what the node menu about to open is for: entry Entry's own row (Statement INDEX_NONE: its condition), or
	 * statement Statement drawn in its row. Call it as a right-click goes down on the row (in OnPreviewMouseButtonDown,
	 * not taking the click). The menu then has Insert Entry Block Above and Below (a new entry there, splitting the
	 * entry at a statement) and Delete Entry for it. It's kept until the menu opens, and cleared by a right-click
	 * anywhere else on the node.
	 */
	TFunction<void(int32 Entry, int32 Statement)> SetMenuTarget;
	/**
	 * Moves statement FromIndex of entry FromEntry (drawn in its row) to before ToIndex in entry ToEntry of ToNode (an
	 * entry drawn in its row, of a node in the same graph whose entries hold it; or of this node), as one undoable
	 * change: its comment, ID, disabled state and block go with it, and the wire on its pin (an option's), so what's
	 * wired after it stays where it is, still wired. False, with why, if it's refused. Both nodes are drawn again.
	 */
	TFunction<bool(int32 FromEntry, int32 FromIndex, UEdGraphNode* ToNode, int32 ToEntry, int32 ToIndex, FString& OutError)> MoveEntryStatementToNode;
	/**
	 * Moves entry Entry (its condition, whether it's disabled, its statements, and the wires on its pin and theirs) to
	 * become entry ToEntry of ToNode, another node of the same command in the graph, as one undoable change; or, with
	 * this node, to that place in it (MoveEntry moves one step). Entries stay above a default; a default goes last, to
	 * a node without one (and without an `entry:`, which always passes). False, with why, if it's refused.
	 */
	TFunction<bool(int32 Entry, UEdGraphNode* ToNode, int32 ToEntry, FString& OutError)> MoveEntryToNode;
	TFunction<void()> AddDefaultEntry;
	/** Whether a default can be added (there's none yet, and every enabled entry has a condition; never for a command that adds it itself). */
	bool bCanAddDefaultEntry = false;
	/**
	 * Whether the command keeps its default itself (FBangoCommandSignature::DefaultWhenAllConditional): there exactly
	 * when every enabled entry has a condition, added and removed by the edits (no add button needed). Then, what's
	 * wrong with it as it is, for the node's mark: a default that can never run (kept because it isn't empty; its
	 * pin is red), or one that's missing (a script typed so); DefaultProblem says why.
	 */
	bool bAddsDefaultItself = false;
	bool bDefaultUnreachable = false;
	bool bDefaultMissing = false;
	FString DefaultProblem;

	// ---- Entries drawn in their rows (IBangoNodeDecorator::DrawsEntryStatements) ----

	/** Whether each entry's statements are drawn in its row (the decorator asked, and the entry holds only what it may). */
	TArray<bool> EntryDrawsStatements;
	/**
	 * For an entry drawn in its row: its statements, in order (an empty list for the others), each a context as a
	 * node's is (CommandName, Layout, NodeText, bBlock, bDisabled, Comment, ErrorMessage, SetFieldValue, SetNodeText), so the row
	 * can draw and edit each one as the command's own node would be.
	 */
	TArray<TArray<TSharedPtr<FBangoNodeDecoratorContext>>> EntryStatements;
	/**
	 * Editing the statements of an entry drawn in its row, each one undoable change; the node is drawn again after it.
	 * Insert: one statement as written in the script, with or without its ';' (`hojo Say(TEXT("XMS700", "Hi"))`, or
	 * `hojo AddPrompt(TEXT_INV(""), nil) { }` for one with a block, which must be empty), before Index (Index = the
	 * count adds it last). Move: in an entry, or to another drawn in its row (ToIndex counted without the one moved).
	 * False, with why, if it can't be done.
	 */
	TFunction<bool(int32 Entry, int32 Index, const FString& Statement, FString& OutError)> InsertEntryStatement;
	TFunction<bool(int32 Entry, int32 Index, FString& OutError)> RemoveEntryStatement;
	TFunction<bool(int32 FromEntry, int32 FromIndex, int32 ToEntry, int32 ToIndex, FString& OutError)> MoveEntryStatement;
	TFunction<bool(int32 Entry, int32 Index, bool bDisabled, FString& OutError)> SetEntryStatementDisabled;
	/** While the debugger follows a copy at one of the statements drawn in a row: that statement, else -1 for both. */
	int32 DebugStatementEntry = -1;
	int32 DebugStatementIndex = -1;
	/** The statement just inserted or moved, for the row to give keyboard focus to (once), else -1 for both. */
	int32 FocusStatementEntry = -1;
	int32 FocusStatementIndex = -1;
};

/** Changes how one command's nodes are drawn. Every function is optional: by default the node is drawn as usual. */
class BANGOSCRIPTSSCRIPTEDITOR_API IBangoNodeDecorator
{
public:
	virtual ~IBangoNodeDecorator() = default;

	/** The title, in place of the command's name. */
	virtual TOptional<FText> GetTitle(const FBangoNodeDecoratorContext& Context) const { return TOptional<FText>(); }
	/** The title bar's colour, in place of the command blue. */
	virtual TOptional<FLinearColor> GetTitleColor(const FBangoNodeDecoratorContext& Context) const { return TOptional<FLinearColor>(); }
	/** An icon before the title (and its tint), or an invalid icon for none. */
	virtual FSlateIcon GetTitleIcon(const FBangoNodeDecoratorContext& Context, FLinearColor& OutTint) const { return FSlateIcon(); }
	/** The node's tooltip, in place of the command's description. */
	virtual TOptional<FText> GetTooltip(const FBangoNodeDecoratorContext& Context) const { return TOptional<FText>(); }

	/**
	 * The widget for a field's value, in place of the usual box (the field's label and icon stay). Null for the usual
	 * box. To change the value, it calls Context.SetFieldValue. It's made again whenever the node is drawn again
	 * (after every change), so it can show what Context's layout says.
	 */
	virtual TSharedPtr<SWidget> MakeFieldValueWidget(const FBangoNodeDecoratorContext& Context, int32 FieldIndex) { return nullptr; }
	/** True to leave a field's row out of the node altogether (it's still in the text, and can be set by SetFieldValue). */
	virtual bool HidesField(const FBangoNodeDecoratorContext& Context, int32 FieldIndex) const { return false; }
	/**
	 * The middle of the node, between its input pins and its output pins, in place of its fields; null for the usual
	 * fields. Context.MakeDefaultFieldsArea makes those, to put in it (with something under them, say); edits go
	 * through Context.SetFieldValue. Pins can be placed in it (Context.MakePinWidget). Made again whenever the node is
	 * drawn again (after every change).
	 */
	virtual TSharedPtr<SWidget> MakeFieldsArea(const FBangoNodeDecoratorContext& Context) { return nullptr; }
	/**
	 * Rows under the band, the node's whole width; null for none. For a command with entries, the entries are drawn
	 * here only (a row per entry, with Context.MakeEntryConditionWidget for its condition, its statements if it's drawn
	 * in its row, and its pin: Context.MakePinWidget(Bango::NodePins::Entry(Entry)), or Default), and the output
	 * column has only Then and the pins not placed. Without a rows area, the entries are drawn in the output column,
	 * a condition box beside each pin. Made again whenever the node is drawn again.
	 * Wrap each entry's row, and each statement's, in an SBangoEntryDragRow (SBangoEntryDragRow.h): it drags and drops
	 * them (within the node, to another node, onto the bare graph, the trash), takes nodes dragged in from the graph,
	 * and tells the node what its menu is for on a right-click.
	 */
	virtual TSharedPtr<SWidget> MakeRowsArea(const FBangoNodeDecoratorContext& Context) { return nullptr; }
	/**
	 * For a command whose entries hold only certain commands (FBangoCommandSignature::EntriesHold): true to draw entry
	 * Entry's statements in its row (Context.EntryStatements, for MakeRowsArea) rather than as nodes wired from
	 * its output. Asked when the graph is made, and for a new entry. An entry holding anything else (or the default,
	 * when it may hold anything) is drawn as nodes all the same. Context has the node's text and entries, but not
	 * yet its statements.
	 */
	virtual bool DrawsEntryStatements(const FBangoNodeDecoratorContext& Context, int32 Entry) const { return false; }
	/**
	 * For a command with entries: false to leave the node menu's Entries section out (Add Entry, Add Default, each
	 * entry's Remove, Move and Disable, Use a Plain Block), for a node whose rows do all that. The items for the entry
	 * or statement right-clicked (Context.SetMenuTarget: Insert Entry Block Above / Below, Delete Entry) are there either way.
	 */
	virtual bool ShowsEntriesMenu(const FBangoNodeDecoratorContext& Context) const { return true; }
	/**
	 * For an entry drawn in its row: the statement an insert-here + (SBangoEntryDragRow's) puts before statement
	 * Index of entry Entry, written as in the script (one with a block with an empty one: `hojo AddPrompt(TEXT("ID",
	 * "")) { }`). Asked when it's clicked, so it can make a new line ID. Empty: nothing is inserted.
	 */
	virtual FString MakeNewStatement(const FBangoNodeDecoratorContext& Context, int32 Entry, int32 Index) const { return FString(); }
	/** The + 's tooltip there ("Insert a line here"); empty for the usual one. */
	virtual FText GetInsertStatementTooltip(const FBangoNodeDecoratorContext& Context, int32 Entry, int32 Index) const { return FText::GetEmpty(); }
};

/**
 * The decorator's names of a node's pins, for FBangoNodeDecoratorContext::MakePinWidget and PinNames. They're kept as
 * they are whatever the node calls its pins; they're worked out each time the node is drawn, so a statement's name
 * follows it when it's moved.
 */
namespace Bango::NodePins
{
	/** The exec input. */
	extern BANGOSCRIPTSSCRIPTEDITOR_API const FName In;
	/** Where the script goes after the node. */
	extern BANGOSCRIPTSSCRIPTEDITOR_API const FName Then;
	/** A block command's block, when it's an ordinary block (not entries). */
	extern BANGOSCRIPTSSCRIPTEDITOR_API const FName Body;
	/** The `default:` entry's output (it isn't also Entry(N)). */
	extern BANGOSCRIPTSSCRIPTEDITOR_API const FName Default;
	/**
	 * Entry Entry's output (counted as EntryConditions is): Entry0, Entry1, ... For an entry drawn in its row (its
	 * statements aren't nodes), it's the entry's jump pin (spec v0.208): wiring it to a node makes the entry jump there
	 * (`-> label`, giving the node an automatic badge `_001` if it has no label), and Alt+click takes the jump off. The
	 * jump is shown as any other: the entry's jump tag (MakeEntryJumpTag) and a goto line (v0.210).
	 */
	BANGOSCRIPTSSCRIPTEDITOR_API FName Entry(int32 Entry);
	/** The output of statement Index of entry Entry, drawn in its row (one with a block of its own): Entry0.Statement1. */
	BANGOSCRIPTSSCRIPTEDITOR_API FName Statement(int32 Entry, int32 Index);
	/** Half a pin: how far a rows area reaches past the node's body on each side (see MakePinWidget). */
	inline constexpr float EdgeInset = 5.0f;
}

namespace Bango
{
	/** Draws CommandName's nodes with Decorator, in place of any decorator it had. */
	BANGOSCRIPTSSCRIPTEDITOR_API void RegisterNodeDecorator(const FString& CommandName, const TSharedRef<IBangoNodeDecorator>& Decorator);
	/** Back to the usual drawing for CommandName's nodes. */
	BANGOSCRIPTSSCRIPTEDITOR_API void UnregisterNodeDecorator(const FString& CommandName);
	/** CommandName's decorator, or null. */
	BANGOSCRIPTSSCRIPTEDITOR_API TSharedPtr<IBangoNodeDecorator> FindNodeDecorator(const FString& CommandName);
	/**
	 * CommandName's decorator; or, for a command with entries (Signature) that has none, BangoScripts' own, which draws
	 * its slot entries' rows (spec section 7, Commands with entries). Null for any other command without one.
	 */
	BANGOSCRIPTSSCRIPTEDITOR_API TSharedPtr<IBangoNodeDecorator> FindNodeDecoratorFor(const FString& CommandName, const FBangoCommandSignature* Signature);
}
