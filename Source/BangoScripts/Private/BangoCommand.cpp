#include "BangoCommand.h"

#include <atomic>

namespace BangoCommandPrivate
{
	/** "an int", "a float", "an entity[]". */
	static FString WithArticle(const FBangoType& Type)
	{
		const bool bVowel = Type.Base == EBangoBaseType::Int || Type.Base == EBangoBaseType::Entity;
		return (bVowel ? TEXT("an ") : TEXT("a ")) + Type.ToString();
	}
}

FString FBangoCommandSignature::ToString() const
{
	FString Result;
	if (bHasTarget)
	{
		Result += GetTargetTypeName();
		Result += TEXT(" ");
	}
	Result += Name;
	Result += TEXT("(");
	const int32 Required = GetNumRequiredParams();
	for (int32 i = 0; i < Params.Num(); ++i)
	{
		if (i > 0)
		{
			Result += TEXT(", ");
		}
		Result += GetParamTypeName(i);
		Result += TEXT(" ");
		Result += Params[i].Name;
		if (i >= Required)
		{
			Result += TEXT(" (optional)");
		}
	}
	if (bVariadic)
	{
		Result += Params.Num() > 0 ? TEXT(", ...") : TEXT("...");
	}
	Result += TEXT(")");
	if (bReturnsValue)
	{
		Result += TEXT(" -> ");
		Result += GetReturnTypeName();
	}
	return Result;
}

FBangoCommandSignature FBangoCommandSignature::Make(const FString& InName)
{
	FBangoCommandSignature Signature;
	Signature.Name = InName;
	return Signature;
}

