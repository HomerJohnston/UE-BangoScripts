// Bango text editor widget: a multi-line text box with Bango syntax highlighting.
// See "Bango Text Editor Spec", section 4.

#include "SBangoTextEditor.h"

#include "BangoCallChecks.h"
#include "BangoValueWidgets.h"

#include "InputCoreTypes.h"
#include "Framework/Text/TextLayout.h"
#include "Styling/AppStyle.h"
#include "Styling/StyleColors.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SMenuAnchor.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBar.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "BangoSyntaxMarshaller.h"
#include "BangoEdGraphNode.h"
#include "BangoGraphEdit.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "BangoScriptReferences.h"
#include "BangoEditorSettings.h"
#include "Bango.h"
#include "BangoCompiler.h"
#include "BangoDefines.h"
#include "BangoParser.h"
#include "BangoProgram.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "BangoEditingAids.h"
#include "BangoSyntaxStyle.h"
#include "SBangoScrollFollower.h"
#include "Bango.h"
#include "BangoCommand.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"

void SBangoTextEditor::Construct(const FArguments& InArgs)
{
	OnKeyDownHandler = InArgs._OnKeyDownHandler;
	OnTextChangedHandler = InArgs._OnTextChanged;
	OnTextCommittedHandler = InArgs._OnTextCommitted;
	OnCursorNodesChangedHandler = InArgs._OnCursorNodesChanged;

	SyntaxStyle = MakeShared<FBangoSyntaxStyle>(InArgs._FontSize);
	Marshaller = FBangoSyntaxMarshaller::Create(SyntaxStyle.ToSharedRef());
	Marshaller->SetMetadataIsError(true); // the box's text has none; any //@ in it was typed by hand

	// The frame's look (brushes, padding, scrollbars) is the editor's normal text box's.
	BoxStyle = FAppStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");

	// The scrollbars: the text only uses them (SMultiLineEditableText never places them), so each is drawn once,
	// where it's put here or by the caller.
	const bool bOwnScrollBar = !InArgs._VScrollBar.IsValid();
	VScrollBar = InArgs._VScrollBar;
	if (bOwnScrollBar)
	{
		VScrollBar = SNew(SScrollBar)
			.Style(&BoxStyle.ScrollBarStyle)
			.Orientation(Orient_Vertical)
			.Thickness(FVector2D(9.0f, 9.0f));
	}
	const TSharedRef<SWidget> OwnScrollBar = bOwnScrollBar ? StaticCastSharedRef<SWidget>(VScrollBar.ToSharedRef()) : SNullWidget::NullWidget;

	HScrollBar = SNew(SScrollBar)
		.Style(&BoxStyle.ScrollBarStyle)
		.Orientation(Orient_Horizontal)
		.Thickness(FVector2D(9.0f, 9.0f));

	const TAttribute<FMargin> TextPadding = InArgs._Padding.IsSet() ? InArgs._Padding : TAttribute<FMargin>(BoxStyle.Padding);

	const FString FullText = InArgs._Text.IsSet() ? InArgs._Text.Get().ToString() : FString();
	const FString VisibleText = Metadata.Reset(FullText);

	// An inline script's box shows no metadata, and can't be typed in while the script has some.
	bInlineScriptEditor = InArgs._InlineScriptEditor;
	bCompileAsYouType = InArgs._CompileAsYouType;
	Condition = InArgs._Condition;
	InputsSignature = InArgs._InputsSignature;
	if (InputsSignature.IsValid())
	{
		Marshaller->SetGivenInputs(BangoTextEditor::GivenInputs(*InputsSignature));
	}
	SelfActor = InArgs._SelfActor;
	bCompileDirty = bCompileAsYouType; // the text it starts with is compiled on the first tick
	if (bInlineScriptEditor)
	{
		bMetadataShown = false;
	}
	CallerContextMenu = InArgs._ContextMenuExtender;
	const TAttribute<bool> CallerReadOnly = InArgs._IsReadOnly;
	const TAttribute<bool> ReadOnly = bInlineScriptEditor
		? TAttribute<bool>::CreateLambda([this, CallerReadOnly]() { return CallerReadOnly.Get(false) || bGutterHasMetadata; })
		: CallerReadOnly;

	ChildSlot
	[
		SNew(SOverlay)

		+ SOverlay::Slot()
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				// The frame, like a text box's, around the text, the divider and the gutter.
				SNew(SBorder)
				.BorderImage(this, &SBangoTextEditor::GetFrameBrush)
				.BorderBackgroundColor(SyntaxStyle->GetBackgroundColor())
				.Padding(0.0f)
				[
					SNew(SHorizontalBox)

					// The text, with its horizontal scrollbar under it.
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					[
						SNew(SBox)
						.Padding(TextPadding)
						[
							SNew(SVerticalBox)

							+ SVerticalBox::Slot()
							.FillHeight(1.0f)
							[
								SAssignNew(TextBox, SMultiLineEditableText)
								.Text(FText::FromString(VisibleText))
								.Marshaller(Marshaller)
								.TextStyle(&SyntaxStyle->GetDefaultStyle()) // the text the marshaller doesn't colour, like an empty line, and the cursor's height
								.AutoWrapText(false)
								.IsReadOnly(ReadOnly)
								.ContextMenuExtender(this, &SBangoTextEditor::ExtendContextMenu)
								.HScrollBar(HScrollBar)
								.VScrollBar(VScrollBar)
								.OnTextChanged(this, &SBangoTextEditor::HandleTextChanged)
								.OnTextCommitted(this, &SBangoTextEditor::HandleTextCommitted)
								.OnKeyDownHandler(this, &SBangoTextEditor::HandleKeyDown)
								.OnIsTypedCharValid(this, &SBangoTextEditor::HandleIsTypedCharValid)
								.OnCursorMoved(this, &SBangoTextEditor::HandleCursorMoved)
							]

							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								HScrollBar.ToSharedRef()
							]
						]
					]

					// The divider: a thin button the full height of the pane, drawn as a 1 px line, that shows and hides the
					// gutter. With the gutter hidden it sits at the right edge, beside the scrollbar.
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SAssignNew(DividerButton, SButton)
						.Cursor(EMouseCursor::Default)
						.ButtonStyle(FAppStyle::Get(), "InvisibleButton")
						.ContentPadding(0.0f)
						.Visibility_Lambda([this]() { return bGutterHasMetadata && !bInlineScriptEditor ? EVisibility::Visible : EVisibility::Collapsed; })
						.ToolTipText_Lambda([this]()
						{
							return bMetadataShown
								? NSLOCTEXT("BangoTextEditor", "HideMetadata", "Hide the node metadata")
								: NSLOCTEXT("BangoTextEditor", "ShowMetadata", "Show the node metadata");
						})
						.OnClicked_Lambda([this]()
						{
							SetMetadataShown(!bMetadataShown);
							return FReply::Handled();
						})
						[
							// Wider than the line, so it's easy to hit.
							SNew(SBox)
							.WidthOverride(DividerHitWidth)
							.HAlign(HAlign_Center)
							[
								SNew(SBox)
								.WidthOverride(1.0f)
								[
									SNew(SImage)
									.Image(FAppStyle::GetBrush("WhiteBrush"))
									.ColorAndOpacity_Lambda([this]()
									{
										const bool bLit = DividerButton.IsValid() && (DividerButton->IsHovered() || DividerButton->IsPressed());
										return bLit ? FStyleColors::Highlight : FSlateColor(DividerColor);
									})
								]
							]
						]
					]

					// Node metadata, one line per line of text, scrolled along with it as it's painted, after the text
					// (SBangoScrollFollower). Not editable: the graph editor writes it.
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SBox)
						.Visibility_Lambda([this]() { return bGutterHasMetadata && bMetadataShown ? EVisibility::Visible : EVisibility::Collapsed; })
						// As far down as the text starts, so each entry is level with its line.
						.Padding_Lambda([TextPadding]() { const FMargin Pad = TextPadding.Get(); return FMargin(6.0f, Pad.Top, 6.0f, Pad.Bottom); })
						[
							SNew(SOverlay)

							+ SOverlay::Slot()
							[
								SAssignNew(GutterScroll, SBangoScrollFollower)
								.ScrollBar(VScrollBar)
								[
									SNew(SOverlay)

									+ SOverlay::Slot()
									.HAlign(HAlign_Left)
									.VAlign(VAlign_Top)
									[
										SAssignNew(GutterText, STextBlock)
										.Font(SyntaxStyle->GetDefaultStyle().Font) // the text's own font, so each entry is level with its line
										.ColorAndOpacity(FSlateColor::UseSubduedForeground())
										.ToolTipText(NSLOCTEXT("BangoTextEditor", "GutterTooltip", "Node metadata: each line's node ID and position in the graph. The graph editor keeps these up to date, so they can't be edited here."))
									]

									// The cursor's line, in white, exactly over its grey copy: the same font, and blank lines above it.
									+ SOverlay::Slot()
									.HAlign(HAlign_Left)
									.VAlign(VAlign_Top)
									[
										SAssignNew(GutterHighlightText, STextBlock)
										.Font(SyntaxStyle->GetDefaultStyle().Font)
										.ColorAndOpacity(FLinearColor::White)
										.Visibility(EVisibility::HitTestInvisible)
									]
								]
							]

							// Sync Graph: whether the cursor's line selects its node in the graph, and the other way round.
							+ SOverlay::Slot()
							.HAlign(HAlign_Fill)
							.VAlign(VAlign_Top)
							.Padding(0, 7, 3, 0)
							[
								SNew(SCheckBox)
								.Cursor(EMouseCursor::Default)
								.Style(FAppStyle::Get(), "ToggleButtonCheckbox")
								.IsChecked_Lambda([this]() { return bGraphSync ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
								.OnCheckStateChanged_Lambda([this](ECheckBoxState NewState) { SetGraphSyncEnabled(NewState == ECheckBoxState::Checked); })
								.ToolTipText(NSLOCTEXT("BangoTextEditor", "SyncGraphTooltip", "While on, the line the cursor is on selects its node in the graph, and selecting a node in the graph moves the cursor to its line."))
								[
									SNew(SBox)
									.Padding(FMargin(6.0f, 1.0f))
									[
										SNew(STextBlock)
										.Text(NSLOCTEXT("BangoTextEditor", "SyncGraph", "Sync Graph"))
										// .Font(FAppStyle::GetFontStyle("SmallFont"))
									]
								]
							]
						]
					]
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				OwnScrollBar
			]
		]

		// Compile as you type: the first error's message, hanging under this widget's bottom edge. An anchor along the
		// bottom that asks for no space. The message is a small window of its own, never activated (the text keeps
		// focus), so it can hang below the editor window's own edge, as the script editor's text pane reaches down to it;
		// it only goes above this widget's bottom edge where the screen ends.
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Bottom)
		[
			SAssignNew(ErrorAnchor, SMenuAnchor)
			.Placement(MenuPlacement_BelowAnchor)
			.Method(EPopupMethod::CreateNewWindow)
			.UseApplicationMenuStack(false)
			.FitInWindow(true)
			.Visibility(EVisibility::SelfHitTestInvisible)
			.MenuContent(MakeErrorPopup())
			[
				SNew(SSpacer)
				.Size(FVector2D::ZeroVector)
				.Visibility(EVisibility::HitTestInvisible)
			]
		]

		// Autocomplete: the list of names, floating under the word being typed (above it, if there's no room below in the
		// window). A menu anchor over the word, in a canvas, which asks for no space, so the list never changes this
		// widget's size. The anchor draws the list in this window's popup layer, over everything and unclipped (it can
		// hang out of a short inline script box), outside the application's menu stack, so the text keeps keyboard
		// focus (FBangoCompletion).
		+ SOverlay::Slot()
		[
			// Clicks go through the canvas and the anchor to the text; only the list itself takes them.
			SNew(SCanvas)
			.Visibility(EVisibility::SelfHitTestInvisible)

			+ SCanvas::Slot()
			.Position(TAttribute<FVector2D>::CreateSP(this, &SBangoTextEditor::GetCompletionWordPosition))
			.Size(TAttribute<FVector2D>::CreateSP(this, &SBangoTextEditor::GetCompletionWordSize))
			[
				SAssignNew(CompletionAnchor, SMenuAnchor)
				.Placement(MenuPlacement_BelowAnchor)
				.Method(EPopupMethod::UseCurrentWindow)
				.UseApplicationMenuStack(false)
				.FitInWindow(true)
				.Visibility(EVisibility::SelfHitTestInvisible)
				.MenuContent(MakeCompletionPopup())
				.OnMenuOpenChanged_Lambda([this](bool bOpen)
				{
					// Closed from outside (another menu opening closes this window's popups): close the list too.
					if (!bOpen && bCompletionOpen && !bChangingCompletionAnchor)
					{
						CloseCompletion();
					}
				})
				[
					SNew(SSpacer)
					.Visibility(EVisibility::HitTestInvisible)
				]
			]

			// The info popup (UpdateHover), under the name the mouse rests on, the same way.
			+ SCanvas::Slot()
			.Position(TAttribute<FVector2D>::CreateSP(this, &SBangoTextEditor::GetHoverWordPosition))
			.Size(TAttribute<FVector2D>::CreateSP(this, &SBangoTextEditor::GetHoverWordSize))
			[
				SAssignNew(HoverAnchor, SMenuAnchor)
				.Placement(MenuPlacement_BelowAnchor)
				.Method(EPopupMethod::UseCurrentWindow)
				.UseApplicationMenuStack(false)
				.FitInWindow(true)
				.Visibility(EVisibility::SelfHitTestInvisible)
				.MenuContent(MakeHoverPopup())
				.OnMenuOpenChanged_Lambda([this](bool bOpen)
				{
					if (!bOpen && bHoverOpen && !bChangingHoverAnchor)
					{
						CloseHover();
					}
				})
				[
					SNew(SSpacer)
					.Visibility(EVisibility::HitTestInvisible)
				]
			]
		]
	];

	UpdateGutter();
}

