// Implementation file for parsing Objects, which include:
// - Variables
// - Functions
// - Structures / Unions / Enums
// - Typedefs

#include "parser.h"

struct AST_Node* ParseObject_Enum_Def(struct ParserProcess* Parser, struct MemArena* TargetMemory)
{
	struct MemArena Memory = MemArena_CreateChild(TargetMemory, sizeof(struct AST_Node));

	// Expect an opening brace, then start parsing expressions.

	struct AST_Node* EnumNode = AllocASTNode(&Memory, AST_NODE_OBJ_ENUM);

	struct Token* NextToken = Parser_PeekToken(Parser);
	if (NextToken == NULL)
	{
	PARSE_FAIL_EOF:
		Parser_Error(Parser, Parser_GetLastTokenBufferLoc(Parser), "Unexpected EOF while parsing struct.");
	PARSE_FAIL:
		MemArena_Free(&Memory);
		return 0;
	}

	if (!Token_IsSymbol(NextToken, SYMBOL_BRACE_OPEN))
	{
		goto PARSE_FAIL;
	}
	Parser_ConsumeToken(Parser); // Consume '{'.

	NextToken = Parser_PeekToken(Parser);
	if (NextToken == NULL) goto PARSE_FAIL_EOF;

	// Parse members expression. It must end with a closing brace.
	EnumNode->Obj.Enum.Members = ParseRootExpression(Parser, &Memory, 0);

	NextToken = Parser_ConsumeToken(Parser);
	if (NextToken == NULL) goto PARSE_FAIL_EOF;

	if (!Token_IsSymbol(NextToken, SYMBOL_BRACE_CLOSE))
	{
		// Else...
		Parser_Error(Parser, NextToken->BufferLocation, "Expected '}' token.");
		goto PARSE_FAIL;
	}

	return EnumNode;
}

// Attempts the parsing process for a single structure object.
struct AST_Node* ParseObject_Struct_Def(struct ParserProcess* Parser, struct MemArena* TargetMemory)
{
	struct MemArena Memory = MemArena_CreateChild(TargetMemory, sizeof(struct AST_Node));

	// Expect an opening brace, then start parsing variable, struct / union and enum objects.

	struct AST_Node* StructNode = AllocASTNode(&Memory, AST_NODE_OBJ_STRUCT);

	struct Token* NextToken = Parser_PeekToken(Parser);
	if (NextToken == NULL)
	{
	PARSE_FAIL_EOF:
		Parser_Error(Parser, Parser_GetLastTokenBufferLoc(Parser), "Unexpected EOF while parsing struct.");
	PARSE_FAIL:
		MemArena_Free(&Memory);
		return NULL;
	}

	if (!Token_IsSymbol(NextToken, SYMBOL_BRACE_OPEN))
	{
		goto PARSE_FAIL;
	}

	// Parse statement block. At integration time, it will be processed to ensure it only contains valid declarations.
	StructNode->Obj.Struct.MembersBlock = ParseBlockStatementNode(Parser, &Memory);
	if (StructNode->Obj.Struct.MembersBlock == NULL)
	{
		goto PARSE_FAIL;
	}

	return StructNode;
}

