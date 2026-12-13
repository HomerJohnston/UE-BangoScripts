#include "BangoSlotEntryRows.h"

#include "BangoCommand.h"
#include "BangoEditorStyle.h"
#include "BangoEdGraphNode.h"
#include "BangoGraph.h"
#include "Containers/Ticker.h"
#include "HAL/PlatformTime.h"
#include "Framework/Application/SlateApplication.h"
#include "SBangoEntryDragRow.h"
#include "SBangoFlagToggle.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateStyleRegistry.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "BangoSlotEntryRows"

namespace BangoSlotEntryRowsPrivate
{
	/** A refused edit: why, as a notification (the row is drawn again as it was). */
	static void Notify(const FString& Error)
	{
		if (Error.IsEmpty())
		{
			return;
		}
		FNotificationInfo Info(FText::FromString(Error));
		Info.ExpireDuration = 6.0f;
		Info.bUseSuccessFailIcons = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(SNotificationItem::CS_Fail);
		}
	}

	/** Whether Text is a whole number (a slot's): digits, maybe a '-' first. */
	static bool IsWholeNumber(const FString& Text)
	{
		if (Text.IsEmpty())
		{
			return false;
		}
		for (int32 Index = 0; Index < Text.Len(); ++Index)
		{
			if (!FChar::IsDigit(Text[Index]) && !(Index == 0 && Text[Index] == TEXT('-') && Text.Len() > 1))
			{
				return false;
			}
		}
		return Text.Len() <= 10;
	}

	static FSlateFontInfo SmallFont()
	{
		return FCoreStyle::GetDefaultFontStyle("Regular", 8);
	}

	/**
	 * A flag's toggle: its icon, bright when it's on and dim when it's off (its word if there's no icon), its name in
	 * its tooltip; Set turns it on or off, as one undoable change.
	 */
	static TSharedRef<SWidget> MakeToggle(bool bOn, const FSlateBrush* Icon, const FText& Label, const FText& ToolTip, TFunction<bool(bool, FString&)> Set)
	{
		const TSharedRef<SWidget> Face = Icon
			? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Icon).ColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, bOn ? 1.0f : 0.3f)))
			: StaticCastSharedRef<SWidget>(SNew(STextBlock).Text(Label).Font(SmallFont()));
		return SNew(SBox)
			.Padding(FMargin(1.0f, 0.0f))
			.WidthOverride(24)
			[
				SNew(SCheckBox)
				.Cursor(EMouseCursor::Default)
				.Style(FAppStyle::Get(), "ToggleButtonCheckbox")
				.IsChecked(bOn ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
				.ToolTipText(FText::Format(LOCTEXT("FlagTip", "{0} ({1})\n{2}"), Label, bOn ? LOCTEXT("FlagOn", "on") : LOCTEXT("FlagOff", "off"), ToolTip))
				.Padding(2)
				.OnCheckStateChanged_Lambda([Set](ECheckBoxState State)
				{
					FString Error;
					if (Set && !Set(State == ECheckBoxState::Checked, Error))
					{
						Notify(Error);
					}
				})
				[
					Face
				]
			];
	}

	/** The toggle for <once>, <tailOnly> or <fallback> (Bango::GraphEntryOnce, GraphEntryTailOnly, GraphEntryFallback), with BangoScripts' icon. */
	static TSharedRef<SWidget> MakeFlagToggle(const FBangoNodeDecoratorContext& Context, int32 Entry, uint8 Flag, const FText& Label, const FText& ToolTip)
	{
		const bool bOn = Context.EntryFlags.IsValidIndex(Entry) && (Context.EntryFlags[Entry] & Flag) != 0;
		const TFunction<bool(int32, uint8, bool, FString&)> SetFlag = Context.SetEntryFlag;
		return MakeToggle(bOn, FBangoEditorStyle::GetEntryFlagIcon(Flag), Label, ToolTip, [SetFlag, Entry, Flag](bool bOnNow, FString& OutError)
		{
			return SetFlag ? SetFlag(Entry, Flag, bOnNow, OutError) : true;
		});
	}

	/** The toggle for a flag of the command's own (FBangoCommandSignature::EntryFlag), with the icon it names. */
	static TSharedRef<SWidget> MakeCustomFlagToggle(const FBangoNodeDecoratorContext& Context, int32 Entry, const FBangoEntryFlagInfo& Info)
	{
		TArray<FString> Names;
		if (Context.EntryCustomFlags.IsValidIndex(Entry))
		{
			Context.EntryCustomFlags[Entry].ParseIntoArray(Names, TEXT(" "));
		}
		const FSlateBrush* Icon = Bango::GetEntryFlagIcon(Info);
		const FText Label = Info.Label.IsEmpty() ? FText::FromString(Info.Name) : Info.Label;
		const FText ToolTip = Info.ToolTip.IsEmpty() ? FText::FromString(FString::Printf(TEXT("<%s>"), *Info.Name)) : Info.ToolTip;
		const TFunction<bool(int32, const FString&, bool, FString&)> SetFlag = Context.SetEntryCustomFlag;
		const FString Name = Info.Name;
		return MakeToggle(Names.Contains(Info.Name), Icon, Label, ToolTip, [SetFlag, Entry, Name](bool bOnNow, FString& OutError)
		{
			return SetFlag ? SetFlag(Entry, Name, bOnNow, OutError) : true;
		});
	}
}

