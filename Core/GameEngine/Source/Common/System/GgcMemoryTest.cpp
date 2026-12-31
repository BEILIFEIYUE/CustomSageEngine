// Behaviour checks for the C++ memory pools. Built and run in two
// configurations: NDEBUG (like the game's release build) and debug (with the
// allocator-misuse detections active; see cse_debug_set_fault_hook).

#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <thread>

#include "Common/cse_memory.h"

static LONG g_fails = 0;

#define CHECK(...) \
	do \
	{ \
		if (!(__VA_ARGS__)) \
		{ \
			std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__); \
			InterlockedIncrement(&g_fails); \
		} \
	} while (0)

static bool writeIni()
{
	char path[32768];
	DWORD n = GetModuleFileNameA(nullptr, path, (DWORD)sizeof(path));
	if (n == 0 || n >= sizeof(path))
		return false;
	char *slash = nullptr;
	for (char *s = path; *s != '\0'; ++s)
	{
		if (*s == '\\' || *s == '/')
			slash = s;
	}
	if (slash == nullptr)
		return false;
	slash[1] = '\0';
	char dir[32768];
	std::snprintf(dir, sizeof(dir), "%sData", path);
	CreateDirectoryA(dir, nullptr);
	std::snprintf(dir, sizeof(dir), "%sData\\INI", path);
	CreateDirectoryA(dir, nullptr);
	std::snprintf(dir, sizeof(dir), "%sData\\INI\\MemoryPools.ini", path);
	FILE *fp = std::fopen(dir, "wb");
	if (fp == nullptr)
		return false;
	const char *text =
		"; comment\n"
		"DRAWABLE 1001 3\n"
		" weapon 7x 0\n"
		"bogus 1\n"
		";Weapon 9 9\n"
		"WEAPONBONUSUPGRADE 10 10\n"
		"PARTITIONCONTACTLISTNODE 2147483647 3\n";
	std::fputs(text, fp);
	std::fclose(fp);
	return true;
}

static void checkTableAndIni()
{
	CHECK(cse_dma_pool_count() == 7);
	CHECK(cse_pool_count() == 7);
	CHECK(cse_pool_find("dmaPool_1024") != nullptr);

	const GgcPool *drawable = cse_pool_create("Drawable", 200, -1, -1);
	CHECK(drawable != nullptr);
	GgcPoolStats stats;
	cse_pool_stats(drawable, &stats);
	CHECK(stats.initial == 1004);
	CHECK(stats.overflow == 4);
	CHECK(stats.blockSize == 200);
	CHECK(cse_pool_create("Drawable", 200, -1, -1) == drawable);
	CHECK(cse_pool_find("Drawable") == drawable);
	CHECK(cse_pool_create("NoSuchPool", 32, -1, -1) == nullptr);

	const GgcPool *weapon = cse_pool_create("Weapon", 16, -1, -1);
	cse_pool_stats(weapon, &stats);
	CHECK(stats.initial == 8);
	CHECK(stats.overflow == 4);

	const GgcPool *upgrade = cse_pool_create("WeaponBonusUpgrade", 16, -1, -1);
	cse_pool_stats(upgrade, &stats);
	CHECK(stats.initial == 12);
	CHECK(stats.overflow == 12);

	const GgcPool *sell = cse_pool_create("ObjectSellInfo", 8, -1, -1);
	cse_pool_stats(sell, &stats);
	CHECK(stats.initial == 16);
	CHECK(stats.overflow == 16);

	// INT_MAX initial count in the INI: the round-up must clamp instead of
	// overflowing to a negative count (signed overflow is UB; a negative
	// count used to be rejected by the initial<=0 check, a positive clamped
	// count is rejected cleanly by the blob allocation). Either way the pool
	// cannot exist - 2 billion blocks will not fit in memory - so the
	// observable contract is: fail fast and cleanly, no crash, no hang.
	const GgcPool *clamp = cse_pool_create("PartitionContactListNode", 32, -1, -1);
	CHECK(clamp == nullptr);

	const GgcPool *dma = cse_dma_pool_at(0);
	cse_pool_destroy(dma);
	CHECK(cse_pool_find("dmaPool_16") == dma);
}

