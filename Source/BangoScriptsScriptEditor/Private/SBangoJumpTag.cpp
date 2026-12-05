#include "SBangoJumpTag.h"

#include "BangoEditorSettings.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBorder.h"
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
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 4.0f);
		return &Brush;
	}
}

void SBangoJumpTag::Construct(const FArguments& InArgs)
{
	using namespace BangoJumpTagStyle;
	Label = InArgs._Label;
	LabelExists = InArgs._LabelExists;
	OnSetLabel = InArgs._OnSetLabel;
	OnDrawn = InArgs._OnDrawn;
	EmptyToolTip = InArgs._EmptyToolTip.IsEmpty()
		? LOCTEXT("EmptyTip", "Jump: type a label's name here to go there (written '-> label').")
		: InArgs._EmptyToolTip;

	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 8);
	// Two rounded boxes: the outline colour, and the fill 1 unit inside it.
	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(GetBrush())
		.BorderBackgroundColor(this, &SBangoJumpTag::GetOutlineColor)
		.Padding(1.0f)
		.ToolTipText(this, &SBangoJumpTag::GetToolTip)
		[
			SNew(SBorder)
			.BorderImage(GetBrush())
			.BorderBackgroundColor(this, &SBangoJumpTag::GetFillColor)
			.Padding(FMargin(3.0f, 0.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 2.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString(TEXT("\u2192"))))
					.Font(Font)
					.ColorAndOpacity_Lambda([this]() { return FSlateColor(GetTextColor()); })
					.Visibility_Lambda([this]() { return IsInUse() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SAssignNew(TextBox, SEditableText)
					.Text_Lambda([this]() { return FText::FromString(GetLabel()); })
					.Font(Font)
					.ColorAndOpacity_Lambda([this]() { return FSlateColor(GetTextColor()); })
					.MinDesiredWidth(this, &SBangoJumpTag::GetMinWidth)
					.SelectAllTextWhenFocused(true)
					.RevertTextOnEscape(true)
					.ClearKeyboardFocusOnCommit(true)
					.OnTextCommitted(this, &SBangoJumpTag::OnCommitted)
				]
			]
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
	return FSlateColor(IsInUse() ? GetTextColor().CopyWithNewOpacity(0.6f) : FLinearColor::Transparent);
}

FSlateColor SBangoJumpTag::GetFillColor() const
{
	return FSlateColor(IsInUse() ? BangoJumpTagStyle::Fill : BangoJumpTagStyle::EmptyFill);
}

float SBangoJumpTag::GetMinWidth() const
{
	return IsInUse() ? 0.0f : BangoJumpTagStyle::EmptyWidth;
}

FText SBangoJumpTag::GetToolTip() const
{
	const FString Name = GetLabel();
	if (Name.IsEmpty())
	{
		return EmptyToolTip;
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
		OnDrawn(FVector2f(Bounds.Right, (Bounds.Top + Bounds.Bottom) * 0.5f));
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
}

#undef LOCTEXT_NAMESPACE