const FSlateBrush* SBangoTextEditor::GetFrameBrush() const
{
	if (!TextBox.IsValid())
	{
		return &BoxStyle.BackgroundImageNormal;
	}
	if (TextBox->IsTextReadOnly())
	{
		return &BoxStyle.BackgroundImageReadOnly;
	}
	if (TextBox->HasKeyboardFocus())
	{
		return &BoxStyle.BackgroundImageFocused;
	}
	return IsHovered() ? &BoxStyle.BackgroundImageHovered : &BoxStyle.BackgroundImageNormal;
}

bool SBangoTextEditor::IsVerticalScrollBarShown() const
{
	return VScrollBar.IsValid() && VScrollBar->ShouldBeVisible().IsVisible();
}

bool SBangoTextEditor::IsHorizontalScrollBarShown() const
{
	return HScrollBar.IsValid() && HScrollBar->ShouldBeVisible().IsVisible();
}

void SBangoTextEditor::SetMetadataShown(bool bShown)
{
	bMetadataShown = bShown && !bInlineScriptEditor;
}

FText SBangoTextEditor::GetText() const
{
	return FText::FromString(Metadata.GetFullText());
}

void SBangoTextEditor::SetText(const FText& InText)
{
	const FString VisibleText = Metadata.Reset(InText.ToString());
	bHasReportedNodes = false;
	bReferencesDirty = true;
	ClearShownError(); // new text: an error shown for the old one no longer applies
	// Text set from outside (opened, or rewritten from the graph): compiled straight away, not after a pause.
	bCompileDirty = true;
	LastEditSeconds = 0.0;
	UpdateGutter();
	if (!TextBox.IsValid())
	{
		return;
	}
	const FString Current = TextBox->GetText().ToString();
	if (Current.Equals(VisibleText, ESearchCase::CaseSensitive))
	{
		return; // what the box shows is the same (a save often changes only the hidden //@ metadata): nothing moves
	}
	// New text in a box that had some (the graph was saved or changed): the view and the cursor stay where they were,
	// rather than going to the end. Text put in an empty box (a script opened) starts at the top as usual.
	const bool bKeepPlace = !Current.IsEmpty();
	const FTextLocation Cursor = TextBox->GetCursorLocation();
	int32 OldLines = 1;
	for (const TCHAR Char : Current)
	{
		OldLines += Char == TEXT('\n') ? 1 : 0;
	}
	const float TopFraction = VScrollBar.IsValid() ? VScrollBar->DistanceFromTop() : 0.0f;
	TextBox->SetText(FText::FromString(VisibleText));
	if (bKeepPlace)
	{
		const int32 NewLines = FMath::Max(Metadata.GetLines().Num(), 1);
		// The cursor where it was (the box keeps it, unless it's past the new text's end, or the box had focus, when
		// it's put at the end).
		GoTo(Cursor);
		// Going there asks the box to scroll the cursor into view, and so would the end. The box keeps its scroll offset,
		// so ask instead for the first whole line that was in view, which is at the top of it already: nothing moves.
		const float TopLines = TopFraction * OldLines;
		TextBox->ScrollTo(FTextLocation(FMath::Clamp(FMath::CeilToInt(TopLines), 0, NewLines - 1), 0));
		// In case the offset wasn't kept, Tick checks it once the new text is laid out.
		RestoreScrollFraction = FMath::Clamp(TopLines / NewLines, 0.0f, 1.0f);
		RestorePlaceStep = 1;
	}
}

void SBangoTextEditor::GoTo(const FTextLocation& Location)
{
	if (!TextBox.IsValid())
	{
		return;
	}
	// The same line and column in the box: taking metadata off the end of a line moves nothing before it.
	// A column inside the metadata goes to the end of the line's code.
	const TArray<FString>& Lines = Metadata.GetLines();
	const int32 Line = FMath::Clamp(Location.GetLineIndex(), 0, FMath::Max(Lines.Num() - 1, 0));
	const int32 LineLen = Lines.Num() > 0 ? Lines[Line].Len() : 0;
	TextBox->GoTo(FTextLocation(Line, FMath::Clamp(Location.GetOffset(), 0, LineLen)));
}