TSharedPtr<SWidget> FBangoSlotEntryRows::MakeRowsArea(const FBangoNodeDecoratorContext& Context)
{
	// Zoomed out (Medium detail and further, v0.247): the parts only for editing are hidden, their space kept.
	const TFunction<bool()> IsZoomedOut = Context.IsZoomedOut;
	const TAttribute<EVisibility> EditingOnly = TAttribute<EVisibility>::CreateLambda([IsZoomedOut]()
	{
		return IsZoomedOut && IsZoomedOut() ? EVisibility::Hidden : EVisibility::Visible;
	});
	using namespace BangoSlotEntryRowsPrivate;
	if (!Context.bEntries)
	{
		return nullptr;
	}
	const TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	const int32 Count = Context.EntryConditions.Num();
	// Enter in a slot box moves on to the next entry's: the boxes are kept on the node, as the rows are built again
	// after an edit, and the one waiting for focus gets it once it's drawn.
	UBangoEdGraphNode* const BangoNode = Cast<UBangoEdGraphNode>(Context.GraphNode);
	const TWeakObjectPtr<UBangoEdGraphNode> WeakNode = BangoNode;
	if (BangoNode)
	{
		BangoNode->SlotEntryBoxes.Reset();
		BangoNode->SlotEntryBoxes.SetNum(Count);
	}
	for (int32 Entry = 0; Entry < Count; ++Entry)
	{
		const int32 Slot = Context.EntrySlots.IsValidIndex(Entry) ? Context.EntrySlots[Entry] : 0;
		const int32 Id = Context.EntryIds.IsValidIndex(Entry) ? Context.EntryIds[Entry] : 0;
		// One keyed by its text has no ID: its line's text key is its ID.
		const bool bKeyed = Context.EntryFlags.IsValidIndex(Entry) && (Context.EntryFlags[Entry] & Bango::GraphEntryKeyed) != 0;
		const FString Key = bKeyed && Context.EntryKeys.IsValidIndex(Entry) ? Context.EntryKeys[Entry] : FString();
		const FString IdLabel = !bKeyed ? FString::Printf(TEXT("ID:%06d"), Id) : Key.IsEmpty() ? FString(TEXT("(no key yet)")) : Key;
		const FString Goto = Context.EntryGotos.IsValidIndex(Entry) ? Context.EntryGotos[Entry] : FString();
		const bool bInRow = Context.EntryDrawsStatements.IsValidIndex(Entry) && Context.EntryDrawsStatements[Entry];
		const TArray<TSharedPtr<FBangoNodeDecoratorContext>>* Statements = Context.EntryStatements.IsValidIndex(Entry) ? &Context.EntryStatements[Entry] : nullptr;
		const TSharedPtr<FBangoNodeDecoratorContext> Command = bInRow && Statements && Statements->Num() > 0 ? (*Statements)[0] : nullptr;
		const bool bDisabled = Context.EntryDisabled.IsValidIndex(Entry) && Context.EntryDisabled[Entry];
		const bool bDimmed = Context.bHasEntryDebug && !(Context.DebugEntryPassed.IsValidIndex(Entry) && Context.DebugEntryPassed[Entry]);
		const bool bRunning = Context.bHasEntryDebug && Context.DebugRunningEntry == Entry;

		// Its slot: a whole number, any (slots out of order are a compile error).
		const TFunction<bool(int32, int32, FString&)> SetSlot = Context.SetEntrySlot;
		const TSharedRef<SEditableTextBox> SlotEdit = SNew(SEditableTextBox)
			.Text(FText::FromString(FString::Printf(TEXT("%02d"), Slot)))
			.Font(SmallFont())
			.SelectAllTextWhenFocused(true)
			.ToolTipText(LOCTEXT("SlotTip", "Its slot. Each slot offers its first entry whose condition passes and that isn't used up; the entries' slots go up. Enter moves on to the next entry's slot."))
			.OnTextCommitted_Lambda([SetSlot, Entry, Slot, Count, WeakNode](const FText& Text, ETextCommit::Type CommitType)
			{
				const FString Typed = Text.ToString().TrimStartAndEnd();
				if (!IsWholeNumber(Typed))
				{
					Notify(TEXT("A slot is a whole number, like 1 or 02."));
					return;
				}
				// Enter: the next entry's slot box gets focus (the one drawn after this edit, if the rows are built
				// again, or the one there now, if they aren't), on the next frame, once this commit is over.
				UBangoEdGraphNode* Node = WeakNode.Get();
				if (CommitType == ETextCommit::OnEnter && Node && Entry + 1 < Count)
				{
					Node->PendingSlotFocusEntry = Entry + 1;
					Node->PendingSlotFocusTime = FPlatformTime::Seconds();
					FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakNode](float)
					{
						UBangoEdGraphNode* Waiting = WeakNode.Get();
						if (Waiting && Waiting->SlotEntryBoxes.IsValidIndex(Waiting->PendingSlotFocusEntry))
						{
							if (const TSharedPtr<SWidget> Box = Waiting->SlotEntryBoxes[Waiting->PendingSlotFocusEntry].Pin())
							{
								FSlateApplication::Get().SetKeyboardFocus(Box, EFocusCause::Navigation);
							}
						}
						return false; // once
					}));
				}
				FString Error;
				const int32 NewSlot = FCString::Atoi(*Typed);
				if (NewSlot != Slot && SetSlot && !SetSlot(Entry, NewSlot, Error))
				{
					Notify(Error);
				}
			});
		if (BangoNode)
		{
			BangoNode->SlotEntryBoxes[Entry] = SlotEdit;
			if (BangoNode->PendingSlotFocusEntry == Entry && FPlatformTime::Seconds() - BangoNode->PendingSlotFocusTime < 1.0)
			{
				// Built again after the edit: this box gets focus once it's drawn.
				const TWeakPtr<SEditableTextBox> WeakEdit = SlotEdit;
				SlotEdit->RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateLambda([WeakEdit, WeakNode](double, float)
				{
					if (const TSharedPtr<SEditableTextBox> Edit = WeakEdit.Pin())
					{
						FSlateApplication::Get().SetKeyboardFocus(Edit, EFocusCause::Navigation);
					}
					if (UBangoEdGraphNode* Waiting = WeakNode.Get())
					{
						Waiting->PendingSlotFocusEntry = INDEX_NONE;
					}
					return EActiveTimerReturnType::Stop;
				}));
			}
		}
		const TSharedRef<SWidget> SlotBox = SNew(SBox)
			.MinDesiredWidth(24.0f)
			[
				SlotEdit
			];

		// Its ID: faint, and selectable to copy.
		const TSharedRef<SWidget> IdText = SNew(SBox)
			.VAlign(VAlign_Center)
			.Padding(FMargin(4.0f, 0.0f))
			[
				SNew(SEditableText)
				.Text(FText::FromString(IdLabel))
				.IsReadOnly(true)
				.Font(SmallFont())
				.ColorAndOpacity(FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.45f)))
				.ToolTipText(bKeyed
					? LOCTEXT("KeyTip", "Its ID is its line's text key, unique across the project: what <once> and <showOnce> are kept by. Change the key in its text.")
					: LOCTEXT("IdTip", "Its ID, unique across the project: what <once> and <showOnce> are kept by, and its command's first argument."))
			];
		IdText->SetVisibility(EditingOnly);

		// Its command, as written: typing a new one replaces it; emptying the box takes it out.
		TSharedRef<SWidget> CommandWidget = SNullWidget::NullWidget;
		if (bInRow)
		{
			const FString CommandText = Command.IsValid() ? Command->NodeText : FString();
			const FString CommandError = Command.IsValid() ? Command->ErrorMessage : FString();
			const TFunction<bool(const FString&, FString&)> SetText = Command.IsValid() ? Command->SetNodeText : TFunction<bool(const FString&, FString&)>();
			const TFunction<bool(int32, int32, const FString&, FString&)> Insert = Context.InsertEntryStatement;
			const TFunction<bool(int32, int32, FString&)> Remove = Context.RemoveEntryStatement;
			CommandWidget = SNew(SEditableTextBox)
				.Text(FText::FromString(CommandText))
				.HintText(LOCTEXT("CommandHint", "Its command, like guybrush Say(\"Hi.\")"))
				.Font(SmallFont())
				.ToolTipText(CommandError.IsEmpty()
					? LOCTEXT("CommandTip", "Its command, one call, as written in the script. It gets the entry's ID first: don't write it here.")
					: FText::FromString(CommandError))
				.ForegroundColor(CommandError.IsEmpty() ? FSlateColor::UseForeground() : FSlateColor(FLinearColor(1.0f, 0.35f, 0.35f)))
				.OnTextCommitted_Lambda([SetText, Insert, Remove, Entry, CommandText](const FText& Text, ETextCommit::Type)
				{
					FString Typed = Text.ToString().TrimStartAndEnd();
					Typed.RemoveFromEnd(TEXT(";"));
					Typed.TrimEndInline();
					if (Typed.Equals(CommandText, ESearchCase::CaseSensitive))
					{
						return;
					}
					FString Error;
					bool bDone = true;
					if (Typed.IsEmpty())
					{
						bDone = !Remove || Remove(Entry, 0, Error);
					}
					else if (SetText)
					{
						bDone = SetText(Typed, Error);
					}
					else if (Insert)
					{
						bDone = Insert(Entry, 0, Typed, Error);
					}
					if (!bDone)
					{
						Notify(Error);
					}
				});
		}
		else
		{
			CommandWidget = SNew(STextBlock)
				.Text(LOCTEXT("AsNodes", "(nodes, wired to its pin: an entry is one command)"))
				.Font(SmallFont())
				.ColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.6f, 0.3f)));
		}

		// Its jump: a label's name, or nothing.
		const TFunction<bool(int32, const FString&, FString&)> SetGoto = Context.SetEntryGoto;
		const TSharedRef<SWidget> GotoBox = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(FMargin(6.0f, 0.0f, 3.0f, 0.0f))
			[
				SNew(STextBlock)
				.Text(LOCTEXT("Arrow", "->"))
				.Font(SmallFont())
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox)
				.MinDesiredWidth(80.0f)
				[
					SNew(SEditableTextBox)
					.Text(FText::FromString(Goto))
					.HintText(LOCTEXT("GotoHint", "label"))
					.Font(SmallFont())
					.ToolTipText(LOCTEXT("GotoTip", "Where the script goes after it: the block closes, then it goes to this label. Empty: the command decides what's next."))
					.OnTextCommitted_Lambda([SetGoto, Entry, Goto](const FText& Text, ETextCommit::Type)
					{
						const FString Typed = Text.ToString().TrimStartAndEnd();
						FString Error;
						if (!Typed.Equals(Goto, ESearchCase::CaseSensitive) && SetGoto && !SetGoto(Entry, Typed, Error))
						{
							Notify(Error);
						}
					})
				]
			];

		// Once, then the command's own flags, then tailOnly and fallback (as they're written).
		const TSharedRef<SHorizontalBox> Flags = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
			[
				MakeFlagToggle(Context, Entry, Bango::GraphEntryOnce, LOCTEXT("Once", "Once"), LOCTEXT("OnceTip", "<once>: used up when it runs (from the block's next opening)."))
			];
		for (const FBangoEntryFlagInfo& Info : Context.EntryFlagInfos)
		{
			Flags->AddSlot().AutoWidth()
			[
				MakeCustomFlagToggle(Context, Entry, Info)
			];
		}
		Flags->AddSlot().AutoWidth()
		[
			MakeFlagToggle(Context, Entry, Bango::GraphEntryTailOnly, LOCTEXT("TailOnly", "Tail Only"), LOCTEXT("TailOnlyTip", "<tailOnly>: only when an entry above it can be offered, or has run. Not the first entry, and not a fallback."))
		];
		Flags->AddSlot().AutoWidth()
		[
			MakeFlagToggle(Context, Entry, Bango::GraphEntryFallback, LOCTEXT("Fallback", "Fallback"), LOCTEXT("FallbackTip", "<fallback>: only when no other entry can be offered. Fallbacks go in the last slot."))
		];
		Flags->SetVisibility(EditingOnly);

		// The entry's pin. With its command drawn in the row, wiring it makes the entry jump there (-> label, drawn as a
		// wire: spec v0.208); with its command drawn as nodes, it's wired to them as usual.
		const TSharedRef<SWidget> Pin = Context.MakePinWidget ? Context.MakePinWidget(Bango::NodePins::Entry(Entry)) : SNullWidget::NullWidget;

		const TSharedRef<SWidget> Header = SNew(SBorder)
			.BorderImage(bRunning ? FAppStyle::GetBrush("Graph.Node.Body") : FAppStyle::GetNoBrush())
			.BorderBackgroundColor(bRunning ? FLinearColor(1.0f, 0.8f, 0.2f, 0.6f) : FLinearColor::Transparent)
			.ColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, bDimmed || bDisabled ? 0.45f : 1.0f))
			.Padding(FMargin(Bango::NodePins::EdgeInset, 2.0f, 0.0f, 2.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[ SlotBox ]
					+ SHorizontalBox::Slot().AutoWidth()[ IdText ]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[ CommandWidget ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ Pin ]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(28.0f, 2.0f, Bango::NodePins::EdgeInset, 0.0f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(FMargin(0.0f, 0.0f, 3.0f, 0.0f))
					[
						SNew(STextBlock)
						.Text(LOCTEXT("If", "if"))
						.Font(SmallFont())
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					[
						Context.MakeEntryConditionWidget ? Context.MakeEntryConditionWidget(Entry) : SNullWidget::NullWidget
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.0f, 0.0f, 0.0f, 0.0f))
					[
						Context.MakeEntryJumpTag ? Context.MakeEntryJumpTag(Entry)
							: Context.MakeEntryGotoAnchor ? Context.MakeEntryGotoAnchor(Entry, GotoBox) : GotoBox
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ Flags ]
				]
			];

		Rows->AddSlot()
			.AutoHeight()
			[
				SNew(SBangoEntryDragRow)
				.Kind(EBangoEntryDragKind::Entry)
				.GraphNode(Context.GraphNode)
				.Entry(Entry)
				.Header(Header)
				.bShowsInsert(false)
				.DragLabel(FText::Format(LOCTEXT("DragEntry", "Move entry {0}"), FText::FromString(bKeyed ? Key : FString::FromInt(Id))))
				[
					SNullWidget::NullWidget
				]
			];
	}

	// Add Entry: a new one in the next slot, with a new ID.
	const TFunction<void()> AddEntry = Context.AddEntry;
	Rows->AddSlot()
		.AutoHeight()
		.HAlign(HAlign_Left)
		.Padding(FMargin(Bango::NodePins::EdgeInset, 4.0f, 0.0f, 0.0f))
		[
			SNew(SButton)
			.Visibility(EditingOnly)
			.Cursor(EMouseCursor::Default)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ToolTipText(LOCTEXT("AddEntryTip", "Add an entry in the next slot, with a new ID"))
			.OnClicked_Lambda([AddEntry]()
			{
				if (AddEntry)
				{
					AddEntry();
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text(LOCTEXT("AddEntry", "+ Add Entry"))
				.Font(SmallFont())
			]
		];
	return Rows;
}

TSharedPtr<IBangoNodeDecorator> Bango::FindNodeDecoratorFor(const FString& CommandName, const FBangoCommandSignature* Signature)
{
	if (TSharedPtr<IBangoNodeDecorator> Found = FindNodeDecorator(CommandName))
	{
		return Found;
	}
	if (Signature && Signature->bEntries)
	{
		static const TSharedRef<IBangoNodeDecorator> SlotEntryRows = MakeShared<FBangoSlotEntryRows>();
		return SlotEntryRows;
	}
	return nullptr;
}

#undef LOCTEXT_NAMESPACE
