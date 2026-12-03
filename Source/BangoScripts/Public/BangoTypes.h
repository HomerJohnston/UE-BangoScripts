#pragma once

#include "CoreMinimal.h"

/** The primitive types of the Bango language. */
enum class EBangoBaseType : uint8
{
	Bool,
	Int,
	Double,
	String,
	Entity,
	/** Localized text for players (an FText): see spec section 3. */
	Text,
	/** Two floats (x, y), the same as an Unreal FVector2D. */
	Vector2,
	/** Three floats (x, y, z), the same as an Unreal FVector. */
	Vector3,

	Count // Not a type; number of entries
};

/**
 * A Bango type: a primitive with an array depth.
 * int = depth 0, int[] = depth 1, int[][] = depth 2, up to MaxArrayDepth.
 */
struct BANGOSCRIPTS_API FBangoType
{
	static constexpr uint8 MaxArrayDepth = 8;

	EBangoBaseType Base = EBangoBaseType::Int;
	uint8 ArrayDepth = 0;

	FBangoType() = default;
	explicit FBangoType(EBangoBaseType InBase, uint8 InArrayDepth = 0)
		: Base(InBase), ArrayDepth(InArrayDepth)
	{
		check(InArrayDepth <= MaxArrayDepth);
	}

	static FBangoType Bool()   { return FBangoType(EBangoBaseType::Bool); }
	static FBangoType Int()    { return FBangoType(EBangoBaseType::Int); }
	static FBangoType Double() { return FBangoType(EBangoBaseType::Double); }
	static FBangoType String() { return FBangoType(EBangoBaseType::String); }
	static FBangoType Entity() { return FBangoType(EBangoBaseType::Entity); }
	static FBangoType Text()   { return FBangoType(EBangoBaseType::Text); }
	static FBangoType Vector2() { return FBangoType(EBangoBaseType::Vector2); }
	static FBangoType Vector3() { return FBangoType(EBangoBaseType::Vector3); }

	/** ArrayOf(EBangoBaseType::Int) is int[]; ArrayOf(EBangoBaseType::Int, 2) is int[][]. */
	static FBangoType ArrayOf(EBangoBaseType ElementBase, uint8 Depth = 1) { return FBangoType(ElementBase, Depth); }

	/** An array whose elements are ElementType: ArrayOf(int[]) is int[][]. */
	static FBangoType ArrayOf(const FBangoType& ElementType) { return ElementType.MakeArrayType(); }

	bool IsArray() const { return ArrayDepth > 0; }

	/** vector2 or vector3 (not an array of them). */
	bool IsVector() const { return ArrayDepth == 0 && (Base == EBangoBaseType::Vector2 || Base == EBangoBaseType::Vector3); }

	/** How many parts a vector has: 2 for vector2, 3 for vector3, 0 for anything else. */
	int32 GetVectorSize() const { return !IsVector() ? 0 : (Base == EBangoBaseType::Vector2 ? 2 : 3); }

	/** The type of this array's elements: int[][] -> int[]. Must be an array. */
	FBangoType GetElementType() const;

	/** An array of this type: int[] -> int[][]. Must be below MaxArrayDepth. */
	FBangoType MakeArrayType() const;

	/** True if a value of type Source can be stored in this type: same type, or int -> double at the same depth (int[][] -> double[][]). */
	bool IsAssignableFrom(const FBangoType& Source) const;

	/** "int", "float[][]", ... */
	FString ToString() const;

	/** Parses "int", "float[][]", ... Returns false if the text is not a type name or is nested too deeply. */
	static bool FromString(const FString& Text, FBangoType& OutType);

	bool operator==(const FBangoType& Other) const { return Base == Other.Base && ArrayDepth == Other.ArrayDepth; }
	bool operator!=(const FBangoType& Other) const { return !(*this == Other); }

	void Serialize(FArchive& Ar);
};

inline FArchive& operator<<(FArchive& Ar, FBangoType& Type)
{
	Type.Serialize(Ar);
	return Ar;
}

/** What a string, entity, text or array value holds besides its inline part (FBangoValue::Heap). Defined in BangoTypes.cpp. */
struct FBangoValueHeap;

