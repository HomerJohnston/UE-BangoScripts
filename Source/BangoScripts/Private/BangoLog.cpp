#include "BangoLog.h"

#include "Engine/Engine.h"

#if UE_BUILD_TEST
#include "Containers/Ticker.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#endif

DEFINE_LOG_CATEGORY(LogBango);

#if UE_BUILD_TEST
/**
 * A Test build compiles out the log and Unreal's on-screen debug messages, so Bango's messages would go nowhere: it
 * draws them in the game viewport itself, top left, as Unreal's are drawn in a Development build.
 */
namespace BangoLogPrivate
{
	static TAutoConsoleVariable<bool> CVarShowMessagesOnScreen(TEXT("Bango.ShowMessagesOnScreen"), true,
		TEXT("In a Test build, Bango's errors and notes are shown in the game viewport (Unreal's own on-screen messages are compiled out there)."));

	struct FMessage
	{
		FString Text;
		FColor Color;
		double Until = 0.0;
	};

	static TArray<FMessage> Messages;
	static TSharedPtr<SVerticalBox> List;
	static TSharedPtr<SBox> Holder;
	static TWeakObjectPtr<UGameViewportClient> ShownIn;
	static FTSTicker::FDelegateHandle TickerHandle;

	static void Rebuild()
	{
		if (!List.IsValid())
		{
			return;
		}
		List->ClearChildren();
		for (int32 Index = Messages.Num() - 1; Index >= 0; --Index) // newest first
		{
			List->AddSlot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(Messages[Index].Text))
				.ColorAndOpacity(FSlateColor(FLinearColor(Messages[Index].Color)))
				.ShadowOffset(FVector2D(1.0, 1.0))
				.ShadowColorAndOpacity(FLinearColor::Black)
			];
		}
	}

	/** Puts the list in the game viewport, again if it was taken out (a level change takes viewport widgets out). */
	static void Attach()
	{
		UGameViewportClient* Viewport = GEngine ? GEngine->GameViewport.Get() : nullptr;
		if (!Viewport)
		{
			return;
		}
		if (!Holder.IsValid())
		{
			SAssignNew(Holder, SBox)
			.Padding(FMargin(16.0f, 48.0f))
			.HAlign(HAlign_Left)
			.VAlign(VAlign_Top)
			.Visibility(EVisibility::HitTestInvisible)
			[
				SAssignNew(List, SVerticalBox)
			];
		}
		if (ShownIn.Get() == Viewport && Holder->GetParentWidget().IsValid())
		{
			return;
		}
		if (UGameViewportClient* Old = ShownIn.Get())
		{
			Old->RemoveViewportWidgetContent(Holder.ToSharedRef());
		}
		Viewport->AddViewportWidgetContent(Holder.ToSharedRef(), 1000);
		ShownIn = Viewport;
	}

	static bool Tick(float DeltaTime)
	{
		const double Now = FPlatformTime::Seconds();
		const int32 Removed = Messages.RemoveAll([Now](const FMessage& Message) { return Message.Until <= Now; });
		if (Messages.Num() == 0)
		{
			if (UGameViewportClient* Viewport = ShownIn.Get())
			{
				if (Holder.IsValid())
				{
					Viewport->RemoveViewportWidgetContent(Holder.ToSharedRef());
				}
			}
			ShownIn.Reset();
			TickerHandle.Reset();
			return false;
		}
		Attach();
		if (Removed > 0)
		{
			Rebuild();
		}
		return true;
	}

	static void Show(const FString& Text, const FColor& Color, float Seconds)
	{
		if (!CVarShowMessagesOnScreen.GetValueOnGameThread() || !IsInGameThread() || !GEngine)
		{
			return;
		}
		FMessage& Message = Messages.AddDefaulted_GetRef();
		Message.Text = Text;
		Message.Color = Color;
		Message.Until = FPlatformTime::Seconds() + Seconds;
		if (Messages.Num() > 12)
		{
			Messages.RemoveAt(0); // the oldest
		}
		Attach();
		Rebuild();
		if (!TickerHandle.IsValid())
		{
			TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
		}
	}
}
#endif

namespace Bango
{
	void ReportError(const FString& Message)
	{
		const FString Full = FString::Printf(TEXT("[Bango] %s"), *Message);
		UE_LOG(LogBango, Error, TEXT("%s"), *Full);

		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 30.0f, FColor::Red, Full);
		}
#if UE_BUILD_TEST
		BangoLogPrivate::Show(Full, FColor::Red, 30.0f);
#endif
	}

	void ReportNote(const FString& Message, const FColor& Color, bool bWarning)
	{
		const FString Full = FString::Printf(TEXT("[Bango] %s"), *Message);
		if (bWarning)
		{
			UE_LOG(LogBango, Warning, TEXT("%s"), *Full);
		}
		else
		{
			UE_LOG(LogBango, Display, TEXT("%s"), *Full);
		}
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, bWarning ? 10.0f : 3.0f, Color, Full);
		}
#if UE_BUILD_TEST
		BangoLogPrivate::Show(Full, Color, bWarning ? 10.0f : 3.0f);
#endif
	}

	void ShutdownMessages()
	{
#if UE_BUILD_TEST
		if (BangoLogPrivate::TickerHandle.IsValid())
		{
			FTSTicker::RemoveTicker(BangoLogPrivate::TickerHandle);
			BangoLogPrivate::TickerHandle.Reset();
		}
		if (UGameViewportClient* Viewport = BangoLogPrivate::ShownIn.Get())
		{
			if (BangoLogPrivate::Holder.IsValid())
			{
				Viewport->RemoveViewportWidgetContent(BangoLogPrivate::Holder.ToSharedRef());
			}
		}
		BangoLogPrivate::Messages.Reset();
		BangoLogPrivate::List.Reset();
		BangoLogPrivate::Holder.Reset();
		BangoLogPrivate::ShownIn.Reset();
#endif
	}
}