const FSlateFontInfo& SBangoTextEditor::GetFont() const
{
	return SyntaxStyle->GetDefaultStyle().Font;
}

void SBangoTextEditor::InsertNewLine()
{
	// One undoable edit: the replaced selection, the line break and the indentation.
	SMultiLineEditableText::FScopedEditableTextTransaction Transaction(TextBox);

	if (TextBox->AnyTextSelected())
	{
		TextBox->DeleteSelectedText();
	}

	// The cursor's line as it is now (the metadata tracker hears about changes only when the edit ends).
	const FTextLocation Cursor = TextBox->GetCursorLocation();
	TArray<FString> Lines;
	FBangoMetadataTracker::SplitLines(TextBox->GetText().ToString(), Lines);
	const FString Line = Lines.IsValidIndex(Cursor.GetLineIndex()) ? Lines[Cursor.GetLineIndex()] : FString();

	const FBangoNewLineEdit Edit = FBangoEditingAids::NewLine(Line, Cursor.GetOffset());
	TextBox->InsertTextAtCursor(Edit.Insert);
	TextBox->GoTo(FTextLocation(Cursor.GetLineIndex() + Edit.CursorLinesDown, Edit.CursorColumn));
}

bool SBangoTextEditor::InsertScriptPath(const FString& Path)
{
	if (!TextBox.IsValid() || TextBox->IsTextReadOnly() || Path.IsEmpty())
	{
		return false;
	}
	CloseCompletion();
	{
		SMultiLineEditableText::FScopedEditableTextTransaction Transaction(TextBox);
		if (TextBox->AnyTextSelected())
		{
			TextBox->DeleteSelectedText();
		}
		// The cursor's line as it is now (the metadata tracker hears about changes only when the edit ends).
		const FTextLocation Cursor = TextBox->GetCursorLocation();
		TArray<FString> Lines;
		FBangoMetadataTracker::SplitLines(TextBox->GetText().ToString(), Lines);
		const FString Line = Lines.IsValidIndex(Cursor.GetLineIndex()) ? Lines[Cursor.GetLineIndex()] : FString();
		TextBox->InsertTextAtCursor(FBangoCompletion::MakeScriptPathInsert(Line, FMath::Clamp(Cursor.GetOffset(), 0, Line.Len()), Path));
	}
	FSlateApplication::Get().SetKeyboardFocus(TextBox, EFocusCause::SetDirectly);
	return true;
}

bool SBangoTextEditor::HandleIsTypedCharValid(const TCHAR Character)
{
	// The Tab that accepted an autocomplete entry isn't typed as well.
	if (Character == TEXT('\t') && bSwallowTab)
	{
		bSwallowTab = false;
		return false;
	}
	bSwallowTab = false;

	// Typing a name's character may open the autocomplete list (UpdateCompletion, next Tick).
	if ((Character >= TEXT('a') && Character <= TEXT('z')) || (Character >= TEXT('A') && Character <= TEXT('Z'))
		|| (Character >= TEXT('0') && Character <= TEXT('9')) || Character == TEXT('_') || Character == TEXT('@'))
	{
		bTypedNameChar = true; // `@` too: the list of entity names opens as it's typed
	}
	// So may a blank after `target call ` (the list of the target's functions, before any of a name is typed).
	if (Character == TEXT(' ') || Character == TEXT('\t'))
	{
		bTypedBlank = true;
	}

	// A ';' at the end of a call autocomplete left open types its faint `)`s first (all of them, for calls in calls).
	if (Character == TEXT(';') && TypeGhostParens(true, TEXT(";")))
	{
		return false;
	}

	// A '}' typed on a line that's only indentation takes one tab off first, so it lines up with its block's start.
	if (Character != TEXT('}') || !TextBox.IsValid() || TextBox->IsTextReadOnly() || TextBox->AnyTextSelected())
	{
		return true;
	}
	const FTextLocation Cursor = TextBox->GetCursorLocation();
	const TArray<FString>& Lines = Metadata.GetLines();
	if (!Lines.IsValidIndex(Cursor.GetLineIndex()))
	{
		return true;
	}
	const int32 TabColumn = FBangoEditingAids::OutdentBeforeClosingBrace(Lines[Cursor.GetLineIndex()], Cursor.GetOffset());
	if (TabColumn == INDEX_NONE)
	{
		return true;
	}

	// Type it here instead, with the tab taken off, as one undoable edit; returning false stops it being typed again.
	SMultiLineEditableText::FScopedEditableTextTransaction Transaction(TextBox);
	TextBox->SelectText(FTextLocation(Cursor.GetLineIndex(), TabColumn), FTextLocation(Cursor.GetLineIndex(), TabColumn + 1));
	TextBox->DeleteSelectedText();
	TextBox->InsertTextAtCursor(FString(TEXT("}")));
	return false;
}

void SBangoTextEditor::HandleCursorMoved(const FTextLocation& Location)
{
	FBangoTextPosition Position;
	Position.Line = Location.GetLineIndex();
	Position.Column = Location.GetOffset();
	Marshaller->SetCursor(Position);

	UpdateGutterHighlight(Location.GetLineIndex());
	ReportCursorNodes(false);
	bCompletionDirty = true; // and the ghost `)`s
}

void SBangoTextEditor::SetGraphSyncEnabled(bool bEnabled)
{
	bGraphSync = bEnabled;
	bHasReportedNodes = false;
	if (bGraphSync)
	{
		ReportCursorNodes(true);
	}
}

bool SBangoTextEditor::GetNodesOfLines(int32 FirstLine, int32 LastLine, FString& OutFunctionName, TArray<int64>& OutNodeIDs) const
{
	const FBangoScriptNames& Names = Marshaller->GetScriptNames();
	OutFunctionName.Reset();
	OutNodeIDs.Reset();

	int32 Graph = INDEX_NONE;
	TArray<int64> LineNodeIDs;
	for (int32 Line = FirstLine; Line <= LastLine; ++Line)
	{
		LineNodeIDs.Reset();
		Metadata.GetNodeIDs(Line, LineNodeIDs);
		if (Names.IsEntryLine(Line))
		{
			LineNodeIDs.Add(0); // a graph's entry node is node 0 of that graph
		}
		if (LineNodeIDs.Num() == 0)
		{
			continue;
		}

		// Only one graph's nodes can be selected at once: the first line's graph.
		const int32 LineGraph = Names.GetLineGraph(Line);
		if (Graph == INDEX_NONE)
		{
			Graph = LineGraph;
			OutFunctionName = Names.GetGraphFunctionName(Graph);
		}
		else if (LineGraph != Graph)
		{
			continue;
		}
		OutNodeIDs.Append(LineNodeIDs);
	}
	return OutNodeIDs.Num() > 0;
}

void SBangoTextEditor::ReportCursorNodes(bool bForce)
{
	// Only while the cursor is being moved here: when the text is set from the graph, the cursor moves too, and that
	// mustn't change what's selected in the graph.
	if (!bGraphSync || !OnCursorNodesChangedHandler.IsBound() || !TextBox.IsValid() || !TextBox->HasKeyboardFocus())
	{
		return;
	}

	int32 FirstLine = TextBox->GetCursorLocation().GetLineIndex();
	int32 LastLine = FirstLine;
	if (TextBox->AnyTextSelected())
	{
		const FTextSelection Selection = TextBox->GetSelection();
		FirstLine = FMath::Min(Selection.GetBeginning().GetLineIndex(), Selection.GetEnd().GetLineIndex());
		LastLine = FMath::Max(Selection.GetBeginning().GetLineIndex(), Selection.GetEnd().GetLineIndex());
	}

	FString FunctionName;
	TArray<int64> NodeIDs;
	if (!GetNodesOfLines(FirstLine, LastLine, FunctionName, NodeIDs))
	{
		// A line that isn't a node ({, };, a declaration): the graph's selection is left alone. But if the cursor has
		// moved into another graph's lines (out of a function, or into one), that's reported, with no nodes.
		const FBangoScriptNames& Names = Marshaller->GetScriptNames();
		FunctionName = Names.GetGraphFunctionName(Names.GetLineGraph(TextBox->GetCursorLocation().GetLineIndex()));
		if (!bForce && bHasReportedNodes && FunctionName.Equals(ReportedFunctionName, ESearchCase::CaseSensitive))
		{
			return;
		}
		NodeIDs.Reset();
	}
	if (!bForce && bHasReportedNodes && FunctionName.Equals(ReportedFunctionName, ESearchCase::CaseSensitive) && NodeIDs == ReportedNodeIDs)
	{
		return;
	}
	bHasReportedNodes = true;
	ReportedFunctionName = FunctionName;
	ReportedNodeIDs = NodeIDs;
	OnCursorNodesChangedHandler.Execute(FunctionName, NodeIDs);
}

