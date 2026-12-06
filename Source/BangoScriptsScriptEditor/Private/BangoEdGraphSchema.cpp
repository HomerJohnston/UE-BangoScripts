#include "BangoEdGraphSchema.h"

#include "BangoEdGraphNode.h"
#include "BangoGraph.h"
#include "BangoGraphMenu.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "ScopedTransaction.h"
#include "Misc/MessageDialog.h"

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

	// An entry drawn in its row has no wire of its own: its statements follow it, in the row.
	if (const UBangoEdGraphNode* Owner = Cast<UBangoEdGraphNode>(OutputPin->GetOwningNode()))
	{
		const int32 Entry = Owner->GetCaseOfPin(OutputPin);
		if (Entry != INDEX_NONE && Owner->IsEntryInRow(Entry))
		{
			return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("EntryInRow", "This entry's statements are drawn in its row: add to it there."));
		}
	}

	// Wires can't go round in a circle: that's what loops and goto are for.
	if (LeadsTo(InputPin->GetOwningNode(), OutputPin->GetOwningNode()))
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("Loop", "Wires can't form a loop. Use a While, For or For Each node, or a Go To, to repeat."));
	}

	// Each pin has at most one wire: a new wire replaces the old ones on both ends.
	const bool bBreakInput = InputPin->LinkedTo.Num() > 0;
	const bool bBreakOutput = OutputPin->LinkedTo.Num() > 0;
	// (Into an input that has a wire, TryCreateConnection asks to add a label and merge, where the node can have one.
	// Into a node with a label badge, it makes a jump to the label instead of a wire.)
	const UBangoEdGraphNode* InputNode = Cast<UBangoEdGraphNode>(InputPin->GetOwningNode());
	if (InputNode && InputNode->CanHaveLabelBadge() && !InputNode->InLabel.TrimStartAndEnd().IsEmpty())
	{
		return FPinConnectionResponse(bBreakOutput ? (OutputPin == PinA ? CONNECT_RESPONSE_BREAK_OTHERS_A : CONNECT_RESPONSE_BREAK_OTHERS_B) : CONNECT_RESPONSE_MAKE,
			FText::Format(LOCTEXT("JumpToBadgeHint", "Jump to its label: -> {0}"), FText::FromString(InputNode->InLabel.TrimStartAndEnd())));
	}
	const bool bMerges = bBreakInput && InputNode
		&& (InputNode->CanHaveLabelBadge() || (InputNode->GetKind() == EBangoGraphNodeKind::Label && !InputNode->Text.TrimStartAndEnd().IsEmpty()));
	if (bBreakInput && bBreakOutput)
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_BREAK_OTHERS_AB, bMerges ? LOCTEXT("MergeHereAB", "Add a label here and merge (asks first)") : LOCTEXT("ReplaceBoth", "Replace the existing wires"));
	}
	if (bBreakInput || bBreakOutput)
	{
		const bool bBreakA = (bBreakInput && InputPin == PinA) || (bBreakOutput && OutputPin == PinA);
		return FPinConnectionResponse(bBreakA ? CONNECT_RESPONSE_BREAK_OTHERS_A : CONNECT_RESPONSE_BREAK_OTHERS_B,
			bMerges ? LOCTEXT("MergeHere", "Add a label here and merge (asks first)") : LOCTEXT("Replace", "Replace the existing wire"));
	}
	return FPinConnectionResponse(CONNECT_RESPONSE_MAKE, FText::GetEmpty());
}

