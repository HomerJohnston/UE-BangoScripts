#include "BangoSectionBoxes.h"

#include "BangoEdGraphNode.h"
#include "BangoGraph.h"
#include "EdGraph/EdGraph.h"
#include "Framework/Application/SlateApplication.h"
#include "SGraphNode.h"
#include "SGraphPanel.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

FBox2f BangoSectionBoxes::GetNodeRect(const SGraphPanel& Panel, const UBangoEdGraphNode* Node)
{
	const TSharedPtr<SGraphNode> Widget = Panel.GetNodeWidgetFromGuid(Node->NodeGuid);
	FVector2f Size = Widget.IsValid() ? FVector2f(Widget->GetDesiredSize()) : FVector2f::ZeroVector;
	if (Size.X <= 0.0f || Size.Y <= 0.0f)
	{
		Size = FVector2f(96.0f, 48.0f); // not drawn yet
	}
	const FVector2f Min((float)Node->NodePosX, (float)Node->NodePosY);
	return FBox2f(Min, Min + Size);
}

void BangoSectionBoxes::GetBoxes(const SGraphPanel& Panel, TMap<UBangoEdGraphNode*, FBox2f>& OutBoxes, bool bWithoutDragged)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Bango_GetSectionBoxes);
	OutBoxes.Reset();
	const UEdGraph* Graph = Panel.GetGraphObj();
	if (!Graph)
	{
		return;
	}
	// The graph's nodes as a set, so finding each node's section doesn't search them all again.
	TSet<const UEdGraphNode*> GraphNodes;
	GraphNodes.Reserve(Graph->Nodes.Num());
	for (const UEdGraphNode* Each : Graph->Nodes)
	{
		GraphNodes.Add(Each);
	}
	const FBangoSectionDrag& Drag = FBangoSectionDrag::Get();
	for (UEdGraphNode* Each : Graph->Nodes)
	{
		UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(Each);
		if (!Node)
		{
			continue;
		}
		UBangoEdGraphNode* Section = Node->GetKind() == EBangoGraphNodeKind::Section ? Node : Node->GetSectionNode(&GraphNodes);
		if (!Section)
		{
			continue;
		}
		FBox2f& Box = OutBoxes.FindOrAdd(Section, FBox2f(ForceInit));
		if (Node != Section && Drag.IsDragged(Node))
		{
			if (bWithoutDragged)
			{
				continue;
			}
			if (const FBox2f* Frozen = Drag.FindFrozenRect(Node))
			{
				Box += *Frozen;
				continue;
			}
		}
		Box += GetNodeRect(Panel, Node);
	}
	for (TPair<UBangoEdGraphNode*, FBox2f>& Pair : OutBoxes)
	{
		Pair.Value = Pair.Value.ExpandBy(Margin);
		if (!bWithoutDragged)
		{
			Pair.Key->SectionBox = Pair.Value;
		}
	}
}

FVector2f BangoSectionBoxes::GetCursorGraphPosition(const SGraphPanel& Panel)
{
	const FVector2f Local = Panel.GetTickSpaceGeometry().AbsoluteToLocal(FVector2f(FSlateApplication::Get().GetCursorPos()));
	return FVector2f(Panel.PanelCoordToGraphCoord(Local));
}

UBangoEdGraphNode* BangoSectionBoxes::FindBoxAt(const TMap<UBangoEdGraphNode*, FBox2f>& Boxes, const FVector2f& Point)
{
	UBangoEdGraphNode* Best = nullptr;
	float BestDistance = 0.0f;
	for (const TPair<UBangoEdGraphNode*, FBox2f>& Pair : Boxes)
	{
		if (!Pair.Value.bIsValid || !Pair.Value.IsInside(Point))
		{
			continue;
		}
		const float Distance = FVector2f::DistSquared(Point, FVector2f((float)Pair.Key->NodePosX, (float)Pair.Key->NodePosY));
		if (!Best || Distance < BestDistance)
		{
			Best = Pair.Key;
			BestDistance = Distance;
		}
	}
	return Best;
}

FBangoSectionDrag& FBangoSectionDrag::Get()
{
	static FBangoSectionDrag Drag;
	return Drag;
}

