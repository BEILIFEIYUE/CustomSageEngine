// CustomSageEngine (M1, the four-line plan): build CORE-MATH (correctly rounded math functions, C written for GCC and Clang)
// with MSVC. Every CORE-MATH source file is compiled as C++ with this header forced in front of it (/FI). It
// supplies what MSVC lacks: unsigned __int128 (as the class ocn_cm::u128), the GCC builtins, __attribute__.
// The sources themselves are unchanged except for one line per file that picks this u128 (see
// Dependencies/core-math/README.CustomSageEngine.md).
//
// The results do not depend on how this is done: CORE-MATH's functions return the correctly rounded result, so any
// correct build returns the same bits. tools/detmath/check_linux.sh checks that against a GCC build of the original sources.
//
// OCN_CM_EMULATE_MSVC: only for that check on Linux (clang++): take the code paths MSVC takes.

#pragma once

#include <cerrno>
#include <cfenv>
#include <cinttypes>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

#include <errno.h>
#include <fenv.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

#if defined(_MSC_VER) && !defined(__clang__) && !defined(OCN_CM_EMULATE_MSVC)
#define OCN_CM_REAL_MSVC 1
#include <intrin.h>
#pragma warning(disable : 4068)     // unknown pragma (#pragma GCC ..., #pragma STDC FENV_ACCESS)
#pragma warning(disable : 4146)     // unary minus on an unsigned value (intended, as in C)
#pragma warning(disable : 4244 4267 4305 4310 4334 4018 4389 4100 4101 4189 4127 4456 4457 4459 4702 4723 4996)
#endif

#if defined(OCN_CM_EMULATE_MSVC)
// the Linux check (clang++): hide the GCC, Clang and x86-64 paths of the sources, as with MSVC
#undef __x86_64__
#undef __clang__
#ifndef _MSC_VER
#define _MSC_VER 1944
#endif
#endif

#define OCN_CM_PORT 1

#ifndef __ORDER_LITTLE_ENDIAN__
#define __ORDER_LITTLE_ENDIAN__ 1234
#define __ORDER_BIG_ENDIAN__ 4321
#endif
#ifndef __BYTE_ORDER__
#define __BYTE_ORDER__ __ORDER_LITTLE_ENDIAN__
#endif

// ---------------------------------------------------------------------------------------------------------------
// attributes and builtins
// ---------------------------------------------------------------------------------------------------------------

#define __attribute__(x)

