/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: Memory.h
//-----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C); 2001 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
// Project:    RTS3
//
// File name:  Memory.h
//
// Created:    Steven Johnson, August 2001
//
// Desc:       Memory manager
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

#pragma once

// Turn off memory pool checkpointing for now.
#ifndef DISABLE_MEMORYPOOL_CHECKPOINTING
	#define DISABLE_MEMORYPOOL_CHECKPOINTING 1
#endif

#if defined(RTS_DEBUG) && !defined(MEMORYPOOL_DEBUG_CUSTOM_NEW) && !defined(DISABLE_MEMORYPOOL_DEBUG_CUSTOM_NEW)
	#define MEMORYPOOL_DEBUG_CUSTOM_NEW
#endif

//#if defined(RTS_DEBUG) && !defined(MEMORYPOOL_DEBUG) && !defined(DISABLE_MEMORYPOOL_DEBUG)
#if defined(RTS_DEBUG) && !defined(MEMORYPOOL_DEBUG) && !defined(DISABLE_MEMORYPOOL_DEBUG)
	#define MEMORYPOOL_DEBUG
#endif

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////

#include <new.h>
#include <Utility/stdio_adapter.h>
#ifdef MEMORYPOOL_OVERRIDE_MALLOC
	#include <malloc.h>
#endif

// USER INCLUDES //////////////////////////////////////////////////////////////

#include "Common/Debug.h"
#include "Common/Errors.h"
#include "Common/cse_memory.h"

// MACROS //////////////////////////////////////////////////////////////////

#ifdef MEMORYPOOL_DEBUG

	// by default, enable free-block-retention for checkpointing in debug mode
	#if !defined(DISABLE_MEMORYPOOL_CHECKPOINTING) || DISABLE_MEMORYPOOL_CHECKPOINTING == 0
		#define MEMORYPOOL_CHECKPOINTING
	#endif

	// by default, enable bounding walls in debug mode (unless we have specifically disabled them)
	#ifndef DISABLE_MEMORYPOOL_BOUNDINGWALL
		#define MEMORYPOOL_BOUNDINGWALL
	#endif

	#if !defined(MEMORYPOOL_STACKTRACE) && !defined(DISABLE_MEMORYPOOL_STACKTRACE)
		#define MEMORYPOOL_STACKTRACE
	#endif

	// flags for the memory-report options.
	enum
	{

#ifdef MEMORYPOOL_CHECKPOINTING
		// ------------------------------------------------------
		// you usually won't use the _REPORT bits directly; see below for more convenient combinations.

		// you must set at least one of the 'allocate' bits.
		_REPORT_CP_ALLOCATED_BEFORE			= 0x0001,
		_REPORT_CP_ALLOCATED_BETWEEN		= 0x0002,
		_REPORT_CP_ALLOCATED_DONTCARE		= (_REPORT_CP_ALLOCATED_BEFORE|_REPORT_CP_ALLOCATED_BETWEEN),

		// you must set at least one of the 'freed' bits.
		_REPORT_CP_FREED_BEFORE					= 0x0010,
		_REPORT_CP_FREED_BETWEEN				= 0x0020,
		_REPORT_CP_FREED_NEVER					= 0x0040,	// ie, still in existence
		_REPORT_CP_FREED_DONTCARE				= (_REPORT_CP_FREED_BEFORE|_REPORT_CP_FREED_BETWEEN|_REPORT_CP_FREED_NEVER),
		// ------------------------------------------------------
#endif // MEMORYPOOL_CHECKPOINTING

#ifdef MEMORYPOOL_CHECKPOINTING
		/** display the stacktrace for allocation location for all blocks found.
			this bit may be mixed-n-matched with any other flag.
		*/
		REPORT_CP_STACKTRACE		= 0x0100,
#endif

		/** display stats for each pool, in addition to each block.
			(this is useful for finding suitable allocation counts for the pools.)
			this bit may be mixed-n-matched with any other flag.
		*/
		REPORT_POOLINFO					= 0x0200,

		/** report on the overall memory situation (including all pools and dma's).
			this bit may be mixed-n-matched with any other flag.
		*/
		REPORT_FACTORYINFO			= 0x0400,

		/** report on pools that have overflowed their initial allocation.
			this bit may be mixed-n-matched with any other flag.
		*/
		REPORT_POOL_OVERFLOW		= 0x0800,

		/** simple-n-cheap leak checking */
		REPORT_SIMPLE_LEAKS			= 0x1000,

#ifdef MEMORYPOOL_CHECKPOINTING
		/** report on blocks that were allocated between the checkpoints.
		 (don't care if they were freed or not.)
		*/
		REPORT_CP_ALLOCATES	= (_REPORT_CP_ALLOCATED_BETWEEN | _REPORT_CP_FREED_DONTCARE),

		/** report on blocks that were freed between the checkpoints.
		 (don't care when they were allocated.)
		*/
		REPORT_CP_FREES			= (_REPORT_CP_ALLOCATED_DONTCARE | _REPORT_CP_FREED_BETWEEN),

		/** report on blocks that were allocated between the checkpoints, and still exist
		 (note that this reports *potential* leaks -- some such blocks may be desired)
		*/
		REPORT_CP_LEAKS			= (_REPORT_CP_ALLOCATED_BETWEEN | _REPORT_CP_FREED_NEVER),

		/** report on blocks that existed before checkpoint #1 and still exist now.
		*/
		REPORT_CP_LONGTERM		= (_REPORT_CP_ALLOCATED_BEFORE | _REPORT_CP_FREED_NEVER),

		/** report on blocks that were allocated-and-freed between the checkpoints.
		*/
		REPORT_CP_TRANSIENT		= (_REPORT_CP_ALLOCATED_BETWEEN | _REPORT_CP_FREED_BETWEEN),

		/** report on all blocks that currently exist
		*/
		REPORT_CP_EXISTING		= (_REPORT_CP_ALLOCATED_BEFORE | _REPORT_CP_ALLOCATED_BETWEEN | _REPORT_CP_FREED_NEVER),

		/** report on all blocks that have ever existed (!) (or at least, since the last call
			to debugResetCheckpoints)
		*/
		REPORT_CP_ALL					= (_REPORT_CP_ALLOCATED_DONTCARE | _REPORT_CP_FREED_DONTCARE)
#endif // MEMORYPOOL_CHECKPOINTING

	};

