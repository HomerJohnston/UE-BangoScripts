# Bango Language Spec (draft v0.252)

Bango is a text scripting language for Unreal Engine 5. It is meant for level and dialogue scripting, not heavy computation. Every script can also be shown and edited as a Blueprint-style node graph, so the text format is designed around that.

**Guiding rule:** any mistake, big or small, stops the script immediately and shows an error on screen. Nothing is quietly handled. Level designers have to fix every error.

**Changes in v0.252:** **A SECTIONS list** in the script data pane (section 12, Sections), above Functions: the script's sections (`=== name ===`), top to bottom as they are in the main graph, whichever graph is shown, each with how many Visit nodes run it. Clicking one shows the main graph and its Section node; double-clicking renames it with its visits and jumps; dragging it onto the main graph makes a Visit node. LABELS still lists them too.

**Changes in v0.251:** **`<tailOnly>`** (section 7, Commands with entries): a third flag every entry can have, `<fallback>`'s opposite: the entry is eligible only when **an entry above it in its block is eligible, or has run since the block opened** (a prompt's "Anything else?" that shows only with a real question above it). It can be anywhere but first: a tailOnly with no entry above it (not counting disabled ones) is a compile error (*"A tailOnly entry is eligible only when an entry above it in its block is, but this is the block's first entry, so it could never run..."*), and so is an entry that is both (*"An entry can't be both <fallback> and <tailOnly>..."*). A command's own flag can exclude `tailOnly`, and can't be named it. In the graph, its toggle (an arrow coming down from a tray above) sits between the command's own flags and fallback; turning it on turns fallback off, and the other way round; it's red on the first entry or on a fallback. The text editor colours it as the other flags. In C++: `Call.IsEntryTailOnly(i)`; `FBangoEntry::bTailOnly`; `Bango::EntryTailOnly`, `Bango::EntryRan` (an entry's own "has run since the block opened" bit); `Bango::GraphEntryTailOnly`; the style's `Bango.Flag.TailOnly`; `UBangoEdGraphNode::CheckEntryTailOnly`; `Context.MakeEntryFlagToggle(Entry, "tailOnly")`. The undeclared-flag message now lists it (*"...Its entries' flags are once, fallback, tailOnly."*).

**Changes in v0.250:** **zoomed far out from -4** (section 12, Zoomed out): a node is drawn zoomed far out (its cached image, or with Simplified its summary) from zoom **-4** (50%) instead of -6 (Unreal's Low detail); the block (Simplified) still starts at -8. At -3 only the parts for editing are hidden, as before. The editor preference **Zoomed Out Nodes** picks how a node is drawn that far out: **Cached Image** (the default: a picture of the node, redrawn when the zoom or the node changes), **Simplified** (the summary and the block), or **Live** (the node as it is).

**Changes in v0.249:** **tags show as boxes when zoomed out** (section 12, Zoomed out): at zoom -6 and further, where a node is a summary or a block, each jump tag and label badge with a label (a Then jump, an entry's `->`, a label badge) is drawn as a see-through box in its place, the goto line's colour (red for a label the graph hasn't got), instead of not at all. In C++: `SBangoJumpTag`'s `OnDrawn` gives its box too; `UBangoEdGraphNode::FEntryGotoAnchor::Rect`, `RectOffset`, `RectSize`; `SBangoGraphNode::PaintTagPlaces`.

**Changes in v0.248:** **wires to zoomed-out nodes follow the zoom** (section 12, Zoomed out): zoomed out to a summary or a block, a node's wires stayed where they'd been drawn at zoom -5 on screen, instead of following the node as the zoom changed; now each pin notes where it's drawn on its node (in graph units) whenever it's drawn, and the wires end there, on the node as it's drawn now (measured from the node as drawn, in the window: Unreal's own record of the node's place is on the desktop, which put wires far off). Goto lines from a zoomed-out node's tags and badges likewise. In C++: `UBangoEdGraphNode::PinPaintPlaces` (from `SBangoGraphPin::OnPaint`); `FBangoConnectionDrawingPolicy::GetPinPaintPlace`, `NodeOrigins`.

**Changes in v0.247:** **zoomed-out nodes** (section 12, Zoomed out; the Zoomed-Out Nodes proposal): as the graph is zoomed out, nodes draw less, at Unreal's levels of detail, keeping their full size: at zoom -3 to -5 the parts only for editing are hidden (empty jump tags, an off once badge, flag toggles, row controls, faint IDs, Add Entry, Add pin); at -6 and -7 a node is a summary (its title, and a line per entry with its slot and command); at -8 and further a block (its title, filling it; an orange rim when selected). Wires and goto lines stay where they were. Painting the nodes was most of a large graph's frame time; a summary or a block is a handful of widgets. In C++: `SBangoGraphNode::UpdateDetail`, `IsHidingPinWidgets`, `MakeSummary`; `UBangoEdGraphNode::bZoomedOut`; `FBangoNodeDecoratorContext::IsZoomedOut`; `SBangoJumpTag`'s `HideWhenEmpty`; `FBangoConnectionDrawingPolicy::IsPinPlacedFromLast`.

**Changes in v0.246:** **a faster graph** (section 12, The script editor; nothing drawn changes): a jump tag's check that its label exists no longer searches the whole graph each time it's drawn (the graph's labels are gathered once a frame); section boxes find each node's section without searching the graph's nodes for each one; wires, goto lines and their dashes off screen aren't made at all; goto lines find their labels by name; and each node's pin order (for the kinks' spacing) is worked out once a frame, not for each wire end. For measuring, the graph's drawing has named Unreal Insights CPU scopes (`Bango_DrawConnections`, `Bango_DrawWires`, `Bango_DrawSectionBoxes`, `Bango_DrawGotoLines`, `Bango_GetSectionBoxes`, `Bango_GatherGraphLabels`, `Bango_PaintNode`, `Bango_UpdateGraphNode`). In C++: `UBangoEdGraphNode::GetSectionNode` takes the graph's nodes as a set, optionally; `FBangoConnectionDrawingPolicy::IsOffScreen`.

**Changes in v0.245:** **slot order is a compile error, not refused** (section 7, Commands with entries): slots out of order, an entry after a fallback, and a fallback sharing a slot with an ordinary entry are now compile errors (same messages), no longer parse errors, so a script with them still reads, and a graph saved so still opens. The graph editor no longer refuses them: a typed slot number goes in whatever it is, and the fallback toggle turns on anywhere; compiling then points at the entry's row. An entry dragged to another node (or out to a new one) keeps its own slot number; before, it took the slot of the entry above where it was dropped. Dragged within its node, the slot numbers still stay with the places. In C++: the checks are in the compiler's `CheckEntries`; `UBangoEdGraphNode::CheckEntryOrder` now only marks a fallback toggle out of place.

**Changes in v0.244:** **a wire going back runs past the node it goes into** (section 12, Pins and wires; section 11, Editor preferences): a wire going back to the left now runs across just above the node it goes into when that node is lower than the wire's start, and just below it when it's higher or level (**Back Wire Drop** from it, 48 units), instead of halfway between the two (far apart) or below both. A wire being dragged keeps the old shape. Goto lines shaped as wires do the same.

**Changes in v0.243:** **right-clicking a pin's outer half** (section 12, Pins and wires): a pin sits centred on its node's edge, and a right-click on its half outside the node opened the graph's add-node menu, since the graph panel only looks for a node under the mouse inside the node's rectangle. The pin now takes that click itself and opens its own menu (Remove Scope, Break Link, ...), selecting its node as a right-click on the node does. Right-dragging to pan the graph can't start on that half. In C++: `SBangoGraphPin::OnMouseButtonDown`, `OnMouseButtonUp`.

**Changes in v0.242:** **Then Pins On Top is a project setting, off by default** (section 12, Pins and wires): where a node's **Then** output is drawn is now the project setting **Then Pins On Top** (Project Settings > Plugins > Bango, Graph Editor). Off, the default, Then is the node's **last** output, under its others (`if`: Do... Else, Then; a sequence's scopes, then Then; a switch's cases and Default, then Then; a Wait Until's Timeout, then Then), as before v0.164, and a sequence's or switch's Add pin goes above Then. On, it's the first, beside the input, as from v0.164. Only the drawing changes: the pins, scripts and wires are the same, and an open graph redraws when it's changed. A decorator that places Then itself keeps placing it. In C++: `UBangoSettings::bThenPinsOnTop`; `SBangoGraphNode::CreatePinWidgets`.

**Changes in v0.241:** **slot 0 always plays** (section 7, Commands with entries): entries written in slot 0 (`00`) are each a slot of their own, so every eligible one is a candidate: run all (BangoYap's `Speech`) plays each, prompts show each, instead of only the first eligible one. Slot 0 still comes first. Other slots are unchanged. In C++: a slot-0 entry has its own slot index (`GetEntrySlot`), each numbered 0 (`GetSlotNumber`).

**Changes in v0.240:** **every script is packaged, and errors show in Test builds** (section 11, Script files and Errors; section 15, Script names; the Packaging Scripts proposal): packaging now puts every Bango Script asset in the game (Content's and plugins'), with the new project setting **Package Every Script** (Packaging, on by default); before, only scripts something packaged referred to were, so a script run only by a path (`Exec("Intro")`, or spawned by a path from Blueprint or C++) was left out. In a **Test** build, where Unreal compiles out the log and its on-screen messages, Bango's errors and notes are drawn in the game viewport by Bango itself (`Bango.ShowMessagesOnScreen 0` turns that off); Shipping still shows nothing. In a packaged game, "Script ... not found" asks whether it was packaged. **Exec paths are checked:** saving a script asset (or Validate Assets, or a cook with `-RunAssetValidation`) reports, as an error, an `Exec("...")` whose path, written as a string, isn't a script path or doesn't lead to a Bango Script asset. In C++: `UBangoSettings::bPackageEveryScript`; `Bango::FindExecPaths` (`FBangoWrittenScriptPath`); `Bango::ShutdownMessages`; `UBangoExecPathValidator` (BangoScriptsEditor).

**Changes in v0.239:** **a kept jump counts as made where it's written** (section 8, Sections and visit): a kept entry jump (`Prompts(DEFERRED)`) is checked against the section its entry was written in, not the one where it's taken. So a section visited to queue options (`visit common;`) can jump to its own labels when the options are run later from the section that visited it (`RunQueuedPrompts();`); before, that was a runtime error. The label's code then runs to its section's end, which comes back to the innermost open visit. A kept jump to a label in the main graph's own code, taken while a visit is open, is an error (the visit could never come back). In C++: `FBangoKeptJump::Section` (and in its value).

**Changes in v0.238:** **leaving a section shows red** (section 12, Sections): while a section's nodes are dragged with Shift held, every box has the thick dashed border too, and the section's box turns red while the cursor is outside it (letting go there takes them out of the section).

**Changes in v0.237:** **the mouse cursor picks the box** (section 12, Sections): which section's box dragged nodes are let go on (and so the green box while dragging, and whether a section's node let go with Shift held is outside its box) is decided by where the mouse cursor is, not by the middle of the grabbed node.

**Changes in v0.236:** **the box a drag would join is green** (section 12, Sections): while nodes outside every section are dragged, the box they'd join if let go now (the one under the grabbed node, Shift not held) is drawn green instead of teal, fill and dashed border.

**Changes in v0.235:** **joining a section only when let go** (section 12, Sections; section 11, Editor preferences): nodes outside every section join one only when let go on its box; holding still over a box no longer does anything, and the **Section Join Hold Time** setting is gone. While such nodes are dragged, every section's box has a thick dashed border. A section's own nodes stay in it when dragged, and its box follows them as they move. With **Shift** held, the boxes stay still: a section's node let go outside its box leaves the section (moved just outside a box it's left on), and nodes outside every section, let go on a box, are moved just outside it, as before.

**Changes in v0.234:** **section boxes are roomier and fainter** (section 12, Sections): a section's box is now 24 graph units larger than its nodes on every side (it was 12), and its fill is half as strong.

**Changes in v0.233:** **joining a section by dragging** (section 12, Sections; section 11, Editor preferences; the Section Boxes proposal, stage 3): dragged nodes let go on a section's box join that section; let go outside every box, they're in the main script's own code. The grabbed node decides for all the dragged nodes, and each takes the nodes wired after it along (as Move to Section does). Held still over a box for **Section Join Hold Time** (a new editor setting, 0.25 s by default), the box grows to fit them. A member being dragged counts where it was for its own box, so it leaves only when let go outside it. With **Shift** held, nothing joins: let go on a box, the nodes go just outside its nearest edge. A drag with a Section node in it changes no node's section. A node made from the menu, or pasted, joins the box it's put in (pasted ones by the paste point). It's all one undoable change with the move. In C++: `BangoSectionBoxes`, `FBangoSectionDrag`; `UBangoEdGraphNode::SectionBox`, `FindSectionBoxAt`; `UBangoEditorSettings::SectionJoinHoldTime`.

**Changes in v0.232:** **section boxes** (section 12, Sections; the Section Boxes proposal, stage 2): each section is drawn as a faint teal box around its Section node and the nodes in it, 12 graph units larger on every side, behind the wires and nodes (above comment boxes); its outline is brighter while the Section node is selected. The box takes no clicks. Moving a Section node moves the nodes in its section with it, as a comment box moves the nodes under it. In C++: `FBangoConnectionDrawingPolicy::DrawSectionBoxes`; `SBangoGraphNode::MoveTo`.

**Changes in v0.231:** **nodes are in a section by choice, not by their jumps** (section 12, Sections; the Section Boxes proposal, stage 1): every node of the main graph is in a section (`=== name ===`) or in the main script's own code. Reading text, it's in the section it's written under; the graph writes it there, and keeps it there however it's jumped to: a labelled chain is written in its own section (in the innermost block there holding its jumps), and a disconnected chain (`//~`) in its section's lines too (in the main code's, before the first header). Right-click **Move to Section >** (a section) or **Move out of Section** moves the selected nodes, with every node wired after them, as one undoable change; a node made by dragging a wire off a pin is in that pin's node's section. Saving fails on a chain split between sections: *"'Talk(\"b\")' (node 5) is wired from section 'B', but it's in section 'A'. A chain is all in one section: move it into section 'B' (right-click > Move to Section), or unwire it."*. A copied node is pasted into the main code; deleting a Section node leaves its nodes in the main code. Boxes showing sections come in stage 2. In C++: `FBangoGraphNode::SectionID`; `UBangoEdGraphNode::SectionNode`, `GetSectionNode`, `CanBeInSection`, `MoveNodesToSection`.

**Changes in v0.230:** **labels belong to their section** (section 8, Sections and visit): a label can now be jumped to (a `goto`, a Then jump, an entry's `->`, or a kept jump taken later) only from its own section, or, for a label in the main graph's own code, only from that code. To go to another section, `goto` or `visit` the section itself, by its name, from anywhere. A jump to another section's label, or between a section and the main graph's own labels, is a compile error (*"Label 'Back' (line 2) is in the script's main code, but this jump to it is in section 'S': a label can be jumped to only from its own section..."*), or, for a kept jump taken in another section, a runtime error. So a visited section can no longer reach the main graph's own code, and the runtime check for that (`EBangoOp::CheckNoVisit`) is gone. In C++: `FBangoLabelInfo::Section` and `bSectionHeader` (for `bInSection`); `FBangoFunctionCode::Sections` (`FBangoSectionInfo`).

**Changes in v0.229:** **kept jumps in a visited section** (section 8, Sections and visit): a kept entry jump (`Prompts(DEFERRED)`) taken in a visited section, to a label in a section, no longer fails because of a command's block open around the `visit` (a `Conversation`, say): the block stays open while the sections run, and the visit comes back into it, so the jump doesn't leave it. Before, it was the error *"... is outside the block of 'Conversation', which is open here: a kept jump can't leave a command's block..."*.

**Changes in v0.228:** **a deferred call's labelled sections stay in its section** (section 12, Labelled sections): a kept entry jump (`Prompts(DEFERRED)`) now counts at the innermost command block, spawn block **or section** (`=== name ===`) around its call; before, the section was skipped too, so labelled sections jumped to only from deferred calls in a section (in a `sequence`, say) were written in the graph's own block, outside the section. Saving such a script from the graph moves them into the section.

**Changes in v0.227:** **Hide Goto Node Connections shows a selected one's line** (section 11, Editor preferences): with the setting on, a full Go To node's goto line is still drawn (light blue, as a selected one is) while the Go To node, or the node with its label, is selected.

**Changes in v0.226:** **very short wires are straight** (section 11, Editor preferences; section 12, Pins and wires): a wire or goto line whose ends are no more than **Straight Wire Distance** apart (a new editor setting, 100 graph units by default; 0 turns it off) is drawn as one straight line from end to end, with no kinks, rounded corners or curve. In C++: `UBangoEditorSettings::StraightWireDistance`, `IsStraightWire`.

**Changes in v0.225:** **Hide Goto Node Connections** (section 11, Editor preferences; section 12, The script editor): a new editor setting, off by default, with a checkbox in the toolbar's Appearance section. On, the goto lines from full Go To nodes to their labels aren't drawn; the lines from compact Go To nodes, Then jumps and entries' `->` (and Visit nodes) still are. In C++: `UBangoEditorSettings::bHideGotoNodeConnections`.

**Changes in v0.224:** **sections in the graph** (section 12, Sections): a section is a **Section** node, its name in its one field, with no input and a Then output that starts the section's chain; `visit name;` is a **Visit** node, with a goto line to its section. Both are in the add-node menu under Flow Control (Section only in the main graph), teal. The graph writes the main graph's own code first, then each section, top to bottom by where its Section node is, without `=====`: code after a `=====` joins the main graph's chain. A labelled section jumped to only from one section is written in it. The LABELS list shows sections too, and dragging one out makes a Visit node; renaming a section in the LABELS list renames its visits. A section's name can't be a keyword. In C++: `EBangoGraphNodeKind::Section`, `Visit`; `Bango::GetSectionNodes`, `Bango::SectionBlockBranch`.

**Changes in v0.223:** **sections and `visit`** (section 8, Sections and visit), like ink's knots and tunnels: `=== name ===` at the script's top level starts a section, code that running never reaches on its own, only through `goto name;` or the new `visit name;`. A visited section, at its end (or `done;` or `return;` in it), comes back to just after the `visit`; one entered with `goto` ends the script there. `=====` ends a section without starting another. A section sees the script's inputs and script variables, but not the main graph's locals. A visited section can jump to other sections, but a `goto` from it to the main graph's own code is a runtime error. `visit` is a new reserved word. Sections aren't in the graph editor yet: a script with them opens as text only. In C++: `EBangoTokenKind::SectionHeader`, `KwVisit`; `FBangoSectionStmt`, `FBangoVisitStmt`; `EBangoOp::Visit`, `SectionEnd`, `CheckNoVisit`; `FBangoFrame::VisitReturns` (saved; the save version is 11); `FBangoLabelInfo::bInSection`.

**Changes in v0.222:** **control nodes space their outputs alike** (section 12, Pins and wires): every built-in control node with more than one output (If's Then and Else, a loop's Then and Do, a Spawn's, a waitUntil's Timeout) now has a grid square between its output pins, as a Sequence and a Switch had; before, their pins were packed one under the other. A command's node is unchanged.

**Changes in v0.221:** **generated labels go when their last jump does** (section 12, Wired jumps): a label badge named `L` and digits (`L001`, as a Go To node made by dropping a wire on a badge gets) now goes when nothing jumps to it any more, as an automatic one (`_001`) does. And deleting nodes now takes such a badge off when only they jumped to it. A name you type that looks like one (`L7`) is treated the same. In C++: `UBangoEdGraphNode::IsGeneratedLabelName`, `GetJumpLabels`.

**Changes in v0.220:** **a full Go To node, to an explicit label, from a pin that isn't the node's end** (section 12, Label badges): a wire dropped on a label badge from a pin that can't carry a Then jump (an If's Then or Else, a loop's Do, ...) now adds a full Go To node to an explicit label, `L001` (or the node's named label), not a compact one to `_001`; an automatic label the node had is renamed to it, with its jumps. In C++: `UBangoEdGraphNode::MakeExplicitLabelName`, `MakeFreeLabelName`; `UBangoEdGraphSchema::GetBadgeJump` (`EBadgeJump`).

**Changes in v0.219:** **a Go To node dropped on a label badge goes there** (section 12, Label badges): a wire dragged from a Go To node's output and dropped on a label badge fills in the goto's label (`goto _001;`, giving the node an automatic badge if it has none), as one undoable change, instead of adding a new Go To node after it. Its wires stay.

**Changes in v0.218:** **Alt+click on an input takes off every jump to its label** (section 12, Wired jumps): Alt+clicking the input pin of a node with a label badge, or of a Label node, or Break Link on it, now takes off every jump to that label, automatic (`_001`) or named: Then jumps and entries' `->` are removed, and Go To nodes naming it are emptied (`goto ;`). Until now only jumps to an automatic label came off. An automatic badge goes with them; a named one stays.

**Changes in v0.217:** **drop on the pin for a wire, on the badge for a jump** (section 12, Label badges): while a wire is dragged over an input that can have a label badge, the badge shows (empty, too). Dropped on the pin, the wire is an ordinary one, replacing any wire there, even into a node with a badge. Dropped on the badge, the output jumps to the node's label (giving it an automatic badge, `_001`, if it has none) and a wire already there stays. The "Add Label and merge?" question is gone. In C++: `UBangoEdGraphSchema::SetBadgeDropPin`, `IsBadgeDrop`; `SBangoJumpTag`'s `ShowWhenEmpty`; `SBangoGraphPin`'s drag handlers.

**Changes in v0.216:** **Alt+click on a Go To node's output empties its label** (section 12, Pins and wires, Going to the label): Alt+clicking a Go To node's Then pin, or Break Link on it, changes `goto Label;` to `goto ;` (a compact goto becomes a full node), as one undoable change, as Alt+click takes off a Then pin's or an entry's jump.

**Changes in v0.215:** **Collapse Automatic Labels** (section 11, Editor preferences; section 12, Label badges; section 12, The script editor): a new editor setting, off by default, with a checkbox in the toolbar's Appearance section. On, a label with an automatic name (`_001`) isn't shown by name: its badge, the jump tags going to it and its compact Go To nodes show just their arrow (a compact Label node nothing), as from v0.198 to v0.209; clicking the arrow shows the name to type in. Goto lines are unchanged. In C++: `UBangoEditorSettings::bCollapseAutomaticLabels`, `UBangoEditorSettings::ShowsLabelName`; `SBangoJumpTag::IsNameShown`.

**Changes in v0.214:** **empty jump tags are hidden by default** (section 11, Editor preferences; section 12, The script editor): the empty jump tags (the faint grey pill beside a free Then pin, an entry's `->` with no label, and left of a free input for a label badge) show only with the new editor setting **Show Empty Label Badges** (off by default), on every node. The script editor's toolbar has a new **Appearance** section, after Debug, with a checkbox for it. Tags with a label are unchanged. In C++: `UBangoEditorSettings::bShowEmptyLabelBadges`.

**Changes in v0.213:** **an off once badge only on a selected node** (section 12, Once badges): a node's once badge, while `<once>` is off, shows only while the node is selected (and no game plays in the editor), as an entry row's controls (grip, enable toggle) do; no longer on hover. While on, it always shows, as before. `FBangoHoverReveal` stays for decorators, but the once badge doesn't use it.

**Changes in v0.212:** **no end caps** (section 12, Labelled sections): the short bar drawn beside an unwired Then pin (or a compact label's knot) whose chain ends with a hidden `done;` is gone; the unwired pin itself says the script stops there. The text is unchanged: such chains are still followed by `done;`. In C++: `Bango::FindSectionChainEnds`, `UBangoEdGraphNode::bSectionChainEnd` and `SBangoScriptEditor::UpdateSectionChainEnds` are gone.

**Changes in v0.211:** **the empty badge only on a free input** (section 12, Label badges): the empty pill left of an input, for typing a label badge in, shows only while nothing is wired into the input, as a Then pin's empty jump tag shows only while the pin has no wire. It no longer shows on a wired input while its node is selected. A badge with a label always shows, as before.

**Changes in v0.210:** **automatic labels look like any other** (section 12, Label badges; section 12, Wired jumps): a label named `_` and digits (`_001`) is no longer drawn differently. Its badge, the jump tags going to it and its compact nodes show its name, and jumps to it are dashed goto lines, as for a named label; they were wires from the pin (v0.208), and the name was hidden behind an arrow (v0.198). Wiring an entry's pin to make a jump, Alt+click to take one off, and an automatic badge going when nothing jumps to it are unchanged. In C++: `SBangoJumpTag` no longer hides automatic names (`IsNameShown` and its `OnMouseButtonDown` are gone).

**Changes in v0.209:** **sections only unreachable code jumps to are disconnected** (section 12, Labelled sections): a chain headed by a label that's jumped to only from disconnected code (`//~` lines, or another such section) is no longer written as part of the script; it's written as disconnected (`//~`) too, as it can never run. A section nothing jumps to stays in the graph's own block, as before.

**Changes in v0.208:** **wired jumps** (section 12, Wired jumps; section 15, Node decorators): an entry drawn in its row now has its output pin, on the node's right edge beside the entry. Dragging it onto a node's input makes the entry jump there (`-> _001`), giving the node an automatic label badge if it has no label (a Label node, or a node with a badge, keeps its own name); any number of entries can go into one input, beside an ordinary wire. A jump to an automatic label (`_` and digits) from a pin, an entry's or a Then pin's, is drawn as a wire from that pin to the label's input, in the wire's colour and thickness, not as a dashed goto line; its jump tag and the automatic badge show only while their node is selected (to rename them). Alt+click on the pin takes the jump off (Alt+click on the input it goes into takes off every wired jump into it), and an automatic badge goes when nothing jumps to it any more (also when a Then jump to it is retyped or replaced by a wire). Named labels keep the tag and the dashed line. Only the graph changes: the text is `-> _001` and `label _001;` as before. In C++: `UBangoEdGraphNode::IsEntryJumpPin`, `JumpEntryTo`, `HasJumpsTo`, `RemoveUnusedAutoBadge`; `Bango::NodePins::Entry` is the jump pin for an entry drawn in its row.

**Changes in v0.207:** **a label badge can be typed in** (section 12, Label badges): a node that can have a label badge shows the empty jump tag (the faint grey pill, as a free Then pin's) left of its input: always while nothing is wired into it, and while the node is selected when something is. Type a name in it to put a label just before the node (`label name;` on the line before it), as one undoable change; a name the graph already has, a keyword, or one that isn't a name is refused, saying why. Jumps already naming it (a missing label) come there. The node keeps any wire into it. In C++: `UBangoEdGraphNode::RenameInLabel` adds a badge to a node without one; `SBangoGraphPin::GetBadgeHostNode`, `GetInputTagVisibility`.

**Changes in v0.206:** **unbroken runs, and kept entry jumps** (section 7, Unbroken runs and kept jumps; section 12, Labelled sections; BangoYap requests 26 and 27): commands can keep a stretch of a script from waiting, and keep an entry's `-> label` and its use-up for another command to take later. Nothing new is written in scripts. A command whose signature says `.OpensUnbrokenRun(Name)` can open that run from a handler that returns Done (`Call.OpenUnbrokenRun(Name)`); while it's open, the script instance waiting (a command returning Pending, a `waitUntil` that pauses) stops the script with an error, and so does the script ending; a command with `.ClosesUnbrokenRun(Name)` closes it as it's called, before its Start. The command that opened a run is told when the script ends with it open (`FBangoCommand::UnbrokenRunEnded`). A block command's handlers can keep an entry's jump (`Call.GetEntryJump(i)`, an `FBangoKeptJump`) and the entry itself (`Call.KeepEntry(i)`, an `FBangoKeptEntry`), both saveable values; later any command can use the entry up (`Call.UseUpKeptEntry`) and take the jump (`Call.TakeJump`, from Start or Poll, returning Done), which goes to the label as a `goto` on its own line would, within its function, never into a loop or a command's block that isn't open there, nor out of one that is. `.EntryJumpsKeptWhen(Param, Value)` names the calls whose entries' jumps are kept (BangoYap's `Prompts(DEFERRED)`): for them, the graph writes the sections those jumps go to in the innermost command block around the call, not in an `if` or loop between. In C++: `FBangoCommandSignature::OpensRuns`, `ClosesRuns`, `KeptJumpsParam`, `KeptJumpsValue`; `FBangoCommandCall::OpenUnbrokenRun`, `RunName`, `GetEntryJump`, `TakeJump`, `KeepEntry`, `UseUpKeptEntry`; `FBangoKeptJump`, `FBangoKeptEntry`; `FBangoFunctionCode::Labels` (`FBangoLabelInfo`), `SpawnRanges` (`FBangoCodeRange`); `FBangoBlockInfo::EntryGotoLabels`, `EntryLines`; `Bango::SetGraphCommands`, `GetGraphCommands`.

**Changes in v0.205:** **formatted lines keep their key** (section 7, Entries keyed by their text; section 7, Text formatting): an entry's line keyed by its text can be formatted, `01 @hojo Say(FormatText(TEXT("UXA010", "You have {0} coins."), _coins));`, and its ID is its pattern's key (`UXA010`); before, only a `TEXT` or `TEXT_NS` written out was allowed there. For commands, `Bango::GetTextKey(Text, OutKey, OutNamespace)` gives a text's key: its own, or for a formatted text the key of the pattern it was made from, which a formatted text keeps through copies, saving and loading (Unreal's `FTextInspector::GetKey` gives none for a formatted text).

**Changes in v0.204:** **the flag badge, for decorators** (section 15, Node decorators; section 12, Once badges; BangoYap request 25): the once badge is a public widget, `SBangoFlagToggle` (an icon or a label, `IsOn`, `Warning` (red: set where it doesn't belong), `IsEditable` (by default, not while a game plays in the editor), `OnToggled`, called on the next tick). `Bango::GetEntryFlagIcon(Flag)` and `Bango::GetEntryFlagIcon(FlagInfo)` give the built-in flags' icons and a declared flag's. A decorator gets an entry's flag as a badge with `Context.MakeEntryFlagToggle(Entry, FlagName)` (`once`, `fallback` or a declared flag), bound to it: one undoable change, turning off what it excludes, red for a fallback out of place or a flag the command doesn't declare (which can now be taken off). `FBangoHoverReveal` gives the once badge's timing (shown while hovered, and 0.4 s after). Nothing changes in how the node's once badge looks or works.

**Changes in v0.203:** **`<once:UID>` on a command with a block too** (section 8, once; section 12, Once badges): `Speech(1) <once:482913>` (then its block, the `{` on the next line or on its own) runs the command, block and all, only the first time it's reached; after that the whole statement is skipped, and a `-> label` after its `}` still jumps. Its node has the once badge as a call's has. (Before, `<once:...>` on a command with a block was an error.)

**Changes in v0.202:** **`<once:UID>` on a call** (section 8, once; section 12, Once badges): any call on one line, of a command or of the script's own function, can end with `<once:UID>` (before its `-> label` and `;`): it runs only the first time it's reached, per actor, as `if (Once(UID))` around it would; after that it's skipped (its arguments aren't worked out) and the script carries on, its `-> label` too. The UID is a number written in the tag, unique with every `Once(...)` and `<once:...>` in the file (a compile error) and across the project (the save check). A bare `<once>` on a statement, or one on anything but a call on one line, is an error that says what to do. In the graph, a call's node has a **once badge** just right of its title bar, outside the node: bright while it's on; off, it shows only while the node is hovered or selected. Clicking it turns `<once>` on (with a new random free UID) or off. Pasted copies get new UIDs. The text editor colours the tag. In C++: `FBangoCallStmt::bOnce`, `OnceUid`, `OnceLoc`; `FBangoGraphNode::bOnce`, `OnceUid`; `UBangoEdGraphNode::bOnce`, `OnceUid`, `CanHaveOnce`, `SetOnce`; `SBangoGraphNode::GetOverlayWidgets`.

**Changes in v0.201:** **`Once(UID)`, and unique IDs** (section 7, Unique IDs; section 7, Built-in commands): `Once(482913)` is true the first time it runs for the script's owner, and false every time after; kept in the globals' persistent part as used-up entries are (saved with the game, kept between levels, cleared by Reset Bango State). Its first argument is a **UID**, a whole number written in the call, unique across the project: a repeat in the file is a compile error, and saving (or Validate Assets) reports one also used in another script. UIDs are checked only against other UIDs, not entry IDs. The graph editor's node menu has **If Once** (an If on `Once(...)`), which gets a random free 6-digit UID; typing `Once()` in any node's field gives it one too, and pasted or duplicated nodes get new ones. The text editor's right-click menu has **Insert New Once UID**. Any command can take a UID: `.UniqueId()` (its first parameter, an int), with `Call.IsUniqueIdUsedUp()` and `Call.UseUpUniqueId()`. `Once` is now a built-in command, so a script function named `Once` is an error. In C++: `FBangoCommandSignature::UniqueId`, `FBangoCommandCall::UniqueId`, `Bango::GetUniqueIdLiteral`, `Bango::FindUniqueIds`, `Bango::FillUniqueIds`, `Bango::CollectProjectUniqueIds` (`FBangoUniqueIdUse`), the asset registry tag `BangoUniqueIds`, `UBangoEdGraphNode::FillUniqueIds`, `MakeRandomUniqueId`.

**Changes in v0.200:** **a warning when the start script is started early** (section 15, Level start scripts): when a script starts before the world begins play and so pulls the level's start script ahead of it, the output log gets a warning naming the level and that script, saying some Bango IDs may not be registered yet and to start that script from BeginPlay or later.

**Changes in v0.199:** **the level start script can wait** (section 15, Level start scripts): the rule is now that it's **the first script to start** in its world, not that it must finish straight away. It starts when the world begins play, runs until it first waits (as any script does), and then carries on like any running script, resumed first each frame since it started first. A command that waits no longer fails it. If anything starts a script before the world begins play (an actor's PostInitializeComponents, say), the start script starts just before it. A new start script's opening comment no longer says latent commands aren't allowed.

**Changes in v0.198:** **automatic label names are `_001`, and are shown as arrows alone** (section 12, Label badges): merging wires names a new label `_001`, `_002`, ... (was `_L001`). A label whose name is `_` and only digits is *automatic*: in the graph, its badge, the jump tags going to it (Then jumps, entries' `->`) and its compact Go To nodes show their arrow without the name (a compact Label node shows nothing above its knot). Click such a tag (or double-click a compact Go To node's arrow) to show the name and type in it. The name is still in the tooltips, the text and the LABELS list. In C++: `Bango::IsAutoLabelName`.

**Changes in v0.197:** **no icon on the Then output** (section 12, Pins and wires): the main output no longer shows the dot-and-arrow icon beside it (v0.168); like a plain node's one output, it has no label. Its name is still in its tooltip and menus. The icon's style entry (`Bango.Pin.Then`) and `FBangoEditorStyle::GetThenIcon` are gone; `Resources/Icons/PinThen.svg` is no longer used.

**Changes in v0.196:** **goto lines show their way** (section 12, Pins and wires): each goto line has a small solid arrowhead halfway along it, pointing from the jump to the label, in the line's colour (fainter on a curve, light blue while an end is selected). A line too short for one has none.

**Changes in v0.195:** **curved goto lines are fainter** (section 12, Pins and wires): a goto line drawn as a curve (longer than **Goto Line Curve Distance**) is drawn at half its colour's opacity (Goto Line Color, or Goto Line Selected Color while an end is selected), so long lines across the graph stay in the background.

**Changes in v0.194:** **an input with a label badge is drawn filled** (section 12, Label badges), as a Then pin with a jump is: jumps come in there, so it reads as connected.

**Changes in v0.193:** **Alt+click takes a Then jump off** (section 12, Then jumps): Alt+clicking a Then pin that has a jump (`-> label`), or **Break Link(s)** on it, takes the jump off, as emptying its tag does (one undoable change).

**Changes in v0.192:** **wiring into a node with a label badge makes a jump** (section 12, Label badges): dragging an output onto the input of a node that has a badge makes no wire and asks nothing: the output jumps to the badge's label instead (its Then jump, `-> _L001`, or a compact Go To node from a pin that can't carry one), as one undoable change. While dragging, the hint says *Jump to its label: -> _L001*.

**Changes in v0.191:** **far goto lines going back are curves too** (section 12, Pins and wires): a goto line longer than **Goto Line Curve Distance** is now always a Blueprint-style curve, also when its label is to the left (it loops round, as Blueprint's backward wires do). Before, a line going back always took the routed way round the nodes, ignoring the setting. Shorter lines going back still go round the nodes.

**Changes in v0.190:** **Collapse Label** (section 12, Label badges): a Label node's right-click menu has **Collapse Label** when its Then is wired into a node that can have a badge, has none, and has no other wire into it. It deletes the Label node and puts its label on that node's input as a badge; any wire into the Label node goes into that node instead. One undoable change; **Split into Label Node** undoes it. In C++: `UBangoEdGraphNode::GetLabelCollapseTarget`, `CollapseLabel`.

**Changes in v0.189:** **merging makes every wire a jump** (section 12, Label badges): after **Add Label and merge?**, the new wire is a jump to the label too, as the one already there is (its Then jump, or a compact Go To node from a pin that can't carry one), so nothing stays wired into the node: everything comes in by its label. (Its node then starts a labelled section.)

**Changes in v0.188:** **label badges: a label on a node's input pin** (section 12, Label badges): wiring an output into an input that already has a wire asks **"Add Label and merge?"**. Yes gives the node a label badge on its input (`_L001`, `_L002`, ..., or the label it already has), turns the wire that was there into a jump to it (its Then jump, `-> _L001`; or, from a pin that can't carry one, a compact Go To node on that wire), and makes the new wire, as one undoable change. No leaves things as they were. A badge is written `label _L001;` without node metadata on the line before its node, and reading text, a `label` without `//@` followed by a statement is that node's badge (a label with `//@` stays a Label node, so scripts saved before open as they were). A badge is a label like any other: gotos, Then jumps and entries' `->` go to it, its goto lines end at it, it can start a labelled section, and the LABELS list counts, finds and renames it. It's shown left of the input as `name →`, red if another label has its name; type in it to rename it (and its jumps), or empty it to take it off when nothing jumps to it. **Split into Label Node** (the node's right-click menu) turns it into a Label node. In C++: `FBangoGraphNode::InLabel`, `Bango::GetNodeLabel`, `Bango::CanHaveLabelBadge`; `UBangoEdGraphNode::InLabel`, `GetLabelName`, `CanHaveLabelBadge`, `CountGraphLabels`, `RenameInLabel`, `SplitLabelBadge`, `RenameLabelInGraph`, `MakeAutoLabelName`; `UBangoEdGraphSchema::TryCreateConnection`; `SBangoJumpTag::ForInput`.

**Changes in v0.187:** **LABELS can be sorted** (section 12, The script editor): a controls row at the top of the list, **Sort: As in Script | A to Z**. As in Script lists the labels in the order they come in the script's text (names only jumped to after them); A to Z by name, ignoring case. The choice is kept between sessions (the editor's ini).

**Changes in v0.186:** **a LABELS list in the Script Data pane** (section 12, The script editor): below FUNCTIONS, the shown graph's labels, each name once, with how many jumps go to it (Go To nodes, Then jumps and entries' `->`). Click one to select its Label node and bring it into view (with several of that name, each click goes on to the next). Double-click it (or click it again) to rename it: the label and every jump to it in that graph are renamed, as one undoable change; a name that's taken, a keyword, or not a name is refused, saying why. Drag one onto the graph for a Go To node that jumps to it. A name only jumped to (no label has it) is listed in red as *missing*, and renaming it renames the jumps; one with several labels is orange. In C++: `SBangoScriptEditor::FLabelEntry`, `UpdateLabelItems`, `RenameLabel`, `CheckLabelName`.

**Changes in v0.185:** **entries' `->` use the jump tag** (section 7, Commands with entries; section 15, Node decorators; BangoYap request 24): the jump tag beside a free Then pin (v0.184) is a widget of its own, `SBangoJumpTag` (public), so an entry's `->` looks and works the same: the faint grey pill when empty, `→ name` in the goto lines' colour (red when the graph has no such label) when it jumps, typed into the same way. BangoScripts' own slot entry rows use it for their `->` box. A decorator gets one with `Context.MakeEntryJumpTag(Entry)`: bound to the entry's `->` (`SetEntryGoto`), and the entry's goto anchor itself (no `MakeEntryGotoAnchor` around it; render transforms count). The decorator places it and decides whether it shows. In C++: `SBangoJumpTag` (`Label`, `LabelExists`, `OnSetLabel`, `OnDrawn`, `EmptyToolTip`), `FBangoNodeDecoratorContext::MakeEntryJumpTag`.

**Changes in v0.184:** **the jump tag is a text box on every free Then pin** (section 12, Then jumps): each unwired Then pin that can carry a jump has the tag beside it. Empty, it's a faint solid grey pill; click it and type a label's name (Enter, or clicking away, puts it in; Esc goes back), and it becomes the dark `→ name` tag. The label doesn't have to exist yet: until it does, the tag is red. Emptying the box removes the jump. A name that isn't one (`2go`, a keyword) is refused with a notification saying why. The goto line starts at the tag's right side as it's drawn. In C++: the tag is a widget in `SBangoGraphPin` (`MakeJumpTag`); `UBangoEdGraphNode::ThenGotoAnchor`; `SBangoGraphPin::GetJumpTagSize` is gone.

**Changes in v0.183:** **Then jumps: `statement -> label;`** (section 8, Then jumps; section 12, Then jumps): `->` at the end of any statement with a Then (before its `;`, or after its block's `}`) goes to the label after the statement, exactly as `goto label;` on the next line would: `WriteLog("Hi.") -> _stuff;`, `if (x) { ... } -> _after;`. Not on `goto`, `return`, `done`, `break`, `continue`, `label` or a function (an error says why); disabling the statement disables its jump. In the graph, the node's **Then pin carries the jump**, shown as a small dark tag `→ _stuff` just right of the pin (red when the graph has no such label), and the goto line starts at the tag. A pin with a jump isn't wired: wiring it takes the jump off, and setting one takes the wire off. Right-click the Then pin for **Jump to Label...** (the graph's labels, or type a name) and **Remove Jump**; **Split into Go To Node** turns it into a Go To node wired after it, and **Merge into Jump** on a Go To node that's the only thing after a node's Then does the reverse. Text keeps the form it's written in: `a(); goto x;` stays a Go To node. A `->` counts for labelled sections as a `goto` does. In C++: `FBangoGotoStmt::bThenJump`, `FBangoGraphNode::ThenGoto`, `UBangoEdGraphNode::ThenGoto`, `CanHaveThenJump`, `SetThenGoto`, `MergeIntoJump`, `SplitThenJump`, `SBangoGraphPin::GetJumpTagSize`.

**Changes in v0.182:** **Enter in a slot box goes on to the next entry's** (section 7, Commands with entries): in BangoScripts' own entry rows, pressing Enter in an entry's slot box puts the slot in and gives keyboard focus to the next entry's slot box, its number selected, if there's an entry below. In C++: `UBangoEdGraphNode::SlotEntryBoxes`, `PendingSlotFocusEntry`.

**Changes in v0.181:** **goto lines going back go round the nodes** (section 12, Pins and wires): when the label is to the left of the goto, its line leaves the goto to the right, turns sharply up or down, runs across clear of both nodes (between them when there's room, else above them both), and comes down or up into the label from its left; it no longer runs behind the nodes. A curved line (longer than Goto Line Curve Distance) takes the same way with wider turns.

**Changes in v0.180:** **goto lines pick their shape by length** (section 12, Pins and wires; section 11): a line whose ends are more than 400 graph units apart is a curve, as Blueprint's wires are; a shorter one is shaped as Bango's wires are. The editor preference **Goto Line Curve Distance** (400; 0 for always curves) sets where; it replaces **Goto Lines As Curves**. In C++: `UBangoEditorSettings::GotoLineCurveDistance` (`bGotoLinesAsCurves` is gone).

**Changes in v0.179:** **a selected goto's or label's goto lines are light blue** (section 12, Pins and wires; section 11): while a Go To node, a node whose entries jump with `->`, or a Label node is selected, its goto lines are drawn in **Goto Line Selected Color** (light blue), over the others. In C++: `UBangoEditorSettings::GotoLineSelectedColor`.

**Changes in v0.178:** **goto lines have the wires' shape** (section 12, Pins and wires; section 11): by default they're drawn as Bango's own wires are, straight lines with kinks and rounded corners (Kink Distance, Kink Radius, Back Wire Drop), below the nodes when they go back to the left, still faint and dashed; and they run from the goto's Then pin to the label's input pin (a compact one's knot), where a wire would. **Goto Lines As Curves** is now off by default: on, they're Blueprint-style curves between the same points. In C++: `FBangoConnectionDrawingPolicy::MakeRoundedPoints`.

**Changes in v0.177:** **compact goto and label nodes for names that start with `_`** (section 12, Pins and wires; BangoYap request 23): a Label node whose name starts with `_`, and a Go To naming one, is drawn as a small knot, the size of a reroute's and on the grid as one is, with its name in small text centred just above it, as written (`_retry`; a goto's after an arrow, `→ _retry`). A label's knot is a reroute's dot, wires passing straight through it; a goto's is a diamond, with only its input drawn unless something is wired from its output. Goto lines run knot to knot. Double-click the name to rename it (one undoable change); a name without `_` makes it a full node again, and adding one makes it compact. A disabled one is faded; a compile error makes it red, the error in its tooltip, which shows the statement (`goto _retry;`) and its comment. It's selected as a reroute is, outlined by the debugger as any node is, and a label's knot gets the end cap where its section's chain ends. Always on; only the drawing changes. In C++: `UBangoEdGraphNode::IsCompactJump`, `SBangoJumpKnotPin`, `SBangoGraphNode`'s compact form (`UpdateCompactGraphNode`), `FBangoEditorStyle::GetDiamondKnotBrush` (`Resources/Icons/KnotDiamondConnected.svg`, `KnotDiamondDisconnected.svg`), `FBangoConnectionDrawingPolicy::GetPinCenter`.

**Changes in v0.176:** **a Go To node's title has a button that shows its label** (section 12, Pins and wires): an arrow into a ring, after the title. Clicking it selects the Label node with the goto's name in the same graph and brings it into view; with several (a compile error), each click goes on to the next, top to bottom. With none, it says so (*"There's no label Hub in this graph."*); with no name, it's greyed out. In C++: `SBangoGraphNode::MakeGotoLabelButton`, `OnGotoLabelClicked`; `FBangoEditorStyle::GetGotoLabelIcon` (`Bango.GotoLabel`, `Resources/Icons/GotoLabel.svg`).

**Changes in v0.175:** **goto lines for entries' `->`** (section 12, Pins and wires; section 15, Node decorators; BangoYap request 22): each enabled entry with a `-> label`, of any command with entries, has a goto line to each Label node with that name, with the same look and rules as a Go To node's. It starts where the entry's `->` is drawn: BangoScripts' own rows anchor it on their `->` box, and a decorator wraps what shows an entry's `->` in `Context.MakeEntryGotoAnchor(Entry, Content)` (it can hang outside the node: render transforms count). An entry with no anchor drawn starts at the node's right side, halfway down. In C++: `FBangoNodeDecoratorContext::MakeEntryGotoAnchor`, `UBangoEdGraphNode::EntryGotoAnchors`.

**Changes in v0.174:** **goto lines are curves** (section 12, Pins and wires; section 11), as Blueprint's wires are: from the goto's Then pin to the label's input pin, still faint and dashed. The editor preference **Goto Lines As Curves** (on) turns them back into lines shaped as Bango's wires are, from side to side. In C++: `UBangoEditorSettings::bGotoLinesAsCurves`; `FBangoConnectionDrawingPolicy::GetPinPoint`, `MakeSplinePoints`.

**Changes in v0.173:** **goto lines** (section 12, Pins and wires; section 11): the graph draws a faint dashed line from each Go To node to the Label nodes with its name (in the same graph), shaped as the wires are (kinks, and below the nodes when it goes back to the left), from the goto's right side to the label's left, halfway down each, behind the nodes. It's only a guide: not a wire, and it can't be clicked or cut. Disabled gotos and labels have none. Editor preferences: **Draw Goto Lines**, **Goto Line Color** (its alpha is how faint), **Goto Line Thickness**, **Goto Line Dash** and **Goto Line Gap**. Entries' `->` have no lines yet. In C++: `UBangoEditorSettings::bDrawGotoLines`, `GotoLineColor`, `GotoLineThickness`, `GotoLineDash`, `GotoLineGap`; `FBangoConnectionDrawingPolicy::Draw`, `DrawGotoLines`, `DrawDashedPath`.

**Changes in v0.172:** **`done;`** goes to the end of the block it's in (section 8, done): in the script itself that ends the script, in a void function it returns, in an `if`'s block it carries on after the `if`, in a loop's block it goes round again. It's a keyword now, so `done` can't be a name. **Labelled sections** (section 12): in the graph, a chain that starts with a Label and has nothing wired into it isn't disconnected any more: it's a **section**, part of the script, and goes in the innermost block that holds every `goto` and entry `->` that targets it (the script itself if none do), after that block's own chain, ordered top to bottom (then left to right) by where the sections are in the graph. So a prompt hub's Then pin and its choices' Label nodes don't need wiring: each choice's section sits wherever it's put. Each chain in a block with sections that doesn't end in `goto`, `return`, `done`, `break` or `continue` gets a `done;` without `//@` (but the last section), so nothing runs on into the next section; its Then pin shows an **end cap**. Reading text, a `done;` without `//@` that's followed by a label has no node, and a `label` after `goto`, `return`, `done`, `break` or `continue` starts a section rather than hanging off the jump's exec out. Opening a script whose sections saving would move to another block says which (*"When this script is saved from the graph, these labelled sections go in a different block..."*). A **Done** node is in the add-node menu, beside Return. **New in C++:** `EBangoStmtKind::Done`, `FBangoDoneStmt`, `EBangoGraphNodeKind::Done`, `FBangoGraphDocument::SectionHomes`, `Bango::FindMovedSections`, `Bango::FindSectionChainEnds`, `UBangoEdGraphNode::bSectionChainEnd`.

**Changes in v0.171:** **entry flags declared by commands** (section 7, Commands with entries; section 15): `<once>` and `<fallback>` are every entry's flags, as before. **Any other flag is one the block command declares** (`.EntryFlag(Name, Label, ToolTip, IconStyle, IconBrush, Excludes)`), and the command decides what it means: `Call.IsEntryFlagSet(i, Name)` says an entry has it, and **`Call.UseUpEntry(i)` uses any entry up** (from the block's next opening, kept as a `<once>` that ran is). A flag the command doesn't declare is an error (*"'showOnce' isn't a flag of 'Speech' entries. Its entries' flags are once, fallback..."*), and so is a flag with one it excludes (*"An entry of 'Prompts' can't be both <showOnce> and <once>..."*). **`<showOnce>` is gone from the plugin**: a prompt declares it, and uses an entry with it up when it shows it. The graph's rows have once, the command's own flags (with its labels, tooltips and icons) and fallback; turning one on turns off those it excludes. **Gone:** `Call.EntryShown`, `Call.IsEntryShowOnce`, `Bango::EntryShowOnce`, `Bango::GraphEntryShowOnce`, `Bango::UsedUpShown` (now `UsedUpByCommand`), the `Bango.Flag.ShowOnce` icon. **New in C++:** `FBangoEntryFlagInfo`, `FBangoCommandSignature::EntryFlags`, `FBangoBlockInfo::EntryCustomFlags` and `EntryFlagNames`, `FBangoEntry::Flags` and `FlagLocs`, `FBangoGraphNode::EntryCustomFlags`, `FBangoNodeDecoratorContext::EntryFlagInfos`, `EntryCustomFlags` and `SetEntryCustomFlag`, `UBangoEdGraphNode::SetEntryCustomFlag`, `HasEntryCustomFlag`, `GetEntryFlagInfos`. Saves are unchanged: what a prompt's `<showOnce>` used up stays used up.

**Changes in v0.170:** **a condition box's hint, set by the decorator** (section 15, Node decorators; BangoYap request 21): `FBangoConditionView::HintText` is what the box made by `MakeEntryConditionWidgetWithView` shows while it's empty. Unset, it's the usual *Always*; set empty, the box is blank, for a row whose own button already says what an empty condition means (a **Say:** button). Nothing else about the box changes.

**Changes in v0.169:** **the entry flags' toggles are icons** (section 7, Commands with entries): **once** a play triangle and a 1, **show once** an eye and a 1, **fallback** an arrow landing in a tray; bright when on, dim when off, the name in the tooltip. In C++: `FBangoEditorStyle::GetEntryFlagIcon(Flag)`; in the style set `BangoEditorStyle` by name, for other plugins' rows: `Bango.Flag.Once`, `Bango.Flag.ShowOnce`, `Bango.Flag.Fallback` (`Resources/Icons/FlagOnce.svg`, `FlagShowOnce.svg`, `FlagFallback.svg`).

**Changes in v0.168:** **the main output is labelled with an icon** (section 12, Pins and wires): a dot with an arrow pointing away from it, in the Then wires' colour, where it said "Then" (its name is still in its tooltip and menus). **An `if`'s true block's output is called Then** (was Do), so on an `if` the main output's name is **After**. The text form doesn't change. In C++: `FBangoEditorStyle::GetThenIcon` (`Resources/Icons/PinThen.svg`); `Bango::GetGraphNodeBranchName(If, 0)` is "Then" and `GetGraphNodeNextName(If)` "After".

**Changes in v0.167:** **Then wires and the others** (section 12, Pins and wires; section 11): a wire from a Then output is white and a little thicker, one from any other output (Do, Else, Body, cases, entries) dark grey and thinner, each set in the editor preferences (**Then Wire Color**, **Then Wire Thickness**, **Branch Wire Color**, **Branch Wire Thickness**). Through reroutes, the output a wire starts from decides; a reroute's dot takes its wires' colour. In C++: `UBangoEditorSettings::ThenWireColor`, `ThenWireThickness`, `BranchWireColor`, `BranchWireThickness`; `FBangoConnectionDrawingPolicy::IsThenWire`, `GetWireStyle`; `FBangoEditorStyle::GetWireColor` is gone.

**Changes in v0.166:** **the wires' corners are rounded** (section 12, Pins and wires): to the **Kink Radius** editor preference (6 graph units; 0 for sharp corners), and the kinks' spacing is in the editor preferences too: **Kink Distance**, **Kink Step** and **Back Wire Drop** (section 11). In C++: `UBangoEditorSettings::KinkRadius`, `KinkDistance`, `KinkStep`, `BackWireDrop`; `FBangoConnectionDrawingPolicy::DrawWirePath`; `GetKinkDistance` takes the distance and the step (the `KinkBase`, `KinkStep` and `BackWireDrop` constants are gone).

**Changes in v0.165:** **wires are straight lines with sharp corners** (section 12, Pins and wires): out of the output, a kink, straight to the kink in front of the input, in. A kink's distance from its pin grows with the pins on its node's side the wire runs past after it turns (16 units, then 8 more each), so the wires leaving a node's outputs fan out without crossing. A wire going back to the left runs below the nodes. In C++: `FBangoConnectionDrawingPolicy::DrawConnection`, `GetKinkDistance`, `MakeWirePath`, `KinkBase`, `KinkStep`, `BackWireDrop`.

**Changes in v0.164:** **Then is every node's first output** (section 12, Pins and wires; section 1's table): beside the exec input, as on Blueprint's nodes, with the node's other outputs under it in their order: `if` is Then, Do, Else; loops Then, Do; a sequence Then, Scope 0, Scope 1, ...; a switch Then, its cases, Default; a spawn Then, Run; a Wait Until Then, Timeout; a block command Then, Body. A sequence's or switch's **Add pin** button is under all its outputs. Nothing else changes: the pins are made from the text each time, so scripts are the same. A decorator's `PinNames` lists Then second, after In.

**Changes in v0.163:** **names from other plugins are registered** (section 4, Names from other plugins; BangoYap request 20): a plugin registers a name for its actor as its component initializes (`UBangoActorRegistry::RegisterPluginName(Name, Actor, Source, OutError)`, `UnregisterPluginName`), with the same checks as a Bango ID name; a clash, whichever registered either one, names both actors and both sources. An actor's entity name is its Bango ID name, else a plugin's, else a namer's (registered then), else as before. **The resolver is gone** (`AddEntityResolver`, `FBangoEntityResolver`): a name nothing registered isn't asked of anyone. `AddEntityNamer` takes the namer's source first. **The editor sees plugins' names in the level**: `UBangoActorRegistry::GatherLevelEntityNames` (`FBangoLevelEntityName`) gives the Bango ID names and, for each actor without one, a namer's name with its source; completion, the actor picker (**Named actors in the level**, with the source), the labels over actors (a plugin's name fainter, with its source; duplicates across sources in red), the script's references and the `call` checks all use it. Bango ID duplicates that differ only in case are now caught in the labels too. `SBangoActorNamePicker::FNamedActor::Source`.

**Changes in v0.162:** **entity names are `FName`s everywhere in C++** (section 4): the text versions are gone, with no compatibility left. Scripts, and what's saved, are unchanged. The Bango ID component's name (`FBangoIDName`) holds an `FName`, as does its Automatic ID. `FBangoValue::MakeEntity(FName)` and `GetEntity()` are the only ways in and out (`GetEntityName()` and `MakeEntity(FString)` are removed). `UBangoActorRegistry::FindEntity(FName)`, `FindActor(FName)` (in Blueprint they take a Name), `GetOrMakeEntityID` (gives an `FName`; none for an error), `Register` and `Unregister` take names (`FindEntityByName`, `FindActorByName` and `GetOrMakeEntityName` are removed). A resolver is given an `FName`, a namer gives one (none for none), and `FBangoEntityNameInfo::Name` is one. The `Bango::` helpers take and give `FName`s: `GetPlayerEntityName()` and `GetSelfEntityName()` (compare with `==`; `IsPlayerEntityName`, `IsSelfEntityName` and the `...FName` versions are removed), `GetEntityIDKind`, `GetEntityDisplayName`, `DescribeMissingEntity`, `GetEntityKeyword`, `MakeLevelEntityID`, `MakeAutomaticEntityID`, `MakeComponentEntityID`, `SplitComponentEntityID`, `GetLevelEntityPath` and `SetEntityDisplayName`. `Bango::EntityNameToText` gives a name's text, empty for none (`FName::ToString` gives `None`). `FBangoScriptOwner::BangoName` and `Holder` are `FName`s (`GetKeeper()` gives the one persistent variables are kept for), and `IBangoEntity::GetBangoEntityID`/`SetBangoEntityID` use one. `Bango::IsValidBangoIDName` still checks text (what someone typed).

**Changes in v0.161:** **entity names are the same whatever their case** (section 4, Bango ID names; section 3): an entity value is an `FName`, so `@hojo`, `@HoJo` and `@HOJO` are one entity: `==` on entities ignores case, and so does finding the actor. Two actors whose Bango ID names differ only in case clash (the second isn't registered). A name is at most 255 characters. An entity value is saved as its text, as before, so save data is unchanged. Names from other plugins (v0.159) no longer need one exact spelling. Entities are cheaper: a value holds the name inline (no string of its own), and comparing or looking one up compares numbers. In C++: `FBangoValue::MakeEntity(FName)`, `FBangoValue::GetEntity()` (an `FName`; `GetEntityName()` now gives a copy of its text), `UBangoActorRegistry::FindEntityByName(FName)`, `FindActorByName`, `GetOrMakeEntityName` (`FindEntity`, `FindActor` and `GetOrMakeEntityID` still take and give text), `Bango::GetPlayerEntityFName`, `GetSelfEntityFName`; `IBangoEntityResolver::IsEntityRegistered` takes an `FName`. The Bango ID component's name is still text.

**Changes in v0.160:** **entries keyed by their text** (section 7, Entries keyed by their text; BangoYap request 19): an entry's command registered with `.EntryIdFromTextKey(TEXT("Text"))` takes its entry's ID from its line's text key: its entry line has no `ID:` (`01 @guybrush Say(TEXT("EWB702", "...")) -> next;`), the argument must be a keyed `TEXT` or `TEXT_NS`, and the command isn't given an ID (its parameters are all its own). `<once>` and `<showOnce>` are kept by the key. Keys are unique in the file and across the project, whatever their namespace. Other commands keep `ID:`. The graph shows the key where it shows `ID:`; a new entry of such a command has no ID. In C++: `FBangoCommandSignature::EntryIdTextParam`, `Call.GetEntryKey(i)`, `FBangoBlockInfo::EntryKeys`, `Bango::GetEntryTextKey`, `FindEntryTextKeys`, `FindEntryCommandTextKey`, `CollectProjectEntryKeys` (`FBangoEntryKeyUse`, the `BangoEntryKeys` tag), `Bango::GraphEntryKeyed`, `FBangoNodeDecoratorContext::EntryKeys`, `UBangoEdGraphNode::IsKeyedEntry`, `NewEntriesAreKeyed`, `UpdateEntryKeyed`; `FBangoEntry::bHasId`, `FBangoCallExpr::bEntryCommand`.

**Changes in v0.159:** **entity names other plugins answer** (section 4, Names from other plugins; BangoYap request 18): a plugin can make `@hojo` stand for something with no Bango ID component, like a dialogue system's character. `UBangoActorRegistry::AddEntityResolver` answers a name nothing registered (asked each time, not remembered); `AddEntityNamer` names an actor with no Bango ID name, before `player`, a Level ID or an Automatic ID, so an actor handed in from C++ or Blueprint equals the `@hojo` a script writes; `AddEntityNameLister` gives the editor names to offer. A Bango ID name always wins. Names are case-sensitive, and must be ones a script can write after `@`. **The editors complete names after `@`** (the text editor and node fields: the open level's Bango ID names and the listed ones), and the actor picker lists the listed names under **Other names**. In C++: `FBangoEntityResolver`, `FBangoEntityNamer`, `FBangoEntityNameLister`, `FBangoEntityNameInfo`, `UBangoActorRegistry::Remove...`, `GetListedEntityNames`; `EBangoCompletionKind::Entity`, `FBangoCompletion::FindEntityWordBeforeCursor`, `MergeEntityItems`; `SBangoActorNamePicker::GetEntityCompletionItems`.

**Changes in v0.158:** **an entry's command is laid out without its ID** (section 7, Commands with entries; section 15): the ID is on the entry line, so the command's fields (in its row, or its node when wired) leave the signature's first parameter out, and field *i* is argument *i* as written after the target; `SetNodeField`'s indices match. The same command's node outside an entry still shows the ID field. In C++: `FBangoGraphNode::bEntryCommand` (set by `BuildGraph`; not compared or written), `UBangoEdGraphNode::bEntryCommand`.

**Changes in v0.157:** **the graph editor's rows for slot entries** (section 7, Commands with entries; section 15, Node decorators): a command with entries without a decorator of its own now has BangoScripts' rows: per entry, its slot (typed), ID (faint, copyable), command (typed, drawn in the row rather than as a node), condition, `->` label (typed) and flag toggles (once, show once, fallback), each edit one undoable change, refused with why when it would break the slots' order or the fallback rules; + Add Entry under them. A new entry's ID is the next after the highest in the project's Bango Script assets. Saving a script asset checks its entry IDs against the project's (`UBangoEntryIdValidator`; the IDs are in each asset's `BangoEntryIds` tag). The text editor colours `ID:`, `->` with its label, and flags. A decorator's context has the entries' slots, IDs, jumps and flags, and setters for them. In C++: `Bango::FindEntryIds`, `Bango::CollectProjectEntryIds`, `Bango::FindNodeDecoratorFor`, `FBangoEntryHold::bAnyCommand`, `UBangoEdGraphNode::SetEntrySlot`, `SetEntryGoto`, `SetEntryFlag`, `CheckEntryOrder`, `MakeNewEntryId`.

**Changes in v0.156:** **slot entries** (section 7, Commands with entries, rewritten; replaces the entry design of v0.139 to v0.155): an entry is now **one command, on one line**: `<slot> ID:<number> [target] Command(args) [-> label] [if (condition)] [<flag>] ...;`. **Slots**, written in increasing order: each slot's candidate is its first eligible entry, and commands work on slots (run each slot's candidate, the first, a random eligible entry, or show each slot's candidate as a prompt). **IDs**: unique in the file, meant to be unique across the project, given to the command as its first argument, and `ID` on the line is its number. **`-> label`**: the block closes as at its end, then jumps. **Flags**: `<once>` (used up when it runs), `<showOnce>` (used up when shown), `<fallback>` (only when nothing else is eligible; the last slot), used up per actor and ID in the globals, from the block's next opening. **Gone:** `entry`, `entry if (...):`, entry blocks, `default:`, the bypass from `Close`, `.EntriesHold(..., bMany)`, `.DefaultHoldsAnything()`, `.DefaultWhenAllConditional()`, `Call.EntryIsDefault`, `FBangoOpenEntries::Default`; `entry` is an ordinary name. **New in C++:** `.ReadsEntryArgs()` (with `Call.GetEntryTarget`, `GetEntryArgs`; the entry's command gets the same values), `.OnlyInEntriesOf({...})`, `Call.EntryShown`, the slot and eligibility calls, `FBangoOpenEntries::Eligible` and `UsedUp`; `FBangoGraphNode::EntrySlots`, `EntryIds`, `EntryGotos`, `EntryFlags`. Every number is decimal (leading zeros only line things up). The graph editor's rows for slot entries come later (stage 2): for now an entry's output is wired to its command's node, and the old entry rows, the default rules (v0.154) and the decorator features built on entry blocks (statements in rows, splitting and merging entries) aren't updated for slot entries yet. Save data with old open entry blocks can't be loaded.

**Changes in v0.155:** **a condition box that shows part of the condition** (section 15, Node decorators; BangoYap request 16): `FBangoNodeDecoratorContext::MakeEntryConditionWidgetWithView(Entry, View)` makes the usual condition box, but showing and editing `View.Shown` and writing `View.Write(Typed)` when it's committed (an `FBangoConditionView`), for a row whose own button stands for part of the condition: a **Skip if:** button for the `!( )` around it, with the box showing `HasMet(@guard)` for `!(HasMet(@guard))`, and typing `Mood == 2` there writing `!(Mood == 2)`. Everything else about the box (Tab, the *Always* hint, the error outline, a new entry's box opening) is as before.

**Changes in v0.154:** **a default kept by the graph editor, when every entry has a condition** (section 7, Commands with entries; section 15, Node decorators; BangoYap request 15): a command registered with `.DefaultWhenAllConditional()` has its `default:` there exactly when every enabled entry has a condition: each edit of its entries in the graph adds an empty default when they all have one, and takes out an empty one when an `entry:` (which always passes) is among them, in the same undoable change. A default that holds something is kept, and marked: its pin and wire red, with why, and a warning on the node. A script typed without the default it needs isn't changed, only warned about. The menu's **Add Default** isn't offered for such a command, and **Delete Default** is greyed while the default is needed. In C++: `FBangoCommandSignature::bDefaultWhenAllConditional`; `UBangoEdGraphNode::AddsDefaultItself`, `GetDefaultProblem` (`EBangoDefaultProblem`), `ApplyDefaultRule`; `FBangoNodeDecoratorContext::bAddsDefaultItself`, `bDefaultUnreachable`, `bDefaultMissing`, `DefaultProblem`.

**Changes in v0.153:** **the rows' controls, drawn by BangoScripts** (section 15, Node decorators; BangoYap request 14): `SBangoEntryDragRow` now draws a row's controls outside the node at its left, while the node is selected (not while a game plays in the editor): for a statement, a full-height grab handle with its disable toggle on its middle; for an entry, on its header (`.Header(...)`; its other content goes under it), its disable toggle and grab handle (no grab handle on the default); and in each statement's gap row below it, and in the place before an entry's first statement (`SBangoEntryDragRow::MakeFirstStatementGap`), an insert-here **+**. The + puts in the statement the decorator makes (`IBangoNodeDecorator::MakeNewStatement`, asked when it's clicked; its tooltip `GetInsertStatementTooltip`). Where they go is worked out from the node's edge (`.EdgeOffset`, by default `StatementIndent` for a statement's row and `-Bango::NodePins::EdgeInset` for an entry's); their look is in `FBangoEntryDragStyle` (`ControlButtonStyle`, `EnabledIcon`, `DisabledIcon`, `InsertIcon`, `ControlIconColor`, `ButtonSize`, `ButtonSpacing`, `ControlsGap`, `InsertButtonHeight`, `ColumnInset`, `StatementIndent`, `ControlsHoverMargin`). `.bShowsControls(false)` and `.bShowsInsert(false)` leave them out.

**Changes in v0.152:** **dragging rows, in BangoScripts, and to and from the graph** (section 7, Commands with entries; section 15, Node decorators): the row drag (reordering lines and entries, moving them to another entry or another node, the trash) is now BangoScripts', not each decorator's: a decorator wraps each entry's row and each statement's in an `SBangoEntryDragRow` (`SBangoEntryDragRow.h`), which works out where a drag can go and makes the move, and keeps its own look with an `FBangoEntryDragStyle`. A **line dropped on the bare graph** becomes a node of its own there, with its ID, comment and disabled state, an option's block wired to its Body; **an entry dropped there** becomes the one entry of a new node of the same command, with the old node's arguments. **A node dragged** (alone) **over a row** shows where it would go in, red where it can't, and goes in as a line when let go: a call of a command the entry holds, with room for it, with nothing wired to its In or Then (unwire it first); its Body's wire moves to the line's pin. Going in is an undoable change of its own, after the move. In C++: `UBangoEdGraphNode::MoveEntryStatementToGraph`, `MoveEntryToGraph`, `CanMoveNodeIntoEntry`, `MoveNodeIntoEntry`; `SBangoEntryDragRow`, `FBangoEntryDragOp`, `FBangoEntryDragStyle`, `FBangoEntryDropPlace`.

**Changes in v0.151:** **the Entry menu, reworked** (section 7, Commands with entries; section 15, Node decorators): the items are **Insert Entry Above** and **Insert Entry Below** (renamed from Insert Entry Block …), **Delete Line** (on a statement's row only: it removes that statement, as `RemoveEntryStatement` does) and **Delete Entry** / **Delete Default** (on an entry's own row only). Deleting an entry that holds lines and isn't the first **asks**: **Delete Lines** (as before), **Move Lines Up** (to the end of the entry above, in their order, with their comments, blocks and wires, in one undoable change), or **Cancel**; Move Lines Up isn't offered when the entry above has no room (a command whose entries hold one). The first entry, or one holding no lines, is deleted without asking. The **Entries** section (Add Entry, Add Default, each entry's Remove, Move and Disable, Use a Plain Block) is left out of the menu of a node with any entry drawn in its row; nodes whose entries are pins keep it. In C++: `UBangoEdGraphNode::CanMergeEntryUp`, `MergeEntryUp`, `DeleteEntryAsking`.

**Changes in v0.150:** **entry items in the node menu, for what was right-clicked** (section 7, Commands with entries; section 15, Node decorators): a decorator's rows say which entry, or statement in a row, a right-click is on (`FBangoNodeDecoratorContext::SetMenuTarget`), and the node menu then has **Insert Entry Block Above** and **Below** (a new entry, with no condition, there; on a statement, the entry split there, the new entry below it taking the statements from there on) and **Delete Entry** (**Delete Default**). A decorator can leave the rest of the Entries section out (`IBangoNodeDecorator::ShowsEntriesMenu`), for a node whose rows do all that. In C++: `UBangoEdGraphNode::InsertEntryAt`, `SplitEntry`.

**Changes in v0.149:** **moving to another node** (section 15, Node decorators): a decorator can move a statement drawn in a row to an entry of another node whose entries hold it (`FBangoNodeDecoratorContext::MoveEntryStatementToNode`), and a whole entry to another node of the same command, or to any place in its own (`MoveEntryToNode`), each one undoable change that keeps comments, IDs, blocks and the wires on their pins. Every context has its node (`GraphNode`), to name the node moved to. In C++: `UBangoEdGraphNode::MoveEntryStatementToNode`, `MoveEntryToNode`.

**Changes in v0.148:** **a node's whole text replaced** (section 15, Node decorators): a decorator can replace a command node's whole text, or a statement's in an entry's row, as one undoable change (`FBangoNodeDecoratorContext::SetNodeText`, on the node's context and each of `EntryStatements`'): to change the command and its arguments together, a `Say` into a `SayM`. It keeps its comment, ID, position, disabled state and wires; it must still be one call, of a command of the same kind (with a block or without), a statement one its entry holds, and a node whose entries are drawn in their rows keeps its command. In C++: `UBangoEdGraphNode::SetNodeText`, `SetEntryStatementText`.

**Changes in v0.147:** **the text pane keeps its place** (the script editor; nothing in the language): when the script's text is written again (after an edit in the graph, say), the text pane stays scrolled where it was, and its cursor where it was, rather than going back to the cursor (often the top). Before, putting the cursor back scrolled the view to it.

**Changes in v0.146:** **no flash when a node changes** (the graph editor; nothing in the language): a change to a node (a field, an entry, a statement in a row, disabling it, the debugger's marks) now draws only that node again, laid out at once, rather than every node in the graph, a frame later. Before, the graph's schema let the graph panel throw away and remake every node widget on any change (`UEdGraphSchema::ShouldAlwaysPurgeOnModification`, true by default; `UBangoEdGraphSchema` now says false, as Blueprint's does), and a node rebuilt by itself was drawn unsized for a frame; now `SBangoGraphNode::UpdateGraphNode` lays it out straight away, as the graph panel does a new node. Node edits notify the graph with `NotifyNodeChanged`; only rebuilding every node (`RebuildAllNodes`) still uses `NotifyGraphChanged`.

**Changes in v0.145:** **no room for fields a decorated node doesn't show** (section 15, Node decorators): a decorated node whose fields are all left out (`HidesField`), or that has none, keeps no room for them: `Context.MakeDefaultFieldsArea()` is the null widget then, and so is the band's middle for a decorator that doesn't make its own fields area. Before, they kept the gap above the first field (and a node with no fields a 29-pixel space), as blank space above a decorator's own content. With a field shown, the gap is kept, so the first field is in line with the pins. Nodes without a decorator are as before.

**Changes in v0.144:** **a decorator's areas, and its pins by name** (section 15, Node decorators; section 7, Commands with entries): a node is now its band (the input pins, the fields, the output pins) and, under it, the decorator's **rows area**, the node's whole width (`IBangoNodeDecorator::MakeRowsArea`): for a command with entries, a row per entry, with its condition, its lines or options and its pin. A decorator can also replace the band's whole middle (`MakeFieldsArea`, with `Context.MakeDefaultFieldsArea()` for the usual fields). **Any pin can be placed** in either area by name (`Context.MakePinWidget(Bango::NodePins::Then)`; `In`, `Then`, `Body`, `Entry(i)`, `Default`, `Statement(Entry, i)`; `Context.PinNames` lists them); one not placed is drawn where it would be. A command with entries whose decorator gives rows draws them there only, with no Add pin button: `Context.AddEntry` and `AddDefaultEntry` add them. **Taken out:** `MakeEntryRowWidget`, `MakeExtraContent` and `MakeEntryStatementPinWidget` (a decorator using them must move to the new functions).

**Changes in v0.143:** **entries drawn in their rows** (section 7, Commands with entries; section 15, Node decorators): for a command whose entries hold only certain commands (`.EntriesHold`), its decorator can have an entry's statements drawn in the entry's row (`IBangoNodeDecorator::DrawsEntryStatements`) rather than as nodes wired from its output: a Speech's lines, a Prompt's options, each option with its own output pin for its block. The text is the same: each statement is still a node in it, with its metadata. An entry holding anything else, and a default that may hold anything, are drawn as nodes. The decorator is told each statement as a node's context (`FBangoNodeDecoratorContext::EntryStatements`), places their pins (`MakeEntryStatementPinWidget`), and inserts, removes, moves (within an entry or to another) and disables them (`InsertEntryStatement`, ...), each one undoable change; compile errors and the debugger reach a statement in its row. Every context also has `Comment` and `ErrorMessage`, and a command with entries' has `RemoveEntry`, `MoveEntry` and `SetEntryDisabled`. Reroutes in such an entry aren't kept. In C++ (BangoGraphEdit.h): `FBangoEntryHold`, `Bango::GetNodeCommandName`, `CanFoldEntry`, `FoldEntries`, `UnfoldEntries`, `ValidateEntryStatement`.

**Changes in v0.142:** **what entries hold, and a bypass from the close** (section 7, Commands with entries): `.EntriesHold({ TEXT("Say"), TEXT("SayM") }, /*bMany*/ true)` lets each entry hold any number of calls of the commands named, in any mix, and nothing else (*"A Speech's entries hold only Say and SayM calls: put conditions on the entry ('entry if (...):'), and anything else before or after the Speech."*); `.EntriesHold(TEXT("AddPrompt"))` is still one call or none. `.DefaultHoldsAnything()` lets the `default:` hold ordinary statements, as a bypass. A command's `Close` (or its `Poll`) may now run its **default** with `RunEntry`: the block is over then, as for a block `RunBlock` picks, and at the default's end the script goes on after the block, with no `EntryEnded` and no second `Close`. In C++: `FBangoCommandSignature::EntriesHoldCommands` (was `EntriesHoldCommand`), `bEntriesHoldMany` and `bDefaultHoldsAnything`.

**Changes in v0.141:** **a default entry** (section 7, Commands with entries; section 1, table; section 15, Node decorators): `default:`, last in an entry list, passes when none of the other entries does, worked out with them at the block's open and at each re-check or watch. The command still chooses what runs, so run all, select one, select random and a prompt's gathering all treat it as any entry that passed. A condition that reads an unset global doesn't pass, so the default does. One per list, and only last; with an enabled `entry:` (which always passes) it's an error. In C++, `Call.EntryIsDefault(i)` and `FBangoOpenEntries::Default`. In the graph, a **Default** row under the others (right-click > **Add Default**, **Remove Default**; it stays last); decorators get `FBangoNodeDecoratorContext::DefaultEntry`. Also fixed: while debugging, a node with a disabled entry dimmed the wrong rows. In C++: `FBangoEntry::bDefault`, `FBangoBlockInfo::DefaultEntry`, `FBangoGraphNode::bEntryDefault`.

**Changes in v0.140:** **the graph editor shows commands with entries** (section 7, Commands with entries; section 1, table; section 15, Node decorators): the command's node has a row per entry, a box with its condition (empty, *Always*, for `entry:`) beside the entry's output, as a Switch node's case boxes are, then **Then**; no **Body**. **Add pin** (or right-click > **Add Entry**) adds one; right-clicking an entry's output removes, moves (**Move Entry Up** / **Down**) or disables it (a disabled row is faded). A command with optional entries switches between an ordinary block and entries (**Use Entries**, **Use a Plain Block**), and one that takes entries starts with one `entry:` in the node menu. An error in a condition outlines its box in red. While the debugger follows a copy of the script with the block open, rows whose entry didn't pass are dimmed and the running one is outlined. **Decorators** are told the entries (`FBangoNodeDecoratorContext::bEntries`, `EntryConditions`, `EntryDisabled`, `SetEntryCondition`, and the debugger's `bHasEntryDebug`, `DebugEntryPassed`, `DebugRunningEntry`) and can draw a row of their own (`IBangoNodeDecorator::MakeEntryRowWidget`, with `Context.MakeEntryConditionWidget` for the usual box). In C++: `FBangoGraphNode::bEntries` and `EntryDisabled` (its `CaseValues` are the conditions), `Bango::ValidateEntryCondition`, `FBangoInstance::GetOpenEntries` and `FBangoScriptDebugInfo::OpenEntries`.

**Changes in v0.139:** **block commands with entries** (section 7, Commands with entries): a block command registered with `.Entries()` has a block that's a list of entries, `entry if (condition):` and `entry:`, each with a block, and nothing else. Every entry's condition is worked out when the block opens, after the arguments; a condition must answer at once, and one that reads an unset global doesn't pass. The command chooses which entries run (`Call.RunEntry`, passed or not), is told at each one's end (`FBangoCommand::EntryEnded`), and can have the conditions checked again (`RecheckEntries`, polled in the same frame) or watched while it waits (`WatchEntries`, by `waitUntil`'s rules). `.EntriesHold(TEXT("AddPrompt"))` makes each entry hold one call of that command. `Call.BlockEntryNumber` says which entry a command is in. `entry` is a keyword. The graph editor can't show entries yet: such a script is edited as text. Save data from earlier versions can't be loaded.

**Changes in v0.138:** **`next` goes between a sequence's blocks** (section 8, sequence): `sequence { ... } next { ... } next { ... }`, so back-to-back braces no longer have to be read as one statement. It's required: a sequence block followed straight by `{` is a compile error ("Put 'next' between a sequence's blocks"), and so is `next` anywhere else, or with no block after it. As with `else`, the graph editor writes it on a line of its own, between one block's `}` and the next block's `{`. The graph doesn't change: a Sequence node still has Scope 0, Scope 1, ... and Then. `next` is a keyword, so it can't be used as a name.

**Changes in v0.137:** **`isNil` also checks what a call gives** (section 3, isNil): `isNil(GetFocus(@john))`, `isNil(MyFunction())`, and an element of what it gives, `isNil(GetList()[2])`, which is true past the end or when the call gave nil. The call runs as it would anywhere, and its arguments are read as usual. A calculation, a comparison or a value written out is still a compile error, since it's never nil.

**Changes in v0.136:** **saving no longer moves the script text pane to the end** (section 12): when the graph rewrites the text, its view and cursor stay where they were, and a save that changes only the hidden node metadata leaves the box alone.

**Changes in v0.135:** **the script editor's left pane (the script data pane) has a pullout tab of its own** (section 12): **Script Data**, a folder tab on the pane's right edge, below the Source Editor tab, puts the pane away to give the graph more room and slides it out again, like the other side panes. It's open to start with, and keeps its width.

**Changes in v0.134:** **a command can belong to a block where it's written in one, and be used anywhere else too** (section 7, Commands with a block): `.Inside(TEXT("Speech"), /*bOptional*/ true)`. Written directly in a `Speech` block, it's as with `Inside`; anywhere else (the top level, a function, another block command's block, a spawn block) it's allowed, and belongs to no block: its `Call.BlockState` is null, and ending a block there is an error. For a line said outside any speech, as if it had one of its own. `FBangoCommandSignature::bInsideOptional`.

**Changes in v0.133:** **the text macros are Bango's own, three instead of five** (section 3, Localized text): `TEXT("Key", "Source")` (was `LOCTEXT`), `TEXT("Key", "Source", "Notes")` (was `NOTELOCTEXT`), `TEXT_NS("Namespace", "Key", "Source")` (was `NSLOCTEXT`), `TEXT_NS("Namespace", "Key", "Source", "Notes")` (was `NSNOTELOCTEXT`), and `TEXT_INV("Source")` (was `INVTEXT`). Notes for translators are an optional last string, and a text with a namespace of its own stands out. `#LOCTEXT_NAMESPACE` is now **`#TEXT_NAMESPACE`**. The old names are errors that say what they're called now (*"'LOCTEXT' is now TEXT: TEXT("Key", "Text")"*), and stay reserved; `TEXT`, `TEXT_NS` and `TEXT_INV` are reserved too, so they can't be defines. Autocomplete offers the three. Scripts written before this need their texts renaming. In C++: `Bango::GetRenamedTextMacro`.

**Changes in v0.132:** **other plugins can give defines of their own** (section 4, Defines from plugins): `Bango::RegisterDefines(TEXT("BangoYap"), { { TEXT("SELECT_RANDOM"), TEXT("int"), TEXT("3"), TEXT("Speech"), TEXT("...") } })` in a module's `StartupModule`, `Bango::UnregisterDefines(TEXT("BangoYap"))` in its `ShutdownModule`. A plugin's defines come before the project's, in the order the plugins registered: a name given twice keeps the first, and the other is left out with a warning in the log (and, for a project row, beside the row). Project Settings lists them under the project's own, read only; errors and the editors say which plugin a define is from. `FBangoDefineEntry::Source`, `Bango::DescribeDefineSource`, `GetRegisteredDefineError`.

**Changes in v0.131:** **defines**: project-wide named values every script can use by name and none can change, like `SELECT_RANDOM = 3` (section 4, Defines). They're in Project Settings > Plugins > Bango > Defines, each a SHOUTING_SNAKE_CASE name, a type and a fixed value. A use **compiles to the value**, so a define works wherever a fixed value does: a `case`, a global's default, a script variable's start, inside an array (`[SELECT_RANDOM, 1]`), and in `Bango::ParseFixedValue`. Writing to one, or declaring anything with a define's name, is a compile error. A script that uses one is compiled again when the defines change (`FBangoProgram::DefinesFingerprint`). The text editor colours them and offers them in autocomplete, as do node fields; the graph editor's side panel lists them (DEFINES). Blueprint: **Get Bango Define** Bool / Int / Float / String / Text, and **Is Bango Define**. C++: `BangoDefines.h` (`Bango::FindDefine`, `GetDefines`, `GetDefinesFingerprint`, `IsDefineName`, `SetProjectDefines`).

**Changes in v0.130:** **node decorators**: another editor module can change how the graph editor draws the nodes of its commands, by command name (section 15, Node decorators): the title, its colour and icon, the tooltip, the widget for any field's value, which fields are left out, and something more under the fields. The node's text is still what's saved; a decorator's widget sets a field through `FBangoNodeDecoratorContext::SetFieldValue`, as typing in it would. `Bango::RegisterNodeDecorator` / `UnregisterNodeDecorator` and `IBangoNodeDecorator`, in `BangoNodeDecorator.h` (the BangoScriptsScriptEditor module). Also checked: a text value keeps its key and namespace through the VM, copies, saving and loading (the Unreal test `Bango.Game.TextKeys`).

**Changes in v0.129:** **any command can find an open block of a block command** (section 7, Commands with a block): `Call.FindOpenBlock(TEXT("Conversation"))` gives the state of the nearest open block of that command in the running script, counting blocks opened by the callers of the function the command is in, or null. For a command that isn't written in the block (`Inside`), like a speech that belongs to whatever conversation is open around it. `FBangoCommandCall::Instance` is the instance making a call.

**Changes in v0.128:** **the editor shows and sets which variables are persistent** (section 12). In the graph editor's **Global Vars** and **Script Vars** lists (and a function's Function Locals), each row has a **Persistent** check box: for a global, checked is a `persistent global` and unchecked a world global, and the global's Set Global nodes in every graph are changed to match; for a script variable, it's `persistent scriptVar`, with its value as its `?=` first value. The node menu has **Persistent Local** nodes ("Persistent Local Int", ...) and **Set Persistent Global** nodes. In Blueprint, the **Set Bango Global** nodes have an advanced **Persistent** pin, which makes a global that doesn't exist yet a persistent global, and **Is Bango Global Persistent** says whether one is (section 11). In C++: `Bango::SetGlobalNodePersistent`. This finishes the persistent variables work, apart from the debugger, which shows no variables yet.

**Changes in v0.127:** **inline script IDs are checked** (section 15, Inline scripts, Checking IDs). Unreal's data validation now reports, as errors, two inline scripts of one owner with the same ID (they'd share their persistent variables) and an inline script with text and no ID, each with a **fix** that gives it a new one. It runs when an asset or level is saved, on **Validate Assets**, and in a cook run with `-RunAssetValidation -ValidationErrorsAreFatal`, which then fails. In a Development or Test build, the first time an actor spawns an inline script with persistent variables, its scripts' IDs are checked once and two the same are noted on screen (`Bango.CheckInlineScriptIds` turns it off). The plugin now needs Unreal's **Data Validation** plugin, which it enables. In C++: `Bango::ForEachInlineScript`, `FindInlineScriptAt`, `FindInlineScriptIdProblems` and `GetInlineScriptIdUnit`.

**Changes in v0.126:** **a persistent variable is kept for its own script, and for the component that holds it** (section 4, Persistent variables). An inline script has an ID of its own (`FBangoInlineScriptBase::ScriptId`), which the editor gives it the first time its text is set; its persistent variables are kept under that instead of its owner's class, so two inline scripts on one actor no longer share them. One with no ID yet (written before this, or made in C++) is kept for its text, and in a Development or Test build a note says so, once. **A script held by a component** keeps its persistent variables for that component: when the component is the owner passed to the spawn, or when the host names it with `FBangoInlineScriptBase::SetHolder` and passes the actor (so `self` is the actor). In C++: `FBangoScriptOwner::Holder`, `FBangoInstance::SetPersistentScope`, `UBangoScriptSubsystem::GetInlineScriptScope` and `GetTextScope`. Values kept by v0.125 are under the old names, and aren't found again. **Corrected:** a command's abandoned handler *is* called when the script's world ends, and on Load Bango State and Reset Bango State, since those terminate every script (section 7); the spec said it wasn't. Save data from earlier versions can't be loaded (section 11).

**Changes in v0.125:** **persistent locals and script variables** (section 4, Persistent variables). `persistent int _count ?= 0;` declares a local the script **keeps between runs**: the next time the script runs on the same actor, `_count` has the value it was left with. `persistent scriptVar` does the same for a script variable (one a function can declare too). Each is kept for each script and each actor it runs on (`self`), in the game instance with the persistent globals, so it carries over between levels, is saved and loaded with them, and is cleared by Reset Bango State. Its first value is given with `?=`, only when it has none, and must be a fixed value; `=` on one is a compile error, and so is using a persistent variable's name twice in a file. A script that changes one's type throws away what was kept. `?=` is now allowed on these as well as on globals. In the graph, a persistent local is a **Persistent Local** node ("Persistent Local Int"), and the Script Vars list keeps `persistent` on script variables (it doesn't show it yet). In C++: `FBangoProgram::PersistentLocals`, `FBangoInstance::GetPersistentKey` (what one is kept under), and `FBangoGlobalStore::DeclarePersistentLocal`.

**Changes in v0.124:** **globals are world globals or persistent globals** (section 4, Globals). A global declared `global` now belongs to the world and is gone when the level ends; one declared **`persistent global`** lasts the whole game, as every global did before. Both are saved and loaded together, and a name is one kind or the other in every script. `persistent` is a reserved word. In C++: `FBangoGlobalStore::Declare` takes whether the global is persistent, `IsPersistent` says, and `ResetWorldGlobals` (which the script subsystem calls when its world ends) removes the world globals. The graph editor keeps `persistent` on globals in the Globals list and in Set Global nodes ("Set Persistent Global"); the list doesn't show it yet.

**Changes in v0.123:** **the graph editor shows commands with a block** (section 7; section 1's table): a block command is its command's node with a **Body** output for its block and **Then** for what follows, and the statements in the block are nodes wired from Body. A script that has one is no longer text-only.

**Changes in v0.122:** **a block command can skip its block, and run one of the skipped blocks written in it** (section 7, Commands with a block): `Call.SkipBlock()`, `Call.RunBlock(Number)`, `Call.BlockNumber` and `Call.OuterBlockState`, which is what a prompt and its options need. **A command is told when its script stops for good**: `FBangoCommand::Abandoned` runs for the command a script was waiting on, and for the command of each block left open, when the script fails or is terminated. A spawn block written in a block command's block now starts with the blocks around it not open (it had a copy of their state).

**Changes in v0.121:** **commands with a block**: a command can take a block of statements of its own, `@john Speech(0, 1) { Line(...); }`, and other commands can belong to that block (section 7, Commands with a block). The command runs at the opening brace and its close handler at the closing one; the block has a state its commands share, kept with the script's variables; a command that belongs to the block can end it; and `return`, `break`, `continue` and `goto` can leave it, with the close handler run first. In C++: `FBangoCommandSignature::Block` and `Inside`, `FBangoCommand::Close`, and `FBangoCommandCall::BlockState`, `bClosing`, `bLeftEarly` and `EndBlock`. The graph editor can't show a script with one yet: it's edited as text. The plugin has no such commands of its own.

**Changes in v0.120:** **an inline script is named for its owner's class, not for the object**: `BP_Door (inline script)`, where it was `Door_3 (inline script)`, so every object of a class with the same script shares one compiled program instead of each compiling its own. **An error about an inline script says which object and which of its scripts**: `... (on 'Door_3', its script 'Lock.OnOpened')`, found by looking through the owner's properties only when there's an error to show (`Bango::DescribeInlineScriptOwner`; section 10).

**Changes in v0.119:** **who `self` is isn't worked out again for every spawn**: the script subsystem keeps each owning actor's answer while it can't have changed, which is while its actor registry has had no name added or removed (`UBangoActorRegistry::GetVersion`, new) and the actor is, or isn't, the player's pawn as it was. An answer with a problem (an owner that can't be `self`) isn't kept. Nothing a script can see changes.

**Changes in v0.118:** **a Bango Script asset remembers what it was compiled as**, as an inline script does since v0.116: `UBangoScriptAsset::LastCompiled` (an `FBangoScriptCompiled`), which `FBangoScriptCache::GetProgram` fills in and checks against the asset each time (the same text, the same package, and a cache that hasn't been cleared since), so spawning an asset again unchanged no longer makes its name and looks it up by it. Nothing a script can see changes.

**Changes in v0.117:** **a spawn does less around the script**: an inline script spawned again by the same owner uses the name it already has (`FBangoInlineCompiled::OwnerName`) instead of writing it out again; the script subsystem finds the game's globals once, not twice per spawn; `FBangoModule::Get` no longer asks the module manager each time; and a script that ends is only kept in the list that links scripts to the ones that started them if it had a parent or started a script itself, so a script spawned alone that ends at once no longer costs a pass over every running script. Nothing a script can see changes.

**Changes in v0.116:** **an inline script remembers what it was compiled as**, so spawning it again unchanged compares its text instead of looking the compiled script up by all of it: `FBangoInlineScriptBase::LastCompiled` (an `FBangoInlineCompiled`: the name, the text, the inputs and the program), which `FBangoModule::GetInlineProgram` fills in and checks against the script each time, so a changed text, name or inputs is compiled as before. **An inline script's running copies share one copy of its text** with the script instead of each holding their own (they keep it for saving). `IsEmpty` no longer copies the text to check it. Nothing a script can see changes.

**Changes in v0.115:** **a compiled script keeps which command each name is**, so only its first copy looks its commands up: `FBangoProgram::BoundCommands`, for the command table whose `GetId` it has beside it. A start also no longer copies the script's file name (it's filled in with an error) and makes room for its variables in one go. **The benchmark has three cases that go through the game's script subsystem**, `SpawnInline`, `SpawnInlineLong` and `SpawnAsset`, which only run in a game (section 11).

**Changes in v0.114:** **starting a script does less**: each command it calls is looked up by name once, not once for every place it's called from, and a global it declares that's already there isn't checked again as a name (every start used to compare it with the whole list of reserved words). **The benchmark has two more cases**, `StartOrdinary` (starting a script of an ordinary size, without running it) and `CompileOrdinary` (compiling that script's text), section 11.

**Changes in v0.113:** **reading or writing a whole variable takes a short way** when it isn't part of a fused instruction (a call's argument, a call's result put in a variable): a variable that has a value is read, and one given a value of its own type is written, before anything is set up for the harder cases (indexes, a vector's part, the name for an error). Nothing about the language changes.

**Changes in v0.112:** **small savings on every command call**: the spare call that was made and thrown away for each one is only made for a call inside a call; a call's arguments are moved off the value stack together; and a result that's already the type it should be is moved to the stack, not copied. Nothing about the language or about writing a command changes.

**Changes in v0.111:** **a float that isn't a number compares as false**: `<`, `<=`, `>`, `>=` and `==` are all false for it, against anything, itself included, and only `!=` is true (section 5). Before, `<=` and `>=` were true for it. **Fused instructions take globals too** (v0.106 left them out): a global that has a value is read, and a whole global is written, as a local is, so `counter = counter + 1;` and `if (stage > 3)` are each one step. A global that's nil, or that nobody has made, is read the usual way, with its usual error.

**Changes in v0.110:** **a fused instruction works out two ints or two floats directly**, and puts the answer straight where its run sends it: into the local it's stored in, or to the jump it decides, without going by the value stack. Anything else (other types, an int and a float together, an answer that doesn't fit an int, dividing by zero) is done as before, so every answer and every error is the same. Nothing about the language changes.

**Changes in v0.109:** **a command with type parameters no longer builds text for every call**, and **a command that changes its target no longer allocates**. Working out a call's type parameters (`Push`'s element type, `Max`'s number type) used to write out each argument's name for an error message that was almost never needed, twice per argument, on every call: that's now only done when the call is wrong. And a command that changes its target in place (`_list Push(_x);`) is given the instance's own call, as other commands are since v0.108. The error messages are the same. Nothing about the language or about writing a command changes.

**Changes in v0.108:** **calling a function or a command no longer allocates**. A function's slots (its parameters and locals) use the memory of a call that has returned, and an argument that's already its parameter's type is moved in, not copied. A command is given the instance's own call, used again for each one (`FBangoCommandCall::Reset` empties it and keeps its lists' memory), and only a command that waits has it kept as before. Nothing about the language or about writing a command changes.

**Changes in v0.107:** **a running script finds each global by name once**, and by its place in the store after that: before, every read hashed the global's name, and every write hashed it twice (once more to note the change). `FBangoGlobalStore` keeps its globals in slots (`FindSlot`, `GetSlot`, `GetSlotMutable`), and a slot is good until every global is replaced (a new game, a load), which gives the store a new `GetLayout` number. Save data is the same. Nothing about the language changes.

**Changes in v0.106:** **the VM runs common runs of instructions in one go**: a loop's condition and its jump (`while (_i < _n)`), a step like `_i++` or `_sum = _sum + _i;`, and an operator with a local or a constant beside it (`_a * 3`). The compiler marks the first instruction of each such run (`Bango::FuseInstructions`), and the run's other instructions stay where they are, so nothing else about a program changes: every error is the same and comes from the same place, the instruction limit counts the same, a listing reads the same, and the debugger's trail is the same. Only whole locals and constants are fused, not globals. Nothing about the language changes.

**Changes in v0.105:** **reading and writing a variable no longer copies its name**, and **the VM's value stack keeps its memory** when it empties at the end of a statement. Both were allocations on nearly every instruction, and most of what a simple instruction cost in an Unreal build. Nothing about the language changes.

**Changes in v0.104:** **values are cheaper to handle**: a bool, a number or a vector is now all inline in its `FBangoValue`, and only a string, an entity, a text or an array has contents of its own, made when first needed (before, every value carried an unused string, text and array, built and torn down with it on nearly every VM instruction). Nothing about the language or the C++ interface changes, and save data is the same. **Bango has trace scopes** for Unreal Insights (`Bango_Compile`, `Bango_InstanceResume`, `Bango_Tick` and others; section 11, Benchmark), and the benchmark has two cases that time a value on its own, `ValueInt` and `ValueString`.

**Changes in v0.103:** **the benchmark is in a module of its own**, **BangoScriptsBenchmark**, which nothing else depends on and which is left out of Shipping builds (section 11, Benchmark). Its files are named after the module (`BangoScriptsBenchmark.h`), and its test is `Bango.Benchmark.Cases`. Only `FBangoInstance::GetInstructionsRun` stays in the VM.

**Changes in v0.102:** **a benchmark**: the console command **`Bango.Benchmark`** times a set of small scripts against the same work in C++, and in a Blueprint if the project has one for it, and prints a table (section 11, Benchmark). `FBangoInstance::GetInstructionsRun` counts the instructions a script has run.

**Changes in v0.101:** **the text pane's debugger marks are drawn across the whole line**, not only beside its number: a fainter band of the same colour over the line's text (section 12).

**Changes in v0.100:** **the text pane's debugger marks work for scripts without node metadata** (compact scripts, and inline scripts typed as text): the running copy reports the lines it's at and the lines it just ran, and the gutter marks those (section 12). Before, the marks were only found by a line's `//@` metadata, so a compact script showed none. `FBangoInstance::GetLineTrail` and `UBangoScriptSubsystem::GetScriptLineTrail` give the lines.

**Changes in v0.99:** **the script data pane's variable rows no longer write the type** on their right: the type is the row's icon, and hovering the icon says it (`int[]`); where the icon is a button, *"int[]. Click to change."* (section 12). The public type picker says the same.

**Changes in v0.98:** **no more lines of dashes between functions**: saving writes the `FUNCTIONS` heading above the first function and just a blank line between the others, and a line of dashes found above or between functions is dropped (section 12). **A compact script keeps the `FUNCTIONS` heading** (its only heading), so adding a function to one no longer takes the heading away.

**Changes in v0.97:** **the script editor's left pane always shows the script's own data**, whichever graph is shown: SCRIPT INPUTS, GLOBAL VARS, SCRIPT VARS and LOCAL VARS are the main graph's, and no longer switch to a function's. While a function's graph is shown, a **function panel** floats over the pane, with a red outline: the function's name, and its own **FUNCTION ARGS** and **FUNCTION LOCALS** lists (section 12). Moving the text cursor out of a function's lines (or into them) now shows that graph even on a line that isn't a node, so leaving a function always puts the panel away.

**Changes in v0.96:** in a function's graph, **the script's inputs stay under SCRIPT INPUTS**, read-only, above the function's own parameters; since v0.89 they had been listed greyed under SCRIPT VARS, which looked as if they'd moved whenever a function's graph was shown (after **+ Add** on FUNCTIONS, or with the text cursor in a function). SCRIPT VARS there lists only the script's script variables, greyed (section 12).

**Changes in v0.95:** the script editor's left pane has a **LOCAL VARS** list of its own, below SCRIPT VARS: the locals the shown graph's nodes declare and its loops' variables, which used to be greyed rows at the end of SCRIPT VARS (section 12).

**Changes in v0.94:** **an actor picker for entities written as text**: an `entity` (or `entity[]`) row of SCRIPT VARS and GLOBAL VARS, and an entity field on a graph node (a command's target, an entity argument), has a small button beside its box that lists the actors in the open level with a named Bango ID and writes the picked one's `@name` (section 15, Value widgets). It's a public widget, `SBangoActorNamePicker`. Actors without a named Bango ID can't be written as `@name`, so they aren't listed: a constant's row picks any actor (section 15, Constants).

**Changes in v0.93:** **constants**: any class with inline scripts can give them named values that are set in the details panel, one list per placed object (section 15, Constants). `FBangoConstant` is a name, a type and a value on one row, with the script editor's type picker and value box; **an `entity` constant is an actor picked in the level, and an `entity[]` a list of picked actors**, so actors without a Bango ID can be used. `Bango::SetConstantInputs` gives an object's scripts its constants as their instance inputs, and `Bango::GetConstantValues` gives their values to pass when a script is spawned. This is the trigger plugin's constants system, moved into the base plugin for any owner to use.

**Changes in v0.92:** **a line of dashes typed between functions is a divider, whatever its length** (`// ----------`, ten dashes or more), not a comment: it's dropped when the file is read, and saving writes the one divider between functions (section 12). A hand-typed one of another length used to be kept as the next function's comment, so the file ended up with both.

**Changes in v0.91:** **a `waitUntil`'s timeout can be a condition** instead of a number of seconds: `waitUntil (doorOpen) timeout (alarmRaised) { ... }` ends the wait and runs the block when `alarmRaised` is true while `doorOpen` isn't (section 8). Its value's type says which it is: a number is seconds, a bool is a condition. It's checked like the `waitUntil`'s own condition, so a time and a condition can be mixed: `timeout (Time() - _start > 5 || alarmRaised)`. A timeout whose type isn't known when the script is compiled (an undeclared global on its own) is now a compile error. In the graph, the Wait Until node's Timeout row takes either.

**Changes in v0.90:** **`goto` can jump into a block**: an `if`'s or `else`'s, a `while`'s, a `switch` case's or a timeout's, from outside it or from a sibling block (section 8). The block runs on from the label, then the script carries on as it would have. It still can't jump into a `for` or `forEach` loop, whose start gives the loop's variable its value, or into a spawn block, which a separate copy of the script runs; each has its own compile error. It still can't jump past a local's declaration.

**Changes in v0.89:** **a script's functions see its inputs and script variables**, and can change them: the main graph's `scriptVar`s and its `#inputs` (or the inputs an inline script is given) are visible in every function of the file (section 4). The main graph's locals and loop variables still aren't, and using one in a function is now a compile error that says so. A function can't declare a parameter, script variable, local or loop variable with the name of one of the script's inputs or script variables. A block spawned in a function, and a function called from a spawn block, use the copy's own copies. In the graph editor, a function's **Script Vars** list shows the script's inputs and script variables greyed, and renaming one in the main graph renames its uses in the functions too (section 12). Save data from earlier versions can't be loaded (section 11).

**Changes in v0.88:** the script editor has a **Script Assets** pane, right of the Command Palette's, with a folder tab of its own: every Bango Script asset in the project, by folder. Double-clicking one writes its path at the cursor in the script text, as `Exec` takes it (section 12).

**Changes in v0.87:** **an unset global on one side of `&&` or `||` is unknown, and the other side can settle the answer**: unknown `||` true is true, unknown `&&` false is false, and `!` unknown is unknown (section 5). `doorOpen || leverPulled` used to be Unset (not satisfied) until `doorOpen` had been set at least once, even with `leverPulled` true, because the left side was read first. An answer still unknown at the end is what it was: a script stops with the unset global's error, a condition is Unset, a `waitUntil` waits. Saved scripts from earlier versions don't load (the save format changed).

**Changes in v0.86:** **an inline script's instance inputs are kept on the script as a property**, so they survive Unreal making a Blueprint's component again (section 15). Before, the scripts of a trigger added in a Blueprint lost its constants whenever its placed actor was edited: they weren't offered by autocomplete, and a `forEach` over one failed to compile. A component that sets instance inputs should also set them in `PostApplyToComponent`. `GetInstanceInputs()` now returns the list by value. **`forEach`'s "needs to know the type" error names the variable** and lists the inputs the script is given (section 4).

**Changes in v0.85:** **Bango IDs are registered before any BeginPlay.** A Bango ID component now registers its name when it's initialized for play, which Unreal does for all of a level's actors before it calls any actor's BeginPlay, not in its own BeginPlay. A script started from one actor's BeginPlay used to fail with "doesn't exist" for another actor's `@name` whenever that actor happened to begin play later (section 4). C++ components that keep their own ID (`IBangoEntity`) should call `Bango::RegisterEntity(this)` in `InitializeComponent`, not `BeginPlay`, for the same reason (sections 4 and 10).

**Changes in v0.84:** **a script sets the script editor's Graph switch when it's opened**: on if it has a `#USES_GRAPH_EDITOR` line, off if it doesn't, so a compact script opens as just its text and the command palette (section 12). Switching it by hand afterwards works as before.

**Changes in v0.83:** **`waitUntil` can ask for its condition to stay true**: `waitUntil (condition) heldFor (seconds);` carries on once the condition has been true for that many seconds without a break; if it turns false first, the count starts over (section 8). It can be followed by a timeout. A timeout whose time is up during a hold lets the hold finish, unless its new second value, **IgnoreHold**, is true: `timeout (seconds, true)` runs its block then. Like `timeout`, `heldFor` is only a word of the language right there. In the graph, a Wait Until node has a **Held For** row, and with both a hold and a timeout, an **Ignore Hold** row (section 12). Saved scripts from earlier versions don't load (the save format changed).

**Changes in v0.82:** **`IsNil` is now `isNil`**, and it and `call` are plain keywords: the separate "built-in" kind is gone. `isNil(_x)` reads and works as before (section 3); it's written like the other keywords (`forEach`, `waitUntil`) because it is one: it takes a variable, not a value, and never reads it, which no command can do. In the editor, `isNil` and `call` are coloured as keywords and listed as keywords (K) in autocomplete, and autocomplete puts a keyword's bracket in with it: `if (`, `while (`, `waitUntil (`, `isNil(` (section 12). Scripts that say `IsNil` no longer compile.

**Changes in v0.81:** **`waitUntil` can have a timeout**: `waitUntil (condition) timeout (seconds) { ... }` waits no longer than that many seconds; if the condition still isn't true then, its block runs, then what follows (section 8). `timeout` is only a word of the language there: elsewhere it's an ordinary name. In the graph, the Wait Until node has an optional **Timeout** row and a **Timeout** output above **Then** (section 12). **A `waitUntil` whose condition can't change while the script waits is a compile error**: one that reads no global and calls no command that could answer differently later (`waitUntil (_count > 3);`). Save data from earlier versions can't be loaded.

**Changes in v0.80:** **fixed values outside scripts**: `Bango::ParseFixedValue(TypeName, Text, OutValue, OutError)` reads a value written as text, checked exactly as a script variable's starting value is, in the editor and in packaged games (section 4, Fixed values), and `Bango::GetValueTypeNames()` lists the types a value can have, in menu order. The script editor's **type picker** and **value box** are public widgets (`SBangoTypePicker`, `SBangoValueBox`, in `BangoValueWidgets.h`), for other editor modules to use (section 15, Value widgets); SCRIPT VARS and GLOBAL VARS use the same ones, so their value box now shows a value's error as it's typed.

**Changes in v0.79:** **instance inputs**: one object can give an inline script (or condition) inputs of its own, after its inputs signature's, with `Script.SetInstanceInputs({ { "vector3 _red", "..." }, ... })`: constants that differ from one placed object to the next, shared by its scripts (section 15, Instance inputs). The script reads them like the signature's, and its owner passes their values after the signature's (section 10). They work with or without a signature, aren't saved with the object (its owner sets them again), and the editor follows them as they change. A running copy is saved with them. Save data from earlier versions can't be loaded.

**Changes in v0.78:** **`Push`, `InsertAt`, `Pop` and `RemoveAt` are ordinary commands** too: nothing but `IsNil` and `call` is built into the compiler now (which never read their argument, or find their function when it runs: they're syntax, not commands). For that, **a command can change its target in place** (`.MutableTarget()`: the target must be a variable, a declared global or an array element), a type parameter can be **any type** (`.AnyTypeParam`), and a parameter, target or result can be **an array of a type parameter** (`T.Array()`), which then says what the type parameter is: `array Push(element Value)` (section 7). A command's code can tell whether its result is used (`Call.bResultUsed`). Scripts read and run the same; a few error messages are the general ones now (*"Argument 1 of 'Push' needs an int, but this is a string."*). `Bango::IsBuiltinCommandName` and the graph's Array Command node style are gone. Save data from earlier versions can't be loaded.

**Changes in v0.77:** **command signatures have type parameters**: a type worked out at each call from the arguments, so one command works on several types (section 7, Type parameters). **`Lerp` takes floats, `vector2`s or `vector3`s** (both the same) and gives one back; `LerpVector` is gone. `Length`, `Distance`, `Normalize` and `Dot` take a `vector2` or a `vector3`. **`Count` is an ordinary command** now, not built into the compiler: it's listed, shown and checked like any other (`Floor`, `Max`), and a game's C++ can write commands like it. `number` (`Min`, `Max`, `Abs`, `Clamp`, `Sign`) is a type parameter too: `NumberParam` and `ReturnsNumber` are gone from the C++ API, and such a command can now be latent. **Pure commands**: a command whose answer depends only on its arguments (`.Pure()`: the math and vector commands, `Count`) no longer makes a condition or `waitUntil` polled (sections 7, 8 and 10). `Push`, `InsertAt`, `Pop` and `RemoveAt` are still built in (next). Save data from earlier versions can't be loaded.

**Changes in v0.76:** **a compact script is kept as it was written**: the script editor shows and saves a script without `#USES_GRAPH_EDITOR` with the text as it was opened or applied from the text pane (its indents, spacing and blank lines), not reformatted from the graph, until the graph is changed in a way its saved text would show (section 12, Compact scripts). Moving its nodes doesn't count. Applied text that differs only in its layout is an unsaved change. Inline scripts too: their windows work the same way, and **Make Editable Inline** takes the graph layout off line by line instead of writing the script again compact (section 15).

**Changes in v0.75:** **vectors and strings can be indexed**, to read and write: `_v[0]` is `_v.x` (a float), `_s[1]` is a string of the character there, and `_v[1] = 5;`, `_s[0] = "B";` set them (section 6, Indexing vectors and strings). An index outside the vector or string stops the script with an error (a vector's parts are `[0]` to `[1]` or `[2]`; a string's characters are UTF-16 units); one written as a number is checked by the compiler. **`Count`** takes a vector (2 or 3) or a string (its length) too.

**Changes in v0.74:** the **Spawn Bango Script** node's **Script** pin can be **connected** (a Bango Script variable, say): the node keeps the parameter pins of the script last picked on it, and the connected script must take the same parameters, checked when it spawns (section 10). It used to drop the node without code.

**Changes in v0.73:** **an entity can stand for an actor component**, not only an actor (section 4, Entity IDs: components). C++ hands one to a script like an actor (`Bango::ObjectToEntity`, and a component a `call` returns or takes), so a trigger component can pass itself in as `_trigger`. A component made by its actor's class, Blueprint or level is found by its actor's ID and its name, the same each time; one added while playing gets an Automatic ID, kept on it if it's an **`IBangoEntity`** (so saves keep it). Commands act on the entity itself: `SetPos`, `GetPos`, `GetDir`, `SetDir`, `SetHidden` and `DistanceTo` work on **scene components** (their own place in the world), `GetVelocity` and `SetVelocity` on movement components and physics-simulating ones, `call` on any component; anything else is a runtime error naming it and the command. People see a component as `BP_Door_3 (Trigger)`. `self` is still always the actor.

**Changes in v0.72:** **a global's default is written `?=`**: `global int foundThings ?= 0;` at the top of the file gives the global `0` if it doesn't exist yet **or is `nil`** (it was `=`, and only if it didn't exist; the warning for a default skipped over `nil` is gone, as that can't happen now). **`global bool opened = true;` is a line of code**: anywhere in the code (in a block, in a function), it declares the global for the whole file, like one at the top, and sets it each time it runs, to any value (section 4, Globals). In the graph it's a **Set Global** node ("Set Global Bool" and so on, section 12). A global without a value or with a default still goes at the top; the text pane's Apply moves one there, and no longer splits `global T n = value;` lines. A stray `?=` (on a local, or as a statement) is an error saying what it's for.

**Changes in v0.71:** **any actor can be an entity**, with or without a Bango ID component (section 4, Entity IDs). An actor placed in a level gets a **Level ID** from its path in the level, the same every time the level is played, so saved scripts keep it. An actor spawned while playing gets an **Automatic ID** (a random GUID), kept on a Bango ID component Bango adds to it, so a save system that saves components keeps it too. People never see these IDs: errors, `Format`, `WriteLog` and the debugger show the actor's name. Scripts can't write them. `Bango::ActorToEntity` works for every actor in a game world, and so does `self` (an owner without a Bango ID is fine). An actor given a Bango ID name after it already had one of the other IDs is an error, but both find it, and the name is used from then on. Also fixed: a condition or `waitUntil` reading a global that isn't set yet, but has the same name as an actor's Bango ID (`lever1` and `@lever1`), was an error instead of quietly false. A Bango ID component with no name is no longer an error.

**Changes in v0.70:** **conditions can be watched**: C++ (like a triggers plugin) makes a watch group for a condition, starts a watch for each thing it's checked for (each actor that could activate a trigger), and is told only when one's answer changes: Satisfied (true) or Unsatisfied. Bango checks a watch when it starts, and then only when a global or input it reads changes, or, if it calls a command or uses `call`, also every **Poll Interval** (section 10, Watching conditions). An inline condition is now its own struct, **`FBangoInlineCondition`**, instead of an `FBangoInlineScript` marked `meta = (BangoCondition)` (which is gone): it has the Poll Interval, shown in the details panel only while the condition needs polling, under a line saying when it's checked. A new project setting, **Default Condition Poll Interval** (0.5 s). `FBangoInlineScript` and `FBangoInlineCondition` share `FBangoInlineScriptBase` (section 15). A property that changes from one to the other loses its saved text.

**Changes in v0.69:** **`waitUntil (condition);`** pauses a script until its condition is true, and carries on at once if it already is: `waitUntil (stage == 3 && soldierIsDead);` (section 8). The condition is checked again only when a global it reads changes (in the script's own functions it calls too), at the end of that frame, after the other scripts have run, so globals set one after another are checked together. A condition that calls a command (`IsAlive(@soldier)`) or uses `call` is checked every frame instead. A global that's nil or doesn't exist yet counts as false. It's a **Wait Until** node in the graph. `waitUntil` is a keyword. A condition can't use it. Save data from earlier versions can't be loaded (section 11).

**Changes in v0.68:** autocomplete puts in a command's or function's closing bracket too: one with no arguments goes in as `Name()`. One with arguments goes in as `Name(` with a faint `)` shown at the end of the line until it's typed: **Tab** types it, **`;`** types it and the `;` (for a call inside another, all the faint `)`s), and typing `)` yourself or moving to another line drops it. In script text, the space after `target call ` opens the list of the target's functions before any of a name is typed.

**Changes in v0.67:** **values past a script's last input are left unused**, not an error: a script declares the inputs it wants, in order, and may stop before the end of what its caller passes (or declare none at all). Too few for its required inputs, or a value that doesn't fit its input, is still an error (section 10).

**Changes in v0.66:** **`target call Name(args)`** calls a Blueprint function of an actor: `@light call TurnOn();`, `float _b = @light call GetBrightness();`. The function must be in the category **Bango** (or under it, like `Bango|Lights`), named exactly as written (case-sensitive, so a name with spaces or other characters can't be called), and its parameters and result must be types Bango has. It's found when the script runs, so a missing function, a wrong argument count or type, or a result of the wrong type stops the script with an error naming the actor and its class. `call` is a keyword and needs a target. Packaged games don't check the category (Unreal keeps categories only in the editor). The graph shows a `call` as its own node. In the editor, a `call` on `self` or on an `@name` some actor in the open level has is checked as it's typed, its node shows the function's parameters, and autocomplete offers that actor's Bango functions (section 7, Calling Blueprint functions).

**Changes in v0.65:** **inputs signatures**: a C++ class can give its inline scripts their inputs, so a designer doesn't write an `#inputs` line. The class registers a named list of inputs in its constructor, for its templates (`Bango::RegisterInputsSignature(this, "Activation", { { "entity _trigger", "The trigger itself." }, ... })`), and points a property at it (`ActivatedScript.UseInputsSignature(this, "Activation")`). The script reads `_trigger` and the others as parameters, can't have an `#inputs` line, and its owner passes their values in order. Input names should start with `_` (one that doesn't is reported, but works). The editor knows them: autocomplete (with their descriptions), colouring, errors as you type, the SCRIPT INPUTS list and the Script Start node (section 15, Inputs signatures). `Bango::RegisterCondition` and `FBangoModule::GetInlineProgram` take the `FBangoInlineScript` instead of its text. The keyword list no longer has `inputs` (it stopped being one in v0.64).

**Changes in v0.64:** **the settings lines lose `#set`**: they're **`#inputs (...)`**, **`#LOCTEXT_NAMESPACE "Name"`** and **`#USES_GRAPH_EDITOR`**. `#set` is now an unknown `#` line, with no message of its own, and `inputs` is no longer a keyword, so it can be a name (section 1).

**Changes in v0.63:** **a global declaration can have a default**: `global int foundThings = 0;` gives the global `0` only if it doesn't exist yet (no script or Blueprint has declared it); a global that exists keeps its value, even `nil`. A default is a fixed value only. When a default isn't used because the global exists holding `nil`, a warning says so, once per global (section 4, Globals). Globals are still declared only at the top of the file; the script text pane's **Apply** moves a `global` line typed anywhere else up there, always split: `global bool open = IsOpen(@d);` leaves `open = IsOpen(@d);` where it was (section 12). A local, script variable, parameter or loop variable can't have the name of a global the file declares: that's a compile error (it used to hide the global). The Global Vars list has a value box for each global's default. **Conditions answer True, False, Unset or Error**: `UBangoScriptSubsystem::EvaluateCondition` replaces `EvaluateBoolCondition`, and a condition that reads a global that doesn't exist or is `nil` gives **Unset**, apart from real errors (section 10, Conditions).

**Changes in v0.62:** inline script properties marked `meta = (BangoCondition)` are checked in the editor as conditions, so a single expression like `_count >= 2` is fine there; a single-expression condition opened in its script editor window offers **Write as 'return ...;'** (section 10, Conditions). New commands `GetVelocity(entity) -> vector3` and `entity SetVelocity(vector3)` (section 7). The reference pane's switch has **AUTO** (COMMANDS while typing in the script text, NODES while in the graph), and follows the Graph switch. A **Graph** switch at the script editor toolbar's far right hides the graph, leaving the script text and the command palette. A script asset's editor has no tabs: its Details tab is gone, and a **(LINKED)** label beside Reload shows a linked script. **Save** saves script text that doesn't read, as typed (it used to refuse); the script text pane's **Revert** button is gone. The script editor's **Reload** button is **Revert** for embedded script assets and inline scripts, and asks OK / Cancel before throwing away unsaved changes (it used to ask whether to save them).

**Changes in v0.62 (earlier):** **level start scripts**: a level can have a start script, kept on its World Settings, that runs when the level begins play, before any actor's BeginPlay, so before anything else can start a script. It can't wait (use spawn blocks) and has no `self`; both are runtime errors. The level editor toolbar's new **Bango** dropdown opens, creates, chooses and removes it. Bango ID names are registered before the start script runs, so it can use them. New Blueprint node **Skip Next Bango Level Start Script**, for loading saved games (section 15, Level start scripts).

**Changes in v0.61:** autocomplete, in script text and in node fields, offers only the locals visible where you are, and the text's colouring marks a local used outside its block like an undeclared global. **Locals can be declared anywhere**, with C-style block scope: a declaration like `int _n = Count(_a);` can come after other statements or inside a block, can have any value, gives the local its value each time it runs, and the local exists from there to the end of its block (section 4, Locals). Using it outside that is a compile error, and so is a `goto` that jumps past a local's declaration. What used to be the locals at the top of a graph, with fixed starting values, are now **script variables**, declared with the new keyword **`scriptVar`**: `scriptVar int _count = 0;` (section 4, Script variables). In the graph, a local is a **Local** node ("Local Int", "Local Float Array", ...); script variables are listed in the left pane's **Script Vars** list (was Local Vars) and its section heading is `// ============ SCRIPT VARS =====================`. `int _t = spawn { ... }` declares `_t` there. The script text pane's Apply no longer moves declarations to the top.

**Changes in v0.60:** two new commands, `GetDir(entity)` and `entity SetDir(float)`, for an actor's compass bearing (section 7).

**Changes in v0.59:** the script-reference markers in the level viewports are small filled circles instead of large rings, and an inline script's markers have lines from `self` (section 4).

**Changes in v0.58:** a script's `#set LARGE_SCRIPT_THRESHOLD <n>` line is replaced by the flag **`#set USES_GRAPH_EDITOR`**: with it, the graph editor saves the script with its section headings and node metadata; without it, compact. The editor adds the line when a node is dragged while the script has at least the project's **Large Script Threshold** of nodes (still a project setting, still 3 by default). The LARGE SCRIPT THRESHOLD box in SCRIPT CONFIG is gone. An inline script's **Make Editable Inline** removes the line too (sections 1, 11, 12, 15).

**Changes in v0.57:** the script text pane's **ERROR:** box under the text is gone: why Apply failed is shown in the text, underlined, with its message hanging under the text, like a compile-as-you-type error (section 12, Script editor). While the autocomplete list is open, the error message is hidden.

**Changes in v0.56:** in script text boxes, **Enter** puts in the autocomplete entry too, as Tab does (it already did on graph nodes). Two editor preferences, **Accept With Tab** and **Accept With Enter**, turn each key off (section 11).

**Changes in v0.55:** compatibility handling for old spellings and data is gone: `#define`, `#undef`, `#set params`, `locNamespace(...)` and `double` are no longer errors with their own messages (they're ordinary errors, and `double` is an ordinary name), a Bango ID name no longer reads a plain string saved before it was a Bango ID Name, and the Spawn Bango Script node no longer turns a typed script path into an asset. Save data format versions start again from 1.

**Changes in v0.54:** script text boxes compile as you type, half a second after you stop, and show the first error under the box; two new editor preferences for it (section 11, Editor preferences).

**Changes in v0.53:** while a script is being edited, the level editor's viewports ring the actors it refers to, and list the `@name`s no actor in the level has (section 4).

**Changes in v0.52:** a new keyword, **`self`**: the actor a script **belongs to** (its owner), by its Bango ID (section 4). Every way of spawning a script takes an **Owner**: `UBangoScriptSubsystem::Spawn(..., Owner)` in C++, and an **Owner** pin (Self by default) on the Blueprint spawn nodes (section 10). Scripts started with `Exec`, and spawn blocks, belong to the same owner as the script that started them.

**Changes in v0.51:** the level editor's viewport shows each Bango ID's name over its actor, fading with distance; problem names are red (section 4). Two new settings for the fade (section 11).

**Changes in v0.50:** a **character's** position in `SetPos` and `GetPos` is its **feet** (the bottom of its capsule), not its middle. `SetPos` lifts it onto a slope if the ground rises under it (section 7).

**Changes in v0.49:** a new keyword, **`player`**: an entity for the first local player's pawn, found each time it's used, with no Bango ID needed: `player SetPos(...)`, `entity _p = player;` (section 4). `player` can't be used as a name; `@player` is still an ordinary Bango ID.

**Changes in v0.48:** the settings lines are written **`#set`** (it was `#define`): `#set inputs (...)`, `#set LOCTEXT_NAMESPACE "Name"`. **`#undef LOCTEXT_NAMESPACE` is gone**: Bango gathers its own texts, so nothing needs it. An old `#define` or `#undef` line is an error that says so (section 1). A new setting, **`#set LARGE_SCRIPT_THRESHOLD 5`**, and a project setting, **Large Script Threshold** (3 by default): a script with fewer nodes is saved **compact**, without section headings or node metadata (section 12). An inline script's box can't be typed in while its script has node metadata; **Make Editable Inline** on its right-click menu strips it (section 15).

**Changes in v0.47:** the `Hint` command is gone: showing text to players is up to each game's own commands. **`WriteScreen(string Text, float Seconds?)`** takes its place for testing and debugging: it shows a message on screen (and writes it to the output log), for the given seconds or the **Write Screen Seconds** setting (5 by default). The script subsystem's **OnHint** event and the **Hint Display Seconds** setting are gone too (sections 7 and 11). A localized text is shown with `WriteScreen(ToString(...))`.

**Changes in v0.46:** `#define LOCTEXT_NAMESPACE` may come before or after the `#define inputs` line, and the graph editor saves it first, under the description and above the SCRIPT INPUTS heading (sections 3, 10 and 12). The namespace is edited in the script editor's new **Script Config** panel; Script Start no longer has a Localization row (section 12).

**Changes in v0.45:** the parameters line is now **`#define inputs (...)`** (it was `#define params`); `inputs` is a keyword and `params` no longer is. An old `#define params` line is an error that says so (section 10). The editor's panel and the file's section heading are now **SCRIPT INPUTS** (section 12).

**Changes in v0.44:** **inline scripts**: an `FBangoInlineScript` property on any class or Blueprint holds a script, typed in the details panel, with an **Edit** button that opens the graph editor in a window of its own (section 15). They're spawned with `UBangoScriptSubsystem::Spawn(Script, Args, Owner)` or Blueprint's **Spawn Bango Inline Script**, whose arguments are built with the **Make Bango Args** and **Add Bango Arg** nodes (section 10). Several statements may now share a line that has no node metadata: `Sleep(4); player AddItem("Pistol");` (section 1).

**Changes in v0.43:** scripts can manage other running scripts by id: **`Abort(Script, Children)`** stops one (with no id, this script), and with `Children` true, every script it started with `Exec` or `spawn`, and theirs; **`IsRunning(Script)`** and **`WaitFor(Script)`** (section 7). **`_id = spawn { ... }`** keeps the spawned copy's id (section 8). Blueprint's **Terminate Bango Script** has an **And Children** option. Save data from earlier versions can't be loaded (section 11).

**Changes in v0.42:** **`spawn { ... }`** starts its block as a separate running copy of the script, with copies of the variables as they are at that moment, and carries on straight away (section 8). In the block, `return;` ends just the copy; `break`, `continue` and `goto` can't leave it. In the graph it's a **Spawn** node with a **Run** output and **Then** (section 12). `spawn` is a keyword.

**Changes in v0.41:** a **`switch`** runs the first case whose value equals the switch's value, or `default`: `switch (_x) { case 1: { ... } case 2, 3: { ... } default: { ... } }` (section 8). The value is an `int`, a `string` or an `entity`; case values are fixed values written out, and a value can only be in one case. There's no fallthrough, and `break`/`continue` act on the loop around the switch. In the graph it's a **Switch** node: a box with each case's values beside that case's output, then **Default** and **Then** (section 12). `switch`, `case` and `default` are keywords, and `:` is a new token.

**Changes in v0.40:** a **`sequence`** runs one block after another: `sequence { ... } { ... }`, each block to its end (waits and all) before the next, then what follows (section 8). In the graph it's a **Sequence** node with an output per block, named `Scope 0`, `Scope 1`, `Scope 2`, ..., and **Then**; **Add pin** adds an output and right-clicking one removes it (section 12). `sequence` is a keyword. A `{` block on its own is still an error; the error now suggests a sequence.

**Changes in v0.39:** a block no longer needs a `;` after its `}`: `if`, `while`, `for`, `forEach` and `function` blocks end with `}` (`};` still reads the same). The graph editor writes `}` (section 2).

**Changes in v0.38:** **`Exec(Path, ...)`** starts another script file from a script, with the extra values as its parameters, and gives back its id (section 7). Script handles (`FBangoScriptHandle`) are now 32-bit, like a Bango `int`; save data from earlier versions can't be loaded (section 11).

**Changes in v0.37:** `Log` is renamed **`WriteLog`**, and `Log` is now the **logarithm**. A script that still calls `Log("...")` gets an error that says to use `WriteLog`. **More math commands**: `Ceil`, `Sign`, `Sqrt`, `Pow`, `Log`, `Ln`, `Lerp`, `MapRange`, `InterpTo`, `DeltaTime`, `Tan`, `Asin`, `Acos`, `Atan`, `Atan2` (each also as `...Degrees`), `Pi`, `RandomBool`, `Chance` and `IsNearlyEqual`, and **vector commands**: `Length`, `Distance`, `Normalize`, `Dot`, `Cross` and `LerpVector` (section 7).

**Changes in v0.36:** **disabled nodes**. A node can be turned off without unwiring it: in the text it's written between `/*` and `*/`, and it does nothing when the script runs (execution goes straight on to the next node, and a disabled `if` or loop skips its block). What's between the markers is still code, not a comment, and the markers can be nested (section 1). In the graph, **Disable Node** / **Enable Node** in a node's right-click menu (or Ctrl+/) turns nodes off and on, and a disabled node is drawn faded with a **Disabled** banner (section 12).

**Changes in v0.35:** scripts can be **spawned from text** in C++ with `UBangoScriptSubsystem::SpawnFromSource`, as well as from a file (section 10). Their text is saved with them. Save data from earlier versions can't be loaded (section 11). **Conditions**: `UBangoScriptSubsystem::EvaluateBoolCondition` runs a script, or a single expression, that answers true or false, for other plugins and C++ to use (section 10).

**Changes in v0.34:** **debugging**, first part. While playing in the editor, the script editor's **Debug** dropdown lists the running copies of the script, and the graph outlines where the one being followed is: a pulsing outline on the node it's paused on, a dim one on the calls on the way there, and a red one where a copy stopped with an error. Nodes it has just run flash and fade out. The script text pane's gutter shows the same, line by line (section 12).

**Changes in v0.33:** **`INVTEXT("...")`**, a text that is never translated, like Unreal's `INVTEXT`: it needs no namespace or key, and isn't gathered for translators (section 3). In the graph, a text field's arrow has a **Translated** checkbox that switches between the two (section 12). Words Bango uses that aren't keywords (`LOCTEXT`, `INVTEXT`, `IsNil` and the like) can no longer be used as names (section 4).

**Changes in v0.32:** **hot reload**. While playing in the editor, saving a script switches its running copies to the new version where they are, without starting over: a loop that moves a platform picks up its new math at its next `Sleep`, keeping its variables. A copy that can't switch carries on with the old version, and the output log says why (section 11).

**Changes in v0.31:** **number commands**. A command can take a **number**, an `int` or a `float`, and give back a number whose type follows what it was given, like `+`: an `int` if every number passed in is an `int`, a `float` if any is a `float`. New math commands work this way: `Min`, `Max`, `Abs` and `Clamp`. Also new: `Sin`, `Cos`, `SinDegrees` and `CosDegrees`, and `GameTime()` is renamed `Time()` (section 7).

**Changes in v0.30:** `GetPos` takes its entity as an argument, `GetPos(_who)`, not as a target (section 7).

**Changes in v0.30, continued:** strings use the same placeholders as texts, Unreal's `{0}`, `{1}`, ... with backtick escapes, instead of `%0` and `%%` (section 7).

**Changes in v0.30, continued:** a local's name no longer has to start with `_`, and a global's may (section 4). A name means the graph's local, parameter or loop variable if there is one, and otherwise a global.

**Changes in v0.30, continued:** a script can have a **description**: the `//` lines it starts with, edited in the new **Script Description** box at the top of the script editor's left pane, and not shown in the graph (section 12). When saving, each part of the file gets a section heading: `// ============ SCRIPT INPUTS ===================`, `GLOBAL VARS`, `SCRIPT VARS`, `SCRIPT BODY` and `FUNCTIONS`, and a `// ----------------------------------------------` line goes between functions. Reading skips any comment that starts with `// ====` (section 12). The script editor has a **script text pane** beside the graph, opened with the **Source Editor** tab on the graph area's left edge. It shows the script as it would be saved, and follows the graph; text typed there is applied to the graph with **Apply** (Ctrl+Enter), and a script whose text doesn't read can be fixed there (section 12).

**Changes in v0.29:** `IsDefined(x)` is replaced by **`IsNil(x)`**, which gives the opposite answer: `if (!IsDefined(_x))` is now `if (IsNil(_x))` (section 3). New **`IsNull`** command: `IsNull(_who)` is true if the entity is `nil`, or no actor in the level has its Bango ID because it was never there or has been destroyed (section 7).

**Changes in v0.28:** **declarations go at the top.** Every `global` declaration is in one block at the top of the file, after the `#define` lines, and has no value: `global int foundThings;` only says the script uses that global and what type it is, and it stays `nil` until code or a Blueprint sets it. Every local is declared at the top of its graph (the main graph after the globals, a function at the top of its body), is visible in the whole graph rather than one block, and its value, if it has one, must be a fixed value like a parameter default. `for` and `forEach` still declare their loop variables. A declaration anywhere else is a compile error (sections 4, 8 and 9). In the graph editor, declarations aren't nodes any more: the Declare nodes are gone, and the script editor's **Globals** and **Locals** lists (replacing **Variables**) add, rename, retype and remove them (section 12).

**Changes in v0.27:** the script editor has a toolbar across the top, and on its left three lists: **Functions** (add, rename and delete functions; drag one onto a graph to call it), **Inputs** (add, remove, reorder, rename and retype the shown graph's parameters, and edit the script's parameter defaults, which the Script Start node no longer shows) and **Variables** (the shown graph's locals and globals; click one to jump to its declaration). Dragging a variable or input onto the graph offers the nodes that work on it (Set, Add To, Increment, Push, ...). A function's graph has a **Back to Script Graph** button in its top-left corner (section 12).

**Changes in v0.26:** a script changed on disk by something other than the graph editor is **reloaded automatically**, or, if it has unsaved changes in the editor, a bar offers to reload it (section 12).

**Changes in v0.25:** **Refresh** only looks for scripts again; each script editor has its own **Reload** button (section 12).

**Changes in v0.24:** several scripts can be open at once in the Bango Scripts tab, one **script tab** each (section 12).

**Changes in v0.23:** the Bango Scripts tab is split into the scripts list and a **script editor** for one script (its graphs, toolbar and graph view), which can later be shown in a window of its own (section 12).

**Changes in v0.22:** the graph editor can **copy, cut, paste and duplicate** nodes (section 12).

**Changes in v0.21:** when saving, statements of the same kind (declarations, assignments, calls) are no longer separated by blank lines; flow control still always gets blank lines around it (section 12).

**Changes in v0.20:** **empty values**. A value can be left out right before `)` or `;` (`if ()`, `_x = ;`, `= 5;`, `++;`, `forEach (_e in )`, `label ;`): the line still reads, but doesn't compile until it's filled in (section 5). The graph editor's **add-node menu** (right-click, or drag a wire off a pin) uses this: new nodes start with their fields empty (section 12).

**Changes in v0.19:** metadata is written without spaces, `//@12(4, 7)`, and a reroute line can hold several reroutes in a row: `//@7(4, 9) @8(8, 13)`. When saving, reroutes get no blank lines around them (sections 1 and 12).

**Changes in v0.18:** **reroute nodes**. A line with nothing on it but node metadata, where a statement could go, is a reroute node: a bend in a wire that does nothing when the script runs (sections 1 and 12). Double-clicking a wire in the graph editor adds one, and deleting one keeps its wire joined.

**Graph pin names (v0.17):** If's outputs are **Do**, **Else** and **Then**; While's, For's and For Each's are **Do** and **Then** (section 12).

**Changes in v0.17:** new `vector2` and `vector3` types: two or three floats, the same as Unreal's FVector2D and FVector. A vector is written as an array literal of the right length (`vector3 _p = [1, 2, 3];`), its parts are `.x`, `.y` and `.z`, and vectors work with `+`, `-`, `*` and `/` by a number, unary `-`, `==` and `!=` (sections 3 and 5). `SetPos` now takes one `vector3`, and `GetPos` returns one (section 7). Vector pins on the Spawn Bango Script node, and **Set/Get Bango Global Vector2/Vector3** (sections 10 and 11).

**Changes in v0.16:** the `double` type is renamed `float`. Only the name changed: it's still a 64-bit (double-precision) number, so values, saves and Blueprint pins are the same. Writing `double` is a compile error that says to write `float` (section 3). The Blueprint nodes are now **Set/Get Bango Global Float** (section 11); the graph's declaration nodes are **Declare Float** and so on.

**Changes in v0.15:** the script's settings lines are written like C++ preprocessor lines, with no `;`: the parameters line is `#define params (...)`, and the namespace line is `#define LOCTEXT_NAMESPACE "Name"`, which needs `#undef LOCTEXT_NAMESPACE` as the script's last line (sections 3 and 10). Unreal's own localization gatherer now reads Bango scripts, set up from the Localization Dashboard; the separate gather step is gone (section 11). Text parameters can't have text defaults, since gatherers skip `#define` lines (section 10).

**Changes in v0.14:** localized text. A new `text` type holds text the player reads, written `LOCTEXT("Key", "Hello")` (or `NSLOCTEXT`, `NOTELOCTEXT`, `NSNOTELOCTEXT`), with a `locNamespace("...");` line at the top of the script (section 3). `Hint` now takes text with `{0}` placeholders; new `FormatText`, `ToText` and `ToString` commands (section 7). Text parameters and Text pins on the Spawn Bango Script node (section 10); **Set/Get Bango Global Text** and **OnHint** now passes a Text (section 11). Texts are gathered for translation by a localization gather step (section 11). In the graph, Script Start has a **Loc Namespace** row and text fields have an arrow that shows their Key, Namespace and Notes (section 12).

**Changes in v0.13:** actors are named with an `@`: `@john Speak("Hi");`. Bango IDs no longer create globals; they are a separate set of names, written as entity literals (sections 3 and 4). Entity parameters can now have defaults like `= @john` (section 10). New `ToEntity` command (section 7). In the graph editor, each type has its own declaration node (**Declare Int**, **Declare Global Int**, ...), replacing **Declare** and **Declare Global**, and `Hint`, `Log` and `Format` nodes show a row for every placeholder in their text; Compile warns about placeholders with no value, and they're saved as `nil` (sections 3 and 12). Text fields are typed without quotes or escapes. Command nodes no longer have a Result row: a line that stores a call's result is a **Set** or **Declare** node. Commands that return a value must have it used: `Format("x");` on its own is a compile error, and such commands never get a node of their own (sections 7 and 12). A `%n` in a literal text with no value for it is now a compile error (section 7).

**Changes in v0.12:** the graph editor shows each node's text as typed fields, gives every command and script function its own node, and can now edit, compile and save scripts (section 12). Variadic commands can choose how their extra values are labelled (section 7).

**Changes in v0.11:** functions are saved in depth-first order of first use (section 12). The graph editor's first version, a read-only viewer in the **Bango Scripts** tab, is described in section 12.

**Changes in v0.10:** the `params` line never has node metadata; it is always node 0 at (0,0), and no other node may use ID 0 (section 1). New section 12 describes the graph form that the graph editor reads and writes: pins, disconnected nodes (`//~` lines), comment bubbles and the layout it saves in.

**Changes in v0.9:** `int` is now 32-bit (section 3). The `hint` command is renamed `Hint` (section 7). A wrongly capitalised name gets a "Did you mean" suggestion. The parameter-aware **Spawn Bango Script** Blueprint node is done (section 10), and the old node is renamed **Spawn Bango Script (Dynamic Path)** (section 11).

---

## 1. Lines and nodes

- **One statement line = one graph node.** So is a reroute line (below).
- **A statement must fit on one line**, from its first token to its `;` (or, for `if`, `while`, `for` and `forEach`, and a command with a block, to the `)` that ends the header). A statement that continues onto the next line is a compile error.
- **Several statements can share a line, if it has no node metadata:** `Sleep(4); player AddItem("Pistol"); WriteScreen("You got a pistol!");`, or `if (_a) { WriteScreen(...); } Sleep(1);`. Each is still a node of its own; they just haven't been placed yet. A line with node metadata (`//@`) is one node, so it holds one statement: a second one there is a compile error. The graph editor writes every statement on a line of its own, with its metadata. (This is mostly for inline scripts, section 15, which are often one line.)
- Lines that contain only `{`, `}`, `};` or `else` are structure. In the graph they become wires and pins, not nodes. Structure tokens may share a line with a statement (`if (a) {`, `} else if (b) {`).
- Node metadata goes in a trailing comment that the compiler ignores:

  ```
  WriteLog("Hello");   //@12(4, 7)
  ```
  The format is `//@<NodeID>(<X>, <Y>)`. NodeID is a unique positive integer within the file (0 is reserved, see below). X and Y are integer grid coordinates and may be negative. One grid unit is 16 pixels in the graph editor (the Blueprint editor's snap grid).
- **All whitespace inside the metadata comment is optional and ignored.** These are all equivalent:
  ```
  //@12(4, 7)         <- default style the editor writes
  //@12(4,7)
  //@ 12 ( 4 , 7 )
  ```
- Metadata is optional, and the editor assigns it to lines that don't have it.
- **A reroute node is a line with only metadata on it**, where a statement could go: between two statements, or at the start or end of a block. It's a point the graph editor bends a wire through; it does nothing when the script runs. Indentation before the `//@` doesn't matter:
  ```
  WriteLog("Hello");   //@12(4, 7)
                  //@13(10, 7)

  WriteLog("World");   //@14(16, 7)
  ```
  Here node 13 is a reroute between the two `WriteLog` nodes.
- **Several reroutes in a row can share a line**: after the first entry, each further one starts with `@`, and they follow each other in that order:
  ```
                  //@7(4, 9) @8(8, 13) @9(23, 12)
  ```
  Only a reroute line can have more than one entry; a statement line is one node. Comments directly above a reroute line are its comment bubble, as for other nodes. A reroute can't go anywhere else, such as between an `if (...)` line and its `{`, before the settings lines, or after a function's `function` line and before its `{`.
- **The entry node is always node 0 at (0,0).** In the main graph that is the `#inputs` line (or an implicit entry if there is none), and in a function's graph it is the function's implicit entry. Scripters move the rest of the graph around it.
- These are compile errors:
  - Badly formed metadata
  - Text after the `)`
  - The same NodeID used twice in a file
  - NodeID 0 on any line
  - Metadata on a settings line (`#inputs`, `#TEXT_NAMESPACE`, `#USES_GRAPH_EDITOR`), or on a declaration
  - Metadata on a line with no statement, including a `function` line or a line with only `{`, `}` or `};`
  - A reroute line where a statement couldn't go
- Errors about the `inputs` line, and argument errors for a script with no `inputs` line, show `[node 0]`.
- Ordinary comments: `// ...`. A comment starting with `//@` is always metadata. There are no block comments: `/*` and `*/` mark **disabled nodes** (below), and what's between them must be code.

### Disabled nodes
- A statement between `/*` and `*/` is **disabled**: it's still a node in the graph, wired as before, but it does nothing when the script runs. Execution goes straight on to the statement after it, as if it were a reroute. A disabled `if`, `while`, `for` or `forEach` skips its whole block (and its `else`).
- A disabled simple statement is written on its line, with its metadata after the `*/`:
  ```
  WriteLog("a");                   //@1(0, 0)
  /* WriteLog("b"); */             //@2(4, 0)
  WriteLog("c");                   //@3(8, 0)
  ```
- A disabled block statement has `/*` and `*/` on lines of their own, at its indentation, around the whole statement, from its `if (...)` line to its last `}`:
  ```
  /*
  if (_ready)                 //@4(12, 0)
  {
  	/* WriteLog("not yet"); */     //@5(16, 4)
  	WriteLog("go");                //@6(16, 8)
  }
  */
  ```
- Unlike C++ comments, the markers **nest**: a statement inside a disabled block keeps its own setting (above, `WriteLog("not yet")` stays disabled when the `if` is enabled again). Each `/*` must be closed by a `*/` in the same block. `/*` and `*/` inside strings and `//` comments don't count.
- What's between the markers is **read as code**: it must be statements, each on its own line as usual, and can have `//` comments and reroutes among them. Prose there is an error that says to write notes as `//` comments. Disabled statements are parsed but not compiled: their names, types and commands aren't checked, and they can use names that don't exist.
- Only statements can be disabled. A declaration, a settings line (`#inputs`, `#TEXT_NAMESPACE`, `#USES_GRAPH_EDITOR`) or a `function` can't be: each is an error.
- A disabled `label` isn't in the compiled script, so a `goto` to it (or to a label inside a disabled block) is a compile error that says the label is disabled. A disabled `goto`, `break`, `continue` or `return` does nothing.
- `//~` lines are still only for disconnected nodes (section 12). A disconnected node can be disabled too: `//~ /* WriteLog("x"); */`.
- **Lines starting with `#` are the script's settings**, at the top of the script, each a `#` and the setting's name: `#inputs (...)` (section 10), `#TEXT_NAMESPACE "Name"` (section 3) and `#USES_GRAPH_EDITOR` (a flag with nothing after it, section 12). They come before any statement or function, in any order (the graph editor saves them as namespace, `USES_GRAPH_EDITOR`, then inputs), each once. They start their line, don't end with `;`, aren't graph nodes and can't have metadata. Any other `#` line is a compile error (*"Unknown '#DEBUG'. Lines starting with '#' are the script's settings: ..."*). Future settings will use the same form. `inputs`, `TEXT_NAMESPACE` and `USES_GRAPH_EDITOR` without the `#` are ordinary names.

### Statements that become nodes

| Statement | Node pins |
|---|---|
| `#inputs (...)` | the script's entry node (node 0): exec out; shows the parameter list |
| Assignment / `+=` etc. / `++` / `--` | exec in → exec out |
| Command or function call | exec in → exec out |
| `if (cond)` | exec in → its main output (the icon; named After), Then, Else |
| `while (cond)` | exec in → Then, Do |
| `for (init; cond; step)` | exec in → Then, Do |
| `forEach (_x in arr)` | exec in → Then, Do |
| `sequence { ... } next { ... }` | exec in → Then, Scope 0, Scope 1, Scope 2, ... (one per block) |
| `spawn { ... }` | exec in → Then, Run |
| A command with a block, `Name(...) { ... }` (section 7) | exec in → Then, Body (its block); the node is the command's, with its fields |
| A command with entries, `Name(...) { 01 ID:000001 Cmd(...) -> label if (...) <once>; }` (section 7) | exec in → Then (beside the fields), and under them a row per entry (its slot, ID, command, condition, jump and flags; its command isn't a node of its own); the node is the command's, with its fields |
| `waitUntil (cond);`, optionally with `heldFor (seconds)` and `timeout (seconds) { ... }` | exec in → Then, Timeout (its block) ("Wait Until", showing the condition, the hold's seconds and the timeout's seconds) |
| `switch (value) { case ...: { } default: { } }` | exec in → Then, one output per case (beside a box with its values), Default |
| `break;` / `continue;` | exec in → exec out |
| `return [expr];` | exec in → exec out |
| `done;` | exec in → exec out |
| `label Name;` | exec in → exec out |
| `goto Name;` | exec in → exec out |

The exec out of `break`, `continue`, `return`, `done` and `goto` leads to whatever comes after them in their block. That code only runs if it's reached through a label (see section 12). A `label` straight after one of them starts a labelled section instead (section 12, Labelled sections).

Global and `scriptVar` declarations (section 4) aren't nodes: they're listed in the graph editor's side panel instead (section 12), so they can't have metadata. A local's declaration is a node (a **Local** node), like any other statement. Expressions are typed as text inside the node, not drawn as separate data nodes. The `init` and `step` parts of a `for` header are part of the for node, not separate nodes.

### goto in the graph
A `goto` node **does not draw a wire** to its label. It shows the target label's name on the node. A `label` node is shown as a named entry point.

### Functions in the graph
- A `function` definition line is **not a node** and has no metadata.
- Each function has **its own graph**, picked in the script editor's Functions list (section 12). That graph starts at an implicit entry node, which has no metadata and is always node 0 at (0,0) of that graph. It shows the function's signature.
- Nodes inside a function body have metadata. Their coordinates belong to that function's graph, not the main script graph. NodeIDs are still unique across the whole file.

---

## 2. Blocks and semicolons

- A block that ends a statement (`if`, `while`, `for`, `forEach`, `sequence`, `spawn`, `switch`, a `waitUntil`'s `timeout` and `function`) closes with `}`. A `;` after it is allowed (`};`, as earlier versions required) but not needed; the graph editor writes `}`. The next statement starts on a new line.
- A `}` that is followed by `else` has no semicolon.
- `else if` is allowed. A whole `if / else if / else` chain ends with a single `}`. In the graph, the inner `if` is the node on the outer if's Else pin.
- A `{` block on its own, not belonging to one of the statements above, is a compile error. (To group statements, use a `sequence`, section 8.)

```
if (globalBoolVariable)
{
	WriteLog("true");
}
else if (otherBool)
{
	WriteLog("other");
}
else
{
	WriteLog("false");
}
```

---

## 3. Types and nil

| Type | Notes |
|---|---|
| `bool` | `true` / `false` |
| `int` | **32-bit signed**: -2147483648 to 2147483647. The same as a Blueprint Integer. |
| `float` | A 64-bit (double-precision) number, the same as a Blueprint Float. There's no 32-bit float type. |
| `string` | `"..."` with escapes `\" \\ \n \t` |
| `entity` | Names an actor that has a Bango ID component. Written `@john`. Stored as the name (an `FName`, the same whatever its case) and looked up each time it's used. |
| `text` | Localized text the player reads, the same as an Unreal `FText`. Written `TEXT("Key", "Hello")` (see Localized text below). |
| `vector2` | Two floats, `x` and `y`. The same as an Unreal `FVector2D`. |
| `vector3` | Three floats, `x`, `y` and `z`. The same as an Unreal `FVector`, so it holds positions, directions and sizes. |
| `T[]` | Array of any type, including other arrays (`int[][]`), up to **8 levels** deep (see section 6). |

Use `float` for numbers that may not fit in an int.

### Vectors
A vector is written as an array literal with exactly the right number of numbers, wherever a vector is expected (a declaration, an assignment, a typed argument, a return value, a parameter default, an element of a `vector3[]`):
```
vector3 _pos = [100, 50, 75];
vector2 _uv = [0.5, 1];
vector3 _up;
vector3[] _path;

_up = [0, 0, _height];              // parts can be any number expression
_who SetPos([0, 0, 100]);
_path = [[0, 0, 0], _pos];
```
- `_v = [1, 2];` and `_v = [1, 2, 3, 4];` for a `vector3 _v` are compile errors: *"A vector3 needs exactly 3 numbers, like [1, 2, 3], but this has 2."*
- Each part must be a number (an int is turned into a float). A `nil` part is a compile error.
- Only a literal becomes a vector. A `float[]` variable can't be assigned to a vector, even one with 3 elements.
- An array literal next to a vector in an operator is a vector of the same kind: `_pos + [0, 0, 100]`, `_v -= [1, 0, 0];`.
- A vector variable declared without a value is `nil`, like any other type.

**Parts.** `_v.x`, `_v.y` and `_v.z` read and write the parts, which are floats. They work after array elements and call results too: `_path[2].y`, `GetPos(_who).z`.
```
_pos.z = 0;
_pos.x += 10;
_height = GetPos(_who).z;
```
- A `vector2` has only `x` and `y`. Parts are lowercase; `.X` and any other name after a `.` is a compile error.
- Setting a part of a `nil` vector stops the script; give the vector a whole value first. A part can't be set to `nil`.
- A part is never `nil` on its own, so `isNil(_v.x)` is a compile error; use `isNil(_v)`.
- `++` and `--` don't work on parts, since they are floats.
- `_v[0]`, `_v[1]` and `_v[2]` are the same parts by index (Indexing vectors and strings, section 6).
- Vectors are values, like arrays: `_b = _a;` copies the vector.
- `Format` and `WriteLog` show a vector as `(1.0, 2.0, 3.0)`.

### Literals
- Integers: `0`, `42`. A value larger than 2147483647 is a compile error; the message suggests writing it as a float (`2147483648.0`). Negative numbers are written with unary minus (`-5`). Because the minus is applied to `2147483648`, which is too large, the smallest int can't be written as a literal; use `-2147483647 - 1`.
- Doubles: `2.5`, `1.0`, `1e3`, `2.5e-3`. There must be a digit on both sides of the `.` (`0.5`, not `.5`; `1.0`, not `1.`).
- A number followed directly by a letter (`12abc`) is a compile error.
- Strings must end on the line they start. Any other escape than `\" \\ \n \t` is a compile error.
- Entities: `@` followed directly by a Bango ID name, like `@john` or `@door17` (section 4), or the keywords **`player`** (the player's pawn) and **`self`** (the script's owner), both in section 4. No space is allowed after the `@`. An entity literal is a fixed value with the type `entity`, so it can be a parameter default and the compiler knows its type.
- Entity literals are never checked when the script compiles, since which actors exist depends on the level. Using one whose actor isn't in the level stops the script (see Conversions below).
- Texts: `TEXT("Key", "Source")` and `TEXT_NS("Namespace", "Key", "Source")`, each with notes for translators as an optional last string, and `TEXT_INV("Source")` for a text that isn't translated. Every part must be a string literal.

### Localized text
`string` is for names, ids and debug output; `text` is for anything the player reads, so it can be translated. The two are separate types: a string can't be passed where a text is expected, or the other way round, without `ToText` / `ToString` (section 7).

A text is written with one of three macros. Each translated text has a **namespace**, a **key** and its **source** (the native-language text), and optionally **notes** for translators:

| Macro | Means |
|---|---|
| `TEXT("Key", "Source")` | A text in the script's namespace (`#TEXT_NAMESPACE`). |
| `TEXT("Key", "Source", "Notes")` | The same, with notes for translators. |
| `TEXT_NS("Namespace", "Key", "Source")` | A text in a namespace of its own. |
| `TEXT_NS("Namespace", "Key", "Source", "Notes")` | The same, with notes for translators. |
| `TEXT_INV("Source")` | A text that's never translated. |

The notes are always the last string, and how many strings there are says whether there are any: `TEXT` takes 2 or 3, `TEXT_NS` 3 or 4, `TEXT_INV` 1. A text with its own namespace is the only kind written `TEXT_NS`, so it stands out in a script. (These are Bango's names. Unreal's C++ macros, `LOCTEXT` and the rest, were the names before v0.133; using one now is an error that says what it's called now, like *"'NSLOCTEXT' is now TEXT_NS: TEXT_NS("Namespace", "Key", "Text")"*, and so is `#LOCTEXT_NAMESPACE`.)

```
#TEXT_NAMESPACE "Quest.Intro"
#inputs (text _line = nil)

if (isNil(_line))
{
	_line = TEXT("GuardHello", "Halt! Who goes there?");
}
WriteScreen(ToString(_line));
WriteScreen(ToString(TEXT("GuardBye", "Move along.", "Said by the gate guard, annoyed")));
WriteScreen(ToString(TEXT_NS("Shared.UI", "Continue", "Continue")));
```

- **`#TEXT_NAMESPACE "..."`** gives the namespace for every `TEXT` in the script (section 11, Translation). It must come at the top of the script, before or after the `#inputs` line (the graph editor saves it before), before any other statement or function, and only once. The namespace is a string and can't be empty. `TEXT_NS` gives its own namespace instead.
- A `TEXT` in a script with no `#TEXT_NAMESPACE` is a compile error that says to add one.
- Keys and namespaces can't be empty. **The same key can't be used for two different texts** in one namespace: *"The key 'GuardHello' is already used in namespace 'Quest.Intro' for a different text, on line 2."* Writing the same text with the same key twice is fine.
- Keys made in the graph editor are random: 32 hex digits, like Unreal's own (`9F3A...`). They can be changed to something readable, in the graph or the text.
- **`TEXT_INV("Source")`** is a text that is **never translated**: it's shown as it is in every language, like Unreal's `INVTEXT`. It has no namespace, key or notes, so it needs no `#TEXT_NAMESPACE`, and Unreal's gatherer doesn't pick it up. Use it for text the player sees that isn't words to translate, like a name, a number pattern (`TEXT_INV("{0} / {1}")`) or a debug message. It works anywhere a text does, with the same `{0}` placeholders. `TEXT_INV("x")` is the same as `ToText("x")`, but written as a literal, so its placeholders are checked when compiling.
- Texts can't be joined with `+`; use `FormatText` (section 7). Texts can only be compared with `==` and `!=`, which compare what they show in the current language.
- Text parameters can't have a text default (section 10); default them to `nil` and set the text in the script, as above.
- `Format("{0}", _text)` shows the text in the current language.

### nil
- `nil` is the **undefined value**. It is not a separate type: any variable, global or array element of any type can hold `nil`.
- A variable declared without a value holds `nil`.
- A global that has never been created anywhere behaves as `nil`.
- Array gaps created by resizing hold `nil` (see section 6).
- **Reading `nil` stops the script with an error.** This applies to variables, globals and array elements alike. One exception: an unset global on one side of `&&` or `||` is unknown, and only stops the script if the other side doesn't settle the answer (section 5).
- `nil` can be **assigned, passed or returned** wherever its type is known: assigning to a variable, passing it as a typed argument, returning it from a typed function, or putting it in a typed array.
  ```
  _name = nil;
  _arr[2] = nil;
  ```
- `nil` with no known type is a compile error, like `[nil]` passed where any array would do. The exception is an extra value of a variadic command: `WriteLog("{0}", nil)` is allowed, and shows `nil`.
- The only way to test for `nil` is `isNil(...)`. `x == nil` is a compile error, because comparing reads `x`.

### isNil
- `isNil(x)` is true if `x` is `nil`. It's a **keyword**, not a command (which is why it starts with a small letter, like `forEach` and `waitUntil`): given a variable, it takes the variable itself, not its value, and never reads it, so it never stops the script. A command only ever gets values, so no command could do this.
- Accepts a variable name, a global name or an array element, which it never reads; or **a call that gives a value** (a command, a function, a Blueprint call), or an element of what it gives, which it works out and then checks. Anything else (a calculation, a comparison, a value written out) is never nil, so it's a compile error: *"isNil can't check this: a calculation, a comparison or a value written out is never nil..."*. So is a call that gives nothing.
  ```
  isNil(_name)
  isNil(playerHasGun)     // true if the global was never created
  isNil(_arr[5])          // true if index 5 is nil or past the end
  isNil(_grid[3][2])      // true if any level is nil or past the end
  isNil(@john GetFocus()) // true if the command gave nil
  isNil(GetList()[2])     // true if it gave nil, or its index 2 is nil or past the end
  ```
- **A call is run as it would be anywhere else**, so it does whatever it does, and its arguments are read as usual: `isNil(Twice(_n))` stops the script if `_n` is `nil`, as `Twice(_n)` would. Only what it gives is checked. An element of what it gives works like an element of a variable: past the end, or of a nil array, is `nil`.
- The index expressions inside `isNil(...)` are still evaluated normally, so `isNil(_a[_i])` stops the script if `_i` is `nil`. A define (section 4, Defines) is checked like a call's value.
- `isNil` is about values, not actors: an entity that names an actor that's gone isn't `nil`. `IsNull` checks both (section 7).
- It has no node of its own in the graph (it gives a value, like `Format`), so it's written in a field, such as an If's condition.

### Conversions
- Strongly typed. The only automatic conversion is **int → float**. It also applies to arrays at the same depth (`int[][]` → `float[][]`), to array literals (`float[] _d = [1, 2.5];`), and to script arguments and parameter defaults. Everything else needs an explicit conversion command, such as `Floor`, `Round` or `Format` (section 7).
- **Entities are checked before a command runs.** If a command's target or entity-typed argument names an actor that isn't there (no Bango ID component with that name in the level; or, for an actor without one, it's been destroyed, or its level isn't loaded), the script stops with an error naming it. The command's code never runs. Storing, comparing and formatting an entity never checks it.
- A name that comes from data (a string) becomes an entity with `ToEntity(name)` (section 7). `Format("{0}", @john)` gives the name back as a string.
- A string becomes a text with `ToText(string)`; it isn't translated (it's shown as it is in every language), so use it for names and numbers, not for sentences. `ToString(text)` gives the text in the current language.

---

## 4. Variables

### Names
- **Names are case-sensitive**: `john` and `John` are different names. This covers variables, globals, functions, labels, commands, keywords and type names. Bango ID names (entity names) are the exception: `@john` and `@John` are the same actor (section 4, Bango ID names).
- Calling a command or function with the wrong capitalisation is a compile error that suggests the right name: *"Unknown command or function 'writeScreen'. Did you mean 'WriteScreen'? Names are case-sensitive."*
- A name is letters, digits and `_`, and doesn't start with a digit.
- A **define**'s name (section 4, Defines) can't be used for anything a script declares: it always means the define.
- Keywords and type names can't be used as names: `if else while for forEach in sequence next entry spawn waitUntil switch case default break continue return done label goto function global scriptVar persistent call isNil player self true false nil bool int float string entity text vector2 vector3 void TEXT TEXT_NS TEXT_INV`, and the old text macros' names (`LOCTEXT`, `NSLOCTEXT`, `NOTELOCTEXT`, `NSNOTELOCTEXT`, `INVTEXT`), which say what they're called now. This doesn't apply to Bango ID names, since the `@` sets them apart.

### Locals and script variables
A graph (the main script, or a function) has two kinds of variables of its own, besides its parameters and loop variables. Both only exist inside the running script instance.
- Any name will do; a leading `_` is allowed but not needed (`count` and `_count` are both fine). The same goes for function parameters, script parameters and loop variables.
- **Name lookup:** a name that's one of the project's defines (section 4, Defines) means the define. Otherwise a name means the local, script variable, parameter or loop variable of that name that's visible there, if there is one, and otherwise a global. A local, script variable, parameter or loop variable **can't have the name of a global the file declares**: that's a compile error, *"'gold' is a global this file declares, so it can't also be a local, a parameter or a loop's variable here. Rename one of them."* It can have the name of a global the file doesn't declare, and then that name means the local in its graph. A misspelled name that's only read compiles as a read of a global, which stops the script when it runs if there's no such global (section 4, Undeclared globals); a misspelled name that's written is a compile error, since only declared globals can be written.
- Writing to a name that isn't declared (as a local, script variable, parameter, loop variable or global) is a **compile error**. Reading one is a read of an undeclared global (see Name lookup above).
- **Functions see the script's inputs and script variables**: the main graph's `scriptVar`s and its script parameters (section 10) are visible in every function of the file, to read and to change, and a change is seen by the main graph and the other functions. They exist for as long as the script runs, so they're there whenever a function is called. This is how a script's functions share its state without passing it around:
  ```
  #inputs (int _perGuard = 10)
  scriptVar int _score = 0;

  AddGuard();
  AddGuard();
  WriteScreen(Format("Score: {0}", _score));   // Score: 20

  function void AddGuard()
  {
  	_score += _perGuard;
  }
  ```
- **Functions don't see the main graph's locals or loop variables**, which only exist inside their blocks. Using one in a function is a compile error: *"'_n' is a local declared on line 4 of the script's main graph, which function 'F' doesn't see: functions see the script's inputs and script variables, not its locals. Make it a script variable ('scriptVar' at the top of the script), or pass it to the function as a parameter. ..."*
- **A function can't declare anything with the name of one of the script's inputs or script variables** (a parameter, a script variable, a local, a loop variable or a spawn's id): *"'_score' is one of this script's script variables, which its functions see too, so function 'F' can't declare its own '_score'. Rename one of them, or use the script's here."* Two functions can each have a local of the same name.
- The main graph can't see a function's variables, and one function can't see another's.

#### Locals
- **Declared anywhere a statement can go**, with a type: `int _n = Count(_a);`, `string _name;`. The value can be any expression of the local's type (int → float is allowed), and it's given **each time the declaration runs**: a local declared inside a loop starts again each time round. A local without a value holds `nil`.
- **C-style block scope:** a local exists from its declaration to the end of the block it's declared in (and in the blocks inside that). Using it before its declaration, or after its block, is a compile error: *"'_n' is a local declared on line 4, and isn't visible here: a local exists from its declaration to the end of its block."* This is so even if another script declares a global of that name. Using a disabled declaration's local is an error too.
- Two locals visible in the same place can't share a name, and a local can't have the name of a script variable, a parameter or a loop variable that's visible where it's declared. Locals in separate blocks (two branches of an `if`, two loops one after the other) can share a name, with different types.
- **`goto` can't jump past a local's declaration** into the rest of its block, since the local would have no value there: *"'goto Done' jumps past the declaration of local '_n' (line 3), so it would have no value at label 'Done'."* Jumping back above a declaration (it runs again) and jumping out of the local's block are fine.
- `for` and `forEach` loop variables are like locals declared by their loop's header: they only exist inside the loop (section 8).
- `int _t = spawn { ... }` declares `_t` as well (section 8, spawn).

```
WriteScreen("Counting the guards.");
int _count = Count(_guards);       // worked out here
if (_count > 3)
{
	string _line = Format("{0} guards!", _count);
	WriteScreen(_line);
}
// _line isn't visible here; _count is
```

#### Script variables
- Declared with **`scriptVar`**, **at the top of their graph**: the main graph's after the settings lines and the global declarations, and a function's at the top of its body, before its first statement (a local's declaration is a statement, so they come before any of those too). A `scriptVar` line anywhere else is a compile error that says to move it to the top, or drop `scriptVar` to make it a local.
- **A script variable is visible in its whole graph**, and holds its value until something changes it. The main graph's are visible in the file's functions too (see above); a function's are its own.
- **Its value must be a fixed value**, like a parameter default (section 10): a number (including negatives like `-2.5`), a string, `true`, `false`, `nil`, a Bango ID (`@john`), a text (`TEXT(...)` and the like, section 3), or an array of those (`[1, -2]`, `[[0, 0, 1]]`, a vector literal like `[0, 0, 100]`). It must fit the type (int → float is allowed). Anything else is a compile error that suggests a local instead. A script variable without a value holds `nil`.
- The values are given when the graph starts running: when the instance starts for the main graph (so before any function can be called), and on each call for a function.
- They're for values a level designer sets up front and tunes, without nodes: the graph editor lists them in its **Script Vars** list (section 12), not as nodes. Scripts typed as text rarely need them; a local does the same job.
- Two script variables of one graph can't share a name, or share one with a parameter of that graph.
- `persistent scriptVar` keeps one between runs of the script (Persistent variables, below).

```
#inputs (int _rounds = 3)

global int foundThings;

scriptVar int _count = 0;
scriptVar string _name;          // nil

_count = _count + 1;
_count += 2;
_count++;
```

#### Persistent variables
A **persistent** local or script variable keeps its value between runs of the script, like a `static` local in C: `persistent int _count ?= 0;` (a local) or `persistent scriptVar int _count ?= 0;` (a script variable). The next time the script runs, it has the value the last run left it with.
```
persistent int _visits ?= 0;
_visits++;
if (_visits == 1)
{
	self Speak("Welcome!");
}
else
{
	self Speak(Format("Back again? That's {0} times.", _visits));
}
```
- **It's kept for each script and each actor it runs on** (its owner, `self`). Two shopkeepers running the same script each have their own `_visits`; two different scripts on one actor each have their own, even with the same name. A script with no owner (one started without one) has one value, shared by all its runs.
  - **Which script:** a script asset by its path; an **inline script by its own ID** (section 15, Inline scripts), so two inline scripts on one actor are two scripts, and every object of a Blueprint class shares its class's script and is told apart by being another owner. An inline script with no ID yet, or a script spawned from text (`SpawnFromSource`), is told apart by its text: editing the text starts its persistent variables again. In a Development or Test build, an inline script with persistent variables and no ID shows a note saying so, once: editing it once in the editor and saving gives it one, as does data validation's fix (section 15, Checking IDs).
  - **Which component:** a script kept on a component has its persistent variables kept for that component, not for the whole actor, so two components on one actor with the same script each have their own. That's when the component is the owner the script is spawned with, or when its host names the component (`SetHolder`, section 15) and spawns it with the actor as the owner, so that `self` is the actor. A script it spawns, and its spawn blocks, are kept for the same component.
  - A component added while playing is told apart by its Automatic ID (section 4, Entity IDs), which isn't kept on it in a save unless the component keeps its own: after loading, such a component's script starts its persistent variables again.
- **It lasts the whole game**, like a persistent global: it's kept in the game instance with the globals, carries over from level to level, is saved and loaded with them, and is cleared by **Reset Bango State**. Loading a save replaces them all, as it does the globals.
- **Every copy of the script on that actor shares it**, as running scripts share a global: one running while another changes it sees the change, and a `waitUntil` that reads it wakes when another copy changes it. A `spawn` block's copy shares it too.
- **Its first value is given with `?=`**, and only when it has none, as a global's default is: the first time the script runs on that actor (or whenever it's `nil`). It must be a fixed value (above). It's given when the script starts, before any of its code runs, wherever the declaration is.
  - Without `?=` it starts as `nil`.
  - `=` on one is a compile error: *"A persistent variable keeps its value between runs of the script, so '=' would set it again every time. Give it its first value with '?=', which only does that when it has none: 'persistent int _count ?= ...;'."* To set it each run, set it on a line of its own.
  - A value that isn't a fixed value is a compile error that says to set it when it's `nil` instead: `if (isNil(_x)) { _x = ...; }`.
- **It's visible like any local or script variable**: a persistent local from its declaration to the end of its block, a persistent script variable in its whole graph (the main graph's in the functions too). A `goto` can jump past a persistent local's declaration, since it exists from the start.
- **Its name is used once in a file**, functions included, since that's what it's kept under: *"'_count' is already a persistent variable of this script (line 1): a persistent variable's name is used once in a file, functions included, since that's what it's kept under. Use a different name."* It can't be a global's name either.
- **Changing its type** in the script throws away what was kept: the next run starts it again, as `nil` or its `?=` value.
- A `for` header can't declare one: *"A for loop's variable can't be persistent: it starts again each time the loop does..."* A condition (section 10, Conditions) can't have any.
- `persistent` before anything other than `global`, `scriptVar` or a type is a compile error.
- **In the graph**, a persistent local is a **Persistent Local** node ("Persistent Local Int"), with a Name row and a Value row (its `?=` value). A persistent script variable is in the **Script Vars** list like any other, with its **Persistent** box checked (section 12), and is written back with `persistent` and `?=`. The node menu has a **Persistent Local** node for each type, and a **Set Persistent Global** node for each type.
- **In C++**, the program lists them (`FBangoProgram::PersistentLocals`, each `FBangoPersistentLocal`: its name, type, line and first value). Each is kept in the globals store (`FBangoGlobalStore`) as a persistent entry, under a name no script can write: `FBangoInstance::GetPersistentKey(Program, Local)` gives it (`%persistent ` + the script + `|` + the owner + `|` + the variable's name). The script is the instance's **persistent scope** (`SetPersistentScope`, set before `Start`, like the owner, and saved): `inline ` and the ID for an inline script (`UBangoScriptSubsystem::GetInlineScriptScope`), `text ` and a hash of the text without one (`GetTextScope`), or empty for the program's file name (an asset's path). The owner is `FBangoScriptOwner::Holder`, the holding component's entity ID (`door_1|Trigger`), or else the owner's Bango ID. The script subsystem sets both when it spawns a script, and only works out which component holds it for a script with persistent variables (or one spawned with a component as its owner). `FBangoGlobalStore::DeclarePersistentLocal(Key, Type)` makes one, or clears it on a type change. Errors and the debugger show the variable's own name.

### Fixed values
A **fixed value** is one written out, with nothing to work out: a number (`5`, `-2.5`), a string, `true`, `false`, `nil`, a Bango ID (`@john`, or `player`), a text (`TEXT_INV("...")`, `TEXT_NS(...)`, and in a script `TEXT(...)`), or an array of those (`[1, -2]`, and `[0, 0, 100]` for a vector). Script variables' starting values, globals' defaults and inputs' defaults are fixed values.

C++ can read one from text, outside any script, for values a designer types into a property (an object's constants, passed to its scripts as instance inputs, section 15):
```cpp
FBangoValue Value;
FString Error;
if (!Bango::ParseFixedValue(TEXT("vector3"), TEXT("[0, 0, 100]"), Value, Error)) { /* Error says why, for the user */ }
```
- It's checked **exactly as a script variable's starting value is**: the same reading, the same type rules (an `int` for a `float` is fine, `[1, 2]` isn't a `vector3`), by the same code. So a value is right in an editor box if and only if it's right when it's read while playing.
- The type is a type's name: `bool`, `int`, `float`, `string`, `entity`, `text`, `vector2`, `vector3`, or an array of one (`entity[]`, and deeper). `Bango::GetValueTypeNames()` gives those, each then an array of each, in the order the script editor's type menu shows them.
- **Empty text is `nil`** (of that type), as is `nil` written out.
- **A Bango ID isn't looked up**: `@john` is a value whether or not an actor has that ID, as in a script. Which actors exist depends on the level, and is found out when the value is used.
- **`self` can't be written** here: it means the actor a script belongs to, and a value on its own has none.
- **A text** is written `TEXT_INV("...")` (never translated) or `TEXT_NS("Namespace", "Key", "...")`. A plain `TEXT` takes its namespace from a script's `#TEXT_NAMESPACE`, which there isn't one of here. Texts written this way **aren't gathered for translation** yet, wherever they're kept (as an inline script's aren't, section 15): until that's built, a `TEXT_NS` here is only translated if its namespace and key are gathered some other way.
- It needs no editor: it works in packaged games.
- **A define is a fixed value** (next): `[SELECT_RANDOM, 1]` is one.

### Defines
A **define** is a named value that every script in the project can use, and none can change: a dialogue plugin's `int runMode` takes `3` for "pick a line at random", and with a define `SELECT_RANDOM = 3` scripts write `runMode = SELECT_RANDOM;`. They're the project's, kept in **Project Settings > Plugins > Bango > Defines** (`DefaultGame.ini`), one row each: a name, a type, a value, and optionally a category and a description (shown in autocomplete and the lists).

```
int _mode = SELECT_RANDOM;
if (_mode == SELECT_RANDOM) { ... }
switch (_mode)
{
	case SELECT_RANDOM:
	{
		...
	}
}
global int defaultMode ?= SELECT_RANDOM;
_level = BOSS_LEVELS[1];              // an int[] define, indexed
```

- **Names are SHOUTING_SNAKE_CASE**: capital letters, digits and `_`, starting with a letter, words joined by one `_` (`SELECT_RANDOM`, `MAX_PARTY_2`), and not a word Bango uses (`TEXT`, `TEXT_NS`, `TEXT_INV`). Nothing else can be: a script's own names, which never are all capitals in Bango's style, can't be mistaken for one.
- **Compiled in place**: a use is compiled to the define's value, as if the value had been written there. So a define **works wherever a fixed value does**: a `case` value, a global's default, a script variable's start, an element of an array literal, and in `Bango::ParseFixedValue` (an object's constants). Its type is the define's: `SELECT_RANDOM` is an `int` wherever it's used.
- **It can't be changed**: `SELECT_RANDOM = 4;`, `SELECT_RANDOM++;` and `BOSS_LEVELS[0] = 1;` are compile errors (*"'SELECT_RANDOM' is a define (in Project Settings > Plugins > Bango > Defines): it can't be changed."*; for a plugin's, *"(registered by BangoYap)"*). Nor can anything a script declares have a define's name: a local, script variable, persistent local, parameter, loop variable, global or function (*"'SELECT_RANDOM' is a define (int SELECT_RANDOM = 3, in Project Settings > Plugins > Bango > Defines), so nothing in a script can be named that."*).
- **The value** is written as a script variable's starting value is, and checked the same way (section 4, Fixed values): `3`, `"north"`, `@narrator`, `[5, 10]`, `nil`. It can use the defines above it (`[5, 10, SELECT_RANDOM]`), not those below. **A text is `TEXT_INV("...")`**: a define isn't gathered for translation, so `TEXT` and `TEXT_NS` are refused; put a text to be translated in the script.
- **A row that can't be a define** (a name that isn't SHOUTING_SNAKE_CASE or is used twice, a value that doesn't fit its type) is left out, and the output log says why; in Project Settings, a warning beside the row does. Scripts that use it then say it's unknown.
- **Changing the defines** recompiles the scripts that use one the next time they're spawned or checked (each program keeps the defines' fingerprint it was compiled with, `FBangoProgram::DefinesFingerprint`; one that uses none has 0 and isn't affected). Copies already running keep the version they have, as they would after an edit; with Reload Running Scripts on (section 11), a script asset's running copies switch to the new version. A registered condition (section 10) keeps the version it was registered with.
- **In the editors**: the text editor colours a define as one (teal, bold), offers it in autocomplete with its type, and its tooltip shows `define int SELECT_RANDOM = 3` and its description; node fields offer it too. The graph editor's side panel has a **DEFINES** list (shown, not edited; **Edit** opens the Project Settings page). An open script is coloured and checked again when the defines change.
- **Blueprint**: **Get Bango Define** Bool / Int / Float / String / Text (by name; `Is Defined` false if there's none of that type, and an `int` reads as a float) and **Is Bango Define** (section 11, Blueprint API).
- **C++** (`BangoDefines.h`): `Bango::FindDefine(Name)` (an `FBangoDefineEntry`: `Name`, `Value`, `ValueText`, `TypeName`, `Category`, `Description`, or null), `Bango::GetDefines()`, `Bango::GetDefinesFingerprint()`, `Bango::IsDefineName(Name, &Why)`, and `Bango::SetProjectDefines(Rows, &Errors)`, which replaces the project's rows (the settings are given to it when the module starts and whenever they change, `Bango::ApplyDefineSettings`). `FBangoDefineEntry::Source` is empty for the project's, or the plugin that gave it (next); `Bango::DescribeDefineSource` says which for a message. Use these from the game thread.

### Defines from plugins
Another plugin can give defines of its own, for its own commands: BangoYap's `Speech` takes a run mode, and BangoYap can name its values so that every project using it has them.

```cpp
void FBangoYapModule::StartupModule()
{
	// Each row: name, type, value (as Bango text), category, description.
	Bango::RegisterDefines(TEXT("BangoYap"), {
		{ TEXT("RUN_ALL"),       TEXT("int"), TEXT("1"), TEXT("Speech"), TEXT("Speech run mode: play every line.") },
		{ TEXT("SELECT_ONE"),    TEXT("int"), TEXT("2"), TEXT("Speech"), TEXT("Speech run mode: play the first line reached.") },
		{ TEXT("SELECT_RANDOM"), TEXT("int"), TEXT("3"), TEXT("Speech"), TEXT("Speech run mode: play one line, picked at random.") },
	});
}

void FBangoYapModule::ShutdownModule()
{
	Bango::UnregisterDefines(TEXT("BangoYap"));
}
```

- **The first argument names the plugin**: it's the category of a row that has none, and what errors, tooltips and lists say a define is from (*"registered by BangoYap"*). Registering again for the same name replaces that plugin's defines.
- **Each row is checked as a project row is** (above): a SHOUTING_SNAKE_CASE name, a fixed value of its type (which may use the defines before it, a plugin's own or an earlier plugin's), a `TEXT_INV` text.
- **Which one wins**: a plugin's defines come **before the project's**, in the order the plugins registered (the plugin's commands are written for its values, so a project row can't change one). A name given twice keeps the first, and the other is left out: a warning in the output log (*"Bango defines: OtherPlugin: 'RUN_ALL' is already a define, registered by BangoYap, so this one is left out..."*), and for a project row, the warning beside its row in Project Settings. Scripts never see two meanings. `RegisterDefines` also gives these errors back, in its optional last argument, and `Bango::GetRegisteredDefineError(Owner, Row)` says why one of a plugin's rows was left out.
- **Registering and unregistering change the fingerprint** (when anything changed), so scripts compiled before a plugin's module started, or that use one of its defines, are compiled again when they're next used. A module that depends on BangoScripts starts after it, so its defines are there before its scripts are compiled.
- **Project Settings** shows a plugin's defines under the project's, under **From plugins**, read only (name, type, value and plugin; the description in the tooltip). The graph editor's DEFINES list and autocomplete show them with the project's.

### Globals
- Any name will do, including one starting with `_`. A local, script variable, parameter or loop variable can't have the name of a global the file declares (see Name lookup above).
- They are shared across all scripts. There are two kinds:
  - A **world global**, declared `global`, belongs to the world: it's there while the player is in the level, and is gone when the level ends (travel to another map; a level's own sublevels streaming in and out don't end it). The next level starts without it, and a script that declares it there gives it its default again.
  - A **persistent global**, declared `persistent global`, lasts the whole game: it carries over from level to level.
  - Both are saved with the game, and loading a save replaces them all. **Reset Bango State** clears both.
  - **A name is one kind or the other, in every script.** Declaring `global int gold` in one script and `persistent global int gold` in another stops whichever script declares it second from starting: *"Global 'gold' is declared as a world global ('global') here, but it already exists as a 'persistent global'. A name is one or the other in every script."* Within one script it's a compile error.
  - A global set from C++ or Blueprint that no script has declared yet (Set Bango Global) is made a world global.
- Declared with `global` or `persistent global`, in one of two ways:
  - **At the top of the file**, without a value or with a **default** (`?=`): after the settings lines and before everything else, including the main graph's script variables.
  - **In the code, with a value** (`=`): a line of code, anywhere code goes (in a block, in a function, disabled like any node). It declares the global like one at the top, and **sets it each time the line runs**: `global bool opened = true;` is `opened = true;` with the declaration built in.

```
global bool playerHasGun;
global int foundThings ?= 0;     // a default
global string[] questLog;        // arrays can be global
persistent global int gold ?= 0; // lasts the whole game, not only this level

if (_pulled)
{
	global bool gateOpen = true;  // declares gateOpen, and sets it here
}
```

- A declaration says the script uses that global, and what its type is, **for the whole file**, wherever it is: a global set in the code can be read, passed or set (`gateOpen = false;`) before its line too. Functions use the file's globals like the main graph does.
- **A default** (`?=`) gives the global its value **only if it doesn't exist yet or is `nil`**: `global int foundThings ?= 0;`. A global that has a value keeps it, so starting a script never resets one. A global declared without a default holds `nil` until something sets it (a default `?= nil` does nothing).
  - **A default is a fixed value only**, like a script variable's (above): a number, a string, `true`, `false`, `nil`, a Bango ID, a text, or an array of those, fitting the type. Anything else is a compile error: *"A global's default must be a fixed value: ... It's only used if the global doesn't exist yet or is nil. To set it to something worked out, set it in the code: 'global T n = ...;'."*
  - To set a global every time a script starts, set it in the code (`global int foundThings = 0;`, or `foundThings = 0;` with it declared at the top).
- **A global set in the code** can be given any value its type takes: `global int stage = _a * 3;`, `global bool lever2 = _state;`. It's checked like an assignment, and it sets the global even where a local's name would hide it (a local can't have the name of a global the file declares anyway). It can be written any number of times, in any blocks; each must have the same type as every other declaration of that global in the file.
- In the wrong place, each kind says what to do instead:
  - A global **without a value** below the top: *"A global declared in the code must be given a value, like 'global bool open = ...;' (it's set to it each time this runs). To only declare it, put 'global bool open;' at the top of the file..."* The script text pane's **Apply** moves it to the top itself (section 12).
  - A **default** below the top (or after a global set in the code, which is code): *"A global's default ('?=') goes in its declaration at the top of the file...: move 'global bool open ?= ...;' up there. To set it here, each time this runs, write '=': 'global bool open = ...;'."* Apply moves it to the top, default and all.
  - `?=` anywhere else (a plain local's or script variable's value, or `gold ?= 1;` as a statement) is an error saying it's only for a global's or a persistent variable's default (Persistent variables, above).
- **All of a script's global declarations take effect when an instance starts, before any of its code runs**, in order, the ones in the code included: each global that doesn't exist yet is created, and given its default if it has one (or it's nil and has one).
- Each global is declared once at the top of the file. Declaring the same one twice there is a compile error.
- A `for` header can't declare a global.
- Any number of scripts may declare the same global with the **same type**.
- A **different type** is a conflict. Whichever script hits the conflict second stops with an error. Because declarations take effect at instance start, this happens as soon as the conflicting script is spawned. The first script's global is kept.
- Blueprints can also set and read globals (section 11). Setting a global from Blueprint that doesn't exist yet declares it with that value's type.

### Bango ID names
- Adding a Bango ID component to an actor and giving it a name (e.g. `john`) lets scripts use that actor as `@john`. The name is registered when the actor's components are initialized for play, which is before any actor's BeginPlay (and for a spawned actor, before its own): a script started from a BeginPlay can use the `@name` of every actor that's there, whichever begins play first. An actor that isn't there yet (in a sublevel still streaming in, or spawned later) can't be found until it is: `IsNull(@name)` says so. A component with no name is fine (no error): the actor is used by its Level or Automatic ID, as one without a component is (Entity IDs, below). The component's name property is an **`FBangoIDName`**: an `FName` in a struct of its own, so the details panel shows it after an `@`. In C++ it converts to and from `FName` by itself (and from `TEXT("john")`); in Blueprint it converts to and from a Name where one is wired to the other (v0.162; a string goes through a Name).
- Bango ID names are **their own set of names**, separate from variables and globals. They don't create globals, so `@john` and a global called `john` can both exist without clashing.
- A name is letters, digits and `_`, and doesn't start with a digit, at most 255 characters. Keywords and a leading `_` are allowed (`@if`, `@_hidden`).
- **A name is the same whatever its case** (v0.161): `@john`, `@John` and `@JOHN` are one actor, equal to each other, and an actor named `John` is found by `@john`. Two actors whose names differ only in case clash: the second isn't registered, and the error says so. Every kind of entity name (below) is the same whatever its case.
  - An entity value is an `FName`: it holds the name inline, and comparing or looking one up compares numbers, not text. It's saved as its text.
  - **How a name is shown** (`Format("{0}", @john)`, the debugger): as it was spelled where the value came from, in the editor. A script's values that are equal share one spelling, its first (`@John` after `@JOHN` shows `JOHN`). In a packaged game, every spelling shows as the first one used that run. Errors name the actor as the Outliner shows it, as before.
- An empty or invalid name, or a name already used by another actor in the level, shows an error on screen. The name is then not registered.
- **In the level editor**, each Bango ID's name is drawn over its actor (`@john`), just above its bounds, as screen-facing text. It fades out with distance from the camera (from the **ID Label Fade Distance** setting, 7,500 units, to the **ID Label Hide Distance**, 10,000, beyond which it isn't drawn; not in ortho views). A name scripts couldn't use is drawn in red with why: *no name*, *invalid name*, or *used by another actor* (names are the same whatever their case), so problems show up before play. An actor with a name another plugin gives it, and no Bango ID name, is labelled too, fainter, with whose name it is (`@Santa (Yap character)`; section 4, Names from other plugins). Hidden actors have no label. The viewport's **Show > Bango IDs** flag turns them off and on (on by default). They aren't drawn while playing (PIE) or in asset editors' viewports.
- **While a script is being edited**, the level editor's viewports draw a small **filled cyan circle** over each actor whose Bango ID the script refers to (its `@name`s; not `player` or `self`). The script is the one in the text editor last typed in: a script editor tab, or an inline script's box in the details panel. The circles sit at the middle of each actor's bounds, with a radius of 0.5% of the view's height and a dark edge. They show while that editor is on screen, and are updated as it's typed in, without compiling. The `@name` under the text cursor gets a **bigger** circle. For an **inline script** (in its box, or opened from its Edit button), **lines** go from `self` (the actor it's on: the object whose details show it, or that component's actor) to each circle, if that actor is in the level; for any other script, or if there's no such actor, there are no lines. Names no actor in the level has are listed in red in the viewport's bottom-left corner (*Not in this level*). The circles fade with distance like the labels (the lines don't fade, as the engine draws canvas lines opaque; a line goes when its circle has faded out). **Show > Bango Script References** turns them off and on (on by default); like the labels, they're not drawn while playing.
- When the actor is removed, its name is unregistered. Entity values naming it keep the name, and using them afterwards stops the script because the actor can't be found.

### Entity IDs: actors without a Bango ID name
An entity value is always a name, looked up each time it's used. It stands for an actor, or an actor component (below). An actor that becomes an entity without having a Bango ID name (C++ passing it to a script, like a trigger's `_activator`; a `call` returning it; a script's owner, for `self`) is given a name of its own the first time, and keeps it:
- **Placed in a level** (it was there when its level started): a **Level ID**, its path in the level (without Play in Editor's prefix), like `%/Game/Maps/Farm.Farm:PersistentLevel.BP_Door_3`. It's the same each time the level is played, in the editor or a packaged game, so a saved script that holds it finds the actor again after loading, even before anything else has used it. Nothing is added to the actor.
- **Spawned while playing:** an **Automatic ID**, `$` and a random GUID's 32 hex digits. It's kept on a **Bango ID component** Bango adds to the actor (its **Automatic ID** property, saved with the component, `SaveGame` included), so a save system that saves actors with their components, and respawns them on load, brings the actor back with its ID: scripts that held it find it again. If it already has a Bango ID component with no name, that component keeps it.
- The kinds start differently (a name with a letter or `_`, a Level ID with `%`, an Automatic ID with `$`; `player` and `self` are reserved names starting with `#`; a component's Component ID has a `|`, below), so they can never clash. Only Bango ID names can be written in a script; `ToEntity` takes only those.
- **People never see these IDs.** `Format`, `WriteLog`, errors and the debugger show the actor's name, as the Outliner shows it (`BP_Zombie_C_3`). After the actor is gone, they still show the name it had. A missing one is reported as *"The actor 'BP_Zombie_C_3' isn't in the level any more (it was destroyed, or its level isn't loaded)."*
- The same actor always gets the same ID, so `==`, `IsNull` and passing it around work as for `@john`. When it's destroyed, its ID finds nothing, as for a named actor.
- An actor that already has a Level or Automatic ID and is then given a Bango ID name (which shouldn't happen) is reported as an error, once. Both find it, but from then on it becomes `@name`, so a script holding the old ID has a value that isn't equal to the new one.
- In C++: `UBangoActorRegistry::GetOrMakeEntityID(Actor, Error)` gives (and makes) it, as an `FName`; `Bango::GetEntityIDKind`, `Bango::GetEntityDisplayName` and `Bango::DescribeMissingEntity` tell the kinds apart, show them, and describe a missing one.
- Loading a save or resetting state doesn't change which names are registered.

### Names from other plugins
Another plugin can give entity names of its own, for actors with no Bango ID component: a dialogue system's characters, so an actor with a Yap Character component is `@Santa` without also needing a Bango ID component with the same name typed again. They're ordinary names: written `@Santa`, stored as the name, compared by it, and saved as it is. (v0.163; before, a plugin answered names on demand: that's gone.)
- **Registered, as Bango ID names are:** the plugin registers the name for its actor as the actor's component initializes (`UBangoActorRegistry::RegisterPluginName`, before any BeginPlay), and takes it back as it goes (`UnregisterPluginName`). Each name says which plugin gave it (its **source**: "Yap character"). From then on `@Santa` finds that actor while playing.
- **The same checks as a Bango ID name:** it must be a name a script can write after `@`, and no other live actor may have it, whichever registered either one. Names are the same whatever their case (v0.161). A clash is refused, and the error names both actors and both sources: *"Actor 'Santa_2' (Yap character) uses 'Santa', which is already used by 'Santa_1' (Bango ID). Names are the same whatever their case."*
- **Which name is the actor's:** an actor handed to a script (from C++ or Blueprint, a `call`'s result, a script's owner for `self`) is its Bango ID name if it has one, else a name a plugin registered for it, else a namer's (below), else `player`, a Level ID or an Automatic ID. So an actor passed in from Blueprint is `@Santa`, and equals the `@Santa` a script writes. Nothing is added to the actor.
  - **A Bango ID name wins:** an actor with both is known by its Bango ID name; the plugin's name finds it too. One given a Bango ID name after scripts used it by a plugin's name is reported (both find it, but they aren't equal), as one given a name after it had a Level or Automatic ID is. A plugin registering the actor's own Bango ID name changes nothing, and taking it back leaves it.
  - A plugin takes back only its own names (`UnregisterPluginName` with its source).
- **Namers:** a plugin can also name an actor when it's asked (`AddEntityNamer`), for an actor with no Bango ID name and no name a plugin registered, as it becomes an entity: the first name a namer gives it that a script can write and no other live actor has is registered for it then, from the namer's source, for the rest of the play. A name a script couldn't write is ignored, with a warning in the log.
- **In the editor**, the open level's names are the Bango ID components' names and, for each actor without one, the first name a namer gives it, with its source (`UBangoActorRegistry::GatherLevelEntityNames`). All of the editor's uses of the level's names take both:
  - **completion after `@`** and the **actor picker** beside an entity value (under **Named actors in the level**, a plugin's name with its source: `@Santa (Yap character)`);
  - the **labels over actors** (section 4, Bango ID names): a plugin's name is drawn fainter, with its source (`@Santa (Yap character)`), and red with *used by another actor* when another actor in the level has it, whichever gives either;
  - the **script's references** in the level, and the checks of a `call` on an entity's actor.
  A plugin's **lister** (`AddEntityNameLister`) gives names to offer that have no actor in the level, like a narrator's, with what each is ("Yap character HoJo"): completion lists them with the level's, and the actor picker under **Other names**. They're not drawn in the level.
- In C++, on `UBangoActorRegistry` (the hooks are static: add them in a module's startup and remove them at its shutdown, on the game thread):
  ```cpp
  // As a character component initializes (game worlds), and as it uninitializes:
  if (!Registry->RegisterPluginName(CharacterID, Actor, TEXT("Yap character"), Error)) { ReportError(Error); }
  Registry->UnregisterPluginName(CharacterID, Actor, TEXT("Yap character"));

  NamerHandle = UBangoActorRegistry::AddEntityNamer(TEXT("Yap character"), [](const UObject& Object) -> FName { return GetMyCharacterName(Object); }); // NAME_None: none
  ListerHandle = UBangoActorRegistry::AddEntityNameLister([](TArray<FBangoEntityNameInfo>& Out)
  {
  	Out.Add({ TEXT("hojo"), INVTEXT("Yap character HoJo") });
  });
  ```
  `GetListedEntityNames` gives every lister's names, each once, sorted; `GatherLevelEntityNames(World, Out)` gives a level's names (`FBangoLevelEntityName`: `Name`, `Actor`, `Source`, none for a Bango ID name), a name used twice there twice.

### Entity IDs: components
An entity can also stand for an **actor component** (not other objects). Scripts can't write one; C++ hands one in, like any entity argument (`Bango::ObjectToEntity`), or a `call` returns one: a trigger component passes itself as `_trigger`, and its scripts can then move it, hide it, or `call` its functions (`_trigger call SetEasier();`). It's a value like any entity: stored, compared, passed on.
- **Made by its actor's class, Blueprint or level** (a C++ default subobject, a Blueprint's component, one added to a placed actor in the level editor): a **Component ID**, its actor's ID (whatever kind, made now if need be), `|` and its name, like `door_1|Trigger` or `%/Game/Maps/Farm.Farm:PersistentLevel.BP_Door_3|Trigger`. Those names are the same each time, so a saved script finds it again, through its actor. (Unreal's own test, for referring to a component by name over the network: `IsNameStableForNetworking`, or a startup component, on an actor that was there when its level started.)
- **Added while playing:** an **Automatic ID** (`$` and a GUID), as for a spawned actor: never used for anything else, so a component removed and another added in its place, with the same generated name, never takes over a script's value. If the component is an **`IBangoEntity`** (C++), it keeps that ID itself (`SetBangoEntityID`, in a `SaveGame` property of its own), so a save system that saves the component and adds it again on loading brings its ID back; it calls `Bango::RegisterEntity(this)` in its `InitializeComponent` (with `bWantsInitializeComponent` set, and only in a game world), so it's found by that ID before any actor's BeginPlay can start a script that uses it. Any other added component keeps its ID only while it's there: after loading a save, scripts that held it find nothing.
- An `IBangoEntity` that keeps an ID always uses it, even one made by its class or level.
- People see a component as its actor's name and its own, `BP_Door_3 (Trigger)`, in `Format`, `WriteLog`, errors and the debugger. A missing one: *"The component 'BP_Door_3 (Trigger)' isn't there any more (it was removed, or its actor is gone)."*
- **Commands act on the entity itself**, never on a component's actor in its place. Those that place, turn or hide things (`SetPos`, `GetPos`, `GetDir`, `SetDir`, `SetHidden`, `DistanceTo`) work on a **scene component**, by its own place in the world; `GetVelocity` and `SetVelocity` on a movement component, or one simulating physics; `call` on any component. Anything else stops the script with an error naming it and the command: *"'BP_Door_3 (Counter)' is a component without a place in the world (it isn't a scene component), so SetPos can't be used on it."* (section 7)
- `self` is always an actor: a component that spawns a script passes its actor as the owner, and hands itself in as an input.
- **`player`** is the **first local player's pawn**: the pawn that the game's first local player controller possesses. It's an entity like `@john` (`player SetPos(200, 500, 900);`, `entity _p = player;`, `if (_e == player)`), and needs no Bango ID component.
  - It's looked up **each time it's used**, like any entity, so it follows the player into a new pawn after a respawn or a change of possession. A value stored from it (`_p = player;`) is still "the player", not the pawn it was then.
  - Using it while there's no player pawn (no local player yet, or it isn't possessing a pawn) stops the script, as a missing actor does: *"there's no player pawn right now (no local player, or it isn't possessing a pawn)."*
  - It's shown as `player` in `WriteLog`, `Format` and the debugger.
  - It's a different value from the pawn's own Bango ID, if it has one: `player == @hero` is false even when `@hero` is the player's pawn.
  - In C++, `UBangoActorRegistry::FindActor` finds it like a Bango ID name (its reserved name is `Bango::GetPlayerEntityName()`), and `GetPlayerPawn` gives the pawn. `Bango::ActorToEntity` gives `player` for the player's pawn when it has no registered Bango ID name, so it can be passed to a script without one.
  - `@player` is still an ordinary Bango ID name, unrelated to the keyword.
- **`self`** is the actor the script **belongs to**: its **owner**, given when it's spawned (section 10). It's that actor's entity: its **Bango ID**, so with an owner whose Bango ID is `door_1`, `self` is `@door_1`: `self SetPos(...)`, `entity _me = self;`, `if (_e == self)`, `case self:`. An owner with no Bango ID name is fine: `self` is its Level or Automatic ID (Entity IDs, above), or `player` for the player's pawn.
  - The owner is always an **actor**. A component that spawns a script passes its owning actor.
  - It's swapped for the owner's Bango ID **as it's used**, so a value stored from it, or passed to another script, is the owner's Bango ID (`@door_1`), not "whoever self is there".
  - A script started with `Exec`, and a `spawn` block's copy, belong to the **same owner** as the script that started them.
  - Using it in a script that can't (no owner, an owner that isn't an actor, or one whose Bango ID name couldn't be registered) stops the script with an error saying which, like *"'self' can't be used here: this script's owner, 'Door_3_Gear', is a component..."*. A script that doesn't use `self` runs as usual without an owner.
  - It can be an input's default (`#inputs (entity _who = self)`); without an owner, the script then doesn't start unless that argument is passed.
  - A condition (`EvaluateCondition`) has no owner, so it can't use `self`.
  - The owner is saved with the running script.
  - `@self` is an ordinary Bango ID name, unrelated to the keyword.
- Writing a Bango ID without its `@` (`john Speak("Hi");`) reads a global called `john`. If there is no such global but there is an actor with that Bango ID, the error says so: *"Global 'john' doesn't exist. There is an actor with the Bango ID 'john': write @john to use it."* It's still a global that isn't set up yet, so a condition that reads it is Unset (quietly false) and a `waitUntil` keeps waiting: a global and an actor can share a name, like a `lever1` global for whether the `@lever1` actor has been pulled.

### Undeclared globals (resolved at runtime)
A script may use a global without declaring it, for example one that another script declares or a Blueprint sets. The compiler can't know its type, so it is checked **when the script runs**:

- **Reading:** the global is looked up when it's used. If it doesn't exist, is `nil`, or has the wrong type for how it's being used (e.g. an `int` where a `bool` condition is expected, or a string as a command's target), the script stops with an error.
- **Writing:** assigning to a global the script hasn't declared is a **compile error**, and so is changing it with an array command (`questLog Push("x");`). A script must declare `global <type> name;` to write to it. That way a typo can't quietly create a new global.
- **Where the compiler needs a type**, an undeclared global is a compile error. Examples: `forEach (_x in questLog)` (the loop variable needs a type), and an array literal whose type depends on it. A `forEach`'s error names the variable and says what the script does have, since the name was often meant to be an input: *"forEach needs to know the type of 'lamps'. It isn't a local or one of the inputs this script is given (_lamps, _n). So it's read as a global, and this script doesn't declare one of that name ..."*; in a function, that it isn't a local or parameter of the function, or one of the script's inputs or script variables.
- If a script declares the global, the compiler checks its type at compile time, and the global registry checks the declaration for conflicts when the script starts.

---

## 5. Expressions and assignment

Precedence, highest first:

1. `( )`, call, `[ ]` index, `.x` vector part, targeted call (`target Name(...)`)
2. `!` `-` (unary)
3. `*` `/` `%`
4. `+` `-`
5. `<` `<=` `>` `>=`
6. `==` `!=`
7. `&&`
8. `||`

All binary operators are left-associative: `a - b - c` is `(a - b) - c`.

| Operator | Operands | Result |
|---|---|---|
| `+` | two numbers, or two strings | int if both are ints, float if either is a float; string for two strings |
| `-` `*` `/` `%` | two numbers | int if both are ints, otherwise float |
| `+` `-` | two vectors of the same kind | that vector type |
| `*` | a vector and a number (either order) | the vector type, each part multiplied |
| `/` | a vector, then a number | the vector type, each part divided |
| `<` `<=` `>` `>=` | two numbers (**not strings**) | bool |
| `==` `!=` | two values of the same type, or two numbers | bool (vectors compare every part) |
| `&&` `\|\|` | two bools | bool |
| `!` | bool | bool |
| unary `-` | number or vector | same type |

- `&&` and `||` **short-circuit**, so `if (!isNil(x) && x)` is safe.
- **An unset global on one side of `&&` or `||` is unknown, not an error straight away.** A global that doesn't exist yet or is `nil` can't be read, but if the other side settles the answer, the answer stands:

  | | |
  |---|---|
  | unknown `\|\|` true | true |
  | unknown `\|\|` false | unknown |
  | unknown `&&` false | false |
  | unknown `&&` true | unknown |
  | `!` unknown | unknown |

  So `doorOpen || leverPulled` is true as soon as either is true, whichever was set first, and in either order. An answer that's still **unknown** at the end is what reading the unset global always was: in a script it stops the script with that global's error (in an `if`, a `while`, an assignment, anywhere); a condition gives Unset (section 10); a `waitUntil` keeps waiting (section 8). The error names the unset global on the left where there are two. Only globals count: a `nil` local is still an error at once. It works the same through a function the left side calls. Comparisons aren't settled this way: `count > 3` with `count` unset is unknown.
- `int / int` gives `int`, rounded toward zero. `%` on floats gives the floating-point remainder.
- **Dividing by zero stops the script**, for both ints and floats, with `/` or `%`.
- **Integer overflow stops the script.** An int result outside -2147483648 to 2147483647 is an error that points at the operator, e.g. `2147483647 + 1`, `65536 * 65536`, `(-2147483647 - 1) / -1`, or negating -2147483648. It never wraps around. Mixing in a float (`65536 * 65536.0`) gives a float instead.
- **A float that isn't a number** (the answer of infinity minus infinity, say; a float sum or product past the largest float is infinity, not an error) is neither less than, greater than nor equal to anything, itself included: `<`, `<=`, `>`, `>=` and `==` are false for it, and `!=` is true.
- `==` on strings is case-sensitive. On entities it isn't: `@john == @John` is true (section 4, Bango ID names).
- Joining a string with any other type (`"a" + 1`) is a compile error.
- Arrays can't be used with any operator, including `==`.
- Vectors can't be added to numbers (`_v + 1`), multiplied together (`_a * _b`), used with `%`, or compared with `<` `<=` `>` `>=`. A number can't be divided by a vector. Dividing a vector by zero stops the script.
- `nil` can't be used with any operator.
- A call that returns nothing can't be used as a value.
- Conditions in `if`, `while` and `for` must be `bool`. There is no "truthy".
- When one side is an undeclared global, the compiler checks what it can (e.g. the other side must be a number for `-`), and the rest is checked when the script runs.
- A single `&` or `|` is a compile error.
- Expressions can be nested up to 64 levels deep (parentheses, unary operators and blocks combined).

### Empty values
A value can be **left empty** where it comes right before a `)` or `;`: `if ()`, `while ()`, `_x = ;`, `_a > ;`, `forEach (_e in )`. So can the variable of an assignment or `++`/`--` (`= 5;`, `+= 2;`, `++;`) and the name after `label` or `goto` (`label ;`). Such a line reads, so it can be saved, but **it doesn't compile**: the error says what's missing ("This value is missing. Fill it in."). This is how the graph editor saves a new node whose fields haven't been filled in yet (section 12). A value can't be left out before a `,` (`WriteLog("{0}", , 2);` is an error), and a missing argument at the end is simply an argument that wasn't given.

### Assignment statements
| Form | Meaning | Allowed types |
|---|---|---|
| `x = e;` | assign | any |
| `x += e;` | `x = x + e;` | `int`, `float`, `string`, vectors |
| `x -= e;` | `x = x - e;` | `int`, `float`, vectors |
| `x *= e;` | `x = x * e;` | `int`, `float`, vectors (by a number) |
| `x /= e;` | `x = x / e;` | `int`, `float` (an int variable does integer division), vectors (by a number) |
| `x++;` / `++x;` | `x += 1;` | `int` |
| `x--;` / `--x;` | `x -= 1;` | `int` |

- These are all **statements, not expressions**. `y = x++;`, `y = ++x;` and `y = (x += 1);` are compile errors.
- Assignments can't be chained: `_a = _b = 1;` is a compile error.
- All of them except `=` read `x` first, so they stop the script if `x` is `nil`. For an array element (`_g[1][2] += 5;`), that includes an inner array that doesn't exist yet.
- The result of a compound assignment must fit the variable: `_i += 1.5;` for an `int _i` is a compile error because the result is a float.
- The left side may be a variable, a declared global, an array element (`_a[i] += 1;`, `_grid[i][j] = 0;`) or a vector part (`_pos.x = 0;`, `_path[i].y += 1;`). Anything else, such as a call, is a compile error. Index expressions on the left side are evaluated once.
- Assigning a `float` value to an `int` is a compile error. `int → float` is allowed.
- A line that only computes a value (`_x + 1;`) is a compile error. Only declarations, assignments, `++`/`--` and calls can be statements.

---

## 6. Arrays

```
global string[] questLog;

int[] _intArray = [1, 2, 3];
string[] _names = [];
int[][] _grid = [[1, 2], [3]];
```

- Elements can be any type, including other arrays, up to 8 levels deep (`int[][][][][][][][]`).
- Array types are always written with empty brackets. `int[3]` is a compile error.
- Inner arrays can be different lengths.
- **Arrays are values.** `_b = _a;` copies the whole array, including any inner arrays, so changing `_b` afterwards doesn't change `_a`. This also keeps saving and loading simple.

### Array literals
- Where the expected type is known (a declaration, an assignment, a typed argument, a return value), each element must fit the element type: `_a = [1, "x"];` for an `int[] _a` is a compile error.
- Where it isn't known (e.g. an extra argument to `WriteLog`), the type is worked out from the elements: `[1, 2]` is `int[]`, `[1, 2.5]` is `float[]`, `[[], [1]]` is `int[][]`. Mixing types that don't fit together (`[1, "x"]`) is a compile error.
- `[]` (or an array of only `nil`s) whose type can't be worked out is a compile error, e.g. `Count([])`. Declare a typed variable first.
- An array literal where a non-array is expected is a compile error, except where a vector is expected (section 3, Vectors).

### Indexing
```
_x = _intArray[0];
_intArray[1] = 17;
_y = _grid[0][1];
_grid[1][0] = 5;
```
- Indices start at 0 and must be ints. A negative index stops the script with an error.
- **Writing past the end grows the array.** Every new slot before the written index holds `nil`.
  ```
  int[] _a = [1, 2];
  _a[5] = 9;          // _a is now [1, 2, nil, nil, nil, 9]
  ```
- **Reading past the end stops the script with an error**, like any other `nil` read. A read never grows the array. Use `isNil(_a[i])` to check first.
- Using more indices than the array has levels (`_intArray[0][0]`), or indexing anything but an array, a vector or a string (below), is a compile error.

### Indexing vectors and strings
A vector's parts and a string's characters can be read and written by index, like an array's elements:
```
vector3 _v = [1, 2, 3];
float _z = _v[2];        // the same as _v.z
_v[0] = 10;              // the same as _v.x = 10;
string _s = "cat";
string _c = _s[0];       // "c": a string of one character
_s[0] = "b";             // _s is now "bat"
_path[i][1] += 5;        // inside arrays too (vector2[] _path), and on values: GetPos(_who)[2]
```
- A **vector**'s parts are `[0]` to `[1]` (`vector2`) or `[0]` to `[2]` (`vector3`): x, y, z. They're floats.
- A **string**'s characters are `[0]` to `Count(_s) - 1`, each a `string` of one character. They're **UTF-16 units**, as Unreal's strings count them: letters, digits, punctuation and accented letters are one each, but an emoji (and other characters outside the Basic Multilingual Plane) is two, and indexing one gives half of it. Use `text` for words players read; it can't be indexed.
- **An index outside it stops the script with an error**, reading or writing: negative, or `Count` or more (*"'_s[5]' is past the end of '_s', which has 3 character(s). Check with Count first."*). An index written as a number is checked by the compiler (`_v[3]` on a vector3, `_s[-1]`). Unlike an array, writing past the end never grows a string or a vector.
- A character is set to a **string of exactly one character**: `_s[0] = "ab";` stops the script, saying so. A part is set to a number.
- A part or a character is never `nil`, so `isNil(_v[0])` is a compile error, as `isNil(_v.x)` is. A `nil` vector or string can't be indexed: give it a value first.
- `_v[i]` and `_s[i]` can't be followed by `.x` or another index (a part is a float, a character a string: index the character's string after storing it, if need be).

### Nested writes
Writing through several indices grows every level as needed. **Any missing or `nil` inner array along the way is created automatically.**
```
_grid = [[1, 2], [3]];
_grid[3][2] = 7;    // _grid is now [[1, 2], [3], nil, [nil, nil, 7]]
```
- Only the inner arrays on the path being written are created. Other gap slots, like `_grid[2]` above, stay `nil`.
- The outermost array itself must not be `nil`. With `int[][] _g;` declared, `_g[0][0] = 1;` stops the script. Declare it as `int[][] _g = [];`, or set `_g = [];` first.
- Everything is checked before anything changes, so a write that fails (wrong type, negative index, too large) leaves the array untouched.
- Reading through a `nil` or missing inner array (`_v = _grid[2][0];`) stops the script.

### Array commands
`Count`, `Push`, `InsertAt`, `Pop` and `RemoveAt` are ordinary commands (section 7): every command table has them, so their names can't be used for other C++ commands or for script functions. The last four change their target in place.

A command that changes an array needs a variable, a declared global or an array element as its target. An array element target lets you change an inner array in place:
```
_grid[1] Push(4);
```
The target is read, not written, so it must already exist and not be `nil`.

| Command | Effect | Errors |
|---|---|---|
| `Count(_a)` → `int` | Number of slots, including `nil` slots. Also a vector's parts (2 or 3) and a string's characters (its length, in UTF-16 units, section 6). Its value must be used. | not an array, a vector or a string |
| `_a Push(v);` | Adds `v` at the end. `v` must fit the array's elements (an `int` into a `float[]` is fine; the array is never changed to fit a value); `nil` is allowed. | — |
| `_a InsertAt(v, i);` | Inserts `v` at index `i` and moves later elements up. If `i` is past the end, the gap is filled with `nil`, as with writing. | negative `i` |
| `_a Pop()` → `T` | Removes and returns the last element | empty array; last element is `nil` |
| `_a RemoveAt(i)` → `T` | Removes and returns element `i` and moves later elements down | `i` out of range; element is `nil` |

```
_arrayCount = Count(_intArray);
_intArray Push(8);           // adds 8 at the end
_intArray InsertAt(8, 0);    // adds 8 at index 0
_last = _intArray Pop();
_first = _intArray RemoveAt(0);
_row = _grid Pop();          // removes and returns the last row
```

`Pop` and `RemoveAt` can also be used as statements to throw the value away (`_intArray Pop();`). In that case removing a `nil` element is allowed.

Every array can hold up to 1,000,000 elements. Growing past that stops the script.

---

## 7. Commands

Commands are defined in C++ at the project or engine level. Scripts can only use commands that have been registered.

```
[Target] CommandName(Args);
```

```
@player SetPos(200, 500, 900);
@john Speak("Hello.");
AwaitSpeak();
AwaitSpeak(0.5);
@door17 SetLocked(true);
WriteLog("There are {0} things left.", _thingCount);
_t = Random(3.0, 5.0);
```

- Command names are written in PascalCase (`WriteScreen`, `SetPos`, `RandomInt`), and so are their parameter names (`Text`, `Time`, `Min`), since they label the fields of the command's graph node. A parameter can also have a short description, shown when hovering its value on the node: `.Param(TEXT("Time"), Double, TEXT("Seconds"))`. Registering a command with a parameter name that starts with a lowercase letter logs a warning.
- For the graph editor, a signature can also have a category and a one-line description (`.InCategory(TEXT("Actors")).Describe(TEXT("Moves the actor."))`), and a variadic command can choose how its extra values are labelled (`.Variadic(TEXT("{"), 0, TEXT("}"))` gives `{0}`, `{1}`, ...; the default gives `Value 1`, `Value 2`, ...). `.WithPlaceholders()` after a parameter marks it as a text whose `{0}`, `{1}`, ... the extra values fill, as `WriteLog`, `Format` and `FormatText` do; the graph editor then shows a row for each placeholder (section 12).
- A signature also says whether the command is one of the plugin's own (`bBuiltIn`). `Bango::RegisterBuiltinCommands` sets it on every command it registers; a game's commands leave it false (the default), so there's nothing extra to set when defining one. The plugin's categories are Actors, Arrays (`Count`, `Push` and the others), Flow Control (`Sleep`, `Exec`), Math, Text, Time and Vectors.
- A command's signature declares:
  - **Target:** either none, or a required target of one type (or a type parameter, below). A command with a target can't be called without one, and vice versa. *Guideline (not yet a fixed rule):* give a command a target only if it also takes at least one argument (`@john Speak("Hi")`, `_who SetPos(_p)`), or changes its target. A command that only needs the thing it works on takes it as its first and only argument instead (`GetPos(_who)`, `IsNull(_who)`).
  - **Changing the target:** `.MutableTarget()` (after `.Target(...)`) says the command changes its target **in place**, as `Push` does (Changing the target, below).
  - **Parameters:** typed. Trailing parameters may be **optional**. Normally a `nil` variable passed to a command, or an entity naming no actor, stops the script before the command runs. `.MayBeNil()` after a `.Param(...)` hands the command that argument as it is instead, `nil` included, and leaves the actor check to the command (as `IsNull` does).
  - **Type parameters:** a parameter's type can be worked out at each call instead of fixed, so one command works on several types (Type parameters, below). `number` is one: an `int` or a `float`.
  - **Variadic:** optionally, any number of extra arguments of any type after the parameters (like `WriteLog`'s `{0}` values).
  - **Return type:** optional. It can be a type parameter: the command then gives back what its arguments made it (`Max`: an `int` for ints, otherwise a `float`).
  - **Pure:** `.Pure()` says the command's answer depends only on its arguments: not on the world, the time, chance or anything else that changes by itself. A condition or `waitUntil` that calls only pure commands isn't polled for them (sections 8 and 10). The plugin's math and vector commands, `Count` and `ToEntity` are pure; `Random`, `Time`, `DeltaTime`, `InterpTo`, `GetPos` and the like aren't. Don't mark a command pure unless it is: a condition calling it would miss its changes.
  - **Block:** `.Block()` says the command takes a block of statements, and `.Inside(TEXT("Name"))` that it belongs to the block of the command named (Commands with a block, below).
  - **Discardable:** for a command with a return type, whether a script may call it on a line of its own and throw the value away (`.Discardable()`). Without it, the value **must be used** (see below).
- Calling a command with the wrong number of arguments, or an argument or target of the wrong type, is a compile error. The error shows the command's signature.
- Arguments and targets that are undeclared globals are type-checked when the script runs.
- The target can be any value: a Bango ID (`@john Speak(...)`), a variable, an array element (`_grid[1] Push(4)`), or a call result. The command name must be on the same line as the target.
- A call always needs parentheses, even with no arguments: `QuitGame();`. `@john Speak;` is a compile error.
- Calling an unknown command is a compile error. If only the capitalisation is wrong, the error suggests the right name (section 4).
- Calling a command that returns nothing where a value is needed (`_x = QuitGame();`) is a compile error.
- **A command's value must be used** unless its signature says `.Discardable()`, like C++'s `[[nodiscard]]` the other way round. Calling such a command on a line of its own is a compile error: *"'Format' gives a value that must be used, like '_result = Format(...);'. On a line of its own its value would be thrown away."* Its value can be used anywhere a value goes: an assignment, a condition, another command's argument, a `return`. Mark a command `.Discardable()` when calling it is useful by itself, like a latent dialogue choice whose pausing is the point (`.Returns(Int).Discardable()`). Every built-in command that returns a value must have it used. Script functions can always be called on a line of their own (section 9).
- **Any command may pause the script** ("latent"). The script resumes when the command finishes. The graph doesn't draw latent commands differently.
- Latent commands can appear inside expressions, e.g. `if (AskChoice("A", "B") == 0)`. The interpreter can pause partway through evaluating an expression.
- A latent command keeps its pending state (e.g. Sleep's remaining seconds) as Bango values, so a script paused on it can be saved and loaded.
- A command that fails stops the script with the command's name and reason, e.g. `RandomInt: Min (5) is greater than Max (1).`
- If a script calls a command that isn't registered or has no implementation in the running game, the script fails when it's spawned, not when it reaches the call.

### Type parameters
A command's signature can have **type parameters**: types worked out at each call, from the arguments given for the parameters that use them. That's how `Max` works on ints and floats, `Lerp` on floats and vectors, and `Count` on arrays, vectors and strings, each as one command with one signature (there's no overloading: a name is one command).

```cpp
const FBangoTypeVar T(TEXT("T"));
// Lerp(float|vector2|vector3 A, float|vector2|vector3 B, float Alpha) -> float|vector2|vector3
FBangoCommandSignature::Make(TEXT("Lerp")).TypeParam(T, { Float, Vector2, Vector3 })
	.Param(TEXT("A"), T).Param(TEXT("B"), T).Param(TEXT("Alpha"), Float).Returns(T).Pure()
// Max(number A, number B) -> number
FBangoCommandSignature::Make(TEXT("Max")).TypeParam(T, { Int, Float }, TEXT("number")).Param(TEXT("A"), T).Param(TEXT("B"), T).Returns(T).Pure()
// Count(array|vector2|vector3|string Value) -> int
FBangoCommandSignature::Make(TEXT("Count")).TypeParam(T, { Vector2, Vector3, String }).OrAnyArray().Param(TEXT("Value"), T).Returns(Int).Pure()
```

- `.TypeParam(Var, Types, DisplayName)` adds one: the types it can be, and optionally what signatures, errors and the graph editor call it (`number`); without a name they show its types (`float|vector2|vector3`). `.OrAnyArray()` lets it be any array too. `.Param(Name, Var)` and `.Returns(Var)` use it.
- **At each call, every argument for a type parameter must be the same type**, one it allows. As everywhere in Bango, **an `int` counts as a `float`** beside floats, or where only a `float` is allowed: `Max(1, 2)` is an `int`, `Max(1, 2.5)` a `float`, and `Lerp(0, 10, 0.5)` a `float` (Lerp doesn't take ints). The result, if it's a type parameter, is that type: `Lerp(_from, _to, 0.5)` is a `vector3` if `_from` and `_to` are. So `_i = Max(_a, 2.5);` for an `int _i` is a compile error, the same as `_i = _a + 2.5;`; say how to make it an int (`_i = Round(Max(_a, 2.5));`).
- **A written-out array is a vector** where its type parameter says so, as wherever a vector is expected (section 3): `Lerp(_pos, [0, 0, 100], 0.5)` (a `vector3`, as `_pos` is), `Lerp([0, 0], [1, 1], 0.5)` (two numbers: a `vector2`), `Length([3, 4])`. Where the type parameter can be an array (`Count([1, 2, 3])`), it's an array.
- The compiler checks all this at each call: *"Argument 2 of 'Lerp' is a vector2, but argument 1 ('A') is a vector3. They must be the same type: Lerp(...)"*, *"Argument 1 of 'Lerp' needs a float, a vector2 or a vector3, but this is a string."* `nil` can't be passed for one: its type would come from the argument.
- **An undeclared global** passed for one is checked when the command is called, like any use of one (section 4): the type parameters are worked out again then, from the values. If the compiler can't tell the result's type (`Max(someGlobal, 2)`: an `int` or a `float`, depending on the global), it's checked where it's used when the script runs, and storing a `float` in an `int` stops the script then.
- **The command's code** gets those arguments already as that type (an `int` beside a `float` arrives as a `float`), and `Call.TypeArgs` says what each type parameter is in this call, in the order they were added (`Call.TypeArgs[0]` for Lerp: float, vector2 or vector3), in `Poll` too. A result that's a type parameter must be that type (an `int` where it's `float` is turned into one; anything else stops the script). Such a command can be latent.
- A signature built wrongly (a type parameter that wasn't added, one with no types, a result that neither the target nor a required parameter gives a type, `MutableTarget` without a target) isn't registered: `RegisterCommand` fails, saying why.

- **Any type, and arrays of a type parameter.** `.AnyTypeParam(T, TEXT("element"))` adds a type parameter that can be any type at all. `T.Array()` is "an array of T", for a parameter, the target or the result. **An array says what its type parameter is, exactly** (as does the target), and the other arguments must fit that: an `int` for a `float[]` is fine, but the array is never converted to fit a value, so `_ints Push(2.5);` is an error. `nil` can be passed where an array has settled the type (`_list Push(nil);`). Signatures show an array of any type as `array`:
  ```cpp
  // array Push(element Value)          array Pop() -> element
  FBangoCommandSignature::Make(TEXT("Push")).AnyTypeParam(T, TEXT("element")).Target(T.Array()).MutableTarget().Param(TEXT("Value"), T)
  FBangoCommandSignature::Make(TEXT("Pop")).AnyTypeParam(T, TEXT("element")).Target(T.Array()).MutableTarget().Returns(T).Discardable()
  ```

### Changing the target
A command marked `.MutableTarget()` changes its target in place: `_list Push(4);`, `_grid[1] Pop();`. The array commands are these, and a game's own can be (`_stock Restock(5);`).
- **The target must be something that can be changed**: a variable, a declared global or an array element (`_grid[1] Push(4);`), which must already exist. Not a value (`[1, 2] Push(3);`, a call's result), not a global the script doesn't declare (section 4), and not a part of a vector or a character of a string. Its indexes are worked out once.
- **Its type stays what it is.** A target of one type must be exactly that type (no int-to-float conversion); a target that's a type parameter says what that is (above).
- **The command's code** gets the value to change in `Call.Target`, and changes it there; what it holds when the command is done is stored back. Check everything before changing anything, so a call that fails leaves the target as it was. The target isn't copied for this, so changing a large array is cheap. A global changed this way counts as changed (for `waitUntil` and watched conditions), whether or not the command did anything.
- **It can't wait**: returning `Pending` (or having a `Poll` handler) is an error.
- Errors say what it was called on: *"Pop on '_list': Pop on an empty array."*
- `Call.bResultUsed` says whether the script uses the command's result (`_x = _list Pop();`) or threw it away on a line of its own (`_list Pop();`, for a Discardable command): `Pop` uses it to refuse to hand back a `nil` element, which is fine to throw away. Every command's code can read it.

### Commands with a block
A command can take a **block** of statements of its own, and other commands can **belong** to that block:

```
@john Speech(0, 1)
{
	Line(TEXT_INV("Hello World!"));
	if (metBefore)
	{
		Line(TEXT_INV("Good to see you again."));
	}
	Line(TEXT_INV("I'm talking! I'm really talking!"));
}
```

`Speech` and `Line` here are a game's commands; the plugin has none of this kind. What a block command does with its block is up to it: play each line as the script reaches it, play only the first, or gather them all and choose one at the closing brace.

- **The block follows the call** the way a block follows an `if (...)`: the `{` on the call's line or on the next. The call, up to its `)`, must be on one line, and is the statement's node; there's no `;`.
- **Which commands take a block is part of their signature** (`.Block()`). Calling one without a block (`Speech(0, 1);`) is a compile error, and so is a block after any other call: *"'Plain' doesn't take a block, so it can't be followed by '{'."*
- **A command that belongs to a block** (`.Inside(TEXT("Speech"))`) can only be called there: *"'Line' can only be used in the block of 'Speech', like 'Speech(...) { Line(...); }'."* It must be written **directly** in the block, at any depth of `if`, loop, `switch` or `sequence`, but not in another block command's block inside it, not in a `spawn` block inside it, and not in a function the block calls: *"'Line' must be written directly in the block of 'Speech', not in the block of 'Other'."*
- **A command can also belong to a block only where it's written in one** (`.Inside(TEXT("Speech"), /*bOptional*/ true)`): written directly in a `Speech` block (by the same rule), it belongs to that block as above; anywhere else (the top level, a function, another block command's block, a `spawn` block) it's allowed too, and belongs to no block. Its handlers tell which by `Call.BlockState`, null when it's on its own. That's how `santa Say(...);` can be written on its own, and act as if it were in a speech of its own.
- **Anything can be in the block**: other statements, other commands, waiting, other block commands (each has a state of its own, below).
- **How it runs:**
  1. At the opening brace the command runs as any command does, with its target and arguments. It may pause the script.
  2. The statements in the block run. A command that belongs to the block can **end the block**: when it's done, the script goes straight to the closing brace, whatever statement it was in the middle of.
  3. At the closing brace the command's **close** handler runs. It may pause the script too.
- **Leaving the block early.** `return`, `break`, `continue` and `goto` can leave a block, and the close handler runs first, told that the block is being left early. `break` and `continue` mean what they always do: they act on the nearest loop, and pass through any blocks on the way out to it. A `break` in a loop that is itself inside the block leaves only that loop. `goto` can't jump **into** a block from outside it (the command that opens it wouldn't have run); inside one, it jumps freely.
- **A block command can't return a value or change its target** (`MutableTarget`), and a command that belongs to a block can't change its target. A condition (section 10) can't use a block command.
- **The block's state.** While a block is open it has one value, of any type, that its command and the commands that belong to it can read and change: `Call.BlockState`. It's nil when the block opens and thrown away after it closes. It's kept with the script's variables (it's a hidden local), so it's saved and loaded with them: keep in it only Bango values. A `spawn` block written in a block is a separate copy of the script, and for the copy the blocks around it aren't open.
- **Skipping a block, and running one later.** A block command can have its block **skipped** when the script reaches it: the script goes on after the block, and its close handler isn't called. And at its closing brace, a block command can **pick one of the skipped blocks** written directly in its own block: that block runs, its command's close handler runs at its end as usual, and then the script goes on after the block of the command that picked it. That's how a set of choices is written, each with what it leads to:
  ```
  @john Prompt()
  {
  	Option(TEXT("Who", "Who are you?"))
  	{
  		@john Speech(0, 1)
  		{
  			Line(TEXT("Name", "I'm John."));
  		}
  	}
  	if (hasKey)
  	{
  		Option(TEXT("Key", "I found your key."))
  		{
  			hasKey = false;
  		}
  	}
  	Option(TEXT("Bye", "Goodbye."))
  	{
  	}
  }
  ```
  Each `Option` the script reaches tells the prompt about itself and has its block skipped; at the closing brace `Prompt` waits for the player and picks one. Which options there are is settled when the script reaches the closing brace: an `if` around one is checked on the way there, once. A conversation that comes back to the same choices is a loop around the prompt, with `break;` in the option that ends it. Leaving a picked block early (`break`, `return`) closes it, as leaving any block does; the block of the command that picked it has already been closed, and isn't closed again.
- **When the script stops for good** (it fails, or is terminated) while a block is open, the close handler doesn't run: the block command's **abandoned** handler does, for each open block, innermost first. A command the script was waiting on is told the same way, block or no block. This also happens to every running script **when its world ends** (the level is left or the game quits), on **Load Bango State** (before the save's scripts are made) and on **Reset Bango State**, since each of those terminates them all: an abandoned handler must cope with actors and widgets that are already gone, or going.
- **In the graph** a block command is its command's node, with the same fields as any command's, and two outputs: **Then**, what follows the block, and under it **Body**, which leads to the statements in its block. The statements in the block are nodes of their own, wired from Body one after another; a command that belongs to the block is an ordinary command node there. A block with nothing in it has nothing wired to Body. In the node menu, a command that takes a block makes this kind of node. (Drawing a whole block as one node with a row per statement isn't there yet.)

In C++:

```cpp
FBangoCommand Speech;
Speech.Signature = FBangoCommandSignature::Make(TEXT("Speech"))
	.Target(FBangoType::Entity()).Param(TEXT("Mood"), FBangoType::Int()).Param(TEXT("Mode"), FBangoType::Int())
	.Block();
Speech.Start = [](FBangoCommandCall& Call)
{
	// The opening brace. What the lines and the close need goes in the state: here, the mode and a count of lines.
	*Call.BlockState = FBangoValue::MakeArray(FBangoType::Int(), { Call.Args[1], FBangoValue::MakeInt(0) });
	return EBangoCommandResult::Done;
};
Speech.Close = [](FBangoCommandCall& Call)
{
	// The closing brace, or (Call.bLeftEarly) the script leaving the block early. No target or arguments here.
	return EBangoCommandResult::Done;
};

FBangoCommand Line;
Line.Signature = FBangoCommandSignature::Make(TEXT("Line")).Param(TEXT("Text"), FBangoType::Text()).Inside(TEXT("Speech"));
Line.Start = [](FBangoCommandCall& Call)
{
	// Call.BlockState is the Speech block's state. To end the block after this line:
	Call.EndBlock();
	return EBangoCommandResult::Done;
};
```

- `Start` (and `Poll`, while it waits) of a block command, and of a command that belongs to a block, has `Call.BlockState`: a pointer to the state, good for that one call only. It's null for any other command.
- `Close` is optional: without it nothing happens at the closing brace. It has `Call.BlockState` and `Call.bLeftEarly`, and no target or arguments. If it returns `Pending`, the command's `Poll` is called until it's done, with `Call.bClosing` true (it's false while `Poll` is waiting on `Start`), so one `Poll` serves both.
- `Call.EndBlock()` can be called from `Start` or `Poll` of a command that belongs to a block, or of the block command itself (its block's statements are then passed over, and its close runs). From a command that's in no block (including an optional one written on its own), the script stops with an error.
- `.Inside(Name, true)` (`FBangoCommandSignature::bInsideOptional`): the command may be in no block, as above. On its own, `Call.BlockState` is null, and for one that takes a block of its own as well, so is `Call.OuterBlockState`.
- `Call.SkipBlock()`, from a block command's `Start` (or `Poll` while it waits on `Start`): its block is skipped, and not closed.
- `Call.BlockNumber` is a block command's own block, in `Start`, `Poll` and `Close`. A command that belongs to a block and takes one of its own (`.Inside(TEXT("Prompt")).Block()`, like `Option`) also has `Call.OuterBlockState` in `Start` and `Poll`: the state of the block it's written in, where it puts its number for that block's command to find. (`Call.BlockState` is its own block's.)
- `Call.RunBlock(Number)`, from `Close` (or `Poll` while it waits on `Close`) at the closing brace: the block with that number runs. It must be a block written directly in this command's block, and skipped; otherwise, or if the script is leaving the block early (`Call.bLeftEarly`), the script stops with an error.
- `FBangoCommand::Abandoned` is a fourth handler, optional, for any command: it runs when the script stops for good while it was waiting on the command (`Call.LatentState` is what `Poll` would have had), or, for a block command, while its block was open (`Call.bBlockAbandoned` is then true, and `Call.BlockState` is the block's). A block command whose close was being waited on is told both ways. What it returns is ignored, and it mustn't start or stop scripts. A command that itself returned `Failed` isn't told.
- `Call.FindOpenBlock(TEXT("Name"))`, from any handler of any command (`Start`, `Poll`, `Close`, `Abandoned`): the state of the nearest open block of the block command named, in this running script, or null if none is open. Unlike `Inside`, it isn't about where the command is written: it counts blocks opened by the callers of the function the command is in, innermost first (the function on top first, then its callers). It's read only, and good for that call only, like `BlockState`. A `spawn` block's copy and another script (`Exec`) have none of this script's blocks open; a block that has picked one of its blocks (`RunBlock`) is closed, so it isn't found; and in `Abandoned`, the blocks around the one being told are still open, the ones inside it already told. That's how a command that can be anywhere belongs to the block around it: a speech, in a function or not, to the conversation it's in.
- `FBangoCommandTable::Add` refuses a block command that returns a value, a `Close` handler on a command without `.Block()`, and `MutableTarget` with either.

### Commands with entries
A block command can take **entries**: its block is then a list of entries, one per line, and nothing else, as a `switch` holds only its cases. **An entry is one command call**, with a **slot number**, an **ID**, and maybe a jump, a condition and flags. Each slot's **candidate** is its first eligible entry, and **the command chooses which entries run**, and in what order: each slot's candidate in turn, the first, one at random, or every slot's candidate shown as a prompt.

```
label main;

Prompts()
{
	01 ID:000056 guybrush Say("Hi. I'm Guybrush Threepwood, ghost-busting stud.") -> say_ghostbuster if (!metWally) <once>;
	01 ID:123457 guybrush Say("Did I mention that I'm Guybrush the ghost-busting stud?") -> say_ghostbuster if (!metWally);
	02 ID:123458 guybrush Say("My name's Guybrush. Who are you?") -> say_whoAreYou if (!metWally);
	03 ID:123459 guybrush Say("Whoah - did you see that? The sun just blinked!") -> sun_blinked if (chatCount > 2) <showOnce>;
	04 ID:123460 guybrush Say("Well, goodbye.");
}
```

The first time, slot 1 offers line 56; once it's been picked, slot 1 offers 123457 from then on. Slot 3 is offered only the first time it can be (`<showOnce>` is a flag `Prompts` declares, below). `Prompts`, `Speech` and `Say` here are a game's commands (BangoYap's); the plugin has none that take entries.

- **An entry line** is, in this order: the slot number, `ID:` and the entry's ID, the command (with its target, if it takes one), then optionally `-> label`, `if (condition)` and flags, one in each `<` `>`, then `;`:
  `<slot> ID:<number> [target] Command(args) [-> label] [if (condition)] [<flag>] ...;`
  The line must fit on one line. A `//` comment after it is fine. Its `//@` metadata is its command's node's (the graph editor writes it there).
- **Numbers are decimal.** Leading zeros only line things up: `01` is 1 and `000056` is 56 (in every number in Bango, not only here).
- **Slots** are written in **increasing order**: entries that share a slot sit together, and there can be gaps (1, 2, 5). Out of order is a compile error (v0.245; a parse error until then, so a script with it still reads, and its graph opens): *"Slot 1 comes after slot 3. Write a block's entries in increasing slot order, with entries that share a slot together."*
- **The ID** (`ID:56`, `ID: -4`) is an integer, **unique in the file**, by value (`ID:56` and `ID:000056` clash): *"The ID 5 is already the ID of the entry on line 3. Every entry needs an ID of its own."* IDs are meant to be **unique across the project**: the graph editor gives a new entry the next free ID, written with 6 digits. The ID is the entry's identity: what's used up is kept by it, so editing, moving or reordering entries never re-arms or swaps them (changing an ID re-arms the entry).
  - **On its line, `ID` is the number**, like a define that lasts for the line: `01 ID:42 Line(ID + 1) if (ID == 42);`. Anywhere else, `ID` is an ordinary name.
  - **The command gets it as its first argument** (unless its entries are keyed by their text, below): an entry's command takes an `int` first, and the line writes the rest (`Say("Hi.")` calls `Say(56, "Hi.")`). A command without an `int` first can't be an entry's command: *"'Flag' can't be an entry's command: an entry's command takes the entry's ID as its first parameter, an int, and 'Flag' doesn't."* Writing the ID in the parentheses too is one argument too many.
- **The command** is one call and nothing else: an assignment, an `if` or anything else is an error (*"An entry of 'Talk' is one command call and nothing else, like 'guybrush Say("Hi.")'. Use '-> label' to go on to more."*), and so is a block on it (*"... it can't have a block."*) or a command that takes one. An entry with **no command yet** (`01 ID:000057;`, as a new entry in the graph editor has) reads, but doesn't compile: *"Entry 57 has no command yet..."*
- **Entries keyed by their text.** A command can take its entry's ID from its line's text key instead (`.EntryIdFromTextKey`, below), for a line whose text already has an ID that's unique and stable, like a dialogue line's key, which its voice-over is found by:
  ```
  Prompts()
  {
  	01 @guybrush Say(TEXT("EWB702", "Did I mention that I'm Guybrush the ghost-busting stud?")) -> first_uhHuh if (askedAboutBigWhoop);
  	01 @guybrush Say(TEXT("HAA564", "Hi. I'm Guybrush Threepwood, ghost-busting stud.")) -> first_uhHuh if (!askedAboutBigWhoop);
  	04 @guybrush Say(TEXT("YKD584", "Nice place you have here. Well, goodbye.")) -> first_goodBye;
  }
  ```
  - Its entry line has **no `ID:`**: `<slot> [target] Command(args) [-> label] [if (condition)] [<flag>] ...;`. Writing one is an error (*"An entry of 'Say' has no 'ID:': its ID is its line's text key (the key of its 'Text'). Take out 'ID:3'."*), and so is leaving it out for any other command (*"Expected 'ID:' and the entry's ID after its slot number..."*).
  - **Its ID is the key** (not the namespace): the argument given for the named parameter must be a keyed text written out, `TEXT("EWB702", "...")` or `TEXT_NS(...)`, or `FormatText` of one (v0.205), whose ID is its pattern's key: `01 @hojo Say(FormatText(TEXT("UXA010", "You have {0} coins."), _coins));` is entry `UXA010`. `TEXT_INV` (formatted or not), a variable, any other call or nil is an error on that entry (*"An entry's line needs a keyed text for 'Text' of 'Say', like TEXT("EWB702", "...") or FormatText(TEXT("EWB702", "... {0}"), ...): its key is the entry's ID."*).
  - **The command isn't given an ID**: its parameters are all its own (`Say(Text, Mood)`, not `Say(ID, Text, Mood)`), and `ID` on its line is an ordinary name.
  - **Keys are unique in the file** (*"The key 'EWB702' is already the ID of the entry on line 3..."*) and meant to be across the project, whatever their namespace (the project-wide check, below, reports them). Keys that differ only in case count as the same.
  - What's used up is kept by the key: changing a line's key re-arms it, as changing an `ID:` does. A key never shares what's kept with a number (`"56"` and `ID:56` are two).
  - Outside entries, the command is an ordinary one: `Say(TEXT_INV("Okeydokey."))` on its own needs no key.
  - In one block, entries keyed by their text and entries with `ID:` can sit together, each as its command is.
- **`-> label`**: after the entry's command, **the block closes** (its close runs as at its closing brace, not as leaving early), then the script **goes to the label**, by `goto`'s rules (section 8). Only a label can follow `->`. Without one, the command decides what's next, and when the block is done, the script goes on after it. `->` anywhere else is an error.
- **`if (condition)`** is a `bool`. An entry without one always passes.
- **Flags**, each in its own `<` `>`: `<once>`, `<fallback>` and `<tailOnly>` (v0.251), which every entry can have, and any the block command declares (v0.171), like a prompt's `<showOnce>`. A flag the command doesn't declare (*"'twice' isn't a flag of 'Talk' entries. Its entries' flags are once, fallback, tailOnly."*), a repeated one, an empty `<>`, and a flag with one it excludes (*"An entry of 'Prompts' can't be both <showOnce> and <once>: keep one of them."*) are errors.
  - **`<once>`**: the entry is **used up when it runs**.
  - **A flag of the command's own** means what the command says it does: the plugin keeps it and tells the command (`Call.IsEntryFlagSet`), and the command can use the entry up (`Call.UseUpEntry`). BangoYap's `Prompts` has `<showOnce>`: used up when it's shown.
  - **Used up** (a `<once>` that ran, or one the command used up) **counts from the block's next opening**: while the block is open, a used-up entry stays as it was, so a shown option doesn't vanish from under the player, and a picked one isn't swapped out before its `->`. In the example, the prompt opens again after each `goto main`, and slot 1 moves on then.
  - What's used up is **kept per actor** (the script's owner, as persistent variables are) **and entry ID**, in the globals' persistent part: saved and loaded with the game, kept between levels, shared by spawned copies, and cleared with the globals (Reset Bango State). Only used-up entries take any room. Taking `<once>` away re-arms an entry that ran; one the command used up stays used up.
  - **`<fallback>`**: the entry is eligible **only when no other entry of the block is**, and nothing in the block has run since it opened: a prompt's "I've nothing left to ask" once every question is used up. Fallbacks make up the **block's last slot**, which holds only fallbacks (*"A fallback entry goes in the block's last slot, with only other fallbacks..."*). A fallback can be `<once>` too, or have the command's own flags. Watched, it comes and goes as the other entries do.
  - **`<tailOnly>`** (v0.251), fallback's opposite: the entry is eligible **only when an entry above it in the block is eligible, or has run since the block opened**: a prompt's "Anything else?" that's only worth showing under a real question. "Above" is every entry written before it in the block, whatever its slot (one sharing its slot counts), and an eligible tailOnly above counts as any other. An entry above **counts while it's eligible** (its condition passed and it isn't used up: whether the command goes on to run or show it is the command's business), and **from when it runs** until the block closes, so in a block that runs its entries in turn and checks them again, the tailOnly stays in once something above it has run, even if that entry passes no longer. Entries under it never count. A tailOnly **can't be the block's first entry** (not counting disabled ones), since it could never run (*"A tailOnly entry is eligible only when an entry above it in its block is, but this is the block's first entry, so it could never run. Put an entry above it, or take <tailOnly> off."*), and **can't be a fallback too** (*"An entry can't be both <fallback> and <tailOnly>: ... Keep one of them."*); both are compile errors. It can be `<once>` too, or have the command's own flags, and it doesn't keep a fallback out any more than the entry above it already does. Watched, it comes and goes with the entries above it.
- **The block holds entries only.** Anything else directly in it is an error: *"The block of 'Prompts' holds entries only, one per line: a slot number, the entry's ID, and one command, like '01 ID:000056 guybrush Say("Hi.");'. Found ..."* `//@` metadata between entries, or on the closing brace's line, is an error. A block with no entries is allowed.
- **A disabled entry** (`/*` and `*/` around whole entry lines) is left out: its condition isn't worked out, the command isn't told of it, and the others are numbered without it. Its ID still counts.
- **Which kind of block**: a block that starts with a number (after any `/*`) is an entry list; any other is an ordinary block. A command that takes entries must be given an entry list, unless it takes them optionally, when an ordinary block works as for any block command (`Speech() { santa Say(...); }`). Entries for a command that doesn't take them are an error (*"'Plain' doesn't take entries, so its block is ordinary statements."*).
- **When the block opens**, the command's target and arguments are worked out, then every entry's condition, in order, once each (then, for a command that reads them, every entry's arguments, below), then the command runs. A condition **must answer at once**, as a `waitUntil`'s must (section 8). A condition that reads a **global that isn't set up yet** is unknown, and an unknown condition **doesn't pass** (no error); `if (doorOpen || leverPulled)` passes as soon as either is true. Any other error stops the script as anywhere.
- **Eligible and candidates**: an entry is **eligible** if its condition passed and it isn't used up (a fallback or a tailOnly, as above). **Each slot's candidate** is its first eligible entry; a slot with none is empty. **Slot 0 is different** (v0.241): each of its entries is a slot of its own, so every eligible one is a candidate (a command that runs each slot's candidate runs them all, in order; one that shows them, shows them all). It's still the first slot, as the lowest number; `GetSlotNumber` gives 0 for each. Re-checks and watching (below) work these out again.
- **Nothing is checked again by itself**, unless the command asks, or watches the entries (below). A condition is run each time it's checked, so it should be a question.
- **In the graph** a command with entries is its command's node, with its fields (its first output, beside them, is **Then**), then **a row per entry**. Unless the command has a decorator of its own (section 15), BangoScripts draws the rows:
  - On its first line, the entry's **slot** (typed: a whole number, any; slots out of order go in, and compiling reports them on the row, v0.245; Enter puts it in and moves on to the next entry's slot box, its number selected, v0.182), its **ID** (faint, *ID:000056*, or its key for an entry keyed by its text; it can be selected and copied, not typed), and its **command**, as written, without the ID (typed: one call, `guybrush Say("Hi.")`; Enter or leaving the box puts it in, and emptying it takes the command out). A command with a compile error is red, its tooltip saying why.
  - On its second line, **if** and the condition's box (empty, *Always*, for none), the **jump tag** (v0.185: as a Then pin's, `SBangoJumpTag`: a faint grey pill when empty, `→ name` when the entry jumps, red if there's no such label; click it and type a label's name), and the flags' toggles, each an icon, bright when on and dim when off, its name in its tooltip (v0.169): **once** (a play triangle and a 1), then **each flag the command declares** (v0.171: its icon, or its label if it has none; turning one on turns off those it excludes, and those that exclude it), then **tail only** (v0.251: an arrow coming down from a tray above; turning it on turns fallback off, and the other way round; red on the block's first entry), then **fallback** (an arrow landing in a tray; it turns on anywhere, and compiling reports a fallback that isn't in the last slot, after the others, in a slot of its own, v0.245).
  - The entry's command isn't a node of its own: it's drawn in the row (its node's `//@` metadata is kept on the entry's line). Its fields are its arguments as written: the ID (its first parameter) isn't one, since the entry line gives it (v0.158). An entry whose output is wired to anything else (nodes that aren't one command, written in the text so) is drawn with its pin, saying so; it can't be written back until it's one command.
  - The row's controls (at the node's left while it's selected) drag it (to another place, another node of the same command, the bare graph, or the trash) and disable it. **+ Add Entry** under the rows adds one in the next slot, with a new ID. Right-clicking a row: **Insert Entry Above** / **Below** (a new entry sharing the slot of the one above it, or below, first) and **Delete Entry**. Moving an entry moves its command, ID, jump, condition and flags. Within its node, the slot numbers stay with the places, so their order stays right; to another node (or out to a new one), it keeps its own slot number (v0.245), and if that's out of order there, compiling says so.
  - **A new entry's ID** is the next after the highest in the project's Bango Script assets (loaded ones as they are, others as last saved) and the graph. A new entry of a command whose entries all hold commands keyed by their text has none (`01;` until its command is given). An entry follows its command: given one keyed by its text, it loses its `ID:`; given another, it gets a new ID if it has none. Its command is refused without a keyed text there, as the compiler would.
  - **While the debugger follows** a copy of the script with the block open (also while its command waits in its `Start`, as a prompt does), the rows of entries that aren't eligible are dimmed, and the running entry's row is outlined.
- **Entry IDs across the project**: saving a Bango Script asset (or Validate Assets) checks its entry IDs against every other Bango Script asset's, and an ID used twice in it, or also elsewhere, is an error naming where (*"Bango: entry ID 56 (line 3 of /Game/Quests/Intro) is also used in /Game/Quests/Shop (line 12). Entry IDs are unique across the project..."*). The keys of entries keyed by their text are checked the same way (*"Bango: entry key EWB702 (line 3 of /Game/Quests/Intro) is also used in /Game/Quests/Shop (line 12)..."*), with the commands registered when it's checked. Inline scripts aren't checked.
- **In the text editor**, an entry line's `ID:` and flags (`<once>`, `<fallback>`, `<tailOnly>`, the command's own) are coloured as keywords, `->` as `goto` is, and the label after it as a label.

In C++:

```cpp
FBangoCommand Speech;
Speech.Signature = FBangoCommandSignature::Make(TEXT("Speech")).Param(TEXT("Mode"), FBangoType::Int())
	.Block().Entries(/*bOptional*/ true)      // an entry list, or an ordinary block
	.EntriesHold({ TEXT("Say") });
Speech.Start = [](FBangoCommandCall& Call)
{
	// Run all: each slot's candidate in turn (without one, the block goes straight on to its close).
	for (int32 Slot = 0; Slot < Call.GetSlotCount(); ++Slot)
	{
		if (Call.GetSlotCandidate(Slot) >= 0)
		{
			Call.RunEntry(Call.GetSlotCandidate(Slot));
			break;
		}
	}
	return EBangoCommandResult::Done;
};

FBangoCommand Say;
Say.Signature = FBangoCommandSignature::Make(TEXT("Say")).Target(FBangoType::Entity())
	.Param(TEXT("ID"), FBangoType::Int()).Param(TEXT("Line"), FBangoType::Text())
	.OnlyInEntriesOf({ TEXT("Prompts"), TEXT("Speech") });
```

- `.Entries(bOptional)` (`FBangoCommandSignature::bEntries`, `bEntriesOptional`) needs `.Block()`.
- `.EntriesHold({ ... })` (`EntriesHoldCommands`; or one name) names the commands an entry may be; any other is an error (*"An entry of 'Pick' is a Line, TLine or Only call, but this is 'Talk'."*). Without it, any command that takes an `int` first and no block.
- `.ReadsEntryArgs()` (`bReadsEntryArgs`), with `.Entries()`: every enabled entry's target and arguments are **worked out when the block opens**, after the conditions (not on a re-check), whether it passed or not, so the command can read them: `Call.GetEntryTarget(i)` (null if its command takes no target) and `Call.GetEntryArgs(i)` (the ID first), as `FBangoValue`s. **When the entry runs, its command gets those same values**: they aren't worked out again, so what a prompt showed is what's said. One that can't be worked out (a nil local) stops the script then. Its commands' parameters must each have a type (no type parameters or extra values).
- `.OnlyInEntriesOf({ ... })` (`EntryOnlyOf`): the command is only for entries of those block commands; anywhere else it's an error: *"'Say' is only for an entry of Prompts or Speech, like '01 ID:000056 guybrush Say(...);' in its block."* Its first parameter must be an `int` (unless its entries are keyed by their text), and it can't take a block.
- `.EntryIdFromTextKey(TEXT("Text"))` (`EntryIdTextParam`): as an entry's command, its entry's ID is the key of the keyed text given for that parameter, a `text` one (Entries keyed by their text, above). It can't take a block.
- In `Start`, `EntryEnded`, `Close` and their `Poll`:
  - `Call.HasEntries()` (false for an ordinary block), `GetEntryCount()`;
  - per entry: `EntryPassed(i)`, `EntryHasCondition(i)`, `IsEntryUsedUp(i)` (when the block opened), `IsEntryEligible(i)`, `IsEntryOnce(i)`, `IsEntryFallback(i)`, `IsEntryTailOnly(i)` (v0.251), `IsEntryFlagSet(i, Name)` (a flag of the command's own, v0.171), `GetEntrySlot(i)` (an index, 0 to `GetSlotCount() - 1`), `GetEntryId(i)` (0 for an entry keyed by its text), `GetEntryKey(i)` (its ID as text, whichever kind: its key, or its number, `"56"`);
  - per slot: `GetSlotCount()`, `GetSlotNumber(s)` (as written), `GetSlotCandidate(s)` (-1 if empty), `IsFallbackSlot(s)`.
- `Call.RunEntry(i)`, from `Start` or `EntryEnded` (or `Poll` while waiting on one) returning `Done`: entry `i`'s command runs, **eligible or not**, and uses it up if it's `<once>`. Then, with a `->`, the block closes and the script jumps; without, `EntryEnded` is called. Without `RunEntry` the block goes on to its close. An entry can be run more than once. One the block doesn't have stops the script with an error; so does one from a command that isn't the block's own, and one from `Close` (*"... can't run entry 0 from its close: its entries are over..."*).
- `Call.UseUpEntry(i)` (v0.171; was `EntryShown`): uses entry `i` up, as a `<once>` entry is when it runs (from the block's next opening). For a flag of the command's own: a prompt calls it for an entry with `<showOnce>` when it shows it.
- `.EntryFlag(Name, Label, ToolTip, IconStyle, IconBrush, Excludes)` (`FBangoCommandSignature::EntryFlags`, `FBangoEntryFlagInfo`; v0.171), with `.Entries()`: a flag its entries may have, `<Name>`. `Excludes` names the flags it can't be with (`once`, `fallback`, or another of its own; both ways). The label, tooltip and icon (a brush by name in a Slate style set) are for the graph editor's toggle. At most 32; `FBangoCommandTable::Add` refuses one without `.Entries()`, one named `once` or `fallback` or that isn't a name, one declared twice, and one that excludes a flag it doesn't know.
  ```cpp
  Prompts.Signature = ...Entries()
  	.EntryFlag(TEXT("showOnce"), INVTEXT("Show once"), INVTEXT("<showOnce>: used up when it's shown."),
  		TEXT("BangoYapEditorStyle"), TEXT("BangoYap.Flag.ShowOnce"), { TEXT("once") });
  // When it shows entry i:
  if (Call.IsEntryFlagSet(i, TEXT("showOnce"))) { Call.UseUpEntry(i); }
  ```
- `FBangoCommand::EntryEnded` is called at the end of each entry it ran (without a `->`), with `Call.EntryNumber` (and `Call.bEntryEnding` in its `Poll`). It may `RunEntry` again, or return `Done` without one, and the block closes. It may return `Pending`. Without an `EntryEnded` handler, the block closes after the first entry it runs.
- `Call.RecheckEntries()`, from `Start`, `EntryEnded` or `Close` (or their `Poll`), which must then return `Pending`: every entry's condition is worked out again before the next `Poll`, which sees the new answers (and candidates), and `Call.bEntriesChanged` if any entry's passing or eligibility changed. From `Start`, `EntryEnded` or `Close`, that `Poll` comes straight away, in the same frame.
- `Call.WatchEntries(true)` (and `false`): while on, whenever the command waits (its `Start`, `EntryEnded` or `Close` returned `Pending`), its entries are checked again by `waitUntil`'s rules before each `Poll`: when a global they read changes, and every frame if one calls a command that isn't pure or a Blueprint function. `Poll` then has `bEntriesChanged`, with the new answers and candidates, so a prompt can show a slot's new candidate; they're brought up to date before `Poll` is called, so the command can check that a picked option is still its slot's candidate. It stays on until it's turned off or the block closes.
- `Call.BlockEntryNumber`: for a command that belongs to a block (`Inside`), the entry of that block it's written in, or -1.
- **Saving:** which entries passed and are eligible, which is running, whether they're watched, and the worked-out arguments are kept with the block (hidden locals), so a game saved while a prompt waits, or mid-entry, carries on; a watched block is checked again at its first poll after loading. What's used up is in the globals. Hot reload follows its rules for any block.
- **For the editor:** `Bango::FindEntryIds(Text, OutIds, OutLines)` reads the entry IDs in a script's text (without parsing it); `UBangoScriptAsset` keeps them in its asset registry tag `BangoEntryIds`, and `Bango::CollectProjectEntryIds` gathers every Bango Script asset's (`FBangoEntryIdUse`); the validator is `UBangoEntryIdValidator`. For entries keyed by their text: `Bango::FindEntryTextKeys(Source, Commands, OutKeys, OutLines)` (it parses the script), `Bango::FindEntryCommandTextKey` (one command's text), `Bango::GetEntryTextKey` (a parsed call's), the asset registry tag `BangoEntryKeys` and `Bango::CollectProjectEntryKeys` (`FBangoEntryKeyUse`). A decorator's context has each entry's `EntrySlots`, `EntryIds`, `EntryGotos`, `EntryFlags` (with `Bango::GraphEntryKeyed` for an entry keyed by its text) and `EntryKeys` (its key, if it's keyed and has one), with `SetEntrySlot`, `SetEntryGoto` and `SetEntryFlag`; `Bango::FindNodeDecoratorFor` gives a command with entries BangoScripts' rows when it has no decorator; `FBangoEntryHold::bAnyCommand` is for a command whose entries may be any command.
- `FBangoCommandTable::Add` refuses `.Entries()` without `.Block()`, `.EntriesHold` without `.Entries()` (or with a command with no name), `.ReadsEntryArgs()` without `.Entries()`, `.OnlyInEntriesOf` on a command without an `int` first (and not keyed by its text) or with a block, `.EntryIdFromTextKey` naming no `text` parameter, or on a command with a block, and an `EntryEnded` handler on a command without `.Entries()`.

### Unique IDs

`Once(UID)` (v0.201) is true the first time it runs, and false every time after:
```
if (Once(482913))
{
	@wally Say("First time here? Mind the ghosts.");
}
```
- **The UID** is its first argument: a whole number **written in the call** (`Once(482913)`, `Once(-7)`, `Once(000056)` is 56). A variable, a define, a sum or anything else is a compile error: *"'Once' takes a UID first, which must be a whole number written in the call, like Once(482913), so it can be checked as unique across the project."*
- **Unique in the file**, by value: *"The UID 482913 is already used by Once on line 3. Every UID is unique: give this call a new one."* **And across the project**: saving a Bango Script asset (or Validate Assets) checks its UIDs against every other Bango Script asset's (loaded ones as they are, others as last saved), disabled code and disconnected chains included, and one used twice is an error naming where (*"Bango: UID 482913 (line 3 of /Game/Quests/Intro) is also used in /Game/Quests/Shop (line 12)..."*). Inline scripts aren't checked. UIDs are checked only against UIDs, not against entry IDs (section 7, Commands with entries), and are kept apart from them.
- **What's remembered is kept per actor** (the script's owner, as persistent variables and used-up entries are) **and UID**, in the globals' persistent part: saved and loaded with the game, kept between levels, shared by spawned copies, and cleared with the globals (Reset Bango State). Two actors running the same script each get their own first time. A script with no owner (the level start script) has one of its own. Changing a UID re-arms it.
- It isn't **pure**: a `waitUntil` that calls it checks it every frame, and its first check uses it up. Its value must be used (it's a condition, not a line of its own).
- **In the graph editor**, the node menu's **If Once** (Flow Control) adds an If on `Once(...)` with a **random 6-digit UID** (100000 to 999999) that no script in the project (as saved, or as it is if loaded) and no node in the graph uses. Typing `Once()` (nothing between the parentheses) into a node's field, condition or entry gives it such a UID as it's put in. **Pasting or duplicating** nodes gives each `Once(...)` in them a new UID, so copies never share one. A UID can be typed over by hand; a repeat is reported as above.
- **In the text editor**, the right-click menu's **Insert New Once UID** types a random free 6-digit UID at the cursor.
- **Other commands can take a UID** (`.UniqueId()`, below): the same rules hold for all of them together, as one set of UIDs.

**Registering one:** `.UniqueId()`: the command's first parameter, an `int`, is its UID, with every rule above. In `Start`, `Call.IsUniqueIdUsedUp()` says whether the call's UID has been used up for the script's owner, and `Call.UseUpUniqueId()` uses it up (false if there are no globals to keep it in); `Call.UniqueId` is the UID. `FBangoCommandTable::Add` refuses `.UniqueId()` on a command whose first parameter isn't an `int`, or with `.Entries()`, `.OnlyInEntriesOf` or `.EntryIdFromTextKey` (entries have IDs of their own), and the compiler refuses one as an entry's command. **For the editor:** `Bango::FindUniqueIds(Text, Commands, OutIds, OutLines)` reads the UIDs in a script's text (without parsing it); `Bango::FillUniqueIds` fills in or replaces them; `UBangoScriptAsset` keeps them in its asset registry tag `BangoUniqueIds`; `Bango::CollectProjectUniqueIds` gathers every Bango Script asset's (`FBangoUniqueIdUse`); `UBangoEntryIdValidator` checks them; `UBangoEdGraphNode::MakeRandomUniqueId` picks a free one.

### Unbroken runs and kept jumps
For commands that work together across statements: BangoYap's deferred prompts, where several `Prompts(DEFERRED) { ... }` blocks queue options that a later `RunQueuedPrompts()` shows. Nothing is written differently in scripts; it's all in the commands' C++.

**Unbroken runs** (v0.206): a stretch of a script that mustn't wait.
- A command declares the runs it may open: `.OpensUnbrokenRun(TEXT("Yap.Prompt"))`. A call opens one from a handler that returns Done (Start, or Poll), with `Call.OpenUnbrokenRun(Name)`, when it decides to (a deferred prompt does; an ordinary one, which waits for the player, doesn't). Opening a run the signature doesn't declare, or opening one and returning Pending, stops the script. Opening one that's open changes nothing: messages keep naming the call that opened it first.
- A command with `.ClosesUnbrokenRun(Name)` closes it as it's called, **before its Start runs**, so it may wait itself. Closing a run that isn't open does nothing. One command can't both open and close a run (`FBangoCommandTable::Add` refuses it).
- **While a run is open, the instance mustn't wait.** A command returning Pending (from Start, Poll, Close or EntryEnded: `Sleep`, a latent command, a block command), or a `waitUntil` that pauses, stops the script: *"'Say' (line 14) waits, but the unbroken run 'Yap.Prompt' is open: Prompts on line 12 opened it, and a command that closes it must come before anything waits."* It's checked as the script pauses, so branches, loops and function calls don't matter. So a run is never open while a script is paused, and never when the game is saved: runs aren't saved.
- **The script ending** with a run open (falling off its end, `return`, `done;`) is an error too: *"The script ended with the unbroken run 'Yap.Prompt' open: Prompts on line 12 opened it, but no command that closes it came."*
- Whenever the instance ends with a run open, for any reason (that error, any other, Abort, being stopped, Load or Reset Bango State, the world ending), the command that opened it is told: `FBangoCommand::UnbrokenRunEnded`, with `Call.InstanceId` and `Call.RunName`, so it can drop what it gathered. `.UnbrokenRunEnded` without `.OpensUnbrokenRun` is refused.
- Runs belong to one instance: a `spawn` copy or an `Exec`'d script starts with none, and a function call shares its caller's.

**Kept entry jumps and kept entries** (v0.206): an entry's `-> label` and its use-up, handed to a command that outlives the block.
- From a block command's own handlers, while its block is open: `Call.GetEntryJump(i)` is entry i's `-> label` as an `FBangoKeptJump` (`Label`, `Function`, `Line`; unset if it has none), and `Call.KeepEntry(i)` is the entry as an `FBangoKeptEntry` (what its used-up state is kept under: the owner, and its key or ID). Both are plain data: `ToValue()` makes a value to keep in command state (saved with it), and `FromValue` reads it back. Keeping them changes nothing about the block: an entry it runs still jumps when it ends.
- **Using a kept entry up:** `Call.UseUpKeptEntry(Kept, bAsRan)`, from any handler of any command, as the block's `UseUpEntry` (bAsRan false) or the entry running (bAsRan true, the default: it counts only while the entry has `<once>`) would have.
- **Taking a kept jump:** `Call.TakeJump(Jump)`, from Start or Poll of a command without a block that returns no value, when it returns Done: instead of carrying on, the script goes to the label, as `goto label;` written on that command's line would. The label is found by name, so a kept jump stays good through saving, loading and hot reload while the label is there. It's an error (naming both lines) to take one in another function than it was kept in, to a label that's gone, into a `for` or `forEach` loop or a spawn block the taker isn't in, out of a spawn block, to a label in a command's block that isn't open there, or **out of a command's block** that's open there (a kept jump closes nothing: take it inside that block). Into an `if`'s, `while`'s or `switch` case's block is fine, as for `goto`; a local the jump skips past just has its default value.
- **`.EntryJumpsKeptWhen(Param, Value)`:** a call whose argument for Param is written as Value (`Prompts(DEFERRED)`) keeps its entries' jumps. Only the graph uses this, to place labelled sections (section 12, Labelled sections); it's refused on a command without entries or without that parameter.

### Calling Blueprint functions (`call`)
`target call Name(args)` calls a Blueprint function of the target's actor, by reflection, without a C++ command for it:

```
@light call TurnOn();
@light call SetBrightness(0.4, true);
self call Reset();
float _b = @light call GetBrightness();
if (@door call IsLocked()) { ... }
```

- **Which functions:** any function the actor's class (or a parent) can call from Blueprint, a Blueprint function or a `BlueprintCallable` C++ one, that is:
  - in the category **`Bango`**, or under it (`Bango|Lights`). A function in another category can't be called: give the class a function in the Bango category that calls it. Unreal keeps function categories only in the editor, so **a packaged game doesn't check this**: a script calling anything else fails while it's made and tested in the editor.
  - **named exactly as written**, case-sensitive. A name with spaces or other characters Bango names can't have (`Toggle Light`) can't be called; the error says so, and suggests the right name when only the capitalisation (or such characters) differs.
  - not latent (it can't wait).
- **`call` is a keyword**, and needs a target: `call TurnOn();` is a compile error. The target is an entity (`@id`, a variable, `self`, `player`); it must stand for an actor or a component when the line runs (a component's own functions are called). `call` and the name must be on the target's line.
- **Arguments** go in order, one for each of the function's inputs, converted when it runs: `bool`; `int` (an integer, a byte or an enum); `float` (an int or a float, for a float or double); `string` (for a string or a name); `text` (or a string, for a text); `vector3` / `vector2` (for an `FVector` / `FVector2D`); and `entity` for an actor or a component (of the parameter's class; `nil` for none). The wrong number of arguments, or one that doesn't fit, stops the script with the function's signature.
- **Its result**, where one is needed, is the function's return value, or its only output (a Blueprint function's outputs). It's converted back the same way: an actor or a component becomes its entity (section 4, Entity IDs), `nil` for none. Its type is only known when it runs, like an undeclared global's (section 4): it's checked where it's used, so `bool _b = @light call GetCount();` stops the script. A function that returns nothing, or more than one value, can't be used where a value is needed; on a line of its own its result is ignored.
- The compiler only checks the syntax and the argument expressions: the function itself is found **when the line runs**, since a script doesn't know its target's class. A missing function, a wrong argument, or a function outside the Bango category stops the script with an error naming the actor and its class: *"'call TurnOff': @light (BP_Light) has no Blueprint function named 'TurnOff'."*
- It runs at once, like a command that doesn't wait.
- In the graph, a `call` is its own node, titled `call Name`, with the Target and one field per argument (Value 1, Value 2, ...).
- **In the editor**, a `call` whose target is known there is checked as it's typed: `self` in an inline script (its actor, or its Blueprint's defaults), or an `@name` that exactly one actor in the open level has. Its function must exist among that actor's Bango functions, with the right number of arguments, and return a value if one is used: *"@light (BP_Light) has no Bango function named 'TurnOff' (a Blueprint function in the category 'Bango')."* Its graph node then shows the function's parameters by name and type, and after `@light call ` autocomplete lists that actor's Bango functions with their signatures. A target that isn't known there (a variable, `player`, a name no actor in the open level has, or a script asset's `self`) is only checked when it runs. The open level stands in for the one the script runs in, so a script used in another level is checked against this one's actor of that name.

### Text formatting
Strings and texts use the same placeholders, Unreal's: `{0}`, `{1}`, ..., with a backtick escaping the next character (`` `{ `` is a literal `{`, ``` `` ``` a backtick). `%` is just a character.

- **Strings** (`WriteLog`, `Format`): described below.
- **Texts** (`FormatText`): filled by `FText::Format`, so translators can move them around: `FormatText(TEXT("Left", "{0} things left"), _count)`. Ints and floats are formatted as numbers for the current language, texts are inserted as they are, and anything else (strings, entities, arrays, bools) is inserted as it would be by `Format`, untranslated. A backtick escapes the next character (`` `{ `` is a literal `{`). Named placeholders like `{Name}` aren't supported: they're a compile error when the text is a literal, and stop the script otherwise. Unreal's plural and gender forms (`{0}|plural(one=thing,other=things)`) work, since they're part of the translated text.
- **A formatted text keeps its pattern** (v0.205): it changes language with the game, through copies, saving and loading, and it's still known by its pattern's key. In C++, `Bango::GetTextKey(Text, OutKey, OutNamespace)` gives that key (`UXA010` for `FormatText(TEXT("UXA010", "{0} coins"), 5)`), or a plain text's own; a command that finds things by a text's key (a line's voice-over, say) should use it, since Unreal's `FTextInspector::GetKey` gives no key for a formatted text. A text with no key (`TEXT_INV`, `ToText`, or formatted from one) gives none.

The rules for which placeholders need values below apply to both kinds.

`WriteLog` and `Format` replace `{0}`, `{1}`, ... in their text with the extra arguments, in one pass, with `FText::Format`'s rules: a backtick makes the next character literal, and anything else that isn't a numbered placeholder (`{Name}`, a `{` with no `}`) is shown as it is. Strings appear without quotes, entities as their name, arrays as `[1, 2]`. A `nil` value shows as `nil`.

Every placeholder needs a value. When the text is written as a literal (`WriteLog("{0} and {1}", _a);`, `_t = FormatText(TEXT("K", "{0} and {1}"), _a);`), a placeholder with no value after it is a **compile error**: *"This text uses {1}, but only 1 value comes after it."* This applies to any command marked `.WithPlaceholders()`, wherever the call is (`_s = Format("{0}", _a) + Format("{1}", _b);` fails on the second). When the text is worked out while the script runs (`WriteLog(_text, 1);`), a placeholder with no value stops the script. A `nil` value for a text placeholder stops the script too.

### Built-in commands

| Command | Effect |
|---|---|
| `WriteScreen(string Text, float Seconds?)` | Shows a message on screen for `Seconds` (none: the **Write Screen Seconds** setting, 5 by default), and writes it to the output log. Fails for a negative time. For testing and debugging, like Blueprint's Print String; text a game shows its players goes through the game's own commands. Without a game world, it only writes to the log. A localized text is shown with `WriteScreen(ToString(...))`, a formatted one with `WriteScreen(Format("...", ...))`. |
| `WriteLog(string Msg, ...)` | Writes text to the output log. |
| `Format(string Text, ...)` → `string` | Returns the formatted text. Also the way to turn numbers into strings. |
| `FormatText(text Text, ...)` → `text` | Returns the text with `{0}`, `{1}`, ... filled in, still translatable. |
| `ToText(string Value)` → `text` | The string as a text that isn't translated. |
| `ToString(text Value)` → `string` | The text in the current language. |
| `Sleep(float Time = optional)` | Pauses the script for `Time` seconds. `Sleep()` (no time) and `Sleep(0)` wait until the next frame. Negative times are an error. |
| `Random(float Min, float Max)` → `float` | A random number from Min to Max. |
| `RandomInt(int Min, int Max)` → `int` | A random int from Min to Max inclusive. |
| `Floor(float Value)` → `int` | Rounds down. A result outside the int range is an error. |
| `Round(float Value)` → `int` | Rounds to the nearest int (halves away from zero). A result outside the int range is an error. |
| `Min(number A, number B)` → `number` | The smaller of the two: an `int` if both are ints, otherwise a `float`. |
| `Max(number A, number B)` → `number` | The larger of the two: an `int` if both are ints, otherwise a `float`. |
| `Abs(number Value)` → `number` | The number without its sign: an `int` for an int, a `float` for a float. `Abs(-2147483647 - 1)` is an error, since 2147483648 doesn't fit in an int. |
| `Clamp(number Value, number Min, number Max)` → `number` | The value, kept from Min to Max: an `int` if all three are ints, otherwise a `float`. Min greater than Max is an error. |
| `Sin(float Rads)` → `float` | The sine of an angle in radians. |
| `Cos(float Rads)` → `float` | The cosine of an angle in radians. |
| `SinDegrees(float Degrees)` → `float` | The sine of an angle in degrees. |
| `CosDegrees(float Degrees)` → `float` | The cosine of an angle in degrees. |
| `Ceil(float Value)` → `int` | Rounds up. A result outside the int range is an error. |
| `Sign(number Value)` → `number` | -1 if the number is negative, 1 if it's positive, 0 if it's 0: an `int` for an int, a `float` for a float. |
| `Sqrt(float Value)` → `float` | The square root. A negative number is an error. |
| `Pow(float Base, float Exponent)` → `float` | The base raised to the power of the exponent: `Pow(2, 3)` is `8.0`. Always a float, since `Pow(2, -1)` is `0.5` and big powers don't fit an int. A negative base with an exponent that isn't a whole number, 0 to a negative power, and a result too large for a float are errors. |
| `Log(float Value, float Base = optional)` → `float` | The logarithm: the power the base must be raised to to give the value. The base is 10 if none is given: `Log(1000)` is `3.0`, `Log(8, 2)` is `3.0`. A value of 0 or less, and a base of 0 or less or of 1, are errors. (To write to the output log, use `WriteLog`.) |
| `Ln(float Value)` → `float` | The natural logarithm (base *e*). A value of 0 or less is an error. |
| `Lerp(A, B, float Alpha)` → the type of `A` and `B` | Blends from A to B: Alpha 0 gives A, 1 gives B, 0.5 halfway between. A and B are two floats (ints count as floats), two `vector2`s or two `vector3`s, and the result is the same: `Lerp(0, 10, 0.5)` is `5.0`, `Lerp(_from, [0, 0, 100], 0.5)` a `vector3`. Alpha isn't clamped, so 2 goes as far past B again, like Unreal's Lerp. |
| `MapRange(float Value, float InMin, float InMax, float OutMin, float OutMax)` → `float` | Where the value is from InMin to InMax, as the same place from OutMin to OutMax, kept in that range (Unreal's MapRangeClamped): `MapRange(_dist, 0, 1000, 1, 0)` is 1 up close and 0 from 1000 away. Either range can go down as well as up. InMin equal to InMax is an error. |
| `InterpTo(float Current, float Target, float Speed)` → `float` | One frame's step from Current towards Target, fast when far and slowing as it gets close (Unreal's FInterpTo, with this frame's `DeltaTime()`). Call it once a frame, after `Sleep()`: `_x = InterpTo(_x, 100, 2);`. A speed of 0 jumps straight to the target; a negative speed is an error. |
| `DeltaTime()` → `float` | How long the last frame took, in seconds (the world's delta time: it follows time dilation and is 0 while paused). Multiply a speed by it to move the same distance per second at any frame rate. |
| `Tan(float Rads)` → `float`, `TanDegrees(float Degrees)` → `float` | The tangent of an angle in radians, or in degrees. |
| `Asin(float Value)`, `Acos(float Value)` → `float` | The angle in radians whose sine, or cosine, is the value. The value must be from -1 to 1. `AsinDegrees` and `AcosDegrees` give the angle in degrees. |
| `Atan(float Value)` → `float` | The angle in radians whose tangent is the value. `AtanDegrees` gives degrees. |
| `Atan2(float Y, float X)` → `float` | The angle in radians of the direction (X, Y) from the X axis, from -pi to pi. Note that Y comes first, as in C++. `Atan2Degrees` gives degrees, from -180 to 180: the way to turn a direction into a facing angle. |
| `Pi()` → `float` | 3.14159..., half a turn in radians. |
| `RandomBool()` → `bool` | `true` or `false` at random, each half the time. |
| `Once(int UID)` → `bool` | True the first time it runs for the script's owner, false every time after; the UID is a number written in the call, unique across the project (section 7, Unique IDs). |
| `Chance(float Probability)` → `bool` | `true` at random, as often as the probability says: `if (Chance(0.3)) { ... }` runs 30% of the time. 0 is never and 1 is always; a probability outside 0 to 1 is an error. |
| `IsNearlyEqual(float A, float B, float Tolerance = optional)` → `bool` | True if the two numbers are at most the tolerance apart (0.0001 if none is given). Use it rather than `==` for floats that come out of math, since `0.1 + 0.2 == 0.3` is false. A negative tolerance is an error. |
| `Length(Vector)` → `float` | The length of a `vector2` or a `vector3`. |
| `Distance(A, B)` → `float` | The distance between two points: two `vector2`s or two `vector3`s. For two actors, use `DistanceTo`. |
| `Normalize(Vector)` → the vector's type | The `vector2` or `vector3` made 1 long, keeping its direction. `[0, 0, 0]` (or a vector too small to have a direction) is an error. |
| `Dot(A, B)` → `float` | The dot product of two `vector2`s or two `vector3`s. For two directions 1 long, it's 1 if they're the same, 0 at right angles and -1 if they're opposite. |
| `Cross(vector3 A, vector3 B)` → `vector3` | The cross product: a vector at right angles to both. |
| `Count(Value)` → `int` | How many slots an array has (`nil` ones included), parts a vector has (2 or 3), or characters a string has (UTF-16 units). Section 6. |
| `array Push(Value)`, `array InsertAt(Value, int Index)`, `array Pop()` → element, `array RemoveAt(int Index)` → element | The array commands: they change their target, an array, in place. Section 6. |
| `Exec(string Path, ...)` → `int` | Starts another script: the path is relative to this script's folder (`"Intro"`, `"../Shared/Greet"`) or a full asset path (`"/Game/Quests/Intro"`) (section 15). The extra values are its parameters, in order, checked as `Spawn` checks them. The new script runs on its own, alongside this one: it runs straight away until it first pauses (or ends), and then this script carries on from the `Exec`. Gives back the new script's id, which can be ignored (`Exec("Doors/OpenAll");` on its own line is fine). A script that can't be found, doesn't compile, or whose parameters don't fit stops this script with that error; an error the new script hits once it's running stops only it. A chain of more than 32 scripts each started by the one before, before it pauses (a script that runs `Exec` on itself straight away), is an error. The new script counts as this one's child, for `Abort`'s `Children`. Needs a game world. |
| `Abort(int Script = this script, bool Children = false)` | Stops the running script with this id (from `Exec` or `spawn`). With no id (or `nil`), stops this script, from anywhere, even in a function or a spawned copy: it stops as soon as the command returns. With `Children` true, also stops every script it started with `Exec` or `spawn` that's still running, and every script those started, and so on, even where the ones in between, or the one named, have already ended: `Abort(_alarm, true)`, or `Abort(nil, true)` for this script and everything it started. Does nothing for a script that has already ended (apart from its children, with `Children` true). Needs a game world. |
| `IsRunning(int Script)` → `bool` | True while the script with this id is running or waiting; false once it has ended, for any reason (finished, aborted, failed). Needs a game world. |
| `WaitFor(int Script)` | Waits until the script with this id has ended, for any reason. Carries on at once if it already has. Waiting for itself is an error. Needs a game world. |
| `Time()` → `float` | The world's time (`GetWorld()->GetTimeSeconds()`): seconds since the level started; stops while the game is paused. |
| `ToEntity(string Name)` → `entity` | The entity with this Bango ID name, for names that come from data (`ToEntity("john")` is the same as `@john`). A name that isn't letters, digits and `_` (or starts with a digit) is an error. |
| `entity SetPos(vector3 Pos)` | Moves the actor (as a teleport), or a scene component (its world location, as a teleport; its actor stays put). A **character** (`ACharacter`) stands on `Pos`: its feet, the bottom of its capsule, go there, so its middle goes a half height above. If the ground rises into the capsule's rounded bottom there (a slope, a step), it's lifted until it rests on it, by up to its half height: a sphere the capsule's width is swept down onto `Pos` against static collision (`WorldStatic`). With nothing under `Pos`, or something in the way above it, it's placed as on flat ground. |
| `GetPos(entity Entity)` → `vector3` | The actor's location, or a scene component's (world space). For a character, where its feet are (the bottom of its capsule), as `SetPos` takes it, so `_who SetPos(GetPos(_who));` doesn't move it. |
| `GetDir(entity Entity)` → `float` | The actor's (or scene component's) **compass bearing** in degrees, from 0 up to 360: its forward vector flattened onto the ground, as seen from above. 0 is the world's +X, 90 is +Y (clockwise from above), the same as an upright actor's yaw. An actor facing straight up or down has none, and stops the script with an error. |
| `entity SetDir(float Bearing)` | Turns the actor (or scene component) about the **world's up axis** to face `Bearing`, a compass bearing in degrees (as `GetDir` gives; any number, so 450 is 90), the short way round from its bearing now. Its tilt (pitch and roll) is kept. A pawn that turns with its controller (`Use Controller Rotation Yaw`, as the player's usually does) has its controller turned too, so it isn't turned back. Errors like `GetDir` for an actor facing straight up or down. |
| `GetVelocity(entity Entity) -> vector3` | The actor's velocity, in cm per second, in world space, read from what `SetVelocity` sets: its character movement's, its physics-simulating root's, or its movement component's. Any other actor gives its root's velocity, `[0, 0, 0]` if nothing moves it. A movement component gives its own velocity; a scene component its physics velocity if it simulates physics, else its component velocity. |
| `entity SetVelocity(vector3 Velocity)` | Sets the actor's velocity, in cm per second, in world space. How depends on what moves it: a **character** gets it as its movement's velocity, and keeps moving from there under its own movement rules (friction, gravity and its input slow or steer it); one on the ground given an upward velocity leaves the ground, as a jump does. Otherwise an actor whose **root simulates physics** gets it as the root's linear velocity, and any other with a **movement component** (a projectile's, a floating pawn's) gets it as that component's velocity. An actor with none of these fails the script, saying so. On a component: a movement component's velocity (a character movement on the ground given an upward one leaves the ground), or a physics-simulating one's linear velocity; any other fails. |
| `entity SetHidden(bool Hidden)` | Hides or shows the actor in game, or a scene component (only it, not the components under it). |
| `entity DistanceTo(entity Other)` → `float` | Distance between two actors or scene components. |
| `IsNull(entity Entity)` → `bool` | True if the entity is `nil`, or what it stands for isn't there: no actor in the level has its Bango ID (it was never there, or never registered, like a duplicate name), it's been destroyed, or the component's been removed. It never stops the script for those: a `nil` variable, a global nobody made or an element past the end counts as `nil` here, and a missing actor isn't an error. Use it before a command that would stop the script: `if (!IsNull(_who)) { _who SetHidden(true); }`. |

Game-specific commands (`Speak`, `AwaitSpeak`, `SetLocked`, dialogue choices, ...) are written in C++ by each project and registered with `FBangoModule::Get().RegisterCommand(...)`.

---

## 8. Control flow

### if / while
```
if (cond) { ... }
if (cond) { ... } else { ... }
if (cond) { ... } else if (cond2) { ... } else { ... }
while (cond) { ... }
break;
continue;
```
(Written on separate lines in practice, since each statement inside a block needs its own line.)

- `break` and `continue` outside a loop are compile errors.

### for
```
for (int _i = 0; _i <= 8; _i++)
{
	// _i is a local, scoped to the loop
}
```
- `init` is one local declaration or assignment (or empty). `cond` must be `bool` (or empty, meaning `true`). `step` is one assignment statement (`=`, `+=`, `++`, etc.) or empty. Calls and global declarations are not allowed in `init` or `step`.
- A variable declared in `init` is local to the loop: it only exists inside it, and its value can be any expression (`for (int _i = Count(_a) - 1; _i >= 0; _i--)`). This and `forEach` are the only declarations allowed below the top of a graph (section 4). `init` can also assign a local declared at the top (`for (_i = 0; ...)`), which keeps its value after the loop.
- `continue` runs `step` and then checks `cond` again.
- The whole `for (...)` header is **one node** and must be on one line.

### forEach
```
forEach (_x in _myArray)
{
	// _x is a local holding the current element
}
```
- Declares the local `_x`, whose type is the array's element type and which only exists inside the loop. `_x` can't have the name of a local, a parameter or another loop's variable it's inside. For an `int[][]`, `_x` is an `int[]` (a copy of that row).
- The array must have a type known to the compiler, so looping over a global the script hasn't declared is a compile error.
- The array is copied once, when the loop starts. Changing the array inside the loop doesn't affect which elements the loop visits.
- A `nil` element is visited too. Reading `_x` then stops the script, so check `isNil(_x)` if the array might have gaps.
- `break` and `continue` work as usual.

### sequence
`sequence` is followed by one or more blocks, with `next` between each block and the one after it. It runs the blocks in order, each **to its end** before the next starts, then carries on with what follows the last block:

```
sequence                              //@5(20, 0)
{
	@gate OpenDoor();
	Sleep(2);
}
next
{
	WriteScreen("The gate is open.");
}
WriteLog("both done");                // after both blocks
```

- A block that waits (`Sleep`, or any command that takes time) holds up the next one: the second block above starts two seconds later. Unlike Blueprint's Sequence node, the blocks never run at the same time. To run two things at once, start another script with `Exec` (section 7).
- It only groups statements, to keep a graph tidy: it makes no scope, and `break`, `continue`, `return`, labels and `goto` work in its blocks just as they do around it (a `break` in a sequence in a loop leaves the loop).
- **`next` is required between blocks.** A block followed straight by `{` is a compile error (*"Put 'next' between a sequence's blocks"*), so a `{` can't join a sequence by accident, and a `}` with no `next` after it ends the sequence. `next` anywhere else is an error, and so is `next` with no `{` after it. Like `else`, it can share a line with the braces (`} next {`), but the graph editor writes it on its own line, as above.
- A block can be empty (`{` then `}`): an output with nothing on it.
- The `//@` metadata goes on the `sequence` line. Disabling a sequence disables all its blocks.

### spawn
`spawn` is followed by one block. It starts the block as a **separate running copy of the script** and carries on with what follows straight away, without waiting for it. Written as an assignment, `_id = spawn { ... }`, it also stores the copy's id in an `int` variable (or an element of an `int` array), so it can be stopped or waited for: `Abort(_id)`, `WaitFor(_id)`. Written as a declaration, `int _id = spawn { ... }`, it declares `_id` as a local there, visible after the spawn (not in its block). Only `=` works (not `+=` and the like), and only on its own line: a spawn isn't a value to use in other expressions. The id is stored after the variables are copied, so the copy doesn't see its own id:

```
WriteScreen("The gate opens in two seconds.");
spawn                                 //@7(20, 0)
{
	Sleep(2);
	@gate OpenDoor();
	Exec("Gate/Opened");
}
WriteLog("gate timer started");       // runs at once, while the copy waits
```

- It's for small fire-and-forget jobs. The copy runs on its own, like a script started with `Exec`: it can wait, and it ends at the end of its block (or at a `return;`), whatever the script that spawned it is doing by then. Like `Exec`, the copy runs straight away until it first waits; then the spawning script carries on.
- **Variables:** the copy gets a copy of every local and parameter as it is at that moment (and of a loop's variable, so a spawn in a loop gets each pass's value). Changing them in the block doesn't change the spawning script's, nor the other way round. Globals are shared, as always. The same goes for the script's inputs and script variables that functions see (section 4): a block spawned in a function gets its own copies of them, and a function the copy calls reads and changes the copy's, not the spawning script's.
- In the block, `return;` ends the copy (it can't return a value, even in a function). `break` and `continue` only work for loops inside the block, and `goto` only to labels inside it: they can't leave it. A spawn in a function ends with its block; it doesn't go back to the function's caller.
- Each copy is a running script of its own, with its own id, listed in the editor's Debug dropdown under the same script (so its nodes light up when debugged), and saved and hot-reloaded like any other. It can use `Exec` with paths relative to its script, as the spawning script can.
- The copy counts as the spawning script's child, for `Abort`'s `Children` (section 7).
- A condition can't spawn. The `//@` metadata goes on the `spawn` line. Disabling a spawn disables its block.

### waitUntil
`waitUntil (condition);` pauses the script until the condition is true, then carries on. If it's already true, the script carries on straight away, without pausing.

```
global int stage;
global bool soldierIsDead;

WriteScreen("Find the soldier.");
waitUntil (stage == 3 && soldierIsDead);    //@4(0, 2)
@gate OpenDoor();
```

- **When it's checked again:** only when something it reads might have changed. While a script waits, its locals, parameters and script variables can't change (a `spawn` has copies of its own), so that's the **globals** the condition reads, and the globals read by the script's functions it calls. When one of them changes (it's set to a different value, changed in place like `found Push(1)`, created, or every global is reset or loaded), the condition is checked once, **at the end of that frame**, after the other scripts have run. A script that sets several globals one after another gets them all checked together, and a global set to the value it already has isn't a change.
- **Commands:** a condition that calls a command (`waitUntil (IsAlive(@soldier) == false);`) or a Blueprint function (`call`) can change its answer without any global changing, so it's checked **every frame**, at the end of the frame. **Pure** commands don't count (section 7): `waitUntil (Count(found) >= Max(needed, 3));` is checked only when `found` or `needed` changes.
- **Not set up yet:** a global the condition reads that's nil or doesn't exist yet makes the condition unknown, and the script keeps waiting quietly, as a condition gives Unset (section 10, Conditions). Unknown isn't always the end of it: `waitUntil (doorOpen || leverPulled)` carries on as soon as either is true, even if the other has never been set (section 5). Any other error stops the script, as it would in an `if`.
- **The condition must answer at once:** a command in it that waits (like a `Sleep`, or a choice) stops the script with an error, and so does a `waitUntil` in a function the condition calls.
- The condition must be a bool. A condition script (section 10) can't use `waitUntil`: a condition must answer at once.
- **A condition that can't change is a compile error.** While a script waits, its locals, script variables and inputs don't change, so a condition that reads no global (itself, or in the script's functions it calls) and calls no command that could answer differently later would carry on at once or wait forever: `waitUntil (_count > 3);`, `waitUntil (Count(_list) > 0);`, `waitUntil (true);`. *"This waitUntil's condition can't change while the script waits: it reads no global, and calls no command that could answer differently later ... Read a global in it, or use an if."* A global the script doesn't declare counts as one that can change.
- The `//@` metadata goes on its line. In the graph, it's a **Wait Until** node, with the condition as its first row (section 12).
- In the debugger, a script waiting here is shown on the `waitUntil`'s node, waiting on "waitUntil".
- It's saved like a `Sleep`: after loading, the condition is checked again at the end of the first frame. Hot reload can switch the script to the new version while it waits here (section 11), and the new version's condition is checked straight away.

#### Timeout
`waitUntil (condition) timeout (seconds)` and a block waits **no longer than that many seconds**. If the condition is true by then, the block is skipped, as if it weren't there. If it still isn't, the block runs, and then the script carries on with what follows it, like an `if`'s block:

```
waitUntil (stage == 3 && soldierIsDead) timeout (20)    //@4(0, 2)
{
	@guard Speak("Hurry up.");
}
@gate OpenDoor();          // after the condition came true, or after the block
```

- To do something else instead when the time is up, leave from the block: `return;`, `break;` or `continue;` in a loop, or a `goto` (to wait again: `label Wait;` above it and `goto Wait;` in the block).
- **The seconds** are a number (an `int` or a `float`), worked out **once**, when the script gets there, before the condition is first checked. A negative or `nil` one stops the script. `timeout (0)` doesn't wait at all: the condition is checked once, and if it's false the block runs.
- The time is the world's, like `Sleep`'s: it stops while the game is paused, and follows time dilation.
- The condition is checked as without a timeout (when a global it reads changes, or every frame if it's polled). In the frame the time runs out it's checked once more, and true then still counts as in time.
- **`timeout` is not a reserved word.** It's only read as a keyword here, between a `)` and a `(` after the condition; anywhere else it's an ordinary name (`int timeout = 5;`, even `timeout (timeout)`). The same goes for `heldFor` (below).
- The block is a block like any other: locals declared in it end with it, and a `goto` can jump into it (Labels and goto, below). It can be empty (`{` then `}`): the wait just ends. The header, to the `)` after the seconds, must be on one line; it ends with its block's `}`, not a `;`. A `waitUntil` without a timeout has no block.
- A condition that can't change is still an error with a timeout (it would always wait the whole time: use `Sleep`).
- **A condition instead of seconds:** `timeout (otherCondition)`. The value's type says which it is: a number is seconds, a `bool` is a condition. The wait then ends when either condition is true: the `waitUntil`'s own, and the script carries on, skipping the block; or the timeout's, and the block runs.
  ```
  waitUntil (doorOpen) timeout (alarmRaised)    //@4(0, 2)
  {
  	@guard Speak("Too late.");
  	return;
  }
  @gate OpenDoor();
  ```
  - The timeout's condition is checked **only while the `waitUntil`'s own is false**, right after it, each time that one is checked: when a global either of them reads changes, or every frame if either calls a command that could answer differently later. So if both are true at once, the `waitUntil`'s own wins, and the block is skipped.
  - It isn't remembered: the block runs only if the timeout's condition is true at a moment the other is false. One that was true for a while and is false again has done nothing.
  - A global it reads that's `nil` or doesn't exist yet makes it not true yet, as for the `waitUntil`'s own condition; it can't wait either (no `Sleep` or other waiting command in it).
  - **A time and a condition together:** note the time before waiting, and compare. This one is checked every frame, because of `Time()`:
    ```
    float _start = Time();
    waitUntil (doorOpen) timeout (Time() - _start > 5 || alarmRaised)
    {
    	...
    }
    ```
  - Its type must be known when the script is compiled: an undeclared global on its own (`timeout (alarm)`) is a compile error that says to declare it. Anything but a number or a bool is one too: *"A timeout is a number of seconds, or a condition (a bool) that ends the wait when it's true, but this is a string."*
  - One that can't change while the script waits (it reads no global and calls no command that could answer differently later) is a compile error, like the `waitUntil`'s own.
  - Nothing of it is saved: after loading, or a hot reload, it's simply checked again.
- The time left is saved with the script, and kept when it's hot reloaded while waiting there (the new version's seconds aren't worked out until it gets there again). In a loop, the time starts again each time round.
- The `//@` metadata goes on the `waitUntil` line. Disabling it disables its block.

#### heldFor
`waitUntil (condition) heldFor (seconds);` carries on once the condition has **stayed true for that many seconds, without a break**. It's for conditions that flicker: a player who must stand in a zone, not clip its corner; an enemy that must be out of sight for a while.

```
waitUntil (playerInZone) heldFor (3);    //@4(0, 2)
@guard Speak("You shouldn't be here.");
```

- When the condition becomes true, a count of the seconds starts. If the condition turns false before it's over, the count is thrown away, and the script waits for the condition again; the next time it's true, the count **starts over** from the full seconds.
- **The seconds** follow the timeout's rules: a number, worked out once when the script gets there; negative or `nil` stops the script; the world's time. `heldFor (0)` is no hold at all.
- While the condition is false, it's checked as any `waitUntil` is (when a global it reads changes, or every frame if it's polled). During a hold it's checked the same way, and once more when the count is over. It's checked once a frame at most, so a condition that turns false and true again within one frame hasn't broken the hold.
- `heldFor` comes right after the condition, before a timeout if there is one. On its own, the statement ends with `;` and has no block.
- The hold's time left is saved with the script. Hot reloaded during a hold, the script keeps the hold it had; if the new version's `waitUntil` has no `heldFor`, it carries on as soon as the condition is true.

**With a timeout:** `waitUntil (condition) heldFor (2) timeout (20) { ... }`. The timeout's time runs from the moment the script gets there, whether the condition is true or not, and a hold starting over doesn't start it again.

- Time up while the condition is **false**: the block runs, as without a hold.
- Time up **during a hold**: the hold is **let finish**. If the condition stays true for the rest of its seconds, the script carries on and the block is skipped. If it turns false first, the block runs then, at once.
- **A timeout that's a condition** follows the same two rules: it isn't looked at during a hold, which is let finish; if the hold breaks, it's checked then, and the block runs if it's true at that moment. With IgnoreHold, it's checked during the hold too, and true runs the block at once.
- **IgnoreHold**, the timeout's optional second value (a bool, `false` if left out), changes that: with `timeout (20, true)`, the block runs as soon as the time is up, hold or not. A hold that ends in the very frame the time runs out still counts as in time.
- IgnoreHold is worked out once, with the seconds. Without a `heldFor` it has nothing to ignore, and is a compile error: *"A timeout's second value (IgnoreHold) says whether the timeout cuts short a heldFor that's under way, and this waitUntil has no heldFor."*

```
waitUntil (playerInZone) heldFor (3) timeout (30, true)    //@4(0, 2)
{
	@guard Speak("Nobody came.");
	return;
}
@guard Speak("You shouldn't be here.");
```

### switch
`switch (value)` is followed by `{`, then its cases, each `case` and its values, a `:` and a block, then an optional `default:` and a block, then `}`:

```
switch (_answer)                      //@6(20, 0)
{
	case 1:
	{
		WriteScreen("Agreed.");
	}
	case 2, 3:
	{
		WriteScreen("Let me think.");
		Sleep(1);
	}
	default:
	{
		WriteScreen("No deal.");
	}
}
WriteLog("answered");                 // after whichever case ran
```

- The value is evaluated once. It must be an `int`, a `string` or an `entity` (not an array); anything else is a compile error, as is an undeclared global (declare it first, so its type is known). Reading a `nil` value stops the script, as reading `nil` always does.
- Each case lists one or more values, separated by commas. They must be **fixed values written out** of the switch value's type: an int (`3`, `-1`), a string (`"north"`) or a Bango ID (`@guard`); not names, calculations or constants made of several parts. A value can only be in one case: a repeat is a compile error. Strings compare with case (`"a"` doesn't match `"A"`).
- The first case with an equal value runs, to its end (waits and all), then the script carries on after the switch. **There's no fallthrough**: a case never runs into the next one, and needs no `break`.
- If no case matches, `default` runs; with no `default`, nothing does. `default` comes last, at most once. A switch can have no cases at all.
- A switch isn't a loop: `break` and `continue` inside it act on the loop around it (a `break` in a case leaves that loop), as do `return`, labels and `goto` as usual.
- A case's block can be empty: a case with nothing on it.
- Only `case` and `default` parts can be inside the switch's braces; statements go in their blocks. The `case` and `default` lines aren't nodes (they're rows of the switch node), so they can't have `//@` metadata, and nothing else can sit between the cases. The `//@` metadata goes on the `switch` line. Disabling a switch disables all its cases.

### Labels and goto
```
label Hub;
...
goto Hub;
```
- Label names are unique within their function, or within the top level of the script. A duplicate is a compile error.
- `goto` can only jump within the same function or the same top level. Jumping to a label that doesn't exist there is a compile error.
- `goto` can jump **out of** blocks, including loops, and forward or back in its own block.
- It can jump **into** an `if`'s or `else`'s block, a `while`'s, a `switch` case's or a timeout's (section 8, waitUntil), from outside it or from a sibling block. Nothing is set up on the way into one of those, so the block just runs on from the label to its end, and then the script carries on as it would have: after the `if`, back to the `while`'s condition, after the `switch`. The `if`'s condition isn't checked, and a `switch`'s value isn't looked at.
  ```
  if (playerHasKey)
  {
  	goto Open;
  }
  if (leverPulled)
  {
  	WriteScreen("The lever clicks.");
  	label Open;
  	@gate OpenDoor();
  }
  ```
- It can't jump **into a `for` or `forEach` loop** from outside it (into a block inside the loop either): the loop's start, which gives its variable its value (and a `forEach` its copy of the array), wouldn't have run. *"'goto In' jumps into a for or forEach loop (label 'In' is on line 4, inside a loop this goto is not in), which would skip the loop's start, where its variable gets its value. ..."* Inside the loop, jumping around is fine.
- It can't jump **into a spawn block**, or out of one (spawn, above): a separate copy of the script runs it.
- It can't jump **into a command's block** (section 7, Commands with a block) from outside it: the command that opens the block wouldn't have run. It can jump out of one, and the block is closed on the way.
- `goto` can't jump forward past a local's declaration to a label where that local is visible (section 4, Locals).

### Then jumps
A statement can end with `-> label`, before its `;` (or, for a statement with a block, after its closing `}`): after the statement, go to the label. It means exactly what `goto label;` on the next line does, with the same rules (above):
```
WriteLog("Go to label _stuff") -> _stuff;
int _n = 3 -> _next;
if (x)
{
	Talk("x");
} -> _after;
@wally Prompts()
{
	01 ID:000001 @wally Say("Ghosts?") -> Ghosts;
} -> Hub;
```
- It goes on any statement with a Then: a call, an assignment, a declaration of a local, `waitUntil`, and a statement with a block (after an `if`'s last `}`, its `else`'s if it has one). An entry line's own `->` (section 7) is unchanged: it belongs to the entry, not to its command.
- Not on `goto`, `return`, `done`, `break` or `continue` (they already jump: *"This statement already jumps, so it can't also have '-> label': nothing after it runs."*), a `label`, or a function. One per statement.
- Disabling the statement (`/* WriteLog("Hi.") -> _stuff; */`) disables its jump too.
- In the graph it's the node's Then pin (section 12, Then jumps).

### once
A call, of a command or of the script's own function, can end with `<once:UID>`, before its `-> label` and `;` (v0.202), and so can a command with a block, before its `{` (v0.203): it runs only the **first time it's reached**, for the script's owner, and is skipped every time after:
```
@wally Say("Welcome to Mêlée Island.") <once:482913>;
GiveItem(@player, "map") <once:771204> -> after_map;
@wally Speech(1) <once:330918>
{
	...
} -> after_speech;
```
- It means exactly what `if (Once(UID)) { the call; }` does (section 7, Unique IDs): what's remembered is kept per actor and UID, saved with the game, kept between levels and cleared by Reset Bango State. It's used up as the call starts.
- **Skipped**, the call isn't made and its arguments aren't worked out (a command with a block: nor is its block run, or its Close); the script carries on with what comes next, and its `-> label` still jumps (the jump belongs to what comes after).
- **The UID** is a whole number written in the tag (`<once:-7>` too), unique with every `Once(...)` and `<once:...>` in the file (*"The UID 482913 is already used by <once> on line 3..."*) and across the project (the save check, section 7, Unique IDs).
- A bare `<once>` is an error: *"<once> on a statement needs a UID, unique across the project: <once:482913>. In the graph, its node's once badge gives one; in the text editor, right-click > Insert New Once UID."* So is one on anything but a call or a command with a block (*"<once:...> goes on a call, like 'Talk("Hi.") <once:482913>;'..."*). An entry line's `<once>` is the entry's own flag (section 7); a command with entries can have a `<once:UID>` of its own, on its line, as any command with a block can.
- Disabling the statement disables its tag too.
- In the graph it's the node's once badge (section 12, Once badges).

### done
`done;` goes to the end of the block it's in. It never leaves that block, so nothing is closed on the way:
- in the script itself, that ends the script (as `return;` does);
- in a function, it goes to the function's end: a void function returns, and a function that gives back a value stops with the missing-return error, as falling off its end does;
- in an `if`'s, `else`'s or a `switch` case's block, the script carries on after the `if` or `switch`;
- in a loop's block, it goes round again (a `for` runs its step first), like `continue` for that block;
- in a command's block (section 7), the block's end, where it's closed as usual; in a `spawn` block, the spawned copy ends.
- in a section's own lines (section 8, Sections and visit), the section's end: back to the `visit`, or, entered with `goto`, the script's end.

It's what an unwired Then pin means in the graph, and the graph editor writes it for one in a block with labelled sections (section 12). A conversation's hub, for example:
```
label Hub;
@wally Prompts()
{
	01 ID:000001 @wally Say("Ghosts?") -> Ghosts;
	02 ID:000002 @wally Say("Bye.") -> Bye;
}
done;

label Ghosts;
@wally Speech(1);
goto Hub;

label Bye;
SayGoodbye();
```

### Sections and visit
A **section** is a named piece of the script's main graph that runs only when something sends the script there, like a knot in ink. It starts with a header line, `===` (three or more `=`), its name, and optionally more marks:
```
Talk("Hello.");
visit Weather;
Talk("Anyway, bye.");

=== Weather ===
Talk("Nice day, isn't it?");
if (raining)
{
	visit Umbrella;
}

=== Umbrella ===
Talk("Take an umbrella.");
```
This says *Hello.*, *Nice day, isn't it?*, maybe *Take an umbrella.*, then *Anyway, bye.*
- **The header** is first on its line: three or more `=`, then the name (a label name), then anything but letters and digits (`=== Weather ===`, `==== Weather`, `=== Weather ---===`), and maybe a `//` comment. Two names are an error (*"A section's header has one name: '=== name ==='..."*). A header goes only at the script's top level, not in a block or a function (*"A section's header (=== name ===) goes at the script's top level, outside any block or function..."*). A condition can't have sections.
- **A section ends** at the next header. A header without a name (`=====`) only ends the one before it: what follows is the main graph's own code again, which runs on from what came before the section. Functions can sit between a section's lines; they don't end it.
- **Running never falls into a section.** Reaching a header, the script skips the section (to the next `=====`, or the script's end).
- **`visit name;`** runs the section, then carries on after the `visit` when the section ends: at its end, or at `done;` or `return;` written in its own lines. Visits nest: a visited section can visit another, and the inner one comes back to it. A section can visit itself, but more than 200 visits open at once is an error (*"Too many visits open at once..."*). `visit` can have a Then jump (`visit Weather -> After;`): it jumps when the visit comes back.
- **`goto name;`** to a section (or to a label in one) enters it with no visit open: its end ends the script, as `return;` does.
- **Labels belong to their section** (v0.230): a label in a section can be jumped to (by `goto`, a Then jump, an entry's `->`, or a kept jump, section 7, Unbroken runs and kept jumps) only from that section's own lines, and a label in the main graph's own code only from that code. To go to another section, `goto` it or `visit` it by its name, which works from anywhere in the main graph and its sections. Anything else is a compile error: *"Label 'Back' (line 2) is in the script's main code, but this jump to it is in section 'S': a label can be jumped to only from its own section. To go to another section, goto or visit the section itself..."*. A kept jump counts as made where its entry is written (v0.239), wherever it's taken: an option queued in a visited section (`Prompts(DEFERRED)` there) can jump to that section's labels when it's picked later in the section that visited it; the label's code runs to its section's end, which comes back to the innermost open visit. (From v0.230 to v0.238, it counted where it was taken.) One to a label in the main graph's own code, taken while a visit is open, is an error when it's taken (*"... is in the script's main code, and a visit is open here: the visit could never come back..."*). So a section can't jump back into the main graph's own code: a visited section always ends, or goes on to other sections. (From v0.223 to v0.229, a section could jump to any label, and to one in the main graph's own code when no visit was open.)
- **Names:** a section's name is a label of the main graph (`goto Weather;` works), unique with its labels (*"'Weather' is already a label or a section..."*). `visit` needs a section's name: *"'Hub' (line 4) is a label, not a section..."*; *"There is no section 'Wether' in this script..."*.
- **Variables:** a section sees the script's inputs and script variables (section 4), as a function does, but not the main graph's locals, wherever they're declared: *"'_n' is a local of the script's main graph (line 2), which section 'Weather' doesn't see: a section sees the script's inputs and script variables, not the main graph's locals. Make it a script variable..."* Its own locals are its own (one can have the name of a main graph's local), start again at each visit, and end with it.
- **Only in the main graph:** `visit` can't be used in a function (*"'visit' runs a section of the script's main graph, so it can't be used in function 'F'."*), and neither can `goto` to a section (it has no such label). Nor in a spawn block (*"'visit Weather' is in a spawn block: the spawned copy runs on its own..."*).
- `return value;` in a section is an error: *"A section can't return a value..."*.
- **Command blocks:** a `visit` written in a command's block (a conversation, say) keeps the block open while the section runs, and the section comes back into it. Commands in the section that look for an open block (BangoYap's speech looks for its `Conversation`) find it. A kept jump taken in the section to a label in a section doesn't leave that block (v0.229). A `goto` (or an entry's `->`) from the block to a section closes the block first, as any jump out of it does.
- **Saved games and reloads:** the open visits are saved with the instance. A script reloaded with a new version (section 11) keeps them when each `visit` node is still there, still a `visit`.
- **In the graph** (v0.224), a section is a **Section** node heading its chain, and `visit` a **Visit** node (section 12, Sections). A section's name can't be a keyword (*"'if' is a keyword, so it can't be a section's name."*).
- Sections are separate from the "labelled sections" the graph editor writes (a label after a `done;`, section 12): those are ordinary labels, reached by falling through as well as by `goto`.

---

## 9. Functions

```
function int AddScore(int _amount)
{
	return _amount * 2;
}

function void Greet(entity _who)
{
	int _times = 2;

	for (int _i = 0; _i < _times; _i++)
	{
		_who Speak("Hello.");
		AwaitSpeak();
	}
}
```

- A function's script variables are declared at the top of its body, before its first statement, and get their values each time it's called; its locals can be declared anywhere in it (section 4). A function can't declare globals; it uses the ones declared at the top of the file.
- Defined at the top level of a file. **Only usable within that file.** A `function` inside a block is a compile error.
- Can be called before their definition in the file.
- Function names must be unique in the file, and can't be the same as a registered command (the array commands included).
- Parameters are locals, and two parameters can't share a name. Array arguments are copied, as with assignment.
- A function sees the script's inputs and script variables, and can change them; it doesn't see the main graph's locals (section 4). Its own parameters, script variables and locals can't have one of their names.
- A call must pass exactly one argument per parameter (function parameters have no defaults). Functions can't be called with a target.
- **Calls wait for the function to finish.** A function may contain latent commands, and the caller pauses until the function returns.
- A function that returns a value can be called on a line of its own, throwing the value away (`AddScore(5);`), since functions are often called for what they do.
- A `void` function's `return;` has no value, and returning a value from it is a compile error. A non-void function's `return` must have a value of its type. A non-void function that reaches its end without returning stops the script with an error.
- Recursion is allowed up to the call-depth limit (default 200 nested calls, see section 11). Going past it stops the script with an error.
- Reading a function parameter that holds `nil` stops the script with a hint that it's a parameter: *"'_s' is nil. It's a parameter of function 'F'; check what the caller passed."*
- The `function` line itself has no node metadata (see section 1, "Functions in the graph"). The header may span several lines.

---

## 10. Script parameters

A script can take arguments when it's spawned, declared with a `#inputs` line:

```
#inputs (entity _speaker, string _line, int _repeats = 1, entity _listener = nil)

for (int _i = 0; _i < _repeats; _i++)
{
	_speaker Speak(_line);
}
```

### Declaring
- **`#inputs (...)` is optional.** If present, it must be the **first line in the file** (comments aside, and after the `#TEXT_NAMESPACE` line if that comes first), before any other statement or function, and can appear only once. A `#inputs` line anywhere else (later in the file, in a block, in a function) is a compile error, and so is `inputs` written without `#set`. Like every `#` line, it has no `;` and must fit on one line.
- Parameters are comma-separated `type _name` or `type _name = default`. `#inputs ()` is allowed and means the same as no inputs line.
- **Parameters without a default are required. Parameters with a default are optional**, as with C++ default arguments.
- **All required parameters must come first.** A required parameter after one with a default is a compile error.
- **`= nil` makes a parameter optional with no particular default.** It is `nil` when left out.
- **Defaults are fixed values only:** numbers (including negatives like `-2.5`), strings, `true`, `false`, `nil`, Bango IDs (`@john`), or arrays of those (`[1, -2]`, `[["a"], []]`, `[@bob, @alice]`). A global, variable, call, operator or any other expression is a compile error.
- **Texts can't be defaults**, even inside an array: their texts aren't gathered for translators, so they would never be translated. Give a text parameter the default `nil` and set it in the script (section 3).
- A default must fit its parameter's type (int → float is allowed). `int _a = "x"` and `int[] _a = [1, 2.5]` are compile errors.
- Parameters are ordinary locals of the top level. Two parameters can't share a name, and a local can't have a parameter's name. The file's functions see them too, and can change them (section 4).
- They are saved with the instance like any other local.
- In the graph, the `#inputs` line is the script's **entry node** (node 0 at (0,0)). It shows the parameter list; it has no data pins, since Bango expressions are text.
- The `#inputs` line can't have node metadata (section 1).

### Passing arguments
Arguments are **positional**: the first argument goes to the first parameter, and so on.

```
Spawn("Dialogue/Greet", @john, "Hello!");               // _repeats = 1, _listener = nil
Spawn("Dialogue/Greet", @john, "Hello!", 3, @player);
```

These checks happen when the script is spawned. If any fails, the script doesn't start, no globals are declared, and an error pointing at the `inputs` line is shown:
1. **Too few:** fewer arguments than required parameters. The error names the first missing parameter, its position and type: *"Missing argument 2 ('_line', a string). This script needs at least 2 argument(s), but 1 were passed."*
2. **Types:** each argument is checked in order (1, 2, 3, ...) against its parameter's type. The first mismatch is an error: *"Argument 2 ('_line') must be a string, but it is an int."* int → float is allowed.

- **Arguments past the script's last parameter are left unused**, and aren't checked: a script declares the inputs it wants, in order, and may stop before the end of what its caller passes, or have no `#inputs` line at all. So a caller can pass the same values to scripts that each want only the first few of them (to use a later one, a script declares the ones before it too, and can ignore them).

- **Leaving off trailing optional arguments uses their defaults.** In script and C++ calls, an argument in the middle can't be skipped. (The Blueprint node can skip one; see below.)
- **Passing `nil` passes `nil`**, even to a parameter with a default, and even to a required one (passing `nil` counts as passing the argument).
- Each spawn gets its own copy of a parameter's default, so a script changing an array default never affects later spawns.
- **Reading a parameter that holds `nil`** stops the script as usual, with a hint: *"'_line' is nil. It's a parameter of this script; check what the caller passed."*

### From C++
- `UBangoScriptSubsystem::Spawn(ScriptPath, Args)`, where `Args` is a `TArray<FBangoValue>` in parameter order. It returns an `FBangoScriptHandle` for `Terminate` and `IsRunning`. Its `Id` is an `int32`, given out in order from 1 by each world's subsystem (and saved with it), so two running scripts never have the same one; a script started with `Exec` gets the same id back as an `int`. `Spawn(ScriptPath, Args, Error)` is the same, except that an error starting the script is put in `Error` instead of being shown.
- Every `Spawn` (and `SpawnFromSource`) takes an optional **`Owner`**, the actor the script belongs to, which `self` means (section 4): `Spawn(ScriptPath, Args, Owner)`, `Spawn(ScriptPath, Args, Owner, Error)`, and the same for a script asset. It's a `const UObject*`, but `self` works only when it's an actor with a named Bango ID; otherwise the script still spawns, and `self` stops it with an error saying why. `UBangoScriptSubsystem::GetScriptOwner(Owner)` gives the `FBangoScriptOwner` (the Bango ID name, or the problem) that `FBangoInstance::SetOwner` takes, for C++ that runs instances itself.
- `UBangoScriptSubsystem::SpawnFromSource(Source, Name, Args)` starts a script from its **text** instead of a file, for scripts made at runtime or kept somewhere else (a data asset, a string table, a server). It's compiled on every call, then started exactly like `Spawn`: the same arguments, checks and errors, and the same handle. `Name` stands in for the file name in its errors (`Dialogue.Intro(3:5) [node 2]: ...`) and in the editor's debugger; it defaults to `Script`.
  ```cpp
  const FString Source = TEXT("#inputs (entity _who)\n_who Speak(\"Hello.\");");
  TArray<FBangoValue> Args;
  Args.Add(FBangoValue::MakeEntity(TEXT("john")));
  UBangoScriptSubsystem::Get(this)->SpawnFromSource(Source, TEXT("Greeting"), Args);
  ```
  A script spawned from text keeps its text: saving the state saves it, and loading compiles it again (section 11). It isn't hot reloaded, since there's no file to watch, and no script editor tab follows it.
- `UBangoScriptSubsystem::Spawn(InlineScript, Args, Owner)` starts an **inline script** (an `FBangoInlineScript` property, section 15), like `SpawnFromSource`, except that its compiled program is kept (`FBangoModule::GetInlineProgram(Script, Name, Program, Error)`), so the same text (with the same inputs signature) is compiled once. `Owner` (usually `this`) is what `self` means in it, and names it in errors by its class: `BP_Door (inline script)(1:7): ...`, so every object of a class with the same script shares one compiled program. An error then says which object it was and which of its scripts, found by looking through the owner's properties (and, for an actor, its components') only when there's an error to show: `... (on 'Door_3', its script 'Lock.OnOpened')`; without a match (the script isn't a property of the owner), only the object. `Bango::DescribeInlineScriptOwner` gives that text. An empty inline script does nothing and gives an invalid handle, without an error. `Spawn(InlineScript, Args, Owner, Error)` puts an error starting it in `Error` instead of showing it.
  ```cpp
  TArray<FBangoValue> Args;
  Args.Add(FBangoValue::MakeString(EnemyType));
  Args.Add(FBangoValue::MakeVector3(SpawnPoint.X, SpawnPoint.Y, SpawnPoint.Z));
  UBangoScriptSubsystem::Get(this)->Spawn(OnTriggerActivation, Args, this);   // #inputs (string _type, vector3 _at)
  ```
  The editor's debugger finds running copies of the inline script open in a window by its text (as last saved there).
  An inline script with an **inputs signature** takes its signature's inputs, in order, then its object's own **instance inputs** (section 15), in the order they were set: `Args` is one value for each.
- `Bango::RegisterCondition(InlineCondition, Name, Error)` and `Bango::UnregisterCondition(Handle)` compile a **condition** (an `FBangoInlineCondition`, with its inputs signature if it has one) once and keep it, and `UBangoScriptSubsystem::EvaluateCondition(Handle, Error, Args)` runs it and gives its answer (True, False, Unset or Error) (see Conditions below).
- `Bango::ObjectToEntity(Object, Value, Error)` turns an actor or an actor component into an entity argument (section 4, Entity IDs: components); anything else fails. For a component that keeps its own ID (`IBangoEntity`), `Bango::RegisterEntity(this)` in its `InitializeComponent` (not `BeginPlay`, which can come after another actor's BeginPlay has started a script). The Blueprint library has **Add Bango Arg (Component (Entity))** beside the actor one.
- `Bango::ActorToEntity(Actor, Value, Error)` turns an actor into an entity argument: its Bango ID name, or its Level or Automatic ID (section 4, Entity IDs), made now if it has none; `player` for the player's pawn without a name; `nil` for a null pointer. It fails only for an actor whose Bango ID name couldn't be registered (invalid, or another actor's), or one that isn't in a game world.
- `FBangoModule::Get().GetScriptParams(ScriptPath, Params, Error)` reads a script's parameters (names, types, whether each has a default, and the default value) without running it.

### Conditions
A **condition** is a script that answers **true or false**, for C++ and other plugins (like a triggers system) to ask. It's either:
- **one expression**, on a line of its own (comments, blank lines and settings lines can be around it):
  ```
  foundThings >= 10 && !IsNull(@door)
  ```
- or **a script whose main graph returns** `true` or `false`, with everything a script can have (`#inputs`, globals, locals, loops, functions):
  ```
  #inputs (entity _who)
  global int foundThings;

  if (IsNull(_who))
  {
  	return false;
  }

  return foundThings >= 10 && GetPos(_who).z > 100;
  ```

Text with no `;`, `{` or `}` (outside strings and comments) and only one line of code is an expression; it's compiled as `return <expression>;`, and errors still point at the expression as it was written. In a condition, the main graph's `return` must have a `bool` value (`return;` is an error), and reaching the end without returning one is an error when it runs. Functions are as usual.

A condition is **registered** once, which compiles it, then checked as often as needed, and **unregistered** when it's no longer needed:
```cpp
// When the trigger is set up (BangoConditions.h):
FString Error;
FBangoConditionHandle Condition = Bango::RegisterCondition(GateCondition, TEXT("Trigger.Gate"), Error); // an FBangoInlineCondition: "foundThings >= 10"
if (!Condition.IsValid())
{
	Bango::ReportError(Error); // it doesn't compile
}

// Whenever it's checked:
const EBangoConditionResult Result = UBangoScriptSubsystem::Get(this)->EvaluateCondition(Condition, Error);
if (Result == EBangoConditionResult::Error)
{
	Bango::ReportError(Error); // it's broken
}
const bool bOpen = Result == EBangoConditionResult::True; // Unset (foundThings not set up yet) counts as closed

// When the trigger goes away:
Bango::UnregisterCondition(Condition); // and Condition is made invalid
```
- `RegisterCondition` gives an invalid handle, and the compile error, if the condition doesn't compile. Commands it calls must be registered before it is (built-in commands always are). `Name` stands in for the file name in its errors.
- There's **no limit** on how many are registered. Registering the same text with the same name again gives the **same handle**; it's kept until it has been unregistered as many times as it was registered. Registrations are shared by every world, and last until they're unregistered (or the game ends).
- `UBangoScriptSubsystem::EvaluateCondition(Source, Error, Args, Name)` checks a condition given as text, without registering it. It's compiled on every call, so it's for conditions checked once in a while.
- It runs straight away, to the end, in that world: with its globals and its actors' Bango IDs. `Args` fill its `#inputs` line, as for spawning (section 10).
- **A condition must answer at once:** calling a command that waits (`Sleep`, a dialogue choice) is an error, and `waitUntil` in a condition is a compile error.
- `EvaluateCondition` gives an **`EBangoConditionResult`** (`BangoInstance.h`):
  - **`True`** or **`False`**: what it returned.
  - **`Unset`**: it read a global that **doesn't exist or is `nil`** (`foundThings >= 10` before anything has set `foundThings`, or indexing a `nil` global array), with the message in `Error`. That's usually not a mistake, just something not set up yet, so a caller can treat it as false without reporting it. `isNil(foundThings)` and `IsNull(...)` don't count: they give `true` for such a global. `&&` and `||` stop as soon as they know the answer, so `isNil(gold) || gold < 5` never reads a `nil` `gold`. And an unset global on one side is unknown, not Unset straight away: `doorOpen || leverPulled` is True as soon as either is true, and Unset only while neither side settles it (section 5).
  - **`Error`**: it's broken, with the error in `Error`: the handle isn't registered (or the text doesn't compile), its arguments don't fit, it stopped with any other error, it didn't return a `bool`, or it waited.
  Nothing is shown or logged by it, so a caller asking often can show each once (`Bango::ReportError`).
- A condition isn't a running script: it isn't listed in the debugger, saved or reloaded, and it has no handle. Globals it sets stay set.
- **Conditions in properties:** a property holding a condition is an **`FBangoInlineCondition`** (section 15):
  ```cpp
  UPROPERTY(EditAnywhere, Category = "Trigger|Condition")
  FBangoInlineCondition Condition;
  ```
  The editor checks it as a condition, not a script: compiling as you type in its box, and in its script editor window (Compile Test, and on Save). So `_count >= 2` or `true` is fine there, and `return 3;` is an error saying a condition must return true or false. Without the tag it's checked as a script. The tag only tells the editor: running it is up to the property's owner (`RegisterCondition` with its text).
  - In its script editor window, a condition written as **one expression** has no graph: the graph shows a message saying so, with a **Write as 'return ...;'** button that writes it as `return <expression>;` (`Bango::ConditionExpressionToScript`, which keeps the lines around it), which means the same and shows as a Return node. That's an unsaved change. Applying a single expression typed in the text pane says the same, as its error; **Save** saves it as it is.
- For C++ that compiles it itself: `Bango::CompileCondition`, then `FBangoInstance::FinishCondition(Instance.Resume(Context), Error)` gives the result as above (`FBangoRuntimeError::bUnsetGlobal` marks an error that's Unset). `Bango::GetNumRegisteredConditions()` says how many are registered, for checking that a plugin unregisters its own.

### Watching conditions
Something that needs a condition's answer for many things, kept up to date (a trigger: for each actor that could activate it), **watches** it instead of checking it over and over. Bango checks each watch when its answer might have changed, and reports only changes. The caller doesn't need to know how: whether Bango checks again because something it reads changed, or polls it.

```cpp
// Setting up (an FBangoInlineCondition with the inputs signature "Condition": _trigger, _activator, _potential, _actual):
UBangoScriptSubsystem* Scripts = UBangoScriptSubsystem::Get(this);
Group = Scripts->CreateWatchGroup(Condition, GetName(), [this](TConstArrayView<FBangoWatchChange> Changes)
{
	for (const FBangoWatchChange& Change : Changes)
	{
		// Change.Watch is one of ours; Change.bSatisfied is its new answer.
	}
}, Error);

// When an actor becomes one to check: its first answer, straight away.
FBangoValue Entity;
Bango::ActorToEntity(Actor, Entity, Error);
FBangoWatchHandle Watch;
const bool bSatisfied = Scripts->StartWatch(Group, { { TEXT("_activator"), Entity } }, Watch);

// After working out who's where (setting the same values again does nothing):
Scripts->SetGroupInputs(Group, { { TEXT("_trigger"), Self }, { TEXT("_potential"), Potential }, { TEXT("_actual"), Actual } }, Error);

// When it stops being one: Scripts->StopWatch(Watch);   When done: Scripts->DestroyWatchGroup(Group);
```

- A **watch group** is one condition, watched for many things, with inputs shared by all its watches (`SetGroupInputs`) and one callback. A **watch** is the condition for one thing, with inputs of its own, given when it starts (they win over the group's). Inputs are given by name, as the condition's `#inputs` line or inputs signature names them: another name is an error. Inputs given neither way are `nil`.
- **When a watch is checked:** when it starts (`StartWatch` gives its answer), and then, at the end of a frame (after scripts and `waitUntil`s), if since its last check:
  - a **global** it reads has changed (it, or the script's own functions it calls: as for `waitUntil`, section 8);
  - one of its group's **inputs** that it reads has been set to a different value (so a condition that doesn't read `_actual` isn't checked when the crowd changes);
  - or it calls a **command** that isn't pure (section 7), or uses **`call`**, whose answers can change without anything Bango sees changing, and its **Poll Interval** has passed. A group's watches are polled together, and groups are spread over time so they don't all poll in the same frame.
  Each is checked at most once per frame.
- **What's reported:** only `true` is **Satisfied**. `false`, Unset and errors are Unsatisfied. At the end of a frame where any of a group's watches changed answer, its callback gets the list of them, once, in the order they were started. A watch's first answer is what `StartWatch` returned, not reported again. What a callback changes (inputs, globals) is seen the next frame, so there's at most one round of checks per frame. A callback can start and stop watches and destroy groups, its own included; a watch stopped before its group's callback isn't in its list.
- **Errors** are shown on screen once per watch (as `Bango::ReportError` does, with the group's name), and again only after it has answered `true` or `false` in between.
- **Poll Interval** is the condition's own (`FBangoInlineCondition::PollInterval`, in seconds; 0: every frame; below 0, the default: the project setting **Default Condition Poll Interval**, 0.5 s). It's only used when the condition needs polling.
- Groups belong to a world and go with it; nothing is saved. After loading, the caller makes them again, and the first answers bring it up to date.
- In C++ without a world, `FBangoWatchRegistry` (`BangoConditionWatches.h`) is the same thing, given the global store and how to run a condition. `FBangoProgram::ConditionDependencies` (`Bango::FindDependencies`) says what a compiled condition reads and why it's polled.
- A condition's own **instance inputs** (section 15) are inputs like its signature's: set by name the same way, per group or per watch.

### From Blueprint: the Spawn Bango Script node
The **Spawn Bango Script** node reads the script's `inputs` line and creates one input pin per parameter:

- The script is **picked on the node** with an asset picker (a Bango Script asset, section 15): the Blueprint references the asset, so it's loaded and packaged with the Blueprint, and renaming or moving the script keeps the node pointing at it.
- Or the Script pin can be **connected**, to choose the script at runtime (a Bango Script variable): the node keeps the parameter pins of the script last picked on it (none if none was), and passes them in order. The connected script must take the same parameters: if it doesn't (a required one missing, a type that doesn't fit), or it's empty, the spawn fails with an error saying so and gives an invalid handle. Pick a script with the same `#inputs` line on the node to get its pins, then connect the variable. Its asset is loaded and packaged as the variable's is (a hard reference, usually). **Spawn Bango Script (Dynamic Path)** (section 11) chooses a script by its path, with no arguments.
- (A node made when scripts were typed paths picks up its script asset when it's next refreshed, if there's one at that path under `/Game` or `/Game/Bango`.)
- An **Owner** pin: the actor the script belongs to, which `self` means in it (section 4). Self while it's unconnected; in a component's Blueprint, connect its owning actor.
- Pins are named after the parameters, in order. Pin types:

  | Bango type | Blueprint pin |
  |---|---|
  | `bool` | Boolean |
  | `int` | Integer |
  | `float` | Float (double precision) |
  | `string` | String |
  | `text` | Text |
  | `entity` | Actor object reference |
  | `vector2` | Vector 2D |
  | `vector3` | Vector |
  | `T[]` (one level) | Array of the pin type above |

  Nested arrays (`int[][]`) can't come from Blueprint; a script with one shows a compile error on the node.
- A pin's default value is the script's default.
- **Required pins always pass their value.**
- **An optional pin that is unconnected and still at the script's default counts as "not passed"**, so the script uses its own default. Unlike script and C++ calls, this works for an optional parameter in the middle too.
- Text pins start empty. An empty, unconnected Text pin for an optional parameter counts as "not passed" (the parameter is `nil`); typing a text in the pin passes it.
- Actor pins can't show a default, so an unconnected Actor pin for an optional parameter always counts as "not passed": the script uses its default (`@john`, or `nil`). An unconnected Actor pin for a required parameter, or a connected one whose actor is null, passes `nil`. An Actor without a registered Bango ID stops the spawn with an error. The pin's tooltip shows the script's default.
- Refreshing the node (or recompiling the Blueprint) rebuilds its pins from the script's current `inputs` line, and wires on pins whose names haven't changed are kept.
- Missing scripts, scripts that don't compile, and pin type mismatches are shown when the Blueprint compiles.
- The node returns a script handle, like the dynamic-path node.

---

## 11. Execution model

### Script files
- Scripts are **Bango Script assets** (section 15), anywhere in Content: embedded (the text is in the asset) or linked (the text is a `.bango` file next to the asset, which always wins).
- A script is referred to by its **asset path**: `/Game/Quests/Intro`. From another script (`Exec`), a path is relative to the calling script's folder (`Intro`, `../Shared/Greet`) or full (`/Game/...`); from Blueprint and C++, one without a leading `/` is relative to `/Game`. Backslashes and a trailing `.bango` are accepted. This name, with `.bango` (`/Game/Quests/Intro.bango`), is what errors show as the file name.
- **Compiled on first use:** a script is compiled when it's first spawned (its asset is loaded if it isn't). The compiled script is cached and reused until the asset's text changes, then it is recompiled on its next spawn. This works while playing in the editor, so scripts can be edited and re-spawned without restarting.
- A script can't start unless it compiles without errors.
- **Every script asset is packaged** (v0.240), Content's and plugins', with the project setting **Package Every Script** (Packaging; on by default), since a script run only by a path (`Exec("Intro")`, or spawned by a path from Blueprint or C++) isn't referred to by anything packaged, and Unreal packages only what's referred to. Turned off, only scripts something packaged refers to are packaged (a level's start script, a Spawn Bango Script node's script, with its Blueprint; inline scripts are in their objects), and those the project adds itself (Project Settings > Packaging, Additional Asset Directories to Cook, or an Asset Manager rule); a script that isn't is "not found" when it's spawned, and in a packaged game the error asks whether it was packaged. Packages the project says never to cook stay out. (`.bango` files aren't packaged: the asset keeps a copy of a linked script's text.)
- Example scripts: `/Game/Bango/Examples/Hello` and `/Game/Bango/Examples/Greet` (a script with parameters), linked to their `.bango` files in `Content/Bango/Examples/`.

### Instances
- Each spawn creates a separate running instance. When it starts:
  1. Every command the script calls is checked to exist. A missing command stops the spawn.
  2. The arguments are checked against the script's parameters (section 10). A problem stops the spawn.
  3. The script's globals are declared (section 4). A type conflict stops the spawn.
  4. The top level starts running **immediately**, in the same frame, until it first pauses, finishes or fails.
- `return;` at the top level ends the instance. Returning a value from the top level is a compile error.
- **Instances belong to a game world.** They stop when their level is unloaded. World globals end with them; persistent globals belong to the game instance and carry over between levels (section 4, Globals).
- **Scheduling:** every frame, each running instance resumes in the order it was spawned and runs until it pauses, finishes or fails. Then each instance paused at a `waitUntil` whose condition might have a different answer (section 8) checks it again, in the same order; what one of them changes is seen by the later ones then, and by the others the next frame. Instances pause while the game is paused.
- **Infinite-loop guard:** an instance that runs more than **1,000,000** instructions in one frame without pausing stops with an error (e.g. a `while` loop with no `Sleep`). The limit is a project setting.
- A script can't call another script and wait for its result: it can only `spawn` it. (`target call Name(args)` is something else: it calls a Blueprint function on an actor, section 7.)

### Blueprint API
| Node | Effect |
|---|---|
| **Spawn Bango Script** (a picked or connected script, one pin per parameter) → Handle | Starts a script with arguments (section 10). Returns an invalid handle (and shows an error) if it can't start. |
| **Spawn Bango Inline Script** (Script, Args, Owner) → Handle | Starts an inline script (a Bango Inline Script variable or property, section 15). **Args** fill its `#inputs` line in order; leave it unconnected for a script with no parameters. They're checked when it starts: if they don't fit, it doesn't start, and an error says why. Owner (Self by default) is the actor it belongs to, which `self` means; it also names it in errors. An empty script does nothing. |
| **Make Bango Args** → Args, then **Add Bango Arg (Int)**, **(Bool)**, **(Float)**, **(String)**, **(Text)**, **(Actor (Entity))**, **(Vector2)**, **(Vector3)** and their **Array** versions, and **Skip Bango Arg** | Build Spawn Bango Inline Script's arguments, one per parameter, in order: chain them (Make Bango Args → Add Bango Arg (String) → Add Bango Arg (Vector3) → Args). Skip Bango Arg leaves out a parameter that has a default. An actor becomes its Bango ID (an actor without one is an error when the script starts). |
| **Spawn Bango Script (Dynamic Path)** (path, Owner) → Handle | Starts a script from a path chosen at runtime, with no arguments, so the script can't have required parameters. Owner (Self by default) is what `self` means in it. Returns an invalid handle (and shows an error) if it can't start. |
| **Terminate Bango Script** (Handle, And Children) | Stops a script. A script stopped while one of its commands is running stays stopped. With And Children, also stops the scripts it started (with `Exec` or `spawn`), and theirs, as `Abort`'s `Children` does. |
| **Is Bango Script Running** (Handle) → bool | True while running or paused; false once it has finished, failed or been terminated. |
| **Is Valid Bango Script Handle** (Handle) → bool | True if the handle came from a successful spawn. |
| **Set Bango Global** Bool / Int / Float / String / Text / Vector2 / Vector3 | Sets a global, declaring it with that type if it doesn't exist: a world global, or with the advanced **Persistent** pin checked, a persistent global (section 4, Globals). One that exists keeps its kind. A type conflict is an error. Int uses a Blueprint Integer. |
| **Is Bango Global Persistent** | True if the global exists and is a persistent global; false for a world global, or one that doesn't exist. |
| **Get Bango Global** Bool / Int / Float / String / Text / Vector2 / Vector3 | Reads a global. `Is Defined` is false if it doesn't exist or is nil. A different type is an error. |
| **Clear Bango Global** | Makes a global nil. |
| **Get Bango Define** Bool / Int / Float / String / Text | Reads a define (section 4, Defines) by name. `Is Defined` is false if there's none, or it isn't that type (an int define reads as a float). |
| **Is Bango Define** | True if there's a define of that name. |
| **Save Bango State** → bytes | Saves all running scripts and all globals, for storing in a SaveGame. |
| **Load Bango State** (bytes) | Replaces all running scripts and globals with saved ones. |
| **Reset Bango State** | Stops all scripts and clears all globals, world and persistent, e.g. for a new game. |
| **Skip Next Bango Level Start Script** | The next level to open doesn't run its start script (section 15), for loading a saved game: call it before opening the saved game's level, then Load Bango State once it's open. It lasts for that one level. |

The script subsystem (`UBangoScriptSubsystem`) also has a Blueprint event, **OnScriptFailed** (handle, error), fired when a script stops with an error.

### Translation
Bango scripts are translated with Unreal's localization tools. Each Bango Script asset (section 15) reports its texts to Unreal's asset gathering itself: every `TEXT` and `TEXT_NS`, with its namespace (from `#TEXT_NAMESPACE` for `TEXT`), its key, and its notes for translators, if it has some. This happens when the asset is saved (the texts are kept in the package), so a script saved before this existed needs saving once more (or a gather with the gather cache skipped).

To set it up, in the **Localization Dashboard**, make sure the game target's **Gather from Packages** is on and includes the folders the scripts are in (Content, by default). Then gather as usual. The scripts aren't gathered as text files any more: remove any **Gather from Text Files** entries for `Content/Bango` or `*.bango`, which would gather linked scripts' files a second time, and wrongly.

- Only texts that run are gathered: not those on lines disabled with `//~`, or in disabled nodes (between `/*` and `*/`), however they're nested. (Gathering `.bango` files as C++ text used to pick up some texts in nested disabled nodes.)
- Each namespace and key is gathered once per script. A key used for two different texts in one script is a compile error; across scripts, the gatherer reports it.
- Texts made with `TEXT_INV` or `ToText` aren't gathered; they're never translated.
- Parameter defaults can't be texts (section 10).
- A script that doesn't parse has nothing gathered, and the output log says so when it's saved.
- At runtime nothing changes: a text is looked up by its namespace and key, as before.

### Errors
- Compile errors and runtime errors are shown on screen and logged, with the file, line, column and NodeID, and for runtime errors the function: `Quest/Intro.bango(12:5) [node 7] in Nag(): '_x' is nil.`
- **Which builds show them:** the editor and a Development build, with Unreal's own log and on-screen messages. A **Test** build compiles those out, so Bango draws its errors and notes in the game viewport itself, top left (v0.240; the console variable `Bango.ShowMessagesOnScreen 0` turns that off). A Shipping build shows and logs nothing.
- Compiling stops at the first error.
- A runtime error stops only that instance. Other instances keep running.

### Hot reload
While playing in the editor, when a running script's file is saved (from the graph editor, the script text pane or anything else), each running copy of it **switches to the new version where it is**, instead of only scripts spawned afterwards getting it. The editor checks for saved scripts a few times a second. Packaged games don't do this.

```
scriptVar float _x = 0;
scriptVar float _speed = 1;

while (true)                    //@1(0, 0)
{
	_x += _speed * 2;           //@2(2, 0)   <- change the math and save:
	@platform SetPos([_x, 0, 0]);   //@3(4, 0)
	Sleep(0);                   //@4(6, 0)   <- the next frame, it carries on here, in the new version
}
```

How a running copy switches:
- **Where:** the next time it finishes a **simple statement**: an assignment, `++`/`--`, a local's declaration, or a call on a line of its own. A script paused at a `waitUntil` switches there straight away (in the frame after the save), back at the same `waitUntil` node, and checks the new version's condition. That's usually as soon as the command it's waiting on (a `Sleep`) is done. It carries on right after the **same node** (by its NodeID) in the new version, so a node keeps its place however much code around it changes. Moving nodes around in the graph doesn't change their IDs.
- **Function calls under way:** each is matched the same way. The function is found by name, and the call goes back to the node it's in, in the new version. That node must be a call on its own line or the value of an assignment (`Step();`, `_r = Step();`); a call in the middle of a calculation (`_r = 1 + Step();`) can't be switched until it's finished.
- **Variables:** locals, script variables, parameters and loop variables keep their values, matched by name, and a local by its declaring node too (a `for` or `forEach` loop's variable by its loop node), so two locals of the same name in different blocks aren't mixed up; in a compact script, which has no node IDs, a local is matched by name alone. A script variable the new version adds starts with its declared value. A local it adds above where the copy is starts as `nil`, since its declaration hasn't run (it's given its value the next time it does); one it removes is dropped. Globals are shared and keep their values; the new version's global declarations take effect when it switches, as when a script starts.
- **What can't switch:** if, at that point, the node isn't in the new version (or isn't a simple statement any more), a local, parameter or loop variable has changed type, a function in progress has been removed or has a new parameter, or a loop under way has a new variable, it tries again at each following simple statement. If it pauses again without being able to switch, it gives up and **carries on with the version it had**; the output log (and the screen) says why. Scripts spawned from then on use the new version.
- A new version that doesn't compile isn't switched to: the running copies keep their version, and the compile error is shown once.
- A new version that calls a command that isn't registered isn't switched to either.
- Switching doesn't run anything again: code above the node isn't run, so a value a new line above it would have set isn't set until the code gets there.
- Turn it off with **Reload Running Scripts** in the project settings.

### Save and load
A save stores:
- Every running instance: script path (or, for a script spawned from text, its name and its whole text), call stack (function, resume point, locals including script parameters), a spawn block's copies of the script's inputs and script variables, and value stack, so a script paused in the middle of a function or an expression resumes exactly where it was.
- The pending state of whatever latent command each instance is waiting on, or the `waitUntil` it's paused at (and the time its timeout and its hold have left), and which sides of the `&&`s and `||`s it's in the middle of were unknown.
- All global values.

On load, each saved script is loaded and compiled from its path (or from its saved text), and its saved state is checked against it. If a script was changed so that the saved state no longer fits (or the file is missing), that script isn't restored and an error is shown. Other scripts still load. Beyond that check, loading state into a changed script is **undefined behaviour** (not supported).

The save data has a format version. Data in another version's format fails to load with an error rather than being misread.

### Limits (project settings)
| Setting | Default |
|---|---|
| Script folder under Content | `Bango` |
| Reload running scripts when their file is saved, in the editor (hot reload) | on |
| Instructions per frame before the infinite-loop guard stops a script | 1,000,000 |
| Nested function calls | 200 |
| How long a WriteScreen message stays on screen when the script doesn't say (Write Screen Seconds) | 5 seconds |
| ID Label Fade Distance / ID Label Hide Distance: where Bango ID labels in the level editor's viewport start to fade, and where they're gone (section 4) | 7,500 / 10,000 units |
| Large Script Threshold: when nodes are moved in the graph editor in a script with at least this many nodes, the script gets `#USES_GRAPH_EDITOR`, and is saved with section headings and node metadata from then on (section 12, Compact scripts); 0: moving any node does it | 3 |

### Benchmark
The console command **`Bango.Benchmark`** shows what the script VM costs: it runs a set of cases, each the same work as a Bango script and as C++ (and as a Blueprint, below), and prints a table to the log, with each runner's time for one iteration, how many times C++'s time that is, and for scripts the time per VM instruction. It also writes the rows to `Saved/BangoBuild/benchmark.csv`.

```
Bango.Benchmark                   every case, 1,000,000 iterations, best of 5 runs
Bango.Benchmark 200000            fewer iterations
Bango.Benchmark IntMath           only the cases whose name contains that
Bango.Benchmark Repeats=9 Trail   more runs; with the debugger's trail recorded, as in the editor
Bango.Benchmark List              the cases, each with the script it runs
```

- **The cases:** `EmptyLoop` (a loop that only counts), `IntMath`, `FloatMath`, `GlobalReadWrite` (a global each pass; C++ and Blueprint use a variable), `FunctionCall` (a function of the script), `NativeCall` (a C++ command), `ArrayPushSum` (adding to an array, then a `forEach`; a tenth of the iterations). Two are C++ only, and time a value on its own, without the VM: `ValueInt` (making an int value, copying it and moving it, as the VM does on nearly every instruction) and `ValueString` (the same with a short string). And five that only scripts have: `StartScripts` (starting a three-line script and running it to its end), `StartOrdinary` (starting a script of an ordinary size, some forty lines with three globals and commands called from thirty places, without running it), `CompileOrdinary` (compiling that script's text; a thousandth of the iterations), `WaitingIdle` (one frame's check of a script paused at a `waitUntil` whose global hasn't changed) and `WaitingWake` (the global changes, and each carries on); but for `CompileOrdinary`, those run a hundredth of the iterations. And three that **only run in a game** (from a packaged game's console, or while playing in the editor; elsewhere they have no rows), a hundredth of the iterations each: they spawn a script the way a game does, through the script subsystem, with the world's settings actor as its owner, and let it finish. `SpawnInline` is `StartScripts`' three-line script as an inline script, `SpawnInlineLong` an inline script of some forty lines that runs four of them (what a script's length adds to a spawn), and `SpawnAsset` that script as a Bango Script asset. The first spawn, which compiles the script, isn't timed.
- **Each case is run several times**, and the best and the median times are kept; the best is the one to compare. A script is compiled once, outside the timing. Every runner's answer is checked against C++'s, and a different one is marked in the table.
- The scripts run in the VM directly, without the script subsystem, with no instruction limit. The debugger's trail is off unless `Trail` is given.
- **C++'s versions are made not to vanish**: each is a function the compiler can't fold into its caller, and the simplest loops write their counter to a `volatile` each pass, since an empty loop would otherwise be removed. So those rows are C++ doing the least it can be made to do.
- **Blueprint:** make a Blueprint class whose parent is **Bango Benchmark Blueprint** (`UBangoBenchmarkBlueprint`), at `/Game/BangoBenchmark/BP_BangoBenchmark` (or wherever the console variable `Bango.Benchmark.Blueprint` says), and override the functions of the cases to compare: each gets the iterations and returns the answer. A case that isn't overridden has no Blueprint row. `NativeCall` calls the class's **Bench Add** node, the same C++ function the script's command calls. In the editor, Blueprint stops a loop after the project's Maximum Loop Iteration Count (a million by default): raise it, or run fewer iterations.
- **In Unreal Insights:** each case and runner is a scope of its own (`Bango.Benchmark IntMath Bango`, `... C++`, `... Blueprint`). The rest of Bango has scopes too, in any build but Shipping: `Bango_CompileSource` (parsing and `Bango_Compile`), `Bango_CompileCondition`, `Bango_GetProgram` (a script asset's program, compiled the first time it's asked for), `Bango_InstanceStart`, `Bango_InstanceResume` (one script's run to its next pause; never one per instruction), `Bango_SpawnAsset`, `Bango_SpawnPath`, `Bango_SpawnFromSource`, `Bango_EvaluateCondition`, `Bango_Tick` and `Bango_TickWatches`. Tracing with `-statnamedevents` makes every Blueprint call an event, which slows the Blueprint rows only: take speed comparisons from a run without it.
- **Only an optimized build says anything**: Development or Test, and a packaged game rather than the editor. The command says which build it's in. In a Test build nothing is logged unless the target turns logging on, so read the CSV there.
- **It's all in the module BangoScriptsBenchmark** (the cases and runners in `BangoScriptsBenchmark.h`, the Blueprint class, the command, and the test `Bango.Benchmark.Cases`): a runtime module, so it's there in packaged Development and Test builds, that nothing else depends on, and that the plugin leaves out of **Shipping** builds (`TargetConfigurationDenyList` in `BangoScripts.uplugin`). The one thing it needs from the VM is `FBangoInstance::GetInstructionsRun`.

### Editor preferences
Your own, not the project's: **Editor Preferences > Plugins > Bango**, saved in `EditorPerProjectUserSettings.ini`.

| Preference | Default |
|---|---|
| Compile As You Type: script text boxes (the script editor's text pane, and inline scripts' boxes) compile the script once you stop typing, and show its first error, underlined in red in the text, with its message (*Line 3, column 5: ...*) in a box hanging under the text box while it has focus (and the autocomplete list isn't open). Clicking the message goes to the error. Typing hides it until the next compile. | on |
| Compile As You Type Delay: how long after you stop typing it compiles | 0.5 seconds |
| Accept With Tab: Tab puts in the autocomplete list's entry, in script text boxes and graph node fields. Off: Tab closes the list and does what it does without it (a tab; the next field) | on |
| Accept With Enter: Enter does the same. Off: Enter closes the list and does what it does without it (a new line; applying the field). In a text box, Shift+Enter always closes the list and starts a new line | on |
| Kink Radius (Graph Wires): the graph's wires' corners are rounded to curves of this radius, in graph units; 0 for sharp corners. A corner too tight for it gets the biggest curve that fits (section 12, Pins and wires) | 6 |
| Kink Distance (Graph Wires): how far from its pin the nearest kink is | 16 |
| Kink Step (Graph Wires): how much further out a kink is for each pin of its node it runs past | 8 |
| Back Wire Drop (Graph Wires): how far from the node it goes into a wire going back to the left runs (above it, or below it, v0.244) | 48 |
| Straight Wire Distance (Graph Wires, v0.226): a wire or goto line whose ends are this close or closer, in graph units, is one straight line, with no kinks or curve (section 12, Pins and wires); 0 for never | 100 |
| Then Wire Color, Then Wire Thickness (Graph Wires): a wire from a **Then** output, the script's main line (a plain node's one output is Then too) | white, 1.5 |
| Branch Wire Color, Branch Wire Thickness (Graph Wires): a wire from any other output: Do, Else, Body, Run, Timeout, a sequence's scope, a switch's case or Default, an entry's. A wire through reroutes keeps the style of the output it starts from, and so do the reroutes' dots | dark grey, 1 |
| Draw Goto Lines, Goto Line Curve Distance, Goto Line Color, Goto Line Selected Color, Goto Line Thickness, Goto Line Dash, Goto Line Gap (Goto Lines): the faint dashed lines from Go To nodes to their Label nodes (section 12, Pins and wires): whether they're drawn, how long one must be (end to end, in graph units) to be a curve, as Blueprint's wires, rather than shaped as Bango's wires (0: always curves), their colour (its alpha is how faint), their colour while either end is selected, thickness, and dash and gap lengths in graph units | on, 400, white at 25%, light blue at 90%, 1, 6, 5 |
| Show Empty Label Badges (Appearance; also a checkbox in the script editor's toolbar, v0.214): show the empty jump tags in the graph, the faint grey pill beside a free Then pin, an entry with no `-> label`, and left of a free input (section 12, Then jumps, Label badges). Off, only tags with a label show (and one being typed in) | off |
| Collapse Automatic Labels (Appearance; also a checkbox in the script editor's toolbar, v0.215): labels with an automatic name (`_001`) show just their arrow, on their badges, the jump tags going to them and their compact nodes (section 12, Label badges) | off |
| Hide Goto Node Connections (Appearance; also a checkbox in the script editor's toolbar, v0.225): the goto lines from full Go To nodes to their labels aren't drawn, except while the Go To node or its label's node is selected (v0.227). Lines from compact Go To nodes, Then jumps, entries' `->` and Visit nodes still are (section 12, Pins and wires) | off |

---

## 12. The graph form

The graph editor shows a script as nodes and wires and saves it back as text. The `.bango` text stays the only thing stored on disk. This section says exactly how the two map, so a script can be edited either way.

### Graphs and nodes
- A file has a **main graph** (the top-level code) and **one graph per function**.
- Each graph starts at its **entry node**, node 0 at (0,0) (section 1). The main graph's entry, **Script Start**, shows the `#inputs` list under an **Input Params** heading (left out when there are none). The `#TEXT_NAMESPACE` line isn't shown on it; it's edited in the script editor's Script Config panel. A function's entry shows its signature, like `int AddScore(int _amount)`.
- **Global and script variable declarations at the top aren't nodes.** A graph's script variables, and the file's globals declared at the top, are listed in the script editor's **Script Vars** and **Global Vars** lists and edited there (below); in the text they're the declarations at the top (section 4). The Script Start node and a function's entry node don't show them. A local's declaration is a **Local** node: "Local Int", "Local Float Array" and so on, by its type, with a **Name** row and a **Value** row. A persistent local's (`persistent int _count ?= 0;`, section 4) is a **Persistent Local** node ("Persistent Local Int"), whose Value row is its `?=` value. A global set in the code (`global bool open = true;`) is a **Set Global** node: "Set Global Bool", "Set Global Int Array" and so on, with a **Name** row and a **To** row (of its type); it's green like the other variable nodes. Its text is written without `global` (`bool open = true`), and it must have a value.
- Every other statement line is one node, and so is every reroute line (a line with only `//@` metadata, section 1). A reroute is drawn like Blueprint's: one dot that is both its input and its output, with a larger area around it to grab and move it. Dragging from the dot to the left wires its input, and to the right its output; Ctrl-dragging it moves it. Its grab area is two grid squares each way with the dot in the middle, so the dot is on a grid line. Every node's pins are a whole number of grid squares apart (currently two) and on grid lines too, so a wire between a pin and a reroute at the same height on the grid runs straight. **Double-clicking a wire adds a reroute** on it there, like in Blueprint; it gets the next free NodeID. **Deleting a reroute keeps its wire**: what led into it is wired to where it led.
- A node shows its kind as the title and its text as one editable line, without keywords, brackets or `;`: the condition of `if`/`while`, the header of `for`/`forEach`, the name of `label`/`goto`, the value of `return`, and the whole statement for assignments and calls.

### Pins and wires
- Every node except the entry has one **exec input**, and each input can have **only one wire** into it.
- Every node has one main **exec output**. On `if`, loops, sequences and switches it is called **Then**; it leads to the statement after the block (a sequence's last block). **Where Then is drawn** is the project setting **Then Pins On Top** (v0.242; Project Settings > Plugins > Bango, Graph Editor). Off, the default, **Then is the last output**, under the node's other outputs in their order, and a sequence's or switch's Add pin is above it. On, **Then is the first output**, beside the exec input (as on Blueprint's nodes), and the node's other outputs follow it in their order (as from v0.164 to v0.241). Only the drawing changes: scripts and wires are the same either way, and an open graph redraws when the setting changes. A decorator that places Then in its own rows (`PinNames`) keeps placing it. **It has no label** (v0.197; from v0.168 it had an icon, a dot with an arrow); its name is in its tooltip and menus. On an `if` that name is **After**, since its true block's output is called Then. A plain node's one output has no label either.
- A **Wait Until** has **Then** above **Timeout**: Timeout leads to the nodes run if its timeout's time runs out (and then on to Then); Then is where it carries on once the condition is true. Its rows are the condition, **Held For** and **Timeout**. Held For is the seconds of its `heldFor` (a float), optional: empty, true is enough. Timeout is its timeout's seconds (a number), or its condition (a bool), also optional: empty, it waits as long as it takes, and the node is written `waitUntil (condition);`. With both filled in, a fourth row, **Ignore Hold** (a bool, optional), is the timeout's second value; clearing Held For takes it away too. With seconds, or with something wired to Timeout, it's written with `timeout (seconds)` and its block; wired without seconds, that's `timeout ()`, which doesn't compile until they're filled in (the row then shows *missing*). Clearing the seconds takes the timeout away, unless Timeout is still wired.
- `if` also has **Then** (its true block; **Do** before v0.168) and **Else** outputs; `while`, `for` and `forEach` have **Do**; a **Spawn** has **Run** (its block, started as a separate copy of the script) and **Then**, which goes on straight away, and an optional **Var** field, shown as **Var** [name] = *New Handle*: the `int` variable the copy's id goes in. A **Sequence** has an output per block, named **Scope 0**, **Scope 1**, **Scope 2**, ..., under **Then** (for what follows its blocks). Its **Add pin** button (under its outputs, as on Blueprint's Sequence node) or right-click > **Add Output** adds one at the end; right-clicking one > **Remove Scope N** removes it and its wire (the nodes on it stay, unwired), and the later outputs move up. A Sequence always keeps at least one output. In the add-node menu it's under Flow Control, and starts with two. Every built-in control node with more than one output (an If, a loop, a Spawn, a waitUntil with a timeout, a Sequence, a Switch) has a grid square of space between its outputs (v0.222); a command's node has none.
- A **Switch** has its **On** field (the value it switches on), then an output per case, each with a box just inside the node showing that case's values (the first labelled **Case**) (click it to edit them; Enter or Tab goes on to the next case's box, Shift goes back). Then comes **Default** (**Then** is above the cases, first). Its **Add pin** button (under its outputs) or right-click > **Add Case** adds a case, with no value yet, before Default; right-clicking a case's output > **Remove Case** removes it and its wire, and the later cases move up. **Default** is only written to the text when something is wired to it. A compile error in a case's values outlines that case's box in red. In the add-node menu it's under Flow Control, and starts with one case.
- A block is the chain of nodes along those wires: the Then chain of an `if` is its block, the Else chain the `else` block, and so on.
- **Wires are straight lines with sharp corners** (v0.165), **rounded** to a small curve (v0.166: **Kink Radius** in the editor preferences, section 11; 0 for sharp ones; a corner too tight for it gets the biggest curve that fits). A wire leaves its output going right, turns a short way out (its **kink**), runs straight to the kink in front of its input (straight down or up when the two are in line), and turns into the input. A wire between pins at the same height, the input ahead, is one straight line. One going back to the left turns from its output's kink, runs left past the node it goes into, and turns to its input's kink (v0.244): **above** that node when it's lower than the wire's start, **below** it when it's higher or level, **Back Wire Drop** (48 units) from it. (A wire being dragged, with no node at its end yet, runs below the lower end, or halfway between, if they're far apart, as all did until v0.243.)
  - **How far out a kink is** depends on the wire's way (up or down), on its pin's place among the node's pins on that side (from the top, as they're drawn, including pins a decorator places in its rows), and on how many there are: 16 units, and 8 more for each of those pins the wire runs past after it turns (**Kink Distance** and **Kink Step** in the editor preferences). Going down, a node's top output kinks furthest out and its bottom one nearest, so the wires fan out without crossing; going up, the other way round. Coming down into a node's inputs, the top one kinks nearest; coming up, the bottom one.
  - When the two nodes are too close for both kinks, the wire turns once, at its output's kink.
  - **Very short ones are straight** (v0.226): a wire, or a goto line, whose ends are no more than **Straight Wire Distance** apart (100 graph units; 0 turns it off) is drawn as one straight line from end to end, whichever way it goes, with no kinks, corners or curve.
  - Hovering a wire, clicking it, and slicing wires (Ctrl+drag) work along its lines, as on curved wires.
  - **Then wires and the others** (v0.167): a wire from a **Then** output (the main line) is white and a little thicker; one from any other output (a block's, a case's, an entry's) is dark grey and thinner (the editor preferences' **Then Wire** and **Branch Wire** colours and thicknesses). Through reroutes, the output a wire starts from decides; a reroute's dot is its wires' colour. A wire from a default that can never run is red, as before.
  - **Goto lines** (v0.173): a faint dashed line runs from each Go To node to each Label node with its name, in the same graph, behind the nodes. It runs from the goto's Then pin to the label's input pin, where a wire would, and it's shaped by its length (v0.180): with its ends more than **Goto Line Curve Distance** apart (400 graph units), it's a curve, as Blueprint's wires are; nearer, it's shaped as a Bango wire is: its kinks and its rounded corners. **Going back** to a label left of the goto (v0.181), it leaves the goto to the right, turns sharply up or down, runs across clear of both nodes (between them when there's room, else above them both), and comes into the label from its left, so it never runs behind the nodes. A line longer than Goto Line Curve Distance is a curve whichever way it goes (v0.191): going back, it loops round as Blueprint's backward wires do; a curve is drawn at half its colour's opacity (v0.195). Halfway along, a small solid arrowhead points the way it goes, from the jump to the label (v0.196). It's only a guide: it isn't a wire, can't be clicked or cut, and doesn't change the script. Disabled gotos and labels have none. While either end is selected (the Go To node, the node whose entry jumps, or the Label node), the line is light blue, drawn over the others (v0.179). The editor preferences' **Goto Lines** turn them off and set their colours, thickness and dashes. **An entry's `-> label`** (v0.175) has one too, for each enabled entry of an enabled node: it starts at the right side, halfway down, of where the entry's `->` is drawn (BangoScripts' rows: the jump tag, v0.185; a decorator's: its `MakeEntryJumpTag`, or what it wraps in `MakeEntryGotoAnchor`, section 15), or at the node's right side, halfway down, if that isn't drawn. **A Then jump** (`-> label` on a node's Then pin, v0.183) has one too, from the end of its tag beside the pin.
  - **Going to the label** (v0.176): a Go To node's title has a small button after it, an arrow into a ring. Clicking it selects the Label node with the goto's name, in the same graph, and brings it into view, as Blueprint's jump to a node does; with several labels of that name (a compile error), each click goes on to the next, top to bottom. With none, a notification says so; with no name typed yet, the button is greyed out. **Alt+clicking** a Go To node's Then pin (or Break Link on it, v0.216) also empties its label, `goto Label;` becoming `goto ;`, as one undoable change (with any real wire from the pin broken, as usual); an automatic label's badge goes if nothing else jumps to it.
  - **Compact gotos and labels** (v0.177): a Label node whose name starts with `_`, and a Go To naming one, is drawn small: a knot the size of a reroute's, on the grid as a reroute is, with its name in small text centred just above it, as written (`_retry`; a goto's after an arrow, `→ _retry`). A label's knot is a reroute's dot (its input and output one on top of the other, so wires pass straight through it, and dragging from it picks the side as a reroute's does); a goto's is a diamond, with only its input drawn, unless something is wired from its output (then that's drawn too, so no wire is hidden). Goto lines run from knot to knot. Double-click the name to rename it, as one undoable change; a name without `_` makes the node a full one again, and giving a full one a name with `_` makes it compact. A disabled one is faded; one with a compile error (a goto to a label that isn't there, a label twice) is red, the error in its tooltip, which shows the statement (`goto _retry;`, `label _retry;`) and the node's comment. It's selected as a reroute is, and outlined by the debugger as any node is. A compact label starts a labelled section as a full one does. Always on: only the drawing changes; the text and the language don't.
- **`else if`:** an Else output wired to an `if` node that has nothing on its Then output is written as `else if`. An `else` block containing only an `if` means the same thing, so it's shown the same way.
- Wires can't form a loop. Loops are made with `while`, `for`, `forEach` or `goto`.
- `goto` draws no wire to its label (section 1).

### Disconnected nodes
- A chain of nodes that nothing wires into (other than the entry's chain) is **disconnected**. It's kept in the file as `//~` comment lines, so the compiler ignores it but the graph keeps it:
  ```
  WriteLog("connected");           //@1(0, 0)

  //~ WriteLog("disconnected");    //@2(0, 20)
  //~
  //~ if (true)               //@3(20, 20)
  //~ {
  //~ 	WriteLog("inside");        //@4(40, 30)
  //~ }
  ```
- `//~` lines are written at the end of their graph: after the main graph's code, or at the end of a function's body. A blank line separates one disconnected chain from the next.
- `//~` lines must read as valid statements (as if the `//~ ` were removed). Global and `scriptVar` declarations can't be in them; a Local node can. A broken `//~` line, a `#` line or a `function` in them, or a NodeID already used elsewhere in the file stops the graph editor from opening the file.
- A chain that starts with an (enabled) **Label** isn't disconnected: it's a labelled section (below).

### Labelled sections
- A chain that starts with a Label node and has nothing wired into it is a **section**: part of the script, written as ordinary lines (not `//~`). Goto-shaped scripts like conversations need no wires between their parts: a hub's choices jump (`goto`, or an entry's `->`) to sections that sit wherever they're put in the graph.
- **Where it's written:** in the innermost block that holds every `goto` and entry `->` that targets its label (those inside the section itself don't count), or in the graph's own block (the script, or the function) if none do. A section can go in a block inside another section; placing is repeated until nothing moves. A label jumped to only from code that isn't part of the script (disconnected chains, or sections only they jump to) heads no section: its chain can't be reached, so it's written as disconnected (`//~`) too (v0.209).
- **Kept entry jumps** (v0.206): an entry `->` of a call whose jumps are kept for later (`.EntryJumpsKeptWhen`, section 7, Unbroken runs and kept jumps: `Prompts(DEFERRED)`) counts as if written in the innermost command's block (or spawn block, or section, v0.228, or the graph's own) around the call, skipping any `if`, `else`, loop, `switch` or `sequence` between, since the jump is taken further on, by another command in that block. An ordinary call (any other argument) is placed as usual.
- **Order:** a block's own chain first, then its sections, top to bottom by where their Label nodes are in the graph (then left to right).
- **No running on:** in a block with sections, each chain that doesn't end in `goto`, `return`, `done`, `break` or `continue` (enabled) is followed by `done;` without `//@`, so it doesn't run into the next section; the last section's chain needs none. Its unwired Then pin is all the graph shows of it (v0.212; until then, an end cap was drawn beside it). The entry node with nothing wired from it, in a graph with sections, means `done;` too: the file then starts with it. A section's end means the end of its block, so where it's written matters: falling off the end of a section in an `if`'s block carries on after the `if`.
- **Reading text:** a `done;` without `//@` that's followed by a `label` (and isn't after another of those jumps) has no node; it ends its chain. A `label` after `goto`, `return`, `done`, `break` or `continue`, or after a statement with a Then jump (`-> label`), starts a section. Any other `done;` is a **Done** node.
- A Then jump (`-> label`, v0.183) counts as a `goto` does: for where a section is written, and as a chain end that needs no `done;`.
- A node with a **label badge** (v0.188) and nothing wired into it starts a section, as a Label node does.

- **Moves:** text can put a section somewhere else than saving from the graph would (a `label` reached only from inside an `if`, written after it). Opening such a script says which sections would move (*"When this script is saved from the graph, these labelled sections go in a different block than the text has them in, which changes what runs after them: Skip. ..."*); the text keeps them where they are until it's saved from the graph.

### Sections
A section (`=== name ===`, section 8, Sections and visit) is a **Section** node and its chain (v0.224):
- **The Section node** has one field, **Name**, and no input: nothing runs into a section. Its **Then** output starts the section's code. It's teal (as Visit nodes are), and it can't be disabled. It's only in the main graph: the add-node menu leaves it out of a function's, and saving fails on one there. A name is required, and can't be a keyword.
- **A Visit node** (`visit name;`) has a **Section** field and runs on from its Then output when the section ends. A goto line runs from its right side, by its title (above its Then wire), to its Section node's left side, as from a Go To node to its label; its title's button goes to the section. A Go To node, a Then jump or an entry's `->` can name a section too (a section's name is a label), and its goto line ends at the Section node.
- **Which section a node is in** (v0.231): every node of the main graph is in one section, or in the main script's own code. Reading text, a node is in the section it's written under (code after a `=====` is the main code's). The nodes wired from a Section node are in its section; a labelled chain (one headed by a label, nothing wired into it) or a disconnected one is in the section it was put in. **Right-click > Move to Section >** (a section's name) or **Move out of Section** moves the selected nodes (or the one clicked), and every node wired after them, as one undoable change. A node made by dragging a wire off a pin is in that pin's node's section; one made from the menu, or pasted, joins the box it's put in (pasted ones by the paste point; v0.233), else it's in the main code; deleting a Section node leaves its nodes in the main code (its chain, with nothing running into it, is written disconnected). **Saving fails** on a chain split between sections: every node wired from a Section node (and in the blocks inside them) must be in its section, every node of the main code's chain in the main code, and every node of a labelled or disconnected chain in its first node's section: *"... is wired from section 'B', but it's in section 'A'. A chain is all in one section: move it into section 'B' (right-click > Move to Section), or unwire it."* (From v0.224 to v0.230, a labelled chain's section was worked out from where it was jumped from.)
- **The box** (v0.232): each section is drawn as a faint teal box around its Section node and the nodes in it (their bounds, 24 graph units larger on every side, v0.234), behind the wires and nodes but above comment boxes, with a brighter outline while the Section node is selected. It's worked out from the nodes, so it grows and shrinks as they move; a node under a box that isn't in the section stays outside it, however it looks. The box takes no clicks: the nodes and wires under it are clicked as usual. **Moving the Section node** moves every node in its section with it (one undoable change, as any move), as a comment box moves the nodes under it.
- **Joining by dragging** (v0.233; v0.235): nodes outside every section, dragged and let go on a section's box, join that section; while they're dragged, every section's box has a thick dashed border, and the one they'd join if let go now (Shift not held) is green instead of teal (v0.236). Only letting go joins (v0.235; from v0.233 to v0.234, holding still over a box for Section Join Hold Time did too). The box they're let go on is the one under the mouse cursor (v0.237; until then, under the grabbed node's middle). The node grabbed decides for every dragged node (they all join its section, or none do), and each takes the nodes wired after it (and in their blocks) along, as Move to Section does, wherever they are: the box grows over them. Of overlapping boxes, the one whose Section node is nearest wins. **A section's own nodes stay in it** when dragged (v0.235): its box follows them as they move (with others dragged along, they join it too). **With Shift held**, the boxes stay where they were when it went down, and, dragging a section's nodes, have the thick dashed border too (v0.238): a section's node let go with the cursor outside its box leaves the section (while the cursor's outside, the box is red instead of teal, v0.238), for the main script's own code, and is moved just outside the nearest edge of a box it's left on (on the grid); nodes outside every section, let go on a box, don't join and are moved just outside it. A drag with a Section node in it moves the section and changes no node's section; a node let go into an entry's row goes in there instead. The change of section is part of the move, so one undo takes both back. A node that joins a section by being dragged in can still make a chain split between sections, which saving reports.
- **Where it's written:** the main graph's own chain first (with its labelled sections, and then its disconnected chains), then each section: its header line (with the node's `//@` and comment), its chain, then the labelled sections in it, then its disconnected chains, top to bottom by where its Section node is (then left to right). A labelled chain is written in its own section, in the innermost block there holding every jump to it (after the section's chain, with `done;` between, which ends the section: back to the visit, if no block holds them all); jumps to it from another section are a compile error (section 8, Sections and visit). `=====` isn't written: reading text, the main graph's code after a `=====` joins its chain, after the code before the section (which is what runs), so saving from the graph moves it before the sections.
- **Disconnected nodes** can't hold a section's header: a Section node is always part of the script.
- **The SECTIONS list** (v0.252), above Functions in the script data pane, lists the script's sections, top to bottom as their Section nodes are in the main graph, each name once with how many Visit nodes run it (two sections of one name: orange, and each click goes on to the next). It shows them whichever graph is shown: clicking one shows the main graph, selects its Section node and brings it into view. Double-clicking it (or clicking it again) renames it, with its visits and jumps; dragging it onto the main graph makes a Visit node.
- **The LABELS list** shows sections as labels; dragging one out makes a Visit node (a label's makes a Go To). Renaming a section there renames its visits and jumps too (editing its node's Name, as a Label node's, renames only the node).

### Label badges
A node can have a **label on its input pin** (v0.188): a badge, instead of a Label node wired into it.
- **Made by dropping a wire on it** (v0.217). Each input has at most one wire, since the script is written as lines. While a wire is dragged over the input of a node that can have a badge, its badge shows (the empty pill too, whatever Show Empty Label Badges says). **Dropped on the pin**, it's an ordinary wire, replacing the one there (the hint says *Replace the existing wire*), whether or not the node has a badge. **Dropped on the badge**, there's no wire: the output jumps to the node's label (hint: *Jump to its label: -> _001*, or *Jump here: gives this node a label (-> _001)*), as one undoable change. A node without one gets a badge named `_001` (the first of `_001`, `_002`, ... nothing in the graph uses yet). The output's jump is its **Then jump** (`-> _001`) if it's a Then pin that can carry one; from a **Go To** node's output, its own label is filled in (`goto _001;`, v0.219), and its wires stay; from any other pin (one that isn't the node's end: an If's Then or Else, a loop's Do, ...), a full **Go To** node wired from it, to an explicit label (v0.220): the node's label if it has a named one, else a new `L001` (the first of `L001`, `L002`, ... nothing in the graph uses), which replaces an automatic label the node had (its jumps renamed with it). Any wire the output had elsewhere comes off (not a Go To node's). A wire already into the node stays (a label in the middle of a chain is fine). A node that can't have a badge (an entry, a reroute, a compact knot, a Label node) has no badge to drop on. (From v0.188 to v0.216, wiring into an input that had a wire asked **"Add Label and merge?"**, turning both wires into jumps, and wiring into a node with a badge always jumped.)
- **Typed in** (v0.207): a node that can have a badge shows the empty jump tag (the faint grey pill) left of its input while nothing is wired into it (v0.211; from v0.207 to v0.210, also on a wired input while its node was selected). Type a name in it (Enter, or clicking away, puts it in; Esc goes back) to give the node a badge, as one undoable change: a name another label has, a keyword, or one that isn't a name is refused with a notification saying why. Jumps that already name it (shown as a missing label until now) come here. A wire into the node stays: a label in the middle of a chain is fine (`a(); label name; b();`).
- **In text**, a badge is a `label` line without node metadata, just before its node's line: `label _001;` then (after a blank line) the node. Reading text, a `label` without `//@` followed in its block by a statement that becomes a node with an input (not another label, a reroute or a `done;` without `//@`) is that node's badge; one with `//@` is a Label node. So scripts saved before badges open as they were, and a compact script's labels (none have metadata) open as badges.
- **It's a label like any other**: gotos, Then jumps and entries' `->` go to it; goto lines end at the badge's left side; with nothing wired in, its node starts a labelled section; the LABELS list counts it, finds its node, and renames it with its jumps; the Go To node's title button finds it. Two labels of the same name (badges or Label nodes) are still a compile error.
- **The badge** is shown just left of the input pin as `name →` (the jump tag's look, v0.184, the arrow pointing into the pin), in the goto lines' colour, red if another label in the graph has its name; the input pin is drawn filled, as a connected one is (v0.194). Type in it to rename it, and every jump to it in the graph, as one undoable change; empty it to take it off (refused while anything still jumps to it). **Split into Label Node** (the node's right-click menu, Jump section) turns it into a Label node, left of the node and wired into it; the wires that came into the node go into the Label node. **Collapse Label** (v0.190, a Label node's right-click menu) does the reverse: for an enabled Label node whose Then is wired into a node that can have a badge, has none, and has no other wire into it, the Label node is deleted and its name becomes that node's badge; a wire that came into the Label node goes into that node. Each is one undoable change.
- **Automatic names** (v0.198): a name that's `_` and only digits (`_001`) is the one merging wires, or wiring a jump (Wired jumps), makes. It's shown and drawn as any other label is (v0.210): the badge `_001 →`, the jump tags `→ _001`, compact Go To and Label nodes with their names, and dashed goto lines. What's different is only that its badge goes when nothing jumps to it any more (Wired jumps); rename it to a name of your own to keep it. With the editor setting **Collapse Automatic Labels** on (v0.215; off by default, also a checkbox in the script editor's toolbar), its name isn't shown: the badge, the jump tags going to it and its compact Go To nodes show just their arrow (a compact Label node, nothing above its knot), while the goto lines are drawn as usual. Clicking such a tag (or double-clicking a compact Go To node's arrow) shows the name to type in.
- Not on an entry's command, a reroute or a compact knot; an `else if` with a badge is written as `else { if ... }`.

### Then jumps
A node's **Then pin can carry a jump** (`statement -> label;`, section 8, Then jumps; v0.183):
- It's shown as a small dark tag, `→ _stuff`, just right of the pin, in the goto lines' colour, or red when the graph has no label with that name; the pin is drawn filled. The node's goto line (Pins and wires) starts at the tag's right side.
- **The tag is a text box** (v0.184), on every unwired Then pin that can carry a jump. Without a jump it's a faint solid grey pill. Click it and type a label's name: Enter (or clicking away) puts it in, Esc goes back. The label needn't exist yet (the tag is red until it does). Emptying it removes the jump. A name that can't be a label's (`2go`, a keyword) is refused, with a notification saying why.
- A pin with a jump isn't wired, since nothing after a jump runs: wiring it takes the jump off, and setting a jump takes its wire off, each as one undoable change. **Alt+clicking** the pin (or Break Link on it) takes the jump off, as emptying its tag does (v0.193).
- Right-click the Then pin: **Jump to Label...** lists the graph's labels, with a box to type a name (Enter); **Remove Jump** takes it off. (Typing in the tag does the same.) **Split into Go To Node** (on the node's menu too) turns it into a Go To node, wired after the node. **Merge into Jump**, on a Go To node whose only wire in is a node's Then (and with nothing wired out of it), deletes the Go To node and puts its jump on that Then.
- Reading text keeps the form written: `a(); goto x;` is two nodes until merged. (A `-> label` followed by something other than a `label` in its block can't be written back on its node, so it's read as a Go To node.)
- A node with a jump can't go into an entry's row (section 7): a row's line has no Then of its own.
### Wired jumps
Jumps can be made by wiring (v0.208), so a graph can be wired as usual even where the script must jump.
- **An entry's pin:** an entry whose command is drawn in its row (slot entries) has its output pin, on the node's right edge beside the entry's first line. Its statements can't be wired after it (the entry is one line), so dragging the pin onto a node's input makes the entry **jump** there: `-> _001`, where `_001` is the node's label (a Label node's name, or its badge), or a new automatic badge if it has none. One undoable change. Any number of entries can go into one input, beside an ordinary wire into it (a label in the middle of a chain is fine). A node that can't have a label (an entry's command, a reroute) can't be wired to. A wire from an entry means after the entry, once the block has closed (as `->` always does), not inside the block.
- **Shown as any jump** (v0.210): a jump made by wiring is shown as one typed in is: the jump tag (`→ _001`), the badge (`_001 →`) and a dashed goto line between them; the entry's pin is drawn filled. (From v0.208 to v0.209, jumps to automatic labels were drawn as wires, and their tags and badges hidden unless the node was selected.)
- **Taking it off:** Alt+click on the pin (or Break Link) takes the jump off. Alt+click on the input pin of a node with a label (its badge, or a Label node's name, automatic or not; v0.218), or Break Link there, takes off every jump to it: Then jumps and entries' `->` are removed, and Go To nodes naming it are emptied (`goto ;`); its wires are broken as usual. A badge with a name the editor makes (`_001`, or `L001`, v0.221) that nothing jumps to any more goes with it, as it does when a jump to it is retyped, or a Then pin's is replaced by a wire, or the nodes that jumped to it are deleted (v0.221).
- Only the drawing changes: the text is `-> _001` and `label _001;`, as for any jump.

### Once badges
A call's node (a command's or a function's, or a command with a block (v0.203); not an entry's command or a compact knot) has a **once badge** (v0.202): a small rounded toggle with the once icon (as the entry rows' once toggle has), floating just right of the node's title bar, outside the node.
- **On** (`<once:UID>`, section 8, once), it's bright, and always shown; its tooltip gives the UID. **Off**, it's dim, and shown only while the node is selected (v0.213), and not while a game plays in the editor, as an entry row's controls are. (Until v0.212, an off one showed on hover too.)
- Clicking it turns once on, with a new random 6-digit UID that no script in the project and no node in the graph uses (as If Once's, section 7, Unique IDs), or off, as one undoable change. Turned on again, it gets a new UID, so it runs again once.
- Pasting or duplicating the node gives the copy a new UID. A node with once on can't go into an entry's row (the entry has its own once flag).

### Disabled nodes in the graph
- Any node but an entry or a reroute can be disabled (section 1). It keeps its wires; when the script runs, execution passes through it to its Next pin, and a disabled If or loop never runs its branches.
- Saving writes a disabled simple node as `/* <statement> */` followed by its `//@` comment, and a disabled If or loop with `/*` and `*/` lines around it (its comment goes above the `/*`). A disabled If that would be written as `else if` is written in an `else { ... }` block instead, since the markers can't go around an `else if`.

### Comments
- **The script's description:** the `//` lines the file starts with, from its very first line, up to the first line that isn't one (a blank line, code, a `//~` line or a `// ====` heading). It describes the script for designers. It isn't a node's comment and isn't shown in the graph; the script editor's **Script Description** box shows and edits it. A file that doesn't start with a `//` line has none. A bare `//` line in it is an empty line of the description. A description line can't start with `====` (it would be read as a section heading).
- `//` comment lines directly above a statement become that node's **comment bubble**. A comment after the code on a statement line joins that node's bubble too.
- Other comments go to the next node below them in the same graph, or to the graph's last node if none follows. Comments just above a `function` line go to that function's entry node, and comments above the settings lines go to the main entry node.
- When saved, each bubble is written as `//` lines directly above its node. So a comment at the end of a block, or after a `}`, moves down to the node that follows it.
- A main-graph entry bubble with no parameters is saved above an empty `#inputs ()` line, which means the same as no inputs line. A comment on (or just above) the `#TEXT_NAMESPACE` line, other than the description, is also read as Script Start's, so it moves above the inputs line when saved.
- Carriage returns in comments are dropped, so comments read the same whatever the file's line endings.

### Saved layout
When the graph editor saves, it writes the whole file in a fixed layout:
0. The script's description, if it has one, as `//` lines from the first line of the file (see Comments above).
1. After a blank line (unless it's the first line of the file), the `#TEXT_NAMESPACE` line, if the script has a namespace, then the `#USES_GRAPH_EDITOR` line, if it has one (not in a compact script).
2. The entry node's comment, then the `#inputs` line (if there are parameters or a comment).
3. The global declarations, in the order the Globals list shows them; then the main graph's script variables, in the order of the Script Vars list. Each declaration's comment goes directly above it. (A local's declaration is a Local node, so it's in the code.)
4. The main graph's code, then its disconnected chains.

   Each of parts 2 to 4 that has anything in it starts with a **section heading** and a blank line, after a blank line (unless it's the first line of the file): `// ============ SCRIPT INPUTS ===================` above the `#inputs` line, `// ============ GLOBAL VARS =====================` above the globals, `// ============ SCRIPT VARS =====================` above the main graph's script variables, and `// ============ SCRIPT BODY =====================` above the code.
5. The functions, under the heading `// ============ FUNCTIONS =======================` (after a blank line, with a blank line after it), each after a blank line: its comment, `function <signature>`, `{`, its script variables and a blank line (if it has any), its code and disconnected chains, `}`. Nothing but the blank line goes between two functions. When a file is read, **any comment line starting with `// ====`** is skipped wherever it is, as a section heading (they're all written again on save), so headings never become comment bubbles; don't start a comment of your own that way, as it would be lost. A line of dashes above or between functions (`// ---...`, ten dashes or more and nothing else; files used to be saved with one between functions, and one typed by hand counts too) is skipped outside function bodies, and isn't written again; inside a function's body it's an ordinary comment.

**Compact scripts.** The graph editor saves a script without a **`#USES_GRAPH_EDITOR`** line **compact**: in the layout above, but with no section headings except `FUNCTIONS` above its functions (the blank lines between the parts stay) and no node metadata. Its reroutes aren't saved (they're only metadata); a reroute's comment goes above the next node instead. A small script then reads like plain code, such as `Sleep(4);` then `WriteScreen("You got a pistol!");`. Its nodes get new NodeIDs and positions each time it's opened (Nodes without metadata, below), so moving them in the graph isn't kept. Without NodeIDs, its running copies don't light up nodes in the debugger's graph (the text pane's marks still work, by line), and aren't hot reloaded.
- The graph editor adds the line once **a node is moved** (dragged) while the script has at least the project's **Large Script Threshold** of nodes (3 by default, section 11). Nodes are counted in every graph, reroutes included, entry nodes not; with a threshold of 0, moving any node adds it. Adding nodes, loading, automatic layout and the align commands don't add it; only dragging does. The line isn't its own undo step: undoing the move keeps it.
- With the line, the script is saved in full, as above, and keeps it. It's only taken out by hand (in the text, then Apply) or by an inline script's **Make Editable Inline** (section 15).
- A compact script is written without the line.
- **A compact script is kept as it was written.** The script editor shows it in the text pane, and saves it, with the text as it was opened, applied from the text pane, or last saved, not as the graph would write it: its indents, spacing, blank lines and comments stay as they are. (Apply still moves globals that belong at the top.) That lasts until the graph is changed in a way its compact text would show: an edit to a node, a declaration, the description or the namespace. From then on its text is written from the graph, compact, as above, and that's the text kept again once it's saved. Moving nodes, or anything else its compact text doesn't show, keeps the text as written. Applying text that differs from what was saved only in its layout counts as an unsaved change. Text with node metadata (`//@`) in it, and a script with the line, are always written from the graph. An inline script is kept as written the same way, in its window and in its box (section 15).
- A compact script without a description that starts with a comment is saved with a blank first line, so the comment isn't read as its description.
- An inline script made editable in its box is always written compact (section 15).

**Function order** is depth-first by first use. Reading the main graph in the order its lines are written (connected nodes, then disconnected ones), the first call to a function places it, and that function's own calls are placed right after it, before the main graph goes on. Functions nothing calls follow, in their existing order, each followed by the functions it calls. A call counts wherever it appears in a node's text (conditions, arguments, values), but not inside a string. Recursive or circular calls don't change the order: a function is only placed the first time it's used. So if the main graph calls `A` then `B`, and `A` calls `C`, the order is `A`, `C`, `B`. Opening a file also lists its functions in this order.

Other details:
- Blocks use the brace-on-its-own-line style of the examples in this spec, with one tab per level.
- Every node line gets its `//@` comment, aligned in one column 4 spaces past the longest node line (lines over 100 characters don't move the column; they get 4 spaces). A reroute line is its block's indentation, then spaces to that column, then the `//@` comment (with an ` @<NodeID>(<X>, <Y>)` for each further reroute in the run); in a disconnected chain it's `//~ ` and the same.
- Nodes without metadata get the next free NodeID and a position next to the node that leads into them.
- Statements of the same kind sit together with no blank line between them: **assignments** (`=`, `+=` and the like, `++`, `--`), and **calls** (commands and functions). A blank line goes between statements of different kinds, before and after **flow control** (`if`, `while`, `for`, `forEach`, `break`, `continue`, `return`, `label`, `goto`), above a statement with a comment (its comment stays directly above it, after the blank line), and after the settings lines. Reroutes get no blank lines around them: they're written right after the statement before them, and reroutes in a row share one line (a reroute with a comment starts a new line, under its comment). Inside a disconnected chain the line between nodes is a bare `//~` instead, since a blank line would end the chain. There's no blank line just inside a `{` or before a `}`.
- Other blank lines, `#inputs ()` with no comment, and an empty `else { }` block are not kept; none of them change what the script does.
- Lines end with `\n`.

Opening a file and saving it without changes gives the same script: the same statements with the same meaning (functions may move, per the order above). Saving again changes nothing.

### Zoomed out

As the graph is zoomed out, nodes draw less (v0.247), as Blueprint's do. From zoom -4 (v0.250), how is the editor preference **Zoomed Out Nodes**: **Cached Image** (the default; a picture of the node as it is, drawn again when the zoom or the node changes, its widgets not laid out or drawn meanwhile), **Simplified** (the summary and the block below), or **Live** (the node as it is, every frame). A node keeps its full size at every zoom, so wires, goto lines, section boxes and what's clicked stay where they are.
- **Zoom -2 and closer** (Default detail): everything.
- **Zoom -3** (Medium detail): as at Default, without the parts only for editing, their space kept: empty jump tags (with Show Empty Label Badges on), an off once badge, entries' flag toggles and row controls, entries' faint IDs, the Add Entry button and a sequence's or switch's Add pin.
- **Zoom -4 to -7** (v0.250; until then -6 and -7, Unreal's Low detail): a **summary**: the node's box with its title, and, for a command with entries, a line per entry (its slot and command, as written; a disabled entry dim), each about its row's height. No fields, toggles or pins; wires end where its pins were last drawn, goto lines where its tags and badges were. A jump tag or label badge with a label is a see-through box in its place (v0.249), the goto line's colour, red for a label the graph hasn't got.
- **Zoom -8 and further** (Lowest detail): a **block**: the node's box in its title's colour, its title filling it. A selected block has an orange rim (the panel draws no selection glow this far out).
- A node with a compile error is red at Low and Lowest; a disabled one, faded. The debugger's outlines are drawn round it at every zoom. Selecting, dragging, deleting, copying and right-click menus work at every zoom; below Medium, nothing is typed or clicked in a node.
- A node decorator (section 15, Node decorators) is told when the graph is at Medium detail or further (`FBangoNodeDecoratorContext::IsZoomedOut`), to hide its own editing controls the same way; at Low and Lowest the plugin draws the summary or the block instead of its rows.
- Compact gotos and labels, and reroute knots, are drawn the same at every zoom.

### The graph editor
The graph editor is the **Bango Scripts** tab (Tools menu). It doesn't need the details panel. It has three parts:
- **Scripts** (left): every Bango Script asset (section 15), by asset path without `/Game/`; open ones are in bold. Clicking one opens it in a new **script tab**, or shows its tab if it's already open. The **Folders** toggle beside Refresh switches between this list and a **folder tree** like the Content Browser's, with a root per content root (Content first): folders first, then scripts, each by name (only folders that hold a script). Clicking a script opens it; double-clicking a folder (or its arrow) opens or closes it. The shown script is selected in either view, with its folders opened. Which view is shown is remembered between sessions, and Refresh keeps the open folders open. The list follows script assets as they're added, renamed and deleted; **Refresh** lists them again; it doesn't touch open scripts.
- **Script tabs** (along the top of the rest): one per open script, named by its path, with a `*` while it has unsaved changes. They're the editor's own document tabs, as an open Blueprint's are, and look and behave the same: clicking a tab shows it; its × button, a middle-click or its right-click menu closes it, asking first whether to save unsaved changes; tabs can be reordered, and dragged out into a window of their own. Each tab keeps its own script editor while it's open, so switching tabs keeps each script's view, selection and unsaved changes. With no tab open, a hint says to pick a script.
- **The script editor** (under the tabs): everything for one open script. It's a self-contained pane, so it can also be shown in a window of its own (planned).
  - **Toolbar** (across the top, styled like an asset editor's, such as Blueprint's: each button an icon with its label): **Save** (also Ctrl+S) and **Reload** or **Revert**, followed by **(LINKED)** in light blue when the script is a script asset linked to its `.bango` file (its tooltip names the file), then **Compile Test**, then the **Debug** dropdown, then **Appearance** toggles for how the graph is drawn (v0.214; editor settings, kept per user): **Show Empty Label Badges**, **Collapse Automatic Labels** (v0.215) and **Hide Goto Node Connections** (v0.225), with a separator between each group. At the toolbar's far right is the **Graph** switch: a slide switch with "Graph" on it. Slid right (blue), the graph is shown. Slid left, the graph is hidden, and the script text pane and the command palette fill its place side by side, open whether or not they were, with their Source Editor and Command Palette tabs hidden. The command palette keeps its width (the splitter between them sets it) and the script text takes the rest, as the graph does, so resizing the window only changes the text's width. Sliding it right again puts both back as they were. **A script sets the switch when it's opened** (a script asset's editor, or an inline script's window): on if it has a `#USES_GRAPH_EDITOR` line, off if it doesn't, so a script kept as plain text opens as its text and the command palette. Only on opening: after that the switch is the user's for that window, and reloading the script leaves it alone. The position last chosen by hand is remembered between sessions, but only decides for a script that can't say: one whose text doesn't read, or a condition written as one expression. Compile Test is only a check: scripts are always compiled when they're loaded at runtime. Its icon shows its status as Blueprint's does. The script is test-compiled quietly when it's opened (only the icon changes: no notification, nothing marked on its nodes), and the icon shows a yellow `?` once it's changed (or its text is typed in) after, a green tick when it compiled without errors, a warning when it compiled with warnings, a red cross when it didn't compile (its tooltip says which). The tab shows the script's name, with a `*` while it has unsaved changes. The button is **Reload** for a script whose text is a `.bango` file (a linked script asset): it reads the file again, so edits made to it elsewhere show up. It works on a script whose text didn't read too, so the text can be fixed in the file and reloaded. For an embedded script asset or an inline script, whose text nothing else edits behind the editor's back (outside changes to those are picked up by themselves, below), it's **Revert**: it throws away the unsaved changes, going back to the script as last saved, and is only enabled while there are some. Either way, with unsaved changes it asks first, OK / Cancel, saying they'll be thrown away (Cancel keeps them). Both keep the shown graph (if the script still has it) and its view.
  - **Script Description** (left, first): a box holding the script's description (section 12, Comments), as several lines of text. Enter starts a new line; clicking elsewhere applies it, as one undoable edit (trailing spaces and empty lines at the end are dropped). Saving while typing in it saves what's typed.
  - **Script Config** (left, after Script Description): the script's settings. Under a small **LOCALIZATION NAMESPACE** heading, a box the width of the pane holds the `#TEXT_NAMESPACE` name (section 3), typed without quotes. Typing a name adds or changes the line, and clearing it removes it, as one undoable edit when the box loses focus or Enter is pressed. Spaces around the name are dropped. Saving while typing in the box saves what's typed. (`#USES_GRAPH_EDITOR` has no box: the editor adds it when nodes are moved, section 12.)
  - **Functions** (left, last, after Script Vars): the script's functions, in the order they are in the file. Clicking one shows its graph. **+ Add** adds `function void NewFunction()` (numbered if that name is taken), shows it, and starts renaming it. Double-clicking a function, or clicking it again once it's selected, renames it: the name must be a valid identifier that no other function and no command has, and every call to it in the script is renamed too, as one undoable edit. Dragging a function onto a graph adds a call to it where it's dropped (dropped on a pin, the call is wired to it, as with a node from the add-node menu). Its × deletes it, after asking; calls to it are left alone and won't compile until they're removed. Deleting a function can't be undone with Undo (Reload brings it back while it's unsaved). An option to sort functions alphabetically is planned.
  - **Script Description**, **Script Config**, **Script Inputs**, **Global Vars**, **Script Vars** and **Functions** are one after another in a single scrolling pane on the left, in the order their parts come in the script's text, and with the same names as its section headings. Each list is as tall as its rows, so only the pane scrolls; the splitter between the pane and the graph area sets its width. Below Functions, **LABELS** (v0.186) lists the shown graph's labels (the script's, or the shown function's: labels belong to their graph), each name once, with how many jumps go to it (Go To nodes, Then jumps, entries' `->`). Clicking one selects its Label node and brings it into view (several with that name, a compile error: each click goes on to the next, and the row is orange). Double-clicking it (or clicking it again) renames it, and every jump to it in that graph, as one undoable change; a name another label has, a keyword, or one that isn't a name is refused, saying why. Dragging one onto the graph makes a Go To node that jumps to it. A name that's only jumped to, with no label, is listed in red as *missing*; renaming it renames the jumps. A controls row at the top of the list sorts it (v0.187): **As in Script** (the order the labels come in the script's text, missing names after them) or **A to Z** (by name, ignoring case); the choice is kept between sessions. (The project's defines are listed last, under **DEFINES**, section 4.) The pane is open to start with. The **Script Data** tab, a folder tab on its right edge with its name written up it (reading bottom to top), just below the Source Editor tab, puts it away, sliding it shut to the left, and pulls it out again, like the other side panes; the tab moves with the pane's edge. Its width is kept while it's put away.
  - **Side panes keep their width.** The Scripts list, the left pane, the script text pane and the reference pane each have a width in pixels, set by dragging the splitter beside it (no narrower than 120 pixels); resizing the window only changes the graph's width. The Scripts list's width is remembered between sessions.
  - Each of the five sections is a **foldout**: clicking its header (the arrow or the title) opens or closes it, and a closed one is just its header. The **+ Add** buttons are on the headers' right. All five start open.
  - **Reference pane** (right): a switch at its top, **COMMANDS**, **NODES** or **AUTO** (remembered between sessions). AUTO shows COMMANDS while the script text has the keyboard focus and NODES while the graph has, following whichever was last clicked in. Turning the toolbar's **Graph** switch off sets it to COMMANDS, and on sets it to NODES (on AUTO, it stays on AUTO and shows that one). Each tab has a **search box** that shows only the names that contain what's typed, and a dropdown beside it that picks the order: **Alphabetical** (two groups, **Native** for what's built into Bango and **Game** for the project's own, each by name) or **Category** (a group per category, by name within it). Each group is a foldout like the left pane's sections, with its number of entries in its title, and remembers whether it's open while the editor's open. Each tab's order is remembered between sessions.
    - **COMMANDS** lists every command a script can call (the registered commands, the plugin's and the project's own). By category, commands with no category are under OTHER, last, and the array commands, with `Count`, under ARRAYS. Hovering a name shows how it's called, its description, and whether it's built into Bango or the project's own.
    - **NODES** lists every node that can be placed in the graph: the same nodes as the graph's right-click menu, by their titles (flow control, variables, arrays, every command that can be a line of its own, and the script's own functions). Commands whose value must be used aren't nodes, so they aren't listed. Native is flow control, variables, arrays and the plugin's commands; Game is the project's own commands and the script's own functions. By category, the groups are the right-click menu's, with COMMANDS (commands with no category) and THIS SCRIPT last. Each node is a small card with a grab handle that lights up under the mouse: **dragging it onto the graph places the node** where it's dropped, and dropping it on a pin wires it there, just like picking it from the right-click menu (names the node makes up, like a For's `_i`, are picked when it's dragged, so they don't clash with the script's). Hovering one shows the node's description, and whether it's built into Bango, the project's own command or the script's own function. (COMMANDS' names can't be dragged: a command is placed as a node from NODES, or used in an expression.)
    - It's hidden to start with: the **Command Palette** tab, a folder tab floating on the graph's right edge with its name written down it (reading top to bottom), slides it out from the right, like the Source Editor tab does the text pane on the left. Clicking the tab again puts it away; when it's open, the splitter beside it sets its width. Both lists are read again each time it's opened (and NODES when the script's functions change), so commands added by other modules show up.
  - **Script Assets** (a second pane, right of the Command Palette's): every Bango Script asset in the project, grouped by folder, with a search box, for writing one script's path into another (`Exec`). It follows assets being added, renamed and deleted. Its folder tab, **Script Assets**, sits on the pane's left edge: on the graph's right edge just below the Command Palette tab while that pane is put away, and over the right side of that pane while it's open. With the graph hidden (the Graph switch), the tab is still there, over the Command Palette's pane, so it works the same either way. **Double-clicking a script writes its path at the cursor in the script text**, in quotes (or without them if the cursor is already inside a string): relative to the open script's folder when the script is in that folder or below it (`"Intro"`, `"Side/Intro"`), and the full asset path otherwise (`"/Game/Shared/Greet"`; from an inline script, always full). While the script text isn't showing, it's copied to the clipboard instead, in quotes, to paste into a node's field. Each row's tooltip shows the full path and how it would be written. The open script is greyed.
  - **Script Inputs** (left, after Script Description): the script's parameters, its `#inputs` (after the ones an inline script is given, which are read-only). A function's parameters are edited the same way, in its function panel's **Function Args** (below); what follows about rows applies to both, except that only the script's have defaults. Each row has a grab handle, its type's icon and its name, and in the main graph a box for its default. The type isn't written out: hovering the icon says it, and that it can be clicked to change it (in every list of the pane; an icon that isn't a button just says the type). **+ Add** adds a `bool` parameter at the end (`_newParam`, numbered if taken) and starts renaming it; after an optional script parameter it gets `= nil`, since required parameters come first. Dragging a row by its handle moves the parameter up or down (a script's required parameters must stay before its optional ones). Clicking the type icon opens a menu of the types and arrays of them (deeper arrays, like `int[][]`, aren't offered). Changing an optional parameter's type resets its default to `nil`. Double-clicking a name, or clicking it again once it's selected, renames it, and its uses in that graph are renamed too (for a script parameter, its uses in the functions as well); the name must be a valid name (letters, digits and `_`, not starting with a digit, not a keyword) and not clash with another parameter or a variable of the graph, nor with a name the functions and the script share (see Script Vars). The default box is typed like a node's field (a string without quotes); leaving it empty makes the parameter required, and `nil` makes it optional with no particular value. × removes a parameter; its uses are left alone, so they won't compile until changed. Each of these is one undoable edit. Calls to a function aren't changed when its parameters are; they show errors until their arguments match. The type and default columns have fixed widths, so rows line up. A required parameter's default box is locked unless every parameter after it is optional (required parameters come before optional ones). The Script Start node lists the parameters' names and types, but not their defaults, which are shown and edited only here.
  - **Global Vars** (left, below Script Input): the file's globals, the same in every graph. Each row has a grab handle, its type's icon (a button with the type menu, as in Inputs), its name, a **Persistent** check box (checked: a `persistent global`, lasting the whole game; unchecked: a world global, gone when the level ends; changing it changes the global's Set Global nodes in every graph to match, as one undoable edit, since a name is one kind in a script) and a box for its **default** (section 4: written `?=`, used only if the global doesn't exist yet or is nil; a fixed value, typed like a node's field; empty is none). **+ Add** adds `global bool newGlobal;` (numbered if taken) and starts renaming it. Dragging a row by its handle reorders the declarations. Renaming one (double-click, or click it again once it's selected) renames its uses everywhere in the file, as one undoable edit; the name must be a valid name and can't clash with another global, or with a script variable or parameter of any graph. A script variable can't be renamed to a global's name either. Its × removes the declaration, after asking if the script uses it; its uses are left alone. Under the list, greyed out, are the globals the file sets in its code (Set Global nodes, with their types; edited on their nodes), then **Used here, declared elsewhere**: without a type, the globals the shown graph uses but the file doesn't declare (declared by another script or a Blueprint, or a typo); the + on one opens the type menu, and picking a type declares it here.
  - **Script Vars** (left, below Global Vars): the main graph's script variables (`scriptVar`). Each row is like an Inputs row: grab handle, type icon and menu, name, a **Persistent** check box (checked: `persistent scriptVar`, kept between runs of the script for each actor it runs on, with the value box as its `?=` first value; section 4, Persistent variables), and a box for its starting value, typed like a node's field (a string without quotes, a text as its source text); empty means it starts as `nil`. Only fixed values are allowed there (section 4), and a value that isn't one shows an error mark on the box as it's typed. (The type button and the value box are the public value widgets, section 15.) **+ Add** adds `scriptVar bool _newScriptVar` (numbered if taken) and starts renaming it. Renaming renames its uses in the graph, and for the main graph's, in the functions too (they see the script's inputs and script variables, section 4); the name must be a valid name and not clash with another script variable, a parameter, a loop variable or a node's local of the graph, nor, in a function, with one of the script's inputs or script variables (and the main graph's can't take the name of a function's parameter or script variable). × removes it; its uses are left alone. Changing its type clears its starting value (unless it's `nil`, which fits any type). The list is always the main graph's; a function's script variables are in its function panel's **Function Locals** (below), with rows that work the same way.
  - **Local Vars** (left, below Script Vars): the locals the main graph's nodes declare (Local nodes, and Spawns that declare their id) and its `for` and `forEach` loop variables, greyed, each with its type's icon (hover it for the type), one row per node (two blocks can each have a local of the same name). Clicking one shows and selects its node, and one can be dragged onto the graph. Nothing is added or edited here: each belongs to its node (a local is added with a Local node).
  - **The function panel:** these lists are always the script's own. While a function's graph is shown (picked in Functions, opened by **+ Add** there, or with the text cursor in the function's lines), a panel floats over the bottom of the pane, 4 px in from its edges, with a red rounded outline: the function's **name**, as the script has it, and two lists of its own. **Function Args** is its parameters, with rows like Script Inputs' (without defaults) and **+ Add**. **Function Locals** is its script variables, with rows like Script Vars' and **+ Add**, then greyed its nodes' locals and its loops' variables, as Local Vars lists the main graph's. While the panel is up, Script Inputs, Script Vars and Local Vars behind it are only to look at (they can't be clicked, and their **+ Add** is off); Global Vars works as always. Going back to the main graph puts the panel away.
  - Each of the changes in Globals and Script Vars is one undoable edit.
  - **Dragging a variable onto the graph:** a row of **Inputs**, **Globals** or **Script Vars** (by anything but its grab handle), or a loop variable or node's local, can be dragged onto the graph. Dropping it opens a menu of the nodes that work on that variable, with it filled in: **Set** for every type; **Add To** for `int`, `float`, `string` and vectors; **Subtract From**, **Multiply** and **Divide** for `int`, `float` and vectors; **Increment** and **Decrement** for `int`; and for arrays **Push**, **Insert At**, **Pop**, **Remove At** and **For Each** (with a new loop variable). A global whose type isn't known (declared elsewhere) offers only Set. The node picked goes where the variable was dropped; dropped on a pin, it's wired to it, as with a node from the add-node menu.
  - **Changes on disk:** when something other than the graph editor changes the open script's file (a text editor, source control), the editor notices within a moment. With no unsaved changes, it **reloads** the script, keeping the shown graph and its view. With unsaved changes, it never throws them away by itself: a bar above the graph says the file changed, with **Reload** (read the file, losing the changes) and **Keep Mine** (keep them; the bar goes away until the file changes again, and Save then overwrites the file without asking). A script tab that isn't shown checks when it's shown again. A file that's been deleted is left alone.
  - **Script text pane** (between the lists and the graph): the script's text. It's hidden to start with. The **Source Editor** tab, a folder tab floating on the graph's left edge with its name written up it (reading bottom to top), pulls it out: the pane slides open from the left, and the tab rides out on its right side. Clicking the tab again slides it back. When open, the splitter between it and the graph resizes it, and it opens to that width next time. When the graph's changes rewrite the text (saving, or an edit in the graph), the view and the text cursor stay where they were; a save that changes only the hidden node metadata leaves the box as it is.
    - It shows the script as it would be saved, and follows the graph as it's edited. It's the Bango text editor (**Bango Text Editor Spec**): Bango syntax highlighting, tabs typed and shown as tabs. Line numbers are shown down its left side, and scroll with the text.
    - A local declared anywhere in the text becomes a Local node where it is; Applying doesn't move locals' declarations.
    - **Applying moves globals that belong at the top there.** A `global` line without a value (`global int seen;`) or with a default (`global int seen ?= 0;`) typed anywhere but the top of the file (in the code, in a block, in a function) is moved up there, default and all, after the other globals (or above the script variables and code if there are none). A global set in the code (`global bool open = IsOpen(@d);`) is code, and stays where it is. If the top already declares it with the same type, the one below is just removed (one with a default is left, with its error); with another type, that's the error shown. (`Bango::HoistLateGlobals`.)
    - **While there's typed text that isn't applied, the left pane and the graph are locked**: the pane is greyed out and the graph is covered by a note, with **Apply** and **Revert** buttons. The text is what counts until it's applied or reverted.
    - It can be typed in. Typed text isn't used until it's applied: **Apply** (or Ctrl+Enter) makes the graphs again from it, keeping the shown graph and its view, like Reload. Applying can't be undone with Undo. If the text doesn't read, the error is shown in the text the way compile-as-you-type shows one (section 11, Editor preferences): underlined in red, with its message in a box hanging under the text. The cursor goes to it, the text gets the keyboard focus so the message shows, and the graphs are left as they are. The error stays until the text is typed in. (The pane has no Revert of its own: the toolbar's Reload or Revert throws away the typing along with any other unsaved changes, and the graph's note has a Revert for just the typing.) While there's typed text that isn't applied, the graph doesn't change the pane's text, a note says so, and the script counts as having unsaved changes; **Save** and **Compile** apply it first. Compile doesn't go ahead if it doesn't read. **Save** does: text that doesn't read is saved as it was typed, so work isn't lost, and the script is then shown as one whose text doesn't read (below) until it's fixed; a notification says it can't be shown as a graph, or run, until then. (A script that reads but doesn't compile is saved as for any save: the notification says it doesn't compile.)
    - A script whose text doesn't read opens with the pane shown, holding the file's text and its error, so it can be fixed there and applied.
  - **Debug** (toolbar, after Save): while playing in the editor, which running copy of this script to follow, like Blueprint's debug object. The dropdown lists every copy running in the Play in Editor worlds, as `#3: Sleep at node 12 in Step()` (its number, the command it's waiting on, the node, and the function if it's in one), and copies that **stopped with an error** in this play session, as `#4: failed at node 7: '_x' is nil.`. Picking one follows it and shows the node it's at; **No debugging** follows none; **Show Where It Is** shows the node again; **Forget Failed Copies** takes the failed ones off the list. When nothing is followed, the only running copy is followed by itself, or, if none is running, the copy that failed last (so a script that fails as soon as it's spawned is shown too); No debugging stops this until playing stops. A copy that's followed stays followed when it fails. The followed copy is shown in the graph, updated ten times a second:
    - the node it's running or paused on has a **pulsing yellow outline**, like Blueprint's;
    - each call under way on the way there (the node calling the function it's in, and so on outward) has a **dim yellow outline**;
    - a copy that failed has a **red outline** on the node where it failed;
    - each node it **just ran** gets a pale blue outline that fades out over a second (the **trail**), so a loop's nodes light up in turn and an `if` shows which way it went. A node that runs every frame stays lit. The trail starts from when the copy is picked, and shows up to the last 256 nodes run between checks. A copy that fails keeps its last 256 nodes, so the way it came to the error flashes too, even if it failed as soon as it was spawned.

    Nodes are found by their NodeID, so this works in every graph of the script, and still after the graph has been edited (or the script reloaded while running, section 11).

    The **script text pane** shows the same in its gutter, on the line of each node (found by the line's `//@` metadata, in the text as it is, even while it's being typed in): a dot in a column left of the line numbers and a tint behind the number, pulsing yellow where the copy is, dim yellow along its calls and red where it failed, and a fading blue tint on the lines it just ran. **The same marks are drawn across the whole line of the text**, as a fainter band of the same colour over the text (the pulsing yellow, the dim yellow, the red, the fading blue), so where the copy is can be read without looking at the numbers. A reroute line shows the strongest of its reroutes. **A text without any metadata** (a compact script) is marked by line instead: the copy says which lines it's at, along its calls, where it failed and which it just ran, and those lines of the text are marked the same way. That only holds while the text shown is the text the copy was compiled from, so with anything unsaved (typed and not applied, or changed and not saved) nothing is marked until it's saved. **Show Where It Is**, and picking a copy, also moves the text's cursor to its line when the pane is open.
  - **Graph view**: a Blueprint-style graph of the selected graph.
    - A function's graph has a **Back to Script Graph** button in its top-left corner, which shows the main graph again.
    - Pins are Blueprint exec pins; wires have no arrowheads, and are straight lines with sharp corners (section 12, Pins and wires). There are no data pins: values are text in fields.
    - Title colours follow Blueprint: red entry, blue commands, a calmer blue for this script's functions, green assignments, grey flow control, purple labels and `goto`, orange `return`/`break`/`continue`.
    - Comments are pinned comment bubbles.
    - **Disable Node** / **Enable Node**, in a node's right-click menu, or **Ctrl+/**, turns the selected nodes off, or back on if they're all off already, as one undoable edit. A disabled node is drawn faded, with a striped **Disabled** banner under its fields, like a disabled Blueprint node. Entries and reroutes can't be disabled. A node's own text can't contain `/*` or `*/`.
    - In the script text pane, disabled code is faded (more than `//~` lines, and not in italics), and the `/*` and `*/` markers are shown in bold green.
    - Node coordinates are multiplied by 16 pixels.
- A script whose text doesn't parse (or whose `//~` lines don't) shows the error instead of a graph, and its text in the script text pane.

### Fields
Each node shows its text as **fields** in columns, like the details panel: each row starts with its type's icon (bool (a ?), int, float, number (float's icon, tinted between int's and float's colours; another type parameter, like Lerp's `float|vector2|vector3`, has the any icon), string (an S), text (a T), entity, array, or any; hovering it shows the type), then the name, then the value, which fills the rest. Values stay on one line, in a box 90 to 240 pixels wide (wider only if the node is): a longer value ends in "…". Hovering a value shows its parameter's description if it has one (Sleep's Time says *Seconds*), or else the whole value. Rows that name a variable (a Var, For Each's Variable, an array command's Target) show a variable icon, an italic `(x)`, tinted with the variable's type when it's known. Rows without a type leave the icon space empty so the names line up, and a node where no row has a type has no icon column. Empty fields show *not set* (optional) or *missing* (required).

**Autocomplete.** While a field is being edited, typing a name opens a list under it of what fits there, as in the script text pane: the variables the node can see (its graph's parameters and script variables, the locals and loop variables visible where the node is, the file's globals), this script's functions, the registered commands and the keywords that give a value (`true`, `false`, `nil`, `player`, `self` and `isNil`), sorted by name, with each one's kind (P, L, G, F, C or K), type or signature, and a command's description. It filters as more is typed and closes when nothing matches or the name is typed in full. Up and Down (and Page Up / Page Down) pick, **Enter** or **Tab** puts the name in (a command or function also gets its `(`, and its `)` too if it takes no arguments; each key can be turned off in the editor preferences, section 11, and then closes the list and does what it does without one), clicking an entry does the same, and **Escape** closes the list (a second Escape cancels the edit). **Ctrl+Space** opens it for the word at the cursor. After `@` the list holds entity names instead (the open level's names, Bango ID names and other plugins', and the names other plugins list, with **@** as their kind; section 4, Names from other plugins), and it opens as the `@` is typed. Nothing is offered in a string or text field's plain text (one that starts with `=` is an expression, and gets the list), after `.`, or inside a string.

**Moving between fields.** While a field is being edited (and the autocomplete list isn't open; when it is, Enter and Tab pick from it), **Enter** applies what's typed and opens the node's next field, with its text selected; after the last field, editing ends. **Tab** does the same but wraps around to the first field, and **Shift+Enter** / **Shift+Tab** go to the previous field instead. Fields that can't be edited are skipped, and the next field is found after the edit, so an edit that changes the node's fields (like a call's command) moves on through its new ones.

A statement that is exactly one call (`[target] Name(args);`) gets a **dedicated node** titled with the command or function's name:

| Field | When |
|---|---|
| **Target** | the command takes a target (`@john Speak(...)`) |
| one field per parameter | labelled with the parameter's name; optional ones may be left empty |
| extra values | variadic commands; labelled from the signature (`{0}`, `{1}`, ... for `WriteLog`, `Format` and `FormatText`; `Value 1`, `Value 2`, ... by default). For these commands (and others marked `.WithPlaceholders()`), when the text is a literal there is a row for every placeholder it uses, up to `{31}`, even if it has no value yet: changing `"Test {0} {1}"` to `"Test {0} {1} {2}"` adds a `{2}` row, shown as *missing* until it's filled in. A row left *missing* is **saved as `nil`** (`WriteLog("Test {0} {1} {2}", 1, 2, nil);`), so the text shows `nil` there; after reopening, the row shows `nil`. Values beyond the placeholders still get rows. |

This covers registered commands (the array commands are some of them) and this script's functions. A command whose value can be thrown away (`_a Pop();`, `AskChoice("A", "B");`, a script function) can be a node on its own; the node shows no row for the value.

**Commands whose value must be used never get a node of their own** (section 7): `Format`, `Random`, `Count` and the like only appear inside a field's text, such as a Set's To (`_s = Format("{0}", _n)`) or a WriteScreen's Text. A file that has one on a line of its own shows it as that command's node with an **ERROR!** banner saying so, and it doesn't compile. The add-node menu leaves these commands out.

**A line that stores a value is about storing it.** Any assignment is a **Set** node (or Add To and the like), even when its value is a call: `_t = Random(1.0, 2.0);` is a **Set** node with Var `_t` and To `Random(1.0, 2.0)`. So a line never changes kind depending on what its value is.

**For nodes** have two looks. A simple counting loop looks like Blueprint's For Loop, with **Var**, **First** and **Last** rows: its header is `int _i = First; _i <= Last; _i++` (or `_i = First` for a variable declared before it, `++_i`, or counting down with `>=` and `--`). Like Blueprint's Last Index, Last is included. Renaming Var renames it in all three parts. Any other header (`_i < 10`, `_i += 2`, two variables, an empty part) shows as one row holding the whole header, with no label. A For node has a toggle right after its title, in italics: *(Simple)* while it shows Var, First and Last, and *(Complex)*, lit, while it shows the whole header. On a simple loop it switches between the two, so the header can be rewritten into something else; on any other header it stays *(Complex)* and greyed out. The toggle isn't saved. The look follows the text: editing the whole header into a simple loop shows Var, First and Last (unless the toggle is on), and the other way round.

**Set nodes know their variable's type** when they can see its declaration: the graph's parameters and locals, in a function the script's inputs and script variables, the file's globals, or the variable of a `for` or `forEach` loop the node is inside (For Each's typed from the array). The Var's `(x)` icon is then tinted for that type, an array element like `_grid[1]` takes off one `[]` per index, and the To (Add To and Subtract From's Value, Multiply and Divide's By) takes the same type: it gets that type's icon, and for a `string` or `text` variable it's typed as text. A variable it can't see (a global declared by another script, a loop variable outside its loop, a name being typed) stays grey. The same goes for For Each's Variable. Changing a local's or global's type, or renaming a Var, updates the types on every node within a moment.

Anything that isn't a single call is a generic node: **Set** (Var, To), **Add To** / **Subtract From** (Var, Value), **Multiply** / **Divide** (Var, By), **Increment** / **Decrement** (Var), **If** / **While** (the condition, in one row with no label), **Wait Until** (the condition, with no label, and an optional Held For, Timeout and Ignore Hold), **For** (see below), **For Each** (Variable, Array), **Return** (see below), **Done** (no rows), **Label** and **Go To** (a name). The **Script Start** node has a row per parameter (its name and type; defaults are in the Inputs list); a function's start node shows its return type and parameters.

**Return** nodes know where they are. In the main graph, Return ends the script and has no Value row. In a `void` function it ends the function, with no Value row. In a function with a return type, it has a **Value** row of that type (with its icon; for a `string` or `text` function it's typed as text). Changing the function's return type updates its Return nodes within a moment. A value where none belongs (`return 5;` in the main graph) still shows a Value row, so it can be cleared; compiling says why it's wrong.

Problems visible from the line alone show Blueprint's **ERROR!** banner on the node: an unknown command or function, too many arguments, a target on a command that doesn't take one, or a command whose value must be used on a line of its own.

### Editing
- **Fields:** click a value to edit it. Enter or clicking elsewhere applies it; Escape cancels. Every edit is checked before it's applied: the node's text must still read as code for its kind (one line, valid syntax). A refused edit leaves the node alone and a notification says why. Types and names aren't checked until Compile.
  - Clearing an optional field removes it with its separator (`, ` or ` = `). Only the last argument can be removed. An optional argument after a missing one is locked ("fill in the values above first").
  - **Text fields** (any field whose type is `string`, like WriteLog's Msg or a string default) are typed as plain text, without quotes: typing `Say "hi"` saves `"Say \"hi\""`. The string escapes of section 3 are added when saving and removed for editing, so quotes never need escaping. Typing `\n` or `\t` gives a line break or tab, and `\\` a backslash; a backslash before anything else is just a backslash. The field shows the text itself in a normal font (line breaks and tabs as `\n` and `\t`), or *empty text* for `""`.
  - **Localized text fields** (type `text`, like FormatText's Text) are typed the same way, and show the source text. Typing in an empty one makes a `TEXT` with a new random key; retyping one keeps its key, namespace and notes (or keeps a `TEXT_INV` a `TEXT_INV`). The arrow at the end of the field opens rows under it, like an FText property's advanced options:
    - **Translated**: a checkbox. Unchecking it makes the text a `TEXT_INV` (its key, namespace and notes are dropped, and the rows below are hidden); checking it makes it a `TEXT` again, with a new key.
    - **Key**: can't be empty.
    - **Namespace**: empty means the script's namespace, from Script Start (`TEXT`); filling it in gives `TEXT_NS`.
    - **Notes**: for translators; filling it in adds them as the text's last string.

    Which rows are open isn't saved.
  - A text field can hold a variable or expression instead: type it after a `=`, like `=_name` or `=Format("{0}", _n)`. Such a field shows `=` and the expression. To start the text itself with `=`, type `\=`. Clearing an optional text field removes it; type `=""` for an empty text.
- **Adding nodes:** right-click the graph, or drag a wire off a pin and let go, for the **add-node menu**: Blueprint's searchable menu, with the nodes grouped by category and sorted by name in each.
  - **Flow Control:** If, While, For, For Each, Sequence, Switch, Spawn, Wait Until, Break, Continue, Return, Done, Label, Go To, Reroute.
  - **Variables:** **Local Bool**, **Local Int**, **Local Float**, **Local String**, **Local Entity**, **Local Text**, **Local Vector2**, **Local Vector3** and an **Array** of each (like **Local Int Array**), each declaring a new local (named `_newInt` and the like, not clashing with the graph's names) with a **Name** row and a **Value** row of its type; then **Persistent Local Bool** and so on, and an **Array** of each, each declaring a new persistent local (`persistent int _newInt`, section 4) with a **Name** row and a **Value** row (its `?=` first value); then **Set Global Bool**, **Set Global Int** and so on, and an **Array** of each, each setting a new global (named `newBool` and the like) with a **Name** row and a **To** row, each with a **Set Persistent Global** one after it (`persistent bool newBool = ...`); then Set, Add To, Subtract From, Multiply, Divide, Increment, Decrement. (Globals declared at the top, and script variables, are added in the Global Vars and Script Vars lists.) A node's variable rows know a local's type only where the local is visible: after its Local node, in that chain and the blocks inside it.
  - **Arrays:** Push, InsertAt, Pop, RemoveAt. Then a group per command category (commands without one are under **Commands**), and **This Script** for the script's own functions. Commands whose value must be used aren't offered.
  - A new node's **fields start empty**, and it doesn't compile until they're filled in (section 5): nothing runs with a made-up value. The only things filled in are names a node needs to read at all, chosen not to clash with any name in the graph: a For's Var (`_i`) and For Each's Variable (`_item`). Compile puts the error on the first empty field.
  - Dragged off a pin, the new node is wired to it. If that pin already had a wire, the new node goes **in the middle** of it.
- **Nodes:** drag to move (saved positions are rounded to whole grid units). Delete removes the selected nodes. The entry node can't be moved or deleted: it stays at (0,0), even when it's dragged along with other nodes.
- **Copy, Cut, Paste, Duplicate** (Ctrl+C, Ctrl+X, Ctrl+V, Ctrl+W), as in Blueprint. Pasted nodes are centred on the mouse, keep their places relative to each other, and are selected. Wires between copied nodes are kept; wires to nodes that weren't copied are dropped. Each pasted node gets the next free NodeID. Nodes can be pasted into another graph of the script or another script; variables they use that the new graph doesn't declare fail to compile until they're declared there. The entry node isn't copied, and Bango nodes can't be pasted into a Blueprint (or Blueprint nodes into a Bango graph). The clipboard holds Unreal's text form of the nodes, not Bango code.
- **Wires:** drag between exec pins. Each pin has at most one wire, so a new wire replaces the old ones. Wires that would form a loop are refused.
- **Comments:** edit a node's comment bubble as in Blueprint.
- **Undo / Redo** (Ctrl+Z / Ctrl+Y) undo every kind of change above.
- **Compile** checks the script as it would be saved. The first error is shown on its node (with the error's field outlined in red) and the view jumps to it; a notification repeats the message. A clean compile says so.
- Compile also shows **warnings**, which don't stop the script from compiling or running: each placeholder row that is *missing* or `nil` gets a yellow outline (its tooltip says why) and its node a **WARNING!** banner. If there are warnings but no error, the view jumps to the first one and the notification says how many there are. An error on a node replaces its warning banner. Any edit to the node clears its warnings until the next Compile.
- **Save** writes the file in the saved layout above. If the file was changed outside the editor since it was opened (and Keep Mine wasn't chosen for that change), Save asks before overwriting it.
- If the Bango Scripts tab closes with unsaved changes, each changed script is kept in `Saved/Bango/Unsaved/<script>.bango` and the output log says so. (Closing a script tab asks instead; answering No throws the changes away.)
- Functions and parameters are added, renamed, removed and edited in the script editor's **Functions** and **Inputs** lists (above). Not yet: adding extra values to variadic commands other than through placeholders, and updating calls to a function when its parameters change.

---

## 13. Deferred / later
- A level-placed "Bango Script" component that shows a script's parameters as editable fields
- Maps
- Rotators, and commands for them
- A deterministic random source, seedable and saved with the game, used by every random command (`Random`, `RandomInt`, `RandomBool`, `Chance`), so a run can be replayed exactly
- Debugger: while following a copy that failed, keep a faint steady outline on the nodes that led to the error (its trail), instead of only flashing them
- Graph editor: opening a script's editor in a window of its own, a pop-up for editing long text, updating a function's calls when its parameters change, an alphabetical-sort toggle for the function list, adding extra values to variadic commands, and asking before the tab closes with unsaved changes

---

## 14. Example

```
#TEXT_NAMESPACE "Examples.Things"

global int foundThings;
global bool playerHasGun;
global string[] questLog;

function void Nag()
{
	@john Speak("Find a gun.");    //@20(0, 0)
	AwaitSpeak();                  //@21(0, 1)
}

if (!isNil(foundThings) && foundThings >= 10)   //@4(0, 3)
{
	WriteScreen(ToString(TEXT("FoundTen", "You found at least 10 things!")));    //@5(1, 4)
	questLog Push("Found 10 things");              //@6(1, 5)
}

for (int _i = 0; _i < 3; _i++)     //@7(0, 6)
{
	WriteScreen(ToString(FormatText(TEXT("Countdown", "Countdown: {0}"), 3 - _i)));    //@8(1, 7)
	Sleep(1.0);                    //@9(1, 8)
}

label Check;                       //@10(0, 9)
if (isNil(playerHasGun))      //@11(0, 10)
{
	@john Speak("Congrats! You found a bug.");     //@12(1, 11)
	AwaitSpeak();                  //@13(1, 12)
	return;                        //@14(1, 13)
}
else
{
	if (!playerHasGun)             //@15(2, 11)
	{
		Nag();                     //@16(3, 12)
		Sleep(Random(3.0, 5.0));   //@17(3, 13)
		goto Check;                //@18(3, 14)
	}
}

forEach (_entry in questLog)       //@19(0, 15)
{
	if (!isNil(_entry))         //@22(1, 16)
	{
		WriteLog(_entry);               //@23(2, 17)
	}
}

@john Speak("Great, you found a gun.");  //@24(0, 18)
AwaitSpeak();                            //@25(0, 19)
```

`@john` is the actor whose Bango ID component is named `john`; the script fails at that line if no such actor is in the level. `Speak` and `AwaitSpeak` are example game-specific commands, not built-ins.

---

## 15. Script assets

*Built in stages (below); it replaced the script files in a `Content/Bango` folder.*

Scripts become assets: a **Bango Script** asset (`UBangoScriptAsset`, a `.uasset`) can live anywhere in Content, is found by the Asset Registry, is packaged like any asset, and can be referenced like one (renaming or moving it in the Content Browser keeps the references). A script asset is one of two kinds:

- **Embedded:** the script's text is stored in the asset. Made with the Content Browser's **Add > Bango Script**. Edited only in the editor.
- **Linked:** the script's text is a `.bango` file next to the asset, with the same name (`Quest/Intro.uasset` and `Quest/Intro.bango`). **The file always wins:** it is the script; the asset keeps a copy of its text (for packaged games and the runtime), refreshed whenever the file changes. The file can be edited in the graph editor or anything else (VS Code).

### Linking
- **Importing:** a `.bango` file that appears in Content, while the editor runs (saved from another editor, copied in) or since it last ran, is **imported automatically**: a linked asset is made next to it, and a notification says so. Dragging a `.bango` into the Content Browser does the same.
- **Keeping the copy current:** the editor watches Content for changes to `.bango` files. When a linked file changes, its asset's copy is refreshed from it (and the asset saved). When the editor starts, every linked asset whose file changed while it was closed is refreshed the same way. A hash of the file's text, kept in the asset, tells a real change from the editor's own save.
- **Saving in the graph editor:** for a linked script, Save writes the `.bango` file, then refreshes the asset's copy and saves the asset. For an embedded script, Save writes the text into the asset and saves it. With source control, Save checks out what it writes (both files for a linked script).
- **Moving and renaming:** moving or renaming a linked asset in the Content Browser moves or renames its `.bango` file too, so they stay side by side.
- **Deleting the file:** when a linked asset's `.bango` file is deleted, the asset isn't deleted: it becomes embedded (keeping its last copy of the text), and a notification says so. Deleting the asset leaves the file, which would then be imported again: so deleting the asset asks whether to delete its file as well.
- **Commands** (the asset's right-click menu): **Export to .bango** (embedded → linked: writes the file next to it), **Unlink** (linked → embedded: keeps the text, leaves the file, which is then ignored for this asset), and, for a linked asset, **Show .bango File** (in the file browser) and **Edit in External Editor** (opens the file with the system's editor for `.bango` files).
- A `.bango` file that isn't next to an asset of the same name is always a new script to import; a file next to an embedded asset (after Unlink) is left alone.

### Naming scripts
- A script's name is its **asset path**, without the asset name repeated: `/Game/Quests/Intro`. Errors show it with `.bango` (`/Game/Quests/Intro.bango(12:5)`).
- **From a script** (`Exec`): a path is **relative to the calling script's folder**: in `/Game/Quests/Start`, `Exec("Intro")` starts `/Game/Quests/Intro` and `Exec("../Shared/Greet")` starts `/Game/Shared/Greet`. A path starting with `/` is a full asset path (`Exec("/Game/Shared/Greet")`). `..` can't go above the content root (`/Game`, or a plugin's).
- **From Blueprint and C++** (the Dynamic Path spawn node, `UBangoScriptSubsystem::Spawn` with a string): a path starting with `/` is a full asset path; one without is relative to `/Game` (`"Quests/Intro"` is `/Game/Quests/Intro`).
- **The Spawn Bango Script node** *(built)* picks its script with an asset picker (a Bango Script asset reference) (section 10). C++ can also spawn an asset directly (`Spawn(UBangoScriptAsset*, Args)`).
- Backslashes and a trailing `.bango` are still accepted in paths.
- **Exec paths are checked** (v0.240): saving a script asset, Validate Assets, and a cook with `-RunAssetValidation` report, as an error, each `Exec("...")` whose path is written as a string (its whole first argument) and isn't a script path, or doesn't lead to a Bango Script asset: *"Bango: Exec(\"Intro\") on line 3 of /Game/Quests/Start runs /Game/Quests/Intro, but there's no Bango Script asset there..."*. Disabled and disconnected code isn't checked, nor a path worked out while running (`Exec(_name)`).

### Runtime
- Spawning loads the asset if it isn't loaded (a synchronous load), then compiles its text on first use, as now. The compiled script is cached per asset and reused until the asset's text changes.
- **Hot reload** (section 11) works from the asset: when a script's asset changes in the editor (saved in the graph editor, or its linked file changed and was refreshed), running copies switch to the new version as now.
- **Save Bango State** stores each running script's asset path.
- The **Script Directory** project setting, and the packaging setting for `Content/Bango`, are gone *(built)*. The graph editor only opens script assets.

### Translation
*(built)* A Bango Script asset reports its script's texts to Unreal's asset gathering itself, with their namespaces, keys and translator notes (a gathering callback for the class, run when the asset is saved): see section 11, Translation. Embedded and linked scripts alike; nothing extra is stored in the asset. Gathering `.bango` files as text files is no longer needed, and would gather linked scripts twice.

### The graph editor
- **Opening a script asset** (double-clicking it in the Content Browser) opens the **Bango Script editor** *(built)*: the graph editor, filling the window, with no tabs (there's no Details tab: the asset's only property, whether it's linked, is the **(LINKED)** label in the toolbar). Its script's name is its asset path. A linked script is read from its `.bango` file (if the file can't be read, the asset's copy is shown); Save writes the file (checking it out with source control), then the asset's copy, and saves the asset; for an embedded script, Save writes the asset and saves it. The window's own Save (File menu) does the same, and closing it asks about unsaved changes. Running copies of the script pick up the saved text (hot reload).
- **The Bango Scripts tab** *(built)* lists every Bango Script asset from the Asset Registry, by asset path without `/Game/` (`Quests/Intro`), or in their folders (a root per content root: Content first, then plugins'; only folders that hold a script). It follows script assets as they're added, renamed and deleted. Opening one gives it a tab there, titled with its name, with the same editor as the asset's own window (above).
- A linked script shows its file's path under the toolbar, and the editor's existing changed-on-disk handling (section 12) watches the `.bango` file. For an embedded script it watches the asset instead (changed by source control, say).

### Inline scripts
An **`FBangoInlineScript`** (a struct, usable in C++ and Blueprint) holds a script in a property of any class: `UPROPERTY(EditAnywhere) FBangoInlineScript OnTriggerActivation;`. An **`FBangoInlineCondition`** holds a condition the same way (section 10, Conditions): its box is checked as a condition, and below it a line says when it's checked if watched (*"Checked again when a global or input it reads changes."*, or *"Checked every 0.5 s: it calls HasItem."*), with its **Poll Interval** shown only while it needs polling. Both are built on `FBangoInlineScriptBase` (its text and inputs signature), which isn't used on its own; what's said here of inline scripts is true of both, except spawning, which is for scripts. It's for small scripts that belong to one thing, usually a line or two: `Sleep(4); player AddItem("Pistol"); WriteScreen("You got a pistol!");`. It can start with a `#inputs (...)` line, whose values its spawner passes, in order.

- **In the details panel**, it's a box to type the script in, with the script text pane's colours and autocomplete. It grows with the script up to about ten lines, then scrolls. What's typed is applied when the box loses focus, as one undoable change (for every selected object). With several objects selected whose scripts differ, it says **Multiple Values** and can't be typed in.
- The **Edit** button (an icon over the box's top-right corner, 75% opaque, or 10% while the box has keyboard focus so it doesn't hide the text being typed, unless it's hovered; with a background only while hovered) opens the full graph editor on the script, in a **window of its own**, titled with the object and the property ("Door 1: On Opened", with a `*` while it has unsaved changes). **Save** there writes the property, as one undoable change; closing the window asks about unsaved changes. While the window is open, the property's box can't be typed in: it's darkened, with **Editor open. Click Edit to focus it.** over it in yellow, and the Edit button brings the window to the front instead. Each property has at most one window. Edit needs a single selected object.
- A change made to the property elsewhere while its window is open (undo, paste, Reset to Default) is treated as an outside change to a file: with no unsaved changes, the window reloads it; otherwise a bar offers Reload or Keep Mine, and Save asks before overwriting it.
- Saving from the graph editor writes the script in the saved layout, as for any script: compact unless it has `#USES_GRAPH_EDITOR` (kept as it was written, until the graph changes it: section 12), in full (with section headings and node metadata) if it does (section 12). Inline scripts have no `.bango` file to link.
- **A script with node metadata isn't typed in its box**: it's laid out for the graph, so it's edited in the window. The box shows it without its metadata, read-only, with a note centred at its bottom (clear of its scrollbars): **Has graph layout**, whose tooltip says to click Edit for the full editor, or right-click > Make Editable Inline to remove the layout. Clicking the box makes the note flash yellow twice, so it's seen (selecting and copying text still work). **Make Editable Inline**, on the box's right-click menu, asks first (*"This action will remove all node metadata. The graph representation of this script will lose all layout information. Proceed?"*, Yes / Cancel), then takes them off, line by line: each line's metadata, the section headings, the `#USES_GRAPH_EDITOR` line and reroute lines go, and everything else is kept as it's written (it isn't reformatted; a blank line a heading leaves doubled goes too), as one undoable change, and the box can be typed in. It's also offered for a script with only the `#USES_GRAPH_EDITOR` line.
- **Spawning** one: from C++ with `UBangoScriptSubsystem::Spawn(Script, Args, Owner)`, or Blueprint's **Spawn Bango Inline Script**, whose arguments are built with Make Bango Args and the Add Bango Arg nodes (section 10). The values are matched to its `#inputs` line when it starts. Its compiled program is kept by its text, so spawning it again doesn't compile it again. A running copy is saved with its text, and isn't hot reloaded. While its window is open, the Debug dropdown lists the running copies of it (found by its text, as last saved there).
- **Its ID** (`ScriptId`, an `FGuid`): the editor gives an inline script one the first time its text is set, in its box or its window, and it's kept from then on, through edits and undo of later edits; its persistent variables are kept under it (section 4, Persistent variables). It isn't shown. Every object of a Blueprint class has its class's, and a placed object copied in the level keeps it: the owner tells them apart. A script copied into another property of the **same** object (a duplicated array element, say) keeps it too, and the two then share their persistent variables until one is given a new ID: data validation finds those (Checking IDs, below). A script made in C++ has none unless its code gives it one.
- **Checking IDs.** Two inline scripts of one owner with the same ID would share their persistent variables, and one with text but no ID keeps them for its text, so both are **errors** in Unreal's data validation, each with a **fix** ("Give it a new ID") in the Message Log, which gives that script a new ID (save afterwards):
  - *"Bango: the inline scripts 'OnOpened' and 'Steps[1]' on 'BP_Door' have the same ID (one was copied from the other), so they'd share their persistent variables. Give 'Steps[1]' a new one with the fix."*
  - *"Bango: the inline script 'Trigger.OnEnter' on 'Door_3' has no ID, so its persistent variables would be kept for its text, and start again whenever it's edited. Give it one with the fix (or edit it once)."*
  - **One owner** is a Blueprint (its default object and its components' templates, including inherited ones it changes), an actor in a level (with its components), or any other asset. A component's scripts count with its actor's, since a host may spawn them with the actor as the owner. A placed actor's script that has its Blueprint's text and ID is the Blueprint's to fix, and is reported there, not on each actor.
  - It runs whenever Unreal's data validation does: **when an asset or a level is saved** (Project Settings > Data Validation > Validate On Save), on **Validate Assets** (right-click a folder or assets in the Content Browser), and **when cooking** with `-RunAssetValidation -ValidationErrorsAreFatal` (for packaging, `-AdditionalCookerOptions="-RunAssetValidation -ValidationErrorsAreFatal"`), where an error fails the cook. Those flags run every validator in the project, not only Bango's; there's no setting that turns cook validation on by itself.
  - **In a Development or Test build** (not Shipping), the first time an actor spawns an inline script that has persistent variables while its level lasts, its and its components' scripts are checked once, and two with the same ID are noted on screen. The console variable `Bango.CheckInlineScriptIds` (on by default) turns it off. Shipping checks nothing.
  - In C++: `Bango::ForEachInlineScript(Object, Visit)` visits an object's inline scripts with where each is (`"Steps[2].Script"`), `FindInlineScriptAt(Object, Path)` finds one again, `GetInlineScriptIdUnit(Actor)` is an actor and its components, and `FindInlineScriptIdProblems(Objects, bMissing)` gives one owner's problems (`FBangoInlineScriptIdProblem`). The validator is `UBangoInlineScriptIdValidator`, in the BangoScriptsEditor module.
- **`SetHolder(Component)`**: for a host component that keeps inline scripts and spawns them with its actor as the owner (so `self` is the actor), call it on each script when the component is registered (`OnRegister`), so that their persistent variables are kept for the component, not shared by every such component on the actor. It isn't saved. A host that passes the component itself as the owner doesn't need it.
- **Inputs signatures** (`BangoInputsSignature.h`): a C++ class can give its inline scripts their inputs itself, so the script uses them without an `#inputs` line. In the class's constructor it registers each list of inputs once, by name, for its templates only, and points each property at one:
  ```cpp
  ABangoTrigger::ABangoTrigger()
  {
  	if (IsTemplate())
  	{
  		Bango::RegisterInputsSignature(this, TEXT("Activation"), {
  			{ TEXT("entity _trigger"),   TEXT("The trigger itself.") },
  			{ TEXT("entity _activator"), TEXT("The first matching actor inside with a Bango ID, or nil.") },
  			{ TEXT("entity[] _inside"),  TEXT("Every matching actor inside with a Bango ID.") },
  			{ TEXT("int _count") },
  		});
  	}
  	ActivatedScript.UseInputsSignature(this, TEXT("Activation"));
  	Condition.UseInputsSignature(this, TEXT("Activation"));
  }
  ```
  - Each input is written as in an `#inputs` line, without a default (its owner always passes it), with an optional description for the editor. **Names should start with `_`**: one that doesn't is reported as an error (*"Predefined script inputs should begin with an underscore: 'count'. Please rename it to '_count'."*), but still works. An input that doesn't read, has a default or repeats a name is an error, and the signature isn't registered.
  - It's registered for the class of `this` (the most derived: a Blueprint subclass gets its own copy), or, with `nullptr` for `this`, as a **global** signature, used with `UseInputsSignature(nullptr, Name)` (usually registered at module startup). Registering a name again for the same class replaces it, so a subclass's constructor can replace its parent's; the same list again changes nothing. Calling it for an object that isn't a template (a class default object or an archetype) is refused with an error, since every instance would register it again. It's safe on any thread (class default objects can be made while a level loads).
  - `UseInputsSignature` isn't saved: each object sets it in its constructor, and editing, pasting or undoing the script's text doesn't change it. So it's for C++ classes only: an inline script that's a Blueprint variable, or in a Blueprint struct, has none.
  - The script's **parameters are the signature's inputs**, in order: it reads `_trigger` and the others as it would an `#inputs` line's, and its owner passes their values in that order (`Spawn(Script, Args, Owner)`, `EvaluateCondition(Handle, Error, Args)`). It **can't have an `#inputs` line** (*"This script's inputs are given by BangoTrigger's 'Activation': _trigger, _activator, _inside, _count. Remove the #inputs line; the script can use them as they are."*), and a local in its main graph can't have an input's name (a function's can: functions don't see them). A signature that isn't registered (a misspelt name) is an error when it's compiled, and the script doesn't run.
  - A running copy is saved with its signature's class and name, so it's compiled the same when it's restored (section 11).
  - **In the editor**: the details panel's box and the script editor window compile it with its inputs as you type, autocomplete offers them as parameters (with their descriptions), and they're coloured as parameters. The window's SCRIPT INPUTS list shows them read-only above the (empty) list of the script's own, each with its description and whose signature it is in its tooltip; they can be dragged onto the graph like the other variables, and **+ Add** is off. The Script Start node lists them first. A signature that isn't registered is shown as the script's error. With several objects selected whose scripts have different signatures, the box uses none.
- **Instance inputs** (`FBangoInlineScriptBase::SetInstanceInputs`): one object's own inputs for one of its inline scripts or conditions, **after its signature's**. They're for constants that differ from one placed object to the next and that several of its scripts share: a light trigger's `_red` and `_blue`, used by both On Activated and On Deactivated, instead of the same vector written in each.
  ```cpp
  // Whenever the component's constants change (OnRegister, PostLoad, PostEditChangeProperty, undo):
  TArray<FBangoInputDecl> Own = { { TEXT("vector3 _red"), TEXT("The light's colour when it's on.") }, { TEXT("float _speed") } };
  ActivatedScript.SetInstanceInputs(Own);
  DeactivatedScript.SetInstanceInputs(Own);
  Condition.SetInstanceInputs(Own);
  ```
  - Each is written like a signature's input: a type and a name, no default (its owner always passes it), with an optional description for the editor. Any type an input can be, arrays included.
  - **The script's parameters are the signature's inputs, then these**, in that order. Its owner passes their values in that order too (`Spawn`, `EvaluateCondition`), or by name for watches (`SetGroupInputs({ { TEXT("_red"), Red } })`). The script can't have an `#inputs` line, and its main graph's locals can't have their names, as for a signature's.
  - They work **without a signature** too: they're then all the script's inputs.
  - **They belong to the struct, not its owner**: a script on a component is spawned with its actor as `Owner` (`self`), and still has its component's instance inputs.
  - **The owner sets them** when it's set up (its constructor, `PostLoad` or `OnRegister`) and again whenever its list changes (`PostEditChangeProperty`, undo, and for a component `PostApplyToComponent`). Setting the same list again does nothing, so it can be called freely. An empty list takes them away. Unlike `UseInputsSignature`, **the list is kept on the script as a property** (`InstanceInputs`, not shown in the details panel), so it goes wherever Unreal copies the script's owner by its properties without telling the owner: a Blueprint's component is made again from the Blueprint every time its actor's construction script reruns (after any edit to the placed actor), and is then given back what was edited on it, the list included. Before v0.86 the list was lost there, and the scripts of a Blueprint's component didn't know its own inputs.
  - **Wrong ones** make `SetInstanceInputs` return false, with the error in its `OutError` (or reported, without one): a declaration that doesn't read, one with a default, or a name that another instance input or one of the signature's inputs has (*"This object's own input '_count' (SetInstanceInputs) has the name of an input of BangoTrigger's 'Activation'. Rename it."*). The script then doesn't compile, with that as its error (in the editor too), until they're set right. A name that doesn't start with `_` is reported, once, but works.
  - **Another list is another program**: the compiled-program cache, registered conditions and watch groups tell scripts apart by their inputs' names and types as well as their text. Scripts with the same signature and the same list share one (`FindInputsSignature` gives them the same object, with `NumInstanceInputs` saying how many of its inputs, at the end, are the object's own).
  - **A running copy is saved with them** (their declarations; their values are saved as its parameters), so it compiles and carries on the same after loading, whatever its owner's list is by then.
  - **In the editor** they're treated as the signature's are: compiled with as you type, offered by autocomplete with their descriptions, coloured as parameters, listed read-only in SCRIPT INPUTS after the signature's (their tooltips say *Given by this object (its own inputs)*), and listed on the Script Start node. When the owner changes its list, an open box or script editor window checks the script again within a moment, without its text being edited. With several objects selected whose lists differ, the box uses no given inputs, as for different signatures.
- *Still to come (stage 3):* gathering their `TEXT`s for translation, through an editor-only list of `FText`s kept in the struct, which Gather from Packages finds like any text property.

### Value widgets
The script editor's widgets for a value's type and a fixed value are public, in the editor module **BangoScriptsScriptEditor** (`BangoValueWidgets.h`), so another editor module can use them: a details panel row for a constant, say. They need no script editor, document or graph: a type, a value's text and callbacks. SCRIPT VARS and GLOBAL VARS use these same widgets. A value is kept as **Bango text** (what a script would have after `=`), which `Bango::ParseFixedValue` (section 4, Fixed values) turns into a value, in the editor and while playing.
```cpp
// Build.cs: PrivateDependencyModuleNames.Add("BangoScriptsScriptEditor");
SNew(SBangoTypePicker)
	.Type_Lambda([this]() { return Constant.Type; })                       // "vector3"
	.OnTypePicked_Lambda([this](const FString& Type) { SetType(Type); })

SNew(SBangoValueBox)
	.Type_Lambda([this]() { return Constant.Type; })
	.Value_Lambda([this]() { return Constant.Value; })                     // "[0, 0, 100]", or empty
	.OnValueCommitted_Lambda([this](const FString& BangoText) { SetValue(BangoText); })
```
- **`SBangoTypePicker`**: a button showing the type's icon (with `ShowTypeName`, its name too), whose menu lists `Bango::GetValueTypeNames()`: each type, then **Array of** each. It reports the type picked (`OnTypePicked`) and changes nothing itself. `SBangoTypePicker::MakeTypeMenu` is the menu alone.
- **`SBangoValueBox`**: a one-line box for a fixed value of a type, **typed as a graph node's field is**: a string or a text as plain words, without quotes (`=` first to write code instead, like `=nil`), and anything else as code (`5`, `[0, 0, 100]`, `@john`, `true`).
  - It's **checked as it's typed**: a value that isn't right shows an error mark on the box, with why. Unless `OnCheckValue` is given, the check is `Bango::ParseFixedValue`, so it's the same check as when the value is read.
  - **Committing** (Enter, or the focus leaving): a value that passes is reported as Bango text (`OnValueCommitted`; empty for none); one that doesn't is dropped, the box goes back to the value it had, and `OnValueRejected` gets why. Escape goes back too.
  - A **`text`** typed as plain words is written `TEXT_INV("words")`, or, with a `TextNamespace`, `TEXT_NS("Namespace", "<a new key>", "words")` (retyping it keeps its key). `UseScriptNamespace` is for values inside a script, where it's a `TEXT`.
  - It's a plain text box: no autocomplete or colouring (SCRIPT VARS has none either). For an entity, a caller can show an actor picker instead, as a constant's row does (Constants, below).
- **`SBangoActorNamePicker`**: a small button, with the entity icon, whose menu lists **the actors in the open level that have a Bango ID component with a name**, as `@name`, sorted, with each actor's level label as its tooltip; typing in the open menu searches it. It reports the name picked (`OnActorNamePicked`) and changes nothing itself. It's for an entity kept as text, which only a named Bango ID can be: an actor without one isn't listed (a constant's row picks any actor, Constants below). While no level is open in the editor, or none of its actors has a name, the menu says so.
  - **A value box shows one beside the box when its type is `entity` or `entity[]`**: picking an actor makes an `entity`'s value `@name`, and adds `@name` to the end of an `entity[]`'s list (`[@mary]` becomes `[@mary, @john]`; none or `nil` becomes `[@john]`), reported like a typed value (`OnValueCommitted`). So SCRIPT VARS and GLOBAL VARS rows of those types have it.
  - **A graph node's entity fields have one too** (a command's target, an argument of type `entity`): picking an actor fills the field with `@name`, as if it had been typed. A field that takes a variable's name has none.
- **When the type changes, the value is cleared** (none, so `nil`), since a value made for the old type rarely fits the new one; a value of `nil` stays. The widgets don't hold both, so whoever does applies it: `SBangoValueBox::GetValueAfterTypeChange(Value)`. The name isn't touched.

### Node decorators
Another editor module (BangoYap's, say) can change how the graph editor draws the nodes of its own commands, by registering a **decorator** for a command's name. Include `BangoNodeDecorator.h` (the BangoScriptsScriptEditor module; the layout it hands over is `FBangoNodeLayout`, in `BangoGraphLayout.h`, in the BangoScripts module):

```cpp
class FSpeechLineDecorator : public IBangoNodeDecorator
{
public:
	virtual TOptional<FLinearColor> GetTitleColor(const FBangoNodeDecoratorContext& Context) const override { return FLinearColor(0.55f, 0.25f, 0.05f); }
	virtual TSharedPtr<SWidget> MakeFieldValueWidget(const FBangoNodeDecoratorContext& Context, int32 FieldIndex) override
	{
		if (Context.Layout->Fields[FieldIndex].Label != TEXT("Mood"))
		{
			return nullptr; // the usual box
		}
		// A list of moods; picking one does Context.SetFieldValue(FieldIndex, TEXT("\"Happy\""), Error).
		return MakeMoodPicker(Context, FieldIndex);
	}
};

// StartupModule:
Bango::RegisterNodeDecorator(TEXT("SpeechLine"), MakeShared<FSpeechLineDecorator>());
// ShutdownModule (before the module's code is gone):
Bango::UnregisterNodeDecorator(TEXT("SpeechLine"));
```

- It's used for the nodes that call the command: a command's node, or a block command's (the command's name is the layout's `CallName`).
- **What it can change** (`IBangoNodeDecorator`; each is optional, and by default the node is drawn as usual): `GetTitle`, `GetTitleColor`, `GetTitleIcon` (an `FSlateIcon` before the title, and its tint), `GetTooltip` (the node's number still follows it), `MakeFieldValueWidget` (the widget for one field's value, in place of the usual box; the field's label and type icon stay), `HidesField` (leaves a field's row out; it's still in the text), `MakeFieldsArea` and `MakeRowsArea` (below).
- **What stays the graph editor's**: the pins and wires, the other fields and typing in them, autocomplete, undo, compile errors, the debugger's outline, disabling, copying and pasting.
- **The node's text is still what's saved.** `FBangoNodeDecoratorContext` gives the command's name, the node's layout (its fields, each with its text as written), its text, whether it's a block command's node and whether it's disabled, and `SetFieldValue(FieldIndex, Value, OutError)`: it sets a field to `Value` written as it would be in the script (`"Happy"` with its quotes, `TEXT("UXA010", "Hello")`, `2`; `Bango::GetFieldValueFromTyped`, in `BangoGraphEdit.h`, makes that from what a person typed), as one undoable change, the same as typing it in, and the node is drawn again. A value the field can't take is refused, with why.
- The field widgets and the areas are made again each time the node is drawn again (after every change), so they can simply show what the layout says. The title, colour, icon and tooltip are asked for as the graph is drawn.
- Registering again for the same name replaces the decorator. Nodes already on screen pick it up when they're next drawn again. **Unregister it when the module shuts down**: the graph editor would otherwise keep a decorator whose code is gone.
- **A command with entries**: the context also has `bEntries`, each entry's condition (`EntryConditions`, empty for `entry:`), whether it's disabled (`EntryDisabled`), the default's entry (`DefaultEntry`, the last, or -1), and `SetEntryCondition(Entry, Condition, OutError)`, one undoable change as `SetFieldValue` is. While the debugger follows a copy of the script with the block open, `bHasEntryDebug` is true, with `DebugEntryPassed` (each entry) and `DebugRunningEntry` (-1 none); the node is drawn again when they change. In a decorator's areas (below), `Context.MakeEntryConditionWidget(Entry)` makes the usual box for an entry's condition (typing, Tab and Shift+Tab between the boxes, the *Always* hint, the error outline; for the default, its Default box), to put in its row; `Context.MakeEntryConditionWidgetWithView(Entry, View)` the same box, showing and editing `View.Shown` (an `FBangoConditionView`) and writing `View.Write(Typed)` (unbound: as typed) when it's committed, for a row whose own button stands for part of the condition (a **Skip if:** for the `!( )` around it: shown `HasMet(@guard)`, written `!(Typed)`), and showing `View.HintText` while it's empty (v0.170; unset: *Always*; set empty: nothing); `AddEntry()` adds an entry (after the others, above the default; its box opens for typing) and `AddDefaultEntry()` the default (`bCanAddDefaultEntry` says whether it can be), as the Add pin button and the node's menu do.
- **An entry's jump tag** (v0.185): `MakeEntryJumpTag(Entry)` gives the jump tag (`SBangoJumpTag`, as a free Then pin has: section 12, Then jumps) for entry Entry's `-> label`, bound to it (typing in it calls `SetEntryGoto`, one undoable change), red when the graph has no such label. It's the entry's goto anchor too: its line starts at its right side, wherever it's drawn (render transforms count), so it needs no `MakeEntryGotoAnchor` around it. Use it in `MakeRowsArea` or `MakeFieldsArea`, once per entry; the decorator places it, and decides whether it shows (always, or only when the entry jumps). `SBangoJumpTag` is public too, for a decorator that binds one itself (`Label`, `LabelExists`, `OnSetLabel`, `OnDrawn`, `EmptyToolTip`).
- **An entry's flag badge** (v0.204): `MakeEntryFlagToggle(Entry, FlagName)` gives the flag badge (`SBangoFlagToggle`, as a node's once badge: section 12, Once badges) for entry Entry's flag FlagName: `once` or `fallback`, or a flag the command declares (`EntryFlagInfos`). It's bright when the flag is set and dim when it isn't; red when it's set where it doesn't belong (a fallback out of place, a flag the command doesn't declare), so it can be taken off; clicking it sets or clears the flag (`SetEntryFlag`, `SetEntryCustomFlag`: turning one on turns off those it excludes) as one undoable change, with a notification if that's refused; it can't be clicked while a game plays in the editor. The decorator places it and decides when an off one shows. `SBangoFlagToggle` is public, for a decorator that binds one itself (`Icon` or `Label`, `IsOn`, `Warning`, `IsEditable`, `OnToggled`, called on the next tick so a change that draws the node again is safe), with `Bango::GetEntryFlagIcon(Flag)` (the built-in flags') and `Bango::GetEntryFlagIcon(FlagInfo)` (a declared flag's, from its `IconStyle` and `IconBrush`). `FBangoHoverReveal` keeps the once badge's timing: `Update(bHoveredNow)` is true while the area is hovered and for 0.4 seconds after.
- **Goto lines from entries** (v0.175): `MakeEntryGotoAnchor(Entry, Content)` gives Content wrapped so that entry Entry's goto line (section 12, Pins and wires) starts at its right side, halfway down, where it's drawn (render transforms count, so a badge hanging outside the node works). Use it in `MakeRowsArea` or `MakeFieldsArea`, once per entry, around what shows the entry's `->`. Without one, the line starts at the node's right side, halfway down. The line follows the anchor as it moves or grows (it's drawn each frame).
- *(Since v0.156 there's no `default:`: the context's default fields (`DefaultEntry`, `AddDefaultEntry`, `bCanAddDefaultEntry`, `bAddsDefaultItself`, `bDefaultUnreachable`, `bDefaultMissing`, `DefaultProblem`) are always empty or false.)*
- **Slot entries** (v0.157): the context has each entry's `EntrySlots`, `EntryIds`, `EntryGotos` and `EntryFlags` (`Bango::GraphEntryOnce`, `GraphEntryFallback`, and `GraphEntryKeyed`, not a flag the line writes, for an entry keyed by its text, v0.160), `EntryKeys` (v0.160), and `SetEntrySlot(Entry, Slot, OutError)`, `SetEntryGoto(Entry, Label, OutError)` and `SetEntryFlag(Entry, Flag, bOn, OutError)`, each one undoable change. The command's own flags (v0.171): `EntryFlagInfos` (what the command declares), `EntryCustomFlags` (per entry, the names of those it has, a space between) and `SetEntryCustomFlag(Entry, Name, bOn, OutError)` (on turns off the flags it excludes and those that exclude it). Each entry's command is its one statement (`EntryStatements[Entry][0]`, when it's drawn in its row): `SetNodeText` changes it, `InsertEntryStatement(Entry, 0, ...)` gives an entry with none one, and `RemoveEntryStatement(Entry, 0, ...)` takes it out. A command with entries and no decorator gets BangoScripts' own (`Bango::FindNodeDecoratorFor`), which draws them so.
- **A node's whole text**: `SetNodeText(NewText, OutError)`, on a command node's context and on each statement's in `EntryStatements`, replaces its whole text with `NewText`, written as in the script (`"santa" SayM(TEXT("XMS010", "Hi"), TEXT("XMS010_ChildSafe", "Hi"), "Happy")`; a statement with a block without it, or with an empty `{ }`), as one undoable change, and the node is drawn again: for changing the command and its arguments together, a `Say` into a `SayM`, which `SetFieldValue`, a field at a time, can't. It keeps its comment, its ID and position, whether it's disabled, and its wires. It's refused, with why, unless it's still **one call of a command, of the same kind**: one with a block for one with a block, so its Body (or an option's pin) and its wire stay, and one without for one without; not an assignment or a declaration. A statement must be one its entry holds; a node whose entries are drawn in their rows keeps its command (another might hold other things). The node's decorator is then the new command's, if it has one (Say and SayM can share one).
- **Moving to another node**: every context has its node (`GraphNode`, the `UEdGraphNode` the graph panel's `SGraphNode::GetNodeObj` gives; a statement's context, its node's), to name it to another node's moves (a drag from one node to another). A command with entries' context has:
  - `MoveEntryStatementToNode(FromEntry, FromIndex, ToNode, ToEntry, ToIndex, OutError)`: a statement drawn in its row goes before `ToIndex` in entry `ToEntry` of `ToNode` (an entry drawn in its row, of a node in the same graph whose entries hold it; with this node, as `MoveEntryStatement`). Its comment, ID and disabled state go with it, and an option's block: the wire on its pin moves to its new pin, so what's wired after it stays where it is, still wired.
  - `MoveEntryToNode(Entry, ToNode, ToEntry, OutError)`: the entry (its condition, whether it's disabled, its statements, and the wires on its pin and theirs) becomes entry `ToEntry` of `ToNode`, another node of the **same command** in the graph; with this node, it goes to that place in one change (`MoveEntry` moves one step). Entries stay above a default; a default goes last, and only to a node without one and without an `entry:`; an `entry:` doesn't go to a node with a default (it always passes, so the default would never run).
  - Each is one undoable change, refused with why, and both nodes are drawn again.
- **The node menu, for a row**: a command with entries' context has `SetMenuTarget(Entry, Statement)`, for a decorator's row to say what a right-click on it is for, as it goes down (in `OnPreviewMouseButtonDown`, not taking the click): entry `Entry`'s own row (`Statement` `INDEX_NONE`), or a statement drawn in its row. The node menu then has the **Entry** items for it (section 7, Commands with entries: Insert Entry Above and Below, Delete Line, Delete Entry). It's kept until the menu opens, and cleared by a right-click anywhere else on the node. `IBangoNodeDecorator::ShowsEntriesMenu(Context)` (true by default) false leaves the rest of the node menu's **Entries** section out (Add Entry, Add Default, each entry's Remove, Move and Disable, Use a Plain Block), for a node whose rows do all that. (A node with any entry drawn in its row leaves it out anyway.)
- **Dragging rows** (`SBangoEntryDragRow.h`): BangoScripts drags a decorator's rows (section 7, Commands with entries: dragging a decorator's rows; a node dragged into an entry). The decorator wraps each entry's row (its header, with its lines under it if it likes) and each statement's in an `SBangoEntryDragRow`:
  ```cpp
  SNew(SBangoEntryDragRow)
  	.Kind(EBangoEntryDragKind::Statement)   // or Entry, for an entry's own row
  	.GraphNode(Context.GraphNode)
  	.Entry(Entry)
  	.Index(Index)                            // a statement's place in its entry
  	.MakeDragVisual([...]() { return MakeCopyOfTheRow(); })   // optional: the copy under the pointer
  	.GapBelow(MakeInsertHere(Index + 1))     // optional: drawn in its gap row below it
  	.Style(MyDragStyle)                      // optional: the look
  [
  	Row
  ]
  ```
  It works out what can be dropped where and makes the move through the node (`MoveEntryStatement`, `MoveEntryStatementToNode`, `MoveEntryToNode`, `MoveEntryStatementToGraph`, `MoveEntryToGraph`, `RemoveEntryStatement`, `RemoveEntry`), reporting a refusal in a notification. It tells the node what its menu is for on a right-click (as `SetMenuTarget`), selects the node on a click and starts the drag from any part of it that doesn't take the click itself. Optional: `bCanDrag` (the default entry never is), `DragLabel` (shown with no `MakeDragVisual`), `OnRightClick`, `bShowsTrash` (true) and `CanDrop`, to narrow what it takes. Every row keeps a gap space below it (and the first entry above it), drag or not, so nothing moves when a drag begins. `SBangoEntryDragRow::MakePlaceGap(Owner, Place, Kind)` is a gap for a place with no row of its own (an empty entry's first line, under its header), and `MakeGrip(Owner, ToolTip, bFullHeight, Middle, MiddleSize)` a grab handle, shown while the node is selected. **The look** is an `FBangoEntryDragStyle` (the gaps' brush, colours and sizes, the grip's and its bar's, the trash's, the copy's), passed to each row, `MakePlaceGap` and `MakeGrip`; brushes left null are the editor's (`FBangoEntryDragStyle::GetDefault()`).
  - **The rows' controls.** While the node is selected (and no game plays in the editor), the rows show their controls outside the node at its left, as Yap's fragment controls: a statement's row a column as tall as it (`ColumnInset` in from its top and bottom), `ButtonSize` wide, its right edge `ControlsGap` left of the node's edge, a full-height grab handle with the statement's **disable toggle** on its middle (`SetEntryStatementDisabled`); an entry's row, given its header (`.Header(HeaderWidget)`: drawn first, the row's other content under it), the entry's **disable toggle** (`SetEntryDisabled`) and, `ButtonSpacing` right of it, a full-height grab handle (none on the default), vertically centred on the header, the grab handle's right edge where a statement's column's is. Each holder reaches on to its row, so the pointer can cross the gap. An **insert-here +** (`InsertButtonHeight` tall, centred on the gap and overhanging it, in the statements' column) is in each statement's gap row below it, and in `SBangoEntryDragRow::MakeFirstStatementGap(Owner, GraphNode, Entry, Style)`, the place before an entry's first statement (a drop gap with its +, for under the header, where the statements start); it's hidden while a row is dragged. Clicked, it inserts what `IBangoNodeDecorator::MakeNewStatement(Context, Entry, Index)` gives (the statement as written; asked then, so it can make a new line ID; empty: nothing), with `GetInsertStatementTooltip` as its tooltip. Clicking any control selects the node, so they stay shown. Where they go is worked out from `.EdgeOffset`, how far right of the node's left edge the row starts: by default `StatementIndent` (12) for a statement's row, which a decorator indents by `Bango::NodePins::EdgeInset + StatementIndent` in its rows area, and `-EdgeInset` for an entry's, a row of the whole rows area. Their look is the style's (`ControlButtonStyle`, `EnabledIcon`, `DisabledIcon`, `InsertIcon`, `ControlIconColor`, and the sizes above); `.bShowsControls(false)` and `.bShowsInsert(false)` leave them out, for a decorator that draws its own, and `.GripToolTip` is the grab handle's tooltip.
- **Every context** also has the node's `Comment` and its compile error (`ErrorMessage`, empty for none); a command with entries' has `RemoveEntry(Entry)`, `MoveEntry(Entry, Delta)` and `SetEntryDisabled(Entry, bDisabled)`, each one undoable change.
- **Entries drawn in their rows**: for a command whose entries hold only certain commands (`.EntriesHold`), `DrawsEntryStatements(Context, Entry)` (false by default) says to draw an entry's statements in its row rather than as nodes. It's asked when the graph is made and for a new entry; the entry is drawn so only if it holds nothing but calls of those commands (and isn't a default that may hold anything). For such an entry the context has `EntryDrawsStatements[Entry]` true and `EntryStatements[Entry]`, a context for each statement as a node's (CommandName, Layout, NodeText, bBlock, bDisabled, Comment, ErrorMessage, SetFieldValue, SetNodeText), so a row can draw each as the command's own node would be drawn; a statement's output pin (one with a block) is `Bango::NodePins::Statement(Entry, Index)`, to place beside it. `InsertEntryStatement(Entry, Index, Statement, OutError)` (the statement as written, `hojo Say(TEXT("XMS700", "Hi"))`, or with an empty block, `hojo AddPrompt(TEXT_INV(""), nil) { }`), `RemoveEntryStatement`, `MoveEntryStatement(FromEntry, FromIndex, ToEntry, ToIndex, OutError)` (in an entry or to another drawn in its row; its pin and wire go with it) and `SetEntryStatementDisabled` are each one undoable change, refused with a reason (*"This entry holds only calls of AddPrompt."*). `DebugStatementEntry`, `DebugStatementIndex` say which statement the debugged copy is at; `FocusStatementEntry`, `FocusStatementIndex`, the one just inserted or moved, for the row to focus. Without a rows area, the node draws such an entry in its output column, as its condition box and a line per statement, each statement's pin beside it.
- **The node's areas.** A node is its title, then the **band** (the input pins on the left, the fields in the middle, the output pins on the right), then, if the decorator gives one, its **rows area**, under the band and the node's whole width:
  ```
  | Title                                 |
  | (In) | fields area           | (Then) |
  | rows area                             |
  |   entry 1: condition, line, line  (o) |
  |   entry 2: condition, option      (o) |
  ```
  - `MakeFieldsArea(Context)` gives the band's whole middle, in place of the fields (null for the usual ones); `Context.MakeDefaultFieldsArea()`, only while it runs, makes the usual fields (with `MakeFieldValueWidget` and `HidesField` as above, and clicking, typing and Tab as usual), to put in it, with something under them, say. With no field shown (none, or all left out by `HidesField`) it's the null widget, taking no room; with one, the gap above the first field is kept, so it's in line with the pins. The same goes for a decorated node's usual fields when its decorator gives no fields area. Edits go through `SetFieldValue`.
  - `MakeRowsArea(Context)` gives the rows (null for none). For a command with entries, its entries are drawn there only, as the decorator lays them out: the output column has **Then** and any pins not placed, with no condition boxes and no Add pin button (the decorator's rows add entries with `AddEntry`). The node doesn't dim or outline anything in it while debugging: the decorator has what it needs (`bHasEntryDebug`, `DebugEntryPassed`, `DebugRunningEntry`, `DebugStatementEntry`, `DebugStatementIndex`).
  - The node is as wide as the wider of the band and the rows.
- **Placing pins, by name.** In `MakeFieldsArea` and `MakeRowsArea`, `Context.MakePinWidget(Name)` gives a pin of the node, to put there: a wire is drawn to its circle wherever it is, and right-clicking it has its usual menu. Its label (Then, Body) isn't drawn: the decorator draws one if it wants. It's the null widget for a name the node hasn't got, or a pin already placed; call it once per pin. **A pin that isn't placed is drawn where it would be** (the input on the left, the outputs in the output column, in their order; an entry drawn in its row has its own pin hidden), so a decorator names only the pins it moves: **Then** up top in one node, in its last row in another. The rows area reaches half a pin past the node's body on each side, so a pin at a row's right end has its circle's centre on the node's right edge, as the output column's have, and one at a row's left start on the left edge; keep a row's other content half a pin (`Bango::NodePins::EdgeInset`) in from its ends. The names (`Bango::NodePins`, in `BangoNodeDecorator.h`), which `Context.PinNames` lists for the node, in its order:

  | Name | The pin |
  |---|---|
  | `In` | the exec input |
  | `Then` | where the script goes after the node |
  | `Body` | a block command's block, when it's an ordinary block |
  | `Entry0`, `Entry1`, ... (`Entry(i)`) | each entry's output, counted as `EntryConditions` is (not the default's) |
  | `Default` | the `default:` entry's output |
  | `Entry0.Statement1`, ... (`Statement(Entry, i)`) | the output of a statement drawn in its entry's row (one with a block: an option's), by its entry and its place in it |

  They're the decorator's names, kept whatever the node calls its pins, and worked out each time the node is drawn, so a statement's name follows it when it's moved.

### Constants
A **constant** is a named value an object gives its inline scripts and conditions, set per placed object in the details panel: a lever's `_door`, a light switch's `_lamps` and `_colour`. Every script on that object reads it as an input, after the ones its inputs signature gives it, so the same script text works on every placed copy, each with its own values. They're instance inputs (above) with a ready-made property, details row and helpers, in the **BangoScripts** module (`BangoConstant.h`); the row is in **BangoScriptsScriptEditor**, and needs nothing from the owner.

```cpp
// The owner: any class with inline scripts.
UPROPERTY(EditAnywhere, Category = "Lever")
TArray<FBangoConstant> Constants;

UPROPERTY(EditAnywhere, Category = "Lever")
FBangoInlineScript PulledScript;

// Wherever it's set up, and whenever the list may have changed: PostInitProperties, PostLoad,
// PostEditChangeProperty, PostEditUndo, and for a component PostApplyToComponent.
Bango::SetConstantInputs(Constants, { &PulledScript, &ReleasedScript, &Condition });

// When it begins play (or later): the values, once.
TArray<FString> Errors;
Bango::GetConstantValues(Constants, ConstantValues, &Errors);   // one value each; a bad one is nil, with a line in Errors

// Spawning a script: its other arguments, then the constants' values.
TArray<FBangoValue> Args = SignatureArgs;
Args.Append(ConstantValues);
UBangoScriptSubsystem::Get(this)->Spawn(PulledScript, Args, GetOwner());
```

- **`FBangoConstant`** has a **name** (as scripts read it; a leading `_` is usual), a **type** (any type a script variable can have, arrays included) and a **value**. The value is written as a script variable's starting value is, and read by `Bango::ParseFixedValue` (section 4, Fixed values): empty is `nil`.
- **An `entity` is an actor picked in the level**, with the engine's actor picker and eyedropper, and **an `entity[]` is a list of them**, in order. So any placed actor can be used, with or without a Bango ID component: the script gets its Bango ID name if it has one, and its level ID otherwise (section 4, Entity IDs). No actor is `nil`; a gap in a list is a `nil` element. They're actors of the same level as the owner, as for any actor property. Other arrays of entities (`entity[][]`) are written as text, with `@names`.
- **In the details panel** each constant is one row, like a row of the script editor's SCRIPT VARS: the name on the left, then the type picker and the value box (section 15, Value widgets), which marks a value that doesn't fit its type as it's typed. An `entity` shows the actor picker instead of the box; an `entity[]` shows how many actors it has, with the buttons to add one and to empty the list, and its actors on rows under the constant's. Picking another type clears the value (and the actors), and leaves the name alone, as one undoable change.
- **`Bango::SetConstantInputs(Constants, Scripts, &Error)`** gives each of the scripts (inline scripts and conditions; nulls are skipped) the list as its instance inputs: `entity _door`, `entity[] _lamps`. False, with the first error, if a constant doesn't read as an input (a name that isn't one, or two of the same name): the scripts then show that as their own error, in the editor too. `Bango::GetConstantInputs(Constants)` gives the list alone.
- **`Bango::GetConstantValues(Constants, OutValues, &Errors)`** gives the values in order, always one per constant, to pass after a script's other arguments (and by name for watches, `SetGroupInputs`). One that can't be used (a value that doesn't fit its type) is `nil`, with a line in `Errors` naming it; it returns false if any couldn't. **Call it in a game world**, when the owner begins play or later: an actor's entity is only known there. It registers a picked actor's Bango ID name first if that actor hasn't begun play yet. `FBangoConstant::GetValue` is the same for one constant.
- **In scripts** a constant is an input like any other: read, passed on, looped over (`forEach (_lamp in _lamps)`), and seen by the script's functions too (section 4). Autocomplete offers them, and SCRIPT INPUTS lists them read-only.
- **Constants aren't Blueprint-editable yet**: they're for C++ owners. A Blueprint class that has such an owner as a component can set its constants per placed actor, as any other property of it.

### Level start scripts
A level can have a **start script**: a script asset that starts when the level begins play, before any other script. It's for setting up the level: setting globals (`questStage = 0;`), putting actors in their starting state (`@gate Lock();`), and running the level's opening (it can wait, v0.199).
- **Where it's kept:** on the main level's **World Settings**, as Asset User Data (**Bango Level Start Script**, which holds the script asset). It's saved with the map, travels with it when it's renamed or duplicated, and is never streamed out. A sublevel's World Settings aren't used, so a world has at most one start script. Only a reference to the script asset is kept there: the script itself is its own asset (or `.bango` file), so editing it doesn't change the map.
- **When it runs:** when the world begins play (`UBangoScriptSubsystem::OnWorldBeginPlay`), which Unreal does before the game mode starts play and calls every actor's BeginPlay, the level Blueprint's included. So no actor, Blueprint, trigger or other script has started a script yet. The level's actors exist, but haven't begun play. Every **Bango ID** in the level is registered by then, as it is before any BeginPlay (section 4), so it can use `@names`.
- **It's the first script to start** (v0.199): no other script in its world starts before it. It starts when the world begins play; if something starts a script sooner (an actor's PostInitializeComponents, a construction script), the start script starts just before that one, as soon as it's asked for. That logs a warning naming the script that came early (v0.200), since some Bango IDs may not be registered yet. It runs until it first waits, as any script does, so what it does before its first wait is done before anything else runs. Then it's a running script like any other: it **can wait** (`Sleep`, `waitUntil`, ...), and is resumed each frame before the scripts that started after it. A script it starts with `Exec` or a spawn block starts after it, as usual.
- **It has no `self`**: there's no owner actor. Using `self` fails at runtime, saying to name the actor with its Bango ID instead.
- It has no parameters passed to it, so a `#inputs` line must give each one a default. It's listed in the debugger like any running script while it runs, and errors are shown as for any script.
- **Loading a saved game:** Load Bango State replaces every running script and global, but not what the start script did to actors. A game that loads a save calls **Skip Next Bango Level Start Script** (or `UBangoGlobalsSubsystem::SkipNextLevelStartScript`) just before opening the saved game's level, so that level doesn't run its start script, then Load Bango State once it's open. A start script that's still running (waiting) when the game is saved is saved, and loaded, like any running script.
- **In the editor:** the level editor toolbar has a **Bango** dropdown, beside Blueprints and Cinematics:
  - **Open <script>**: opens the level's start script in the script editor.
  - **Create Level Start Script** (when there's none): makes a new script asset, `<Level>_Start`, next to the level (in `/Game` if the level isn't saved yet), with a comment saying what it's for, makes it the start script and opens it.
  - **Choose Level Start Script** / **Choose Another Script**: a list of the project's script assets to pick from.
  - **Remove Level Start Script**: the level no longer has one; the script asset is kept.
  Each change to the World Settings is one undoable edit. The start script can also be set in the World Settings panel, under Asset User Data.

### Building it, in stages
1. **Runtime** *(built)*: the asset class (text, link data, localized texts), the script cache by asset, path resolution (relative paths for `Exec`), the Blueprint/C++ spawn functions, saved state, hot reload from assets. Spawning by asset path works; the K2 node still takes a typed path.
2. **Editor import and linking** *(built)*: the factories (import a `.bango`, Add > Bango Script), the Content watcher, the startup scan (in the background, skipping World Partition's `__External…` folders), moving/renaming, copying (Duplicate writes the copy's own file), deleting, and the right-click commands. Assets are saved as soon as they're imported or refreshed (while playing in the editor, once play ends). The engine's own Auto Reimport, if it's turned on, may import a new `.bango` first, through the same importer; the watcher then finds the asset already there.
3. **The graph editor and nodes** *(built)*: opening a script asset in the graph editor, loading and saving through the asset (linked: the file), the script browser from the Asset Registry, the Spawn Bango Script node's asset picker, the localized texts (gathered by the asset), tests, and removing the Script Directory setting. (The example scripts became assets through the import.)
