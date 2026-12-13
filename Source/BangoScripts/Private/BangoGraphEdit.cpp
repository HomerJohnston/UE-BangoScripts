#include "BangoGraphEdit.h"
#include "BangoText.h"

#include "BangoAST.h"
#include "BangoLexer.h"
#include "BangoParser.h"
#include "BangoCompiler.h"

namespace BangoGraphEditPrivate
{
	static bool HasLineBreak(const FString& Text)
	{
		for (int32 i = 0; i < Text.Len(); ++i)
		{
			if (Text[i] == TEXT('\n') || Text[i] == TEXT('\r'))
			{
				return true;
			}
		}
		return false;
	}

	static bool IsStatementKind(EBangoGraphNodeKind Kind)
	{
		return Kind == EBangoGraphNodeKind::Assign
			|| Kind == EBangoGraphNodeKind::IncDec || Kind == EBangoGraphNodeKind::Call || Kind == EBangoGraphNodeKind::Local
			|| Kind == EBangoGraphNodeKind::Global;
	}

	static FString Trimmed(const FString& Value)
	{
		int32 Start = 0;
		int32 End = Value.Len();
		while (Start < End && (Value[Start] == TEXT(' ') || Value[Start] == TEXT('\t')))
		{
			++Start;
		}
		while (End > Start && (Value[End - 1] == TEXT(' ') || Value[End - 1] == TEXT('\t')))
		{
			--End;
		}
		return Value.Mid(Start, End - Start);
	}

	static const FBangoGraph* GraphAt(const FBangoGraphDocument& Document, int32 Graph)
	{
		return Graph == INDEX_NONE ? &Document.Main : (Document.Functions.IsValidIndex(Graph) ? &Document.Functions[Graph] : nullptr);
	}
}

namespace Bango
{
	bool ValidateNodeText(EBangoGraphNodeKind Kind, bool bInFunctionGraph, const FString& Text, FString& OutError)
	{
		using namespace BangoGraphEditPrivate;

		if (HasLineBreak(Text))
		{
			OutError = TEXT("A node's text must be one line.");
			return false;
		}
		{
			// Disabling is the node's own setting (Disable Node), not part of its text.
			FBangoLexResult Lexed;
			FBangoCompileError LexError;
			if (Lex(Text, Lexed, LexError))
			{
				for (const FBangoToken& Token : Lexed.Tokens)
				{
					if (Token.Kind == EBangoTokenKind::DisabledBegin || Token.Kind == EBangoTokenKind::DisabledEnd)
					{
						OutError = TEXT("A node's text can't contain '/*' or '*/'. To turn a node off, right-click it and pick Disable Node.");
						return false;
					}
				}
			}
		}

		FString Source;
		switch (Kind)
		{
		case EBangoGraphNodeKind::Entry:
			Source = bInFunctionGraph ? FString(TEXT("function ")) + Text + TEXT("\n{\n};") : FString(TEXT("#inputs (")) + Text + TEXT(")");
			break;
		case EBangoGraphNodeKind::Assign:
		case EBangoGraphNodeKind::IncDec:
		case EBangoGraphNodeKind::Local:
		case EBangoGraphNodeKind::Call:
			if (Text.IsEmpty())
			{
				OutError = TEXT("The statement is empty.");
				return false;
			}
			Source = Text + TEXT(";");
			break;
		case EBangoGraphNodeKind::Global:
			if (Text.IsEmpty())
			{
				OutError = TEXT("The statement is empty.");
				return false;
			}
			Source = Bango::MakeGlobalNodeStatement(Text) + TEXT(";");
			break;
		case EBangoGraphNodeKind::If:      Source = FString(TEXT("if (")) + Text + TEXT(")\n{\n};"); break;
		case EBangoGraphNodeKind::While:   Source = FString(TEXT("while (")) + Text + TEXT(")\n{\n};"); break;
		case EBangoGraphNodeKind::For:     Source = FString(TEXT("for (")) + Text + TEXT(")\n{\n};"); break;
		case EBangoGraphNodeKind::ForEach: Source = FString(TEXT("forEach (")) + Text + TEXT(")\n{\n};"); break;
		case EBangoGraphNodeKind::Switch:  Source = FString(TEXT("switch (")) + Text + TEXT(")\n{\n};"); break;
		case EBangoGraphNodeKind::Return:  Source = Text.IsEmpty() ? FString(TEXT("return;")) : FString(TEXT("return ")) + Text + TEXT(";"); break;
		case EBangoGraphNodeKind::Label:   Source = FString(TEXT("label ")) + Text + TEXT(";"); break;
		case EBangoGraphNodeKind::Goto:    Source = FString(TEXT("goto ")) + Text + TEXT(";"); break;
		case EBangoGraphNodeKind::Visit:   Source = FString(TEXT("visit ")) + Text + TEXT(";"); break;
		case EBangoGraphNodeKind::Section:
			if (bInFunctionGraph)
			{
				OutError = TEXT("Sections are only in the script's main graph, not in a function.");
				return false;
			}
			if (Trimmed(Text).IsEmpty())
			{
				OutError = TEXT("A section needs a name: it's what 'visit' and 'goto' go to.");
				return false;
			}
			Source = FString(TEXT("=== ")) + Text + TEXT(" ===");
			break;
		case EBangoGraphNodeKind::WaitUntil:
		{
			Source = Bango::SplitWaitUntilText(Text).bTimeout
				? Bango::MakeWaitUntilHeader(Text, true) + TEXT("\n{\n};") : Bango::MakeWaitUntilHeader(Text, false);
			break;
		}
		case EBangoGraphNodeKind::Spawn:
			if (Text.IsEmpty())
			{
				return true; // the copy's id isn't kept
			}
			Source = Text + TEXT(" = spawn\n{\n};");
			break;
		case EBangoGraphNodeKind::BlockCall:
			if (Text.IsEmpty())
			{
				OutError = TEXT("The command is missing.");
				return false;
			}
			Source = Text + TEXT("\n{\n};");
			break;
		case EBangoGraphNodeKind::Break:
		case EBangoGraphNodeKind::Continue:
		case EBangoGraphNodeKind::Done:
		case EBangoGraphNodeKind::Sequence:
		case EBangoGraphNodeKind::Reroute:
			if (!Text.IsEmpty())
			{
				OutError = TEXT("This node has no text.");
				return false;
			}
			return true;
		}

		FBangoScript Script;
		FBangoCompileError Error;
		if (!ParseScript(Source, TEXT("node"), Script, Error))
		{
			OutError = Error.Message;
			return false;
		}

		// The text must be exactly one statement of the expected kind (no `a(); b()` tricks).
		if (Kind == EBangoGraphNodeKind::Entry && bInFunctionGraph)
		{
			if (Script.Functions.Num() != 1 || Script.TopLevel.Num() != 0)
			{
				OutError = TEXT("This should be a function signature, like `int AddScore(int _amount)`.");
				return false;
			}
			return true;
		}
		if (Script.Functions.Num() != 0 || Script.TopLevel.Num() != 1)
		{
			OutError = TEXT("This should be a single statement.");
			return false;
		}
		const EBangoStmtKind Parsed = Script.TopLevel[0]->Kind;
		if (Kind == EBangoGraphNodeKind::Section && Parsed != EBangoStmtKind::Section)
		{
			OutError = TEXT("This should be a section's name, like `hub`.");
			return false;
		}
		if (Kind == EBangoGraphNodeKind::BlockCall && Parsed != EBangoStmtKind::BlockCall)
		{
			OutError = TEXT("This should be a call to a command that takes a block, like `Speech(0, 1)`.");
			return false;
		}
		if (Kind == EBangoGraphNodeKind::Local)
		{
			const FBangoVarDeclStmt* Decl = Script.TopLevel[0]->As<FBangoVarDeclStmt>();
			if (!Decl || !Decl->IsLocal())
			{
				OutError = Decl ? TEXT("A Local node declares a local, like `int _count = 0`: add globals and script variables in their lists instead.")
					: TEXT("This should declare a local, like `int _count = 0`.");
				return false;
			}
			return true;
		}
		if (Kind == EBangoGraphNodeKind::Global)
		{
			const FBangoVarDeclStmt* Decl = Script.TopLevel[0]->As<FBangoVarDeclStmt>();
			if (!Decl || !Decl->IsGlobalAssignment())
			{
				OutError = TEXT("This should set a global, like `bool opened = true`. To declare one without setting it, or give it a default, add it to the Globals list.");
				return false;
			}
			return true;
		}
		if (IsStatementKind(Kind))
		{
			if (Parsed == EBangoStmtKind::VarDecl)
			{
				OutError = TEXT("This node can't declare a variable: use a Local node, or add it to the Globals or Script Variables list.");
				return false;
			}
			if (Parsed != EBangoStmtKind::Assign && Parsed != EBangoStmtKind::IncDec && Parsed != EBangoStmtKind::Call)
			{
				OutError = TEXT("This should be an assignment, ++/-- or a call.");
				return false;
			}
		}
		return true;
	}

	bool ValidateEntryCondition(const FString& Condition, FString& OutError)
	{
		// As an If's condition: one line, and it reads as one. (Empty is `entry:`, which always passes.)
		return Condition.TrimStartAndEnd().IsEmpty() || ValidateNodeText(EBangoGraphNodeKind::If, false, Condition.TrimStartAndEnd(), OutError);
	}

