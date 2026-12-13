#include "BangoGraph.h"

#include "BangoAST.h"
#include "BangoLexer.h"
#include "BangoParser.h"

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

bool FBangoGraphNode::operator==(const FBangoGraphNode& Other) const
{
	return Kind == Other.Kind && NodeID == Other.NodeID && X == Other.X && Y == Other.Y
		&& Text.Equals(Other.Text, ESearchCase::CaseSensitive) && Comment.Equals(Other.Comment, ESearchCase::CaseSensitive) && Next == Other.Next
		&& Branches == Other.Branches && bDisabled == Other.bDisabled && CaseValues.Num() == Other.CaseValues.Num()
		&& ThenGoto.Equals(Other.ThenGoto, ESearchCase::CaseSensitive) && InLabel.Equals(Other.InLabel, ESearchCase::CaseSensitive)
		&& bOnce == Other.bOnce && OnceUid == Other.OnceUid && SectionID == Other.SectionID
		&& bEntries == Other.bEntries && EntryDisabled == Other.EntryDisabled && bEntryDefault == Other.bEntryDefault
		&& EntrySlots == Other.EntrySlots && EntryIds == Other.EntryIds && EntryFlags == Other.EntryFlags && EntryCustomFlags == Other.EntryCustomFlags
		&& EntryGotos.Num() == Other.EntryGotos.Num() && [&]()
		{
			for (int32 i = 0; i < EntryGotos.Num(); ++i)
			{
				if (!EntryGotos[i].Equals(Other.EntryGotos[i], ESearchCase::CaseSensitive))
				{
					return false;
				}
			}
			return true;
		}()
		&& [&]()
		{
			for (int32 i = 0; i < CaseValues.Num(); ++i)
			{
				if (!CaseValues[i].Equals(Other.CaseValues[i], ESearchCase::CaseSensitive))
				{
					return false;
				}
			}
			return true;
		}();
}

bool FBangoGraphDecl::operator==(const FBangoGraphDecl& Other) const
{
	return Type.Equals(Other.Type, ESearchCase::CaseSensitive) && Name.Equals(Other.Name, ESearchCase::CaseSensitive)
		&& bHasValue == Other.bHasValue && (!bHasValue || Value.Equals(Other.Value, ESearchCase::CaseSensitive))
		&& Comment.Equals(Other.Comment, ESearchCase::CaseSensitive) && bPersistent == Other.bPersistent;
}

namespace BangoGraphGlobalPrivate
{
	/** Text starts with Word, then a space or tab: what follows it, without the gap. */
	static bool TakeWord(const FString& Text, const FString& Word, FString& OutRest)
	{
		const int32 Len = Word.Len();
		if (Text.Len() <= Len || !Text.StartsWith(*Word, ESearchCase::CaseSensitive) || (Text[Len] != TEXT(' ') && Text[Len] != TEXT('\t')))
		{
			return false;
		}
		OutRest = Text.Mid(Len).TrimStart();
		return true;
	}
}

FString Bango::MakeGlobalNodeStatement(const FString& Text)
{
	FString Rest;
	if (BangoGraphGlobalPrivate::TakeWord(Text, TEXT("persistent"), Rest))
	{
		return FString(TEXT("persistent global ")) + Rest;
	}
	return FString(TEXT("global ")) + Text;
}

bool Bango::SetGlobalNodePersistent(FString& Text, const FString& Name, bool bPersistent)
{
	FString Rest;
	const bool bWas = BangoGraphGlobalPrivate::TakeWord(Text, TEXT("persistent"), Rest);
	const FString Declaration = bWas ? Rest : Text.TrimStart();
	// `type[] [] name = ...`: the type's word, its brackets, then the name.
	auto IsNameChar = [](TCHAR C) { return (C >= TEXT('a') && C <= TEXT('z')) || (C >= TEXT('A') && C <= TEXT('Z')) || (C >= TEXT('0') && C <= TEXT('9')) || C == TEXT('_'); };
	int32 At = 0;
	while (At < Declaration.Len() && IsNameChar(Declaration[At]))
	{
		++At;
	}
	if (At == 0)
	{
		return false;
	}
	for (;;)
	{
		while (At < Declaration.Len() && (Declaration[At] == TEXT(' ') || Declaration[At] == TEXT('\t')))
		{
			++At;
		}
		if (At + 1 < Declaration.Len() && Declaration[At] == TEXT('[') && Declaration[At + 1] == TEXT(']'))
		{
			At += 2;
			continue;
		}
		break;
	}
	const int32 NameStart = At;
	while (At < Declaration.Len() && IsNameChar(Declaration[At]))
	{
		++At;
	}
	if (!Declaration.Mid(NameStart, At - NameStart).Equals(Name, ESearchCase::CaseSensitive) || bWas == bPersistent)
	{
		return false;
	}
	Text = bPersistent ? FString(TEXT("persistent ")) + Declaration : Declaration;
	return true;
}

FString Bango::MakeGlobalNodeText(const FString& Statement)
{
	FString Rest;
	FString AfterGlobal;
	if (BangoGraphGlobalPrivate::TakeWord(Statement, TEXT("persistent"), Rest) && BangoGraphGlobalPrivate::TakeWord(Rest, TEXT("global"), AfterGlobal))
	{
		return FString(TEXT("persistent ")) + AfterGlobal;
	}
	if (BangoGraphGlobalPrivate::TakeWord(Statement, TEXT("global"), AfterGlobal))
	{
		return AfterGlobal;
	}
	return Statement;
}

bool FBangoGraph::operator==(const FBangoGraph& Other) const
{
	if (bIsFunction != Other.bIsFunction || !Name.Equals(Other.Name, ESearchCase::CaseSensitive) || Nodes.Num() != Other.Nodes.Num())
	{
		return false;
	}
	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		if (Nodes[i] != Other.Nodes[i])
		{
			return false;
		}
	}
	if (ScriptVars.Num() != Other.ScriptVars.Num())
	{
		return false;
	}
	for (int32 i = 0; i < ScriptVars.Num(); ++i)
	{
		if (ScriptVars[i] != Other.ScriptVars[i])
		{
			return false;
		}
	}
	return true;
}

bool FBangoGraphDocument::operator==(const FBangoGraphDocument& Other) const
{
	if (!Description.Equals(Other.Description, ESearchCase::CaseSensitive)
		|| bHasLocNamespace != Other.bHasLocNamespace || !LocNamespace.Equals(Other.LocNamespace, ESearchCase::CaseSensitive)
		|| bUsesGraphEditor != Other.bUsesGraphEditor
		|| Main != Other.Main || Functions.Num() != Other.Functions.Num() || Globals.Num() != Other.Globals.Num())
	{
		return false;
	}
	for (int32 i = 0; i < Globals.Num(); ++i)
	{
		if (Globals[i] != Other.Globals[i])
		{
			return false;
		}
	}
	for (int32 i = 0; i < Functions.Num(); ++i)
	{
		if (Functions[i] != Other.Functions[i])
		{
			return false;
		}
	}
	return true;
}

namespace Bango
{
	int32 GetGraphNodeBranchCount(EBangoGraphNodeKind Kind)
	{
		switch (Kind)
		{
		case EBangoGraphNodeKind::If:      return 2;
		case EBangoGraphNodeKind::While:
		case EBangoGraphNodeKind::For:
		case EBangoGraphNodeKind::ForEach: return 1;
		case EBangoGraphNodeKind::Sequence: return 2;
		case EBangoGraphNodeKind::Switch:   return 2; // a new one: one case and Default
		case EBangoGraphNodeKind::Spawn:    return 1;
		case EBangoGraphNodeKind::BlockCall: return 1; // Body
		case EBangoGraphNodeKind::WaitUntil: return 1; // Timeout
		default:                           return 0;
		}
	}

	int32 GetGraphNodeBranchCount(const FBangoGraphNode& Node)
	{
		return Node.Kind == EBangoGraphNodeKind::Sequence || Node.Kind == EBangoGraphNodeKind::Switch || (Node.Kind == EBangoGraphNodeKind::BlockCall && Node.bEntries)
			? Node.Branches.Num() : GetGraphNodeBranchCount(Node.Kind);
	}