static void checkPoolBehaviour()
{
	const GgcPool *pool = cse_pool_create("growth", 24, 4, 2);
	void *blocks[7];
	for (int i = 0; i < 7; ++i)
	{
		blocks[i] = cse_pool_alloc(pool, 1);
		CHECK(blocks[i] != nullptr);
		CHECK(((uintptr_t)blocks[i] % 8) == 0);
	}
	GgcPoolStats stats;
	cse_pool_stats(pool, &stats);
	CHECK(stats.used == 7);
	CHECK(stats.total == 8);
	CHECK(stats.blobs == 3);
	CHECK(stats.peak == 7);
	for (int i = 0; i < 7; ++i)
		cse_pool_free(pool, blocks[i]);
	cse_pool_stats(pool, &stats);
	CHECK(stats.used == 0);
	CHECK(stats.peak == 7);

	const GgcPool *fixed = cse_pool_create("fixed", 16, 4, 0);
	for (int i = 0; i < 4; ++i)
		CHECK(cse_pool_alloc(fixed, 0) != nullptr);
	CHECK(cse_pool_alloc(fixed, 0) == nullptr);

	const GgcPool *zeroed = cse_pool_create("zeroed", 64, 4, 4);
	unsigned char *a = (unsigned char *)cse_pool_alloc(zeroed, 0);
	std::memset(a, 0xAB, 64);
	cse_pool_free(zeroed, a);
	unsigned char *b = (unsigned char *)cse_pool_alloc(zeroed, 1);
	CHECK(a == b);
	bool allZero = true;
	for (int i = 0; i < 64; ++i)
		allZero = allZero && b[i] == 0;
	CHECK(allZero);
	cse_pool_free(zeroed, b);

	const GgcPool *rel = cse_pool_create("release", 32, 4, 4);
	void *held[12];
	for (int i = 0; i < 12; ++i)
		held[i] = cse_pool_alloc(rel, 0);
	cse_pool_stats(rel, &stats);
	CHECK(stats.blobs == 3);
	for (int i = 4; i < 12; ++i)
		cse_pool_free(rel, held[i]);
	int released = cse_pool_release_empties(rel);
	CHECK(released == 2 * 4 * 32);
	cse_pool_stats(rel, &stats);
	CHECK(stats.blobs == 1);
	CHECK(stats.total == 4);
	CHECK(stats.used == 4);
	for (int i = 0; i < 4; ++i)
		cse_pool_free(rel, held[i]);
	cse_pool_reset(rel);
	cse_pool_stats(rel, &stats);
	CHECK(stats.blobs == 1);
	CHECK(stats.total == 4);
	CHECK(stats.used == 0);
	CHECK(stats.peak == 0);

	const GgcPool *own = cse_pool_create("owns", 5, 4, 4);
	CHECK(cse_pool_block_size(own) == 8);
	void *p = cse_pool_alloc(own, 0);
	CHECK(cse_pool_owns(own, p) == 1);
	CHECK(cse_pool_owns(own, (unsigned char *)p + 1) == 0);
	cse_pool_free(own, p);

	// --- destroy / recreate lifecycle ---
	const char *dn = "destroyMe";
	const GgcPool *d1 = cse_pool_create(dn, 32, 4, 4);
	CHECK(d1 != nullptr);
	void *db = cse_pool_alloc(d1, 0);
	CHECK(db != nullptr);
	cse_pool_free(d1, db);
	const int before = cse_pool_count();
	cse_pool_destroy(d1);
	CHECK(cse_pool_count() == before - 1);
	CHECK(cse_pool_find(dn) == nullptr);	// gone from the registry
	const GgcPool *d2 = cse_pool_create(dn, 32, 4, 4);
	// The new pool may legitimately land on the same address as the destroyed
	// one (the heap often reuses the just-freed GgcPool-sized block); the old
	// handle is logically dead either way. Assert behaviour, not addresses:
	// a fresh, empty, usable pool comes back.
	CHECK(d2 != nullptr);
	CHECK(cse_pool_used(d2) == 0);
	void *d2b = cse_pool_alloc(d2, 0);
	CHECK(d2b != nullptr);
	CHECK(cse_pool_owns(d2, d2b) == 1);
	cse_pool_free(d2, d2b);
	cse_pool_destroy(d2);	// destroy with the pool idle is the documented use

	// --- pool_at bounds ---
	CHECK(cse_pool_at(cse_pool_count()) == nullptr);
	CHECK(cse_pool_at(-1) == nullptr);
	CHECK(cse_pool_at(0) != nullptr);

	// --- reset_all resets blocks but keeps the registry ---
	void *rb = cse_pool_alloc(cse_pool_at(0), 0);
	CHECK(rb != nullptr);
	const int poolsBefore = cse_pool_count();
	cse_pools_reset_all();
	CHECK(cse_pool_count() == poolsBefore);
	CHECK(cse_pool_used(cse_pool_at(0)) == 0);

	// --- dma_reset returns every class pool to empty ---
	void *d1p = cse_dma_alloc(40, 0);	// class-64 block
	void *d2p = cse_dma_alloc(3000, 0);	// raw block
	CHECK(d1p != nullptr && d2p != nullptr);
	cse_dma_reset();
	for (int i = 0; i < cse_dma_pool_count(); ++i)
		CHECK(cse_pool_used(cse_dma_pool_at(i)) == 0);
	// dma_reset invalidates every class block: d1p is dead now, and freeing
	// it would both read freed memory and link a dangling pointer into the
	// new free list - a contract violation, not something to test here.
	// Raw blocks are owned by the system allocator and survive dma_reset,
	// so d2p is still live and must be freed normally.
	cse_dma_free(d2p);
	CHECK(cse_dma_raw_blocks() == 0);
}

