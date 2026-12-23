// Implementation file for Statement Parsing.

#include "parser.h"

struct AST_Node* ParseStatementNode(struct ParserProcess* Parser, struct MemArena* TargetMemory);

void GetAllStatements_Block(struct AST_Node* BlockStatement, struct Vector* Out)
{
	ASSERT(BlockStatement != NULL);
	ASSERT(BlockStatement->Type == AST_NODE_STATEMENT_BLOCK);
	ASSERT(Out != NULL);

	Vector_Push(*Out, struct AST_Node*, BlockStatement);

	struct AST_Node* Statement = BlockStatement->Statement.Block.FirstStatement;
	while(Statement != NULL)
	{
		GetAllStatements(Statement, Out);
		Statement = Statement->Statement.Next;
	}
}

static void GetAllStatements_Conditional(struct AST_Node* ConditionalStatement, struct Vector* Out)
{
	ASSERT(ConditionalStatement != NULL);
	ASSERT(ConditionalStatement->Type == AST_NODE_STATEMENT_IF
	|| ConditionalStatement->Type == AST_NODE_STATEMENT_WHILE);
	ASSERT(Out != NULL);

	Vector_Push(*Out, struct AST_Node*, ConditionalStatement);

	if (ConditionalStatement->Type == AST_NODE_STATEMENT_IF)
	{
		GetAllStatements(ConditionalStatement->Statement.If.ExecStatement, Out);

		if (ConditionalStatement->Statement.If.ExecStatement_Else != NULL)
		{
			GetAllStatements(ConditionalStatement->Statement.If.ExecStatement_Else, Out);
		}
	}
	else
	{
		GetAllStatements(ConditionalStatement->Statement.While.ExecStatement, Out);
	}
}

static void GetAllStatements_For(struct AST_Node* ForStatement, struct Vector* Out)
{
	ASSERT(ForStatement != NULL);
	ASSERT(ForStatement->Type == AST_NODE_STATEMENT_FOR);
	ASSERT(Out != NULL);

	Vector_Push(*Out, struct AST_Node*, ForStatement);

	GetAllStatements(ForStatement->Statement.For.ExecStatement, Out);
 }

// Recursively collects all sub-statements from a given statement into Out.
void GetAllStatements(struct AST_Node* RootStatement, struct Vector* Out)
{
	ASSERT(RootStatement != NULL);
	ASSERT(Out != NULL);

	// Switch on the statement type to call the correct statements collection function.
	switch (RootStatement->Type)
	{
	case AST_NODE_STATEMENT_BLOCK:
		GetAllStatements_Block(RootStatement, Out);
		break;
	case AST_NODE_STATEMENT_IF:
	case AST_NODE_STATEMENT_WHILE:
		GetAllStatements_Conditional(RootStatement, Out);
		break;
	case AST_NODE_STATEMENT_FOR:
		GetAllStatements_For(RootStatement, Out);
		break;
	default:
		Vector_Push(*Out, struct AST_Node*, RootStatement);
	}
}

// Attempts to parse a Var Declaration statement node, up until reaching the provided end symbol.
struct AST_Node* ParseObjectDeclarationStatementNode(struct ParserProcess* Parser, struct MemArena* TargetMemory, ui8 IsTypedef, struct TypeBase* ObjectsType, enum TOKEN_SYMBOL EndSymbol)
{
	int StartTokenIndex = Parser->TokenIndex;

	struct AST_Node* ObjDecNode = NULL;

	struct MemArena Memory = MemArena_CreateChild(TargetMemory, sizeof(struct AST_Node));

	struct Token* NextToken = Parser_PeekToken(Parser);
	if (NextToken == NULL)
	{
	PARSE_FAIL_EOF:
		Parser_Error(Parser, Parser_GetLastTokenBufferLoc(Parser), "Unexpected EOF while parsing variable.");
	PARSE_FAIL:
		Parser->TokenIndex = StartTokenIndex;
		MemArena_Free(&Memory);
		return NULL;
	}

	// Construct Variable Declaration StatementNode node and return it.
	ObjDecNode = AllocASTNode(&Memory, AST_NODE_STATEMENT_OBJ_DEC);
	ObjDecNode->BufferLocation = NextToken->BufferLocation;