	FString GetGraphNodeNextName(EBangoGraphNodeKind Kind)
	{
		switch (Kind)
		{
		case EBangoGraphNodeKind::If:      return TEXT("After"); // its Then is its true block
		case EBangoGraphNodeKind::While:
		case EBangoGraphNodeKind::For:
		case EBangoGraphNodeKind::ForEach:
		case EBangoGraphNodeKind::Sequence:
		case EBangoGraphNodeKind::Switch:
		case EBangoGraphNodeKind::Spawn:
		case EBangoGraphNodeKind::BlockCall:
		case EBangoGraphNodeKind::WaitUntil: return TEXT("Then");
		default:                           return FString();
		}
	}

	FString GetGraphNodeBranchName(EBangoGraphNodeKind Kind, int32 Branch)
	{
		if (Kind == EBangoGraphNodeKind::If)
		{
			return Branch == 0 ? TEXT("Then") : TEXT("Else");
		}
		if (Kind == EBangoGraphNodeKind::Sequence)
		{
			return FString(TEXT("Scope ")) + FString::FromInt(Branch);
		}
		if (Kind == EBangoGraphNodeKind::Switch)
		{
			return FString(TEXT("Case ")) + FString::FromInt(Branch);
		}
		if (Kind == EBangoGraphNodeKind::Spawn)
		{
			return Branch == 0 ? TEXT("Run") : TEXT("");
		}
		if (Kind == EBangoGraphNodeKind::WaitUntil)
		{
			return Branch == 0 ? TEXT("Timeout") : TEXT("");
		}
		if (Kind == EBangoGraphNodeKind::BlockCall)
		{
			return Branch == 0 ? TEXT("Body") : TEXT("");
		}
		return GetGraphNodeBranchCount(Kind) > Branch ? TEXT("Do") : TEXT("");
	}

	FBangoWaitUntilText SplitWaitUntilText(const FString& Text)
	{
		FBangoWaitUntilText Out;
		Out.ConditionEnd = Out.HoldBegin = Out.HoldEnd = Out.TimeoutOuterBegin = Out.SecondsBegin = Out.SecondsEnd = Out.IgnoreHoldBegin = Text.Len();

		FBangoLexResult Lexed;
		FBangoCompileError Error;
		if (!Bango::Lex(Text, Lexed, Error))
		{
			return Out;
		}
		const TArray<FBangoToken>& T = Lexed.Tokens;
		// From token From on: the first `)` that closes nothing in the text (or a `,` outside brackets, if asked), else -1.
		const auto FindClose = [&T](int32 From, bool bOrComma) -> int32
		{
			int32 Depth = 0;
			for (int32 i = From; i < T.Num(); ++i)
			{
				const EBangoTokenKind Kind = T[i].Kind;
				if (Kind == EBangoTokenKind::LParen || Kind == EBangoTokenKind::LBracket)
				{
					++Depth;
				}
				else if (Kind == EBangoTokenKind::RBracket || (Kind == EBangoTokenKind::RParen && Depth > 0))
				{
					--Depth;
				}
				else if (Kind == EBangoTokenKind::RParen || (bOrComma && Kind == EBangoTokenKind::Comma && Depth == 0))
				{
					return i;
				}
			}
			return -1;
		};
		// `) word (` on the text's one line, at the `)` that's token Close.
		const auto IsWordAt = [&T](int32 Close, const TCHAR* Word) -> bool
		{
			return Close >= 0 && Close + 2 < T.Num() && T[Close].Loc.Line == 1
				&& T[Close + 1].Kind == EBangoTokenKind::Identifier && T[Close + 1].Text.Equals(Word, ESearchCase::CaseSensitive)
				&& T[Close + 2].Kind == EBangoTokenKind::LParen && T[Close + 2].Loc.Line == 1;
		};

		int32 Close = FindClose(0, false);
		const int32 ConditionClose = Close;
		if (IsWordAt(Close, TEXT("heldFor")))
		{
			Out.bHold = true;
			Out.HoldBegin = T[Close + 2].EndColumn - 1;
			Close = FindClose(Close + 3, false);
			if (Close >= 0)
			{
				Out.HoldEnd = T[Close].Loc.Column - 1;
			}
		}
		if (IsWordAt(Close, TEXT("timeout")))
		{
			Out.bTimeout = true;
			Out.TimeoutOuterBegin = T[Close].Loc.Column - 1;
			Out.SecondsBegin = T[Close + 2].EndColumn - 1;
			const int32 End = FindClose(Close + 3, true);
			if (End >= 0 && T[End].Kind == EBangoTokenKind::Comma)
			{
				Out.bIgnoreHold = true;
				Out.SecondsEnd = T[End].Loc.Column - 1;
				Out.IgnoreHoldBegin = T[End].EndColumn - 1;
			}
		}
		if (Out.bHold || Out.bTimeout)
		{
			Out.ConditionEnd = T[ConditionClose].Loc.Column - 1;
		}
		return Out;
	}

	bool HasWaitUntilTimeout(const FBangoGraphNode& Node)
	{
		return Node.Kind == EBangoGraphNodeKind::WaitUntil
			&& ((Node.Branches.Num() > 0 && Node.Branches[0] != INDEX_NONE) || SplitWaitUntilText(Node.Text).bTimeout);
	}

	FString MakeWaitUntilHeader(const FString& Text, bool bWithTimeout)
	{
		if (SplitWaitUntilText(Text).bTimeout)
		{
			return FString(TEXT("waitUntil (")) + Text + TEXT(")");
		}
		// Its Timeout output is wired, but it has no seconds yet: an empty value, to fill in (it doesn't compile until then).
		return FString(TEXT("waitUntil (")) + Text + (bWithTimeout ? TEXT(") timeout ()") : TEXT(");"));
	}

	FString GetGraphNodeBranchName(const FBangoGraphNode& Node, int32 Branch)
	{
		if (Node.Kind == EBangoGraphNodeKind::Switch)
		{
			if (Branch == Node.Branches.Num() - 1)
			{
				return TEXT("Default");
			}
			return Node.CaseValues.IsValidIndex(Branch) && !Node.CaseValues[Branch].IsEmpty() ? Node.CaseValues[Branch] : GetGraphNodeBranchName(Node.Kind, Branch);
		}
		if (Node.Kind == EBangoGraphNodeKind::BlockCall && Node.bEntries)
		{
			return FString(TEXT("Entry ")) + FString::FromInt(Branch);
		}
		return GetGraphNodeBranchName(Node.Kind, Branch);
	}

	FString GetGraphNodeKindName(EBangoGraphNodeKind Kind)
	{
		switch (Kind)
		{
		case EBangoGraphNodeKind::Entry:    return TEXT("Entry");
		case EBangoGraphNodeKind::Assign:   return TEXT("Set");
		case EBangoGraphNodeKind::IncDec:   return TEXT("Set");
		case EBangoGraphNodeKind::Local:    return TEXT("Local");
		case EBangoGraphNodeKind::Global:   return TEXT("Set Global");
		case EBangoGraphNodeKind::Call:     return TEXT("Call");
		case EBangoGraphNodeKind::If:       return TEXT("If");
		case EBangoGraphNodeKind::While:    return TEXT("While");
		case EBangoGraphNodeKind::For:      return TEXT("For");
		case EBangoGraphNodeKind::ForEach:  return TEXT("For Each");
		case EBangoGraphNodeKind::Sequence: return TEXT("Sequence");
		case EBangoGraphNodeKind::Switch:   return TEXT("Switch");
		case EBangoGraphNodeKind::Spawn:    return TEXT("Spawn");
		case EBangoGraphNodeKind::Break:    return TEXT("Break");
		case EBangoGraphNodeKind::Continue: return TEXT("Continue");
		case EBangoGraphNodeKind::Return:   return TEXT("Return");
		case EBangoGraphNodeKind::Done:     return TEXT("Done");
		case EBangoGraphNodeKind::Label:    return TEXT("Label");
		case EBangoGraphNodeKind::Goto:     return TEXT("Go To");
		case EBangoGraphNodeKind::Reroute:  return TEXT("Reroute");
		case EBangoGraphNodeKind::WaitUntil: return TEXT("Wait Until");
		case EBangoGraphNodeKind::BlockCall: return TEXT("Command With Block");
		case EBangoGraphNodeKind::Section:  return TEXT("Section");
		case EBangoGraphNodeKind::Visit:    return TEXT("Visit");
		}
		return TEXT("?");
	}
}

