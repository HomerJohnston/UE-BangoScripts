#include "SBangoJumpTag.h"

#include "BangoEditorSettings.h"
#include "BangoGraph.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SBangoJumpTag"

namespace BangoJumpTagStyle
{
	static const FLinearColor Fill(0.02f, 0.02f, 0.02f, 0.95f);
	/** Empty: a faint solid grey pill. */
	static const FLinearColor EmptyFill(0.5f, 0.5f, 0.5f, 0.2f);
	static const FLinearColor Missing(0.95f, 0.2f, 0.2f);
	static constexpr float EmptyWidth = 18.0f;

	/** A white rounded box: it's drawn in the tint it's given (the border's colour). */
	static const FSlateBrush* GetBrush()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 2.0f);
		return &Brush;
	}
}

void SBangoJumpTag::Construct(const FArguments& InArgs)
{
	using namespace BangoJumpTagStyle;
	Label = InArgs._Label;
	ShowWhenEmpty = InArgs._ShowWhenEmpty;
	HideWhenEmpty = InArgs._HideWhenEmpty;
	LabelExists = InArgs._LabelExists;
	OnSetLabel = InArgs._OnSetLabel;
	OnDrawn = InArgs._OnDrawn;
	bForInput = InArgs._ForInput;
	EmptyToolTip = InArgs._EmptyToolTip.IsEmpty()
		? LOCTEXT("EmptyTip", "Jump: type a label's name here to go there (written '-> label').")
		: InArgs._EmptyToolTip;

	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 8);
	// The arrow: before the name for a jump (`-> name`), after it for a label badge (`name ->`, into the pin).
	const TSharedRef<SWidget> Arrow = SNew(STextBlock)
		.Text(FText::FromString(FString(TEXT("\u2192"))))
		.Font(Font)
		.ColorAndOpacity_Lambda([this]() { return FSlateColor(GetTextColor()); })
		.Visibility_Lambda([this]() { return IsInUse() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; });
	// The name, in a box that's 0 wide while it's collapsed (an automatic name, `_001`, with Collapse Automatic
	// Labels on, not being typed): the box stays in the widget tree, so a click on the arrow can still give it
	// keyboard focus (OnMouseButtonDown).
	const TSharedRef<SWidget> Box = SNew(SBox)
		.WidthOverride_Lambda([this]() { return IsNameShown() ? FOptionalSize() : FOptionalSize(0.0f); })
		.Clipping(EWidgetClipping::ClipToBounds)
		[
			SNew(SBox)
			.Padding_Lambda([this]() // the gap to the arrow, when there's one
			{
				return !IsInUse() ? FMargin(0.0f) : bForInput ? FMargin(0.0f, 0.0f, 2.0f, 0.0f) : FMargin(2.0f, 0.0f, 0.0f, 0.0f);
			})
			[
				SAssignNew(TextBox, SEditableText)
				// Not while something is dragged (a wire): the drag goes to the pin it belongs to, not the text box.
				.Visibility_Lambda([]() { return FSlateApplication::Get().IsDragDropping() ? EVisibility::HitTestInvisible : EVisibility::Visible; })
				.Text_Lambda([this]() { return FText::FromString(GetLabel()); })
				.Font(Font)
				.ColorAndOpacity_Lambda([this]() { return FSlateColor(GetTextColor()); })
				.MinDesiredWidth(this, &SBangoJumpTag::GetMinWidth)
				.SelectAllTextWhenFocused(true)
				.RevertTextOnEscape(true)
				.ClearKeyboardFocusOnCommit(true)
				.OnTextCommitted(this, &SBangoJumpTag::OnCommitted)
				// Given less room than the name needs (a width cap around the tag), it ends in an ellipsis.
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
		];
	// The arrow keeps its width; the name takes what's left, so a tag given less than it wants (its parent caps its
	// width) shortens the name, inside the tag, rather than running out of it.
	const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	const auto AddArrow = [&Row, &Arrow]()
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[Arrow];
	};
	const auto AddName = [&Row, &Box]()
	{
		Row->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Box];
	};
	if (bForInput)
	{
		AddName();
		AddArrow();
	}
	else
	{
		AddArrow();
		AddName();
	}
	// Two rounded boxes: the outline colour, and the fill 1 unit inside it.
	// An empty tag (no label, not being typed in) shows only with the editor setting Show Empty Label Badges.
	ChildSlot
	[
		SNew(SBorder)
		.Visibility_Lambda([this]()
		{
			if (IsInUse() || ShowWhenEmpty.Get(false))
			{
				return EVisibility::Visible;
			}
			if (!GetDefault<UBangoEditorSettings>()->bShowEmptyLabelBadges)
			{
				return EVisibility::Collapsed;
			}
			return HideWhenEmpty.Get(false) ? EVisibility::Hidden : EVisibility::Visible; // zoomed out: its space kept
		})
		.BorderImage(GetBrush())
		.BorderBackgroundColor(this, &SBangoJumpTag::GetOutlineColor)
		.Padding(2.0f)
		.ToolTipText(this, &SBangoJumpTag::GetTagToolTip)
		.Cursor(EMouseCursor::Default) // not its node's move cursor
		[
			//SNew(SBorder)
			//.BorderImage(GetBrush())
			//.BorderBackgroundColor(this, &SBangoJumpTag::GetFillColor)
			//.Padding(FMargin(3.0f, 0.0f))
			//[
				Row
			//]
		]
	];
}

