#include "BangoGraph.h"
#include "BangoGraphEdit.h"
#include "BangoGraphLayout.h"
#include "BangoCommand.h"

// Graph -> text. See BangoGraph.h for the graph shape.

namespace BangoGraphWriterPrivate
{
	/** Bango::SetGraphCommands'. */
	static const IBangoCommandLookup* GraphCommands = nullptr;

	/**
	 * Whether Node is a call of a command with entries that keeps their jumps for later (EntryJumpsKeptWhen): its
	 * argument for that parameter is written as the value the command names (`Prompts(DEFERRED)`).
	 */
	static bool KeepsEntryJumps(const FBangoGraphNode& Node)
	{
		if (!GraphCommands || Node.Kind != EBangoGraphNodeKind::BlockCall || !Node.bEntries || Node.bDisabled)
		{
			return false;
		}
		FBangoNodeLayoutContext Context;
		Context.Commands = GraphCommands;
		const FBangoNodeLayout Layout = Bango::GetNodeLayout(Node, false, Context);
		const FBangoCommandSignature* Signature = Layout.CallName.IsEmpty() ? nullptr : GraphCommands->FindCommand(Layout.CallName);
		if (!Signature || Signature->KeptJumpsParam.IsEmpty())
		{
			return false;
		}
		const FBangoNodeField* Field = Layout.Fields.FindByPredicate([Signature](const FBangoNodeField& Each) { return Each.Label.Equals(Signature->KeptJumpsParam, ESearchCase::CaseSensitive); });
		return Field && Field->bPresent && Field->Text.TrimStartAndEnd().Equals(Signature->KeptJumpsValue, ESearchCase::CaseSensitive);
	}

	/** Matches the parser's nesting limit, so everything written can be read back. */
	static constexpr int32 MaxNestingDepth = 64;

	/** Lines longer than this don't push every //@ comment further right. */
	static constexpr int32 MaxMetadataColumn = 100;

	static constexpr int32 TabWidth = 4;

	struct FOutLine
	{
		/** Tabs before the line (before the //~ marker on disconnected lines). */
		int32 Indent = 0;
		/** For disconnected lines: tabs after the //~ marker. -1 for ordinary lines. */
		int32 DetachedIndent = -1;
		FString Code;
		/** An empty line between two nodes of a disconnected chain: written as a bare `//~`, so the chain stays in one piece. */
		bool bDetachedSpacer = false;
		bool bHasMetadata = false;
		int64 NodeID = 0;
		int32 X = 0;
		int32 Y = 0;
		/** A reroute line's later reroutes, written after the first: `//@7(4, 9) @8(8, 13)`. */
		TArray<const FBangoGraphNode*> MoreReroutes;

		int32 Width() const
		{
			int32 Result = Indent * TabWidth + Code.Len();
			if (DetachedIndent >= 0)
			{
				Result += 4 + DetachedIndent * TabWidth; // "//~ "
			}
			return Result;
		}
	};

	class FWriter
	{
	public:
		FWriter(FString& InError, bool bInCompact, bool bInFunctionsHeading) : Error(InError), bCompact(bInCompact), bFunctionsHeading(bInFunctionsHeading) {}

		bool Run(const FBangoGraphDocument& Doc, FString& OutText)
		{
			if (!CheckGraph(Doc.Main, TEXT("the main graph")))
			{
				return false;
			}
			for (const FBangoGraph& Function : Doc.Functions)
			{
				if (!CheckGraph(Function, FString::Printf(TEXT("function '%s'"), *Function.Name)))
				{
					return false;
				}
			}

			// The description comes first: nothing may come before it. The heading after it gives it its blank line.
			AddComment(Doc.Description, 0, -1);

			// The script's settings (SCRIPT CONFIG in the editor), under the description and above every heading.
			// A compact script isn't saved with the graph editor's layout, so it doesn't keep the flag that asks for it.
			const bool bWriteUsesGraphEditor = Doc.bUsesGraphEditor && !bCompact;
			if (Doc.bHasLocNamespace || bWriteUsesGraphEditor)
			{
				if (Out.Num() > 0)
				{
					AddBlank();
				}
				if (Doc.bHasLocNamespace)
				{
					AddCode(0, -1, FString(TEXT("#TEXT_NAMESPACE ")) + Bango::MakeStringLiteral(Doc.LocNamespace), nullptr);
				}
				if (bWriteUsesGraphEditor)
				{
					AddCode(0, -1, TEXT("#USES_GRAPH_EDITOR"), nullptr);
				}
			}

			// Main graph. Each part gets a section heading (// ==== ...) above it, if it has anything.
			const FBangoGraphNode& MainEntry = Doc.Main.Nodes[0];
			if (!MainEntry.Text.IsEmpty() || !MainEntry.Comment.IsEmpty())
			{
				AddHeading(Bango::GetScriptInputHeadingComment());
				AddComment(MainEntry.Comment, 0, -1);
				// An empty inputs line still anchors the entry node's comment.
				AddCode(0, -1, FString(TEXT("#inputs (")) + MainEntry.Text + TEXT(")"), nullptr);
			}
			// The declarations: globals, then the main graph's locals.
			if (Doc.Globals.Num() > 0)
			{
				AddHeading(Bango::GetGlobalVarsHeadingComment());
				WriteDecls(Doc.Globals, true, 0);
			}
			if (Doc.Main.ScriptVars.Num() > 0)
			{
				AddHeading(Bango::GetScriptVarsHeadingComment());
				WriteDecls(Doc.Main.ScriptVars, false, 0);
			}

			// The main graph's code and disconnected chains, under their heading if there are any.
			const int32 BodyStart = Out.Num();
			if (!WriteGraphBody(Doc.Main, 0))
			{
				return false;
			}
			if (Out.Num() > BodyStart)
			{
				TArray<FOutLine> Body;
				for (int32 i = BodyStart; i < Out.Num(); ++i)
				{
					if (Body.Num() > 0 || !IsBlankLine(Out[i]))
					{
						Body.Add(Out[i]); // without the blank lines it starts with: the heading has its own
					}
				}
				Out.SetNum(BodyStart);
				if (Body.Num() > 0)
				{
					AddHeading(Bango::GetScriptBodyHeadingComment());
					Out.Append(Body);
				}
			}

			// Functions, depth-first by first use: a FUNCTIONS heading before the first (in a compact script too: it's
			// the one heading those keep), and a blank line between the others. No line of dashes between them.
			bool bFirstFunction = true;
			for (int32 FunctionIndex : Bango::GetFunctionWriteOrder(Doc))
			{
				const FBangoGraph& Function = Doc.Functions[FunctionIndex];
				if (Out.Num() > 0)
				{
					AddBlank();
				}
				if (bFirstFunction && bFunctionsHeading)
				{
					AddCode(0, -1, FString(TEXT("//")) + Bango::GetFunctionsHeadingComment(), nullptr);
					AddBlank();
				}
				bFirstFunction = false;
				const FBangoGraphNode& Entry = Function.Nodes[0];
				AddComment(Entry.Comment, 0, -1);
				AddCode(0, -1, FString(TEXT("function ")) + Entry.Text, nullptr);
				AddCode(0, -1, TEXT("{"), nullptr);
				if (Function.ScriptVars.Num() > 0)
				{
					WriteDecls(Function.ScriptVars, false, 1);
					if (Entry.Next != INDEX_NONE)
					{
						AddBlank();
					}
				}
				if (!WriteGraphBody(Function, 1))
				{
					return false;
				}
				AddCode(0, -1, TEXT("}"), nullptr);
			}

			// Compact, a script without a description can start with a comment (no heading comes first): a blank line
			// above it keeps it from being read back as the description.
			if (bCompact)
			{
				// Skipped reroutes can leave blank lines in a row (or a disconnected chain of nothing): one is enough.
				TArray<FOutLine> Kept;
				for (FOutLine& Line : Out)
				{
					if (IsBlankLine(Line) && (Kept.Num() == 0 || IsBlankLine(Kept.Last())))
					{
						continue;
					}
					Kept.Add(MoveTemp(Line));
				}
				while (Kept.Num() > 0 && IsBlankLine(Kept.Last()))
				{
					Kept.Pop();
				}
				Out = MoveTemp(Kept);
			}
			if (bCompact && Doc.Description.IsEmpty() && Out.Num() > 0 && Out[0].DetachedIndent < 0 && Out[0].Code.StartsWith(TEXT("//"), ESearchCase::CaseSensitive)
				&& !Bango::IsSectionHeadingComment(Out[0].Code.Mid(2, Out[0].Code.Len() - 2))) // (the FUNCTIONS heading is never a description)
			{
				Out.Insert(FOutLine(), 0);
			}

			Format(OutText);
			return true;
		}