#endif // MEMORYPOOL_DEBUG

// TheSuperHackers @build xezon 30/03/2025 Define DISABLE_GAMEMEMORY to use a null implementations for Game Memory.
// Useful for address sanitizer checks and other investigations.
// Is included below the macros so that memory pool debug code can still be used.
#ifdef DISABLE_GAMEMEMORY
	#define INCLUDE_GAMEMEMORYNULL_INL 1
	#include "GameMemoryNull.inl"
	#undef INCLUDE_GAMEMEMORYNULL_INL
#else

#ifdef MEMORYPOOL_DEBUG

	#define DECLARE_LITERALSTRING_ARG1										const char * debugLiteralTagString
	#define PASS_LITERALSTRING_ARG1												debugLiteralTagString
	#define DECLARE_LITERALSTRING_ARG2										, const char * debugLiteralTagString
	#define PASS_LITERALSTRING_ARG2												, debugLiteralTagString

	#define MP_LOC_SUFFIX																/*" [" DEBUG_FILENLINE "]"*/

	#define allocateBlock(ARGLITERAL)										allocateBlockImplementation(ARGLITERAL MP_LOC_SUFFIX)
	#define allocateBlockDoNotZero(ARGLITERAL)					allocateBlockDoNotZeroImplementation(ARGLITERAL MP_LOC_SUFFIX)
	#define allocateBytes(ARGCOUNT,ARGLITERAL)					allocateBytesImplementation(ARGCOUNT, ARGLITERAL MP_LOC_SUFFIX)
	#define allocateBytesDoNotZero(ARGCOUNT,ARGLITERAL)	allocateBytesDoNotZeroImplementation(ARGCOUNT, ARGLITERAL MP_LOC_SUFFIX)
	#define newInstanceDesc(ARGCLASS,ARGLITERAL)				new(ARGCLASS::ARGCLASS##_GLUE_NOT_IMPLEMENTED, ARGLITERAL MP_LOC_SUFFIX) ARGCLASS
	#define newInstance(ARGCLASS)												new(ARGCLASS::ARGCLASS##_GLUE_NOT_IMPLEMENTED, __FILE__) ARGCLASS

