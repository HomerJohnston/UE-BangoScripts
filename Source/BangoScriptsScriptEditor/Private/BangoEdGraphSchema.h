#pragma once

#include "CoreMinimal.h"
#include "EdGraph/EdGraphSchema.h"
#include "BangoEdGraphSchema.generated.h"

/**
 * An add-node menu entry (right-click on the graph, or drag a wire off a pin and let go): makes one node.
 * Dragged off a pin, the new node is wired to it; if that pin already had a wire, the node goes in the middle.
 */
USTRUCT()
struct FBangoSchemaAction_NewNode : public FEdGraphSchemaAction
{
	GENERATED_BODY()

	static FName StaticGetTypeId() { static FName Type(TEXT("FBangoSchemaAction_NewNode")); return Type; }
	virtual FName GetTypeId() const override { return StaticGetTypeId(); }

	FBangoSchemaAction_NewNode() = default;
	FBangoSchemaAction_NewNode(FText InCategory, FText InMenuDesc, FText InToolTip, FText InKeywords, uint8 InKind, const FString& InText)
		: FEdGraphSchemaAction(MoveTemp(InCategory), MoveTemp(InMenuDesc), MoveTemp(InToolTip), 0, MoveTemp(InKeywords))
		, Kind(InKind)
		, Text(InText)
	{
	}

	/** EBangoGraphNodeKind of the new node, and its text (see FBangoNodeMenuEntry). */
	uint8 Kind = 0;
	FString Text;

	//~ Begin FEdGraphSchemaAction
	using FEdGraphSchemaAction::PerformAction; // the many-pins form, which calls this one with the first pin
	virtual UEdGraphNode* PerformAction(UEdGraph* ParentGraph, UEdGraphPin* FromPin, const FVector2f& Location, bool bSelectNewNode = true) override;
	//~ End FEdGraphSchemaAction
};

/** Graph rules for Bango script graphs: exec wires only, one wire per pin. */
UCLASS()
class UBangoEdGraphSchema : public UEdGraphSchema
{
	GENERATED_BODY()

public:
	/** The only pin category: Bango graphs have no data pins (expressions are text inside nodes). */
	static const FName PC_BangoExec;

	//~ Begin UEdGraphSchema
	virtual const FPinConnectionResponse CanCreateConnection(const UEdGraphPin* PinA, const UEdGraphPin* PinB) const override;
	/**
	 * Dropped on an input's pin, a wire is an ordinary wire (replacing the one there, as each input has one). Dropped on
	 * its label badge (IsBadgeDrop), the output jumps to the node's label instead (its Then jump, or a compact Go To node
	 * on a pin that can't carry one), giving the node an automatic badge (`_001`) if it has none; a wire already into
	 * it stays. An entry's pin always jumps (UBangoEdGraphNode::JumpEntryTo).
	 */
	virtual bool TryCreateConnection(UEdGraphPin* PinA, UEdGraphPin* PinB) const override;
	virtual FLinearColor GetPinTypeColor(const FEdGraphPinType& PinType) const override;
	virtual bool ShouldHidePinDefaultValue(UEdGraphPin* Pin) const override { return true; }
	/**
	 * False, as Blueprint's: a change to the graph updates only what it names (NotifyNodeChanged rebuilds that one
	 * node's widget, an added or removed node adds or removes its own). The default, true, has the graph panel throw
	 * away every node widget on any change and make them again a frame later, so the whole graph flashes.
	 */
	virtual bool ShouldAlwaysPurgeOnModification() const override { return false; }

	/**
	 * The graph editor calls these without opening an undo transaction (Alt-click on a pin, "Break This Link",
	 * "Break Link To...", Alt-click on a wire): each schema opens its own, as Blueprint's does.
	 */
	virtual void BreakPinLinks(UEdGraphPin& TargetPin, bool bSendsNodeNotifcation) const override;
	virtual void BreakSinglePinLink(UEdGraphPin* SourcePin, UEdGraphPin* TargetPin) const override;

	/** The add-node menu: every node Bango::GetNodeMenuEntries offers, by category. */
	virtual void GetGraphContextActions(FGraphContextMenuBuilder& ContextMenuBuilder) const override;

	/** Double-clicking a wire puts a reroute node on it there, like in Blueprint. */
	virtual void OnPinConnectionDoubleCicked(UEdGraphPin* PinA, UEdGraphPin* PinB, const FVector2f& GraphPosition) const override;
	//~ End UEdGraphSchema

	/**
	 * Set by SBangoGraphPin while a dragged wire is over an input's label badge (null when it's over the pin, or
	 * anywhere else): CanCreateConnection and TryCreateConnection then make a jump to the label, not a wire.
	 */
	static void SetBadgeDropPin(const UEdGraphPin* Pin);
	/** Whether a wire dragged to InputPin is over its label badge (SetBadgeDropPin), during a drag. */
	static bool IsBadgeDrop(const UEdGraphPin* InputPin);

	/** How a wire from OutputPin dropped on a label badge jumps there. */
	enum class EBadgeJump : uint8
	{
		/** The node's Then pin carries the jump: `statement -> label;`. */
		ThenJump,
		/** A Go To node's own label is filled in. */
		FillGoto,
		/** Any other pin (not the node's end: an If's Then or Else, a loop's Do, ...): a full Go To node after it, to an explicit label (`L001`). */
		GotoNode,
	};
	static EBadgeJump GetBadgeJump(const UEdGraphPin* OutputPin);

private:
	static const UEdGraphPin* BadgeDropPin;
};
