// Declaration file for shared memory management symbols.

#ifndef MEMORY_INCLUDED
#define MEMORY_INCLUDED

#include "core.h"

#define alignof(type) (offsetof(struct { char _pad; type foo; }, foo))

// Simple scoped linear / stack allocator.
// Memory can only be freed all at once, and currently has a fixed maximum size when "root" (directly allocating system memory).
// For granular allocation / deallocation, a parent-child system is provided, 
// where a child arena can be created taking up some memory from the parent,
// and either conserve it or "fail" and have the parent deallocate it and have it ready for another child or itself.
struct MemArena
{
	ui64 Size_Total;		// Total allocatable size.
	ui64 Size_Allocated;	// Number of allocated bytes.

	ui8* MemoryStart;

	struct MemArena* Parent;	// If set, this arena manages a sub-set of the parent's memory instead of its own.
								// Freeing a memory arena with a parent is the only way to free part of an arena's memory.
};

void* MemArena_Alloc(struct MemArena* Arena, ui64 Size, ui32 Align);

// Grows the capacity of the specified arena by Growth.
// Called automatically when attempting to allocate from a child arena that's out of capacity.
// Asserts that the arena is non-root, and located at the tip of its parent !
// Also asserts that there's enough memory in the parent. If you want to handle lack of memory more graciously,
// check manually first.
static inline void MemArena_Grow(struct MemArena* Arena, ui64 Growth)
{
	// Check that the arena is not root.
	// @NOTE(Marc): To guarantee pointer stability in the entire arena system, I do not want to open
	// the can of worms of re-allocating in a bigger system memory chunk and somehow handling that there.
	// Instead the system can later be improved so that arenas can spread over multiple blocks.
	// But I don't anticipate this will ever be necessary for this project.
	ASSERT_MSG(Arena->Parent != NULL, "Can only grow child arena !");

	ui8* ParentTip = Arena->Parent->MemoryStart + Arena->Parent->Size_Allocated;
	ui8* ChildTip = Arena->MemoryStart + Arena->Size_Total;
	ASSERT_MSG(ParentTip == ChildTip, "Grown child arena must be the parent's latest allocation !");

	void* ExtendedMem = MemArena_Alloc(Arena->Parent, Growth, 1);
	Arena->Size_Total += Growth;
}

// Allocates memory of the specified size and alignment.
// Will assert if capacity is insufficient and arena can't be grown !
// If you want to handle lack of memory graciously, check available memory manually.
static inline void* MemArena_Alloc(struct MemArena* Arena, ui64 Size, ui32 Align)
{
	ASSERT_MSG(Arena != NULL && Arena->MemoryStart != NULL, "Attempted to allocate memory from invalid arena.");

	ui8* AllocStart = Arena->MemoryStart + Arena->Size_Allocated;

	// Pad start of allocation to bring it to alignment.
	ui64 AllocOffset = (ui64)AllocStart;
	ui64 Pad = (Align - AllocOffset % Align) % Align;
	AllocOffset += Pad;
	Size += Pad;

	ui8 HasCapacity = Arena->Size_Total >= Arena->Size_Allocated + Size;

	// If root arena, we can't grow yet so assert if capacity is insufficient.
	if (Arena->Parent == NULL)
	{
		ASSERT_MSG(HasCapacity, "Out of memory on root arena.");
	}
	// If child arena, grow to fit if needed.
	else if (!HasCapacity)
	{
		MemArena_Grow(Arena, Arena->Size_Allocated + Size - Arena->Size_Total);
	}
	
	Arena->Size_Allocated += Size;

	// Return start of usable memory.
	return AllocStart + Pad;
}

// Creates a "root" arena, with a system-allocated initial pool.
// @TODO(Marc): Virtual memory support. Arena allocates a range of adresses then uses
// the Windows memory mapping system.
static inline struct MemArena MemArena_CreateRootArena(ui64 StartSize)
{
	struct MemArena NewArena = {};

	// Allocate straight from malloc for now, until the @TODO above is worked on.
	NewArena.MemoryStart = malloc(StartSize);
	ASSERT(NewArena.MemoryStart != NULL);

	NewArena.Size_Total = StartSize;

	return NewArena;
}

static inline struct MemArena MemArena_CreateChild(struct MemArena* Parent, ui64 StartSize)
{
	struct MemArena NewArena = {};

	// Allocate the required memory with no specific alignment from parent.
	NewArena.MemoryStart = (ui8*)MemArena_Alloc(Parent, StartSize, 1);
	ASSERT(NewArena.MemoryStart != NULL);

	NewArena.Size_Total = StartSize;
	NewArena.Parent = Parent;

	return NewArena;
}

static inline void MemArena_Free(struct MemArena* Arena)
{
	if (Arena->Parent == NULL)
	{
		// System free.
		free(Arena->MemoryStart);
	}
	else
	{
		// Free from parent.
		// Assert that the memory we're freeing is at the tip of the parent's allocation stack.
		ui8* ParentTip = Arena->Parent->MemoryStart + Arena->Parent->Size_Allocated;
		ui8* ChildTip = Arena->MemoryStart + Arena->Size_Total;
		ASSERT_MSG(ParentTip == ChildTip, "Freed child arena must be the parent's latest allocation !");

		Arena->Parent->Size_Allocated -= Arena->Size_Total;
	}

	// Invalidate freed arena.
	memset(Arena, 0, sizeof(*Arena));
}

#endif // MEMORY_INCLUDED
