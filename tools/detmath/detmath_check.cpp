// CustomSageEngine (M1, the four-line plan): checks that a build of CORE-MATH gives the same bits as another, and how far the
// C runtime's functions are from it.
//
//   detmath_check hash [threads]      every float input of the one-argument float functions; pseudo-random inputs
//                                     (fixed seed) of the others: one line per function with a hash of the outputs
//   detmath_check vslibm [threads]    the same inputs: how many outputs differ from the C runtime's function
//
// Built three ways: REF (GCC, the original C sources), the port compiled by clang++ in MSVC emulation (Linux), and
// MSVC (Windows, tools/detmath). The hash lines of all three must be identical.

#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#ifdef _MSC_VER
#include <float.h>
#endif

#if defined(DETMATH_REF)
#define CM_DECL extern "C"
#else
#define CM_DECL
#endif

CM_DECL float cr_sinf(float);
CM_DECL float cr_cosf(float);
CM_DECL float cr_tanf(float);
CM_DECL float cr_asinf(float);
CM_DECL float cr_acosf(float);
CM_DECL float cr_atanf(float);
CM_DECL float cr_atan2f(float, float);
CM_DECL float cr_expf(float);
CM_DECL float cr_logf(float);
CM_DECL float cr_log10f(float);
CM_DECL float cr_powf(float, float);
CM_DECL double cr_sin(double);
CM_DECL double cr_cos(double);
CM_DECL double cr_tan(double);
CM_DECL double cr_asin(double);
CM_DECL double cr_acos(double);
CM_DECL double cr_atan(double);
CM_DECL double cr_atan2(double, double);
CM_DECL double cr_exp(double);
CM_DECL double cr_log(double);
CM_DECL double cr_pow(double, double);

namespace
{

struct F1 { const char *name; float (*cm)(float); float (*lib)(float); };
struct F2 { const char *name; float (*cm)(float, float); float (*lib)(float, float); };
struct D1 { const char *name; double (*cm)(double); double (*lib)(double); };
struct D2 { const char *name; double (*cm)(double, double); double (*lib)(double, double); };

float l_sinf(float x) { return sinf(x); }
float l_cosf(float x) { return cosf(x); }
float l_tanf(float x) { return tanf(x); }
float l_asinf(float x) { return asinf(x); }
float l_acosf(float x) { return acosf(x); }
float l_atanf(float x) { return atanf(x); }
float l_expf(float x) { return expf(x); }
float l_logf(float x) { return logf(x); }
float l_log10f(float x) { return log10f(x); }
float l_atan2f(float y, float x) { return atan2f(y, x); }
float l_powf(float x, float y) { return powf(x, y); }
double l_sin(double x) { return sin(x); }
double l_cos(double x) { return cos(x); }
double l_tan(double x) { return tan(x); }
double l_asin(double x) { return asin(x); }
double l_acos(double x) { return acos(x); }
double l_atan(double x) { return atan(x); }
double l_exp(double x) { return exp(x); }
double l_log(double x) { return log(x); }
double l_atan2(double y, double x) { return atan2(y, x); }
double l_pow(double x, double y) { return pow(x, y); }

const F1 kF1[] = { {"sinf", cr_sinf, l_sinf}, {"cosf", cr_cosf, l_cosf}, {"tanf", cr_tanf, l_tanf},
	{"asinf", cr_asinf, l_asinf}, {"acosf", cr_acosf, l_acosf}, {"atanf", cr_atanf, l_atanf},
	{"expf", cr_expf, l_expf}, {"logf", cr_logf, l_logf}, {"log10f", cr_log10f, l_log10f} };
const F2 kF2[] = { {"atan2f", cr_atan2f, l_atan2f}, {"powf", cr_powf, l_powf} };
const D1 kD1[] = { {"sin", cr_sin, l_sin}, {"cos", cr_cos, l_cos}, {"tan", cr_tan, l_tan}, {"asin", cr_asin, l_asin},
	{"acos", cr_acos, l_acos}, {"atan", cr_atan, l_atan}, {"exp", cr_exp, l_exp}, {"log", cr_log, l_log} };
const D2 kD2[] = { {"atan2", cr_atan2, l_atan2}, {"pow", cr_pow, l_pow} };

// std::bit_cast, not memcpy: MSVC 14.44 /O2 compiles an inlined memcpy from a 64-bit loop variable narrowed to 32 bits
// into a float as a value conversion ((float)u), checked 2026-10-31 (DEVLOG)
uint32_t bits(float f) { return std::bit_cast<uint32_t>(f); }
uint64_t bits(double d) { return std::bit_cast<uint64_t>(d); }
float as_f32(uint32_t u) { return std::bit_cast<float>(u); }
double as_f64(uint64_t u) { return std::bit_cast<double>(u); }

// a NaN result is hashed as one value (its payload is not part of the result)
uint64_t key(float f) { return f != f ? 0x7FC00000u : bits(f); }
uint64_t key(double d) { return d != d ? 0x7FF8000000000000ull : bits(d); }

uint64_t mix(uint64_t h, uint64_t v)
{
	h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
	return h * 0xFF51AFD7ED558CCDull;
}

struct Rng
{
	uint64_t s;
	explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 1) {}
	uint64_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
};

