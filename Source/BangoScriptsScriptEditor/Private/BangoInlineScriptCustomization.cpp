#include "BangoInlineScriptCustomization.h"

#include "BangoInlineScript.h"
#include "BangoProgram.h"
#include "BangoScriptReferences.h"
#include "BangoGraph.h"
#include "BangoParser.h"
#include "BangoTextMetadata.h"
#include "BangoEditorStyle.h"
#include "BangoInlineScriptTarget.h"
#include "DetailWidgetRow.h"
#include "IDetailChildrenBuilder.h"
#include "DetailLayoutBuilder.h"
#include "IDetailPropertyRow.h"
#include "Bango.h"
#include "BangoCompiler.h"
#include "BangoSettings.h"
#include "BangoInputsSignature.h"
#include "Dialog/SCustomDialog.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "PropertyHandle.h"
#include "SBangoTextEditor.h"
#include "BangoInlineScriptId.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "BangoInlineScript"

namespace BangoInlineScriptCustomizationPrivate
{
	/** About ten lines of the box's text (10 pt), and its frame. */
	constexpr float MaxBoxHeight = 180.0f;
	/** While the script's window is open: the box is darkened by this much, and the note over it is this colour. */
	constexpr float LockedDim = 0.75f;
	const FLinearColor LockedNoteColor(1.0f, 0.85f, 0.0f);
	/** The Edit button over the box's top-right corner is this opaque, and this opaque while the box is being typed in (unless it's hovered). */
	constexpr float EditButtonOpacity = 0.75f;
	constexpr float EditButtonTypingOpacity = 0.10f;
	/** Its space from the box's top and right edges, and how much further left it sits while the box's scrollbar is shown. */
	constexpr float EditButtonTop = 4.0f;
	constexpr float EditButtonRight = 2.0f;
	constexpr float EditButtonScrollBarGap = 12.0f;
	/** The Has graph layout note: how far up from the box's bottom it always sits (more over a scrollbar). */
	constexpr float LayoutNoteBottom = 4.0f;
	/** Clicking the box while it has graph layout flashes the note: this long, this many times, in the locked note's colour. */
	constexpr double LayoutNoteFlashSeconds = 0.6;
	constexpr int32 LayoutNoteFlashes = 2;
	const FLinearColor LayoutNoteBackground(0.0f, 0.0f, 0.0f, 0.6f);

	/** A `#USES_GRAPH_EDITOR` line (Trimmed: without its indent), which asks for the graph layout to be saved. */
	static bool IsUsesGraphEditorLine(const FString& Trimmed)
	{
		if (!Trimmed.StartsWith(TEXT("#"), ESearchCase::CaseSensitive))
		{
			return false;
		}
		FString Rest = Trimmed.Mid(1);
		int32 CommentAt = INDEX_NONE;
		if (Rest.FindChar(TEXT('/'), CommentAt))
		{
			Rest.LeftInline(CommentAt);
		}
		return Rest.TrimEnd().Equals(TEXT("USES_GRAPH_EDITOR"), ESearchCase::CaseSensitive);
	}

	static bool HasUsesGraphEditorLine(const FString& Script)
	{
		TArray<FString> Lines;
		FBangoMetadataTracker::SplitLines(Script, Lines);
		return Lines.ContainsByPredicate([](const FString& Line) { return IsUsesGraphEditorLine(Line.TrimStartAndEnd()); });
	}