#else

	#define DECLARE_LITERALSTRING_ARG1
	#define PASS_LITERALSTRING_ARG1
	#define DECLARE_LITERALSTRING_ARG2
	#define PASS_LITERALSTRING_ARG2

	#define allocateBlock(ARGLITERAL)										allocateBlockImplementation()
	#define allocateBlockDoNotZero(ARGLITERAL)					allocateBlockDoNotZeroImplementation()
	#define allocateBytes(ARGCOUNT,ARGLITERAL)					allocateBytesImplementation(ARGCOUNT)
	#define allocateBytesDoNotZero(ARGCOUNT,ARGLITERAL)	allocateBytesDoNotZeroImplementation(ARGCOUNT)
	#define newInstanceDesc(ARGCLASS,ARGLITERAL)				new(ARGCLASS::ARGCLASS##_GLUE_NOT_IMPLEMENTED) ARGCLASS
	#define newInstance(ARGCLASS)												new(ARGCLASS::ARGCLASS##_GLUE_NOT_IMPLEMENTED) ARGCLASS

#endif

// FORWARD REFERENCES /////////////////////////////////////////////////////////

class MemoryPool;
class MemoryPoolFactory;
class DynamicMemoryAllocator;

// TYPE DEFINES ///////////////////////////////////////////////////////////////

/*
	TheSuperHackers @refactor 2026-10-17 The memory pool subsystem lives behind Common/cse_memory.h.
	As of the C++ pool, the implementation is GgcMemory.cpp (one lock and one free list
	per pool). The classes below are thin, data-free views over those pools, so the
	engine keeps its old API:

	- A MemoryPool* is the Rust pool handle itself. MemoryPool objects are never
	  constructed in C++; only pointers handed out by the factory exist.
	- MemoryPoolFactory and DynamicMemoryAllocator are process-wide singletons with no
	  state of their own; TheMemoryPoolFactory and TheDynamicMemoryAllocator point at
	  static instances and are valid before main().
	- Allocation failure throws ERROR_OUT_OF_MEMORY, as before.
*/

// ----------------------------------------------------------------------------
/**
	Optional arguments for createMemoryPool(): pool name, block size, and the initial
	and overflow block counts.
*/
struct PoolInitRec
{
	const char *poolName;					///< name of the pool; by convention, "dmaPool_XXX" where XXX is allocationSize
	Int allocationSize;						///< size, in bytes, of the pool.
	Int initialAllocationCount;		///< initial number of blocks to allocate.
	Int overflowAllocationCount;	///< when the pool runs out of space, allocate more blocks in this increment
};

enum
{
	MAX_DYNAMICMEMORYALLOCATOR_SUBPOOLS = 8	///< The max number of subpools allowed in a DynamicMemoryAllocator
};

// ----------------------------------------------------------------------------
/**
	A MemoryPool hands out blocks of one fixed size. It starts with initialAllocationCount
	blocks and adds overflowAllocationCount more each time it runs out.
*/
class MemoryPool
{
private:
	const GgcPool *handle() const { return reinterpret_cast<const GgcPool *>(this); }

public:
	MemoryPool() = delete;
	MemoryPool(const MemoryPool &) = delete;
	MemoryPool &operator=(const MemoryPool &) = delete;

	/// allocate a block from this pool. (don't call directly; use allocateBlock() macro)
	void *allocateBlockImplementation(DECLARE_LITERALSTRING_ARG1)
	{
		void *p = cse_pool_alloc(handle(), 1);
		if (p == nullptr)
			throw ERROR_OUT_OF_MEMORY;
		return p;
	}

	/// same as allocateBlockImplementation, but memory returned is not zeroed
	void *allocateBlockDoNotZeroImplementation(DECLARE_LITERALSTRING_ARG1)
	{
		void *p = cse_pool_alloc(handle(), 0);
		if (p == nullptr)
			throw ERROR_OUT_OF_MEMORY;
		return p;
	}

	/// free the block. it is OK to pass null.
	void freeBlock(void *pMem) { cse_pool_free(handle(), pMem); }

	/// return the factory that created (and thus owns) this pool.
	MemoryPoolFactory *getOwningFactory();

