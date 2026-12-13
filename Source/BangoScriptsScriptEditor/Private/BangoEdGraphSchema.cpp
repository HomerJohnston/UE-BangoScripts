#include "BangoEdGraphSchema.h"

#include "BangoEdGraphNode.h"
#include "BangoGraph.h"
#include "BangoGraphMenu.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "ScopedTransaction.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(BangoEdGraphSchema)

#define LOCTEXT_NAMESPACE "BangoEdGraphSchema"

const FName UBangoEdGraphSchema::PC_BangoExec(TEXT("BangoExec"));

/** True if following output wires from From reaches Target. */
static bool LeadsTo(const UEdGraphNode* From, const UEdGraphNode* Target)
{
	TArray<const UEdGraphNode*> Stack;
	TSet<const UEdGraphNode*> Seen;
	Stack.Add(From);
	while (Stack.Num() > 0)
	{
		const UEdGraphNode* Node = Stack.Pop();
		if (!Node || Seen.Contains(Node))
		{
			continue;
		}
		if (Node == Target)
		{
			return true;
		}
		Seen.Add(Node);
		for (const UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && Pin->Direction == EGPD_Output)
			{
				for (const UEdGraphPin* Linked : Pin->LinkedTo)
				{
					if (Linked)
					{
						Stack.Add(Linked->GetOwningNode());
					}
				}
			}
		}
	}
	return false;
}

