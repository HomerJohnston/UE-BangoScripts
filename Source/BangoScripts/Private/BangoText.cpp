#include "BangoText.h"

#include "BangoTypes.h"
#include "Internationalization/Text.h"
#include "Misc/Guid.h"

namespace Bango
{
	FText MakeLocalizedText(const FString& Namespace, const FString& Key, const FString& Source, const FString& Notes)
	{
		// A text's notes for translators are editor-only data: only builds that have it take them.
#if WITH_EDITORONLY_DATA
		return FText::AsLocalizable_Advanced(FTextKey(Namespace), FTextKey(Key), FString(Source), FStringView(Notes));
#else
		return FText::AsLocalizable_Advanced(FTextKey(Namespace), FTextKey(Key), FString(Source));
#endif
	}

	FText MakeInvariantText(const FString& String)
	{
		return FText::AsCultureInvariant(FString(String));
	}

	bool FormatLocalizedText(const FText& Pattern, TConstArrayView<FBangoValue> Args, FText& OutText, FString& OutError)
	{
		FString Named;
		const int32 Needed = CountTextFormatValues(Pattern.ToString(), &Named);
		if (Needed < 0)
		{
			OutError = FString::Printf(TEXT("The text uses {%s}. Text placeholders are numbered: {0}, {1}, ..."), *Named);
			return false;
		}
		if (Needed > Args.Num())
		{
			OutError = FString::Printf(TEXT("The text uses {%d}, but only %d value(s) were given."), Needed - 1, Args.Num());
			return false;
		}

		FFormatOrderedArguments Arguments;
		Arguments.Reserve(Args.Num());
		for (const FBangoValue& Arg : Args)
		{
			if (!Arg.IsNil() && !Arg.GetType().IsArray())
			{
				switch (Arg.GetType().Base)
				{
				case EBangoBaseType::Int:    Arguments.Add(FFormatArgumentValue(Arg.GetInt())); continue;
				case EBangoBaseType::Double: Arguments.Add(FFormatArgumentValue(Arg.GetDouble())); continue;
				case EBangoBaseType::Text:   Arguments.Add(FFormatArgumentValue(Arg.GetText())); continue;
				default: break;
				}
			}
			Arguments.Add(FFormatArgumentValue(MakeInvariantText(Arg.ToDisplayString())));
		}
		OutText = FText::Format(FTextFormat(Pattern), MoveTemp(Arguments));
		return true;
	}

	bool GetTextKey(const FText& Text, FString& OutKey, FString* OutNamespace)
	{
		FText Current = Text;
		for (int32 Level = 0; Level < 8; ++Level) // a pattern that's itself formatted: rare, and never deep
		{
			const TOptional<FString> Key = FTextInspector::GetKey(Current);
			if (Key.IsSet() && !Key->IsEmpty())
			{
				OutKey = *Key;
				if (OutNamespace)
				{
					*OutNamespace = FTextInspector::GetNamespace(Current).Get(FString());
				}
				return true;
			}
			// A formatted text keeps how it was made: the outermost format is the last one listed (its pattern's and
			// its arguments' own formats come before it).
			TArray<FHistoricTextFormatData> Formats;
			FTextInspector::GetHistoricFormatData(Current, Formats);
			if (Formats.Num() == 0)
			{
				break;
			}
			Current = Formats.Last().SourceFmt.GetSourceText();
		}
		OutKey.Reset();
		if (OutNamespace)
		{
			OutNamespace->Reset();
		}
		return false;
	}

	FString MakeTextKey()
	{
		return FGuid::NewGuid().ToString(EGuidFormats::Digits);
	}
}