	bool ValidateCaseValues(const FString& Values, FString& OutError)
	{
		using namespace BangoGraphEditPrivate;
		if (HasLineBreak(Values))
		{
			OutError = TEXT("A case's values must be one line.");
			return false;
		}
		if (Values.TrimStartAndEnd().IsEmpty())
		{
			OutError = TEXT("A case needs a value, like 1, \"north\" or @guard.");
			return false;
		}
		FBangoScript Script;
		FBangoCompileError Error;
		if (!ParseScript(FString(TEXT("switch (_v)\n{\ncase ")) + Values + TEXT(":\n{\n}\n}"), TEXT("node"), Script, Error))
		{
			OutError = Error.Message;
			return false;
		}
		const FBangoSwitchStmt* Switch = Script.TopLevel.Num() == 1 ? Script.TopLevel[0]->As<FBangoSwitchStmt>() : nullptr;
		if (!Switch || Switch->Cases.Num() != 1)
		{
			OutError = TEXT("This should be one or more values separated by commas, like 1, 2.");
			return false;
		}
		for (const FBangoExprPtr& Value : Switch->Cases[0].Values)
		{
			const FBangoLiteralExpr* Lit = Value->As<FBangoLiteralExpr>();
			if (const FBangoUnaryExpr* Unary = Value->As<FBangoUnaryExpr>())
			{
				const FBangoLiteralExpr* Operand = Unary->Op == EBangoUnaryOp::Negate && Unary->Operand.IsValid() ? Unary->Operand->As<FBangoLiteralExpr>() : nullptr;
				Lit = Operand && Operand->LiteralKind == EBangoLiteralKind::Int ? Operand : nullptr;
			}
			if (!Lit || (Lit->LiteralKind != EBangoLiteralKind::Int && Lit->LiteralKind != EBangoLiteralKind::String && Lit->LiteralKind != EBangoLiteralKind::Entity))
			{
				OutError = TEXT("A case value must be a fixed value written out: an int like 3, a string like \"north\" or a Bango ID like @guard.");
				return false;
			}
		}
		return true;
	}

	bool GetStatementKind(const FString& Text, EBangoGraphNodeKind& OutKind)
	{
		FBangoScript Script;
		FBangoCompileError Error;
		if (BangoGraphEditPrivate::HasLineBreak(Text) || !ParseScript(Text + TEXT(";"), TEXT("node"), Script, Error) || Script.TopLevel.Num() != 1 || Script.Functions.Num() != 0)
		{
			return false;
		}
		switch (Script.TopLevel[0]->Kind)
		{
		case EBangoStmtKind::Assign:  OutKind = EBangoGraphNodeKind::Assign; return true;
		case EBangoStmtKind::IncDec:  OutKind = EBangoGraphNodeKind::IncDec; return true;
		case EBangoStmtKind::Call:    OutKind = EBangoGraphNodeKind::Call; return true;
		default: return false;
		}
	}

	bool CanEditField(const FBangoNodeLayout& Layout, int32 FieldIndex)
	{
		return Layout.Fields.IsValidIndex(FieldIndex) && Layout.Fields[FieldIndex].bHasValue && !Layout.Fields[FieldIndex].bLocked && !Layout.Fields[FieldIndex].bReadOnly;
	}

	bool SetNodeField(FBangoGraphNode& Node, bool bInFunctionGraph, const FBangoNodeLayoutContext& Context, int32 FieldIndex, const FString& Value, FString& OutError, bool bShowExpression)
	{
		using namespace BangoGraphEditPrivate;

		const FBangoNodeLayout Layout = GetNodeLayout(Node, bInFunctionGraph, Context, bShowExpression);
		if (!Layout.Fields.IsValidIndex(FieldIndex))
		{
			OutError = TEXT("That field doesn't exist.");
			return false;
		}
		const FBangoNodeField& Field = Layout.Fields[FieldIndex];
		if (!CanEditField(Layout, FieldIndex))
		{
			OutError = Field.bLocked ? TEXT("Fill in the values before this one first.")
				: Field.bReadOnly ? TEXT("A parameter's default is edited in the SCRIPT INPUTS panel.")
				: TEXT("This can't be edited here.");
			return false;
		}

		const FString NewValue = Trimmed(Value);
		FString NewText;
		if (NewValue.IsEmpty())
		{
			if (!Field.bPresent && Field.OuterEnd <= Field.OuterBegin)
			{
				return true; // already empty
			}
			// Clearing removes the field with its separators (for one that's only separators, like a Wait Until's
			// `) timeout (` without its seconds, those).
			NewText = Node.Text.Left(Field.OuterBegin) + Node.Text.Mid(Field.OuterEnd, Node.Text.Len() - Field.OuterEnd);
		}
		else if (Field.bPresent)
		{
			// Every copy of the field changes (MirrorBegins), from the last one back so the earlier places stay put.
			TArray<int32> Begins = Field.MirrorBegins;
			Begins.Add(Field.Begin);
			Begins.Sort([](int32 A, int32 B) { return A > B; });
			const int32 Length = Field.End - Field.Begin;
			NewText = Node.Text;
			for (const int32 Begin : Begins)
			{
				NewText = NewText.Left(Begin) + NewValue + NewText.Mid(Begin + Length, NewText.Len() - Begin - Length);
			}
		}
		else
		{
			NewText = Node.Text.Left(Field.Begin) + Field.InsertPrefix + NewValue + Field.InsertSuffix + Node.Text.Mid(Field.Begin, Node.Text.Len() - Field.Begin);
		}

		// Clearing the first field (`_x = 5` to `= 5`) would leave a space in front.
		NewText = Trimmed(NewText);

		if (Node.Kind == EBangoGraphNodeKind::WaitUntil)
		{
			// A timeout's IgnoreHold goes with the hold it's about: taking the hold away takes it too.
			const FBangoWaitUntilText Parts = SplitWaitUntilText(NewText);
			if (Parts.bIgnoreHold && !Parts.bHold)
			{
				NewText = Trimmed(NewText.Left(Parts.SecondsEnd));
			}
		}

		EBangoGraphNodeKind NewKind = Node.Kind;
		if (IsStatementKind(Node.Kind) && !GetStatementKind(NewText, NewKind))
		{
			NewKind = Node.Kind; // ValidateNodeText explains what's wrong
		}
		FString Problem;
		if (!ValidateNodeText(NewKind, bInFunctionGraph, NewText, Problem))
		{
			const bool bClearingMiddle = NewValue.IsEmpty() && Field.OuterBegin == Field.Begin && Field.bOptional;
			OutError = bClearingMiddle
				? FString(TEXT("Only the last value can be removed. Remove the ones after it first."))
				: FString::Printf(TEXT("%s The node would read: %s"), *Problem, *NewText);
			return false;
		}

		Node.Text = NewText;
		Node.Kind = NewKind;
		return true;
	}

	int32 FindFieldAt(const FBangoNodeLayout& Layout, int32 Offset)
	{
		for (int32 i = 0; i < Layout.Fields.Num(); ++i)
		{
			const FBangoNodeField& Field = Layout.Fields[i];
			if (Field.bPresent && Offset >= Field.Begin && Offset < Field.End)
			{
				return i;
			}
		}
		// An error where an empty field goes (`if ()`, a new node not filled in yet) belongs to that field.
		for (int32 i = 0; i < Layout.Fields.Num(); ++i)
		{
			if (!Layout.Fields[i].bPresent && Layout.Fields[i].bHasValue && Offset == Layout.Fields[i].Begin)
			{
				return i;
			}
		}
		// An error right at the end of a field (like a missing ')' after it) belongs to that field too.
		for (int32 i = 0; i < Layout.Fields.Num(); ++i)
		{
			if (Layout.Fields[i].bPresent && Offset == Layout.Fields[i].End)
			{
				return i;
			}
		}
		return INDEX_NONE;
	}

	bool FindErrorPlace(const FBangoGraphDocument& Document, const FString& WrittenText, const FBangoCompileError& Error, FBangoErrorPlace& OutPlace)
	{
		OutPlace = FBangoErrorPlace();
		if (Error.NodeID < 0)
		{
			return false;
		}

		bool bFound = false;
		for (int32 Graph = INDEX_NONE; Graph < Document.Functions.Num() && !bFound; ++Graph)
		{
			const FBangoGraph* Nodes = BangoGraphEditPrivate::GraphAt(Document, Graph);
			for (int32 i = 0; Nodes && i < Nodes->Nodes.Num(); ++i)
			{
				// NodeID 0 is the main graph's entry; function entries also use 0 but never get errors with that ID.
				const bool bMatch = Error.NodeID == 0 ? (Graph == INDEX_NONE && i == 0) : Nodes->Nodes[i].NodeID == Error.NodeID;
				if (bMatch)
				{
					OutPlace.Graph = Graph;
					OutPlace.Node = i;
					bFound = true;
					break;
				}
			}
		}
		if (!bFound)
		{
			return false;
		}

		// Find the node's text on the error's line to turn the column into an offset in the node's text.
		const FBangoGraphNode& Node = BangoGraphEditPrivate::GraphAt(Document, OutPlace.Graph)->Nodes[OutPlace.Node];
		int32 LineNumber = 1;
		int32 LineStart = 0;
		for (int32 i = 0; i < WrittenText.Len() && LineNumber < Error.Line; ++i)
		{
			if (WrittenText[i] == TEXT('\n'))
			{
				++LineNumber;
				LineStart = i + 1;
			}
		}
		if (LineNumber != Error.Line)
		{
			return true;
		}
		if (Node.Text.IsEmpty())
		{
			// A node with no text yet (like a new If): the error is about what's missing, which goes at the start.
			OutPlace.Offset = 0;
			return true;
		}
		int32 LineEnd = LineStart;
		while (LineEnd < WrittenText.Len() && WrittenText[LineEnd] != TEXT('\n'))
		{
			++LineEnd;
		}
		const FString Line = WrittenText.Mid(LineStart, LineEnd - LineStart);
		const auto IsEntryLine = [](const FString& Trimmed)
		{
			// `01 ID:000056 ...`, maybe disabled: `/* 01 ID:...`
			const FString Line = Trimmed.StartsWith(TEXT("/*"), ESearchCase::CaseSensitive) ? Trimmed.Mid(2).TrimStart() : Trimmed;
			return Line.Len() > 0 && Line[0] >= TEXT('0') && Line[0] <= TEXT('9');
		};
		if (Node.Kind == EBangoGraphNodeKind::BlockCall && Node.bEntries && IsEntryLine(Line.TrimStart()))
		{
			// An entry line: which entry it is, counting the entry lines at its indent back up to the command's '{'.
			const int32 Indent = Line.Len() - Line.TrimStart().Len();
			int32 EntryIndex = 0;
			int32 End = LineStart - 1; // the '\n' before this line
			while (End > 0)
			{
				int32 Start = End;
				while (Start > 0 && WrittenText[Start - 1] != TEXT('\n'))
				{
					--Start;
				}
				const FString Above = WrittenText.Mid(Start, End - Start);
				const FString Trimmed = Above.TrimStart();
				const int32 AboveIndent = Above.Len() - Trimmed.Len();
				if (!Trimmed.IsEmpty() && AboveIndent < Indent)
				{
					break;
				}
				if (AboveIndent == Indent && IsEntryLine(Trimmed))
				{
					++EntryIndex;
				}
				End = Start - 1;
			}
			if (Node.CaseValues.IsValidIndex(EntryIndex))
			{
				OutPlace.Case = EntryIndex;
				// Into its condition: after ` if (` (as the graph editor writes the line).
				const int32 IfAt = Line.Find(TEXT(" if ("), ESearchCase::CaseSensitive);
				const int32 Offset = Error.Column - 1 - (IfAt + 5);
				if (IfAt != INDEX_NONE && Offset >= 0 && Offset <= Node.CaseValues[EntryIndex].Len())
				{
					OutPlace.Offset = Offset;
				}
			}
			return true;
		}
		if (Node.Kind == EBangoGraphNodeKind::Switch && Line.TrimStart().StartsWith(TEXT("case "), ESearchCase::CaseSensitive))
		{
			// A case line: which case it is, counting the case lines at its indent back up to the switch's '{'.
			const int32 Indent = Line.Len() - Line.TrimStart().Len();
			int32 CaseIndex = 0;
			int32 End = LineStart - 1; // the '\n' before this line
			while (End > 0)
			{
				int32 Start = End;
				while (Start > 0 && WrittenText[Start - 1] != TEXT('\n'))
				{
					--Start;
				}
				const FString Above = WrittenText.Mid(Start, End - Start);
				const FString Trimmed = Above.TrimStart();
				const int32 AboveIndent = Above.Len() - Trimmed.Len();
				if (!Trimmed.IsEmpty() && AboveIndent < Indent)
				{
					break;
				}
				if (AboveIndent == Indent && Trimmed.StartsWith(TEXT("case "), ESearchCase::CaseSensitive))
				{
					++CaseIndex;
				}
				End = Start - 1;
			}
			if (Node.CaseValues.IsValidIndex(CaseIndex))
			{
				OutPlace.Case = CaseIndex;
				const int32 ValuesAt = Indent + 5; // after `case `
				const int32 Offset = Error.Column - 1 - ValuesAt;
				if (Offset >= 0 && Offset <= Node.CaseValues[CaseIndex].Len())
				{
					OutPlace.Offset = Offset;
				}
			}
			return true;
		}
		const int32 TextAt = Line.Find(*Node.Text, ESearchCase::CaseSensitive);
		if (TextAt != INDEX_NONE)
		{
			const int32 Offset = Error.Column - 1 - TextAt;
			if (Offset >= 0 && Offset <= Node.Text.Len())
			{
				OutPlace.Offset = Offset;
			}
		}
		return true;
	}