const FPinConnectionResponse UBangoEdGraphSchema::CanCreateConnection(const UEdGraphPin* PinA, const UEdGraphPin* PinB) const
{
	if (!PinA || !PinB || PinA->GetOwningNode() == PinB->GetOwningNode())
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("SameNode", "Both pins are on the same node."));
	}

	const UEdGraphPin* InputPin = nullptr;
	const UEdGraphPin* OutputPin = nullptr;
	if (!CategorizePinsByDirection(PinA, PinB, InputPin, OutputPin))
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("Directions", "Connect an output to an input."));
	}

	// An entry drawn in its row: wiring its pin makes the entry jump there (-> label), drawn as a wire. Any number of
	// them can go into one input, beside an ordinary wire.
	if (const UBangoEdGraphNode* Owner = Cast<UBangoEdGraphNode>(OutputPin->GetOwningNode()); Owner && Owner->IsEntryJumpPin(OutputPin))
	{
		const UBangoEdGraphNode* Into = Cast<UBangoEdGraphNode>(InputPin->GetOwningNode());
		const FString Label = !Into ? FString() : Into->GetKind() == EBangoGraphNodeKind::Label ? Into->Text.TrimStartAndEnd()
			: Into->CanHaveLabelBadge() ? Into->InLabel.TrimStartAndEnd() : FString();
		if (!Into || (Into->GetKind() == EBangoGraphNodeKind::Label ? Label.IsEmpty() : !Into->CanHaveLabelBadge()))
		{
			return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("EntryJumpNowhere", "An entry goes on by jumping (-> label), and this node can't have a label."));
		}
		return FPinConnectionResponse(CONNECT_RESPONSE_MAKE, Label.IsEmpty()
			? LOCTEXT("EntryJumpHint", "The entry goes on here (it jumps to this node, -> label)")
			: FText::Format(LOCTEXT("EntryJumpNamedHint", "The entry goes on here: -> {0}"), FText::FromString(Label)));
	}

	// Dropped on the input's label badge (not its pin): a jump to the node's label, no wire (so no loop either). The
	// output's own wire comes off, as it jumps.
	const bool bBreakOutput = OutputPin->LinkedTo.Num() > 0;
	const UBangoEdGraphNode* InputNode = Cast<UBangoEdGraphNode>(InputPin->GetOwningNode());
	if (InputNode && InputNode->CanHaveLabelBadge() && IsBadgeDrop(InputPin))
	{
		const FString Badge = InputNode->InLabel.TrimStartAndEnd();
		// From a Go To node: its label is filled in (its wires stay).
		const UBangoEdGraphNode* OutputNode = Cast<UBangoEdGraphNode>(OutputPin->GetOwningNode());
		if (OutputNode && OutputNode->GetKind() == EBangoGraphNodeKind::Goto && OutputPin == OutputNode->GetNextPin())
		{
			return FPinConnectionResponse(CONNECT_RESPONSE_MAKE, Badge.IsEmpty()
				? LOCTEXT("GotoNewBadgeHint", "Go to here: gives this node a label (goto _001;)")
				: FText::Format(LOCTEXT("GotoBadgeHint", "Go to its label: goto {0};"), FText::FromString(Badge)));
		}
		const EBadgeJump How = GetBadgeJump(OutputPin);
		if (How == EBadgeJump::GotoNode)
		{
			// A pin that isn't the node's end (an If's Then or Else, a loop's Do, ...): a full Go To node after it, to
			// an explicit label (an automatic one is renamed).
			return FPinConnectionResponse(bBreakOutput ? (OutputPin == PinA ? CONNECT_RESPONSE_BREAK_OTHERS_A : CONNECT_RESPONSE_BREAK_OTHERS_B) : CONNECT_RESPONSE_MAKE,
				Badge.IsEmpty() || Bango::IsAutoLabelName(Badge)
					? LOCTEXT("GotoNodeNewLabelHint", "Add a Go To node here, to a label on this node (goto L001;)")
					: FText::Format(LOCTEXT("GotoNodeHint", "Add a Go To node here, to its label: goto {0};"), FText::FromString(Badge)));
		}
		return FPinConnectionResponse(bBreakOutput ? (OutputPin == PinA ? CONNECT_RESPONSE_BREAK_OTHERS_A : CONNECT_RESPONSE_BREAK_OTHERS_B) : CONNECT_RESPONSE_MAKE,
			Badge.IsEmpty() ? LOCTEXT("JumpToNewBadgeHint", "Jump here: gives this node a label (-> _001)")
				: FText::Format(LOCTEXT("JumpToBadgeHint", "Jump to its label: -> {0}"), FText::FromString(Badge)));
	}

	// Wires can't go round in a circle: that's what loops and goto are for.
	if (LeadsTo(InputPin->GetOwningNode(), OutputPin->GetOwningNode()))
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("Loop", "Wires can't form a loop. Use a While, For or For Each node, or a Go To, to repeat."));
	}

	// Each pin has at most one wire: a new wire replaces the old ones on both ends.
	// (To jump there instead, drop it on the input's label badge, above.)
	const bool bBreakInput = InputPin->LinkedTo.Num() > 0;
	if (bBreakInput && bBreakOutput)
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_BREAK_OTHERS_AB, LOCTEXT("ReplaceBoth", "Replace the existing wires"));
	}
	if (bBreakInput || bBreakOutput)
	{
		const bool bBreakA = (bBreakInput && InputPin == PinA) || (bBreakOutput && OutputPin == PinA);
		return FPinConnectionResponse(bBreakA ? CONNECT_RESPONSE_BREAK_OTHERS_A : CONNECT_RESPONSE_BREAK_OTHERS_B, LOCTEXT("Replace", "Replace the existing wire"));
	}
	return FPinConnectionResponse(CONNECT_RESPONSE_MAKE, FText::GetEmpty());
}