// Attempts the parsing process for a single object, either a variable or a function.
// The passed in Type Signature creates deep copies of itself for each produced object.
// If AllowEmpty is set, the function will be able to return an empty declarator that's just a wrapper for the given type.
// Returns the root node for the parsed object. The node itself and its entire sub-tree are placed in the provided memory.
struct AST_Node* ParseObject_VarFunc(struct ParserProcess* Parser, struct MemArena* TargetMemory, 
	struct TypeBase* TypeSignature,
	ui8 AllowEmpty, ui8 AllowInitializer, ui8 AllowBitCount)
{
	ASSERT(TypeSignature != NULL);

	int TokenStartIndex = Parser->TokenIndex;
	struct MemArena Memory = MemArena_CreateChild(TargetMemory, sizeof(struct AST_Node));

	struct Token* NextToken = Parser_PeekToken(Parser);
	struct AST_Node* ObjNode = NULL;
	if (NextToken == NULL)
	{
	PARSE_FAIL_EOF:
		Parser_Error(Parser, Parser_GetLastTokenBufferLoc(Parser), "Unexpected EOF.");
	PARSE_FAIL:
		Parser->TokenIndex = TokenStartIndex;
		MemArena_Free(&Memory);
		return 0;
	}

	// Initialize new object with a default type of Var.
	ObjNode = AllocASTNode(&Memory, AST_NODE_OBJ_VAR);
	ObjNode->BufferLocation = NextToken->BufferLocation;
	ObjNode->Obj.TypeData = *TypeSignature;

	// Check entry conditions: All non-empty declarators have to start with pointer levels,
	// an identifier or an opening parenthesis (function or function pointer).
	if (!Token_IsSymbol(NextToken, SYMBOL_OP_AMB_STAR)
		&& !Token_IsSymbol(NextToken, SYMBOL_PARENTHESIS_OPEN)
		&& NextToken->Type != TOKEN_IDENTIFIER)
	{
		// Return empty declarator if allowed, otherwise consider this a failure (with no error).
		if (AllowEmpty)
			return ObjNode;

		goto PARSE_FAIL;
	}

	while (Token_IsSymbol(NextToken, SYMBOL_OP_AMB_STAR))
	{
		ObjNode->Obj.TypeData.PointerLevel++;
		ObjNode->Obj.TypeData.Size = POINTER_SIZE;

		Parser_ConsumeToken(Parser);
		NextToken = Parser_PeekToken(Parser);
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
	}

	// Parse opening parenthesis and function pointer levels.
	ui8 IdentifierInParenthesis = 0;
	if (Token_IsSymbol(NextToken, SYMBOL_PARENTHESIS_OPEN))
	{	
		IdentifierInParenthesis = 1;

		Parser_ConsumeToken(Parser);
		NextToken = Parser_PeekToken(Parser);
		if (NextToken == NULL) goto PARSE_FAIL_EOF;

		while (Token_IsSymbol(NextToken, SYMBOL_OP_AMB_STAR) || Token_IsSymbol(NextToken, SYMBOL_OP_DEREF))
		{
			ObjNode->Obj.Func.FuncPointerLevels++;
			Parser_ConsumeToken(Parser);
			NextToken = Parser_PeekToken(Parser);
			if (NextToken == NULL) goto PARSE_FAIL_EOF;
		}	
		
		// Handle special case - pre-check for identifier if no stars were found. If no identifier is found either, then skip straight to parsing parameters.
		if (ObjNode->Obj.Func.FuncPointerLevels == 0
			&& NextToken->Type != TOKEN_IDENTIFIER)
		{
			// No star characters and no identifier = skip to parameters.
			goto FUNC_PARAMS_PARSING;
		}
	}

	// Parse identifier.
	if (NextToken->Type == TOKEN_IDENTIFIER)
	{
		ObjNode->Obj.Name = String_Copy_ANSI(NextToken->Identifier);	
		
		Parser_ConsumeToken(Parser);
		NextToken = Parser_PeekToken(Parser);
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
	}

	// Ensure we have a closing parenthesis if there was an opening and consume it.
	if (IdentifierInParenthesis)
	{
		if (!Token_IsSymbol(NextToken, SYMBOL_PARENTHESIS_CLOSE))
		{
			Parser_Error(Parser, NextToken->BufferLocation, "Expected ')' token.");
			goto PARSE_FAIL;
		}

		Parser_ConsumeToken(Parser);
		NextToken = Parser_PeekToken(Parser);
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
	}

	if (!Token_IsSymbol(NextToken, SYMBOL_PARENTHESIS_OPEN))
	{
		// ObjNode is a non-function-pointer variable.

		// Check that we weren't expecting a function pointer, and that the declarator doesn't end up being linked to a void type.
		if (ObjNode->Obj.Func.FuncPointerLevels > 0)
		{
			Parser_Error(Parser, NextToken->BufferLocation, "Expected '(' token.");
			goto PARSE_FAIL;
		}
		if (ObjNode->Obj.TypeData.Type == DATATYPE_VOID && ObjNode->Obj.TypeData.PointerLevel == 0)
		{
			Parser_Error(Parser, NextToken->BufferLocation, "Invalid type specifier.");
			goto PARSE_FAIL;
		}

		ObjNode->Type = AST_NODE_OBJ_VAR;
	}
	else
	{
		Parser_ConsumeToken(Parser); // Consume '('.

		// ObjNode is a function or function pointer variable.
		// Start recursively parsing datatype + declarator pairs as parameters.

	FUNC_PARAMS_PARSING:
		ObjNode->Type = ObjNode->Obj.Func.FuncPointerLevels > 0 ? AST_NODE_OBJ_VAR : AST_NODE_OBJ_FUNC;

		struct AST_Node* ParamObj = NULL;

		NextToken = Parser_PeekToken(Parser);
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
		while (!Token_IsSymbol(NextToken, SYMBOL_PARENTHESIS_CLOSE))
		{
			struct TypeBase ParamDatatype = { 0 };
			if (!ParseBaseTypeSignature(Parser, &ParamDatatype))
			{
				// This isn't a function / function ptr declarator. It may be a function call so do not error out.
				goto PARSE_FAIL;
			}

			struct AST_Node* NextParamObj = ParseObjectDeclarationStatementNode(Parser, &Memory, ObjNode->Obj.IsTypedef, &ParamDatatype, SYMBOL_OP_COMMA);
			if (NextParamObj == NULL)
			{
				if (Parser->HasError) goto PARSE_FAIL;
				break;
			}

			// Any function is automatically given a pointer level and turned into a variable,
			// meaning int foo(int) becomes equivalent to int (*foo)(int) in this specific context.
			if (NextParamObj->Type == AST_NODE_OBJ_FUNC)
			{
				NextParamObj->Type = AST_NODE_OBJ_VAR;
				NextParamObj->Obj.Func.FuncPointerLevels = 1;
			}

			// Link to params chain and continue.
			if (ParamObj != NULL)
			{
				ParamObj->Statement.Next = NextParamObj;
			}
			else
			{
				ObjNode->Obj.Func.FirstParam = NextParamObj;
			}
			
			ParamObj = NextParamObj;

			// Consume comma character and continue.
			NextToken = Parser_PeekToken(Parser);
			if (Token_IsSymbol(NextToken, SYMBOL_OP_COMMA))
			{
				Parser_ConsumeToken(Parser);
				NextToken = Parser_PeekToken(Parser);
				if (NextToken == NULL) goto PARSE_FAIL_EOF;
			}
		}

		// Consume closing parenthesis.
		Parser_ConsumeToken(Parser);
		NextToken = Parser_PeekToken(Parser);
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
	}

	// If the declarator is a variable, then accept any number of array size declarations.
	if (Token_IsSymbol(NextToken, SYMBOL_BRACKET_OPEN))
	{
		if (ObjNode->Type == AST_NODE_OBJ_FUNC)
		{
			Parser_Error(Parser, NextToken->BufferLocation, "Cannot declare array of functions.");
			goto PARSE_FAIL;
		}

		// If any array sizes are provided, disallow bit count assignment.
		AllowBitCount = 0;

		// Handle chained array sizes by continuing to parse and manually link together array access expressions one by one.
		// The final shape of the array sizes is the final access being the root, its right operand the size, and left operand
		// the "previous" size.
		while (Token_IsSymbol(NextToken, SYMBOL_BRACKET_OPEN))
		{
			struct Expression* ArrayExpressionNode = ParseExpressionable_ArrayAccess(Parser, &Memory);
			if (ArrayExpressionNode == NULL || Parser->HasError)
			{
				Parser_Error(Parser, NextToken->BufferLocation, "Failed to parse array size declaration expression.");
				goto PARSE_FAIL;
			}

			// Assign previously parsed array access expression as the new expression's left operand, then set the new expression
			// as the root.
			ArrayExpressionNode->Op.LeftOperand = ObjNode->Obj.Var.ArraySizes;
			ObjNode->Obj.Var.ArraySizes = ArrayExpressionNode;

			NextToken = Parser_PeekToken(Parser);
			if (NextToken == NULL) goto PARSE_FAIL_EOF;
		}
	}

	// If the next token is an assignment operator, then we have an initialization expression. Parse it up until the next-encountered comma.
	if (Token_IsSymbol(NextToken, SYMBOL_OP_ASSIGN))
	{
		if (ObjNode->Type == AST_NODE_OBJ_FUNC)
		{
			Parser_Error(Parser, NextToken->BufferLocation, "Unexpected '=' token.");
			goto PARSE_FAIL;
		}
		if (!AllowInitializer)
		{
			Parser_Error(Parser, NextToken->BufferLocation, "Initializer not allowed here.");
			goto PARSE_FAIL;
		}

		Parser_ConsumeToken(Parser); // Consume '='.
		NextToken = Parser_PeekToken(Parser);
		if (NextToken == NULL) goto PARSE_FAIL_EOF;

		// Check whether we should parse an expression or an initializer list.
		if (Token_IsSymbol(NextToken, SYMBOL_BRACE_OPEN))
		{
			Parser_ConsumeToken(Parser); // Consume '{'.

			ObjNode->Obj.Var.InitIsInitializerList = 1;

			ObjNode->Obj.Var.InitExpression = ParseRootExpression(Parser, &Memory, 0);
			if (ObjNode->Obj.Var.InitExpression == NULL 
				|| ObjNode->Obj.Var.InitExpression->Type == EXP_NOP ||
				Parser->HasError)
			{
				Parser_Error(Parser, NextToken->BufferLocation, "Expected expression.");
				goto PARSE_FAIL;
			}

			NextToken = Parser_ConsumeToken(Parser); // Consume whatever ended the expression.
			if (NextToken == NULL) goto PARSE_FAIL_EOF;

			if (!Token_IsSymbol(NextToken, SYMBOL_BRACE_CLOSE))
			{
				Parser_Error(Parser, NextToken->BufferLocation, "Expected '}' token.");
				goto PARSE_FAIL;
			}
		}
	}
	// If the next token is an opening brace, parse a function definition.
	else if (Token_IsSymbol(NextToken, SYMBOL_BRACE_OPEN))
	{
		if (ObjNode->Type != AST_NODE_OBJ_FUNC || !AllowInitializer)
		{
			Parser_Error(Parser, NextToken->BufferLocation, "Unexpected function definition.");
			goto PARSE_FAIL;
		}

		ObjNode->Obj.Func.StatementsBlock = ParseBlockStatementNode(Parser, &Memory);
		if (Parser->HasError || ObjNode->Obj.Func.StatementsBlock == NULL)
		{
			Parser_Error(Parser, NextToken->BufferLocation, "Error parsing function definition.");
			goto PARSE_FAIL;
		}
	}
	// If the next token is a colon, parse a bit count.
	else if (Token_IsSymbol(NextToken, SYMBOL_AMB_COLON))
	{
		if (ObjNode->Type != AST_NODE_OBJ_VAR || !AllowBitCount)
		{
			Parser_Error(Parser, NextToken->BufferLocation, "Unexpected bit count assignment.");
			goto PARSE_FAIL;
		}

		Parser_ConsumeToken(Parser); // Consume ':'.

		// Parse an expression initializer.
		ObjNode->Obj.Var.InitIsInitializerList = 0;
		ObjNode->Obj.Var.InitExpression = ParseRootExpression(Parser, 0, 0);
		if (Parser->HasError || ObjNode->Obj.Var.InitExpression == NULL)
		{
			Parser_Error(Parser, NextToken->BufferLocation, "Error parsing bit count assignment expression.");
			goto PARSE_FAIL;
		}
	}

	return ObjNode;
}