		/** For FindMovedSections: where the graph's sections are written, as the node and output whose block each is in. */
		void GetSectionBlocks(const FBangoGraph& Graph, TArray<int32>& OutLabels, TArray<int32>& OutOwners, TArray<int32>& OutBranches)
		{
			if (Graph.Nodes.Num() == 0)
			{
				return;
			}
			CountIncoming(Graph);
			FindSectionsById(Graph);
			PlaceSections(Graph);
			for (int32 Section = 0; Section < Sections.Num(); ++Section)
			{
				OutLabels.Add(Sections[Section]);
				OutOwners.Add(SectionBlock[Section].Owner);
				OutBranches.Add(SectionBlock[Section].Branch);
			}
		}

	private:
		FString& Error;
		/** No section headings and no node metadata (and so no reroutes): see FBangoGraphWriteOptions. */
		bool bCompact = false;
		/** The FUNCTIONS heading above the first function: always, except in an inline script's box (Options.bCompact). */
		bool bFunctionsHeading = true;
		/** Compact: the comments of reroutes skipped since the last node written (CarryComment). */
		FString CarriedComment;
		TArray<FOutLine> Out;

		/** Per node of the graph being written. */
		TArray<int32> Incoming;
		TArray<bool> Written;

		/** A block a chain is written in: the node whose output it's on, and which output (both -1: the graph's own). */
		struct FBlockKey
		{
			int32 Owner = INDEX_NONE;
			int32 Branch = INDEX_NONE;
			bool operator==(const FBlockKey& Other) const { return Owner == Other.Owner && Branch == Other.Branch; }
		};
		/** A section's own block (=== name ===): its Section node's, with no output of it (Bango::SectionBlockBranch). */
		static FBlockKey SectionKey(int32 Section)
		{
			FBlockKey Key;
			Key.Owner = Section;
			Key.Branch = Bango::SectionBlockBranch;
			return Key;
		}

		/** The main graph's Section nodes by NodeID (FindSectionsById). */
		TMap<int64, int32> SectionById;

		/** Per node: whether it's written as part of the script (not //~), the block its chain is in, and the chain's first node. */
		TArray<bool> Reached;
		TArray<FBlockKey> NodeBlock;
		TArray<int32> NodeHead;
		/** Labelled sections: chains that start with a label and have nothing wired in, and the block each is written in. */
		TArray<int32> Sections;
		TArray<FBlockKey> SectionBlock;
		/** While PlaceSections works: whether each section has a block yet (one without isn't marked, so its jumps don't count). */
		TArray<bool> SectionPlaced;
		/** The last node (not a reroute) of the chain WriteChain last finished, or -1 if it had none. */
		int32 LastChainNode = INDEX_NONE;

		bool Fail(const FString& Message)
		{
			Error = Message;
			return false;
		}

		/** `global int gold ?= 0;`, `scriptVar int _count = 0;` or `persistent scriptVar int _count ?= 0;`, each under its comment. Declarations have no metadata. */
		void WriteDecls(const TArray<FBangoGraphDecl>& Decls, bool bGlobal, int32 Indent)
		{
			for (const FBangoGraphDecl& Decl : Decls)
			{
				AddComment(Decl.Comment, Indent, -1);
				FString Code = FString(Decl.bPersistent ? TEXT("persistent ") : TEXT("")) + (bGlobal ? TEXT("global ") : TEXT("scriptVar "));
				Code += Decl.Type + TEXT(" ") + Decl.Name;
				if (Decl.bHasValue) // a script variable's starting value, or a global's or persistent one's default
				{
					Code += (bGlobal || Decl.bPersistent ? TEXT(" ?= ") : TEXT(" = ")) + Decl.Value;
				}
				AddCode(Indent, -1, Code + TEXT(";"), nullptr);
			}
		}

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

		static FString NodeName(const FBangoGraphNode& Node)
		{
			return FString::Printf(TEXT("node %lld (%s)"), Node.NodeID, *Bango::GetGraphNodeKindName(Node.Kind));
		}

		bool CheckLink(const FBangoGraph& Graph, int32 From, int32 To, const FString& GraphName)
		{
			if (To == INDEX_NONE)
			{
				return true;
			}
			if (!Graph.Nodes.IsValidIndex(To))
			{
				return Fail(FString::Printf(TEXT("In %s, %s is wired to a node that doesn't exist."), *GraphName, *NodeName(Graph.Nodes[From])));
			}
			if (To == 0)
			{
				return Fail(FString::Printf(TEXT("In %s, %s is wired into the entry node, which has no input."), *GraphName, *NodeName(Graph.Nodes[From])));
			}
			if (Graph.Nodes[To].Kind == EBangoGraphNodeKind::Section)
			{
				return Fail(FString::Printf(TEXT("In %s, %s is wired into %s, which has no input: a section runs only through 'visit' or 'goto'."), *GraphName, *NodeName(Graph.Nodes[From]), *NodeName(Graph.Nodes[To])));
			}
			return true;
		}

		bool CheckGraph(const FBangoGraph& Graph, const FString& GraphName)
		{
			if (Graph.Nodes.Num() == 0 || Graph.Nodes[0].Kind != EBangoGraphNodeKind::Entry)
			{
				return Fail(FString::Printf(TEXT("%s has no entry node."), *GraphName));
			}
			for (int32 i = 0; i < Graph.Nodes.Num(); ++i)
			{
				const FBangoGraphNode& Node = Graph.Nodes[i];
				if (i > 0 && Node.Kind == EBangoGraphNodeKind::Entry)
				{
					return Fail(FString::Printf(TEXT("%s has more than one entry node."), *GraphName));
				}
				if (Node.Kind == EBangoGraphNodeKind::Section && Graph.bIsFunction)
				{
					return Fail(FString::Printf(TEXT("In %s, %s: sections (=== name ===) are only in the script's main graph, not in a function."), *GraphName, *NodeName(Node)));
				}
				if (HasLineBreak(Node.Text))
				{
					return Fail(FString::Printf(TEXT("In %s, the text of %s has a line break. Each node's text must be one line."), *GraphName, *NodeName(Node)));
				}
				if (!CheckLink(Graph, i, Node.Next, GraphName))
				{
					return false;
				}
				const int32 Count = Bango::GetGraphNodeBranchCount(Node);
				if (Node.Kind == EBangoGraphNodeKind::Sequence && Count == 0)
				{
					return Fail(FString::Printf(TEXT("In %s, %s has no outputs: a sequence needs at least one."), *GraphName, *NodeName(Node)));
				}
				if (Node.Kind == EBangoGraphNodeKind::BlockCall && Node.bEntries)
				{
					const int32 NumEntries = Node.CaseValues.Num();
					if (Node.Branches.Num() != NumEntries || Node.EntryDisabled.Num() != NumEntries || Node.EntrySlots.Num() != NumEntries
						|| Node.EntryIds.Num() != NumEntries || Node.EntryGotos.Num() != NumEntries || Node.EntryFlags.Num() != NumEntries)
					{
						return Fail(FString::Printf(TEXT("In %s, %s has %d outputs for %d entries: one per entry, with a slot, an ID, a jump and flags each."), *GraphName, *NodeName(Node), Node.Branches.Num(), NumEntries));
					}
					for (int32 Entry = 0; Entry < NumEntries; ++Entry)
					{
						const int32 Command = Node.Branches[Entry];
						if (Command != INDEX_NONE && (!Graph.Nodes.IsValidIndex(Command) || Graph.Nodes[Command].Kind != EBangoGraphNodeKind::Call || Graph.Nodes[Command].Next != INDEX_NONE))
						{
							return Fail(FString::Printf(TEXT("In %s, entry %d of %s isn't one command: an entry's output is wired to a single command node, and nothing after it."), *GraphName, Entry, *NodeName(Node)));
						}
						if (HasLineBreak(Node.EntryGotos[Entry]))
						{
							return Fail(FString::Printf(TEXT("In %s, an entry's '->' label of %s has a line break."), *GraphName, *NodeName(Node)));
						}
					}
					for (const FString& Condition : Node.CaseValues)
					{
						if (HasLineBreak(Condition))
						{
							return Fail(FString::Printf(TEXT("In %s, an entry's condition of %s has a line break. Each entry's condition must be one line."), *GraphName, *NodeName(Node)));
						}
					}
				}
				if (Node.Kind == EBangoGraphNodeKind::Switch)
				{
					if (Node.Branches.Num() != Node.CaseValues.Num() + 1)
					{
						return Fail(FString::Printf(TEXT("In %s, %s has %d outputs for %d cases: a switch has one per case, then Default."), *GraphName, *NodeName(Node), Node.Branches.Num(), Node.CaseValues.Num()));
					}
					for (const FString& Values : Node.CaseValues)
					{
						if (HasLineBreak(Values))
						{
							return Fail(FString::Printf(TEXT("In %s, a case of %s has a line break in its values. Each case's values must be one line."), *GraphName, *NodeName(Node)));
						}
					}
				}
				for (int32 Branch = 0; Branch < Node.Branches.Num(); ++Branch)
				{
					if (Branch >= Count && Node.Branches[Branch] != INDEX_NONE)
					{
						return Fail(FString::Printf(TEXT("In %s, %s has a wire on an output it doesn't have."), *GraphName, *NodeName(Node)));
					}
					if (!CheckLink(Graph, i, Node.Branches[Branch], GraphName))
					{
						return false;
					}
				}
			}
			return true;
		}

