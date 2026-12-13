#pragma once

#include "CoreMinimal.h"
#include "Math/Box2D.h"
#include "Containers/Ticker.h"

class SGraphPanel;
class UBangoEdGraphNode;
class UEdGraph;

/**
 * Section boxes (spec section 12, Sections): each section (`=== name ===`) is a box around its Section node and the nodes
 * in it. Nodes join a section when they're let go on its box. A section's nodes stay in it when dragged (its box follows
 * them); with Shift held the box stays still, and nodes let go outside it leave the section.
 */
namespace BangoSectionBoxes
{
	/** How much larger than its nodes' bounds a section's box is, on every side (graph units). */
	constexpr float Margin = 24.0f;

	/** Where Node is (graph units): its position, and its widget's size (a guess without one). */
	FBox2f GetNodeRect(const SGraphPanel& Panel, const UBangoEdGraphNode* Node);

	/**
	 * Each section's box in Panel's graph (graph units, Margin included), by its Section node. While nodes are dragged
	 * (FBangoSectionDrag) with Shift held, the dragged nodes count where they were when Shift went down (the boxes stay
	 * still). bWithoutDragged: leaves the dragged nodes out (where they'd be let go onto). Also keeps each box on its
	 * Section node (UBangoEdGraphNode::SectionBox), unless bWithoutDragged.
	 */
	void GetBoxes(const SGraphPanel& Panel, TMap<UBangoEdGraphNode*, FBox2f>& OutBoxes, bool bWithoutDragged = false);

	/** Where the mouse cursor is in Panel's graph (graph units): what decides which box dragged nodes are let go on. */
	FVector2f GetCursorGraphPosition(const SGraphPanel& Panel);

	/** The section whose box holds Point: of several, the one whose Section node is nearest. Null for none. */
	UBangoEdGraphNode* FindBoxAt(const TMap<UBangoEdGraphNode*, FBox2f>& Boxes, const FVector2f& Point);
}

/** The node drag going on in a script's graph, for joining and leaving sections (one at a time). */
struct FBangoSectionDrag
{
	static FBangoSectionDrag& Get();

	/** A node of a graph panel is pressed (with the left button): the one that will be dragged, if it is. */
	void NotePressed(UBangoEdGraphNode* Node);
	/**
	 * Called by a node's widget as the panel moves it (SBangoGraphNode::MoveTo), before it moves. During a drag, starts
	 * the drag's state, the first time; once let go, applies the section the drop chose, in the panel's move transaction.
	 */
	void OnNodeMoving(SGraphPanel& Panel, UBangoEdGraphNode* Node, bool bMarkDirty);
	/**
	 * The dragged node (Grabbed) was let go (SBangoGraphNode::EndUserInteraction): picks the dragged nodes' section, and,
	 * where they're refused or leave one with Shift held, moves them just out of a box they're on. The change is made when
	 * the panel finishes the move. bIntoEntry: it went into an entry's row instead (nothing changes).
	 */
	void OnDrop(SGraphPanel& Panel, UBangoEdGraphNode* Grabbed, bool bIntoEntry);

	/** Whether Node is being dragged now, by a drag that can change sections. */
	bool IsDragged(const UBangoEdGraphNode* Node) const;
	/** Where Node was when Shift went down (graph units), if it's being dragged with Shift held. */
	const FBox2f* FindFrozenRect(const UBangoEdGraphNode* Node) const;
	/** Whether nodes outside every section are being dragged (the boxes they could join are drawn dashed). */
	bool IsDraggingIntoSections() const;
	/**
	 * Whether the boxes are drawn with thick dashed borders: while nodes outside every section are dragged, or a section's
	 * nodes are dragged with Shift held (to take them out).
	 */
	bool ShowsDashedBoxes() const;
	/** The section the dragged nodes would leave if let go now (drawn red), if any: its nodes, Shift held, the cursor outside its (still) box. */
	UBangoEdGraphNode* FindLeaveSource(const SGraphPanel& Panel) const;
	/** The section the dragged nodes would join if let go now (drawn green), if any: nodes outside every section, over its box, without Shift. */
	UBangoEdGraphNode* FindJoinTarget(const SGraphPanel& Panel) const;

private:
	void Start(SGraphPanel& Panel, UBangoEdGraphNode* Node);
	void Reset();
	void Apply();
	bool Tick(float DeltaTime);
	/** With Shift held, keeps where the dragged nodes are (once); without, forgets it. */
	void UpdateFrozen(const SGraphPanel& Panel);
	/** Moves the dragged nodes just outside the nearest edge of the box (of Boxes) they're most on, if any. */
	void PushOutOfBoxes(SGraphPanel& Panel, const TMap<UBangoEdGraphNode*, FBox2f>& Boxes);

	TWeakPtr<SGraphPanel> Panel;
	TWeakObjectPtr<UEdGraph> Graph;
	TWeakObjectPtr<UBangoEdGraphNode> Pressed;
	TWeakObjectPtr<UBangoEdGraphNode> Grabbed;
	/** The dragged nodes that can be in a section. */
	TArray<TWeakObjectPtr<UBangoEdGraphNode>> Dragged;
	/** With Shift held: where each dragged node was when it went down. */
	TMap<TWeakObjectPtr<UBangoEdGraphNode>, FBox2f> FrozenRects;
	bool bFrozen = false;
	/** Dragging (the button down); let go, waiting for the panel's move transaction (Apply). */
	bool bDragging = false;
	bool bDropped = false;
	/** The section the drop chose (null: the main script's own code). */
	TWeakObjectPtr<UBangoEdGraphNode> DropSection;
	FTSTicker::FDelegateHandle TickerHandle;
};
