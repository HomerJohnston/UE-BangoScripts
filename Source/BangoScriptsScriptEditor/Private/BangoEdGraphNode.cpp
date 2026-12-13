#include "BangoEdGraphNode.h"

#include "BangoEdGraphSchema.h"
#include "BangoGraphCommands.h"
#include "EdGraph/EdGraphSchema.h"
#include "GraphEditor.h"
#include "ToolMenu.h"
#include "ToolMenuSection.h"
#include "EdGraph/EdGraphPin.h"
#include "BangoGraphEdit.h"
#include "BangoCompiler.h"
#include "BangoScriptAsset.h"
#include "EdGraph/EdGraph.h"
#include "Logging/TokenizedMessage.h"
#include "ScopedTransaction.h"
#include "BangoNodeDecorator.h"
#include "Dialog/SCustomDialog.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Framework/Application/SlateApplication.h"
#include "CoreGlobals.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "UObject/ObjectKey.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(BangoEdGraphNode)

#define LOCTEXT_NAMESPACE "BangoEdGraphNode"

namespace BangoEdGraphNodePrivate
{
	/**
	 * An entry's flags of its command's own (UBangoEdGraphNode::EntryCustomFlags) with Name turned on or off: the
	 * command's flags in the order it declares them, then any it doesn't declare, as they were.
	 */
	static FString WithCustomFlag(const FString& Flags, const FString& Name, bool bOn, const TArray<FBangoEntryFlagInfo>& Infos)
	{
		TArray<FString> Names;
		Flags.ParseIntoArray(Names, TEXT(" "));
		Names.Remove(Name);
		if (bOn)
		{
			Names.Add(Name);
		}
		FString Result;
		for (const FBangoEntryFlagInfo& Info : Infos)
		{
			if (Names.Contains(Info.Name))
			{
				Result += (Result.IsEmpty() ? TEXT("") : TEXT(" ")) + Info.Name;
			}
		}
		for (const FString& Each : Names)
		{
			if (!Infos.ContainsByPredicate([&Each](const FBangoEntryFlagInfo& Info) { return Info.Name == Each; }))
			{
				Result += (Result.IsEmpty() ? TEXT("") : TEXT(" ")) + Each;
			}
		}
		return Result;
	}

	/**
	 * An edit of a node's entries under way: when the outermost one ends (inside its transaction, declared after it),
	 * the node's default rule is applied (UBangoEdGraphNode::ApplyDefaultRule), in the same undoable change.
	 */
	struct FDefaultRuleScope
	{
		explicit FDefaultRuleScope(UBangoEdGraphNode* InNode)
			: Node(InNode)
		{
			if (Node)
			{
				++Node->DefaultRuleDepth;
			}
		}
		~FDefaultRuleScope()
		{
			if (Node && --Node->DefaultRuleDepth == 0)
			{
				++Node->DefaultRuleDepth; // its own edits don't apply it again
				Node->ApplyDefaultRule();
				--Node->DefaultRuleDepth;
			}
		}
		FDefaultRuleScope(const FDefaultRuleScope&) = delete;
		FDefaultRuleScope& operator=(const FDefaultRuleScope&) = delete;

		UBangoEdGraphNode* Node;
	};

	/** The enabled entries other than the default, and the first of them with no condition (INDEX_NONE if none). */
	static void CountEnabledEntries(const UBangoEdGraphNode& Node, int32& OutCounted, int32& OutUnconditional)
	{
		OutCounted = 0;
		OutUnconditional = INDEX_NONE;
		for (int32 Entry = 0; Entry < Node.CaseValues.Num(); ++Entry)
		{
			if (Node.IsDefaultEntry(Entry) || (Node.EntryDisabled.IsValidIndex(Entry) && Node.EntryDisabled[Entry]))
			{
				continue;
			}
			++OutCounted;
			if (Node.CaseValues[Entry].IsEmpty() && OutUnconditional == INDEX_NONE)
			{
				OutUnconditional = Entry;
			}
		}
	}
}

const FName UBangoEdGraphNode::InPinName(TEXT("In"));
const FName UBangoEdGraphNode::NextPinName(TEXT("Next"));
const FName UBangoEdGraphNode::DefaultPinName(TEXT("Default"));
FName UBangoEdGraphNode::GetBranchPinName(int32 Branch)
{
	return FName(*FString::Printf(TEXT("Branch%d"), Branch));
}

int32 UBangoEdGraphNode::GetBranchCount() const
{
	if (IsSwitch())
	{
		return CaseValues.Num() + 1;
	}
	if (IsEntries())
	{
		return CaseValues.Num();
	}
	return IsSequence() ? FMath::Max(SequenceOutputs, 1) : Bango::GetGraphNodeBranchCount(GetKind());
}

UEdGraphPin* UBangoEdGraphNode::GetBranchPin(int32 Branch) const
{
	if (IsSwitch() && Branch == CaseValues.Num())
	{
		return FindPin(DefaultPinName, EGPD_Output);
	}
	return FindPin(GetBranchPinName(Branch), EGPD_Output);
}

int32 UBangoEdGraphNode::GetCaseOfPin(const UEdGraphPin* Pin) const
{
	for (int32 Case = 0; HasCaseRows() && Pin && Case < CaseValues.Num(); ++Case)
	{
		if (Pin->PinName == GetBranchPinName(Case) && Pin->Direction == EGPD_Output)
		{
			return Case;
		}
	}
	return INDEX_NONE;
}

void UBangoEdGraphNode::AddSwitchCase()
{
	if (!HasCaseRows())
	{
		return;
	}
	const FScopedTransaction Transaction(IsEntries() ? LOCTEXT("AddEntry", "Add Entry") : LOCTEXT("AddSwitchCase", "Add Switch Case"));
	const BangoEdGraphNodePrivate::FDefaultRuleScope RuleScope(this);
	Modify();
	AddCaseRow();
	if (HasDefaultEntry() && CaseValues.Num() >= 2)
	{
		// The default stays last: the new entry goes just above it (drawn in its row if it would be, there).
		SwapEntryRows(CaseValues.Num() - 2, CaseValues.Num() - 1);
		EntryRows[CaseValues.Num() - 2].bInRow = WouldDrawEntryInRow(CaseValues.Num() - 2);
	}
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}

bool UBangoEdGraphNode::CanAddDefaultEntry() const
{
	if (!IsEntries() || bEntryDefault)
	{
		return false;
	}
	for (int32 Entry = 0; Entry < CaseValues.Num(); ++Entry)
	{
		if (CaseValues[Entry].IsEmpty() && !(EntryDisabled.IsValidIndex(Entry) && EntryDisabled[Entry]))
		{
			return false; // an `entry:` always passes, so a default would never run
		}
	}
	return true;
}

bool UBangoEdGraphNode::AddsDefaultItself() const
{
	const FBangoCommandSignature* Signature = GetKind() == EBangoGraphNodeKind::BlockCall && LayoutContext.IsValid() && LayoutContext->Commands
		? LayoutContext->Commands->FindCommand(Layout.CallName) : nullptr;
	return false; // (no `default:` since slot entries, spec v0.156)
}

EBangoDefaultProblem UBangoEdGraphNode::GetDefaultProblem(FString& OutReason) const
{
	OutReason.Reset();
	if (!AddsDefaultItself())
	{
		return EBangoDefaultProblem::None;
	}
	int32 Counted = 0;
	int32 Unconditional = INDEX_NONE;
	BangoEdGraphNodePrivate::CountEnabledEntries(*this, Counted, Unconditional);
	if (HasDefaultEntry() && Unconditional != INDEX_NONE)
	{
		OutReason = FString::Printf(TEXT("This default can never run: entry %d has no condition, so it always passes."), Unconditional + 1);
		return EBangoDefaultProblem::Unreachable;
	}
	if (!HasDefaultEntry() && Counted > 0 && Unconditional == INDEX_NONE)
	{
		OutReason = TEXT("Every entry has a condition, but there's no default: if none passes, nothing runs.");
		return EBangoDefaultProblem::Missing;
	}
	return EBangoDefaultProblem::None;
}

bool UBangoEdGraphNode::IsDefaultEmpty() const
{
	if (!HasDefaultEntry())
	{
		return true;
	}
	const int32 Default = CaseValues.Num() - 1;
	const UEdGraphPin* Pin = FindPin(GetBranchPinName(Default), EGPD_Output);
	if (Pin && Pin->LinkedTo.Num() > 0)
	{
		return false;
	}
	return !(EntryRows.IsValidIndex(Default) && EntryRows[Default].Statements.Num() > 0);
}

bool UBangoEdGraphNode::IsUnreachableDefaultPin(const UEdGraphPin* Pin) const
{
	FString Reason;
	return Pin && HasDefaultEntry() && IsDefaultEntry(GetCaseOfPin(Pin)) && GetDefaultProblem(Reason) == EBangoDefaultProblem::Unreachable;
}

void UBangoEdGraphNode::ApplyDefaultRule()
{
	FString Reason;
	switch (GetDefaultProblem(Reason))
	{
	case EBangoDefaultProblem::Missing:
		AddDefaultEntry(); // every enabled entry has a condition, so it can be
		break;
	case EBangoDefaultProblem::Unreachable:
		if (IsDefaultEmpty())
		{
			RemoveSwitchCase(CaseValues.Num() - 1);
		}
		break; // otherwise kept, and marked, until it's emptied or every entry has a condition again
	default:
		break;
	}
}

void UBangoEdGraphNode::GetPinHoverText(const UEdGraphPin& Pin, FString& HoverTextOut) const
{
	Super::GetPinHoverText(Pin, HoverTextOut);
	FString Reason;
	if (GetDefaultProblem(Reason) == EBangoDefaultProblem::Unreachable && IsDefaultEntry(GetCaseOfPin(&Pin)))
	{
		HoverTextOut = HoverTextOut.IsEmpty() ? Reason : HoverTextOut + TEXT("\n\n") + Reason;
	}
}

void UBangoEdGraphNode::AddDefaultEntry()
{
	if (!CanAddDefaultEntry())
	{
		return;
	}
	const FScopedTransaction Transaction(LOCTEXT("AddDefaultEntry", "Add Default"));
	Modify();
	AddCaseRow();
	bEntryDefault = true;
	EntryRows.Last().bInRow = WouldDrawEntryInRow(CaseValues.Num() - 1); // (a default that may hold anything is nodes)
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}

void UBangoEdGraphNode::SyncEntryData()
{
	const int32 Count = CaseValues.Num();
	if (!IsEntries())
	{
		EntrySlots.Reset();
		EntryIds.Reset();
		EntryGotos.Reset();
		EntryFlags.Reset();
		EntryCustomFlags.Reset();
		return;
	}
	EntrySlots.SetNum(FMath::Min(EntrySlots.Num(), Count));
	EntryIds.SetNum(FMath::Min(EntryIds.Num(), Count));
	while (EntrySlots.Num() < Count)
	{
		EntrySlots.Add(EntrySlots.Num() > 0 ? EntrySlots.Last() + 1 : 1);
	}
	const int32 Had = EntryIds.Num();
	const bool bKeyed = Had < Count && NewEntriesAreKeyed();
	while (EntryIds.Num() < Count)
	{
		EntryIds.Add(bKeyed ? 0 : MakeNewEntryId()); // keyed by its text: its ID is its line's key
	}
	EntryGotos.SetNum(Count);
	EntryFlags.SetNum(Count);
	EntryCustomFlags.SetNum(Count);
	for (int32 Entry = Had; bKeyed && Entry < Count; ++Entry)
	{
		EntryFlags[Entry] |= Bango::GraphEntryKeyed;
	}
}

bool UBangoEdGraphNode::NewEntriesAreKeyed() const
{
	const IBangoCommandLookup* Commands = LayoutContext.IsValid() ? LayoutContext->Commands : nullptr;
	const FBangoCommandSignature* Signature = Commands && GetKind() == EBangoGraphNodeKind::BlockCall ? Commands->FindCommand(Layout.CallName) : nullptr;
	if (!Signature || Signature->EntriesHoldCommands.IsEmpty())
	{
		return false;
	}
	for (const FString& Held : Signature->EntriesHoldCommands)
	{
		const FBangoCommandSignature* HeldSignature = Commands->FindCommand(Held);
		if (!HeldSignature || HeldSignature->EntryIdTextParam.IsEmpty())
		{
			return false;
		}
	}
	return true;
}

void UBangoEdGraphNode::UpdateEntryKeyed(int32 Entry)
{
	const IBangoCommandLookup* Commands = LayoutContext.IsValid() ? LayoutContext->Commands : nullptr;
	if (!Commands || !EntryFlags.IsValidIndex(Entry) || !EntryIds.IsValidIndex(Entry) || !EntryRows.IsValidIndex(Entry) || EntryRows[Entry].Statements.Num() == 0)
	{
		return;
	}
	FBangoGraphNode Command;
	Command.Kind = EntryRows[Entry].Statements[0].GetKind();
	Command.Text = EntryRows[Entry].Statements[0].Text;
	const FBangoCommandSignature* Signature = Commands->FindCommand(Bango::GetNodeCommandName(Command));
	if (!Signature)
	{
		return;
	}
	if (!Signature->EntryIdTextParam.IsEmpty())
	{
		EntryFlags[Entry] |= Bango::GraphEntryKeyed;
		return;
	}
	EntryFlags[Entry] &= ~Bango::GraphEntryKeyed;
	if (EntryIds[Entry] == 0)
	{
		EntryIds[Entry] = MakeNewEntryId();
	}
}

int32 UBangoEdGraphNode::MakeNewEntryId() const
{
	int32 Highest = 0;
	if (const UEdGraph* Graph = GetGraph())
	{
		for (const UEdGraphNode* Each : Graph->Nodes)
		{
			if (const UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(Each))
			{
				for (const int32 Id : Node->EntryIds)
				{
					Highest = FMath::Max(Highest, Id);
				}
			}
		}
	}
	for (const int32 Id : EntryIds)
	{
		Highest = FMath::Max(Highest, Id);
	}
	// IDs are meant to be unique across the project: past every Bango Script asset's too.
	TArray<FBangoEntryIdUse> Uses;
	Bango::CollectProjectEntryIds(Uses);
	for (const FBangoEntryIdUse& Use : Uses)
	{
		Highest = FMath::Max(Highest, Use.Id);
	}
	return Highest + 1;
}

void UBangoEdGraphNode::AddCaseRow()
{
	const int32 Case = CaseValues.Num();
	CaseValues.Add(FString());
	if (IsEntries())
	{
		EntryDisabled.SetNum(Case);
		EntryDisabled.Add(false);
		SyncEntryData();
		EntryRows.SetNum(Case);
		FBangoEdEntryRow& Row = EntryRows.AddDefaulted_GetRef();
		Row.bInRow = WouldDrawEntryInRow(Case);
	}
	UEdGraphPin* Pin = CreatePin(EGPD_Output, UBangoEdGraphSchema::PC_BangoExec, GetBranchPinName(Case));
	// After the other cases, above Default (an entry: after the other entries, last).
	Pins.Remove(Pin);
	const int32 DefaultIndex = IsEntries() ? INDEX_NONE : Pins.IndexOfByKey(FindPin(DefaultPinName, EGPD_Output));
	Pins.Insert(Pin, DefaultIndex == INDEX_NONE ? Pins.Num() : DefaultIndex);
}

void UBangoEdGraphNode::RemoveSwitchCase(int32 Case)
{
	const int32 Count = CaseValues.Num();
	if (!HasCaseRows() || Case < 0 || Case >= Count)
	{
		return;
	}
	const FScopedTransaction Transaction(IsEntries() ? LOCTEXT("RemoveEntry", "Remove Entry") : LOCTEXT("RemoveSwitchCase", "Remove Switch Case"));
	const BangoEdGraphNodePrivate::FDefaultRuleScope RuleScope(this);
	Modify();
	// Each case's wire, without the removed one's: the later cases move up one, wires and all.
	TArray<TArray<UEdGraphPin*>> Links;
	for (int32 i = 0; i < Count; ++i)
	{
		UEdGraphPin* Pin = FindPin(GetBranchPinName(i), EGPD_Output);
		TArray<UEdGraphPin*> Linked = Pin ? Pin->LinkedTo : TArray<UEdGraphPin*>();
		for (UEdGraphPin* Other : Linked)
		{
			if (Other && Other->GetOwningNode())
			{
				Other->GetOwningNode()->Modify();
			}
		}
		if (Pin)
		{
			Pin->BreakAllPinLinks();
		}
		Links.Add(Linked);
	}
	Links.RemoveAt(Case);
	if (UEdGraphPin* Last = FindPin(GetBranchPinName(Count - 1), EGPD_Output))
	{
		RemovePin(Last);
	}
	if (EntryRows.IsValidIndex(Case))
	{
		// Its statements' pins go too (their wires' nodes stay, unwired).
		for (const FBangoEdStatement& Statement : EntryRows[Case].Statements)
		{
			if (Statement.HasBlock())
			{
				RemoveStatementPin(Statement.PinKey);
			}
		}
		EntryRows.RemoveAt(Case);
	}
	if (IsDefaultEntry(Case))
	{
		bEntryDefault = false;
	}
	CaseValues.RemoveAt(Case);
	if (EntryDisabled.IsValidIndex(Case))
	{
		EntryDisabled.RemoveAt(Case);
	}
	if (EntryIds.IsValidIndex(Case))
	{
		EntrySlots.RemoveAt(Case);
		EntryIds.RemoveAt(Case);
		EntryGotos.RemoveAt(Case);
		EntryFlags.RemoveAt(Case);
		if (EntryCustomFlags.IsValidIndex(Case))
		{
			EntryCustomFlags.RemoveAt(Case);
		}
	}
	SyncEntryData();
	for (int32 i = 0; i < Links.Num(); ++i)
	{
		if (UEdGraphPin* Pin = FindPin(GetBranchPinName(i), EGPD_Output))
		{
			for (UEdGraphPin* Other : Links[i])
			{
				Pin->MakeLinkTo(Other);
			}
		}
	}
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}

bool UBangoEdGraphNode::SetCaseValues(int32 Case, const FString& Values, FString& OutError)
{
	if (!HasCaseRows() || !CaseValues.IsValidIndex(Case))
	{
		return false;
	}
	const FString Trimmed = Values.TrimStartAndEnd();
	if (IsDefaultEntry(Case) && !Trimmed.IsEmpty())
	{
		OutError = TEXT("The default has no condition: it passes when none of the other entries does.");
		return false;
	}
	if (IsEntries() ? !Bango::ValidateEntryCondition(Trimmed, OutError) : (!Trimmed.IsEmpty() && !Bango::ValidateCaseValues(Trimmed, OutError)))
	{
		return false;
	}
	if (Trimmed.Equals(CaseValues[Case], ESearchCase::CaseSensitive))
	{
		return true;
	}
	const FScopedTransaction Transaction(IsEntries() ? LOCTEXT("EditEntryCondition", "Edit Entry Condition") : LOCTEXT("EditSwitchCase", "Edit Switch Case"));
	const BangoEdGraphNodePrivate::FDefaultRuleScope RuleScope(this);
	Modify();
	CaseValues[Case] = Trimmed;
	FillUniqueIds(/*bReplaceAll*/ false); // `Once()` typed in gets a UID
	UpdateLayout();
	return true;
}

bool UBangoEdGraphNode::CheckEntryOrder(const TArray<int32>& Slots, const TArray<uint8>& Flags, FString& OutError)
{
	// As the compiler's rules (spec section 7, Commands with entries). Only shown (a fallback toggle's warning): edits
	// aren't refused by it (v0.245).
	for (int32 Entry = 1; Entry < Slots.Num(); ++Entry)
	{
		const bool bFallback = Flags.IsValidIndex(Entry) && (Flags[Entry] & Bango::GraphEntryFallback) != 0;
		const bool bBeforeFallback = Flags.IsValidIndex(Entry - 1) && (Flags[Entry - 1] & Bango::GraphEntryFallback) != 0;
		if (Slots[Entry] < Slots[Entry - 1])
		{
			OutError = FString::Printf(TEXT("Slot %d comes after slot %d: the entries' slots go up, with entries that share a slot together."), Slots[Entry], Slots[Entry - 1]);
			return false;
		}
		if (bBeforeFallback && !bFallback)
		{
			OutError = TEXT("A fallback goes in the last slot, with only other fallbacks.");
			return false;
		}
		if (bFallback && !bBeforeFallback && Slots[Entry] == Slots[Entry - 1])
		{
			OutError = FString::Printf(TEXT("A fallback goes in a slot of its own, the last, but slot %d has an ordinary entry too."), Slots[Entry]);
			return false;
		}
	}
	return true;
}