bool UBangoEdGraphSchema::TryCreateConnection(UEdGraphPin* PinA, UEdGraphPin* PinB) const
{
	UEdGraphPin* InputPin = nullptr;
	UEdGraphPin* OutputPin = nullptr;
	if (!PinA || !PinB || !CategorizePinsByDirection(PinA, PinB, InputPin, OutputPin) || InputPin->LinkedTo.Contains(OutputPin))
	{
		return Super::TryCreateConnection(PinA, PinB);
	}
	UBangoEdGraphNode* Target = Cast<UBangoEdGraphNode>(InputPin->GetOwningNode());
	UEdGraph* Graph = Target ? Target->GetGraph() : nullptr;
	const bool bIsLabel = Target && Target->GetKind() == EBangoGraphNodeKind::Label && !Target->Text.TrimStartAndEnd().IsEmpty();
	// Into a node with a label badge: a jump to its label, straight away (no wire, no question).
	const bool bHasBadge = Target && Target->CanHaveLabelBadge() && !Target->InLabel.TrimStartAndEnd().IsEmpty();
	if (!Graph || (!bIsLabel && !Target->CanHaveLabelBadge()) || (InputPin->LinkedTo.Num() == 0 && !bHasBadge)
		|| CanCreateConnection(PinA, PinB).Response == CONNECT_RESPONSE_DISALLOW)
	{
		return Super::TryCreateConnection(PinA, PinB);
	}

	// Two wires can't go into one input (the script is written as lines): one of them has to jump there.
	const FString Existing = bIsLabel ? Target->Text.TrimStartAndEnd() : Target->InLabel.TrimStartAndEnd();
	if (!bHasBadge)
	{
		const FText Message = Existing.IsEmpty()
			? LOCTEXT("MergeAsk", "This input already has a wire.\n\nAdd a label to this node and merge? The wire already here, and the new one, both become jumps to the label (-> label).\n\nNo leaves the wires as they are.")
			: FText::Format(LOCTEXT("MergeAskLabel", "This input already has a wire.\n\nMerge? The wire already here, and the new one, both become jumps to its label, {0} (-> {0}).\n\nNo leaves the wires as they are."), FText::FromString(Existing));
		if (FMessageDialog::Open(EAppMsgType::YesNo, Message, LOCTEXT("MergeAskTitle", "Add Label and merge?")) != EAppReturnType::Yes)
		{
			return false;
		}
	}

	const FScopedTransaction Transaction(bHasBadge ? LOCTEXT("JumpToBadge", "Jump to Label") : LOCTEXT("AddLabelAndMerge", "Add Label and Merge"));
	Graph->Modify();
	Target->Modify();
	const FString Name = Existing.IsEmpty() ? UBangoEdGraphNode::MakeAutoLabelName(Graph) : Existing;
	if (!bIsLabel)
	{
		Target->InLabel = Name;
	}
	// Every wire into the input (those there, and the new one) becomes a jump to the label: nothing stays wired in.
	TArray<UEdGraphPin*> Froms = InputPin->LinkedTo;
	Froms.AddUnique(OutputPin);
	for (UEdGraphPin* From : Froms)
	{
		UBangoEdGraphNode* Source = From ? Cast<UBangoEdGraphNode>(From->GetOwningNode()) : nullptr;
		if (!Source)
		{
			continue;
		}
		Source->Modify();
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
			Goto->NodePosX = Target->NodePosX - 4 * BangoGraphGridSize;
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

void UBangoEdGraphSchema::BreakPinLinks(UEdGraphPin& TargetPin, bool bSendsNodeNotifcation) const
{
	// Without a transaction, Modify() on the nodes records nothing, and Ctrl+Z undoes the previous action instead.
	const FScopedTransaction Transaction(LOCTEXT("BreakPinLinks", "Break Pin Links"));
	// A Then pin's jump (`-> label`) is its connection too: breaking its links (Alt+click, Break Link) takes it off,
	// as emptying its tag does.
	UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(TargetPin.GetOwningNodeUnchecked());
	if (Node && &TargetPin == Node->GetNextPin() && !Node->ThenGoto.TrimStartAndEnd().IsEmpty())
	{
		Node->Modify();
		Node->ThenGoto.Reset();
		if (UEdGraph* Graph = Node->GetGraph())
		{
			Graph->NotifyNodeChanged(Node);
		}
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
