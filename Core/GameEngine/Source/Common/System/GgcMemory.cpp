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

// C++ memory pools behind ggc_memory.h.
//
// Each named row in GgcPoolTable.inl becomes its own pool the first time that
// name is allocated: one free list, one lock. The seven DMA size classes are
// the same kind of pool, created at startup. Threads allocating from different
// pools do not share a lock.
//
// Bookkeeping uses malloc / _aligned_malloc. The engine's operator new calls
// back into ggc_dma_alloc, so this file must not use new or STL containers.

#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>

#include <malloc.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <climits>

#include "ggc_memory.h"

static const size_t kBlobAlign = 16;
static const size_t kDmaHeaderBytes = 16;
static const uint32_t kDmaMagic = 0x47474344u; // "GGCD"
static const uint32_t kDmaRawClass = 0xffffffffu;

struct FreeNode
{
	FreeNode *next;
};

struct Blob
{
	unsigned char *base;
	size_t blocks;
};

struct GgcPool
{
	char *name;
	size_t blockSize;
	size_t header;
	size_t stride;
	int initial;
	int overflow;
	LONG used;
	LONG total;
	LONG peak;
	LONG blobStat;
	SRWLOCK lock;
	FreeNode *freeList;
	Blob *blobs;
	size_t blobCount;
	size_t blobCap;
};

struct DmaHeader
{
	uint32_t magic;
	uint32_t clazz;
	size_t rawSize;	// raw path (>1024 bytes): the allocation size, needed by free.
	                  // size-class path: unused, stays 0 - deliberately not an
	                  // ownership token; see the ownership contract note below.
};

static_assert(sizeof(DmaHeader) == kDmaHeaderBytes, "DMA header must be 16 bytes on x64");

struct PoolSizeRow
{
	const char *name;
	int initial;
	int overflow;
};

struct DmaRow
{
	const char *name;
	size_t blockSize;
	int initial;
	int overflow;
};

static const PoolSizeRow kPoolSizes[] =
{
#include "Common/GgcPoolTable.inl"
};

static const int kPoolSizeCount = (int)(sizeof(kPoolSizes) / sizeof(kPoolSizes[0]));
static_assert(kPoolSizeCount == 811, "named pool table changed size");	// 811: 15 RA3BehaviorsPart5 modules registered in GgcPoolTable.inl; 796: RAU AI/FSM audit P2 (RA3AnimalAIUpdate, RA3RunOffMapBehavior, RA3SetLocomotorSpeedUpdate); 793: E216 12-08 crane recycling (rules 4, 9-3: RA3SlaughterContain); 792: E215 12-08 repair button (rules 4, 9-2b: RA3AssignSlavesPower); 791: E212 12-08 strafe chooser (rules 4, 9-5: RA3StrafeChooser); 790: E82's ore dump (rules 4, MT-9: RA3MonitorConditionUpdate); 789: M4's ore mine state (rules 4, RA3OreNodeState); 788: SM-14's 1007 (rules 4); 787: S-C1's 54 and its child 803EC0 (rules 4); 783: the turret's busy 10 (rules 4, r27 D S-6b); 782: the turret's busy wait (rules 4, r26 D S-6); 781: F7's 96 (c7); 780: F10's aircraft states (+2 mode 14's, round 24 B C) and mode 12's disguise states (round 24 D (c)); 768: the stance roots (F8); 766: the garrison states (F9); 764: the guard root (F5); 763: the attack-move root (F4); 762: the attack states (F3); 754: entering and leaving's 5 states (F6); 749: the miner loop's 10 states (F11); 739: SageEmptyState (F2 part 3); 738: the path states (F2 part 2); 731: RA3MoveToGoalMove gone; 732: RA3BridgeBuilderBehavior (bridges); 731: RA3RotateToAngleState ... (OpenCNC rules 4, F2)