		void CountIncoming(const FBangoGraph& Graph)
		{
			Incoming.Init(0, Graph.Nodes.Num());
			Written.Init(false, Graph.Nodes.Num());
			for (const FBangoGraphNode& Node : Graph.Nodes)
			{
				if (Node.Next != INDEX_NONE)
				{
					++Incoming[Node.Next];
				}
				for (int32 Branch = 0; Branch < Node.Branches.Num(); ++Branch)
				{
					if (Node.Branches[Branch] != INDEX_NONE)
					{
						++Incoming[Node.Branches[Branch]];
					}
				}
			}
		}

		/** The entry node's chain, then each disconnected chain as //~ lines. */
		bool WriteGraphBody(const FBangoGraph& Graph, int32 Indent)
		{
			CountIncoming(Graph);
			for (int32 i = 1; i < Graph.Nodes.Num(); ++i)
			{
				if (Incoming[i] > 1)
				{
					return Fail(FString::Printf(TEXT("%s has more than one wire into it. Each node can only be wired from one place."), *NodeName(Graph.Nodes[i])));
				}
			}

			FindSectionsById(Graph);
			if (!CheckSectionMembers(Graph))
			{
				return false;
			}

			PlaceSections(Graph);
			if (!WriteChain(Graph, Graph.Nodes[0].Next, Indent, -1, 0))
			{
				return false;
			}
			if (Graph.Nodes[0].Next == INDEX_NONE && !WriteSections(Graph, FBlockKey(), INDEX_NONE, Indent, 0))
			{
				return false;
			}
			// Disconnected chains in the graph's own code, before the first section's header (where reading puts them).
			const auto WriteDisconnected = [this, &Graph, Indent](int32 InSection)
			{
				for (int32 i = 1; i < Graph.Nodes.Num(); ++i)
				{
					if (Incoming[i] == 0 && !Written[i] && NodeSection(Graph, i) == InSection)
					{
						AddBlank();
						if (!WriteChain(Graph, i, Indent, 0, 0))
						{
							return false;
						}
					}
				}
				return true;
			};
			if (!WriteDisconnected(INDEX_NONE))
			{
				return false;
			}

			// The sections (=== name ===), after the graph's own code: each header, then its chain, then the labelled
			// sections in its block, then its disconnected chains.
			for (const int32 Section : Bango::GetSectionNodes(Graph))
			{
				AddBlank();
				if (!WriteNode(Graph, Section, Indent, -1, 0, false))
				{
					return false;
				}
				const int32 Body = Graph.Nodes[Section].Next;
				if (Body != INDEX_NONE && !WriteChain(Graph, Body, Indent, -1, 0))
				{
					return false;
				}
				if (Body == INDEX_NONE && !WriteSections(Graph, SectionKey(Section), INDEX_NONE, Indent, 0))
				{
					return false;
				}
				if (!WriteDisconnected(Section))
				{
					return false;
				}
			}

			for (int32 i = 1; i < Graph.Nodes.Num(); ++i)
			{
				if (Incoming[i] == 0 && !Written[i])
				{
					AddBlank();
					if (!WriteChain(Graph, i, Indent, 0, 0))
					{
						return false;
					}
				}
			}

			for (int32 i = 1; i < Graph.Nodes.Num(); ++i)
			{
				if (!Written[i])
				{
					return Fail(FString::Printf(TEXT("%s is in a loop of wires that nothing leads into."), *NodeName(Graph.Nodes[i])));
				}
			}
			return true;
		}

		void MarkChain(const FBangoGraph& Graph, int32 Start, const FBlockKey& Block, int32 Depth)
		{
			if (Depth > MaxNestingDepth)
			{
				return; // WriteChain says so
			}
			for (int32 i = Start; Graph.Nodes.IsValidIndex(i) && !Reached[i]; i = Graph.Nodes[i].Next)
			{
				Reached[i] = true;
				NodeBlock[i] = Block;
				NodeHead[i] = Start;
				const FBangoGraphNode& Node = Graph.Nodes[i];
				const int32 Count = Bango::GetGraphNodeBranchCount(Node);
				for (int32 Branch = 0; Branch < Count && Branch < Node.Branches.Num(); ++Branch)
				{
					FBlockKey Inner;
					Inner.Owner = i;
					Inner.Branch = Branch;
					MarkChain(Graph, Node.Branches[Branch], Inner, Depth + 1);
				}
			}
		}

		/** The Section nodes (=== name ===) by NodeID, for FBangoGraphNode::SectionID. */
		void FindSectionsById(const FBangoGraph& Graph)
		{
			SectionById.Reset();
			for (int32 i = 1; i < Graph.Nodes.Num() && !Graph.bIsFunction; ++i)
			{
				if (Graph.Nodes[i].Kind == EBangoGraphNodeKind::Section)
				{
					SectionById.Add(Graph.Nodes[i].NodeID, i);
				}
			}
		}

		/**
		 * The section node Node is in (its Section node's index), or INDEX_NONE for the graph's own code. A Section node
		 * is in its own; a SectionID with no Section node (one deleted) is the graph's own.
		 */
		int32 NodeSection(const FBangoGraph& Graph, int32 Node) const
		{
			if (!Graph.Nodes.IsValidIndex(Node) || Graph.bIsFunction)
			{
				return INDEX_NONE;
			}
			if (Graph.Nodes[Node].Kind == EBangoGraphNodeKind::Section)
			{
				return Node;
			}
			const int32* Section = Graph.Nodes[Node].SectionID != 0 ? SectionById.Find(Graph.Nodes[Node].SectionID) : nullptr;
			return Section ? *Section : INDEX_NONE;
		}

		/** "section 'hub'", or "the script's main code": for messages. */
		static FString DescribeSection(const FBangoGraph& Graph, int32 Section)
		{
			return Graph.Nodes.IsValidIndex(Section) ? FString::Printf(TEXT("section '%s'"), *Graph.Nodes[Section].Text.TrimStartAndEnd()) : FString(TEXT("the script's main code"));
		}

		/**
		 * Save checks for sections (spec section 12, Sections): every node of a chain, and of the blocks inside it, is in
		 * the chain's section: the entry's chain in the graph's own code, a Section node's chain in that section, and any
		 * other chain (a labelled one, or a disconnected one) in its first node's section.
		 */
		bool CheckSectionMembers(const FBangoGraph& Graph)
		{
			if (Graph.bIsFunction)
			{
				return true;
			}
			for (int32 Head = 0; Head < Graph.Nodes.Num(); ++Head)
			{
				const bool bStart = Head == 0 || Graph.Nodes[Head].Kind == EBangoGraphNodeKind::Section;
				if (!bStart && Incoming[Head] != 0)
				{
					continue;
				}
				const int32 Wanted = Head == 0 ? INDEX_NONE : NodeSection(Graph, Head);
				TArray<bool> InChain;
				InChain.Init(false, Graph.Nodes.Num());
				MarkChainNodes(Graph, bStart ? Graph.Nodes[Head].Next : Head, InChain, 0);
				for (int32 i = 1; i < Graph.Nodes.Num(); ++i)
				{
					if (!InChain[i] || i == Head || NodeSection(Graph, i) == Wanted)
					{
						continue;
					}
					const FString From = bStart ? DescribeSection(Graph, Wanted)
						: FString::Printf(TEXT("%s, which is in %s"), *NodeName(Graph.Nodes[Head]), *DescribeSection(Graph, Wanted));
					return Fail(FString::Printf(TEXT("%s is wired from %s, but it's in %s. A chain is all in one section: move it into %s (right-click > Move to Section), or unwire it."),
						*NodeName(Graph.Nodes[i]), *From, *DescribeSection(Graph, NodeSection(Graph, i)), *DescribeSection(Graph, Wanted)));
				}
			}
			return true;
		}

