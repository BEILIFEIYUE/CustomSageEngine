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

/*
	C interface of the memory pool library (Core/GameEngine/Source/Common/System/GgcMemory.cpp).
	The previous Rust implementation is archived under rust/memory/archive and is not built.

	- All functions are thread safe and may be called before main().
	- The library initialises itself on first use: it builds the pool size table,
	  applies <exe dir>\Data\INI\MemoryPools.ini and creates the 7 DMA sub-pools.
	- Allocation failure returns NULL; nothing throws or unwinds.
	- DMA pointers are 16-byte aligned. Pool blocks are 8-byte aligned (16 when the
	  block size is a multiple of 16).
*/

#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct GgcPool GgcPool;

typedef struct GgcPoolStats
{
	int blockSize;   /* bytes per block */
	int initial;     /* blocks in the first blob */
	int overflow;    /* blocks added each time the pool runs out (0 = never grows) */
	int used;        /* blocks in use */
	int total;       /* blocks in all blobs */
	int peak;        /* high-water mark of used */
	int blobs;       /* number of blobs */
} GgcPoolStats;

void ggc_mem_init(void);

/* Named pools. initial <= 0 means: take initial/overflow from the pool table
   (after MemoryPools.ini). Returns the existing pool if the name is already
   registered. Returns NULL if the name has no table entry or memory runs out. */
const GgcPool *ggc_pool_create(const char *name, int blockSize, int initial, int overflow);
const GgcPool *ggc_pool_find(const char *name);
/* Destroys a named pool and frees its blobs. The handle must not be used
   afterwards, and no block of the pool may still be in use. DMA sub-pools
   (ggc_dma_pool_at) are silently kept alive. */
void ggc_pool_destroy(const GgcPool *pool);
int ggc_pool_count(void);
const GgcPool *ggc_pool_at(int index);
void ggc_pools_reset_all(void);

void *ggc_pool_alloc(const GgcPool *pool, int zero);
void ggc_pool_free(const GgcPool *pool, void *p);
const char *ggc_pool_name(const GgcPool *pool);
int ggc_pool_block_size(const GgcPool *pool);
int ggc_pool_used(const GgcPool *pool);
void ggc_pool_stats(const GgcPool *pool, GgcPoolStats *out);
int ggc_pool_owns(const GgcPool *pool, const void *p);
int ggc_pool_release_empties(const GgcPool *pool);   /* returns bytes released */
void ggc_pool_reset(const GgcPool *pool);            /* invalidates every block of the pool */

/* Dynamic memory allocator (general allocation by size).

   OWNERSHIP CONTRACT: the allocator does not track ownership. It enforces
   the header magic, which rejects immediate double frees and foreign
   pointers, but it cannot tell a stale pointer from a live one after the
   block has been freed and reallocated. Callers own reclamation discipline:
   free each pointer exactly once, from the thread that owns it, and never
   use the memory afterwards. */
void *ggc_dma_alloc(size_t size, int zero);
void ggc_dma_free(void *p);
size_t ggc_dma_actual_size(size_t size);
void ggc_dma_reset(void);
int ggc_dma_pool_count(void);
const GgcPool *ggc_dma_pool_at(int index);
int ggc_dma_raw_blocks(void);

/* Debug-only: install a recorder for allocator-misuse detection (double free,
   invalid free, corrupt header) so tests can verify detection without dying.
   NULL restores print + debug-break behaviour. */
void ggc_debug_set_fault_hook(void (*hook)(const char *reason));

#ifdef __cplusplus
}
#endif
