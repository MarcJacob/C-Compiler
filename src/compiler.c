// Main compiler orchestration implementation file.

#include "compiler.h"

// Include stage implementations. This also of course includes the stages' specific symbols which is intended.
#include "tokenizer/tokenizer.c"
#include "parser/parser.c"
//#include "integrator/integrator.c"
// ...

void Compiler_Run(struct CompilerProcess* Compiler)
{
	ASSERT(Compiler != NULL);

	if (Compiler->InputFiles.Size == 0)
	{
		// No inputs. Return immediately with a general error message.
		Compiler->ErrorCode_Global = COMPILER_GENERAL_ERROR;
		Compiler->ErrorMsg = String_Create_ANSI("No input files specified.");
		return;
	}

	// TODO: Support using more input files.

	// Stage 1 - Tokenization.
	struct Vector Tokens = {0};
	{
		struct CharBuffer_ANSI* SourceBuffer = Vector_GetValueAt(Compiler->InputFiles, struct CharBuffer_ANSI*, 0);

		struct TokenizerProcess Tokenizer = { 0 };
		struct MemArena TokenizerMemory = MemArena_CreateChild(Compiler->Memory, 1024);
		Tokenizer.SourceBuffer = SourceBuffer;
		Tokenizer.Memory = &TokenizerMemory;

		Tokenizer_Run(&Tokenizer);

		// Handle Tokenizer Error if any.
		if (Tokenizer.HasError)
		{
			Compiler->ErrorCode_Global = COMPILER_TOKENIZER_STAGE_ERROR;

			// TODO: Figure out line & col of error instead of raw buffer location + pass filenames to compiler instead of just the source buffers themselves.
			Compiler->ErrorMsg = String_CreateFormat_ANSI("TOKENIZER ERROR (%s, Loc = %d) > %s", "<SRC FILENAME>", Tokenizer.Error.Location, Tokenizer.Error.Message.Str);
			return;
		}

		Tokenizer_PrintTokens(&Tokenizer);
		Tokens = Tokenizer.Tokens;
	}

#if 1 // PARSING ENABLED

	// Stage 2 - Parsing.
	{
		struct ParserProcess Parser = { 0 };
		struct MemArena ParserMemory = MemArena_CreateChild(Compiler->Memory, 1024);
		Parser.SourceTokens = &Tokens;
		Parser.Memory = &ParserMemory;

		Parser_Run(&Parser);

		// Handle error, if any.
		if (Parser.HasError)
		{
			Compiler->ErrorCode_Global = COMPILER_PARSER_STAGE_ERROR;

			// TODO: Figure out line & col of error instead of raw buffer location + pass filenames to compiler instead of just the source buffers themselves.
			Compiler->ErrorMsg = String_CreateFormat_ANSI("PARSER ERROR (%s, Loc = %d) > %s", "<SRC FILENAME>", Parser.Error.Location, Parser.Error.Message.Str);
			return;
		}
		
		Parser_PrintTree(&Parser);
	}

#if 0 // INTEGRATION ENABLED

	// Stage 3 - Integration.
	struct IntegratedProgramTree ProgramTree = { 0 };
	{
		struct IntegratorProcess Integrator = { 0 };
		Integrator.ASTRootNodes = &ParsedTreeRoots;
		Integrator.ProgramTree = &ProgramTree;

		Integrator_Run(&Integrator);

		// Handle error, if any.
		if (Integrator.HasError)
		{
			Compiler->ErrorCode_Global = COMPILER_INTEGRATOR_STAGE_ERROR;

			// TODO: Figure out line & col of error instead of raw buffer location + pass filenames to compiler instead of just the source buffers themselves.
			Compiler->ErrorMsg = String_CreateFormat_ANSI("INTEGRATOR ERROR (%s, Loc = %d) > %s", "<SRC FILENAME>", Integrator.Error.Location, Integrator.Error.Message.Str);
			Integrator_PrintTree(&Integrator); // TEMP Still print tree as it currently exists until all symbol types are supported.
			return;
		}
		else
		{
			Integrator_PrintTree(&Integrator);
		}

	}

#endif // INTEGRATION ENABLED

#endif // PARSING ENABLED

}