// ---------------------------------------------------------------------------
// Function order
// ---------------------------------------------------------------------------

namespace BangoGraphOrderPrivate
{
	/** Calls nodes in the order the writer writes them: the entry's chain (blocks inside out), then disconnected chains. */
	template <typename FCallback>
	static void VisitChain(const FBangoGraph& Graph, int32 Start, TArray<bool>& Visited, FCallback& Callback)
	{
		for (int32 i = Start; Graph.Nodes.IsValidIndex(i) && !Visited[i]; i = Graph.Nodes[i].Next)
		{
			Visited[i] = true;
			Callback(Graph.Nodes[i]);
			for (int32 Branch = 0; Branch < Bango::GetGraphNodeBranchCount(Graph.Nodes[i]); ++Branch)
			{
				VisitChain(Graph, Graph.Nodes[i].Branches[Branch], Visited, Callback);
			}
		}
	}

	template <typename FCallback>
	static void VisitInWrittenOrder(const FBangoGraph& Graph, FCallback Callback)
	{
		if (Graph.Nodes.Num() == 0)
		{
			return;
		}
		TArray<bool> Visited;
		Visited.Init(false, Graph.Nodes.Num());
		TArray<bool> HasIncoming;
		HasIncoming.Init(false, Graph.Nodes.Num());
		for (const FBangoGraphNode& Node : Graph.Nodes)
		{
			TArray<int32> Links = Node.Branches;
			Links.Add(Node.Next);
			for (int32 Link : Links)
			{
				if (Graph.Nodes.IsValidIndex(Link))
				{
					HasIncoming[Link] = true;
				}
			}
		}
		Visited[0] = true;
		VisitChain(Graph, Graph.Nodes[0].Next, Visited, Callback);
		// Then the sections (=== name ===), as the writer writes them after the graph's own code.
		for (const int32 Section : Bango::GetSectionNodes(Graph))
		{
			VisitChain(Graph, Section, Visited, Callback);
		}
		for (int32 i = 1; i < Graph.Nodes.Num(); ++i)
		{
			if (!HasIncoming[i] && !Visited[i])
			{
				VisitChain(Graph, i, Visited, Callback);
			}
		}
	}

	struct FOrderer
	{
		const FBangoGraphDocument& Doc;
		TArray<int32> Order;
		TArray<bool> Placed;

		explicit FOrderer(const FBangoGraphDocument& InDoc) : Doc(InDoc)
		{
			Placed.Init(false, Doc.Functions.Num());
		}

		int32 FindFunction(const FString& Name) const
		{
			for (int32 i = 0; i < Doc.Functions.Num(); ++i)
			{
				if (Doc.Functions[i].Name.Equals(Name, ESearchCase::CaseSensitive))
				{
					return i;
				}
			}
			return INDEX_NONE;
		}

		void Place(int32 Function)
		{
			Placed[Function] = true;
			Order.Add(Function);
			Scan(Doc.Functions[Function]);
		}

		/** Places, depth-first, every not-yet-placed function this graph calls. */
		void Scan(const FBangoGraph& Graph)
		{
			VisitInWrittenOrder(Graph, [this](const FBangoGraphNode& Node)
			{
				FBangoLexResult Lexed;
				FBangoCompileError Ignored;
				if (!Bango::Lex(Node.Text, Lexed, Ignored))
				{
					return; // text that doesn't read as code calls nothing
				}
				for (int32 t = 0; t + 1 < Lexed.Tokens.Num(); ++t)
				{
					if (Lexed.Tokens[t].Kind == EBangoTokenKind::Identifier && Lexed.Tokens[t + 1].Kind == EBangoTokenKind::LParen)
					{
						const int32 Function = FindFunction(Lexed.Tokens[t].Text);
						if (Function != INDEX_NONE && !Placed[Function])
						{
							Place(Function);
						}
					}
				}
			});
		}
	};
}

namespace Bango
{
	TArray<int32> GetFunctionWriteOrder(const FBangoGraphDocument& Document)
	{
		BangoGraphOrderPrivate::FOrderer Orderer(Document);
		Orderer.Scan(Document.Main);
		for (int32 i = 0; i < Document.Functions.Num(); ++i)
		{
			if (!Orderer.Placed[i])
			{
				Orderer.Place(i);
			}
		}
		return Orderer.Order;
	}
}

// ---------------------------------------------------------------------------
// Text -> graph
// ---------------------------------------------------------------------------

namespace BangoGraphPrivate
{
	/** Spacing used to place nodes that have no //@ position, in grid units. */
	static constexpr int32 AutoStepX = 20;
	static constexpr int32 AutoStepY = 10;

	static void SplitLines(const FString& Source, TArray<FString>& OutLines)
	{
		FString Current;
		for (int32 i = 0; i < Source.Len(); ++i)
		{
			const TCHAR C = Source[i];
			if (C == TEXT('\n'))
			{
				OutLines.Add(Current);
				Current.Reset();
			}
			else if (C != TEXT('\r'))
			{
				Current.AppendChar(C);
			}
		}
		OutLines.Add(Current);
	}

	static EBangoGraphNodeKind NodeKindFor(EBangoStmtKind Kind)
	{
		switch (Kind)
		{
		case EBangoStmtKind::Assign:   return EBangoGraphNodeKind::Assign;
		case EBangoStmtKind::IncDec:   return EBangoGraphNodeKind::IncDec;
		case EBangoStmtKind::VarDecl:  return EBangoGraphNodeKind::Local;
		case EBangoStmtKind::Call:     return EBangoGraphNodeKind::Call;
		case EBangoStmtKind::If:       return EBangoGraphNodeKind::If;
		case EBangoStmtKind::While:    return EBangoGraphNodeKind::While;
		case EBangoStmtKind::For:      return EBangoGraphNodeKind::For;
		case EBangoStmtKind::ForEach:  return EBangoGraphNodeKind::ForEach;
		case EBangoStmtKind::Sequence: return EBangoGraphNodeKind::Sequence;
		case EBangoStmtKind::Switch:   return EBangoGraphNodeKind::Switch;
		case EBangoStmtKind::Spawn:    return EBangoGraphNodeKind::Spawn;
		case EBangoStmtKind::BlockCall: return EBangoGraphNodeKind::BlockCall;
		case EBangoStmtKind::Break:    return EBangoGraphNodeKind::Break;
		case EBangoStmtKind::Continue: return EBangoGraphNodeKind::Continue;
		case EBangoStmtKind::Return:   return EBangoGraphNodeKind::Return;
		case EBangoStmtKind::Done:     return EBangoGraphNodeKind::Done;
		case EBangoStmtKind::Label:    return EBangoGraphNodeKind::Label;
		case EBangoStmtKind::Goto:     return EBangoGraphNodeKind::Goto;
		case EBangoStmtKind::Params:   return EBangoGraphNodeKind::Entry;
		case EBangoStmtKind::Reroute:  return EBangoGraphNodeKind::Reroute;
		case EBangoStmtKind::WaitUntil: return EBangoGraphNodeKind::WaitUntil;
		case EBangoStmtKind::Section:  return EBangoGraphNodeKind::Section;
		case EBangoStmtKind::Visit:    return EBangoGraphNodeKind::Visit;
		}
		return EBangoGraphNodeKind::Call;
	}

	/** A comment attachment target: a statement node, or an entry node with a line in the file. */
	struct FTarget
	{
		int32 Line = 0;
		/** -1 for the main graph, else the function index. */
		int32 Graph = -1;
		int32 Node = 0;
		/** For a declaration: its index in the file's Globals (bGlobal) or the graph's Locals; Node is unused. */
		int32 Decl = INDEX_NONE;
		bool bGlobal = false;
	};

	/** A node that had no //@ comment, waiting for an ID and a position. */
	struct FPending
	{
		int32 Graph = -1;
		int32 Node = 0;
	};

	class FBuilder
	{
	public:
		FBuilder(FBangoGraphDocument& InDoc, FBangoCompileError& InError, const FString& InFileName)
			: Doc(InDoc), Error(InError), FileName(InFileName)
		{
		}