	const char *getPoolName() const { return cse_pool_name(handle()); }
	Int getAllocationSize() const { return cse_pool_block_size(handle()); }
	Int getFreeBlockCount() const { GgcPoolStats s; cse_pool_stats(handle(), &s); return s.total - s.used; }
	Int getUsedBlockCount() const { return cse_pool_used(handle()); }
	Int getTotalBlockCount() const { GgcPoolStats s; cse_pool_stats(handle(), &s); return s.total; }
	Int getPeakBlockCount() const { GgcPoolStats s; cse_pool_stats(handle(), &s); return s.peak; }
	Int getInitialBlockCount() const { GgcPoolStats s; cse_pool_stats(handle(), &s); return s.initial; }
	Int getOverflowBlockCount() const { GgcPoolStats s; cse_pool_stats(handle(), &s); return s.overflow; }
	Int countBlobsInPool() const { GgcPoolStats s; cse_pool_stats(handle(), &s); return s.blobs; }

	/// if this pool has any empty blobs, return them to the system. returns the bytes released.
	Int releaseEmpties() { return cse_pool_release_empties(handle()); }

	/// destroy all blocks and blobs in this pool, then re-create the initial blob.
	void reset() { cse_pool_reset(handle()); }

	#ifdef MEMORYPOOL_DEBUG
		/// return true iff this block was allocated by this pool.
		Bool debugIsBlockInPool(void *pBlock) { return cse_pool_owns(handle(), pBlock) != 0; }
		const char *debugGetBlockTagString(void *pBlock) { return ""; }
		void debugMemoryVerifyPool() { }
		Int debugPoolReportLeaks(const char *owner);
		static void debugPoolInfoReport(MemoryPool *pool, FILE *fp = nullptr);
	#endif
	#ifdef MEMORYPOOL_CHECKPOINTING
		void debugResetCheckpoints() { }
	#endif
};

// ----------------------------------------------------------------------------
/**
	The DynamicMemoryAllocator handles allocation requests of any size. Requests up to
	1024 bytes come from size-class sub-pools; larger ones go to the system allocator.
	It backs the global operator new.
*/
class DynamicMemoryAllocator
{
public:
	constexpr DynamicMemoryAllocator() = default;
	DynamicMemoryAllocator(const DynamicMemoryAllocator &) = delete;
	DynamicMemoryAllocator &operator=(const DynamicMemoryAllocator &) = delete;

	/// allocate bytes. (don't call directly; use allocateBytes() macro). memory is zeroed.
	void *allocateBytesImplementation(Int numBytes DECLARE_LITERALSTRING_ARG2)
	{
		void *p = cse_dma_alloc(numBytes < 0 ? 0 : (size_t)numBytes, 1);
		if (p == nullptr)
			throw ERROR_OUT_OF_MEMORY;
		return p;
	}

	/// like allocateBytesImplementation, but the memory is not zeroed
	void *allocateBytesDoNotZeroImplementation(Int numBytes DECLARE_LITERALSTRING_ARG2)
	{
		void *p = cse_dma_alloc(numBytes < 0 ? 0 : (size_t)numBytes, 0);
		if (p == nullptr)
			throw ERROR_OUT_OF_MEMORY;
		return p;
	}

#ifdef MEMORYPOOL_DEBUG
	void debugIgnoreLeaksForThisBlock(void *pBlockPtr) { }
#endif

	/// free the bytes. (assumes allocated by this dma.)
	void freeBytes(void *pMem) noexcept { cse_dma_free(pMem); }

	/**
		return the actual number of bytes that would be allocated if you tried to
		allocate the given size, so callers can use the extra space.
	*/
	Int getActualAllocationSize(Int numBytes) const { return (Int)cse_dma_actual_size(numBytes < 0 ? 0 : (size_t)numBytes); }

	/// destroy all allocations performed by this DMA.
	void reset() { cse_dma_reset(); }

	Int getDmaMemoryPoolCount() const { return cse_dma_pool_count(); }
	MemoryPool *getNthDmaMemoryPool(Int i) const { return (MemoryPool *)cse_dma_pool_at(i); }

	#ifdef MEMORYPOOL_DEBUG
		Bool debugIsBlockInDma(void *pBlock);
		Bool debugIsPoolInDma(MemoryPool *pool);
		void debugMemoryVerifyDma() { }
		const char *debugGetBlockTagString(void *pBlock) { return ""; }
		void debugDmaInfoReport(FILE *fp = nullptr);
		Int debugDmaReportLeaks();
	#endif
	#ifdef MEMORYPOOL_CHECKPOINTING
		void debugResetCheckpoints() { }
	#endif
};

