// CustomSageEngine (M0, the four-line plan): unit tests for WWMath's header-only parts, and a measurement of which C runtime
// math functions give different results with the runtime's FMA3 code paths turned off.
//
//   wwmath_test            runs the tests; exit code 0 when all pass
//   wwmath_test --fma3 [s] for each math function the logic uses, evaluates sampled inputs (every s-th float bit
//                          pattern, default 4096) with FMA3 on and off and counts the results that differ
//
// Only headers are used (no link dependencies on the game's libraries).

#include "Precompiled/CppMacros.h"
#include "WWLib/always.h"
#include "wwmath.h"
#include "vector3.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <vector>

static int s_failed = 0;
static int s_checks = 0;

#define CHECK(cond) do { ++s_checks; if (!(cond)) { ++s_failed; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static uint32_t bitsOf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static float floatOf(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }

// A spread of float bit patterns: every sign and exponent with a few mantissas, plus special values.
static std::vector<float> samples()
{
	std::vector<float> v;
	const uint32_t mant[] = { 0u, 1u, 0x2AAAAAu, 0x400000u, 0x555555u, 0x7FFFFEu, 0x7FFFFFu };
	for (uint32_t sign = 0; sign < 2; ++sign)
		for (uint32_t e = 0; e < 256; ++e)
			for (uint32_t m : mant)
				v.push_back(floatOf((sign << 31) | (e << 23) | m));
	return v;
}

static void testBitFunctions()
{
	for (float f : samples())
	{
		const uint32_t u = bitsOf(f);
		CHECK(bitsOf(WWMath::Fabs(f)) == (u & 0x7FFFFFFFu));
		CHECK((uint32_t)WWMath::Float_As_Int(f) == u);
		CHECK(WWMath::Fast_Is_Float_Positive(f) == ((u & 0x80000000u) == 0));
		CHECK(WWMath::Is_Valid_Float(f) == ((u & 0x7F800000u) != 0x7F800000u));
		const double d = (double)f;
		CHECK(WWMath::Is_Valid_Double(d) == !(std::isnan(d) || std::isinf(d)));
	}
	CHECK(!WWMath::Is_Valid_Double(std::numeric_limits<double>::infinity()));
	CHECK(!WWMath::Is_Valid_Double(std::numeric_limits<double>::quiet_NaN()));
	CHECK(WWMath::Is_Valid_Double(1.0e300));
	CHECK(WWMath::Is_Valid_Double(-0.0));
}

static void testFloatToInt()
{
	// Chop truncates toward zero, Floor rounds down, for |f| < 2^30
	for (int i = -2000; i <= 2000; ++i)
	{
		const float fs[] = { i * 0.25f, i * 0.37f, i * 1000.5f, (float)i, i + 0.999f };
		for (float f : fs)
		{
			CHECK(WWMath::Float_To_Int_Chop(f) == (int)f);
			CHECK(WWMath::Float_To_Int_Floor(f) == (int)floorf(f));
		}
	}
	CHECK(WWMath::Float_To_Int_Chop(0.0f) == 0);
	CHECK(WWMath::Float_To_Int_Chop(-0.0f) == 0);
	CHECK(WWMath::Float_To_Int_Floor(-0.5f) == -1);
	CHECK(WWMath::Float_To_Int_Floor(1.0e9f) == 1000000000);
}

static void testScalar()
{
	CHECK(WWMath::Clamp(2.0f) == 1.0f);
	CHECK(WWMath::Clamp(-2.0f) == 0.0f);
	CHECK(WWMath::Clamp_Int(5, 0, 3) == 3);
	CHECK(WWMath::Sign(-3.0f) == -1.0f && WWMath::Sign(0.0f) == 0.0f && WWMath::Sign(2.0f) == 1.0f);
	CHECK(WWMath::Lerp(2.0f, 4.0f, 0.5f) == 3.0f);
	CHECK(WWMath::Inverse_Lerp(2.0f, 4.0f, 3.0f) == 0.5f);
	CHECK(WWMath::Is_Power_Of_2(64u) && !WWMath::Is_Power_Of_2(65u));
	CHECK(WWMath::Sqrt(16.0f) == 4.0f);
	CHECK(WWMath::Inv_Sqrt(4.0f) == 0.5f);
	const float a = WWMath::Normalize_Angle(3.0f * WWMATH_PI);
	CHECK(a >= -WWMATH_PI - 1e-5f && a <= WWMATH_PI + 1e-5f);
	CHECK(WWMath::Float_To_Long(-2.7f) == -2L);
	CHECK(WWMath::Float_To_Long(2.7) == 2L);
}

