#include "BangoParser.h"

#include "BangoLexer.h"

FString FBangoCompileError::ToString() const
{
	const FString File = FileName.IsEmpty() ? FString(TEXT("<script>")) : FileName;
	if (NodeID >= 0)
	{
		return FString::Printf(TEXT("%s(%d:%d) [node %lld]: %s"), *File, Line, Column, NodeID, *Message);
	}
	return FString::Printf(TEXT("%s(%d:%d): %s"), *File, Line, Column, *Message);
}

namespace BangoParserPrivate
{
	// Each level costs several stack frames; 64 is far more than any script needs and is safe in debug builds.
	static constexpr int32 MaxNestingDepth = 64;

	static bool IsTypeKeyword(EBangoTokenKind Kind)
	{
		switch (Kind)
		{
		case EBangoTokenKind::KwBool:
		case EBangoTokenKind::KwInt:
		case EBangoTokenKind::KwDouble:
		case EBangoTokenKind::KwString:
		case EBangoTokenKind::KwEntity:
		case EBangoTokenKind::KwText:
		case EBangoTokenKind::KwVector2:
		case EBangoTokenKind::KwVector3:
			return true;
		default:
			return false;
		}
	}

	static bool IsAssignOp(EBangoTokenKind Kind)
	{
		switch (Kind)
		{
		case EBangoTokenKind::Assign:
		case EBangoTokenKind::PlusAssign:
		case EBangoTokenKind::MinusAssign:
		case EBangoTokenKind::StarAssign:
		case EBangoTokenKind::SlashAssign:
			return true;
		default:
			return false;
		}
	}

	static EBangoAssignOp ToAssignOp(EBangoTokenKind Kind)
	{
		switch (Kind)
		{
		case EBangoTokenKind::PlusAssign:  return EBangoAssignOp::Add;
		case EBangoTokenKind::MinusAssign: return EBangoAssignOp::Subtract;
		case EBangoTokenKind::StarAssign:  return EBangoAssignOp::Multiply;
		case EBangoTokenKind::SlashAssign: return EBangoAssignOp::Divide;
		default:                           return EBangoAssignOp::Assign;
		}
	}

	/** A fixed value allowed as an inputs default: a literal, a negated number, or an array of those. */
	static bool IsConstantExpr(const FBangoExpr& Expr)
	{
		if (Expr.Kind == EBangoExprKind::Literal)
		{
			return true;
		}
		if (const FBangoUnaryExpr* Unary = Expr.As<FBangoUnaryExpr>())
		{
			const FBangoLiteralExpr* Operand = Unary->Operand->As<FBangoLiteralExpr>();
			return Unary->Op == EBangoUnaryOp::Negate && Operand
				&& (Operand->LiteralKind == EBangoLiteralKind::Int || Operand->LiteralKind == EBangoLiteralKind::Double);
		}
		if (const FBangoArrayLiteralExpr* ArrayExpr = Expr.As<FBangoArrayLiteralExpr>())
		{
			for (const FBangoExprPtr& Element : ArrayExpr->Elements)
			{
				if (!IsConstantExpr(*Element))
				{
					return false;
				}
			}
			return true;
		}
		return false;
	}

	/** The first text literal in a fixed value (a literal or an array literal of them), or null. */
	static const FBangoExpr* FindTextLiteral(const FBangoExpr& Expr)
	{
		if (const FBangoLiteralExpr* Lit = Expr.As<FBangoLiteralExpr>())
		{
			return Lit->LiteralKind == EBangoLiteralKind::Text ? &Expr : nullptr;
		}
		if (const FBangoArrayLiteralExpr* ArrayLit = Expr.As<FBangoArrayLiteralExpr>())
		{
			for (const FBangoExprPtr& Element : ArrayLit->Elements)
			{
				if (const FBangoExpr* Found = Element.IsValid() ? FindTextLiteral(*Element) : nullptr)
				{
					return Found;
				}
			}
		}
		return nullptr;
	}

	/** A Name, or an Index chain whose root is a Name: x, _a[1], _g[i][j]. With bAllowPart, it may end in a vector part: _v.x, _path[2].y. */
	static bool IsPlace(const FBangoExpr& Expr, bool bAllowPart = true)
	{
		const FBangoExpr* Current = &Expr;
		if (const FBangoMemberExpr* Member = Current->As<FBangoMemberExpr>())
		{
			if (!bAllowPart)
			{
				return false;
			}
			Current = Member->Object.Get();
		}
		while (const FBangoIndexExpr* IndexExpr = Current->As<FBangoIndexExpr>())
		{
			Current = IndexExpr->Array.Get();
		}
		return Current->Kind == EBangoExprKind::Name;
	}

	class FParser
	{
	public:
		FParser(const FBangoLexResult& InLex, FBangoScript& InScript, FBangoCompileError& InError)
			: Tokens(InLex.Tokens), Lex(InLex), Script(InScript), Error(InError)
		{
		}

		bool Run()
		{
			bool bFirstItem = true;
			while (!Check(EBangoTokenKind::EndOfFile))
			{
				if (!TakeReroutes(Script.TopLevel))
				{
					return false;
				}
				if (Script.TopLevel.Num() > 0)
				{
					bFirstItem = false;
				}
				bParamsAllowed = bFirstItem;
				bFirstItem = false;
				if (Check(EBangoTokenKind::Directive))
				{
					if (!ParseDirective())
					{
						return false;
					}
					// Settings lines may come before the inputs line: the inputs line is still the first item.
					if (Script.TopLevel.Num() == 0 && Script.Functions.Num() == 0)
					{
						bFirstItem = true;
					}
					continue;
				}
				if (Check(EBangoTokenKind::DisabledBegin))
				{
					if (!ParseDisabled(Script.TopLevel))
					{
						return false;
					}
					continue;
				}
				if (Check(EBangoTokenKind::KwFunction))
				{
					TUniquePtr<FBangoFunction> Function = ParseFunction();
					if (!Function)
					{
						return false;
					}
					Script.Functions.Add(MoveTemp(Function));
				}
				else if (Check(EBangoTokenKind::SectionHeader))
				{
					if (!ParseSectionHeader())
					{
						return false;
					}
				}
				else
				{
					FBangoStmtPtr Stmt = ParseStatement();
					if (!Stmt || !AddStatement(Script.TopLevel, MoveTemp(Stmt)))
					{
						return false;
					}
				}
			}

			if (!TakeReroutes(Script.TopLevel))
			{
				return false;
			}

			// Every metadata comment must be on a statement line, or on a line of its own where a statement could go (a reroute).
			for (const int32 MetadataLine : Lex.MetadataLines)
			{
				if (!NodeLines.Contains(MetadataLine))
				{
					FBangoSourceLocation Loc;
					Loc.Line = MetadataLine;
					Loc.Column = 1;
					bool bLineHasCode = false;
					for (const FBangoToken& Token : Tokens)
					{
						if (Token.Loc.Line == MetadataLine && Token.Kind != EBangoTokenKind::EndOfFile)
						{
							bLineHasCode = true;
							break;
						}
					}
					return Fail(Loc, bLineHasCode
						? TEXT("This line has node metadata (//@) but no statement. Only statement lines (and reroute lines, with nothing but the //@) are graph nodes.")
						: TEXT("This line has only node metadata (//@), so it's a reroute node, but it isn't where a statement could go. A reroute can only be between statements, or at the start or end of a block."));
				}
			}
			return !bFailed;
		}

	private:
		/**
		 * Adds a reroute statement to Block for each line with only node metadata (`//@7(10, 4)`, or several: `//@7(10, 4) @8(12, 4)`) between the
		 * last token read and the next one. Called wherever a statement could start, and at the end of a block.
		 */
		bool TakeReroutes(FBangoBlock& Block)
		{
			const int32 AfterLine = Pos > 0 ? Tokens[Pos - 1].Loc.Line : 0;
			const int32 BeforeLine = Check(EBangoTokenKind::EndOfFile) ? MAX_int32 : Cur().Loc.Line;
			for (const int32 Line : Lex.MetadataLines)
			{
				if (Line <= AfterLine || Line >= BeforeLine || NodeLines.Contains(Line))
				{
					continue;
				}
				TUniquePtr<FBangoRerouteStmt> Reroute = MakeUnique<FBangoRerouteStmt>();
				Reroute->Loc.Line = Line;
				Reroute->Loc.Column = 1;
				if (!RegisterNode(*Reroute, Line))
				{
					return false;
				}
				Block.Add(MoveTemp(Reroute));

				// `//@7(4, 9) @8(8, 13)`: more reroutes on the same line, one after the other.
				if (const TArray<FBangoNodeInfo>* More = Lex.MoreMetadata.Find(Line))
				{
					for (const FBangoNodeInfo& Info : *More)
					{
						TUniquePtr<FBangoRerouteStmt> Next = MakeUnique<FBangoRerouteStmt>();
						Next->Loc.Line = Line;
						Next->Loc.Column = 1;
						Next->Node = Info;
						Next->Node.Line = Line;
						Block.Add(MoveTemp(Next));
					}
				}
			}
			return true;
		}

		/** The rest of a settings line (#inputs, ...) must be empty: no ';', no metadata, nothing after it. */
		bool FinishDirectiveLine(const FBangoToken& First, const TCHAR* What)
		{
			if (Check(EBangoTokenKind::Semicolon) && Cur().Loc.Line == First.Loc.Line)
			{
				return Fail(Cur().Loc, FString::Printf(TEXT("%s lines don't end with ';' (like in C++). Remove the ';'."), What));
			}
			if (!Check(EBangoTokenKind::EndOfFile) && Cur().Loc.Line == First.Loc.Line)
			{
				return Fail(Cur().Loc, FString::Printf(TEXT("Expected the end of the %s line, but found %s."), What, *Bango::DescribeToken(Cur())));
			}
			if (Lex.MetadataLines.Contains(First.Loc.Line))
			{
				return Fail(First.Loc, FString::Printf(TEXT("The %s line can't have node metadata (//@): it isn't a graph node. Remove the //@ comment."), What));
			}
			return true;
		}

		/**
		 * A settings line at the top of the script: `#inputs (...)`, `#TEXT_NAMESPACE "Name"` or `#USES_GRAPH_EDITOR`
		 * (a flag, with nothing after it). The settings may come in any order, before or after the inputs line, each once.
		 */
		bool ParseDirective()
		{
			const FBangoToken& First = Cur();
			const int32 FirstTok = Pos;
			const bool bFirstItem = bParamsAllowed;
			bParamsAllowed = false;

			if (First.Text.Equals(TEXT("#inputs"), ESearchCase::CaseSensitive))
			{
				if (!bFirstItem)
				{
					return Fail(First.Loc, TEXT("'#inputs' must come at the top of the script, before any other statement or function (only the other settings lines may come before it)."));
				}
				FBangoStmtPtr Stmt = ParseParams();
				if (!Stmt || !RequireOneLine(First.Loc.Line, Previous().Loc) || !FinishDirectiveLine(First, TEXT("#inputs")))
				{
					return false;
				}
				Stmt->Loc = First.Loc;
				if (!RegisterNode(*Stmt, First.Loc.Line))
				{
					return false;
				}
				// Inside #inputs ( ... )
				SetTextSpan(*Stmt, FirstTok + 2, Pos - 1);
				Stmt->Node.bHasMetadata = true;
				Stmt->Node.NodeID = 0;
				Stmt->Node.X = 0;
				Stmt->Node.Y = 0;
				Script.TopLevel.Add(MoveTemp(Stmt));
				return true;
			}

			const bool bNamespace = First.Text.Equals(TEXT("#TEXT_NAMESPACE"), ESearchCase::CaseSensitive);
			const TCHAR* What = bNamespace ? TEXT("#TEXT_NAMESPACE") : TEXT("#USES_GRAPH_EDITOR");
			const bool bOnlyParamsBefore = Script.Functions.Num() == 0
				&& (Script.TopLevel.Num() == 0 || (Script.TopLevel.Num() == 1 && Script.GetParams()));
			const FBangoSourceLocation& Earlier = bNamespace ? Script.LocNamespaceLoc : Script.UsesGraphEditorLoc;
			if (bNamespace ? Script.bHasLocNamespace : Script.bUsesGraphEditor)
			{
				return Fail(First.Loc, FString::Printf(TEXT("A script can only have one '%s' (the first is on line %d)."), What, Earlier.Line));
			}
			if (!bOnlyParamsBefore)
			{
				return Fail(First.Loc, FString::Printf(TEXT("'%s' must come at the top of the script, before any statement or function (only the other settings lines may come before it)."), What));
			}
			Advance();
			if (!bNamespace)
			{
				// A flag: there or not, with nothing after it.
				if (!FinishDirectiveLine(First, What))
				{
					return false;
				}
				Script.bUsesGraphEditor = true;
				Script.UsesGraphEditorLoc = First.Loc;
				return true;
			}
			const FBangoToken& Value = Cur();
			const FBangoSourceLocation& ValueLoc = Value.Loc.Line == First.Loc.Line ? Value.Loc : First.Loc;
			if (Value.Kind != EBangoTokenKind::StringLiteral || Value.Loc.Line != First.Loc.Line)
			{
				return Fail(ValueLoc, TEXT("Write the namespace as a string: #TEXT_NAMESPACE \"Bango.Intro\""));
			}
			if (Value.Text.IsEmpty())
			{
				return Fail(Value.Loc, TEXT("The namespace can't be empty."));
			}
			Advance();
			if (!FinishDirectiveLine(First, What))
			{
				return false;
			}
			Script.bHasLocNamespace = true;
			Script.LocNamespace = Value.Text;
			Script.LocNamespaceLoc = First.Loc;
			return true;
		}

		/** Which text macro a name is: TEXT, TEXT_NS or TEXT_INV (spec section 3, Localized text), or none. */
		enum class ETextMacro : uint8 { None, Text, TextNs, TextInv };
		static ETextMacro GetTextMacro(const FString& Name)
		{
			return Name.Equals(TEXT("TEXT"), ESearchCase::CaseSensitive) ? ETextMacro::Text
				: Name.Equals(TEXT("TEXT_NS"), ESearchCase::CaseSensitive) ? ETextMacro::TextNs
				: Name.Equals(TEXT("TEXT_INV"), ESearchCase::CaseSensitive) ? ETextMacro::TextInv
				: ETextMacro::None;
		}

