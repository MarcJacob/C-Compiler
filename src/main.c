#include "core.h"
#include "string_ansi.h"
#include "vector.h"
#include "memory.h"

// Include compiler implementation.
#include "compiler.c"

int main(int argc, char** argv)
{
	// Allocate main program memory from system.
	struct MemArena ROOT_MEM = MemArena_CreateRootArena(4 * 1024 * 1024);

	// @TODO(Marc): Have the CharBuffer system also use memory arenas.
	struct CharBuffer_ANSI SourceCodeBuffer = LoadFileToBuffer_ANSI("../tests/Test_HelloWorld.c");

	struct CompilerProcess Compiler = { 0 };
	Compiler.InputFiles = Vector_Create(&ROOT_MEM, struct CharBuffer_ANSI*, 4);
	Vector_Push(Compiler.InputFiles, struct CharBuffer_ANSI*, &SourceCodeBuffer);

	Compiler.Memory = &ROOT_MEM;

	Compiler_Run(&Compiler);

	// Catch and log error if any.
	if (Compiler.ErrorCode_Global != COMPILER_SUCCESS)
	{
		printf("Compilation failed.\n%s\n", Compiler.ErrorMsg.Str);
		return Compiler.ErrorCode_Global;
	}

	return COMPILER_SUCCESS;
}
