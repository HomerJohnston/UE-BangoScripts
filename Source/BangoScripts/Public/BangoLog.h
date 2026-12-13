#pragma once

#include "CoreMinimal.h"

BANGOSCRIPTS_API DECLARE_LOG_CATEGORY_EXTERN(LogBango, Log, All);

namespace Bango
{
	/** Logs an error and shows it on screen. Every Bango failure goes through here. */
	BANGOSCRIPTS_API void ReportError(const FString& Message);

	/** Logs a note and shows it on screen for a few seconds, in Color (like a script being reloaded). */
	BANGOSCRIPTS_API void ReportNote(const FString& Message, const FColor& Color, bool bWarning = false);

	/**
	 * In a Test build, where Unreal compiles out the log and its on-screen messages, Report* draw their messages in the
	 * game viewport themselves (Bango.ShowMessagesOnScreen turns it off). This takes them down; the module calls it
	 * when it shuts down.
	 */
	BANGOSCRIPTS_API void ShutdownMessages();
}