		/** The section a block is in (its Section node's index), or INDEX_NONE for the graph's own code. */
		int32 SectionOfBlock(FBlockKey Block) const
		{
			for (int32 Steps = 0; Block.Owner != INDEX_NONE && Steps <= Reached.Num(); ++Steps)
			{
				if (Block.Branch == Bango::SectionBlockBranch)
				{
					return Block.Owner;
				}
				if (!Reached.IsValidIndex(Block.Owner) || !Reached[Block.Owner])
				{
					return INDEX_NONE;
				}
				Block = NodeBlock[Block.Owner];
			}
			return INDEX_NONE;
		}

		/** The block of a labelled chain in Section (its Section node's index), or the graph's own for INDEX_NONE. */
		static FBlockKey SectionTopBlock(int32 Section)
		{
			return Section != INDEX_NONE ? SectionKey(Section) : FBlockKey();
		}

		/** Marks the graph's own chain and each section's, in the blocks the sections are in now. */
		void MarkAll(const FBangoGraph& Graph)
		{
			Reached.Init(false, Graph.Nodes.Num());
			NodeBlock.Init(FBlockKey(), Graph.Nodes.Num());
			NodeHead.Init(INDEX_NONE, Graph.Nodes.Num());
			MarkChain(Graph, Graph.Nodes[0].Next, FBlockKey(), 0);
			// The sections (=== name ===): each one's chain is in its own block, inside the graph's own (so a labelled
			// section jumped to only from one section is written in it, and one jumped to from two in the graph's own).
			for (const int32 Section : Bango::GetSectionNodes(Graph))
			{
				Reached[Section] = true;
				NodeBlock[Section] = FBlockKey();
				NodeHead[Section] = Section;
				MarkChain(Graph, Graph.Nodes[Section].Next, SectionKey(Section), 0);
			}
			for (int32 Section = 0; Section < Sections.Num(); ++Section)
			{
				if (!SectionPlaced.IsValidIndex(Section) || SectionPlaced[Section])
				{
					MarkChain(Graph, Sections[Section], SectionBlock[Section], 0);
				}
			}
		}

		/** Whether Node is in the section that starts at Head (in its chain, or in a block inside it). */
		bool IsInSection(int32 Node, int32 Head) const
		{
			for (int32 Steps = 0; Node != INDEX_NONE && Reached[Node] && Steps <= Reached.Num(); ++Steps)
			{
				if (NodeHead[Node] == Head)
				{
					return true;
				}
				Node = NodeBlock[Node].Owner;
			}
			return false;
		}

		/** The blocks Node is written in, innermost first, ending with the graph's own; false if it isn't written in one. */
		bool GetBlocks(int32 Node, TArray<FBlockKey>& OutBlocks) const
		{
			for (int32 Steps = 0; Steps <= Reached.Num(); ++Steps)
			{
				if (!Reached[Node])
				{
					return false;
				}
				OutBlocks.Add(NodeBlock[Node]);
				Node = NodeBlock[Node].Owner;
				if (Node == INDEX_NONE)
				{
					return true;
				}
			}
			return false;
		}

		/** Whether Node jumps to the label Name: a goto, a Then jump (`-> label`), or an entry's `->`. */
		static bool TargetsLabel(const FBangoGraphNode& Node, const FString& Name)
		{
			if (Node.bDisabled)
			{
				return false;
			}
			if (!Node.ThenGoto.IsEmpty() && Node.ThenGoto.TrimStartAndEnd().Equals(Name, ESearchCase::CaseSensitive))
			{
				return true;
			}
			if (Node.Kind == EBangoGraphNodeKind::Goto)
			{
				return Node.Text.TrimStartAndEnd().Equals(Name, ESearchCase::CaseSensitive);
			}
			if (Node.Kind == EBangoGraphNodeKind::BlockCall && Node.bEntries)
			{
				for (int32 Entry = 0; Entry < Node.EntryGotos.Num(); ++Entry)
				{
					if (!(Node.EntryDisabled.IsValidIndex(Entry) && Node.EntryDisabled[Entry]) && Node.EntryGotos[Entry].TrimStartAndEnd().Equals(Name, ESearchCase::CaseSensitive))
					{
						return true;
					}
				}
			}
			return false;
		}

		/**
		 * Finds the labelled sections and the block each goes in: the innermost one that holds every goto and entry
		 * `->` that targets its label (from outside the section itself), or the graph's own with none. Sections can go
		 * in blocks of other sections, so this is repeated until nothing moves.
		 *
		 * A section that something jumps to has no block until something placed jumps to it: the graph's own chain, or
		 * a section that has one (one nothing jumps to is in the graph's own from the start). Jumps from sections
		 * without one don't count yet. So sections that jump to each other in a loop (A goes to B, B back to A) follow
		 * wherever the loop is entered from, rather than each holding the other in the graph's own block. Blocks only
		 * ever widen, so this ends; any section still without one is reached only from disconnected code, and is
		 * written as disconnected too (DropUnreachedSections).
		 */
		void PlaceSections(const FBangoGraph& Graph)
		{
			Sections.Reset();
			SectionBlock.Reset();
			SectionPlaced.Reset();
			// Calls whose entries' jumps are kept for later (a deferred prompt's): those jumps are taken further on, so
			// for placing they count as if written in the innermost command block (or spawn block, or section, or the
			// graph's own) around the call, not in an if, loop, switch or sequence between.
			TArray<bool> KeptJumps;
			for (int32 i = 0; i < Graph.Nodes.Num(); ++i)
			{
				KeptJumps.Add(i > 0 && KeepsEntryJumps(Graph.Nodes[i]));
			}
			for (int32 i = 1; i < Graph.Nodes.Num(); ++i)
			{
				// A Label node (enabled), or a node with a label badge, with nothing wired into it.
				const FBangoGraphNode& Head = Graph.Nodes[i];
				if (Incoming[i] == 0 && ((Head.Kind == EBangoGraphNodeKind::Label && !Head.bDisabled) || (!Head.InLabel.IsEmpty() && !Head.bEntryCommand)))
				{
					Sections.Add(i);
					SectionBlock.AddDefaulted();
					SectionPlaced.Add(false);
				}
			}
			// A section nothing jumps to (from outside itself) goes in the graph's own block from the start, so the jumps
			// in it count for placing the others.
			for (int32 Section = 0; Section < Sections.Num(); ++Section)
			{
				if (!IsJumpedTo(Graph, Sections[Section]))
				{
					SectionPlaced[Section] = true;
					SectionBlock[Section] = SectionTopBlock(NodeSection(Graph, Sections[Section])); // in its own section
				}
			}
			const auto Finish = [this, &Graph]()
			{
				DropUnreachedSections(Graph);
				SectionPlaced.Reset(); // the ones without a block stay in the graph's own, and all are marked
				MarkAll(Graph);
			};
			for (int32 Pass = 0; Pass <= Sections.Num() * 4 + 2; ++Pass)
			{
				MarkAll(Graph);
				bool bMoved = false;
				for (int32 Section = 0; Section < Sections.Num(); ++Section)
				{
					const int32 Head = Sections[Section];
					const FString Name = Bango::GetNodeLabel(Graph.Nodes[Head]);
					TArray<FBlockKey> Common;
					bool bFirst = true;
					for (int32 i = 1; i < Graph.Nodes.Num(); ++i)
					{
						TArray<FBlockKey> Blocks;
						if (!Reached[i] || !TargetsLabel(Graph.Nodes[i], Name) || IsInSection(i, Head) || !GetBlocks(i, Blocks))
						{
							continue;
						}
						if (KeptJumps[i] && !Graph.Nodes[i].ThenGoto.TrimStartAndEnd().Equals(Name, ESearchCase::CaseSensitive))
						{
							while (Blocks.Num() > 1 && Graph.Nodes.IsValidIndex(Blocks[0].Owner)
								&& Graph.Nodes[Blocks[0].Owner].Kind != EBangoGraphNodeKind::BlockCall && Graph.Nodes[Blocks[0].Owner].Kind != EBangoGraphNodeKind::Spawn
								&& Graph.Nodes[Blocks[0].Owner].Kind != EBangoGraphNodeKind::Section)
							{
								Blocks.RemoveAt(0);
							}
						}
						if (bFirst)
						{
							Common = Blocks;
							bFirst = false;
						}
						else
						{
							Common.RemoveAll([&Blocks](const FBlockKey& Block) { return !Blocks.Contains(Block); });
						}
					}
					if (bFirst)
					{
						continue; // nothing placed jumps here (yet)
					}
					FBlockKey Block = Common.Num() > 0 ? Common[0] : FBlockKey();
					// A labelled chain is written in its own section (its first node's: spec section 12, Sections), in the
					// innermost block there holding its jumps; jumps from elsewhere are a compile error.
					const int32 OwnSection = NodeSection(Graph, Head);
					if (SectionOfBlock(Block) != OwnSection)
					{
						Block = SectionTopBlock(OwnSection);
					}
					if (!SectionPlaced[Section] || !(Block == SectionBlock[Section]))
					{
						SectionBlock[Section] = Block;
						SectionPlaced[Section] = true;
						bMoved = true;
					}
				}
				if (!bMoved)
				{
					Finish();
					return;
				}
			}
			Finish();
		}