bool UBangoEdGraphNode::CheckEntryTailOnly(const TArray<uint8>& Flags, const TArray<bool>& Disabled, int32 Entry, FString& OutError)
{
	// As the compiler's rules (spec section 7, Commands with entries). Only shown (the tailOnly toggle's warning).
	if (!Flags.IsValidIndex(Entry) || (Flags[Entry] & Bango::GraphEntryTailOnly) == 0)
	{
		return true;
	}
	if ((Flags[Entry] & Bango::GraphEntryFallback) != 0)
	{
		OutError = TEXT("An entry can't be both a fallback and tailOnly.");
		return false;
	}
	if (Disabled.IsValidIndex(Entry) && Disabled[Entry])
	{
		return true;
	}
	for (int32 Above = 0; Above < Entry; ++Above)
	{
		if (!(Disabled.IsValidIndex(Above) && Disabled[Above]))
		{
			return true;
		}
	}
	OutError = TEXT("A tailOnly entry needs an entry above it: the block's first entry could never run.");
	return false;
}

bool UBangoEdGraphNode::SetEntrySlot(int32 Entry, int32 Slot, FString& OutError)
{
	SyncEntryData();
	if (!IsEntries() || !EntrySlots.IsValidIndex(Entry))
	{
		OutError = TEXT("The node has no such entry.");
		return false;
	}
	if (EntrySlots[Entry] == Slot)
	{
		return true;
	}
	// Any number goes in: slots out of order are the compiler's to report (v0.245).
	const FScopedTransaction Transaction(LOCTEXT("SetEntrySlot", "Set Entry Slot"));
	Modify();
	EntrySlots[Entry] = Slot;
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
	return true;
}

bool UBangoEdGraphNode::SetEntryGoto(int32 Entry, const FString& Label, FString& OutError)
{
	SyncEntryData();
	if (!IsEntries() || !EntryGotos.IsValidIndex(Entry))
	{
		OutError = TEXT("The node has no such entry.");
		return false;
	}
	const FString Trimmed = Label.TrimStartAndEnd();
	bool bName = !Trimmed.IsEmpty() && (FChar::IsAlpha(Trimmed[0]) || Trimmed[0] == TEXT('_'));
	for (const TCHAR Char : Trimmed)
	{
		bName &= FChar::IsAlnum(Char) || Char == TEXT('_');
	}
	if (!Trimmed.IsEmpty() && (!bName || Bango::IsReservedWord(Trimmed)))
	{
		OutError = FString::Printf(TEXT("'%s' isn't a label's name: '->' goes to a label, like '-> say_hello'."), *Trimmed);
		return false;
	}
	if (Trimmed.Equals(EntryGotos[Entry], ESearchCase::CaseSensitive))
	{
		return true;
	}
	const FScopedTransaction Transaction(LOCTEXT("SetEntryGoto", "Set Entry Jump"));
	const FString Old = EntryGotos[Entry].TrimStartAndEnd();
	Modify();
	EntryGotos[Entry] = Trimmed;
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
		RemoveUnusedAutoBadge(Graph, Old); // an automatic badge that only stood for this entry's wire
	}
	return true;
}

namespace BangoEdGraphNodePrivate
{
	static UBangoEdGraphNode* MakeNodeLike(const UBangoEdGraphNode& From, UEdGraph* Graph, EBangoGraphNodeKind Kind, const FString& Text, const FVector2f& Position);
}

bool UBangoEdGraphNode::HasJumpsTo(const UEdGraph* Graph, const FString& Name)
{
	const FString Trimmed = Name.TrimStartAndEnd();
	for (int32 i = 0; Graph && !Trimmed.IsEmpty() && i < Graph->Nodes.Num(); ++i)
	{
		const UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(Graph->Nodes[i]);
		if (Node && ((Node->GetKind() == EBangoGraphNodeKind::Goto && Node->Text.TrimStartAndEnd().Equals(Trimmed, ESearchCase::CaseSensitive))
			|| Node->ThenGoto.TrimStartAndEnd().Equals(Trimmed, ESearchCase::CaseSensitive)
			|| Node->EntryGotos.ContainsByPredicate([&Trimmed](const FString& Goto) { return Goto.TrimStartAndEnd().Equals(Trimmed, ESearchCase::CaseSensitive); })))
		{
			return true;
		}
	}
	return false;
}

void UBangoEdGraphNode::RemoveUnusedAutoBadge(UEdGraph* Graph, const FString& Name)
{
	const FString Trimmed = Name.TrimStartAndEnd();
	if (!Graph || !IsGeneratedLabelName(Trimmed) || HasJumpsTo(Graph, Trimmed))
	{
		return;
	}
	for (UEdGraphNode* Each : Graph->Nodes)
	{
		UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(Each);
		if (Node && Node->InLabel.TrimStartAndEnd().Equals(Trimmed, ESearchCase::CaseSensitive))
		{
			Node->Modify();
			Node->InLabel.Reset();
			Node->UpdateLayout();
			Graph->NotifyNodeChanged(Node);
		}
	}
}

bool UBangoEdGraphNode::IsGeneratedLabelName(const FString& Name)
{
	const FString Trimmed = Name.TrimStartAndEnd();
	if (Bango::IsAutoLabelName(Trimmed))
	{
		return true;
	}
	if (Trimmed.Len() < 2 || Trimmed[0] != TEXT('L'))
	{
		return false;
	}
	for (int32 i = 1; i < Trimmed.Len(); ++i)
	{
		if (!FChar::IsDigit(Trimmed[i]))
		{
			return false;
		}
	}
	return true;
}

TArray<FString> UBangoEdGraphNode::GetJumpLabels() const
{
	TArray<FString> Jumps;
	const auto Add = [&Jumps](const FString& Jump)
	{
		if (!Jump.TrimStartAndEnd().IsEmpty())
		{
			Jumps.AddUnique(Jump.TrimStartAndEnd());
		}
	};
	if (GetKind() == EBangoGraphNodeKind::Goto)
	{
		Add(Text);
	}
	Add(ThenGoto);
	for (const FString& EntryGoto : EntryGotos)
	{
		Add(EntryGoto);
	}
	return Jumps;
}

bool UBangoEdGraphNode::IsEntryJumpPin(const UEdGraphPin* Pin, int32* OutEntry) const
{
	const int32 Entry = Pin && Pin->Direction == EGPD_Output && IsEntries() ? GetCaseOfPin(Pin) : INDEX_NONE;
	if (Entry == INDEX_NONE || !IsEntryInRow(Entry) || IsDefaultEntry(Entry))
	{
		return false;
	}
	if (OutEntry)
	{
		*OutEntry = Entry;
	}
	return true;
}

bool UBangoEdGraphNode::JumpEntryTo(int32 Entry, UBangoEdGraphNode* Target)
{
	SyncEntryData();
	UEdGraph* Graph = GetGraph();
	if (!Graph || !Target || Target == this || !EntryGotos.IsValidIndex(Entry))
	{
		return false;
	}
	FString Name;
	if (Target->GetKind() == EBangoGraphNodeKind::Label || Target->GetKind() == EBangoGraphNodeKind::Section)
	{
		Name = Target->Text.TrimStartAndEnd();
	}
	else if (Target->CanHaveLabelBadge())
	{
		Name = Target->InLabel.TrimStartAndEnd();
		if (Name.IsEmpty())
		{
			Name = MakeAutoLabelName(Graph);
			Target->Modify();
			Target->InLabel = Name;
			Target->UpdateLayout();
			Graph->NotifyNodeChanged(Target);
		}
	}
	if (Name.IsEmpty())
	{
		return false;
	}
	const FString Old = EntryGotos[Entry].TrimStartAndEnd();
	Modify();
	EntryGotos[Entry] = Name;
	UpdateLayout();
	Graph->NotifyNodeChanged(this);
	if (!Old.Equals(Name, ESearchCase::CaseSensitive))
	{
		RemoveUnusedAutoBadge(Graph, Old);
	}
	return true;
}

bool UBangoEdGraphNode::CanHaveThenJump() const
{
	switch (GetKind())
	{
	case EBangoGraphNodeKind::Entry:
	case EBangoGraphNodeKind::Section:
	case EBangoGraphNodeKind::Reroute:
	case EBangoGraphNodeKind::Label:
	case EBangoGraphNodeKind::Goto:
	case EBangoGraphNodeKind::Return:
	case EBangoGraphNodeKind::Done:
	case EBangoGraphNodeKind::Break:
	case EBangoGraphNodeKind::Continue:
		return false;
	default:
		return !bEntryCommand && GetNextPin() != nullptr;
	}
}

bool UBangoEdGraphNode::CanHaveOnce() const
{
	return (GetKind() == EBangoGraphNodeKind::Call || GetKind() == EBangoGraphNodeKind::BlockCall) && !bEntryCommand && !IsCompactJump();
}

void UBangoEdGraphNode::SetOnce(bool bOn)
{
	const IBangoCommandLookup* Commands = LayoutContext.IsValid() ? LayoutContext->Commands : nullptr;
	if (bOn == bOnce || !CanHaveOnce() || (bOn && !Commands))
	{
		return;
	}
	const FScopedTransaction Transaction(bOn ? LOCTEXT("OnceOn", "Run Only Once") : LOCTEXT("OnceOff", "Run Every Time"));
	Modify();
	bOnce = bOn;
	if (bOn)
	{
		TSet<int64> Taken;
		OnceUid = MakeRandomUniqueId(GetGraph(), *Commands, Taken); // a new one each time: turning it on again re-arms it
	}
	else
	{
		OnceUid = 0;
	}
	UpdateLayout();
}

bool UBangoEdGraphNode::SetThenGoto(const FString& Label, FString& OutError)
{
	const FString Trimmed = Label.TrimStartAndEnd();
	if (!Trimmed.IsEmpty() && !CanHaveThenJump())
	{
		OutError = TEXT("This node's Then can't have a jump.");
		return false;
	}
	bool bName = !Trimmed.IsEmpty() && (FChar::IsAlpha(Trimmed[0]) || Trimmed[0] == TEXT('_'));
	for (const TCHAR Char : Trimmed)
	{
		bName &= FChar::IsAlnum(Char) || Char == TEXT('_');
	}
	if (!Trimmed.IsEmpty() && (!bName || Bango::IsReservedWord(Trimmed)))
	{
		OutError = FString::Printf(TEXT("'%s' isn't a label's name: '->' goes to a label, like '-> say_hello'."), *Trimmed);
		return false;
	}
	UEdGraphPin* Next = GetNextPin();
	if (Trimmed.Equals(ThenGoto, ESearchCase::CaseSensitive) && (Trimmed.IsEmpty() || !Next || Next->LinkedTo.Num() == 0))
	{
		return true;
	}
	const FScopedTransaction Transaction(Trimmed.IsEmpty() ? LOCTEXT("RemoveThenJump", "Remove Jump") : LOCTEXT("SetThenJump", "Jump to Label"));
	const FString OldGoto = ThenGoto.TrimStartAndEnd();
	Modify();
	ThenGoto = Trimmed;
	if (!Trimmed.IsEmpty() && Next && Next->LinkedTo.Num() > 0)
	{
		// Nothing after a jump runs: the wire comes off (in this change, so undo puts it back).
		for (UEdGraphPin* Linked : Next->LinkedTo)
		{
			if (Linked && Linked->GetOwningNodeUnchecked())
			{
				Linked->GetOwningNodeUnchecked()->Modify();
			}
		}
		Next->BreakAllPinLinks(/*bNotifyNodes*/ true);
		ThenGoto = Trimmed; // (in case the link change cleared it)
	}
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
		if (!OldGoto.Equals(Trimmed, ESearchCase::CaseSensitive))
		{
			RemoveUnusedAutoBadge(Graph, OldGoto); // an automatic badge that only stood for this jump's wire
		}
	}
	return true;
}

UBangoEdGraphNode* UBangoEdGraphNode::GetSectionNode(const TSet<const UEdGraphNode*>* GraphNodes) const
{
	UBangoEdGraphNode* Section = SectionNode.Get();
	const UEdGraph* Graph = GetGraph();
	if (!Section || Section == this || !Graph || bInFunctionGraph || Section->GetKind() != EBangoGraphNodeKind::Section || Section->GetGraph() != Graph)
	{
		return nullptr;
	}
	const bool bInGraph = GraphNodes ? GraphNodes->Contains(Section) : Graph->Nodes.Contains(static_cast<UEdGraphNode*>(Section));
	return bInGraph ? Section : nullptr;
}

bool UBangoEdGraphNode::CanBeInSection() const
{
	return !bInFunctionGraph && !IsEntry() && GetKind() != EBangoGraphNodeKind::Section;
}

void UBangoEdGraphNode::MoveNodesToSection(const TArray<UBangoEdGraphNode*>& Nodes, UBangoEdGraphNode* Section)
{
	// The nodes, and every node wired after them (through any output, so their blocks too).
	TArray<UBangoEdGraphNode*> Moving;
	TArray<UBangoEdGraphNode*> Pending = Nodes;
	while (Pending.Num() > 0)
	{
		UBangoEdGraphNode* Node = Pending.Pop(EAllowShrinking::No);
		if (!Node || !Node->CanBeInSection() || Moving.Contains(Node))
		{
			continue;
		}
		Moving.Add(Node);
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && Pin->Direction == EGPD_Output)
			{
				for (UEdGraphPin* Linked : Pin->LinkedTo)
				{
					if (UBangoEdGraphNode* After = Linked ? Cast<UBangoEdGraphNode>(Linked->GetOwningNodeUnchecked()) : nullptr)
					{
						Pending.Add(After);
					}
				}
			}
		}
	}
	Moving.RemoveAll([Section](const UBangoEdGraphNode* Node) { return Node->GetSectionNode() == Section; });
	if (Moving.Num() == 0)
	{
		return;
	}
	const FScopedTransaction Transaction(Section ? LOCTEXT("MoveToSectionChange", "Move to Section") : LOCTEXT("MoveOutOfSectionChange", "Move out of Section"));
	for (UBangoEdGraphNode* Node : Moving)
	{
		Node->Modify();
		Node->SectionNode = Section;
	}
	for (UBangoEdGraphNode* Node : Moving)
	{
		if (UEdGraph* Graph = Node->GetGraph())
		{
			Graph->NotifyNodeChanged(Node);
		}
	}
}

UBangoEdGraphNode* UBangoEdGraphNode::FindSectionBoxAt(const UEdGraph* Graph, const FVector2f& Point)
{
	UBangoEdGraphNode* Best = nullptr;
	if (!Graph)
	{
		return Best;
	}
	float BestDistance = 0.0f;
	for (UEdGraphNode* Each : Graph->Nodes)
	{
		UBangoEdGraphNode* Section = Cast<UBangoEdGraphNode>(Each);
		if (!Section || Section->GetKind() != EBangoGraphNodeKind::Section || Section->bInFunctionGraph
			|| !Section->SectionBox.bIsValid || !Section->SectionBox.IsInside(Point))
		{
			continue;
		}
		const float Distance = FVector2f::DistSquared(Point, FVector2f((float)Section->NodePosX, (float)Section->NodePosY));
		if (!Best || Distance < BestDistance)
		{
			Best = Section;
			BestDistance = Distance;
		}
	}
	return Best;
}

namespace BangoEdGraphNodePrivate
{
	/** FString keys matched case-sensitively, as labels are (FString's hash ignores case, which still agrees). */
	struct FCaseSensitiveStringKeyFuncs : BaseKeyFuncs<FString, FString, false>
	{
		static const FString& GetSetKey(const FString& Element) { return Element; }
		static bool Matches(const FString& A, const FString& B) { return A.Equals(B, ESearchCase::CaseSensitive); }
		static uint32 GetKeyHash(const FString& Key) { return GetTypeHash(Key); }
	};

	/** A graph's label names, as gathered on one frame (GraphHasLabel). */
	struct FGraphLabelNames
	{
		uint64 Frame = MAX_uint64;
		int32 NodeCount = INDEX_NONE;
		TSet<FString, FCaseSensitiveStringKeyFuncs> Names;
	};

	static TMap<TObjectKey<UEdGraph>, FGraphLabelNames>& GetGraphLabelNames()
	{
		static TMap<TObjectKey<UEdGraph>, FGraphLabelNames> Cache;
		return Cache;
	}
}

bool UBangoEdGraphNode::GraphHasLabel(const FString& Name) const
{
	const FString Trimmed = Name.TrimStartAndEnd();
	const UEdGraph* Graph = GetGraph();
	if (!Graph || Trimmed.IsEmpty())
	{
		return false;
	}
	// Every jump tag asks, several times a frame: the graph's labels are gathered once a frame, not searched each time.
	BangoEdGraphNodePrivate::FGraphLabelNames& Cached = BangoEdGraphNodePrivate::GetGraphLabelNames().FindOrAdd(TObjectKey<UEdGraph>(Graph));
	if (Cached.Frame != GFrameCounter || Cached.NodeCount != Graph->Nodes.Num())
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Bango_GatherGraphLabels);
		Cached.Frame = GFrameCounter;
		Cached.NodeCount = Graph->Nodes.Num();
		Cached.Names.Reset();
		for (const UEdGraphNode* Each : Graph->Nodes)
		{
			if (const UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(Each))
			{
				FString Label = Node->GetLabelName();
				if (!Label.IsEmpty())
				{
					Cached.Names.Add(MoveTemp(Label));
				}
			}
		}
	}
	return Cached.Names.Contains(Trimmed);
}

int32 UBangoEdGraphNode::CountGraphLabels(const FString& Name) const
{
	const FString Trimmed = Name.TrimStartAndEnd();
	const UEdGraph* Graph = GetGraph();
	int32 Count = 0;
	for (int32 i = 0; Graph && !Trimmed.IsEmpty() && i < Graph->Nodes.Num(); ++i)
	{
		const UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(Graph->Nodes[i]);
		Count += Node && Node->GetLabelName().Equals(Trimmed, ESearchCase::CaseSensitive) ? 1 : 0;
	}
	return Count;
}

FString UBangoEdGraphNode::GetLabelName() const
{
	if (GetKind() == EBangoGraphNodeKind::Label || GetKind() == EBangoGraphNodeKind::Section)
	{
		return Text.TrimStartAndEnd();
	}
	return CanHaveLabelBadge() ? InLabel.TrimStartAndEnd() : FString();
}

bool UBangoEdGraphNode::CanHaveLabelBadge() const
{
	return Bango::CanHaveLabelBadge(GetKind()) && !bEntryCommand && !IsCompactJump() && GetInputPin() != nullptr;
}

void UBangoEdGraphNode::RenameLabelInGraph(UEdGraph* Graph, const FString& OldName, const FString& NewName)
{
	for (int32 i = 0; Graph && i < Graph->Nodes.Num(); ++i)
	{
		UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(Graph->Nodes[i]);
		if (!Node)
		{
			continue;
		}
		bool bChanged = false;
		const auto Rename = [&bChanged, Node, &OldName, &NewName](FString& Target)
		{
			if (Target.TrimStartAndEnd().Equals(OldName, ESearchCase::CaseSensitive))
			{
				if (!bChanged)
				{
					Node->Modify();
					bChanged = true;
				}
				Target = NewName;
			}
		};
		if (Node->GetKind() == EBangoGraphNodeKind::Label || Node->GetKind() == EBangoGraphNodeKind::Goto
			|| Node->GetKind() == EBangoGraphNodeKind::Section || Node->GetKind() == EBangoGraphNodeKind::Visit)
		{
			Rename(Node->Text);
		}
		Rename(Node->InLabel);
		Rename(Node->ThenGoto);
		for (FString& EntryGoto : Node->EntryGotos)
		{
			Rename(EntryGoto);
		}
		if (bChanged)
		{
			Node->UpdateLayout();
			Graph->NotifyNodeChanged(Node);
		}
	}
}