static const DmaRow kDmaRows[] =
{
	{ "dmaPool_16", 16, 130000, 10000 },
	{ "dmaPool_32", 32, 250000, 10000 },
	{ "dmaPool_64", 64, 100000, 10000 },
	{ "dmaPool_128", 128, 80000, 10000 },
	{ "dmaPool_256", 256, 20000, 5000 },
	{ "dmaPool_512", 512, 16000, 5000 },
	{ "dmaPool_1024", 1024, 6000, 1024 },
};

static const int kDmaCount = (int)(sizeof(kDmaRows) / sizeof(kDmaRows[0]));

struct SizeRec
{
	const char *name;
	int initial;
	int overflow;
};

struct Registry
{
	SizeRec *sizes;
	int sizeCount;
	GgcPool **pools;
	int poolCount;
	int poolCap;
	SRWLOCK lock;
	GgcPool *dma[kDmaCount];
	LONG rawBlocks;
};

static Registry g_registry;
static INIT_ONCE g_registryOnce = INIT_ONCE_STATIC_INIT;

struct ExclusiveLock
{
	SRWLOCK *lock;
	explicit ExclusiveLock(SRWLOCK *lock) : lock(lock) { AcquireSRWLockExclusive(lock); }
	~ExclusiveLock() { ReleaseSRWLockExclusive(lock); }
	ExclusiveLock(const ExclusiveLock &) = delete;
	ExclusiveLock &operator=(const ExclusiveLock &) = delete;
};

// DMA ownership contract (final decision, not a TODO): ggc_dma_alloc /
// ggc_dma_free do NOT track ownership. Reclamation relies on the caller:
// free exactly once, never touch the memory afterwards. Users of this
// allocator must respect that contract.
//
// Why no ownership token in the header (considered and rejected): the token
// would have to be the allocation call site (_ReturnAddress()), but the
// engine funnels every allocation through operator new and every free
// through operator delete - two different functions - so "free site ==
// alloc site" can never hold; capture points inside ggc_dma_alloc /
// ggc_dma_free are likewise two different fixed addresses, so any token
// check here would flag every legitimate free.
//
// What the allocator enforces: the header magic rejects immediate double
// frees and foreign pointers outright (a freed size-class block's first 8
// bytes become the free-list link, 16-byte aligned, which can never equal
// the magic). What it does not: freeing a stale pointer whose block was
// reallocated puts the new owner's block back on the free list while it is
// still in use - that is a caller-side contract violation. The size-class
// path keeps rawSize = 0.

// Debug-build fault reporting. Detection of allocator misuse (double free,
// stale free, corrupt header) prints the reason and breaks into the debugger
// (or raises a breakpoint exception if none is attached), stopping a debug
// build at the fault. Tests install a recorder via ggc_debug_set_fault_hook
// to verify detection without dying. Release builds degrade to skipping the
// faulty free - leak instead of corrupt.
#ifndef NDEBUG
static void (*g_faultHook)(const char *reason);

static void ggcFault(const char *reason)
{
	if (g_faultHook != nullptr)
	{
		g_faultHook(reason);
		return;
	}
	fprintf(stderr, "%s\n", reason);
	__debugbreak();
}
#else
static void ggcFault(const char *)
{
}
#endif

static int roundUpMemBound(int i)
{
	if (i < 4)
		return 4;
	if (i > INT_MAX - 3)
		return INT_MAX & ~3;	// clamp instead of overflowing: INT_MAX + 3 wraps negative
	return (i + 3) & ~3;
}

static size_t roundBlockSize(size_t blockSize)
{
	size_t clamped = blockSize;
	if (clamped > (size_t)INT_MAX)
		clamped = (size_t)INT_MAX;
	return (size_t)roundUpMemBound((int)clamped);
}

static bool scanInt(const char *tok, int *out)
{
	if (tok == nullptr || tok[0] == '\0')
		return false;
	int i = 0;
	int sign = 1;
	if (tok[0] == '+' || tok[0] == '-')
	{
		if (tok[0] == '-')
			sign = -1;
		i = 1;
	}
	if (tok[i] < '0' || tok[i] > '9')
		return false;
	long long v = 0;
	while (tok[i] >= '0' && tok[i] <= '9')
	{
		int d = tok[i] - '0';
		if (v > (LLONG_MAX - d) / 10)
			return false;
		v = v * 10 + d;
		++i;
	}
	if (sign < 0)
		v = -v;
	if (v > INT_MAX)
		v = INT_MAX;
	if (v < INT_MIN)
		v = INT_MIN;
	*out = (int)v;
	return true;
}