bool UBangoEdGraphSchema::TryCreateConnection(UEdGraphPin* PinA, UEdGraphPin* PinB) const
{
	UEdGraphPin* InputPin = nullptr;
	UEdGraphPin* OutputPin = nullptr;
	// (Already wired together: nothing to do, unless it's dropped on the badge, which turns the wire into a jump.)
	if (!PinA || !PinB || !CategorizePinsByDirection(PinA, PinB, InputPin, OutputPin)
		|| (InputPin->LinkedTo.Contains(OutputPin) && !IsBadgeDrop(InputPin)))
	{
		SetBadgeDropPin(nullptr);
		return Super::TryCreateConnection(PinA, PinB);
	}
	UBangoEdGraphNode* Target = Cast<UBangoEdGraphNode>(InputPin->GetOwningNode());
	UEdGraph* Graph = Target ? Target->GetGraph() : nullptr;
	// An entry's pin (drawn in its row): the entry jumps to the node, no wire.
	int32 JumpingEntry = INDEX_NONE;
	UBangoEdGraphNode* EntryOwner = Cast<UBangoEdGraphNode>(OutputPin->GetOwningNode());
	if (EntryOwner && EntryOwner->IsEntryJumpPin(OutputPin, &JumpingEntry))
	{
		if (!Graph || CanCreateConnection(PinA, PinB).Response == CONNECT_RESPONSE_DISALLOW)
		{
			return false;
		}
		const FScopedTransaction Transaction(LOCTEXT("EntryJump", "Wire Entry"));
		Graph->Modify();
		return EntryOwner->JumpEntryTo(JumpingEntry, Target);
	}
	// Dropped on the pin: an ordinary wire. On its label badge: a jump to the node's label.
	// (Asked while the badge drop is still set: as a plain wire it may be refused, a loop say, where a jump is fine.)
	const bool bOnBadge = IsBadgeDrop(InputPin) && Target && Target->CanHaveLabelBadge()
		&& CanCreateConnection(PinA, PinB).Response != CONNECT_RESPONSE_DISALLOW;
	SetBadgeDropPin(nullptr); // used up
	if (!Graph || !bOnBadge)
	{
		return Super::TryCreateConnection(PinA, PinB);
	}

	const FString Existing = Target->InLabel.TrimStartAndEnd();
	const FScopedTransaction Transaction(LOCTEXT("JumpToBadge", "Jump to Label"));
	Graph->Modify();
	Target->Modify();
	FString Name = Existing;
	if (GetBadgeJump(OutputPin) == EBadgeJump::GotoNode && (Existing.IsEmpty() || Bango::IsAutoLabelName(Existing)))
	{
		// A full Go To node comes after the pin: its label is an explicit one (`L001`), and an automatic one the node
		// had is renamed to it, with every jump to it.
		Name = UBangoEdGraphNode::MakeExplicitLabelName(Graph);
		if (!Existing.IsEmpty())
		{
			UBangoEdGraphNode::RenameLabelInGraph(Graph, Existing, Name);
		}
	}
	else if (Name.IsEmpty())
	{
		Name = UBangoEdGraphNode::MakeAutoLabelName(Graph);
	}
	Target->InLabel = Name;
	// The output jumps to the label; a wire already into the input stays (a label in the middle of a chain is fine).
	TArray<UEdGraphPin*> Froms;
	Froms.Add(OutputPin);
	for (UEdGraphPin* From : Froms)
	{
		UBangoEdGraphNode* Source = From ? Cast<UBangoEdGraphNode>(From->GetOwningNode()) : nullptr;
		if (!Source)
		{
			continue;
		}
		Source->Modify();
		if (Source->GetKind() == EBangoGraphNodeKind::Goto && From == Source->GetNextPin())
		{
			// A Go To node already jumps: it goes there instead (its own label filled in), and its wires stay.
			const FString OldLabel = Source->Text.TrimStartAndEnd();
			Source->Text = Name;
			Source->UpdateLayout();
			Graph->NotifyNodeChanged(Source); // built again (a compact goto, or one that becomes one)
			if (!OldLabel.Equals(Name, ESearchCase::CaseSensitive))
			{
				UBangoEdGraphNode::RemoveUnusedAutoBadge(Graph, OldLabel);
			}
			continue;
		}
		// Its wire comes off (the new one's old wire elsewhere too: a pin has one wire, and it now jumps).
		for (UEdGraphPin* Linked : From->LinkedTo)
		{
			if (Linked && Linked->GetOwningNode())
			{
				Linked->GetOwningNode()->Modify();
			}
		}
		From->BreakAllPinLinks(/*bNotifyNodes*/ true);
		if (From == Source->GetNextPin() && Source->CanHaveThenJump())
		{
			// Its Then jumps there.
			Source->ThenGoto = Name;
		}
		else
		{
			// A pin that can't carry a jump: a Go To node on it, just left of the label's node.
			UBangoEdGraphNode* Goto = NewObject<UBangoEdGraphNode>(Graph, NAME_None, RF_Transactional);
			Goto->KindValue = (uint8)EBangoGraphNodeKind::Goto;
			Goto->Text = Name;
			Goto->NodeID = 0;
			Goto->bInFunctionGraph = Target->bInFunctionGraph;
			Goto->LayoutContext = Target->LayoutContext;
			Goto->CreateNewGuid();
			Goto->NodePosX = Target->NodePosX - (Bango::IsAutoLabelName(Name) ? 4 : 14) * BangoGraphGridSize; // a full node is wider
			Goto->NodePosY = Target->NodePosY + 4 * BangoGraphGridSize;
			Goto->UpdateLayout();
			Goto->AllocateDefaultPins();
			Graph->AddNode(Goto, /*bUserAction*/ true, /*bSelectNewNode*/ false);
			if (UEdGraphPin* GotoInput = Goto->GetInputPin())
			{
				From->MakeLinkTo(GotoInput);
			}
		}
		Source->UpdateLayout();
		Graph->NotifyNodeChanged(Source);
	}
	Target->UpdateLayout();
	Graph->NotifyNodeChanged(Target);
	return true;
}