int64 UBangoEdGraphNode::MakeRandomUniqueId(const UEdGraph* Graph, const IBangoCommandLookup& Commands, TSet<int64>& Taken)
{
	TSet<int64> Used = Taken;
	TArray<FBangoUniqueIdUse> Uses;
	Bango::CollectProjectUniqueIds(Uses);
	for (const FBangoUniqueIdUse& Use : Uses)
	{
		Used.Add(Use.Id);
	}
	for (int32 i = 0; Graph && i < Graph->Nodes.Num(); ++i)
	{
		const UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(Graph->Nodes[i]);
		if (!Node)
		{
			continue;
		}
		TArray<FString> Texts = Node->CaseValues;
		Texts.Add(Node->Text);
		for (const FBangoEdEntryRow& Row : Node->EntryRows)
		{
			for (const FBangoEdStatement& Statement : Row.Statements)
			{
				Texts.Add(Statement.Text);
			}
		}
		for (const FString& Each : Texts)
		{
			TArray<int64> Ids;
			Bango::FindUniqueIds(Each, Commands, Ids);
			Used.Append(Ids);
		}
		if (Node->bOnce)
		{
			Used.Add(Node->OnceUid);
		}
	}
	int64 Id = FMath::RandRange(100000, 999999);
	for (int32 Try = 0; Try < 100000 && Used.Contains(Id); ++Try)
	{
		Id = FMath::RandRange(100000, 999999);
	}
	Taken.Add(Id);
	return Id;
}

bool UBangoEdGraphNode::FillUniqueIds(bool bReplaceAll)
{
	const IBangoCommandLookup* Commands = LayoutContext.IsValid() ? LayoutContext->Commands : nullptr;
	if (!Commands)
	{
		return false;
	}
	const UEdGraph* Graph = GetGraph();
	TSet<int64> Taken;
	const TFunction<int64()> MakeId = [Graph, Commands, &Taken]() { return MakeRandomUniqueId(Graph, *Commands, Taken); };
	bool bChanged = Bango::FillUniqueIds(Text, *Commands, bReplaceAll, MakeId);
	for (FString& CaseValue : CaseValues)
	{
		bChanged |= Bango::FillUniqueIds(CaseValue, *Commands, bReplaceAll, MakeId);
	}
	for (FBangoEdEntryRow& Row : EntryRows)
	{
		for (FBangoEdStatement& Statement : Row.Statements)
		{
			bChanged |= Bango::FillUniqueIds(Statement.Text, *Commands, bReplaceAll, MakeId);
		}
	}
	if (bOnce && bReplaceAll)
	{
		OnceUid = MakeId(); // a pasted copy's <once:...> gets a UID of its own
		bChanged = true;
	}
	return bChanged;
}

FString UBangoEdGraphNode::MakeAutoLabelName(const UEdGraph* Graph)
{
	return MakeFreeLabelName(Graph, TEXT("_"));
}

FString UBangoEdGraphNode::MakeExplicitLabelName(const UEdGraph* Graph)
{
	return MakeFreeLabelName(Graph, TEXT("L"));
}

FString UBangoEdGraphNode::MakeFreeLabelName(const UEdGraph* Graph, const TCHAR* Prefix)
{
	TSet<FString> Used;
	for (int32 i = 0; Graph && i < Graph->Nodes.Num(); ++i)
	{
		const UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(Graph->Nodes[i]);
		if (!Node)
		{
			continue;
		}
		Used.Add(Node->Text.TrimStartAndEnd());
		Used.Add(Node->InLabel.TrimStartAndEnd());
		Used.Add(Node->ThenGoto.TrimStartAndEnd());
		for (const FString& EntryGoto : Node->EntryGotos)
		{
			Used.Add(EntryGoto.TrimStartAndEnd());
		}
	}
	for (int32 Number = 1;; ++Number)
	{
		const FString Name = FString::Printf(TEXT("%s%03d"), Prefix, Number);
		if (!Used.Contains(Name))
		{
			return Name;
		}
	}
}

bool UBangoEdGraphNode::RenameInLabel(const FString& NewName, FString& OutError)
{
	const FString OldName = InLabel.TrimStartAndEnd();
	const FString Trimmed = NewName.TrimStartAndEnd();
	UEdGraph* Graph = GetGraph();
	if (!Graph || !CanHaveLabelBadge())
	{
		OutError = TEXT("This node can't have a label badge.");
		return false;
	}
	if (Trimmed.Equals(OldName, ESearchCase::CaseSensitive))
	{
		return true;
	}
	if (Trimmed.IsEmpty())
	{
		// Off, if nothing jumps to it (else they'd be left jumping nowhere).
		for (const UEdGraphNode* Each : Graph->Nodes)
		{
			const UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(Each);
			const bool bJumps = Node && ((Node->GetKind() == EBangoGraphNodeKind::Goto && Node->Text.TrimStartAndEnd().Equals(OldName, ESearchCase::CaseSensitive))
				|| Node->ThenGoto.TrimStartAndEnd().Equals(OldName, ESearchCase::CaseSensitive) || Node->EntryGotos.ContainsByPredicate([&OldName](const FString& Goto) { return Goto.TrimStartAndEnd().Equals(OldName, ESearchCase::CaseSensitive); }));
			if (bJumps && CountGraphLabels(OldName) == 1)
			{
				OutError = FString::Printf(TEXT("Something still jumps to %s: rename the label instead, or take the jumps off first."), *OldName);
				return false;
			}
		}
		const FScopedTransaction Transaction(LOCTEXT("RemoveLabelBadge", "Remove Label"));
		Modify();
		InLabel.Reset();
		UpdateLayout();
		Graph->NotifyNodeChanged(this);
		return true;
	}
	bool bName = FChar::IsAlpha(Trimmed[0]) || Trimmed[0] == TEXT('_');
	for (const TCHAR Char : Trimmed)
	{
		bName &= FChar::IsAlnum(Char) || Char == TEXT('_');
	}
	if (!bName || Bango::IsReservedWord(Trimmed))
	{
		OutError = FString::Printf(TEXT("'%s' isn't a label's name: letters, digits and '_', not starting with a digit, and not a keyword."), *Trimmed);
		return false;
	}
	if (CountGraphLabels(Trimmed) > 0)
	{
		OutError = FString::Printf(TEXT("This graph already has a label %s."), *Trimmed);
		return false;
	}
	if (OldName.IsEmpty())
	{
		// A new badge: jumps already naming it (a missing label) come here now.
		const FScopedTransaction Transaction(LOCTEXT("AddLabelBadge", "Add Label"));
		Modify();
		InLabel = Trimmed;
		UpdateLayout();
		Graph->NotifyNodeChanged(this);
		return true;
	}
	const FScopedTransaction Transaction(LOCTEXT("RenameLabelBadge", "Rename Label"));
	RenameLabelInGraph(Graph, OldName, Trimmed);
	return true;
}

UBangoEdGraphNode* UBangoEdGraphNode::GetMergeableJumpSource() const
{
	// A Go To node with a name, wired into from exactly one pin, a node's Then that can carry a jump, and with
	// nothing wired out of it.
	const UEdGraphPin* Input = GetKind() == EBangoGraphNodeKind::Goto ? GetInputPin() : nullptr;
	if (!Input || Input->LinkedTo.Num() != 1 || Text.TrimStartAndEnd().IsEmpty())
	{
		return nullptr;
	}
	if (const UEdGraphPin* Out = GetNextPin(); Out && Out->LinkedTo.Num() > 0)
	{
		return nullptr;
	}
	const UEdGraphPin* From = Input->LinkedTo[0];
	UBangoEdGraphNode* Source = From ? Cast<UBangoEdGraphNode>(From->GetOwningNodeUnchecked()) : nullptr;
	if (!Source || From != Source->GetNextPin() || !Source->CanHaveThenJump() || Source->IsDisabledNode() != IsDisabledNode())
	{
		return nullptr;
	}
	return Source;
}

bool UBangoEdGraphNode::MergeIntoJump(FString& OutError)
{
	UBangoEdGraphNode* Source = GetMergeableJumpSource();
	UEdGraph* Graph = GetGraph();
	if (!Source || !Graph)
	{
		OutError = TEXT("Only a Go To node wired from one node's Then (and with nothing after it) can be merged into that node's jump.");
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("MergeIntoJump", "Merge into Jump"));
	Graph->Modify();
	Modify();
	Source->Modify();
	const FString Label = Text.TrimStartAndEnd();
	BreakAllNodeLinks();
	DestroyNode();
	Source->ThenGoto = Label;
	Graph->NotifyNodeChanged(Source);
	return true;
}

UBangoEdGraphNode* UBangoEdGraphNode::SplitThenJump(FString& OutError)
{
	using namespace BangoEdGraphNodePrivate;
	UEdGraph* Graph = GetGraph();
	const FString Label = ThenGoto.TrimStartAndEnd();
	if (!Graph || Label.IsEmpty())
	{
		OutError = TEXT("This node's Then has no jump.");
		return nullptr;
	}
	const FScopedTransaction Transaction(LOCTEXT("SplitThenJump", "Split into Go To Node"));
	Graph->Modify();
	Modify();
	ThenGoto.Reset();
	// Right of the node (its width isn't known here: far enough for most), level with it.
	const FVector2f Position((float)NodePosX + 18.0f * BangoGraphGridSize, (float)NodePosY);
	UBangoEdGraphNode* Node = MakeNodeLike(*this, Graph, EBangoGraphNodeKind::Goto, Label, Position);
	Node->UpdateLayout();
	Node->AllocateDefaultPins();
	if (IsDisabledNode())
	{
		Node->SetEnabledState(ENodeEnabledState::Disabled, /*bUserAction*/ false);
	}
	Graph->AddNode(Node, /*bUserAction*/ true, /*bSelectNewNode*/ false);
	if (UEdGraphPin* Next = GetNextPin(); Next && Node->GetInputPin())
	{
		Next->MakeLinkTo(Node->GetInputPin());
	}
	Graph->NotifyNodeChanged(this);
	return Node;
}

UBangoEdGraphNode* UBangoEdGraphNode::SplitLabelBadge(FString& OutError)
{
	using namespace BangoEdGraphNodePrivate;
	UEdGraph* Graph = GetGraph();
	const FString Label = InLabel.TrimStartAndEnd();
	UEdGraphPin* Input = GetInputPin();
	if (!Graph || Label.IsEmpty() || !Input)
	{
		OutError = TEXT("This node has no label badge.");
		return nullptr;
	}
	const FScopedTransaction Transaction(LOCTEXT("SplitLabelBadge", "Split into Label Node"));
	Graph->Modify();
	Modify();
	InLabel.Reset();
	// Left of the node, level with it.
	UBangoEdGraphNode* Node = MakeNodeLike(*this, Graph, EBangoGraphNodeKind::Label, Label, FVector2f((float)NodePosX - 12.0f * BangoGraphGridSize, (float)NodePosY));
	Node->UpdateLayout();
	Node->AllocateDefaultPins();
	Graph->AddNode(Node, /*bUserAction*/ true, /*bSelectNewNode*/ false);
	// The wires into this node go into the Label node, and the Label node into this one.
	const TArray<UEdGraphPin*> Incoming = Input->LinkedTo;
	for (UEdGraphPin* From : Incoming)
	{
		if (From && From->GetOwningNodeUnchecked())
		{
			From->GetOwningNodeUnchecked()->Modify();
		}
	}
	Input->BreakAllPinLinks(/*bNotifyNodes*/ true);
	for (UEdGraphPin* From : Incoming)
	{
		if (From && Node->GetInputPin())
		{
			From->MakeLinkTo(Node->GetInputPin());
		}
	}
	if (UEdGraphPin* LabelNext = Node->GetNextPin())
	{
		LabelNext->MakeLinkTo(Input);
	}
	UpdateLayout();
	Graph->NotifyNodeChanged(this);
	return Node;
}

UBangoEdGraphNode* UBangoEdGraphNode::GetLabelCollapseTarget() const
{
	const UEdGraphPin* Next = GetKind() == EBangoGraphNodeKind::Label && !IsDisabledNode() && !Text.TrimStartAndEnd().IsEmpty() ? GetNextPin() : nullptr;
	if (!Next || Next->LinkedTo.Num() != 1 || !Next->LinkedTo[0])
	{
		return nullptr;
	}
	const UEdGraphPin* Into = Next->LinkedTo[0];
	UBangoEdGraphNode* Target = Cast<UBangoEdGraphNode>(Into->GetOwningNodeUnchecked());
	if (!Target || Into != Target->GetInputPin() || Into->LinkedTo.Num() != 1 || !Target->CanHaveLabelBadge() || !Target->InLabel.TrimStartAndEnd().IsEmpty())
	{
		return nullptr;
	}
	return Target;
}

bool UBangoEdGraphNode::CollapseLabel(FString& OutError)
{
	UBangoEdGraphNode* Target = GetLabelCollapseTarget();
	UEdGraph* Graph = GetGraph();
	UEdGraphPin* Input = GetInputPin();
	UEdGraphPin* TargetInput = Target ? Target->GetInputPin() : nullptr;
	if (!Target || !Graph || !TargetInput)
	{
		OutError = TEXT("Only a Label node wired into one node (one that has no label of its own and no other wire into it) can collapse onto it.");
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("CollapseLabel", "Collapse Label"));
	Graph->Modify();
	Modify();
	Target->Modify();
	const FString Label = Text.TrimStartAndEnd();
	// The wires into the Label node go into the node it collapses onto.
	const TArray<UEdGraphPin*> Incoming = Input ? Input->LinkedTo : TArray<UEdGraphPin*>();
	for (UEdGraphPin* From : Incoming)
	{
		if (From && From->GetOwningNodeUnchecked())
		{
			From->GetOwningNodeUnchecked()->Modify();
		}
	}
	BreakAllNodeLinks();
	for (UEdGraphPin* From : Incoming)
	{
		if (From)
		{
			From->MakeLinkTo(TargetInput);
		}
	}
	Target->InLabel = Label;
	DestroyNode();
	Target->UpdateLayout();
	Graph->NotifyNodeChanged(Target);
	return true;
}

void UBangoEdGraphNode::PinConnectionListChanged(UEdGraphPin* Pin)
{
	Super::PinConnectionListChanged(Pin);
	if (Pin && Pin == GetNextPin() && Pin->LinkedTo.Num() > 0 && !ThenGoto.IsEmpty())
	{
		// Wired: what follows runs instead of the jump (and an automatic badge nothing else jumps to goes with it).
		const FString Old = ThenGoto.TrimStartAndEnd();
		Modify();
		ThenGoto.Reset();
		RemoveUnusedAutoBadge(GetGraph(), Old);
	}
}

bool UBangoEdGraphNode::SetEntryFlag(int32 Entry, uint8 Flag, bool bOn, FString& OutError)
{
	SyncEntryData();
	if (!IsEntries() || !EntryFlags.IsValidIndex(Entry))
	{
		OutError = TEXT("The node has no such entry.");
		return false;
	}
	TArray<uint8> Flags = EntryFlags;
	uint8& Bits = Flags[Entry];
	Bits = bOn ? (Bits | Flag) : (Bits & ~Flag);
	// Fallback and tailOnly are opposites: turning one on turns the other off.
	if (bOn && Flag == Bango::GraphEntryFallback)
	{
		Bits &= ~Bango::GraphEntryTailOnly;
	}
	else if (bOn && Flag == Bango::GraphEntryTailOnly)
	{
		Bits &= ~Bango::GraphEntryFallback;
	}
	// Turning it on turns off the command's own flags that exclude it (a prompt's showOnce, for once).
	const FString FlagName = Flag == Bango::GraphEntryOnce ? TEXT("once") : Flag == Bango::GraphEntryFallback ? TEXT("fallback")
		: Flag == Bango::GraphEntryTailOnly ? TEXT("tailOnly") : FString();
	FString Custom = EntryCustomFlags[Entry];
	if (bOn && !FlagName.IsEmpty())
	{
		for (const FBangoEntryFlagInfo& Info : GetEntryFlagInfos())
		{
			if (Info.Excludes.Contains(FlagName))
			{
				Custom = BangoEdGraphNodePrivate::WithCustomFlag(Custom, Info.Name, false, GetEntryFlagInfos());
			}
		}
	}
	if (Flags[Entry] == EntryFlags[Entry] && Custom == EntryCustomFlags[Entry])
	{
		return true;
	}
	// A fallback or tailOnly out of its place is the compiler's to report (v0.245).
	const FScopedTransaction Transaction(LOCTEXT("SetEntryFlag", "Set Entry Flag"));
	Modify();
	EntryFlags = MoveTemp(Flags);
	EntryCustomFlags[Entry] = Custom;
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
	return true;
}

const TArray<FBangoEntryFlagInfo>& UBangoEdGraphNode::GetEntryFlagInfos() const
{
	static const TArray<FBangoEntryFlagInfo> None;
	const FBangoCommandSignature* Signature = GetKind() == EBangoGraphNodeKind::BlockCall && LayoutContext.IsValid() && LayoutContext->Commands
		? LayoutContext->Commands->FindCommand(Layout.CallName) : nullptr;
	return Signature ? Signature->EntryFlags : None;
}

bool UBangoEdGraphNode::HasEntryCustomFlag(int32 Entry, const FString& Name) const
{
	TArray<FString> Names;
	if (EntryCustomFlags.IsValidIndex(Entry))
	{
		EntryCustomFlags[Entry].ParseIntoArray(Names, TEXT(" "));
	}
	return Names.Contains(Name);
}

bool UBangoEdGraphNode::SetEntryCustomFlag(int32 Entry, const FString& Name, bool bOn, FString& OutError)
{
	SyncEntryData();
	if (!IsEntries() || !EntryFlags.IsValidIndex(Entry))
	{
		OutError = TEXT("The node has no such entry.");
		return false;
	}
	const TArray<FBangoEntryFlagInfo>& Infos = GetEntryFlagInfos();
	const FBangoEntryFlagInfo* Info = Infos.FindByPredicate([&Name](const FBangoEntryFlagInfo& Each) { return Each.Name == Name; });
	if (!Info && !bOn && HasEntryCustomFlag(Entry, Name))
	{
		// A flag the command doesn't declare (a compile error), set anyway: it can be taken off.
		const FScopedTransaction Transaction(LOCTEXT("ClearEntryCustomFlag", "Clear Entry Flag"));
		Modify();
		EntryCustomFlags[Entry] = BangoEdGraphNodePrivate::WithCustomFlag(EntryCustomFlags[Entry], Name, false, Infos);
		UpdateLayout();
		if (UEdGraph* Graph = GetGraph())
		{
			Graph->NotifyNodeChanged(this);
		}
		return true;
	}
	if (!Info)
	{
		OutError = FString::Printf(TEXT("'%s' isn't a flag of this command's entries."), *Name);
		return false;
	}
	FString Custom = BangoEdGraphNodePrivate::WithCustomFlag(EntryCustomFlags[Entry], Name, bOn, Infos);
	uint8 Bits = EntryFlags[Entry];
	if (bOn)
	{
		// It turns off the flags it excludes, and those that exclude it, whichever kind.
		for (const FBangoEntryFlagInfo& Other : Infos)
		{
			if (Other.Name != Name && (Info->Excludes.Contains(Other.Name) || Other.Excludes.Contains(Name)))
			{
				Custom = BangoEdGraphNodePrivate::WithCustomFlag(Custom, Other.Name, false, Infos);
			}
		}
		Bits &= Info->Excludes.Contains(TEXT("once")) ? ~Bango::GraphEntryOnce : 0xFF;
		Bits &= Info->Excludes.Contains(TEXT("fallback")) ? ~Bango::GraphEntryFallback : 0xFF;
		Bits &= Info->Excludes.Contains(TEXT("tailOnly")) ? ~Bango::GraphEntryTailOnly : 0xFF;
	}
	if (Custom == EntryCustomFlags[Entry] && Bits == EntryFlags[Entry])
	{
		return true;
	}
	const FScopedTransaction Transaction(LOCTEXT("SetEntryCustomFlag", "Set Entry Flag"));
	Modify();
	EntryCustomFlags[Entry] = Custom;
	EntryFlags[Entry] = Bits;
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
	return true;
}