static void applyIni(SizeRec *sizes, int count, char *text)
{
	char *p = text;
	while (*p != '\0')
	{
		char *line = p;
		while (*p != '\0' && *p != '\n')
			++p;
		if (*p == '\n')
		{
			*p = '\0';
			++p;
		}
		if (line[0] == ';')
			continue;
		char *tok[3] = { nullptr, nullptr, nullptr };
		int ntok = 0;
		char *s = line;
		while (*s != '\0' && ntok < 3)
		{
			while (*s == ' ' || *s == '\t' || *s == '\r')
				++s;
			if (*s == '\0')
				break;
			tok[ntok++] = s;
			while (*s != '\0' && *s != ' ' && *s != '\t' && *s != '\r')
				++s;
			if (*s != '\0')
			{
				*s = '\0';
				++s;
			}
		}
		if (ntok < 3)
			continue;
		int initial = 0;
		int overflow = 0;
		if (!scanInt(tok[1], &initial) || !scanInt(tok[2], &overflow))
			continue;
		for (int i = 0; i < count; ++i)
		{
			if (_stricmp(sizes[i].name, tok[0]) == 0)
			{
				sizes[i].initial = roundUpMemBound(initial);
				sizes[i].overflow = roundUpMemBound(overflow);
				break;
			}
		}
	}
}

static void loadIni(SizeRec *sizes, int count)
{
	char path[32768];
	DWORD n = GetModuleFileNameA(nullptr, path, (DWORD)sizeof(path));
	if (n == 0 || n >= sizeof(path))
		return;
	char *slash = nullptr;
	for (char *s = path; *s != '\0'; ++s)
	{
		if (*s == '\\' || *s == '/')
			slash = s;
	}
	if (slash == nullptr)
		return;
	static const char kTail[] = "Data\\INI\\MemoryPools.ini";
	if ((size_t)(slash - path) + 1 + sizeof(kTail) > sizeof(path))
		return;
	memcpy(slash + 1, kTail, sizeof(kTail));

	FILE *fp = fopen(path, "rb");
	if (fp == nullptr)
		return;
	if (fseek(fp, 0, SEEK_END) != 0)
	{
		fclose(fp);
		return;
	}
	long len = ftell(fp);
	if (len < 0 || len > 16 * 1024 * 1024)
	{
		fclose(fp);
		return;
	}
	rewind(fp);
	char *text = (char *)malloc((size_t)len + 1);
	if (text == nullptr)
	{
		fclose(fp);
		return;	// optional data: fall back to the compiled-in table defaults
	}
	size_t got = fread(text, 1, (size_t)len, fp);
	fclose(fp);
	text[got] = '\0';
	applyIni(sizes, count, text);
	free(text);
}

static bool poolAddBlob(GgcPool *pool, size_t blocks)
{
	if (blocks == 0 || pool->stride == 0 || blocks > SIZE_MAX / pool->stride)
		return false;
	if (pool->blobCount == pool->blobCap)
	{
		size_t cap = pool->blobCap == 0 ? 4 : pool->blobCap * 2;
		Blob *grown = (Blob *)realloc(pool->blobs, cap * sizeof(Blob));
		if (grown == nullptr)
			return false;
		pool->blobs = grown;
		pool->blobCap = cap;
	}

	size_t bytes = pool->stride * blocks;
	// defensive: blocks is int-derived (<= INT_MAX) so this cannot fire today,
	// but keep the rounding below wrap-proof if that ever changes
	if (bytes > SIZE_MAX - (kBlobAlign - 1))
		return false;
	size_t allocBytes = (bytes + (kBlobAlign - 1)) & ~(kBlobAlign - 1);
	unsigned char *base = (unsigned char *)_aligned_malloc(allocBytes, kBlobAlign);
	if (base == nullptr)
		return false;

	FreeNode *head = pool->freeList;
	for (size_t i = blocks; i-- > 0; )
	{
		FreeNode *node = (FreeNode *)(base + i * pool->stride);
		node->next = head;
		head = node;
	}
	pool->freeList = head;
	pool->blobs[pool->blobCount].base = base;
	pool->blobs[pool->blobCount].blocks = blocks;
	++pool->blobCount;
	pool->total += (LONG)blocks;
	pool->blobStat += 1;
	return true;
}