/**
 * A Bango value. Every value carries its type and may be nil (undefined).
 * Arrays are values: copying an FBangoValue copies the whole array, including nested arrays.
 *
 * A bool, a number, a vector or an entity is all inline: making, copying and destroying one touches nothing else,
 * which is what the VM does on nearly every instruction. An entity is an FName (spec section 4: compared ignoring case;
 * saved as its text). A string, a text or an array keeps its contents in a block of its own (Heap), made when it's
 * first needed. The functions that only read or make the inline kinds are inline too.
 *
 * Accessors (GetInt etc.) assert that the value is non-nil and of the right type.
 * The interpreter must check IsNil() first and report a script error, so these asserts never fire from script mistakes.
 */
class BANGOSCRIPTS_API FBangoValue
{
public:
	/** Largest index a script can grow an array to. Writing beyond it is a script error. */
	static constexpr int64 MaxArraySize = 1000000;

	/** A nil int. Needed for containers and loading; prefer MakeNil(Type). */
	FBangoValue() = default;
	FBangoValue(const FBangoValue& Other)
	{
		CopyInline(Other);
		if (Other.Heap)
		{
			CopyHeap(Other);
		}
	}
	/** The moved-from value keeps its type and inline part, and its string, text and array are empty. */
	FBangoValue(FBangoValue&& Other) noexcept
		: Heap(Other.Heap)
	{
		CopyInline(Other);
		Other.Heap = nullptr;
	}
	FBangoValue& operator=(const FBangoValue& Other)
	{
		if (this != &Other)
		{
			CopyInline(Other);
			if (Heap || Other.Heap)
			{
				CopyHeap(Other);
			}
		}
		return *this;
	}
	FBangoValue& operator=(FBangoValue&& Other) noexcept
	{
		if (this != &Other)
		{
			if (Heap)
			{
				FreeHeap();
			}
			CopyInline(Other);
			Heap = Other.Heap;
			Other.Heap = nullptr;
		}
		return *this;
	}
	~FBangoValue()
	{
		if (Heap)
		{
			FreeHeap();
		}
	}

	static FBangoValue MakeNil(const FBangoType& InType)
	{
		FBangoValue V;
		V.Type = InType;
		return V;
	}
	static FBangoValue MakeBool(bool Value)
	{
		FBangoValue V;
		V.Type = FBangoType::Bool();
		V.bIsNil = false;
		V.BoolValue = Value;
		return V;
	}
	static FBangoValue MakeInt(int32 Value)
	{
		FBangoValue V;
		V.Type = FBangoType::Int();
		V.bIsNil = false;
		V.IntValue = Value;
		return V;
	}
	static FBangoValue MakeDouble(double Value)
	{
		FBangoValue V;
		V.Type = FBangoType::Double();
		V.bIsNil = false;
		V.DoubleValue = Value;
		return V;
	}
	static FBangoValue MakeString(const FString& Value);
	/** An entity: its name (spec section 4, Entity IDs), compared ignoring case. */
	static FBangoValue MakeEntity(FName Name)
	{
		FBangoValue V;
		V.Type = FBangoType::Entity();
		V.bIsNil = false;
		V.EntityValue = Name;
		return V;
	}
	/** Localized text (see BangoText.h for making one from a namespace, key and source). */
	static FBangoValue MakeText(const FText& Value);
	static FBangoValue MakeVector2(double X, double Y);
	static FBangoValue MakeVector3(double X, double Y, double Z);
	/** An array whose elements are ElementType. Elements must fit that type (int fits double), or be nil. */
	static FBangoValue MakeArray(const FBangoType& ElementType, const TArray<FBangoValue>& Elements = TArray<FBangoValue>());

	const FBangoType& GetType() const { return Type; }
	bool IsNil() const { return bIsNil; }

	bool GetBool() const
	{
		check(!bIsNil && Type == FBangoType::Bool());
		return BoolValue;
	}
	int32 GetInt() const
	{
		check(!bIsNil && Type == FBangoType::Int());
		return IntValue;
	}
	double GetDouble() const
	{
		check(!bIsNil && Type == FBangoType::Double());
		return DoubleValue;
	}
	const FString& GetString() const;
	/** An entity's name (spec section 4, Entity IDs). Its text, for showing: Bango::GetEntityDisplayName. */
	FName GetEntity() const
	{
		check(!bIsNil && Type == FBangoType::Entity());
		return EntityValue;
	}
	const FText& GetText() const;
	/** Int or double, returned as double. */
	double GetNumberAsDouble() const
	{
		check(!bIsNil && !Type.IsArray() && (Type.Base == EBangoBaseType::Int || Type.Base == EBangoBaseType::Double));
		return Type.Base == EBangoBaseType::Int ? (double)IntValue : DoubleValue;
	}
	const TArray<FBangoValue>& GetArray() const;
	/** Part Index of a vector (0 = x, 1 = y, 2 = z). Must be a non-nil vector, and Index must be below its size. */
	double GetVectorPart(int32 Index) const;
	/** Changes part Index of a vector in place. Same rules as GetVectorPart. */
	void SetVectorPart(int32 Index, double Value);