bool UBangoEdGraphNode::TakesEntries() const
{
	const FBangoCommandSignature* Signature = GetKind() == EBangoGraphNodeKind::BlockCall && LayoutContext.IsValid() && LayoutContext->Commands
		? LayoutContext->Commands->FindCommand(Layout.CallName) : nullptr;
	return Signature && Signature->bEntries;
}

bool UBangoEdGraphNode::TakesOptionalEntries() const
{
	const FBangoCommandSignature* Signature = GetKind() == EBangoGraphNodeKind::BlockCall && LayoutContext.IsValid() && LayoutContext->Commands
		? LayoutContext->Commands->FindCommand(Layout.CallName) : nullptr;
	return Signature && Signature->bEntries && Signature->bEntriesOptional;
}

void UBangoEdGraphNode::MoveEntry(int32 Entry, int32 Delta)
{
	const int32 Other = Entry + Delta;
	if (!IsEntries() || !CaseValues.IsValidIndex(Entry) || !CaseValues.IsValidIndex(Other) || Entry == Other || IsDefaultEntry(Entry) || IsDefaultEntry(Other))
	{
		return; // the default stays last
	}
	const FScopedTransaction Transaction(Delta < 0 ? LOCTEXT("MoveEntryUp", "Move Entry Up") : LOCTEXT("MoveEntryDown", "Move Entry Down"));
	Modify();
	SwapEntryRows(Entry, Other);
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}

void UBangoEdGraphNode::SwapEntryRows(int32 Entry, int32 Other)
{
	UEdGraphPin* PinA = FindPin(GetBranchPinName(Entry), EGPD_Output);
	UEdGraphPin* PinB = FindPin(GetBranchPinName(Other), EGPD_Output);
	if (!PinA || !PinB)
	{
		return;
	}
	// The two rows swap, wires and all.
	TArray<UEdGraphPin*> LinksA = PinA->LinkedTo;
	TArray<UEdGraphPin*> LinksB = PinB->LinkedTo;
	for (UEdGraphPin* Linked : LinksA)
	{
		if (Linked && Linked->GetOwningNode())
		{
			Linked->GetOwningNode()->Modify();
		}
	}
	for (UEdGraphPin* Linked : LinksB)
	{
		if (Linked && Linked->GetOwningNode())
		{
			Linked->GetOwningNode()->Modify();
		}
	}
	PinA->BreakAllPinLinks();
	PinB->BreakAllPinLinks();
	for (UEdGraphPin* Linked : LinksB)
	{
		PinA->MakeLinkTo(Linked);
	}
	for (UEdGraphPin* Linked : LinksA)
	{
		PinB->MakeLinkTo(Linked);
	}
	CaseValues.Swap(Entry, Other);
	EntryDisabled.SetNum(CaseValues.Num());
	EntryDisabled.Swap(Entry, Other);
	EntryRows.SetNum(CaseValues.Num());
	EntryRows.Swap(Entry, Other);
	// The entries' IDs, jumps and flags go with them; the slot numbers stay with the places, so their order stays right.
	SyncEntryData();
	EntryIds.Swap(Entry, Other);
	EntryGotos.Swap(Entry, Other);
	EntryFlags.Swap(Entry, Other);
	EntryCustomFlags.Swap(Entry, Other);
}

void UBangoEdGraphNode::SetEntryDisabled(int32 Entry, bool bDisabled)
{
	if (!IsEntries() || !CaseValues.IsValidIndex(Entry))
	{
		return;
	}
	EntryDisabled.SetNum(CaseValues.Num());
	if (EntryDisabled[Entry] == bDisabled)
	{
		return;
	}
	const FScopedTransaction Transaction(bDisabled ? LOCTEXT("DisableEntry", "Disable Entry") : LOCTEXT("EnableEntry", "Enable Entry"));
	const BangoEdGraphNodePrivate::FDefaultRuleScope RuleScope(this);
	Modify();
	EntryDisabled[Entry] = bDisabled;
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}

void UBangoEdGraphNode::UseEntries()
{
	if (GetKind() != EBangoGraphNodeKind::BlockCall || bEntries || !TakesOptionalEntries())
	{
		return;
	}
	// Body and the first entry's output are the same pin (Branch0), so its wire stays: what was in the block is the entry's.
	const FScopedTransaction Transaction(LOCTEXT("UseEntries", "Use Entries"));
	const BangoEdGraphNodePrivate::FDefaultRuleScope RuleScope(this);
	Modify();
	bEntries = true;
	bEntryDefault = false;
	CaseValues = { FString() };
	EntryDisabled = { false };
	EntrySlots.Reset();
	EntryIds.Reset();
	SyncEntryData();
	EntryRows.SetNum(1); // its nodes stay nodes, wired from the entry's output
	EntryRows[0] = FBangoEdEntryRow();
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}

void UBangoEdGraphNode::UsePlainBlock()
{
	if (!CanUsePlainBlock())
	{
		return;
	}
	const FScopedTransaction Transaction(LOCTEXT("UsePlainBlock", "Use a Plain Block"));
	Modify();
	bEntries = false;
	bEntryDefault = false;
	CaseValues.Reset();
	EntryDisabled.Reset();
	EntryRows.Reset();
	SyncEntryData();
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}

void UBangoEdGraphNode::AddSequenceOutput()
{
	if (!IsSequence())
	{
		return;
	}
	const FScopedTransaction Transaction(LOCTEXT("AddSequenceOutput", "Add Sequence Output"));
	Modify();
	const int32 Branch = GetBranchCount();
	SequenceOutputs = Branch + 1;
	// After the other outputs (CreatePin adds it last).
	CreatePin(EGPD_Output, UBangoEdGraphSchema::PC_BangoExec, GetBranchPinName(Branch));
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}

void UBangoEdGraphNode::RemoveSequenceOutput(int32 Branch)
{
	const int32 Count = GetBranchCount();
	if (!CanRemoveSequenceOutput() || Branch < 0 || Branch >= Count)
	{
		return;
	}
	const FScopedTransaction Transaction(LOCTEXT("RemoveSequenceOutput", "Remove Sequence Output"));
	Modify();
	// Each output's wire, without the removed one's: the later outputs move up one, wires and all.
	TArray<TArray<UEdGraphPin*>> Links;
	for (int32 i = 0; i < Count; ++i)
	{
		UEdGraphPin* Pin = GetBranchPin(i);
		TArray<UEdGraphPin*> Linked = Pin ? Pin->LinkedTo : TArray<UEdGraphPin*>();
		for (UEdGraphPin* Other : Linked)
		{
			if (Other && Other->GetOwningNode())
			{
				Other->GetOwningNode()->Modify();
			}
		}
		if (Pin)
		{
			Pin->BreakAllPinLinks();
		}
		Links.Add(Linked);
	}
	Links.RemoveAt(Branch);
	if (UEdGraphPin* Last = GetBranchPin(Count - 1))
	{
		RemovePin(Last);
	}
	SequenceOutputs = Count - 1;
	for (int32 i = 0; i < Links.Num(); ++i)
	{
		if (UEdGraphPin* Pin = GetBranchPin(i))
		{
			for (UEdGraphPin* Other : Links[i])
			{
				Pin->MakeLinkTo(Other);
			}
		}
	}
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}

void UBangoEdGraphNode::AllocateDefaultPins()
{
	// An entry and a section's header (=== name ===) start chains: nothing runs into them.
	if (!IsEntry() && GetKind() != EBangoGraphNodeKind::Section)
	{
		CreatePin(EGPD_Input, UBangoEdGraphSchema::PC_BangoExec, InPinName);
	}
	// Then is the first output, beside the input (as Blueprint's exec pins are); the node's other outputs follow it,
	// in their order. (A reroute's two pins are In and Then: ShouldDrawNodeAsControlPointOnly.)
	CreatePin(EGPD_Output, UBangoEdGraphSchema::PC_BangoExec, NextPinName);
	// The outputs of statements drawn in rows come next, so the node has their pins ready when it draws the rows.
	for (int32 Entry = 0; IsEntries() && Entry < EntryRows.Num(); ++Entry)
	{
		for (const FBangoEdStatement& Statement : EntryRows[Entry].bInRow ? EntryRows[Entry].Statements : TArray<FBangoEdStatement>())
		{
			if (Statement.HasBlock())
			{
				CreatePin(EGPD_Output, UBangoEdGraphSchema::PC_BangoExec, GetStatementPinName(Statement.PinKey));
			}
		}
	}
	for (int32 Branch = 0; Branch < GetBranchCount(); ++Branch)
	{
		const bool bDefault = IsSwitch() && Branch == CaseValues.Num();
		CreatePin(EGPD_Output, UBangoEdGraphSchema::PC_BangoExec, bDefault ? DefaultPinName : GetBranchPinName(Branch));
	}
}

void UBangoEdGraphNode::UpdateLayout()
{
	FBangoGraphNode Source;
	Source.Kind = GetKind();
	Source.Text = Text;
	Source.NodeID = IsEntry() ? 0 : NodeID; // the layout context's variable types are kept by NodeID
	Source.bEntryCommand = bEntryCommand;
	Layout = LayoutContext.IsValid() ? Bango::GetNodeLayout(Source, bInFunctionGraph, *LayoutContext, bShowExpression) : Bango::GetNodeLayout(Source, bInFunctionGraph, FBangoNodeLayoutContext(), bShowExpression);
	ErrorField = INDEX_NONE;
	ErrorCase = INDEX_NONE;
	FieldWarnings.Reset();
	for (int32 RowIndex = 0; RowIndex < EntryRows.Num(); ++RowIndex)
	{
		for (FBangoEdStatement& Statement : EntryRows[RowIndex].Statements)
		{
			FBangoGraphNode StatementSource;
			StatementSource.Kind = Statement.GetKind();
			StatementSource.Text = Statement.Text;
			StatementSource.NodeID = Statement.NodeID;
			// An entry's command: its ID is on the entry line, not in its text (unless it's keyed by its text: no ID).
			StatementSource.bEntryCommand = !IsKeyedEntry(RowIndex);
			Statement.Layout = Bango::GetNodeLayout(StatementSource, bInFunctionGraph, LayoutContext.IsValid() ? *LayoutContext : FBangoNodeLayoutContext(), false);
			Statement.ErrorMessage = Statement.Layout.Error;
		}
	}
	bHasCompilerMessage = !Layout.Error.IsEmpty();
	ErrorType = EMessageSeverity::Error;
	ErrorMsg = Layout.Error;
}

bool UBangoEdGraphNode::SetLocNamespace(const FString& Typed)
{
	const FString NewNamespace = Typed.TrimStartAndEnd();
	const bool bHas = !NewNamespace.IsEmpty();
	if (bHas == bHasLocNamespace && NewNamespace.Equals(LocNamespace, ESearchCase::CaseSensitive))
	{
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("EditLocNamespace", "Edit Localization Namespace"));
	Modify();
	bHasLocNamespace = bHas;
	LocNamespace = NewNamespace;
	return true;
}

bool UBangoEdGraphNode::SetFieldValue(int32 FieldIndex, const FString& Value, FString& OutError)
{
	FBangoGraphNode Edited;
	Edited.Kind = GetKind();
	Edited.Text = Text;
	Edited.NodeID = IsEntry() ? 0 : NodeID;
	Edited.bEntryCommand = bEntryCommand;
	const FBangoNodeLayoutContext NoContext;
	if (!Bango::SetNodeField(Edited, bInFunctionGraph, LayoutContext.IsValid() ? *LayoutContext : NoContext, FieldIndex, Value, OutError, bShowExpression))
	{
		return false;
	}
	if (Edited.Text.Equals(Text, ESearchCase::CaseSensitive) && Edited.Kind == GetKind())
	{
		return true;
	}

	const FScopedTransaction Transaction(LOCTEXT("EditField", "Edit Bango Node"));
	Modify();
	Text = Edited.Text;
	KindValue = (uint8)Edited.Kind;
	FillUniqueIds(/*bReplaceAll*/ false); // `Once()` typed in gets a UID
	// Only this node's widget needs rebuilding, and it does that itself after an edit (SBangoGraphNode::RefreshSoon).
	// Other nodes whose look depends on this one (a Set node showing a variable's type) are updated by the editor
	// when it sees what they can see has changed.
	UpdateLayout();
	return true;
}

bool UBangoEdGraphNode::SetNodeText(const FString& NewText, FString& OutError)
{
	const EBangoGraphNodeKind Kind = GetKind();
	if (Kind != EBangoGraphNodeKind::Call && Kind != EBangoGraphNodeKind::BlockCall)
	{
		OutError = TEXT("Only a command's node can have its whole text replaced.");
		return false;
	}
	FString Edited = NewText.TrimStartAndEnd();
	if (Edited.EndsWith(TEXT(";")))
	{
		Edited = Edited.Left(Edited.Len() - 1).TrimEnd();
	}
	if (Edited.EndsWith(TEXT("}")))
	{
		OutError = TEXT("Write the call without its block: the block is the nodes wired from its pin.");
		return false;
	}
	if (!Bango::ValidateNodeText(Kind, bInFunctionGraph, Edited, OutError))
	{
		return false;
	}
	// Still one call: not a declaration or an assignment, whose nodes are of other kinds.
	EBangoGraphNodeKind StatementKind = EBangoGraphNodeKind::Call;
	if (!Bango::GetStatementKind(Edited, StatementKind) || StatementKind != EBangoGraphNodeKind::Call)
	{
		OutError = TEXT("That would make it a different kind of node: it must still be one call of a command.");
		return false;
	}
	FBangoGraphNode Old;
	Old.Kind = Kind;
	Old.Text = Text;
	FBangoGraphNode New;
	New.Kind = Kind;
	New.Text = Edited;
	const FString OldName = Bango::GetNodeCommandName(Old);
	const FString NewName = Bango::GetNodeCommandName(New);
	// The same kind of command (with a block or without), so the node keeps its pins and their wires.
	if (const FBangoCommandSignature* Signature = LayoutContext.IsValid() && LayoutContext->Commands ? LayoutContext->Commands->FindCommand(NewName) : nullptr)
	{
		if (Signature->bBlock != (Kind == EBangoGraphNodeKind::BlockCall))
		{
			OutError = Signature->bBlock
				? FString::Printf(TEXT("%s takes a block, so it would be a different kind of node: add it from the node menu instead."), *NewName)
				: FString::Printf(TEXT("%s doesn't take a block, so it would be a different kind of node (the nodes wired from Body would be lost): add it from the node menu instead."), *NewName);
			return false;
		}
	}
	if (!NewName.Equals(OldName, ESearchCase::CaseSensitive))
	{
		for (int32 Entry = 0; Entry < EntryRows.Num(); ++Entry)
		{
			if (IsEntryInRow(Entry))
			{
				OutError = FString::Printf(TEXT("The entries of this %s are drawn in their rows, holding what a %s holds: its command can't be changed."), *OldName, *OldName);
				return false;
			}
		}
	}
	if (Edited.Equals(Text, ESearchCase::CaseSensitive))
	{
		return true;
	}

	const FScopedTransaction Transaction(LOCTEXT("SetNodeText", "Edit Bango Node"));
	Modify();
	Text = Edited;
	FillUniqueIds(/*bReplaceAll*/ false); // `Once()` typed in gets a UID
	// As SetFieldValue: this node's widget rebuilds itself after an edit (SBangoGraphNode::RefreshSoon), picking up
	// the new command's decorator.
	UpdateLayout();
	return true;
}

void UBangoEdGraphNode::SetCompileError(const FString& Message, int32 FieldIndex, int32 CaseIndex)
{
	bHasCompilerMessage = true;
	ErrorType = EMessageSeverity::Error;
	ErrorMsg = Message;
	ErrorField = FieldIndex;
	ErrorCase = CaseIndex;
}

int32 UBangoEdGraphNode::UpdateCompileWarnings()
{
	Bango::GetNodeWarnings(Layout, FieldWarnings);
	// A default kept by its command that can't run, or that's missing (a script typed so, or a default kept because it held something).
	FString DefaultReason;
	const bool bDefaultWarning = GetDefaultProblem(DefaultReason) != EBangoDefaultProblem::None;
	if ((FieldWarnings.Num() > 0 || bDefaultWarning) && !bHasCompilerMessage)
	{
		TArray<FString> Messages;
		for (const Bango::FBangoFieldWarning& Warning : FieldWarnings)
		{
			Messages.Add(Warning.Message);
		}
		if (bDefaultWarning)
		{
			Messages.Add(DefaultReason);
		}
		bHasCompilerMessage = true;
		ErrorType = EMessageSeverity::Warning;
		ErrorMsg = FString::Join(Messages, TEXT("\n"));
	}
	return FieldWarnings.Num() + (bDefaultWarning ? 1 : 0);
}

bool UBangoEdGraphNode::CanCreateUnderSpecifiedSchema(const UEdGraphSchema* Schema) const
{
	return Schema && Schema->IsA<UBangoEdGraphSchema>();
}

bool UBangoEdGraphNode::CanPasteHere(const UEdGraph* TargetGraph) const
{
	return !IsEntry() && TargetGraph && CanCreateUnderSpecifiedSchema(TargetGraph->GetSchema());
}

void UBangoEdGraphNode::PostEditUndo()
{
	Super::PostEditUndo();
	UpdateLayout(); // Text may have changed back
}