		bool Run(const FString& Source, const FBangoScript& Script)
		{
			SplitLines(Source, Lines);

			// Main graph entry
			FBangoGraphNode& MainEntry = Doc.Main.Nodes.AddDefaulted_GetRef();
			MainEntry.Kind = EBangoGraphNodeKind::Entry;
			MainEntry.NodeID = 0;
			Doc.bHasLocNamespace = Script.bHasLocNamespace;
			Doc.LocNamespace = Script.LocNamespace;
			Doc.bUsesGraphEditor = Script.bUsesGraphEditor;

			int32 FirstTopLevel = 0;
			if (const FBangoParamsStmt* Params = Script.GetParams())
			{
				Doc.Main.Nodes[0].Text = NodeText(*Params);
				FTarget Target;
				Target.Line = Params->Node.Line;
				Target.Graph = -1;
				Target.Node = 0;
				MainTargets.Add(Target);
				FirstTopLevel = 1;
			}
			// Comments on (or just above) the settings lines belong to Script Start, like the inputs line's.
			for (const FBangoSourceLocation* Setting : { Script.bHasLocNamespace ? &Script.LocNamespaceLoc : nullptr, Script.bUsesGraphEditor ? &Script.UsesGraphEditorLoc : nullptr })
			{
				if (Setting)
				{
					FTarget Target;
					Target.Line = Setting->Line;
					Target.Graph = -1;
					Target.Node = 0;
					MainTargets.Add(Target);
				}
			}
			FirstTopLevel = ReadDecls(-1, Script.TopLevel, FirstTopLevel, MainTargets);
			// The main graph's own code, and its sections (=== name ===): each section's statements are its Section node's
			// chain. The main graph's code after a section's end (=====) runs on from its code before the section (running
			// skips the section), so it's all one chain.
			FStmtList MainCode;
			TArray<const FBangoSectionStmt*> SectionHeaders;
			TArray<FStmtList> SectionCode;
			bool bInSection = false;
			for (int32 i = FirstTopLevel; i < Script.TopLevel.Num(); ++i)
			{
				const FBangoStmt* Stmt = Script.TopLevel[i].Get();
				if (const FBangoSectionStmt* Header = Stmt->As<FBangoSectionStmt>())
				{
					bInSection = !Header->Name.IsEmpty();
					if (bInSection)
					{
						SectionHeaders.Add(Header);
						SectionCode.AddDefaulted();
					}
					SectionRegions.Add(TPair<int32, int32>(Header->Loc.Line, bInSection ? SectionHeaders.Num() - 1 : INDEX_NONE));
					continue;
				}
				(bInSection ? SectionCode.Last() : MainCode).Add(Stmt);
			}
			Doc.Main.Nodes[0].Next = BuildChainOf(-1, MainCode, &MainTargets);
			for (int32 Section = 0; Section < SectionHeaders.Num(); ++Section)
			{
				const int32 Node = BuildNode(-1, *SectionHeaders[Section], &MainTargets);
				Doc.Main.Nodes[Node].Text = SectionHeaders[Section]->Name;
				SectionNodes.Add(Node);
				// Its labelled sections' block is the section's own (as the writer places them: Owner the Section node).
				const int32 Before = Doc.Main.Nodes.Num();
				const int32 Body = BuildChainOf(-1, SectionCode[Section], &MainTargets, Node, Bango::SectionBlockBranch);
				Doc.Main.Nodes[Node].Next = Body;
				// Every node made for its lines is in it.
				while (MainNodeSection.Num() < Doc.Main.Nodes.Num())
				{
					MainNodeSection.Add(INDEX_NONE);
				}
				for (int32 Member = Before; Member < Doc.Main.Nodes.Num(); ++Member)
				{
					MainNodeSection[Member] = Section;
				}
			}

			// Functions
			for (int32 FunctionIndex = 0; FunctionIndex < Script.Functions.Num(); ++FunctionIndex)
			{
				const FBangoFunction& Function = *Script.Functions[FunctionIndex];
				FBangoGraph& Graph = Doc.Functions.AddDefaulted_GetRef();
				Graph.bIsFunction = true;
				Graph.Name = Function.Name;

				FBangoGraphNode& Entry = Graph.Nodes.AddDefaulted_GetRef();
				Entry.Kind = EBangoGraphNodeKind::Entry;
				Entry.NodeID = 0;
				Entry.Text = FunctionSignature(Function);

				FunctionTargets.AddDefaulted();
				FunctionStart.Add(Function.Loc.Line);
				FunctionEnd.Add(Function.EndLine);

				FTarget Target;
				Target.Line = Function.Loc.Line;
				Target.Graph = FunctionIndex;
				Target.Node = 0;
				FunctionTargets[FunctionIndex].Add(Target);
				MainTargets.Add(Target); // comments just above a function line belong to the function

				const int32 FirstStatement = ReadDecls(FunctionIndex, Function.Body, 0, FunctionTargets[FunctionIndex]);
				Doc.Functions[FunctionIndex].Nodes[0].Next = BuildChain(FunctionIndex, Function.Body, FirstStatement, &FunctionTargets[FunctionIndex]);
			}
			if (bFailed)
			{
				return false;
			}

			SortTargets(MainTargets);

			// Comments and disconnected (//~) nodes
			TArray<const FBangoSourceComment*> Comments;
			TArray<TArray<const FBangoSourceComment*>> DetachedRuns;
			// The description: the comment lines the file starts with, from line 1 on, until a line that isn't one
			// (a blank line, code, a disconnected-node line or a // ==== heading).
			int32 NumDescriptionLines = 0;
			while (Script.Comments.IsValidIndex(NumDescriptionLines))
			{
				const FBangoSourceComment& Line = Script.Comments[NumDescriptionLines];
				if (Line.Line != NumDescriptionLines + 1 || !Line.bOwnLine || Line.Text.StartsWith(TEXT("~"), ESearchCase::CaseSensitive)
					|| Bango::IsSectionHeadingComment(Line.Text))
				{
					break;
				}
				if (NumDescriptionLines > 0)
				{
					Doc.Description += TEXT("\n");
				}
				Doc.Description += Line.Text.StartsWith(TEXT(" "), ESearchCase::CaseSensitive) ? Line.Text.Mid(1, Line.Text.Len() - 1) : Line.Text;
				++NumDescriptionLines;
			}
			for (int32 CommentIndex = NumDescriptionLines; CommentIndex < Script.Comments.Num(); ++CommentIndex)
			{
				const FBangoSourceComment& Comment = Script.Comments[CommentIndex];
				if (Comment.bOwnLine && Comment.Text.StartsWith(TEXT("~"), ESearchCase::CaseSensitive))
				{
					if (DetachedRuns.Num() == 0 || DetachedRuns.Last().Last()->Line != Comment.Line - 1)
					{
						DetachedRuns.AddDefaulted();
					}
					DetachedRuns.Last().Add(&Comment);
				}
				else if (Comment.bOwnLine && (Bango::IsSectionHeadingComment(Comment.Text)
					|| (GraphForLine(Comment.Line) < 0 && Bango::IsFunctionSeparatorComment(Comment.Text))))
				{
					// A section heading (// ==== ...) or the line between functions: written again on save, so not a comment bubble.
				}
				else
				{
					Comments.Add(&Comment);
				}
			}

			AttachComments(Comments);
			if (bFailed)
			{
				return false;
			}

			for (const TArray<const FBangoSourceComment*>& Run : DetachedRuns)
			{
				const int32 Before = Doc.Main.Nodes.Num();
				if (!BuildDetachedRun(Run))
				{
					return false;
				}
				// Disconnected nodes of the main graph: in the section whose lines they're written in.
				const int32 Section = SectionAtLine(Run[0]->Line);
				while (MainNodeSection.Num() < Doc.Main.Nodes.Num())
				{
					MainNodeSection.Add(INDEX_NONE);
				}
				for (int32 Member = Before; Member < Doc.Main.Nodes.Num(); ++Member)
				{
					MainNodeSection[Member] = Section;
				}
			}

			if (!AssignIdsAndPositions())
			{
				return false;
			}
			// Each node's section, by its Section node's NodeID (now that every node has one).
			for (int32 Member = 0; Member < MainNodeSection.Num() && Member < Doc.Main.Nodes.Num(); ++Member)
			{
				if (SectionNodes.IsValidIndex(MainNodeSection[Member]))
				{
					Doc.Main.Nodes[Member].SectionID = Doc.Main.Nodes[SectionNodes[MainNodeSection[Member]]].NodeID;
				}
			}
			return true;
		}

