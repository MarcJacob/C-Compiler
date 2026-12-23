// Implementation file for Parser / AST logging capabilities.
// Mostly authored by AI.

#include "parser.h"

// AST Printing

static void PrintIndent(ui32 Depth)
{
	for (ui32 i = 0; i < Depth; i++) printf("  ");
}

// Prints a single character, escaping it (eg. '\n' -> "\n") if it is a common special / non-printable character. Shared between
// Parser and Integrator expression logging so literal char / string contents always stay on one readable line.
static void PrintEscapedChar(char C)
{
	switch (C)
	{
	case '\n': fputs("\\n", stdout); break;
	case '\t': fputs("\\t", stdout); break;
	case '\r': fputs("\\r", stdout); break;
	case '\0': fputs("\\0", stdout); break;
	case '\\': fputs("\\\\", stdout); break;
	case '\"': fputs("\\\"", stdout); break;
	case '\'': fputs("\\\'", stdout); break;
	default: putchar(C); break;
	}
}

// Prints every character of a string through PrintEscapedChar, so special characters within it don't break the output onto multiple lines.
static void PrintEscapedString(const char* Str)
{
	if (Str == NULL) return;

	for (const char* CharPtr = Str; *CharPtr != '\0'; CharPtr++)
	{
		PrintEscapedChar(*CharPtr);
	}
}

// Prints a named header for a sub-node of a complex statement (e.g. an IF's CONDITION / THEN / ELSE) before printing the node itself one level deeper.
// Skipped entirely if Node is NULL, so optional sub-nodes don't leave a dangling, empty-looking header.
static void PrintLabeledNode(const char* Label, struct AST_Node* Node, ui32 Depth)
{
	if (Node == NULL) return;

	PrintIndent(Depth);
	printf("[%s]\n", Label);
	PrintNode(Node, Depth + 1);
}

static void PrintParamList(struct Vector* Params);

// Prints a type signature inline.
static void PrintTypeData(struct TypeBase* TypeSig)
{
	if (TypeSig->Flags & TYPE_IS_STRUCTURED)
	{
		if (TypeSig->Flags & TYPE_IS_ENUM_OR_UNION)
		{
			printf("UNION ");
		}
		else
		{
			printf("STRUCT ");
		}
	}
	else if (TypeSig->Flags & TYPE_IS_ENUM_OR_UNION) 
	{
		printf("ENUM ");
	}

	printf("%s", TypeBase_GetName(TypeSig));
}

// Prints a function's parameter list inline, comma-separated and wrapped in
// parentheses (eg. "(int a, void (*callback)(int x))"). Always emits parens, even when Params is empty,
// so the declarator still reads as callable rather than looking like a simple pointer.
static void PrintParamList(struct Vector* Params)
{
	printf("(");
	for (int i = 0; i < Params->Size; i++)
	{
		if (i > 0) printf(", ");

		struct AST_Node* Param = Vector_GetValueAt(*Params, struct AST_Node*, i);
		PrintTypeData(&Param->Obj.TypeData);
	}
	printf(")");
}

static void PrintObjNode(struct AST_Node* Node, ui32 Depth)
{
	ui8 IsFunc = Node->Type == AST_NODE_OBJ_FUNC;

	printf("<%s: ", IsFunc ? "FUNCTION" : "VARIABLE");

	printf("'%s' : ", Node->Obj.Name.Str);
	PrintTypeData(&Node->Obj.TypeData);

	if (Node->Obj.TypeData.PointerLevel > 0)
	{
		printf("(");
		for (int i = 0; i < Node->Obj.TypeData.PointerLevel; i++)
		{
			printf("*");
		}
		printf(") ");
	}
	printf(">\n");

	if (IsFunc) 
	{
		//PrintParamList(&Node->Obj.Func.FirstParam);
	}
	else if (Node->Obj.Var.ArraySizes != NULL)
	{
		PrintIndent(Depth + 1);
		printf("ARRAY SIZES:\n");
		PrintParsedExpression(Node->Obj.Var.ArraySizes, Depth + 2);
	}

	if (IsFunc)
		PrintLabeledNode("BODY", Node->Obj.Func.StatementsBlock, Depth + 1);
	else if (Node->Obj.Var.InitIsInitializerList)
	{
		PrintIndent(Depth + 1);
		printf("[INIT LIST]\n");
		PrintParsedExpression(Node->Obj.Var.InitExpression, Depth + 2);
	}
	else if (Node->Obj.Var.InitExpression != NULL)
	{
		PrintIndent(Depth + 1);
		printf("[INIT EXP]\n");
		PrintParsedExpression(Node->Obj.Var.InitExpression, Depth + 2);
	}
}