UBangoEdGraphSchema::EBadgeJump UBangoEdGraphSchema::GetBadgeJump(const UEdGraphPin* OutputPin)
{
	const UBangoEdGraphNode* Source = OutputPin ? Cast<UBangoEdGraphNode>(OutputPin->GetOwningNode()) : nullptr;
	if (Source && OutputPin == Source->GetNextPin())
	{
		if (Source->GetKind() == EBangoGraphNodeKind::Goto)
		{
			return EBadgeJump::FillGoto;
		}
		if (Source->CanHaveThenJump())
		{
			return EBadgeJump::ThenJump;
		}
	}
	return EBadgeJump::GotoNode;
}

const UEdGraphPin* UBangoEdGraphSchema::BadgeDropPin = nullptr;

void UBangoEdGraphSchema::SetBadgeDropPin(const UEdGraphPin* Pin)
{
	BadgeDropPin = Pin;
}

bool UBangoEdGraphSchema::IsBadgeDrop(const UEdGraphPin* InputPin)
{
	// Set as the wire is dragged over the pin, and cleared as it leaves, is dropped, or makes its connection.
	return InputPin && InputPin == BadgeDropPin;
}

void UBangoEdGraphSchema::BreakPinLinks(UEdGraphPin& TargetPin, bool bSendsNodeNotifcation) const
{
	// Without a transaction, Modify() on the nodes records nothing, and Ctrl+Z undoes the previous action instead.
	const FScopedTransaction Transaction(LOCTEXT("BreakPinLinks", "Break Pin Links"));
	// A Then pin's jump (`-> label`) is its connection too: breaking its links (Alt+click, Break Link) takes it off,
	// as emptying its tag does.
	UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(TargetPin.GetOwningNodeUnchecked());
	if (Node && &TargetPin == Node->GetNextPin() && !Node->ThenGoto.TrimStartAndEnd().IsEmpty())
	{
		const FString Old = Node->ThenGoto.TrimStartAndEnd();
		Node->Modify();
		Node->ThenGoto.Reset();
		if (UEdGraph* Graph = Node->GetGraph())
		{
			Graph->NotifyNodeChanged(Node);
			UBangoEdGraphNode::RemoveUnusedAutoBadge(Graph, Old); // a wired jump's automatic badge goes with it
		}
	}
	// And a Go To node's label, on its Then pin: `goto Label;` becomes `goto ;`, as emptying its field does.
	if (Node && &TargetPin == Node->GetNextPin() && Node->GetKind() == EBangoGraphNodeKind::Goto && !Node->Text.TrimStartAndEnd().IsEmpty())
	{
		const FString Old = Node->Text.TrimStartAndEnd();
		FString Error;
		if (Node->SetFieldValue(0, FString(), Error))
		{
			if (UEdGraph* Graph = Node->GetGraph())
			{
				Graph->NotifyNodeChanged(Node); // its widget is built again (a compact goto becomes a full one)
				UBangoEdGraphNode::RemoveUnusedAutoBadge(Graph, Old);
			}
		}
	}
	// So is an entry's jump, on its pin (an entry drawn in its row).
	int32 Entry = INDEX_NONE;
	if (Node && Node->IsEntryJumpPin(&TargetPin, &Entry) && Node->EntryGotos.IsValidIndex(Entry) && !Node->EntryGotos[Entry].TrimStartAndEnd().IsEmpty())
	{
		const FString Old = Node->EntryGotos[Entry].TrimStartAndEnd();
		Node->Modify();
		Node->EntryGotos[Entry].Reset();
		Node->UpdateLayout();
		if (UEdGraph* Graph = Node->GetGraph())
		{
			Graph->NotifyNodeChanged(Node);
			UBangoEdGraphNode::RemoveUnusedAutoBadge(Graph, Old);
		}
	}
	// On an input pin, the jumps into it (Then jumps, entries' `->` and Go To nodes, to its label: its badge, or the
	// Label node's name, automatic or not) are its connections too: breaking its links takes them all off (a Go To
	// node's label is emptied), and an automatic badge goes, as nothing jumps to it any more.
	UEdGraph* JumpGraph = Node ? Node->GetGraph() : nullptr;
	const FString JumpLabel = Node && JumpGraph && &TargetPin == Node->GetInputPin() ? Node->GetLabelName().TrimStartAndEnd() : FString();
	if (!JumpLabel.IsEmpty())
	{
		for (UEdGraphNode* EachNode : JumpGraph->Nodes)
		{
			UBangoEdGraphNode* Jumper = Cast<UBangoEdGraphNode>(EachNode);
			if (!Jumper)
			{
				continue;
			}
			bool bChanged = false;
			if (Jumper->GetKind() == EBangoGraphNodeKind::Goto && Jumper->Text.TrimStartAndEnd().Equals(JumpLabel, ESearchCase::CaseSensitive))
			{
				Jumper->Modify();
				Jumper->Text.Reset(); // `goto ;` (a compact one becomes a full node)
				bChanged = true;
			}
			if (Jumper->ThenGoto.TrimStartAndEnd().Equals(JumpLabel, ESearchCase::CaseSensitive))
			{
				Jumper->Modify();
				Jumper->ThenGoto.Reset();
				bChanged = true;
			}
			for (int32 EntryIndex = 0; EntryIndex < Jumper->EntryGotos.Num(); ++EntryIndex)
			{
				if (Jumper->EntryGotos[EntryIndex].TrimStartAndEnd().Equals(JumpLabel, ESearchCase::CaseSensitive))
				{
					Jumper->Modify();
					Jumper->EntryGotos[EntryIndex].Reset();
					bChanged = true;
				}
			}
			if (bChanged)
			{
				Jumper->UpdateLayout();
				JumpGraph->NotifyNodeChanged(Jumper);
			}
		}
		UBangoEdGraphNode::RemoveUnusedAutoBadge(JumpGraph, JumpLabel);
	}
	Super::BreakPinLinks(TargetPin, bSendsNodeNotifcation);
}