	namespace GraphEditPrivate
	{
		/** Where each line of Text starts, so token locations (line, column) can be turned into offsets. */
		static TArray<int32> GetLineStarts(const FString& Text)
		{
			TArray<int32> Starts;
			Starts.Add(0);
			for (int32 i = 0; i < Text.Len(); ++i)
			{
				if (Text[i] == TEXT('\n'))
				{
					Starts.Add(i + 1);
				}
			}
			return Starts;
		}

		static int32 TokenBegin(const TArray<int32>& LineStarts, const FBangoToken& Token)
		{
			return LineStarts.IsValidIndex(Token.Loc.Line - 1) ? LineStarts[Token.Loc.Line - 1] + Token.Loc.Column - 1 : INDEX_NONE;
		}

		static int32 TokenEnd(const TArray<int32>& LineStarts, const FBangoToken& Token)
		{
			return LineStarts.IsValidIndex(Token.Loc.Line - 1) ? LineStarts[Token.Loc.Line - 1] + Token.EndColumn - 1 : INDEX_NONE;
		}

		/** The tokens of an entry text's parameter list: [OutFirst, OutEnd), and the offsets where the list starts and ends. */
		static bool FindParamList(const FString& EntryText, bool bInFunctionGraph, const FBangoLexResult& Lexed, const TArray<int32>& LineStarts,
			int32& OutFirst, int32& OutEnd, int32& OutBegin, int32& OutFinish)
		{
			const int32 NumTokens = Lexed.Tokens.Num() - 1; // without EndOfFile
			if (!bInFunctionGraph)
			{
				OutFirst = 0;
				OutEnd = NumTokens;
				OutBegin = 0;
				OutFinish = EntryText.Len();
				return true;
			}
			int32 Open = INDEX_NONE;
			for (int32 i = 0; i < NumTokens && Open == INDEX_NONE; ++i)
			{
				if (Lexed.Tokens[i].Kind == EBangoTokenKind::LParen)
				{
					Open = i;
				}
			}
			if (Open == INDEX_NONE)
			{
				return false;
			}
			int32 Depth = 0;
			for (int32 i = Open; i < NumTokens; ++i)
			{
				const EBangoTokenKind Kind = Lexed.Tokens[i].Kind;
				if (Kind == EBangoTokenKind::LParen || Kind == EBangoTokenKind::LBracket)
				{
					++Depth;
				}
				else if ((Kind == EBangoTokenKind::RParen || Kind == EBangoTokenKind::RBracket) && --Depth == 0)
				{
					OutFirst = Open + 1;
					OutEnd = i;
					OutBegin = TokenEnd(LineStarts, Lexed.Tokens[Open]);
					OutFinish = TokenBegin(LineStarts, Lexed.Tokens[i]);
					return true;
				}
			}
			return false;
		}

		static FString JoinParams(const TArray<FBangoEntryParam>& Params)
		{
			FString Result;
			for (int32 i = 0; i < Params.Num(); ++i)
			{
				if (i > 0)
				{
					Result += TEXT(", ");
				}
				Result += Params[i].Type.TrimStartAndEnd() + TEXT(" ") + Params[i].Name.TrimStartAndEnd();
				if (Params[i].bHasDefault)
				{
					Result += TEXT(" = ") + Params[i].Default.TrimStartAndEnd();
				}
			}
			return Result;
		}
	}

	bool RenameVariableInText(FString& Text, const FString& OldName, const FString& NewName)
	{
		FBangoLexResult Lexed;
		FBangoCompileError Error;
		if (OldName.IsEmpty() || OldName == NewName || !Bango::Lex(Text, Lexed, Error))
		{
			return false;
		}
		const TArray<int32> LineStarts = GraphEditPrivate::GetLineStarts(Text);
		// From the last token back, so the earlier ones' offsets stay right.
		bool bChanged = false;
		for (int32 i = Lexed.Tokens.Num() - 1; i >= 0; --i)
		{
			const FBangoToken& Token = Lexed.Tokens[i];
			if (Token.Kind == EBangoTokenKind::Identifier && Token.Text.Equals(OldName, ESearchCase::CaseSensitive)
				&& (i == 0 || Lexed.Tokens[i - 1].Kind != EBangoTokenKind::Dot)
				&& (i + 1 >= Lexed.Tokens.Num() || Lexed.Tokens[i + 1].Kind != EBangoTokenKind::LParen))
			{
				const int32 Begin = GraphEditPrivate::TokenBegin(LineStarts, Token);
				const int32 End = GraphEditPrivate::TokenEnd(LineStarts, Token);
				if (Begin >= 0 && End >= Begin && End <= Text.Len())
				{
					Text = Text.Left(Begin) + NewName + Text.Mid(End, Text.Len() - End);
					bChanged = true;
				}
			}
		}
		return bChanged;
	}

	namespace GraphEditPrivate
	{
		static bool IsFixedValueExpr(const FBangoExpr& Expr)
		{
			if (Expr.Kind == EBangoExprKind::Literal)
			{
				return true;
			}
			if (const FBangoUnaryExpr* Unary = Expr.As<FBangoUnaryExpr>())
			{
				const FBangoLiteralExpr* Operand = Unary->Operand.IsValid() ? Unary->Operand->As<FBangoLiteralExpr>() : nullptr;
				return Unary->Op == EBangoUnaryOp::Negate && Operand
					&& (Operand->LiteralKind == EBangoLiteralKind::Int || Operand->LiteralKind == EBangoLiteralKind::Double);
			}
			if (const FBangoArrayLiteralExpr* ArrayExpr = Expr.As<FBangoArrayLiteralExpr>())
			{
				for (const FBangoExprPtr& Element : ArrayExpr->Elements)
				{
					if (!Element.IsValid() || !IsFixedValueExpr(*Element))
					{
						return false;
					}
				}
				return true;
			}
			return false;
		}
	}

	bool CheckDeclValue(const FString& Type, const FString& Value, FString& OutError)
	{
		if (BangoGraphEditPrivate::HasLineBreak(Value))
		{
			OutError = TEXT("A starting value is one line.");
			return false;
		}
		FBangoScript Script;
		FBangoCompileError Error;
		const FString Source = FString::Printf(TEXT("%s _value = %s;"), *Type, *Value);
		if (!ParseScript(Source, TEXT("value"), Script, Error) || Script.TopLevel.Num() != 1 || Script.Functions.Num() != 0)
		{
			OutError = Error.Message.IsEmpty() ? FString(TEXT("This doesn't read as a value.")) : Error.Message;
			return false;
		}
		const FBangoVarDeclStmt* Decl = Script.TopLevel[0]->As<FBangoVarDeclStmt>();
		if (!Decl || !Decl->Init.IsValid() || Decl->Init->Kind == EBangoExprKind::Empty)
		{
			OutError = TEXT("This doesn't read as a value.");
			return false;
		}
		if (!GraphEditPrivate::IsFixedValueExpr(*Decl->Init))
		{
			OutError = TEXT("A starting value must be a fixed value: a number, a string, true, false, nil, a Bango ID like @john, a text, or an array of those. Set anything else in the code, with a Set node.");
			return false;
		}
		return true;
	}

