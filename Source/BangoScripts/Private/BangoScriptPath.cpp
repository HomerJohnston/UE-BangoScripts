#include "BangoScriptPath.h"

namespace Bango
{
	bool ResolveScriptPath(const FString& ScriptPath, const FString& RelativeToFolder, FString& OutPackagePath, FString& OutError)
	{
		FString Path = ScriptPath.TrimStartAndEnd();
		Path.ReplaceInline(TEXT("\\"), TEXT("/"), ESearchCase::CaseSensitive);
		if (Path.EndsWith(TEXT(".bango"), ESearchCase::IgnoreCase))
		{
			Path = Path.Left(Path.Len() - 6);
		}
		if (Path.IsEmpty())
		{
			OutError = TEXT("No script path was given.");
			return false;
		}
		if (Path.Contains(TEXT(":"), ESearchCase::CaseSensitive))
		{
			OutError = FString::Printf(TEXT("Script path '%s' can't have a ':'. Name a script by its asset path, like '/Game/Quests/Intro', or relative to this one, like 'Intro'."), *ScriptPath);
			return false;
		}

		const bool bFull = Path.StartsWith(TEXT("/"), ESearchCase::CaseSensitive);
		const FString Joined = bFull ? Path : RelativeToFolder + TEXT("/") + Path;
		TArray<FString> Segments;
		Joined.ParseIntoArray(Segments, TEXT("/"), true);

		TArray<FString> Resolved;
		for (const FString& Segment : Segments)
		{
			if (Segment.Equals(TEXT("."), ESearchCase::CaseSensitive))
			{
				continue;
			}
			if (Segment.Equals(TEXT(".."), ESearchCase::CaseSensitive))
			{
				if (Resolved.Num() <= 1)
				{
					OutError = FString::Printf(TEXT("Script path '%s' goes above its content root (like /Game)."), *ScriptPath);
					return false;
				}
				Resolved.Pop();
				continue;
			}
			Resolved.Add(Segment);
		}

		// An object path ("Intro.Intro", as Copy Reference gives) names the same asset.
		if (Resolved.Num() > 0)
		{
			FString& Last = Resolved.Last();
			int32 Dot = INDEX_NONE;
			if (Last.FindChar(TEXT('.'), Dot))
			{
				const FString Name = Last.Left(Dot);
				const FString Object = Last.Mid(Dot + 1);
				if (Name.IsEmpty() || !Object.Equals(Name, ESearchCase::CaseSensitive))
				{
					OutError = FString::Printf(TEXT("Script path '%s' isn't a script's name: asset names can't have a '.'."), *ScriptPath);
					return false;
				}
				Last = Name;
			}
		}
		if (Resolved.Num() < 2)
		{
			OutError = FString::Printf(TEXT("Script path '%s' needs a folder and a name, like '/Game/Quests/Intro'."), *ScriptPath);
			return false;
		}
		OutPackagePath = TEXT("/") + FString::Join(Resolved, TEXT("/"));
		return true;
	}

	FString GetScriptPathFolder(const FString& ScriptName)
	{
		FString Name = ScriptName;
		if (Name.EndsWith(TEXT(".bango"), ESearchCase::IgnoreCase))
		{
			Name = Name.Left(Name.Len() - 6);
		}
		int32 Slash = INDEX_NONE;
		if (!Name.FindLastChar(TEXT('/'), Slash) || Slash <= 0)
		{
			return DefaultScriptFolder();
		}
		return Name.Left(Slash);
	}