		/** Marks the nodes of the chain from Start, and of the blocks inside it, in OutIn. */
		static void MarkChainNodes(const FBangoGraph& Graph, int32 Start, TArray<bool>& OutIn, int32 Depth)
		{
			if (Depth > MaxNestingDepth)
			{
				return;
			}
			for (int32 i = Start; Graph.Nodes.IsValidIndex(i) && !OutIn[i]; i = Graph.Nodes[i].Next)
			{
				OutIn[i] = true;
				const FBangoGraphNode& Node = Graph.Nodes[i];
				const int32 Count = Bango::GetGraphNodeBranchCount(Node);
				for (int32 Branch = 0; Branch < Count && Branch < Node.Branches.Num(); ++Branch)
				{
					MarkChainNodes(Graph, Node.Branches[Branch], OutIn, Depth + 1);
				}
			}
		}

		/** Whether anything outside the section that starts at Head (placed or not) jumps to its label. */
		bool IsJumpedTo(const FBangoGraph& Graph, int32 Head) const
		{
			const FString Name = Bango::GetNodeLabel(Graph.Nodes[Head]);
			TArray<bool> InSection;
			InSection.Init(false, Graph.Nodes.Num());
			MarkChainNodes(Graph, Head, InSection, 0);
			for (int32 i = 1; i < Graph.Nodes.Num(); ++i)
			{
				if (!InSection[i] && TargetsLabel(Graph.Nodes[i], Name))
				{
					return true;
				}
			}
			return false;
		}

		/**
		 * At the end of PlaceSections: a section that's jumped to, but only from code that isn't part of the script
		 * (disconnected chains, written as //~, or sections only they jump to), can't be reached either, so it isn't a
		 * section: it's written as a disconnected chain too. A section nothing jumps to is in the graph's own block (placed
		 * from the start of PlaceSections), and the jumps in it count.
		 */
		void DropUnreachedSections(const FBangoGraph& Graph)
		{
			for (int32 Section = Sections.Num() - 1; Section >= 0; --Section)
			{
				if (!SectionPlaced.IsValidIndex(Section) || SectionPlaced[Section])
				{
					continue;
				}
				const int32 Head = Sections[Section];
				const FString Name = Bango::GetNodeLabel(Graph.Nodes[Head]);
				TArray<bool> InSection;
				InSection.Init(false, Graph.Nodes.Num());
				MarkChainNodes(Graph, Head, InSection, 0);
				bool bUnreachedJump = false;
				bool bReachedJump = false;
				for (int32 i = 1; i < Graph.Nodes.Num(); ++i)
				{
					if (!InSection[i] && TargetsLabel(Graph.Nodes[i], Name))
					{
						(Reached.IsValidIndex(i) && Reached[i] ? bReachedJump : bUnreachedJump) = true;
					}
				}
				if (bUnreachedJump && !bReachedJump)
				{
					Sections.RemoveAt(Section);
					SectionBlock.RemoveAt(Section);
					SectionPlaced.RemoveAt(Section);
				}
			}
		}

		/** Whether nothing after Node runs (but by a goto): it's a goto, return, done, break or continue, or has a Then jump. */
		static bool IsJumpAway(const FBangoGraph& Graph, int32 Node)
		{
			if (!Graph.Nodes.IsValidIndex(Node) || IsWrittenDisabled(Graph.Nodes[Node]))
			{
				return false;
			}
			const EBangoGraphNodeKind Kind = Graph.Nodes[Node].Kind;
			return !Graph.Nodes[Node].ThenGoto.IsEmpty() || Kind == EBangoGraphNodeKind::Goto || Kind == EBangoGraphNodeKind::Return || Kind == EBangoGraphNodeKind::Done
				|| Kind == EBangoGraphNodeKind::Break || Kind == EBangoGraphNodeKind::Continue;
		}

		/**
		 * After a block's own chain (which ended with Last): the sections in the block, top to bottom (then left to
		 * right) as they are in the graph. Each chain but the last that doesn't already jump away ends with a `done;`
		 * without metadata (an unwired Then pin), so it doesn't run on into the next section.
		 */
		bool WriteSections(const FBangoGraph& Graph, const FBlockKey& Block, int32 Last, int32 Indent, int32 Depth)
		{
			TArray<int32> InBlock;
			for (int32 Section = 0; Section < Sections.Num(); ++Section)
			{
				if (SectionBlock[Section] == Block)
				{
					InBlock.Add(Sections[Section]);
				}
			}
			if (InBlock.Num() == 0)
			{
				return true;
			}
			InBlock.Sort([&Graph](int32 A, int32 B)
			{
				const FBangoGraphNode& NodeA = Graph.Nodes[A];
				const FBangoGraphNode& NodeB = Graph.Nodes[B];
				return NodeA.Y != NodeB.Y ? NodeA.Y < NodeB.Y : (NodeA.X != NodeB.X ? NodeA.X < NodeB.X : A < B);
			});
			if (!IsJumpAway(Graph, Last))
			{
				AddCode(Indent, -1, TEXT("done;"), nullptr);
			}
			for (int32 Index = 0; Index < InBlock.Num(); ++Index)
			{
				AddBlank();
				if (!WriteChain(Graph, InBlock[Index], Indent, -1, Depth))
				{
					return false;
				}
				if (Index + 1 < InBlock.Num() && !IsJumpAway(Graph, LastChainNode))
				{
					AddCode(Indent, -1, TEXT("done;"), nullptr);
				}
			}
			return true;
		}

		/**
		 * Writes the chain starting at Start. For disconnected chains, Indent is the indent before
		 * the //~ marker and Detached the indent after it; Detached is -1 for ordinary lines.
		 */
		bool WriteChain(const FBangoGraph& Graph, int32 Start, int32 Indent, int32 Detached, int32 Depth)
		{
			if (Depth > MaxNestingDepth)
			{
				return Fail(TEXT("The graph is nested too deeply (more than 64 blocks inside each other)."));
			}
			bool bWroteStatement = false;
			EBangoGraphNodeKind PreviousStatement = EBangoGraphNodeKind::Reroute;
			int32 Previous = INDEX_NONE;
			int32 Last = INDEX_NONE;
			for (int32 i = Start; i != INDEX_NONE; i = Graph.Nodes[i].Next)
			{
				if (Written[i])
				{
					return Fail(FString::Printf(TEXT("%s is in a loop of wires."), *NodeName(Graph.Nodes[i])));
				}
				const FBangoGraphNode& Node = Graph.Nodes[i];
				const bool bReroute = Node.Kind == EBangoGraphNodeKind::Reroute;
				if (bReroute && bCompact)
				{
					// A reroute is only its //@ comment, so it isn't written; its comment goes above what follows.
					Written[i] = true;
					CarryComment(Node.Comment);
					Previous = i;
					continue;
				}
				if (bReroute && Previous != INDEX_NONE && Graph.Nodes[Previous].Kind == EBangoGraphNodeKind::Reroute && Node.Comment.IsEmpty())
				{
					// Reroutes in a row share one line (a reroute with a comment starts a new one, under its comment).
					Written[i] = true;
					Out.Last().MoreReroutes.Add(&Node);
					Previous = i;
					continue;
				}
				if (!bReroute && bWroteStatement && (NeedsSpacer(PreviousStatement, Node) || !Node.InLabel.TrimStartAndEnd().IsEmpty()))
				{
					AddSpacer(Detached); // a blank line between statements of different kinds (above the next one's comment); none around reroutes
				}
				if (!WriteNode(Graph, i, Indent, Detached, Depth, false))
				{
					return false;
				}
				if (!bReroute)
				{
					bWroteStatement = true;
					PreviousStatement = Node.Kind;
				}
				Previous = i;
				if (!bReroute)
				{
					Last = i;
				}
			}
			if (!CarriedComment.IsEmpty())
			{
				// Reroutes at the end of a chain: their comments stay where the chain ends.
				const FString Comment = MoveTemp(CarriedComment);
				CarriedComment.Reset();
				AddComment(Comment, Indent, Detached);
			}
			// A block's own chain (not a section's, and not //~): the sections in its block follow it.
			if (Detached < 0 && Reached.IsValidIndex(Start) && Reached[Start] && NodeHead[Start] == Start && !Sections.Contains(Start)
				&& !WriteSections(Graph, NodeBlock[Start], Last, Indent, Depth))
			{
				return false;
			}
			LastChainNode = Last;
			return true;
		}

