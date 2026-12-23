// Simple generic vector library with macros for eased typed initialization & access.

#ifndef VECTOR_INCLUDED
#define VECTOR_INCLUDED

#include "core.h"

#include "memory.h"

// Wrapper around a memory arena for easier (de)allocation of typed items.
struct Vector
{
	ui64 Size;

	ui64 _Capacity;
	ui8* _Mem;
	struct MemArena _MemoryProvider; // Wrapped child memory arena.

	ui16 _ItemSize;
	ui16 _ItemAlign;
};

// Returns whether the vector is currently the tip of its provider arena, allowing it to grow or shrink.
static inline ui8 Vector_IsArenaTip(struct Vector* Vec)
{
	ASSERT(Vec != NULL);
	ASSERT(Vec->_ItemSize > 0);

	return (Vec->_Mem + Vec->_Capacity) == (Vec->_Mem + Vec->_MemoryProvider.Size_Allocated);
}

// Changes capacity of a vector, growing itself within its memory providing arena.
// Can only be used if vector is the tip of its provider, meaning no other allocations happened on that memory arena tree
// since the allocation of this vector.
// Passing a value of 0 will trigger the vector's destruction (along with its managed child arena).
void Vector_SetCapacity(struct Vector* Vec, ui64 Capacity)
{
	ASSERT(Vec != NULL);
	ASSERT(Vec->_ItemSize > 0);
	ASSERT(Vector_IsArenaTip(Vec));

	if (Capacity == 0)
	{
		// Empty out vector and destroy memory provider.
		MemArena_Free(&Vec->_MemoryProvider);
		Vec->Size = 0;
		Vec->_Capacity = 0;
		Vec->_Mem = NULL;
	}
	else if (Vec->_Capacity > Capacity)
	{
		// Allocate more memory from provider.
		MemArena_Alloc(&Vec->_MemoryProvider, (Vec->_Capacity - Capacity) * Vec->_ItemSize, Vec->_ItemAlign);
	}
	else
	{
		// If capacity lowers or remains the same, do nothing in particular.
		// @TODO(Marc): It may be useful to explicitly decrease the size of the provider arena if ever we get
		// too much wasted memory. But I don't anticipate this will happen because we tend to grow usage item-by-item
		// and either get rid of everything in failure cases, or keep everything.
	}

	Vec->_Capacity = Capacity;
	Vec->Size = Vec->Size > Vec->_Capacity ? Vec->_Capacity : Vec->Size;
}

// Creates a new vector with the provided start capacity and item size.
// Must use a provider arena and give non-zero start capacity, item size and alignment !
struct Vector Vector_New(struct MemArena* MemProvider, ui64 StartCapacity, ui16 ItemSize, ui16 ItemAlign)
{
	ASSERT(MemProvider != NULL);
	ASSERT(ItemSize > 0);
	ASSERT(ItemAlign > 0);
	ASSERT(StartCapacity > 0);

	struct Vector NewVec = { 0 };
	NewVec._ItemSize = ItemSize;
	NewVec._ItemAlign = ItemAlign;
	NewVec._MemoryProvider = MemArena_CreateChild(MemProvider, StartCapacity);

	NewVec._Mem = MemArena_Alloc(&NewVec._MemoryProvider, StartCapacity * ItemSize, ItemAlign);
	NewVec._Capacity = StartCapacity;
	NewVec.Size = 0;

	return NewVec;
}

// Clears passed vector completely, freeing its memory.
// After calling this the Vector structure becomes invalid and must be discarded.
void Vector_Destroy(struct Vector* Vec)
{
	ASSERT(Vec != NULL);
	Vector_SetCapacity(Vec, 0);
}

// Returns pointer to element at provided index in the vector.
void* Vector_GetPtr(const struct Vector* Vec, ui64 Index)
{
	ASSERT(Vec != NULL);
	ASSERT(Vec->Size > Index);

	return Vec->_Mem + Vec->_ItemSize * Index;
}