void SBangoTextEditor::ShowNodes(const FString& FunctionName, const TArray<int64>& NodeIDs)
{
	if (!bGraphSync || !TextBox.IsValid())
	{
		return;
	}

	// The top-most line of the nodes. NodeIDs are unique in the file; 0 is the entry node of the given graph.
	int32 Line = INDEX_NONE;
	for (const int64 NodeID : NodeIDs)
	{
		const int32 NodeLine = NodeID == 0 ? Marshaller->GetScriptNames().FindEntryLine(FunctionName) : Metadata.FindLineOfNode(NodeID);
		if (NodeLine != INDEX_NONE && (Line == INDEX_NONE || NodeLine < Line))
		{
			Line = NodeLine;
		}
	}
	if (Line == INDEX_NONE)
	{
		return;
	}

	// What that line would report, so moving the cursor there doesn't send it back to the graph.
	bHasReportedNodes = GetNodesOfLines(Line, Line, ReportedFunctionName, ReportedNodeIDs);

	const FTextLocation Cursor = TextBox->GetCursorLocation();
	if (Cursor.GetLineIndex() == Line)
	{
		TextBox->ScrollTo(Cursor);
		return;
	}

	// The start of the line's code: past its indentation, and past the //~ of a disconnected line.
	const TArray<FString>& Lines = Metadata.GetLines();
	const FString& Text = Lines.IsValidIndex(Line) ? Lines[Line] : FString();
	int32 Column = 0;
	auto SkipIndent = [&Text, &Column]()
	{
		while (Column < Text.Len() && (Text[Column] == TEXT(' ') || Text[Column] == TEXT('\t')))
		{
			++Column;
		}
	};
	SkipIndent();
	if (Text.Mid(Column, 3) == TEXT("//~"))
	{
		Column += 3;
		SkipIndent();
	}

	const FTextLocation Target(Line, Column);
	TextBox->GoTo(Target);
	TextBox->ScrollTo(Target);
	UpdateGutterHighlight(Line);
}

void SBangoTextEditor::UpdateGutterHighlight(int32 Line)
{
	GutterHighlightLine = Line;
	if (!GutterHighlightText.IsValid())
	{
		return;
	}
	// Blank lines down to the cursor's line, then its metadata: it lands exactly on its grey copy.
	FString Highlight;
	const TArray<FBangoLineMetadata>& LineMeta = Metadata.GetMetadata();
	if (LineMeta.IsValidIndex(Line))
	{
		for (int32 I = 0; I < Line; ++I)
		{
			Highlight += TEXT("\n");
		}
		Highlight += LineMeta[Line].Metadata;
	}
	GutterHighlightText->SetText(FText::FromString(Highlight));
}

FReply SBangoTextEditor::HandleKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	// While the autocomplete list is open: Up and Down move through it, Tab or Enter puts in the entry (each if its
	// editor preference is on), Escape closes it. Anything else is typed as usual (and filters the list); Tab or Enter
	// with its preference off closes the list and is typed as usual.
	if (bCompletionOpen && !KeyEvent.IsControlDown() && !KeyEvent.IsAltDown() && !KeyEvent.IsCommandDown())
	{
		const FKey Key = KeyEvent.GetKey();
		const UBangoEditorSettings* Settings = GetDefault<UBangoEditorSettings>();
		if (Key == EKeys::Up || Key == EKeys::Down)
		{
			MoveCompletionSelection(Key == EKeys::Up ? -1 : 1);
			return FReply::Handled();
		}
		if (Key == EKeys::PageUp || Key == EKeys::PageDown)
		{
			MoveCompletionSelection(Key == EKeys::PageUp ? -CompletionVisibleRows : CompletionVisibleRows);
			return FReply::Handled();
		}
		if (Key == EKeys::Tab && !KeyEvent.IsShiftDown())
		{
			if (!Settings->bAcceptCompletionWithTab)
			{
				CloseCompletion(); // and a tab, as usual
			}
			else
			{
				AcceptCompletion();
				bSwallowTab = true; // the tab character that follows this key
				return FReply::Handled();
			}
		}
		if (Key == EKeys::Escape)
		{
			CloseCompletion();
			return FReply::Handled();
		}
		if (Key == EKeys::Enter && !KeyEvent.IsShiftDown())
		{
			if (!Settings->bAcceptCompletionWithEnter)
			{
				CloseCompletion(); // and a new line, as usual
			}
			else
			{
				AcceptCompletion(); // no new line
				return FReply::Handled();
			}
		}
		else if (Key == EKeys::Enter)
		{
			CloseCompletion(); // Shift+Enter: a new line, as usual
		}
	}

	// Tab indents (Bango uses one tab per block level) instead of moving focus
	// to the next widget. Handling the key down stops Slate's focus navigation;
	// the tab character itself is typed by the key-char event that follows.
	// At the end of a call autocomplete left open, it types the faint `)` instead.
	if (KeyEvent.GetKey() == EKeys::Tab && !KeyEvent.IsControlDown() && !KeyEvent.IsAltDown() && !KeyEvent.IsShiftDown())
	{
		if (TypeGhostParens(false, TEXT("")))
		{
			bSwallowTab = true;
		}
		return FReply::Handled();
	}

	// Enter keeps the line's indentation (FBangoEditingAids::NewLine). Ctrl+Enter is left for the caller (Apply).
	if (KeyEvent.GetKey() == EKeys::Enter && !KeyEvent.IsControlDown() && !KeyEvent.IsAltDown() && !KeyEvent.IsCommandDown()
		&& TextBox.IsValid() && !TextBox->IsTextReadOnly())
	{
		InsertNewLine();
		return FReply::Handled();
	}

	return OnKeyDownHandler.IsBound() ? OnKeyDownHandler.Execute(Geometry, KeyEvent) : FReply::Unhandled();
}