		/** A text literal like `TEXT("Key", "Source")`, at its name. How many strings it has says whether it has notes. */
		FBangoExprPtr ParseTextLiteral(ETextMacro Macro)
		{
			const FBangoToken& Name = Cur();
			Advance(); // the name
			Advance(); // (
			const bool bInvariant = Macro == ETextMacro::TextInv;
			const bool bHasNamespace = Macro == ETextMacro::TextNs;
			const int32 MinArgs = bInvariant ? 1 : bHasNamespace ? 3 : 2;
			const int32 MaxArgs = bInvariant ? 1 : MinArgs + 1; // the last is notes for translators
			const TCHAR* Usage = bInvariant ? TEXT("TEXT_INV(\"Text\")")
				: bHasNamespace ? TEXT("TEXT_NS(\"Namespace\", \"Key\", \"Text\"), or with notes for translators, TEXT_NS(\"Namespace\", \"Key\", \"Text\", \"Notes\")")
				: TEXT("TEXT(\"Key\", \"Text\"), or with notes for translators, TEXT(\"Key\", \"Text\", \"Notes\")");
			auto CountError = [&Name, MinArgs, MaxArgs, Usage]()
			{
				return MinArgs == MaxArgs
					? FString::Printf(TEXT("%s takes %d string%s: %s"), *Name.Text, MinArgs, MinArgs == 1 ? TEXT("") : TEXT("s"), Usage)
					: FString::Printf(TEXT("%s takes %d or %d strings: %s"), *Name.Text, MinArgs, MaxArgs, Usage);
			};
			TArray<FString> Strings;
			TUniquePtr<FBangoLiteralExpr> Lit = MakeUnique<FBangoLiteralExpr>();
			Lit->Loc = Name.Loc;
			Lit->LiteralKind = EBangoLiteralKind::Text;
			for (int32 i = 0; i < MaxArgs; ++i)
			{
				if (i >= MinArgs && Check(EBangoTokenKind::RParen))
				{
					break; // without the optional notes
				}
				if (i > 0 && !Check(EBangoTokenKind::Comma))
				{
					Fail(Cur().Loc, CountError());
					return nullptr;
				}
				if (i > 0)
				{
					Advance();
				}
				const FBangoToken& Arg = Cur();
				if (Arg.Kind != EBangoTokenKind::StringLiteral)
				{
					Fail(Arg.Loc, FString::Printf(TEXT("%s's values must be written as strings, like %s. To make text from a string worked out while the script runs, use ToText(...)."), *Name.Text, Usage));
					return nullptr;
				}
				Strings.Add(Arg.Text);
				Lit->TextArgLocs.Add(Arg.Loc);
				Advance();
			}
			if (!Check(EBangoTokenKind::RParen))
			{
				Fail(Cur().Loc, CountError());
				return nullptr;
			}
			Advance();
			const bool bHasNotes = Strings.Num() > MinArgs;

			if (bInvariant)
			{
				// Never translated: no namespace, key or notes.
				Lit->bTextInvariant = true;
				Lit->StringValue = Strings[0];
				return MoveTemp(Lit);
			}
			int32 Next = 0;
			Lit->bTextHasNamespace = bHasNamespace;
			if (bHasNamespace)
			{
				Lit->TextNamespace = Strings[Next++];
			}
			Lit->TextKey = Strings[Next++];
			Lit->StringValue = Strings[Next++];
			if (bHasNotes)
			{
				Lit->TextNotes = Strings[Next++];
			}
			if (bHasNamespace && Lit->TextNamespace.IsEmpty())
			{
				Fail(Lit->TextArgLocs[0], TEXT("The namespace can't be empty."));
				return nullptr;
			}
			if (Lit->TextKey.IsEmpty())
			{
				Fail(Lit->TextArgLocs[bHasNamespace ? 1 : 0], TEXT("The key can't be empty: every text needs a key that's unique in its namespace."));
				return nullptr;
			}
			if (DisabledDepth == 0)
			{
				Script.TextLiterals.Add(Lit.Get()); // for localization gathering (the tree owns it; it doesn't move); not disabled code's
			}
			return MoveTemp(Lit);
		}

		/** A copy of the lexer's tokens: an entry line changes some of its own (ParseEntry). */
		TArray<FBangoToken> Tokens;
		const FBangoLexResult& Lex;
		/** Each entry ID used so far in the file, and its line. */
		TMap<int32, int32> EntryIdLines;
		FBangoScript& Script;
		FBangoCompileError& Error;

		int32 Pos = 0;
		int32 Depth = 0;
		/** How many disabled regions are open where the parser is. */
		int32 DisabledDepth = 0;
		bool bFailed = false;
		/** True only while parsing the first top-level statement, where `inputs` may appear. */
		bool bParamsAllowed = false;
		/**
		 * A Then jump (`statement -> label;`) just read, for the loop that adds the statement to its block to add after
		 * it (AddStatement): ParseStatement returns one statement, and a block's `-> label` is read at its '}'.
		 */
		TUniquePtr<FBangoGotoStmt> PendingThenJump;
		TSet<int32> NodeLines;

		// ---- Token helpers ----

		const FBangoToken& Cur() const { return Tokens[Pos]; }
		const FBangoToken& Ahead(int32 Offset) const { return Tokens[FMath::Min(Pos + Offset, Tokens.Num() - 1)]; }
		const FBangoToken& Previous() const { return Tokens[FMath::Max(Pos - 1, 0)]; }
		bool Check(EBangoTokenKind Kind) const { return Cur().Kind == Kind; }

		const FBangoToken& Advance()
		{
			const FBangoToken& Token = Tokens[Pos];
			if (Token.Kind != EBangoTokenKind::EndOfFile)
			{
				++Pos;
			}
			return Token;
		}

		bool Match(EBangoTokenKind Kind)
		{
			if (Check(Kind))
			{
				Advance();
				return true;
			}
			return false;
		}

		bool Fail(const FBangoSourceLocation& Loc, const FString& Message)
		{
			if (!bFailed)
			{
				bFailed = true;
				Error.Line = Loc.Line;
				Error.Column = Loc.Column;
				Error.Message = DisabledDepth > 0 ? Message + Bango::GetDisabledCodeNote() : Message;
			}
			return false;
		}

		/** Fail without the disabled-code note, for errors about the disabled region itself. */
		bool FailPlain(const FBangoSourceLocation& Loc, const FString& Message)
		{
			DisabledDepth = 0;
			return Fail(Loc, Message);
		}

		/**
		 * A disabled region, from its slash-star to its star-slash: each statement written directly in it is
		 * disabled. Regions can be nested (unlike C++ comments), and can hold reroutes and comments.
		 */
		bool ParseDisabled(FBangoBlock& Block)
		{
			const FBangoSourceLocation OpenLoc = Advance().Loc;
			if (!EnterNesting())
			{
				return false;
			}
			++DisabledDepth;
			while (true)
			{
				if (!TakeReroutes(Block))
				{
					return false;
				}
				const FBangoToken& Next = Cur();
				switch (Next.Kind)
				{
				case EBangoTokenKind::DisabledEnd:
					Advance();
					--DisabledDepth;
					LeaveNesting();
					return true;
				case EBangoTokenKind::DisabledBegin:
					if (!ParseDisabled(Block))
					{
						return false;
					}
					continue;
				case EBangoTokenKind::EndOfFile:
					return FailPlain(OpenLoc, FString::Printf(TEXT("The '/*' on line %d is never closed with '*/'. '/*' and '*/' go around disabled nodes; write notes as // comments."), OpenLoc.Line));
				case EBangoTokenKind::RBrace:
					return FailPlain(Next.Loc, FString::Printf(TEXT("This '}' closes a block that was opened before the '/*' on line %d. A disabled part must end with '*/' in the same block it starts in."), OpenLoc.Line));
				case EBangoTokenKind::KwFunction:
					return FailPlain(Next.Loc, TEXT("A function can't be disabled with '/*' and '*/': only statements can. Disable the nodes inside it instead."));
				case EBangoTokenKind::Directive:
					return FailPlain(Next.Loc, FString::Printf(TEXT("A '%s' line can't be disabled with '/*' and '*/': only statements can."), *Next.Text));
				default:
					break;
				}
				// A local's declaration is a node, so it can be disabled, and so is a global's in the code (`global bool b = true;`).
				// Script variables and the globals at the top of the file aren't nodes.
				if (Next.Kind == EBangoTokenKind::KwScriptVar)
				{
					return FailPlain(Next.Loc, TEXT("A scriptVar declaration can't be disabled with '/*' and '*/': it isn't a graph node. Only statements can be disabled."));
				}
				FBangoStmtPtr Stmt = ParseStatement();
				if (!Stmt)
				{
					return false;
				}
				if (const FBangoVarDeclStmt* Decl = Stmt->As<FBangoVarDeclStmt>(); Decl && Decl->bGlobal && !Decl->IsGlobalAssignment())
				{
					return FailPlain(Next.Loc, TEXT("A global declaration at the top of the file can't be disabled with '/*' and '*/': it isn't a graph node. Only statements can be disabled."));
				}
				Stmt->bDisabled = true;
				if (!AddStatement(Block, MoveTemp(Stmt)))
				{
					return false;
				}
			}
		}

		bool Expect(EBangoTokenKind Kind, const FString& Context)
		{
			if (Match(Kind))
			{
				return true;
			}
			return Fail(Cur().Loc, FString::Printf(TEXT("Expected %s %s, but found %s."),
				*Bango::DescribeTokenKind(Kind), *Context, *Bango::DescribeToken(Cur())));
		}

		bool EnterNesting()
		{
			if (++Depth > MaxNestingDepth)
			{
				return Fail(Cur().Loc, TEXT("This is nested too deeply."));
			}
			return true;
		}

		void LeaveNesting() { --Depth; }

		// ---- Node rules ----

		bool RequireOneLine(int32 StartLine, const FBangoSourceLocation& EndLoc)
		{
			if (EndLoc.Line != StartLine)
			{
				return Fail(EndLoc, FString::Printf(TEXT("This statement starts on line %d and continues onto line %d. Each statement must be on one line, because each line is one graph node."),
					StartLine, EndLoc.Line));
			}
			return true;
		}

		bool RegisterNode(FBangoStmt& Stmt, int32 Line)
		{
			// Several statements can share a line (`Sleep(4); WriteScreen(...);`, handy in an inline script), but not one with
			// node metadata: that line is one graph node. (The graph editor writes each statement on a line of its own.)
			if (NodeLines.Contains(Line) && Lex.Metadata.Contains(Line))
			{
				return Fail(Stmt.Loc, TEXT("A line with node metadata (//@) is one graph node, so it can only hold one statement. Put the others on lines of their own."));
			}
			NodeLines.Add(Line);

			if (Stmt.Kind != EBangoStmtKind::Reroute && Lex.MoreMetadata.Contains(Line))
			{
				return Fail(Stmt.Loc, TEXT("A statement line is one graph node, so it can only have one //@ entry. Only a reroute line (with nothing but the //@) can hold several: //@7(4, 9) @8(8, 13)."));
			}

			if (const FBangoNodeInfo* Info = Lex.Metadata.Find(Line))
			{
				Stmt.Node = *Info;
			}
			Stmt.Node.Line = Line;
			return true;
		}

		/** Records the node's editable text as the tokens [BeginTok, EndTok). */
		void SetTextSpan(FBangoStmt& Stmt, int32 BeginTok, int32 EndTok)
		{
			if (EndTok > BeginTok)
			{
				Stmt.Node.TextBegin = Tokens[BeginTok].Loc.Column;
				Stmt.Node.TextEnd = Tokens[EndTok - 1].EndColumn;
			}
			else
			{
				Stmt.Node.TextBegin = Stmt.Node.TextEnd = Tokens[BeginTok].Loc.Column;
			}
		}

		/**
		 * After the '}' of a block that ends a statement: an optional ';' (`}` and `};` both end it; the graph editor
		 * writes `}`). Without one, the next statement must start on a new line, as any statement does.
		 */
		/**
		 * Before a simple statement on Line is parsed: its `<once:UID>` tag (or a bare `<once>`, to say what's missing),
		 * just before its `-> label` or ';', has its '<' and '>' made flag brackets, so the expression stops before it.
		 */
		void MarkOnceTag(int32 Line)
		{
			int32 End = INDEX_NONE; // the tag ends just before here
			const int32 Semicolon = FindLineSemicolon(Pos);
			if (Tokens.IsValidIndex(Semicolon) && Tokens[Semicolon].Kind == EBangoTokenKind::Semicolon)
			{
				End = Semicolon;
				if (End - 2 > Pos && Tokens[End - 2].Kind == EBangoTokenKind::Arrow)
				{
					End -= 2;
				}
			}
			else
			{
				// A command with a block, `Speech(1) <once:UID>` then '{': the tag ends the line (or comes just before
				// a '{' on it).
				int32 ParenDepth = 0;
				for (int32 At = Pos; Tokens.IsValidIndex(At) && Tokens[At].Kind != EBangoTokenKind::EndOfFile; ++At)
				{
					const EBangoTokenKind Kind = Tokens[At].Kind;
					if ((Tokens[At].Loc.Line != Line || Kind == EBangoTokenKind::LBrace) && ParenDepth == 0)
					{
						End = Kind == EBangoTokenKind::LBrace ? At : INDEX_NONE;
						break;
					}
					ParenDepth += Kind == EBangoTokenKind::LParen ? 1 : Kind == EBangoTokenKind::RParen ? -1 : 0;
				}
				if (End == INDEX_NONE)
				{
					return;
				}
			}
			if (End - 1 <= Pos || Tokens[End - 1].Kind != EBangoTokenKind::Greater)
			{
				return;
			}
			int32 At = End - 2;
			if (At > Pos && Tokens[At].Kind == EBangoTokenKind::IntLiteral)
			{
				--At;
				if (At > Pos && Tokens[At].Kind == EBangoTokenKind::Minus)
				{
					--At;
				}
				if (At <= Pos || Tokens[At].Kind != EBangoTokenKind::Colon)
				{
					return;
				}
				--At;
			}
			if (At - 1 >= Pos && Tokens[At].Kind == EBangoTokenKind::Identifier && Tokens[At].Text == TEXT("once")
				&& Tokens[At - 1].Kind == EBangoTokenKind::Less && Tokens[At - 1].Loc.Line == Line)
			{
				Tokens[At - 1].Kind = EBangoTokenKind::EntryFlagOpen;
				Tokens[End - 1].Kind = EBangoTokenKind::EntryFlagClose;
			}
		}

		/** `<once:UID>` after a statement (MarkOnceTag found it): on a call only, with its UID. */
		bool ParseOnceTag(FBangoStmt& Stmt)
		{
			const FBangoSourceLocation OpenLoc = Cur().Loc;
			Advance(); // '<'
			Advance(); // once
			FBangoCallStmt* CallStmt = Stmt.As<FBangoCallStmt>();
			if (!CallStmt)
			{
				return Fail(OpenLoc, TEXT("<once:...> goes on a call, like 'Talk(\"Hi.\") <once:482913>;'. For anything else, put it in an if (Once(482913))."));
			}
			if (!Match(EBangoTokenKind::Colon))
			{
				return Fail(OpenLoc, TEXT("<once> on a statement needs a UID, unique across the project: <once:482913>. In the graph, its node's once badge gives one; in the text editor, right-click > Insert New Once UID."));
			}
			const bool bNegative = Match(EBangoTokenKind::Minus);
			CallStmt->OnceLoc = Cur().Loc;
			CallStmt->OnceUid = bNegative ? -Cur().IntValue : Cur().IntValue;
			CallStmt->bOnce = true;
			Advance(); // the number (MarkOnceTag checked it)
			Advance(); // '>'
			return true;
		}

		/**
		 * `-> label` after a statement (before its ';', or after a block's '}'): a Then jump, kept in PendingThenJump
		 * for AddStatement. It means `goto label;` after the statement.
		 */
		bool ParseThenJump()
		{
			const FBangoSourceLocation ArrowLoc = Cur().Loc;
			Advance();
			if (PendingThenJump.IsValid())
			{
				return Fail(ArrowLoc, TEXT("A statement can only have one '-> label'."));
			}
			FString Name;
			FBangoSourceLocation NameLoc = Cur().Loc;
			const int32 NameTok = Pos;
			if (!ExpectName(Name, NameLoc, TEXT("after '->' (the label to go to after the statement)")))
			{
				return false;
			}
			PendingThenJump = MakeUnique<FBangoGotoStmt>();
			// Its text is the label's name, as a goto's is (for a graph that keeps it as a Go To node).
			PendingThenJump->Node.Line = ArrowLoc.Line;
			SetTextSpan(*PendingThenJump, NameTok, Pos);
			PendingThenJump->Loc = ArrowLoc;
			PendingThenJump->Name = Name;
			PendingThenJump->NameLoc = NameLoc;
			PendingThenJump->bThenJump = true;
			return true;
		}

