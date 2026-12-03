// Bango text editor: autocomplete. Which word is being typed, what it could be, and the list filtered by it.
// See "Bango Text Editor Spec", section 4, Autocomplete.
//
// Depends only on FString, TArray, the line tokenizer and FBangoScriptNames, so it can be unit-tested without Slate.
// The registered commands come in as items, made by the widget from the command table.

#pragma once

#include "CoreMinimal.h"
#include "BangoScriptNames.h"

enum class EBangoCompletionKind : uint8
{
	Parameter,
	Local,
	Global,
	Function,
	Command,
	/** One of the project's defines (Bango::GetDefines), like SELECT_RANDOM. */
	Define,
	/** A keyword or type name, like `while`, `switch`, `int` or `nil`. */
	Keyword,
	/**
	 * An entity name after `@`: an actor's Bango ID name in the open level, or a name another plugin lists
	 * (UBangoActorRegistry::AddEntityNameLister), like a dialogue system's character.
	 */
	Entity,
};

/** One entry in the autocomplete list. */
struct FBangoCompletionItem
{
	FString Name;
	EBangoCompletionKind Kind = EBangoCompletionKind::Command;

	/** Shown beside the name: a variable's type, or a function's or command's signature. */
	FString Detail;

	/** Shown under the list for the selected entry: a command's one-line description. */
	FString Description;

	/** Commands, functions and built-ins: accepting one types `Name(` (FBangoCompletion::MakeInsert). */
	bool bCallable = false;

	/** A callable that takes no arguments at all: accepting it types `Name()`. */
	bool bNoArgs = false;

	/**
	 * A keyword whose bracketed header follows it (if, while, for, forEach, switch, waitUntil, and a waitUntil's
	 * timeout): accepting it types `name (`, by the same code as a callable's bracket (FBangoCompletion::MakeInsert).
	 */
	bool bHeader = false;

	/** A header with `;`s of its own inside its brackets (for): it gets no faint `)`, which a `;` would close. */
	bool bSemicolonsInHeader = false;
};

/** What accepting an autocomplete entry types in place of the word (FBangoCompletion::MakeInsert). */
struct FBangoCompletionInsert
{
	FString Text;

	/**
	 * Text ends in a `(` left open for the arguments, with nothing after it on the line: the editor shows a faint `)`
	 * at the line's end until it's closed (Tab types it, `;` types it and the `;`).
	 */
	bool bOpenParen = false;
};

class FBangoCompletion
{
public:
	/**
	 * The name being typed: the letters, digits and `_` just before the cursor, starting with a letter or `_`.
	 * False where nothing should be offered: no such word, a number, after `@` (a Bango ID) or `.` (a vector part),
	 * inside a string or a comment, a label's name, and a name being declared (right after a type).
	 */
	static bool FindWordBeforeCursor(const FString& Line, int32 CursorColumn, int32& OutWordStart);

	/**
	 * The entity name being typed after an `@`: the letters, digits and `_` between the `@` and the cursor, maybe none
	 * yet (`@|`: the list opens as the `@` is typed). False if the cursor isn't in one, it starts with a digit, or the
	 * `@` is in a string or a comment. The list then holds entity names (MergeEntityItems), not the usual names.
	 */
	static bool FindEntityWordBeforeCursor(const FString& Line, int32 CursorColumn, int32& OutWordStart);

	/**
	 * The entity names to offer after `@`: First (the open level's Bango ID names), then Then (names other plugins
	 * list), each name once, whatever its case (`hojo` and `HoJo` are one name, as entity names are FNames; the first
	 * spelling is kept, so a Bango ID name wins over a listed one), sorted by name ignoring case. Each item's Kind
	 * becomes Entity.
	 */
	static void MergeEntityItems(const TArray<FBangoCompletionItem>& First, const TArray<FBangoCompletionItem>& Then,
		TArray<FBangoCompletionItem>& OutItems);

	/**
	 * The language's keywords and type names, as items (Detail says what kind of word it is). With bValuesOnly, just
	 * the ones that can be part of an expression (true, false, nil), for a node's fields.
	 */
	static void GetKeywordItems(TArray<FBangoCompletionItem>& OutItems, bool bValuesOnly = false);

	/**
	 * Everything a line can use: its graph's parameters and locals, the file's globals and functions, then the given
	 * commands, the built-ins and the keywords. Sorted by name (ignoring case); a name appears once.
	 */
	static void GatherItems(const FBangoScriptNames& Names, int32 LineIndex, const TArray<FBangoCompletionItem>& CommandItems,
		TArray<FBangoCompletionItem>& OutItems);