static void poolFreeBlobs(GgcPool *pool)
{
	for (size_t i = 0; i < pool->blobCount; ++i)
		_aligned_free(pool->blobs[i].base);
	pool->blobCount = 0;
	pool->freeList = nullptr;
	pool->total = 0;
	pool->blobStat = 0;
}

static GgcPool *poolNew(const char *name, size_t blockSize, size_t header, int initial, int overflow)
{
	if (initial <= 0 || overflow < 0 || name == nullptr)
		return nullptr;
	GgcPool *pool = (GgcPool *)calloc(1, sizeof(GgcPool));
	if (pool == nullptr)
		return nullptr;
	size_t nameLen = strlen(name);
	pool->name = (char *)malloc(nameLen + 1);
	if (pool->name == nullptr)
	{
		free(pool);
		return nullptr;
	}
	memcpy(pool->name, name, nameLen + 1);
	pool->blockSize = roundBlockSize(blockSize);
	pool->header = header;
	size_t payload = pool->blockSize + pool->header;
	if (payload < sizeof(FreeNode))
		payload = sizeof(FreeNode);
	pool->stride = (payload + 7) & ~(size_t)7;
	pool->initial = initial;
	pool->overflow = overflow;
	InitializeSRWLock(&pool->lock);
	if (!poolAddBlob(pool, (size_t)initial))
	{
		free(pool->blobs);
		free(pool->name);
		free(pool);
		return nullptr;
	}
	return pool;
}

static void poolDestroy(GgcPool *pool)
{
	if (pool == nullptr)
		return;
	AcquireSRWLockExclusive(&pool->lock);
	poolFreeBlobs(pool);
	ReleaseSRWLockExclusive(&pool->lock);
	free(pool->blobs);
	free(pool->name);
	free(pool);
}

static void *poolAllocRaw(GgcPool *pool, bool zero)
{
	unsigned char *p = nullptr;
	size_t header = 0;
	size_t blockSize = 0;
	{
		ExclusiveLock guard(&pool->lock);
		if (pool->freeList == nullptr)
		{
			if (pool->overflow == 0 || !poolAddBlob(pool, (size_t)pool->overflow))
				return nullptr;
		}
		FreeNode *node = pool->freeList;
		pool->freeList = node->next;
		LONG used = ++pool->used;
		if (used > pool->peak)
			pool->peak = used;
		p = (unsigned char *)node;
		header = pool->header;
		blockSize = pool->blockSize;
	}
	if (zero)
		memset(p + header, 0, blockSize);
	return p;
}

static void poolFreeRaw(GgcPool *pool, void *p)
{
	ExclusiveLock guard(&pool->lock);
#ifndef NDEBUG
	// Double-free detection: a block already on the free list would appear
	// twice (or as a self-loop) and be handed to two owners later. Walk the
	// list; this is O(pool size) and only compiled in debug builds.
	{
		const FreeNode *n = pool->freeList;
		const FreeNode *incoming = (const FreeNode *)p;
		int steps = 0;
		while (n != nullptr)
		{
			if (n == incoming)
			{
				ggcFault("ggc-memory: double free in named pool");
				return;
			}
			if (++steps > pool->total + 1)
				break;	// corrupt list; bail out rather than loop forever
			n = n->next;
		}
	}
#endif
	FreeNode *node = (FreeNode *)p;
	node->next = pool->freeList;
	pool->freeList = node;
	--pool->used;
}