static void checkDma()
{
	const size_t sizes[] = { 0, 1, 16, 17, 100, 1024, 1025, 70000 };
	void *ptrs[8];
	for (int i = 0; i < 8; ++i)
	{
		unsigned char *p = (unsigned char *)cse_dma_alloc(sizes[i], 1);
		ptrs[i] = p;
		CHECK(p != nullptr);
		CHECK(((uintptr_t)p % 16) == 0);
		bool allZero = true;
		for (size_t b = 0; b < sizes[i]; ++b)
			allZero = allZero && p[b] == 0;
		CHECK(allZero);
	}
	CHECK(cse_dma_actual_size(17) == 32);
	CHECK(cse_dma_actual_size(5000) == 5000);

	// raw-path overflow guards: every size whose aligned total would wrap
	// SIZE_MAX must fail cleanly (Rust's Layout check rejected these too)
	for (size_t bad : { (size_t)-1, (size_t)-2, (size_t)-15, (size_t)-16, (size_t)-17, (size_t)-31, (size_t)-32 })
		CHECK(cse_dma_alloc(bad, 1) == nullptr);

	for (int i = 0; i < 8; ++i)
		cse_dma_free(ptrs[i]);
	CHECK(cse_dma_raw_blocks() == 0);

	void *again = cse_dma_alloc(40, 0);
	const GgcPool *slot = cse_dma_pool_at(2);
	cse_dma_free(again);
	cse_dma_free(again);
	CHECK(cse_pool_used(slot) == 0);
}

static void hammer(const GgcPool *pool, int threadId)
{
	void *held[40];
	size_t vals[40];
	int count = 0;
	for (int i = 0; i < 5000; ++i)
	{
		void *b = cse_pool_alloc(pool, 0);
		if (b == nullptr)
		{
			std::fprintf(stderr, "FAIL concurrent alloc\n");
			InterlockedIncrement(&g_fails);
			break;
		}
		size_t v = (size_t)threadId * 1000000u + (size_t)i;
		std::memcpy(b, &v, sizeof(v));
		held[count] = b;
		vals[count] = v;
		++count;
		if (count > 32)
		{
			int idx = i % count;
			size_t got = 0;
			std::memcpy(&got, held[idx], sizeof(got));
			if (got != vals[idx])
			{
				std::fprintf(stderr, "FAIL concurrent value\n");
				InterlockedIncrement(&g_fails);
			}
			cse_pool_free(pool, held[idx]);
			held[idx] = held[count - 1];
			vals[idx] = vals[count - 1];
			--count;
		}
	}
	for (int i = 0; i < count; ++i)
		cse_pool_free(pool, held[i]);
}

static void checkConcurrent()
{
	const GgcPool *pool = cse_pool_create("concurrent", 48, 64, 64);
	std::thread threads[4];
	for (int i = 0; i < 4; ++i)
		threads[i] = std::thread(hammer, pool, i);
	for (int i = 0; i < 4; ++i)
		threads[i].join();
	CHECK(cse_pool_used(pool) == 0);
}

// Allocator-misuse detection checks.
//
// What is actually detectable (see GgcMemory.cpp):
//  - Named-pool double free: caught in debug builds by the free-list walk;
//    the free is skipped (leak, not corruption).
//  - DMA immediate double free: caught unconditionally by the header magic,
//    because a freed block's first 8 bytes (the free-list link, 16-byte
//    aligned, low 4 bits zero) can never equal the magic (low 4 bits 0x4).
//  - DMA stale free after reallocation: outside the allocator's contract -
//    ownership is not tracked (see the ownership contract note in
//    GgcMemory.cpp and cse_memory.h); the next free of that block hits the
//    magic check and the block is leaked rather than returned twice.
// The fault hook (debug builds) records faults so these run without dying.

static LONG g_faultRecorded = 0;
static char g_lastFault[64];

