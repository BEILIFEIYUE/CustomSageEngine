/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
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

// Lifecycle, global operator new/delete, and reports on top of the C++ pools
// in GgcMemory.cpp. It replaces the old GameMemory.cpp and GameMemoryInit.cpp:
//   - the two singletons and the memory manager lifecycle functions,
//   - the global operator new / delete (routed to the Rust DMA, memory zeroed),
//   - STLSpecialAlloc and the WW3D pool hooks used by W3DMPO_CODE,
//   - the usage and debug reports.
// The pool table, the MemoryPools.ini override, the pools and the DMA live in GgcMemory.cpp.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#ifndef DISABLE_GAMEMEMORY

#include "Common/GameMemory.h"

// Constant-initialised, so they are valid before any static constructor runs.
static MemoryPoolFactory s_memoryPoolFactory;
static DynamicMemoryAllocator s_dynamicMemoryAllocator;
MemoryPoolFactory *TheMemoryPoolFactory = &s_memoryPoolFactory;
DynamicMemoryAllocator *TheDynamicMemoryAllocator = &s_dynamicMemoryAllocator;

static Bool theMainInitFlag = false;

//-----------------------------------------------------------------------------
static inline void *dmaAllocate(size_t size, int zero)
{
	void *p = cse_dma_alloc(size, zero);
	if (p == nullptr)
		throw ERROR_OUT_OF_MEMORY;
	return p;
}

//-----------------------------------------------------------------------------
void initMemoryManager()
{
	// The pool library initialises itself on first use (often before main, from the first
	// operator new); this just makes sure it has happened.
	cse_mem_init();
	theMainInitFlag = true;
}

//-----------------------------------------------------------------------------
Bool isMemoryManagerOfficiallyInited()
{
	return theMainInitFlag;
}

//-----------------------------------------------------------------------------
void shutdownMemoryManager()
{
	// Pools stay alive until the process exits: static destructors that run after this
	// call may still free memory. (The old code skipped its shutdown for the same reason
	// whenever memory had been allocated before main, which is always the case.)
	theMainInitFlag = false;

	// Set CSE_MEM_REPORT=<path without extension> to get the pool usage report
	// (<path>.csv) at shutdown in any build configuration.
	if (const char *report = getenv("CSE_MEM_REPORT"))
		TheMemoryPoolFactory->memoryPoolUsageReport(report);
}

//-----------------------------------------------------------------------------
// global operator new / delete: all routed to the DMA in GgcMemory.cpp. new returns
// zeroed memory, as the old memory manager did; some old code relies on it.
//-----------------------------------------------------------------------------
void *operator new(size_t size)																	{ return dmaAllocate(size, 1); }
void *operator new[](size_t size)																{ return dmaAllocate(size, 1); }
void *operator new(size_t size, const char *, int)							{ return dmaAllocate(size, 1); }
void *operator new[](size_t size, const char *, int)						{ return dmaAllocate(size, 1); }
void operator delete(void *p)																		{ cse_dma_free(p); }
void operator delete(void *p, size_t)														{ cse_dma_free(p); }
void operator delete[](void *p)																	{ cse_dma_free(p); }
void operator delete[](void *p, size_t)													{ cse_dma_free(p); }
void operator delete(void *p, const char *, int)								{ cse_dma_free(p); }
void operator delete[](void *p, const char *, int)							{ cse_dma_free(p); }

//-----------------------------------------------------------------------------
void *STLSpecialAlloc::allocate(size_t __n)
{
	return dmaAllocate(__n, 1);
}

//-----------------------------------------------------------------------------
void STLSpecialAlloc::deallocate(void *__p, size_t)
{
	cse_dma_free(__p);
}

//-----------------------------------------------------------------------------
// WW3D pools (W3DMPO_CODE in always.h). Pool name is the class name; the counts come
// from the pool table.
//-----------------------------------------------------------------------------
void *createW3DMemPool(const char *poolName, int allocationSize)
{
	MemoryPool *pool = TheMemoryPoolFactory->createMemoryPool(poolName, allocationSize, 0, 0);
	DEBUG_ASSERTCRASH(pool && pool->getAllocationSize() >= allocationSize, ("bad w3d pool"));
	return pool;
}

void *allocateFromW3DMemPool(void *pool, int allocationSize)
{
	DEBUG_ASSERTCRASH(pool && ((MemoryPool *)pool)->getAllocationSize() >= allocationSize, ("bad w3d pool size"));
	return ((MemoryPool *)pool)->allocateBlock("allocateFromW3DMemPool");
}

void *allocateFromW3DMemPool(void *pool, int allocationSize, const char *msg, int unused)
{
	DEBUG_ASSERTCRASH(pool && ((MemoryPool *)pool)->getAllocationSize() >= allocationSize, ("bad w3d pool size"));
	return ((MemoryPool *)pool)->allocateBlock(msg);
}

void freeFromW3DMemPool(void *pool, void *p)
{
	((MemoryPool *)pool)->freeBlock(p);
}

