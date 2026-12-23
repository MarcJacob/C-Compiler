#include "parser.h"
#include <stdarg.h>

// Core Implementation file of the Parser stage, including all other implementation files.

#include "parser_expressions.c"
#include "parser_statements.c"
#include "parser_objects.c"
#include "parser_logging.c"

// Returns the next Token without advancing the internal reading cursor.
// Returns NULL when out of tokens.
struct Token* Parser_PeekToken(struct ParserProcess* Parser)
{
	if (Parser->SourceTokens->Size <= Parser->TokenIndex) return NULL;

	return Vector_GetPtr(Parser->SourceTokens, Parser->TokenIndex);
}

// Returns the next token and advances the internal reading cursor past it.
// Returns NULL when out of tokens.
struct Token* Parser_ConsumeToken(struct ParserProcess* Parser)
{
	if (Parser->SourceTokens->Size <= Parser->TokenIndex) return NULL;

	return Vector_GetPtr(Parser->SourceTokens, Parser->TokenIndex++);
}

// Used to report buffer location when encountering unexpected EOF.
ui32 Parser_GetLastTokenBufferLoc(struct ParserProcess* Parser)
{
	ASSERT(Parser->SourceTokens->Size > 0);

	return ((struct Token*)Vector_GetPtr(Parser->SourceTokens, Parser->SourceTokens->Size - 1))->BufferLocation;
}

struct AST_Node* AllocASTNode(struct MemArena* Container, enum AST_NODE_TYPE NodeType)
{
	struct AST_Node* NewNode = MemArena_Alloc(Container, sizeof(struct AST_Node), alignof(struct AST_Node));
	ASSERT(NewNode != NULL);
	*NewNode = (const struct AST_Node){ 0 };

	NewNode->Type = NodeType;
	return NewNode;
}