		/** Compact: a skipped reroute's comment, for the next node written. */
		void CarryComment(const FString& Comment)
		{
			if (!Comment.IsEmpty())
			{
				CarriedComment = CarriedComment.IsEmpty() ? Comment : CarriedComment + TEXT("\n") + Comment;
			}
		}

		/**
		 * Statements that sit together without blank lines between them: assignments (Set, Add To, ++ and the
		 * like), and calls. 0 for flow control (if, loops, break, continue, return, label, goto), which
		 * always gets a blank line before and after it.
		 */
		static int32 SpacingGroup(EBangoGraphNodeKind Kind)
		{
			switch (Kind)
			{
			case EBangoGraphNodeKind::Local:
			case EBangoGraphNodeKind::Global:
			case EBangoGraphNodeKind::Assign:
			case EBangoGraphNodeKind::IncDec:  return 2;
			case EBangoGraphNodeKind::Call:    return 3;
			default:                           return 0;
			}
		}

		/**
		 * True if a blank line goes between the statement before (of kind Previous) and Node: they're in different
		 * groups, either is flow control, or Node has a comment (a comment starts a new paragraph).
		 */
		static bool NeedsSpacer(EBangoGraphNodeKind Previous, const FBangoGraphNode& Node)
		{
			const int32 Group = SpacingGroup(Node.Kind);
			return Group == 0 || Group != SpacingGroup(Previous) || !Node.Comment.IsEmpty();
		}

		/** Indent for the next block level. */
		static void Deeper(int32& Indent, int32& Detached)
		{
			if (Detached >= 0)
			{
				++Detached;
			}
			else
			{
				++Indent;
			}
		}

		bool WriteBlock(const FBangoGraph& Graph, int32 Start, int32 Indent, int32 Detached, int32 Depth)
		{
			AddCode(Indent, Detached, TEXT("{"), nullptr);
			int32 InnerIndent = Indent;
			int32 InnerDetached = Detached;
			Deeper(InnerIndent, InnerDetached);
			if (!WriteChain(Graph, Start, InnerIndent, InnerDetached, Depth + 1))
			{
				return false;
			}
			return true;
		}

		/** True if the node is written disabled: between slash-star and star-slash (reroutes have nothing to disable). */
		static bool IsWrittenDisabled(const FBangoGraphNode& Node)
		{
			return Node.bDisabled && Node.Kind != EBangoGraphNodeKind::Reroute && Node.Kind != EBangoGraphNodeKind::Entry && Node.Kind != EBangoGraphNodeKind::Section;
		}

		static bool IsBlockKind(EBangoGraphNodeKind Kind)
		{
			return Kind == EBangoGraphNodeKind::If || Kind == EBangoGraphNodeKind::While
				|| Kind == EBangoGraphNodeKind::For || Kind == EBangoGraphNodeKind::ForEach || Kind == EBangoGraphNodeKind::Sequence
				|| Kind == EBangoGraphNodeKind::Switch || Kind == EBangoGraphNodeKind::Spawn || Kind == EBangoGraphNodeKind::BlockCall;
		}

		/**
		 * A simple disabled node is written on its line: the code between the markers, then its //@ comment.
		 * A disabled block node gets the markers on lines of their own, above and below the whole block.
		 */
		bool WriteNode(const FBangoGraph& Graph, int32 Index, int32 Indent, int32 Detached, int32 Depth, bool bElseIf)
		{
			Written[Index] = true;
			const FBangoGraphNode& Node = Graph.Nodes[Index];
			// Its label badge: `label name;` without metadata, before its comment and its line (so reading puts the
			// comment on the node, and the label on its input again).
			if (!Node.InLabel.TrimStartAndEnd().IsEmpty() && !Node.bEntryCommand && !bElseIf)
			{
				AddCode(Indent, Detached, FString(TEXT("label ")) + Node.InLabel.TrimStartAndEnd() + TEXT(";"), nullptr);
				AddSpacer(Detached); // as after a Label node: a label is flow control
			}
			if (!CarriedComment.IsEmpty())
			{
				const FString Carried = MoveTemp(CarriedComment);
				CarriedComment.Reset();
				AddComment(Node.Comment.IsEmpty() ? Carried : Carried + TEXT("\n") + Node.Comment, Indent, Detached);
			}
			else
			{
				AddComment(Node.Comment, Indent, Detached);
			}

			const bool bDisabled = !bElseIf && IsWrittenDisabled(Node);
			if (bDisabled && (IsBlockKind(Node.Kind) || Bango::HasWaitUntilTimeout(Node)))
			{
				AddCode(Indent, Detached, TEXT("/*"), nullptr);
				if (!WriteNodeCode(Graph, Index, Indent, Detached, Depth, false))
				{
					return false;
				}
				AddCode(Indent, Detached, TEXT("*/"), nullptr);
				return true;
			}
			const int32 FirstLine = Out.Num();
			if (!WriteNodeCode(Graph, Index, Indent, Detached, Depth, bElseIf))
			{
				return false;
			}
			if (bDisabled && Out.Num() == FirstLine + 1)
			{
				Out.Last().Code = FString(TEXT("/* ")) + Out.Last().Code + TEXT(" */");
			}
			return true;
		}

		/**
		 * The node's own lines, without its comment, with its Then jump (`-> label`) at the end of its last line: before
		 * its ';', or after its block's '}'.
		 */
		bool WriteNodeCode(const FBangoGraph& Graph, int32 Index, int32 Indent, int32 Detached, int32 Depth, bool bElseIf)
		{
			if (!WriteNodeCodeLines(Graph, Index, Indent, Detached, Depth, bElseIf))
			{
				return false;
			}
			const FBangoGraphNode& Node = Graph.Nodes[Index];
			if (Node.bOnce && Node.Kind == EBangoGraphNodeKind::Call && !Node.bEntryCommand && Out.Num() > 0 && Out.Last().Code.EndsWith(TEXT(";")))
			{
				// `<once:UID>` after the call, before its '-> label' (spec section 8, once).
				FString& OnceCode = Out.Last().Code;
				OnceCode = OnceCode.Left(OnceCode.Len() - 1) + FString::Printf(TEXT(" <once:%lld>;"), (long long)Node.OnceUid);
			}
			const FString Jump = Node.ThenGoto.TrimStartAndEnd();
			if (Jump.IsEmpty() || Node.bEntryCommand || Out.Num() == 0)
			{
				return true;
			}
			FString& Code = Out.Last().Code;
			if (Code.EndsWith(TEXT(";")))
			{
				Code = Code.Left(Code.Len() - 1) + TEXT(" -> ") + Jump + TEXT(";");
			}
			else if (Code.EndsWith(TEXT("}")))
			{
				Code += FString(TEXT(" -> ")) + Jump + TEXT(";");
			}
			else
			{
				return Fail(FString::Printf(TEXT("A node can't have '-> %s' here."), *Jump));
			}
			return true;
		}