		/**
		 * Adds a statement just read to its block, with its Then jump (`-> label`) after it as a goto, if it has one.
		 * A statement that already jumps, a label, and a declaration that isn't a node can't have one.
		 */
		bool AddStatement(FBangoBlock& Block, FBangoStmtPtr Stmt)
		{
			TUniquePtr<FBangoGotoStmt> Jump = MoveTemp(PendingThenJump);
			if (Jump.IsValid())
			{
				switch (Stmt->Kind)
				{
				case EBangoStmtKind::Goto:
				case EBangoStmtKind::Return:
				case EBangoStmtKind::Done:
				case EBangoStmtKind::Break:
				case EBangoStmtKind::Continue:
					return Fail(Jump->Loc, TEXT("This statement already jumps, so it can't also have '-> label': nothing after it runs."));
				case EBangoStmtKind::Label:
					return Fail(Jump->Loc, TEXT("A label can't have '-> label'. Write 'goto' on a line of its own if that's what's meant."));
				default:
					break;
				}
				if (const FBangoVarDeclStmt* Decl = Stmt->As<FBangoVarDeclStmt>(); Decl && (Decl->bScriptVar || (Decl->bGlobal && !Decl->IsGlobalAssignment())))
				{
					return Fail(Jump->Loc, TEXT("A scriptVar or global declaration at the top of the file isn't a node, so it can't have '-> label'."));
				}
				Jump->bDisabled = Stmt->bDisabled;
			}
			Block.Add(MoveTemp(Stmt));
			if (Jump.IsValid())
			{
				Block.Add(MoveTemp(Jump));
			}
			return true;
		}

		bool ExpectBlockTerminator()
		{
			const FBangoToken& Close = Previous();
			if (Check(EBangoTokenKind::Arrow) && Cur().Loc.Line == Close.Loc.Line)
			{
				// `} -> label;`: the block's statement's Then jump.
				return ParseThenJump() && Expect(EBangoTokenKind::Semicolon, TEXT("after '-> label'"));
			}
			if (Match(EBangoTokenKind::Semicolon))
			{
				return true;
			}
			const FBangoToken& Next = Cur();
			// (On a line without node metadata, statements may share the line: `if (_a) { WriteScreen(...); } Sleep(1);`.)
			if (Next.Loc.Line == Close.Loc.Line && Next.Kind != EBangoTokenKind::EndOfFile && Next.Kind != EBangoTokenKind::RBrace
				&& Next.Kind != EBangoTokenKind::DisabledEnd && Lex.Metadata.Contains(Close.Loc.Line))
			{
				return Fail(Next.Loc, FString::Printf(TEXT("Expected a new line after '}', but found %s. Start the next statement on a line of its own."),
					*Bango::DescribeToken(Next)));
			}
			return true;
		}

		// ---- Types and names ----

		bool ParseType(FBangoType& OutType)
		{
			const FBangoToken& TypeToken = Cur();
			EBangoBaseType Base = EBangoBaseType::Int;
			switch (TypeToken.Kind)
			{
			case EBangoTokenKind::KwBool:   Base = EBangoBaseType::Bool; break;
			case EBangoTokenKind::KwInt:    Base = EBangoBaseType::Int; break;
			case EBangoTokenKind::KwDouble: Base = EBangoBaseType::Double; break;
			case EBangoTokenKind::KwString: Base = EBangoBaseType::String; break;
			case EBangoTokenKind::KwEntity: Base = EBangoBaseType::Entity; break;
			case EBangoTokenKind::KwText:   Base = EBangoBaseType::Text; break;
			case EBangoTokenKind::KwVector2: Base = EBangoBaseType::Vector2; break;
			case EBangoTokenKind::KwVector3: Base = EBangoBaseType::Vector3; break;
			default:
				return Fail(TypeToken.Loc, FString::Printf(TEXT("Expected a type (bool, int, float, string, entity, text, vector2 or vector3), but found %s."),
					*Bango::DescribeToken(TypeToken)));
			}
			Advance();

			int32 ArrayDepth = 0;
			while (Check(EBangoTokenKind::LBracket) && Ahead(1).Kind == EBangoTokenKind::RBracket)
			{
				Advance();
				Advance();
				if (++ArrayDepth > FBangoType::MaxArrayDepth)
				{
					return Fail(TypeToken.Loc, FString::Printf(TEXT("Arrays can be nested at most %d levels deep."), (int32)FBangoType::MaxArrayDepth));
				}
			}
			if (Check(EBangoTokenKind::LBracket))
			{
				return Fail(Cur().Loc, TEXT("Array types are written with empty brackets, like int[] or int[][]."));
			}

			OutType = FBangoType(Base, (uint8)ArrayDepth);
			return true;
		}

		bool ExpectName(FString& OutName, FBangoSourceLocation& OutLoc, const TCHAR* Context)
		{
			if (!Check(EBangoTokenKind::Identifier))
			{
				if (Cur().Kind != EBangoTokenKind::EndOfFile && Cur().Kind >= EBangoTokenKind::KwIf && Cur().Kind <= EBangoTokenKind::KwIsNil)
				{
					return Fail(Cur().Loc, FString::Printf(TEXT("Expected a name %s, but found the keyword %s, which can't be used as a name."),
						Context, *Bango::DescribeToken(Cur())));
				}
				return Fail(Cur().Loc, FString::Printf(TEXT("Expected a name %s, but found %s."), Context, *Bango::DescribeToken(Cur())));
			}
			if (Bango::IsReservedWord(Cur().Text))
			{
				// Words like TEXT, TEXT_INV and isNil that aren't keyword tokens, but still mean something.
				return Fail(Cur().Loc, FString::Printf(TEXT("Expected a name %s, but found '%s', which is a word Bango uses and can't be a name."), Context, *Cur().Text));
			}
			OutLoc = Cur().Loc;
			OutName = Advance().Text;
			return true;
		}

		bool ExpectLocalName(FString& OutName, FBangoSourceLocation& OutLoc, const TCHAR* Context, const TCHAR* /*What*/)
		{
			// Any name will do: a leading '_' is allowed but not needed.
			return ExpectName(OutName, OutLoc, Context);
		}

		// ---- Functions ----

		TUniquePtr<FBangoFunction> ParseFunction()
		{
			const FBangoToken& FunctionToken = Advance();
			TUniquePtr<FBangoFunction> Function = MakeUnique<FBangoFunction>();
			Function->Loc = FunctionToken.Loc;

			if (Lex.Metadata.Contains(FunctionToken.Loc.Line))
			{
				Fail(FunctionToken.Loc, TEXT("A function definition is not a graph node, so its line can't have node metadata (//@)."));
				return nullptr;
			}

			if (Match(EBangoTokenKind::KwVoid))
			{
				Function->bReturnsVoid = true;
			}
			else if (IsTypeKeyword(Cur().Kind))
			{
				Function->bReturnsVoid = false;
				if (!ParseType(Function->ReturnType))
				{
					return nullptr;
				}
			}
			else
			{
				Fail(Cur().Loc, FString::Printf(TEXT("Expected a return type (void, bool, int, float, string, entity or text) after 'function', but found %s."),
					*Bango::DescribeToken(Cur())));
				return nullptr;
			}

			FBangoSourceLocation NameLoc;
			if (!ExpectName(Function->Name, NameLoc, TEXT("for the function")))
			{
				return nullptr;
			}
			if (!Expect(EBangoTokenKind::LParen, TEXT("after the function name")))
			{
				return nullptr;
			}

			if (!Check(EBangoTokenKind::RParen))
			{
				do
				{
					FBangoParam Param;
					if (!ParseType(Param.Type)
						|| !ExpectLocalName(Param.Name, Param.Loc, TEXT("for the parameter"), TEXT("a parameter")))
					{
						return nullptr;
					}
					Function->Params.Add(MoveTemp(Param));
				}
				while (Match(EBangoTokenKind::Comma));
			}

			if (!Expect(EBangoTokenKind::RParen, TEXT("after the parameters"))
				|| !ParseBlock(Function->Body))
			{
				return nullptr;
			}
			Function->EndLine = Previous().Loc.Line;
			if (!ExpectBlockTerminator())
			{
				return nullptr;
			}
			if (PendingThenJump.IsValid())
			{
				Fail(PendingThenJump->Loc, TEXT("A function can't have '-> label' after it: it isn't a statement."));
				return nullptr;
			}
			return Function;
		}

		// ---- Statements ----

		bool ParseBlock(FBangoBlock& OutBlock)
		{
			if (!Check(EBangoTokenKind::LBrace))
			{
				return Fail(Cur().Loc, FString::Printf(TEXT("Expected '{', but found %s."), *Bango::DescribeToken(Cur())));
			}
			const FBangoSourceLocation OpenLoc = Advance().Loc;
			bParamsAllowed = false;

			if (!EnterNesting())
			{
				return false;
			}
			while (!Check(EBangoTokenKind::RBrace) && !Check(EBangoTokenKind::EndOfFile))
			{
				if (!TakeReroutes(OutBlock))
				{
					return false;
				}
				if (Check(EBangoTokenKind::KwFunction))
				{
					return Fail(Cur().Loc, TEXT("Functions can only be defined at the top level of a script, not inside a block."));
				}
				if (Check(EBangoTokenKind::DisabledBegin))
				{
					if (!ParseDisabled(OutBlock))
					{
						return false;
					}
					continue;
				}
				if (Check(EBangoTokenKind::RBrace))
				{
					break; // reroutes and a disabled part can end the block
				}
				FBangoStmtPtr Stmt = ParseStatement();
				if (!Stmt || !AddStatement(OutBlock, MoveTemp(Stmt)))
				{
					return false;
				}
			}
			if (Check(EBangoTokenKind::RBrace) && !TakeReroutes(OutBlock))
			{
				return false;
			}
			LeaveNesting();

			if (!Check(EBangoTokenKind::RBrace))
			{
				return Fail(Cur().Loc, FString::Printf(TEXT("The block opened with '{' on line %d is never closed."), OpenLoc.Line));
			}
			Advance();
			return true;
		}

		FBangoStmtPtr ParseStatement()
		{
			const int32 StartTok = Pos;
			const FBangoToken& First = Cur();
			const bool bAllowParams = bParamsAllowed;
			bParamsAllowed = false;
			switch (First.Kind)
			{
			case EBangoTokenKind::KwIf:      return ParseIf(true);
			case EBangoTokenKind::KwWhile:   return ParseWhile();
			case EBangoTokenKind::KwFor:     return ParseFor();
			case EBangoTokenKind::KwForEach: return ParseForEach();
			case EBangoTokenKind::KwSequence: return ParseSequence();
			case EBangoTokenKind::KwSwitch:  return ParseSwitch();
			case EBangoTokenKind::KwSpawn:   return ParseSpawn();
			case EBangoTokenKind::KwWaitUntil: return ParseWaitUntil();
			case EBangoTokenKind::KwCase:
				Fail(First.Loc, FString::Printf(TEXT("'%s' can only be used directly inside the braces of a switch."), *First.Text));
				return nullptr;
			case EBangoTokenKind::KwDefault:
				Fail(First.Loc, TEXT("'default' can only be used directly inside the braces of a switch."));
				return nullptr;

			case EBangoTokenKind::KwElse:
				Fail(First.Loc, TEXT("'else' must come straight after the '}' of an if block, with no ';' in between."));
				return nullptr;
			case EBangoTokenKind::KwNext:
				Fail(First.Loc, TEXT("'next' only goes between a sequence's blocks, straight after the '}' of one: sequence { ... } next { ... }"));
				return nullptr;
			case EBangoTokenKind::SectionHeader:
				Fail(First.Loc, TEXT("A section's header (=== name ===) goes at the script's top level, outside any block or function: sections are part of the script's main graph."));
				return nullptr;
			case EBangoTokenKind::Arrow:
				Fail(First.Loc, TEXT("'->' goes after a statement, before its ';' (or after its block's '}'): 'WriteLog(\"Hi.\") -> _next;' goes to the label _next after it. On its own it means nothing."));
				return nullptr;
			case EBangoTokenKind::LBrace:
				Fail(First.Loc, TEXT("A '{' block must belong to an if, else, while, for, forEach, sequence, spawn, switch case or function. (To group statements, put them in a sequence: sequence { ... })"));
				return nullptr;
			case EBangoTokenKind::RBrace:
				Fail(First.Loc, TEXT("Unexpected '}' with no matching '{'."));
				return nullptr;
			case EBangoTokenKind::Semicolon:
				Fail(First.Loc, TEXT("Unexpected ';'."));
				return nullptr;
			case EBangoTokenKind::DisabledEnd:
				Fail(First.Loc, TEXT("This '*/' has no '/*' before it in this block. '/*' and '*/' go around disabled nodes, and both must be in the same block."));
				return nullptr;
			default:
				if (IsSpawnAssignment())
				{
					return ParseSpawn();
				}
				break;
			}

			// Single-line statements ending in ';'
			FBangoStmtPtr Stmt;
			switch (First.Kind)
			{
			case EBangoTokenKind::KwGlobal:   Stmt = ParseVarDecl(true); break;
			case EBangoTokenKind::KwPersistent: Stmt = ParsePersistentDecl(); break;
			case EBangoTokenKind::KwScriptVar: Stmt = ParseVarDecl(false, true); break;
			case EBangoTokenKind::KwBreak:    Advance(); Stmt = MakeUnique<FBangoBreakStmt>(); break;
			case EBangoTokenKind::KwContinue: Advance(); Stmt = MakeUnique<FBangoContinueStmt>(); break;
			case EBangoTokenKind::KwDone:     Advance(); Stmt = MakeUnique<FBangoDoneStmt>(); break;
			case EBangoTokenKind::KwReturn:   Stmt = ParseReturn(); break;
			case EBangoTokenKind::KwLabel:    Stmt = ParseLabelOrGoto(true); break;
			case EBangoTokenKind::KwGoto:     Stmt = ParseLabelOrGoto(false); break;
			case EBangoTokenKind::KwVisit:    Stmt = ParseVisit(); break;
			case EBangoTokenKind::Directive:
				Fail(First.Loc, FString::Printf(TEXT("'%s' lines must come at the top of the script, outside any block or function."), *First.Text));
				return nullptr;
			default:
				if (IsTypeKeyword(First.Kind))
				{
					Stmt = ParseVarDecl(false);
				}
				else
				{
					MarkOnceTag(First.Loc.Line);
					Stmt = ParseSimpleStatement(TEXT("statement"));
				}
				break;
			}
			if (!Stmt)
			{
				return nullptr;
			}
			Stmt->Loc = First.Loc;

			// `Call(...) <once:UID>`: only the first time (spec section 8, once). The node's text ends before it.
			int32 OnceTok = INDEX_NONE;
			if (Check(EBangoTokenKind::EntryFlagOpen))
			{
				OnceTok = Pos;
				if (!ParseOnceTag(*Stmt))
				{
					return nullptr;
				}
			}

			if (Stmt->Kind == EBangoStmtKind::Call && Check(EBangoTokenKind::LBrace))
			{
				// `@john Speech(0, 1) { ... }`: a command with a block. Its line is the call, up to its ')' (and its
				// `<once:UID>`, if it has one: then the whole command, block and all, runs only the first time).
				TUniquePtr<FBangoBlockCallStmt> BlockCall = MakeUnique<FBangoBlockCallStmt>();
				BlockCall->Loc = First.Loc;
				FBangoCallStmt& HeadCall = *Stmt->As<FBangoCallStmt>();
				BlockCall->Call = MoveTemp(HeadCall.Call);
				BlockCall->bOnce = HeadCall.bOnce;
				BlockCall->OnceUid = HeadCall.OnceUid;
				BlockCall->OnceLoc = HeadCall.OnceLoc;
				if (!RequireOneLine(First.Loc.Line, Previous().Loc) || !RegisterNode(*BlockCall, First.Loc.Line))
				{
					return nullptr;
				}
				SetTextSpan(*BlockCall, StartTok, OnceTok != INDEX_NONE ? OnceTok : Pos); // the call, up to its ')': the '{' is next
				// A block that starts with a slot number (perhaps disabled) is an entry list; any other is an ordinary block.
				const bool bParsed = StartsEntries() ? ParseEntries(*BlockCall) : ParseBlock(BlockCall->Body);
				if (!bParsed || !ExpectBlockTerminator())
				{
					return nullptr;
				}
				return MoveTemp(BlockCall);
			}

			// `statement -> label;`: a Then jump (AddStatement adds it after the statement).
			int32 ArrowTok = INDEX_NONE;
			if (Check(EBangoTokenKind::Arrow))
			{
				ArrowTok = Pos;
				if (!ParseThenJump())
				{
					return nullptr;
				}
			}
			if (!Expect(EBangoTokenKind::Semicolon, TEXT("at the end of the statement"))
				|| !RequireOneLine(First.Loc.Line, Previous().Loc)
				|| !RegisterNode(*Stmt, First.Loc.Line))
			{
				return nullptr;
			}

			// The node's text ends before its '<once:...>' and '-> label'.
			const int32 SemicolonTok = OnceTok != INDEX_NONE ? OnceTok : ArrowTok != INDEX_NONE ? ArrowTok : Pos - 1;
			switch (Stmt->Kind)
			{
			case EBangoStmtKind::Break:
			case EBangoStmtKind::Continue:
			case EBangoStmtKind::Done:
				SetTextSpan(*Stmt, SemicolonTok, SemicolonTok);
				break;
			case EBangoStmtKind::Return:
			case EBangoStmtKind::Label:
			case EBangoStmtKind::Goto:
			case EBangoStmtKind::Visit:
				SetTextSpan(*Stmt, StartTok + 1, SemicolonTok);
				break;
			default:
				SetTextSpan(*Stmt, StartTok, SemicolonTok);
				break;
			}
			return Stmt;
		}