void UBangoEdGraphSchema::BreakSinglePinLink(UEdGraphPin* SourcePin, UEdGraphPin* TargetPin) const
{
	const FScopedTransaction Transaction(LOCTEXT("BreakSinglePinLink", "Break Pin Link"));
	Super::BreakSinglePinLink(SourcePin, TargetPin);
}

void UBangoEdGraphSchema::OnPinConnectionDoubleCicked(UEdGraphPin* PinA, UEdGraphPin* PinB, const FVector2f& GraphPosition) const
{
	UEdGraphPin* OutputPin = nullptr;
	UEdGraphPin* InputPin = nullptr;
	if (!PinA || !PinB || !CategorizePinsByDirection(PinA, PinB, InputPin, OutputPin))
	{
		return;
	}
	const UBangoEdGraphNode* From = Cast<UBangoEdGraphNode>(OutputPin->GetOwningNode());
	UEdGraph* Graph = From ? From->GetGraph() : nullptr;
	if (!Graph)
	{
		return;
	}

	const FScopedTransaction Transaction(LOCTEXT("AddReroute", "Add Reroute Node"));
	Graph->Modify();
	OutputPin->GetOwningNode()->Modify();
	InputPin->GetOwningNode()->Modify();

	// NodeID 0: the editor gives it a free ID the next time it reads the graph (BangoScriptEditor::BuildDocument).
	UBangoEdGraphNode* Reroute = NewObject<UBangoEdGraphNode>(Graph, NAME_None, RF_Transactional);
	Reroute->KindValue = (uint8)EBangoGraphNodeKind::Reroute;
	Reroute->NodeID = 0;
	Reroute->bInFunctionGraph = From->bInFunctionGraph;
	Reroute->LayoutContext = From->LayoutContext;
	Reroute->CreateNewGuid();
	// Centred on the click (a reroute is two grid squares each way), on the grid (positions are saved in whole grid units).
	const FVector2f HalfSize((float)BangoGraphGridSize, (float)BangoGraphGridSize);
	Reroute->NodePosX = FMath::RoundToInt((GraphPosition.X - HalfSize.X) / BangoGraphGridSize) * BangoGraphGridSize;
	Reroute->NodePosY = FMath::RoundToInt((GraphPosition.Y - HalfSize.Y) / BangoGraphGridSize) * BangoGraphGridSize;
	Reroute->UpdateLayout();
	Reroute->AllocateDefaultPins();
	Graph->AddNode(Reroute, /*bUserAction*/ true, /*bSelectNewNode*/ false);

	OutputPin->BreakLinkTo(InputPin);
	OutputPin->MakeLinkTo(Reroute->GetInputPin());
	Reroute->GetNextPin()->MakeLinkTo(InputPin);
	// AddNode already told the panel to make the reroute's widget, and wires are drawn from the pins: no need to
	// rebuild the whole graph (NotifyGraphChanged() with no action would, and the graph would flash).
}