FReply SBangoTextEditor::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Over the text, the text scrolls itself and this isn't reached. Anywhere else in the editor (the gutter, the
	// divider), the wheel scrolls the text. ForceScroll is the text's public way in: it passes the wheel delta to
	// its own (protected) OnMouseWheel, with its own geometry.
	if (TextBox.IsValid() && MouseEvent.GetWheelDelta() != 0.0f)
	{
		TextBox->ForceScroll(static_cast<int32>(MouseEvent.GetUserIndex()), MouseEvent.GetWheelDelta());
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SBangoTextEditor::HandleTextChanged(const FText& NewVisibleText)
{
	// The cursor's line tells apart edits that give the same text (such as Enter between two blank lines).
	const int32 CursorLine = TextBox.IsValid() ? TextBox->GetCursorLocation().GetLineIndex() : INDEX_NONE;
	Metadata.OnVisibleTextChanged(NewVisibleText.ToString(), CursorLine);
	UpdateGutter();
	bCompletionDirty = true;
	bReferencesDirty = true;
	// Typing hides the last error until the script is compiled again, once typing stops.
	bCompileDirty = true;
	LastEditSeconds = FPlatformTime::Seconds();
	ClearShownError();
	OnTextChangedHandler.ExecuteIfBound(FText::FromString(Metadata.GetFullText()));
}

void SBangoTextEditor::HandleTextCommitted(const FText& NewVisibleText, ETextCommit::Type CommitType)
{
	OnTextCommittedHandler.ExecuteIfBound(FText::FromString(Metadata.GetFullText()), CommitType);
}

void SBangoTextEditor::UpdateGutter()
{
	bGutterHasMetadata = false;
	for (const FBangoLineMetadata& LineMeta : Metadata.GetMetadata())
	{
		if (LineMeta.HasMetadata())
		{
			bGutterHasMetadata = true;
			break;
		}
	}
	if (GutterText.IsValid())
	{
		GutterText->SetText(FText::FromString(Metadata.GetGutterText()));
	}
	UpdateGutterHighlight(GutterHighlightLine);
}

// ---- Autocomplete ----

void SBangoTextEditor::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	// After SetText, the view where it was (RestorePlaceStep): only if the box didn't keep it, by more than a line, so a
	// kept view doesn't twitch.
	if (RestorePlaceStep > 0 && TextBox.IsValid())
	{
		RestorePlaceStep = 0;
		const int32 NumLines = FMath::Max(Metadata.GetLines().Num(), 1);
		if (VScrollBar.IsValid() && FMath::Abs(VScrollBar->DistanceFromTop() - RestoreScrollFraction) * NumLines > 1.0f)
		{
			// As if the scroll bar were dragged there: the box scrolls to it (its own way is protected).
			VScrollBar->SetState(RestoreScrollFraction, VScrollBar->ThumbSizeFraction(), /*bCallOnUserScrolled*/ true);
		}
	}

	// The cursor's highlights (brackets, the other uses of a name) show only while the text has keyboard focus.
	Marshaller->SetCursorHighlightsShown(TextBox.IsValid() && TextBox->HasKeyboardFocus());

	UpdateHover(InCurrentTime);

	// The list belongs to the text being typed in: it closes when the text loses keyboard focus.
	if (bCompletionOpen && (!TextBox.IsValid() || !TextBox->HasKeyboardFocus()))
	{
		CloseCompletion();
	}

	// Once per frame, after the text and the cursor have settled: open, filter or close the list.
	if (bCompletionDirty)
	{
		bCompletionDirty = false;
		UpdateCompletion(bTypedNameChar, bTypedBlank);
		bTypedNameChar = false;
		bTypedBlank = false;
		UpdateGhostParens();
	}

	// The script being typed in is the one whose @names are ringed in the level viewports (BangoScriptReferences). It
	// stays that one until another text editor gets focus, and its rings show while it's on screen (ticking).
	if (TextBox.IsValid())
	{
		const bool bActive = BangoScriptReferences::IsActiveScript(this);
		if ((TextBox->HasKeyboardFocus() && !bActive) || (bActive && bReferencesDirty))
		{
			BangoScriptReferences::SetActiveScript(SharedThis(this), Metadata.GetLines());
		}
		bReferencesDirty = false;
		const FTextLocation Cursor = TextBox->GetCursorLocation();
		BangoScriptReferences::TouchActiveScript(this, Cursor.GetLineIndex(), Cursor.GetOffset(), SelfActor.Get(nullptr));
	}

	// The project's defines changed (Project Settings > Plugins > Bango > Defines): a name may be one now, or no longer.
	if (DefinesFingerprint != Bango::GetDefinesFingerprint())
	{
		DefinesFingerprint = Bango::GetDefinesFingerprint();
		Marshaller->MakeDirty();
		bCompileDirty = bCompileAsYouType;
	}

	// Compile as you type: once typing has stopped for the preference's delay.
	if (bCompileAsYouType && bCompileDirty)
	{
		const UBangoEditorSettings* Settings = GetDefault<UBangoEditorSettings>();
		if (!Settings->bCompileAsYouType)
		{
			bCompileDirty = false;
			if (!bErrorFromOutside)
			{
				ClearShownError();
			}
		}
		else if (FPlatformTime::Seconds() - LastEditSeconds >= Settings->CompileAsYouTypeDelay)
		{
			CompileForErrors();
		}
	}
	// The error's message hangs under this widget while it has keyboard focus (several inline boxes with errors would
	// otherwise cover the details panel), and not while the autocomplete list is open; the underline stays either way.
	if (ErrorAnchor.IsValid())
	{
		const bool bShowError = bHasCompileError && !bCompletionOpen && TextBox.IsValid() && TextBox->HasKeyboardFocus();
		if (ErrorAnchor->IsOpen() != bShowError)
		{
			ErrorAnchor->SetIsOpen(bShowError, /*bFocusMenu*/ false);
		}
	}

	// The floating list is shown once the word has been painted (its position comes from that paint), and hidden with it.
	if (CompletionAnchor.IsValid())
	{
		const bool bShow = bCompletionOpen && Marshaller->GetProbe().bValid;
		if (CompletionAnchor->IsOpen() != bShow)
		{
			TGuardValue<bool> Changing(bChangingCompletionAnchor, true);
			CompletionAnchor->SetIsOpen(bShow, /*bFocusMenu*/ false);
		}
	}
}

void SBangoTextEditor::UpdateCompletion(bool bMayOpen, bool bMayOpenForCall)
{
	if (!TextBox.IsValid() || !TextBox->HasKeyboardFocus() || TextBox->IsTextReadOnly() || TextBox->AnyTextSelected())
	{
		CloseCompletion();
		return;
	}

	const FTextLocation Cursor = TextBox->GetCursorLocation();
	const TArray<FString>& Lines = Metadata.GetLines();
	if (!Lines.IsValidIndex(Cursor.GetLineIndex()))
	{
		CloseCompletion();
		return;
	}
	const FString& Line = Lines[Cursor.GetLineIndex()];
	if (Cursor.GetOffset() > Line.Len())
	{
		// The cursor is from the text box and the lines from our own copy of the text, which can be a change behind
		// (this runs from Tick): the cursor may still be where it was on a line that has just got shorter.
		CloseCompletion();
		return;
	}

	int32 WordStart = INDEX_NONE;
	if (FBangoCompletion::FindEntityWordBeforeCursor(Line, Cursor.GetOffset(), WordStart))
	{
		// After `@`: entity names (GatherCompletionItems sees the `@` too).
	}
	else if (!FBangoCompletion::FindWordBeforeCursor(Line, Cursor.GetOffset(), WordStart))
	{
		// Nothing typed yet after `target call `: the list of the target's functions, opened by typing the blank.
		FString CallTarget;
		const int32 Column = Cursor.GetOffset();
		const bool bAfterCall = Column > 0 && (Line[Column - 1] == TEXT(' ') || Line[Column - 1] == TEXT('\t'))
			&& FBangoCompletion::FindCallTarget(Line, Column, CallTarget) && !FBangoCompletion::IsInStringOrComment(Line, Column);
		if (!bAfterCall)
		{
			CloseCompletion();
			return;
		}
		WordStart = Column;
		bMayOpen = bMayOpenForCall;
	}

	// Opens only when a name's character is typed; once open, it follows the word as it's typed or deleted.
	const bool bSameWord = bCompletionOpen && CompletionLine == Cursor.GetLineIndex() && CompletionStart == WordStart;
	if (!bSameWord)
	{
		if (!bMayOpen)
		{
			CloseCompletion();
			return;
		}
		GatherCompletionItems(Cursor.GetLineIndex(), Line, WordStart);
	}

	const FString Prefix = Line.Mid(WordStart, Cursor.GetOffset() - WordStart);
	TArray<int32> Indices;
	FBangoCompletion::Filter(CompletionItems, Prefix, Indices);

	// Nothing left, or only the word itself as typed: nothing to put in.
	if (Indices.Num() == 0 || (Indices.Num() == 1 && CompletionItems[Indices[0]].Name.Equals(Prefix, ESearchCase::CaseSensitive)))
	{
		CloseCompletion();
		return;
	}

	// Keep the selected entry if it's still listed.
	const TSharedPtr<FBangoCompletionItem> WasSelected = GetSelectedCompletion();
	CompletionShown.Reset();
	TSharedPtr<FBangoCompletionItem> Select;
	for (const int32 Index : Indices)
	{
		TSharedPtr<FBangoCompletionItem> Item = CompletionItemPtrs[Index];
		CompletionShown.Add(Item);
		if (Item == WasSelected)
		{
			Select = Item;
		}
	}
	if (!Select.IsValid())
	{
		Select = CompletionShown[0];
	}

	bCompletionOpen = true;
	CompletionLine = Cursor.GetLineIndex();
	CompletionStart = WordStart;
	Marshaller->SetProbe(CompletionLine, CompletionStart, Cursor.GetOffset());

	if (CompletionList.IsValid())
	{
		CompletionList->RequestListRefresh();
		CompletionList->SetSelection(Select, ESelectInfo::Direct);
		CompletionList->RequestScrollIntoView(Select);
	}
}

void SBangoTextEditor::GatherCompletionItems(int32 Line, const FString& LineText, int32 WordStart)
{
	// After `@`: the open level's Bango ID names and the names other plugins list.
	if (WordStart > 0 && LineText[WordStart - 1] == TEXT('@'))
	{
		SBangoActorNamePicker::GetEntityCompletionItems(CompletionItems);
		CompletionItemPtrs.Reset();
		for (const FBangoCompletionItem& Item : CompletionItems)
		{
			CompletionItemPtrs.Add(MakeShared<FBangoCompletionItem>(Item));
		}
		MeasureCompletionNames();
		return;
	}

	// After `target call `: the target's Blueprint functions, if it's known here (self, or an @name in the open level).
	FString CallTarget;
	if (FBangoCompletion::FindCallTarget(LineText, WordStart, CallTarget))
	{
		CompletionItems.Reset();
		TArray<FBangoCallableFunction> Functions;
		FString TargetLabel;
		if (BangoCallChecks::GetTargetFunctions(CallTarget, SelfActor.Get(nullptr), Functions, TargetLabel))
		{
			for (const FBangoCallableFunction& Function : Functions)
			{
				FBangoCompletionItem& Item = CompletionItems.AddDefaulted_GetRef();
				Item.Name = Function.Name;
				Item.Kind = EBangoCompletionKind::Function;
				Item.Detail = Function.Signature;
				Item.Description = Function.Description.IsEmpty() ? TargetLabel : Function.Description;
				Item.bCallable = true;
				Item.bNoArgs = Function.ParamNames.IsEmpty();
			}
			CompletionItems.Sort([](const FBangoCompletionItem& A, const FBangoCompletionItem& B) { return A.Name.Compare(B.Name, ESearchCase::IgnoreCase) < 0; });
		}
		CompletionItemPtrs.Reset();
		for (const FBangoCompletionItem& Item : CompletionItems)
		{
			CompletionItemPtrs.Add(MakeShared<FBangoCompletionItem>(Item));
		}
		MeasureCompletionNames();
		return;
	}

	// After a waitUntil's condition: only `heldFor` and `timeout` can follow (after a heldFor, only `timeout`).
	TArray<FBangoCompletionItem> WaitWords;
	FBangoCompletion::GetWaitWordItems(LineText, WordStart, WaitWords);
	if (WaitWords.Num() > 0)
	{
		CompletionItems = MoveTemp(WaitWords);
		CompletionItemPtrs.Reset();
		for (const FBangoCompletionItem& Item : CompletionItems)
		{
			CompletionItemPtrs.Add(MakeShared<FBangoCompletionItem>(Item));
		}
		MeasureCompletionNames();
		return;
	}

	// The registered commands, asked for each time the list opens (game modules may add commands after this widget is made).
	TArray<FBangoCompletionItem> Commands;
	GetCommandItems(Commands);

	FBangoCompletion::GatherItems(Marshaller->GetScriptNames(), Line, Commands, CompletionItems);
	CompletionItemPtrs.Reset();
	for (const FBangoCompletionItem& Item : CompletionItems)
	{
		CompletionItemPtrs.Add(MakeShared<FBangoCompletionItem>(Item));
	}
	MeasureCompletionNames();
}