		/** `global T name [= e | ?= e]` or `T _name [= e]`, without the ';'. */
		/**
		 * `persistent global int gold;` (a global that outlives the world), `persistent int _count ?= 0;` (a local
		 * kept between runs of the script) or `persistent scriptVar int _count ?= 0;`.
		 */
		FBangoStmtPtr ParsePersistentDecl()
		{
			const FBangoSourceLocation Loc = Cur().Loc;
			Advance();
			FBangoStmtPtr Stmt;
			if (Check(EBangoTokenKind::KwGlobal))
			{
				Stmt = ParseVarDecl(true, false, true);
			}
			else if (Check(EBangoTokenKind::KwScriptVar))
			{
				Stmt = ParseVarDecl(false, true, true);
			}
			else if (IsTypeKeyword(Cur().Kind))
			{
				Stmt = ParseVarDecl(false, false, true);
			}
			else
			{
				Fail(Loc, FString::Printf(TEXT("'persistent' goes before a declaration: 'persistent global int gold;' for a global that lasts the whole game, or 'persistent int _count ?= 0;' for a variable this script keeps between runs. Found %s after it."), *Bango::DescribeToken(Cur())));
				return nullptr;
			}
			if (Stmt)
			{
				Stmt->Loc = Loc;
			}
			return Stmt;
		}

		FBangoStmtPtr ParseVarDecl(bool bGlobal, bool bScriptVar = false, bool bPersistent = false)
		{
			TUniquePtr<FBangoVarDeclStmt> Decl = MakeUnique<FBangoVarDeclStmt>();
			Decl->Loc = Cur().Loc;
			Decl->bGlobal = bGlobal;
			Decl->bScriptVar = bScriptVar;

			if (bGlobal || bScriptVar)
			{
				Advance();
				if (!IsTypeKeyword(Cur().Kind))
				{
					Fail(Cur().Loc, bGlobal
						? FString::Printf(TEXT("Expected a type after 'global' (for example 'global int gold;'), but found %s."), *Bango::DescribeToken(Cur()))
						: FString::Printf(TEXT("Expected a type after 'scriptVar' (for example 'scriptVar int _tries = 3;'), but found %s."), *Bango::DescribeToken(Cur())));
					return nullptr;
				}
			}
			if (!ParseType(Decl->Type))
			{
				return nullptr;
			}

			FBangoSourceLocation NameLoc;
			if (!ExpectName(Decl->Name, NameLoc, TEXT("after the type")))
			{
				return nullptr;
			}

			Decl->bPersistent = bPersistent;
			if (Check(EBangoTokenKind::QuestionAssign) && !bGlobal && !bPersistent)
			{
				Fail(Cur().Loc, FString::Printf(TEXT("'?=' gives a global or a persistent variable its default, like 'global int gold ?= 0;'. To give %s '%s' its value, write '='."),
					bScriptVar ? TEXT("script variable") : TEXT("local"), *Decl->Name));
				return nullptr;
			}
			const bool bDefault = Match(EBangoTokenKind::QuestionAssign);
			if (bDefault || Match(EBangoTokenKind::Assign))
			{
				Decl->bDefault = bDefault;
				Decl->Init = ParseExpression();
				if (!Decl->Init)
				{
					return nullptr;
				}
			}
			return MoveTemp(Decl);
		}

		/** Assignment, ++/--, or a call; without the ';'. Context is used in errors ("statement", "for step"...). */
		FBangoStmtPtr ParseSimpleStatement(const TCHAR* Context)
		{
			const FBangoSourceLocation StartLoc = Cur().Loc;

			// Prefix ++x / --x
			if (Check(EBangoTokenKind::PlusPlus) || Check(EBangoTokenKind::MinusMinus))
			{
				const bool bIncrement = Advance().Kind == EBangoTokenKind::PlusPlus;
				FBangoExprPtr Target = ParsePostfix();
				if (!Target)
				{
					return nullptr;
				}
				if (Target->Kind == EBangoExprKind::Empty)
				{
					Target->Loc = StartLoc; // `++;`: the variable goes in front, like `_x++;`
				}
				return MakeIncDec(bIncrement, MoveTemp(Target), StartLoc);
			}

			// `= 5`, `+= 2`: an assignment whose variable is left empty (a new node not filled in yet).
			FBangoExprPtr Expr = IsAssignOp(Cur().Kind) ? MakeEmpty(StartLoc) : ParseExpression();
			if (!Expr)
			{
				return nullptr;
			}

			if (Check(EBangoTokenKind::QuestionAssign))
			{
				Fail(Cur().Loc, TEXT("'?=' only gives a global its default, in its declaration at the top of the file, like 'global int gold ?= 0;'. To set something, write '='."));
				return nullptr;
			}
			if (IsAssignOp(Cur().Kind))
			{
				const EBangoAssignOp Op = ToAssignOp(Advance().Kind);
				if (Expr->Kind != EBangoExprKind::Empty && !IsPlace(*Expr))
				{
					Fail(Expr->Loc, TEXT("You can only assign to a variable, a global, an array element or a vector part (like _pos.x)."));
					return nullptr;
				}
				TUniquePtr<FBangoAssignStmt> Assign = MakeUnique<FBangoAssignStmt>();
				Assign->Loc = StartLoc;
				Assign->Op = Op;
				Assign->Target = MoveTemp(Expr);
				Assign->Value = ParseExpression();
				if (!Assign->Value)
				{
					return nullptr;
				}
				if (IsAssignOp(Cur().Kind))
				{
					Fail(Cur().Loc, TEXT("Assignments can't be chained. Use one assignment per line."));
					return nullptr;
				}
				if (Check(EBangoTokenKind::PlusPlus) || Check(EBangoTokenKind::MinusMinus))
				{
					Fail(Cur().Loc, TEXT("'++' and '--' are statements, not expressions. Put them on their own line."));
					return nullptr;
				}
				return MoveTemp(Assign);
			}

			if (Check(EBangoTokenKind::PlusPlus) || Check(EBangoTokenKind::MinusMinus))
			{
				const bool bIncrement = Advance().Kind == EBangoTokenKind::PlusPlus;
				return MakeIncDec(bIncrement, MoveTemp(Expr), StartLoc);
			}

			if (Expr->Kind == EBangoExprKind::Call)
			{
				TUniquePtr<FBangoCallStmt> CallStmt = MakeUnique<FBangoCallStmt>();
				CallStmt->Loc = StartLoc;
				CallStmt->Call = MoveTemp(Expr);
				return MoveTemp(CallStmt);
			}

			const FBangoLiteralExpr* EntityLiteral = Expr->As<FBangoLiteralExpr>();
			if ((Expr->Kind == EBangoExprKind::Name || (EntityLiteral && EntityLiteral->LiteralKind == EBangoLiteralKind::Entity)) && Check(EBangoTokenKind::Identifier))
			{
				Fail(Cur().Loc, FString::Printf(TEXT("Unexpected name '%s'. A command call needs parentheses, like '%s %s();'."),
					*Cur().Text, *Bango::DumpExpr(*Expr), *Cur().Text));
				return nullptr;
			}
			if (Check(EBangoTokenKind::Semicolon) || Check(EBangoTokenKind::EndOfFile))
			{
				Fail(StartLoc, FString::Printf(TEXT("This %s computes a value but doesn't do anything with it. Only declarations, assignments and calls can be statements."), Context));
				return nullptr;
			}
			Fail(Cur().Loc, FString::Printf(TEXT("Unexpected %s in this %s."), *Bango::DescribeToken(Cur()), Context));
			return nullptr;
		}

		static FBangoExprPtr MakeEmpty(const FBangoSourceLocation& Loc)
		{
			TUniquePtr<FBangoEmptyExpr> Empty = MakeUnique<FBangoEmptyExpr>();
			Empty->Loc = Loc;
			return MoveTemp(Empty);
		}

		FBangoStmtPtr MakeIncDec(bool bIncrement, FBangoExprPtr Target, const FBangoSourceLocation& Loc)
		{
			if (Target->Kind != EBangoExprKind::Empty && !IsPlace(*Target))
			{
				Fail(Target->Loc, FString::Printf(TEXT("'%s' only works on a variable, a global or an array element."),
					bIncrement ? TEXT("++") : TEXT("--")));
				return nullptr;
			}
			TUniquePtr<FBangoIncDecStmt> Stmt = MakeUnique<FBangoIncDecStmt>();
			Stmt->Loc = Loc;
			Stmt->bIncrement = bIncrement;
			Stmt->Target = MoveTemp(Target);
			return MoveTemp(Stmt);
		}

		/** `inputs (type _name [= literal], ...)`, without the ';'. */
		FBangoStmtPtr ParseParams()
		{
			Advance();
			TUniquePtr<FBangoParamsStmt> Stmt = MakeUnique<FBangoParamsStmt>();
			if (!Expect(EBangoTokenKind::LParen, TEXT("after '#inputs'")))
			{
				return nullptr;
			}

			bool bSawDefault = false;
			if (!Check(EBangoTokenKind::RParen))
			{
				do
				{
					FBangoScriptParamDecl Param;
					if (!ParseType(Param.Type)
						|| !ExpectLocalName(Param.Name, Param.Loc, TEXT("for the parameter"), TEXT("a script parameter")))
					{
						return nullptr;
					}
					if (Match(EBangoTokenKind::Assign))
					{
						Param.Default = ParseExpression();
						if (!Param.Default)
						{
							return nullptr;
						}
						if (!IsConstantExpr(*Param.Default))
						{
							Fail(Param.Default->Loc, FString::Printf(TEXT("The default for '%s' must be a fixed value: a number, a string, true, false, nil, a Bango ID like @john, or an array of those."), *Param.Name));
							return nullptr;
						}
						if (const FBangoExpr* TextLit = FindTextLiteral(*Param.Default))
						{
							Fail(TextLit->Loc, FString::Printf(TEXT("A text default can't be translated: its text isn't gathered for translators. Give '%s' the default nil, and set it in the script: if (isNil(%s)) { %s = TEXT(...); }"),
								*Param.Name, *Param.Name, *Param.Name));
							return nullptr;
						}
						bSawDefault = true;
					}
					else if (bSawDefault)
					{
						Fail(Param.Loc, FString::Printf(TEXT("'%s' has no default, but comes after a parameter with a default. Required parameters must come first; give '%s' a default (it can be '= nil') or move it earlier."),
							*Param.Name, *Param.Name));
						return nullptr;
					}
					Stmt->Params.Add(MoveTemp(Param));
				}
				while (Match(EBangoTokenKind::Comma));
			}
			if (!Expect(EBangoTokenKind::RParen, TEXT("after the parameters")))
			{
				return nullptr;
			}
			return MoveTemp(Stmt);
		}

		FBangoStmtPtr ParseReturn()
		{
			Advance();
			TUniquePtr<FBangoReturnStmt> Stmt = MakeUnique<FBangoReturnStmt>();
			if (!Check(EBangoTokenKind::Semicolon))
			{
				Stmt->Value = ParseExpression();
				if (!Stmt->Value)
				{
					return nullptr;
				}
			}
			return MoveTemp(Stmt);
		}

		/** True at a word that's only one of the language's after a waitUntil's condition (`heldFor`, `timeout`): elsewhere it's an ordinary name. */
		bool CheckWaitWord(const TCHAR* Word) const
		{
			return Check(EBangoTokenKind::Identifier) && Cur().Text.Equals(Word, ESearchCase::CaseSensitive);
		}

