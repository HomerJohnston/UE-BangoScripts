#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BangoGraph.h"
#include "BangoEditorSettings.generated.h"

/** How a graph's nodes are drawn zoomed far out (zoom -4 and out, v0.250). */
UENUM()
enum class EBangoZoomedOutNodes : uint8
{
	/** A picture of the node as it is, drawn once and kept (redrawn when the zoom or the node changes): looks like the node, costs little. */
	CachedImage,
	/** A simpler form: its title and a line per entry (zoom -4 to -7), or its title alone, as a block (Lowest detail: -8 and out). */
	Simplified,
	/** The node itself, drawn every frame as it is zoomed in: looks like the node, costs the most. */
	Live,
};

/**
 * Editor Preferences > Plugins > Bango: your own preferences for editing Bango scripts. Saved for you alone (in
 * EditorPerProjectUserSettings.ini), not with the project.
 */
UCLASS(Config = EditorPerProjectUserSettings, meta = (DisplayName = "Bango"))
class UBangoEditorSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetContainerName() const override { return TEXT("Editor"); }
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/**
	 * Script text boxes (the script editor's text pane, and inline scripts' boxes) compile the script as you type, and
	 * show its first error: the error underlined in red, and its message under the box.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Text Editing")
	bool bCompileAsYouType = true;

	/** How long after you stop typing the script is compiled, in seconds. Until then, the last error is hidden. */
	UPROPERTY(Config, EditAnywhere, Category = "Text Editing", meta = (EditCondition = "bCompileAsYouType", ClampMin = "0.0", ClampMax = "10.0", Units = "s"))
	float CompileAsYouTypeDelay = 0.5f;

	/**
	 * Tab puts in the autocomplete list's entry (in script text boxes and graph node fields). Off: Tab closes the list
	 * and does what it would do without it (a tab in the text, the next field on a node).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Autocomplete", meta = (DisplayName = "Accept With Tab"))
	bool bAcceptCompletionWithTab = true;

	/**
	 * Enter puts in the autocomplete list's entry (in script text boxes and graph node fields). Off: Enter closes the
	 * list and does what it would do without it (a new line in the text, applying the field on a node).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Autocomplete", meta = (DisplayName = "Accept With Enter"))
	bool bAcceptCompletionWithEnter = true;

	/**
	 * The graph's wires are straight lines that turn at kinks near their pins. This rounds each corner to a curve of
	 * this radius (graph units); 0 for sharp corners. A corner too tight for it gets the biggest curve that fits.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Graph Wires", meta = (ClampMin = "0.0", ClampMax = "64.0"))
	float KinkRadius = 6.0f;

	/** How far from its pin the nearest kink is (graph units): the kink of a wire that runs past no other pin of its node. */
	UPROPERTY(Config, EditAnywhere, Category = "Graph Wires", meta = (ClampMin = "0.0", ClampMax = "128.0"))
	float KinkDistance = 16.0f;

	/**
	 * How much further out a wire's kink is for each other pin of its node (on that side) it runs past after it turns,
	 * so the wires leaving one node fan out without crossing (graph units).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Graph Wires", meta = (ClampMin = "0.0", ClampMax = "64.0"))
	float KinkStep = 8.0f;

	/**
	 * How far from the node it goes into a wire going back to the left runs across (graph units): above that node when
	 * it's lower than the wire's start, below it when it's higher or level. (A wire being dragged: below the lower end.)
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Graph Wires", meta = (ClampMin = "0.0", ClampMax = "256.0"))
	float BackWireDrop = 48.0f;

	/**
	 * A wire or goto line this short or shorter (from end to end, in graph units) is drawn as one straight line, with
	 * no kinks or curve. 0: never.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Graph Wires", meta = (ClampMin = "0.0"))
	float StraightWireDistance = 100.0f;

	/** Whether a line from Start to End (in the panel's space, at Zoom) is short enough to be drawn straight. */
	bool IsStraightWire(const FVector2f& Start, const FVector2f& End, float Zoom) const
	{
		return StraightWireDistance > 0.0f && FVector2f::Distance(Start, End) <= StraightWireDistance * Zoom;
	}

	/** The colour of a wire from a Then output: what runs next, the script's main line (and a plain node's one output). */
	UPROPERTY(Config, EditAnywhere, Category = "Graph Wires", meta = (HideAlphaChannel))
	FLinearColor ThenWireColor = FLinearColor(1.0f, 1.0f, 1.0f);

	/** How thick a wire from a Then output is. */
	UPROPERTY(Config, EditAnywhere, Category = "Graph Wires", meta = (ClampMin = "0.5", ClampMax = "8.0"))
	float ThenWireThickness = 1.5f;

	/**
	 * The colour of a wire from any other output: a block's (Do, Else, Body, Run, Timeout, a sequence's scope, a
	 * switch's case or Default, an entry's). A wire through reroutes keeps the colour of the output it starts from.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Graph Wires", meta = (HideAlphaChannel))
	FLinearColor BranchWireColor = FLinearColor(0.3f, 0.3f, 0.3f);

	/** How thick a wire from any other output is. */
	UPROPERTY(Config, EditAnywhere, Category = "Graph Wires", meta = (ClampMin = "0.5", ClampMax = "8.0"))
	float BranchWireThickness = 1.0f;

	/**
	 * Draw a faint dashed line from each Go To node to the Label nodes it jumps to (in the same graph), shaped as the
	 * wires are. Only a guide: it isn't a wire, and can't be clicked or cut.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Goto Lines", meta = (DisplayName = "Draw Goto Lines"))
	bool bDrawGotoLines = true;

	/**
	 * A goto line longer than this (from end to end, in graph units) is drawn as a curve, as Blueprint's wires are; a
	 * shorter one is shaped as Bango's own wires are, straight lines with kinks and rounded corners (Kink Distance,
	 * Kink Radius, Back Wire Drop). 0: always curves. Either way they run from the goto's Then pin to the label's input pin.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Goto Lines", meta = (EditCondition = "bDrawGotoLines", ClampMin = "0.0"))
	float GotoLineCurveDistance = 400.0f;

	/** The goto lines' colour; its alpha is how faint they are. */
	UPROPERTY(Config, EditAnywhere, Category = "Goto Lines", meta = (EditCondition = "bDrawGotoLines"))
	FLinearColor GotoLineColor = FLinearColor(1.0f, 1.0f, 1.0f, 0.25f);

	/** A goto line's colour while its goto (or the node whose entry jumps) or its label is selected. */
	UPROPERTY(Config, EditAnywhere, Category = "Goto Lines", meta = (EditCondition = "bDrawGotoLines"))
	FLinearColor GotoLineSelectedColor = FLinearColor(0.45f, 0.75f, 1.0f, 0.9f);

	/** How thick a goto line is. */
	UPROPERTY(Config, EditAnywhere, Category = "Goto Lines", meta = (EditCondition = "bDrawGotoLines", ClampMin = "0.5", ClampMax = "8.0"))
	float GotoLineThickness = 1.0f;

	/** How long each dash of a goto line is, and the gap after it, in graph units. */
	UPROPERTY(Config, EditAnywhere, Category = "Goto Lines", meta = (EditCondition = "bDrawGotoLines", ClampMin = "1.0", ClampMax = "64.0"))
	float GotoLineDash = 14.0f;
	UPROPERTY(Config, EditAnywhere, Category = "Goto Lines", meta = (EditCondition = "bDrawGotoLines", ClampMin = "1.0", ClampMax = "64.0"))
	float GotoLineGap = 8.0f;

	/**
	 * Show the empty jump tags in the graph: the faint grey pill beside a free Then pin, an entry's `->` with no label,
	 * and left of a free input (to type a label badge in). Off, they're hidden, and only tags with a label show. Also a
	 * checkbox in the script editor's toolbar (Appearance).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Appearance", meta = (DisplayName = "Show Empty Label Badges"))
	bool bShowEmptyLabelBadges = false;

	/**
	 * Collapse labels with an automatic name (`_` and digits, `_001`, as merging wires or wiring a jump makes): their
	 * badges and the jump tags going to them show just their arrow, and their compact Go To and Label nodes no name.
	 * Click such a tag (or double-click a compact node's arrow) to show the name and type in it. Also a checkbox in
	 * the script editor's toolbar (Appearance).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Appearance", meta = (DisplayName = "Collapse Automatic Labels"))
	bool bCollapseAutomaticLabels = false;

	/**
	 * Don't draw the goto lines from full Go To nodes to their labels, except while the Go To node or its label's node
	 * is selected. The lines from compact Go To nodes, Then jumps and entries' `->` are always drawn. Also a checkbox in
	 * the script editor's toolbar (Appearance).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Appearance", meta = (DisplayName = "Hide Goto Node Connections"))
	bool bHideGotoNodeConnections = false;

	/** How the graph's nodes are drawn zoomed far out (zoom -4 and out). */
	UPROPERTY(Config, EditAnywhere, Category = "Appearance", meta = (DisplayName = "Zoomed Out Nodes"))
	EBangoZoomedOutNodes ZoomedOutNodes = EBangoZoomedOutNodes::CachedImage;

	/**
	 * A node drawn from a cached image is drawn again this often, in case something on it changed that the editor
	 * didn't notice (it's always drawn again when the zoom changes, when it's rebuilt, and when more of it comes into
	 * view). 0: never.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Appearance", meta = (EditCondition = "ZoomedOutNodes == EBangoZoomedOutNodes::CachedImage", ClampMin = "0.0", ClampMax = "60.0", Units = "s"))
	float CachedNodeRefreshSeconds = 1.0f;

	/**
	 * How long a frame may spend drawing nodes' cached images again, in milliseconds. When many need it at once (the
	 * zoom changed), the rest wait for later frames, drawn from their old images stretched to the new size until then,
	 * so zooming doesn't pause. At least two are drawn each frame. 0: all at once.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Appearance", meta = (EditCondition = "ZoomedOutNodes == EBangoZoomedOutNodes::CachedImage", ClampMin = "0.0", ClampMax = "100.0", Units = "ms"))
	float CachedNodeRedrawBudgetMs = 2.0f;

	/** Whether Name is shown, by this setting: not an automatic one while Collapse Automatic Labels is on. */
	static bool ShowsLabelName(const FString& Name)
	{
		return !GetDefault<UBangoEditorSettings>()->bCollapseAutomaticLabels || !Bango::IsAutoLabelName(Name.TrimStartAndEnd());
	}
};