void UBangoEdGraphNode::GetNodeContextMenuActions(UToolMenu* Menu, UGraphNodeContextMenuContext* Context) const
{
	Super::GetNodeContextMenuActions(Menu, Context);
	if (!Menu || !Context)
	{
		return;
	}
	// Then jumps (`-> label`): set one from the Then pin; remove or split one; merge a Go To node into its node's jump.
	{
		UBangoEdGraphNode* MutableThis = const_cast<UBangoEdGraphNode*>(this);
		const TWeakObjectPtr<UBangoEdGraphNode> Weak(MutableThis);
		const bool bOnThen = Context->Pin && Context->Pin == GetNextPin();
		const bool bHasJump = !ThenGoto.TrimStartAndEnd().IsEmpty();
		const bool bMergeable = GetMergeableJumpSource() != nullptr;
		const bool bHasBadge = !InLabel.TrimStartAndEnd().IsEmpty() && CanHaveLabelBadge();
		const bool bCollapsible = GetLabelCollapseTarget() != nullptr;
		if ((bOnThen && CanHaveThenJump()) || bHasJump || bMergeable || bHasBadge || bCollapsible)
		{
			FToolMenuSection& Section = Menu->AddSection(TEXT("BangoThenJump"), LOCTEXT("ThenJumpSection", "Jump"));
			if (bOnThen && CanHaveThenJump())
			{
				Section.AddSubMenu(TEXT("JumpToLabel"), LOCTEXT("JumpToLabelItem", "Jump to Label..."),
					LOCTEXT("JumpToLabelTooltip", "After this node, go to a label (written '-> label' at the end of its line). Its Then wire, if any, comes off: nothing after a jump runs."),
					FNewToolMenuDelegate::CreateLambda([Weak](UToolMenu* SubMenu)
					{
						UBangoEdGraphNode* Node = Weak.Get();
						const UEdGraph* Graph = Node ? Node->GetGraph() : nullptr;
						if (!SubMenu || !Graph)
						{
							return;
						}
						FToolMenuSection& Labels = SubMenu->AddSection(TEXT("BangoLabels"), LOCTEXT("LabelsSection", "Labels"));
						TArray<FString> Names;
						for (const UEdGraphNode* Each : Graph->Nodes)
						{
							const UBangoEdGraphNode* Label = Cast<UBangoEdGraphNode>(Each);
							const FString Name = Label ? Label->GetLabelName() : FString();
							if (!Name.IsEmpty() && !Names.ContainsByPredicate([&Name](const FString& Each) { return Each.Equals(Name, ESearchCase::CaseSensitive); }))
							{
								Names.Add(Name);
							}
						}
						Names.Sort();
						for (const FString& Name : Names)
						{
							Labels.AddMenuEntry(FName(*(TEXT("JumpTo_") + Name)), FText::FromString(Name), FText::Format(LOCTEXT("JumpToNamedTooltip", "-> {0}"), FText::FromString(Name)), FSlateIcon(),
								FUIAction(FExecuteAction::CreateLambda([Weak, Name]()
								{
									FString Error;
									if (UBangoEdGraphNode* Target = Weak.Get())
									{
										Target->SetThenGoto(Name, Error);
									}
								})));
						}
						const TSharedRef<SWidget> NameBox = SNew(SBox)
							.MinDesiredWidth(160.0f)
							[
								SNew(SEditableTextBox)
								.Text(FText::FromString(Node->ThenGoto))
								.HintText(LOCTEXT("JumpToLabelHint", "label name"))
								.SelectAllTextWhenFocused(true)
								.OnTextCommitted_Lambda([Weak](const FText& Typed, ETextCommit::Type Commit)
								{
									UBangoEdGraphNode* Target = Weak.Get();
									FString Error;
									if (Commit == ETextCommit::OnEnter && Target && Target->SetThenGoto(Typed.ToString(), Error) && FSlateApplication::IsInitialized())
									{
										FSlateApplication::Get().DismissAllMenus();
									}
								})
							];
						Labels.AddEntry(FToolMenuEntry::InitWidget(TEXT("JumpToTyped"), NameBox, LOCTEXT("JumpToTypedLabel", "Name")));
					}));
			}
			if (bHasJump)
			{
				Section.AddMenuEntry(TEXT("RemoveThenJump"), LOCTEXT("RemoveThenJumpItem", "Remove Jump"),
					LOCTEXT("RemoveThenJumpTooltip", "Takes this node's '-> label' off: its Then is free to wire again."), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([Weak]()
					{
						FString Error;
						if (UBangoEdGraphNode* Target = Weak.Get())
						{
							Target->SetThenGoto(FString(), Error);
						}
					})));
				Section.AddMenuEntry(TEXT("SplitThenJump"), LOCTEXT("SplitThenJumpItem", "Split into Go To Node"),
					LOCTEXT("SplitThenJumpTooltip", "Turns this node's '-> label' into a Go To node wired after it (written 'goto label;' on a line of its own)."), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([Weak]()
					{
						FString Error;
						if (UBangoEdGraphNode* Target = Weak.Get())
						{
							Target->SplitThenJump(Error);
						}
					})));
			}
			if (bCollapsible)
			{
				Section.AddMenuEntry(TEXT("CollapseLabel"), LOCTEXT("CollapseLabelItem", "Collapse Label"),
					LOCTEXT("CollapseLabelTooltip", "Removes this Label node and puts its label on the input of the node it's wired into, as a badge (still written 'label name;' before that node's line)."), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([Weak]()
					{
						FString Error;
						if (UBangoEdGraphNode* Target = Weak.Get())
						{
							Target->CollapseLabel(Error);
						}
					})));
			}
			if (!InLabel.TrimStartAndEnd().IsEmpty() && CanHaveLabelBadge())
			{
				Section.AddMenuEntry(TEXT("SplitLabelBadge"), LOCTEXT("SplitLabelBadgeItem", "Split into Label Node"),
					LOCTEXT("SplitLabelBadgeTooltip", "Turns the label on this node's input into a Label node wired into it (written 'label name;' with its own node)."), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([Weak]()
					{
						FString Error;
						if (UBangoEdGraphNode* Target = Weak.Get())
						{
							Target->SplitLabelBadge(Error);
						}
					})));
			}
			if (bMergeable)
			{
				Section.AddMenuEntry(TEXT("MergeIntoJump"), LOCTEXT("MergeIntoJumpItem", "Merge into Jump"),
					LOCTEXT("MergeIntoJumpTooltip", "Removes this Go To node and puts its jump on the Then of the node before it (written '-> label' at the end of that node's line)."), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([Weak]()
					{
						FString Error;
						if (UBangoEdGraphNode* Target = Weak.Get())
						{
							Target->MergeIntoJump(Error);
						}
					})));
			}
		}
	}
	if (IsSequence())
	{
		// A sequence's outputs: add one at the end; right-clicking an output removes it.
		UBangoEdGraphNode* MutableThis = const_cast<UBangoEdGraphNode*>(this);
		FToolMenuSection& Section = Menu->AddSection(TEXT("BangoSequence"), LOCTEXT("SequenceSection", "Sequence"));
		Section.AddMenuEntry(TEXT("AddSequenceOutput"), LOCTEXT("AddOutput", "Add Output"),
			LOCTEXT("AddOutputTooltip", "Adds a scope after the others: another block, run after them and before Then."), FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([MutableThis]() { MutableThis->AddSequenceOutput(); })));
		int32 Branch = INDEX_NONE;
		for (int32 i = 0; Context->Pin && i < GetBranchCount(); ++i)
		{
			if (Context->Pin->PinName == GetBranchPinName(i))
			{
				Branch = i;
			}
		}
		if (Branch != INDEX_NONE)
		{
			Section.AddMenuEntry(TEXT("RemoveSequenceOutput"), FText::Format(LOCTEXT("RemoveOutput", "Remove Scope {0}"), FText::AsNumber(Branch)),
				LOCTEXT("RemoveOutputTooltip", "Removes this scope and its wire (the nodes on it stay, unwired). The scopes after it move up."), FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([MutableThis, Branch]() { MutableThis->RemoveSequenceOutput(Branch); }),
					FCanExecuteAction::CreateLambda([MutableThis]() { return MutableThis->CanRemoveSequenceOutput(); })));
		}
	}
	if (IsSwitch())
	{
		// A switch's cases: add one before Default; right-clicking a case's output removes it.
		UBangoEdGraphNode* MutableThis = const_cast<UBangoEdGraphNode*>(this);
		FToolMenuSection& Section = Menu->AddSection(TEXT("BangoSwitch"), LOCTEXT("SwitchSection", "Switch"));
		Section.AddMenuEntry(TEXT("AddSwitchCase"), LOCTEXT("AddCase", "Add Case"),
			LOCTEXT("AddCaseTooltip", "Adds a case after the others, before Default. Type its value (or values, separated by commas) in its box."), FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([MutableThis]() { MutableThis->AddSwitchCase(); })));
		const int32 Case = GetCaseOfPin(Context->Pin);
		if (Case != INDEX_NONE)
		{
			const FString Values = CaseValues[Case];
			Section.AddMenuEntry(TEXT("RemoveSwitchCase"), Values.IsEmpty() ? LOCTEXT("RemoveEmptyCase", "Remove Case") : FText::Format(LOCTEXT("RemoveCase", "Remove Case {0}"), FText::FromString(Values)),
				LOCTEXT("RemoveCaseTooltip", "Removes this case and its wire (the nodes on it stay, unwired). The cases after it move up."), FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([MutableThis, Case]() { MutableThis->RemoveSwitchCase(Case); })));
		}
	}
	// What a decorator's row said the menu is for (SetMenuTarget), read once: it's cleared as the menu is made.
	const int32 TargetEntry = MenuTargetEntry;
	const int32 TargetStatement = MenuTargetStatement;
	MenuTargetEntry = INDEX_NONE;
	MenuTargetStatement = INDEX_NONE;
	const TSharedPtr<IBangoNodeDecorator> EntriesDecorator = IsEntries() ? GetNodeDecorator() : nullptr;
	const bool bShowsEntriesMenu = !EntriesDecorator.IsValid() || EntriesDecorator->ShowsEntriesMenu(MakeDecoratorContext());
	const bool bHasTarget = IsEntries() && !Context->Pin && CaseValues.IsValidIndex(TargetEntry)
		&& (TargetStatement == INDEX_NONE || (IsEntryInRow(TargetEntry) && EntryRows[TargetEntry].Statements.IsValidIndex(TargetStatement)));
	if (bHasTarget)
	{
		// A new entry where the pointer was (splitting the entry at a statement), and deleting the line or the entry.
		UBangoEdGraphNode* MutableThis = const_cast<UBangoEdGraphNode*>(this);
		FToolMenuSection& Section = Menu->AddSection(TEXT("BangoEntryTarget"), LOCTEXT("EntryTargetSection", "Entry"));
		const bool bIsDefault = IsDefaultEntry(TargetEntry);
		const bool bOnStatement = TargetStatement != INDEX_NONE;
		Section.AddMenuEntry(TEXT("InsertEntryAbove"), LOCTEXT("InsertEntryAboveItem", "Insert Entry Above"),
			bOnStatement
				? LOCTEXT("InsertEntryAboveSplitTooltip", "Splits this entry here: a new entry, with no condition, just below it, takes this statement and the ones after it.")
				: LOCTEXT("InsertEntryAboveTooltip", "Adds a new, empty entry, with no condition, just above this one."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([MutableThis, TargetEntry, TargetStatement, bOnStatement]()
				{
					FString Error;
					bOnStatement ? MutableThis->SplitEntry(TargetEntry, TargetStatement, Error) : MutableThis->InsertEntryAt(TargetEntry, Error);
				}),
				FCanExecuteAction::CreateLambda([bIsDefault, bOnStatement]() { return !(bIsDefault && bOnStatement); })));
		Section.AddMenuEntry(TEXT("InsertEntryBelow"), LOCTEXT("InsertEntryBelowItem", "Insert Entry Below"),
			bOnStatement
				? LOCTEXT("InsertEntryBelowSplitTooltip", "Splits this entry after this statement: a new entry, with no condition, just below it, takes the statements after this one.")
				: LOCTEXT("InsertEntryBelowTooltip", "Adds a new, empty entry, with no condition, just below this one (after its statements). Nothing goes below the default."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([MutableThis, TargetEntry, TargetStatement, bOnStatement]()
				{
					FString Error;
					bOnStatement ? MutableThis->SplitEntry(TargetEntry, TargetStatement + 1, Error) : MutableThis->InsertEntryAt(TargetEntry + 1, Error);
				}),
				FCanExecuteAction::CreateLambda([bIsDefault]() { return !bIsDefault; })));
		if (bOnStatement)
		{
			Section.AddMenuEntry(TEXT("DeleteLine"), LOCTEXT("DeleteLineItem", "Delete Line"),
				LOCTEXT("DeleteLineTooltip", "Removes this line from its entry, and its block (the nodes wired to it stay, unwired)."), FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([MutableThis, TargetEntry, TargetStatement]()
					{
						FString Error;
						MutableThis->RemoveEntryStatement(TargetEntry, TargetStatement, Error);
					})));
		}
		else
		{
			// A default its command keeps (every enabled entry has a condition) isn't deleted: it'd be put back.
			const bool bKeptDefault = bIsDefault && AddsDefaultItself() && [this]()
			{
				int32 Counted = 0;
				int32 Unconditional = INDEX_NONE;
				BangoEdGraphNodePrivate::CountEnabledEntries(*this, Counted, Unconditional);
				return Counted > 0 && Unconditional == INDEX_NONE;
			}();
			Section.AddMenuEntry(TEXT("DeleteEntry"), bIsDefault ? LOCTEXT("DeleteDefaultItem", "Delete Default") : LOCTEXT("DeleteEntryItem", "Delete Entry"),
				bKeptDefault ? LOCTEXT("DeleteKeptDefaultTooltip", "This command keeps its default while every entry has a condition: give an entry no condition (or disable the others) to take it out.")
					: LOCTEXT("DeleteEntryTooltip", "Removes this entry and its wire (the nodes on it stay, unwired). If it holds lines and isn't the first, you're asked whether to delete them too or move them up into the entry above. The entries after it move up."), FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([MutableThis, TargetEntry]() { MutableThis->DeleteEntryAsking(TargetEntry); }),
					FCanExecuteAction::CreateLambda([bKeptDefault]() { return !bKeptDefault; })));
		}
	}
	// The Entries section: for a node whose entries aren't drawn in rows (those have the Entry items above instead).
	bool bAnyEntryInRow = false;
	for (int32 Entry = 0; Entry < CaseValues.Num(); ++Entry)
	{
		bAnyEntryInRow |= IsEntryInRow(Entry);
	}
	if (GetKind() == EBangoGraphNodeKind::BlockCall && (IsEntries() || TakesOptionalEntries()) && bShowsEntriesMenu && !bAnyEntryInRow)
	{
		// A command's entries: add one at the end; right-clicking an entry's output removes, moves or disables it.
		UBangoEdGraphNode* MutableThis = const_cast<UBangoEdGraphNode*>(this);
		FToolMenuSection& Section = Menu->AddSection(TEXT("BangoEntries"), LOCTEXT("EntriesSection", "Entries"));
		if (IsEntries())
		{
			Section.AddMenuEntry(TEXT("AddEntry"), LOCTEXT("AddEntryItem", "Add Entry"),
				LOCTEXT("AddEntryTooltip", "Adds an entry after the others (above the default, if there's one). Type its condition in its box, or leave it empty for one that always passes."), FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([MutableThis]() { MutableThis->AddSwitchCase(); })));
			if (!bEntryDefault && !AddsDefaultItself())
			{
				Section.AddMenuEntry(TEXT("AddDefaultEntry"), LOCTEXT("AddDefaultEntryItem", "Add Default"),
					LOCTEXT("AddDefaultEntryTooltip", "Adds default: at the end, which passes when none of the other entries does. Not with an entry that has no condition: that one always passes, so the default would never run."), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([MutableThis]() { MutableThis->AddDefaultEntry(); }),
						FCanExecuteAction::CreateLambda([MutableThis]() { return MutableThis->CanAddDefaultEntry(); })));
			}
			// Remove, move or disable one entry (right-clicking its output; or, for an entry drawn in its row, whose
			// output is hidden, from the node's menu).
			const auto AddEntryItems = [this, MutableThis](FToolMenuSection& Into, int32 Entry)
			{
				const bool bEntryDisabled = EntryDisabled.IsValidIndex(Entry) && EntryDisabled[Entry];
				const bool bIsDefault = IsDefaultEntry(Entry);
				Into.AddMenuEntry(TEXT("RemoveEntry"), bIsDefault ? LOCTEXT("RemoveDefaultEntryItem", "Remove Default") : FText::Format(LOCTEXT("RemoveEntryItem", "Remove Entry {0}"), FText::AsNumber(Entry)),
					LOCTEXT("RemoveEntryTooltip", "Removes this entry and its wire (the nodes on it stay, unwired). The entries after it move up."), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([MutableThis, Entry]() { MutableThis->RemoveSwitchCase(Entry); })));
				const int32 Count = CaseValues.Num();
				const int32 Movable = HasDefaultEntry() ? Count - 1 : Count; // the default stays last
				if (!bIsDefault)
				{
					Into.AddMenuEntry(TEXT("MoveEntryUp"), LOCTEXT("MoveEntryUpItem", "Move Entry Up"),
						LOCTEXT("MoveEntryUpTooltip", "Swaps this entry with the one above it, wires and all. The order matters to a command that runs the first that passes, or each in turn."), FSlateIcon(),
						FUIAction(FExecuteAction::CreateLambda([MutableThis, Entry]() { MutableThis->MoveEntry(Entry, -1); }),
							FCanExecuteAction::CreateLambda([Entry]() { return Entry > 0; })));
					Into.AddMenuEntry(TEXT("MoveEntryDown"), LOCTEXT("MoveEntryDownItem", "Move Entry Down"),
						LOCTEXT("MoveEntryDownTooltip", "Swaps this entry with the one below it, wires and all. (The default stays last.)"), FSlateIcon(),
						FUIAction(FExecuteAction::CreateLambda([MutableThis, Entry]() { MutableThis->MoveEntry(Entry, 1); }),
							FCanExecuteAction::CreateLambda([Entry, Movable]() { return Entry + 1 < Movable; })));
				}
				Into.AddMenuEntry(TEXT("ToggleEntryDisabled"), bEntryDisabled ? LOCTEXT("EnableEntryItem", "Enable Entry") : LOCTEXT("DisableEntryItem", "Disable Entry"),
					LOCTEXT("ToggleEntryDisabledTooltip", "A disabled entry is left out: its condition isn't worked out, and the command isn't told of it."), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([MutableThis, Entry, bEntryDisabled]() { MutableThis->SetEntryDisabled(Entry, !bEntryDisabled); })));
			};
			const int32 PinEntry = GetCaseOfPin(Context->Pin);
			if (PinEntry != INDEX_NONE)
			{
				AddEntryItems(Section, PinEntry);
			}
			for (int32 RowEntry = 0; !Context->Pin && RowEntry < CaseValues.Num(); ++RowEntry)
			{
				if (!IsEntryInRow(RowEntry))
				{
					continue;
				}
				Section.AddSubMenu(FName(*FString::Printf(TEXT("Entry%d"), RowEntry)),
					IsDefaultEntry(RowEntry) ? LOCTEXT("DefaultEntrySubMenu", "Default") : FText::Format(LOCTEXT("EntrySubMenu", "Entry {0}"), FText::AsNumber(RowEntry)),
					LOCTEXT("EntrySubMenuTooltip", "Remove, move or disable this entry."),
					FNewToolMenuDelegate::CreateLambda([AddEntryItems, RowEntry](UToolMenu* SubMenu)
					{
						FToolMenuSection& SubSection = SubMenu->AddSection(TEXT("BangoEntry"));
						AddEntryItems(SubSection, RowEntry);
					}));
			}
			if (TakesOptionalEntries())
			{
				Section.AddMenuEntry(TEXT("UsePlainBlock"), LOCTEXT("UsePlainBlockItem", "Use a Plain Block"),
					LOCTEXT("UsePlainBlockTooltip", "Its one entry, which has no condition, becomes an ordinary block holding what was in it."), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([MutableThis]() { MutableThis->UsePlainBlock(); }),
						FCanExecuteAction::CreateLambda([MutableThis]() { return MutableThis->CanUsePlainBlock(); })));
			}
		}
		else
		{
			Section.AddMenuEntry(TEXT("UseEntries"), LOCTEXT("UseEntriesItem", "Use Entries"),
				LOCTEXT("UseEntriesTooltip", "Its block becomes one entry, with no condition, holding what was in it. Add more entries after it."), FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([MutableThis]() { MutableThis->UseEntries(); })));
		}
	}
	// Sections (=== name ===): move the selected nodes (or this one), with the nodes wired after them, into one, or out.
	if (!Context->Pin && CanBeInSection())
	{
		UBangoEdGraphNode* MutableThis = const_cast<UBangoEdGraphNode*>(this);
		const TWeakObjectPtr<UBangoEdGraphNode> Weak(MutableThis);
		const UEdGraph* Graph = GetGraph();
		const auto Selection = [Weak]()
		{
			TArray<UBangoEdGraphNode*> Nodes;
			UBangoEdGraphNode* Node = Weak.Get();
			const TSharedPtr<SGraphEditor> GraphEditor = Node ? SGraphEditor::FindGraphEditorForGraph(Node->GetGraph()) : nullptr;
			if (GraphEditor.IsValid() && GraphEditor->GetSelectedNodes().Contains(Node))
			{
				for (UObject* Selected : GraphEditor->GetSelectedNodes())
				{
					UBangoEdGraphNode* Each = Cast<UBangoEdGraphNode>(Selected);
					if (Each && Each->CanBeInSection())
					{
						Nodes.Add(Each);
					}
				}
			}
			else if (Node)
			{
				Nodes.Add(Node);
			}
			return Nodes;
		};
		TArray<UBangoEdGraphNode*> Sections;
		for (UEdGraphNode* Each : Graph ? Graph->Nodes : TArray<TObjectPtr<UEdGraphNode>>())
		{
			UBangoEdGraphNode* Section = Cast<UBangoEdGraphNode>(Each);
			if (Section && Section->GetKind() == EBangoGraphNodeKind::Section)
			{
				Sections.Add(Section);
			}
		}
		Sections.Sort([](const UBangoEdGraphNode& A, const UBangoEdGraphNode& B) { return A.NodePosY != B.NodePosY ? A.NodePosY < B.NodePosY : A.NodePosX < B.NodePosX; });
		if (Sections.Num() > 0 || GetSectionNode())
		{
			FToolMenuSection& Section = Menu->AddSection(TEXT("BangoSections"), LOCTEXT("SectionsSection", "Section"));
			if (Sections.Num() > 0)
			{
				Section.AddSubMenu(TEXT("MoveToSection"), LOCTEXT("MoveToSectionItem", "Move to Section"),
					LOCTEXT("MoveToSectionTooltip", "Puts the selected nodes, and the nodes wired after them, in a section (=== name ===): they're written under its header. A chain is all in one section."),
					FNewToolMenuDelegate::CreateLambda([Sections, Selection](UToolMenu* SubMenu)
					{
						if (!SubMenu)
						{
							return;
						}
						FToolMenuSection& Names = SubMenu->AddSection(TEXT("BangoSectionNames"), LOCTEXT("SectionNamesSection", "Sections"));
						for (UBangoEdGraphNode* Target : Sections)
						{
							const TWeakObjectPtr<UBangoEdGraphNode> WeakTarget(Target);
							const FString Name = Target->Text.TrimStartAndEnd();
							Names.AddMenuEntry(FName(*(TEXT("MoveToSection_") + Name)), FText::FromString(Name),
								FText::Format(LOCTEXT("MoveToNamedSectionTooltip", "Into section {0}."), FText::FromString(Name)), FSlateIcon(),
								FUIAction(FExecuteAction::CreateLambda([WeakTarget, Selection]()
								{
									if (UBangoEdGraphNode* Into = WeakTarget.Get())
									{
										MoveNodesToSection(Selection(), Into);
									}
								})));
						}
					}));
			}
			if (GetSectionNode())
			{
				Section.AddMenuEntry(TEXT("MoveOutOfSection"), LOCTEXT("MoveOutOfSectionItem", "Move out of Section"),
					LOCTEXT("MoveOutOfSectionTooltip", "Puts the selected nodes, and the nodes wired after them, in the script's main code, outside every section."), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([Selection]() { MoveNodesToSection(Selection(), nullptr); })));
			}
		}
	}
	if (Context->Pin || !CanBeDisabled())
	{
		return;
	}
	// The command works on the selected nodes: it turns them off unless they're all off already. The label says
	// which it will do (the right-clicked node is selected by then; if not, it's the only one counted).
	int32 Count = 0;
	bool bAnyEnabled = false;
	if (const TSharedPtr<SGraphEditor> GraphEditor = SGraphEditor::FindGraphEditorForGraph(Context->Graph))
	{
		for (UObject* Selected : GraphEditor->GetSelectedNodes())
		{
			const UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(Selected);
			if (Node && Node->CanBeDisabled())
			{
				++Count;
				bAnyEnabled |= !Node->IsDisabledNode();
			}
		}
	}
	if (Count == 0)
	{
		Count = 1;
		bAnyEnabled = !IsDisabledNode();
	}
	const FText Label = bAnyEnabled
		? (Count == 1 ? LOCTEXT("DisableNode", "Disable Node") : LOCTEXT("DisableNodes", "Disable Nodes"))
		: (Count == 1 ? LOCTEXT("EnableNode", "Enable Node") : LOCTEXT("EnableNodes", "Enable Nodes"));
	FToolMenuSection& Section = Menu->AddSection(TEXT("BangoNode"), LOCTEXT("BangoNodeSection", "Bango Node"));
	Section.AddMenuEntry(FBangoGraphCommands::Get().ToggleNodesDisabled, Label);
}