void SBangoTextEditor::MeasureCompletionNames()
{
	// Every name the list could show, once as it opens: a few hundred at most, and the font measurer caches its glyphs,
	// so this is quick enough not to need caching between openings.
	const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo& Font = SyntaxStyle->GetDefaultStyle().Font;
	float Widest = 0.0f;
	for (const FBangoCompletionItem& Item : CompletionItems)
	{
		Widest = FMath::Max(Widest, (float)FontMeasure->Measure(Item.Name, Font).X);
	}
	CompletionNameWidth = FMath::Min(FMath::CeilToFloat(Widest), CompletionMaxNameWidth);
}

void SBangoTextEditor::CloseCompletion()
{
	if (!bCompletionOpen)
	{
		return;
	}
	bCompletionOpen = false;
	CompletionLine = INDEX_NONE;
	CompletionStart = INDEX_NONE;
	CompletionShown.Reset();
	Marshaller->ClearProbe();
	if (CompletionList.IsValid())
	{
		CompletionList->RequestListRefresh();
	}
	if (CompletionAnchor.IsValid() && CompletionAnchor->IsOpen())
	{
		TGuardValue<bool> Changing(bChangingCompletionAnchor, true);
		CompletionAnchor->SetIsOpen(false);
	}
}

TSharedPtr<FBangoCompletionItem> SBangoTextEditor::GetSelectedCompletion() const
{
	if (!CompletionList.IsValid())
	{
		return nullptr;
	}
	const TArray<TSharedPtr<FBangoCompletionItem>> Selected = CompletionList->GetSelectedItems();
	return Selected.Num() > 0 ? Selected[0] : nullptr;
}

void SBangoTextEditor::MoveCompletionSelection(int32 Delta)
{
	if (!CompletionList.IsValid() || CompletionShown.Num() == 0)
	{
		return;
	}
	const int32 Current = CompletionShown.IndexOfByKey(GetSelectedCompletion());
	const int32 Next = FMath::Clamp((Current == INDEX_NONE ? 0 : Current) + Delta, 0, CompletionShown.Num() - 1);
	CompletionList->SetSelection(CompletionShown[Next], ESelectInfo::OnNavigation);
	CompletionList->RequestScrollIntoView(CompletionShown[Next]);
}

void SBangoTextEditor::AcceptCompletion()
{
	const TSharedPtr<FBangoCompletionItem> Item = GetSelectedCompletion();
	if (!Item.IsValid() || !TextBox.IsValid() || CompletionLine == INDEX_NONE)
	{
		CloseCompletion();
		return;
	}

	// The word typed so far is replaced by the whole name; commands and functions get their brackets too (unless a '('
	// is there): `Name()` with no arguments, else `Name(` with a faint `)` to come.
	const FTextLocation Cursor = TextBox->GetCursorLocation();
	const TArray<FString>& Lines = Metadata.GetLines();
	const FString Line = Lines.IsValidIndex(CompletionLine) ? Lines[CompletionLine] : FString();
	const FBangoCompletionInsert Insert = FBangoCompletion::MakeInsert(*Item, Line, Cursor.GetOffset());

	const int32 WordLine = CompletionLine;
	const int32 WordStart = CompletionStart;
	CloseCompletion();

	{
		SMultiLineEditableText::FScopedEditableTextTransaction Transaction(TextBox);
		TextBox->SelectText(FTextLocation(WordLine, WordStart), FTextLocation(WordLine, Cursor.GetOffset()));
		TextBox->DeleteSelectedText();
		TextBox->InsertTextAtCursor(Insert.Text);
	}

	if (Insert.bOpenParen)
	{
		// Inside another left open on this line (a call as an argument), both are shown.
		if (GhostLine != WordLine)
		{
			GhostParens.Reset();
			GhostLine = WordLine;
		}
		GhostParens.Add(WordStart + Insert.Text.Len() - 1);
		Marshaller->SetGhostParens(GhostLine, GhostParens.Num());
	}
}

void SBangoTextEditor::UpdateGhostParens()
{
	if (GhostParens.IsEmpty())
	{
		return;
	}
	const FTextLocation Cursor = TextBox.IsValid() ? TextBox->GetCursorLocation() : FTextLocation();
	const TArray<FString>& Lines = Metadata.GetLines();
	if (!TextBox.IsValid() || Cursor.GetLineIndex() != GhostLine || !Lines.IsValidIndex(GhostLine))
	{
		GhostParens.Reset();
	}
	else
	{
		FBangoCompletion::KeepOpenParens(Lines[GhostLine], Cursor.GetOffset(), GhostParens);
	}
	Marshaller->SetGhostParens(GhostLine, GhostParens.Num());
	if (GhostParens.IsEmpty())
	{
		GhostLine = INDEX_NONE;
	}
}

bool SBangoTextEditor::TypeGhostParens(bool bAll, const TCHAR* Then)
{
	UpdateGhostParens();
	if (GhostParens.IsEmpty() || !TextBox.IsValid() || TextBox->IsTextReadOnly() || TextBox->AnyTextSelected())
	{
		return false;
	}
	// Only at the end of the line (where they're shown), and not in a string or a comment.
	const FTextLocation Cursor = TextBox->GetCursorLocation();
	const FString& Line = Metadata.GetLines()[GhostLine];
	for (int32 I = Cursor.GetOffset(); I < Line.Len(); ++I)
	{
		if (Line[I] != TEXT(' ') && Line[I] != TEXT('\t'))
		{
			return false;
		}
	}
	if (FBangoCompletion::IsInStringOrComment(Line, Cursor.GetOffset()))
	{
		return false;
	}

	const int32 Count = bAll ? GhostParens.Num() : 1;
	GhostParens.SetNum(GhostParens.Num() - Count);
	Marshaller->SetGhostParens(GhostLine, GhostParens.Num());
	SMultiLineEditableText::FScopedEditableTextTransaction Transaction(TextBox);
	TextBox->InsertTextAtCursor(FString::ChrN(Count, TEXT(')')) + Then);
	return true;
}

void SBangoTextEditor::SetInputsSignature(const TSharedPtr<const FBangoInputsSignature>& InSignature)
{
	InputsSignature = InSignature;
	Marshaller->SetGivenInputs(InSignature.IsValid() ? BangoTextEditor::GivenInputs(*InSignature) : TArray<FBangoVisibleName>());
	bCompileDirty = bCompileAsYouType;
}

void SBangoTextEditor::CompileForErrors()
{
	bCompileDirty = false;
	FBangoProgram Program;
	FBangoCompileError Error;
	bool bCompiled = Condition.Get(false)
		? Bango::CompileCondition(Metadata.GetFullText(), TEXT("script"), FBangoModule::Get().GetCommands(), Program, Error, InputsSignature.Get())
		: Bango::CompileSource(Metadata.GetFullText(), TEXT("script"), FBangoModule::Get().GetCommands(), Program, Error, InputsSignature.Get());
	// Its `call`s whose targets are known here (self, or an @name in the open level) are checked against their functions.
	bCompiled = bCompiled && BangoCallChecks::CheckCalls(Program, SelfActor.Get(nullptr), TEXT("script"), Error);
	if (bCompiled)
	{
		if (!bErrorFromOutside)
		{
			ClearShownError(); // an error from ShowError isn't a compile error, so it stays
		}
		return;
	}
	bErrorFromOutside = false;
	SetShownError(Error);
}

void SBangoTextEditor::ShowError(const FBangoCompileError& Error, bool bFocus)
{
	SetShownError(Error);
	bErrorFromOutside = true;
	if (bFocus && TextBox.IsValid())
	{
		FSlateApplication::Get().SetKeyboardFocus(TextBox, EFocusCause::SetDirectly);
	}
}

