// Behaviour checks for the C++ memory pools. Built with NDEBUG, same as the game.

#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <thread>

#include "ggc_memory.h"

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
		"WEAPONBONUSUPGRADE 10 10\n";
	std::fputs(text, fp);
	std::fclose(fp);
	return true;
}

static void checkTableAndIni()
{
	CHECK(ggc_dma_pool_count() == 7);
	CHECK(ggc_pool_count() == 7);
	CHECK(ggc_pool_find("dmaPool_1024") != nullptr);

	const GgcPool *drawable = ggc_pool_create("Drawable", 200, -1, -1);
	CHECK(drawable != nullptr);
	GgcPoolStats stats;
	ggc_pool_stats(drawable, &stats);
	CHECK(stats.initial == 1004);
	CHECK(stats.overflow == 4);
	CHECK(stats.blockSize == 200);
	CHECK(ggc_pool_create("Drawable", 200, -1, -1) == drawable);
	CHECK(ggc_pool_find("Drawable") == drawable);
	CHECK(ggc_pool_create("NoSuchPool", 32, -1, -1) == nullptr);

	const GgcPool *weapon = ggc_pool_create("Weapon", 16, -1, -1);
	ggc_pool_stats(weapon, &stats);
	CHECK(stats.initial == 8);
	CHECK(stats.overflow == 4);

	const GgcPool *upgrade = ggc_pool_create("WeaponBonusUpgrade", 16, -1, -1);
	ggc_pool_stats(upgrade, &stats);
	CHECK(stats.initial == 12);
	CHECK(stats.overflow == 12);

	const GgcPool *sell = ggc_pool_create("ObjectSellInfo", 8, -1, -1);
	ggc_pool_stats(sell, &stats);
	CHECK(stats.initial == 16);
	CHECK(stats.overflow == 16);

	const GgcPool *dma = ggc_dma_pool_at(0);
	ggc_pool_destroy(dma);
	CHECK(ggc_pool_find("dmaPool_16") == dma);
}

static void checkPoolBehaviour()
{
	const GgcPool *pool = ggc_pool_create("growth", 24, 4, 2);
	void *blocks[7];
	for (int i = 0; i < 7; ++i)
	{
		blocks[i] = ggc_pool_alloc(pool, 1);
		CHECK(blocks[i] != nullptr);
		CHECK(((uintptr_t)blocks[i] % 8) == 0);
	}
	GgcPoolStats stats;
	ggc_pool_stats(pool, &stats);
	CHECK(stats.used == 7);
	CHECK(stats.total == 8);
	CHECK(stats.blobs == 3);
	CHECK(stats.peak == 7);
	for (int i = 0; i < 7; ++i)
		ggc_pool_free(pool, blocks[i]);
	ggc_pool_stats(pool, &stats);
	CHECK(stats.used == 0);
	CHECK(stats.peak == 7);

	const GgcPool *fixed = ggc_pool_create("fixed", 16, 4, 0);
	for (int i = 0; i < 4; ++i)
		CHECK(ggc_pool_alloc(fixed, 0) != nullptr);
	CHECK(ggc_pool_alloc(fixed, 0) == nullptr);

	const GgcPool *zeroed = ggc_pool_create("zeroed", 64, 4, 4);
	unsigned char *a = (unsigned char *)ggc_pool_alloc(zeroed, 0);
	std::memset(a, 0xAB, 64);
	ggc_pool_free(zeroed, a);
	unsigned char *b = (unsigned char *)ggc_pool_alloc(zeroed, 1);
	CHECK(a == b);
	bool allZero = true;
	for (int i = 0; i < 64; ++i)
		allZero = allZero && b[i] == 0;
	CHECK(allZero);
	ggc_pool_free(zeroed, b);

	const GgcPool *rel = ggc_pool_create("release", 32, 4, 4);
	void *held[12];
	for (int i = 0; i < 12; ++i)
		held[i] = ggc_pool_alloc(rel, 0);
	ggc_pool_stats(rel, &stats);
	CHECK(stats.blobs == 3);
	for (int i = 4; i < 12; ++i)
		ggc_pool_free(rel, held[i]);
	int released = ggc_pool_release_empties(rel);
	CHECK(released == 2 * 4 * 32);
	ggc_pool_stats(rel, &stats);
	CHECK(stats.blobs == 1);
	CHECK(stats.total == 4);
	CHECK(stats.used == 4);
	for (int i = 0; i < 4; ++i)
		ggc_pool_free(rel, held[i]);
	ggc_pool_reset(rel);
	ggc_pool_stats(rel, &stats);
	CHECK(stats.blobs == 1);
	CHECK(stats.total == 4);
	CHECK(stats.used == 0);
	CHECK(stats.peak == 0);

	const GgcPool *own = ggc_pool_create("owns", 5, 4, 4);
	CHECK(ggc_pool_block_size(own) == 8);
	void *p = ggc_pool_alloc(own, 0);
	CHECK(ggc_pool_owns(own, p) == 1);
	CHECK(ggc_pool_owns(own, (unsigned char *)p + 1) == 0);
	ggc_pool_free(own, p);
}

static void checkDma()
{
	const size_t sizes[] = { 0, 1, 16, 17, 100, 1024, 1025, 70000 };
	void *ptrs[8];
	for (int i = 0; i < 8; ++i)
	{
		unsigned char *p = (unsigned char *)ggc_dma_alloc(sizes[i], 1);
		ptrs[i] = p;
		CHECK(p != nullptr);
		CHECK(((uintptr_t)p % 16) == 0);
		bool allZero = true;
		for (size_t b = 0; b < sizes[i]; ++b)
			allZero = allZero && p[b] == 0;
		CHECK(allZero);
	}
	CHECK(ggc_dma_actual_size(17) == 32);
	CHECK(ggc_dma_actual_size(5000) == 5000);
	for (int i = 0; i < 8; ++i)
		ggc_dma_free(ptrs[i]);
	CHECK(ggc_dma_raw_blocks() == 0);

	void *again = ggc_dma_alloc(40, 0);
	const GgcPool *slot = ggc_dma_pool_at(2);
	ggc_dma_free(again);
	ggc_dma_free(again);
	CHECK(ggc_pool_used(slot) == 0);
}

static void hammer(const GgcPool *pool, int threadId)
{
	void *held[40];
	size_t vals[40];
	int count = 0;
	for (int i = 0; i < 5000; ++i)
	{
		void *b = ggc_pool_alloc(pool, 0);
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
			ggc_pool_free(pool, held[idx]);
			held[idx] = held[count - 1];
			vals[idx] = vals[count - 1];
			--count;
		}
	}
	for (int i = 0; i < count; ++i)
		ggc_pool_free(pool, held[i]);
}

static void checkConcurrent()
{
	const GgcPool *pool = ggc_pool_create("concurrent", 48, 64, 64);
	std::thread threads[4];
	for (int i = 0; i < 4; ++i)
		threads[i] = std::thread(hammer, pool, i);
	for (int i = 0; i < 4; ++i)
		threads[i].join();
	CHECK(ggc_pool_used(pool) == 0);
}

int main()
{
	if (!writeIni())
	{
		std::fprintf(stderr, "FAIL could not write MemoryPools.ini\n");
		return 1;
	}
	checkTableAndIni();
	checkPoolBehaviour();
	checkDma();
	checkConcurrent();
	if (g_fails != 0)
	{
		std::fprintf(stderr, "%d check(s) failed\n", g_fails);
		return 1;
	}
	std::printf("ggc_memory_test: ok\n");
	return 0;
}