		bool WriteNodeCodeLines(const FBangoGraph& Graph, int32 Index, int32 Indent, int32 Detached, int32 Depth, bool bElseIf)
		{
			const FBangoGraphNode& Node = Graph.Nodes[Index];
			const FString& Text = Node.Text;
			switch (Node.Kind)
			{
			case EBangoGraphNodeKind::Entry:
				return Fail(TEXT("Internal error: entry node in a chain."));

			case EBangoGraphNodeKind::Assign:
			case EBangoGraphNodeKind::IncDec:
			case EBangoGraphNodeKind::Local:
			case EBangoGraphNodeKind::Call:
				AddCode(Indent, Detached, Text + TEXT(";"), &Node);
				return true;
			case EBangoGraphNodeKind::Global:
				AddCode(Indent, Detached, Bango::MakeGlobalNodeStatement(Text) + TEXT(";"), &Node);
				return true;

			case EBangoGraphNodeKind::Break:
				AddCode(Indent, Detached, TEXT("break;"), &Node);
				return true;
			case EBangoGraphNodeKind::Continue:
				AddCode(Indent, Detached, TEXT("continue;"), &Node);
				return true;
			case EBangoGraphNodeKind::Done:
				AddCode(Indent, Detached, TEXT("done;"), &Node);
				return true;
			case EBangoGraphNodeKind::Return:
				AddCode(Indent, Detached, Text.IsEmpty() ? FString(TEXT("return;")) : FString(TEXT("return ")) + Text + TEXT(";"), &Node);
				return true;
			case EBangoGraphNodeKind::Label:
				AddCode(Indent, Detached, FString(TEXT("label ")) + Text + TEXT(";"), &Node);
				return true;
			case EBangoGraphNodeKind::Goto:
				AddCode(Indent, Detached, FString(TEXT("goto ")) + Text + TEXT(";"), &Node);
				return true;
			case EBangoGraphNodeKind::Visit:
				AddCode(Indent, Detached, FString(TEXT("visit ")) + Text + TEXT(";"), &Node);
				return true;
			case EBangoGraphNodeKind::Section:
				if (Detached >= 0)
				{
					return Fail(FString::Printf(TEXT("%s can't be in a disconnected chain: a section is always part of the script."), *NodeName(Node)));
				}
				AddCode(Indent, Detached, FString(TEXT("=== ")) + Text.TrimStartAndEnd() + TEXT(" ==="), &Node);
				return true;
			case EBangoGraphNodeKind::WaitUntil:
			{
				// With a timeout (in its text, or because its Timeout output is wired), its block follows.
				const bool bTimeout = Bango::HasWaitUntilTimeout(Node);
				AddCode(Indent, Detached, Bango::MakeWaitUntilHeader(Text, bTimeout), &Node);
				if (bTimeout)
				{
					if (!WriteBlock(Graph, Node.Branches.Num() > 0 ? Node.Branches[0] : INDEX_NONE, Indent, Detached, Depth))
					{
						return false;
					}
					AddCode(Indent, Detached, TEXT("}"), nullptr);
				}
				return true;
			}
			case EBangoGraphNodeKind::Reroute:
				AddCode(Indent, Detached, FString(), &Node); // only the //@ comment
				return true;

			case EBangoGraphNodeKind::While:
			case EBangoGraphNodeKind::For:
			case EBangoGraphNodeKind::ForEach:
			{
				const TCHAR* Keyword = Node.Kind == EBangoGraphNodeKind::While ? TEXT("while (")
					: Node.Kind == EBangoGraphNodeKind::For ? TEXT("for (") : TEXT("forEach (");
				AddCode(Indent, Detached, FString(Keyword) + Text + TEXT(")"), &Node);
				if (!WriteBlock(Graph, Node.Branches[0], Indent, Detached, Depth))
				{
					return false;
				}
				AddCode(Indent, Detached, TEXT("}"), nullptr);
				return true;
			}

			case EBangoGraphNodeKind::Sequence:
			{
				// `sequence`, then each output's block in turn, with `next` on a line between one's `}` and the next's `{`.
				AddCode(Indent, Detached, TEXT("sequence"), &Node);
				for (int32 BlockNum = 0; BlockNum < Node.Branches.Num(); ++BlockNum)
				{
					const int32 Output = Node.Branches[BlockNum];
					if (BlockNum > 0)
					{
						AddCode(Indent, Detached, TEXT("next"), nullptr);
					}
					if (!WriteBlock(Graph, Output, Indent, Detached, Depth))
					{
						return false;
					}
					AddCode(Indent, Detached, TEXT("}"), nullptr);
				}
				return true;
			}

			case EBangoGraphNodeKind::BlockCall:
			{
				// The call, with no ';' (and its `<once:UID>`, spec section 8, once), then its block.
				const FString BlockHead = Node.bOnce && !Node.bEntryCommand ? Text + FString::Printf(TEXT(" <once:%lld>"), (long long)Node.OnceUid) : Text;
				AddCode(Indent, Detached, BlockHead, &Node);
				if (Node.bEntries)
				{
					// An entry list: each entry's line (between the disabled-code markers if it's disabled) and block, one deeper.
					AddCode(Indent, Detached, TEXT("{"), nullptr);
					int32 EntryIndent = Indent;
					int32 EntryDetached = Detached;
					Deeper(EntryIndent, EntryDetached);
					for (int32 Branch = 0; Branch < Node.Branches.Num(); ++Branch)
					{
						// `01 ID:000056 guybrush Say("Hi.") -> label if (condition) <once>;`: its command is its output's node,
						// on the entry's line (an entry line has no metadata of its own).
						const bool bEntryDisabled = Node.EntryDisabled.IsValidIndex(Branch) && Node.EntryDisabled[Branch];
						const FString Condition = Node.CaseValues.IsValidIndex(Branch) ? Node.CaseValues[Branch].TrimStartAndEnd() : FString();
						// (An entry with no command yet is written without one: it doesn't compile, but reads.)
						const int32 CommandIndex = Node.Branches[Branch];
						static const FBangoGraphNode NoCommand;
						const FBangoGraphNode& Command = CommandIndex != INDEX_NONE ? Graph.Nodes[CommandIndex] : NoCommand;
						if (CommandIndex != INDEX_NONE)
						{
							Written[CommandIndex] = true;
						}
						FString CommandText = Command.Text.TrimStartAndEnd();
						if (CommandText.EndsWith(TEXT(";")))
						{
							CommandText.LeftChopInline(1);
						}
						const uint8 Flags = Node.EntryFlags[Branch];
						const FString Goto = Node.EntryGotos[Branch].TrimStartAndEnd();
						FString Line = (Flags & Bango::GraphEntryKeyed) != 0
							? FString::Printf(TEXT("%02d"), Node.EntrySlots[Branch]) // its ID is its line's text key
							: FString::Printf(TEXT("%02d ID:%06d"), Node.EntrySlots[Branch], Node.EntryIds[Branch]);
						Line += CommandText.IsEmpty() ? FString() : TEXT(" ") + CommandText;
						Line += Goto.IsEmpty() ? FString() : TEXT(" -> ") + Goto;
						Line += Condition.IsEmpty() ? FString() : TEXT(" if (") + Condition + TEXT(")");
						Line += (Flags & Bango::GraphEntryOnce) ? TEXT(" <once>") : TEXT("");
						// Its command's own flags (none if the node doesn't say).
						TArray<FString> CustomFlags;
						if (Node.EntryCustomFlags.IsValidIndex(Branch))
						{
							Node.EntryCustomFlags[Branch].ParseIntoArray(CustomFlags, TEXT(" "));
						}
						for (const FString& CustomFlag : CustomFlags)
						{
							Line += TEXT(" <") + CustomFlag + TEXT(">");
						}
						Line += (Flags & Bango::GraphEntryTailOnly) ? TEXT(" <tailOnly>") : TEXT("");
						Line += (Flags & Bango::GraphEntryFallback) ? TEXT(" <fallback>") : TEXT("");
						Line += TEXT(";");
						if (bEntryDisabled)
						{
							Line = TEXT("/* ") + Line + TEXT(" */");
						}
						AddComment(Command.Comment, EntryIndent, EntryDetached);
						AddCode(EntryIndent, EntryDetached, Line, CommandIndex != INDEX_NONE ? &Command : nullptr); // the line is the command's node
					}
					AddCode(Indent, Detached, TEXT("}"), nullptr);
					return true;
				}
				if (!WriteBlock(Graph, Node.Branches[0], Indent, Detached, Depth))
				{
					return false;
				}
				AddCode(Indent, Detached, TEXT("}"), nullptr);
				return true;
			}

			case EBangoGraphNodeKind::Spawn:
			{
				AddCode(Indent, Detached, Text.IsEmpty() ? FString(TEXT("spawn")) : Text + TEXT(" = spawn"), &Node);
				if (!WriteBlock(Graph, Node.Branches[0], Indent, Detached, Depth))
				{
					return false;
				}
				AddCode(Indent, Detached, TEXT("}"), nullptr);
				return true;
			}

			case EBangoGraphNodeKind::Switch:
			{
				// `switch (value)` `{`, each case line with its block one deeper, `default:` only if it's wired, `}`.
				AddCode(Indent, Detached, FString(TEXT("switch (")) + Text + TEXT(")"), &Node);
				AddCode(Indent, Detached, TEXT("{"), nullptr);
				int32 CaseIndent = Indent;
				int32 CaseDetached = Detached;
				Deeper(CaseIndent, CaseDetached);
				const int32 DefaultBranch = Node.Branches.Num() - 1;
				for (int32 Branch = 0; Branch < Node.Branches.Num(); ++Branch)
				{
					if (Branch == DefaultBranch && Node.Branches[Branch] == INDEX_NONE)
					{
						break;
					}
					AddCode(CaseIndent, CaseDetached, Branch == DefaultBranch ? FString(TEXT("default:")) : FString(TEXT("case ")) + Node.CaseValues[Branch] + TEXT(":"), nullptr);
					if (!WriteBlock(Graph, Node.Branches[Branch], CaseIndent, CaseDetached, Depth + 1))
					{
						return false;
					}
					AddCode(CaseIndent, CaseDetached, TEXT("}"), nullptr);
				}
				AddCode(Indent, Detached, TEXT("}"), nullptr);
				return true;
			}

			case EBangoGraphNodeKind::If:
			{
				AddCode(Indent, Detached, FString(bElseIf ? TEXT("else if (") : TEXT("if (")) + Text + TEXT(")"), &Node);
				if (!WriteBlock(Graph, Node.Branches[0], Indent, Detached, Depth))
				{
					return false;
				}
				const int32 FalseBranch = Node.Branches[1];
				if (FalseBranch == INDEX_NONE)
				{
					AddCode(Indent, Detached, TEXT("}"), nullptr);
					return true;
				}
				AddCode(Indent, Detached, TEXT("}"), nullptr);

				// Compact, reroutes aren't written, so a False branch that starts with some is read past them.
				int32 FalseStart = FalseBranch;
				while (bCompact && Graph.Nodes[FalseStart].Kind == EBangoGraphNodeKind::Reroute && Graph.Nodes[FalseStart].Next != INDEX_NONE && !Written[Graph.Nodes[FalseStart].Next])
				{
					FalseStart = Graph.Nodes[FalseStart].Next;
				}
				const FBangoGraphNode& FalseNode = Graph.Nodes[FalseStart];
				if (FalseNode.Kind == EBangoGraphNodeKind::If && FalseNode.Next == INDEX_NONE && FalseNode.ThenGoto.IsEmpty() && FalseNode.InLabel.IsEmpty() && !IsWrittenDisabled(FalseNode))
				{
					// A False branch that is just another if, with nothing after it, is written as `else if`.
					if (Depth + 1 > MaxNestingDepth)
					{
						return Fail(TEXT("The graph is nested too deeply (more than 64 blocks inside each other)."));
					}
					for (int32 i = FalseBranch; i != FalseStart; i = Graph.Nodes[i].Next)
					{
						Written[i] = true;
						CarryComment(Graph.Nodes[i].Comment);
					}
					return WriteNode(Graph, FalseStart, Indent, Detached, Depth + 1, true);
				}

				AddCode(Indent, Detached, TEXT("else"), nullptr);
				if (!WriteBlock(Graph, FalseBranch, Indent, Detached, Depth))
				{
					return false;
				}
				AddCode(Indent, Detached, TEXT("}"), nullptr);
				return true;
			}
			}
			return Fail(TEXT("Internal error: unknown node kind."));
		}