void FBangoSectionDrag::NotePressed(UBangoEdGraphNode* Node)
{
	if (!bDropped)
	{
		Pressed = Node;
	}
}

bool FBangoSectionDrag::IsDragged(const UBangoEdGraphNode* Node) const
{
	return bDragging && Dragged.Contains(TWeakObjectPtr<UBangoEdGraphNode>(const_cast<UBangoEdGraphNode*>(Node)));
}

const FBox2f* FBangoSectionDrag::FindFrozenRect(const UBangoEdGraphNode* Node) const
{
	return bDragging && bFrozen ? FrozenRects.Find(TWeakObjectPtr<UBangoEdGraphNode>(const_cast<UBangoEdGraphNode*>(Node))) : nullptr;
}

bool FBangoSectionDrag::IsDraggingIntoSections() const
{
	const UBangoEdGraphNode* InGrabbed = Grabbed.Get();
	return bDragging && Dragged.Num() > 0 && InGrabbed && !InGrabbed->GetSectionNode();
}

bool FBangoSectionDrag::ShowsDashedBoxes() const
{
	const UBangoEdGraphNode* InGrabbed = Grabbed.Get();
	return bDragging && Dragged.Num() > 0 && InGrabbed
		&& (!InGrabbed->GetSectionNode() || FSlateApplication::Get().GetModifierKeys().IsShiftDown());
}

UBangoEdGraphNode* FBangoSectionDrag::FindLeaveSource(const SGraphPanel& InPanel) const
{
	const UBangoEdGraphNode* InGrabbed = Grabbed.Get();
	UBangoEdGraphNode* Own = InGrabbed ? InGrabbed->GetSectionNode() : nullptr;
	if (!bDragging || Dragged.Num() == 0 || !Own || !FSlateApplication::Get().GetModifierKeys().IsShiftDown())
	{
		return nullptr;
	}
	// As OnDrop decides it: the cursor outside the section's box, kept still while Shift is held.
	TMap<UBangoEdGraphNode*, FBox2f> Boxes;
	BangoSectionBoxes::GetBoxes(InPanel, Boxes);
	const FBox2f* OwnBox = Boxes.Find(Own);
	return !OwnBox || !OwnBox->IsInside(BangoSectionBoxes::GetCursorGraphPosition(InPanel)) ? Own : nullptr;
}

UBangoEdGraphNode* FBangoSectionDrag::FindJoinTarget(const SGraphPanel& InPanel) const
{
	const UBangoEdGraphNode* InGrabbed = Grabbed.Get();
	if (!IsDraggingIntoSections() || !InGrabbed || FSlateApplication::Get().GetModifierKeys().IsShiftDown())
	{
		return nullptr;
	}
	// As OnDrop picks it: the box (without the dragged nodes) under the mouse cursor.
	TMap<UBangoEdGraphNode*, FBox2f> Others;
	BangoSectionBoxes::GetBoxes(InPanel, Others, true);
	return BangoSectionBoxes::FindBoxAt(Others, BangoSectionBoxes::GetCursorGraphPosition(InPanel));
}

void FBangoSectionDrag::OnNodeMoving(SGraphPanel& InPanel, UBangoEdGraphNode* Node, bool bMarkDirty)
{
	if (bDropped)
	{
		// Let go: the panel puts the nodes back (not dirty), then moves them where they were let go, in its transaction.
		if (bMarkDirty && Panel.Pin().Get() == &InPanel)
		{
			Apply();
		}
		return;
	}
	if (bDragging || bMarkDirty || !Node)
	{
		return;
	}
	// The panel moves the selected nodes while the button's down: a drag.
	if (InPanel.HasMouseCapture() && FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton)
		&& InPanel.SelectionManager.IsNodeSelected(Node))
	{
		Start(InPanel, Node);
	}
}