// the inputs of a double function: every kind of double, floats widened (the game's case), and the game's ranges
double dinput(Rng &r, int kind)
{
	const uint64_t u = r.next();
	switch (kind & 3)
	{
	case 0: return as_f64(u);                                         // any bit pattern
	case 1: return (double)as_f32((uint32_t)u);                       // a float, widened
	case 2: return (double)((int64_t)(u >> 11) - (1ll << 52)) * 0x1p-40;   // -4096..4096
	default: return (double)((int64_t)(u >> 11) - (1ll << 52)) * 0x1p-50;  // -4..4
	}
}

float finput(Rng &r, int kind)
{
	const uint64_t u = r.next();
	switch (kind & 3)
	{
	case 0: return as_f32((uint32_t)u);
	case 1: return (float)((int32_t)(u >> 32) >> 8) * 0x1p-11f;   // -4096..4096
	case 2: return (float)((int32_t)(u >> 32) >> 8) * 0x1p-21f;   // -4..4
	default: return (float)((int32_t)(u >> 32) >> 20) * 0.5f;     // small integers and halves
	}
}

const uint64_t kN = 1ull << 25;     // inputs per two-argument or double function

// the work in fixed chunks (taken by the threads in any order), hashed per chunk and combined in chunk order: the
// result does not depend on the number of threads
template <class Fn>
void parallel(int threads, uint64_t n, Fn fn, std::vector<uint64_t> &h, std::vector<uint64_t> &d)
{
	const uint64_t chunk = 1ull << 20, chunks = (n + chunk - 1) / chunk;
	h.assign(chunks, 0);
	d.assign(chunks, 0);
	std::atomic<uint64_t> next(0);
	std::vector<std::thread> ts;
	for (int t = 0; t < threads; ++t)
		ts.emplace_back([&]() {
			for (;;)
			{
				const uint64_t c = next++;
				if (c >= chunks) break;
				const uint64_t a = c * chunk, b = (a + chunk < n) ? a + chunk : n;
				fn(0, a, b, h[c], d[c]);
			}
		});
	for (auto &t : ts) t.join();
}

uint64_t combine(const std::vector<uint64_t> &h)
{
	uint64_t r = 0;
	for (uint64_t x : h) r = mix(r, x);
	return r;
}

uint64_t sum(const std::vector<uint64_t> &d)
{
	uint64_t r = 0;
	for (uint64_t x : d) r += x;
	return r;
}

} // namespace