		void AddCode(int32 Indent, int32 Detached, const FString& Code, const FBangoGraphNode* Node)
		{
			FOutLine& Line = Out.AddDefaulted_GetRef();
			Line.Indent = Indent;
			Line.DetachedIndent = Detached;
			Line.Code = Code;
			if (Node && !bCompact)
			{
				Line.bHasMetadata = true;
				Line.NodeID = Node->NodeID;
				Line.X = Node->X;
				Line.Y = Node->Y;
			}
		}

		void AddComment(const FString& Comment, int32 Indent, int32 Detached)
		{
			if (Comment.IsEmpty())
			{
				return;
			}
			FString Current;
			for (int32 i = 0; i <= Comment.Len(); ++i)
			{
				if (i == Comment.Len() || Comment[i] == TEXT('\n'))
				{
					AddCode(Indent, Detached, Current.IsEmpty() ? FString(TEXT("//")) : FString(TEXT("// ")) + Current, nullptr);
					Current.Reset();
				}
				else if (Comment[i] != TEXT('\r'))
				{
					Current.AppendChar(Comment[i]);
				}
			}
		}

		/** A section heading: a blank line (unless it's the first line), `//` and the heading, then a blank line. */
		void AddHeading(const TCHAR* Heading)
		{
			if (Out.Num() > 0)
			{
				AddBlank();
			}
			if (bCompact)
			{
				return; // only the blank line between parts
			}
			AddCode(0, -1, FString(TEXT("//")) + Heading, nullptr);
			AddBlank();
		}

		static bool IsBlankLine(const FOutLine& Line)
		{
			return Line.Code.IsEmpty() && !Line.bDetachedSpacer && !Line.bHasMetadata && Line.DetachedIndent < 0 && Line.MoreReroutes.Num() == 0;
		}

		void AddBlank()
		{
			FOutLine& Line = Out.AddDefaulted_GetRef();
			Line.Indent = 0;
		}

		/** The empty line between two nodes: a blank line, or a bare `//~` inside a disconnected chain. */
		void AddSpacer(int32 Detached)
		{
			FOutLine& Line = Out.AddDefaulted_GetRef();
			Line.Indent = 0;
			Line.bDetachedSpacer = Detached >= 0;
		}

		void Format(FString& OutText)
		{
			int32 Column = 0;
			for (const FOutLine& Line : Out)
			{
				const int32 Width = Line.Width();
				if (Line.bHasMetadata && Width <= MaxMetadataColumn && Width > Column)
				{
					Column = Width;
				}
			}
			Column += 4;

			OutText.Reset();
			for (const FOutLine& Line : Out)
			{
				if (Line.bDetachedSpacer)
				{
					OutText += TEXT("//~\n");
					continue;
				}
				for (int32 i = 0; i < Line.Indent; ++i)
				{
					OutText += TEXT("\t");
				}
				if (Line.DetachedIndent >= 0 && (!Line.Code.IsEmpty() || Line.bHasMetadata))
				{
					OutText += TEXT("//~ ");
					for (int32 i = 0; i < Line.DetachedIndent; ++i)
					{
						OutText += TEXT("\t");
					}
				}
				OutText += Line.Code;
				if (Line.bHasMetadata)
				{
					const int32 Width = Line.Width();
					const int32 Spaces = Width + 4 > Column ? 4 : Column - Width;
					for (int32 i = 0; i < Spaces; ++i)
					{
						OutText += TEXT(" ");
					}
					OutText += FString::Printf(TEXT("//@%lld(%d, %d)"), Line.NodeID, Line.X, Line.Y);
					for (const FBangoGraphNode* More : Line.MoreReroutes)
					{
						OutText += FString::Printf(TEXT(" @%lld(%d, %d)"), More->NodeID, More->X, More->Y);
					}
				}
				OutText += TEXT("\n");
			}
		}
	};
}

namespace Bango
{
	void SetGraphCommands(const IBangoCommandLookup* Commands)
	{
		BangoGraphWriterPrivate::GraphCommands = Commands;
	}

	const IBangoCommandLookup* GetGraphCommands()
	{
		return BangoGraphWriterPrivate::GraphCommands;
	}

	TArray<FString> FindMovedSections(const FBangoGraphDocument& Document)
	{
		TArray<FString> Moved;
		for (int32 GraphIndex = -1; GraphIndex < Document.Functions.Num(); ++GraphIndex)
		{
			const FBangoGraph& Graph = GraphIndex < 0 ? Document.Main : Document.Functions[GraphIndex];
			FString Unused;
			BangoGraphWriterPrivate::FWriter Writer(Unused, false, true);
			TArray<int32> Labels;
			TArray<int32> Owners;
			TArray<int32> Branches;
			Writer.GetSectionBlocks(Graph, Labels, Owners, Branches);
			for (const FBangoGraphDocument::FSectionHome& Home : Document.SectionHomes)
			{
				if (Home.Graph != GraphIndex)
				{
					continue;
				}
				for (int32 Index = 0; Index < Labels.Num(); ++Index)
				{
					if (Labels[Index] == Home.Label && (Owners[Index] != Home.Owner || Branches[Index] != Home.Branch))
					{
						Moved.Add(Bango::GetNodeLabel(Graph.Nodes[Home.Label]));
					}
				}
			}
		}
		return Moved;
	}

	int32 CountGraphNodes(const FBangoGraphDocument& Document)
	{
		int32 Count = 0;
		auto CountIn = [&Count](const FBangoGraph& Graph)
		{
			for (const FBangoGraphNode& Node : Graph.Nodes)
			{
				Count += Node.Kind != EBangoGraphNodeKind::Entry ? 1 : 0;
			}
		};
		CountIn(Document.Main);
		for (const FBangoGraph& Function : Document.Functions)
		{
			CountIn(Function);
		}
		return Count;
	}

	bool IsWrittenCompact(const FBangoGraphDocument& Document, const FBangoGraphWriteOptions& Options)
	{
		return Options.bCompact || (Options.bFollowUsesGraphEditor && !Document.bUsesGraphEditor);
	}

	bool WriteGraphText(const FBangoGraphDocument& Document, FString& OutText, FString& OutError)
	{
		return WriteGraphText(Document, OutText, OutError, FBangoGraphWriteOptions());
	}

	bool WriteGraphText(const FBangoGraphDocument& Document, FString& OutText, FString& OutError, const FBangoGraphWriteOptions& Options)
	{
		OutError.Reset();
		BangoGraphWriterPrivate::FWriter Writer(OutError, IsWrittenCompact(Document, Options), /*bFunctionsHeading*/ !Options.bCompact);
		if (!Writer.Run(Document, OutText))
		{
			OutText.Reset();
			return false;
		}
		return true;
	}
}