static void *poolAlloc(GgcPool *pool, bool zero)
{
	unsigned char *p = (unsigned char *)poolAllocRaw(pool, zero);
	if (p == nullptr)
		return nullptr;
	return p + pool->header;
}

static void poolFree(GgcPool *pool, void *p)
{
	if (p == nullptr)
		return;
	poolFreeRaw(pool, (unsigned char *)p - pool->header);
}

static int poolReleaseEmpties(GgcPool *pool)
{
	ExclusiveLock guard(&pool->lock);
	size_t nblobs = pool->blobCount;
	if (nblobs == 0)
		return 0;

	// Maintenance path: a failed scratch allocation just means we skip this
	// round of reclamation (returns 0); it is not worth killing the process.
	size_t *order = (size_t *)malloc(nblobs * sizeof(size_t));
	size_t *freeCount = (size_t *)malloc(nblobs * sizeof(size_t));
	unsigned char *empty = (unsigned char *)malloc(nblobs);
	if (order == nullptr || freeCount == nullptr || empty == nullptr)
	{
		free(order);
		free(freeCount);
		free(empty);
		return 0;
	}
	memset(freeCount, 0, nblobs * sizeof(size_t));
	for (size_t i = 0; i < nblobs; ++i)
		order[i] = i;
	for (size_t i = 1; i < nblobs; ++i)
	{
		size_t key = order[i];
		uintptr_t keyBase = (uintptr_t)pool->blobs[key].base;
		size_t j = i;
		while (j > 0 && (uintptr_t)pool->blobs[order[j - 1]].base > keyBase)
		{
			order[j] = order[j - 1];
			--j;
		}
		order[j] = key;
	}

	auto findBlob = [&](uintptr_t addr) -> size_t
	{
		size_t lo = 0;
		size_t hi = nblobs;
		while (lo < hi)
		{
			size_t mid = (lo + hi) / 2;
			uintptr_t base = (uintptr_t)pool->blobs[order[mid]].base;
			if (base <= addr)
				lo = mid + 1;
			else
				hi = mid;
		}
		if (lo == 0)
			return (size_t)-1;
		size_t i = order[lo - 1];
		uintptr_t start = (uintptr_t)pool->blobs[i].base;
		if (addr < start + pool->blobs[i].blocks * pool->stride)
			return i;
		return (size_t)-1;
	};

	for (FreeNode *n = pool->freeList; n != nullptr; n = n->next)
	{
		size_t i = findBlob((uintptr_t)n);
		if (i != (size_t)-1)
			++freeCount[i];
	}
	bool any = false;
	for (size_t i = 0; i < nblobs; ++i)
	{
		empty[i] = freeCount[i] == pool->blobs[i].blocks ? 1 : 0;
		any = any || empty[i] != 0;
	}
	if (!any)
	{
		free(order);
		free(freeCount);
		free(empty);
		return 0;
	}

	FreeNode *head = nullptr;
	for (FreeNode *n = pool->freeList; n != nullptr; )
	{
		FreeNode *next = n->next;
		size_t i = findBlob((uintptr_t)n);
		bool keep = i == (size_t)-1 || empty[i] == 0;
		if (keep)
		{
			n->next = head;
			head = n;
		}
		n = next;
	}
	pool->freeList = head;

	int released = 0;
	size_t w = 0;
	for (size_t r = 0; r < nblobs; ++r)
	{
		if (empty[r])
		{
			size_t bytes = pool->stride * pool->blobs[r].blocks;
			_aligned_free(pool->blobs[r].base);
			if (bytes > (size_t)INT_MAX || released > INT_MAX - (int)bytes)
				released = INT_MAX;
			else
				released += (int)bytes;
			pool->total -= (LONG)pool->blobs[r].blocks;
			pool->blobStat -= 1;
		}
		else
		{
			pool->blobs[w++] = pool->blobs[r];
		}
	}
	pool->blobCount = w;
	free(order);
	free(freeCount);
	free(empty);
	return released;
}