		/**
		 * `waitUntil (condition);`, with after the condition, both optional and in this order: `heldFor (seconds)`, and
		 * `timeout (seconds) { ... }` or `timeout (seconds, ignoreHold) { ... }` in place of the `;`.
		 */
		FBangoStmtPtr ParseWaitUntil()
		{
			const int32 KeywordTok = Pos;
			const FBangoSourceLocation KeywordLoc = Advance().Loc;
			TUniquePtr<FBangoWaitUntilStmt> Stmt = MakeUnique<FBangoWaitUntilStmt>();
			Stmt->Loc = KeywordLoc;
			Stmt->Condition = ParseParenCondition(KeywordLoc.Line, TEXT("after 'waitUntil'"));
			if (!Stmt->Condition)
			{
				return nullptr;
			}

			if (CheckWaitWord(TEXT("heldFor")))
			{
				Advance();
				if (!Expect(EBangoTokenKind::LParen, TEXT("after 'heldFor'")))
				{
					return nullptr;
				}
				Stmt->bHasHold = true;
				Stmt->Hold = ParseExpression();
				if (!Stmt->Hold || !Expect(EBangoTokenKind::RParen, TEXT("after heldFor's seconds")))
				{
					return nullptr;
				}
				if (CheckWaitWord(TEXT("heldFor")))
				{
					Fail(Cur().Loc, TEXT("A waitUntil has one heldFor."));
					return nullptr;
				}
			}

			if (CheckWaitWord(TEXT("timeout")))
			{
				Advance();
				if (!Expect(EBangoTokenKind::LParen, TEXT("after 'timeout'")))
				{
					return nullptr;
				}
				Stmt->bHasTimeout = true;
				Stmt->Timeout = ParseExpression();
				if (!Stmt->Timeout)
				{
					return nullptr;
				}
				if (Match(EBangoTokenKind::Comma))
				{
					// Its second value, IgnoreHold: whether the time being up cuts a hold short.
					const FBangoSourceLocation IgnoreLoc = Cur().Loc;
					Stmt->IgnoreHold = ParseExpression();
					if (!Stmt->IgnoreHold)
					{
						return nullptr;
					}
					if (!Stmt->bHasHold)
					{
						Fail(IgnoreLoc, TEXT("A timeout's second value (IgnoreHold) says whether the timeout cuts short a heldFor that's under way, and this waitUntil has no heldFor. Remove it, or add one: waitUntil (...) heldFor (2) timeout (5, true) { ... }"));
						return nullptr;
					}
					if (Check(EBangoTokenKind::Comma))
					{
						Fail(Cur().Loc, TEXT("A timeout takes two values at most: its seconds, and IgnoreHold (true or false)."));
						return nullptr;
					}
				}
				if (!Expect(EBangoTokenKind::RParen, Stmt->IgnoreHold ? TEXT("after the timeout's values") : TEXT("after the timeout's seconds"))
					|| !RequireOneLine(KeywordLoc.Line, Previous().Loc) || !RegisterNode(*Stmt, KeywordLoc.Line))
				{
					return nullptr;
				}
				SetTextSpan(*Stmt, KeywordTok + 2, Pos - 1); // `condition) timeout (seconds`: all but the outer brackets
				if (CheckWaitWord(TEXT("heldFor")))
				{
					Fail(Cur().Loc, TEXT("heldFor comes before the timeout: waitUntil (...) heldFor (2) timeout (5) { ... }"));
					return nullptr;
				}
				if (!Check(EBangoTokenKind::LBrace))
				{
					Fail(Cur().Loc, FString::Printf(TEXT("Expected '{' after 'timeout (...)', but found %s. A timeout is followed by the block to run when the time is up: waitUntil (...) timeout (5) { ... }"),
						*Bango::DescribeToken(Cur())));
					return nullptr;
				}
				if (!ParseBlock(Stmt->TimeoutBlock) || !ExpectBlockTerminator())
				{
					return nullptr;
				}
				return MoveTemp(Stmt);
			}

			if (Check(EBangoTokenKind::LBrace))
			{
				Fail(Cur().Loc, TEXT("A waitUntil ends with ';': waitUntil (...);  It has a block only with a timeout, run when the time is up: waitUntil (...) timeout (5) { ... }"));
				return nullptr;
			}
			if (!Expect(EBangoTokenKind::Semicolon, TEXT("at the end of the statement"))
				|| !RequireOneLine(KeywordLoc.Line, Previous().Loc)
				|| !RegisterNode(*Stmt, KeywordLoc.Line))
			{
				return nullptr;
			}
			SetTextSpan(*Stmt, KeywordTok + 2, Pos - 2); // the condition, without its brackets
			return MoveTemp(Stmt);
		}

		FBangoStmtPtr ParseLabelOrGoto(bool bLabel)
		{
			Advance();
			FString Name;
			FBangoSourceLocation NameLoc;
			// `label ;` and `goto ;`: the name is left empty (a new node not filled in yet). It doesn't compile.
			NameLoc = Cur().Loc;
			if (!Check(EBangoTokenKind::Semicolon) && !ExpectName(Name, NameLoc, bLabel ? TEXT("after 'label'") : TEXT("after 'goto'")))
			{
				return nullptr;
			}
			if (bLabel)
			{
				TUniquePtr<FBangoLabelStmt> Stmt = MakeUnique<FBangoLabelStmt>();
				Stmt->Name = Name;
				Stmt->NameLoc = NameLoc;
				return MoveTemp(Stmt);
			}
			TUniquePtr<FBangoGotoStmt> Stmt = MakeUnique<FBangoGotoStmt>();
			Stmt->Name = Name;
			Stmt->NameLoc = NameLoc;
			return MoveTemp(Stmt);
		}

		/** `visit name;` (or `visit ;`, a new node not filled in yet, which doesn't compile). */
		FBangoStmtPtr ParseVisit()
		{
			Advance();
			TUniquePtr<FBangoVisitStmt> Stmt = MakeUnique<FBangoVisitStmt>();
			Stmt->NameLoc = Cur().Loc;
			if (!Check(EBangoTokenKind::Semicolon) && !ExpectName(Stmt->Name, Stmt->NameLoc, TEXT("after 'visit' (the section to visit)")))
			{
				return nullptr;
			}
			return MoveTemp(Stmt);
		}

		/** A section's header, `=== name ===` (or `=====`), at the top level: a statement of its own (FBangoSectionStmt). */
		bool ParseSectionHeader()
		{
			const FBangoToken& Header = Advance();
			TUniquePtr<FBangoSectionStmt> Stmt = MakeUnique<FBangoSectionStmt>();
			Stmt->Loc = Header.Loc;
			Stmt->Name = Header.Text;
			Stmt->NameLoc = Header.Loc;
			if (Header.IntValue > 0)
			{
				Stmt->NameLoc.Column = (int32)Header.IntValue;
			}
			if (Bango::IsReservedWord(Stmt->Name))
			{
				return Fail(Stmt->NameLoc, FString::Printf(TEXT("'%s' is a keyword, so it can't be a section's name."), *Stmt->Name));
			}
			if (!Stmt->Name.IsEmpty() && !RegisterNode(*Stmt, Header.Loc.Line))
			{
				return false;
			}
			Script.TopLevel.Add(MoveTemp(Stmt));
			return true;
		}

		/** `(cond)` after if/while. The header must be on one line. */
		FBangoExprPtr ParseParenCondition(int32 HeaderLine, const FString& Keyword)
		{
			if (!Expect(EBangoTokenKind::LParen, Keyword))
			{
				return nullptr;
			}
			FBangoExprPtr Condition = ParseExpression();
			if (!Condition || !Expect(EBangoTokenKind::RParen, TEXT("after the condition")) || !RequireOneLine(HeaderLine, Previous().Loc))
			{
				return nullptr;
			}
			return Condition;
		}

		/** if (...) {...} [else if (...) {...}]* [else {...}] ; — only the outermost if consumes the ';'. */
		FBangoStmtPtr ParseIf(bool bOutermost)
		{
			const int32 KeywordTok = Pos;
			const FBangoToken& IfToken = Advance();
			TUniquePtr<FBangoIfStmt> Stmt = MakeUnique<FBangoIfStmt>();
			Stmt->Loc = IfToken.Loc;

			Stmt->Condition = ParseParenCondition(IfToken.Loc.Line, TEXT("after 'if'"));
			if (!Stmt->Condition || !RegisterNode(*Stmt, IfToken.Loc.Line))
			{
				return nullptr;
			}
			SetTextSpan(*Stmt, KeywordTok + 2, Pos - 1);
			if (!ParseBlock(Stmt->Then))
			{
				return nullptr;
			}

			if (Match(EBangoTokenKind::KwElse))
			{
				Stmt->bHasElse = true;
				if (Check(EBangoTokenKind::KwIf))
				{
					if (!EnterNesting())
					{
						return nullptr;
					}
					FBangoStmtPtr ElseIf = ParseIf(false);
					LeaveNesting();
					if (!ElseIf)
					{
						return nullptr;
					}
					Stmt->Else.Add(MoveTemp(ElseIf));
				}
				else if (!ParseBlock(Stmt->Else))
				{
					return nullptr;
				}
			}

			if (bOutermost && !ExpectBlockTerminator())
			{
				return nullptr;
			}
			return MoveTemp(Stmt);
		}

		/** `sequence` then one or more blocks, with `next` between each block and the one after it. */
		FBangoStmtPtr ParseSequence()
		{
			const FBangoToken& Keyword = Advance();
			TUniquePtr<FBangoSequenceStmt> Stmt = MakeUnique<FBangoSequenceStmt>();
			Stmt->Loc = Keyword.Loc;
			if (!RegisterNode(*Stmt, Keyword.Loc.Line))
			{
				return nullptr;
			}
			Stmt->Node.TextBegin = Stmt->Node.TextEnd = Keyword.EndColumn; // no text: its blocks are its outputs
			if (!Check(EBangoTokenKind::LBrace))
			{
				Fail(Cur().Loc, FString::Printf(TEXT("Expected '{' after 'sequence', but found %s. A sequence is one or more blocks, with 'next' between them: sequence { ... } next { ... }"), *Bango::DescribeToken(Cur())));
				return nullptr;
			}
			for (;;)
			{
				if (!ParseBlock(Stmt->Blocks.AddDefaulted_GetRef()))
				{
					return nullptr;
				}
				if (Check(EBangoTokenKind::LBrace))
				{
					Fail(Cur().Loc, TEXT("Put 'next' between a sequence's blocks: sequence { ... } next { ... }"));
					return nullptr;
				}
				if (!Check(EBangoTokenKind::KwNext))
				{
					break;
				}
				const FBangoToken& NextKeyword = Advance();
				if (!Check(EBangoTokenKind::LBrace))
				{
					Fail(Check(EBangoTokenKind::EndOfFile) ? NextKeyword.Loc : Cur().Loc, FString::Printf(TEXT("Expected '{' after 'next', but found %s. 'next' starts a sequence's next block: sequence { ... } next { ... }"), *Bango::DescribeToken(Cur())));
					return nullptr;
				}
			}
			if (!ExpectBlockTerminator())
			{
				return nullptr;
			}
			return MoveTemp(Stmt);
		}

		/**
		 * The lines between `switch (...) {` and its `}` are not nodes: metadata (//@) there would be lost, so it's
		 * an error. Checks the lines after the previous token, up to and including the current one's.
		 */
		bool CheckNoMetadataInSwitch()
		{
			const int32 AfterLine = Pos > 0 ? Tokens[Pos - 1].Loc.Line : 0;
			const int32 UpToLine = Check(EBangoTokenKind::EndOfFile) ? MAX_int32 : Cur().Loc.Line;
			for (const int32 Line : Lex.MetadataLines)
			{
				if (Line > AfterLine && Line <= UpToLine && !NodeLines.Contains(Line))
				{
					FBangoSourceLocation Loc;
					Loc.Line = Line;
					Loc.Column = 1;
					return Fail(Loc, TEXT("Node metadata (//@) can't go on a switch's case lines or between its cases: they aren't graph nodes. Put it on the 'switch' line or on statements inside the case blocks."));
				}
			}
			return true;
		}

		/** At a block command's '{': whether its block starts with a slot number (after any '/*'), so it's an entry list. */
		bool StartsEntries() const
		{
			int32 At = Pos + 1;
			while (Tokens.IsValidIndex(At) && Tokens[At].Kind == EBangoTokenKind::DisabledBegin)
			{
				++At;
			}
			return Tokens.IsValidIndex(At) && Tokens[At].Kind == EBangoTokenKind::IntLiteral;
		}

		/**
		 * The lines of an entry list that aren't nodes (between entries, and its closing brace's): no metadata there.
		 * An entry's line is its command's node, and may have it.
		 */
		bool CheckNoMetadataInEntries()
		{
			const int32 AfterLine = Pos > 0 ? Tokens[Pos - 1].Loc.Line : 0;
			const bool bEntryNext = !Check(EBangoTokenKind::RBrace) && !Check(EBangoTokenKind::EndOfFile);
			const int32 UpToLine = Check(EBangoTokenKind::EndOfFile) ? MAX_int32 : Cur().Loc.Line - (bEntryNext ? 1 : 0);
			for (const int32 Line : Lex.MetadataLines)
			{
				if (Line > AfterLine && Line <= UpToLine && !NodeLines.Contains(Line))
				{
					FBangoSourceLocation Loc;
					Loc.Line = Line;
					Loc.Column = 1;
					return Fail(Loc, TEXT("Node metadata (//@) can't go between entries or on the line that closes them: they aren't graph nodes. Put it on the command's line, or on an entry's."));
				}
			}
			return true;
		}

		/**
		 * A block command's entry list: `{`, then entry lines (ParseEntry), in increasing slot order, then `}`.
		 * Nothing else goes directly in it. A disabled part holds whole entries.
		 */
		bool ParseEntries(FBangoBlockCallStmt& BlockCall)
		{
			const FBangoCallExpr* Call = BlockCall.Call ? BlockCall.Call->As<FBangoCallExpr>() : nullptr;
			const FString Name = Call ? Call->Name : FString(TEXT("command"));
			BlockCall.bEntries = true;
			const FBangoSourceLocation OpenLoc = Advance().Loc;
			bParamsAllowed = false;
			if (!EnterNesting())
			{
				return false;
			}
			TArray<FBangoSourceLocation> DisabledOpens;
			while (true)
			{
				if (!CheckNoMetadataInEntries())
				{
					return false;
				}
				const FBangoToken& Tok = Cur();
				if (Tok.Kind == EBangoTokenKind::RBrace)
				{
					if (DisabledOpens.Num() > 0)
					{
						return FailPlain(Tok.Loc, FString::Printf(TEXT("This '}' closes a block that was opened before the '/*' on line %d. A disabled part must end with '*/' in the same block it starts in."), DisabledOpens.Last().Line));
					}
					break;
				}
				if (Tok.Kind == EBangoTokenKind::EndOfFile)
				{
					return Fail(Tok.Loc, DisabledOpens.Num() > 0
						? FString::Printf(TEXT("The '/*' on line %d is never closed with '*/'. '/*' and '*/' go around disabled nodes; write notes as // comments."), DisabledOpens.Last().Line)
						: FString::Printf(TEXT("The block of '%s' opened with '{' on line %d is never closed."), *Name, OpenLoc.Line));
				}
				if (Tok.Kind == EBangoTokenKind::DisabledBegin)
				{
					DisabledOpens.Add(Advance().Loc);
					++DisabledDepth;
					continue;
				}
				if (Tok.Kind == EBangoTokenKind::DisabledEnd)
				{
					if (DisabledOpens.Num() == 0)
					{
						return FailPlain(Tok.Loc, TEXT("This '*/' has no '/*' before it in this block. '/*' and '*/' go around disabled nodes, and both must be in the same block."));
					}
					Advance();
					DisabledOpens.Pop();
					--DisabledDepth;
					continue;
				}
				if (Tok.Kind != EBangoTokenKind::IntLiteral)
				{
					return Fail(Tok.Loc, FString::Printf(TEXT("The block of '%s' holds entries only, one per line: a slot number, the entry's ID, and one command, like '01 ID:000056 guybrush Say(\"Hi.\");'. Found %s."), *Name, *Bango::DescribeToken(Tok)));
				}
				FBangoEntry& Entry = BlockCall.Entries.AddDefaulted_GetRef();
				if (!ParseEntry(Entry, Name))
				{
					return false;
				}
				if (BlockCall.Entries.Num() > 1)
				{
					const FBangoEntry& Before = BlockCall.Entries[BlockCall.Entries.Num() - 2];
					if (Entry.Slot < Before.Slot)
					{
						return Fail(Entry.Loc, FString::Printf(TEXT("Slot %d comes after slot %d. Write a block's entries in increasing slot order, with entries that share a slot together."), Entry.Slot, Before.Slot));
					}
					if (Before.bFallback && !Entry.bFallback)
					{
						return Fail(Entry.Loc, TEXT("A fallback entry goes in the block's last slot, with only other fallbacks: this entry comes after one. Move the fallbacks to the end."));
					}
					if (Entry.bFallback && !Before.bFallback && Before.Slot == Entry.Slot)
					{
						return Fail(Entry.Loc, FString::Printf(TEXT("A fallback entry goes in a slot of its own, the block's last, with only other fallbacks, but slot %d also has an ordinary entry (line %d). Give the fallbacks a higher slot number."), Entry.Slot, Before.Loc.Line));
					}
				}
			}
			Advance(); // '}'
			LeaveNesting();
			return true;
		}