/** The layout context and graph kind new nodes in Graph get: the same as its other nodes'. */
static const UBangoEdGraphNode* FindAnyBangoNode(const UEdGraph* Graph)
{
	for (const UEdGraphNode* Node : Graph->Nodes)
	{
		if (const UBangoEdGraphNode* BangoNode = Cast<UBangoEdGraphNode>(Node))
		{
			return BangoNode;
		}
	}
	return nullptr;
}

void UBangoEdGraphSchema::GetGraphContextActions(FGraphContextMenuBuilder& ContextMenuBuilder) const
{
	const UEdGraph* Graph = ContextMenuBuilder.CurrentGraph;
	const UBangoEdGraphNode* Sibling = Graph ? FindAnyBangoNode(Graph) : nullptr;
	if (!Sibling || !Sibling->LayoutContext.IsValid())
	{
		return;
	}

	// The names already used in this graph, so made-up names (like _newInt) don't clash. Names in the script's
	// other graphs that this one can see (globals, parameters) are in the layout context.
	FBangoGraphDocument Names;
	for (const UEdGraphNode* Node : Graph->Nodes)
	{
		if (const UBangoEdGraphNode* BangoNode = Cast<UBangoEdGraphNode>(Node))
		{
			FBangoGraphNode& Copy = Names.Main.Nodes.AddDefaulted_GetRef();
			Copy.Kind = BangoNode->GetKind();
			Copy.Text = BangoNode->Text;
		}
	}

	TArray<FBangoNodeMenuEntry> Entries;
	Bango::GetNodeMenuEntries(Names, *Sibling->LayoutContext, Entries);
	for (const FBangoNodeMenuEntry& Entry : Entries)
	{
		if (Entry.Kind == EBangoGraphNodeKind::Section && Sibling->bInFunctionGraph)
		{
			continue; // sections are only in the script's main graph
		}
		ContextMenuBuilder.AddAction(MakeShared<FBangoSchemaAction_NewNode>(
			FText::FromString(Entry.Category), FText::FromString(Entry.Title), FText::FromString(Entry.Description),
			FText::FromString(Entry.Keywords), (uint8)Entry.Kind, Entry.Text));
	}
}