static void testNanInit()
{
#ifdef CSE_WWMATH_NAN_INIT
	Vector3 v;
	CHECK(v.X != v.X && v.Y != v.Y && v.Z != v.Z);
	printf("wwmath_test: built with CSE_WWMATH_NAN_INIT\n");
#endif
}

static void testVector3()
{
	Vector3 a(1.0f, 2.0f, 3.0f), b(4.0f, -5.0f, 6.0f);
	CHECK(Vector3::Dot_Product(a, b) == 1.0f * 4.0f + 2.0f * -5.0f + 3.0f * 6.0f);
	Vector3 c;
	Vector3::Cross_Product(a, b, &c);
	CHECK(c.X == 2.0f * 6.0f - 3.0f * -5.0f && c.Y == 3.0f * 4.0f - 1.0f * 6.0f && c.Z == 1.0f * -5.0f - 2.0f * 4.0f);
	Vector3 s = a + b;
	CHECK(s.X == 5.0f && s.Y == -3.0f && s.Z == 9.0f);
	Vector3 n(3.0f, 0.0f, 4.0f);
	CHECK(n.Length() == 5.0f);
	n.Normalize();
	CHECK(fabsf(n.Length() - 1.0f) < 1e-6f);
}

// ------------------------------------------------------------------------------------------------
// --fma3: which runtime functions does FMA3 change?
typedef float (*F1)(float);
typedef float (*F2)(float, float);
typedef double (*D1)(double);
typedef double (*D2)(double, double);

static float f_sin(float x) { return sinf(x); }
static float f_cos(float x) { return cosf(x); }
static float f_tan(float x) { return tanf(x); }
static float f_asin(float x) { return asinf(x); }
static float f_acos(float x) { return acosf(x); }
static float f_atan(float x) { return atanf(x); }
static float f_exp(float x) { return expf(x); }
static float f_log(float x) { return logf(x); }
static float f_log10(float x) { return log10f(x); }
static float f_sqrt(float x) { return sqrtf(x); }
static float f_atan2(float y, float x) { return atan2f(y, x); }
static float f_pow(float x, float y) { return powf(x, y); }
static double d_sin(double x) { return sin(x); }
static double d_cos(double x) { return cos(x); }
static double d_tan(double x) { return tan(x); }
static double d_asin(double x) { return asin(x); }
static double d_acos(double x) { return acos(x); }
static double d_atan(double x) { return atan(x); }
static double d_exp(double x) { return exp(x); }
static double d_log(double x) { return log(x); }
static double d_sqrt(double x) { return sqrt(x); }
static double d_atan2(double y, double x) { return atan2(y, x); }
static double d_pow(double x, double y) { return pow(x, y); }

static bool sameF(float a, float b) { return bitsOf(a) == bitsOf(b) || (a != a && b != b); }
static bool sameD(double a, double b) { uint64_t x, y; memcpy(&x, &a, 8); memcpy(&y, &b, 8); return x == y || (a != a && b != b); }