		/** Where the ';' that ends the line starting at token From is, or -1 if there's none on that line. */
		int32 FindLineSemicolon(int32 From) const
		{
			const int32 Line = Tokens[From].Loc.Line;
			int32 Found = -1;
			for (int32 At = From; Tokens.IsValidIndex(At) && Tokens[At].Loc.Line == Line && Tokens[At].Kind != EBangoTokenKind::EndOfFile; ++At)
			{
				if (Tokens[At].Kind == EBangoTokenKind::Semicolon)
				{
					Found = At;
				}
			}
			return Found;
		}

		/**
		 * One entry line: `<slot> ID:<number> [target] Command(args) [-> label] [if (condition)] [<flag>] ...;`.
		 * `ID` elsewhere on the line is its number, and the number is the command's first argument. Without `ID:`
		 * (`<slot> [target] Command(args) ...;`), the entry's ID is its line's text key: whether its command takes it so
		 * is the compiler's to check (FBangoCommandSignature::EntryIdTextParam).
		 */
		bool ParseEntry(FBangoEntry& Entry, const FString& BlockName)
		{
			const FBangoToken& SlotTok = Advance();
			const int32 Line = SlotTok.Loc.Line;
			Entry.Loc = SlotTok.Loc;
			Entry.Slot = static_cast<int32>(SlotTok.IntValue);
			Entry.bDisabled = DisabledDepth > 0;

			// ID:number, unless the ID is the line's text key.
			Entry.bHasId = Check(EBangoTokenKind::Identifier) && Cur().Text == TEXT("ID") && Ahead(1).Kind == EBangoTokenKind::Colon;
			if (Entry.bHasId)
			{
				if (!ParseEntryId(Entry, Line))
				{
					return false;
				}
			}
			else
			{
				Entry.IdLoc = Cur().Loc;
			}
			return ParseEntryAfterId(Entry, Line, BlockName);
		}

		/** `ID:<number>`, at the cursor: the entry's ID, unique in the file. */
		bool ParseEntryId(FBangoEntry& Entry, int32 Line)
		{
			Advance();
			Advance();
			const bool bNegative = Match(EBangoTokenKind::Minus);
			if (!Check(EBangoTokenKind::IntLiteral))
			{
				return Fail(Cur().Loc, FString::Printf(TEXT("Expected the entry's ID (a whole number) after 'ID:', but found %s."), *Bango::DescribeToken(Cur())));
			}
			const FBangoToken& IdTok = Advance();
			Entry.Id = static_cast<int32>(bNegative ? -IdTok.IntValue : IdTok.IntValue);
			Entry.IdLoc = IdTok.Loc;
			if (const int32* SeenLine = EntryIdLines.Find(Entry.Id))
			{
				return Fail(IdTok.Loc, FString::Printf(TEXT("The ID %d is already the ID of the entry on line %d. Every entry needs an ID of its own."), Entry.Id, *SeenLine));
			}
			EntryIdLines.Add(Entry.Id, Line);
			return true;
		}

		/** An entry line after its slot number and any `ID:`: its command, then the rest (ParseEntryRest). */
		bool ParseEntryAfterId(FBangoEntry& Entry, int32 Line, const FString& BlockName)
		{
			// The rest of the line: `ID` is the number, and a flag's '<' and '>' aren't less-than and greater-than.
			const int32 Semicolon = FindLineSemicolon(Pos);
			for (int32 At = Pos; Tokens.IsValidIndex(At) && Tokens[At].Loc.Line == Line && Tokens[At].Kind != EBangoTokenKind::EndOfFile; ++At)
			{
				FBangoToken& Each = Tokens[At];
				if (Entry.bHasId && Each.Kind == EBangoTokenKind::Identifier && Each.Text == TEXT("ID"))
				{
					Each.Kind = EBangoTokenKind::IntLiteral;
					Each.IntValue = Entry.Id;
					Each.Text = FString::FromInt(Entry.Id);
				}
			}
			for (int32 At = Semicolon; At > Pos; )
			{
				if (Tokens[At - 1].Kind == EBangoTokenKind::Greater && At - 2 > Pos && Tokens[At - 2].Kind == EBangoTokenKind::Identifier
					&& At - 3 >= Pos && Tokens[At - 3].Kind == EBangoTokenKind::Less)
				{
					Tokens[At - 3].Kind = EBangoTokenKind::EntryFlagOpen;
					Tokens[At - 1].Kind = EBangoTokenKind::EntryFlagClose;
					At -= 3;
				}
				else if (Tokens[At - 1].Kind == EBangoTokenKind::Greater && At - 2 >= Pos && Tokens[At - 2].Kind == EBangoTokenKind::Less)
				{
					return Fail(Tokens[At - 2].Loc, TEXT("An empty '<>' isn't a flag. Write each flag in its own '<' '>', like <once>."));
				}
				else
				{
					break;
				}
			}

			// The command. (None yet, as a new entry in the graph editor has: it doesn't compile.)
			const int32 CommandTok = Pos;
			if (Check(EBangoTokenKind::RBrace) || Check(EBangoTokenKind::EndOfFile))
			{
				return Fail(Cur().Loc, TEXT("An entry line ends with ';': '01 ID:000056 guybrush Say(\"Hi.\");'."));
			}
			const bool bNoCommand = Check(EBangoTokenKind::Semicolon) || Check(EBangoTokenKind::Arrow) || Check(EBangoTokenKind::KwIf) || Check(EBangoTokenKind::EntryFlagOpen);
			FBangoStmtPtr Stmt = bNoCommand ? nullptr : ParseSimpleStatement(TEXT("entry"));
			if (bNoCommand)
			{
				return ParseEntryRest(Entry, Line, nullptr, CommandTok, CommandTok);
			}
			if (!Stmt)
			{
				return false;
			}
			FBangoCallStmt* CallStmt = Stmt->As<FBangoCallStmt>();
			FBangoCallExpr* CallExpr = CallStmt && CallStmt->Call ? CallStmt->Call->As<FBangoCallExpr>() : nullptr;
			if (!CallExpr || CallExpr->bReflect)
			{
				return Fail(Tokens[CommandTok].Loc, FString::Printf(TEXT("An entry of '%s' is one command call and nothing else, like 'guybrush Say(\"Hi.\")'. Use '-> label' to go on to more."), *BlockName));
			}
			if (Check(EBangoTokenKind::LBrace))
			{
				return Fail(Cur().Loc, TEXT("An entry is one command and nothing else: it can't have a block. Use '-> label' to go on to more."));
			}
			Stmt->Loc = Tokens[CommandTok].Loc;
			const int32 CommandEndTok = Pos;
			Entry.CommandBegin = Tokens[CommandTok].Loc.Column;
			Entry.CommandEnd = Tokens[CommandEndTok - 1].EndColumn;
			CallExpr->bEntryCommand = true;
			if (Entry.bHasId)
			{
				// Its ID goes first.
				TUniquePtr<FBangoLiteralExpr> IdArg = MakeUnique<FBangoLiteralExpr>();
				IdArg->Loc = Entry.IdLoc;
				IdArg->LiteralKind = EBangoLiteralKind::Int;
				IdArg->IntValue = Entry.Id;
				CallExpr->Args.Insert(MoveTemp(IdArg), 0);
				CallExpr->bEntryId = true;
			}
			else
			{
				// Its ID is its line's text key: found later, from its command's signature.
				FBangoScript::FEntryCommandRef& Ref = Script.KeyedEntryCommands.AddDefaulted_GetRef();
				Ref.Call = CallExpr;
				Ref.Line = Line;
				Ref.bDisabled = Entry.bDisabled;
			}
			return ParseEntryRest(Entry, Line, MoveTemp(Stmt), CommandTok, CommandEndTok);
		}

		/** The rest of an entry line, after its command (Stmt, null if it has none yet): `-> label`, `if (condition)`, flags, ';'. */
		bool ParseEntryRest(FBangoEntry& Entry, int32 Line, FBangoStmtPtr Stmt, int32 CommandTok, int32 CommandEndTok)
		{

			// -> label
			if (Match(EBangoTokenKind::Arrow))
			{
				if (!Check(EBangoTokenKind::Identifier))
				{
					return Fail(Cur().Loc, FString::Printf(TEXT("Expected a label's name after '->', but found %s. '->' goes to a label: '-> say_hello'."), *Bango::DescribeToken(Cur())));
				}
				Entry.GotoLoc = Cur().Loc;
				Entry.GotoLabel = Advance().Text;
			}

			// if (condition)
			if (Match(EBangoTokenKind::KwIf))
			{
				if (!Check(EBangoTokenKind::LParen))
				{
					return Fail(Cur().Loc, FString::Printf(TEXT("Expected '(' after the entry's 'if', but found %s. An entry's condition is written 'if (condition)'."), *Bango::DescribeToken(Cur())));
				}
				Advance();
				const int32 FirstTok = Pos;
				Entry.Condition = ParseExpression();
				if (!Entry.Condition)
				{
					return false;
				}
				Entry.ConditionBegin = Tokens[FirstTok].Loc.Column;
				Entry.ConditionEnd = Previous().EndColumn;
				if (!Expect(EBangoTokenKind::RParen, TEXT("after the entry's condition")))
				{
					return false;
				}
			}

			// <flag> ...
			while (Match(EBangoTokenKind::EntryFlagOpen))
			{
				const FBangoToken& FlagTok = Advance();
				Advance(); // its '>'
				// <once> and <fallback> are every entry's; any other is one its block command declares (the compiler checks).
				bool* Flag = FlagTok.Text == TEXT("once") ? &Entry.bOnce : FlagTok.Text == TEXT("fallback") ? &Entry.bFallback : nullptr;
				if (Flag ? *Flag : Entry.Flags.Contains(FlagTok.Text))
				{
					return Fail(FlagTok.Loc, FString::Printf(TEXT("The flag '%s' is on this entry twice."), *FlagTok.Text));
				}
				if (Flag)
				{
					*Flag = true;
				}
				else
				{
					Entry.Flags.Add(FlagTok.Text);
					Entry.FlagLocs.Add(FlagTok.Loc);
				}
			}

			if (!Check(EBangoTokenKind::Semicolon))
			{
				const bool bAnyFlag = Entry.bOnce || Entry.bFallback || Entry.Flags.Num() > 0;
				const TCHAR* Next = !Entry.GotoLabel.IsEmpty() || Entry.Condition || bAnyFlag ? TEXT("") : TEXT("'->', 'if', ");
				if (!Stmt && Entry.GotoLabel.IsEmpty() && !Entry.Condition && !bAnyFlag)
				{
					return Fail(Cur().Loc, FString::Printf(TEXT("Expected the entry's command after its ID, but found %s. An entry is written like '01 ID:000056 guybrush Say(\"Hi.\");'."), *Bango::DescribeToken(Cur())));
				}
				return Fail(Cur().Loc, FString::Printf(TEXT("Expected %sa flag or ';' after the entry's command, but found %s. An entry line is: slot, ID, command, then '-> label', 'if (condition)' and flags like <once>, in that order, then ';'."),
					Next, *Bango::DescribeToken(Cur())));
			}
			Advance();
			if (!RequireOneLine(Line, Previous().Loc))
			{
				return false;
			}
			if (Stmt)
			{
				// The line is the entry's command's node (its metadata, if any, is the command's).
				if (!RegisterNode(*Stmt, Line))
				{
					return false;
				}
				SetTextSpan(*Stmt, CommandTok, CommandEndTok); // the command, to its ')'
				Entry.Body.Add(MoveTemp(Stmt));
			}
			return true;
		}

		/** `switch (value)` `{` then `case v, ...:` / `default:` each followed by a block, then `}`. */
		FBangoStmtPtr ParseSwitch()
		{
			const int32 KeywordTok = Pos;
			const FBangoToken& Keyword = Advance();
			TUniquePtr<FBangoSwitchStmt> Stmt = MakeUnique<FBangoSwitchStmt>();
			Stmt->Loc = Keyword.Loc;

			Stmt->Value = ParseParenCondition(Keyword.Loc.Line, TEXT("after 'switch'"));
			if (!Stmt->Value || !RegisterNode(*Stmt, Keyword.Loc.Line))
			{
				return nullptr;
			}
			SetTextSpan(*Stmt, KeywordTok + 2, Pos - 1);

			if (!Check(EBangoTokenKind::LBrace))
			{
				Fail(Cur().Loc, FString::Printf(TEXT("Expected '{' after 'switch (...)', but found %s."), *Bango::DescribeToken(Cur())));
				return nullptr;
			}
			const FBangoSourceLocation OpenLoc = Advance().Loc;
			if (!EnterNesting())
			{
				return nullptr;
			}
			while (true)
			{
				if (!CheckNoMetadataInSwitch())
				{
					return nullptr;
				}
				const FBangoToken& Tok = Cur();
				if (Tok.Kind == EBangoTokenKind::RBrace)
				{
					break;
				}
				if (Tok.Kind == EBangoTokenKind::EndOfFile)
				{
					Fail(Tok.Loc, FString::Printf(TEXT("The switch opened with '{' on line %d is never closed."), OpenLoc.Line));
					return nullptr;
				}
				if (Tok.Kind == EBangoTokenKind::KwCase)
				{
					if (Stmt->bHasDefault)
					{
						Fail(Tok.Loc, TEXT("'default' must be the last part of a switch: no 'case' can come after it."));
						return nullptr;
					}
					Advance();
					FBangoSwitchCase& Case = Stmt->Cases.AddDefaulted_GetRef();
					Case.Loc = Tok.Loc;
					const int32 FirstValueTok = Pos;
					do
					{
						FBangoExprPtr Value = ParseExpression();
						if (!Value)
						{
							return nullptr;
						}
						Case.Values.Add(MoveTemp(Value));
					}
					while (Match(EBangoTokenKind::Comma));
					Case.ValuesBegin = Tokens[FirstValueTok].Loc.Column;
					Case.ValuesEnd = Previous().EndColumn;
					if (!Expect(EBangoTokenKind::Colon, TEXT("after the case values")) || !RequireOneLine(Tok.Loc.Line, Previous().Loc))
					{
						return nullptr;
					}
					if (!ParseBlock(Case.Body))
					{
						return nullptr;
					}
				}
				else if (Tok.Kind == EBangoTokenKind::KwDefault)
				{
					if (Stmt->bHasDefault)
					{
						Fail(Tok.Loc, TEXT("A switch can only have one 'default'."));
						return nullptr;
					}
					Advance();
					Stmt->bHasDefault = true;
					Stmt->DefaultLoc = Tok.Loc;
					if (!Expect(EBangoTokenKind::Colon, TEXT("after 'default'")) || !RequireOneLine(Tok.Loc.Line, Previous().Loc))
					{
						return nullptr;
					}
					if (!ParseBlock(Stmt->Default))
					{
						return nullptr;
					}
				}
				else
				{
					Fail(Tok.Loc, FString::Printf(TEXT("Expected 'case', 'default' or '}' in the switch, but found %s. Statements go inside a case's block: case 1: { ... }"), *Bango::DescribeToken(Tok)));
					return nullptr;
				}
				Match(EBangoTokenKind::Semicolon); // `};` after a case block, as after any block
			}
			LeaveNesting();
			Advance(); // '}'
			if (!ExpectBlockTerminator())
			{
				return nullptr;
			}
			return MoveTemp(Stmt);
		}