// Returns pointer to last element in the vector if any. Returns NULL otherwise.
void* Vector_GetLastPtr(const struct Vector* Vec)
{
	ASSERT(Vec != NULL);

	if (Vec->Size == 0) return NULL;
	return Vec->_Mem + Vec->_ItemSize * (Vec->Size - 1);
}

// Adds a new element to the tip of the vector. Re-allocates vector if necessary.
void Vector_PushPtr(struct Vector* Vec, void* NewItemPtr)
{
	ASSERT(Vec != NULL);

	if (Vec->Size >= Vec->_Capacity)
	{
		// Re-allocate vector, doubling its capacity.
		Vector_SetCapacity(Vec, max(1, Vec->_Capacity * 2));
	}

	// Add element by copying the new item ptr, assuming its actual size is correct.
	memcpy(Vec->_Mem + Vec->Size * Vec->_ItemSize, NewItemPtr, Vec->_ItemSize);
	Vec->Size++;
}

// Adds a new zeroed-out element to the tip of the vector. Re-allocates vector if necessary.
void Vector_PushZero(struct Vector* Vec)
{
	ASSERT(Vec != NULL);
	ASSERT(Vec->_ItemSize > 0);

	if (Vec->Size >= Vec->_Capacity)
	{
		// Re-allocate vector, doubling its capacity.
		Vector_SetCapacity(Vec, max(1, Vec->_Capacity * 2));
	}

	// Add element by copying the new item ptr, assuming its actual size is correct.
	memset(Vec->_Mem + Vec->Size * Vec->_ItemSize, 0, Vec->_ItemSize);
	Vec->Size++;
}

// Adds all the content inside the Src vector into the Dest vector.
// Both vectors must have the same item size.
void Vector_Append(struct Vector* Dest, const struct Vector* Src)
{
	ASSERT(Dest != NULL);
	ASSERT(Src != NULL);

	ui32 FreeSpace = Dest->_Capacity - Dest->Size;
	if (Src->Size > FreeSpace)
	{
		Vector_SetCapacity(Dest, Dest->Size + Src->Size);
	}

	memcpy(Dest->_Mem + Dest->Size * Dest->_ItemSize, Src->_Mem, Src->Size * Src->_ItemSize);
	Dest->Size += Src->Size;
}

// Removes the last element of the vector.
void Vector_Pop(struct Vector* Vec)
{
	ASSERT(Vec != NULL);
	ASSERT(Vec->_Mem != NULL);
	ASSERT(Vec->Size > 0);

	// Just decrement size and pretend the popped item doesn't exist anymore.
	Vec->Size--;
}

// Creates a new vector from the provided source vector, performing a shallow copy.
struct Vector Vector_Copy(const struct Vector* Src)
{
	ASSERT(Src != NULL);

	struct Vector NewVec = { 0 };
	NewVec._ItemSize = Src->_ItemSize;

	Vector_Append(&NewVec, Src);
	return NewVec;
}

#define Vector_Create(Arena, Type, StartCapacity) (Vector_New((Arena), (StartCapacity), sizeof(Type), alignof(Type)))

#define Vector_GetValueAt(Vec, Type, Index) (*(Type*)Vector_GetPtr(&(Vec), (Index)))
#define Vector_GetPtrAt(Vec, Type, Index) ((Type*)Vector_GetPtr(&(Vec), (Index)))

#define Vector_Push(Vec, Type, Val) {	\
		Type ValWrap = (Val);					\
		Vector_PushPtr(&(Vec), &ValWrap);		\
	}

#define Vector_PopVal(Vec, Type, Dest) {			\
		ASSERT((Vec)._ItemSize > 0);					\
		*Dest = *(Type*)Vector_GetLastPtr(&(Vec));	\
		Vector_Pop(&(Vec));							\
	}
	
#endif // VECTOR_INCLUDED