	/**
	 * The script without its graph layout: no node metadata (//@), no section headings (// ====) and no
	 * #USES_GRAPH_EDITOR line, so it can be typed in its box. Taken off line by line, keeping the rest of the text as
	 * it's written (it isn't reformatted): each line loses its metadata (and the spaces before it), and the headings,
	 * the #USES_GRAPH_EDITOR line and reroute lines (only metadata, or `//~` and metadata) are dropped, along with a
	 * blank line a dropped heading leaves doubled.
	 */
	static FString StripNodeLayout(const FString& Script)
	{
		TArray<FString> Lines;
		FBangoMetadataTracker::SplitLines(Script, Lines);
		TArray<FString> Kept;
		bool bAfterDropped = false; // the line before was dropped
		bool bDroppedAny = false;
		for (const FString& Line : Lines)
		{
			FBangoLineMetadata Meta;
			const FString Visible = FBangoMetadataTracker::SplitLine(Line, Meta).TrimEnd();
			const FString Trimmed = Visible.TrimStart();
			const bool bHeading = Trimmed.StartsWith(TEXT("//")) && !Trimmed.StartsWith(TEXT("//~")) && Bango::IsSectionHeadingComment(Trimmed.Mid(2));
			const bool bReroute = Meta.HasMetadata() && (Trimmed.IsEmpty() || Trimmed.Equals(TEXT("//~"), ESearchCase::CaseSensitive));
			if (bHeading || IsUsesGraphEditorLine(Trimmed) || bReroute)
			{
				bAfterDropped = bHeading || !bReroute;
				bDroppedAny = true;
				continue;
			}
			// A heading or settings line taken out between blank lines (or at the top) leaves one blank line, not two.
			if (bAfterDropped && Trimmed.IsEmpty() && (Kept.Num() == 0 || Kept.Last().TrimStartAndEnd().IsEmpty()))
			{
				bDroppedAny = true;
				continue;
			}
			bAfterDropped = false;
			// A node's comment that the dropped lines kept from the top of the file would be read as the script's
			// description there: a blank line above it keeps it the node's (as a compact script is written).
			if (Kept.Num() == 0 && bDroppedAny && Trimmed.StartsWith(TEXT("//")) && !Trimmed.StartsWith(TEXT("//~")))
			{
				Kept.Add(FString());
			}
			Kept.Add(Visible);
		}
		while (Kept.Num() > 0 && Kept.Last().TrimStartAndEnd().IsEmpty())
		{
			Kept.Pop(); // as a script typed in the box would be
		}
		return FBangoMetadataTracker::JoinLines(Kept);
	}
}

/**
 * The details panel's box for one FBangoInlineScript or FBangoInlineCondition property: its text, typed in and applied when the box loses
 * focus (as one undoable change), kept up to date with changes made elsewhere, and the Edit button over its top-right
 * corner (which shows the window instead once it's open).
 */
