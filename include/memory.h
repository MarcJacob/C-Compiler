// Declaration file for shared memory management symbols.

#include "core.h"

// Simple scoped linear / stack allocator.
// Memory can only be freed all at once, and currently has a fixed maximum size. 
// For granular allocation / deallocation, a parent-child system exists 
// where a child arena can be created taking up some memory from the parent,
// and either conserve it or "fail" and have the parent deallocate it and have it ready for another child or itself.
struct MemArena
{
	ui64 Size_Total;		// Total allocatable size.
	ui64 Size_Allocated;	// Number of allocated bytes.

	ui8* MemoryStart;

	MemArena* Parent;		// If set, this arena manages a sub-set of the parent's memory instead of its own.
							// Freeing a memory arena with a parent is the only way to free part of an arena's memory.

	// Allocates memory of the specified size and alignment.
	inline ui8* Alloc(ui64 Size, ui32 Align)
	{
		ASSERT_MSG(MemoryStart != nullptr, "Attempted to allocate memory from invalid arena.");

		ui8* AllocStart = MemoryStart + Size_Allocated;
		
		// Pad start of allocation to bring it to alignment.
		ui64 AllocOffset = (ui64)AllocStart;
		ui64 Pad = (Align - AllocOffset % Align) % Align;
		AllocOffset += Pad;
		Size += Pad;

		ASSERT_MSG(Size_Total >= Size_Allocated + Size, "Out of memory on arena.");
		Size_Allocated += Size;

		// Return start of usable memory.
		return AllocStart + Pad;
	}

	// Allocates aligned memory of the size necessary to hold
	// the specified number of items of the specified type.
	template<typename ItemType>
	static inline ItemType* Alloc(ui64 ItemCount)
	{
		return (ItemType*)(Alloc(ItemCount * sizeof(ItemType), alignof(ItemType)));
	}
};

// Creates a "root" arena, with a system-allocated initial pool.
// @TODO(Marc): Virtual memory support. Arena allocates a range of adresses then uses
// the Windows memory mapping system.
static inline MemArena MemArena_CreateRootArena(ui64 StartSize)
{
	MemArena NewArena = {};

	// Allocate straight from malloc for now, until the @TODO above is worked on.
	NewArena.MemoryStart = malloc(StartSize);
	ASSERT(NewArena.MemoryStart != nullptr);

	NewArena.Size_Total = StartSize;

	return NewArena;
}

static inline MemArena MemArena_CreateChild(MemArena& Parent, ui64 StartSize)
{
	MemArena NewArena = {};

	// Allocate the required memory with no specific alignment from parent.
	NewArena.MemoryStart = Parent.Alloc(StartSize, 1);
	ASSERT(NewArena.MemoryStart != nullptr);

	NewArena.Size_Total = StartSize;
	NewArena.Parent = &Parent;

	return NewArena;
}

static inline void MemArena_Free(MemArena& Arena)
{
	if (Arena.Parent == nullptr)
	{
		// System free.
		free(Arena.MemoryStart);
	}
	else
	{
		// Free from parent.
		// Assert that the memory we're freeing is at the tip of the parent's allocation stack.
		ui8* ParentTip = Arena.Parent->MemoryStart + Arena.Parent->Size_Allocated;
		ui8* ChildTip = Arena.MemoryStart + Arena.Size_Total;
		ASSERT_MSG(ParentTip == ChildTip, "Freed child arena must be the parent's latest allocation !");

		Arena.Parent->Size_Allocated -= Arena.Size_Total;
	}

	// Invalidate freed arena.
	Arena = {};
}