static ui8 ParseBaseTypeSignature(struct ParserProcess* Parser, struct TypeBase* OutDatatypeDef)
{
	ui32 StartIndex = Parser->TokenIndex;

	// Zero out output immediately.
	memset(OutDatatypeDef, 0, sizeof(*OutDatatypeDef));

	struct Token* NextToken = Parser_PeekToken(Parser);
	if (NextToken == NULL)
	{
		goto PARSE_FAIL_EOF;
	}

	// Check that the first token can parse either into a standard type specifier or is a typedef alias identifier.
	if ((NextToken->Type != TOKEN_KEYWORD
		|| (!Keyword_IsPrimitiveType(NextToken->Keyword)
			&& !Keyword_IsTypeSpecifier(NextToken->Keyword)
			&& NextToken->Keyword != KEYWORD_STRUCT
			&& NextToken->Keyword != KEYWORD_UNION
			&& NextToken->Keyword != KEYWORD_ENUM))
		&& NextToken->Type != TOKEN_IDENTIFIER)
	{
		// Not a type. Can be interpreted as default type (int32) instead from the call site.
		goto PARSE_FAIL;
	PARSE_FAIL_EOF:
		Parser_Error(Parser, Parser_GetLastTokenBufferLoc(Parser), "Unexpected EOF when parsing data type.");
	PARSE_FAIL:
		Parser->TokenIndex = StartIndex;
		memset(OutDatatypeDef, 0, sizeof(*OutDatatypeDef));
		return 0;
	}

	// Check that, in the specific case where the first token is an identifier, that it is followed by a whitespace, indicating that it is indeed a type name.
	// If it doesn't have a whitespace afterwards then it is likely a variable or function name.
	if (NextToken->Type == TOKEN_IDENTIFIER && !NextToken->PrecedesWhitespace)
	{
		goto PARSE_FAIL;
	}

	enum TYPE_SIG_FLAGS Flags = 0;

	// Perform various flag checks. TODO: Make it so those keywords can be put in any order.

	// Check for static-ness.
	if (NextToken->Keyword == KEYWORD_STATIC)
	{
		Flags |= TYPE_IS_STATIC;
		NextToken = (Parser_ConsumeToken(Parser), Parser_PeekToken(Parser)); // Consume "static"
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
	}

	// Check for extern.
	if (NextToken->Keyword == KEYWORD_EXTERN)
	{
		Flags |= TYPE_IS_EXTERN;
		NextToken = (Parser_ConsumeToken(Parser), Parser_PeekToken(Parser)); // Consume "static"
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
	}

	// Check for const-ness.
	if (NextToken->Keyword == KEYWORD_CONST)
	{
		Flags |= TYPE_IS_CONST;
		NextToken = (Parser_ConsumeToken(Parser), Parser_PeekToken(Parser)); // Consume "const"
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
	}

	// Determine volatility.
	if (NextToken->Keyword == KEYWORD_VOLATILE)
	{
		Flags |= TYPE_IS_VOLATILE;
		NextToken = (Parser_ConsumeToken(Parser), Parser_PeekToken(Parser)); // Consume "volatile"
		if (NextToken == NULL)
		{
			goto PARSE_FAIL_EOF;
		}
	}

	// Handle type aliases (must bind to a typedef at Validation time).
	if (NextToken->Type == TOKEN_IDENTIFIER)
	{
		OutDatatypeDef->Type = DATATYPE_USER_DEFINED;
		OutDatatypeDef->Flags = Flags;
		OutDatatypeDef->TypeName = String_Copy_ANSI(NextToken->Identifier);

		Parser_ConsumeToken(Parser); // Consume identifier.
		return 1;
	}

	// Handle structured / enumerated types...
	if (NextToken->Keyword == KEYWORD_STRUCT)
	{
		Flags |= TYPE_IS_STRUCTURED;
		Flags &= ~TYPE_IS_ENUM_OR_UNION;

		OutDatatypeDef->Type = DATATYPE_USER_DEFINED;
		NextToken = (Parser_ConsumeToken(Parser), Parser_PeekToken(Parser)); // Consume "struct"
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
	}
	else if (NextToken->Keyword == KEYWORD_UNION)
	{
		Flags |= TYPE_IS_STRUCTURED | TYPE_IS_ENUM_OR_UNION;

		OutDatatypeDef->Type = DATATYPE_USER_DEFINED;
		NextToken = (Parser_ConsumeToken(Parser), Parser_PeekToken(Parser)); // Consume "struct"
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
	}
	else if (NextToken->Keyword == KEYWORD_ENUM)
	{
		Flags &= ~TYPE_IS_STRUCTURED;
		Flags |= TYPE_IS_ENUM_OR_UNION;

		OutDatatypeDef->Type = DATATYPE_USER_DEFINED;
		NextToken = (Parser_ConsumeToken(Parser), Parser_PeekToken(Parser)); // Consume "struct"
		if (NextToken == NULL) goto PARSE_FAIL_EOF;
	}

	// Determine signage.
	Flags |= TYPE_IS_UNSIGNED * (NextToken->Keyword == KEYWORD_UNSIGNED);
	ui8 SignKeywordPresent = 0;
	if (NextToken->Keyword == KEYWORD_SIGNED
		|| NextToken->Keyword == KEYWORD_UNSIGNED)
	{
		if (Flags & (TYPE_IS_STRUCTURED | TYPE_IS_ENUM_OR_UNION))
		{
			Parser_Error(Parser, NextToken->BufferLocation, "Invalid type specifier combination.");
			goto PARSE_FAIL;
		}

		SignKeywordPresent = 1;
		NextToken = (Parser_ConsumeToken(Parser), Parser_PeekToken(Parser)); // Consume signed / unsigned.
		if (NextToken == NULL)
		{
			goto PARSE_FAIL_EOF;
		}

		// If signage keyword is present and next token isn't a primitive type, then the signage alone represents a 32 bits integer.
		if (NextToken->Type != TOKEN_KEYWORD || !Keyword_IsPrimitiveType(NextToken->Keyword))
		{
			*OutDatatypeDef = GetPrimitiveTypeBase_Int32();
		}
	}

	// Next determine size and broad type.
	if (NextToken->Type == TOKEN_KEYWORD)
	{
		if (Flags & (TYPE_IS_STRUCTURED | TYPE_IS_ENUM_OR_UNION))
		{
			Parser_Error(Parser, NextToken->BufferLocation, "Invalid type specifier combination.");
			goto PARSE_FAIL;
		}

		switch (NextToken->Keyword)
		{
		case KEYWORD_VOID:
			if (SignKeywordPresent)
			{
				Parser_Error(Parser, NextToken->BufferLocation, "Invalid type specifier combination.");
				goto PARSE_FAIL;
			}

			*OutDatatypeDef = GetPrimitiveTypeBase_Void();
			break;
		case KEYWORD_CHAR:
			*OutDatatypeDef = GetPrimitiveTypeBase_Char();
			break;
		case KEYWORD_SHORT:
			*OutDatatypeDef = GetPrimitiveTypeBase_Short();
			break;
		case KEYWORD_INT:
			*OutDatatypeDef = GetPrimitiveTypeBase_Int32();
			break;
		case KEYWORD_LONG:
			*OutDatatypeDef = GetPrimitiveTypeBase_Int64();
			break;
		case KEYWORD_FLOAT:
			if (SignKeywordPresent)
			{
				Parser_Error(Parser, NextToken->BufferLocation, "Invalid type specifier combination.");
				goto PARSE_FAIL;
			}
			*OutDatatypeDef = GetPrimitiveTypeBase_Float();
			break;
		case KEYWORD_DOUBLE:
			if (SignKeywordPresent)
			{
				Parser_Error(Parser, NextToken->BufferLocation, "Invalid type specifier combination.");
				goto PARSE_FAIL;
			}
			*OutDatatypeDef = GetPrimitiveTypeBase_Double();
			break;
		default:
			Parser_Error(Parser, NextToken->BufferLocation, "Unexpected keyword.");
			goto PARSE_FAIL;
		}

		NextToken = (Parser_ConsumeToken(Parser), Parser_PeekToken(Parser)); // Consume type keyword.
		if (NextToken == NULL)
		{
			goto PARSE_FAIL_EOF;
		}

		// Specifically in the case of LONG, move it back to 32 bits if only a single long keyword is present.
		if (OutDatatypeDef->Type == DATATYPE_INT64)
		{
			if (NextToken->Type != TOKEN_KEYWORD || NextToken->Keyword != KEYWORD_LONG)
			{
				// Retrograde back to INT32. TODO: Handle long double.
				*OutDatatypeDef = GetPrimitiveTypeBase_Int32();
			}
			else
			{
				NextToken = (Parser_ConsumeToken(Parser), Parser_PeekToken(Parser)); // Consume second "long".
			}
		}
	}
	else if (Flags & (TYPE_IS_STRUCTURED | TYPE_IS_ENUM_OR_UNION))
	{
		if (NextToken->Type == TOKEN_IDENTIFIER)
		{
			OutDatatypeDef->TypeName = String_Copy_ANSI(NextToken->Identifier);
			NextToken = Parser_ConsumeToken(Parser), Parser_PeekToken(Parser); // Consume user defined type identifier.
		}
		else
		{
			// Generate a procedural name for the type.
			if (Flags & TYPE_IS_STRUCTURED)
			{
				if (Flags & TYPE_IS_ENUM_OR_UNION)
					OutDatatypeDef->TypeName = String_CreateFormat_ANSI("ANON_UNION_LOC_%d", NextToken->BufferLocation);
				else
					OutDatatypeDef->TypeName = String_CreateFormat_ANSI("ANON_STRUCT_LOC_%d", NextToken->BufferLocation);
			}
			else
			{
				OutDatatypeDef->TypeName = String_CreateFormat_ANSI("ANON_ENUM_LOC_%d", NextToken->BufferLocation);
			}
		}
	}
	else
	{
		Parser_Error(Parser, NextToken->BufferLocation, "Missing type specifier.");
		goto PARSE_FAIL;
	}

	// Apply flags and return.
	OutDatatypeDef->Flags = Flags;

PARSE_SUCCESS:
	return 1;
}