	bool ReadEntryParams(const FString& EntryText, bool bInFunctionGraph, TArray<FBangoEntryParam>& OutParams)
	{
		OutParams.Reset();
		FBangoLexResult Lexed;
		FBangoCompileError Error;
		if (!Bango::Lex(EntryText, Lexed, Error))
		{
			return false;
		}
		const TArray<int32> LineStarts = GraphEditPrivate::GetLineStarts(EntryText);
		int32 First = 0, End = 0, Begin = 0, Finish = 0;
		if (!GraphEditPrivate::FindParamList(EntryText, bInFunctionGraph, Lexed, LineStarts, First, End, Begin, Finish))
		{
			return false;
		}

		// Split at the commas that aren't inside a default's brackets.
		TArray<TPair<int32, int32>> Parts;
		int32 PartStart = First;
		int32 Depth = 0;
		for (int32 i = First; i <= End; ++i)
		{
			const EBangoTokenKind Kind = i < End ? Lexed.Tokens[i].Kind : EBangoTokenKind::Comma;
			if (Kind == EBangoTokenKind::LParen || Kind == EBangoTokenKind::LBracket)
			{
				++Depth;
			}
			else if (Kind == EBangoTokenKind::RParen || Kind == EBangoTokenKind::RBracket)
			{
				--Depth;
			}
			else if (Kind == EBangoTokenKind::Comma && Depth == 0)
			{
				Parts.Add(TPair<int32, int32>(PartStart, i));
				PartStart = i + 1;
			}
		}
		if (Parts.Num() == 1 && Parts[0].Key == Parts[0].Value)
		{
			return true; // no parameters
		}

		for (const TPair<int32, int32>& Part : Parts)
		{
			int32 Assign = Part.Value;
			for (int32 i = Part.Key; i < Part.Value; ++i)
			{
				if (Lexed.Tokens[i].Kind == EBangoTokenKind::Assign)
				{
					Assign = i;
					break;
				}
			}
			const int32 NameToken = Assign - 1;
			if (NameToken <= Part.Key || Lexed.Tokens[NameToken].Kind != EBangoTokenKind::Identifier)
			{
				OutParams.Reset();
				return false; // a parameter needs a type and a name
			}
			FBangoEntryParam& Param = OutParams.AddDefaulted_GetRef();
			const int32 TypeBegin = GraphEditPrivate::TokenBegin(LineStarts, Lexed.Tokens[Part.Key]);
			const int32 NameBegin = GraphEditPrivate::TokenBegin(LineStarts, Lexed.Tokens[NameToken]);
			Param.Type = EntryText.Mid(TypeBegin, NameBegin - TypeBegin).TrimStartAndEnd();
			Param.Name = Lexed.Tokens[NameToken].Text;
			if (Assign < Part.Value)
			{
				Param.bHasDefault = true;
				if (Assign + 1 < Part.Value)
				{
					const int32 DefaultBegin = GraphEditPrivate::TokenBegin(LineStarts, Lexed.Tokens[Assign + 1]);
					const int32 DefaultEnd = GraphEditPrivate::TokenEnd(LineStarts, Lexed.Tokens[Part.Value - 1]);
					Param.Default = EntryText.Mid(DefaultBegin, DefaultEnd - DefaultBegin).TrimStartAndEnd();
				}
			}
		}
		return true;
	}

	bool WriteEntryParams(const FString& EntryText, bool bInFunctionGraph, const TArray<FBangoEntryParam>& Params, FString& OutText, FString& OutError)
	{
		FBangoLexResult Lexed;
		FBangoCompileError Error;
		if (!Bango::Lex(EntryText, Lexed, Error))
		{
			OutError = Error.Message;
			return false;
		}
		const TArray<int32> LineStarts = GraphEditPrivate::GetLineStarts(EntryText);
		int32 First = 0, End = 0, Begin = 0, Finish = 0;
		if (!GraphEditPrivate::FindParamList(EntryText, bInFunctionGraph, Lexed, LineStarts, First, End, Begin, Finish))
		{
			OutError = TEXT("The entry node's text has no parameter list.");
			return false;
		}
		const FString Text = EntryText.Left(Begin) + GraphEditPrivate::JoinParams(Params) + EntryText.Mid(Finish, EntryText.Len() - Finish);
		if (!ValidateNodeText(EBangoGraphNodeKind::Entry, bInFunctionGraph, Text, OutError))
		{
			return false;
		}
		OutText = Text;
		return true;
	}

	bool RenameFunctionInText(FString& Text, const FString& OldName, const FString& NewName)
	{
		FBangoLexResult Lexed;
		FBangoCompileError Error;
		if (OldName.IsEmpty() || !Bango::Lex(Text, Lexed, Error))
		{
			return false;
		}
		// From the last token back, so the earlier ones' columns stay right.
		bool bChanged = false;
		for (int32 i = Lexed.Tokens.Num() - 2; i >= 0; --i)
		{
			const FBangoToken& Token = Lexed.Tokens[i];
			if (Token.Kind == EBangoTokenKind::Identifier && Token.Text.Equals(OldName, ESearchCase::CaseSensitive)
				&& Lexed.Tokens[i + 1].Kind == EBangoTokenKind::LParen && Token.Loc.Line == 1)
			{
				const int32 Begin = Token.Loc.Column - 1;
				const int32 End = Token.EndColumn - 1;
				Text = Text.Left(Begin) + NewName + Text.Mid(End, Text.Len() - End);
				bChanged = true;
			}
		}
		return bChanged;
	}

	int64 GetNextNodeID(const FBangoGraphDocument& Document)
	{
		int64 Max = 0;
		auto Scan = [&Max](const FBangoGraph& Graph)
		{
			for (const FBangoGraphNode& Node : Graph.Nodes)
			{
				Max = Node.NodeID > Max ? Node.NodeID : Max;
			}
		};
		Scan(Document.Main);
		for (const FBangoGraph& Function : Document.Functions)
		{
			Scan(Function);
		}
		return Max + 1;
	}

	void GetNodeWarnings(const FBangoNodeLayout& Layout, TArray<FBangoFieldWarning>& OutWarnings)
	{
		OutWarnings.Reset();
		for (int32 i = 0; i < Layout.Fields.Num(); ++i)
		{
			const FBangoNodeField& Field = Layout.Fields[i];
			if (!Field.bPlaceholder)
			{
				continue;
			}
			if (!Field.bPresent)
			{
				FBangoFieldWarning& Warning = OutWarnings.AddDefaulted_GetRef();
				Warning.Field = i;
				Warning.Message = FString::Printf(TEXT("%s has no value. It will be saved as nil, so the text shows \"nil\" there."), *Field.Label);
			}
			else if (Field.Text.TrimStartAndEnd().Equals(TEXT("nil"), ESearchCase::CaseSensitive))
			{
				FBangoFieldWarning& Warning = OutWarnings.AddDefaulted_GetRef();
				Warning.Field = i;
				Warning.Message = FString::Printf(TEXT("%s is nil, so the text shows \"nil\" there."), *Field.Label);
			}
		}
	}

	bool FillMissingPlaceholders(FBangoGraphNode& Node, bool bInFunctionGraph, const FBangoNodeLayoutContext& Context)
	{
		if (!Node.Text.Contains(TEXT("{")))
		{
			return false; // no placeholders ({0}, in a string or a text): skip the layout
		}
		bool bChanged = false;
		// One value at a time, since each one is added after the last.
		for (int32 Guard = 0; Guard < 64; ++Guard)
		{
			const FBangoNodeLayout Layout = GetNodeLayout(Node, bInFunctionGraph, Context);
			int32 Missing = INDEX_NONE;
			for (int32 i = 0; i < Layout.Fields.Num(); ++i)
			{
				if (Layout.Fields[i].bPlaceholder && !Layout.Fields[i].bPresent)
				{
					Missing = i;
					break;
				}
			}
			FString Error;
			if (Missing == INDEX_NONE || !SetNodeField(Node, bInFunctionGraph, Context, Missing, TEXT("nil"), Error))
			{
				break;
			}
			bChanged = true;
		}
		return bChanged;
	}

	bool FillMissingPlaceholders(FBangoGraphDocument& Document, const FBangoNodeLayoutContext& Context)
	{
		bool bChanged = false;
		auto FillGraph = [&](FBangoGraph& Graph)
		{
			for (FBangoGraphNode& Node : Graph.Nodes)
			{
				bChanged |= FillMissingPlaceholders(Node, Graph.bIsFunction, Context);
			}
		};
		FillGraph(Document.Main);
		for (FBangoGraph& Function : Document.Functions)
		{
			FillGraph(Function);
		}
		return bChanged;
	}

	bool IsTextField(const FBangoNodeField& Field)
	{
		return Field.bHasValue && (Field.TypeHint.Equals(TEXT("string"), ESearchCase::CaseSensitive) || IsLocalizedTextField(Field));
	}

	bool IsLocalizedTextField(const FBangoNodeField& Field)
	{
		return Field.bHasValue && Field.TypeHint.Equals(TEXT("text"), ESearchCase::CaseSensitive);
	}

	bool TryGetStringLiteral(const FString& Text, FString& OutValue)
	{
		FBangoLexResult Lexed;
		FBangoCompileError Error;
		if (!Lex(Text, Lexed, Error) || Lexed.Tokens.Num() != 2 || Lexed.Tokens[0].Kind != EBangoTokenKind::StringLiteral
			|| Lexed.Comments.Num() > 0 || Lexed.MetadataLines.Num() > 0)
		{
			return false;
		}
		OutValue = Lexed.Tokens[0].Text;
		return true;
	}

	FString MakeStringLiteral(const FString& Value)
	{
		FString Out = TEXT("\"");
		for (int32 i = 0; i < Value.Len(); ++i)
		{
			const TCHAR C = Value[i];
			switch (C)
			{
			case TEXT('"'):  Out += TEXT("\\\""); break;
			case TEXT('\\'): Out += TEXT("\\\\"); break;
			case TEXT('\n'): Out += TEXT("\\n"); break;
			case TEXT('\t'): Out += TEXT("\\t"); break;
			default:         Out.AppendChar(C); break;
			}
		}
		Out += TEXT("\"");
		return Out;
	}