namespace ocn_cm
{

inline int clz64(uint64_t x)
{
#if defined(OCN_CM_REAL_MSVC)
	unsigned long i;
	_BitScanReverse64(&i, x);
	return 63 - (int)i;
#else
	int n = 0;
	while (!(x & 0x8000000000000000ull)) { x <<= 1; ++n; }
	return n;
#endif
}

inline int ctz64(uint64_t x)
{
#if defined(OCN_CM_REAL_MSVC)
	unsigned long i;
	_BitScanForward64(&i, x);
	return (int)i;
#else
	int n = 0;
	while (!(x & 1)) { x >>= 1; ++n; }
	return n;
#endif
}

inline int clz32(uint32_t x) { return clz64((uint64_t)x) - 32; }
inline int ctz32(uint32_t x) { return ctz64((uint64_t)x); }

// a division done at run time (0.0f/0.0f: NaN and FE_INVALID, 1.0f/0.0f: infinity and FE_DIVBYZERO); MSVC refuses a
// constant division by zero
inline float div_rt(float a, float b) { volatile float x = a, y = b; return x / y; }
inline double div_rt(double a, double b) { volatile double x = a, y = b; return x / y; }

// round to nearest, ties to even, in the default rounding mode (the game never changes it)
inline double roundeven(double x) { return std::nearbyint(x); }
inline float roundevenf(float x) { return std::nearbyintf(x); }

inline void mul64_portable(uint64_t a, uint64_t b, uint64_t *lo, uint64_t *hi)
{
	const uint64_t a0 = a & 0xFFFFFFFFull, a1 = a >> 32, b0 = b & 0xFFFFFFFFull, b1 = b >> 32;
	const uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
	const uint64_t mid = (p00 >> 32) + (p01 & 0xFFFFFFFFull) + (p10 & 0xFFFFFFFFull);
	*lo = (mid << 32) | (p00 & 0xFFFFFFFFull);
	*hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
}

// __builtin_mul_overflow for the 64-bit integers CORE-MATH passes (signed or unsigned): the exact product, stored
// wrapped into *r; true when it does not fit
template <class A, class B, class R>
inline bool mul_overflow(A a, B b, R *r)
{
	static_assert(sizeof(A) == 8 && sizeof(B) == 8 && sizeof(R) == 8, "64-bit integers only");
	const bool na = std::is_signed<A>::value && a < 0, nb = std::is_signed<B>::value && b < 0;
	const uint64_t ua = na ? 0 - (uint64_t)a : (uint64_t)a, ub = nb ? 0 - (uint64_t)b : (uint64_t)b;
	uint64_t lo, hi;
	mul64_portable(ua, ub, &lo, &hi);
	const bool neg = na != nb && (lo | hi) != 0;
	*r = (R)(neg ? 0 - lo : lo);
	if (std::is_signed<R>::value)
		return hi != 0 || lo > (neg ? 0x8000000000000000ull : 0x7FFFFFFFFFFFFFFFull);
	return hi != 0 || neg;
}

} // namespace ocn_cm

#define __builtin_expect(x, y) (x)
#define __builtin_fma(a, b, c) std::fma((double)(a), (double)(b), (double)(c))
#define __builtin_fmaf(a, b, c) std::fma((float)(a), (float)(b), (float)(c))
#define __builtin_fabs(x) std::fabs((double)(x))
#define __builtin_fabsf(x) std::fabs((float)(x))
#define __builtin_copysign(x, y) std::copysign((double)(x), (double)(y))
#define __builtin_copysignf(x, y) std::copysign((float)(x), (float)(y))
#define __builtin_sqrt(x) std::sqrt((double)(x))
#define __builtin_sqrtf(x) std::sqrt((float)(x))
#define __builtin_round(x) std::round((double)(x))
#define __builtin_roundf(x) std::round((float)(x))
#define __builtin_roundeven(x) ocn_cm::roundeven((double)(x))
#define __builtin_roundevenf(x) ocn_cm::roundevenf((float)(x))
#define __builtin_floor(x) std::floor((double)(x))
#define __builtin_fmax(x, y) std::fmax((double)(x), (double)(y))
#define __builtin_fmin(x, y) std::fmin((double)(x), (double)(y))
#define __builtin_isnan(x) std::isnan(x)
#define __builtin_inff() std::numeric_limits<float>::infinity()
#define __builtin_inf() std::numeric_limits<double>::infinity()
#define __builtin_nanf(s) std::numeric_limits<float>::quiet_NaN()
#define __builtin_nan(s) std::numeric_limits<double>::quiet_NaN()
#define __builtin_clzll(x) ocn_cm::clz64((uint64_t)(x))
#define __builtin_ctzll(x) ocn_cm::ctz64((uint64_t)(x))
#define __builtin_clzl(x) ocn_cm::clz64((uint64_t)(x))
#define __builtin_ctzl(x) ocn_cm::ctz64((uint64_t)(x))
#define __builtin_clz(x) ocn_cm::clz32((uint32_t)(x))
#define __builtin_ctz(x) ocn_cm::ctz32((uint32_t)(x))
#define __builtin_mul_overflow(a, b, r) ocn_cm::mul_overflow((a), (b), (r))

// ---------------------------------------------------------------------------------------------------------------
// u128: unsigned __int128 as C defines it (arithmetic modulo 2^128, conversions as C does them)
// ---------------------------------------------------------------------------------------------------------------