	// ---- Array operations (spec section 6). All fail if this is nil or not an array. ----

	/** Number of slots, including nil slots (the Count command). */
	int64 ArrayCount() const;

	/** Element at Index, or nullptr if Index is out of range. Reading never grows the array. */
	const FBangoValue* GetElement(int64 Index) const;

	/** Writes Element at Index. Writing past the end grows the array and fills the gap with nil. */
	bool SetElement(int64 Index, const FBangoValue& Element, FString& OutError);

	/** Adds Element at the end. */
	bool Push(const FBangoValue& Element, FString& OutError);

	/** Inserts Element at Index, moving later elements up. Past the end, the gap is filled with nil. */
	bool InsertAt(int64 Index, const FBangoValue& Element, FString& OutError);

	/** Removes and returns the last element (which may be nil). Fails if the array is empty. */
	bool Pop(FBangoValue& OutElement, FString& OutError);

	/** Removes and returns element Index (which may be nil). Fails if Index is out of range. */
	bool RemoveAt(int64 Index, FBangoValue& OutElement, FString& OutError);

	// ---- Nested access: _a[i][j][k] ----

	/**
	 * Reads a nested element. Returns nullptr if any level is out of range or an inner array is nil.
	 * The returned element itself may be nil. Use for reads and isNil; never grows anything.
	 */
	const FBangoValue* GetElementAtPath(TConstArrayView<int64> Indices) const;

	/**
	 * Finds a nested element to change in place, e.g. the target of `_grid[1] Push(4);`.
	 * Fails (with an error) if any level is out of range or an inner array is nil. Never grows anything.
	 */
	FBangoValue* FindElementAtPath(TConstArrayView<int64> Indices, FString& OutError);

	/**
	 * Writes a nested element: `_grid[3][2] = 7;`
	 * Every level grows as needed, and any missing or nil inner array on the way is created (empty).
	 * Everything is checked before anything changes, so a failed write leaves the array untouched.
	 * This array itself must not be nil.
	 */
	bool SetElementAtPath(TConstArrayView<int64> Indices, const FBangoValue& Element, FString& OutError);

	// ---- Conversion and utilities ----

	/** Converts to Target if allowed (same type, or int -> double). Nil stays nil, retyped to Target. */
	bool TryConvertTo(const FBangoType& Target, FBangoValue& OutValue) const;

	/** For logs and errors: 5, 2.5, "text", @john, text("Hello"), (1.0, 2.0, 3.0), [1, nil, 3], [[1], []], nil */
	FString ToDebugString() const;

	/** For showing to players (hint text etc.): strings without quotes, entities as their name, text in the current language: 5, 2.5, text, john, (1.0, 2.0), [1, 2] */
	FString ToDisplayString() const;

	/**
	 * Exact structural equality, including type and nil. Texts are equal if they show the same thing in the current
	 * language (which is also what the language's == does for text).
	 */
	bool operator==(const FBangoValue& Other) const;
	bool operator!=(const FBangoValue& Other) const { return !(*this == Other); }

	void Serialize(FArchive& Ar);

private:
	bool CheckIsArray(const TCHAR* Operation, FString& OutError) const;
	static bool CheckWriteIndex(int64 Index, const TCHAR* Operation, FString& OutError);
	/** Grows the array so Index exists (filling with nil) and returns that slot. Index must already be checked. */
	FBangoValue& GrowToIndex(int64 Index);
	bool PrepareElement(const FBangoValue& Element, FBangoValue& OutConverted, FString& OutError) const;
	void ResetPayload();