	// TODO: Support multi-declaration by looping here and creating a chain of statements.
	ObjDecNode->Statement.ObjectDeclaration.Object = ParseNextObject(Parser, &Memory, IsTypedef, ObjectsType);

	if (ObjDecNode->Statement.ObjectDeclaration.Object == NULL)
		goto PARSE_FAIL;

	return ObjDecNode;
}

struct AST_Node* ParseBlockStatementNode(struct ParserProcess* Parser, struct MemArena* TargetMemory)
{
	int StartTokenIndex = Parser->TokenIndex;
	struct AST_Node* BlockNode = NULL;

	struct MemArena Memory = MemArena_CreateChild(TargetMemory, sizeof(struct AST_Node));

	struct Token* NextToken = Parser_ConsumeToken(Parser);
	if (NextToken == NULL)
	{
	PARSE_FAIL_EOF:
		Parser_Error(Parser, Parser_GetLastTokenBufferLoc(Parser), "Unexpected EOF while parsing block.");
	PARSE_FAIL:
		Parser->TokenIndex = StartTokenIndex;
		MemArena_Free(&Memory);
		return NULL;
	}

	if (!Token_IsSymbol(NextToken, SYMBOL_BRACE_OPEN))
	{
		Parser_Error(Parser, NextToken->BufferLocation, "Expected '{' token.");
		goto PARSE_FAIL;
	}

	BlockNode = AllocASTNode(&Memory, AST_NODE_STATEMENT_BLOCK);
	BlockNode->BufferLocation = NextToken->BufferLocation;

	NextToken = Parser_PeekToken(Parser);
	if (NextToken == NULL) goto PARSE_FAIL_EOF;
		
	// Check for empty block.
	if (Token_IsSymbol(NextToken, SYMBOL_BRACE_CLOSE))
	{
		NextToken = Parser_ConsumeToken(Parser);
		return BlockNode;
	}

	// Parse statements on loop. Any instruction other than sub-blocks should be separated by ';' tokens.
	struct AST_Node* Statement = ParseStatementNode(Parser, &Memory);
	BlockNode->Statement.Block.FirstStatement = Statement;

	struct AST_Node* PreviousStatement = Statement;
	while (!Parser->HasError && Statement != NULL)
	{
		NextToken = Parser_PeekToken(Parser);
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
		if (Token_IsSymbol(NextToken, SYMBOL_BRACE_CLOSE))
		{
			Parser_ConsumeToken(Parser);
			break;
		}

		Statement = ParseStatementNode(Parser, &Memory);
		PreviousStatement->Statement.Next = Statement;
		PreviousStatement = Statement;
	}

	if (Parser->HasError)
	{
		Parser_Error(Parser, NextToken->BufferLocation, "Error while parsing instructions block.");
		goto PARSE_FAIL;
	}

	return BlockNode;
}

// Special wrapper for ParseStatementNode that disallows var declaration statements which wouldn't make sense
// as single statements whose execution depends on a condition.
struct AST_Node* ParseDependentStatementNode(struct ParserProcess* Parser, struct MemArena* TargetMemory)
{
	struct MemArena Memory = MemArena_CreateChild(TargetMemory, sizeof(struct AST_Node));
	struct AST_Node* StatementNode = ParseStatementNode(Parser, &Memory);
	if (StatementNode == NULL) return NULL;

	// Do not allow a var declaration statement.
	if (StatementNode->Type == AST_NODE_STATEMENT_OBJ_DEC)
	{
		Parser_Error(Parser, StatementNode->BufferLocation, "Dependent statement cannot be a declaration.");
		MemArena_Free(&Memory);
		return NULL;
	}

	return StatementNode;
}

struct AST_Node* ParseConditionalStatementNode(struct ParserProcess* Parser, struct MemArena* TargetMemory)
{
	int StartTokenIndex = Parser->TokenIndex;
	struct AST_Node* StatementNode = NULL;

	struct MemArena Memory = MemArena_CreateChild(TargetMemory, sizeof(struct AST_Node));

	struct Token* NextToken = Parser_ConsumeToken(Parser);
	if (NextToken == NULL)
	{
	PARSE_FAIL_EOF:
		Parser_Error(Parser, Parser_GetLastTokenBufferLoc(Parser), "Unexpected EOF while parsing conditional instruction.");
	PARSE_FAIL:
		Parser->TokenIndex = StartTokenIndex;
		MemArena_Free(&Memory);
		return NULL;
	}