namespace ocn_cm
{

inline void mul64(uint64_t a, uint64_t b, uint64_t *lo, uint64_t *hi)
{
#if defined(OCN_CM_REAL_MSVC)
	*lo = _umul128(a, b, hi);
#else
	mul64_portable(a, b, lo, hi);
#endif
}

template <class T>
using if_int = typename std::enable_if<std::is_integral<T>::value, int>::type;

struct u128
{
	uint64_t lo, hi;

	u128() = default;
	constexpr u128(uint64_t l, uint64_t h, int) : lo(l), hi(h) {}
	template <class T, if_int<T> = 0>
	constexpr u128(T v) : lo((uint64_t)v), hi((std::is_signed<T>::value && v < 0) ? ~0ull : 0ull) {}
	// from a floating value: truncated toward zero, as C converts (the value must fit)
	explicit u128(double d)
	{
		if (!(d >= 1.0)) { lo = 0; hi = 0; return; }
		if (d < 18446744073709551616.0) { lo = (uint64_t)d; hi = 0; return; }
		const double h = std::floor(d / 18446744073709551616.0);
		hi = (uint64_t)h;
		lo = (uint64_t)(d - h * 18446744073709551616.0);
	}
	explicit u128(float f) : u128((double)f) {}

	// to integers: the low bits, as C converts; to bool: the whole value
	template <class T, if_int<T> = 0>
	constexpr operator T() const
	{
		if constexpr (std::is_same<T, bool>::value)
			return (lo | hi) != 0;
		else
			return (T)lo;
	}
	// to floating: correctly rounded (round to nearest, ties to even), as GCC converts
	operator double() const
	{
		if (hi == 0)
			return (double)lo;
		const int s = clz64(hi);                    // 0..63
		uint64_t top = s ? (hi << s) | (lo >> (64 - s)) : hi;
		const uint64_t rest = s ? (lo << s) : lo;
		top |= (rest != 0);                         // sticky: 64 bits keep the rounding exact
		return std::ldexp((double)top, 64 - s);
	}
	operator float() const
	{
		if (hi == 0)
			return (float)lo;
		const int s = clz64(hi);
		uint64_t top = s ? (hi << s) | (lo >> (64 - s)) : hi;
		const uint64_t rest = s ? (lo << s) : lo;
		top |= (rest != 0);
		return std::ldexp((float)top, 64 - s);
	}

	friend constexpr u128 operator+(u128 a, u128 b)
	{
		const uint64_t l = a.lo + b.lo;
		return u128(l, a.hi + b.hi + (l < a.lo ? 1 : 0), 0);
	}
	friend constexpr u128 operator-(u128 a, u128 b)
	{
		const uint64_t l = a.lo - b.lo;
		return u128(l, a.hi - b.hi - (a.lo < b.lo ? 1 : 0), 0);
	}
	friend inline u128 operator*(u128 a, u128 b)
	{
		uint64_t l, h;
		mul64(a.lo, b.lo, &l, &h);
		h += a.lo * b.hi + a.hi * b.lo;
		return u128(l, h, 0);
	}
	friend constexpr u128 operator&(u128 a, u128 b) { return u128(a.lo & b.lo, a.hi & b.hi, 0); }
	friend constexpr u128 operator|(u128 a, u128 b) { return u128(a.lo | b.lo, a.hi | b.hi, 0); }
	friend constexpr u128 operator^(u128 a, u128 b) { return u128(a.lo ^ b.lo, a.hi ^ b.hi, 0); }
	constexpr u128 operator~() const { return u128(~lo, ~hi, 0); }
	constexpr u128 operator-() const { return u128(0) - *this; }
	constexpr u128 operator+() const { return *this; }
	constexpr bool operator!() const { return (lo | hi) == 0; }

