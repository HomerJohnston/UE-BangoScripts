#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "BangoEdGraphBuilder.h"
#include "BangoEdGraphNode.h"
#include "BangoEdGraphSchema.h"
#include "Bango.h"
#include "BangoGraph.h"
#include "BangoGraphEdit.h"
#include "BangoGraphLayout.h"
#include "BangoParser.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraph/EdGraphSchema.h"
#include "EdGraphUtilities.h"
#include "Logging/TokenizedMessage.h"
#include "Editor.h"
#include "Editor/Transactor.h"
#include "UObject/StrongObjectPtr.h"
#include "BangoCommand.h"
#include "BangoNodeDecorator.h"
#include "Misc/ScopeExit.h"
#include "SBangoGraphNode.h"
#include "SBangoEntryDragRow.h"
#include "SGraphPin.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBangoEdGraphBuilderTest, "Bango.ScriptEditor.EdGraph",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBangoEdGraphBuilderTest::RunTest(const FString& Parameters)
{
	const TCHAR* Source =
		TEXT("// About this script\n")
		TEXT("\n")
		TEXT("// Start here\n")
		TEXT("#inputs (int _n = 1)\n")
		TEXT("if (_n > 0)    //@1(10, 0)\n")
		TEXT("{\n")
		TEXT("\tSleep(1.5);    //@2(20, 5)\n")
		TEXT("};\n")
		TEXT("while (false)    //@3(20, 0)\n")
		TEXT("{\n")
		TEXT("};\n");

	FBangoGraphDocument Doc;
	FBangoCompileError Error;
	if (!TestTrue(TEXT("build"), Bango::BuildGraph(Source, TEXT("test.bango"), Doc, Error)))
	{
		AddError(Error.ToString());
		return false;
	}

	const TSharedPtr<FBangoNodeLayoutContext> Context = MakeShared<FBangoNodeLayoutContext>(Bango::MakeNodeLayoutContext(Doc, &FBangoModule::Get().GetCommands()));
	TStrongObjectPtr<UEdGraph> Graph(BangoScriptEditor::CreateEdGraph(Doc.Main, Context));
	BangoScriptEditor::SetDescription(Graph.Get(), Doc.Description);
	TestEqual(TEXT("node count"), Graph->Nodes.Num(), 4);
	if (Graph->Nodes.Num() != 4)
	{
		return false;
	}

	UBangoEdGraphNode* Entry = Cast<UBangoEdGraphNode>(Graph->Nodes[0]);
	UBangoEdGraphNode* If = Cast<UBangoEdGraphNode>(Graph->Nodes[1]);
	UBangoEdGraphNode* SleepNode = Cast<UBangoEdGraphNode>(Graph->Nodes[2]);
	UBangoEdGraphNode* While = Cast<UBangoEdGraphNode>(Graph->Nodes[3]);
	if (!TestTrue(TEXT("all nodes are Bango nodes"), Entry && If && SleepNode && While))
	{
		return false;
	}

	TestTrue(TEXT("entry has no input"), Entry->IsEntry() && Entry->GetInputPin() == nullptr);
	TestEqual(TEXT("entry comment"), Entry->NodeComment, FString(TEXT("Start here")));
	TestEqual(TEXT("the script's description is kept on Script Start, not shown"), Entry->Description, FString(TEXT("About this script")));
	TestTrue(TEXT("entry comment bubble shown"), Entry->bCommentBubbleVisible);
	TestEqual(TEXT("if position X (grid units * 16)"), If->NodePosX, 10 * BangoGraphGridSize);
	TestEqual(TEXT("hint position Y"), SleepNode->NodePosY, 5 * BangoGraphGridSize);
	TestEqual(TEXT("if text"), If->Text, FString(TEXT("_n > 0")));
	TestEqual(TEXT("if pins: In, True, False, Then"), If->Pins.Num(), 4);
	TestEqual(TEXT("while pins: In, Body, Completed"), While->Pins.Num(), 3);

	auto LinkedNode = [](UEdGraphPin* Pin) -> UEdGraphNode*
	{
		return Pin && Pin->LinkedTo.Num() == 1 ? Pin->LinkedTo[0]->GetOwningNode() : nullptr;
	};
	TestTrue(TEXT("entry -> if"), LinkedNode(Entry->GetNextPin()) == If);
	TestTrue(TEXT("if True -> hint"), LinkedNode(If->GetBranchPin(0)) == SleepNode);
	TestTrue(TEXT("if False is empty"), If->GetBranchPin(1)->LinkedTo.Num() == 0);
	TestTrue(TEXT("if Then -> while"), LinkedNode(If->GetNextPin()) == While);
	TestTrue(TEXT("while Body is empty"), While->GetBranchPin(0)->LinkedTo.Num() == 0);

	TestEqual(TEXT("an if's main output's name (its Then is its true block)"), If->GetPinDisplayName(If->GetNextPin()).ToString(), FString(TEXT("After")));
	TestEqual(TEXT("an if's true block's pin label"), If->GetPinDisplayName(If->GetBranchPin(0)).ToString(), FString(TEXT("Then")));
	TestEqual(TEXT("a loop's main output is Then"), While->GetPinDisplayName(While->GetNextPin()).ToString(), FString(TEXT("Then")));
	TestEqual(TEXT("Else pin label"), If->GetPinDisplayName(If->GetBranchPin(1)).ToString(), FString(TEXT("Else")));
	TestEqual(TEXT("plain exec out has no label"), SleepNode->GetPinDisplayName(SleepNode->GetNextPin()).ToString(), FString());
	TestEqual(TEXT("if title"), If->GetNodeTitle(ENodeTitleType::FullTitle).ToString(), FString(TEXT("If")));
	TestEqual(TEXT("if field"), If->Layout.Fields.Num() == 1 ? If->Layout.Fields[0].Text : FString(), FString(TEXT("_n > 0")));
	TestEqual(TEXT("entry fields (one per parameter; the namespace is in SCRIPT CONFIG, not on the node)"), Entry->Layout.Fields.Num(), 1);

	// A built-in command gets its own node, with a field per parameter.
	TestEqual(TEXT("Sleep title"), SleepNode->GetNodeTitle(ENodeTitleType::FullTitle).ToString(), FString(TEXT("Sleep")));
	TestTrue(TEXT("Sleep is a command node"), SleepNode->Layout.Style == EBangoNodeStyle::Command);
	TestTrue(TEXT("Sleep has a Time field holding 1.5"), SleepNode->Layout.Fields.Num() == 1 && SleepNode->Layout.Fields[0].Label.Equals(TEXT("Time"), ESearchCase::CaseSensitive) && SleepNode->Layout.Fields[0].Text == TEXT("1.5"));
	TestTrue(TEXT("Sleep's Time is described as Seconds"), SleepNode->Layout.Fields.Num() == 1 && SleepNode->Layout.Fields[0].Description.StartsWith(TEXT("Seconds"), ESearchCase::CaseSensitive));
	TestFalse(TEXT("no error on a known command"), SleepNode->bHasCompilerMessage);

	// Reading the editor graph back gives the same document.
	{
		FBangoGraphDocument Back;
		FString BuildError;
		TArray<UEdGraph*> Graphs = { Graph.Get() };
		TestTrue(TEXT("build document"), BangoScriptEditor::BuildDocument(Graphs, Back, nullptr, BuildError));
		TestTrue(TEXT("the editor graph reads back as the same document"), Back.Main == Doc.Main);
		TestEqual(TEXT("and with the same description"), Back.Description, Doc.Description);
	}

	// Double-clicking a wire puts a reroute on it; reading the graph back gives the reroute a new NodeID.
	{
		UEdGraphPin* IfThen = If->GetNextPin();
		UEdGraphPin* WhileIn = While->GetInputPin();
		Graph->GetSchema()->OnPinConnectionDoubleCicked(IfThen, WhileIn, FVector2f(200.0f, 40.0f));
		UBangoEdGraphNode* Reroute = Graph->Nodes.Num() == 5 ? Cast<UBangoEdGraphNode>(Graph->Nodes[4]) : nullptr;
		if (TestNotNull(TEXT("a reroute was added"), Reroute))
		{
			TestTrue(TEXT("it's a reroute, with an input and one output"), Reroute->IsReroute() && Reroute->Pins.Num() == 2);
			TestTrue(TEXT("if Then -> reroute -> while"), LinkedNode(IfThen) == Reroute && LinkedNode(Reroute->GetNextPin()) == While);
			FBangoGraphDocument WithReroute;
			FString BuildError;
			FString Text;
			TArray<UEdGraph*> Graphs = { Graph.Get() };
			TestTrue(TEXT("build document with the reroute"), BangoScriptEditor::BuildDocument(Graphs, WithReroute, nullptr, BuildError));
			TestEqual(TEXT("the reroute gets the next free NodeID"), Reroute->NodeID, (int64)4);
			TestTrue(TEXT("the reroute is saved as a line with only its //@"), Bango::WriteGraphText(WithReroute, Text, BuildError)
				&& Text.Contains(FString(TEXT("}\n")) + FString::ChrN(19, TEXT(' ')) + TEXT("//@4(12, 2)\n\nwhile (false)")));
			// Put the graph back as it was, for the checks below.
			Reroute->BreakAllNodeLinks();
			Graph->RemoveNode(Reroute);
			IfThen->MakeLinkTo(WhileIn);
		}
	}

	// The add-node menu: dragged off a wired pin, the new node goes in the middle of the wire; dragged off an
	// unwired one, it's just wired to it. Its fields start empty.
	{
		UBangoEdGraphNode* Sibling = If;
		FBangoSchemaAction_NewNode NewIf(FText::FromString(TEXT("Flow Control")), FText::FromString(TEXT("If")), FText(), FText(), (uint8)EBangoGraphNodeKind::If, FString());
		UBangoEdGraphNode* Inserted = Cast<UBangoEdGraphNode>(NewIf.PerformAction(Graph.Get(), If->GetNextPin(), FVector2f(200.0f, 40.0f), false));
		if (TestNotNull(TEXT("the menu made a node"), Inserted))
		{
			TestTrue(TEXT("if Then -> new if -> while"), LinkedNode(If->GetNextPin()) == Inserted && LinkedNode(Inserted->GetNextPin()) == While);
			TestTrue(TEXT("the new node shares the layout context"), Inserted->LayoutContext == Sibling->LayoutContext);
			TestTrue(TEXT("the new If's condition is empty"), Inserted->Layout.Fields.Num() == 1 && !Inserted->Layout.Fields[0].bPresent);
			TestEqual(TEXT("the new node is on the grid"), Inserted->NodePosX % BangoGraphGridSize, 0);

			// Dragged off the (unwired) Else pin of the new If.
			FBangoSchemaAction_NewNode NewSet(FText::FromString(TEXT("Variables")), FText::FromString(TEXT("Set")), FText(), FText(), (uint8)EBangoGraphNodeKind::Assign, TEXT("="));
			UBangoEdGraphNode* Set = Cast<UBangoEdGraphNode>(NewSet.PerformAction(Graph.Get(), Inserted->GetBranchPin(1), FVector2f(300.0f, 120.0f), false));
			TestTrue(TEXT("new if Else -> set"), Set && LinkedNode(Inserted->GetBranchPin(1)) == Set && Set->GetNextPin()->LinkedTo.Num() == 0);

			// Both read back, with new NodeIDs.
			FBangoGraphDocument WithNew;
			FString BuildError;
			TArray<UEdGraph*> Graphs = { Graph.Get() };
			TestTrue(TEXT("build document with the new nodes"), BangoScriptEditor::BuildDocument(Graphs, WithNew, nullptr, BuildError));
			TestTrue(TEXT("the new nodes get NodeIDs"), Inserted->NodeID > 0 && Set && Set->NodeID > 0 && Set->NodeID != Inserted->NodeID);

			// The add-node menu itself offers them.
			FGraphContextMenuBuilder Menu(Graph.Get());
			Graph->GetSchema()->GetGraphContextActions(Menu);
			TestTrue(TEXT("the menu has entries"), Menu.GetNumActions() > 10);

			// Put the graph back as it was, for the checks below.
			if (Set)
			{
				Set->BreakAllNodeLinks();
				Graph->RemoveNode(Set);
			}
			Inserted->BreakAllNodeLinks();
			Graph->RemoveNode(Inserted);
			If->GetNextPin()->MakeLinkTo(While->GetInputPin());
		}
	}

	// Copy and paste: the nodes' text form keeps wires between copied nodes and drops wires to the rest.
	{
		TSet<UObject*> ToCopy = { If, SleepNode };
		FString Exported;
		FEdGraphUtilities::ExportNodesToText(ToCopy, Exported);
		TestTrue(TEXT("copied nodes can be pasted into a Bango graph"), FEdGraphUtilities::CanImportNodesFromText(Graph.Get(), Exported));
		TSet<UEdGraphNode*> Imported;
		FEdGraphUtilities::ImportNodesFromText(Graph.Get(), Exported, Imported);
		UBangoEdGraphNode* IfCopy = nullptr;
		UBangoEdGraphNode* SleepCopy = nullptr;
		for (UEdGraphNode* Node : Imported)
		{
			UBangoEdGraphNode* BangoNode = Cast<UBangoEdGraphNode>(Node);
			if (BangoNode && BangoNode->GetKind() == EBangoGraphNodeKind::If)
			{
				IfCopy = BangoNode;
			}
			else if (BangoNode && BangoNode->Text == SleepNode->Text)
			{
				SleepCopy = BangoNode;
			}
		}
		if (TestTrue(TEXT("both nodes pasted"), Imported.Num() == 2 && IfCopy && SleepCopy))
		{
			TestEqual(TEXT("the pasted If keeps its text"), IfCopy->Text, If->Text);
			TestTrue(TEXT("the wire between the copied nodes is kept"), LinkedNode(IfCopy->GetBranchPin(0)) == SleepCopy);
			TestTrue(TEXT("wires to nodes that weren't copied are dropped"), IfCopy->GetInputPin()->LinkedTo.Num() == 0 && IfCopy->GetNextPin()->LinkedTo.Num() == 0);
			TestTrue(TEXT("the originals keep their wires"), LinkedNode(Entry->GetNextPin()) == If && LinkedNode(If->GetNextPin()) == While);
			for (UEdGraphNode* Node : Imported)
			{
				Node->BreakAllNodeLinks();
				Graph->RemoveNode(Node);
			}
		}
		TestFalse(TEXT("an entry node is never pasted"), Entry->CanPasteHere(Graph.Get()));
		TestTrue(TEXT("other nodes can be"), If->CanPasteHere(Graph.Get()));
	}

	// Editing a field through the node changes its text and layout, and a bad edit changes nothing.
	{
		FString EditError;
		TestTrue(TEXT("edit Sleep's Time"), SleepNode->SetFieldValue(0, TEXT("2.0"), EditError));
		TestEqual(TEXT("Sleep text after the edit"), SleepNode->Text, FString(TEXT("Sleep(2.0)")));
		TestEqual(TEXT("Sleep field after the edit"), SleepNode->Layout.Fields[0].Text, FString(TEXT("2.0")));
		TestFalse(TEXT("a bad edit is refused"), SleepNode->SetFieldValue(0, TEXT("2.0) // oops"), EditError));
		TestEqual(TEXT("a refused edit leaves the text"), SleepNode->Text, FString(TEXT("Sleep(2.0)")));
		TestFalse(TEXT("the refusal says why"), EditError.IsEmpty());
	}

	// A placeholder without a value: a warning on its field (not an error), and a nil when saved.
	{
		FBangoGraphDocument LogDoc;
		if (TestTrue(TEXT("build WriteLog graph"), Bango::BuildGraph(TEXT("WriteLog(\"a {0} {1}\", 1); //@1(0, 0)\n"), TEXT("log.bango"), LogDoc, Error)))
		{
			const TSharedPtr<FBangoNodeLayoutContext> LogContext = MakeShared<FBangoNodeLayoutContext>(Bango::MakeNodeLayoutContext(LogDoc, &FBangoModule::Get().GetCommands()));
			TStrongObjectPtr<UEdGraph> LogGraph(BangoScriptEditor::CreateEdGraph(LogDoc.Main, LogContext));
			UBangoEdGraphNode* LogNode = LogGraph->Nodes.Num() == 2 ? Cast<UBangoEdGraphNode>(LogGraph->Nodes[1]) : nullptr;
			if (TestNotNull(TEXT("WriteLog node"), LogNode))
			{
				TestEqual(TEXT("rows: text, {0}, {1}"), LogNode->Layout.Fields.Num(), 3);
				TestEqual(TEXT("one warning"), LogNode->UpdateCompileWarnings(), 1);
				TestTrue(TEXT("the warning is on {1}"), LogNode->FindFieldWarning(2) != nullptr && LogNode->FindFieldWarning(1) == nullptr);
				TestTrue(TEXT("the banner is a warning, not an error"), LogNode->bHasCompilerMessage && LogNode->ErrorType == EMessageSeverity::Warning);
				LogNode->UpdateLayout();
				TestTrue(TEXT("a new layout clears the warning"), LogNode->FieldWarnings.Num() == 0 && !LogNode->bHasCompilerMessage);

				FBangoGraphDocument Saved;
				FString BuildError;
				TArray<UEdGraph*> LogGraphs = { LogGraph.Get() };
				TestTrue(TEXT("read back"), BangoScriptEditor::BuildDocument(LogGraphs, Saved, nullptr, BuildError));
				Bango::FillMissingPlaceholders(Saved, *LogContext);
				TestEqual(TEXT("saved with a nil"), Saved.Main.Nodes.Num() == 2 ? Saved.Main.Nodes[1].Text : FString(), FString(TEXT("WriteLog(\"a {0} {1}\", 1, nil)")));
				TestEqual(TEXT("the node itself still shows {1} as missing"), LogNode->Text, FString(TEXT("WriteLog(\"a {0} {1}\", 1)")));
			}
		}
	}

	// Localized text: the namespace kept on Script Start (edited in SCRIPT CONFIG), and a text field that keeps its key when retyped.
	{
		FBangoGraphDocument TextDoc;
		const TCHAR* TextSource =
			TEXT("#TEXT_NAMESPACE \"Bango.Tests\"\n")
			TEXT("\n")
			TEXT("Say(TEXT(\"Greeting\", \"Hi there\"));    //@1(0, 0)\n");
		if (TestTrue(TEXT("build text graph"), Bango::BuildGraph(TextSource, TEXT("text.bango"), TextDoc, Error)))
		{
			// No built-in command shows a text as a statement, so the test has one: Say(text).
			FBangoCommandTable SayCommands;
			FString SayError;
			SayCommands.Add(FBangoCommandSignature::Make(TEXT("Say")).Param(TEXT("Msg"), FBangoType::Text()), SayError);
			const TSharedPtr<FBangoNodeLayoutContext> TextContext = MakeShared<FBangoNodeLayoutContext>(Bango::MakeNodeLayoutContext(TextDoc, &SayCommands));
			TStrongObjectPtr<UEdGraph> TextGraph(BangoScriptEditor::CreateEdGraph(TextDoc.Main, TextContext));
			BangoScriptEditor::SetLocNamespace(TextGraph.Get(), TextDoc.bHasLocNamespace, TextDoc.LocNamespace);
			UBangoEdGraphNode* TextEntry = TextGraph->Nodes.Num() == 2 ? Cast<UBangoEdGraphNode>(TextGraph->Nodes[0]) : nullptr;
			UBangoEdGraphNode* SayNode = TextGraph->Nodes.Num() == 2 ? Cast<UBangoEdGraphNode>(TextGraph->Nodes[1]) : nullptr;
			if (TestNotNull(TEXT("Script Start"), TextEntry) && TestNotNull(TEXT("Say node"), SayNode))
			{
				TestEqual(TEXT("Script Start keeps the namespace"), TextEntry->LocNamespace, FString(TEXT("Bango.Tests")));
				TestEqual(TEXT("but has no row for it"), TextEntry->Layout.Fields.Num(), 0);
				TArray<UEdGraph*> TextGraphs = { TextGraph.Get() };
				FBangoGraphDocument Back;
				FString BuildError;
				TestTrue(TEXT("read back"), BangoScriptEditor::BuildDocument(TextGraphs, Back, nullptr, BuildError));
				TestTrue(TEXT("the namespace reads back"), Back == TextDoc);

				FString EditError;
				TestTrue(TEXT("rename the namespace"), TextEntry->SetLocNamespace(TEXT(" Bango.Other ")));
				TestEqual(TEXT("renamed, without the spaces"), TextEntry->LocNamespace, FString(TEXT("Bango.Other")));
				TestFalse(TEXT("the same name changes nothing"), TextEntry->SetLocNamespace(TEXT("Bango.Other")));
				TestTrue(TEXT("clear the namespace"), TextEntry->SetLocNamespace(FString()));
				TestFalse(TEXT("cleared"), TextEntry->bHasLocNamespace);
				TestTrue(TEXT("put it back"), TextEntry->SetLocNamespace(TEXT("Bango.Tests")));

				const FBangoNodeField& TextField = SayNode->Layout.Fields[0];
				TestTrue(TEXT("Say's Msg is a localized text field"), Bango::IsLocalizedTextField(TextField));
				TestEqual(TEXT("it shows the source text"), Bango::GetFieldDisplayText(TextField), FString(TEXT("Hi there")));
				const FString Retyped = Bango::GetFieldValueFromTyped(TextField, TEXT("Hello"));
				TestTrue(TEXT("retyping keeps the key"), SayNode->SetFieldValue(0, Retyped, EditError));
				TestEqual(TEXT("retyped"), SayNode->Text, FString(TEXT("Say(TEXT(\"Greeting\", \"Hello\"))")));

				FBangoTextLiteral Literal;
				TestTrue(TEXT("the field is a text literal"), Bango::ParseTextLiteral(SayNode->Layout.Fields[0].Text, Literal));
				Literal.Notes = TEXT("Said by the guard");
				TestTrue(TEXT("add notes"), SayNode->SetFieldValue(0, Bango::MakeTextLiteral(Literal), EditError));
				TestEqual(TEXT("with notes"), SayNode->Text, FString(TEXT("Say(TEXT(\"Greeting\", \"Hello\", \"Said by the guard\"))")));
			}
		}
	}

	// Set nodes show their variable's type: the editor node passes its NodeID, which the layout context's variable
	// types are kept by.
	{
		FBangoGraphDocument VarDoc;
		if (TestTrue(TEXT("build variable graph"), Bango::BuildGraph(TEXT("scriptVar int _n = 1;\n_n = 2;    //@2(0, 1)\n"), TEXT("vars.bango"), VarDoc, Error)))
		{
			const TSharedPtr<FBangoNodeLayoutContext> VarContext = MakeShared<FBangoNodeLayoutContext>(Bango::MakeNodeLayoutContext(VarDoc, &FBangoModule::Get().GetCommands()));
			TStrongObjectPtr<UEdGraph> VarGraph(BangoScriptEditor::CreateEdGraph(VarDoc.Main, VarContext));
			UBangoEdGraphNode* SetNode = VarGraph->Nodes.Num() == 2 ? Cast<UBangoEdGraphNode>(VarGraph->Nodes[1]) : nullptr;
			if (TestNotNull(TEXT("Set node"), SetNode))
			{
				TestTrue(TEXT("Set's Var is an int variable"), SetNode->Layout.Fields.Num() == 2 && SetNode->Layout.Fields[0].bVariable && SetNode->Layout.Fields[0].VariableType == TEXT("int"));
				TestTrue(TEXT("Set's Value is an int"), SetNode->Layout.Fields.Num() == 2 && SetNode->Layout.Fields[1].TypeHint == TEXT("int"));
			}
		}
	}

	// Breaking wires can be undone. The graph editor calls the schema without a transaction (Alt-click,
	// "Break This Link"), so the schema has to open one, or Ctrl+Z undoes the action before instead.
	if (GEditor && GEditor->Trans)
	{
		const UEdGraphSchema* Schema = Graph->GetSchema();
		auto UndoSteps = []() { return GEditor->Trans->GetQueueLength() - GEditor->Trans->GetUndoCount(); };

		const int32 StepsBefore = UndoSteps();
		Schema->BreakSinglePinLink(If->GetBranchPin(0), SleepNode->GetInputPin());
		TestTrue(TEXT("break one link: the wire is gone"), If->GetBranchPin(0)->LinkedTo.Num() == 0);
		TestEqual(TEXT("break one link: makes one undo step"), UndoSteps(), StepsBefore + 1);
		GEditor->UndoTransaction();
		TestTrue(TEXT("undo brings the wire back"), LinkedNode(If->GetBranchPin(0)) == SleepNode);
		TestTrue(TEXT("on both ends"), LinkedNode(SleepNode->GetInputPin()) == If);
		GEditor->RedoTransaction();
		TestTrue(TEXT("redo breaks it again"), If->GetBranchPin(0)->LinkedTo.Num() == 0);

		const int32 StepsBeforeAll = UndoSteps();
		Schema->BreakPinLinks(*If->GetNextPin(), /*bSendsNodeNotifcation*/ true);
		TestTrue(TEXT("break a pin's links: the wire is gone"), If->GetNextPin()->LinkedTo.Num() == 0);
		TestEqual(TEXT("break a pin's links: makes one undo step"), UndoSteps(), StepsBeforeAll + 1);
		GEditor->UndoTransaction();
		TestTrue(TEXT("undo brings Then -> While back"), LinkedNode(If->GetNextPin()) == While);
	}
	else
	{
		AddWarning(TEXT("No editor transaction buffer; the undo checks were skipped."));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBangoSlotEntriesTest, "Bango.ScriptEditor.SlotEntries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBangoSlotEntriesTest::RunTest(const FString& Parameters)
{
	// Slot entries (spec section 7): a command with entries and no decorator of its own gets BangoScripts' rows, each
	// entry's command drawn in its row; slots, IDs, jumps and flags kept on the node, edited, and written back.
	FBangoCommandTable Table;
	FString TableError;
	TestTrue(TEXT("Talk"), Table.Add(FBangoCommandSignature::Make(TEXT("Talk")).Param(TEXT("Mode"), FBangoType::Int()).Block().Entries(/*bOptional*/ true)
		.EntryFlag(TEXT("showOnce"), INVTEXT("Show once"), INVTEXT("Used up when it's shown."), NAME_None, NAME_None, { TEXT("once") }), TableError));
	TestTrue(TEXT("Say"), Table.Add(FBangoCommandSignature::Make(TEXT("Say")).Param(TEXT("ID"), FBangoType::Int()).Param(TEXT("N"), FBangoType::Int()), TableError));
	const TCHAR* Source =
		TEXT("Talk(1)    //@1(10, 0)\n")
		TEXT("{\n")
		TEXT("\t01 ID:000010 Say(1) if (true) <once>;    //@2(20, 0)\n")
		TEXT("\t02 ID:000011 Say(2) -> away;    //@3(20, 4)\n")
		TEXT("}\n")
		TEXT("label away;    //@4(10, 8)\n");
	FBangoGraphDocument Doc;
	FBangoCompileError Error;
	if (!TestTrue(TEXT("build"), Bango::BuildGraph(Source, TEXT("slots.bango"), Doc, Error)))
	{
		AddError(Error.ToString());
		return false;
	}
	const TSharedPtr<FBangoNodeLayoutContext> Context = MakeShared<FBangoNodeLayoutContext>(Bango::MakeNodeLayoutContext(Doc, &Table));
	TStrongObjectPtr<UEdGraph> Graph(BangoScriptEditor::CreateEdGraph(Doc.Main, Context));
	UBangoEdGraphNode* Talk = nullptr;
	for (UEdGraphNode* Each : Graph->Nodes)
	{
		UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(Each);
		Talk = Node && Node->IsEntries() ? Node : Talk;
	}
	if (!TestNotNull(TEXT("the Talk node"), Talk))
	{
		return false;
	}
	TestEqual(TEXT("the Says aren't nodes: entry, Talk, label"), Graph->Nodes.Num(), 3);
	TestTrue(TEXT("BangoScripts' own rows"), Talk->GetNodeDecorator().IsValid() && Talk->IsEntryInRow(0) && Talk->IsEntryInRow(1)
		&& Talk->EntryRows[0].Statements.Num() == 1 && Talk->EntryRows[1].Statements.Num() == 1);
	TestTrue(TEXT("slots, IDs, jumps and flags"), Talk->EntrySlots == TArray<int32>({ 1, 2 }) && Talk->EntryIds == TArray<int32>({ 10, 11 })
		&& Talk->EntryGotos.Num() == 2 && Talk->EntryGotos[1] == TEXT("away") && Talk->EntryFlags == TArray<uint8>({ Bango::GraphEntryOnce, 0 }));

	auto Write = [this, &Graph]() -> FString
	{
		FBangoGraphDocument Written;
		FString WriteError;
		FString Text;
		if (!BangoScriptEditor::BuildDocument({ Graph.Get() }, Written, nullptr, WriteError) || !Bango::WriteGraphText(Written, Text, WriteError))
		{
			AddError(WriteError);
		}
		return Text;
	};
	FString Text = Write();
	TestTrue(TEXT("written back"), Text.Contains(TEXT("\t01 ID:000010 Say(1) if (true) <once>;")) && Text.Contains(TEXT("\t02 ID:000011 Say(2) -> away;")));

	FString Reason;
	// Slots out of order, and a fallback out of its place, go in: the compiler reports them (v0.245).
	TestTrue(TEXT("a slot out of order goes in"), Talk->SetEntrySlot(1, 0, Reason) && Talk->EntrySlots == TArray<int32>({ 1, 0 }));
	TestTrue(TEXT("two entries in one slot"), Talk->SetEntrySlot(1, 1, Reason) && Talk->EntrySlots == TArray<int32>({ 1, 1 }));
	TestTrue(TEXT("a fallback before an ordinary entry goes in"), Talk->SetEntryFlag(0, Bango::GraphEntryFallback, true, Reason)
		&& (Talk->EntryFlags[0] & Bango::GraphEntryFallback) != 0 && Talk->SetEntryFlag(0, Bango::GraphEntryFallback, false, Reason));
	TestTrue(TEXT("tailOnly turns fallback off, and fallback tailOnly"), Talk->SetEntryFlag(1, Bango::GraphEntryFallback, true, Reason)
		&& Talk->SetEntryFlag(1, Bango::GraphEntryTailOnly, true, Reason) && Talk->EntryFlags[1] == Bango::GraphEntryTailOnly
		&& Talk->SetEntryFlag(1, Bango::GraphEntryFallback, true, Reason) && Talk->EntryFlags[1] == Bango::GraphEntryFallback
		&& Talk->SetEntryFlag(1, Bango::GraphEntryFallback, false, Reason) && Talk->EntryFlags[1] == 0);
	TestFalse(TEXT("a flag the command doesn't declare is refused"), Talk->SetEntryCustomFlag(0, TEXT("twice"), true, Reason));
	TestTrue(TEXT("the command's own flag turns off once, which it excludes"), Talk->SetEntryCustomFlag(0, TEXT("showOnce"), true, Reason)
		&& Talk->EntryFlags[0] == 0 && Talk->HasEntryCustomFlag(0, TEXT("showOnce")));
	TestFalse(TEXT("a jump that isn't a name is refused"), Talk->SetEntryGoto(0, TEXT("not a name"), Reason));
	TestTrue(TEXT("a jump"), Talk->SetEntryGoto(0, TEXT("away"), Reason) && Talk->EntryGotos[0] == TEXT("away"));
	Text = Write();
	TestTrue(TEXT("edits written"), Text.Contains(TEXT("\t01 ID:000010 Say(1) -> away if (true) <showOnce>;")) && Text.Contains(TEXT("\t01 ID:000011 Say(2) -> away;")));
	TestTrue(TEXT("once turns off the command's own flag that excludes it"), Talk->SetEntryFlag(0, Bango::GraphEntryOnce, true, Reason)
		&& !Talk->HasEntryCustomFlag(0, TEXT("showOnce")) && Talk->SetEntryCustomFlag(0, TEXT("showOnce"), true, Reason));

	// Adding, inserting and moving: a new entry in the next slot with a new ID; inserted, it shares the slot above;
	// moved, IDs go with the entries, and the slot numbers stay with the places.
	Talk->AddSwitchCase();
	TestTrue(TEXT("Add Entry: the next slot, a new ID"), Talk->EntrySlots.Num() == 3 && Talk->EntrySlots[2] == 2 && Talk->EntryIds[2] > 11 && Talk->IsEntryInRow(2));
	const int32 NewId = Talk->EntryIds[2];
	FString MenuError;
	TestTrue(TEXT("Insert Entry at 1"), Talk->InsertEntryAt(1, MenuError) && Talk->EntrySlots == TArray<int32>({ 1, 1, 1, 2 }) && Talk->EntryIds[0] == 10 && Talk->EntryIds[2] == 11 && Talk->EntryIds[3] == NewId);
	Talk->MoveEntry(0, 1);
	TestTrue(TEXT("Move Entry Down"), Talk->EntryIds[1] == 10 && Talk->EntrySlots == TArray<int32>({ 1, 1, 1, 2 }) && Talk->EntryGotos[1] == TEXT("away"));
	Text = Write();
	TestTrue(TEXT("an entry with no command yet is written without one"), Text.Contains(FString::Printf(TEXT("\t02 ID:%06d;"), NewId)));

	// Moved to another node, an entry keeps its slot (v0.245).
	FString MoveError;
	UBangoEdGraphNode* NewTalk = Talk->MoveEntryToGraph(3, FVector2f(0.0f, 600.0f), MoveError);
	TestTrue(*FString::Printf(TEXT("moved to a new node, it keeps slot 2 (%s)"), *MoveError), NewTalk && NewTalk->EntrySlots == TArray<int32>({ 2 }) && NewTalk->EntryIds == TArray<int32>({ NewId }));
	TestTrue(TEXT("and back, still slot 2"), NewTalk && NewTalk->MoveEntryToNode(0, Talk, 0, MoveError) && Talk->EntrySlots == TArray<int32>({ 2, 1, 1, 1 }) && Talk->EntryIds[0] == NewId);
	return true;
}

// The tests of commands with entries below are written for the old entry blocks (`entry if (...): { ... }`, `default:`),
// which slot entries (spec v0.156) replaced. Stage 2 of slot entries (the graph editor) rewrites them; until then
// they're left out.
#if 0
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBangoEdGraphEntriesTest, "Bango.ScriptEditor.EdGraphEntries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBangoEdGraphEntriesTest::RunTest(const FString& Parameters)
{
	// Commands with entries (spec section 7): a row per entry, like a switch's cases, without Default.
	FBangoCommandTable Table;
	FString TableError;
	TestTrue(TEXT("Talk"), Table.Add(FBangoCommandSignature::Make(TEXT("Talk")).Param(TEXT("Mode"), FBangoType::Int()).Block().Entries(/*bOptional*/ true), TableError));
	TestTrue(TEXT("Say"), Table.Add(FBangoCommandSignature::Make(TEXT("Say")).Param(TEXT("N"), FBangoType::Int()).Inside(TEXT("Talk"), true), TableError));
	const TCHAR* Source =
		TEXT("Talk(1)    //@1(10, 0)\n")
		TEXT("{\n")
		TEXT("\tentry if (true):\n")
		TEXT("\t{\n")
		TEXT("\t\tSay(1);    //@2(20, 0)\n")
		TEXT("\t}\n")
		TEXT("\t/*\n")
		TEXT("\tentry:\n")
		TEXT("\t{\n")
		TEXT("\t}\n")
		TEXT("\t*/\n")
		TEXT("\tentry:\n")
		TEXT("\t{\n")
		TEXT("\t\tSay(3);    //@3(20, 4)\n")
		TEXT("\t}\n")
		TEXT("}\n")
		TEXT("Talk(0)    //@4(10, 8)\n")
		TEXT("{\n")
		TEXT("\tSay(4);    //@5(20, 8)\n")
		TEXT("}\n");
	FBangoGraphDocument Doc;
	FBangoCompileError Error;
	if (!TestTrue(TEXT("build"), Bango::BuildGraph(Source, TEXT("entries.bango"), Doc, Error)))
	{
		AddError(Error.ToString());
		return false;
	}
	const TSharedPtr<FBangoNodeLayoutContext> Context = MakeShared<FBangoNodeLayoutContext>(Bango::MakeNodeLayoutContext(Doc, &Table));
	TStrongObjectPtr<UEdGraph> Graph(BangoScriptEditor::CreateEdGraph(Doc.Main, Context));
	if (!TestEqual(TEXT("node count"), Graph->Nodes.Num(), 6))
	{
		return false;
	}
	UBangoEdGraphNode* Talk = Cast<UBangoEdGraphNode>(Graph->Nodes[1]);
	UBangoEdGraphNode* First = Cast<UBangoEdGraphNode>(Graph->Nodes[2]);
	UBangoEdGraphNode* Third = Cast<UBangoEdGraphNode>(Graph->Nodes[3]);
	UBangoEdGraphNode* Plain = Cast<UBangoEdGraphNode>(Graph->Nodes[4]);
	if (!TestTrue(TEXT("Bango nodes"), Talk && First && Third && Plain))
	{
		return false;
	}
	auto LinkedNode = [](UEdGraphPin* Pin) -> UEdGraphNode*
	{
		return Pin && Pin->LinkedTo.Num() == 1 ? Pin->LinkedTo[0]->GetOwningNode() : nullptr;
	};
	TestTrue(TEXT("a command with entries"), Talk->IsEntries() && Talk->HasCaseRows() && Talk->TakesEntries() && Talk->TakesOptionalEntries());
	TestTrue(TEXT("its conditions"), Talk->CaseValues == TArray<FString>({ TEXT("true"), TEXT(""), TEXT("") }));
	TestTrue(TEXT("which are disabled"), Talk->EntryDisabled == TArray<bool>({ false, true, false }));
	TestEqual(TEXT("pins: In, an output per entry, Then"), Talk->Pins.Num(), 5);
	TestTrue(TEXT("each entry's block on its output"), LinkedNode(Talk->GetBranchPin(0)) == First && Talk->GetBranchPin(1)->LinkedTo.Num() == 0 && LinkedNode(Talk->GetBranchPin(2)) == Third);
	TestEqual(TEXT("an entry's pin knows its entry"), Talk->GetCaseOfPin(Talk->GetBranchPin(2)), 2);
	TestEqual(TEXT("entry pins have no labels (the condition is in the box)"), Talk->GetPinDisplayName(Talk->GetBranchPin(0)).ToString(), FString());
	TestTrue(TEXT("a plain block"), !Plain->IsEntries() && Plain->TakesOptionalEntries() && Plain->Pins.Num() == 3);

	auto ReadsBack = [&](const TCHAR* What)
	{
		FBangoGraphDocument Back;
		FString BuildError;
		TArray<UEdGraph*> Graphs = { Graph.Get() };
		const bool bBuilt = BangoScriptEditor::BuildDocument(Graphs, Back, nullptr, BuildError);
		FString Written;
		FString WriteError;
		const bool bWritten = bBuilt && Bango::WriteGraphText(Back, Written, WriteError);
		FBangoScript Script;
		FBangoCompileError ParseError;
		TestTrue(*FString::Printf(TEXT("%s: reads back, and its text parses"), What), bWritten && Bango::ParseScript(Written, TEXT("back.bango"), Script, ParseError));
		return Back;
	};
	TestTrue(TEXT("the editor graph reads back as the same document"), ReadsBack(TEXT("as built")).Main == Doc.Main);

	// Adding, editing, moving, disabling and removing entries.
	Talk->AddSwitchCase();
	TestTrue(TEXT("Add Entry: a fourth, empty, last (Then is first)"), Talk->CaseValues.Num() == 4 && Talk->EntryDisabled.Num() == 4 && Talk->Pins.Num() == 6 && Talk->Pins[1] == Talk->GetNextPin());
	FString EditError;
	TestTrue(TEXT("a condition typed in"), Talk->SetCaseValues(3, TEXT("  1 > 0 "), EditError) && Talk->CaseValues[3] == TEXT("1 > 0"));
	TestFalse(TEXT("one that doesn't read"), Talk->SetCaseValues(3, TEXT("1 == \"a"), EditError));
	Talk->MoveEntry(0, 1);
	TestTrue(TEXT("Move Entry Down: condition, disabled and wire swap"), Talk->CaseValues[1] == TEXT("true") && Talk->EntryDisabled[0] && !Talk->EntryDisabled[1]
		&& LinkedNode(Talk->GetBranchPin(1)) == First && Talk->GetBranchPin(0)->LinkedTo.Num() == 0);
	Talk->MoveEntry(1, -1);
	TestTrue(TEXT("Move Entry Up: back"), Talk->CaseValues[0] == TEXT("true") && LinkedNode(Talk->GetBranchPin(0)) == First);
	Talk->SetEntryDisabled(1, false);
	TestFalse(TEXT("Enable Entry"), Talk->EntryDisabled[1]);
	Talk->RemoveSwitchCase(1);
	TestTrue(TEXT("Remove Entry: the later ones move up"), Talk->CaseValues == TArray<FString>({ TEXT("true"), TEXT(""), TEXT("1 > 0") }) && LinkedNode(Talk->GetBranchPin(1)) == Third && Talk->Pins.Num() == 5);
	{
		const FBangoGraphDocument Back = ReadsBack(TEXT("after editing"));
		const FBangoGraphNode* Node = Back.Main.Nodes.FindByPredicate([](const FBangoGraphNode& Each) { return Each.Kind == EBangoGraphNodeKind::BlockCall && Each.bEntries; });
		TestTrue(TEXT("the edits are in the document"), Node && Node->CaseValues == Talk->CaseValues && Node->Branches.Num() == 3 && Node->EntryDisabled == TArray<bool>({ false, false, false }));
	}

	// The decorator is told of the entries, and can set a condition.
	{
		const FBangoNodeDecoratorContext DecoratorContext = Talk->MakeDecoratorContext();
		TestTrue(TEXT("decorator: the entries"), DecoratorContext.bEntries && DecoratorContext.EntryConditions == Talk->CaseValues && DecoratorContext.EntryDisabled.Num() == 3 && !DecoratorContext.bHasEntryDebug);
		FString SetError;
		TestTrue(TEXT("decorator: sets a condition"), DecoratorContext.SetEntryCondition && DecoratorContext.SetEntryCondition(1, TEXT("false"), SetError) && Talk->CaseValues[1] == TEXT("false"));
		TestFalse(TEXT("decorator: not one it doesn't have"), DecoratorContext.SetEntryCondition(9, TEXT("false"), SetError));
	}

	// A default: added last, kept last, no condition, and taken out again.
	TestTrue(TEXT("Add Default: offered when every entry has a condition"), Talk->CanAddDefaultEntry());
	Talk->AddDefaultEntry();
	TestTrue(TEXT("Add Default: a fourth row, the default"), Talk->CaseValues.Num() == 4 && Talk->HasDefaultEntry() && Talk->IsDefaultEntry(3) && !Talk->IsDefaultEntry(2)
		&& Talk->Pins.Num() == 6 && Talk->Pins[1] == Talk->GetNextPin() && !Talk->CanAddDefaultEntry());
	TestEqual(TEXT("decorator: the default"), Talk->MakeDecoratorContext().DefaultEntry, 3);
	TestFalse(TEXT("the default takes no condition"), Talk->SetCaseValues(3, TEXT("true"), EditError));
	{
		const FBangoGraphDocument Back = ReadsBack(TEXT("with a default"));
		const FBangoGraphNode* Node = Back.Main.Nodes.FindByPredicate([](const FBangoGraphNode& Each) { return Each.Kind == EBangoGraphNodeKind::BlockCall && Each.bEntries; });
		TestTrue(TEXT("the default is in the document"), Node && Node->bEntryDefault && Node->CaseValues.Num() == 4);
	}
	Talk->AddSwitchCase();
	TestTrue(TEXT("Add Entry: above the default"), Talk->CaseValues.Num() == 5 && Talk->IsDefaultEntry(4) && Talk->CaseValues[3].IsEmpty() && Talk->CaseValues[2] == TEXT("1 > 0"));
	Talk->MoveEntry(3, 1);
	TestTrue(TEXT("Move Entry Down: not past the default"), Talk->IsDefaultEntry(4) && Talk->CaseValues[3].IsEmpty());
	Talk->RemoveSwitchCase(3);
	Talk->RemoveSwitchCase(3);
	TestTrue(TEXT("Remove Default"), Talk->CaseValues.Num() == 3 && !Talk->HasDefaultEntry() && Talk->Pins.Num() == 5);

	// A command with optional entries: its ordinary block becomes one entry, and back.
	UEdGraphNode* PlainBody = LinkedNode(Plain->GetBranchPin(0));
	Plain->UseEntries();
	TestTrue(TEXT("Use Entries: one entry: holding what was in the block"), Plain->IsEntries() && Plain->CaseValues == TArray<FString>({ TEXT("") }) && LinkedNode(Plain->GetBranchPin(0)) == PlainBody && PlainBody);
	TestTrue(TEXT("Use a Plain Block is offered"), Plain->CanUsePlainBlock());
	Plain->UsePlainBlock();
	TestTrue(TEXT("Use a Plain Block: back"), !Plain->IsEntries() && Plain->CaseValues.Num() == 0 && LinkedNode(Plain->GetBranchPin(0)) == PlainBody);
	ReadsBack(TEXT("after Use Entries and back"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBangoEdGraphEntryRowsTest, "Bango.ScriptEditor.EdGraphEntryRows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBangoEdGraphEntryRowsTest::RunTest(const FString& Parameters)
{
	// Entries drawn in their rows: a decorator asks, and the command's entries hold only certain commands.
	FBangoCommandTable Table;
	FString TableError;
	TestTrue(TEXT("RowAsk"), Table.Add(FBangoCommandSignature::Make(TEXT("RowAsk")).Block().Entries()
		.EntriesHold({ TEXT("RowOpt"), TEXT("RowLine") }, /*bMany*/ true).DefaultHoldsAnything(), TableError));
	TestTrue(TEXT("RowOpt"), Table.Add(FBangoCommandSignature::Make(TEXT("RowOpt")).Param(TEXT("N"), FBangoType::Int()).Inside(TEXT("RowAsk"), true).Block(), TableError));
	TestTrue(TEXT("RowLine"), Table.Add(FBangoCommandSignature::Make(TEXT("RowLine")).Param(TEXT("N"), FBangoType::Int()), TableError));
	TestTrue(TEXT("RowLog"), Table.Add(FBangoCommandSignature::Make(TEXT("RowLog")).Param(TEXT("N"), FBangoType::Int()), TableError));

	class FRowDecorator : public IBangoNodeDecorator
	{
	public:
		virtual bool DrawsEntryStatements(const FBangoNodeDecoratorContext&, int32) const override { return true; }
	};
	Bango::RegisterNodeDecorator(TEXT("RowAsk"), MakeShared<FRowDecorator>());
	ON_SCOPE_EXIT
	{
		Bango::UnregisterNodeDecorator(TEXT("RowAsk"));
	};

	const TCHAR* Source =
		TEXT("RowAsk()                //@1(10, 0)\n")
		TEXT("{\n")
		TEXT("\tentry if (true):\n")
		TEXT("\t{\n")
		TEXT("\t\t// first\n")
		TEXT("\t\tRowOpt(1)           //@2(20, 0)\n")
		TEXT("\t\t{\n")
		TEXT("\t\t\tRowLog(1);      //@3(30, 0)\n")
		TEXT("\t\t}\n")
		TEXT("\t\tRowLine(2);         //@4(20, 2)\n")
		TEXT("\t}\n")
		TEXT("\tentry if (false):\n")
		TEXT("\t{\n")
		TEXT("\t\tRowLog(5);          //@5(20, 4)\n")
		TEXT("\t}\n")
		TEXT("\tdefault:\n")
		TEXT("\t{\n")
		TEXT("\t\tRowLog(6);          //@6(20, 6)\n")
		TEXT("\t}\n")
		TEXT("}\n");
	FBangoGraphDocument Doc;
	FBangoCompileError Error;
	if (!TestTrue(TEXT("build"), Bango::BuildGraph(Source, TEXT("rows.bango"), Doc, Error)))
	{
		AddError(Error.ToString());
		return false;
	}
	FString OriginalText;
	FString WriteError;
	TestTrue(TEXT("written"), Bango::WriteGraphText(Doc, OriginalText, WriteError));
	const TSharedPtr<FBangoNodeLayoutContext> Context = MakeShared<FBangoNodeLayoutContext>(Bango::MakeNodeLayoutContext(Doc, &Table));
	TStrongObjectPtr<UEdGraph> Graph(BangoScriptEditor::CreateEdGraph(Doc.Main, Context));
	// The entry node, RowAsk and the three RowLogs: RowOpt and RowLine are drawn in the first entry's row.
	if (!TestEqual(TEXT("node count"), Graph->Nodes.Num(), 5))
	{
		return false;
	}
	UBangoEdGraphNode* Ask = nullptr;
	TMap<int64, UBangoEdGraphNode*> ById;
	for (UEdGraphNode* EdNode : Graph->Nodes)
	{
		if (UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(EdNode))
		{
			ById.Add(Node->NodeID, Node);
			Ask = Node->IsEntries() ? Node : Ask;
		}
	}
	if (!TestTrue(TEXT("RowAsk and the RowLogs"), Ask && ById.Contains(3) && ById.Contains(5) && ById.Contains(6)))
	{
		return false;
	}
	auto LinkedNode = [](UEdGraphPin* Pin) -> UEdGraphNode*
	{
		return Pin && Pin->LinkedTo.Num() == 1 ? Pin->LinkedTo[0]->GetOwningNode() : nullptr;
	};
	TestTrue(TEXT("only the first entry is drawn in its row (the second holds a RowLog; the default may hold anything)"),
		Ask->IsEntryInRow(0) && !Ask->IsEntryInRow(1) && !Ask->IsEntryInRow(2));
	TestTrue(TEXT("its statements, as written"), Ask->EntryRows[0].Statements.Num() == 2 && Ask->EntryRows[0].Statements[0].NodeID == 2
		&& Ask->EntryRows[0].Statements[0].Comment == TEXT("first") && Ask->EntryRows[0].Statements[0].HasBlock()
		&& Ask->EntryRows[0].Statements[1].Text == TEXT("RowLine(2)") && !Ask->EntryRows[0].Statements[1].HasBlock());
	TestTrue(TEXT("the option's block on its own pin; the entry's own pin unwired"), LinkedNode(Ask->GetStatementPin(0, 0)) == ById[3]
		&& !Ask->GetStatementPin(0, 1) && Ask->GetBranchPin(0)->LinkedTo.Num() == 0 && LinkedNode(Ask->GetBranchPin(1)) == ById[5]);
	TestEqual(TEXT("a statement pin isn't an entry's"), Ask->GetCaseOfPin(Ask->GetStatementPin(0, 0)), (int32)INDEX_NONE);
	const UBangoEdGraphSchema* Schema = GetDefault<UBangoEdGraphSchema>();
	TestEqual(TEXT("nothing is wired to an entry drawn in its row"), (int32)Schema->CanCreateConnection(Ask->GetBranchPin(0), ById[6]->GetInputPin()).Response, (int32)CONNECT_RESPONSE_DISALLOW);

	auto ReadsBack = [&](const TCHAR* What, FString& OutText)
	{
		FBangoGraphDocument Back;
		FString BuildError;
		TArray<UEdGraph*> Graphs = { Graph.Get() };
		TArray<TArray<UBangoEdGraphNode*>> BackNodes;
		const bool bBuilt = BangoScriptEditor::BuildDocument(Graphs, Back, &BackNodes, BuildError);
		const bool bWritten = bBuilt && Bango::WriteGraphText(Back, OutText, WriteError);
		FBangoScript Script;
		FBangoCompileError ParseError;
		const bool bParsed = bWritten && Bango::ParseScript(OutText, TEXT("back.bango"), Script, ParseError);
		TestTrue(*FString::Printf(TEXT("%s: reads back, and its text parses (%s%s)"), What, *BuildError, bWritten && !bParsed ? *ParseError.ToString() : TEXT("")), bParsed);
		TestTrue(*FString::Printf(TEXT("%s: every node of the document has its editor node"), What), BackNodes.Num() == 1 && BackNodes[0].Num() == Back.Main.Nodes.Num());
		return Back;
	};
	FString BackText;
	ReadsBack(TEXT("as built"), BackText);
	TestEqual(TEXT("the same text as before"), BackText, OriginalText);

	// What the decorator is told.
	{
		const FBangoNodeDecoratorContext Told = Ask->MakeDecoratorContext();
		TestTrue(TEXT("decorator: which entries are in rows"), Told.EntryDrawsStatements == TArray<bool>({ true, false, false }));
		TestTrue(TEXT("decorator: the statements"), Told.EntryStatements.Num() == 3 && Told.EntryStatements[0].Num() == 2 && Told.EntryStatements[1].Num() == 0
			&& Told.EntryStatements[0][0]->CommandName == TEXT("RowOpt") && Told.EntryStatements[0][0]->bBlock && Told.EntryStatements[0][0]->Comment == TEXT("first")
			&& Told.EntryStatements[0][1]->Layout && Told.EntryStatements[0][1]->Layout->Fields.Num() > 0);
		FString SetError;
		TestTrue(TEXT("decorator: a statement's field set"), Told.EntryStatements[0][1]->SetFieldValue && Told.EntryStatements[0][1]->SetFieldValue(0, TEXT("9"), SetError)
			&& Ask->EntryRows[0].Statements[1].Text == TEXT("RowLine(9)"));
	}

	// Editing from the row.
	FString EditError;
	TestTrue(TEXT("insert a line"), Ask->InsertEntryStatement(0, 2, TEXT("RowLine(7);"), EditError) && Ask->EntryRows[0].Statements.Num() == 3
		&& Ask->EntryRows[0].Statements[2].Text == TEXT("RowLine(7)") && Ask->EntryRows[0].Statements[2].NodeID == 0);
	TestTrue(TEXT("the inserted one is to be focused"), Ask->FocusStatementEntry == 0 && Ask->FocusStatementIndex == 2);
	TestFalse(TEXT("not a command it doesn't hold"), Ask->InsertEntryStatement(0, 0, TEXT("RowLog(1)"), EditError));
	TestFalse(TEXT("not into an entry drawn as nodes"), Ask->InsertEntryStatement(1, 0, TEXT("RowLine(1)"), EditError));
	const int32 PinsBefore = Ask->Pins.Num();
	TestTrue(TEXT("insert an option, with its own pin"), Ask->InsertEntryStatement(0, 0, TEXT("RowOpt(8) { }"), EditError) && Ask->Pins.Num() == PinsBefore + 1
		&& Ask->GetStatementPin(0, 0) && Ask->GetStatementPin(0, 0)->LinkedTo.Num() == 0 && LinkedNode(Ask->GetStatementPin(0, 1)) == ById[3]);
	TestTrue(TEXT("move a statement, its wire with it"), Ask->MoveEntryStatement(0, 1, 0, 3, EditError) && Ask->EntryRows[0].Statements[3].NodeID == 2
		&& LinkedNode(Ask->GetStatementPin(0, 3)) == ById[3]);
	TestFalse(TEXT("not to an entry drawn as nodes"), Ask->MoveEntryStatement(0, 0, 1, 0, EditError));
	TestTrue(TEXT("disable a statement"), Ask->SetEntryStatementDisabled(0, 1, true, EditError) && Ask->EntryRows[0].Statements[1].bDisabled);
	TestTrue(TEXT("remove the option with no wire"), Ask->RemoveEntryStatement(0, 0, EditError) && Ask->Pins.Num() == PinsBefore && Ask->EntryRows[0].Statements.Num() == 3);
	{
		ReadsBack(TEXT("after editing"), BackText);
		TestTrue(TEXT("the edits are in the text"), BackText.Contains(TEXT("/* RowLine(9); */")) && BackText.Contains(TEXT("RowLine(7);")) && !BackText.Contains(TEXT("RowOpt(8)")));
		TestTrue(TEXT("a new statement gets a NodeID"), Ask->EntryRows[0].Statements[1].NodeID > 6);
	}

	// A new entry is drawn in its row too; a removed one takes its statements' pins with it.
	Ask->AddSwitchCase();
	TestTrue(TEXT("Add Entry: above the default, drawn in its row"), Ask->CaseValues.Num() == 4 && Ask->IsDefaultEntry(3) && Ask->IsEntryInRow(2) && !Ask->IsEntryInRow(3));
	// An 'entry:' beside a default never lets it pass, so it's refused: give the new one a condition.
	TestTrue(TEXT("the new entry's condition"), Ask->SetCaseValues(2, TEXT("1 > 0"), EditError));
	TestTrue(TEXT("move a statement to another entry"), Ask->MoveEntryStatement(0, 0, 2, 0, EditError) && Ask->EntryRows[2].Statements.Num() == 1 && Ask->EntryRows[0].Statements.Num() == 2);
	Ask->RemoveSwitchCase(0);
	TestTrue(TEXT("Remove Entry: its option's pin goes, the node on it stays"), Ask->Pins.Num() == PinsBefore - 1 && ById[3]->GetInputPin()->LinkedTo.Num() == 0
		&& Ask->EntryRows.Num() == 3 && Ask->IsEntryInRow(1) && Ask->EntryRows[1].Statements.Num() == 1);
	ReadsBack(TEXT("after removing an entry"), BackText);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBangoNodeAreasTest, "Bango.ScriptEditor.NodeAreas",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBangoNodeAreasTest::RunTest(const FString& Parameters)
{
	// A decorator's fields area and rows area, and the pins it places in them, by name.
	FBangoCommandTable Table;
	FString TableError;
	TestTrue(TEXT("AreaAsk"), Table.Add(FBangoCommandSignature::Make(TEXT("AreaAsk")).Block().Entries()
		.EntriesHold({ TEXT("AreaOpt"), TEXT("AreaLine") }, /*bMany*/ true).DefaultHoldsAnything(), TableError));
	TestTrue(TEXT("AreaOpt"), Table.Add(FBangoCommandSignature::Make(TEXT("AreaOpt")).Param(TEXT("N"), FBangoType::Int()).Inside(TEXT("AreaAsk"), true).Block(), TableError));
	TestTrue(TEXT("AreaLine"), Table.Add(FBangoCommandSignature::Make(TEXT("AreaLine")).Param(TEXT("N"), FBangoType::Int()), TableError));
	TestTrue(TEXT("AreaLog"), Table.Add(FBangoCommandSignature::Make(TEXT("AreaLog")).Param(TEXT("N"), FBangoType::Int()), TableError));

	// What the decorator made and was given, to check after.
	struct FPlaced
	{
		TSharedPtr<SWidget> Fields;
		TSharedPtr<SWidget> Rows;
		TSharedPtr<SWidget> Missing;
		TSharedPtr<SWidget> Twice;
		TSharedPtr<SWidget> DefaultFields;
		TArray<FName> PinNames;
	};
	const TSharedRef<FPlaced> Placed = MakeShared<FPlaced>();
	class FAreaDecorator : public IBangoNodeDecorator
	{
	public:
		explicit FAreaDecorator(const TSharedRef<FPlaced>& InPlaced) : Out(InPlaced) {}
		virtual bool DrawsEntryStatements(const FBangoNodeDecoratorContext&, int32) const override { return true; }
		virtual TSharedPtr<SWidget> MakeFieldsArea(const FBangoNodeDecoratorContext& Context) override
		{
			// The usual fields (none: AreaAsk has no arguments), with Then under them.
			Out->DefaultFields = Context.MakeDefaultFieldsArea();
			const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Out->DefaultFields.ToSharedRef()]
				+ SVerticalBox::Slot().AutoHeight()[Context.MakePinWidget(Bango::NodePins::Then)];
			Out->Twice = Context.MakePinWidget(Bango::NodePins::Then);
			Out->Fields = Box;
			return Box;
		}
		virtual TSharedPtr<SWidget> MakeRowsArea(const FBangoNodeDecoratorContext& Context) override
		{
			// Entry 1's row (drawn as nodes) with its pin at its end, and the first entry's option's pin; the default's
			// pin isn't placed.
			const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f)[Context.MakeEntryConditionWidget(1)]
					+ SHorizontalBox::Slot().AutoWidth()[Context.MakePinWidget(Bango::NodePins::Entry(1))]
				]
				+ SVerticalBox::Slot().AutoHeight()[Context.MakePinWidget(Bango::NodePins::Statement(0, 0))];
			Out->Missing = Context.MakePinWidget(FName(TEXT("Entry9")));
			Out->PinNames = Context.PinNames;
			Out->Rows = Box;
			return Box;
		}
	private:
		TSharedRef<FPlaced> Out;
	};
	Bango::RegisterNodeDecorator(TEXT("AreaAsk"), MakeShared<FAreaDecorator>(Placed));
	ON_SCOPE_EXIT
	{
		Bango::UnregisterNodeDecorator(TEXT("AreaAsk"));
	};

	const TCHAR* Source =
		TEXT("AreaAsk()               //@1(10, 0)\n")
		TEXT("{\n")
		TEXT("\tentry if (true):\n")
		TEXT("\t{\n")
		TEXT("\t\tAreaOpt(1)          //@2(20, 0)\n")
		TEXT("\t\t{\n")
		TEXT("\t\t\tAreaLog(1);     //@3(30, 0)\n")
		TEXT("\t\t}\n")
		TEXT("\t\tAreaLine(2);        //@4(20, 2)\n")
		TEXT("\t}\n")
		TEXT("\tentry if (false):\n")
		TEXT("\t{\n")
		TEXT("\t\tAreaLog(5);         //@5(20, 4)\n")
		TEXT("\t}\n")
		TEXT("\tdefault:\n")
		TEXT("\t{\n")
		TEXT("\t\tAreaLog(6);         //@6(20, 6)\n")
		TEXT("\t}\n")
		TEXT("}\n");
	FBangoGraphDocument Doc;
	FBangoCompileError Error;
	if (!TestTrue(TEXT("build"), Bango::BuildGraph(Source, TEXT("areas.bango"), Doc, Error)))
	{
		AddError(Error.ToString());
		return false;
	}
	const TSharedPtr<FBangoNodeLayoutContext> Context = MakeShared<FBangoNodeLayoutContext>(Bango::MakeNodeLayoutContext(Doc, &Table));
	TStrongObjectPtr<UEdGraph> Graph(BangoScriptEditor::CreateEdGraph(Doc.Main, Context));
	UBangoEdGraphNode* Ask = nullptr;
	for (UEdGraphNode* EdNode : Graph->Nodes)
	{
		UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(EdNode);
		Ask = Node && Node->IsEntries() ? Node : Ask;
	}
	if (!TestTrue(TEXT("AreaAsk's node"), Ask != nullptr))
	{
		return false;
	}
	using namespace Bango::NodePins;
	TestTrue(TEXT("the pins' names"), Ask->MakeDecoratorContext().PinNames == TArray<FName>({ In, Then, Statement(0, 0), Entry(0), Entry(1), Default }));
	TestTrue(TEXT("a name finds its pin"), Ask->FindDecoratorPin(Then) == Ask->GetNextPin() && Ask->FindDecoratorPin(Entry(1)) == Ask->GetBranchPin(1)
		&& Ask->FindDecoratorPin(Statement(0, 0)) == Ask->GetStatementPin(0, 0) && !Ask->FindDecoratorPin(Statement(0, 1)) && !Ask->FindDecoratorPin(Body));

	// The node's widget, as the graph makes it.
	const TSharedPtr<SGraphNode> Widget = FBangoGraphNodeFactory().CreateNode(Ask);
	if (!TestTrue(TEXT("the widget, with both areas"), Widget.IsValid() && Placed->Fields.IsValid() && Placed->Rows.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("the decorator was told the names"), Placed->PinNames.Num() == 6);
	TestTrue(TEXT("a decorated node's fields, none shown, take no room (the null widget)"), Placed->DefaultFields == TSharedPtr<SWidget>(SNullWidget::NullWidget));
	auto IsUnder = [](TSharedPtr<SWidget> Child, const TSharedPtr<SWidget>& Ancestor)
	{
		for (; Child.IsValid(); Child = Child->GetParentWidget())
		{
			if (Child == Ancestor)
			{
				return true;
			}
		}
		return false;
	};
	auto PinWidget = [&](FName Name) -> TSharedPtr<SWidget> { return Widget->FindWidgetForPin(Ask->FindDecoratorPin(Name)); };
	TestTrue(TEXT("Then in the fields area"), IsUnder(PinWidget(Then), Placed->Fields));
	TestTrue(TEXT("an entry's pin in the rows area"), IsUnder(PinWidget(Entry(1)), Placed->Rows));
	TestTrue(TEXT("an option's pin in the rows area"), IsUnder(PinWidget(Statement(0, 0)), Placed->Rows));
	TestTrue(TEXT("the default's, not placed, in the node (its output column)"), IsUnder(PinWidget(Default), Widget)
		&& !IsUnder(PinWidget(Default), Placed->Fields) && !IsUnder(PinWidget(Default), Placed->Rows));
	TestTrue(TEXT("an entry drawn in its row: its own pin, not placed, is hidden"), PinWidget(Entry(0)).IsValid() && PinWidget(Entry(0))->GetVisibility() == EVisibility::Collapsed);
	TestTrue(TEXT("no such pin, and one placed already: the null widget"), Placed->Missing == TSharedPtr<SWidget>(SNullWidget::NullWidget)
		&& Placed->Twice == TSharedPtr<SWidget>(SNullWidget::NullWidget));
	for (UEdGraphPin* Pin : Ask->Pins)
	{
		TestTrue(*FString::Printf(TEXT("pin %s has its widget"), *Pin->PinName.ToString()), Widget->FindWidgetForPin(Pin).IsValid());
	}

	// Adding entries from the rows.
	const FBangoNodeDecoratorContext Told = Ask->MakeDecoratorContext();
	TestFalse(TEXT("no second default"), Told.bCanAddDefaultEntry);
	if (TestTrue(TEXT("AddEntry is there"), (bool)Told.AddEntry))
	{
		Told.AddEntry();
		TestTrue(TEXT("AddEntry: above the default, drawn in its row"), Ask->CaseValues.Num() == 4 && Ask->IsDefaultEntry(3) && Ask->IsEntryInRow(2));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBangoSetNodeTextTest, "Bango.ScriptEditor.SetNodeText",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBangoSetNodeTextTest::RunTest(const FString& Parameters)
{
	// A node's, or a statement's, whole text replaced in one change: a Say made a SayM.
	FBangoCommandTable Table;
	FString TableError;
	TestTrue(TEXT("TxtSay"), Table.Add(FBangoCommandSignature::Make(TEXT("TxtSay")).Param(TEXT("N"), FBangoType::Int()), TableError));
	TestTrue(TEXT("TxtSayM"), Table.Add(FBangoCommandSignature::Make(TEXT("TxtSayM")).Param(TEXT("N"), FBangoType::Int()).Param(TEXT("M"), FBangoType::Int()), TableError));
	TestTrue(TEXT("TxtBlk"), Table.Add(FBangoCommandSignature::Make(TEXT("TxtBlk")).Block(), TableError));
	TestTrue(TEXT("TxtAsk"), Table.Add(FBangoCommandSignature::Make(TEXT("TxtAsk")).Block().Entries()
		.EntriesHold({ TEXT("TxtOpt"), TEXT("TxtOptB"), TEXT("TxtLine"), TEXT("TxtLineM") }, /*bMany*/ true), TableError));
	TestTrue(TEXT("TxtOpt"), Table.Add(FBangoCommandSignature::Make(TEXT("TxtOpt")).Param(TEXT("N"), FBangoType::Int()).Block(), TableError));
	TestTrue(TEXT("TxtOptB"), Table.Add(FBangoCommandSignature::Make(TEXT("TxtOptB")).Param(TEXT("N"), FBangoType::Int()).Block(), TableError));
	TestTrue(TEXT("TxtLine"), Table.Add(FBangoCommandSignature::Make(TEXT("TxtLine")).Param(TEXT("N"), FBangoType::Int()), TableError));
	TestTrue(TEXT("TxtLineM"), Table.Add(FBangoCommandSignature::Make(TEXT("TxtLineM")).Param(TEXT("N"), FBangoType::Int()).Param(TEXT("M"), FBangoType::Int()), TableError));

	class FTextRowDecorator : public IBangoNodeDecorator
	{
	public:
		virtual bool DrawsEntryStatements(const FBangoNodeDecoratorContext&, int32) const override { return true; }
	};
	Bango::RegisterNodeDecorator(TEXT("TxtAsk"), MakeShared<FTextRowDecorator>());
	ON_SCOPE_EXIT
	{
		Bango::UnregisterNodeDecorator(TEXT("TxtAsk"));
	};

	// (A blank first line: a comment on line 1 would be the script's description, not the node's comment.)
	const TCHAR* Source =
		TEXT("\n")
		TEXT("// a line\n")
		TEXT("TxtSay(1);              //@1(10, 0)\n")
		TEXT("TxtBlk()                //@2(10, 2)\n")
		TEXT("{\n")
		TEXT("\tTxtSay(2);           //@3(20, 2)\n")
		TEXT("}\n")
		TEXT("TxtAsk()                //@4(10, 6)\n")
		TEXT("{\n")
		TEXT("\tentry if (true):\n")
		TEXT("\t{\n")
		TEXT("\t\t// an option\n")
		TEXT("\t\tTxtOpt(1)         //@5(20, 6)\n")
		TEXT("\t\t{\n")
		TEXT("\t\t\tTxtSay(3);    //@6(30, 6)\n")
		TEXT("\t\t}\n")
		TEXT("\t\tTxtLine(4);       //@7(20, 8)\n")
		TEXT("\t}\n")
		TEXT("}\n");
	FBangoGraphDocument Doc;
	FBangoCompileError Error;
	if (!TestTrue(TEXT("build"), Bango::BuildGraph(Source, TEXT("settext.bango"), Doc, Error)))
	{
		AddError(Error.ToString());
		return false;
	}
	const TSharedPtr<FBangoNodeLayoutContext> Context = MakeShared<FBangoNodeLayoutContext>(Bango::MakeNodeLayoutContext(Doc, &Table));
	TStrongObjectPtr<UEdGraph> Graph(BangoScriptEditor::CreateEdGraph(Doc.Main, Context));
	TMap<int64, UBangoEdGraphNode*> ById;
	for (UEdGraphNode* EdNode : Graph->Nodes)
	{
		if (UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(EdNode))
		{
			ById.Add(Node->NodeID, Node);
		}
	}
	if (!TestTrue(TEXT("the nodes"), ById.Contains(1) && ById.Contains(2) && ById.Contains(4) && ById.Contains(6) && ById[4]->IsEntryInRow(0)))
	{
		return false;
	}
	UBangoEdGraphNode* Line = ById[1];
	UBangoEdGraphNode* Blk = ById[2];
	UBangoEdGraphNode* Ask = ById[4];
	auto LinkedNode = [](UEdGraphPin* Pin) -> UEdGraphNode*
	{
		return Pin && Pin->LinkedTo.Num() == 1 ? Pin->LinkedTo[0]->GetOwningNode() : nullptr;
	};

	// A node.
	FString EditError;
	TestTrue(TEXT("the decorator can replace a command node's text"), (bool)Line->MakeDecoratorContext().SetNodeText);
	TestTrue(TEXT("a Say made a SayM"), Line->SetNodeText(TEXT("TxtSayM(1, 5);"), EditError) && Line->Text == TEXT("TxtSayM(1, 5)"));
	TestTrue(TEXT("it keeps its ID, comment and wires"), Line->NodeID == 1 && Line->NodeComment == TEXT("a line")
		&& Line->GetInputPin()->LinkedTo.Num() == 1 && LinkedNode(Line->GetNextPin()) == Blk);
	TestTrue(TEXT("the same text again: nothing to do"), Line->SetNodeText(TEXT("TxtSayM(1, 5)"), EditError));
	TestFalse(TEXT("not an assignment"), Line->SetNodeText(TEXT("_x = 1"), EditError));
	TestFalse(TEXT("not a declaration"), Line->SetNodeText(TEXT("int _x = 1"), EditError));
	TestFalse(TEXT("not two lines"), Line->SetNodeText(TEXT("TxtSay(1)\nTxtSay(2)"), EditError));
	TestFalse(TEXT("not a block command, for a node without a block"), Line->SetNodeText(TEXT("TxtBlk()"), EditError));
	TestFalse(TEXT("not a command without a block, for a block's node (its Body would be lost)"), Blk->SetNodeText(TEXT("TxtSay(9)"), EditError));
	TestFalse(TEXT("not with a block written in"), Blk->SetNodeText(TEXT("TxtBlk() { }"), EditError));
	TestTrue(TEXT("a block's node keeps its Body wire"), LinkedNode(Blk->GetBranchPin(0)) == ById[3]);
	TestFalse(TEXT("not another command for a node whose entries are drawn in their rows"), Ask->SetNodeText(TEXT("TxtBlk()"), EditError));
	TestTrue(TEXT("its own command, again, is fine"), Ask->SetNodeText(TEXT("TxtAsk()"), EditError));

	// A statement in a row.
	const FBangoNodeDecoratorContext Told = Ask->MakeDecoratorContext();
	TestTrue(TEXT("the decorator can replace a statement's text"), Told.EntryStatements.Num() == 1 && Told.EntryStatements[0].Num() == 2
		&& Told.EntryStatements[0][1]->SetNodeText);
	TestTrue(TEXT("a line made a mature line"), Ask->SetEntryStatementText(0, 1, TEXT("TxtLineM(4, 5);"), EditError)
		&& Ask->EntryRows[0].Statements[1].Text == TEXT("TxtLineM(4, 5)") && Ask->EntryRows[0].Statements[1].NodeID == 7);
	TestTrue(TEXT("an option made another, written without its block"), Ask->SetEntryStatementText(0, 0, TEXT("TxtOptB(2)"), EditError)
		&& Ask->EntryRows[0].Statements[0].Text == TEXT("TxtOptB(2)") && Ask->EntryRows[0].Statements[0].Comment == TEXT("an option"));
	TestTrue(TEXT("its pin keeps its wire"), LinkedNode(Ask->GetStatementPin(0, 0)) == ById[6]);
	TestFalse(TEXT("not a command without a block, for an option (its pin would go)"), Ask->SetEntryStatementText(0, 0, TEXT("TxtLine(1)"), EditError));
	TestFalse(TEXT("not a command with a block, for a line"), Ask->SetEntryStatementText(0, 1, TEXT("TxtOpt(1) { }"), EditError));
	TestFalse(TEXT("not a command the entry doesn't hold"), Ask->SetEntryStatementText(0, 1, TEXT("TxtSay(1)"), EditError));
	TestTrue(TEXT("through the decorator's context"), Told.EntryStatements[0][1]->SetNodeText(TEXT("TxtLine(6)"), EditError)
		&& Ask->EntryRows[0].Statements[1].Text == TEXT("TxtLine(6)"));

	// Read back as text.
	FBangoGraphDocument Back;
	FString BuildError;
	TArray<UEdGraph*> Graphs = { Graph.Get() };
	FString BackText;
	FString WriteError;
	const bool bWritten = BangoScriptEditor::BuildDocument(Graphs, Back, nullptr, BuildError) && Bango::WriteGraphText(Back, BackText, WriteError);
	TestTrue(*FString::Printf(TEXT("reads back (%s%s)"), *BuildError, *WriteError), bWritten);
	TestTrue(TEXT("with the new text, comments and all"), BackText.Contains(TEXT("// a line")) && BackText.Contains(TEXT("TxtSayM(1, 5);")) && BackText.Contains(TEXT("// an option"))
		&& BackText.Contains(TEXT("TxtOptB(2)")) && BackText.Contains(TEXT("TxtLine(6);")) && BackText.Contains(TEXT("TxtSay(3);")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBangoMoveToNodeTest, "Bango.ScriptEditor.MoveToNode",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBangoMoveToNodeTest::RunTest(const FString& Parameters)
{
	// A statement, or a whole entry, moved to another node of the same command.
	FBangoCommandTable Table;
	FString TableError;
	TestTrue(TEXT("MvAsk"), Table.Add(FBangoCommandSignature::Make(TEXT("MvAsk")).Block().Entries()
		.EntriesHold({ TEXT("MvOpt"), TEXT("MvLine") }, /*bMany*/ true).DefaultHoldsAnything(), TableError));
	TestTrue(TEXT("MvOther"), Table.Add(FBangoCommandSignature::Make(TEXT("MvOther")).Block().Entries()
		.EntriesHold({ TEXT("MvLine") }, /*bMany*/ true), TableError));
	TestTrue(TEXT("MvOpt"), Table.Add(FBangoCommandSignature::Make(TEXT("MvOpt")).Param(TEXT("N"), FBangoType::Int()).Block(), TableError));
	TestTrue(TEXT("MvLine"), Table.Add(FBangoCommandSignature::Make(TEXT("MvLine")).Param(TEXT("N"), FBangoType::Int()), TableError));
	TestTrue(TEXT("MvLog"), Table.Add(FBangoCommandSignature::Make(TEXT("MvLog")).Param(TEXT("N"), FBangoType::Int()), TableError));

	class FMoveRowDecorator : public IBangoNodeDecorator
	{
	public:
		virtual bool DrawsEntryStatements(const FBangoNodeDecoratorContext&, int32) const override { return true; }
	};
	Bango::RegisterNodeDecorator(TEXT("MvAsk"), MakeShared<FMoveRowDecorator>());
	Bango::RegisterNodeDecorator(TEXT("MvOther"), MakeShared<FMoveRowDecorator>());
	ON_SCOPE_EXIT
	{
		Bango::UnregisterNodeDecorator(TEXT("MvAsk"));
		Bango::UnregisterNodeDecorator(TEXT("MvOther"));
	};

	const TCHAR* Source =
		TEXT("MvAsk()                 //@1(10, 0)\n")
		TEXT("{\n")
		TEXT("\tentry if (true):\n")
		TEXT("\t{\n")
		TEXT("\t\t// opt\n")
		TEXT("\t\tMvOpt(1)            //@2(20, 0)\n")
		TEXT("\t\t{\n")
		TEXT("\t\t\tMvLog(1);       //@3(30, 0)\n")
		TEXT("\t\t}\n")
		TEXT("\t\tMvLine(2);          //@4(20, 2)\n")
		TEXT("\t}\n")
		TEXT("\tentry if (false):\n")
		TEXT("\t{\n")
		TEXT("\t\tMvLine(3);          //@5(20, 4)\n")
		TEXT("\t}\n")
		TEXT("\tdefault:\n")
		TEXT("\t{\n")
		TEXT("\t\tMvLog(9);           //@6(20, 6)\n")
		TEXT("\t}\n")
		TEXT("}\n")
		TEXT("MvAsk()                 //@7(10, 10)\n")
		TEXT("{\n")
		TEXT("\tentry if (1 > 0):\n")
		TEXT("\t{\n")
		TEXT("\t\tMvLine(4);          //@8(20, 10)\n")
		TEXT("\t}\n")
		TEXT("}\n")
		TEXT("MvOther()               //@9(10, 14)\n")
		TEXT("{\n")
		TEXT("\tentry if (true):\n")
		TEXT("\t{\n")
		TEXT("\t\tMvLine(5);          //@10(20, 14)\n")
		TEXT("\t}\n")
		TEXT("}\n");
	FBangoGraphDocument Doc;
	FBangoCompileError Error;
	if (!TestTrue(TEXT("build"), Bango::BuildGraph(Source, TEXT("move.bango"), Doc, Error)))
	{
		AddError(Error.ToString());
		return false;
	}
	const TSharedPtr<FBangoNodeLayoutContext> Context = MakeShared<FBangoNodeLayoutContext>(Bango::MakeNodeLayoutContext(Doc, &Table));
	TStrongObjectPtr<UEdGraph> Graph(BangoScriptEditor::CreateEdGraph(Doc.Main, Context));
	TMap<int64, UBangoEdGraphNode*> ById;
	for (UEdGraphNode* EdNode : Graph->Nodes)
	{
		if (UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(EdNode))
		{
			ById.Add(Node->NodeID, Node);
		}
	}
	if (!TestTrue(TEXT("the nodes"), ById.Contains(1) && ById.Contains(3) && ById.Contains(6) && ById.Contains(7) && ById.Contains(9)))
	{
		return false;
	}
	UBangoEdGraphNode* A = ById[1];
	UBangoEdGraphNode* B = ById[7];
	UBangoEdGraphNode* Other = ById[9];
	if (!TestTrue(TEXT("entries drawn in their rows"), A->IsEntryInRow(0) && A->IsEntryInRow(1) && !A->IsEntryInRow(2) && B->IsEntryInRow(0) && Other->IsEntryInRow(0)))
	{
		return false;
	}
	auto LinkedNode = [](UEdGraphPin* Pin) -> UEdGraphNode*
	{
		return Pin && Pin->LinkedTo.Num() == 1 ? Pin->LinkedTo[0]->GetOwningNode() : nullptr;
	};
	const FBangoNodeDecoratorContext Told = A->MakeDecoratorContext();
	TestTrue(TEXT("the decorator is told its node, and can move to another"), Told.GraphNode == A && Told.MoveEntryStatementToNode && Told.MoveEntryToNode
		&& Told.EntryStatements.Num() == 3 && Told.EntryStatements[0].Num() == 2 && Told.EntryStatements[0][0]->GraphNode == A);

	// A statement: an option, with what's wired after it.
	FString MoveError;
	TestTrue(TEXT("an option moved to another node"), Told.MoveEntryStatementToNode(0, 0, B, 0, 0, MoveError));
	TestTrue(TEXT("it's there, first, with its ID and comment"), B->EntryRows[0].Statements.Num() == 2 && B->EntryRows[0].Statements[0].NodeID == 2
		&& B->EntryRows[0].Statements[0].Comment == TEXT("opt") && B->EntryRows[0].Statements[1].NodeID == 8);
	TestTrue(TEXT("and gone from its own"), A->EntryRows[0].Statements.Num() == 1 && A->EntryRows[0].Statements[0].NodeID == 4 && !A->GetStatementPin(0, 0));
	TestTrue(TEXT("its pin keeps its wire"), LinkedNode(B->GetStatementPin(0, 0)) == ById[3]);
	TestFalse(TEXT("not into a node whose entries don't hold it"), B->MoveEntryStatementToNode(0, 0, Other, 0, 0, MoveError));
	TestFalse(TEXT("not into an entry drawn as nodes"), B->MoveEntryStatementToNode(0, 1, A, 2, 0, MoveError));
	TestFalse(TEXT("not a statement it hasn't got"), B->MoveEntryStatementToNode(0, 5, A, 0, 0, MoveError));
	TestTrue(TEXT("within its node, as MoveEntryStatement"), B->MoveEntryStatementToNode(0, 1, B, 0, 0, MoveError) && B->EntryRows[0].Statements[0].NodeID == 8);

	// A whole entry.
	TestTrue(TEXT("an entry moved to another node"), B->MoveEntryToNode(0, A, 1, MoveError));
	TestTrue(TEXT("it's there, above the default"), A->CaseValues == TArray<FString>({ TEXT("true"), TEXT("1 > 0"), TEXT("false"), FString() })
		&& A->IsDefaultEntry(3) && A->IsEntryInRow(1) && A->EntryRows[1].Statements.Num() == 2 && B->CaseValues.Num() == 0);
	TestTrue(TEXT("its option's pin keeps its wire"), LinkedNode(A->GetStatementPin(1, 1)) == ById[3]);
	TestTrue(TEXT("the default keeps its wire"), LinkedNode(A->GetBranchPin(3)) == ById[6]);
	TestFalse(TEXT("not to a node of another command"), A->MoveEntryToNode(0, Other, 0, MoveError));
	TestTrue(TEXT("the default, to a node without one"), A->MoveEntryToNode(3, B, 0, MoveError) && B->CaseValues.Num() == 1 && B->IsDefaultEntry(0)
		&& !A->HasDefaultEntry() && A->CaseValues.Num() == 3 && LinkedNode(B->GetBranchPin(0)) == ById[6]);
	TestTrue(TEXT("within its node, to any place in one change"), A->MoveEntryToNode(0, A, 2, MoveError)
		&& A->CaseValues == TArray<FString>({ TEXT("1 > 0"), TEXT("false"), TEXT("true") }) && A->EntryRows[2].Statements.Num() == 1 && A->EntryRows[2].Statements[0].NodeID == 4);
	TestTrue(TEXT("an entry: with no condition"), A->SetCaseValues(2, FString(), MoveError));
	TestFalse(TEXT("not an 'entry:' to a node with a default (it would never run)"), A->MoveEntryToNode(2, B, 0, MoveError));
	TestFalse(TEXT("not a default to a node with an 'entry:'"), B->MoveEntryToNode(0, A, 0, MoveError));

	// Read back as text.
	FBangoGraphDocument Back;
	FString BuildError;
	FString WriteError;
	FString BackText;
	TArray<UEdGraph*> Graphs = { Graph.Get() };
	const bool bWritten = BangoScriptEditor::BuildDocument(Graphs, Back, nullptr, BuildError) && Bango::WriteGraphText(Back, BackText, WriteError);
	FBangoScript Script;
	FBangoCompileError ParseError;
	TestTrue(*FString::Printf(TEXT("reads back, and parses (%s%s)"), *BuildError, *WriteError), bWritten && Bango::ParseScript(BackText, TEXT("back.bango"), Script, ParseError));
	TestTrue(TEXT("with the option's comment and its block"), BackText.Contains(TEXT("// opt")) && BackText.Contains(TEXT("MvLog(1);")) && BackText.Contains(TEXT("MvLog(9);")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBangoEntryMenuTest, "Bango.ScriptEditor.EntryMenu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBangoEntryMenuTest::RunTest(const FString& Parameters)
{
	// The node menu's items for the entry or statement right-clicked: a new entry there, splitting an entry.
	FBangoCommandTable Table;
	FString TableError;
	TestTrue(TEXT("EmAsk"), Table.Add(FBangoCommandSignature::Make(TEXT("EmAsk")).Block().Entries()
		.EntriesHold({ TEXT("EmOpt"), TEXT("EmLine") }, /*bMany*/ true).DefaultHoldsAnything(), TableError));
	TestTrue(TEXT("EmOpt"), Table.Add(FBangoCommandSignature::Make(TEXT("EmOpt")).Param(TEXT("N"), FBangoType::Int()).Block(), TableError));
	TestTrue(TEXT("EmLine"), Table.Add(FBangoCommandSignature::Make(TEXT("EmLine")).Param(TEXT("N"), FBangoType::Int()), TableError));
	TestTrue(TEXT("EmLog"), Table.Add(FBangoCommandSignature::Make(TEXT("EmLog")).Param(TEXT("N"), FBangoType::Int()), TableError));

	class FMenuRowDecorator : public IBangoNodeDecorator
	{
	public:
		virtual bool DrawsEntryStatements(const FBangoNodeDecoratorContext&, int32) const override { return true; }
	};
	Bango::RegisterNodeDecorator(TEXT("EmAsk"), MakeShared<FMenuRowDecorator>());
	ON_SCOPE_EXIT
	{
		Bango::UnregisterNodeDecorator(TEXT("EmAsk"));
	};

	const TCHAR* Source =
		TEXT("EmAsk()                 //@1(10, 0)\n")
		TEXT("{\n")
		TEXT("\tentry if (true):\n")
		TEXT("\t{\n")
		TEXT("\t\tEmLine(1);          //@2(20, 0)\n")
		TEXT("\t\tEmOpt(2)            //@3(20, 2)\n")
		TEXT("\t\t{\n")
		TEXT("\t\t\tEmLog(2);       //@4(30, 2)\n")
		TEXT("\t\t}\n")
		TEXT("\t\tEmLine(3);          //@5(20, 4)\n")
		TEXT("\t}\n")
		TEXT("\tdefault:\n")
		TEXT("\t{\n")
		TEXT("\t\tEmLog(9);           //@6(20, 6)\n")
		TEXT("\t}\n")
		TEXT("}\n");
	FBangoGraphDocument Doc;
	FBangoCompileError Error;
	if (!TestTrue(TEXT("build"), Bango::BuildGraph(Source, TEXT("menu.bango"), Doc, Error)))
	{
		AddError(Error.ToString());
		return false;
	}
	const TSharedPtr<FBangoNodeLayoutContext> Context = MakeShared<FBangoNodeLayoutContext>(Bango::MakeNodeLayoutContext(Doc, &Table));
	TStrongObjectPtr<UEdGraph> Graph(BangoScriptEditor::CreateEdGraph(Doc.Main, Context));
	TMap<int64, UBangoEdGraphNode*> ById;
	for (UEdGraphNode* EdNode : Graph->Nodes)
	{
		if (UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(EdNode))
		{
			ById.Add(Node->NodeID, Node);
		}
	}
	if (!TestTrue(TEXT("the nodes"), ById.Contains(1) && ById.Contains(4) && ById.Contains(6) && ById[1]->IsEntryInRow(0) && ById[1]->HasDefaultEntry()))
	{
		return false;
	}
	UBangoEdGraphNode* Ask = ById[1];
	auto LinkedNode = [](UEdGraphPin* Pin) -> UEdGraphNode*
	{
		return Pin && Pin->LinkedTo.Num() == 1 ? Pin->LinkedTo[0]->GetOwningNode() : nullptr;
	};

	// The target, and the Entries section.
	const FBangoNodeDecoratorContext Told = Ask->MakeDecoratorContext();
	if (TestTrue(TEXT("a decorator can say what the menu is for"), (bool)Told.SetMenuTarget))
	{
		Told.SetMenuTarget(0, 1);
		TestTrue(TEXT("the target is kept"), Ask->MenuTargetEntry == 0 && Ask->MenuTargetStatement == 1);
	}
	const TSharedPtr<IBangoNodeDecorator> Decorator = Ask->GetNodeDecorator();
	TestTrue(TEXT("the Entries section is shown, unless a decorator says not"), Decorator.IsValid() && Decorator->ShowsEntriesMenu(Told));

	// Splitting an entry at a statement (Above: from that one on).
	FString MenuError;
	TestTrue(TEXT("split at the option"), Ask->SplitEntry(0, 1, MenuError));
	TestTrue(TEXT("a new entry just below, with the option and the line after it"), Ask->CaseValues == TArray<FString>({ TEXT("true"), FString(), FString() })
		&& Ask->EntryRows[0].Statements.Num() == 1 && Ask->EntryRows[0].Statements[0].NodeID == 2
		&& Ask->IsEntryInRow(1) && Ask->EntryRows[1].Statements.Num() == 2 && Ask->EntryRows[1].Statements[0].NodeID == 3 && Ask->EntryRows[1].Statements[1].NodeID == 5);
	TestTrue(TEXT("the option's pin keeps its wire"), LinkedNode(Ask->GetStatementPin(1, 0)) == ById[4]);
	TestTrue(TEXT("the default stays last, wired"), Ask->IsDefaultEntry(2) && LinkedNode(Ask->GetBranchPin(2)) == ById[6]);
	TestFalse(TEXT("nothing below the default"), Ask->SplitEntry(2, 0, MenuError));
	// Below the last statement: a new, empty entry.
	TestTrue(TEXT("split after the last statement"), Ask->SplitEntry(1, 2, MenuError) && Ask->CaseValues.Num() == 4
		&& Ask->EntryRows[1].Statements.Num() == 2 && Ask->IsEntryInRow(2) && Ask->EntryRows[2].Statements.Num() == 0 && Ask->IsDefaultEntry(3));

	// A new entry above one, or below the last (above the default).
	TestTrue(TEXT("insert above the first"), Ask->InsertEntryAt(0, MenuError) && Ask->CaseValues.Num() == 5 && Ask->CaseValues[0].IsEmpty()
		&& Ask->CaseValues[1] == TEXT("true") && Ask->IsEntryInRow(0) && Ask->IsDefaultEntry(4));
	TestTrue(TEXT("insert past the end: above the default"), Ask->InsertEntryAt(99, MenuError) && Ask->CaseValues.Num() == 6 && Ask->IsDefaultEntry(5)
		&& Ask->CaseValues[4].IsEmpty() && LinkedNode(Ask->GetBranchPin(5)) == ById[6]);

	// Delete Entry, moving its lines up: to the end of the entry above, wires and all.
	TestFalse(TEXT("the first entry has none above"), Ask->CanMergeEntryUp(0));
	TestFalse(TEXT("nor the default, whose block isn't drawn in a row"), Ask->CanMergeEntryUp(5));
	TestTrue(TEXT("merge the option's entry up"), Ask->MergeEntryUp(2, MenuError));
	TestTrue(TEXT("its lines follow the line above"), Ask->CaseValues.Num() == 5 && Ask->CaseValues[1] == TEXT("true")
		&& Ask->EntryRows[1].Statements.Num() == 3 && Ask->EntryRows[1].Statements[0].NodeID == 2
		&& Ask->EntryRows[1].Statements[1].NodeID == 3 && Ask->EntryRows[1].Statements[2].NodeID == 5);
	TestTrue(TEXT("the option's pin keeps its wire"), LinkedNode(Ask->GetStatementPin(1, 1)) == ById[4]);
	TestTrue(TEXT("the default is still last, wired"), Ask->IsDefaultEntry(4) && LinkedNode(Ask->GetBranchPin(4)) == ById[6]);

	// Read back (with conditions on the new entries: an 'entry:' beside a default is refused).
	for (int32 Entry = 0; Entry + 1 < Ask->CaseValues.Num(); ++Entry)
	{
		if (Ask->CaseValues[Entry].IsEmpty())
		{
			Ask->SetCaseValues(Entry, TEXT("false"), MenuError);
		}
	}
	FBangoGraphDocument Back;
	FString BuildError;
	FString WriteError;
	FString BackText;
	TArray<UEdGraph*> Graphs = { Graph.Get() };
	const bool bWritten = BangoScriptEditor::BuildDocument(Graphs, Back, nullptr, BuildError) && Bango::WriteGraphText(Back, BackText, WriteError);
	FBangoScript Script;
	FBangoCompileError ParseError;
	TestTrue(*FString::Printf(TEXT("reads back, and parses (%s%s)"), *BuildError, *WriteError), bWritten && Bango::ParseScript(BackText, TEXT("back.bango"), Script, ParseError));
	TestTrue(TEXT("with the option's block and the default's"), BackText.Contains(TEXT("EmLog(2);")) && BackText.Contains(TEXT("EmLog(9);")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBangoDragToGraphTest, "Bango.ScriptEditor.DragToGraph",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBangoDragToGraphTest::RunTest(const FString& Parameters)
{
	// A line out of its entry to the graph, a node back into an entry, and a whole entry out to a new node.
	FBangoCommandTable Table;
	FString TableError;
	TestTrue(TEXT("DgAsk"), Table.Add(FBangoCommandSignature::Make(TEXT("DgAsk")).Param(TEXT("Mode"), FBangoType::Int()).Block().Entries()
		.EntriesHold({ TEXT("DgOpt"), TEXT("DgLine") }, /*bMany*/ true).DefaultHoldsAnything(), TableError));
	TestTrue(TEXT("DgOpt"), Table.Add(FBangoCommandSignature::Make(TEXT("DgOpt")).Param(TEXT("N"), FBangoType::Int()).Block(), TableError));
	TestTrue(TEXT("DgLine"), Table.Add(FBangoCommandSignature::Make(TEXT("DgLine")).Param(TEXT("N"), FBangoType::Int()), TableError));
	TestTrue(TEXT("DgLog"), Table.Add(FBangoCommandSignature::Make(TEXT("DgLog")).Param(TEXT("N"), FBangoType::Int()), TableError));

	class FDragRowDecorator : public IBangoNodeDecorator
	{
	public:
		virtual bool DrawsEntryStatements(const FBangoNodeDecoratorContext&, int32) const override { return true; }
		virtual FString MakeNewStatement(const FBangoNodeDecoratorContext&, int32, int32 Index) const override { return FString::Printf(TEXT("DgLine(%d)"), 100 + Index); }
	};
	Bango::RegisterNodeDecorator(TEXT("DgAsk"), MakeShared<FDragRowDecorator>());
	ON_SCOPE_EXIT
	{
		Bango::UnregisterNodeDecorator(TEXT("DgAsk"));
	};

	const TCHAR* Source =
		TEXT("DgAsk(7)                //@1(10, 0)\n")
		TEXT("{\n")
		TEXT("\tentry if (true):\n")
		TEXT("\t{\n")
		TEXT("\t\tDgLine(1);          //@2(20, 0)\n")
		TEXT("\t\tDgOpt(2)            //@3(20, 2)\n")
		TEXT("\t\t{\n")
		TEXT("\t\t\tDgLog(2);       //@4(30, 2)\n")
		TEXT("\t\t}\n")
		TEXT("\t\tDgLine(3);          //@5(20, 4)\n")
		TEXT("\t}\n")
		TEXT("\tdefault:\n")
		TEXT("\t{\n")
		TEXT("\t\tDgLog(9);           //@6(20, 6)\n")
		TEXT("\t}\n")
		TEXT("}\n");
	FBangoGraphDocument Doc;
	FBangoCompileError Error;
	if (!TestTrue(TEXT("build"), Bango::BuildGraph(Source, TEXT("drag.bango"), Doc, Error)))
	{
		AddError(Error.ToString());
		return false;
	}
	const TSharedPtr<FBangoNodeLayoutContext> Context = MakeShared<FBangoNodeLayoutContext>(Bango::MakeNodeLayoutContext(Doc, &Table));
	TStrongObjectPtr<UEdGraph> Graph(BangoScriptEditor::CreateEdGraph(Doc.Main, Context));
	TMap<int64, UBangoEdGraphNode*> ById;
	for (UEdGraphNode* EdNode : Graph->Nodes)
	{
		if (UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(EdNode))
		{
			ById.Add(Node->NodeID, Node);
		}
	}
	if (!TestTrue(TEXT("the nodes"), ById.Contains(1) && ById.Contains(4) && ById.Contains(6) && ById[1]->IsEntryInRow(0) && ById[1]->EntryRows[0].Statements.Num() == 3))
	{
		return false;
	}
	UBangoEdGraphNode* Ask = ById[1];
	auto LinkedNode = [](UEdGraphPin* Pin) -> UEdGraphNode*
	{
		return Pin && Pin->LinkedTo.Num() == 1 ? Pin->LinkedTo[0]->GetOwningNode() : nullptr;
	};
	FString DragError;

	// The rows a decorator wraps its rows in (BangoScripts drags them): made for a line, an entry and the default.
	{
		const TSharedRef<SBangoEntryDragRow> LineRow = SNew(SBangoEntryDragRow).Kind(EBangoEntryDragKind::Statement).GraphNode(Ask).Entry(0).Index(1)
			[
				SNullWidget::NullWidget
			];
		const TSharedRef<SBangoEntryDragRow> EntryRow = SNew(SBangoEntryDragRow).Kind(EBangoEntryDragKind::Entry).GraphNode(Ask).Entry(0)
			.Header(SBangoEntryDragRow::MakeGrip(TWeakPtr<SWidget>(), FText::GetEmpty(), /*bFullHeight*/ true))
			[
				SBangoEntryDragRow::MakeFirstStatementGap(TWeakPtr<SWidget>(), Ask, 0)
			];
		FBangoEntryDropPlace FirstLine;
		FirstLine.Entry = 1;
		const TSharedRef<SBangoEntryDragRow> DefaultRow = SNew(SBangoEntryDragRow).Kind(EBangoEntryDragKind::Entry).GraphNode(Ask).Entry(1)
			[
				SBangoEntryDragRow::MakePlaceGap(TWeakPtr<SWidget>(), FirstLine, EBangoEntryDragKind::Statement)
			];
		TestTrue(TEXT("the rows are made"), &LineRow.Get() != &EntryRow.Get() && &EntryRow.Get() != &DefaultRow.Get());
		TestTrue(TEXT("the default look has its brushes"), FBangoEntryDragStyle::GetDefault().GapBrush && FBangoEntryDragStyle::GetDefault().TrashIcon
			&& FBangoEntryDragStyle().WithDefaults().GripImage == FBangoEntryDragStyle::GetDefault().GripImage);
	}

	// The option out to the graph: a node of its own, its block's wire on its Body.
	UBangoEdGraphNode* Opt = Ask->MoveEntryStatementToGraph(0, 1, FVector2f(330.0f, 500.0f), DragError);
	if (!TestNotNull(*FString::Printf(TEXT("the option is a node (%s)"), *DragError), Opt))
	{
		return false;
	}
	TestTrue(TEXT("with its ID and text, on the grid"), Opt->NodeID == 3 && Opt->Text == TEXT("DgOpt(2)") && Opt->GetKind() == EBangoGraphNodeKind::BlockCall
		&& Opt->NodePosX % BangoGraphGridSize == 0 && Opt->NodePosY == 496 && Graph->Nodes.Contains(Opt));
	TestTrue(TEXT("its block's wire is on its Body"), LinkedNode(Opt->GetBranchPin(0)) == ById[4]);
	TestTrue(TEXT("In and Then unwired"), Opt->GetInputPin()->LinkedTo.Num() == 0 && Opt->GetNextPin()->LinkedTo.Num() == 0);
	TestTrue(TEXT("the entry keeps the other two"), Ask->EntryRows[0].Statements.Num() == 2 && Ask->EntryRows[0].Statements[0].NodeID == 2 && Ask->EntryRows[0].Statements[1].NodeID == 5);

	// Back in: refused while wired, or for a command the entries don't hold.
	ById[6]->GetNextPin()->MakeLinkTo(Opt->GetInputPin());
	TestFalse(TEXT("not while its In is wired"), Ask->CanMoveNodeIntoEntry(Opt, 0, DragError));
	ById[6]->GetNextPin()->BreakAllPinLinks();
	TestFalse(TEXT("not a command the entries don't hold"), Ask->CanMoveNodeIntoEntry(ById[6], 0, DragError));
	TestFalse(TEXT("not the entry command itself"), Ask->CanMoveNodeIntoEntry(Ask, 0, DragError));
	TestTrue(*FString::Printf(TEXT("unwired, it can go in (%s)"), *DragError), Ask->CanMoveNodeIntoEntry(Opt, 0, DragError));
	TestTrue(TEXT("into the entry, between the lines"), Ask->MoveNodeIntoEntry(Opt, 0, 1, DragError));
	TestTrue(TEXT("a line again, in its place"), Ask->EntryRows[0].Statements.Num() == 3 && Ask->EntryRows[0].Statements[1].NodeID == 3
		&& Ask->EntryRows[0].Statements[1].HasBlock());
	TestTrue(TEXT("its block's wire on its pin"), LinkedNode(Ask->GetStatementPin(0, 1)) == ById[4]);
	TestFalse(TEXT("the node is gone"), Graph->Nodes.Contains(Opt));

	// The whole entry out: a new DgAsk(7) holding just it.
	UBangoEdGraphNode* NewAsk = Ask->MoveEntryToGraph(0, FVector2f(0.0f, 800.0f), DragError);
	if (!TestNotNull(*FString::Printf(TEXT("a new node (%s)"), *DragError), NewAsk))
	{
		return false;
	}
	TestTrue(TEXT("of the same command, its arguments copied"), NewAsk->IsEntries() && NewAsk->Text == Ask->Text && NewAsk->NodeID == 0);
	TestTrue(TEXT("holding the entry"), NewAsk->CaseValues == TArray<FString>({ TEXT("true") }) && NewAsk->IsEntryInRow(0) && NewAsk->EntryRows[0].Statements.Num() == 3);
	TestTrue(TEXT("its option still wired"), LinkedNode(NewAsk->GetStatementPin(0, 1)) == ById[4]);
	TestTrue(TEXT("the old node keeps its default"), Ask->CaseValues.Num() == 1 && Ask->IsDefaultEntry(0) && LinkedNode(Ask->GetBranchPin(0)) == ById[6]);

	// An insert-here + : the decorator's new statement, put in.
	const TSharedPtr<IBangoNodeDecorator> AskDecorator = NewAsk->GetNodeDecorator();
	const FString NewLine = AskDecorator.IsValid() ? AskDecorator->MakeNewStatement(NewAsk->MakeDecoratorContext(), 0, 0) : FString();
	TestTrue(*FString::Printf(TEXT("the decorator's new statement goes in, as a + puts it (%s)"), *DragError), NewLine == TEXT("DgLine(100)")
		&& NewAsk->InsertEntryStatement(0, 0, NewLine, DragError) && NewAsk->EntryRows[0].Statements.Num() == 4);

	// Read back.
	FBangoGraphDocument Back;
	FString BuildError;
	FString WriteError;
	FString BackText;
	TArray<UEdGraph*> Graphs = { Graph.Get() };
	const bool bWritten = BangoScriptEditor::BuildDocument(Graphs, Back, nullptr, BuildError) && Bango::WriteGraphText(Back, BackText, WriteError);
	FBangoScript Script;
	FBangoCompileError ParseError;
	TestTrue(*FString::Printf(TEXT("reads back, and parses (%s%s)"), *BuildError, *WriteError), bWritten && Bango::ParseScript(BackText, TEXT("back.bango"), Script, ParseError));
	TestTrue(TEXT("two DgAsk nodes"), BackText.Contains(TEXT("DgAsk(7)")) && BackText.Find(TEXT("DgAsk(7)")) != BackText.Find(TEXT("DgAsk(7)"), ESearchCase::CaseSensitive, ESearchDir::FromEnd));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBangoDefaultRuleTest, "Bango.ScriptEditor.DefaultRule",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBangoDefaultRuleTest::RunTest(const FString& Parameters)
{
	// A command that keeps its default itself (DefaultWhenAllConditional): there exactly when every enabled entry has a condition.
	FBangoCommandTable Table;
	FString TableError;
	TestFalse(TEXT("not without entries"), Table.Add(FBangoCommandSignature::Make(TEXT("DrPlain")).Block().DefaultWhenAllConditional(), TableError));
	TestTrue(TEXT("DrAsk"), Table.Add(FBangoCommandSignature::Make(TEXT("DrAsk")).Block().Entries()
		.EntriesHold({ TEXT("DrLine") }, /*bMany*/ true).DefaultHoldsAnything().DefaultWhenAllConditional(), TableError));
	TestTrue(TEXT("DrLine"), Table.Add(FBangoCommandSignature::Make(TEXT("DrLine")).Param(TEXT("N"), FBangoType::Int()), TableError));
	TestTrue(TEXT("DrLog"), Table.Add(FBangoCommandSignature::Make(TEXT("DrLog")).Param(TEXT("N"), FBangoType::Int()), TableError));

	class FRuleRowDecorator : public IBangoNodeDecorator
	{
	public:
		virtual bool DrawsEntryStatements(const FBangoNodeDecoratorContext&, int32) const override { return true; }
	};
	Bango::RegisterNodeDecorator(TEXT("DrAsk"), MakeShared<FRuleRowDecorator>());
	ON_SCOPE_EXIT
	{
		Bango::UnregisterNodeDecorator(TEXT("DrAsk"));
	};

	// Typed with no default, though every entry has a condition: not changed, only marked.
	const TCHAR* Source =
		TEXT("DrAsk()                 //@1(10, 0)\n")
		TEXT("{\n")
		TEXT("\tentry if (true):\n")
		TEXT("\t{\n")
		TEXT("\t\tDrLine(1);          //@2(20, 0)\n")
		TEXT("\t}\n")
		TEXT("\tentry if (false):\n")
		TEXT("\t{\n")
		TEXT("\t}\n")
		TEXT("}\n")
		TEXT("DrLog(9);               //@5(10, 10)\n");
	FBangoGraphDocument Doc;
	FBangoCompileError Error;
	if (!TestTrue(TEXT("build"), Bango::BuildGraph(Source, TEXT("rule.bango"), Doc, Error)))
	{
		AddError(Error.ToString());
		return false;
	}
	const TSharedPtr<FBangoNodeLayoutContext> Context = MakeShared<FBangoNodeLayoutContext>(Bango::MakeNodeLayoutContext(Doc, &Table));
	TStrongObjectPtr<UEdGraph> Graph(BangoScriptEditor::CreateEdGraph(Doc.Main, Context));
	TMap<int64, UBangoEdGraphNode*> ById;
	for (UEdGraphNode* EdNode : Graph->Nodes)
	{
		if (UBangoEdGraphNode* Node = Cast<UBangoEdGraphNode>(EdNode))
		{
			ById.Add(Node->NodeID, Node);
		}
	}
	if (!TestTrue(TEXT("the nodes"), ById.Contains(1) && ById.Contains(5) && ById[1]->IsEntries() && ById[1]->CaseValues.Num() == 2))
	{
		return false;
	}
	UBangoEdGraphNode* Ask = ById[1];
	FString Reason;
	FString RuleError;
	TestTrue(TEXT("it keeps its default itself"), Ask->AddsDefaultItself() && !ById[5]->AddsDefaultItself());
	TestTrue(TEXT("typed without the default: marked missing, not changed"), Ask->GetDefaultProblem(Reason) == EBangoDefaultProblem::Missing && !Ask->HasDefaultEntry());
	TestTrue(TEXT("with a warning"), Ask->UpdateCompileWarnings() >= 1 && Ask->ErrorMsg.Contains(TEXT("no default")));
	{
		const FBangoNodeDecoratorContext Told = Ask->MakeDecoratorContext();
		TestTrue(TEXT("the decorator is told"), Told.bAddsDefaultItself && Told.bDefaultMissing && !Told.bDefaultUnreachable && !Told.bCanAddDefaultEntry && !Told.DefaultProblem.IsEmpty());
	}

	// An entry: made: no default wanted (it'd never run); nothing to remove.
	TestTrue(TEXT("clear entry 2's condition"), Ask->SetCaseValues(1, TEXT(""), RuleError));
	TestTrue(TEXT("no default, no problem"), !Ask->HasDefaultEntry() && Ask->GetDefaultProblem(Reason) == EBangoDefaultProblem::None);

	// Every entry with a condition again: the default is added, in the same edit.
	TestTrue(TEXT("give it a condition"), Ask->SetCaseValues(1, TEXT("false"), RuleError));
	TestTrue(TEXT("the default is added, empty and last"), Ask->HasDefaultEntry() && Ask->CaseValues.Num() == 3 && Ask->IsDefaultEmpty()
		&& Ask->GetDefaultProblem(Reason) == EBangoDefaultProblem::None);
	if (GEditor && GEditor->Trans)
	{
		GEditor->UndoTransaction();
		TestTrue(TEXT("one undo takes both back"), !Ask->HasDefaultEntry() && Ask->CaseValues.Num() == 2 && Ask->CaseValues[1].IsEmpty());
		GEditor->RedoTransaction();
		TestTrue(TEXT("redo puts both back"), Ask->HasDefaultEntry() && Ask->CaseValues.Num() == 3 && Ask->CaseValues[1] == TEXT("false"));
	}
	else
	{
		AddWarning(TEXT("No editor transaction buffer; the undo checks were skipped."));
	}

	// A default holding something is kept when an entry: comes, and marked.
	const int32 Default = Ask->CaseValues.Num() - 1;
	Ask->GetBranchPin(Default)->MakeLinkTo(ById[5]->GetInputPin());
	TestTrue(TEXT("clear entry 1's condition"), Ask->SetCaseValues(0, TEXT(""), RuleError));
	TestTrue(TEXT("the wired default is kept"), Ask->HasDefaultEntry() && Ask->GetDefaultProblem(Reason) == EBangoDefaultProblem::Unreachable
		&& Reason.Contains(TEXT("entry 1")));
	TestTrue(TEXT("its pin is marked"), Ask->IsUnreachableDefaultPin(Ask->GetBranchPin(Default)) && !Ask->IsUnreachableDefaultPin(Ask->GetBranchPin(0)));
	FString Hover;
	Ask->GetPinHoverText(*Ask->GetBranchPin(Default), Hover);
	TestTrue(TEXT("and says why"), Hover.Contains(TEXT("never run")));

	// Emptied, it goes at the next edit; a disabled entry: doesn't count.
	Ask->GetBranchPin(Default)->BreakAllPinLinks();
	Ask->SetEntryDisabled(0, true);
	TestTrue(TEXT("with the entry: disabled, the default stays (every enabled entry has a condition)"), Ask->HasDefaultEntry() && Ask->GetDefaultProblem(Reason) == EBangoDefaultProblem::None);
	Ask->SetEntryDisabled(0, false);
	TestTrue(TEXT("enabled again, the empty default goes"), !Ask->HasDefaultEntry() && Ask->CaseValues.Num() == 2);

	// Adding and removing entries apply it too; with no enabled entries, nothing is added.
	Ask->RemoveSwitchCase(0);
	TestTrue(TEXT("the entry: removed: the default comes back"), Ask->HasDefaultEntry() && Ask->CaseValues.Num() == 2);
	Ask->AddSwitchCase();
	TestTrue(TEXT("a new entry (no condition): the empty default goes"), !Ask->HasDefaultEntry() && Ask->CaseValues.Num() == 2);
	Ask->SetEntryDisabled(0, true);
	Ask->SetEntryDisabled(1, true);
	TestTrue(TEXT("no enabled entries: no default added"), !Ask->HasDefaultEntry() && Ask->GetDefaultProblem(Reason) == EBangoDefaultProblem::None);
	return true;
}

#endif // (the old entry tests)

#endif