		/** The section (an index into SectionNodes) whose lines Line is among, or INDEX_NONE for the main graph's own. */
		int32 SectionAtLine(int32 Line) const
		{
			int32 Section = INDEX_NONE;
			for (const TPair<int32, int32>& Region : SectionRegions)
			{
				if (Region.Key < Line)
				{
					Section = Region.Value;
				}
			}
			return GraphForLine(Line) < 0 ? Section : INDEX_NONE;
		}

	private:
		FBangoGraphDocument& Doc;
		FBangoCompileError& Error;
		FString FileName;
		TArray<FString> Lines;

		TArray<FTarget> MainTargets;
		TArray<TArray<FTarget>> FunctionTargets;
		TArray<int32> FunctionStart;
		TArray<int32> FunctionEnd;

		TArray<FPending> Pending;
		TSet<int64> UsedIds;
		int64 MaxId = 0;
		/** A failure found while building chains (which return node indexes, not success). */
		bool bFailed = false;

		FBangoGraph& GraphAt(int32 Graph) { return Graph < 0 ? Doc.Main : Doc.Functions[Graph]; }

		using FStmtList = TArray<const FBangoStmt*>;

		/**
		 * Sections (=== name ===): each one's Section node in the main graph, in order; per main graph node, the section
		 * it's in (an index into SectionNodes, or INDEX_NONE); and each header's line with its section (INDEX_NONE for
		 * `=====`), in order, for the disconnected nodes written between them.
		 */
		TArray<int32> SectionNodes;
		TArray<int32> MainNodeSection;
		TArray<TPair<int32, int32>> SectionRegions;

		bool Fail(int32 Line, const FString& Message)
		{
			Error = FBangoCompileError();
			Error.FileName = FileName;
			Error.Line = Line;
			Error.Column = 1;
			Error.Message = Message;
			return false;
		}

		FString NodeText(const FBangoStmt& Stmt) const
		{
			const int32 LineIndex = Stmt.Node.Line - 1;
			if (!Lines.IsValidIndex(LineIndex) || Stmt.Node.TextEnd <= Stmt.Node.TextBegin)
			{
				return FString();
			}
			return Lines[LineIndex].Mid(Stmt.Node.TextBegin - 1, Stmt.Node.TextEnd - Stmt.Node.TextBegin);
		}

		static FString FunctionSignature(const FBangoFunction& Function)
		{
			FString Result = Function.bReturnsVoid ? FString(TEXT("void")) : Function.ReturnType.ToString();
			Result += TEXT(" ");
			Result += Function.Name;
			Result += TEXT("(");
			for (int32 i = 0; i < Function.Params.Num(); ++i)
			{
				if (i > 0)
				{
					Result += TEXT(", ");
				}
				Result += Function.Params[i].Type.ToString();
				Result += TEXT(" ");
				Result += Function.Params[i].Name;
			}
			Result += TEXT(")");
			return Result;
		}

		/**
		 * Reads the global and scriptVar declarations at Block[Start...] (the top of a graph) into the file's Globals
		 * and the graph's ScriptVars, and returns the index of the first statement after them (a local's declaration
		 * is a node). A global's value is its default (FBangoGraphDecl::Value).
		 */
		int32 ReadDecls(int32 Graph, const FBangoBlock& Block, int32 Start, TArray<FTarget>& Targets)
		{
			int32 i = Start;
			for (; i < Block.Num(); ++i)
			{
				const FBangoVarDeclStmt* Decl = Block[i]->As<FBangoVarDeclStmt>();
				if (!Decl || Decl->IsLocal() || Decl->IsGlobalAssignment())
				{
					break; // code: a node
				}
				// Globals go at the top of the file, before the main graph's script variables.
				if (Decl->bGlobal && (Graph >= 0 || Doc.Main.ScriptVars.Num() > 0))
				{
					break; // BuildNode fails on it
				}
				FBangoGraphDecl Out;
				Out.Type = Decl->Type.ToString();
				Out.Name = Decl->Name;
				Out.bPersistent = Decl->bPersistent;
				if (Decl->Init.IsValid())
				{
					Out.bHasValue = true;
					Out.Value = DeclValueText(*Decl);
				}
				FTarget Target;
				Target.Line = Decl->Node.Line > 0 ? Decl->Node.Line : Decl->Loc.Line;
				Target.Graph = Graph;
				Target.bGlobal = Decl->bGlobal;
				if (Decl->bGlobal)
				{
					Target.Decl = Doc.Globals.Add(Out);
				}
				else
				{
					Target.Decl = GraphAt(Graph).ScriptVars.Add(Out);
				}
				Targets.Add(Target);
			}
			return i;
		}

		/** The text of a declaration's value: after its `=` (the first one; a type and a name have none). */
		FString DeclValueText(const FBangoVarDeclStmt& Decl) const
		{
			const FString Text = NodeText(Decl);
			int32 Equals = INDEX_NONE;
			return Text.FindChar(TEXT('='), Equals) ? Text.Mid(Equals + 1, Text.Len() - Equals - 1).TrimStartAndEnd() : FString();
		}

		/** Builds Block[Start...] as a chain in Graph and returns the index of its first node (or INDEX_NONE). */
		/** A statement nothing after it is reached from (but a goto): goto, return, done, break, continue. */
		static bool IsJumpAway(const FBangoStmt& Stmt)
		{
			return !Stmt.bDisabled && (Stmt.Kind == EBangoStmtKind::Goto || Stmt.Kind == EBangoStmtKind::Return || Stmt.Kind == EBangoStmtKind::Done
				|| Stmt.Kind == EBangoStmtKind::Break || Stmt.Kind == EBangoStmtKind::Continue);
		}

		/**
		 * The block's chain, from Start. Labelled sections: a `done;` without `//@` that's followed by a label (and not
		 * after another jump away) has no node: it's what the writer adds for an unwired chain end. A label after one,
		 * or after any other jump away, starts a chain of its own with nothing wired into it.
		 */
		int32 BuildChain(int32 Graph, const FBangoBlock& Block, int32 Start, TArray<FTarget>* Targets, int32 Owner = INDEX_NONE, int32 Branch = INDEX_NONE)
		{
			FStmtList List;
			for (int32 i = Start; i < Block.Num(); ++i)
			{
				List.Add(Block[i].Get());
			}
			return BuildChainOf(Graph, List, Targets, Owner, Branch);
		}

		/** BuildChain, for statements that aren't one block of the AST (the main graph's code around its sections). */
		int32 BuildChainOf(int32 Graph, const FStmtList& Block, TArray<FTarget>* Targets, int32 Owner = INDEX_NONE, int32 Branch = INDEX_NONE)
		{
			const int32 Start = 0;
			int32 First = INDEX_NONE;
			int32 Previous = INDEX_NONE;
			bool bChainEnded = false;
			FString PendingBadge; // a label read as the next node's badge
			bool bInBlockChain = true; // false once a section starts
			for (int32 i = Start; i < Block.Num(); ++i)
			{
				const FBangoStmt& Stmt = *Block[i];
				const bool bLabelNext = i + 1 < Block.Num() && Block[i + 1]->Kind == EBangoStmtKind::Label;
				if (Stmt.Kind == EBangoStmtKind::Done && !Stmt.bDisabled && !Stmt.Node.bHasMetadata && bLabelNext && (i == Start || !IsJumpAway(*Block[i - 1])))
				{
					bChainEnded = true;
					continue;
				}
				if (bChainEnded && Stmt.Kind == EBangoStmtKind::Label)
				{
					Previous = INDEX_NONE; // a section: nothing leads into it
					bInBlockChain = false;
				}
				bChainEnded = false;
				// A label without `//@` followed by a statement that becomes a node with an input: that node's badge.
				if (Stmt.Kind == EBangoStmtKind::Label && !Stmt.bDisabled && !Stmt.Node.bHasMetadata && i + 1 < Block.Num()
					&& !Stmt.As<FBangoLabelStmt>()->Name.IsEmpty())
				{
					const FBangoStmt& Next = *Block[i + 1];
					const bool bHiddenDone = Next.Kind == EBangoStmtKind::Done && !Next.Node.bHasMetadata;
					const FBangoGotoStmt* NextJump = Next.As<FBangoGotoStmt>();
					if (!bHiddenDone && !(NextJump && NextJump->bThenJump) && Bango::CanHaveLabelBadge(NodeKindFor(Next.Kind)))
					{
						PendingBadge = Stmt.As<FBangoLabelStmt>()->Name;
						continue;
					}
				}
				// A Then jump (`statement -> label;`) goes on its statement's node, unless something other than a label
				// follows it (it can't then be written back as one: it stays a Go To node).
				if (const FBangoGotoStmt* Jump = Stmt.As<FBangoGotoStmt>(); Jump && Jump->bThenJump && Previous != INDEX_NONE
					&& (bLabelNext || i + 1 == Block.Num()))
				{
					GraphAt(Graph).Nodes[Previous].ThenGoto = Jump->Name;
					bChainEnded = IsJumpAway(Stmt) && bLabelNext;
					continue;
				}
				const int32 Node = BuildNode(Graph, Stmt, Targets);
				if (!PendingBadge.IsEmpty())
				{
					GraphAt(Graph).Nodes[Node].InLabel = MoveTemp(PendingBadge);
					PendingBadge.Reset();
				}
				if (Previous == INDEX_NONE && !bInBlockChain)
				{
					FBangoGraphDocument::FSectionHome& Home = Doc.SectionHomes.AddDefaulted_GetRef();
					Home.Graph = Graph;
					Home.Label = Node;
					Home.Owner = Owner;
					Home.Branch = Branch;
				}
				if (Previous != INDEX_NONE)
				{
					GraphAt(Graph).Nodes[Previous].Next = Node;
				}
				else if (bInBlockChain && First == INDEX_NONE)
				{
					First = Node;
				}
				Previous = Node;
				bChainEnded = IsJumpAway(Stmt) && bLabelNext;
			}
			return First;
		}