void FBangoSectionDrag::Start(SGraphPanel& InPanel, UBangoEdGraphNode* Node)
{
	Reset();
	UEdGraph* InGraph = InPanel.GetGraphObj();
	if (!InGraph)
	{
		return;
	}
	bDragging = true;
	Panel = StaticCastSharedRef<SGraphPanel>(InPanel.AsShared());
	Graph = InGraph;
	// The grabbed node: the one pressed, if it's being dragged; else this one (the first the panel moves).
	UBangoEdGraphNode* InGrabbed = Pressed.Get();
	if (!InGrabbed || !InPanel.SelectionManager.IsNodeSelected(InGrabbed))
	{
		InGrabbed = Node;
	}
	Grabbed = InGrabbed;
	// A drag with a Section node in it moves the section, with its nodes: no node changes section then.
	bool bSectionDragged = false;
	TArray<UBangoEdGraphNode*> Movable;
	for (UObject* Selected : InPanel.SelectionManager.GetSelectedNodes())
	{
		if (UBangoEdGraphNode* Each = Cast<UBangoEdGraphNode>(Selected))
		{
			bSectionDragged |= Each->GetKind() == EBangoGraphNodeKind::Section;
			if (Each->CanBeInSection() && Each->GetGraph() == InGraph)
			{
				Movable.Add(Each);
			}
		}
	}
	if (!bSectionDragged && Movable.Contains(InGrabbed))
	{
		for (UBangoEdGraphNode* Each : Movable)
		{
			Dragged.Add(Each);
		}
		// Shift already held: the boxes stay as they were at the start.
		UpdateFrozen(InPanel);
		TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FBangoSectionDrag::Tick));
	}
}

void FBangoSectionDrag::UpdateFrozen(const SGraphPanel& InPanel)
{
	const bool bShift = FSlateApplication::Get().GetModifierKeys().IsShiftDown();
	if (bShift && !bFrozen)
	{
		bFrozen = true;
		FrozenRects.Reset();
		for (const TWeakObjectPtr<UBangoEdGraphNode>& Weak : Dragged)
		{
			if (const UBangoEdGraphNode* Each = Weak.Get())
			{
				FrozenRects.Add(Weak, BangoSectionBoxes::GetNodeRect(InPanel, Each));
			}
		}
	}
	else if (!bShift && bFrozen)
	{
		bFrozen = false;
		FrozenRects.Reset();
	}
}

bool FBangoSectionDrag::Tick(float DeltaTime)
{
	const TSharedPtr<SGraphPanel> InPanel = Panel.Pin();
	if (bDropped)
	{
		// The panel didn't finish with a move (nothing to put in its transaction): make the change on its own.
		TickerHandle.Reset(); // returning false removes it
		Apply();
		return false;
	}
	if (!bDragging || !InPanel.IsValid() || !FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton))
	{
		TickerHandle.Reset();
		if (bDragging)
		{
			Reset(); // the drag ended some other way (focus lost, ...)
		}
		return false;
	}
	UpdateFrozen(*InPanel);
	return true;
}

void FBangoSectionDrag::PushOutOfBoxes(SGraphPanel& InPanel, const TMap<UBangoEdGraphNode*, FBox2f>& Boxes)
{
	FBox2f Bounds(ForceInit);
	for (const TWeakObjectPtr<UBangoEdGraphNode>& Weak : Dragged)
	{
		if (const UBangoEdGraphNode* Each = Weak.Get())
		{
			Bounds += BangoSectionBoxes::GetNodeRect(InPanel, Each);
		}
	}
	if (!Bounds.bIsValid)
	{
		return;
	}
	const FBox2f* On = nullptr;
	float MostArea = 0.0f;
	for (const TPair<UBangoEdGraphNode*, FBox2f>& Pair : Boxes)
	{
		if (!Pair.Value.bIsValid || !Pair.Value.Intersect(Bounds))
		{
			continue;
		}
		const float Area = Pair.Value.Overlap(Bounds).GetArea();
		if (!On || Area > MostArea)
		{
			On = &Pair.Value;
			MostArea = Area;
		}
	}
	if (!On)
	{
		return;
	}
	const float Grid = (float)BangoGraphGridSize;
	const float Left = On->Min.X - Grid - Bounds.Max.X;   // < 0
	const float Right = On->Max.X + Grid - Bounds.Min.X;  // > 0
	const float Up = On->Min.Y - Grid - Bounds.Max.Y;     // < 0
	const float Down = On->Max.Y + Grid - Bounds.Min.Y;   // > 0
	FVector2f Offset(Left, 0.0f);
	float Shortest = -Left;
	if (Right < Shortest) { Offset = FVector2f(Right, 0.0f); Shortest = Right; }
	if (-Up < Shortest) { Offset = FVector2f(0.0f, Up); Shortest = -Up; }
	if (Down < Shortest) { Offset = FVector2f(0.0f, Down); }
	// On the grid, still outside.
	Offset.X = Offset.X < 0.0f ? -FMath::CeilToFloat(-Offset.X / Grid) * Grid : FMath::CeilToFloat(Offset.X / Grid) * Grid;
	Offset.Y = Offset.Y < 0.0f ? -FMath::CeilToFloat(-Offset.Y / Grid) * Grid : FMath::CeilToFloat(Offset.Y / Grid) * Grid;
	// Moved as the panel moves them while dragging (not dirty): the panel's transaction takes them from here.
	SNodePanel::SNode::FNodeSet Filter;
	for (UObject* Selected : InPanel.SelectionManager.GetSelectedNodes())
	{
		const UEdGraphNode* Each = Cast<UEdGraphNode>(Selected);
		const TSharedPtr<SGraphNode> Widget = Each ? InPanel.GetNodeWidgetFromGuid(Each->NodeGuid) : TSharedPtr<SGraphNode>();
		if (Widget.IsValid())
		{
			Widget->MoveTo(Widget->GetPosition2f() + Offset, Filter, false);
		}
	}
}