	FString StringToTypedText(const FString& Value)
	{
		FString Out;
		for (int32 i = 0; i < Value.Len(); ++i)
		{
			const TCHAR C = Value[i];
			const TCHAR Next = i + 1 < Value.Len() ? Value[i + 1] : TEXT('\0');
			if (C == TEXT('\n'))
			{
				Out += TEXT("\\n");
			}
			else if (C == TEXT('\t'))
			{
				Out += TEXT("\\t");
			}
			else if (C == TEXT('\\'))
			{
				// Only doubled where a single one would read as an escape (TypedTextToString's rules).
				const bool bWouldEscape = Next == TEXT('n') || Next == TEXT('t') || Next == TEXT('\\') || Next == TEXT('"')
					|| Next == TEXT('\n') || Next == TEXT('\t') || (i == 0 && Next == TEXT('='));
				Out += bWouldEscape ? TEXT("\\\\") : TEXT("\\");
			}
			else if (i == 0 && C == TEXT('='))
			{
				Out += TEXT("\\="); // a leading = would mean an expression
			}
			else
			{
				Out.AppendChar(C);
			}
		}
		return Out;
	}

	FString TypedTextToString(const FString& Typed)
	{
		FString Out;
		int32 i = 0;
		if (Typed.Len() >= 2 && Typed[0] == TEXT('\\') && Typed[1] == TEXT('='))
		{
			Out.AppendChar(TEXT('='));
			i = 2;
		}
		for (; i < Typed.Len(); ++i)
		{
			const TCHAR C = Typed[i];
			const TCHAR Next = i + 1 < Typed.Len() ? Typed[i + 1] : TEXT('\0');
			if (C == TEXT('\\'))
			{
				switch (Next)
				{
				case TEXT('n'):  Out.AppendChar(TEXT('\n')); ++i; continue;
				case TEXT('t'):  Out.AppendChar(TEXT('\t')); ++i; continue;
				case TEXT('\\'): Out.AppendChar(TEXT('\\')); ++i; continue;
				case TEXT('"'):  Out.AppendChar(TEXT('"')); ++i; continue;
				default: break; // any other backslash is just a backslash
				}
			}
			Out.AppendChar(C);
		}
		return Out;
	}

	FString GetFieldEditText(const FBangoNodeField& Field)
	{
		if (!IsTextField(Field))
		{
			return Field.Text;
		}
		if (!Field.bPresent)
		{
			return FString();
		}
		FString Value;
		FBangoTextLiteral Literal;
		if (IsLocalizedTextField(Field) && ParseTextLiteral(Field.Text, Literal))
		{
			return StringToTypedText(Literal.Source);
		}
		return TryGetStringLiteral(Field.Text, Value) && !IsLocalizedTextField(Field) ? StringToTypedText(Value) : FString(TEXT("=")) + Field.Text;
	}

	FString GetFieldDisplayText(const FBangoNodeField& Field)
	{
		if (!IsTextField(Field) || !Field.bPresent)
		{
			return Field.Text;
		}
		FString Value;
		FBangoTextLiteral Literal;
		if (IsLocalizedTextField(Field) && ParseTextLiteral(Field.Text, Literal))
		{
			return Literal.Source;
		}
		return TryGetStringLiteral(Field.Text, Value) && !IsLocalizedTextField(Field) ? Value : FString(TEXT("=")) + Field.Text;
	}

	FString GetFieldValueFromTyped(const FBangoNodeField& Field, const FString& Typed)
	{
		if (!IsTextField(Field))
		{
			return Typed;
		}
		if (Typed.StartsWith(TEXT("="), ESearchCase::CaseSensitive))
		{
			return Typed.Mid(1, Typed.Len() - 1); // an expression, as written
		}
		if (Typed.IsEmpty() && Field.bOptional)
		{
			return FString(); // clears it; `=""` gives an empty text
		}
		if (IsLocalizedTextField(Field))
		{
			// The same text with new words: its namespace, key and notes stay. A new text gets a new key.
			FBangoTextLiteral Literal;
			if (!Field.bPresent || !ParseTextLiteral(Field.Text, Literal))
			{
				Literal = FBangoTextLiteral();
				Literal.Key = MakeTextKey();
			}
			Literal.Source = TypedTextToString(Typed);
			return MakeTextLiteral(Literal);
		}
		return MakeStringLiteral(TypedTextToString(Typed));
	}


	// ---- Globals declared below the top of the file (HoistLateGlobals) ----

	namespace HoistPrivate
	{
		/** Every global declaration in Block (and its blocks), from index From on, but those that set it (`global bool b = true;`, code). */
		static void CollectGlobalDecls(const FBangoBlock& Block, int32 From, TArray<const FBangoVarDeclStmt*>& Out)
		{
			for (int32 i = From; i < Block.Num(); ++i)
			{
				const FBangoStmt& Stmt = *Block[i];
				if (const FBangoVarDeclStmt* Decl = Stmt.As<FBangoVarDeclStmt>())
				{
					if (Decl->bGlobal && !Decl->IsGlobalAssignment())
					{
						Out.Add(Decl);
					}
				}
				else if (const FBangoIfStmt* If = Stmt.As<FBangoIfStmt>())
				{
					CollectGlobalDecls(If->Then, 0, Out);
					CollectGlobalDecls(If->Else, 0, Out);
				}
				else if (const FBangoWhileStmt* While = Stmt.As<FBangoWhileStmt>())
				{
					CollectGlobalDecls(While->Body, 0, Out);
				}
				else if (const FBangoForStmt* For = Stmt.As<FBangoForStmt>())
				{
					CollectGlobalDecls(For->Body, 0, Out);
				}
				else if (const FBangoForEachStmt* ForEach = Stmt.As<FBangoForEachStmt>())
				{
					CollectGlobalDecls(ForEach->Body, 0, Out);
				}
				else if (const FBangoSequenceStmt* Sequence = Stmt.As<FBangoSequenceStmt>())
				{
					for (const FBangoBlock& SequenceBlock : Sequence->Blocks)
					{
						CollectGlobalDecls(SequenceBlock, 0, Out);
					}
				}
				else if (const FBangoSpawnStmt* Spawn = Stmt.As<FBangoSpawnStmt>())
				{
					CollectGlobalDecls(Spawn->Body, 0, Out);
				}
				else if (const FBangoBlockCallStmt* BlockCall = Stmt.As<FBangoBlockCallStmt>())
				{
					for (const FBangoEntry& Entry : BlockCall->Entries)
					{
						CollectGlobalDecls(Entry.Body, 0, Out);
					}
					CollectGlobalDecls(BlockCall->Body, 0, Out);
				}
				else if (const FBangoWaitUntilStmt* Wait = Stmt.As<FBangoWaitUntilStmt>())
				{
					CollectGlobalDecls(Wait->TimeoutBlock, 0, Out);
				}
				else if (const FBangoSwitchStmt* Switch = Stmt.As<FBangoSwitchStmt>())
				{
					for (const FBangoSwitchCase& Case : Switch->Cases)
					{
						CollectGlobalDecls(Case.Body, 0, Out);
					}
					CollectGlobalDecls(Switch->Default, 0, Out);
				}
			}
		}

		/** Where the statement starting at Start ends: just after its ';' (not one in a string). INDEX_NONE if there's none on the line. */
		static int32 FindStatementEnd(const FString& Line, int32 Start)
		{
			bool bInString = false;
			for (int32 i = Start; i < Line.Len(); ++i)
			{
				const TCHAR C = Line[i];
				if (bInString)
				{
					if (C == TEXT('\\'))
					{
						++i;
					}
					else if (C == TEXT('"'))
					{
						bInString = false;
					}
				}
				else if (C == TEXT('"'))
				{
					bInString = true;
				}
				else if (C == TEXT(';'))
				{
					return i + 1;
				}
				else if (C == TEXT('/') && i + 1 < Line.Len() && Line[i + 1] == TEXT('/'))
				{
					return INDEX_NONE;
				}
			}
			return INDEX_NONE;
		}

		/** Where the value starts in `global type name = value;` (just after the '='), or INDEX_NONE. */
		static int32 FindInitStart(const FString& Line, int32 Start, int32 End, const FString& Name)
		{
			// The name comes right after the type, so its first appearance from Start is the one being declared.
			for (int32 At = Start; At + Name.Len() <= End; ++At)
			{
				if (Line.Mid(At, Name.Len()) == Name)
				{
					for (int32 Eq = At + Name.Len(); Eq < End; ++Eq)
					{
						if (Line[Eq] == TEXT('='))
						{
							return Eq + 1;
						}
					}
					return INDEX_NONE;
				}
			}
			return INDEX_NONE;
		}
	}

