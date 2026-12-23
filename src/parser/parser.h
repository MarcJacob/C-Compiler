// Core Symbols for Parser stage.

#ifndef PARSER_INCLUDED
#define PARSER_INCLUDED

#include "compiler/abstract_syntax_trees.h"
#include "compiler/expressions.h"

// Top-level nodes of the parser process.
struct AST_RootNode
{
	struct AST_Node* Node;
	struct AST_RootNode* Next;
};

// Main orchestration structure, passed to most parser functions to provide "global" functionality such as error reporting.
struct ParserProcess
{
	// Input
	struct Vector* SourceTokens; // Vector type = struct Token
	ui32 TokenIndex; // Index of next token to be read.

	struct MemArena* Memory; // Working memory provided to the process.

	// Output
	struct AST_RootNode* FirstRootNode; // First parsed root node. The rest are stored in a linked list format.

	ui8 HasError; // Whether the Parser is currently in an error state.
	struct
	{
		ui32 Location; // Index of character where error happened, if applicable.
		struct String_ANSI Message;
	} Error;
};

// Sets the HasError flag on the Parser process and fills in the error message.
// From there on the Parser Process should finish as soon as possible.
void Parser_Error(struct ParserProcess* Parser, ui32 BufferLoc, const char* MsgFormat, ...);

struct Token* Parser_PeekToken(struct ParserProcess* Parser);
struct Token* Parser_ConsumeToken(struct ParserProcess* Parser);
ui32 Parser_GetLastTokenBufferLoc(struct ParserProcess* Parser);

// Allocates new AST Node from the passed container Vector with the given type and returns a pointer to it.
struct AST_Node* AllocASTNode(struct MemArena* TargetMemory, enum AST_NODE_TYPE NodeType);

// Prints every root AST node tree held by the Parser process to stdout, using indentation to represent node hierarchy.
void Parser_PrintTree(struct ParserProcess* Parser);

// Attempts to parse the "base" of a TypeSignature with the next few tokens.
// The "base" of a type signature contains its raw "direct" data type, with no pointer levels or array sizes which can only be completed
// when parsing an associated object.
static ui8 ParseBaseTypeSignature(struct ParserProcess* Parser, struct TypeBase* OutDatatypeDef);

// Parses an expression tree.
// If NULL is returned, then the parser has encountered an error. When no expression can be parsed until next end character,
// will return NOP expression.
// ConsumeStopCharacter determines whether the end token is consumed (comma, semicolon, closing parenthesis...).
struct Expression* ParseRootExpression(struct ParserProcess* Parser, struct MemArena* TargetMemory, ui8 ConsumeStopChar);

// Parses an expression node containing all operations and sub-expressions between current token and the next instance of the specified end symbol.
// If NULL is returned, then the parser has encountered an error.
// ConsumeStopCharacter determines whether the end token is consumed (comma, semicolon, closing parenthesis...).
struct AST_Node* ParseExpressionASTNode(struct ParserProcess* Parser, struct MemArena* TargetMemory, ui8 ConsumeStopCharacter);

// Specialized parser specifically made to parse an array access operator expressionable (missing its left operand).
// Expects the first token to be an opening bracket. Stops at the first corresponding closing bracket found and consumes it.
// The resulting operator expression node will require a left operand as the thing being array-accessed.
struct Expression* ParseExpressionable_ArrayAccess(struct ParserProcess* Parser, struct MemArena* TargetMemory);

// Root statement parsing function, used when parsing a function definition.
struct AST_Node* ParseBlockStatementNode(struct ParserProcess* Parser, struct MemArena* TargetMemory);
struct AST_Node* ParseControlStatementNode(struct ParserProcess* Parser, struct MemArena* TargetMemory);

// Gathers all statement nodes directly or indirectly contained inside the given root statement node into the provided Out vector.
void GetAllStatements(struct AST_Node* RootStatement, struct Vector* Out);

// Parses a single variable or function object node of the given return type. 
// The allowed initializers type parameters allow triggering an error when encountering a disallowed type.
struct AST_Node* ParseObject_VarFunc(struct ParserProcess* Parser, struct MemArena* TargetMemory,
	struct TypeBase* TypeSignature, ui8 AllowEmpty, ui8 AllowInitializer, ui8 AllowBitCount);

// Main parsing function, used to parse the start of ASTs and Object Declaration statements inside functions.
// Parses a single object expecting to reach a "break" token, usually a semicolon or comma.
// Returns the parsed object node if successful.
struct AST_Node* ParseNextObject(struct ParserProcess* Parser, struct MemArena* TargetMemory,
	ui8 IsTypedef, struct TypeBase* BaseType);

#endif // PARSER_INCLUDED