// Runs only from the faulting thread; checkDetection is single-threaded, so
// plain stores are fine (the InterlockedIncrement keeps the counter usable
// even if a fault ever fires from a worker thread).
static void faultRecorder(const char *reason)
{
	InterlockedIncrement(&g_faultRecorded);
	const char *needle = nullptr;
	for (const char *s = reason; *s != '\0'; ++s)
	{
		if (s[0] == ':' && s[1] == ' ')
		{
			needle = s + 2;
			break;
		}
	}
	if (needle == nullptr)
		needle = reason;
	const char *src = needle;
	char *dst = g_lastFault;
	while (*src != '\0' && dst < g_lastFault + sizeof(g_lastFault) - 1)
		*dst++ = *src++;
	*dst = '\0';
}

static void checkDetection()
{
	// named pool double free
	const GgcPool *pool = cse_pool_create("doublefree", 64, 4, 4);
	void *a = cse_pool_alloc(pool, 0);
	CHECK(a != nullptr);
	cse_pool_free(pool, a);
	cse_pool_free(pool, a);	// double free: debug skips it, release re-links
	GgcPoolStats stats;
	cse_pool_stats(pool, &stats);
#ifndef NDEBUG
	CHECK(stats.used == 0);	// second free skipped: the free list stays sound
	CHECK(g_faultRecorded >= 1);
	CHECK(std::strcmp(g_lastFault, "double free in named pool") == 0);
#else
	// release: known limitation, block re-links (self-loop); require survival
	CHECK(stats.used == -1);
#endif

	// --- DMA immediate double free: caught by magic in both configs ---
	// (a freed class block's first 8 bytes become the free-list link, whose
	// low 4 bits are zero; the magic's low nibble is 4, so a freed block can
	// never pass the magic check again)
	const GgcPool *slot64 = cse_dma_pool_at(2);	// 40 bytes -> 64-byte class
	void *p1 = cse_dma_alloc(40, 0);
	CHECK(p1 != nullptr);
	CHECK(cse_pool_used(slot64) == 1);
	cse_dma_free(p1);
	CHECK(cse_pool_used(slot64) == 0);
#ifndef NDEBUG
	const LONG before = g_faultRecorded;
#endif
	cse_dma_free(p1);	// immediate double free: skipped, magic is gone
	CHECK(cse_pool_used(slot64) == 0);	// skipped in BOTH configs
#ifndef NDEBUG
	CHECK(g_faultRecorded > before);
	CHECK(std::strcmp(g_lastFault, "invalid or double free") == 0);
#endif

	// --- wrong-pool free: skipped in debug, documented degradation in release ---
	const GgcPool *poolA = cse_pool_create("poolA", 64, 4, 4);
	const GgcPool *poolB = cse_pool_create("poolB", 64, 4, 4);
	void *fromA = cse_pool_alloc(poolA, 0);
	CHECK(fromA != nullptr);
#ifndef NDEBUG
	const LONG beforeWrongPool = g_faultRecorded;
#endif
	cse_pool_free(poolB, fromA);	// wrong pool
#ifndef NDEBUG
	CHECK(g_faultRecorded > beforeWrongPool);
	CHECK(std::strcmp(g_lastFault, "block is not from this pool") == 0);
	CHECK(cse_pool_used(poolB) == 0);	// not linked into B's free list
#endif
	cse_pool_free(poolA, fromA);	// correct pool: works after the rejection
	CHECK(cse_pool_used(poolA) == 0);

	// --- DMA stale free after reallocation: outside the contract ---
	// (ownership is not tracked by design; callers must free exactly once.
	// This documents the actual behaviour when the contract is broken.)
	void *q1 = cse_dma_alloc(48, 0);
	CHECK(q1 != nullptr);
	cse_dma_free(q1);
	void *q2 = cse_dma_alloc(48, 0);	// same block, new allocation
	CHECK(q2 == q1);	// LIFO free list hands the same block back
	cse_dma_free(q1);	// stale: frees q2's block back to the pool (undetected)
	// q2 now refers to a block on the free list: this free is an immediate
	// double free and IS caught by the magic check
	cse_dma_free(q2);
	CHECK(cse_dma_raw_blocks() == 0);

	cse_debug_set_fault_hook(nullptr);
}

int main()
{
	if (!writeIni())
	{
		std::fprintf(stderr, "FAIL could not write MemoryPools.ini\n");
		return 1;
	}
	// install first: checkDma deliberately double-frees a pointer, which in
	// a debug build trips the magic check before checkDetection runs
	cse_debug_set_fault_hook(faultRecorder);
	checkTableAndIni();
	checkPoolBehaviour();
	checkDma();
	checkConcurrent();
	checkDetection();
	if (g_fails != 0)
	{
		std::fprintf(stderr, "%d check(s) failed\n", g_fails);
		return 1;
	}
	std::printf("cse_memory_test: ok\n");
	return 0;
}