class SBangoInlineScriptBox : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBangoInlineScriptBox) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, const TSharedRef<IPropertyHandle>& InStructHandle)
	{
		using namespace BangoInlineScriptCustomizationPrivate;
		StructHandle = InStructHandle;
		SourceHandle = InStructHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FBangoInlineScriptBase, Source));

		// The window's key: only for one object (several selected objects, each with its own script, have no window).
		TArray<UObject*> Outers;
		InStructHandle->GetOuterObjects(Outers);
		if (Outers.Num() == 1 && Outers[0])
		{
			SelfOwner = Outers[0];
			Target = MakeShared<FBangoInlineScriptTarget>(Outers[0], InStructHandle->GeneratePathToProperty(), InStructHandle, InStructHandle->GetPropertyDisplayName());
		}

		ReadValue(Shown, bMultipleValues);

		// Inputs its owner's C++ gives it (FBangoInlineScriptBase::UseInputsSignature): compiled and offered as its parameters.
		FString SignatureError;
		const TSharedPtr<const FBangoInputsSignature> Signature = FBangoInlineScriptTarget::GetInputsSignature(InStructHandle, SignatureError);

		ChildSlot
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SNew(SBox)
						.MaxDesiredHeight(MaxBoxHeight)
						[
							SNew(SWidgetSwitcher)
							.WidgetIndex_Lambda([this]() { return bMultipleValues ? 1 : 0; })
							+ SWidgetSwitcher::Slot()
							[
								SAssignNew(TextBox, SBangoTextEditor)
								.Text(FText::FromString(Shown))
								.InlineScriptEditor(true) // no metadata shown, and read-only while the script has some
								.CompileAsYouType(true)
								// A condition (FBangoInlineCondition): compiled as one, so `_count > 3` is fine.
								.Condition(FBangoInlineScriptTarget::IsConditionProperty(InStructHandle))
								.InputsSignature(Signature)
								// self: the actor whose details show this script (lines to what it refers to, in the viewports)
								.SelfActor_Lambda([this]() { return BangoScriptReferences::GetSelfActor(SelfOwner.Get()); })
								.IsReadOnly_Lambda([this]() { return IsLocked(); })
								.OnTextCommitted(this, &SBangoInlineScriptBox::OnTextCommitted)
								.ContextMenuExtender(this, &SBangoInlineScriptBox::ExtendContextMenu)
							]
							+ SWidgetSwitcher::Slot()
							.Padding(4.0f)
							[
								SNew(STextBlock)
								.Text(LOCTEXT("MultipleValues", "Multiple Values"))
								.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
							]
						]
					]
					// While the script's window is open: the box darkened, and a note over its middle (the box can't be typed in then).
					+ SOverlay::Slot()
					[
						SNew(SImage)
						.Image(FBangoEditorStyle::GetWhiteBrush())
						.ColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, LockedDim))
						.Visibility_Lambda([this]() { return IsWindowOpen() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					]
					// A script with graph layout (node metadata) is edited in the window, or made editable here: a note at the
					// bottom says so (above and left of the scrollbars while they're shown), with how in its tooltip.
					+ SOverlay::Slot()
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Bottom)
					.Padding(TAttribute<FMargin>::CreateLambda([this]()
					{
						const bool bVertical = TextBox.IsValid() && TextBox->IsVerticalScrollBarShown();
						const bool bHorizontal = TextBox.IsValid() && TextBox->IsHorizontalScrollBarShown();
						return FMargin(2.0f, 2.0f, 2.0f + (bVertical ? EditButtonScrollBarGap : 0.0f), LayoutNoteBottom + (bHorizontal ? EditButtonScrollBarGap : 0.0f));
					}))
					[
						SNew(SBorder)
						.BorderImage(FBangoEditorStyle::GetWhiteBrush())
						.BorderBackgroundColor_Lambda([this]() { return FSlateColor(FMath::Lerp(LayoutNoteBackground, FLinearColor(LockedNoteColor.R, LockedNoteColor.G, LockedNoteColor.B, 0.9f), GetFlash())); })
						.Padding(FMargin(4.0f, 1.0f))
						.ToolTipText(LOCTEXT("HasLayoutTooltip", "Click Edit to use the full editor, or right-click > Make Editable Inline to remove graph layout."))
						.Visibility_Lambda([this]() { return HasLayout() && !IsWindowOpen() && !bMultipleValues ? EVisibility::Visible : EVisibility::Collapsed; })
						[
							SNew(STextBlock)
							.Text(LOCTEXT("HasLayout", "Has graph layout"))
							.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
							.ColorAndOpacity_Lambda([this]() { return GetFlash() > 0.5f ? FSlateColor(FLinearColor::Black) : FSlateColor::UseSubduedForeground(); })
						]
					]
					+ SOverlay::Slot()
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.Padding(4.0f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("OpenInWindow", "Editor open. Click Edit to focus it."))
						.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
						.ColorAndOpacity(LockedNoteColor)
						.Visibility_Lambda([this]() { return IsWindowOpen() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					]
					// The Edit button, in the box's top-right corner (left of the scrollbar while it's shown): hover-only, and a
					// little see-through so the text shows.
					+ SOverlay::Slot()
					.HAlign(HAlign_Right)
					.VAlign(VAlign_Top)
					.Padding(TAttribute<FMargin>::CreateLambda([this]()
					{
						const bool bScrollBar = TextBox.IsValid() && TextBox->IsVerticalScrollBarShown();
						return FMargin(2.0f, EditButtonTop, EditButtonRight + (bScrollBar ? EditButtonScrollBarGap : 0.0f), 0.0f);
					}))
					[
						SAssignNew(EditButton, SButton)
						.Cursor(EMouseCursor::Default)
						.ButtonStyle(FAppStyle::Get(), "HoverHintOnly")
						.RenderOpacity(EditButtonOpacity)
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.ContentPadding(FMargin(0.0f))
						.ToolTipText_Lambda([this]()
						{
							if (!Target.IsValid())
							{
								return LOCTEXT("EditManyTooltip", "Select a single object to edit its script in a window.");
							}
							return IsWindowOpen()
								? LOCTEXT("ShowWindowTooltip", "Bring this script's window to the front.")
								: LOCTEXT("EditTooltip", "Edit this script in the full graph editor, in a window of its own. While the window is open, the box here can't be typed in.");
						})
						.IsEnabled_Lambda([this]() { return Target.IsValid() && !bMultipleValues && !StructHandle->IsEditConst(); })
						.OnClicked(this, &SBangoInlineScriptBox::OnEditClicked)
						[
							SNew(SImage)
							.Image(FBangoEditorStyle::GetEditScriptIcon())
							.ColorAndOpacity(FSlateColor::UseForeground())
						]
					]
				]
			]
		];

		ShownSignatureError = SignatureError;
		if (!SignatureError.IsEmpty())
		{
			// Its signature isn't registered: said here, since compiling without it can't say why its inputs are unknown.
			FBangoCompileError Error;
			Error.Message = SignatureError;
			TextBox->ShowError(Error, false);
		}
	}

	/** Keeps the box up to date with the property (undo, the window's Save, paste), except while it's being typed in. */
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
	{
		SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

		// The Edit button sits over the text, so it almost disappears while the box has keyboard focus (it comes back
		// when hovered, to be clicked).
		if (EditButton.IsValid())
		{
			const bool bTyping = TextBox.IsValid() && (TextBox->HasKeyboardFocus() || TextBox->HasFocusedDescendants());
			EditButton->SetRenderOpacity(bTyping && !EditButton->IsHovered()
				? BangoInlineScriptCustomizationPrivate::EditButtonTypingOpacity : BangoInlineScriptCustomizationPrivate::EditButtonOpacity);
		}

		// The inputs its owner gives it can change without its text changing (the object's own ones,
		// FBangoInlineScriptBase::SetInstanceInputs): checked again with the new ones, even while it's typed in.
		if (StructHandle.IsValid() && StructHandle->IsValidHandle() && TextBox.IsValid())
		{
			FString SignatureError;
			const TSharedPtr<const FBangoInputsSignature> Signature = FBangoInlineScriptTarget::GetInputsSignature(StructHandle.ToSharedRef(), SignatureError);
			if (Signature != TextBox->GetInputsSignature() || SignatureError != ShownSignatureError)
			{
				ShownSignatureError = SignatureError;
				TextBox->ClearOutsideError();
				TextBox->SetInputsSignature(Signature);
				if (!SignatureError.IsEmpty())
				{
					FBangoCompileError Error;
					Error.Message = SignatureError;
					TextBox->ShowError(Error, false);
				}
			}
		}

		if (!SourceHandle.IsValid() || !SourceHandle->IsValidHandle() || !TextBox.IsValid() || TextBox->HasAnyUserFocusOrFocusedDescendants())
		{
			return;
		}
		FString Value;
		bool bMultiple = false;
		ReadValue(Value, bMultiple);
		bMultipleValues = bMultiple;
		if (!bMultiple && !Value.Equals(Shown, ESearchCase::CaseSensitive))
		{
			Shown = Value;
			TextBox->SetText(FText::FromString(Shown));
		}
	}