static void poolReset(GgcPool *pool)
{
	ExclusiveLock guard(&pool->lock);
	poolFreeBlobs(pool);
	pool->used = 0;
	pool->peak = 0;
	(void)poolAddBlob(pool, (size_t)pool->initial);
}

static bool poolOwns(GgcPool *pool, const void *p)
{
	ExclusiveLock guard(&pool->lock);
	uintptr_t addr = (uintptr_t)p;
	for (size_t i = 0; i < pool->blobCount; ++i)
	{
		uintptr_t start = (uintptr_t)pool->blobs[i].base + pool->header;
		uintptr_t end = (uintptr_t)pool->blobs[i].base + pool->blobs[i].blocks * pool->stride;
		if (addr >= start && addr < end && (addr - start) % pool->stride == 0)
			return true;
	}
	return false;
}

static void poolStats(const GgcPool *pool, GgcPoolStats *out)
{
	if (out == nullptr)
		return;
	ExclusiveLock guard(const_cast<SRWLOCK *>(&pool->lock));
	out->blockSize = (int)pool->blockSize;
	out->initial = pool->initial;
	out->overflow = pool->overflow;
	out->used = (int)pool->used;
	out->total = (int)pool->total;
	out->peak = (int)pool->peak;
	out->blobs = (int)pool->blobStat;
}

static void registryPush(Registry *reg, GgcPool *pool)
{
	if (reg->poolCount == reg->poolCap)
	{
		int cap = reg->poolCap == 0 ? 16 : reg->poolCap * 2;
		GgcPool **grown = (GgcPool **)realloc(reg->pools, (size_t)cap * sizeof(GgcPool *));
		if (grown == nullptr)
			abort();
		reg->pools = grown;
		reg->poolCap = cap;
	}
	reg->pools[reg->poolCount++] = pool;
}

static bool registryIsDma(const Registry *reg, const GgcPool *pool)
{
	for (int i = 0; i < kDmaCount; ++i)
	{
		if (reg->dma[i] == pool)
			return true;
	}
	return false;
}

static SizeRec *registryLookup(Registry *reg, const char *name)
{
	for (int i = 0; i < reg->sizeCount; ++i)
	{
		if (strcmp(reg->sizes[i].name, name) == 0)
			return &reg->sizes[i];
	}
	return nullptr;
}

static GgcPool *registryFindLocked(Registry *reg, const char *name)
{
	for (int i = 0; i < reg->poolCount; ++i)
	{
		if (strcmp(reg->pools[i]->name, name) == 0)
			return reg->pools[i];
	}
	return nullptr;
}

static GgcPool *registryCreate(Registry *reg, const char *name, size_t blockSize, int initial, int overflow)
{
	ExclusiveLock guard(&reg->lock);
	if (GgcPool *existing = registryFindLocked(reg, name))
		return existing;
	if (initial <= 0)
	{
		if (SizeRec *rec = registryLookup(reg, name))
		{
			initial = rec->initial;
			overflow = rec->overflow;
		}
	}
	GgcPool *pool = poolNew(name, blockSize, 0, initial, overflow);
	if (pool == nullptr)
		return nullptr;
	registryPush(reg, pool);
	return pool;
}

static void registryInit(Registry *reg)
{
	InitializeSRWLock(&reg->lock);
	reg->sizeCount = kPoolSizeCount;
	reg->sizes = (SizeRec *)malloc((size_t)kPoolSizeCount * sizeof(SizeRec));
	if (reg->sizes == nullptr)
		abort();	// one-time startup: 690 * 16 bytes; without it nothing works
	for (int i = 0; i < kPoolSizeCount; ++i)
	{
		reg->sizes[i].name = kPoolSizes[i].name;
		reg->sizes[i].initial = kPoolSizes[i].initial;
		reg->sizes[i].overflow = kPoolSizes[i].overflow;
	}
	loadIni(reg->sizes, reg->sizeCount);
	for (int i = 0; i < kDmaCount; ++i)
	{
		GgcPool *pool = poolNew(kDmaRows[i].name, kDmaRows[i].blockSize, kDmaHeaderBytes, kDmaRows[i].initial, kDmaRows[i].overflow);
		if (pool == nullptr)
			abort();
		reg->dma[i] = pool;
		registryPush(reg, pool);
	}
}