		/**
		 * True at `place = spawn`, before its `;` or `{`: a spawn whose copy's id is kept. (Another assignment with
		 * spawn, like `+= spawn`, is too, so ParseSpawn can say what's wrong.)
		 */
		bool IsSpawnAssignment() const
		{
			int32 BracketDepth = 0;
			for (int32 i = Pos; Tokens.IsValidIndex(i) && Tokens[i].Loc.Line == Cur().Loc.Line; ++i)
			{
				const EBangoTokenKind Kind = Tokens[i].Kind;
				if (Kind == EBangoTokenKind::LParen || Kind == EBangoTokenKind::LBracket)
				{
					++BracketDepth;
				}
				else if (Kind == EBangoTokenKind::RParen || Kind == EBangoTokenKind::RBracket)
				{
					--BracketDepth;
				}
				else if (Kind == EBangoTokenKind::Semicolon || Kind == EBangoTokenKind::LBrace || Kind == EBangoTokenKind::RBrace || Kind == EBangoTokenKind::EndOfFile)
				{
					return false;
				}
				else if (BracketDepth == 0 && IsAssignOp(Kind))
				{
					return Tokens.IsValidIndex(i + 1) && Tokens[i + 1].Kind == EBangoTokenKind::KwSpawn;
				}
			}
			return false;
		}

		/** `spawn` then one block, or `place = spawn` then one block (keeping the copy's id). */
		FBangoStmtPtr ParseSpawn()
		{
			const FBangoSourceLocation StartLoc = Cur().Loc;
			const int32 TargetTok = Pos;
			FBangoExprPtr IdTarget;
			bool bDeclaresId = false;
			FBangoType IdType;
			FString IdName;
			FBangoSourceLocation IdNameLoc;
			if (IsTypeKeyword(Cur().Kind))
			{
				// `int _t = spawn`: a declaration as well (see FBangoSpawnStmt::bDeclaresId).
				if (!ParseType(IdType))
				{
					return nullptr;
				}
				if (!ExpectName(IdName, IdNameLoc, TEXT("after the type")))
				{
					return nullptr;
				}
				TUniquePtr<FBangoNameExpr> Name = MakeUnique<FBangoNameExpr>();
				Name->Loc = IdNameLoc;
				Name->Name = IdName;
				IdTarget = MoveTemp(Name);
				bDeclaresId = true;
				if (!Check(EBangoTokenKind::Assign))
				{
					Fail(Cur().Loc, TEXT("A spawned copy's id can only be stored with '=': _timer = spawn { ... }"));
					return nullptr;
				}
				Advance(); // '='
			}
			else if (!Check(EBangoTokenKind::KwSpawn))
			{
				IdTarget = ParseExpression();
				if (!IdTarget)
				{
					return nullptr;
				}
				if (!IsPlace(*IdTarget, /*bAllowPart*/ false))
				{
					Fail(IdTarget->Loc, TEXT("A spawned copy's id can only go in a variable (an int), or an element of an int array: _timer = spawn { ... }"));
					return nullptr;
				}
				if (!Check(EBangoTokenKind::Assign))
				{
					Fail(Cur().Loc, TEXT("A spawned copy's id can only be stored with '=': _timer = spawn { ... }"));
					return nullptr;
				}
				Advance(); // '='
			}
			const int32 AssignTok = Pos - 1; // '=', just after the place (unused without one)
			const FBangoToken& Keyword = Advance();
			TUniquePtr<FBangoSpawnStmt> Stmt = MakeUnique<FBangoSpawnStmt>();
			Stmt->Loc = StartLoc;
			Stmt->IdTarget = MoveTemp(IdTarget);
			Stmt->bDeclaresId = bDeclaresId;
			Stmt->IdType = IdType;
			Stmt->IdName = IdName;
			Stmt->IdNameLoc = IdNameLoc;
			if (Check(EBangoTokenKind::LParen))
			{
				Fail(Cur().Loc, TEXT("To keep the spawned copy's id, write it as an assignment: _timer = spawn { ... }"));
				return nullptr;
			}
			if (!RequireOneLine(StartLoc.Line, Keyword.Loc) || !RegisterNode(*Stmt, StartLoc.Line))
			{
				return nullptr;
			}
			if (Stmt->IdTarget)
			{
				SetTextSpan(*Stmt, TargetTok, AssignTok); // the place, with its type if it declares one (`int _t`), for the node's Var field
			}
			else
			{
				Stmt->Node.TextBegin = Stmt->Node.TextEnd = Keyword.EndColumn; // no text: its output is its block
			}
			if (!Check(EBangoTokenKind::LBrace))
			{
				Fail(Cur().Loc, FString::Printf(TEXT("Expected '{' after 'spawn', but found %s. A spawn is followed by a block: spawn { ... }"), *Bango::DescribeToken(Cur())));
				return nullptr;
			}
			if (!ParseBlock(Stmt->Body) || !ExpectBlockTerminator())
			{
				return nullptr;
			}
			return MoveTemp(Stmt);
		}

		FBangoStmtPtr ParseWhile()
		{
			const int32 KeywordTok = Pos;
			const FBangoToken& WhileToken = Advance();
			TUniquePtr<FBangoWhileStmt> Stmt = MakeUnique<FBangoWhileStmt>();
			Stmt->Loc = WhileToken.Loc;

			Stmt->Condition = ParseParenCondition(WhileToken.Loc.Line, TEXT("after 'while'"));
			if (!Stmt->Condition || !RegisterNode(*Stmt, WhileToken.Loc.Line))
			{
				return nullptr;
			}
			SetTextSpan(*Stmt, KeywordTok + 2, Pos - 1);
			if (!ParseBlock(Stmt->Body)
				|| !ExpectBlockTerminator())
			{
				return nullptr;
			}
			return MoveTemp(Stmt);
		}

		FBangoStmtPtr ParseFor()
		{
			const int32 KeywordTok = Pos;
			const FBangoToken& ForToken = Advance();
			TUniquePtr<FBangoForStmt> Stmt = MakeUnique<FBangoForStmt>();
			Stmt->Loc = ForToken.Loc;

			if (!Expect(EBangoTokenKind::LParen, TEXT("after 'for'")))
			{
				return nullptr;
			}

			// Init
			if (!Check(EBangoTokenKind::Semicolon))
			{
				const FBangoSourceLocation InitLoc = Cur().Loc;
				if (Check(EBangoTokenKind::KwGlobal) || Check(EBangoTokenKind::KwScriptVar) || Check(EBangoTokenKind::KwPersistent))
				{
					const bool bPersistentLocal = Check(EBangoTokenKind::KwPersistent) && Ahead(1).Kind != EBangoTokenKind::KwGlobal;
					Fail(InitLoc, bPersistentLocal
						? TEXT("A for loop's variable can't be persistent: it starts again each time the loop does. Declare a persistent variable before the loop, and set the loop's from it.")
						: !Check(EBangoTokenKind::KwScriptVar)
						? TEXT("A for loop can't declare a global. Declare it at the top of the file.")
						: TEXT("A for loop can't declare a scriptVar. Its variable is declared with just a type: 'for (int _i = 0; ...)'."));
					return nullptr;
				}
				Stmt->Init = IsTypeKeyword(Cur().Kind) ? ParseVarDecl(false) : ParseSimpleStatement(TEXT("for loop header"));
				if (!Stmt->Init)
				{
					return nullptr;
				}
				Stmt->Init->Loc = InitLoc;
				if (Stmt->Init->Kind == EBangoStmtKind::Call)
				{
					Fail(InitLoc, TEXT("The first part of a for loop must be a declaration or an assignment."));
					return nullptr;
				}
			}
			if (!Expect(EBangoTokenKind::Semicolon, TEXT("after the first part of the for loop")))
			{
				return nullptr;
			}

			// Condition
			if (!Check(EBangoTokenKind::Semicolon))
			{
				Stmt->Condition = ParseExpression();
				if (!Stmt->Condition)
				{
					return nullptr;
				}
			}
			if (!Expect(EBangoTokenKind::Semicolon, TEXT("after the for loop condition")))
			{
				return nullptr;
			}

			// Step
			if (!Check(EBangoTokenKind::RParen))
			{
				const FBangoSourceLocation StepLoc = Cur().Loc;
				if (IsTypeKeyword(Cur().Kind) || Check(EBangoTokenKind::KwGlobal) || Check(EBangoTokenKind::KwScriptVar) || Check(EBangoTokenKind::KwPersistent))
				{
					Fail(StepLoc, TEXT("The last part of a for loop can't be a declaration. Use an assignment like '_i++'."));
					return nullptr;
				}
				Stmt->Step = ParseSimpleStatement(TEXT("for loop header"));
				if (!Stmt->Step)
				{
					return nullptr;
				}
				Stmt->Step->Loc = StepLoc;
				if (Stmt->Step->Kind == EBangoStmtKind::Call)
				{
					Fail(StepLoc, TEXT("The last part of a for loop must be an assignment, like '_i++' or '_i += 2'."));
					return nullptr;
				}
			}
			if (!Expect(EBangoTokenKind::RParen, TEXT("after the for loop header"))
				|| !RequireOneLine(ForToken.Loc.Line, Previous().Loc)
				|| !RegisterNode(*Stmt, ForToken.Loc.Line))
			{
				return nullptr;
			}
			SetTextSpan(*Stmt, KeywordTok + 2, Pos - 1);
			if (!ParseBlock(Stmt->Body)
				|| !ExpectBlockTerminator())
			{
				return nullptr;
			}
			return MoveTemp(Stmt);
		}

		FBangoStmtPtr ParseForEach()
		{
			const int32 KeywordTok = Pos;
			const FBangoToken& ForEachToken = Advance();
			TUniquePtr<FBangoForEachStmt> Stmt = MakeUnique<FBangoForEachStmt>();
			Stmt->Loc = ForEachToken.Loc;

			FBangoSourceLocation VarLoc;
			if (!Expect(EBangoTokenKind::LParen, TEXT("after 'forEach'"))
				|| !ExpectLocalName(Stmt->VarName, VarLoc, TEXT("for the forEach variable"), TEXT("the forEach loop variable"))
				|| !Expect(EBangoTokenKind::KwIn, TEXT("after the forEach variable")))
			{
				return nullptr;
			}
			Stmt->Array = ParseExpression();
			if (!Stmt->Array
				|| !Expect(EBangoTokenKind::RParen, TEXT("after the array"))
				|| !RequireOneLine(ForEachToken.Loc.Line, Previous().Loc)
				|| !RegisterNode(*Stmt, ForEachToken.Loc.Line))
			{
				return nullptr;
			}
			SetTextSpan(*Stmt, KeywordTok + 2, Pos - 1);
			if (!ParseBlock(Stmt->Body)
				|| !ExpectBlockTerminator())
			{
				return nullptr;
			}
			return MoveTemp(Stmt);
		}

		// ---- Expressions ----

		FBangoExprPtr MakeBinary(EBangoBinaryOp Op, FBangoExprPtr Left, FBangoExprPtr Right, const FBangoSourceLocation& Loc)
		{
			TUniquePtr<FBangoBinaryExpr> Expr = MakeUnique<FBangoBinaryExpr>();
			Expr->Loc = Loc;
			Expr->Op = Op;
			Expr->Left = MoveTemp(Left);
			Expr->Right = MoveTemp(Right);
			return MoveTemp(Expr);
		}

		FBangoExprPtr ParseExpression()
		{
			if (!EnterNesting())
			{
				return nullptr;
			}
			FBangoExprPtr Result = ParseOr();
			LeaveNesting();
			return Result;
		}

		FBangoExprPtr ParseOr()
		{
			FBangoExprPtr Left = ParseAnd();
			while (Left && Check(EBangoTokenKind::OrOr))
			{
				const FBangoSourceLocation OpLoc = Advance().Loc;
				FBangoExprPtr Right = ParseAnd();
				if (!Right)
				{
					return nullptr;
				}
				Left = MakeBinary(EBangoBinaryOp::Or, MoveTemp(Left), MoveTemp(Right), OpLoc);
			}
			return Left;
		}

		FBangoExprPtr ParseAnd()
		{
			FBangoExprPtr Left = ParseEquality();
			while (Left && Check(EBangoTokenKind::AndAnd))
			{
				const FBangoSourceLocation OpLoc = Advance().Loc;
				FBangoExprPtr Right = ParseEquality();
				if (!Right)
				{
					return nullptr;
				}
				Left = MakeBinary(EBangoBinaryOp::And, MoveTemp(Left), MoveTemp(Right), OpLoc);
			}
			return Left;
		}

		FBangoExprPtr ParseEquality()
		{
			FBangoExprPtr Left = ParseRelational();
			while (Left && (Check(EBangoTokenKind::EqualEqual) || Check(EBangoTokenKind::BangEqual)))
			{
				const FBangoToken& OpToken = Advance();
				const EBangoBinaryOp Op = OpToken.Kind == EBangoTokenKind::EqualEqual ? EBangoBinaryOp::Equal : EBangoBinaryOp::NotEqual;
				FBangoExprPtr Right = ParseRelational();
				if (!Right)
				{
					return nullptr;
				}
				Left = MakeBinary(Op, MoveTemp(Left), MoveTemp(Right), OpToken.Loc);
			}
			return Left;
		}

		FBangoExprPtr ParseRelational()
		{
			FBangoExprPtr Left = ParseAdditive();
			while (Left)
			{
				EBangoBinaryOp Op;
				switch (Cur().Kind)
				{
				case EBangoTokenKind::Less:         Op = EBangoBinaryOp::Less; break;
				case EBangoTokenKind::LessEqual:    Op = EBangoBinaryOp::LessEqual; break;
				case EBangoTokenKind::Greater:      Op = EBangoBinaryOp::Greater; break;
				case EBangoTokenKind::GreaterEqual: Op = EBangoBinaryOp::GreaterEqual; break;
				default: return Left;
				}
				const FBangoSourceLocation OpLoc = Advance().Loc;
				FBangoExprPtr Right = ParseAdditive();
				if (!Right)
				{
					return nullptr;
				}
				Left = MakeBinary(Op, MoveTemp(Left), MoveTemp(Right), OpLoc);
			}
			return Left;
		}

		FBangoExprPtr ParseAdditive()
		{
			FBangoExprPtr Left = ParseMultiplicative();
			while (Left && (Check(EBangoTokenKind::Plus) || Check(EBangoTokenKind::Minus)))
			{
				const FBangoToken& OpToken = Advance();
				const EBangoBinaryOp Op = OpToken.Kind == EBangoTokenKind::Plus ? EBangoBinaryOp::Add : EBangoBinaryOp::Subtract;
				FBangoExprPtr Right = ParseMultiplicative();
				if (!Right)
				{
					return nullptr;
				}
				Left = MakeBinary(Op, MoveTemp(Left), MoveTemp(Right), OpToken.Loc);
			}
			return Left;
		}