void SBangoTextEditor::ClearOutsideError()
{
	if (bErrorFromOutside)
	{
		ClearShownError();
	}
}

void SBangoTextEditor::ClearShownError()
{
	bErrorFromOutside = false;
	if (bHasCompileError)
	{
		bHasCompileError = false;
		Marshaller->ClearError();
	}
}

void SBangoTextEditor::SetShownError(const FBangoCompileError& Error)
{
	// The compiler's lines and columns are 1-based, and the same in the box (metadata only comes off the ends of lines).
	bHasCompileError = true;
	CompileErrorLocation = FTextLocation(FMath::Max(Error.Line - 1, 0), FMath::Max(Error.Column - 1, 0));
	CompileErrorText = Error.Line > 0
		? FText::Format(NSLOCTEXT("BangoTextEditor", "CompileErrorAt", "Line {0}, column {1}: {2}"), FText::AsNumber(Error.Line), FText::AsNumber(Error.Column), FText::FromString(Error.Message))
		: FText::FromString(Error.Message);
	if (Error.Line > 0)
	{
		Marshaller->SetError(CompileErrorLocation.GetLineIndex(), CompileErrorLocation.GetOffset());
	}
	else
	{
		Marshaller->ClearError();
	}
}

TSharedRef<SWidget> SBangoTextEditor::MakeErrorPopup()
{
	return SNew(SBox)
		// As wide as this widget, or 500 if it's narrower (the script editor's text pane can be), so a message is
		// usually one line; a longer one wraps.
		.MaxDesiredWidth_Lambda([this]() { return FMath::Max(500.0f, (float)GetCachedGeometry().GetLocalSize().X); })
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("Menu.Background"))
			.Padding(FMargin(6.0f, 4.0f))
			.ToolTipText(NSLOCTEXT("BangoTextEditor", "CompileErrorTooltip", "Why the script doesn't compile (or, after Apply in the script editor, doesn't read as a graph). Click to go to it."))
			.Cursor(EMouseCursor::Hand)
			// On mouse down, before focus could move: go to the error, keeping focus in the text.
			.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& MouseEvent)
			{
				if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !TextBox.IsValid())
				{
					return FReply::Unhandled();
				}
				GoTo(CompileErrorLocation);
				return FReply::Handled().SetUserFocus(TextBox.ToSharedRef(), EFocusCause::Mouse);
			})
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Top)
				.Padding(FMargin(0.0f, 1.0f, 6.0f, 0.0f))
				[
					SNew(SImage)
					.Image(FAppStyle::GetBrush("Icons.ErrorWithColor"))
					.DesiredSizeOverride(FVector2D(14.0f, 14.0f))
				]

				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return CompileErrorText; })
					.ColorAndOpacity(FLinearColor(1.0f, 0.45f, 0.4f))
					.AutoWrapText(true)
				]
			]
		];
}

void SBangoTextEditor::GetCommandItems(TArray<FBangoCompletionItem>& OutItems) const
{
	OutItems.Reset();
	const FBangoCommandTable& Table = FBangoModule::Get().GetCommands();
	TArray<FString> Names;
	Table.GetCommandNames(Names);
	for (const FString& Name : Names)
	{
		FBangoCompletionItem Item;
		Item.Name = Name;
		Item.Kind = EBangoCompletionKind::Command;
		Item.bCallable = true;
		if (const FBangoCommandSignature* Signature = Table.FindCommand(Name))
		{
			Item.Detail = Signature->ToString();
			Item.Description = Signature->CommandDescription;
			Item.bNoArgs = Signature->Params.IsEmpty() && !Signature->bVariadic;
		}
		OutItems.Add(Item);
	}
}

// ---- The info popup ----

void SBangoTextEditor::UpdateHover(double Now)
{
	static constexpr double HoverDelaySeconds = 0.5;

	// Where the mouse is, as a character: only while it's over the text, nothing is pressed and the list isn't open.
	FBangoTextPosition At;
	bool bOnText = false;
	if (TextBox.IsValid() && TextBox->IsHovered() && !bCompletionOpen && FSlateApplication::Get().GetPressedMouseButtons().IsEmpty())
	{
		// The cursor is in desktop space; the text was painted in the window's space: through this widget's two geometries.
		const FVector2D Local = GetTickSpaceGeometry().AbsoluteToLocal(FSlateApplication::Get().GetCursorPos());
		bOnText = Marshaller->HitTest(FVector2D(GetPaintSpaceGeometry().LocalToAbsolute(Local)), At);
	}

	// Shown (or about to be): it stays while the mouse is on its name and the line is as it was.
	if (bHoverOpen || bHoverPending)
	{
		const TArray<FString>& Lines = Metadata.GetLines();
		const bool bStill = bOnText && At.Line == HoverLine && At.Column >= HoverStart && At.Column < HoverEnd
			&& Lines.IsValidIndex(HoverLine) && Lines[HoverLine].Equals(HoverLineText, ESearchCase::CaseSensitive);
		if (bStill)
		{
			if (bHoverPending)
			{
				// The anchor has been arranged over the name since last frame: open it there.
				bHoverPending = false;
				bHoverOpen = true;
				if (HoverAnchor.IsValid())
				{
					TGuardValue<bool> Changing(bChangingHoverAnchor, true);
					HoverAnchor->SetIsOpen(true, /*bFocusMenu*/ false);
				}
			}
			return;
		}
		CloseHover();
	}

	// Not shown: once the mouse has rested on one character for a moment, look up what's there.
	if (!bOnText)
	{
		bHoverRestValid = false;
		return;
	}
	if (!bHoverRestValid || At.Line != HoverRest.Line || At.Column != HoverRest.Column)
	{
		bHoverRestValid = true;
		HoverRest = At;
		HoverRestSince = Now;
		bHoverLookedUp = false;
		return;
	}
	if (bHoverLookedUp || Now - HoverRestSince < HoverDelaySeconds)
	{
		return;
	}
	bHoverLookedUp = true;

	const TArray<FString>& Lines = Metadata.GetLines();
	if (!Lines.IsValidIndex(At.Line))
	{
		return;
	}
	TArray<FBangoCompletionItem> Commands;
	GetCommandItems(Commands);
	if (!FBangoCompletion::FindHoverItem(Marshaller->GetScriptNames(), Lines[At.Line], At.Line, At.Column, Commands, HoverItem, HoverStart, HoverEnd))
	{
		return;
	}
	HoverLine = At.Line;
	HoverLineText = Lines[At.Line];
	bHoverPending = true; // opened next frame, once the anchor is over the name
}

void SBangoTextEditor::CloseHover()
{
	bHoverOpen = false;
	bHoverPending = false;
	HoverLine = INDEX_NONE;
	if (HoverAnchor.IsValid() && HoverAnchor->IsOpen())
	{
		TGuardValue<bool> Changing(bChangingHoverAnchor, true);
		HoverAnchor->SetIsOpen(false);
	}
}

bool SBangoTextEditor::GetHoverWordRect(FVector2D& OutTopLeft, FVector2D& OutBottomRight) const
{
	FVector2D TopLeft, BottomRight;
	if ((!bHoverOpen && !bHoverPending) || !Marshaller->GetCharactersRect(HoverLine, HoverStart, HoverEnd, TopLeft, BottomRight))
	{
		return false;
	}
	// In paint space, like the autocomplete probe (GetCompletionWordRect).
	const FGeometry& Geometry = GetPaintSpaceGeometry();
	OutTopLeft = Geometry.AbsoluteToLocal(TopLeft);
	OutBottomRight = Geometry.AbsoluteToLocal(BottomRight);
	return true;
}

FVector2D SBangoTextEditor::GetHoverWordPosition() const
{
	FVector2D TopLeft, BottomRight;
	return GetHoverWordRect(TopLeft, BottomRight) ? TopLeft : FVector2D::ZeroVector;
}

FVector2D SBangoTextEditor::GetHoverWordSize() const
{
	FVector2D TopLeft, BottomRight;
	return GetHoverWordRect(TopLeft, BottomRight) ? FVector2D::Max(BottomRight - TopLeft, FVector2D(1.0f, 1.0f)) : FVector2D(1.0f, 1.0f);
}