static BOOL CALLBACK registryInitOnce(PINIT_ONCE, PVOID, PVOID *)
{
	registryInit(&g_registry);
	return TRUE;
}

static Registry *registry()
{
	InitOnceExecuteOnce(&g_registryOnce, registryInitOnce, nullptr, nullptr);
	return &g_registry;
}

static int dmaClassFor(const Registry *reg, size_t n)
{
	for (int i = 0; i < kDmaCount; ++i)
	{
		if (reg->dma[i]->blockSize >= n)
			return i;
	}
	return -1;
}

static void *dmaAlloc(Registry *reg, size_t n, bool zero)
{
	int clazz = dmaClassFor(reg, n);
	if (clazz >= 0)
	{
		unsigned char *base = (unsigned char *)poolAllocRaw(reg->dma[clazz], zero);
		if (base == nullptr)
			return nullptr;
		DmaHeader *header = (DmaHeader *)base;
		header->magic = kDmaMagic;
		header->clazz = (uint32_t)clazz;
		header->rawSize = 0;
		return base + kDmaHeaderBytes;
	}

	// SIZE_MAX guard: total + (kBlobAlign - 1) below must not wrap. Rust's
	// Layout::from_size_align rejected these sizes (size must fit isize::MAX);
	// without this check a request in [SIZE_MAX-30, SIZE_MAX-16] rounds down
	// to a tiny allocation and the memset/write below corrupt the heap.
	if (n > SIZE_MAX - kDmaHeaderBytes - (kBlobAlign - 1))
		return nullptr;
	size_t total = n + kDmaHeaderBytes;
	size_t allocBytes = (total + (kBlobAlign - 1)) & ~(kBlobAlign - 1);
	unsigned char *base = (unsigned char *)_aligned_malloc(allocBytes, kBlobAlign);
	if (base == nullptr)
		return nullptr;
	if (zero && n > 0)
		memset(base + kDmaHeaderBytes, 0, n);
	InterlockedIncrement(&reg->rawBlocks);
	DmaHeader *header = (DmaHeader *)base;
	header->magic = kDmaMagic;
	header->clazz = kDmaRawClass;
	header->rawSize = total;
	return base + kDmaHeaderBytes;
}

static void dmaFree(Registry *reg, void *p)
{
	if (p == nullptr)
		return;
	unsigned char *base = (unsigned char *)p - kDmaHeaderBytes;
	DmaHeader *header = (DmaHeader *)base;
	if (header->magic != kDmaMagic)
	{
		ggcFault("ggc-memory: invalid or double free");
		return;
	}
	if (header->clazz == kDmaRawClass)
	{
		header->magic = 0;
		InterlockedDecrement(&reg->rawBlocks);
		_aligned_free(base);
		return;
	}
	if (header->clazz < (uint32_t)kDmaCount)
	{
		poolFreeRaw(reg->dma[header->clazz], base);
	}
	else
		ggcFault("ggc-memory: corrupt DMA header");
}

