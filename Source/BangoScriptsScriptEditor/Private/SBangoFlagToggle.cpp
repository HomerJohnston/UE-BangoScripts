#include "SBangoFlagToggle.h"

#include "BangoCommand.h"
#include "BangoEditorStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Containers/Ticker.h"
#include "Editor.h"
#include "HAL/PlatformTime.h"
#include "Styling/AppStyle.h"
#include "Styling/SlateStyleRegistry.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace BangoFlagToggleStyle
{
	static const FLinearColor Fill(0.02f, 0.02f, 0.02f, 0.85f);
	static const FLinearColor Warning(0.95f, 0.2f, 0.2f);
	static constexpr float OffOpacity = 0.3f;

	/** A white rounded box: it's drawn in the tint it's given (the border's colour). */
	static const FSlateBrush* GetBrush()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 4.0f);
		return &Brush;
	}
}

void SBangoFlagToggle::Construct(const FArguments& InArgs)
{
	IsOn = InArgs._IsOn;
	Warning = InArgs._Warning;
	IsEditable = InArgs._IsEditable.IsSet() ? InArgs._IsEditable : TAttribute<bool>::CreateLambda([]() { return !(GEditor && GEditor->PlayWorld); });
	OnToggled = InArgs._OnToggled;

	TSharedRef<SWidget> Content = SNullWidget::NullWidget;
	if (InArgs._Icon)
	{
		Content = SNew(SImage)
			.Image(InArgs._Icon)
			.DesiredSizeOverride(FVector2D(12))
			.ColorAndOpacity(this, &SBangoFlagToggle::GetContentColor);
	}
	else
	{
		Content = SNew(STextBlock)
			.Text(InArgs._Label)
			// .Font(FAppStyle::GetFontStyle("SmallFont"))
			.ColorAndOpacity(this, &SBangoFlagToggle::GetContentColor);
	}

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(BangoFlagToggleStyle::GetBrush())
		.BorderBackgroundColor(BangoFlagToggleStyle::Fill)
		.Padding(1.0f)
		.Cursor(EMouseCursor::Default)
		[
			SNew(SCheckBox)
			.Cursor(EMouseCursor::Default)
			.Style(FAppStyle::Get(), "ToggleButtonCheckbox")
			.Padding(1.0f)
			.IsEnabled(IsEditable)
			.IsChecked_Lambda([this]() { return IsOn.Get(false) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
			{
				// On the next tick: the change may draw the node again, and make this widget anew.
				const FOnToggled Callback = OnToggled;
				const bool bNowOn = State == ECheckBoxState::Checked;
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Callback, bNowOn](float)
				{
					Callback.ExecuteIfBound(bNowOn);
					return false;
				}));
			})
			[
				SNew(SBox)
				.WidthOverride(20)
				.HeightOverride(16)
				.Padding(2)
				[
					Content
				]
			]
		]
	];
}

FSlateColor SBangoFlagToggle::GetContentColor() const
{
	if (Warning.Get(false))
	{
		return FSlateColor(BangoFlagToggleStyle::Warning);
	}
	return FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, IsOn.Get(false) ? 1.0f : BangoFlagToggleStyle::OffOpacity));
}

bool FBangoHoverReveal::Update(bool bHoveredNow) const
{
	const double Now = FPlatformTime::Seconds();
	if (bHoveredNow)
	{
		LastHoverTime = Now;
	}
	return LastHoverTime >= 0.0 && Now - LastHoverTime < Linger;
}

const FSlateBrush* Bango::GetEntryFlagIcon(uint8 Flag)
{
	return FBangoEditorStyle::GetEntryFlagIcon(Flag);
}

const FSlateBrush* Bango::GetEntryFlagIcon(const FBangoEntryFlagInfo& Info)
{
	const ISlateStyle* Style = Info.IconStyle.IsNone() ? nullptr : FSlateStyleRegistry::FindSlateStyle(Info.IconStyle);
	return Style && !Info.IconBrush.IsNone() ? Style->GetOptionalBrush(Info.IconBrush, nullptr, nullptr) : nullptr;
}