void Parser_Error(struct ParserProcess* Parser, ui32 BufferLoc, const char* Format, ...)
{
	if (Parser->HasError) return; // Only keep most specific error.

	Parser->HasError = 1;
	Parser->Error.Location = BufferLoc;

	va_list args;
	va_start(args, Format);
	Parser->Error.Message = String_CreateFormatV_ANSI(Format, args);
	va_end(args);
}

// Main Parser Process function. Turns the SourceTokens vector within the Process into a set of Abstract Syntax Trees (ASTs) whose roots will be put
// in the RootNodes vector in the Process.
void Parser_Run(struct ParserProcess* Parser)
{
	ASSERT(Parser->SourceTokens != NULL);

	struct AST_RootNode* PrevNode = NULL;
	while (Parser_PeekToken(Parser) != NULL)
	{
		// Check if this "line" of objects is starting with a typedef keyword, in which case all produced objects will be typedefs.
		// This forbids any initializer but does allow structure / enum definitions.

		// Create new child arena for each iteration.
		struct MemArena IterationMemory = MemArena_CreateChild(Parser->Memory, sizeof(struct AST_Node));

		ui8 IsTypedef = 0;
		if (Token_IsKeyword(Parser_PeekToken(Parser), KEYWORD_TYPEDEF))
		{
			IsTypedef = 1;
			Parser_ConsumeToken(Parser); // Consume 'typedef'.
			if (Parser_PeekToken(Parser) == NULL) break;
		}

		// Parse next set of objects from a base type.
		struct TypeBase BaseType = { 0 };
		if (!ParseBaseTypeSignature(Parser, &BaseType))
		{
			Parser_Error(Parser, Parser_PeekToken(Parser)->BufferLocation, "Expected type specifier.");
			break;
		}
		struct AST_Node* NewRootNode = ParseNextObject(Parser, &IterationMemory, IsTypedef, &BaseType);
		if (NewRootNode == NULL)
		{
			Parser_Error(Parser, Parser_PeekToken(Parser)->BufferLocation, "Expected declaration.");
			break;
		}

		struct AST_RootNode* NewRootEntry = MemArena_Alloc(&IterationMemory, sizeof(struct AST_RootNode), 
			alignof(struct AST_RootNode));
		*NewRootEntry = (const struct AST_RootNode){ 0 };

		NewRootEntry->Node = NewRootNode;
		if (PrevNode != NULL)
		{
			PrevNode->Next = NewRootEntry;
			PrevNode = NewRootEntry;
		}
		else
		{
			PrevNode = NewRootEntry;
			Parser->FirstRootNode = NewRootEntry;
		}

		// Stop parsing process on error.
		if (Parser->HasError)
		{
			Parser_Error(Parser, Parser_PeekToken(Parser)->BufferLocation, "Expected variable, function or type declaration.");
			break;
		}
	}
}