// ---- Entries drawn in their rows ----

FName UBangoEdGraphNode::GetStatementPinName(int32 PinKey)
{
	return FName(*FString::Printf(TEXT("Statement%d"), PinKey));
}

bool UBangoEdGraphNode::GetEntryHold(FBangoEntryHold& OutHold) const
{
	const FBangoCommandSignature* Signature = GetKind() == EBangoGraphNodeKind::BlockCall && LayoutContext.IsValid() && LayoutContext->Commands
		? LayoutContext->Commands->FindCommand(Layout.CallName) : nullptr;
	if (!Signature || !Signature->bEntries)
	{
		return false;
	}
	OutHold = FBangoEntryHold::FromSignature(*Signature); // (any command, for one that doesn't say)
	return true;
}

bool UBangoEdGraphNode::WouldDrawEntryInRow(int32 Entry) const
{
	FBangoEntryHold Hold;
	const TSharedPtr<IBangoNodeDecorator> Decorator = IsEntries() ? GetNodeDecorator() : nullptr;
	if (!Decorator.IsValid() || !GetEntryHold(Hold) || (Hold.bDefaultHoldsAnything && IsDefaultEntry(Entry)))
	{
		return false;
	}
	return Decorator->DrawsEntryStatements(MakeDecoratorContext(), Entry);
}

bool UBangoEdGraphNode::FindStatementOfPin(const UEdGraphPin* Pin, int32& OutEntry, int32& OutIndex) const
{
	if (!Pin || Pin->Direction != EGPD_Output || !IsEntries())
	{
		return false;
	}
	for (int32 Entry = 0; Entry < EntryRows.Num(); ++Entry)
	{
		for (int32 Index = 0; EntryRows[Entry].bInRow && Index < EntryRows[Entry].Statements.Num(); ++Index)
		{
			const FBangoEdStatement& Statement = EntryRows[Entry].Statements[Index];
			if (Statement.HasBlock() && Pin->PinName == GetStatementPinName(Statement.PinKey))
			{
				OutEntry = Entry;
				OutIndex = Index;
				return true;
			}
		}
	}
	return false;
}

UEdGraphPin* UBangoEdGraphNode::GetStatementPin(int32 Entry, int32 Index) const
{
	if (!IsEntryInRow(Entry) || !EntryRows[Entry].Statements.IsValidIndex(Index) || !EntryRows[Entry].Statements[Index].HasBlock())
	{
		return nullptr;
	}
	return FindPin(GetStatementPinName(EntryRows[Entry].Statements[Index].PinKey), EGPD_Output);
}

bool UBangoEdGraphNode::FindStatement(int64 InNodeID, int32& OutEntry, int32& OutIndex) const
{
	for (int32 Entry = 0; InNodeID > 0 && Entry < EntryRows.Num(); ++Entry)
	{
		for (int32 Index = 0; EntryRows[Entry].bInRow && Index < EntryRows[Entry].Statements.Num(); ++Index)
		{
			if (EntryRows[Entry].Statements[Index].NodeID == InNodeID)
			{
				OutEntry = Entry;
				OutIndex = Index;
				return true;
			}
		}
	}
	return false;
}

void UBangoEdGraphNode::SetStatementError(int32 Entry, int32 Index, const FString& Message)
{
	if (IsEntryInRow(Entry) && EntryRows[Entry].Statements.IsValidIndex(Index))
	{
		EntryRows[Entry].Statements[Index].ErrorMessage = Message;
	}
	SetCompileError(Message, INDEX_NONE);
}

UEdGraphPin* UBangoEdGraphNode::CreateStatementPin(int32 PinKey)
{
	UEdGraphPin* Pin = CreatePin(EGPD_Output, UBangoEdGraphSchema::PC_BangoExec, GetStatementPinName(PinKey));
	// Statement outputs go just after the input and Then (see AllocateDefaultPins).
	Pins.Remove(Pin);
	int32 At = 0;
	while (Pins.IsValidIndex(At) && (Pins[At]->Direction == EGPD_Input || Pins[At]->PinName == NextPinName || Pins[At]->PinName.ToString().StartsWith(TEXT("Statement"))))
	{
		++At;
	}
	Pins.Insert(Pin, At);
	return Pin;
}

void UBangoEdGraphNode::RemoveStatementPin(int32 PinKey)
{
	if (UEdGraphPin* Pin = FindPin(GetStatementPinName(PinKey), EGPD_Output))
	{
		for (UEdGraphPin* Linked : Pin->LinkedTo)
		{
			if (Linked && Linked->GetOwningNode())
			{
				Linked->GetOwningNode()->Modify();
			}
		}
		Pin->BreakAllPinLinks();
		RemovePin(Pin);
	}
}

bool UBangoEdGraphNode::InsertEntryStatement(int32 Entry, int32 Index, const FString& Statement, FString& OutError)
{
	FBangoEntryHold Hold;
	if (!IsEntryInRow(Entry) || !GetEntryHold(Hold))
	{
		OutError = TEXT("That entry isn't drawn in its row.");
		return false;
	}
	FBangoGraphNode Node;
	if (!Bango::ValidateEntryStatement(Statement, Hold, Node, OutError, LayoutContext.IsValid() ? LayoutContext->Commands : nullptr))
	{
		return false;
	}
	TArray<FBangoEdStatement>& Statements = EntryRows[Entry].Statements;
	if (!Hold.bMany && Statements.Num() > 0)
	{
		OutError = FString::Printf(TEXT("A %s's entries each hold one %s: remove the one there first."), *Layout.CallName, *Bango::GetNodeCommandName(Node));
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("InsertEntryStatement", "Add to Entry"));
	Modify();
	FBangoEdStatement Added;
	Added.KindValue = (uint8)Node.Kind;
	Added.Text = Node.Text;
	// Where BuildGraph would place it: a step right of the node, a step down per entry, and a little per line.
	Index = FMath::Clamp(Index, 0, Statements.Num());
	Added.X = FMath::RoundToInt((float)NodePosX / BangoGraphGridSize) + 20;
	Added.Y = FMath::RoundToInt((float)NodePosY / BangoGraphGridSize) + 10 * (Entry + 1) + 2 * Index;
	if (Added.HasBlock())
	{
		Added.PinKey = NextStatementPinKey++;
		CreateStatementPin(Added.PinKey);
	}
	Statements.Insert(Added, Index);
	UpdateEntryKeyed(Entry);
	FocusStatementEntry = Entry;
	FocusStatementIndex = Index;
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
	return true;
}

bool UBangoEdGraphNode::RemoveEntryStatement(int32 Entry, int32 Index, FString& OutError)
{
	if (!IsEntryInRow(Entry) || !EntryRows[Entry].Statements.IsValidIndex(Index))
	{
		OutError = TEXT("That entry has no such statement.");
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("RemoveEntryStatement", "Remove from Entry"));
	Modify();
	const FBangoEdStatement& Statement = EntryRows[Entry].Statements[Index];
	if (Statement.HasBlock())
	{
		RemoveStatementPin(Statement.PinKey);
	}
	EntryRows[Entry].Statements.RemoveAt(Index);
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
	return true;
}

bool UBangoEdGraphNode::MoveEntryStatement(int32 FromEntry, int32 FromIndex, int32 ToEntry, int32 ToIndex, FString& OutError)
{
	FBangoEntryHold Hold;
	if (!IsEntryInRow(FromEntry) || !IsEntryInRow(ToEntry) || !EntryRows[FromEntry].Statements.IsValidIndex(FromIndex) || !GetEntryHold(Hold))
	{
		OutError = TEXT("Statements can only be moved between entries drawn in their rows.");
		return false;
	}
	if (FromEntry != ToEntry && !Hold.bMany && EntryRows[ToEntry].Statements.Num() > 0)
	{
		OutError = FString::Printf(TEXT("A %s's entries each hold one: that entry has its one already."), *Layout.CallName);
		return false;
	}
	if (FromEntry == ToEntry && FromIndex == FMath::Clamp(ToIndex, 0, EntryRows[ToEntry].Statements.Num() - 1))
	{
		return true; // already there
	}
	const FScopedTransaction Transaction(LOCTEXT("MoveEntryStatement", "Move in Entries"));
	Modify();
	const FBangoEdStatement Moved = EntryRows[FromEntry].Statements[FromIndex];
	EntryRows[FromEntry].Statements.RemoveAt(FromIndex);
	TArray<FBangoEdStatement>& Target = EntryRows[ToEntry].Statements;
	ToIndex = FMath::Clamp(ToIndex, 0, Target.Num());
	Target.Insert(Moved, ToIndex); // its pin (by its key) and wire go with it
	UpdateEntryKeyed(ToEntry);
	FocusStatementEntry = ToEntry;
	FocusStatementIndex = ToIndex;
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
	return true;
}

namespace BangoEdGraphNodePrivate
{
	/** A pin's wires, with their nodes marked for undo, before the pin goes. */
	static TArray<UEdGraphPin*> TakeLinks(UEdGraphPin* Pin)
	{
		TArray<UEdGraphPin*> Links = Pin ? Pin->LinkedTo : TArray<UEdGraphPin*>();
		for (UEdGraphPin* Linked : Links)
		{
			if (Linked && Linked->GetOwningNode())
			{
				Linked->GetOwningNode()->Modify();
			}
		}
		return Links;
	}

	static void GiveLinks(UEdGraphPin* Pin, const TArray<UEdGraphPin*>& Links)
	{
		for (UEdGraphPin* Linked : Links)
		{
			if (Pin && Linked)
			{
				Pin->MakeLinkTo(Linked);
			}
		}
	}
}

bool UBangoEdGraphNode::MoveEntryStatementToNode(int32 FromEntry, int32 FromIndex, UBangoEdGraphNode* ToNode, int32 ToEntry, int32 ToIndex, FString& OutError)
{
	using namespace BangoEdGraphNodePrivate;
	if (ToNode == this)
	{
		return MoveEntryStatement(FromEntry, FromIndex, ToEntry, ToIndex, OutError);
	}
	if (!IsEntryInRow(FromEntry) || !EntryRows[FromEntry].Statements.IsValidIndex(FromIndex))
	{
		OutError = TEXT("That entry has no such statement.");
		return false;
	}
	FBangoEntryHold Hold;
	if (!ToNode || ToNode->GetGraph() != GetGraph() || !ToNode->IsEntryInRow(ToEntry) || !ToNode->GetEntryHold(Hold))
	{
		OutError = TEXT("A statement can be moved only to an entry drawn in its row, in a node of the same graph.");
		return false;
	}
	const FBangoEdStatement& Statement = EntryRows[FromEntry].Statements[FromIndex];
	FBangoGraphNode AsNode;
	AsNode.Kind = Statement.GetKind();
	AsNode.Text = Statement.Text;
	const FString Name = Bango::GetNodeCommandName(AsNode);
	if (!Hold.Commands.ContainsByPredicate([&Name](const FString& Held) { return Held.Equals(Name, ESearchCase::CaseSensitive); }))
	{
		OutError = FString::Printf(TEXT("A %s's entries don't hold %s."), *ToNode->Layout.CallName, *Name);
		return false;
	}
	if (!Hold.bMany && ToNode->EntryRows[ToEntry].Statements.Num() > 0)
	{
		OutError = FString::Printf(TEXT("A %s's entries each hold one: that entry has its one already."), *ToNode->Layout.CallName);
		return false;
	}

	const FScopedTransaction Transaction(LOCTEXT("MoveEntryStatementToNode", "Move to Another Node"));
	Modify();
	ToNode->Modify();
	FBangoEdStatement Moved = Statement;
	TArray<UEdGraphPin*> Links;
	if (Moved.HasBlock())
	{
		// Its pin goes from this node to the other, with its wire: what's wired after it stays where it is.
		Links = TakeLinks(FindPin(GetStatementPinName(Moved.PinKey), EGPD_Output));
		RemoveStatementPin(Moved.PinKey);
		Moved.PinKey = ToNode->NextStatementPinKey++;
	}
	EntryRows[FromEntry].Statements.RemoveAt(FromIndex);
	TArray<FBangoEdStatement>& Target = ToNode->EntryRows[ToEntry].Statements;
	ToIndex = FMath::Clamp(ToIndex, 0, Target.Num());
	Target.Insert(Moved, ToIndex);
	ToNode->UpdateEntryKeyed(ToEntry);
	if (Moved.HasBlock())
	{
		GiveLinks(ToNode->CreateStatementPin(Moved.PinKey), Links);
	}
	ToNode->FocusStatementEntry = ToEntry;
	ToNode->FocusStatementIndex = ToIndex;
	UpdateLayout();
	ToNode->UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
		Graph->NotifyNodeChanged(ToNode);
	}
	return true;
}

bool UBangoEdGraphNode::MoveEntryToNode(int32 Entry, UBangoEdGraphNode* ToNode, int32 ToEntry, FString& OutError)
{
	using namespace BangoEdGraphNodePrivate;
	if (!IsEntries() || !CaseValues.IsValidIndex(Entry))
	{
		OutError = TEXT("This node has no such entry.");
		return false;
	}
	if (!ToNode || ToNode->GetGraph() != GetGraph() || !ToNode->IsEntries() || !ToNode->Layout.CallName.Equals(Layout.CallName, ESearchCase::CaseSensitive))
	{
		OutError = FString::Printf(TEXT("An entry can be moved only to another %s node of the same graph."), *Layout.CallName);
		return false;
	}
	const bool bDefault = IsDefaultEntry(Entry);
	const bool bDisabled = EntryDisabled.IsValidIndex(Entry) && EntryDisabled[Entry];

	// Within this node: to any place, in one change (the default stays last).
	if (ToNode == this)
	{
		const int32 Last = CaseValues.Num() - 1 - (HasDefaultEntry() ? 1 : 0);
		if (bDefault)
		{
			OutError = TEXT("The default stays last.");
			return false;
		}
		ToEntry = FMath::Clamp(ToEntry, 0, Last);
		if (ToEntry == Entry)
		{
			return true;
		}
		const FScopedTransaction Transaction(LOCTEXT("MoveEntryTo", "Move Entry"));
		Modify();
		for (int32 At = Entry; At != ToEntry; At += ToEntry > Entry ? 1 : -1)
		{
			SwapEntryRows(At, At + (ToEntry > Entry ? 1 : -1));
		}
		UpdateLayout();
		if (UEdGraph* Graph = GetGraph())
		{
			Graph->NotifyNodeChanged(this);
		}
		return true;
	}

	const bool bAlwaysPasses = CaseValues[Entry].IsEmpty() && !bDisabled && !bDefault;
	if (bDefault && !ToNode->CanAddDefaultEntry())
	{
		OutError = ToNode->HasDefaultEntry()
			? FString::Printf(TEXT("That %s has a default already."), *Layout.CallName)
			: TEXT("That node has an 'entry:', which always passes, so a default there would never run.");
		return false;
	}
	if (bAlwaysPasses && ToNode->HasDefaultEntry() && !(ToNode->AddsDefaultItself() && ToNode->IsDefaultEmpty()))
	{
		OutError = TEXT("This 'entry:' always passes, so that node's default would never run: give it a condition first.");
		return false;
	}

	const FScopedTransaction Transaction(LOCTEXT("MoveEntryToNode", "Move Entry to Another Node"));
	const BangoEdGraphNodePrivate::FDefaultRuleScope RuleScope(this);
	const BangoEdGraphNodePrivate::FDefaultRuleScope ToRuleScope(ToNode);
	Modify();
	ToNode->Modify();

	// What goes: the entry's row, its ID, jump and flags, and the wires on its pin and on its statements' pins.
	const FString Condition = CaseValues[Entry];
	SyncEntryData();
	const int32 MovedId = EntryIds[Entry];
	const FString MovedGoto = EntryGotos[Entry];
	const uint8 MovedFlags = EntryFlags[Entry];
	const FString MovedCustomFlags = EntryCustomFlags[Entry]; // (the same command's, so the same flags)
	const int32 MovedSlot = EntrySlots.IsValidIndex(Entry) ? EntrySlots[Entry] : 1;
	ToNode->SyncEntryData();
	const TArray<int32> ToOldSlots = ToNode->EntrySlots;
	FBangoEdEntryRow Row = EntryRows.IsValidIndex(Entry) ? EntryRows[Entry] : FBangoEdEntryRow();
	const TArray<UEdGraphPin*> EntryLinks = TakeLinks(GetBranchPin(Entry));
	TArray<TArray<UEdGraphPin*>> StatementLinks;
	for (const FBangoEdStatement& Statement : Row.Statements)
	{
		StatementLinks.Add(Statement.HasBlock() ? TakeLinks(FindPin(GetStatementPinName(Statement.PinKey), EGPD_Output)) : TArray<UEdGraphPin*>());
	}
	RemoveSwitchCase(Entry); // its pins go (the wires were taken first); the others move up, wires and all

	// The other node: a new row, put in its place (above a default), then given what came.
	ToNode->AddCaseRow();
	int32 At = ToNode->CaseValues.Num() - 1;
	if (bDefault)
	{
		ToNode->bEntryDefault = true;
	}
	else
	{
		if (ToNode->HasDefaultEntry() && At > 0)
		{
			ToNode->SwapEntryRows(At - 1, At); // above the default
			--At;
		}
		for (const int32 Target = FMath::Clamp(ToEntry, 0, At); At > Target; --At)
		{
			ToNode->SwapEntryRows(At - 1, At);
		}
	}
	ToNode->CaseValues[At] = Condition;
	ToNode->EntryDisabled.SetNum(ToNode->CaseValues.Num());
	ToNode->EntryDisabled[At] = bDisabled;
	ToNode->SyncEntryData();
	ToNode->EntryIds[At] = MovedId;
	ToNode->EntryGotos[At] = MovedGoto;
	ToNode->EntryFlags[At] = MovedFlags;
	ToNode->EntryCustomFlags[At] = MovedCustomFlags;
	ToNode->EntrySlots = ToOldSlots; // the others keep theirs, and it keeps its own (out of order, the compiler says so; v0.245)
	ToNode->EntrySlots.Insert(MovedSlot, At);
	for (int32 Index = 0; Index < Row.Statements.Num(); ++Index)
	{
		if (Row.Statements[Index].HasBlock())
		{
			Row.Statements[Index].PinKey = ToNode->NextStatementPinKey++;
			GiveLinks(ToNode->CreateStatementPin(Row.Statements[Index].PinKey), StatementLinks[Index]);
		}
	}
	ToNode->EntryRows.SetNum(ToNode->CaseValues.Num());
	ToNode->EntryRows[At] = MoveTemp(Row);
	GiveLinks(ToNode->GetBranchPin(At), EntryLinks);
	ToNode->UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(ToNode);
	}
	return true;
}