	/** Everything but Heap. */
	void CopyInline(const FBangoValue& Other)
	{
		Type = Other.Type;
		bIsNil = Other.bIsNil;
		BoolValue = Other.BoolValue;
		IntValue = Other.IntValue;
		DoubleValue = Other.DoubleValue;
		VectorValue[0] = Other.VectorValue[0];
		VectorValue[1] = Other.VectorValue[1];
		VectorValue[2] = Other.VectorValue[2];
		EntityValue = Other.EntityValue;
	}
	/** Makes Heap a copy of Other's: none if Other has none. */
	void CopyHeap(const FBangoValue& Other);
	/** Deletes Heap. It must have one. */
	void FreeHeap();
	// The string (and an entity's name), the text and the array's elements: made on the first use that could change
	// them; read-only, an empty one if there's no Heap.
	FString& HeapString();
	const FString& HeapString() const;
	FText& HeapText();
	const FText& HeapText() const;
	TArray<FBangoValue>& HeapArray();
	const TArray<FBangoValue>& HeapArray() const;

	FBangoType Type;
	bool bIsNil = true;

	bool BoolValue = false;
	int32 IntValue = 0;
	double DoubleValue = 0.0;
	double VectorValue[3] = { 0.0, 0.0, 0.0 };  // vector2 uses the first two
	FName EntityValue;
	/** Null for a bool, a number, a vector, and anything nil or never given contents. */
	FBangoValueHeap* Heap = nullptr;
};

inline FArchive& operator<<(FArchive& Ar, FBangoValue& Value)
{
	Value.Serialize(Ar);
	return Ar;
}

namespace Bango
{
	/** Letters, digits and '_', not starting with a digit. */
	BANGOSCRIPTS_API bool IsValidIdentifier(const FString& Name);

	/** Keywords and type names that can't be used as names. */
	BANGOSCRIPTS_API bool IsReservedWord(const FString& Name);
	/**
	 * For a text macro's old name (LOCTEXT, NSLOCTEXT, NOTELOCTEXT, NSNOTELOCTEXT, INVTEXT): what it's called now,
	 * and how it's written ("TEXT: TEXT(\"Key\", \"Text\")"), for an error. Null for any other name.
	 */
	BANGOSCRIPTS_API const TCHAR* GetRenamedTextMacro(const FString& Name);

	/**
	 * The `player` keyword: an entity value with this reserved name (not an identifier, so no Bango ID can have it).
	 * It's the first local player's pawn, looked up each time it's used (UBangoActorRegistry::FindActor).
	 */
	BANGOSCRIPTS_API FName GetPlayerEntityName();

	/**
	 * The `self` keyword: an entity literal with this reserved name. It never reaches a running script's values: as it's
	 * used, the instance swaps it for its owner's Bango ID (FBangoInstance::SetOwner), so a `self` kept in a variable or
	 * passed to another script still means this script's owner.
	 */
	BANGOSCRIPTS_API FName GetSelfEntityName();
	/** "player" or "self" for those keywords' reserved entity names, otherwise null. How they're written and shown. */
	BANGOSCRIPTS_API const TCHAR* GetEntityKeyword(FName Name);

	/** True if the name starts with '_'. Command names can't; variable names (locals and globals alike) may. */
	BANGOSCRIPTS_API bool IsLocalName(const FString& Name);

	/** A valid identifier that isn't a reserved word. (A leading '_' is allowed.) */
	BANGOSCRIPTS_API bool IsValidGlobalName(const FString& Name);

	/**
	 * A name a Bango ID can have, written `@name` in scripts: any identifier of at most 255 characters. Keywords and a
	 * leading '_' are fine, since the '@' sets it apart. Names are the same whatever their case (an entity is an FName).
	 */
	BANGOSCRIPTS_API bool IsValidBangoIDName(const FString& Name);