	bool HoistLateGlobals(const FString& Source, FString& OutSource, FBangoCompileError& OutError)
	{
		using namespace HoistPrivate;
		OutSource = Source;
		FBangoScript Script;
		FBangoCompileError ParseError;
		if (!ParseScript(Source, TEXT("text"), Script, ParseError))
		{
			return true; // nothing to do here: reading the text reports the error
		}

		// The globals already at the top: the main graph's leading global declarations (after its inputs line, and any
		// reroutes among them), before its script variables and code.
		const FBangoBlock& Top = Script.TopLevel;
		TBangoNameMap<FBangoType> TopGlobals;
		int32 FirstLate = 0;
		int32 AnchorLine = 0; // the moved declarations go after the last top global, or above what comes first after them
		bool bAfterAnchor = true;
		while (FirstLate < Top.Num())
		{
			const FBangoStmt& Stmt = *Top[FirstLate];
			const FBangoVarDeclStmt* Decl = Stmt.As<FBangoVarDeclStmt>();
			if (Decl && Decl->bGlobal && !Decl->IsGlobalAssignment())
			{
				TopGlobals.Add(Decl->Name, Decl->Type);
				AnchorLine = Decl->Loc.Line;
			}
			else if (Stmt.Kind != EBangoStmtKind::Params && Stmt.Kind != EBangoStmtKind::Reroute)
			{
				break;
			}
			++FirstLate;
		}
		TArray<const FBangoVarDeclStmt*> Late;
		CollectGlobalDecls(Top, FirstLate, Late);
		for (const TUniquePtr<FBangoFunction>& Function : Script.Functions)
		{
			CollectGlobalDecls(Function->Body, 0, Late);
		}
		if (Late.Num() == 0)
		{
			return true;
		}

		// The lines, each without its line break (kept apart, so the text keeps its own).
		TArray<FString> Lines;
		TArray<FString> Breaks;
		{
			int32 Start = 0;
			for (int32 i = 0; i <= Source.Len(); ++i)
			{
				if (i == Source.Len() || Source[i] == TEXT('\n'))
				{
					FString Line = Source.Mid(Start, i - Start);
					FString Break = i < Source.Len() ? FString(TEXT("\n")) : FString();
					if (Line.Len() > 0 && Line[Line.Len() - 1] == TEXT('\r'))
					{
						Line = Line.Left(Line.Len() - 1);
						Break = FString(TEXT("\r")) + Break;
					}
					Lines.Add(Line);
					Breaks.Add(Break);
					Start = i + 1;
				}
			}
		}

		if (AnchorLine == 0)
		{
			// No globals at the top yet: above the first thing after the inputs line (a script variable, code, or a function).
			int32 FirstLine = FirstLate < Top.Num() ? Top[FirstLate]->Loc.Line : MAX_int32;
			for (const TUniquePtr<FBangoFunction>& Function : Script.Functions)
			{
				FirstLine = FMath::Min(FirstLine, Function->Loc.Line);
			}
			AnchorLine = FirstLine == MAX_int32 ? Lines.Num() : FirstLine;
			bAfterAnchor = false;
		}
		int32 AnchorIndex = AnchorLine - 1;
		if (!bAfterAnchor)
		{
			// Above that line's comment lines too, so they stay its comment bubble. (Comment lines that run up to the top of
			// the file are its description: then the declarations go just above the line.)
			int32 Above = AnchorIndex;
			while (Above > 0 && Lines.IsValidIndex(Above - 1))
			{
				const FString Prev = Lines[Above - 1].TrimStartAndEnd();
				if (!Prev.StartsWith(TEXT("//"), ESearchCase::CaseSensitive) || Prev.StartsWith(TEXT("//@"), ESearchCase::CaseSensitive) || Prev.StartsWith(TEXT("//~"), ESearchCase::CaseSensitive) || Bango::IsSectionHeadingComment(Prev.Mid(2, Prev.Len() - 2)))
				{
					break;
				}
				--Above;
			}
			if (Above > 0)
			{
				AnchorIndex = Above;
			}
		}
		int32 InsertIndex = bAfterAnchor ? AnchorIndex + 1 : AnchorIndex;
		InsertIndex = InsertIndex < 0 ? 0 : (InsertIndex > Lines.Num() ? Lines.Num() : InsertIndex);

		TArray<bool> Keep;
		Keep.Init(true, Lines.Num());
		TArray<FString> Inserted; // the moved declarations, in order, at InsertIndex
		bool bChanged = false;
		for (const FBangoVarDeclStmt* Decl : Late)
		{
			const int32 LineIndex = Decl->Loc.Line - 1;
			if (!Lines.IsValidIndex(LineIndex))
			{
				continue;
			}
			const FBangoType* Existing = TopGlobals.Find(Decl->Name);
			if (Existing && Decl->bDefault)
			{
				continue; // its default would be lost: leave it to the error the text gets
			}
			if (Existing)
			{
				if (*Existing != Decl->Type)
				{
					OutError.Line = Decl->Loc.Line;
					OutError.Column = Decl->Loc.Column;
					OutError.Message = FString::Printf(TEXT("Global '%s' is declared as %s here, but as %s elsewhere in this script."), *Decl->Name, *Decl->Type.ToString(), *Existing->ToString());
					return false;
				}
			}

			const FString& Line = Lines[LineIndex];
			const int32 Start = Decl->Loc.Column - 1;
			const int32 End = FindStatementEnd(Line, Start);
			if (End == INDEX_NONE)
			{
				continue; // not a one-line statement: leave it to the error the text gets anyway
			}
			const FString Before = Line.Left(Start);
			const FString After = Line.Mid(End, Line.Len() - End);
			// With a default (`?= 1`), it's moved with it.
			FString Default;
			if (Decl->bDefault && Decl->Init.IsValid() && Decl->Init->Kind != EBangoExprKind::Empty)
			{
				const int32 InitStart = FindInitStart(Line, Start, End, Decl->Name);
				if (InitStart == INDEX_NONE)
				{
					continue;
				}
				Default = Line.Mid(InitStart, End - 1 - InitStart).TrimStartAndEnd();
			}
			Keep[LineIndex] = !Before.TrimStartAndEnd().IsEmpty() || !After.TrimStartAndEnd().IsEmpty();
			if (Keep[LineIndex])
			{
				Lines[LineIndex] = Before + After;
			}
			if (!TopGlobals.Find(Decl->Name))
			{
				TopGlobals.Add(Decl->Name, Decl->Type);
				const TCHAR* Keyword = Decl->bPersistent ? TEXT("persistent global") : TEXT("global");
				Inserted.Add(Default.IsEmpty() ? FString::Printf(TEXT("%s %s %s;"), Keyword, *Decl->Type.ToString(), *Decl->Name)
					: FString::Printf(TEXT("%s %s %s ?= %s;"), Keyword, *Decl->Type.ToString(), *Decl->Name, *Default));
			}
			bChanged = true;
		}
		if (!bChanged)
		{
			return true;
		}

		FString Out;
		for (int32 i = 0; i <= Lines.Num(); ++i)
		{
			if (i == InsertIndex)
			{
				for (const FString& Declaration : Inserted)
				{
					Out += Declaration;
					Out += TEXT("\n");
				}
			}
			if (i < Lines.Num() && Keep[i])
			{
				Out += Lines[i];
				Out += Breaks[i];
			}
		}
		OutSource = Out;
		return true;
	}

	FString GetNodeCommandName(const FBangoGraphNode& Node)
	{
		if ((Node.Kind != EBangoGraphNodeKind::Call && Node.Kind != EBangoGraphNodeKind::BlockCall) || BangoGraphEditPrivate::HasLineBreak(Node.Text))
		{
			return FString();
		}
		FBangoScript Script;
		FBangoCompileError Error;
		const bool bBlock = Node.Kind == EBangoGraphNodeKind::BlockCall;
		if (!ParseScript(Node.Text + (bBlock ? TEXT("\n{\n}") : TEXT(";")), TEXT("node"), Script, Error) || Script.TopLevel.Num() != 1)
		{
			return FString();
		}
		const FBangoExpr* CallExpr = nullptr;
		if (const FBangoCallStmt* CallStmt = Script.TopLevel[0]->As<FBangoCallStmt>())
		{
			CallExpr = CallStmt->Call.Get();
		}
		else if (const FBangoBlockCallStmt* BlockStmt = Script.TopLevel[0]->As<FBangoBlockCallStmt>())
		{
			CallExpr = BlockStmt->Call.Get();
		}
		const FBangoCallExpr* Call = CallExpr ? CallExpr->As<FBangoCallExpr>() : nullptr;
		return Call && !Call->bReflect ? Call->Name : FString();
	}

	bool CanFoldEntry(const FBangoGraph& Graph, int32 NodeIndex, int32 Entry, const FBangoEntryHold& Hold, TArray<int32>* OutStatements, TArray<int32>* OutReroutes)
	{
		if (OutStatements)
		{
			OutStatements->Reset();
		}
		if (OutReroutes)
		{
			OutReroutes->Reset();
		}
		if (!Graph.Nodes.IsValidIndex(NodeIndex) || (Hold.Commands.IsEmpty() && !Hold.bAnyCommand))
		{
			return false;
		}
		const FBangoGraphNode& Node = Graph.Nodes[NodeIndex];
		if (Node.Kind != EBangoGraphNodeKind::BlockCall || !Node.bEntries || !Node.Branches.IsValidIndex(Entry))
		{
			return false;
		}
		if (Hold.bDefaultHoldsAnything && Node.bEntryDefault && Entry == Node.Branches.Num() - 1)
		{
			return false; // the default is a bypass: ordinary nodes
		}
		TArray<int32> Statements;
		TArray<int32> Reroutes;
		TSet<int32> Seen;
		for (int32 At = Node.Branches[Entry]; At != INDEX_NONE; At = Graph.Nodes[At].Next)
		{
			if (!Graph.Nodes.IsValidIndex(At) || At == 0 || Seen.Contains(At))
			{
				return false;
			}
			Seen.Add(At);
			const FBangoGraphNode& Statement = Graph.Nodes[At];
			if (Statement.Kind == EBangoGraphNodeKind::Reroute)
			{
				Reroutes.Add(At);
				continue;
			}
			// (A Then jump stays on a node: a row's statement has no Then of its own.)
			if ((Statement.Kind != EBangoGraphNodeKind::Call && Statement.Kind != EBangoGraphNodeKind::BlockCall) || Statement.bEntries || !Statement.ThenGoto.IsEmpty() || !Statement.InLabel.IsEmpty() || Statement.bOnce)
			{
				return false;
			}
			const FString Name = GetNodeCommandName(Statement);
			if (Name.IsEmpty() || (!Hold.bAnyCommand && !Hold.Commands.ContainsByPredicate([&Name](const FString& Held) { return Held.Equals(Name, ESearchCase::CaseSensitive); })))
			{
				return false;
			}
			Statements.Add(At);
		}
		if (!Hold.bMany && Statements.Num() > 1)
		{
			return false;
		}
		if (OutStatements)
		{
			*OutStatements = MoveTemp(Statements);
		}
		if (OutReroutes)
		{
			*OutReroutes = MoveTemp(Reroutes);
		}
		return true;
	}