	void FindExecPaths(const FString& Text, TArray<FBangoWrittenScriptPath>& OutPaths)
	{
		OutPaths.Reset();
		const auto IsNameChar = [](TCHAR C) { return C == TEXT('_') || FChar::IsAlnum(C); };
		const auto IsBlank = [](TCHAR C) { return C == TEXT(' ') || C == TEXT('\t') || C == TEXT('\r') || C == TEXT('\n'); };
		const int32 Len = Text.Len();
		int32 Line = 1;
		int32 At = 0;
		// Reads the string literal starting at Pos (on its opening quote): its value, and where it ends (after the quote).
		const auto ReadString = [&Text, Len](int32 Pos, FString& OutValue, int32& OutEnd)
		{
			OutValue.Reset();
			++Pos;
			while (Pos < Len && Text[Pos] != TEXT('"') && Text[Pos] != TEXT('\n'))
			{
				if (Text[Pos] == TEXT('\\') && Pos + 1 < Len && Text[Pos + 1] != TEXT('\n'))
				{
					const TCHAR E = Text[Pos + 1];
					OutValue.AppendChar(E == TEXT('n') ? TEXT('\n') : E == TEXT('t') ? TEXT('\t') : E);
					Pos += 2;
					continue;
				}
				OutValue.AppendChar(Text[Pos++]);
			}
			const bool bClosed = Pos < Len && Text[Pos] == TEXT('"');
			OutEnd = bClosed ? Pos + 1 : Pos;
			return bClosed;
		};
		while (At < Len)
		{
			const TCHAR C = Text[At];
			if (C == TEXT('\n'))
			{
				++Line;
				++At;
				continue;
			}
			if (C == TEXT('"'))
			{
				FString Skipped;
				ReadString(At, Skipped, At);
				continue;
			}
			if (C == TEXT('/') && At + 1 < Len && (Text[At + 1] == TEXT('/') || Text[At + 1] == TEXT('*')))
			{
				// A comment, a disconnected chain's line (//~) or node metadata: to the line's end. Disabled code (/* */):
				// to its end, counting its lines.
				if (Text[At + 1] == TEXT('/'))
				{
					while (At < Len && Text[At] != TEXT('\n'))
					{
						++At;
					}
					continue;
				}
				At += 2;
				while (At < Len && !(Text[At] == TEXT('*') && At + 1 < Len && Text[At + 1] == TEXT('/')))
				{
					Line += Text[At] == TEXT('\n') ? 1 : 0;
					++At;
				}
				At = FMath::Min(At + 2, Len);
				continue;
			}
			if (!IsNameChar(C))
			{
				++At;
				continue;
			}
			// A name: Exec, not part of a longer one, then '(' and a string.
			const int32 NameStart = At;
			while (At < Len && IsNameChar(Text[At]))
			{
				++At;
			}
			if (At - NameStart != 4 || FCString::Strncmp(*Text + NameStart, TEXT("Exec"), 4) != 0)
			{
				continue;
			}
			int32 Pos = At;
			int32 Lines = 0;
			while (Pos < Len && IsBlank(Text[Pos]))
			{
				Lines += Text[Pos] == TEXT('\n') ? 1 : 0;
				++Pos;
			}
			if (Pos >= Len || Text[Pos] != TEXT('('))
			{
				continue;
			}
			++Pos;
			while (Pos < Len && IsBlank(Text[Pos]))
			{
				Lines += Text[Pos] == TEXT('\n') ? 1 : 0;
				++Pos;
			}
			if (Pos >= Len || Text[Pos] != TEXT('"'))
			{
				continue;
			}
			FString Value;
			int32 End = Pos;
			const bool bClosed = ReadString(Pos, Value, End);
			int32 After = End;
			while (After < Len && (Text[After] == TEXT(' ') || Text[After] == TEXT('\t')))
			{
				++After;
			}
			// Only the whole first argument: `Exec("a" + _b)` is worked out while running.
			if (bClosed && After < Len && (Text[After] == TEXT(',') || Text[After] == TEXT(')')))
			{
				FBangoWrittenScriptPath& Found = OutPaths.AddDefaulted_GetRef();
				Found.Path = Value;
				Found.Line = Line + Lines;
			}
			Line += Lines;
			At = End;
		}
	}
}