// Prints an Expression node's specific data and, for operator / function call expressions, recurses into its sub-expressions.
static void PrintParsedExpression(struct Expression* Expression, ui32 Depth)
{
	if (Expression == NULL) return;

	PrintIndent(Depth);

	switch (Expression->Type)
	{
	case EXP_LITERAL_INT:
		printf("<LITERAL_INT: %lld>\n", Expression->Literal.Integer);
		break;
	case EXP_LITERAL_FLOAT:
		printf("<LITERAL_FLOAT: %f>\n", Expression->Literal.Float);
		break;
	case EXP_LITERAL_DOUBLE:
		printf("<LITERAL_DOUBLE: %lf>\n", Expression->Literal.Double);
		break;
	case EXP_LITERAL_STRING:
		printf("<LITERAL_STRING: \"");
		PrintEscapedString(Expression->Literal.String.Str);
		printf("\">\n");
		break;
	case EXP_LITERAL_CHAR:
		printf("<LITERAL_CHAR: '");
		PrintEscapedChar(Expression->Literal.Character);
		printf("'>\n");
		break;
	case EXP_VAR_ACCESS:
		printf("<VAR_ACCESS: '%s' : ", Expression->Variable.Name.Str);
		PrintTypeData(&Expression->ResultType.Base);
		printf(">\n");
		break;
	case EXP_OP:
		printf("<OP: '%s'>\n", Symbol_ToString(Expression->Op.OperatorSymbol));
		PrintParsedExpression(Expression->Op.LeftOperand, Depth + 1);
		PrintParsedExpression(Expression->Op.RightOperand, Depth + 1);
		break;
	case EXP_FUNC_CALL:
		printf("<FUNCTION_CALL: '%s' : ", Expression->FunctionCall.FunctionName.Str);
		PrintTypeData(&Expression->ResultType.Base);
		printf(">\n");
		// @TODO(Marc): Restore function params parsing. Need to adapt memory model for them first.
		// Probably just use a chain of obj declaration statements similar to structures.
		//PrintParsedExpression(Expression->FunctionCall.Params, Depth + 1);
		break;
	case EXP_OP_SIZEOF:
		printf("<SIZE_OF>\n");
		PrintParsedExpression(Expression->Sizeof.Operand, Depth + 1);
		break;
	case EXP_OP_CAST:
		printf("<CAST: ");
		PrintTypeData(&Expression->ResultType.Base);
		printf(">\n");
		PrintParsedExpression(Expression->Cast.Operand, Depth + 1);
		break;
	case EXP_NOP:
		PrintTypeData(&Expression->ResultType.Base);
		printf("\n");
	}
}