TSharedRef<SWidget> SBangoTextEditor::MakeHoverPopup()
{
	// The signature (or a variable's kind and type), in the text's colours, then the description, as the list shows them.
	// Wrapped at a fixed width, not AutoWrapText: the popup is as wide as its content wants, and auto-wrapped text wants
	// the width it was last given, so the popup stayed at whatever width it first opened with (as narrow as its first
	// text, often a short name) instead of growing to the cap.
	constexpr float HoverMaxWidth = 520.0f;
	return SNew(SBorder)
		.Visibility_Lambda([this]() { return bHoverOpen ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		.BorderImage(FAppStyle::GetBrush("Menu.Background"))
		.Padding(FMargin(8.0f, 5.0f))
		[
			SNew(SBox)
			.MaxDesiredWidth(HoverMaxWidth)
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.TextStyle(&SyntaxStyle->GetDefaultStyle())
					.WrapTextAt(HoverMaxWidth)
					.Text_Lambda([this]()
					{
						return FText::FromString(FBangoCompletion::GetHoverTitle(HoverItem));
					})
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(0.0f, 4.0f, 0.0f, 0.0f))
				[
					SNew(STextBlock)
					.WrapTextAt(HoverMaxWidth)
					.Font(FAppStyle::GetFontStyle("SmallFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Visibility_Lambda([this]() { return HoverItem.Description.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
					.Text_Lambda([this]() { return FText::FromString(HoverItem.Description); })
				]
			]
		];
}

bool SBangoTextEditor::GetCompletionWordRect(FVector2D& OutTopLeft, FVector2D& OutBottomRight) const
{
	const FBangoTextProbe& Probe = Marshaller->GetProbe();
	if (!bCompletionOpen || !Probe.bValid)
	{
		return false;
	}
	// The probe was recorded while painting, so its "absolute" position is in paint space (relative to the window):
	// convert it with this widget's paint-space geometry. (The tick-space geometry is relative to the desktop, which put
	// the list off by the window's own position on screen.) The canvas fills this widget, so this is its space too.
	const FGeometry& Geometry = GetPaintSpaceGeometry();
	OutTopLeft = Geometry.AbsoluteToLocal(Probe.AbsolutePosition);
	OutBottomRight = Geometry.AbsoluteToLocal(Probe.AbsolutePosition + Probe.AbsoluteSize);
	return true;
}

FVector2D SBangoTextEditor::GetCompletionWordPosition() const
{
	FVector2D TopLeft, BottomRight;
	return GetCompletionWordRect(TopLeft, BottomRight) ? TopLeft : FVector2D::ZeroVector;
}

FVector2D SBangoTextEditor::GetCompletionWordSize() const
{
	// The anchor covers the word, so the list goes under it, or above it when there's no room below.
	FVector2D TopLeft, BottomRight;
	return GetCompletionWordRect(TopLeft, BottomRight) ? FVector2D::Max(BottomRight - TopLeft, FVector2D(1.0f, 1.0f)) : FVector2D(1.0f, 1.0f);
}

TSharedRef<SWidget> SBangoTextEditor::MakeCompletionPopup()
{
	return SAssignNew(CompletionPopup, SBorder)
		.Visibility_Lambda([this]() { return bCompletionOpen && Marshaller->GetProbe().bValid ? EVisibility::Visible : EVisibility::Collapsed; })
		.BorderImage(FAppStyle::GetBrush("Menu.Background"))
		.Padding(FMargin(2.0f))
		[
			SNew(SBox)
			// Wide enough for the name column and a signature column beside it.
			.WidthOverride_Lambda([this]()
			{
				const float Needed = CompletionLetterWidth + CompletionNameWidth + CompletionColumnGap + CompletionMinDetailWidth + 8.0f;
				return FMath::Clamp(Needed, CompletionWidth, CompletionMaxWidth);
			})
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.MaxDesiredHeight(CompletionRowHeight * CompletionVisibleRows)
					[
						SAssignNew(CompletionList, SListView<TSharedPtr<FBangoCompletionItem>>)
						.ListItemsSource(&CompletionShown)
						.OnGenerateRow(this, &SBangoTextEditor::MakeCompletionRow)
						.SelectionMode(ESelectionMode::Single)
						.IsFocusable(false) // the text keeps keyboard focus
						.OnMouseButtonClick_Lambda([this](TSharedPtr<FBangoCompletionItem> Item)
						{
							CompletionList->SetSelection(Item, ESelectInfo::OnMouseClick);
							AcceptCompletion();
							FSlateApplication::Get().SetKeyboardFocus(TextBox, EFocusCause::SetDirectly);
						})
					]
				]

				// The selected entry's description, if it has one.
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(6.0f, 3.0f))
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Font(FAppStyle::GetFontStyle("SmallFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Visibility_Lambda([this]()
					{
						const TSharedPtr<FBangoCompletionItem> Item = GetSelectedCompletion();
						return Item.IsValid() && !Item->Description.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed;
					})
					.Text_Lambda([this]()
					{
						const TSharedPtr<FBangoCompletionItem> Item = GetSelectedCompletion();
						return Item.IsValid() ? FText::FromString(Item->Description) : FText::GetEmpty();
					})
				]
			]
		];
}

TSharedRef<ITableRow> SBangoTextEditor::MakeCompletionRow(TSharedPtr<FBangoCompletionItem> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	// Two columns: the kind as one letter and the name, in the text's colours for it; then the type or signature, all
	// starting at the same place (CompletionNameWidth: the longest name in the list).
	EBangoSyntaxKind Kind = EBangoSyntaxKind::Command;
	const TCHAR* Letter = TEXT("C");
	switch (Item->Kind)
	{
	case EBangoCompletionKind::Parameter: Kind = EBangoSyntaxKind::Parameter; Letter = TEXT("P"); break;
	case EBangoCompletionKind::Local:     Kind = EBangoSyntaxKind::Local;     Letter = TEXT("L"); break;
	case EBangoCompletionKind::Global:    Kind = EBangoSyntaxKind::Global;    Letter = TEXT("G"); break;
	case EBangoCompletionKind::Define:    Kind = EBangoSyntaxKind::Define;    Letter = TEXT("D"); break;
	case EBangoCompletionKind::Function:  Kind = EBangoSyntaxKind::Function;  Letter = TEXT("F"); break;
	case EBangoCompletionKind::Command:   Kind = EBangoSyntaxKind::Command;   Letter = TEXT("C"); break;
	case EBangoCompletionKind::Entity:    Kind = EBangoSyntaxKind::Entity;    Letter = TEXT("@"); break;
	case EBangoCompletionKind::Keyword:
	{
		// In the colour the text gives that word (flow, jump, type, value, ...).
		Letter = TEXT("K");
		Kind = EBangoSyntaxKind::Keyword;
		TArray<FBangoSyntaxToken> Tokens;
		FBangoLineTokenizer::TokenizeLine(FStringView(Item->Name), Tokens);
		if (Tokens.Num() == 1)
		{
			Kind = Tokens[0].Kind;
		}
		break;
	}
	}
	const FTextBlockStyle& KindStyle = SyntaxStyle->GetStyle(Kind, false);

	return SNew(STableRow<TSharedPtr<FBangoCompletionItem>>, OwnerTable)
		.Padding(FMargin(4.0f, 1.0f))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, CompletionLetterWidth - 12.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(12.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Letter))
					.Font(FAppStyle::GetFontStyle("SmallFont"))
					.ColorAndOpacity(KindStyle.ColorAndOpacity)
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride_Lambda([this]() { return CompletionNameWidth; })
				[
					SNew(STextBlock)
					.Text(FText::FromString(Item->Name))
					.Font(SyntaxStyle->GetDefaultStyle().Font)
					.ColorAndOpacity(KindStyle.ColorAndOpacity)
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis) // only past CompletionMaxNameWidth
				]
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			.Padding(CompletionColumnGap, 0.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Item->Detail))
				.ToolTipText(FText::FromString(Item->Detail)) // all of it, if it's cut short
				.Font(FAppStyle::GetFontStyle("SmallFont"))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
		];
}

void SBangoTextEditor::ExtendContextMenu(FMenuBuilder& MenuBuilder)
{
	CallerContextMenu.ExecuteIfBound(MenuBuilder);
	MenuBuilder.BeginSection(TEXT("BangoUniqueIds"), NSLOCTEXT("BangoTextEditor", "UniqueIdsSection", "Bango"));
	MenuBuilder.AddMenuEntry(
		NSLOCTEXT("BangoTextEditor", "InsertNewUid", "Insert New Once UID"),
		NSLOCTEXT("BangoTextEditor", "InsertNewUidTooltip", "Types a random 6-digit UID at the cursor that no Once (or other command that takes a UID) in the project or this text uses yet, for Once(...). UIDs are unique across the project."),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateSP(this, &SBangoTextEditor::InsertNewUniqueId),
			FCanExecuteAction::CreateLambda([this]() { return TextBox.IsValid() && !TextBox->IsTextReadOnly(); })));
	MenuBuilder.EndSection();
}

void SBangoTextEditor::InsertNewUniqueId()
{
	if (!TextBox.IsValid() || TextBox->IsTextReadOnly())
	{
		return;
	}
	// Free in the project (as saved, or as loaded) and in this text as it is now.
	const IBangoCommandLookup& Commands = FBangoModule::Get().GetCommands();
	TArray<int64> InText;
	Bango::FindUniqueIds(TextBox->GetText().ToString(), Commands, InText);
	TSet<int64> Taken(InText);
	const int64 Uid = UBangoEdGraphNode::MakeRandomUniqueId(nullptr, Commands, Taken);
	TextBox->InsertTextAtCursor(FString::Printf(TEXT("%06lld"), (long long)Uid));
}