struct AST_Node* ParseNextObject(struct ParserProcess* Parser, struct MemArena* TargetMemory, ui8 IsTypedef, struct TypeBase* BaseType)
{
	int TokenStartIndex = Parser->TokenIndex;
	struct Token* NextToken = Parser_PeekToken(Parser);

	struct MemArena Memory = MemArena_CreateChild(TargetMemory, sizeof(struct AST_Node));

	struct AST_Node* ObjNode = NULL;
	if (NextToken == NULL)
	{
	PARSE_FAIL_EOF:
		Parser_Error(Parser, Parser_GetLastTokenBufferLoc(Parser), "Unexpected EOF.");
	PARSE_FAIL:
		Parser->TokenIndex = TokenStartIndex;
		MemArena_Free(&Memory);
		return NULL;
	}

	// If the parsed datatype is structured or an enum, first attempt to parse a definition for it.
	if (BaseType->Flags & TYPE_IS_STRUCTURED)
	{
		struct AST_Node* StructNode = ParseObject_Struct_Def(Parser, &Memory);
		if (StructNode != NULL)
		{
			StructNode->Obj.TypeData = *BaseType;
			StructNode->Obj.Struct.IsUnion = (BaseType->Flags & TYPE_IS_ENUM_OR_UNION) > 0;
			StructNode->Obj.Name = String_Copy_ANSI(BaseType->TypeName);

			ObjNode = StructNode; // Make the struct the main return product in case no objects are declared inline with it.
		}
	}
	else if (BaseType->Flags & TYPE_IS_ENUM_OR_UNION)
	{
		struct AST_Node* EnumNode = ParseObject_Enum_Def(Parser, &Memory);
		if (EnumNode != NULL)
		{
			EnumNode->Obj.TypeData = *BaseType;
			EnumNode->Obj.Name = String_Copy_ANSI(BaseType->TypeName);

			ObjNode = EnumNode; // Make the enum the main return product in case no objects are declared inline with it.
		}
	}