	friend constexpr u128 operator<<(u128 a, int n)
	{
		n &= 127;
		if (n == 0) return a;
		if (n >= 64) return u128(0, a.lo << (n - 64), 0);
		return u128(a.lo << n, (a.hi << n) | (a.lo >> (64 - n)), 0);
	}
	friend constexpr u128 operator>>(u128 a, int n)
	{
		n &= 127;
		if (n == 0) return a;
		if (n >= 64) return u128(a.hi >> (n - 64), 0, 0);
		return u128((a.lo >> n) | (a.hi << (64 - n)), a.hi >> n, 0);
	}
	template <class T, if_int<T> = 0> friend constexpr u128 operator<<(u128 a, T n) { return a << (int)n; }
	template <class T, if_int<T> = 0> friend constexpr u128 operator>>(u128 a, T n) { return a >> (int)n; }
	friend constexpr u128 operator<<(u128 a, u128 n) { return a << (int)n.lo; }
	friend constexpr u128 operator>>(u128 a, u128 n) { return a >> (int)n.lo; }

	friend constexpr bool operator==(u128 a, u128 b) { return a.lo == b.lo && a.hi == b.hi; }
	friend constexpr bool operator!=(u128 a, u128 b) { return !(a == b); }
	friend constexpr bool operator<(u128 a, u128 b) { return a.hi < b.hi || (a.hi == b.hi && a.lo < b.lo); }
	friend constexpr bool operator>(u128 a, u128 b) { return b < a; }
	friend constexpr bool operator<=(u128 a, u128 b) { return !(b < a); }
	friend constexpr bool operator>=(u128 a, u128 b) { return !(a < b); }

	u128 &operator+=(u128 b) { return *this = *this + b; }
	u128 &operator-=(u128 b) { return *this = *this - b; }
	u128 &operator*=(u128 b) { return *this = *this * b; }
	u128 &operator&=(u128 b) { return *this = *this & b; }
	u128 &operator|=(u128 b) { return *this = *this | b; }
	u128 &operator^=(u128 b) { return *this = *this ^ b; }
	u128 &operator<<=(int n) { return *this = *this << n; }
	u128 &operator>>=(int n) { return *this = *this >> n; }
	u128 &operator++() { return *this = *this + u128(1); }
	u128 &operator--() { return *this = *this - u128(1); }
	u128 operator++(int) { u128 t = *this; ++*this; return t; }
	u128 operator--(int) { u128 t = *this; --*this; return t; }
};

// mixed with integers: the integer converted to u128 first (as C's usual arithmetic conversions do)
#define OCN_U128_MIXED(op) \
	template <class T, if_int<T> = 0> inline auto operator op(u128 a, T b) { return a op u128(b); } \
	template <class T, if_int<T> = 0> inline auto operator op(T a, u128 b) { return u128(a) op b; }
OCN_U128_MIXED(+)
OCN_U128_MIXED(-)
OCN_U128_MIXED(*)
OCN_U128_MIXED(&)
OCN_U128_MIXED(|)
OCN_U128_MIXED(^)
OCN_U128_MIXED(==)
OCN_U128_MIXED(!=)
OCN_U128_MIXED(<)
OCN_U128_MIXED(>)
OCN_U128_MIXED(<=)
OCN_U128_MIXED(>=)
#undef OCN_U128_MIXED

#define OCN_U128_ASSIGN(op) \
	template <class T, if_int<T> = 0> inline T &operator op##=(T &a, u128 b) { return a = (T)(u128(a) op b); }
OCN_U128_ASSIGN(+)
OCN_U128_ASSIGN(-)
OCN_U128_ASSIGN(*)
OCN_U128_ASSIGN(&)
OCN_U128_ASSIGN(|)
OCN_U128_ASSIGN(^)
#undef OCN_U128_ASSIGN

} // namespace ocn_cm

// two 64-bit words as one u128, for the multi-word number tables (port_core_math.py writes these)
#define OCN_CM_U128(lo, hi) (ocn_cm::u128((uint64_t)(lo), (uint64_t)(hi), 0))