		FBangoExprPtr ParseMultiplicative()
		{
			FBangoExprPtr Left = ParseUnary();
			while (Left)
			{
				EBangoBinaryOp Op;
				switch (Cur().Kind)
				{
				case EBangoTokenKind::Star:    Op = EBangoBinaryOp::Multiply; break;
				case EBangoTokenKind::Slash:   Op = EBangoBinaryOp::Divide; break;
				case EBangoTokenKind::Percent: Op = EBangoBinaryOp::Modulo; break;
				default: return Left;
				}
				const FBangoSourceLocation OpLoc = Advance().Loc;
				FBangoExprPtr Right = ParseUnary();
				if (!Right)
				{
					return nullptr;
				}
				Left = MakeBinary(Op, MoveTemp(Left), MoveTemp(Right), OpLoc);
			}
			return Left;
		}

		FBangoExprPtr ParseUnary()
		{
			if (Check(EBangoTokenKind::Bang) || Check(EBangoTokenKind::Minus))
			{
				const FBangoToken& OpToken = Advance();
				if (!EnterNesting())
				{
					return nullptr;
				}
				FBangoExprPtr Operand = ParseUnary();
				LeaveNesting();
				if (!Operand)
				{
					return nullptr;
				}
				TUniquePtr<FBangoUnaryExpr> Expr = MakeUnique<FBangoUnaryExpr>();
				Expr->Loc = OpToken.Loc;
				Expr->Op = OpToken.Kind == EBangoTokenKind::Bang ? EBangoUnaryOp::Not : EBangoUnaryOp::Negate;
				Expr->Operand = MoveTemp(Operand);
				return MoveTemp(Expr);
			}
			if (Check(EBangoTokenKind::PlusPlus) || Check(EBangoTokenKind::MinusMinus))
			{
				Fail(Cur().Loc, TEXT("'++' and '--' are statements, not expressions. Put them on their own line."));
				return nullptr;
			}
			return ParsePostfix();
		}

		/** A primary followed by any number of [index], `.x` vector parts and `Name(args)` targeted calls. */
		FBangoExprPtr ParsePostfix()
		{
			FBangoExprPtr Expr = ParsePrimary();
			while (Expr)
			{
				if (Check(EBangoTokenKind::LBracket))
				{
					const FBangoSourceLocation BracketLoc = Advance().Loc;
					TUniquePtr<FBangoIndexExpr> IndexExpr = MakeUnique<FBangoIndexExpr>();
					IndexExpr->Loc = BracketLoc;
					IndexExpr->Array = MoveTemp(Expr);
					IndexExpr->Index = ParseExpression();
					if (!IndexExpr->Index || !Expect(EBangoTokenKind::RBracket, TEXT("after the array index")))
					{
						return nullptr;
					}
					Expr = MoveTemp(IndexExpr);
				}
				else if (Check(EBangoTokenKind::Dot))
				{
					Advance();
					if (!Check(EBangoTokenKind::Identifier))
					{
						Fail(Cur().Loc, FString::Printf(TEXT("Expected a vector part (x, y or z) after '.', but found %s."), *Bango::DescribeToken(Cur())));
						return nullptr;
					}
					const FBangoToken& PartToken = Advance();
					int32 Part = -1;
					if (PartToken.Text.Equals(TEXT("x"), ESearchCase::CaseSensitive)) Part = 0;
					else if (PartToken.Text.Equals(TEXT("y"), ESearchCase::CaseSensitive)) Part = 1;
					else if (PartToken.Text.Equals(TEXT("z"), ESearchCase::CaseSensitive)) Part = 2;
					if (Part < 0)
					{
						const bool bWrongCase = PartToken.Text.Equals(TEXT("x"), ESearchCase::IgnoreCase) || PartToken.Text.Equals(TEXT("y"), ESearchCase::IgnoreCase)
							|| PartToken.Text.Equals(TEXT("z"), ESearchCase::IgnoreCase);
						Fail(PartToken.Loc, bWrongCase
							? FString::Printf(TEXT("Vector parts are lowercase: write .%s, not .%s."), *PartToken.Text.ToLower(), *PartToken.Text)
							: FString::Printf(TEXT("'.%s' isn't a vector part. Only vectors have parts after a '.': x and y (and z for a vector3)."), *PartToken.Text));
						return nullptr;
					}
					TUniquePtr<FBangoMemberExpr> MemberExpr = MakeUnique<FBangoMemberExpr>();
					MemberExpr->Loc = Expr->Loc;
					MemberExpr->Object = MoveTemp(Expr);
					MemberExpr->Member = PartToken.Text;
					MemberExpr->Part = Part;
					MemberExpr->MemberLoc = PartToken.Loc;
					Expr = MoveTemp(MemberExpr);
				}
				else if (Check(EBangoTokenKind::KwCall) && Cur().Loc.Line == Previous().Loc.Line)
				{
					// `Target call Name(args)`: a Blueprint function on the target's actor.
					const FBangoSourceLocation TargetLoc = Expr->Loc;
					const FBangoSourceLocation CallLoc = Advance().Loc;
					if (!Check(EBangoTokenKind::Identifier) || Ahead(1).Kind != EBangoTokenKind::LParen || Cur().Loc.Line != CallLoc.Line)
					{
						Fail(Check(EBangoTokenKind::EndOfFile) ? CallLoc : Cur().Loc,
							TEXT("After 'call', write the Blueprint function's name and its arguments: @light call TurnOn();"));
						return nullptr;
					}
					TUniquePtr<FBangoCallExpr> Call = ParseCall();
					if (!Call)
					{
						return nullptr;
					}
					Call->Loc = TargetLoc;
					Call->Target = MoveTemp(Expr);
					Call->bReflect = true;
					Call->CallLoc = CallLoc;
					Expr = MoveTemp(Call);
				}
				else if (Check(EBangoTokenKind::Identifier) && Ahead(1).Kind == EBangoTokenKind::LParen
					&& Cur().Loc.Line == Previous().Loc.Line)
				{
					// `Target Name(args)`. The name must be on the same line as the target, so a missing ';'
					// before a call on the next line is reported as a missing ';'.
					const FBangoSourceLocation TargetLoc = Expr->Loc;
					TUniquePtr<FBangoCallExpr> Call = ParseCall();
					if (!Call)
					{
						return nullptr;
					}
					Call->Loc = TargetLoc;
					Call->Target = MoveTemp(Expr);
					Expr = MoveTemp(Call);
				}
				else
				{
					break;
				}
			}
			return Expr;
		}

		/** Name(args), at an Identifier followed by '('. */
		TUniquePtr<FBangoCallExpr> ParseCall()
		{
			const FBangoToken& NameToken = Advance();
			TUniquePtr<FBangoCallExpr> Call = MakeUnique<FBangoCallExpr>();
			Call->Loc = NameToken.Loc;
			Call->Name = NameToken.Text;
			Call->NameLoc = NameToken.Loc;

			Advance(); // (
			if (!Check(EBangoTokenKind::RParen))
			{
				do
				{
					FBangoExprPtr Arg = ParseExpression();
					if (!Arg)
					{
						return nullptr;
					}
					Call->Args.Add(MoveTemp(Arg));
				}
				while (Match(EBangoTokenKind::Comma));
			}
			if (!Expect(EBangoTokenKind::RParen, FString::Printf(TEXT("after the arguments to %s"), *Call->Name)))
			{
				return nullptr;
			}
			return Call;
		}

		FBangoExprPtr ParsePrimary()
		{
			const FBangoToken& Token = Cur();
			switch (Token.Kind)
			{
			case EBangoTokenKind::IntLiteral:
			{
				Advance();
				TUniquePtr<FBangoLiteralExpr> Lit = MakeUnique<FBangoLiteralExpr>();
				Lit->Loc = Token.Loc;
				Lit->LiteralKind = EBangoLiteralKind::Int;
				Lit->IntValue = Token.IntValue;
				return MoveTemp(Lit);
			}
			case EBangoTokenKind::DoubleLiteral:
			{
				Advance();
				TUniquePtr<FBangoLiteralExpr> Lit = MakeUnique<FBangoLiteralExpr>();
				Lit->Loc = Token.Loc;
				Lit->LiteralKind = EBangoLiteralKind::Double;
				Lit->DoubleValue = Token.DoubleValue;
				return MoveTemp(Lit);
			}
			case EBangoTokenKind::StringLiteral:
			{
				Advance();
				TUniquePtr<FBangoLiteralExpr> Lit = MakeUnique<FBangoLiteralExpr>();
				Lit->Loc = Token.Loc;
				Lit->LiteralKind = EBangoLiteralKind::String;
				Lit->StringValue = Token.Text;
				return MoveTemp(Lit);
			}
			case EBangoTokenKind::EntityLiteral:
			{
				Advance();
				TUniquePtr<FBangoLiteralExpr> Lit = MakeUnique<FBangoLiteralExpr>();
				Lit->Loc = Token.Loc;
				Lit->LiteralKind = EBangoLiteralKind::Entity;
				Lit->StringValue = Token.Text;
				return MoveTemp(Lit);
			}
			case EBangoTokenKind::KwTrue:
			case EBangoTokenKind::KwFalse:
			{
				Advance();
				TUniquePtr<FBangoLiteralExpr> Lit = MakeUnique<FBangoLiteralExpr>();
				Lit->Loc = Token.Loc;
				Lit->LiteralKind = EBangoLiteralKind::Bool;
				Lit->BoolValue = Token.Kind == EBangoTokenKind::KwTrue;
				return MoveTemp(Lit);
			}
			case EBangoTokenKind::KwNil:
			{
				Advance();
				TUniquePtr<FBangoLiteralExpr> Lit = MakeUnique<FBangoLiteralExpr>();
				Lit->Loc = Token.Loc;
				Lit->LiteralKind = EBangoLiteralKind::Nil;
				return MoveTemp(Lit);
			}
			case EBangoTokenKind::Identifier:
			{
				const ETextMacro TextMacro = GetTextMacro(Token.Text);
				if (TextMacro != ETextMacro::None && Ahead(1).Kind == EBangoTokenKind::LParen)
				{
					return ParseTextLiteral(TextMacro);
				}
				if (const TCHAR* Renamed = Bango::GetRenamedTextMacro(Token.Text); Renamed && Ahead(1).Kind == EBangoTokenKind::LParen)
				{
					Fail(Token.Loc, FString::Printf(TEXT("'%s' is now %s."), *Token.Text, Renamed));
					return nullptr;
				}
				if (Ahead(1).Kind == EBangoTokenKind::LParen)
				{
					TUniquePtr<FBangoCallExpr> Call = ParseCall();
					if (!Call)
					{
						return nullptr;
					}
					return MoveTemp(Call);
				}
				Advance();
				TUniquePtr<FBangoNameExpr> NameExpr = MakeUnique<FBangoNameExpr>();
				NameExpr->Loc = Token.Loc;
				NameExpr->Name = Token.Text;
				return MoveTemp(NameExpr);
			}
			case EBangoTokenKind::LParen:
			{
				Advance();
				FBangoExprPtr Inner = ParseExpression();
				if (!Inner || !Expect(EBangoTokenKind::RParen, TEXT("to close '('")))
				{
					return nullptr;
				}
				return Inner;
			}
			case EBangoTokenKind::LBracket:
			{
				Advance();
				TUniquePtr<FBangoArrayLiteralExpr> ArrayExpr = MakeUnique<FBangoArrayLiteralExpr>();
				ArrayExpr->Loc = Token.Loc;
				if (!Check(EBangoTokenKind::RBracket))
				{
					do
					{
						FBangoExprPtr Element = ParseExpression();
						if (!Element)
						{
							return nullptr;
						}
						ArrayExpr->Elements.Add(MoveTemp(Element));
					}
					while (Match(EBangoTokenKind::Comma));
				}
				if (!Expect(EBangoTokenKind::RBracket, TEXT("to close the array")))
				{
					return nullptr;
				}
				return MoveTemp(ArrayExpr);
			}
			case EBangoTokenKind::KwIsNil:
			{
				Advance();
				if (!Expect(EBangoTokenKind::LParen, TEXT("after 'isNil'")))
				{
					return nullptr;
				}
				const FBangoSourceLocation OperandLoc = Cur().Loc; // where it starts (a calculation's Loc is its operator)
				FBangoExprPtr Operand = ParseExpression(); // any expression, so the error below can say why it isn't one
				if (!Operand)
				{
					return nullptr;
				}
				if (const FBangoMemberExpr* Member = Operand->As<FBangoMemberExpr>())
				{
					Fail(Member->MemberLoc, FString::Printf(TEXT("A vector's parts are never nil on their own. Check the whole vector instead: isNil(%s)."), *Bango::DumpExpr(*Member->Object)));
					return nullptr;
				}
				// A variable, a global or an element of one (never read), or a call that gives a value, and elements of
				// what it gives (`GetFocus(@john)`, `GetList()[2]`): anything else is never nil.
				const FBangoExpr* Root = Operand.Get();
				while (const FBangoIndexExpr* IndexExpr = Root->As<FBangoIndexExpr>())
				{
					Root = IndexExpr->Array.Get();
				}
				if (Root->Kind != EBangoExprKind::Name && Root->Kind != EBangoExprKind::Call)
				{
					Fail(OperandLoc, TEXT("isNil can't check this: a calculation, a comparison or a value written out is never nil. It takes a variable, a global, an array element, or a call that gives a value, like isNil(_x), isNil(_a[2]) or isNil(GetFocus(@john))."));
					return nullptr;
				}
				if (!Expect(EBangoTokenKind::RParen, TEXT("after the isNil argument")))
				{
					return nullptr;
				}
				TUniquePtr<FBangoIsNilExpr> Expr = MakeUnique<FBangoIsNilExpr>();
				Expr->Loc = Token.Loc;
				Expr->Operand = MoveTemp(Operand);
				return MoveTemp(Expr);
			}
			case EBangoTokenKind::RParen:
			case EBangoTokenKind::Semicolon:
				// A value left empty (`if ()`, `_x = ;`): it parses so a new graph node can be saved, and the
				// compiler asks for it to be filled in.
				return MakeEmpty(Token.Loc);
			default:
				break;
			}

			if (Token.Kind == EBangoTokenKind::KwCall)
			{
				Fail(Token.Loc, TEXT("'call' needs a target in front of it, the actor whose Blueprint function it calls: @light call TurnOn(); (or self call TurnOn();)"));
				return nullptr;
			}
			if (IsTypeKeyword(Token.Kind) || Token.Kind == EBangoTokenKind::KwGlobal || Token.Kind == EBangoTokenKind::KwScriptVar || Token.Kind == EBangoTokenKind::KwPersistent)
			{
				Fail(Token.Loc, TEXT("A declaration must be a statement on its own line, like 'int _x = 5;'."));
				return nullptr;
			}
			Fail(Token.Loc, FString::Printf(TEXT("Expected a value, but found %s."), *Bango::DescribeToken(Token)));
			return nullptr;
		}
	};
}

namespace Bango
{
	bool ParseScript(const FString& Source, const FString& FileName, FBangoScript& OutScript, FBangoCompileError& OutError)
	{
		OutError = FBangoCompileError();
		OutError.FileName = FileName;
		OutScript.FileName = FileName;

		FBangoLexResult LexResult;
		bool bOk = Lex(Source, LexResult, OutError);
		if (bOk)
		{
			BangoParserPrivate::FParser Parser(LexResult, OutScript, OutError);
			bOk = Parser.Run();
			OutScript.Comments = MoveTemp(LexResult.Comments);
		}

		if (!bOk)
		{
			if (const FBangoNodeInfo* Info = LexResult.Metadata.Find(OutError.Line))
			{
				OutError.NodeID = Info->NodeID;
			}
		}
		return bOk;
	}
}