	if (Parser->HasError) goto PARSE_FAIL; // There was an error parsing a struct, union or enum definition.

	NextToken = Parser_PeekToken(Parser);
	if (NextToken == NULL) goto PARSE_FAIL_EOF;

	// Check for early leave if there's nothing beyond the struct / union / enum declaration.
	if (Token_IsSymbol(NextToken, SYMBOL_SEMICOLON))
	{
		if (IsTypedef)
		{
			Parser_Error(Parser, NextToken->BufferLocation, "Expected declaration.");
			goto PARSE_FAIL;
		}

		Parser_ConsumeToken(Parser); // Consume ';'.
		return ObjNode;
	}

	NextToken = Parser_PeekToken(Parser);
	if (NextToken == NULL) goto PARSE_FAIL_EOF;

	ObjNode = ParseObject_VarFunc(Parser, &Memory, BaseType, 0, !IsTypedef, 0);
	if (ObjNode == NULL)
	{
		// Emit error if this isn't the first object we're parsing here.
		if (Parser->HasError || Memory.Size_Allocated > 0)
			Parser_Error(Parser, NextToken->BufferLocation, "Failed to parse object.");
		goto PARSE_FAIL;
	}

	ObjNode->Obj.IsTypedef = IsTypedef;

	NextToken = Parser_PeekToken(Parser);

	if (NextToken != NULL && Token_IsSymbol(NextToken, SYMBOL_OP_COMMA))
	{
		Parser_ConsumeToken(Parser); // Consume ','.
	}
	else if (NextToken != NULL && Token_IsSymbol(NextToken, SYMBOL_SEMICOLON))
	{
		Parser_ConsumeToken(Parser); // Consume ';'.
	}
	else if (NextToken != NULL && Token_IsSymbol(NextToken, SYMBOL_PARENTHESIS_CLOSE))
	{
		// Continue without consuming the closing parenthesis.
		// This is because although we always should stop when encountering this symbol, in some cases it's expected while in others
		// it's an error, and we need to let whatever called this decide.
	}
	// If we just parsed a function with a definition, then the closing bracket came with it.
	else if (ObjNode->Type == AST_NODE_OBJ_FUNC
		&& ObjNode->Obj.Func.StatementsBlock != NULL)
	{ }
	// Otherwise it's an error.
	else if (NextToken == NULL) goto PARSE_FAIL_EOF;
	else
	{
		Parser_Error(Parser, NextToken->BufferLocation, "Expected ';' token.");
		goto PARSE_FAIL;
	}
	
	return ObjNode;
}