	void FoldEntries(FBangoGraph& Graph, const TFunction<const FBangoEntryHold*(const FBangoGraphNode& Node, int32 Entry)>& HoldFor, TArray<FBangoFoldedNode>& OutFolded)
	{
		OutFolded.Reset();
		TArray<bool> Removed;
		Removed.Init(false, Graph.Nodes.Num());
		struct FPending
		{
			int32 Owner = INDEX_NONE;
			int32 Entry = INDEX_NONE;
			TArray<int32> Statements;
			TArray<int32> Reroutes;
		};
		TArray<FPending> Pending;
		for (int32 Index = 1; Index < Graph.Nodes.Num(); ++Index)
		{
			const FBangoGraphNode& Node = Graph.Nodes[Index];
			if (Node.Kind != EBangoGraphNodeKind::BlockCall || !Node.bEntries)
			{
				continue;
			}
			for (int32 Entry = 0; Entry < Node.Branches.Num(); ++Entry)
			{
				const FBangoEntryHold* Hold = HoldFor(Node, Entry);
				FPending Fold;
				if (Hold && CanFoldEntry(Graph, Index, Entry, *Hold, &Fold.Statements, &Fold.Reroutes))
				{
					Fold.Owner = Index;
					Fold.Entry = Entry;
					for (const int32 At : Fold.Statements)
					{
						Removed[At] = true;
					}
					for (const int32 At : Fold.Reroutes)
					{
						Removed[At] = true;
					}
					Pending.Add(MoveTemp(Fold));
				}
			}
		}
		if (Pending.IsEmpty())
		{
			return;
		}

		// The new index of every node that stays.
		TArray<int32> NewIndex;
		NewIndex.Init(INDEX_NONE, Graph.Nodes.Num());
		int32 Kept = 0;
		for (int32 Index = 0; Index < Graph.Nodes.Num(); ++Index)
		{
			if (!Removed[Index])
			{
				NewIndex[Index] = Kept++;
			}
		}
		const auto Remap = [&NewIndex](int32 At) { return NewIndex.IsValidIndex(At) ? NewIndex[At] : INDEX_NONE; };

		// The statements, with their Body wires renumbered; a reroute's comment goes to the statement after it.
		for (const FPending& Fold : Pending)
		{
			const FBangoGraphNode& Owner = Graph.Nodes[Fold.Owner];
			FBangoFoldedNode* Folded = OutFolded.FindByPredicate([&Owner](const FBangoFoldedNode& Each) { return Each.NodeID == Owner.NodeID; });
			if (!Folded)
			{
				Folded = &OutFolded.AddDefaulted_GetRef();
				Folded->NodeID = Owner.NodeID;
			}
			FBangoFoldedEntry& Entry = Folded->Entries.AddDefaulted_GetRef();
			Entry.Entry = Fold.Entry;
			FString CarriedComment;
			for (int32 At = Owner.Branches[Fold.Entry]; At != INDEX_NONE; At = Graph.Nodes[At].Next)
			{
				const FBangoGraphNode& Node = Graph.Nodes[At];
				if (Node.Kind == EBangoGraphNodeKind::Reroute)
				{
					if (!Node.Comment.IsEmpty())
					{
						CarriedComment = CarriedComment.IsEmpty() ? Node.Comment : CarriedComment + TEXT("\n") + Node.Comment;
					}
					continue;
				}
				FBangoGraphNode Statement = Node;
				Statement.Next = INDEX_NONE;
				for (int32& Branch : Statement.Branches)
				{
					Branch = Remap(Branch);
				}
				if (!CarriedComment.IsEmpty())
				{
					Statement.Comment = Statement.Comment.IsEmpty() ? CarriedComment : CarriedComment + TEXT("\n") + Statement.Comment;
					CarriedComment.Reset();
				}
				Entry.Statements.Add(MoveTemp(Statement));
			}
			if (!CarriedComment.IsEmpty() && Entry.Statements.Num() > 0)
			{
				FString& Last = Entry.Statements.Last().Comment;
				Last = Last.IsEmpty() ? CarriedComment : Last + TEXT("\n") + CarriedComment;
			}
		}

		// The graph without them.
		TArray<FBangoGraphNode> Nodes;
		Nodes.Reserve(Kept);
		for (int32 Index = 0; Index < Graph.Nodes.Num(); ++Index)
		{
			if (Removed[Index])
			{
				continue;
			}
			FBangoGraphNode Node = MoveTemp(Graph.Nodes[Index]);
			Node.Next = Remap(Node.Next);
			for (int32& Branch : Node.Branches)
			{
				Branch = Remap(Branch); // a folded entry's output was its first statement: it's left unwired
			}
			Nodes.Add(MoveTemp(Node));
		}
		Graph.Nodes = MoveTemp(Nodes);
	}

	bool UnfoldEntries(FBangoGraph& Graph, const TArray<FBangoFoldedNode>& Folded, FString& OutError)
	{
		const int32 Existing = Graph.Nodes.Num();
		for (const FBangoFoldedNode& Node : Folded)
		{
			const int32 Owner = Graph.Nodes.IndexOfByPredicate([&Node](const FBangoGraphNode& Each) { return Each.NodeID == Node.NodeID && Each.Kind == EBangoGraphNodeKind::BlockCall; });
			if (Owner == INDEX_NONE || !Graph.Nodes[Owner].bEntries)
			{
				OutError = FString::Printf(TEXT("Folded entries for node %lld, which isn't a command with entries in this graph."), (long long)Node.NodeID);
				return false;
			}
			for (const FBangoFoldedEntry& Entry : Node.Entries)
			{
				if (!Graph.Nodes[Owner].Branches.IsValidIndex(Entry.Entry) || Graph.Nodes[Owner].Branches[Entry.Entry] != INDEX_NONE)
				{
					OutError = FString::Printf(TEXT("Node %lld's entry %d doesn't exist, or is wired already."), (long long)Node.NodeID, Entry.Entry);
					return false;
				}
				int32 Previous = INDEX_NONE;
				for (const FBangoGraphNode& Statement : Entry.Statements)
				{
					for (const int32 Branch : Statement.Branches)
					{
						if (Branch != INDEX_NONE && (Branch <= 0 || Branch >= Existing))
						{
							OutError = FString::Printf(TEXT("A folded statement of node %lld wires to a node that isn't in the graph."), (long long)Node.NodeID);
							return false;
						}
					}
					const int32 At = Graph.Nodes.Add(Statement);
					Graph.Nodes[At].Next = INDEX_NONE;
					Graph.Nodes[At].SectionID = Graph.Nodes[Owner].SectionID; // in its command's section
					if (Previous == INDEX_NONE)
					{
						Graph.Nodes[Owner].Branches[Entry.Entry] = At;
					}
					else
					{
						Graph.Nodes[Previous].Next = At;
					}
					Previous = At;
				}
			}
		}
		return true;
	}

	bool ValidateEntryStatement(const FString& Statement, const FBangoEntryHold& Hold, FBangoGraphNode& OutNode, FString& OutError, const IBangoCommandLookup* Commands)
	{
		using namespace BangoGraphEditPrivate;
		FString Text = Statement.TrimStartAndEnd();
		if (Text.EndsWith(TEXT(";")))
		{
			Text = Text.Left(Text.Len() - 1).TrimStartAndEnd();
		}
		if (HasLineBreak(Text))
		{
			OutError = TEXT("A statement in an entry must be one line.");
			return false;
		}
		// `Name(...) { }`: a command with a block, whose block must be empty.
		bool bBraces = false;
		if (Text.EndsWith(TEXT("}")))
		{
			int32 Open = Text.Len() - 1;
			while (Open >= 0 && Text[Open] != TEXT('{'))
			{
				--Open;
			}
			Open = Open < 0 ? INDEX_NONE : Open;
			const FString Inside = Open == INDEX_NONE ? FString() : Text.Mid(Open + 1, Text.Len() - Open - 2).TrimStartAndEnd();
			if (Open == INDEX_NONE || !Inside.IsEmpty())
			{
				OutError = TEXT("A statement added to an entry has an empty block: write '{ }', and add to it in the graph.");
				return false;
			}
			bBraces = true;
			Text = Text.Left(Open).TrimStartAndEnd();
		}
		FBangoGraphNode Node;
		Node.Kind = bBraces ? EBangoGraphNodeKind::BlockCall : EBangoGraphNodeKind::Call;
		Node.Text = Text;
		FBangoScript Script;
		FBangoCompileError Error;
		if (!ParseScript(Text + (bBraces ? TEXT("\n{\n}") : TEXT(";")), TEXT("node"), Script, Error))
		{
			OutError = Error.Message;
			return false;
		}
		const FString Name = Script.TopLevel.Num() == 1 && Script.Functions.Num() == 0 ? GetNodeCommandName(Node) : FString();
		FString Allowed;
		for (int32 Index = 0; Index < Hold.Commands.Num(); ++Index)
		{
			Allowed += Index == 0 ? TEXT("") : Index + 1 == Hold.Commands.Num() ? FString(TEXT(" or ")) : FString(TEXT(", "));
			Allowed += Hold.Commands[Index];
		}
		if (Name.IsEmpty() || (!Hold.bAnyCommand && !Hold.Commands.ContainsByPredicate([&Name](const FString& Held) { return Held.Equals(Name, ESearchCase::CaseSensitive); })))
		{
			OutError = Hold.bAnyCommand ? FString(TEXT("An entry is one command call, like 'guybrush Say(\"Hi.\")'.")) : FString::Printf(TEXT("This entry holds only calls of %s."), *Allowed);
			return false;
		}
		if (Commands)
		{
			const FBangoCommandSignature* Signature = Commands->FindCommand(Name);
			if (Signature && Signature->bBlock)
			{
				Node.Kind = EBangoGraphNodeKind::BlockCall;
			}
			else if (Signature && bBraces)
			{
				OutError = FString::Printf(TEXT("%s doesn't take a block: leave out the '{ }'."), *Name);
				return false;
			}
			// An entry keyed by its text needs a keyed text there: its key is the entry's ID.
			FString Key;
			if (Signature && !Signature->EntryIdTextParam.IsEmpty() && !FindEntryCommandTextKey(Text, *Commands, Key, OutError))
			{
				return false;
			}
		}
		OutNode = MoveTemp(Node);
		return true;
	}
}

FBangoEntryHold FBangoEntryHold::FromSignature(const FBangoCommandSignature& Signature)
{
	FBangoEntryHold Hold;
	Hold.Commands = Signature.EntriesHoldCommands;
	Hold.bAnyCommand = Hold.Commands.IsEmpty();
	Hold.bMany = false; // an entry is one command
	Hold.bDefaultHoldsAnything = false;
	return Hold;
}

void Bango::GetUniqueIdCommandNames(const IBangoCommandLookup& Commands, TArray<FString>& OutNames)
{
	OutNames.Reset();
	TArray<FString> All;
	Commands.GetCommandNames(All);
	for (const FString& Name : All)
	{
		const FBangoCommandSignature* Signature = Commands.FindCommand(Name);
		if (Signature && Signature->bUniqueId)
		{
			OutNames.Add(Name);
		}
	}
}

namespace BangoGraphEditPrivate
{
	/** A UniqueId command's call found in text (ScanUniqueIdCalls): its argument's span, [Start, End), and what's there. */
	struct FUniqueIdCallMatch
	{
		int32 Start = 0;
		int32 End = 0;
		/** Nothing in the parentheses: `Once()`. */
		bool bEmpty = false;
		int64 Value = 0;
		int32 Line = 1;
	};