// ----------------------------------------------------------------------------
/**
	The registry of all MemoryPools (there is exactly one: TheMemoryPoolFactory).
*/
class MemoryPoolFactory
{
public:
	constexpr MemoryPoolFactory() = default;
	MemoryPoolFactory(const MemoryPoolFactory &) = delete;
	MemoryPoolFactory &operator=(const MemoryPoolFactory &) = delete;

	/// create a new memory pool with the given settings. if a pool with the given name already exists, return it.
	MemoryPool *createMemoryPool(const PoolInitRec *parms)
	{
		return createMemoryPool(parms->poolName, parms->allocationSize, parms->initialAllocationCount, parms->overflowAllocationCount);
	}

	/**
		create a pool with explicit parms. counts <= 0 are looked up in the pool table
		(after the MemoryPools.ini override). throws ERROR_OUT_OF_MEMORY if the pool name
		has no table entry or memory runs out.
	*/
	MemoryPool *createMemoryPool(const char *poolName, Int allocationSize, Int initialAllocationCount, Int overflowAllocationCount)
	{
		const GgcPool *pool = cse_pool_create(poolName, allocationSize, initialAllocationCount, overflowAllocationCount);
		if (pool == nullptr)
		{
			DEBUG_CRASH(("Initial size for pool %s not found -- add it to Common/GgcPoolTable.inl", poolName));
			throw ERROR_OUT_OF_MEMORY;
		}
		return (MemoryPool *)pool;
	}

	/// return the pool with the given name. if no such pool exists, return null.
	MemoryPool *findMemoryPool(const char *poolName) { return (MemoryPool *)cse_pool_find(poolName); }

	/// destroy the given pool.
	void destroyMemoryPool(MemoryPool *pMemoryPool) { cse_pool_destroy((const GgcPool *)pMemoryPool); }

	/// number of pools (named pools and DMA sub-pools) and access by index, for reports.
	Int getMemoryPoolCount() const { return cse_pool_count(); }
	MemoryPool *getNthMemoryPool(Int i) const { return (MemoryPool *)cse_pool_at(i); }

	/// destroy the contents of all pools and dmas. (the pools are not destroyed, just reset)
	void reset() { cse_pools_reset_all(); }

	/// write a per-pool usage report (name, sizes, peak) to filename.csv, or append to the given file.
	void memoryPoolUsageReport(const char *filename, FILE *appendToFileInstead = nullptr);

	#ifdef MEMORYPOOL_DEBUG
		void debugMemoryVerify() { }
		Bool debugIsBlockInAnyPool(void *pBlock);
		const char *debugGetBlockTagString(void *pBlock) { return ""; }
		void debugMemoryReport(Int flags, Int startCheckpoint, Int endCheckpoint, FILE *fp = nullptr);
		void debugSetInitFillerIndex(Int index) { }
	#endif
	#ifdef MEMORYPOOL_CHECKPOINTING
		Int debugSetCheckpoint() { return 0; }
		void debugResetCheckpoints() { }
	#endif
};

extern MemoryPoolFactory *TheMemoryPoolFactory;
extern DynamicMemoryAllocator *TheDynamicMemoryAllocator;

inline MemoryPoolFactory *MemoryPool::getOwningFactory() { return TheMemoryPoolFactory; }
// how many bytes are we allowed to 'waste' per pool allocation before the debug code starts yelling at us...
#define MEMORY_POOL_OBJECT_ALLOCATION_SLOP	16