		int32 BuildNode(int32 Graph, const FBangoStmt& Stmt, TArray<FTarget>* Targets)
		{
			const FBangoVarDeclStmt* VarDecl = Stmt.As<FBangoVarDeclStmt>();
			if (VarDecl && !VarDecl->IsLocal() && !VarDecl->IsGlobalAssignment())
			{
				const FBangoVarDeclStmt* Decl = VarDecl;
				// scriptVars, and globals without a value or with a default, are only at the top of a graph (ReadDecls);
				// there's no node for one anywhere else.
				if (!bFailed)
				{
					Fail(Decl->Loc.Line, Decl->bGlobal
						? FString::Printf(TEXT("'%s' is declared here without a value, or with a default ('?='), but those go at the top of the file, after the settings lines (#inputs and the others). Move it there in the text, or set it here with '=', then open the script again."), *Decl->Name)
						: FString::Printf(TEXT("'%s' is declared here, but scriptVars are declared at the top of their script or function. Move it there in the text (or drop 'scriptVar' to make it a local), then open the script again."), *Decl->Name));
					bFailed = true;
				}
			}
			const int32 Index = GraphAt(Graph).Nodes.Num();
			{
				FBangoGraphNode& Node = GraphAt(Graph).Nodes.AddDefaulted_GetRef();
				Node.Kind = NodeKindFor(Stmt.Kind);
				Node.Text = NodeText(Stmt);
				if (VarDecl && VarDecl->IsGlobalAssignment())
				{
					// `global bool b = true`: the node's text is without its keyword (`persistent bool b = true` for a persistent one).
					Node.Kind = EBangoGraphNodeKind::Global;
					Node.Text = Bango::MakeGlobalNodeText(Node.Text);
				}
				Node.bDisabled = Stmt.bDisabled;
				if (const FBangoCallStmt* OnceCall = Stmt.As<FBangoCallStmt>(); OnceCall && OnceCall->bOnce)
				{
					Node.bOnce = true;
					Node.OnceUid = OnceCall->OnceUid;
				}
				else if (const FBangoBlockCallStmt* OnceBlock = Stmt.As<FBangoBlockCallStmt>(); OnceBlock && OnceBlock->bOnce)
				{
					Node.bOnce = true;
					Node.OnceUid = OnceBlock->OnceUid;
				}
				if (Stmt.Node.bHasMetadata)
				{
					Node.NodeID = Stmt.Node.NodeID;
					Node.X = Stmt.Node.X;
					Node.Y = Stmt.Node.Y;
				}
				else
				{
					Node.NodeID = -1;
					FPending P;
					P.Graph = Graph;
					P.Node = Index;
					Pending.Add(P);
				}
			}
			if (Targets)
			{
				FTarget Target;
				Target.Line = Stmt.Node.Line;
				Target.Graph = Graph;
				Target.Node = Index;
				Targets->Add(Target);
			}

			if (const FBangoIfStmt* If = Stmt.As<FBangoIfStmt>())
			{
				const int32 TrueNode = BuildChain(Graph, If->Then, 0, Targets, Index, 0);
				const int32 FalseNode = BuildChain(Graph, If->Else, 0, Targets, Index, 1);
				GraphAt(Graph).Nodes[Index].Branches[0] = TrueNode;
				GraphAt(Graph).Nodes[Index].Branches[1] = FalseNode;
			}
			else if (const FBangoWhileStmt* While = Stmt.As<FBangoWhileStmt>())
			{
				const int32 Body = BuildChain(Graph, While->Body, 0, Targets, Index, 0);
				GraphAt(Graph).Nodes[Index].Branches[0] = Body;
			}
			else if (const FBangoForStmt* For = Stmt.As<FBangoForStmt>())
			{
				const int32 Body = BuildChain(Graph, For->Body, 0, Targets, Index, 0);
				GraphAt(Graph).Nodes[Index].Branches[0] = Body;
			}
			else if (const FBangoForEachStmt* ForEach = Stmt.As<FBangoForEachStmt>())
			{
				const int32 Body = BuildChain(Graph, ForEach->Body, 0, Targets, Index, 0);
				GraphAt(Graph).Nodes[Index].Branches[0] = Body;
			}
			else if (const FBangoSequenceStmt* Sequence = Stmt.As<FBangoSequenceStmt>())
			{
				TArray<int32> Outputs;
				for (const FBangoBlock& Block : Sequence->Blocks)
				{
					Outputs.Add(BuildChain(Graph, Block, 0, Targets, Index, Outputs.Num()));
				}
				GraphAt(Graph).Nodes[Index].Branches = MoveTemp(Outputs);
			}
			else if (const FBangoSpawnStmt* Spawn = Stmt.As<FBangoSpawnStmt>())
			{
				const int32 Body = BuildChain(Graph, Spawn->Body, 0, Targets, Index, 0);
				GraphAt(Graph).Nodes[Index].Branches[0] = Body;
			}
			else if (const FBangoBlockCallStmt* BlockCall = Stmt.As<FBangoBlockCallStmt>())
			{
				if (BlockCall->bEntries)
				{
					// An entry list: a row per entry, its condition as written, and its block on its output.
					TArray<int32> Outputs;
					TArray<FString> Conditions;
					TArray<bool> Disabled;
					TArray<int32> Slots;
					TArray<int32> Ids;
					TArray<FString> Gotos;
					TArray<uint8> Flags;
					TArray<FString> CustomFlags;
					for (const FBangoEntry& Entry : BlockCall->Entries)
					{
						const int32 LineIndex = Entry.Loc.Line - 1;
						Conditions.Add(Entry.Condition && Lines.IsValidIndex(LineIndex) && Entry.ConditionEnd > Entry.ConditionBegin
							? Lines[LineIndex].Mid(Entry.ConditionBegin - 1, Entry.ConditionEnd - Entry.ConditionBegin) : FString());
						Disabled.Add(Entry.bDisabled);
						Slots.Add(Entry.Slot);
						Ids.Add(Entry.Id);
						Gotos.Add(Entry.GotoLabel);
						Flags.Add((Entry.bOnce ? Bango::GraphEntryOnce : 0) | (Entry.bFallback ? Bango::GraphEntryFallback : 0) | (Entry.bTailOnly ? Bango::GraphEntryTailOnly : 0)
							| (Entry.bHasId ? 0 : Bango::GraphEntryKeyed));
						FString EntryCustom;
						for (const FString& Flag : Entry.Flags)
						{
							EntryCustom += (EntryCustom.IsEmpty() ? TEXT("") : TEXT(" ")) + Flag;
						}
						CustomFlags.Add(EntryCustom);
						Outputs.Add(BuildChain(Graph, Entry.Body, 0, Targets));
					}
					// Each entry's command (its output's node) is laid out without the ID its entry line gives it (one
					// keyed by its text has no ID: its parameters are all its own).
					for (int32 Entry = 0; Entry < Outputs.Num(); ++Entry)
					{
						if (GraphAt(Graph).Nodes.IsValidIndex(Outputs[Entry]) && (Flags[Entry] & Bango::GraphEntryKeyed) == 0)
						{
							GraphAt(Graph).Nodes[Outputs[Entry]].bEntryCommand = true;
						}
					}
					FBangoGraphNode& Node = GraphAt(Graph).Nodes[Index];
					Node.bEntries = true;
					Node.Branches = MoveTemp(Outputs);
					Node.CaseValues = MoveTemp(Conditions);
					Node.EntryDisabled = MoveTemp(Disabled);
					Node.bEntryDefault = false;
					Node.EntrySlots = MoveTemp(Slots);
					Node.EntryIds = MoveTemp(Ids);
					Node.EntryGotos = MoveTemp(Gotos);
					Node.EntryFlags = MoveTemp(Flags);
					Node.EntryCustomFlags = MoveTemp(CustomFlags);
				}
				else
				{
					const int32 Body = BuildChain(Graph, BlockCall->Body, 0, Targets, Index, 0);
					GraphAt(Graph).Nodes[Index].Branches[0] = Body;
				}
			}
			else if (const FBangoWaitUntilStmt* Wait = Stmt.As<FBangoWaitUntilStmt>())
			{
				if (Wait->bHasTimeout)
				{
					const int32 Body = BuildChain(Graph, Wait->TimeoutBlock, 0, Targets, Index, 0);
					GraphAt(Graph).Nodes[Index].Branches[0] = Body;
				}
			}
			else if (const FBangoSwitchStmt* Switch = Stmt.As<FBangoSwitchStmt>())
			{
				TArray<int32> Outputs;
				TArray<FString> Values;
				for (const FBangoSwitchCase& Case : Switch->Cases)
				{
					const int32 LineIndex = Case.Loc.Line - 1;
					Values.Add(Lines.IsValidIndex(LineIndex) && Case.ValuesEnd > Case.ValuesBegin
						? Lines[LineIndex].Mid(Case.ValuesBegin - 1, Case.ValuesEnd - Case.ValuesBegin) : FString());
					Outputs.Add(BuildChain(Graph, Case.Body, 0, Targets, Index, Outputs.Num()));
				}
				Outputs.Add(Switch->bHasDefault ? BuildChain(Graph, Switch->Default, 0, Targets, Index, Outputs.Num()) : INDEX_NONE);
				GraphAt(Graph).Nodes[Index].Branches = MoveTemp(Outputs);
				GraphAt(Graph).Nodes[Index].CaseValues = MoveTemp(Values);
			}
			return Index;
		}