private:
	TSharedPtr<IPropertyHandle> StructHandle;
	TSharedPtr<IPropertyHandle> SourceHandle;
	TSharedPtr<FBangoInlineScriptTarget> Target;
	/** The object the script is a property of, when there's just one (for self). */
	TWeakObjectPtr<UObject> SelfOwner;
	TSharedPtr<SBangoTextEditor> TextBox;
	TSharedPtr<SButton> EditButton;
	/** When the Has graph layout note last started flashing (FSlateApplication time), or a negative number. */
	double FlashStartTime = -1.0;
	/** The text the box was last given (or that was last applied from it). */
	FString Shown;
	bool bMultipleValues = false;
	/** Why the inputs its owner gives it can't be used, as last shown in the box (empty: they can). */
	FString ShownSignatureError;

	void ReadValue(FString& OutValue, bool& bOutMultiple) const
	{
		OutValue.Reset();
		bOutMultiple = false;
		if (SourceHandle.IsValid() && SourceHandle->IsValidHandle())
		{
			bOutMultiple = SourceHandle->GetValue(OutValue) == FPropertyAccess::MultipleValues;
		}
	}

	bool IsWindowOpen() const
	{
		return Target.IsValid() && FBangoInlineScriptWindows::IsOpen(Target->GetKey());
	}

	/** How lit the Has graph layout note is while it flashes: 0 (as usual) to 1 (fully lit). */
	float GetFlash() const
	{
		using namespace BangoInlineScriptCustomizationPrivate;
		if (FlashStartTime < 0.0)
		{
			return 0.0f;
		}
		const double Elapsed = FSlateApplication::Get().GetCurrentTime() - FlashStartTime;
		if (Elapsed >= LayoutNoteFlashSeconds)
		{
			return 0.0f;
		}
		return (float)FMath::Abs(FMath::Sin(Elapsed / LayoutNoteFlashSeconds * LayoutNoteFlashes * PI));
	}

	/** A left click on the box while the note is shown (it can't be typed in): the note flashes, so it's seen. Selecting still works. */
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && HasLayout() && !IsWindowOpen() && !bMultipleValues && !(EditButton.IsValid() && EditButton->IsHovered()))
		{
			FlashStartTime = FSlateApplication::Get().GetCurrentTime();
			// Keep painting while it flashes, in case nothing else would.
			RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float)
			{
				return GetFlash() > 0.0f || FSlateApplication::Get().GetCurrentTime() - FlashStartTime < BangoInlineScriptCustomizationPrivate::LayoutNoteFlashSeconds
					? EActiveTimerReturnType::Continue : EActiveTimerReturnType::Stop;
			}));
		}
		return FReply::Unhandled();
	}

	/** The script has node metadata: it's laid out for the graph, so it's edited in the window (or made editable here). */
	bool HasLayout() const
	{
		return TextBox.IsValid() && TextBox->HasNodeMetadata();
	}

	/** Something Make Editable Inline takes out: node metadata, or a #USES_GRAPH_EDITOR line. */
	bool HasLayoutToRemove() const
	{
		return HasLayout() || (TextBox.IsValid() && BangoInlineScriptCustomizationPrivate::HasUsesGraphEditorLine(TextBox->GetText().ToString()));
	}

	void ExtendContextMenu(FMenuBuilder& MenuBuilder)
	{
		MenuBuilder.BeginSection(TEXT("BangoInlineScript"), LOCTEXT("InlineScriptSection", "Inline Script"));
		MenuBuilder.AddMenuEntry(
			LOCTEXT("MakeEditableInline", "Make Editable Inline"),
			LOCTEXT("MakeEditableInlineTooltip", "Removes the script's node metadata, section headings and #USES_GRAPH_EDITOR line, so it can be typed in here. Its graph loses its layout: the nodes are laid out afresh when it's next opened in the editor."),
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateSP(this, &SBangoInlineScriptBox::MakeEditableInline),
				FCanExecuteAction::CreateLambda([this]() { return HasLayoutToRemove() && !IsLocked(); })));
		MenuBuilder.EndSection();
	}

	void MakeEditableInline()
	{
		using namespace BangoInlineScriptCustomizationPrivate;
		if (!HasLayoutToRemove() || IsLocked() || !SourceHandle.IsValid() || !SourceHandle->IsValidHandle())
		{
			return;
		}
		TSharedRef<SCustomDialog> Dialog = SNew(SCustomDialog)
			.Title(LOCTEXT("MakeEditableInlineTitle", "Make Editable Inline"))
			.Content()
			[
				SNew(STextBlock)
				.Text(LOCTEXT("MakeEditableInlineMessage", "This action will remove all node metadata. The graph representation of this script will lose all layout information. Proceed?"))
				.AutoWrapText(true)
			]
			.Buttons({
				SCustomDialog::FButton(LOCTEXT("Yes", "Yes")),
				SCustomDialog::FButton(LOCTEXT("Cancel", "Cancel")),
			});
		if (Dialog->ShowModal() != 0)
		{
			return;
		}
		FString Current;
		bool bMultiple = false;
		ReadValue(Current, bMultiple);
		if (bMultiple)
		{
			return;
		}
		Shown = StripNodeLayout(Current);
		SourceHandle->SetValue(Shown); // one undoable change
		TextBox->SetText(FText::FromString(Shown));
	}

	bool IsLocked() const
	{
		return bMultipleValues || IsWindowOpen() || !StructHandle.IsValid() || StructHandle->IsEditConst();
	}

	void OnTextCommitted(const FText& NewText, ETextCommit::Type CommitType)
	{
		if (IsLocked() || !SourceHandle.IsValid() || !SourceHandle->IsValidHandle())
		{
			return;
		}
		const FString Text = NewText.ToString();
		FString Current;
		bool bMultiple = false;
		ReadValue(Current, bMultiple);
		if (!bMultiple && Text.Equals(Current, ESearchCase::CaseSensitive))
		{
			return;
		}
		Shown = Text;
		// One undoable change, for every selected object: the text, and an ID for any that has none (its persistent variables are kept under it).
		const FScopedTransaction Transaction(NSLOCTEXT("BangoInlineScript", "EditInlineScriptText", "Edit Inline Script"));
		Bango::GiveInlineScriptIds(StructHandle);
		SourceHandle->SetValue(Text);
	}

	FReply OnEditClicked()
	{
		if (Target.IsValid())
		{
			// What's typed but not applied yet goes in first, so the window opens on it.
			if (TextBox.IsValid() && !IsLocked())
			{
				OnTextCommitted(TextBox->GetText(), ETextCommit::Default);
			}
			FBangoInlineScriptWindows::Open(Target.ToSharedRef());
		}
		return FReply::Handled();
	}
};