// ----------------------------------------------------------------------------
#define GCMP_FIND(ARGCLASS, ARGPOOLNAME) \
private: \
	static MemoryPool *getClassMemoryPool() \
	{ \
		/* \
			Note that this static variable will be initialized exactly once: the first time \
			control flows over this section of code. This allows us to neatly resolve the \
			order-of-execution problem for static variables, ensuring this is not executed \
			prior to the initialization of TheMemoryPoolFactory. \
		*/ \
		DEBUG_ASSERTCRASH(TheMemoryPoolFactory, ("TheMemoryPoolFactory is null")); \
		static MemoryPool *The##ARGCLASS##Pool = TheMemoryPoolFactory->findMemoryPool(ARGPOOLNAME); \
		DEBUG_ASSERTCRASH(The##ARGCLASS##Pool, ("Pool \"%s\" not found (did you set it up in initMemoryPools?)", ARGPOOLNAME)); \
		DEBUG_ASSERTCRASH(The##ARGCLASS##Pool->getAllocationSize() >= sizeof(ARGCLASS), ("Pool \"%s\" is too small for this class (currently %d, need %d)", ARGPOOLNAME, The##ARGCLASS##Pool->getAllocationSize(), sizeof(ARGCLASS))); \
		DEBUG_ASSERTCRASH(The##ARGCLASS##Pool->getAllocationSize() <= sizeof(ARGCLASS)+MEMORY_POOL_OBJECT_ALLOCATION_SLOP, ("Pool \"%s\" is too large for this class (currently %d, need %d)", ARGPOOLNAME, The##ARGCLASS##Pool->getAllocationSize(), sizeof(ARGCLASS))); \
		return The##ARGCLASS##Pool; \
	}

// ----------------------------------------------------------------------------
#define GCMP_CREATE(ARGCLASS, ARGPOOLNAME, ARGINITIAL, ARGOVERFLOW) \
private: \
	static MemoryPool *getClassMemoryPool() \
	{ \
		/* \
			Note that this static variable will be initialized exactly once: the first time \
			control flows over this section of code. This allows us to neatly resolve the \
			order-of-execution problem for static variables, ensuring this is not executed \
			prior to the initialization of TheMemoryPoolFactory. \
		*/ \
		DEBUG_ASSERTCRASH(TheMemoryPoolFactory, ("TheMemoryPoolFactory is null")); \
		static MemoryPool *The##ARGCLASS##Pool = TheMemoryPoolFactory->createMemoryPool(ARGPOOLNAME, sizeof(ARGCLASS), ARGINITIAL, ARGOVERFLOW); \
		DEBUG_ASSERTCRASH(The##ARGCLASS##Pool, ("Pool \"%s\" not found (did you set it up in initMemoryPools?)", ARGPOOLNAME)); \
		DEBUG_ASSERTCRASH(The##ARGCLASS##Pool->getAllocationSize() >= sizeof(ARGCLASS), ("Pool \"%s\" is too small for this class (currently %d, need %d)", ARGPOOLNAME, The##ARGCLASS##Pool->getAllocationSize(), sizeof(ARGCLASS))); \
		DEBUG_ASSERTCRASH(The##ARGCLASS##Pool->getAllocationSize() <= sizeof(ARGCLASS)+MEMORY_POOL_OBJECT_ALLOCATION_SLOP, ("Pool \"%s\" is too large for this class (currently %d, need %d)", ARGPOOLNAME, The##ARGCLASS##Pool->getAllocationSize(), sizeof(ARGCLASS))); \
		return The##ARGCLASS##Pool; \
	}

// ----------------------------------------------------------------------------
#define MEMORY_POOL_GLUE_WITHOUT_GCMP(ARGCLASS) \
protected: \
	virtual ~ARGCLASS() override; \
public: \
	enum ARGCLASS##MagicEnum { ARGCLASS##_GLUE_NOT_IMPLEMENTED = 0 }; \
public: \
	inline void *operator new(size_t s, ARGCLASS##MagicEnum e DECLARE_LITERALSTRING_ARG2) \
	{ \
		DEBUG_ASSERTCRASH(s == sizeof(ARGCLASS), ("The wrong operator new is being called; ensure all objects in the hierarchy have MemoryPoolGlue set up correctly")); \
		return ARGCLASS::getClassMemoryPool()->allocateBlockImplementation(PASS_LITERALSTRING_ARG1); \
	} \
public: \
	/* \
		Note that this delete operator can't be called directly; it is called \
		only if the analogous new operator is called, AND the constructor \
		throws an exception... \
	*/ \
	inline void operator delete(void *p, ARGCLASS##MagicEnum e DECLARE_LITERALSTRING_ARG2) \
	{ \
		ARGCLASS::getClassMemoryPool()->freeBlock(p); \
	} \
protected: \
	/* \
		Make normal new and delete protected, so they can't be called by the outside world. \
		Note that delete is funny, in that it can still be called by the class itself; \
		this is safe but not recommended, for consistency purposes. More problematically, \
		it can be called by another class that has declared itself 'friend' to us. \
		In theory, this shouldn't work, since it may not use the right operator-delete, \
		and thus the wrong memory pool; in practice, it seems the right delete IS called \
		in MSVC -- it seems to make operator delete virtual if the destructor is also virtual. \
		At any rate, this is undocumented behavior as far as I can tell, so we put a big old \
		crash into operator delete telling people to do the right thing and call deleteInstance \
		instead -- it'd be nice if we could catch this at compile time, but catching it at \
		runtime seems to be the best we can do... \
	*/ \
	inline void *operator new(size_t s) \
	{ \
		DEBUG_CRASH(("This operator new should normally never be called... please use new(char*) instead.")); \
		DEBUG_ASSERTCRASH(s == sizeof(ARGCLASS), ("The wrong operator new is being called; ensure all objects in the hierarchy have MemoryPoolGlue set up correctly")); \
		throw ERROR_BUG; \
		return 0; \
	} \
	inline void operator delete(void *p) \
	{ \
		DEBUG_CRASH(("Please call deleteInstance instead of delete.")); \
		ARGCLASS::getClassMemoryPool()->freeBlock(p); \
	} \
private: \
	virtual MemoryPool *getObjectMemoryPool() override \
	{ \
		return ARGCLASS::getClassMemoryPool(); \
	} \
public: /* include this line at the end to reset visibility to 'public' */

// ----------------------------------------------------------------------------
#define MEMORY_POOL_GLUE(ARGCLASS, ARGPOOLNAME) \
	MEMORY_POOL_GLUE_WITHOUT_GCMP(ARGCLASS) \
	GCMP_FIND(ARGCLASS, ARGPOOLNAME)

// ----------------------------------------------------------------------------
#define MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(ARGCLASS, ARGPOOLNAME, ARGINITIAL, ARGOVERFLOW) \
	MEMORY_POOL_GLUE_WITHOUT_GCMP(ARGCLASS) \
	GCMP_CREATE(ARGCLASS, ARGPOOLNAME, ARGINITIAL, ARGOVERFLOW)

// ----------------------------------------------------------------------------
#define MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(ARGCLASS, ARGPOOLNAME) \
	MEMORY_POOL_GLUE_WITHOUT_GCMP(ARGCLASS) \
	GCMP_CREATE(ARGCLASS, ARGPOOLNAME, -1, -1)

// ----------------------------------------------------------------------------
// this is the version for an Abstract Base Class, which will never be instantiated...
#define MEMORY_POOL_GLUE_ABC(ARGCLASS) \
protected: \
	virtual ~ARGCLASS() override; \
public: \
	enum ARGCLASS##MagicEnum { ARGCLASS##_GLUE_NOT_IMPLEMENTED = 0 }; \
protected: \
	inline void *operator new(size_t s, ARGCLASS##MagicEnum e DECLARE_LITERALSTRING_ARG2) \
	{ \
		DEBUG_CRASH(("this should be impossible to call (abstract base class)")); \
		DEBUG_ASSERTCRASH(s == sizeof(ARGCLASS), ("The wrong operator new is being called; ensure all objects in the hierarchy have MemoryPoolGlue set up correctly")); \
		throw ERROR_BUG; \
		return 0; \
	} \
protected: \
	inline void operator delete(void *p, ARGCLASS##MagicEnum e DECLARE_LITERALSTRING_ARG2) \
	{ \
		DEBUG_CRASH(("this should be impossible to call (abstract base class)")); \
	} \
protected: \
	inline void *operator new(size_t s) \
	{ \
		DEBUG_CRASH(("this should be impossible to call (abstract base class)")); \
		DEBUG_ASSERTCRASH(s == sizeof(ARGCLASS), ("The wrong operator new is being called; ensure all objects in the hierarchy have MemoryPoolGlue set up correctly")); \
		throw ERROR_BUG; \
		return 0; \
	} \
	inline void operator delete(void *p) \
	{ \
		DEBUG_CRASH(("this should be impossible to call (abstract base class)")); \
	} \
private: \
	virtual MemoryPool *getObjectMemoryPool() override \
	{ \
		throw ERROR_BUG; \
		return 0; \
	} \
public: /* include this line at the end to reset visibility to 'public' */


// ----------------------------------------------------------------------------
/**
	This class is provided as a simple and safe way to integrate C++ object allocation
	into MemoryPool usage. To use it, you must have your class inherit from
	MemoryPoolObject, then put the macro MEMORY_POOL_GLUE(MyClassName, "MyPoolName")
	at the start of your class definition. (This does not create the pool itself -- you
	must create that manually using MemoryPoolFactory::createMemoryPool)
*/
class MemoryPoolObject
{
protected:

	/** ensure that all destructors are virtual */
	virtual ~MemoryPoolObject() { }

protected:
	void *operator new(size_t s) { DEBUG_CRASH(("This should be impossible")); return 0; }
	void operator delete(void *p) { DEBUG_CRASH(("This should be impossible")); }

protected:

	virtual MemoryPool *getObjectMemoryPool() = 0;

public:

	static void deleteInstanceInternal(MemoryPoolObject* mpo)
	{
		if (mpo)
		{
			MemoryPool *pool = mpo->getObjectMemoryPool(); // save this, since the dtor will nuke our vtbl
			mpo->~MemoryPoolObject();	// it's virtual, so the right one will be called.
			pool->freeBlock((void *)mpo);
		}
	}
};

inline void deleteInstance(MemoryPoolObject* mpo)
{
	MemoryPoolObject::deleteInstanceInternal(mpo);
}


// EXTERNALS //////////////////////////////////////////////////////////////////

/**
	Initialize the memory manager. Construct a new MemoryPoolFactory and
	DynamicMemoryAllocator and store 'em in the singletons of the relevant
	names.
*/
extern void initMemoryManager();

/**
	return true if initMemoryManager() has been called.
	return false if only preMainInitMemoryManager() has been called.
*/
extern Bool isMemoryManagerOfficiallyInited();

/**
	similar to initMemoryManager, but this should be used if the memory manager must be initialized
	prior to main() (e.g., from a static constructor). If preMainInitMemoryManager() is called prior
	to initMemoryManager(), then subsequent calls to either are quietly ignored, AS IS any subsequent
	call to shutdownMemoryManager() [since there's no safe way to ensure that shutdownMemoryManager
	will execute after all static destructors].

	(Note: this function is actually not externally visible, but is documented here for clarity.)
*/
/* extern void preMainInitMemoryManager(); */

/**
	Shut down the memory manager. Throw away TheMemoryPoolFactory and
	TheDynamicMemoryAllocator.
*/
extern void shutdownMemoryManager();



#ifdef __cplusplus

#ifndef _OPERATOR_NEW_DEFINED_

	#define _OPERATOR_NEW_DEFINED_

	extern void * __cdecl operator new		(size_t size);
	extern void __cdecl operator delete		(void *p);
	extern void __cdecl operator delete		(void *p, size_t);

	extern void * __cdecl operator new[]	(size_t size);
	extern void __cdecl operator delete[]	(void *p);
	extern void __cdecl operator delete[]	(void *p, size_t);

	// additional overloads to account for VC/MFC funky versions
	extern void* __cdecl operator new(size_t nSize, const char *, int);
	extern void __cdecl operator delete(void *, const char *, int);

	extern void* __cdecl operator new[](size_t nSize, const char *, int);
	extern void __cdecl operator delete[](void *, const char *, int);

#if defined(_MSC_VER) && _MSC_VER < 1300
	// additional overloads for 'placement new'
	//inline void* __cdecl operator new							(size_t s, void *p) { return p; }
	//inline void __cdecl operator delete						(void *, void *p)		{ }
	inline void* __cdecl operator new[]						(size_t s, void *p) { return p; }
	inline void __cdecl operator delete[]					(void *, void *p)		{ }
#endif

#endif

#ifdef MEMORYPOOL_DEBUG_CUSTOM_NEW
	#define MSGNEW(MSG)		new(MSG, 0)
	#define NEW						new(__FILE__, __LINE__)
#else
	#define MSGNEW(MSG)		new
	#define NEW						new
#endif

#endif

class STLSpecialAlloc
{
public:
	static void* allocate(size_t __n);
	static void deallocate(void* __p, size_t);
};

#endif // DISABLE_GAMEMEMORY


/**
	A simple utility class to ensure exception safety; this holds a MemoryPoolObject
	and deletes it in its destructor. Especially useful for iterators!
*/
class MemoryPoolObjectHolder
{
private:
	MemoryPoolObject *m_mpo;
public:
	MemoryPoolObjectHolder(MemoryPoolObject *mpo = nullptr) : m_mpo(mpo) { }
	void hold(MemoryPoolObject *mpo) { DEBUG_ASSERTCRASH(!m_mpo, ("already holding")); m_mpo = mpo; }
	void release() { m_mpo = nullptr; }
	~MemoryPoolObjectHolder() { deleteInstance(m_mpo); }
};


#define EMPTY_DTOR(CLASS) inline CLASS::~CLASS() { }