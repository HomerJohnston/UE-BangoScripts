#pragma once

#include "CoreMinimal.h"

/**
 * Script names (Bango spec section 15). A script is a Bango Script asset, named by its asset path: "/Game/Quests/Intro".
 * A script path can be full ("/Game/Quests/Intro") or relative to a folder ("Intro", "../Shared/Greet"): from a script
 * (Exec) it's relative to that script's folder; from Blueprint and C++ it's relative to /Game.
 */
namespace Bango
{
	/**
	 * Turns ScriptPath into a full asset path, like "/Game/Quests/Intro". A path that starts with "/" is full; any
	 * other is relative to RelativeToFolder (like "/Game/Quests", or "/Game" from Blueprint and C++).
	 *
	 * Backslashes work as slashes and doubled slashes are ignored; a trailing ".bango" is dropped, and so is a repeated
	 * asset name (an object path, "/Game/Quests/Intro.Intro"). "." folders are skipped; ".." goes up one, but not above
	 * the content root (the first folder, like /Game). Returns false, with OutError, for an empty path, one with a ':'
	 * (a drive letter), one that goes above its content root, or one without a folder and a name.
	 *
	 * It doesn't check that the asset exists, or that the names are allowed in asset names.
	 */
	BANGOSCRIPTS_API bool ResolveScriptPath(const FString& ScriptPath, const FString& RelativeToFolder, FString& OutPackagePath, FString& OutError);

	/** The folder a script is in, for paths relative to it: "/Game/Quests" for "/Game/Quests/Intro" (or ".../Intro.bango"). */
	BANGOSCRIPTS_API FString GetScriptPathFolder(const FString& ScriptName);

	/** A script path written in a script's text, as Exec's first argument: Exec("Intro"). */
	struct FBangoWrittenScriptPath
	{
		/** The path as written, its escapes undone. */
		FString Path;
		/** Its line, from 1. */
		int32 Line = 1;
	};

	/**
	 * The script paths a script's text runs with Exec: each call whose first argument is a string literal
	 * (`Exec("Intro")`, `Exec("../Shared/Greet", 3)`), in order. Read from the text alone, so it works on a script that
	 * doesn't compile; strings and comments are skipped, and so are disabled code (a disabled node's) and disconnected (`//~`) code,
	 * which doesn't run. A path worked out while running (`Exec(_name)`) isn't one.
	 */
	BANGOSCRIPTS_API void FindExecPaths(const FString& Text, TArray<FBangoWrittenScriptPath>& OutPaths);

	/** The folder Blueprint and C++ script paths are relative to. */
	inline const TCHAR* DefaultScriptFolder() { return TEXT("/Game"); }
}