		static void SortTargets(TArray<FTarget>& Targets)
		{
			// Insertion sort by line; target lists are built nearly in order.
			for (int32 i = 1; i < Targets.Num(); ++i)
			{
				const FTarget Item = Targets[i];
				int32 j = i - 1;
				while (j >= 0 && Targets[j].Line > Item.Line)
				{
					Targets[j + 1] = Targets[j];
					--j;
				}
				Targets[j + 1] = Item;
			}
		}

		static void AppendDeclComment(FBangoGraphDecl& Decl, const FString& Text)
		{
			FString Line = Text;
			if (Line.Len() > 0 && Line[0] == TEXT(' '))
			{
				Line = Line.Mid(1, Line.Len() - 1);
			}
			if (!Decl.Comment.IsEmpty())
			{
				Decl.Comment += TEXT("\n");
			}
			Decl.Comment += Line;
		}

		static void AppendComment(FBangoGraphNode& Node, const FString& Text)
		{
			FString Line = Text;
			if (Line.Len() > 0 && Line[0] == TEXT(' '))
			{
				Line = Line.Mid(1, Line.Len() - 1);
			}
			if (!Node.Comment.IsEmpty())
			{
				Node.Comment += TEXT("\n");
			}
			Node.Comment += Line;
		}

		/**
		 * Gives each comment to a node: a comment after code on a statement line goes to that statement;
		 * other comments go to the next node below them in the same graph (a function's own comments
		 * stay in it), or to the graph's last node if there is none below.
		 */
		void AttachComments(const TArray<const FBangoSourceComment*>& Comments)
		{
			for (const FBangoSourceComment* Comment : Comments)
			{
				const int32 Graph = GraphForLine(Comment->Line);
				const TArray<FTarget>& Targets = Graph < 0 ? MainTargets : FunctionTargets[Graph];
				AttachTo(Targets, *Comment);
			}
		}

		void AttachTo(const TArray<FTarget>& Targets, const FBangoSourceComment& Comment)
		{
			const FTarget* Chosen = nullptr;
			if (!Comment.bOwnLine)
			{
				for (const FTarget& Target : Targets)
				{
					if (Target.Line == Comment.Line)
					{
						Chosen = &Target;
						break;
					}
				}
			}
			if (!Chosen)
			{
				for (const FTarget& Target : Targets)
				{
					if (Target.Line > Comment.Line)
					{
						Chosen = &Target;
						break;
					}
				}
			}
			if (!Chosen && Targets.Num() > 0)
			{
				Chosen = &Targets.Last();
			}

			if (Chosen && Chosen->Decl != INDEX_NONE)
			{
				FBangoGraphDecl& Decl = Chosen->bGlobal ? Doc.Globals[Chosen->Decl] : GraphAt(Chosen->Graph).ScriptVars[Chosen->Decl];
				AppendDeclComment(Decl, Comment.Text);
			}
			else if (Chosen)
			{
				AppendComment(GraphAt(Chosen->Graph).Nodes[Chosen->Node], Comment.Text);
			}
			else
			{
				AppendComment(Doc.Main.Nodes[0], Comment.Text);
			}
		}

		/** -1 for the main graph, else the index of the function whose lines contain Line. */
		int32 GraphForLine(int32 Line) const
		{
			for (int32 i = 0; i < FunctionStart.Num(); ++i)
			{
				if (Line >= FunctionStart[i] && Line <= FunctionEnd[i])
				{
					return i;
				}
			}
			return -1;
		}

		/** Reads a block of `//~` lines as a chain of disconnected nodes. */
		bool BuildDetachedRun(const TArray<const FBangoSourceComment*>& Run)
		{
			const int32 FirstLine = Run[0]->Line;
			const int32 Graph = GraphForLine(FirstLine);
			if (GraphForLine(Run.Last()->Line) != Graph)
			{
				return Fail(FirstLine, TEXT("These disconnected-node (//~) lines run past the end of a function."));
			}

			// Rebuild the lines with the same line numbers, so errors and metadata line up with the file.
			FString Snippet;
			for (int32 i = 1; i < FirstLine; ++i)
			{
				Snippet += TEXT("\n");
			}
			for (int32 i = 0; i < Run.Num(); ++i)
			{
				FString Text = Run[i]->Text.Mid(1, Run[i]->Text.Len() - 1); // drop '~'
				if (Text.Len() > 0 && Text[0] == TEXT(' '))
				{
					Text = Text.Mid(1, Text.Len() - 1);
				}
				if (i > 0)
				{
					Snippet += TEXT("\n");
				}
				Snippet += Text;
			}

			FBangoScript SnippetScript;
			FBangoCompileError SnippetError;
			if (!Bango::ParseScript(Snippet, FileName, SnippetScript, SnippetError))
			{
				Error = SnippetError;
				Error.Message = FString(TEXT("In the disconnected nodes (//~ lines): ")) + SnippetError.Message;
				return false;
			}
			if (SnippetScript.Functions.Num() > 0)
			{
				return Fail(SnippetScript.Functions[0]->Loc.Line, TEXT("Disconnected nodes (//~ lines) can't contain a function."));
			}
			if (SnippetScript.GetParams())
			{
				return Fail(SnippetScript.TopLevel[0]->Loc.Line, TEXT("Disconnected nodes (//~ lines) can't contain an inputs line."));
			}
			if (SnippetScript.TopLevel.Num() == 0)
			{
				return true;
			}
			for (const FBangoStmtPtr& Stmt : SnippetScript.TopLevel)
			{
				if (Stmt->Kind == EBangoStmtKind::Section)
				{
					return Fail(Stmt->Loc.Line, TEXT("Disconnected nodes (//~ lines) can't contain a section's header (=== name ===): a Section node is always part of the script."));
				}
				const FBangoVarDeclStmt* Decl = Stmt->As<FBangoVarDeclStmt>();
				if (Decl && !Decl->IsLocal())
				{
					return Fail(Stmt->Loc.Line, TEXT("Disconnected nodes (//~ lines) can't contain a global or scriptVar declaration: those go at the top of their script or function."));
				}
			}

			TArray<FString> SavedLines = MoveTemp(Lines);
			SplitLines(Snippet, Lines);
			TArray<FTarget> SnippetTargets;
			BuildChain(Graph, SnippetScript.TopLevel, 0, &SnippetTargets);
			SortTargets(SnippetTargets);
			for (const FBangoSourceComment& Comment : SnippetScript.Comments)
			{
				AttachTo(SnippetTargets, Comment);
			}
			Lines = MoveTemp(SavedLines);
			return true;
		}

