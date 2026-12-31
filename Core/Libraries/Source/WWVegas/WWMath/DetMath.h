// CustomSageEngine (M1, the four-line plan): the one entry for the transcendental functions the game logic uses.
//
// Two modes, chosen once per game (GameLogic::startNewGame, from the game's rules version: CustomSageRules
// FEATURE_DET_MATH):
//   - the C runtime (the default, and what every game so far used): exactly the calls the code made before;
//   - CORE-MATH (Dependencies/core-math): correctly rounded results, the same bits on every CPU and with every version
//     of the C runtime. The C runtime's results differ between CPUs with and without FMA3 (double sin, cos, tan: about
//     1-2.6 % of the inputs, wwmath_test --fma3), so games between such machines desync.
//
// The logic's calls are written DETMATH_sin(x), DETMATH_atan2f(y, x), DETMATH_std_pow(x, y) ...: the macro asks the
// compiler which overload the plain call (sin(x), std::pow(x, y)) would have taken at that place (its return type:
// float or double) and calls the same C runtime function, or CORE-MATH's of the same precision. So in the C runtime
// mode nothing changes, whatever <cmath> overloads happen to be visible there.
// New code can call DetMath::sinf(x), DetMath::sin(x) ... directly.
//
// sqrt, floor, ceil, fabs, fmod, ldexp and the like are exact in every implementation and are not here.

#pragma once

#include <math.h>           // not <cmath>: that would add the float overloads where the code did not see them

// CORE-MATH, compiled as C++ (the core_coremath target)
float cr_sinf(float);
float cr_cosf(float);
float cr_tanf(float);
float cr_asinf(float);
float cr_acosf(float);
float cr_atanf(float);
float cr_atan2f(float, float);
float cr_expf(float);
float cr_logf(float);
float cr_log10f(float);
float cr_powf(float, float);
double cr_sin(double);
double cr_cos(double);
double cr_tan(double);
double cr_asin(double);
double cr_acos(double);
double cr_atan(double);
double cr_atan2(double, double);
double cr_exp(double);
double cr_log(double);
double cr_pow(double, double);

namespace DetMath
{

extern bool g_coreMath;

// true: CORE-MATH; false: the C runtime
void setCoreMath(bool on);
inline bool coreMath() { return g_coreMath; }

inline float sinf(float x) { return g_coreMath ? cr_sinf(x) : ::sinf(x); }
inline float cosf(float x) { return g_coreMath ? cr_cosf(x) : ::cosf(x); }
inline float tanf(float x) { return g_coreMath ? cr_tanf(x) : ::tanf(x); }
inline float asinf(float x) { return g_coreMath ? cr_asinf(x) : ::asinf(x); }
inline float acosf(float x) { return g_coreMath ? cr_acosf(x) : ::acosf(x); }
inline float atanf(float x) { return g_coreMath ? cr_atanf(x) : ::atanf(x); }
inline float atan2f(float y, float x) { return g_coreMath ? cr_atan2f(y, x) : ::atan2f(y, x); }
inline float expf(float x) { return g_coreMath ? cr_expf(x) : ::expf(x); }
inline float logf(float x) { return g_coreMath ? cr_logf(x) : ::logf(x); }
inline float log10f(float x) { return g_coreMath ? cr_log10f(x) : ::log10f(x); }
inline float powf(float x, float y) { return g_coreMath ? cr_powf(x, y) : ::powf(x, y); }

inline double sin(double x) { return g_coreMath ? cr_sin(x) : ::sin(x); }
inline double cos(double x) { return g_coreMath ? cr_cos(x) : ::cos(x); }
inline double tan(double x) { return g_coreMath ? cr_tan(x) : ::tan(x); }
inline double asin(double x) { return g_coreMath ? cr_asin(x) : ::asin(x); }
inline double acos(double x) { return g_coreMath ? cr_acos(x) : ::acos(x); }
inline double atan(double x) { return g_coreMath ? cr_atan(x) : ::atan(x); }
inline double atan2(double y, double x) { return g_coreMath ? cr_atan2(y, x) : ::atan2(y, x); }
inline double exp(double x) { return g_coreMath ? cr_exp(x) : ::exp(x); }
inline double log(double x) { return g_coreMath ? cr_log(x) : ::log(x); }
inline double pow(double x, double y) { return g_coreMath ? cr_pow(x, y) : ::pow(x, y); }

// the precision the plain call would have had (its return type)
template <class R> struct Sel;

template <> struct Sel<float>
{
	static float sin(float x) { return sinf(x); }
	static float cos(float x) { return cosf(x); }
	static float tan(float x) { return tanf(x); }
	static float asin(float x) { return asinf(x); }
	static float acos(float x) { return acosf(x); }
	static float atan(float x) { return atanf(x); }
	static float atan2(float y, float x) { return atan2f(y, x); }
	static float exp(float x) { return expf(x); }
	static float log(float x) { return logf(x); }
	static float log10(float x) { return log10f(x); }
	static float pow(float x, float y) { return powf(x, y); }
};

template <> struct Sel<double>
{
	static double sin(double x) { return DetMath::sin(x); }
	static double cos(double x) { return DetMath::cos(x); }
	static double tan(double x) { return DetMath::tan(x); }
	static double asin(double x) { return DetMath::asin(x); }
	static double acos(double x) { return DetMath::acos(x); }
	static double atan(double x) { return DetMath::atan(x); }
	static double atan2(double y, double x) { return DetMath::atan2(y, x); }
	static double exp(double x) { return DetMath::exp(x); }
	static double log(double x) { return DetMath::log(x); }
	static double pow(double x, double y) { return DetMath::pow(x, y); }
};

template <> struct Sel<long double> : Sel<double> {};     // MSVC: long double is double

} // namespace DetMath