UEdGraphNode* FBangoSchemaAction_NewNode::PerformAction(UEdGraph* ParentGraph, UEdGraphPin* FromPin, const FVector2f& Location, bool bSelectNewNode)
{
	const UBangoEdGraphNode* Sibling = ParentGraph ? FindAnyBangoNode(ParentGraph) : nullptr;
	if (!Sibling)
	{
		return nullptr;
	}
	if ((EBangoGraphNodeKind)Kind == EBangoGraphNodeKind::Section)
	{
		if (Sibling->bInFunctionGraph)
		{
			return nullptr; // sections are only in the script's main graph
		}
		FromPin = nullptr; // a section's header has no input: nothing is wired to it
	}
	// A node made from a pin is wired to its node, so it's in the same section (=== name ===), wherever it's put.
	UBangoEdGraphNode* FromNode = FromPin ? Cast<UBangoEdGraphNode>(FromPin->GetOwningNodeUnchecked()) : nullptr;
	UBangoEdGraphNode* FromSection = FromNode ? (FromNode->GetKind() == EBangoGraphNodeKind::Section ? FromNode : FromNode->GetSectionNode()) : nullptr;

	const FScopedTransaction Transaction(LOCTEXT("AddNode", "Add Node"));
	ParentGraph->Modify();

	// NodeID 0: the editor gives it a free ID the next time it reads the graph (BangoScriptEditor::BuildDocument).
	// Its fields start empty: it shows errors until they're filled in, rather than running with made-up values.
	UBangoEdGraphNode* Node = NewObject<UBangoEdGraphNode>(ParentGraph, NAME_None, RF_Transactional);
	Node->KindValue = Kind;
	Node->Text = Text;
	Node->LayoutContext = Sibling->LayoutContext;
	Node->FillUniqueIds(/*bReplaceAll*/ false); // an If Once node's `Once()` gets a random free UID (spec section 7, Unique IDs)
	if ((EBangoGraphNodeKind)Kind == EBangoGraphNodeKind::Switch)
	{
		Node->CaseValues.Add(FString()); // a new switch has one case, to be filled in
	}
	if ((EBangoGraphNodeKind)Kind == EBangoGraphNodeKind::BlockCall && Sibling->LayoutContext.IsValid() && Sibling->LayoutContext->Commands)
	{
		// A command that takes entries starts with one `entry:`.
		int32 Paren = INDEX_NONE;
		const FString Name = Text.FindChar(TEXT('('), Paren) ? Text.Left(Paren).TrimStartAndEnd() : Text.TrimStartAndEnd();
		const FBangoCommandSignature* Signature = Sibling->LayoutContext->Commands->FindCommand(Name);
		if (Signature && Signature->bEntries)
		{
			Node->bEntries = true;
			Node->CaseValues.Add(FString());
			Node->EntryDisabled.Add(false);
			Node->EntrySlots.Add(1);
			// Keyed by its text if every command its entries may hold takes its ID so: then no ID.
			bool bKeyed = !Signature->EntriesHoldCommands.IsEmpty();
			for (const FString& Held : Signature->EntriesHoldCommands)
			{
				const FBangoCommandSignature* HeldSignature = Sibling->LayoutContext->Commands->FindCommand(Held);
				bKeyed = bKeyed && HeldSignature && !HeldSignature->EntryIdTextParam.IsEmpty();
			}
			Node->EntryIds.Add(bKeyed ? 0 : Sibling->MakeNewEntryId()); // (this node isn't in the graph yet)
			Node->EntryGotos.Add(FString());
			Node->EntryFlags.Add(bKeyed ? Bango::GraphEntryKeyed : 0);
			Node->EntryCustomFlags.Add(FString());
		}
	}
	Node->NodeID = 0;
	Node->bInFunctionGraph = Sibling->bInFunctionGraph;
	Node->LayoutContext = Sibling->LayoutContext;
	if (Node->CanBeInSection())
	{
		Node->SectionNode = FromSection;
	}
	Node->CreateNewGuid();

	// Dragged off an input, the new node goes to its left, so it doesn't sit on the node it's wired to.
	FVector2f Position = Location;
	if (FromPin && FromPin->Direction == EGPD_Input)
	{
		Position.X -= 256.0f;
	}
	// On the grid (positions are saved in whole grid units).
	Node->NodePosX = FMath::RoundToInt(Position.X / BangoGraphGridSize) * BangoGraphGridSize;
	Node->NodePosY = FMath::RoundToInt(Position.Y / BangoGraphGridSize) * BangoGraphGridSize;
	if (!FromPin && Node->CanBeInSection())
	{
		// Placed from the menu, it joins the section whose box it's put in (spec section 12, Sections).
		Node->SectionNode = UBangoEdGraphNode::FindSectionBoxAt(ParentGraph, FVector2f((float)Node->NodePosX, (float)Node->NodePosY));
	}
	Node->UpdateLayout();
	if (Node->IsEntries())
	{
		// Its entry drawn in its row, if its decorator draws them so.
		Node->EntryRows.SetNum(Node->CaseValues.Num());
		for (int32 Entry = 0; Entry < Node->EntryRows.Num(); ++Entry)
		{
			Node->EntryRows[Entry].bInRow = Node->WouldDrawEntryInRow(Entry);
		}
	}
	Node->AllocateDefaultPins();
	ParentGraph->AddNode(Node, /*bUserAction*/ true, bSelectNewNode);

	// Wire it to the pin it was dragged off. A pin has at most one wire, so if it already had one, the new node
	// goes in the middle: the wire's other end connects to the new node's other side.
	if (FromPin && FromPin->GetOwningNode())
	{
		FromPin->GetOwningNode()->Modify();
		UEdGraphPin* Other = FromPin->LinkedTo.Num() > 0 ? FromPin->LinkedTo[0] : nullptr;
		if (Other && Other->GetOwningNode())
		{
			Other->GetOwningNode()->Modify();
			FromPin->BreakLinkTo(Other);
		}
		UEdGraphPin* NewInput = Node->GetInputPin();
		UEdGraphPin* NewNext = Node->GetNextPin();
		if (FromPin->Direction == EGPD_Output)
		{
			FromPin->MakeLinkTo(NewInput);
			if (Other)
			{
				NewNext->MakeLinkTo(Other);
			}
		}
		else
		{
			NewNext->MakeLinkTo(FromPin);
			if (Other)
			{
				Other->MakeLinkTo(NewInput);
			}
		}
	}
	// AddNode already told the panel to make the node's widget (on the next frame, by when it's wired), and wires
	// are drawn from the pins: no need to rebuild the whole graph, which would make it flash.
	return Node;
}

FLinearColor UBangoEdGraphSchema::GetPinTypeColor(const FEdGraphPinType& PinType) const
{
	return FLinearColor::White;
}

#undef LOCTEXT_NAMESPACE