void FBangoSectionDrag::OnDrop(SGraphPanel& InPanel, UBangoEdGraphNode* InGrabbed, bool bIntoEntry)
{
	if (!bDragging || Panel.Pin().Get() != &InPanel || Dragged.Num() == 0 || !InGrabbed || bIntoEntry)
	{
		Reset();
		return;
	}
	UpdateFrozen(InPanel);
	const bool bShift = bFrozen;
	UBangoEdGraphNode* Own = InGrabbed->GetSectionNode();
	UBangoEdGraphNode* Section = Own;
	TMap<UBangoEdGraphNode*, FBox2f> Others; // the boxes without the dragged nodes: where they're let go onto
	BangoSectionBoxes::GetBoxes(InPanel, Others, true);
	const FVector2f Cursor = BangoSectionBoxes::GetCursorGraphPosition(InPanel); // where it's let go
	if (Own)
	{
		// In a section: it stays (its box followed it). With Shift held its box stayed still: let go outside it, the
		// dragged nodes leave the section, and are moved out of a box they're left on.
		if (bShift)
		{
			TMap<UBangoEdGraphNode*, FBox2f> Frozen;
			BangoSectionBoxes::GetBoxes(InPanel, Frozen);
			const FBox2f* OwnBox = Frozen.Find(Own);
			if (!OwnBox || !OwnBox->IsInside(Cursor))
			{
				Section = nullptr;
				PushOutOfBoxes(InPanel, Others);
			}
		}
	}
	else if (bShift)
	{
		// Shift: none joins; let go on a box, the dragged nodes go just outside its nearest edge.
		Section = nullptr;
		PushOutOfBoxes(InPanel, Others);
	}
	else
	{
		// Outside every section: the box it's let go on, by the mouse cursor (for all the dragged nodes), or none.
		Section = BangoSectionBoxes::FindBoxAt(Others, Cursor);
	}
	DropSection = Section;
	bDragging = false;
	bDropped = true;
	if (!TickerHandle.IsValid())
	{
		TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FBangoSectionDrag::Tick));
	}
}

void FBangoSectionDrag::Apply()
{
	if (!bDropped)
	{
		return;
	}
	TArray<UBangoEdGraphNode*> Nodes;
	for (const TWeakObjectPtr<UBangoEdGraphNode>& Weak : Dragged)
	{
		if (UBangoEdGraphNode* Each = Weak.Get())
		{
			Nodes.Add(Each);
		}
	}
	UBangoEdGraphNode* Section = DropSection.Get();
	Reset(); // first: moving them changes nodes, which redraws
	UBangoEdGraphNode::MoveNodesToSection(Nodes, Section);
}

void FBangoSectionDrag::Reset()
{
	bDragging = false;
	bDropped = false;
	bFrozen = false;
	Dragged.Reset();
	FrozenRects.Reset();
	DropSection.Reset();
	Grabbed.Reset();
	Panel.Reset();
	Graph.Reset();
	if (TickerHandle.IsValid())
	{
		FTSTicker::RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}
}