int main(int argc, char **argv)
{
	const std::string mode = argc > 1 ? argv[1] : "hash";
	const int threads = argc > 2 ? atoi(argv[2]) : (int)std::thread::hardware_concurrency();
	const bool vs = mode == "vslibm";
	const char *only = argc > 3 ? argv[3] : nullptr;
#ifdef _MSC_VER
	if (getenv("DETMATH_FMA3_OFF")) { _set_FMA3_enable(0); printf("FMA3 off\n"); }
#endif
	std::vector<uint64_t> h, d;
	if (mode == "chunks" || mode == "dump")
	{
		// chunks <threads> <function>: the hash of each 2^20 floats; dump <threads> <function> <first> <count>: the
		// outputs (finding where two builds differ)
		for (const F1 &f : kF1)
		{
			if (!only || strcmp(only, f.name)) continue;
			if (mode == "chunks")
			{
				parallel(threads, 1ull << 32, [&](int, uint64_t a, uint64_t b, uint64_t &hh, uint64_t &) {
					for (uint64_t u = a; u < b; ++u) hh = mix(hh, key(f.cm(as_f32((uint32_t)u))));
				}, h, d);
				for (size_t c = 0; c < h.size(); ++c) printf("%zu %016llx\n", c, (unsigned long long)h[c]);
			}
			else
			{
				const uint64_t first = strtoull(argv[4], nullptr, 0), count = strtoull(argv[5], nullptr, 0);
				for (uint64_t u = first; u < first + count; ++u)
				{
					const float x = as_f32((uint32_t)u), y = f.cm(x);
					printf("%08llx %08x %a %a\n", (unsigned long long)u, (unsigned)key(y), (double)x, (double)y);
				}
			}
		}
		return 0;
	}
	for (const F1 &f : kF1)
	{
		if (only && strcmp(only, f.name)) continue;
		parallel(threads, 1ull << 32, [&](int, uint64_t a, uint64_t b, uint64_t &hh, uint64_t &dd) {
			// the hash of each thread covers a fixed range, so the combined hash does not depend on timing
			for (uint64_t u = a; u < b; ++u)
			{
				const float x = as_f32((uint32_t)u), y = f.cm(x);
				if (vs) { if (key(y) != key(f.lib(x))) ++dd; }
				else hh = mix(hh, key(y));
			}
		}, h, d);
		if (vs) printf("%-7s all 4294967296 floats: %llu differ from the C runtime\n", f.name, (unsigned long long)sum(d));
		else printf("%-7s all floats      %016llx\n", f.name, (unsigned long long)combine(h));
		fflush(stdout);
	}
	for (const F2 &f : kF2)
	{
		if (only && strcmp(only, f.name)) continue;
		parallel(threads, kN, [&](int, uint64_t a, uint64_t b, uint64_t &hh, uint64_t &dd) {
			for (uint64_t i = a; i < b; ++i)
			{
				Rng r(i);
				const float x = finput(r, (int)i), y = finput(r, (int)(i >> 2)), z = f.cm(x, y);
				if (vs) { if (key(z) != key(f.lib(x, y))) ++dd; }
				else hh = mix(hh, key(z));
			}
		}, h, d);
		if (vs) printf("%-7s %llu inputs: %llu differ from the C runtime\n", f.name, (unsigned long long)kN, (unsigned long long)sum(d));
		else printf("%-7s %llu inputs %016llx\n", f.name, (unsigned long long)kN, (unsigned long long)combine(h));
		fflush(stdout);
	}
	for (const D1 &f : kD1)
	{
		if (only && strcmp(only, f.name)) continue;
		parallel(threads, kN, [&](int, uint64_t a, uint64_t b, uint64_t &hh, uint64_t &dd) {
			for (uint64_t i = a; i < b; ++i)
			{
				Rng r(i);
				const double x = dinput(r, (int)i), y = f.cm(x);
				if (vs) { if (key(y) != key(f.lib(x))) ++dd; }
				else hh = mix(hh, key(y));
			}
		}, h, d);
		if (vs) printf("%-7s %llu inputs: %llu differ from the C runtime\n", f.name, (unsigned long long)kN, (unsigned long long)sum(d));
		else printf("%-7s %llu inputs %016llx\n", f.name, (unsigned long long)kN, (unsigned long long)combine(h));
		fflush(stdout);
	}
	for (const D2 &f : kD2)
	{
		if (only && strcmp(only, f.name)) continue;
		parallel(threads, kN, [&](int, uint64_t a, uint64_t b, uint64_t &hh, uint64_t &dd) {
			for (uint64_t i = a; i < b; ++i)
			{
				Rng r(i);
				const double x = dinput(r, (int)i), y = dinput(r, (int)(i >> 2)), z = f.cm(x, y);
				if (vs) { if (key(z) != key(f.lib(x, y))) ++dd; }
				else hh = mix(hh, key(z));
			}
		}, h, d);
		if (vs) printf("%-7s %llu inputs: %llu differ from the C runtime\n", f.name, (unsigned long long)kN, (unsigned long long)sum(d));
		else printf("%-7s %llu inputs %016llx\n", f.name, (unsigned long long)kN, (unsigned long long)combine(h));
		fflush(stdout);
	}
	return 0;
}