	ui8 IsWhile = Token_IsKeyword(NextToken, KEYWORD_WHILE);
	if (	!IsWhile
		&&	!Token_IsKeyword(NextToken, KEYWORD_IF))
	{
		// Not a conditional block.
		goto PARSE_FAIL;
	}

	StatementNode = AllocASTNode(&Memory, IsWhile ? AST_NODE_STATEMENT_WHILE : AST_NODE_STATEMENT_IF);
	StatementNode->BufferLocation = NextToken->BufferLocation;

	// Parse the condition expression, specifically placing it in a parenthesis scope.
	NextToken = Parser_ConsumeToken(Parser);
	if (NextToken == NULL) goto PARSE_FAIL_EOF;
	if (!Token_IsSymbol(NextToken, SYMBOL_PARENTHESIS_OPEN))
	{
		Parser_Error(Parser, NextToken->BufferLocation, "Expected '(' token.");
		goto PARSE_FAIL;
	}

	// Parse condition expression until matching closing parenthesis.
	struct AST_Node* ConditionNode = ParseExpressionASTNode(Parser, &Memory, 0);
	if (ConditionNode == NULL)
	{
		Parser_Error(Parser, NextToken->BufferLocation, "Failed to parse conditional block expression.");
		goto PARSE_FAIL;
	}

	// Check end character is correct and consume it.
	NextToken = Parser_PeekToken(Parser);
	if (Token_IsSymbol(NextToken, SYMBOL_PARENTHESIS_CLOSE))
	{
		Parser_ConsumeToken(Parser);
		NextToken = Parser_PeekToken(Parser);
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
	}
	else
	{
		Parser_Error(Parser, NextToken->BufferLocation, "Expected ')' token.");
		goto PARSE_FAIL;
	}

	if (IsWhile)
	{
		StatementNode->Statement.While.LoopCondition = ConditionNode;
	}
	else
	{
		StatementNode->Statement.If.EntryCondition = ConditionNode;
	}

	struct AST_Node* ExecNode = ParseDependentStatementNode(Parser, &Memory);

	if (ExecNode == NULL)
	{
		Parser_Error(Parser, NextToken->BufferLocation, "Failed to parse conditional instruction.");
		goto PARSE_FAIL;
	}

	if (IsWhile)
	{
		StatementNode->Statement.While.ExecStatement = ExecNode;
	}
	else
	{
		StatementNode->Statement.If.ExecStatement = ExecNode;

		// Check for an else instruction.
		NextToken = Parser_PeekToken(Parser);
		if (Token_IsKeyword(NextToken, KEYWORD_ELSE))
		{
			Parser_ConsumeToken(Parser);
			StatementNode->Statement.If.ExecStatement_Else = ParseDependentStatementNode(Parser, &Memory);

			if (StatementNode->Statement.If.ExecStatement_Else == NULL)
			{
				Parser_Error(Parser, NextToken->BufferLocation, "Error parsing else dependent statement");
				goto PARSE_FAIL;
			}
		}
	}

	return StatementNode;
}

struct AST_Node* ParseForStatementNode(struct ParserProcess* Parser, struct MemArena* TargetMemory)
{
	int StartTokenIndex = Parser->TokenIndex;
	struct AST_Node* StatementNode = NULL;

	struct MemArena Memory = MemArena_CreateChild(TargetMemory, sizeof(struct AST_Node));

	struct Token* NextToken = Parser_ConsumeToken(Parser);
	if (!Token_IsKeyword(NextToken, KEYWORD_FOR))
	{
		// Not a for instruction.
		goto PARSE_FAIL;
	PARSE_FAIL_EOF:
		Parser_Error(Parser, Parser_GetLastTokenBufferLoc(Parser), "Unexpected EOF while parsing For instruction.");
	PARSE_FAIL:
		Parser->TokenIndex = StartTokenIndex;
		MemArena_Free(&Memory);
		return NULL;
	}