//-----------------------------------------------------------------------------
/**
	Write one line per pool: name, block size, initial, overflow, used, peak, total, blobs.
	Pools whose peak exceeds their initial count are the ones worth raising in
	Data\INI\MemoryPools.ini ("name initial overflow").
*/
void MemoryPoolFactory::memoryPoolUsageReport(const char *filename, FILE *appendToFileInstead)
{
	FILE *fp = appendToFileInstead;
	if (fp == nullptr)
	{
		char tmp[256];
		strlcpy(tmp, filename, ARRAY_SIZE(tmp));
		strlcat(tmp, ".csv", ARRAY_SIZE(tmp));
		fp = fopen(tmp, "w");
		if (fp == nullptr)
		{
			DEBUG_CRASH(("could not open/create %s", tmp));
			return;
		}
	}

	fprintf(fp, "Pool,BlockSize,Initial,Overflow,Used,Peak,Total,Blobs\n");
	const Int count = cse_pool_count();
	for (Int i = 0; i < count; ++i)
	{
		const GgcPool *pool = cse_pool_at(i);
		GgcPoolStats s;
		cse_pool_stats(pool, &s);
		fprintf(fp, "%s,%d,%d,%d,%d,%d,%d,%d\n", cse_pool_name(pool), s.blockSize, s.initial, s.overflow, s.used, s.peak, s.total, s.blobs);
	}
	fprintf(fp, "Unpooled Large Blocks (>1024 bytes) in use,%d\n", cse_dma_raw_blocks());

	if (appendToFileInstead == nullptr)
		fclose(fp);
}

#ifdef MEMORYPOOL_DEBUG

//-----------------------------------------------------------------------------
static void reportPool(const GgcPool *pool, FILE *fp)
{
	GgcPoolStats s;
	cse_pool_stats(pool, &s);
	if (fp)
		fprintf(fp, "%-40s size %5d  init %6d  ovf %6d  used %6d  peak %6d  total %6d  blobs %3d\n",
			cse_pool_name(pool), s.blockSize, s.initial, s.overflow, s.used, s.peak, s.total, s.blobs);
	DEBUG_LOG(("%-40s size %5d  init %6d  ovf %6d  used %6d  peak %6d  total %6d  blobs %3d",
		cse_pool_name(pool), s.blockSize, s.initial, s.overflow, s.used, s.peak, s.total, s.blobs));
}

void MemoryPool::debugPoolInfoReport(MemoryPool *pool, FILE *fp)
{
	reportPool((const GgcPool *)pool, fp);
}

Int MemoryPool::debugPoolReportLeaks(const char *owner)
{
	const Int used = getUsedBlockCount();
	if (used > 0)
		DEBUG_LOG(("Pool %s (%s): %d blocks still in use", getPoolName(), owner ? owner : "", used));
	return used;
}

Bool DynamicMemoryAllocator::debugIsBlockInDma(void *pBlock)
{
	for (Int i = 0; i < getDmaMemoryPoolCount(); ++i)
		if (getNthDmaMemoryPool(i)->debugIsBlockInPool(pBlock))
			return true;
	return false;
}

Bool DynamicMemoryAllocator::debugIsPoolInDma(MemoryPool *pool)
{
	for (Int i = 0; i < getDmaMemoryPoolCount(); ++i)
		if (getNthDmaMemoryPool(i) == pool)
			return true;
	return false;
}

void DynamicMemoryAllocator::debugDmaInfoReport(FILE *fp)
{
	for (Int i = 0; i < getDmaMemoryPoolCount(); ++i)
		reportPool((const GgcPool *)getNthDmaMemoryPool(i), fp);
	DEBUG_LOG(("Unpooled large blocks in use: %d", cse_dma_raw_blocks()));
}

Int DynamicMemoryAllocator::debugDmaReportLeaks()
{
	Int leaks = cse_dma_raw_blocks();
	for (Int i = 0; i < getDmaMemoryPoolCount(); ++i)
		leaks += getNthDmaMemoryPool(i)->getUsedBlockCount();
	return leaks;
}

Bool MemoryPoolFactory::debugIsBlockInAnyPool(void *pBlock)
{
	for (Int i = 0; i < getMemoryPoolCount(); ++i)
		if (getNthMemoryPool(i)->debugIsBlockInPool(pBlock))
			return true;
	return false;
}

void MemoryPoolFactory::debugMemoryReport(Int flags, Int startCheckpoint, Int endCheckpoint, FILE *fp)
{
	const Int count = getMemoryPoolCount();
	if (flags & REPORT_FACTORYINFO)
		DEBUG_LOG(("------ Memory pools: %d pools, %d unpooled large blocks", count, cse_dma_raw_blocks()));
	for (Int i = 0; i < count; ++i)
	{
		MemoryPool *pool = getNthMemoryPool(i);
		const Bool overflowed = pool->getPeakBlockCount() > pool->getInitialBlockCount();
		if ((flags & REPORT_POOLINFO) || ((flags & REPORT_POOL_OVERFLOW) && overflowed))
			MemoryPool::debugPoolInfoReport(pool, fp);
		if (flags & REPORT_SIMPLE_LEAKS)
			pool->debugPoolReportLeaks("factory");
	}
}

#endif // MEMORYPOOL_DEBUG

#endif // DISABLE_GAMEMEMORY