	/**
	 * Each call of one of Names in Text with a number for its first argument (`Once(482913)`, `Once(-7)`), or nothing
	 * at all (`Once()`), in order. Strings and `//` comments are skipped, but not `//~` lines or block comments (disabled
	 * code); the text isn't parsed.
	 */
	void ScanUniqueIdCalls(const FString& Text, const TArray<FString>& Names, const TFunction<void(const FUniqueIdCallMatch&)>& OnCall)
	{
		const auto IsDigit = [](TCHAR C) { return C >= TEXT('0') && C <= TEXT('9'); };
		const auto IsNameChar = [&IsDigit](TCHAR C) { return C == TEXT('_') || (C >= TEXT('a') && C <= TEXT('z')) || (C >= TEXT('A') && C <= TEXT('Z')) || IsDigit(C); };
		const auto IsSpace = [](TCHAR C) { return C == TEXT(' ') || C == TEXT('\t') || C == TEXT('\r') || C == TEXT('\n'); };
		const int32 Len = Text.Len();
		int32 Line = 1;
		int32 At = 0;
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
				// A string: skipped (a line break ends it, as the lexer's error would).
				++At;
				while (At < Len && Text[At] != TEXT('"') && Text[At] != TEXT('\n'))
				{
					At += Text[At] == TEXT('\\') && At + 1 < Len && Text[At + 1] != TEXT('\n') ? 2 : 1;
				}
				if (At < Len && Text[At] == TEXT('"'))
				{
					++At;
				}
				continue;
			}
			if (C == TEXT('/') && At + 1 < Len && Text[At + 1] == TEXT('/'))
			{
				if (At + 2 < Len && Text[At + 2] == TEXT('~'))
				{
					At += 3; // a disconnected chain's line: code
					continue;
				}
				while (At < Len && Text[At] != TEXT('\n'))
				{
					++At; // a comment, or node metadata
				}
				continue;
			}
			if (C == TEXT('<'))
			{
				// A statement's `<once:UID>` (spec section 8, once): a UID as Once(UID)'s is.
				int32 Pos = At + 1;
				const auto SkipBlanks = [&]() { while (Pos < Len && (Text[Pos] == TEXT(' ') || Text[Pos] == TEXT('\t'))) { ++Pos; } };
				SkipBlanks();
				if (Pos + 4 <= Len && Text.Mid(Pos, 4) == TEXT("once") && (Pos + 4 == Len || !IsNameChar(Text[Pos + 4])))
				{
					Pos += 4;
					SkipBlanks();
					if (Pos < Len && Text[Pos] == TEXT(':'))
					{
						++Pos;
						SkipBlanks();
						FUniqueIdCallMatch Match;
						Match.Line = Line;
						Match.Start = Pos;
						const bool bNegative = Pos < Len && Text[Pos] == TEXT('-');
						if (bNegative)
						{
							++Pos;
						}
						const int32 DigitsStart = Pos;
						int64 Value = 0;
						while (Pos < Len && IsDigit(Text[Pos]) && Value <= MAX_int64 / 10 - 1)
						{
							Value = Value * 10 + (Text[Pos] - TEXT('0'));
							++Pos;
						}
						Match.End = Pos;
						Match.Value = bNegative ? -Value : Value;
						SkipBlanks();
						if (Pos > DigitsStart && Pos < Len && Text[Pos] == TEXT('>'))
						{
							OnCall(Match);
							At = Pos + 1;
							continue;
						}
					}
				}
				++At;
				continue;
			}
			if (!IsNameChar(C))
			{
				++At;
				continue;
			}
			const int32 NameStart = At;
			while (At < Len && IsNameChar(Text[At]))
			{
				++At;
			}
			if (IsDigit(C) || !Names.Contains(Text.Mid(NameStart, At - NameStart)))
			{
				continue;
			}
			// `Name ( [-] digits )`, `Name ( [-] digits , ...`, or `Name ( )`
			int32 Pos = At;
			int32 PosLine = Line;
			const auto SkipSpace = [&]()
			{
				while (Pos < Len && IsSpace(Text[Pos]))
				{
					PosLine += Text[Pos] == TEXT('\n') ? 1 : 0;
					++Pos;
				}
			};
			SkipSpace();
			if (Pos >= Len || Text[Pos] != TEXT('('))
			{
				continue;
			}
			++Pos;
			const int32 Inside = Pos;
			SkipSpace();
			FUniqueIdCallMatch Match;
			Match.Line = PosLine;
			if (Pos < Len && Text[Pos] == TEXT(')'))
			{
				Match.Start = Inside;
				Match.End = Pos;
				Match.bEmpty = true;
				OnCall(Match);
				continue;
			}
			Match.Start = Pos;
			const bool bNegative = Pos < Len && Text[Pos] == TEXT('-');
			if (bNegative)
			{
				++Pos;
				SkipSpace();
			}
			const int32 DigitsStart = Pos;
			int64 Value = 0;
			while (Pos < Len && IsDigit(Text[Pos]) && Value <= MAX_int64 / 10 - 1)
			{
				Value = Value * 10 + (Text[Pos] - TEXT('0'));
				++Pos;
			}
			if (Pos == DigitsStart || (Pos < Len && IsNameChar(Text[Pos])))
			{
				continue;
			}
			Match.End = Pos;
			Match.Value = bNegative ? -Value : Value;
			SkipSpace();
			if (Pos < Len && (Text[Pos] == TEXT(')') || Text[Pos] == TEXT(',')))
			{
				OnCall(Match);
			}
		}
	}
}

void Bango::FindUniqueIds(const FString& Text, const IBangoCommandLookup& Commands, TArray<int64>& OutIds, TArray<int32>* OutLines)
{
	OutIds.Reset();
	if (OutLines)
	{
		OutLines->Reset();
	}
	TArray<FString> Names;
	GetUniqueIdCommandNames(Commands, Names);
	if (Names.Num() == 0)
	{
		return;
	}
	BangoGraphEditPrivate::ScanUniqueIdCalls(Text, Names, [&OutIds, OutLines](const BangoGraphEditPrivate::FUniqueIdCallMatch& Match)
	{
		if (!Match.bEmpty)
		{
			OutIds.Add(Match.Value);
			if (OutLines)
			{
				OutLines->Add(Match.Line);
			}
		}
	});
}

bool Bango::FillUniqueIds(FString& Text, const IBangoCommandLookup& Commands, bool bReplaceAll, const TFunction<int64()>& MakeId)
{
	TArray<FString> Names;
	GetUniqueIdCommandNames(Commands, Names);
	if (Names.Num() == 0)
	{
		return false;
	}
	TArray<BangoGraphEditPrivate::FUniqueIdCallMatch> Matches;
	BangoGraphEditPrivate::ScanUniqueIdCalls(Text, Names, [&Matches, bReplaceAll](const BangoGraphEditPrivate::FUniqueIdCallMatch& Match)
	{
		if (Match.bEmpty || bReplaceAll)
		{
			Matches.Add(Match);
		}
	});
	// From the end, so the spans before stay where they are.
	for (int32 Index = Matches.Num() - 1; Index >= 0; --Index)
	{
		const BangoGraphEditPrivate::FUniqueIdCallMatch& Match = Matches[Index];
		Text = Text.Left(Match.Start) + FString::Printf(TEXT("%06lld"), (long long)MakeId()) + Text.Mid(Match.End);
	}
	return Matches.Num() > 0;
}

void Bango::FindEntryIds(const FString& Text, TArray<int32>& OutIds, TArray<int32>* OutLines)
{
	OutIds.Reset();
	if (OutLines)
	{
		OutLines->Reset();
	}
	const auto IsDigit = [](TCHAR C) { return C >= TEXT('0') && C <= TEXT('9'); };
	const auto IsSpace = [](TCHAR C) { return C == TEXT(' ') || C == TEXT('\t'); };
	int32 Line = 1;
	int32 At = 0;
	const int32 Len = Text.Len();
	while (At < Len)
	{
		int32 End = At;
		while (End < Len && Text[End] != TEXT('\n'))
		{
			++End;
		}
		// `[//~] [/*] <slot> ID: [-]<number>`
		int32 Pos = At;
		const auto SkipSpace = [&]() { while (Pos < End && IsSpace(Text[Pos])) { ++Pos; } };
		const auto Skip = [&](const TCHAR* Word)
		{
			int32 Matched = 0;
			while (Word[Matched] != 0 && Pos + Matched < End && Text[Pos + Matched] == Word[Matched])
			{
				++Matched;
			}
			if (Word[Matched] == 0)
			{
				Pos += Matched;
				return true;
			}
			return false;
		};
		SkipSpace();
		if (Skip(TEXT("//~")))
		{
			SkipSpace();
		}
		if (Skip(TEXT("/*")))
		{
			SkipSpace();
		}
		const int32 SlotStart = Pos;
		while (Pos < End && IsDigit(Text[Pos]))
		{
			++Pos;
		}
		if (Pos > SlotStart && Pos < End && IsSpace(Text[Pos]))
		{
			SkipSpace();
			if (Skip(TEXT("ID")))
			{
				SkipSpace();
				if (Skip(TEXT(":")))
				{
					SkipSpace();
					const bool bNegative = Skip(TEXT("-"));
					const int32 IdStart = Pos;
					int64 Value = 0;
					while (Pos < End && IsDigit(Text[Pos]) && Value <= MAX_int32)
					{
						Value = Value * 10 + (Text[Pos] - TEXT('0'));
						++Pos;
					}
					if (Pos > IdStart && Value <= MAX_int32 && (Pos == End || !(IsDigit(Text[Pos]) || (Text[Pos] >= TEXT('a') && Text[Pos] <= TEXT('z')) || (Text[Pos] >= TEXT('A') && Text[Pos] <= TEXT('Z')) || Text[Pos] == TEXT('_'))))
					{
						OutIds.Add(static_cast<int32>(bNegative ? -Value : Value));
						if (OutLines)
						{
							OutLines->Add(Line);
						}
					}
				}
			}
		}
		At = End + 1;
		++Line;
	}
}