	// Enclose the three expressions into a parenthesis scope. The first two are parsed up until encountering a semicolon, the third the closing parenthesis.
	NextToken = Parser_ConsumeToken(Parser);
	if (NextToken == NULL) goto PARSE_FAIL_EOF;
	if (!Token_IsSymbol(NextToken, SYMBOL_PARENTHESIS_OPEN))
	{
		Parser_Error(Parser, NextToken->BufferLocation, "Expected '(' token.");
		goto PARSE_FAIL;
	}

	StatementNode = AllocASTNode(&Memory, AST_NODE_STATEMENT_FOR);
	StatementNode->BufferLocation = NextToken->BufferLocation;

	// Parse init, condition and post-loop expressions.
	StatementNode->Statement.For.InitExpression = ParseExpressionASTNode(Parser, &Memory, 1);
	if (Parser->HasError) goto PARSE_FAIL;
	StatementNode->Statement.For.LoopCondition = ParseExpressionASTNode(Parser, &Memory, 1);	
	if (Parser->HasError) goto PARSE_FAIL;
	StatementNode->Statement.For.PostLoopExpression = ParseExpressionASTNode(Parser, &Memory, 0);
	if (Parser->HasError) goto PARSE_FAIL;

	// Check end character is correct and consume it.
	NextToken = Parser_PeekToken(Parser);
	if (Token_IsSymbol(NextToken, SYMBOL_PARENTHESIS_CLOSE))
	{
		Parser_ConsumeToken(Parser);
		NextToken = Parser_PeekToken(Parser);
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
	}
	else
	{
		Parser_Error(Parser, NextToken->BufferLocation, "Expected ')' token.");
		goto PARSE_FAIL;
	}

	StatementNode->Statement.For.ExecStatement = ParseDependentStatementNode(Parser, &Memory);
	if (StatementNode->Statement.For.ExecStatement == NULL)
	{
		Parser_Error(Parser, NextToken->BufferLocation, "Expected statement following for loop declaration.");
		goto PARSE_FAIL;
	}

	return StatementNode;
}

struct AST_Node* ParseSwitchStatementNode(struct ParserProcess* Parser, struct MemArena* TargetMemory)
{
	// TODO: Parse switch statement.
	// - Keyword check, expression.
	// - Braces.
	// - Go through every instruction in the block, ignore cases.
	// - Case / default keywords followed by a compile-time expression, : then link each to instruction.

	Parser_Error(Parser, Parser_PeekToken(Parser)->BufferLocation, "Switch instruction parsing not implemented.");
	return NULL;
}

struct AST_Node* ParseControlStatementNode(struct ParserProcess* Parser, struct MemArena* TargetMemory)
{
	// Parse a control keyword.
	int StartTokenIndex = Parser->TokenIndex;

	struct AST_Node* ControlStatementNode = NULL;

	struct MemArena Memory = MemArena_CreateChild(TargetMemory, sizeof(struct AST_Node));

	struct Token* NextToken = Parser_PeekToken(Parser);
	if (NextToken == NULL)
	{
	PARSE_FAIL_EOF:
		Parser_Error(Parser, Parser_GetLastTokenBufferLoc(Parser), "Unexpected EOF while parsing Control StatementNode.");
	PARSE_FAIL:
		Parser->TokenIndex = StartTokenIndex;
		MemArena_Free(&Memory);
		return NULL;
	}

	ControlStatementNode = AllocASTNode(&Memory, AST_NODE_STATEMENT_CONTROL);
	ControlStatementNode->BufferLocation = NextToken->BufferLocation;

	switch (NextToken->Keyword)
	{
	case KEYWORD_GOTO:
		Parser_Error(Parser, NextToken->BufferLocation, "goto keyword parsing is unimplemented.");
		goto PARSE_FAIL;
	case KEYWORD_CASE:
		Parser_Error(Parser, NextToken->BufferLocation, "case keyword parsing is unimplemented.");
		goto PARSE_FAIL;
	case KEYWORD_BREAK:
	case KEYWORD_CONTINUE:
	case KEYWORD_RETURN:
		NextToken = Parser_ConsumeToken(Parser);
		break;
	default:
		goto PARSE_FAIL; // Not a control keyword.
	}

	ControlStatementNode->Statement.Control.Keyword = NextToken->Keyword;

	// Parse following expression. No expression is expected for BREAK and CONTINUE. For RETURN, whatever is parsed gets assigned and will be checked by Symbolizer.
	struct Expression* ReturnExpression = ParseRootExpression(Parser, &Memory, 1);
	if (Parser->HasError)
	{
		Parser_Error(Parser, NextToken->BufferLocation, "Error while parsing control keyword expression.");
		goto PARSE_FAIL;
	}