namespace BangoEdGraphNodePrivate
{
	/** A new node like From's (its graph kind, layout context), at Position on the grid; not yet in the graph. */
	static UBangoEdGraphNode* MakeNodeLike(const UBangoEdGraphNode& From, UEdGraph* Graph, EBangoGraphNodeKind Kind, const FString& Text, const FVector2f& Position)
	{
		UBangoEdGraphNode* Node = NewObject<UBangoEdGraphNode>(Graph, NAME_None, RF_Transactional);
		Node->KindValue = (uint8)Kind;
		Node->Text = Text;
		Node->NodeID = 0;
		Node->bInFunctionGraph = From.bInFunctionGraph;
		Node->LayoutContext = From.LayoutContext;
		Node->CreateNewGuid();
		Node->NodePosX = FMath::RoundToInt(Position.X / BangoGraphGridSize) * BangoGraphGridSize;
		Node->NodePosY = FMath::RoundToInt(Position.Y / BangoGraphGridSize) * BangoGraphGridSize;
		return Node;
	}
}

UBangoEdGraphNode* UBangoEdGraphNode::MoveEntryStatementToGraph(int32 Entry, int32 Index, const FVector2f& GraphPosition, FString& OutError)
{
	using namespace BangoEdGraphNodePrivate;
	UEdGraph* Graph = GetGraph();
	if (!Graph || !IsEntryInRow(Entry) || !EntryRows[Entry].Statements.IsValidIndex(Index))
	{
		OutError = TEXT("That entry has no such statement.");
		return nullptr;
	}
	const FScopedTransaction Transaction(LOCTEXT("MoveEntryStatementToGraph", "Move to Graph"));
	Modify();
	Graph->Modify();
	const FBangoEdStatement Moved = EntryRows[Entry].Statements[Index];
	TArray<UEdGraphPin*> Links;
	if (Moved.HasBlock())
	{
		// Its pin's wire goes to the new node's Body: what's wired after it stays where it is.
		Links = TakeLinks(FindPin(GetStatementPinName(Moved.PinKey), EGPD_Output));
		RemoveStatementPin(Moved.PinKey);
	}
	EntryRows[Entry].Statements.RemoveAt(Index);
	FocusStatementEntry = INDEX_NONE;
	FocusStatementIndex = INDEX_NONE;
	UpdateLayout();

	UBangoEdGraphNode* Node = MakeNodeLike(*this, Graph, Moved.GetKind(), Moved.Text, GraphPosition);
	Node->NodeID = Moved.NodeID;
	Node->NodeComment = Moved.Comment;
	Node->bCommentBubbleVisible = !Moved.Comment.IsEmpty();
	Node->bCommentBubblePinned = Node->bCommentBubbleVisible;
	Node->UpdateLayout();
	Node->AllocateDefaultPins();
	if (Moved.bDisabled && Node->CanBeDisabled())
	{
		Node->SetEnabledState(ENodeEnabledState::Disabled, /*bUserAction*/ false);
	}
	Graph->AddNode(Node, /*bUserAction*/ true, /*bSelectNewNode*/ false);
	GiveLinks(Node->GetBranchPin(0), Links);
	Graph->NotifyNodeChanged(this);
	return Node;
}

UBangoEdGraphNode* UBangoEdGraphNode::MoveEntryToGraph(int32 Entry, const FVector2f& GraphPosition, FString& OutError)
{
	using namespace BangoEdGraphNodePrivate;
	UEdGraph* Graph = GetGraph();
	if (!Graph || !IsEntries() || !CaseValues.IsValidIndex(Entry))
	{
		OutError = TEXT("This node has no such entry.");
		return nullptr;
	}
	const FScopedTransaction Transaction(LOCTEXT("MoveEntryToGraph", "Move Entry to a New Node"));
	const BangoEdGraphNodePrivate::FDefaultRuleScope RuleScope(this);
	Graph->Modify();
	// A node of the same command, with this one's arguments and no entries yet; then the entry moves to it.
	UBangoEdGraphNode* Node = MakeNodeLike(*this, Graph, EBangoGraphNodeKind::BlockCall, Text, GraphPosition);
	Node->bEntries = true;
	Node->UpdateLayout();
	Node->AllocateDefaultPins();
	Graph->AddNode(Node, /*bUserAction*/ true, /*bSelectNewNode*/ false);
	if (!MoveEntryToNode(Entry, Node, 0, OutError))
	{
		Graph->RemoveNode(Node);
		return nullptr;
	}
	Graph->NotifyNodeChanged(this);
	return Node;
}

bool UBangoEdGraphNode::CanMoveNodeIntoEntry(const UBangoEdGraphNode* Node, int32 Entry, FString& OutError) const
{
	FBangoEntryHold Hold;
	if (!Node || Node == this || Node->GetGraph() != GetGraph() || !IsEntryInRow(Entry) || !GetEntryHold(Hold))
	{
		OutError = TEXT("A node can go only into an entry drawn in its row, in a node of the same graph.");
		return false;
	}
	if (Node->GetKind() != EBangoGraphNodeKind::Call && !(Node->GetKind() == EBangoGraphNodeKind::BlockCall && !Node->bEntries))
	{
		OutError = FString::Printf(TEXT("A %s's entries hold only calls of %s."), *Layout.CallName, *FString::Join(Hold.Commands, TEXT(", ")));
		return false;
	}
	if (!Node->ThenGoto.IsEmpty())
	{
		OutError = TEXT("A node with a jump ('-> label') can't go into an entry: a line in an entry has no Then of its own. Remove the jump first.");
		return false;
	}
	if (Node->bOnce)
	{
		OutError = TEXT("A node that runs only once (<once:...>) can't go into an entry: an entry has its own once flag. Turn its once badge off first.");
		return false;
	}
	// The statement as an entry would hold it (one with a block, with an empty one).
	const FString Statement = Node->GetKind() == EBangoGraphNodeKind::BlockCall ? Node->Text + TEXT(" { }") : Node->Text;
	FBangoGraphNode Parsed;
	if (!Bango::ValidateEntryStatement(Statement, Hold, Parsed, OutError, LayoutContext.IsValid() ? LayoutContext->Commands : nullptr))
	{
		return false;
	}
	if (Parsed.Kind != Node->GetKind())
	{
		OutError = TEXT("That command doesn't take a block the way this node has one.");
		return false;
	}
	if (!Hold.bMany && EntryRows[Entry].Statements.Num() > 0)
	{
		OutError = FString::Printf(TEXT("A %s's entries each hold one: that entry has its one already."), *Layout.CallName);
		return false;
	}
	const UEdGraphPin* In = Node->GetInputPin();
	const UEdGraphPin* Then = Node->GetNextPin();
	if ((In && In->LinkedTo.Num() > 0) || (Then && Then->LinkedTo.Num() > 0))
	{
		OutError = TEXT("Unwire the node's In and Then first: a line in an entry has neither.");
		return false;
	}
	return true;
}

bool UBangoEdGraphNode::MoveNodeIntoEntry(UBangoEdGraphNode* Node, int32 Entry, int32 Index, FString& OutError)
{
	using namespace BangoEdGraphNodePrivate;
	if (!CanMoveNodeIntoEntry(Node, Entry, OutError))
	{
		return false;
	}
	UEdGraph* Graph = GetGraph();
	const FScopedTransaction Transaction(LOCTEXT("MoveNodeIntoEntry", "Move into Entry"));
	Modify();
	Node->Modify();
	Graph->Modify();
	FBangoEdStatement Added;
	Added.KindValue = Node->KindValue;
	Added.NodeID = Node->NodeID;
	Added.Text = Node->Text;
	Added.Comment = Node->NodeComment;
	Added.bDisabled = Node->IsDisabledNode();
	Added.X = FMath::RoundToInt((float)Node->NodePosX / BangoGraphGridSize);
	Added.Y = FMath::RoundToInt((float)Node->NodePosY / BangoGraphGridSize);
	const TArray<UEdGraphPin*> Links = Added.HasBlock() ? TakeLinks(Node->GetBranchPin(0)) : TArray<UEdGraphPin*>();
	Node->BreakAllNodeLinks();
	Node->DestroyNode();
	TArray<FBangoEdStatement>& Statements = EntryRows[Entry].Statements;
	Index = FMath::Clamp(Index, 0, Statements.Num());
	if (Added.HasBlock())
	{
		Added.PinKey = NextStatementPinKey++;
		GiveLinks(CreateStatementPin(Added.PinKey), Links);
	}
	Statements.Insert(Added, Index);
	UpdateEntryKeyed(Entry);
	FocusStatementEntry = Entry;
	FocusStatementIndex = Index;
	UpdateLayout();
	Graph->NotifyNodeChanged(this);
	return true;
}

bool UBangoEdGraphNode::InsertEntryAt(int32 Entry, FString& OutError)
{
	if (!IsEntries())
	{
		OutError = TEXT("This node has no entries.");
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("InsertEntryAt", "Insert Entry"));
	const BangoEdGraphNodePrivate::FDefaultRuleScope RuleScope(this);
	Modify();
	SyncEntryData();
	const TArray<int32> OldSlots = EntrySlots;
	AddCaseRow();
	int32 At = CaseValues.Num() - 1;
	if (HasDefaultEntry() && At > 0)
	{
		SwapEntryRows(At - 1, At); // above the default
		--At;
	}
	for (const int32 Target = FMath::Clamp(Entry, 0, At); At > Target; --At)
	{
		SwapEntryRows(At - 1, At);
	}
	// The others keep their slots; the new one shares the slot of the one above it (or below, first).
	EntrySlots = OldSlots;
	EntrySlots.Insert(At > 0 ? OldSlots[At - 1] : OldSlots.Num() > 0 ? OldSlots[0] : 1, At);
	EntryRows[At].bInRow = WouldDrawEntryInRow(At);
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
	return true;
}

bool UBangoEdGraphNode::SplitEntry(int32 Entry, int32 FromStatement, FString& OutError)
{
	if (!IsEntryInRow(Entry) || FromStatement < 0 || FromStatement > EntryRows[Entry].Statements.Num())
	{
		OutError = TEXT("That entry has no such statement.");
		return false;
	}
	if (IsDefaultEntry(Entry))
	{
		OutError = TEXT("Nothing goes below the default: it's last.");
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("SplitEntry", "Insert Entry"));
	const BangoEdGraphNodePrivate::FDefaultRuleScope RuleScope(this);
	FString Unused;
	InsertEntryAt(Entry + 1, Unused);
	// The statements from FromStatement on go to the new entry, in their order; their pins (by their keys) and wires stay.
	TArray<FBangoEdStatement>& From = EntryRows[Entry].Statements;
	TArray<FBangoEdStatement> Taken;
	for (int32 Index = FromStatement; Index < From.Num(); ++Index)
	{
		Taken.Add(From[Index]);
	}
	From.SetNum(FromStatement);
	FBangoEdEntryRow& New = EntryRows[Entry + 1];
	New.Statements = MoveTemp(Taken);
	New.bInRow = New.bInRow || New.Statements.Num() > 0; // they were drawn in a row, and stay so
	EntryDisabled.SetNum(CaseValues.Num());
	EntryDisabled[Entry + 1] = EntryDisabled[Entry]; // they were one entry: disabled together
	UpdateEntryKeyed(Entry + 1);
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
	return true;
}

bool UBangoEdGraphNode::CanMergeEntryUp(int32 Entry) const
{
	FBangoEntryHold Hold;
	if (Entry < 1 || !IsEntryInRow(Entry) || !IsEntryInRow(Entry - 1) || !GetEntryHold(Hold))
	{
		return false;
	}
	return Hold.bMany || EntryRows[Entry - 1].Statements.Num() + EntryRows[Entry].Statements.Num() <= 1;
}

bool UBangoEdGraphNode::MergeEntryUp(int32 Entry, FString& OutError)
{
	if (!CanMergeEntryUp(Entry))
	{
		OutError = Entry < 1 ? TEXT("The first entry has no entry above it.")
			: TEXT("Its lines can't move up: both entries must be drawn in their rows, with room for them in the one above.");
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("MergeEntryUp", "Delete Entry"));
	const BangoEdGraphNodePrivate::FDefaultRuleScope RuleScope(this);
	Modify();
	// The statements go up first, so removing the entry leaves their pins (by their keys) and wires alone.
	TArray<FBangoEdStatement>& Above = EntryRows[Entry - 1].Statements;
	Above.Append(EntryRows[Entry].Statements);
	EntryRows[Entry].Statements.Reset();
	RemoveSwitchCase(Entry);
	UpdateLayout();
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
	return true;
}

void UBangoEdGraphNode::DeleteEntryAsking(int32 Entry)
{
	if (!CaseValues.IsValidIndex(Entry))
	{
		return;
	}
	// The first entry, or one holding no lines: deleted with what it holds, without asking.
	const int32 Lines = IsEntryInRow(Entry) ? EntryRows[Entry].Statements.Num() : 0;
	if (Entry == 0 || Lines == 0)
	{
		RemoveSwitchCase(Entry);
		return;
	}
	const bool bCanMove = CanMergeEntryUp(Entry);
	const FText Name = IsDefaultEntry(Entry) ? LOCTEXT("TheDefault", "The default") : LOCTEXT("ThisEntry", "This entry");
	const FText Message = bCanMove
		? FText::Format(LOCTEXT("DeleteEntryAskMove", "{0} holds {1} {1}|plural(one=line,other=lines). Delete {1}|plural(one=it,other=them) with it, or move {1}|plural(one=it,other=them) up to the end of the entry above?"), Name, Lines)
		: FText::Format(LOCTEXT("DeleteEntryAskDelete", "{0} holds {1} {1}|plural(one=line,other=lines), and the entry above has no room for {1}|plural(one=it,other=them). Delete {1}|plural(one=it,other=them) with it?"), Name, Lines);
	TArray<SCustomDialog::FButton> Buttons;
	Buttons.Add(SCustomDialog::FButton(LOCTEXT("DeleteLinesButton", "Delete Lines")));
	if (bCanMove)
	{
		Buttons.Add(SCustomDialog::FButton(LOCTEXT("MoveLinesUpButton", "Move Lines Up")));
	}
	Buttons.Add(SCustomDialog::FButton(LOCTEXT("CancelButton", "Cancel")));
	TSharedRef<SCustomDialog> Dialog = SNew(SCustomDialog)
		.Title(IsDefaultEntry(Entry) ? LOCTEXT("DeleteDefaultTitle", "Delete Default") : LOCTEXT("DeleteEntryTitle", "Delete Entry"))
		.Content()
		[
			SNew(STextBlock)
			.Text(Message)
			.AutoWrapText(true)
		]
		.Buttons(Buttons);
	const int32 Answer = Dialog->ShowModal();
	if (Answer == 0)
	{
		RemoveSwitchCase(Entry);
	}
	else if (bCanMove && Answer == 1)
	{
		FString Error;
		MergeEntryUp(Entry, Error);
	}
}

bool UBangoEdGraphNode::SetEntryStatementDisabled(int32 Entry, int32 Index, bool bDisabled, FString& OutError)
{
	if (!IsEntryInRow(Entry) || !EntryRows[Entry].Statements.IsValidIndex(Index))
	{
		OutError = TEXT("That entry has no such statement.");
		return false;
	}
	if (EntryRows[Entry].Statements[Index].bDisabled == bDisabled)
	{
		return true;
	}
	const FScopedTransaction Transaction(bDisabled ? LOCTEXT("DisableEntryStatement", "Disable in Entry") : LOCTEXT("EnableEntryStatement", "Enable in Entry"));
	Modify();
	EntryRows[Entry].Statements[Index].bDisabled = bDisabled;
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
	return true;
}

bool UBangoEdGraphNode::SetStatementFieldValue(int32 Entry, int32 Index, int32 FieldIndex, const FString& Value, FString& OutError)
{
	FBangoEntryHold Hold;
	if (!IsEntryInRow(Entry) || !EntryRows[Entry].Statements.IsValidIndex(Index) || !GetEntryHold(Hold))
	{
		OutError = TEXT("That entry has no such statement.");
		return false;
	}
	FBangoEdStatement& Statement = EntryRows[Entry].Statements[Index];
	FBangoGraphNode Edited;
	Edited.Kind = Statement.GetKind();
	Edited.Text = Statement.Text;
	Edited.NodeID = Statement.NodeID;
	Edited.bEntryCommand = !IsKeyedEntry(Entry); // an entry's command (see UpdateLayout)
	const FBangoNodeLayoutContext NoContext;
	if (!Bango::SetNodeField(Edited, bInFunctionGraph, LayoutContext.IsValid() ? *LayoutContext : NoContext, FieldIndex, Value, OutError))
	{
		return false;
	}
	if (Edited.Text.Equals(Statement.Text, ESearchCase::CaseSensitive) && Edited.Kind == Statement.GetKind())
	{
		return true;
	}
	if (Edited.Kind != Statement.GetKind() || !Hold.Commands.Contains(Bango::GetNodeCommandName(Edited)))
	{
		OutError = TEXT("That would make it something its entry can't hold.");
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("EditEntryStatement", "Edit Bango Node"));
	Modify();
	Statement.Text = Edited.Text;
	FillUniqueIds(/*bReplaceAll*/ false); // `Once()` typed in gets a UID
	UpdateLayout();
	return true;
}

bool UBangoEdGraphNode::SetEntryStatementText(int32 Entry, int32 Index, const FString& NewText, FString& OutError)
{
	FBangoEntryHold Hold;
	if (!IsEntryInRow(Entry) || !EntryRows[Entry].Statements.IsValidIndex(Index) || !GetEntryHold(Hold))
	{
		OutError = TEXT("That entry has no such statement.");
		return false;
	}
	FBangoEdStatement& Statement = EntryRows[Entry].Statements[Index];
	const IBangoCommandLookup* Commands = LayoutContext.IsValid() ? LayoutContext->Commands : nullptr;
	FBangoGraphNode Edited;
	if (!Bango::ValidateEntryStatement(NewText, Hold, Edited, OutError, Commands))
	{
		return false;
	}
	if (!Commands && Statement.HasBlock() && Edited.Kind == EBangoGraphNodeKind::Call)
	{
		Edited.Kind = EBangoGraphNodeKind::BlockCall; // without the commands, a block can't be told from its absence
	}
	if (Edited.Kind != Statement.GetKind())
	{
		OutError = Statement.HasBlock()
			? TEXT("That command doesn't take a block, so its pin (and what's wired to it) would be lost: add it as a new statement instead.")
			: TEXT("That command takes a block, so it would need a pin: add it as a new statement instead.");
		return false;
	}
	if (Edited.Text.Equals(Statement.Text, ESearchCase::CaseSensitive))
	{
		return true;
	}
	const FScopedTransaction Transaction(LOCTEXT("SetEntryStatementText", "Edit Bango Node"));
	Modify();
	Statement.Text = Edited.Text; // its NodeID, comment, disabled state, position and pin stay
	FillUniqueIds(/*bReplaceAll*/ false); // `Once()` typed in gets a UID
	UpdateEntryKeyed(Entry);
	UpdateLayout();
	return true;
}

