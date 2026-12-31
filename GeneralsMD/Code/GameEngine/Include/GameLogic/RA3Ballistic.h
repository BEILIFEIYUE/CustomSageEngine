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

// RA3Ballistic.h -- CustomSageEngine (the four-line plan, P2): the arithmetic of Red Alert 3's ballistic flight, PhysicsBehavior's
// precomputed cubic Bezier (1.12: 6F4210 the control points, 870920 the length, 871AB0 + 870450 the samples by forward
// differences, 771420 the launch by velocity, 6D4010 the gravity). The spec: claude/P2 ballistic motion spec (sec. 1.1, sec. 1.2, sec. 1.3,
// sec. 1.10, sec. 1.12; IDA round 11, batch 2). PhysicsBehavior (ra3Launch...) uses it; it has no engine types, so the unit test
// (ra3ballistic_test: the delivery's four CPU fixtures and the spec's launch examples) builds it alone.
//
// Float (32 bits) in the original's order of operations unless noted; where the original used the x87 (the flatten
// distance, the length, len / speed, the launch's speed) double stands in: only a value that falls on an integer step can
// differ (a sample count by one), and Red Alert 3 is compared with our own runs only, never with the original's CRC.

#pragma once

#include <cmath>
#include <vector>

namespace RA3Ballistic
{

struct Vec
{
	float x, y, z;
};

/// the curve fields of Red Alert 3's PhysicsBehaviorModuleData (their XSD defaults; Percentage fields as fractions)
struct Shape
{
	float firstHeight = 1.3f, secondHeight = 1.3f;              ///< FirstHeight, SecondHeight (times the apex)
	float firstIndent = 0.33f, secondIndent = 0.66f;            ///< First/SecondPercentIndent (along S..E)
	float bounceFirstHeight = 1.3f, bounceSecondHeight = 1.3f;  ///< BounceFirst/SecondHeight
	float bounceFirstIndent = 0.33f, bounceSecondIndent = 0.66f;///< BounceFirst/SecondPercentIndent
	float firstPercentHeight = 0.33f, secondPercentHeight = 0.66f; ///< with IgnoreTerrainHeight: along S.z..E.z
	float flattenMinDist = 0.0f;                                ///< CurveFlattenMinDist: shorter curves flattened
	bool ignoreTerrainHeight = false;                           ///< IgnoreTerrainHeight
};

namespace detail
{
inline float higher(float a, float b) { return a > b ? a : b; }
inline float between(float from, float to, float part) { return (to - from) * part + from; }
inline double lengthOf(double x, double y, double z) { return std::sqrt(x * x + y * y + z * z); }

/// 870190 (E1): the two halves of a curve, each point half the way from one to the next. The point they share is the curve's polynomial at a half
/// (86FFA0, CB1F48: an eighth, three, three and one), not half the way between its neighbours, so its last bits are its own
inline void halve(const Vec cp[4], Vec left[4], Vec right[4])
{
	const auto half = [](const Vec &a, const Vec &b)
	{
		return Vec{ a.x + (b.x - a.x) * 0.5f, a.y + (b.y - a.y) * 0.5f, a.z + (b.z - a.z) * 0.5f };
	};
	const auto middle = [](float a, float b, float c, float d) { return ((d * 0.125f + c * 0.375f) + b * 0.375f) + a * 0.125f; };
	const Vec inner = half(cp[1], cp[2]);
	left[0] = cp[0];
	left[1] = half(cp[0], cp[1]);
	left[2] = half(left[1], inner);
	right[3] = cp[3];
	right[2] = half(cp[2], cp[3]);
	right[1] = half(inner, right[2]);
	left[3] = right[0] = { middle(cp[0].x, cp[1].x, cp[2].x, cp[3].x), middle(cp[0].y, cp[1].y, cp[2].y, cp[3].y), middle(cp[0].z, cp[1].z, cp[2].z, cp[3].z) };
}

/// halve as before (CSE_RA3_CURVE_SPLIT_OLD=1, and Command & Conquer 3's games): half the sum, for the middle too
inline void halveOld(const Vec cp[4], Vec left[4], Vec right[4])
{
	const auto half = [](const Vec &a, const Vec &b) { return Vec{ (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f }; };
	const Vec inner = half(cp[1], cp[2]);
	left[0] = cp[0];
	left[1] = half(cp[0], cp[1]);
	left[2] = half(left[1], inner);
	right[3] = cp[3];
	right[2] = half(cp[2], cp[3]);
	right[1] = half(inner, right[2]);
	left[3] = right[0] = half(left[2], right[1]);
}
} // namespace detail

/// 6F4210 (E1): the curve's four points, from S to E. It rises over them by h, a half at least (apexOut, +204: with how much higher S is than E); on the
/// way down that much less at its second point, down to nothing. bounce: a bounce's curve (the Bounce* fields); nearEnd (+228): the second point 0.99
/// of the way. terrainMax: the highest ground between them. With IgnoreTerrainHeight h counts for apexOut alone, and no ground is asked about
inline void controlPoints(const Shape &s, const Vec &S, const Vec &E, float h, bool bounce, bool nearEnd, float terrainMax,
	Vec cp[4], float *apexOut)
{
	using namespace detail;
	const float rise = 0.5f > h ? 0.5f : h;	// (a NaN stays one)
	const float drop = 0.0f > S.z - E.z ? 0.0f : S.z - E.z;
	if (apexOut)
		*apexOut = drop + rise;
	const float part[2] = { bounce ? s.bounceFirstIndent : s.firstIndent, nearEnd ? 0.99f : bounce ? s.bounceSecondIndent : s.secondIndent };
	float up[2];
	if (s.ignoreTerrainHeight)
	{
		up[0] = between(S.z, E.z, s.firstPercentHeight);
		up[1] = between(S.z, E.z, s.secondPercentHeight);
	}
	else
	{
		const float left = (rise - drop) / rise;
		const float over[2] = { (bounce ? s.bounceFirstHeight : s.firstHeight) * rise,
			((bounce ? s.bounceSecondHeight : s.secondHeight) * (0.0f > left ? 0.0f : left)) * rise };
		if (s.flattenMinDist > 0.0f)
		{
			// a short one is flatter, by its part of CurveFlattenMinDist, and each point is over the ground or the straight way between the two
			const double x = (double)E.x - (double)S.x, y = (double)E.y - (double)S.y, z = (double)(E.z - S.z);
			const double share = std::sqrt(z * z + x * x + y * y) / (double)s.flattenMinDist;
			const float flat = share > 1.0 ? 1.0f : (float)share;
			for (int i = 0; i < 2; ++i)
				up[i] = flat * over[i] + higher(terrainMax, between(S.z, E.z, part[i]));
		}
		else
		{
			const float base = higher(higher(terrainMax, S.z), E.z);
			up[0] = over[0] + base;
			up[1] = over[1] + base;
		}
	}
	cp[0] = S;
	for (int i = 0; i < 2; ++i)
		cp[i + 1] = { between(S.x, E.x, part[i]), between(S.y, E.y, part[i]), up[i] };
	cp[3] = E;
}

/// 870920 (E1): a curve's length: the mean of the straight way and of the one by its points, once they are within the tolerance; else its halves', the
/// second one's first (kept as a float). before: CSE_RA3_CURVE_SPLIT_OLD=1
inline double approximateLength(const Vec cp[4], double tolerance = 1.0, bool before = false)
{
	using namespace detail;
	const Vec &a = cp[0], &b = cp[1], &c = cp[2], &d = cp[3];
	double straight, byPoints;
	if (before)
	{
		const auto way = [](const Vec &p, const Vec &q) { return lengthOf((double)q.x - p.x, (double)q.y - p.y, (double)q.z - p.z); };
		straight = way(a, d);
		byPoints = way(a, b) + way(b, c) + way(c, d);
	}
	else
	{
		// (some of the differences are floats, as the original's; the rest have the x87's precision there)
		straight = lengthOf((double)d.y - a.y, d.z - a.z, d.x - a.x);
		byPoints = lengthOf((double)c.z - b.z, (double)c.y - b.y, c.x - b.x) + lengthOf(b.z - a.z, b.y - a.y, b.x - a.x) +
			lengthOf((double)d.x - c.x, (double)d.y - c.y, (double)d.z - c.z);
	}
	if (byPoints - straight <= tolerance)
		return (byPoints + straight) * 0.5;
	Vec first[4], second[4];
	(before ? halveOld : halve)(cp, first, second);
	const float rest = (float)approximateLength(second, tolerance, before);
	return approximateLength(first, tolerance, before) + rest;
}

/// sec. 1.2: ceil(length / speed) + 1, at most 128 (an unsigned test: a negative count too), at least 3
inline int sampleCount(double length, float speed)
{
	const double q = length / (double)speed;
	const double c = std::ceil(q) + 1.0;
	int n = (c > 2147483647.0 || c < -2147483648.0 || c != c) ? (int)0x80000000 : (int)c;	// (_ftol2: truncates)
	if ((unsigned)n > 128u)
		n = 128;
	if (n < 3)
		n = 3;
	return n;
}

/// 871AB0, 870450 (E1): n points of the curve at even times, both ends among them, by forward differences in floats: the last may miss the end by a
/// rounding (what flies stays where it ends). The cubic's sum goes in another order on each axis
inline void samples(const Vec cp[4], int n, std::vector<Vec> &out)
{
	struct Axis
	{
		float at, first, second, third;	// where it is, and its three differences

		Axis(float start, float cubic, float p1, float p2, float p3, float step) : at(start)
		{
			const float square = step * step;
			const float t2 = (((p1 * -6.0f + p2 * 3.0f) + p3 * 0.0f) + start * 3.0f) * square, t3 = cubic * (square * step);
			first = ((((p1 * 3.0f + p2 * 0.0f) + p3 * 0.0f) + start * -3.0f) * step + t2) + t3;
			third = t3 * 6.0f;
			second = t2 * 2.0f + third;
		}
		void goOn()
		{
			at += first;
			first += second;
			second += third;
		}
	};
	out.clear();
	if (n <= 0)
		return;
	out.reserve((size_t)n);
	const Vec &a = cp[0], &b = cp[1], &c = cp[2], &d = cp[3];
	const float step = 1.0f / (float)(n - 1);
	Axis x(a.x, ((d.x + b.x * 3.0f) - a.x) - c.x * 3.0f, b.x, c.x, d.x, step);
	Axis y(a.y, ((d.y - c.y * 3.0f) + b.y * 3.0f) - a.y, b.y, c.y, d.y, step);
	Axis z(a.z, ((b.z * 3.0f - c.z * 3.0f) + d.z) - a.z, b.z, c.z, d.z, step);
	for (int i = 0; i < n; ++i)
	{
		out.push_back({ x.at, y.at, z.at });
		x.goOn();
		y.goOn();
		z.goOn();
	}
}

/// 6D4010 (sec. 1.10): the gravity in a logic frame squared, (dt * dt) * -64 (15 frames a second: -0.28444448)
inline float gravity(float secondsPerFrame)
{
	return (secondsPerFrame * secondsPerFrame) * -64.0f;
}

/// 771420 (sec. 1.12) steps 3-10 and 13: thrown with v (a logic frame) from h0 above the ground. nDown: the steps it would
/// take to fall h0; up: the steps up; T their sum; H the apex; disp where it lands, from where it is (z 0); speed the
/// curve's (a sample's arc)
struct VelocityLaunch
{
	int nDown = 0, up = 0;
	float vz = 0, T = 0, H = 0, speed = 0;
	Vec disp = { 0, 0, 0 };
};

inline VelocityLaunch velocityLaunch(const Vec &v, float h0, float gravityMult, float g, int maxSteps)
{
	VelocityLaunch l;
	if (0.0f > h0)
		h0 = 0.0f;
	float hh = h0;
	int i = 0;
	while (i < maxSteps && hh > 0.0f)
	{
		hh = ((float)i * gravityMult) * g + hh;
		++i;
	}
	l.nDown = i;
	float vz = v.z;
	const float m = (float)(std::sqrt((double)v.x * v.x + (double)v.y * v.y + (double)vz * vz) * 0.25);
	if (m > vz && l.nDown < 2)
		vz = m;	// from the ground: up a quarter of its speed at least
	l.vz = vz;
	long long up = (long long)std::trunc(std::fabs(((double)vz + (double)vz) / ((double)gravityMult * (double)g)));
	if ((unsigned long long)up < 1ull)
		up = 1;
	l.up = (int)up;
	l.T = (float)(unsigned)(l.up + l.nDown);
	l.H = (l.T * 0.5f) * (vz * 0.5f);
	if (0.0f > l.H)
		l.H = 0.0f;
	l.disp.x = v.x * l.T;
	l.disp.y = v.y * l.T;
	l.disp.z = l.T * 0.0f;
	const double len = std::sqrt((double)l.disp.x * l.disp.x + (double)l.disp.y * l.disp.y + (double)l.disp.z * l.disp.z);
	l.speed = (float)(((len + 2.0 * (double)l.H) + (double)h0) / (double)l.T);
	if (-g > l.speed)
		l.speed = -g;
	return l;
}

} // namespace RA3Ballistic