FBangoCommandSignature& FBangoCommandSignature::Target(const FBangoType& Type)
{
	bHasTarget = true;
	TargetType = Type;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::Param(const FString& ParamName, const FBangoType& Type, const FString& ParamDescription)
{
	FBangoCommandParam NewParam;
	NewParam.Name = ParamName;
	NewParam.Type = Type;
	NewParam.Description = ParamDescription;
	Params.Add(NewParam);
	return *this;
}

// ---- Type parameters ----

bool FBangoTypeParam::Allows(const FBangoType& Type) const
{
	return bAnyType || (bAnyArray && Type.IsArray()) || Types.Contains(Type);
}

FString FBangoTypeParam::GetDisplayName(int32 ArrayDepth) const
{
	FString Result = GetDisplayName();
	if (ArrayDepth > 0 && bAnyType)
	{
		Result = TEXT("array"); // an array of anything
		--ArrayDepth;
	}
	for (int32 i = 0; i < ArrayDepth; ++i)
	{
		Result += TEXT("[]");
	}
	return Result;
}

FString FBangoTypeParam::Describe(int32 ArrayDepth) const
{
	if (ArrayDepth <= 0)
	{
		return Describe();
	}
	return bAnyType && ArrayDepth == 1 ? FString(TEXT("an array")) : FString::Printf(TEXT("a %s"), *GetDisplayName(ArrayDepth));
}

bool FBangoTypeParam::Resolve(const FBangoType& Type, FBangoType& OutType) const
{
	if (Allows(Type))
	{
		OutType = Type;
		return true;
	}
	if (Type.Base == EBangoBaseType::Int)
	{
		const FBangoType AsFloat(EBangoBaseType::Double, Type.ArrayDepth);
		if (Allows(AsFloat))
		{
			OutType = AsFloat;
			return true;
		}
	}
	return false;
}

FString FBangoTypeParam::GetDisplayName() const
{
	if (!DisplayName.IsEmpty())
	{
		return DisplayName;
	}
	if (bAnyType)
	{
		return TEXT("any");
	}
	FString Result = bAnyArray ? FString(TEXT("array")) : FString();
	for (const FBangoType& Type : Types)
	{
		if (!Result.IsEmpty())
		{
			Result += TEXT("|");
		}
		Result += Type.ToString();
	}
	return Result;
}

FString FBangoTypeParam::Describe() const
{
	if (bAnyType)
	{
		return DisplayName.IsEmpty() ? FString(TEXT("a value")) : FString::Printf(TEXT("a %s"), *DisplayName);
	}
	TArray<FString> Names;
	if (bAnyArray)
	{
		Names.Add(TEXT("an array"));
	}
	for (const FBangoType& Type : Types)
	{
		Names.Add(BangoCommandPrivate::WithArticle(Type));
	}
	FString List;
	for (int32 i = 0; i < Names.Num(); ++i)
	{
		List += i == 0 ? TEXT("") : (i == Names.Num() - 1 ? TEXT(" or ") : TEXT(", "));
		List += Names[i];
	}
	return DisplayName.IsEmpty() ? List : FString::Printf(TEXT("a %s (%s)"), *DisplayName, *List);
}

bool FBangoTypeParam::Unify(const FBangoType& A, const FBangoType& B, FBangoType& OutType)
{
	if (A.IsAssignableFrom(B)) // the same, or B is the int to A's float
	{
		OutType = A;
		return true;
	}
	if (B.IsAssignableFrom(A))
	{
		OutType = B;
		return true;
	}
	return false;
}

FBangoCommandSignature& FBangoCommandSignature::TypeParam(const FBangoTypeVar& Var, const TArray<FBangoType>& Types, const FString& DisplayName)
{
	if (FindTypeParam(Var.Name) != INDEX_NONE)
	{
		BuildError = FString::Printf(TEXT("'%s' has two type parameters named '%s'."), *Name, *Var.Name);
		return *this;
	}
	FBangoTypeParam& NewParam = TypeParams.AddDefaulted_GetRef();
	NewParam.Name = Var.Name;
	NewParam.Types = Types;
	NewParam.DisplayName = DisplayName;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::AnyTypeParam(const FBangoTypeVar& Var, const FString& DisplayName)
{
	const int32 NumBefore = TypeParams.Num();
	TypeParam(Var, TArray<FBangoType>(), DisplayName);
	if (TypeParams.Num() > NumBefore)
	{
		TypeParams.Last().bAnyType = true;
	}
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::Target(const FBangoTypeVar& Var)
{
	const int32 Index = FindTypeParam(Var.Name);
	if (Index == INDEX_NONE)
	{
		BuildError = FString::Printf(TEXT("'%s': its target uses the type parameter '%s', which hasn't been added (TypeParam comes first)."), *Name, *Var.Name);
		return *this;
	}
	Target(GetTypeOf(TypeParams[Index].Types.Num() > 0 ? TypeParams[Index].Types[0] : FBangoType(), Var.ArrayDepth));
	TargetTypeVar = Index;
	TargetTypeVarDepth = Var.ArrayDepth;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::MutableTarget()
{
	if (!bHasTarget)
	{
		BuildError = FString::Printf(TEXT("'%s': MutableTarget comes after Target (there's no target to change)."), *Name);
		return *this;
	}
	bMutableTarget = true;
	return *this;
}

FString FBangoCommandSignature::GetTargetTypeName() const
{
	if (!bHasTarget)
	{
		return FString();
	}
	return TypeParams.IsValidIndex(TargetTypeVar) ? TypeParams[TargetTypeVar].GetDisplayName(TargetTypeVarDepth) : TargetType.ToString();
}

FBangoCommandSignature& FBangoCommandSignature::OrAnyArray()
{
	if (TypeParams.Num() > 0)
	{
		TypeParams.Last().bAnyArray = true;
	}
	return *this;
}

int32 FBangoCommandSignature::FindTypeParam(const FString& VarName) const
{
	return TypeParams.IndexOfByPredicate([&VarName](const FBangoTypeParam& TypeParam) { return TypeParam.Name.Equals(VarName, ESearchCase::CaseSensitive); });
}

FBangoCommandSignature& FBangoCommandSignature::Param(const FString& ParamName, const FBangoTypeVar& Var, const FString& ParamDescription)
{
	const int32 Index = FindTypeParam(Var.Name);
	if (Index == INDEX_NONE)
	{
		BuildError = FString::Printf(TEXT("'%s': parameter '%s' uses the type parameter '%s', which hasn't been added (TypeParam comes first)."), *Name, *ParamName, *Var.Name);
		return *this;
	}
	const FBangoTypeParam& TypeParam = TypeParams[Index];
	Param(ParamName, GetTypeOf(TypeParam.Types.Num() > 0 ? TypeParam.Types[0] : FBangoType(), Var.ArrayDepth), ParamDescription);
	Params.Last().TypeVar = Index;
	Params.Last().TypeVarDepth = Var.ArrayDepth;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::Returns(const FBangoTypeVar& Var)
{
	const int32 Index = FindTypeParam(Var.Name);
	if (Index == INDEX_NONE)
	{
		BuildError = FString::Printf(TEXT("'%s' returns the type parameter '%s', which hasn't been added (TypeParam comes first)."), *Name, *Var.Name);
		return *this;
	}
	Returns(GetTypeOf(TypeParams[Index].Types.Num() > 0 ? TypeParams[Index].Types[0] : FBangoType(), Var.ArrayDepth));
	ReturnTypeVar = Index;
	ReturnTypeVarDepth = Var.ArrayDepth;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::Pure()
{
	bPure = true;
	return *this;
}

FString FBangoCommandSignature::GetParamTypeName(int32 ParamIndex) const
{
	if (!Params.IsValidIndex(ParamIndex))
	{
		return FString();
	}
	const FBangoCommandParam& Param = Params[ParamIndex];
	return TypeParams.IsValidIndex(Param.TypeVar) ? TypeParams[Param.TypeVar].GetDisplayName(Param.TypeVarDepth) : Param.Type.ToString();
}

bool FBangoCommandSignature::BindTypeParams(const FBangoValue* Target, TArray<FBangoValue>& Args, TArray<FBangoType>& OutTypeArgs, FString& OutError) const
{
	using namespace BangoCommandPrivate;
	OutTypeArgs.Reset();
	OutTypeArgs.SetNum(TypeParams.Num());

	// Everything given whose type is a type parameter: the target (if it is), then the arguments.
	struct FSlot
	{
		int32 Var = INDEX_NONE;
		int32 Depth = 0;
		FBangoType Type;
		int32 ArgIndex = INDEX_NONE; // INDEX_NONE: the target
	};
	// (This runs for every call of such a command, so nothing here allocates unless the call is wrong: the slots are
	// kept inline, and what a slot is called is only worked out for an error.)
	TArray<FSlot, TInlineAllocator<8>> Slots;
	// "the target", "argument 2 ('B')"
	auto What = [this](const FSlot& Slot) -> FString
	{
		return Slot.ArgIndex == INDEX_NONE ? FString(TEXT("the target")) : FString::Printf(TEXT("argument %d ('%s')"), Slot.ArgIndex + 1, *Params[Slot.ArgIndex].Name);
	};
	// "the target", "'B'"
	auto NameOf = [this](const FSlot& Slot) -> FString
	{
		return Slot.ArgIndex == INDEX_NONE ? FString(TEXT("the target")) : FString::Printf(TEXT("'%s'"), *Params[Slot.ArgIndex].Name);
	};
	if (Target && TypeParams.IsValidIndex(TargetTypeVar))
	{
		FSlot& Slot = Slots.AddDefaulted_GetRef();
		Slot.Var = TargetTypeVar;
		Slot.Depth = TargetTypeVarDepth;
		Slot.Type = Target->GetType();
	}
	for (int32 i = 0; i < Args.Num() && i < Params.Num(); ++i)
	{
		if (TypeParams.IsValidIndex(Params[i].TypeVar))
		{
			FSlot& Slot = Slots.AddDefaulted_GetRef();
			Slot.Var = Params[i].TypeVar;
			Slot.Depth = Params[i].TypeVarDepth;
			Slot.Type = Args[i].GetType();
			Slot.ArgIndex = i;
		}
	}

	for (int32 Var = 0; Var < TypeParams.Num(); ++Var)
	{
		const FBangoTypeParam& TypeParam = TypeParams[Var];
		// Its arrays (and the target) say what it is, exactly.
		const FSlot* Anchor = nullptr;
		for (const FSlot& Slot : Slots)
		{
			if (Slot.Var != Var || (Slot.Depth == 0 && Slot.ArgIndex != INDEX_NONE))
			{
				continue;
			}
			if (Slot.Type.ArrayDepth < Slot.Depth)
			{
				OutError = FString::Printf(TEXT("%s must be %s, but it is %s."), *What(Slot), *TypeParam.Describe(Slot.Depth), *WithArticle(Slot.Type));
				return false;
			}
			const FBangoType Inner(Slot.Type.Base, (uint8)(Slot.Type.ArrayDepth - Slot.Depth));
			if (!TypeParam.Allows(Inner))
			{
				OutError = FString::Printf(TEXT("%s must be %s, but it is %s."), *What(Slot), *TypeParam.Describe(Slot.Depth), *WithArticle(Slot.Type));
				return false;
			}
			if (Anchor && !(Inner == OutTypeArgs[Var]))
			{
				OutError = FString::Printf(TEXT("%s and %s must go together, but they are %s and %s."), *NameOf(*Anchor), *NameOf(Slot), *WithArticle(Anchor->Type), *WithArticle(Slot.Type));
				return false;
			}
			if (!Anchor)
			{
				Anchor = &Slot;
				OutTypeArgs[Var] = Inner;
			}
		}

		const FSlot* First = nullptr;
		for (const FSlot& Slot : Slots)
		{
			if (Slot.Var != Var || Slot.Depth != 0 || Slot.ArgIndex == INDEX_NONE)
			{
				continue;
			}
			if (Anchor)
			{
				// It must fit what the array holds (an int into a float array is fine).
				if (!OutTypeArgs[Var].IsAssignableFrom(Slot.Type))
				{
					OutError = FString::Printf(TEXT("%s must be %s, but it is %s."), *What(Slot), *WithArticle(OutTypeArgs[Var]), *WithArticle(Slot.Type));
					return false;
				}
				continue;
			}
			FBangoType ArgType;
			if (!TypeParam.Resolve(Slot.Type, ArgType))
			{
				OutError = FString::Printf(TEXT("%s must be %s, but it is %s."), *What(Slot), *TypeParam.Describe(), *WithArticle(Slot.Type));
				return false;
			}
			if (!First)
			{
				First = &Slot;
				OutTypeArgs[Var] = ArgType;
				continue;
			}
			FBangoType Unified;
			if (!FBangoTypeParam::Unify(OutTypeArgs[Var], ArgType, Unified))
			{
				OutError = FString::Printf(TEXT("%s and %s must be the same type, but they are %s and %s."), *NameOf(*First), *NameOf(Slot), *WithArticle(First->Type), *WithArticle(Slot.Type));
				return false;
			}
			OutTypeArgs[Var] = Unified;
		}
	}

	// Each argument as its type parameter came out (an int beside a float becomes one). The target is never converted.
	for (const FSlot& Slot : Slots)
	{
		if (Slot.ArgIndex == INDEX_NONE)
		{
			continue;
		}
		const FBangoType Wanted = GetTypeOf(OutTypeArgs[Slot.Var], Slot.Depth);
		if (Slot.Type == Wanted)
		{
			continue;
		}
		FBangoValue Converted;
		if (!Args[Slot.ArgIndex].TryConvertTo(Wanted, Converted))
		{
			OutError = FString::Printf(TEXT("%s can't be passed as %s."), *What(Slot), *WithArticle(Wanted));
			return false;
		}
		Args[Slot.ArgIndex] = MoveTemp(Converted);
	}
	return true;
}

FBangoCommandSignature& FBangoCommandSignature::Optional()
{
	NumRequiredParams = Params.Num();
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::Variadic(const FString& LabelPrefix, int32 FirstIndex, const FString& LabelSuffix)
{
	bVariadic = true;
	VariadicLabelPrefix = LabelPrefix;
	VariadicFirstIndex = FirstIndex;
	VariadicLabelSuffix = LabelSuffix;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::WithPlaceholders()
{
	PlaceholderParam = Params.Num() - 1;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::Returns(const FBangoType& Type)
{
	bReturnsValue = true;
	ReturnType = Type;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::MayBeNil()
{
	if (Params.Num() > 0)
	{
		Params.Last().bMayBeNil = true;
	}
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::Discardable()
{
	bDiscardable = true;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::Block()
{
	bBlock = true;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::Inside(const FString& BlockCommand, bool bOptional)
{
	InsideOf = BlockCommand;
	bInsideOptional = bOptional;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::Entries(bool bOptional)
{
	bEntries = true;
	bEntriesOptional = bOptional;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::EntriesHold(const FString& CommandName)
{
	EntriesHoldCommands = { CommandName };
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::EntriesHold(const TArray<FString>& CommandNames)
{
	EntriesHoldCommands = CommandNames;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::ReadsEntryArgs()
{
	bReadsEntryArgs = true;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::OnlyInEntriesOf(const TArray<FString>& BlockCommands)
{
	EntryOnlyOf = BlockCommands;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::EntryIdFromTextKey(const FString& ParamName)
{
	EntryIdTextParam = ParamName;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::UniqueId()
{
	bUniqueId = true;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::OpensUnbrokenRun(const FString& RunName)
{
	OpensRuns.AddUnique(RunName);
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::ClosesUnbrokenRun(const FString& RunName)
{
	ClosesRuns.AddUnique(RunName);
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::EntryJumpsKeptWhen(const FString& ParamName, const FString& Value)
{
	KeptJumpsParam = ParamName;
	KeptJumpsValue = Value;
	return *this;
}

// ---- Kept jumps and entries, as values: "<kind>\n<part>\n<part>..." (names have no line breaks) ----

FBangoValue FBangoKeptJump::ToValue() const
{
	return FBangoValue::MakeString(FString::Printf(TEXT("keptJump\n%s\n%s\n%d\n%s"), *Label, *Function, Line, *Section));
}

bool FBangoKeptJump::FromValue(const FBangoValue& Value, FBangoKeptJump& Out)
{
	if (Value.IsNil() || Value.GetType() != FBangoType::String())
	{
		return false;
	}
	TArray<FString> Parts;
	Value.GetString().ParseIntoArray(Parts, TEXT("\n"), false);
	if (Parts.Num() != 5 || Parts[0] != TEXT("keptJump") || Parts[1].IsEmpty())
	{
		return false;
	}
	Out.Label = Parts[1];
	Out.Function = Parts[2];
	Out.Section = Parts[4];
	Out.Line = 0;
	for (int32 At = 0; At < Parts[3].Len(); ++At)
	{
		const TCHAR Char = Parts[3][At];
		if (Char < TEXT('0') || Char > TEXT('9'))
		{
			return false;
		}
		Out.Line = Out.Line * 10 + (Char - TEXT('0'));
	}
	return true;
}

FBangoValue FBangoKeptEntry::ToValue() const
{
	return FBangoValue::MakeString(TEXT("keptEntry\n") + Key);
}

bool FBangoKeptEntry::FromValue(const FBangoValue& Value, FBangoKeptEntry& Out)
{
	if (Value.IsNil() || Value.GetType() != FBangoType::String())
	{
		return false;
	}
	const FString& Text = Value.GetString();
	const FString Prefix = TEXT("keptEntry\n");
	if (!Text.StartsWith(*Prefix, ESearchCase::CaseSensitive) || Text.Len() == Prefix.Len())
	{
		return false;
	}
	Out.Key = Text.Mid(Prefix.Len());
	return true;
}

FBangoCommandSignature& FBangoCommandSignature::EntryFlag(const FString& FlagName, const FText& Label, const FText& ToolTip, FName IconStyle, FName IconBrush, const TArray<FString>& Excludes)
{
	FBangoEntryFlagInfo& Flag = EntryFlags.AddDefaulted_GetRef();
	Flag.Name = FlagName;
	Flag.Label = Label;
	Flag.ToolTip = ToolTip;
	Flag.IconStyle = IconStyle;
	Flag.IconBrush = IconBrush;
	Flag.Excludes = Excludes;
	return *this;
}

bool FBangoCommandCall::IsFallbackSlot(int32 Slot) const
{
	for (int32 Index = 0; Index < EntrySlotIndex.Num(); ++Index)
	{
		if (EntrySlotIndex[Index] == Slot)
		{
			return IsEntryFallback(Index);
		}
	}
	return false;
}

int32 FBangoCommandCall::GetSlotCandidate(int32 Slot) const
{
	for (int32 Index = 0; Index < EntrySlotIndex.Num(); ++Index)
	{
		if (EntrySlotIndex[Index] == Slot && IsEntryEligible(Index))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

const FBangoValue* FBangoCommandCall::GetEntryTarget(int32 Index) const
{
	if (!EntryArgValues || !EntryArgFirst.IsValidIndex(Index) || !HasEntryFlag(Index, 128))
	{
		return nullptr;
	}
	return &EntryArgValues[EntryArgFirst[Index]];
}

TArray<FBangoValue> FBangoCommandCall::GetEntryArgs(int32 Index) const
{
	TArray<FBangoValue> Values;
	if (EntryArgValues && EntryArgFirst.IsValidIndex(Index) && EntryArgNum.IsValidIndex(Index))
	{
		const int32 Skip = HasEntryFlag(Index, 128) ? 1 : 0;
		for (int32 At = Skip; At < EntryArgNum[Index]; ++At)
		{
			Values.Add(EntryArgValues[EntryArgFirst[Index] + At]);
		}
	}
	return Values;
}

FBangoCommandSignature& FBangoCommandSignature::InCategory(const FString& InCategory)
{
	CategoryName = InCategory;
	return *this;
}

FBangoCommandSignature& FBangoCommandSignature::Describe(const FString& InDescription)
{
	CommandDescription = InDescription;
	return *this;
}

uint64 FBangoCommandTable::FTableId::MakeNumber()
{
	static std::atomic<uint64> Last{0};
	return ++Last;
}

bool FBangoCommandTable::Add(const FBangoCommandSignature& Signature, FString& OutError)
{
	FBangoCommand Command;
	Command.Signature = Signature;
	return Add(Command, OutError);
}

bool FBangoCommandTable::Add(const FBangoCommand& Command, FString& OutError)
{
	const FString& Name = Command.Signature.Name;
	if (!Bango::IsValidIdentifier(Name) || Bango::IsReservedWord(Name) || Bango::IsLocalName(Name))
	{
		OutError = FString::Printf(TEXT("'%s' is not a valid command name."), *Name);
		return false;
	}
	if (!Command.Signature.BuildError.IsEmpty())
	{
		OutError = Command.Signature.BuildError;
		return false;
	}
	if (Command.Signature.bBlock && Command.Signature.bReturnsValue)
	{
		OutError = FString::Printf(TEXT("'%s' takes a block, so it can't return a value."), *Name);
		return false;
	}
	if ((Command.Signature.bBlock || !Command.Signature.InsideOf.IsEmpty()) && Command.Signature.bMutableTarget)
	{
		OutError = FString::Printf(TEXT("'%s' takes a block or belongs to one, so it can't change its target (MutableTarget)."), *Name);
		return false;
	}
	if (Command.Close && !Command.Signature.bBlock)
	{
		OutError = FString::Printf(TEXT("'%s' has a Close handler, but doesn't take a block (Block)."), *Name);
		return false;
	}
	if (Command.Signature.bEntries && !Command.Signature.bBlock)
	{
		OutError = FString::Printf(TEXT("'%s' takes entries (Entries), but doesn't take a block (Block)."), *Name);
		return false;
	}
	if (!Command.Signature.EntriesHoldCommands.IsEmpty() && !Command.Signature.bEntries)
	{
		OutError = FString::Printf(TEXT("'%s' says what its entries hold (EntriesHold), but doesn't take entries (Entries)."), *Name);
		return false;
	}
	if (Command.Signature.EntriesHoldCommands.ContainsByPredicate([](const FString& Held) { return Held.IsEmpty(); }))
	{
		OutError = FString::Printf(TEXT("'%s' says its entries hold a command with no name (EntriesHold)."), *Name);
		return false;
	}
	if (Command.Signature.bReadsEntryArgs && !Command.Signature.bEntries)
	{
		OutError = FString::Printf(TEXT("'%s' reads its entries' arguments (ReadsEntryArgs), but doesn't take entries (Entries)."), *Name);
		return false;
	}
	if (!Command.Signature.EntryOnlyOf.IsEmpty())
	{
		if (Command.Signature.bBlock)
		{
			OutError = FString::Printf(TEXT("'%s' is only for entries (OnlyInEntriesOf), so it can't take a block: an entry is one command and nothing else."), *Name);
			return false;
		}
		if (Command.Signature.EntryIdTextParam.IsEmpty() && (Command.Signature.Params.Num() == 0 || Command.Signature.Params[0].Type != FBangoType::Int()))
		{
			OutError = FString::Printf(TEXT("'%s' is only for entries (OnlyInEntriesOf), so its first parameter must be an int: the entry's ID (or its entries' IDs are a text's key: EntryIdFromTextKey)."), *Name);
			return false;
		}
	}
	if (!Command.Signature.EntryIdTextParam.IsEmpty())
	{
		const FString& TextParam = Command.Signature.EntryIdTextParam;
		const FBangoCommandParam* Param = Command.Signature.Params.FindByPredicate([&TextParam](const FBangoCommandParam& Each) { return Each.Name.Equals(TextParam, ESearchCase::CaseSensitive); });
		if (!Param || Param->Type != FBangoType::Text())
		{
			OutError = FString::Printf(TEXT("'%s' takes its entries' IDs from the key of its parameter '%s' (EntryIdFromTextKey), but it has no text parameter of that name."), *Name, *TextParam);
			return false;
		}
		if (Command.Signature.bBlock)
		{
			OutError = FString::Printf(TEXT("'%s' takes its entries' IDs from a text key (EntryIdFromTextKey), so it's an entry's command, which can't take a block."), *Name);
			return false;
		}
	}
	if (Command.Signature.bUniqueId)
	{
		if (Command.Signature.Params.Num() == 0 || Command.Signature.Params[0].Type != FBangoType::Int())
		{
			OutError = FString::Printf(TEXT("'%s' takes a UID (UniqueId), so its first parameter must be an int."), *Name);
			return false;
		}
		if (Command.Signature.bEntries || !Command.Signature.EntryOnlyOf.IsEmpty() || !Command.Signature.EntryIdTextParam.IsEmpty())
		{
			OutError = FString::Printf(TEXT("'%s' takes a UID (UniqueId), so it can't take entries or be an entry's command (Entries, OnlyInEntriesOf, EntryIdFromTextKey): entries have IDs of their own."), *Name);
			return false;
		}
	}
	const TArray<FBangoEntryFlagInfo>& EntryFlags = Command.Signature.EntryFlags;
	if (EntryFlags.Num() > 0 && !Command.Signature.bEntries)
	{
		OutError = FString::Printf(TEXT("'%s' declares entry flags (EntryFlag), but doesn't take entries (Entries)."), *Name);
		return false;
	}
	if (EntryFlags.Num() > 32)
	{
		OutError = FString::Printf(TEXT("'%s' declares %d entry flags (EntryFlag); at most 32."), *Name, EntryFlags.Num());
		return false;
	}
	for (int32 Index = 0; Index < EntryFlags.Num(); ++Index)
	{
		const FBangoEntryFlagInfo& Flag = EntryFlags[Index];
		if (!Bango::IsValidIdentifier(Flag.Name) || Flag.Name == TEXT("once") || Flag.Name == TEXT("fallback") || Flag.Name == TEXT("tailOnly"))
		{
			OutError = FString::Printf(TEXT("'%s' declares the entry flag '%s' (EntryFlag): a flag's name is letters, digits and '_', and once, fallback and tailOnly are every entry's already."), *Name, *Flag.Name);
			return false;
		}
		for (int32 Before = 0; Before < Index; ++Before)
		{
			if (EntryFlags[Before].Name == Flag.Name)
			{
				OutError = FString::Printf(TEXT("'%s' declares the entry flag '%s' twice (EntryFlag)."), *Name, *Flag.Name);
				return false;
			}
		}
		for (const FString& Excluded : Flag.Excludes)
		{
			if (Excluded != TEXT("once") && Excluded != TEXT("fallback") && Excluded != TEXT("tailOnly") && !EntryFlags.ContainsByPredicate([&Excluded](const FBangoEntryFlagInfo& Other) { return Other.Name == Excluded; }))
			{
				OutError = FString::Printf(TEXT("'%s': its entry flag '%s' excludes '%s', which isn't once, fallback, tailOnly or one of its flags (EntryFlag)."), *Name, *Flag.Name, *Excluded);
				return false;
			}
		}
	}
	for (const FString& Run : Command.Signature.OpensRuns)
	{
		if (Run.IsEmpty() || Command.Signature.ClosesRuns.Contains(Run))
		{
			OutError = FString::Printf(TEXT("'%s' opens and closes the unbroken run '%s' (OpensUnbrokenRun, ClosesUnbrokenRun): a run is opened by one command and closed by another."), *Name, *Run);
			return false;
		}
	}
	if (Command.Signature.ClosesRuns.Contains(FString()))
	{
		OutError = FString::Printf(TEXT("'%s' closes an unbroken run with no name (ClosesUnbrokenRun)."), *Name);
		return false;
	}
	if (Command.UnbrokenRunEnded && Command.Signature.OpensRuns.Num() == 0)
	{
		OutError = FString::Printf(TEXT("'%s' has an UnbrokenRunEnded handler, but opens no unbroken run (OpensUnbrokenRun)."), *Name);
		return false;
	}
	if (!Command.Signature.KeptJumpsParam.IsEmpty())
	{
		const FString& KeptParam = Command.Signature.KeptJumpsParam;
		if (!Command.Signature.bEntries || Command.Signature.KeptJumpsValue.IsEmpty()
			|| !Command.Signature.Params.ContainsByPredicate([&KeptParam](const FBangoCommandParam& Each) { return Each.Name.Equals(KeptParam, ESearchCase::CaseSensitive); }))
		{
			OutError = FString::Printf(TEXT("'%s' keeps its entries' jumps when '%s' is '%s' (EntryJumpsKeptWhen), but it doesn't take entries, has no parameter of that name, or gives no value."),
				*Name, *KeptParam, *Command.Signature.KeptJumpsValue);
			return false;
		}
	}
	if (Command.EntryEnded && !Command.Signature.bEntries)
	{
		OutError = FString::Printf(TEXT("'%s' has an EntryEnded handler, but doesn't take entries (Entries)."), *Name);
		return false;
	}
	for (int32 i = 0; i < Command.Signature.TypeParams.Num(); ++i)
	{
		const FBangoTypeParam& TypeParam = Command.Signature.TypeParams[i];
		if (TypeParam.Types.Num() == 0 && !TypeParam.bAnyArray && !TypeParam.bAnyType)
		{
			OutError = FString::Printf(TEXT("'%s': the type parameter '%s' allows no types."), *Name, *TypeParam.Name);
			return false;
		}
		// The result's type must come from an argument that's always given.
		const int32 Required = Command.Signature.GetNumRequiredParams();
		const bool bGiven = Command.Signature.TargetTypeVar == i
			|| (Command.Signature.Params.ContainsByPredicate([i](const FBangoCommandParam& Param) { return Param.TypeVar == i; })
				&& Command.Signature.Params.IndexOfByPredicate([i](const FBangoCommandParam& Param) { return Param.TypeVar == i; }) < Required);
		if (Command.Signature.ReturnTypeVar == i && !bGiven)
		{
			OutError = FString::Printf(TEXT("'%s' returns the type parameter '%s', so its target or a required parameter must use it (its type comes from them)."), *Name, *TypeParam.Name);
			return false;
		}
	}
	if (Command.Signature.bMutableTarget && Command.Poll)
	{
		OutError = FString::Printf(TEXT("'%s' changes its target (MutableTarget), so it can't wait: it can't have a Poll handler."), *Name);
		return false;
	}
	if (Commands.Contains(Name))
	{
		OutError = FString::Printf(TEXT("A command named '%s' is already registered."), *Name);
		return false;
	}
	Commands.Add(Name, MakeShared<FBangoCommand>(Command));
	return true;
}

const FBangoCommandSignature* FBangoCommandTable::FindCommand(const FString& Name) const
{
	const TSharedPtr<FBangoCommand>* Command = Commands.Find(Name);
	return Command ? &(*Command)->Signature : nullptr;
}

const FBangoCommand* FBangoCommandTable::FindCommandImpl(const FString& Name) const
{
	const TSharedPtr<FBangoCommand>* Command = Commands.Find(Name);
	return Command ? Command->Get() : nullptr;
}

FString FBangoCommandTable::FindNameIgnoringCase(const FString& Name) const
{
	for (const auto& Pair : Commands)
	{
		if (Pair.Key.Equals(Name, ESearchCase::IgnoreCase))
		{
			return Pair.Key;
		}
	}
	return FString();
}

void FBangoCommandTable::GetCommandNames(TArray<FString>& OutNames) const
{
	for (const auto& Pair : Commands)
	{
		OutNames.Add(Pair.Key);
	}
}