	/**
	 * Whether the word starting at WordStart is a `call`'s function name (`@light call Tu|`). Then OutTargetEntity is
	 * the target's Bango ID name if it's written as one (`@light`, `self`, `player`), or empty (a variable, a call...),
	 * and the list should hold the target's Blueprint functions, not the usual names. WordStart may be the cursor,
	 * with nothing typed yet (`@light call |`): the list opens there too.
	 */
	static bool FindCallTarget(const FString& Line, int32 WordStart, FString& OutTargetEntity);

	/**
	 * Whether the word starting at WordStart is where a waitUntil's `timeout` goes: right after the `)` that closes its
	 * condition (`waitUntil (ready) ti|`), or the one that closes the `heldFor (...)` after it.
	 */
	static bool IsTimeoutPlace(const FString& Line, int32 WordStart);
	/** The same for its `heldFor`: only right after its condition. */
	static bool IsHoldPlace(const FString& Line, int32 WordStart);
	/**
	 * The words that can be written at WordStart after a waitUntil's condition (heldFor and timeout, or timeout
	 * alone after a heldFor); none anywhere else. Nothing else can be written there, so the list then holds only these.
	 */
	static void GetWaitWordItems(const FString& Line, int32 WordStart, TArray<FBangoCompletionItem>& OutItems);
	/** `timeout` and `heldFor`, as items: words of the language only in those places. */
	static FBangoCompletionItem GetTimeoutItem();
	static FBangoCompletionItem GetHoldItem();

	/**
	 * What accepting Item for the word that ends at WordEnd of Line types. A name that isn't callable, or one with a
	 * `(` straight after it already: the name. One with no arguments: `Name()`. One with arguments: `Name(`, with
	 * bOpenParen when the rest of the line is blank. A keyword with a header (bHeader) is the same with a space before
	 * its bracket, `if (`, unless a `(` follows it already (spaces aside).
	 */
	static FBangoCompletionInsert MakeInsert(const FBangoCompletionItem& Item, const FString& Line, int32 WordEnd);

	/**
	 * Of the `(` columns in InOutOpenColumns (left open by MakeInsert, in order), keeps those still open on Line: still a
	 * `(` there, before CursorColumn, and not closed by a `)` later on the line. Brackets in strings and comments don't count.
	 */
	static void KeepOpenParens(const FString& Line, int32 CursorColumn, TArray<int32>& InOutOpenColumns);

	/**
	 * How a script names another, as Exec takes it (Bango spec, section 15, Naming scripts): relative to the calling
	 * script's folder when ToScript is in that folder or below it ("Intro", "Side/Intro"), and the full asset path
	 * otherwise ("/Game/Shared/Greet": shorter to read than a row of "..", and still right if the caller moves).
	 * Both are script names, like "/Game/Quests/Start". With no FromScript (an inline script has no folder), the full path.
	 */
	static FString MakeScriptPath(const FString& FromScript, const FString& ToScript);
	/**
	 * What to type at Column of Line to put a script path there: the path in quotes, or the path alone if the cursor
	 * is already inside a string (`Exec("|")`) or a comment.
	 */
	static FString MakeScriptPathInsert(const FString& Line, int32 Column, const FString& Path);

	/** Whether Column of Line is inside a string or a comment (or its end, for one left open). */
	static bool IsInStringOrComment(const FString& Line, int32 Column);

	/**
	 * For the info popup shown when the mouse rests on a name (SBangoTextEditor): the item for the name at Column of
	 * line LineIndex, from the same items the autocomplete list has for that line (GatherItems), and where the name is
	 * on the line; or, for a word of the language (a keyword, a type, `true`, `nil`, `player`, a waitUntil's `timeout` and `heldFor`),
	 * its keyword item. False for anything else: a number, a string or a comment, an @entity, a vector part, a label,
	 * a `call`'s Blueprint function, or a name nothing is known about (a global declared elsewhere).
	 */
	static bool FindHoverItem(const FBangoScriptNames& Names, const FString& Line, int32 LineIndex, int32 Column,
		const TArray<FBangoCompletionItem>& CommandItems, FBangoCompletionItem& OutItem, int32& OutStart, int32& OutEnd);
	/**
	 * The info popup's first line for an item: a call's signature (`Abort(string reason)`, `isNil(x) -> bool`), a
	 * variable's kind, type and name (`local int _count`), or a word's kind and itself (`keyword if`, `type int`).
	 */
	static FString GetHoverTitle(const FBangoCompletionItem& Item);

	/** The items starting with Prefix, ignoring case, in their order. */
	static void Filter(const TArray<FBangoCompletionItem>& Items, const FString& Prefix, TArray<int32>& OutIndices);
};