namespace BangoInlineScriptCustomizationPrivate
{
	/**
	 * For a condition's rows: what it depends on (FBangoDependencies), compiled again only when its text changes.
	 * Nothing if it's several objects' with different text, or it doesn't compile (the box shows why).
	 */
	class FConditionDependencies
	{
	public:
		FConditionDependencies(const TSharedRef<IPropertyHandle>& InStructHandle)
			: StructHandle(InStructHandle)
			, SourceHandle(InStructHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FBangoInlineScriptBase, Source)))
		{
		}

		/** The dependencies, or null. bOutEmpty: there's no text (always true). */
		const FBangoDependencies* Get(bool& bOutEmpty)
		{
			bOutEmpty = false;
			FString Source;
			if (!SourceHandle.IsValid() || SourceHandle->GetValue(Source) != FPropertyAccess::Success)
			{
				return nullptr;
			}
			if (Source.TrimStartAndEnd().IsEmpty())
			{
				bOutEmpty = true;
				return nullptr;
			}
			FString SignatureError;
			const TSharedPtr<const FBangoInputsSignature> Signature = FBangoInlineScriptTarget::GetInputsSignature(StructHandle, SignatureError);
			if (!bCached || Source != CachedSource || Signature != CachedSignature)
			{
				bCached = true;
				CachedSource = Source;
				CachedSignature = Signature; // its owner can change the inputs it gives it
				FBangoProgram Program;
				FBangoCompileError CompileError;
				bCompiled = Bango::CompileCondition(Source, TEXT("Condition"), FBangoModule::Get().GetCommands(), Program, CompileError, Signature.Get());
				Dependencies = Program.ConditionDependencies;
			}
			return bCompiled ? &Dependencies : nullptr;
		}

	private:
		TSharedRef<IPropertyHandle> StructHandle;
		TSharedPtr<IPropertyHandle> SourceHandle;
		FString CachedSource;
		TSharedPtr<const FBangoInputsSignature> CachedSignature;
		bool bCached = false;
		bool bCompiled = false;
		FBangoDependencies Dependencies;
	};
}