// the converted calls of the logic (tools/detmath/convert_calls.py writes them)
#define DETMATH_sinf(...) (::DetMath::sinf(__VA_ARGS__))
#define DETMATH_cosf(...) (::DetMath::cosf(__VA_ARGS__))
#define DETMATH_tanf(...) (::DetMath::tanf(__VA_ARGS__))
#define DETMATH_asinf(...) (::DetMath::asinf(__VA_ARGS__))
#define DETMATH_acosf(...) (::DetMath::acosf(__VA_ARGS__))
#define DETMATH_atanf(...) (::DetMath::atanf(__VA_ARGS__))
#define DETMATH_atan2f(...) (::DetMath::atan2f(__VA_ARGS__))
#define DETMATH_expf(...) (::DetMath::expf(__VA_ARGS__))
#define DETMATH_logf(...) (::DetMath::logf(__VA_ARGS__))
#define DETMATH_log10f(...) (::DetMath::log10f(__VA_ARGS__))
#define DETMATH_powf(...) (::DetMath::powf(__VA_ARGS__))
#define DETMATH_sin(...) (::DetMath::Sel<decltype(sin(__VA_ARGS__))>::sin(__VA_ARGS__))
#define DETMATH_cos(...) (::DetMath::Sel<decltype(cos(__VA_ARGS__))>::cos(__VA_ARGS__))
#define DETMATH_tan(...) (::DetMath::Sel<decltype(tan(__VA_ARGS__))>::tan(__VA_ARGS__))
#define DETMATH_asin(...) (::DetMath::Sel<decltype(asin(__VA_ARGS__))>::asin(__VA_ARGS__))
#define DETMATH_acos(...) (::DetMath::Sel<decltype(acos(__VA_ARGS__))>::acos(__VA_ARGS__))
#define DETMATH_atan(...) (::DetMath::Sel<decltype(atan(__VA_ARGS__))>::atan(__VA_ARGS__))
#define DETMATH_atan2(...) (::DetMath::Sel<decltype(atan2(__VA_ARGS__))>::atan2(__VA_ARGS__))
#define DETMATH_exp(...) (::DetMath::Sel<decltype(exp(__VA_ARGS__))>::exp(__VA_ARGS__))
#define DETMATH_log(...) (::DetMath::Sel<decltype(log(__VA_ARGS__))>::log(__VA_ARGS__))
#define DETMATH_pow(...) (::DetMath::Sel<decltype(pow(__VA_ARGS__))>::pow(__VA_ARGS__))
#define DETMATH_std_sin(...) (::DetMath::Sel<decltype(std::sin(__VA_ARGS__))>::sin(__VA_ARGS__))
#define DETMATH_std_cos(...) (::DetMath::Sel<decltype(std::cos(__VA_ARGS__))>::cos(__VA_ARGS__))
#define DETMATH_std_tan(...) (::DetMath::Sel<decltype(std::tan(__VA_ARGS__))>::tan(__VA_ARGS__))
#define DETMATH_std_asin(...) (::DetMath::Sel<decltype(std::asin(__VA_ARGS__))>::asin(__VA_ARGS__))
#define DETMATH_std_acos(...) (::DetMath::Sel<decltype(std::acos(__VA_ARGS__))>::acos(__VA_ARGS__))
#define DETMATH_std_atan(...) (::DetMath::Sel<decltype(std::atan(__VA_ARGS__))>::atan(__VA_ARGS__))
#define DETMATH_std_atan2(...) (::DetMath::Sel<decltype(std::atan2(__VA_ARGS__))>::atan2(__VA_ARGS__))
#define DETMATH_std_exp(...) (::DetMath::Sel<decltype(std::exp(__VA_ARGS__))>::exp(__VA_ARGS__))
#define DETMATH_std_log(...) (::DetMath::Sel<decltype(std::log(__VA_ARGS__))>::log(__VA_ARGS__))
#define DETMATH_std_pow(...) (::DetMath::Sel<decltype(std::pow(__VA_ARGS__))>::pow(__VA_ARGS__))