	if (NextToken->Keyword == KEYWORD_RETURN)
	{
		ControlStatementNode->Statement.Control.Expression = ReturnExpression;
	}
	else if (ReturnExpression != NULL)
	{
		Parser_Error(Parser, ReturnExpression->BufferLocation, "Unexpected expression following keyword.");
		goto PARSE_FAIL;
	}

	return ControlStatementNode;
}

// Parses a single statement of any type.
struct AST_Node* ParseStatementNode(struct ParserProcess* Parser, struct MemArena* TargetMemory)
{
	int StartTokenIndex = Parser->TokenIndex;
	struct AST_Node* StatementNode = NULL;

	struct MemArena Memory = MemArena_CreateChild(TargetMemory, sizeof(struct AST_Node));

	struct Token* NextToken = Parser_PeekToken(Parser);
	if (NextToken == NULL)
	{
	PARSE_FAIL_EOF:
		Parser_Error(Parser, Parser_GetLastTokenBufferLoc(Parser), "Unexpected EOF while parsing block.");
		MemArena_Free(&Memory);
		return NULL;
	}

	if (Token_IsSymbol(NextToken, SYMBOL_BRACE_OPEN))
	{
		StatementNode = ParseBlockStatementNode(Parser, &Memory);
	}
	else if (Token_IsKeyword(NextToken, KEYWORD_IF)
		|| Token_IsKeyword(NextToken, KEYWORD_WHILE))
	{
		StatementNode = ParseConditionalStatementNode(Parser, &Memory);
	}
	else if (Token_IsKeyword(NextToken, KEYWORD_FOR))
	{
		StatementNode = ParseForStatementNode(Parser, &Memory);
	}
	else if (Token_IsKeyword(NextToken, KEYWORD_SWITCH))
	{
		StatementNode = ParseSwitchStatementNode(Parser, &Memory);
	}
	else if (
		Token_IsKeyword(NextToken, KEYWORD_BREAK)
		|| Token_IsKeyword(NextToken, KEYWORD_CONTINUE)
		|| Token_IsKeyword(NextToken, KEYWORD_RETURN)
		|| Token_IsKeyword(NextToken, KEYWORD_CASE)
		|| Token_IsKeyword(NextToken, KEYWORD_GOTO))
	{
		StatementNode = ParseControlStatementNode(Parser, &Memory);
	}
	else
	{
		// Otherwise we either have object declarations or an expression, depending on if we find a type signature.
		ui8 IsTypedef = Token_IsKeyword(NextToken, KEYWORD_TYPEDEF);
		if (IsTypedef)
		{
			Parser_ConsumeToken(Parser);
			NextToken = Parser_PeekToken(Parser);
			if (NextToken == NULL) goto PARSE_FAIL_EOF;
		}

		struct TypeBase ObjectsType = { 0 };

		int TypeTokenIndex = Parser->TokenIndex;
		if (ParseBaseTypeSignature(Parser, &ObjectsType))
		{
			StatementNode = ParseObjectDeclarationStatementNode(Parser, &Memory, IsTypedef, &ObjectsType, SYMBOL_SEMICOLON);
		}

		if (StatementNode == NULL)
		{
			if (IsTypedef)
			{
				Parser_Error(Parser, NextToken->BufferLocation, "Expected declaration.");
				MemArena_Free(&Memory);
				return NULL;
			}

			Parser->TokenIndex = TypeTokenIndex; // Restore correct token since we now don't want the type signature parsed.

			struct AST_Node* ExpressionNode = ParseExpressionASTNode(Parser, &Memory, 1);
			StatementNode = AllocASTNode(&Memory, AST_NODE_STATEMENT_EXP);
			StatementNode->BufferLocation = NextToken->BufferLocation;
			StatementNode->Statement.Expression = ExpressionNode;
		}
	}

	if (Parser->HasError || StatementNode == NULL)
	{
		if (!Parser->HasError) Parser_Error(Parser, NextToken->BufferLocation, "Failed to parse statement.");
		MemArena_Free(&Memory);
		return NULL;
	}
	return StatementNode;
}