TSharedPtr<IBangoNodeDecorator> UBangoEdGraphNode::GetNodeDecorator() const
{
	const bool bCallsCommand = Layout.Style == EBangoNodeStyle::Command || GetKind() == EBangoGraphNodeKind::BlockCall;
	if (!bCallsCommand || IsEntry())
	{
		return nullptr;
	}
	// A command with entries is drawn with BangoScripts' own rows unless it has a decorator of its own.
	const FBangoCommandSignature* Signature = LayoutContext.IsValid() && LayoutContext->Commands ? LayoutContext->Commands->FindCommand(Layout.CallName) : nullptr;
	return Bango::FindNodeDecoratorFor(Layout.CallName, Signature);
}

FName UBangoEdGraphNode::GetDecoratorPinName(const UEdGraphPin* Pin) const
{
	if (!Pin || Pin->GetOwningNodeUnchecked() != this)
	{
		return NAME_None;
	}
	if (Pin->Direction == EGPD_Input)
	{
		return Pin->PinName == InPinName ? Bango::NodePins::In : NAME_None;
	}
	if (Pin->PinName == NextPinName)
	{
		return Bango::NodePins::Then;
	}
	int32 Entry = INDEX_NONE;
	int32 Index = INDEX_NONE;
	if (FindStatementOfPin(Pin, Entry, Index))
	{
		return Bango::NodePins::Statement(Entry, Index);
	}
	if (IsEntries())
	{
		Entry = GetCaseOfPin(Pin);
		return Entry == INDEX_NONE ? NAME_None : IsDefaultEntry(Entry) ? Bango::NodePins::Default : Bango::NodePins::Entry(Entry);
	}
	if (GetKind() == EBangoGraphNodeKind::BlockCall && Pin->PinName == GetBranchPinName(0))
	{
		return Bango::NodePins::Body;
	}
	return NAME_None;
}

UEdGraphPin* UBangoEdGraphNode::FindDecoratorPin(FName Name) const
{
	for (UEdGraphPin* Pin : Pins)
	{
		if (!Name.IsNone() && GetDecoratorPinName(Pin) == Name)
		{
			return Pin;
		}
	}
	return nullptr;
}

FBangoNodeDecoratorContext UBangoEdGraphNode::MakeDecoratorContext() const
{
	FBangoNodeDecoratorContext Context;
	Context.CommandName = Layout.CallName;
	Context.Layout = &Layout;
	Context.NodeText = Text;
	Context.bBlock = GetKind() == EBangoGraphNodeKind::BlockCall;
	Context.bDisabled = IsDisabledNode();
	Context.Comment = NodeComment;
	Context.GraphNode = const_cast<UBangoEdGraphNode*>(this);
	Context.ErrorMessage = bHasCompilerMessage && ErrorType == EMessageSeverity::Error ? ErrorMsg : FString();
	TWeakObjectPtr<UBangoEdGraphNode> WeakNode(const_cast<UBangoEdGraphNode*>(this));
	Context.IsZoomedOut = [WeakNode]()
	{
		const UBangoEdGraphNode* Zoomed = WeakNode.Get();
		return Zoomed && Zoomed->bZoomedOut;
	};
	Context.SetFieldValue = [WeakNode](int32 FieldIndex, const FString& Value, FString& OutError)
	{
		UBangoEdGraphNode* Node = WeakNode.Get();
		if (!Node)
		{
			OutError = TEXT("The node is gone.");
			return false;
		}
		return Node->SetFieldValue(FieldIndex, Value, OutError);
	};
	if (GetKind() == EBangoGraphNodeKind::Call || GetKind() == EBangoGraphNodeKind::BlockCall)
	{
		Context.SetNodeText = [WeakNode](const FString& NewText, FString& OutError)
		{
			UBangoEdGraphNode* Node = WeakNode.Get();
			if (!Node)
			{
				OutError = TEXT("The node is gone.");
				return false;
			}
			return Node->SetNodeText(NewText, OutError);
		};
	}
	for (const UEdGraphPin* Pin : Pins)
	{
		const FName PinName = GetDecoratorPinName(Pin);
		if (!PinName.IsNone())
		{
			Context.PinNames.Add(PinName);
		}
	}
	Context.bEntries = IsEntries();
	if (Context.bEntries)
	{
		Context.EntryConditions = CaseValues;
		Context.EntryDisabled = EntryDisabled;
		Context.EntryDisabled.SetNum(CaseValues.Num());
		Context.DefaultEntry = HasDefaultEntry() ? CaseValues.Num() - 1 : INDEX_NONE;
		Context.SetEntryCondition = [WeakNode](int32 Entry, const FString& Condition, FString& OutError)
		{
			UBangoEdGraphNode* Node = WeakNode.Get();
			if (!Node)
			{
				OutError = TEXT("The node is gone.");
				return false;
			}
			if (!Node->CaseValues.IsValidIndex(Entry))
			{
				OutError = TEXT("The node has no such entry.");
				return false;
			}
			if (!Node->SetCaseValues(Entry, Condition, OutError))
			{
				return false;
			}
			if (UEdGraph* Graph = Node->GetGraph())
			{
				Graph->NotifyNodeChanged(Node); // drawn again, from the new text
			}
			return true;
		};
		{
			UBangoEdGraphNode* MutableNode = const_cast<UBangoEdGraphNode*>(this);
			MutableNode->SyncEntryData();
		}
		Context.EntrySlots = EntrySlots;
		Context.EntryIds = EntryIds;
		Context.EntryGotos = EntryGotos;
		Context.EntryFlags = EntryFlags;
		Context.EntryCustomFlags = EntryCustomFlags;
		Context.EntryFlagInfos = GetEntryFlagInfos();
		Context.EntryKeys.SetNum(EntryIds.Num());
		for (int32 Entry = 0; Entry < EntryIds.Num(); ++Entry)
		{
			FString KeyError;
			if (IsKeyedEntry(Entry) && LayoutContext.IsValid() && LayoutContext->Commands && EntryRows.IsValidIndex(Entry) && EntryRows[Entry].Statements.Num() > 0
				&& !Bango::FindEntryCommandTextKey(EntryRows[Entry].Statements[0].Text, *LayoutContext->Commands, Context.EntryKeys[Entry], KeyError))
			{
				Context.EntryKeys[Entry].Reset();
			}
		}
		Context.SetEntrySlot = [WeakNode](int32 Entry, int32 Slot, FString& OutError)
		{
			UBangoEdGraphNode* Node = WeakNode.Get();
			return Node ? Node->SetEntrySlot(Entry, Slot, OutError) : false;
		};
		Context.SetEntryGoto = [WeakNode](int32 Entry, const FString& Label, FString& OutError)
		{
			UBangoEdGraphNode* Node = WeakNode.Get();
			return Node ? Node->SetEntryGoto(Entry, Label, OutError) : false;
		};
		Context.SetEntryFlag = [WeakNode](int32 Entry, uint8 Flag, bool bOn, FString& OutError)
		{
			UBangoEdGraphNode* Node = WeakNode.Get();
			return Node ? Node->SetEntryFlag(Entry, Flag, bOn, OutError) : false;
		};
		Context.SetEntryCustomFlag = [WeakNode](int32 Entry, const FString& Name, bool bOn, FString& OutError)
		{
			UBangoEdGraphNode* Node = WeakNode.Get();
			return Node ? Node->SetEntryCustomFlag(Entry, Name, bOn, OutError) : false;
		};
		Context.bHasEntryDebug = bHasEntryDebug;
		Context.DebugEntryPassed = DebugEntryPassed;
		Context.DebugRunningEntry = DebugRunningEntry;
		Context.RemoveEntry = [WeakNode](int32 Entry) { if (UBangoEdGraphNode* Node = WeakNode.Get()) { Node->RemoveSwitchCase(Entry); } };
		Context.MoveEntry = [WeakNode](int32 Entry, int32 Delta) { if (UBangoEdGraphNode* Node = WeakNode.Get()) { Node->MoveEntry(Entry, Delta); } };
		Context.SetEntryDisabled = [WeakNode](int32 Entry, bool bOff) { if (UBangoEdGraphNode* Node = WeakNode.Get()) { Node->SetEntryDisabled(Entry, bOff); } };
		Context.AddEntry = [WeakNode]() { if (UBangoEdGraphNode* Node = WeakNode.Get()) { Node->AddSwitchCase(); } };
		Context.SetMenuTarget = [WeakNode](int32 Entry, int32 Statement)
		{
			if (UBangoEdGraphNode* Node = WeakNode.Get())
			{
				Node->MenuTargetEntry = Entry;
				Node->MenuTargetStatement = Statement;
			}
		};
		Context.MoveEntryStatementToNode = [WeakNode](int32 FromEntry, int32 FromIndex, UEdGraphNode* ToNode, int32 ToEntry, int32 ToIndex, FString& OutError)
		{
			UBangoEdGraphNode* Node = WeakNode.Get();
			if (!Node)
			{
				OutError = TEXT("The node is gone.");
				return false;
			}
			return Node->MoveEntryStatementToNode(FromEntry, FromIndex, Cast<UBangoEdGraphNode>(ToNode), ToEntry, ToIndex, OutError);
		};
		Context.MoveEntryToNode = [WeakNode](int32 Entry, UEdGraphNode* ToNode, int32 ToEntry, FString& OutError)
		{
			UBangoEdGraphNode* Node = WeakNode.Get();
			if (!Node)
			{
				OutError = TEXT("The node is gone.");
				return false;
			}
			return Node->MoveEntryToNode(Entry, Cast<UBangoEdGraphNode>(ToNode), ToEntry, OutError);
		};
		Context.AddDefaultEntry = [WeakNode]() { if (UBangoEdGraphNode* Node = WeakNode.Get(); Node && Node->CanAddDefaultEntry()) { Node->AddDefaultEntry(); } };
		// A command that keeps its default itself adds it with no button.
		Context.bCanAddDefaultEntry = CanAddDefaultEntry() && !AddsDefaultItself();
		Context.bAddsDefaultItself = AddsDefaultItself();
		const EBangoDefaultProblem DefaultProblem = GetDefaultProblem(Context.DefaultProblem);
		Context.bDefaultUnreachable = DefaultProblem == EBangoDefaultProblem::Unreachable;
		Context.bDefaultMissing = DefaultProblem == EBangoDefaultProblem::Missing;

		// The statements of entries drawn in their rows, each told about as a node of its own would be.
		Context.EntryDrawsStatements.Init(false, CaseValues.Num());
		Context.EntryStatements.SetNum(CaseValues.Num());
		for (int32 Entry = 0; Entry < CaseValues.Num(); ++Entry)
		{
			if (!IsEntryInRow(Entry))
			{
				continue;
			}
			Context.EntryDrawsStatements[Entry] = true;
			for (int32 Index = 0; Index < EntryRows[Entry].Statements.Num(); ++Index)
			{
				const FBangoEdStatement& Statement = EntryRows[Entry].Statements[Index];
				const TSharedPtr<FBangoNodeDecoratorContext> StatementContext = MakeShared<FBangoNodeDecoratorContext>();
				StatementContext->CommandName = Statement.Layout.CallName;
				StatementContext->Layout = &Statement.Layout;
				StatementContext->NodeText = Statement.Text;
				StatementContext->bBlock = Statement.HasBlock();
				StatementContext->bDisabled = Statement.bDisabled;
				StatementContext->Comment = Statement.Comment;
				StatementContext->ErrorMessage = Statement.ErrorMessage;
				StatementContext->GraphNode = const_cast<UBangoEdGraphNode*>(this);
				StatementContext->SetFieldValue = [WeakNode, Entry, Index](int32 FieldIndex, const FString& Value, FString& OutError)
				{
					UBangoEdGraphNode* Node = WeakNode.Get();
					if (!Node)
					{
						OutError = TEXT("The node is gone.");
						return false;
					}
					if (!Node->SetStatementFieldValue(Entry, Index, FieldIndex, Value, OutError))
					{
						return false;
					}
					if (UEdGraph* Graph = Node->GetGraph())
					{
						Graph->NotifyNodeChanged(Node);
					}
					return true;
				};
				StatementContext->SetNodeText = [WeakNode, Entry, Index](const FString& NewText, FString& OutError)
				{
					UBangoEdGraphNode* Node = WeakNode.Get();
					if (!Node)
					{
						OutError = TEXT("The node is gone.");
						return false;
					}
					if (!Node->SetEntryStatementText(Entry, Index, NewText, OutError))
					{
						return false;
					}
					if (UEdGraph* Graph = Node->GetGraph())
					{
						Graph->NotifyNodeChanged(Node);
					}
					return true;
				};
				Context.EntryStatements[Entry].Add(StatementContext);
			}
		}
		Context.InsertEntryStatement = [WeakNode](int32 Entry, int32 Index, const FString& Statement, FString& OutError)
		{
			UBangoEdGraphNode* Node = WeakNode.Get();
			return Node ? Node->InsertEntryStatement(Entry, Index, Statement, OutError) : false;
		};
		Context.RemoveEntryStatement = [WeakNode](int32 Entry, int32 Index, FString& OutError)
		{
			UBangoEdGraphNode* Node = WeakNode.Get();
			return Node ? Node->RemoveEntryStatement(Entry, Index, OutError) : false;
		};
		Context.MoveEntryStatement = [WeakNode](int32 FromEntry, int32 FromIndex, int32 ToEntry, int32 ToIndex, FString& OutError)
		{
			UBangoEdGraphNode* Node = WeakNode.Get();
			return Node ? Node->MoveEntryStatement(FromEntry, FromIndex, ToEntry, ToIndex, OutError) : false;
		};
		Context.SetEntryStatementDisabled = [WeakNode](int32 Entry, int32 Index, bool bOff, FString& OutError)
		{
			UBangoEdGraphNode* Node = WeakNode.Get();
			return Node ? Node->SetEntryStatementDisabled(Entry, Index, bOff, OutError) : false;
		};
		Context.DebugStatementEntry = DebugStatementEntry;
		Context.DebugStatementIndex = DebugStatementIndex;
		Context.FocusStatementEntry = FocusStatementEntry;
		Context.FocusStatementIndex = FocusStatementIndex;
	}
	return Context;
}

FSlateIcon UBangoEdGraphNode::GetIconAndTint(FLinearColor& OutColor) const
{
	if (const TSharedPtr<IBangoNodeDecorator> Decorator = GetNodeDecorator())
	{
		const FSlateIcon Icon = Decorator->GetTitleIcon(MakeDecoratorContext(), OutColor);
		if (Icon.IsSet())
		{
			return Icon;
		}
	}
	return Super::GetIconAndTint(OutColor);
}

bool UBangoEdGraphNode::ShowPaletteIconOnNode() const
{
	if (const TSharedPtr<IBangoNodeDecorator> Decorator = GetNodeDecorator())
	{
		FLinearColor Tint;
		return Decorator->GetTitleIcon(MakeDecoratorContext(), Tint).IsSet();
	}
	return false;
}

FText UBangoEdGraphNode::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	if (const TSharedPtr<IBangoNodeDecorator> Decorator = GetNodeDecorator())
	{
		const TOptional<FText> Title = Decorator->GetTitle(MakeDecoratorContext());
		if (Title.IsSet())
		{
			return Title.GetValue();
		}
	}
	if (!Layout.Title.IsEmpty())
	{
		return FText::FromString(Layout.Title);
	}
	return FText::FromString(IsEntry() ? FString(bInFunctionGraph ? TEXT("Function") : TEXT("Script Start")) : Bango::GetGraphNodeKindName(GetKind()));
}

FLinearColor UBangoEdGraphNode::GetNodeTitleColor() const
{
	if (const TSharedPtr<IBangoNodeDecorator> Decorator = GetNodeDecorator())
	{
		const TOptional<FLinearColor> Color = Decorator->GetTitleColor(MakeDecoratorContext());
		if (Color.IsSet())
		{
			return Color.GetValue();
		}
	}
	switch (Layout.Style)
	{
	case EBangoNodeStyle::ScriptEntry:
	case EBangoNodeStyle::FunctionEntry:  return FLinearColor(0.75f, 0.05f, 0.05f);   // like Blueprint events
	case EBangoNodeStyle::Command:        return FLinearColor(0.10f, 0.35f, 0.75f);   // like Blueprint function calls
	case EBangoNodeStyle::ScriptFunction: return FLinearColor(0.10f, 0.45f, 0.55f);   // a calmer blue for this script's own functions
	default: break;
	}

	switch (GetKind())
	{
	case EBangoGraphNodeKind::Call:
	case EBangoGraphNodeKind::BlockCall: return FLinearColor(0.10f, 0.35f, 0.75f);
	case EBangoGraphNodeKind::Assign:
	case EBangoGraphNodeKind::IncDec:
	case EBangoGraphNodeKind::Local:
	case EBangoGraphNodeKind::Global:   return FLinearColor(0.15f, 0.50f, 0.20f);
	case EBangoGraphNodeKind::If:
	case EBangoGraphNodeKind::While:
	case EBangoGraphNodeKind::For:
	case EBangoGraphNodeKind::ForEach:
	case EBangoGraphNodeKind::Sequence:
	case EBangoGraphNodeKind::Switch:
	case EBangoGraphNodeKind::Spawn:
	case EBangoGraphNodeKind::WaitUntil: return FLinearColor(0.35f, 0.35f, 0.35f);  // like Blueprint flow control
	case EBangoGraphNodeKind::Label:
	case EBangoGraphNodeKind::Goto:     return FLinearColor(0.45f, 0.20f, 0.60f);
	case EBangoGraphNodeKind::Section:
	case EBangoGraphNodeKind::Visit:    return FLinearColor(0.10f, 0.45f, 0.45f); // sections, apart from labels
	case EBangoGraphNodeKind::Break:
	case EBangoGraphNodeKind::Continue:
	case EBangoGraphNodeKind::Done:
	case EBangoGraphNodeKind::Return:   return FLinearColor(0.55f, 0.35f, 0.10f);
	default: break;
	}
	return FLinearColor::Gray;
}

bool UBangoEdGraphNode::ShouldDrawNodeAsControlPointOnly(int32& OutInputPinIndex, int32& OutOutputPinIndex) const
{
	if (!IsReroute() && !IsCompactJump())
	{
		return false;
	}
	// AllocateDefaultPins makes In first, then Next (a reroute, a label and a goto have no branches). A compact label's
	// or goto's knot is drawn as a reroute's is, and dragging from it picks the side as a reroute's does.
	OutInputPinIndex = 0;
	OutOutputPinIndex = 1;
	return Pins.Num() == 2;
}

FText UBangoEdGraphNode::GetTooltipText() const
{
	if (IsEntry())
	{
		return bInFunctionGraph
			? LOCTEXT("FunctionEntryTooltip", "Where the function starts (node 0).")
			: LOCTEXT("ScriptEntryTooltip", "Where the script starts (node 0). Shows the script's parameters.");
	}
	const FText Id = FText::Format(LOCTEXT("NodeId", "Node {0}"), FText::AsNumber(NodeID));
	if (const TSharedPtr<IBangoNodeDecorator> Decorator = GetNodeDecorator())
	{
		const TOptional<FText> Tooltip = Decorator->GetTooltip(MakeDecoratorContext());
		if (Tooltip.IsSet())
		{
			return FText::Format(LOCTEXT("DecoratedTooltip", "{0}\n\n{1}"), Tooltip.GetValue(), Id);
		}
	}
	if (!Layout.Description.IsEmpty())
	{
		return FText::Format(LOCTEXT("DescribedTooltip", "{0}\n\n{1}"), FText::FromString(Layout.Description), Id);
	}
	return Id;
}

FText UBangoEdGraphNode::GetPinDisplayName(const UEdGraphPin* Pin) const
{
	if (!Pin)
	{
		return FText::GetEmpty();
	}
	if (Pin->PinName == NextPinName)
	{
		return FText::FromString(Bango::GetGraphNodeNextName(GetKind()));
	}
	if (HasCaseRows())
	{
		// A case's values (an entry's condition) are in the box beside its pin, and Default has a box saying so, so
		// these pins have no names.
		return FText::GetEmpty();
	}
	for (int32 Branch = 0; Branch < GetBranchCount(); ++Branch)
	{
		if (Pin->PinName == GetBranchPinName(Branch))
		{
			return FText::FromString(Bango::GetGraphNodeBranchName(GetKind(), Branch));
		}
	}
	return FText::GetEmpty(); // the exec input has no label
}

#undef LOCTEXT_NAMESPACE