extern "C"
{

void ggc_mem_init(void)
{
	(void)registry();
}

const GgcPool *ggc_pool_create(const char *name, int blockSize, int initial, int overflow)
{
	if (name == nullptr || blockSize <= 0)
		return nullptr;
	return registryCreate(registry(), name, (size_t)blockSize, initial, overflow);
}

const GgcPool *ggc_pool_find(const char *name)
{
	if (name == nullptr)
		return nullptr;
	Registry *reg = registry();
	ExclusiveLock guard(&reg->lock);
	return registryFindLocked(reg, name);
}

void ggc_pool_destroy(const GgcPool *pool)
{
	if (pool == nullptr)
		return;
	Registry *reg = registry();
	ExclusiveLock guard(&reg->lock);
	if (registryIsDma(reg, pool))
		return;
	for (int i = 0; i < reg->poolCount; ++i)
	{
		if (reg->pools[i] == pool)
		{
			memmove(&reg->pools[i], &reg->pools[i + 1], (size_t)(reg->poolCount - i - 1) * sizeof(GgcPool *));
			--reg->poolCount;
			poolDestroy((GgcPool *)pool);
			return;
		}
	}
}

int ggc_pool_count(void)
{
	Registry *reg = registry();
	ExclusiveLock guard(&reg->lock);
	return reg->poolCount;
}

const GgcPool *ggc_pool_at(int index)
{
	if (index < 0)
		return nullptr;
	Registry *reg = registry();
	ExclusiveLock guard(&reg->lock);
	if (index >= reg->poolCount)
		return nullptr;
	return reg->pools[index];
}

void ggc_pools_reset_all(void)
{
	Registry *reg = registry();
	ExclusiveLock guard(&reg->lock);
	for (int i = 0; i < reg->poolCount; ++i)
		poolReset(reg->pools[i]);
}

void *ggc_pool_alloc(const GgcPool *pool, int zero)
{
	return poolAlloc((GgcPool *)pool, zero != 0);
}

void ggc_pool_free(const GgcPool *pool, void *p)
{
	if (p == nullptr)
		return;
#ifndef NDEBUG
	// wrong-pool free: pushing a foreign block onto this pool's free list
	// would hand the same address to two owners. Skip (leak, not corrupt).
	if (!poolOwns((GgcPool *)pool, p))
	{
		ggcFault("ggc-memory: block is not from this pool");
		return;
	}
#endif
	poolFree((GgcPool *)pool, p);
}

const char *ggc_pool_name(const GgcPool *pool)
{
	return pool->name;
}

int ggc_pool_block_size(const GgcPool *pool)
{
	return (int)pool->blockSize;
}

int ggc_pool_used(const GgcPool *pool)
{
	ExclusiveLock guard(const_cast<SRWLOCK *>(&pool->lock));
	return (int)pool->used;
}

void ggc_pool_stats(const GgcPool *pool, GgcPoolStats *out)
{
	poolStats(pool, out);
}

int ggc_pool_owns(const GgcPool *pool, const void *p)
{
	return poolOwns((GgcPool *)pool, p) ? 1 : 0;
}

int ggc_pool_release_empties(const GgcPool *pool)
{
	return poolReleaseEmpties((GgcPool *)pool);
}

void ggc_pool_reset(const GgcPool *pool)
{
	poolReset((GgcPool *)pool);
}

void *ggc_dma_alloc(size_t size, int zero)
{
	return dmaAlloc(registry(), size, zero != 0);
}

void ggc_dma_free(void *p)
{
	dmaFree(registry(), p);
}

size_t ggc_dma_actual_size(size_t size)
{
	Registry *reg = registry();
	int clazz = dmaClassFor(reg, size);
	if (clazz < 0)
		return size;
	return reg->dma[clazz]->blockSize;
}

void ggc_dma_reset(void)
{
	Registry *reg = registry();
	for (int i = 0; i < kDmaCount; ++i)
		poolReset(reg->dma[i]);
}

int ggc_dma_pool_count(void)
{
	(void)registry();
	return kDmaCount;
}

const GgcPool *ggc_dma_pool_at(int index)
{
	Registry *reg = registry();
	if (index < 0)
		index = 0;
	if (index >= kDmaCount)
		return nullptr;
	return reg->dma[index];
}

int ggc_dma_raw_blocks(void)
{
	return (int)registry()->rawBlocks;
}

/* Debug-only: install a fault recorder to observe allocator-misuse detection
   (double free, invalid free, corrupt header) without aborting. Passing NULL
   restores the default behaviour (print + break into the debugger). Only the
   first hook call races with nothing: it is meant to be installed once, from
   the test main, before worker threads start. */
void ggc_debug_set_fault_hook(void (*hook)(const char *reason))
{
#ifndef NDEBUG
	g_faultHook = hook;
#else
	(void)hook;
#endif
}

} // extern "C"