void FBangoInlineScriptCustomization::CustomizeChildren(TSharedRef<IPropertyHandle> StructHandle, IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils& Utils)
{
	using namespace BangoInlineScriptCustomizationPrivate;
	if (!FBangoInlineScriptTarget::IsConditionProperty(StructHandle))
	{
		return;
	}
	const TSharedRef<FConditionDependencies> Info = MakeShared<FConditionDependencies>(StructHandle);
	const TSharedPtr<IPropertyHandle> PollHandle = StructHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FBangoInlineCondition, PollInterval));

	// When it's checked, if watched (a trigger's Condition is).
	auto CheckedText = [Info, PollHandle]() -> FText
	{
		bool bEmpty = false;
		const FBangoDependencies* Dependencies = Info->Get(bEmpty);
		if (bEmpty)
		{
			return LOCTEXT("ConditionEmpty", "Empty: always true.");
		}
		if (!Dependencies)
		{
			return FText::GetEmpty();
		}
		if (Dependencies->PollReason.IsEmpty())
		{
			return Dependencies->Globals.Num() + Dependencies->Inputs.Num() > 0
				? LOCTEXT("ConditionOnChange", "Checked again when a global or input it reads changes.")
				: LOCTEXT("ConditionNever", "Its answer never changes: it reads no globals or inputs.");
		}
		float Interval = -1.0f;
		if (PollHandle.IsValid())
		{
			PollHandle->GetValue(Interval);
		}
		if (Interval < 0.0f)
		{
			Interval = GetDefault<UBangoSettings>()->DefaultConditionPollInterval;
		}
		const FText Reason = FText::FromString(Dependencies->PollReason);
		return Interval <= 0.0f
			? FText::Format(LOCTEXT("ConditionEveryFrame", "Checked every frame: {0}."), Reason)
			: FText::Format(LOCTEXT("ConditionPolled", "Checked every {0} s: {1}."), FText::AsNumber(Interval), Reason);
	};
	auto IsPolled = [Info]()
	{
		bool bEmpty = false;
		const FBangoDependencies* Dependencies = Info->Get(bEmpty);
		return Dependencies && !Dependencies->PollReason.IsEmpty();
	};

	ChildBuilder.AddCustomRow(LOCTEXT("ConditionChecked", "Checked"))
		.Visibility(TAttribute<EVisibility>::CreateLambda([CheckedText]() { return CheckedText().IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; }))
		.NameContent()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("ConditionCheckedLabel", "Checked"))
			.Font(IDetailLayoutBuilder::GetDetailFont())
		]
		.ValueContent()
		.MinDesiredWidth(320.0f)
		[
			SNew(STextBlock)
			.Text_Lambda(CheckedText)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.AutoWrapText(true)
		];
	if (PollHandle.IsValid())
	{
		ChildBuilder.AddProperty(PollHandle.ToSharedRef())
			.Visibility(TAttribute<EVisibility>::CreateLambda([IsPolled]() { return IsPolled() ? EVisibility::Visible : EVisibility::Collapsed; }))
			.ToolTip(LOCTEXT("PollIntervalTip", "How often it's checked when watched, in seconds (0: every frame), since it calls a command or uses `call`, whose answers can change without anything Bango sees changing. Below 0: the project's Default Condition Poll Interval (Project Settings > Plugins > Bango)."));
	}
}

TSharedRef<IPropertyTypeCustomization> FBangoInlineScriptCustomization::MakeInstance()
{
	return MakeShared<FBangoInlineScriptCustomization>();
}

void FBangoInlineScriptCustomization::CustomizeHeader(TSharedRef<IPropertyHandle> StructHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils)
{
	HeaderRow
		.NameContent()
		[
			StructHandle->CreatePropertyNameWidget()
		]
		.ValueContent()
		.MinDesiredWidth(320.0f)
		.MaxDesiredWidth(1200.0f)
		[
			SNew(SBangoInlineScriptBox, StructHandle)
		];
}

#undef LOCTEXT_NAMESPACE