static void fma3Report(uint32_t step)
{
	struct { const char *name; F1 f; } f1[] = { {"sinf", f_sin}, {"cosf", f_cos}, {"tanf", f_tan}, {"asinf", f_asin}, {"acosf", f_acos},
		{"atanf", f_atan}, {"expf", f_exp}, {"logf", f_log}, {"log10f", f_log10}, {"sqrtf", f_sqrt} };
	struct { const char *name; D1 f; } d1[] = { {"sin", d_sin}, {"cos", d_cos}, {"tan", d_tan}, {"asin", d_asin}, {"acos", d_acos},
		{"atan", d_atan}, {"exp", d_exp}, {"log", d_log}, {"sqrt", d_sqrt} };
	struct { const char *name; F2 f; } f2[] = { {"atan2f", f_atan2}, {"powf", f_pow} };
	struct { const char *name; D2 f; } d2[] = { {"atan2", d_atan2}, {"pow", d_pow} };
	printf("FMA3 on/off, every %u-th float bit pattern (inputs from floats; double functions get the float widened)\n", step);
	printf("%-8s %12s %12s  first input that differs\n", "function", "inputs", "differ");
	for (auto &t : f1)
	{
		uint64_t n = 0, bad = 0; uint32_t first = 0;
		for (uint64_t u = 0; u <= 0xFFFFFFFFull; u += step)
		{
			const float x = floatOf((uint32_t)u);
			_set_FMA3_enable(1); const float a = t.f(x);
			_set_FMA3_enable(0); const float b = t.f(x);
			++n; if (!sameF(a, b)) { if (!bad) first = (uint32_t)u; ++bad; }
		}
		_set_FMA3_enable(1);
		printf("%-8s %12llu %12llu  %s%08X\n", t.name, (unsigned long long)n, (unsigned long long)bad, bad ? "0x" : "", bad ? first : 0u);
	}
	for (auto &t : d1)
	{
		uint64_t n = 0, bad = 0; uint32_t first = 0;
		for (uint64_t u = 0; u <= 0xFFFFFFFFull; u += step)
		{
			const double x = (double)floatOf((uint32_t)u);
			_set_FMA3_enable(1); const double a = t.f(x);
			_set_FMA3_enable(0); const double b = t.f(x);
			++n; if (!sameD(a, b)) { if (!bad) first = (uint32_t)u; ++bad; }
		}
		_set_FMA3_enable(1);
		printf("%-8s %12llu %12llu  %s%08X\n", t.name, (unsigned long long)n, (unsigned long long)bad, bad ? "0x" : "", bad ? first : 0u);
	}
	// two arguments: a grid of the game's typical range (-4096..4096 and small values) instead of all bit patterns
	std::vector<float> grid;
	for (int i = -2048; i <= 2048; i += 7) { grid.push_back(i * 2.0f); grid.push_back(i * 0.001f); }
	for (auto &t : f2)
	{
		uint64_t n = 0, bad = 0;
		for (float y : grid) for (float x : grid)
		{
			_set_FMA3_enable(1); const float a = t.f(y, x);
			_set_FMA3_enable(0); const float b = t.f(y, x);
			++n; if (!sameF(a, b)) ++bad;
		}
		_set_FMA3_enable(1);
		printf("%-8s %12llu %12llu  (grid)\n", t.name, (unsigned long long)n, (unsigned long long)bad);
	}
	for (auto &t : d2)
	{
		uint64_t n = 0, bad = 0;
		for (float y : grid) for (float x : grid)
		{
			_set_FMA3_enable(1); const double a = t.f(y, x);
			_set_FMA3_enable(0); const double b = t.f(y, x);
			++n; if (!sameD(a, b)) ++bad;
		}
		_set_FMA3_enable(1);
		printf("%-8s %12llu %12llu  (grid)\n", t.name, (unsigned long long)n, (unsigned long long)bad);
	}
	printf("FMA3 available and on by default: %d\n", _get_FMA3_enable());
}

int main(int argc, char **argv)
{
	if (argc >= 2 && strcmp(argv[1], "--fma3") == 0)
	{
		const uint32_t step = argc >= 3 ? (uint32_t)strtoul(argv[2], nullptr, 10) : 4096u;
		fma3Report(step ? step : 1u);
		return 0;
	}
	testBitFunctions();
	testFloatToInt();
	testScalar();
	testVector3();
	testNanInit();
	printf("wwmath_test: %d checks, %d failed\n", s_checks, s_failed);
	return s_failed ? 1 : 0;
}