	/**
	 * What an entity value's name is (spec section 4, Bango IDs). Each kind starts differently, so they can't clash:
	 * - Named: a Bango ID component's name (`@john`), an identifier;
	 * - Keyword: `player` or `self` (GetEntityKeyword), starting with '#';
	 * - Level: an actor placed in a level, with no Bango ID name: '%' and its path in the level, without Play in
	 *   Editor's prefix, so it's the same each time the level is played (MakeLevelEntityID);
	 * - Automatic: an actor spawned while playing, with no Bango ID name: '$' and a random GUID's 32 hex digits, kept
	 *   on a Bango ID component Bango adds to it, so a save system that saves its components keeps it too. Or a
	 *   component added while playing: kept on it if it's an IBangoEntity;
	 * - Component: a component whose name is the same each time (made by its actor's class, Blueprint or level): its
	 *   actor's ID, '|', and its name (MakeComponentEntityID), like `door_1|Trigger`.
	 * Only Named ones can be written in a script. People are shown the others as the actor's name, or the actor's
	 * and the component's, `BP_Door_3 (Trigger)` (GetEntityDisplayName).
	 */
	enum class EBangoEntityIDKind : uint8
	{
		Named,
		Keyword,
		Level,
		Automatic,
		Component,
		/** Not any of those: an empty name, or one no ID could have. */
		Invalid,
	};
	BANGOSCRIPTS_API EBangoEntityIDKind GetEntityIDKind(FName Name);

	/** The Level ID for an actor at this path name (UObject::GetPathName), with any Play in Editor prefix already taken off. */
	BANGOSCRIPTS_API FName MakeLevelEntityID(const FString& ActorPath);

	/** The Automatic ID for a GUID, given as its 32 hex digits. */
	BANGOSCRIPTS_API FName MakeAutomaticEntityID(const FString& GuidDigits);

	/** The Component ID for the component named ComponentName on the actor whose ID is OwnerID. */
	BANGOSCRIPTS_API FName MakeComponentEntityID(FName OwnerID, const FString& ComponentName);

	/** A Component ID's actor's ID and component name; false for any other name. */
	BANGOSCRIPTS_API bool SplitComponentEntityID(FName Name, FName& OutOwnerID, FString& OutComponentName);

	/** A Level ID's actor path (without the '%'), or empty for any other name. */
	BANGOSCRIPTS_API FString GetLevelEntityPath(FName Name);

	/**
	 * Remembers how to show a Level, Automatic or Component ID to people: its actor's name, as the level editor's Outliner
	 * shows it (its label), or `BP_Door_3 (Trigger)` for a component. Kept after it's gone, so a script holding the ID
	 * can still say which it was.
	 */
	BANGOSCRIPTS_API void SetEntityDisplayName(FName Name, const FString& DisplayName);

	/**
	 * How to show an entity's name to people (in Format, WriteLog, errors and the debugger): a Named one as it is;
	 * `player` and `self` as those words; a Level, Automatic or Component one as its actor's name, or its actor's and
	 * its own (SetEntityDisplayName). A Level one never named that way shows the last part of its path (the actor's
	 * object name); a Component one, its actor's shown that way and its name; an Automatic one, "something that's no
	 * longer here".
	 */
	BANGOSCRIPTS_API FString GetEntityDisplayName(FName Name);

	/** An entity name's text, empty for none (FName::ToString gives "None"). What's saved, and what keys are made from. */
	inline FString EntityNameToText(FName Name) { return Name.IsNone() ? FString() : Name.ToString(); }

	/**
	 * Why an entity's actor or component can't be found, for errors: no actor with that Bango ID name, no player pawn
	 * right now, or it being gone (destroyed or removed, or not in the level).
	 */
	BANGOSCRIPTS_API FString DescribeMissingEntity(FName Name);

	/**
	 * Replaces {0}, {1}, ... in Text with Args[0], Args[1], ... (as ToDisplayString), with FText::Format's rules: a
	 * backtick makes the next character literal (`{ is a brace, `` a backtick), and {Name} or a '{' with no '}' is
	 * copied as it is. A {n} with no matching argument is an error.
	 */
	BANGOSCRIPTS_API bool FormatText(const FString& Text, TConstArrayView<FBangoValue> Args, FString& OutText, FString& OutError);

	/** How many values FormatText needs for Text: one more than its highest {n} (so 3 for "{0} and {2}"), or 0. `{ doesn't count. */
	BANGOSCRIPTS_API int32 CountFormatValues(const FString& Text);

	/**
	 * How many values a text pattern (FormatText, WriteLog) needs: one more than its highest {n}, or 0 if it has none.
	 * A backtick escapes the next character, as in FText::Format (`{ is a literal brace). If the pattern has a
	 * named placeholder like {Name}, returns -1 and puts the name in OutNamedPlaceholder.
	 */
	BANGOSCRIPTS_API int32 CountTextFormatValues(const FString& Pattern, FString* OutNamedPlaceholder = nullptr);
}