		bool CollectIds(const FBangoGraph& Graph)
		{
			for (int32 i = 1; i < Graph.Nodes.Num(); ++i)
			{
				const int64 Id = Graph.Nodes[i].NodeID;
				if (Id < 0)
				{
					continue;
				}
				if (UsedIds.Contains(Id))
				{
					return Fail(0, FString::Printf(TEXT("Node ID %lld is used more than once in this file (check the disconnected-node //~ lines)."), Id));
				}
				UsedIds.Add(Id);
				MaxId = Id > MaxId ? Id : MaxId;
			}
			return true;
		}

		/** Places a node that has no position next to the node that leads into it. */
		void PlaceFrom(FBangoGraph& Graph, int32 From, int32 To, int32 Branch)
		{
			FBangoGraphNode& Target = Graph.Nodes[To];
			const FBangoGraphNode& Source = Graph.Nodes[From];
			Target.X = Source.X + AutoStepX;
			Target.Y = Source.Y + (Branch < 0 ? 0 : AutoStepY * (Branch + 1));
		}

		void PlaceGraph(FBangoGraph& Graph, const TSet<int64>& NeedsPosition)
		{
			// Walk from each node to the nodes it leads to, in node order (parents are always built first).
			TArray<bool> HasIncoming;
			HasIncoming.Init(false, Graph.Nodes.Num());
			int32 LowestY = 0;
			for (int32 i = 0; i < Graph.Nodes.Num(); ++i)
			{
				FBangoGraphNode& Node = Graph.Nodes[i];
				if (i > 0 && !HasIncoming[i] && NeedsPosition.Contains(Node.NodeID))
				{
					// A disconnected chain with no position: put it below everything else.
					Node.X = 0;
					Node.Y = LowestY + AutoStepY * 2;
				}
				LowestY = Node.Y > LowestY ? Node.Y : LowestY;

				const int32 Count = Bango::GetGraphNodeBranchCount(Node);
				for (int32 Branch = -1; Branch < Count; ++Branch)
				{
					const int32 To = Branch < 0 ? Node.Next : Node.Branches[Branch];
					if (To == INDEX_NONE)
					{
						continue;
					}
					HasIncoming[To] = true;
					if (NeedsPosition.Contains(Graph.Nodes[To].NodeID))
					{
						PlaceFrom(Graph, i, To, Branch);
					}
				}
			}
		}

		bool AssignIdsAndPositions()
		{
			if (!CollectIds(Doc.Main))
			{
				return false;
			}
			for (const FBangoGraph& Graph : Doc.Functions)
			{
				if (!CollectIds(Graph))
				{
					return false;
				}
			}

			TSet<int64> NeedsPosition;
			for (const FPending& P : Pending)
			{
				const int64 Id = ++MaxId;
				GraphAt(P.Graph).Nodes[P.Node].NodeID = Id;
				NeedsPosition.Add(Id);
			}

			PlaceGraph(Doc.Main, NeedsPosition);
			for (FBangoGraph& Graph : Doc.Functions)
			{
				PlaceGraph(Graph, NeedsPosition);
			}
			return true;
		}
	};
}

namespace Bango
{
	bool BuildGraph(const FString& Source, const FString& FileName, FBangoGraphDocument& OutDocument, FBangoCompileError& OutError)
	{
		OutDocument = FBangoGraphDocument();
		FBangoScript Script;
		if (!ParseScript(Source, FileName, Script, OutError))
		{
			return false;
		}
		BangoGraphPrivate::FBuilder Builder(OutDocument, OutError, FileName);
		if (!Builder.Run(Source, Script))
		{
			OutDocument = FBangoGraphDocument();
			return false;
		}

		// Store functions in the order they're written.
		const TArray<int32> Order = GetFunctionWriteOrder(OutDocument);
		TArray<FBangoGraph> Sorted;
		for (int32 Index : Order)
		{
			Sorted.Add(MoveTemp(OutDocument.Functions[Index]));
		}
		OutDocument.Functions = MoveTemp(Sorted);
		return true;
	}
}

namespace Bango
{
	const TCHAR* GetScriptInputHeadingComment()
	{
		return TEXT(" ============ SCRIPT INPUTS ===================");
	}

	const TCHAR* GetGlobalVarsHeadingComment()
	{
		return TEXT(" ============ GLOBAL VARS =====================");
	}

	const TCHAR* GetScriptVarsHeadingComment()
	{
		return TEXT(" ============ SCRIPT VARS =====================");
	}

	const TCHAR* GetScriptBodyHeadingComment()
	{
		return TEXT(" ============ SCRIPT BODY =====================");
	}

	const TCHAR* GetFunctionsHeadingComment()
	{
		return TEXT(" ============ FUNCTIONS =======================");
	}

	bool IsSectionHeadingComment(const FString& CommentText)
	{
		return CommentText.TrimStart().StartsWith(TEXT("===="), ESearchCase::CaseSensitive);
	}

	bool IsFunctionSeparatorComment(const FString& CommentText)
	{
		// Any line of dashes (`// --------`, of any length from ten): between functions it's a divider, as files used
		// to have there and as typed by hand. It's dropped, not kept as the next function's comment.
		const FString Trimmed = CommentText.TrimStartAndEnd();
		if (Trimmed.Len() < 10)
		{
			return false;
		}
		for (int32 i = 0; i < Trimmed.Len(); ++i)
		{
			if (Trimmed[i] != TEXT('-'))
			{
				return false;
			}
		}
		return true;
	}
}

FString Bango::GetNodeLabel(const FBangoGraphNode& Node)
{
	return (Node.Kind == EBangoGraphNodeKind::Label || Node.Kind == EBangoGraphNodeKind::Section ? Node.Text : Node.InLabel).TrimStartAndEnd();
}

TArray<int32> Bango::GetSectionNodes(const FBangoGraph& Graph)
{
	TArray<int32> Result;
	for (int32 i = 1; i < Graph.Nodes.Num(); ++i)
	{
		if (Graph.Nodes[i].Kind == EBangoGraphNodeKind::Section)
		{
			Result.Add(i);
		}
	}
	Result.Sort([&Graph](int32 A, int32 B)
	{
		const FBangoGraphNode& NodeA = Graph.Nodes[A];
		const FBangoGraphNode& NodeB = Graph.Nodes[B];
		return NodeA.Y != NodeB.Y ? NodeA.Y < NodeB.Y : (NodeA.X != NodeB.X ? NodeA.X < NodeB.X : A < B);
	});
	return Result;
}

bool Bango::CanHaveLabelBadge(EBangoGraphNodeKind Kind)
{
	return Kind != EBangoGraphNodeKind::Entry && Kind != EBangoGraphNodeKind::Label && Kind != EBangoGraphNodeKind::Reroute && Kind != EBangoGraphNodeKind::Section;
}

bool Bango::IsAutoLabelName(const FString& Name)
{
	if (Name.Len() < 2 || Name[0] != TEXT('_'))
	{
		return false;
	}
	for (int32 i = 1; i < Name.Len(); ++i)
	{
		if (Name[i] < TEXT('0') || Name[i] > TEXT('9'))
		{
			return false;
		}
	}
	return true;
}