// Prints a single AST node and recurses into its children, indenting each depth level by two spaces.
static void PrintNode(struct AST_Node* Node, ui32 Depth)
{
	if (Node == NULL) return;

	if (Node->Type == AST_NODE_EXPRESSION)
	{
		PrintParsedExpression(Node->Expression, Depth);
		return;
	}

	PrintIndent(Depth);

	if (Node->Type == AST_NODE_OBJ_VAR
		|| Node->Type == AST_NODE_OBJ_FUNC
		|| Node->Type == AST_NODE_OBJ_STRUCT
		|| Node->Type == AST_NODE_OBJ_ENUM)
	{
		if (Node->Obj.IsTypedef)
		{
			printf("[TYPEDEF]");
		}
	}

	struct AST_Node* Next;
	switch (Node->Type)
	{
	case AST_NODE_OBJ_STRUCT:
		if (!Node->Obj.Struct.IsUnion)
			printf("<STRUCT: '%s'>\n", Node->Obj.TypeData.TypeName.Str);
		else
			printf("<UNION: '%s'>\n", Node->Obj.TypeData.TypeName.Str);
		Next = Node->Obj.Struct.MembersBlock->Statement.Block.FirstStatement;
		while (Next != NULL)
		{
			ASSERT(Next->Type == AST_NODE_STATEMENT_OBJ_DEC);
			PrintNode(Next->Statement.ObjectDeclaration.Object, Depth + 1);
			Next = Next->Statement.Next;
		}
		break;
	case AST_NODE_OBJ_ENUM:
		printf("<ENUM : '%s'>\n", Node->Obj.TypeData.TypeName.Str);
		Next = Node->Obj.Struct.MembersBlock->Statement.Block.FirstStatement;
		// @TODO(Marc): Restore enum members logging.
		break;
	case AST_NODE_OBJ_VAR:
	case AST_NODE_OBJ_FUNC:
		PrintObjNode(Node, Depth);
		break;
	case AST_NODE_STATEMENT_EXP:
		printf("<STATEMENT_EXP>\n");
		PrintNode(Node->Statement.Expression, Depth + 1);
		break;
	case AST_NODE_STATEMENT_CONTROL:
		printf("<%s>\n", Keyword_ToString(Node->Statement.Control.Keyword));
		if (Node->Statement.Control.Expression != NULL && Node->Statement.Control.Expression->Type != EXP_NOP)
			PrintParsedExpression(Node->Statement.Control.Expression, Depth + 1);
		break;
	case AST_NODE_STATEMENT_BLOCK:
		printf("<BLOCK>\n");
		Next = Node->Statement.Block.FirstStatement;
		while (Next != NULL)
		{
			PrintNode(Next, Depth + 1);
			Next = Next->Statement.Next;
		}
		PrintIndent(Depth);
		printf("</BLOCK>\n");
		break;
	case AST_NODE_STATEMENT_IF:
		printf("<IF>\n");
		PrintLabeledNode("CONDITION", Node->Statement.If.EntryCondition, Depth + 1);
		PrintLabeledNode("THEN", Node->Statement.If.ExecStatement, Depth + 1);
		PrintLabeledNode("ELSE", Node->Statement.If.ExecStatement_Else, Depth + 1);
		break;
	case AST_NODE_STATEMENT_WHILE:
		printf("<WHILE>\n");
		PrintLabeledNode("ENTRY_CONDITION", Node->Statement.While.EntryCondition, Depth + 1);
		PrintLabeledNode("LOOP_CONDITION", Node->Statement.While.LoopCondition, Depth + 1);
		PrintLabeledNode("BODY", Node->Statement.While.ExecStatement, Depth + 1);
		break;
	case AST_NODE_STATEMENT_FOR:
		printf("<FOR>\n");
		PrintLabeledNode("INIT", Node->Statement.For.InitExpression, Depth + 1);
		PrintLabeledNode("CONDITION", Node->Statement.For.LoopCondition, Depth + 1);
		PrintLabeledNode("POST", Node->Statement.For.PostLoopExpression, Depth + 1);
		PrintLabeledNode("BODY", Node->Statement.For.ExecStatement, Depth + 1);
		break;
	case AST_NODE_STATEMENT_OBJ_DEC:
		printf("<OBJ_DEC>\n");
		PrintNode(Node->Statement.ObjectDeclaration.Object, Depth + 1);
		break;
	default:
		printf("<UNKNOWN NODE TYPE>\n");
		break;
	}
}

void Parser_PrintTree(struct ParserProcess* Parser)
{
	ASSERT(Parser != NULL);

	printf("\n===== PARSER OUTPUT =====\n\n");

	struct AST_RootNode* RootNodeEntry = Parser->FirstRootNode;
	while(RootNodeEntry != NULL)
	{
		ASSERT(RootNodeEntry->Node != NULL);
		PrintNode(RootNodeEntry->Node, 0);
		RootNodeEntry = RootNodeEntry->Next;
	}
}