FString SBangoJumpTag::GetLabel() const
{
	return Label.Get().TrimStartAndEnd();
}

bool SBangoJumpTag::IsInUse() const
{
	return !GetLabel().IsEmpty() || (TextBox.IsValid() && TextBox->HasKeyboardFocus());
}

bool SBangoJumpTag::IsNameShown() const
{
	return UBangoEditorSettings::ShowsLabelName(GetLabel()) || (TextBox.IsValid() && TextBox->HasKeyboardFocus());
}

FReply SBangoJumpTag::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// An arrow alone (its name collapsed): clicking it opens the name to type in.
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && !IsNameShown() && TextBox.IsValid())
	{
		return FReply::Handled().SetUserFocus(TextBox.ToSharedRef(), EFocusCause::Mouse);
	}
	return SCompoundWidget::OnMouseButtonDown(MyGeometry, MouseEvent);
}

bool SBangoJumpTag::IsMissing() const
{
	return !GetLabel().IsEmpty() && !LabelExists.Get(true);
}

FLinearColor SBangoJumpTag::GetTextColor() const
{
	return IsMissing() ? BangoJumpTagStyle::Missing : GetDefault<UBangoEditorSettings>()->GotoLineColor.CopyWithNewOpacity(1.0f);
}

FSlateColor SBangoJumpTag::GetOutlineColor() const
{
	return FSlateColor(IsInUse() ? GetTextColor().CopyWithNewOpacity(0.25f) : FLinearColor::Transparent);
}

FSlateColor SBangoJumpTag::GetFillColor() const
{
	return FSlateColor(IsInUse() ? BangoJumpTagStyle::Fill : BangoJumpTagStyle::EmptyFill);
}

float SBangoJumpTag::GetMinWidth() const
{
	return IsInUse() ? 0.0f : BangoJumpTagStyle::EmptyWidth;
}

FText SBangoJumpTag::GetTagToolTip() const
{
	const FString Name = GetLabel();
	if (Name.IsEmpty())
	{
		return EmptyToolTip;
	}
	if (bForInput)
	{
		return IsMissing()
			? FText::Format(LOCTEXT("DuplicateBadgeTip", "label {0}: this graph has another label {0}, and a label's name must be its own. Type to rename it (its jumps are renamed too)."), FText::FromString(Name))
			: FText::Format(LOCTEXT("BadgeTip", "label {0}: jumps to {0} (gotos, Then jumps, entries' ->) come in here. Type to rename it (its jumps are renamed too); empty it to take it off, if nothing jumps to it. Right-click the node for Split into Label Node."), FText::FromString(Name));
	}
	if (IsMissing())
	{
		return FText::Format(LOCTEXT("MissingTip", "-> {0}: there's no label {0} in this graph. Empty the box to remove the jump."), FText::FromString(Name));
	}
	return FText::Format(LOCTEXT("JumpTip", "-> {0}: goes to label {0}. Empty the box to remove the jump."), FText::FromString(Name));
}

void SBangoJumpTag::OnCommitted(const FText& Text, ETextCommit::Type Commit)
{
	if (Commit == ETextCommit::OnCleared || !OnSetLabel)
	{
		return;
	}
	const FString Typed = Text.ToString().TrimStartAndEnd();
	if (Typed.Equals(GetLabel(), ESearchCase::CaseSensitive))
	{
		return;
	}
	FString Error;
	if (!OnSetLabel(Typed, Error))
	{
		// Refused: say why; the box goes back to the jump it had.
		FNotificationInfo Info(FText::FromString(Error.IsEmpty() ? FString(TEXT("That jump can't be set.")) : Error));
		Info.ExpireDuration = 4.0f;
		FSlateNotificationManager::Get().AddNotification(Info);
		if (TextBox.IsValid())
		{
			TextBox->SetText(FText::FromString(GetLabel()));
		}
	}
}

int32 SBangoJumpTag::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (OnDrawn && !GetLabel().IsEmpty())
	{
		// Where it's drawn, render transforms included (a tag hung outside its node).
		const FSlateRect Bounds = AllottedGeometry.GetRenderBoundingRect();
		OnDrawn(FVector2f(bForInput ? Bounds.Left : Bounds.Right, (Bounds.Top + Bounds.Bottom) * 0.5f), Bounds);
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
}

#undef LOCTEXT_NAMESPACE
