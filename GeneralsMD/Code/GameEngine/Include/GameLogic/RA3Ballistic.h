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

// RA3Ballistic.h -- OpenCNC (the four-line plan, P2): the arithmetic of Red Alert 3's ballistic flight, PhysicsBehavior's
// precomputed cubic Bezier (1.12: 6F4210 the control points, 870920 the length, 871AB0 + 870450 the samples by forward
// differences, 771420 the launch by velocity, 6D4010 the gravity). The spec: claude/P2弹道运动规格.md (§1.1, §1.2, §1.3,
// §1.10, §1.12; IDA round 11, batch 2). PhysicsBehavior (ra3Launch...) uses it; it has no engine types, so the unit test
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

/// 6F4210 (§1.1): the control points from S to E, the apex h (0.5 at least). bounce: a bounce's curve (the Bounce* fields);
/// nearEnd (the original's +228): the second indent 0.99; terrainMax: the highest ground along S..E (not asked with
/// ignoreTerrainHeight). apexOut (+204): S's height over E (not below 0) plus h
inline void controlPoints(const Shape &s, const Vec &S, const Vec &E, float h, bool bounce, bool nearEnd, float terrainMax,
	Vec cp[4], float *apexOut)
{
	if (0.5f > h)	// (comiss: a NaN stays)
		h = 0.5f;
	const float i1 = bounce ? s.bounceFirstIndent : s.firstIndent;
	const float i2 = nearEnd ? 0.99f : (bounce ? s.bounceSecondIndent : s.secondIndent);
	float dz = S.z - E.z;
	if (0.0f > dz)
		dz = 0.0f;
	float r = (h - dz) / h;	// coming down: only the second control point's height
	if (0.0f > r)
		r = 0.0f;
	if (apexOut)
		*apexOut = dz + h;
	const float ex = E.x - S.x, ey = E.y - S.y, ez = E.z - S.z;
	Vec p1, p2;
	p1.x = ex * i1 + S.x;
	p1.y = ey * i1 + S.y;
	p2.x = ex * i2 + S.x;
	p2.y = ey * i2 + S.y;
	if (s.ignoreTerrainHeight)
	{
		// (h only goes into the apex here; no ground asked)
		p1.z = s.firstPercentHeight * ez + S.z;
		p2.z = s.secondPercentHeight * ez + S.z;
	}
	else
	{
		const float h1 = bounce ? s.bounceFirstHeight : s.firstHeight;
		const float h2 = bounce ? s.bounceSecondHeight : s.secondHeight;
		const float b = h1 * h;
		const float a = (h2 * r) * h;
		if (s.flattenMinDist > 0.0f)
		{
			// (x87: ez as a float, the other differences extended)
			const double dx = (double)E.x - (double)S.x, dy = (double)E.y - (double)S.y;
			const double f87 = std::sqrt((double)ez * (double)ez + dx * dx + dy * dy) / (double)s.flattenMinDist;
			const float f = f87 > 1.0 ? 1.0f : (float)f87;
			const float l1 = ez * i1 + S.z, l2 = ez * i2 + S.z;
			const float base1 = terrainMax > l1 ? terrainMax : l1;
			const float base2 = terrainMax > l2 ? terrainMax : l2;
			p1.z = f * b + base1;
			p2.z = f * a + base2;
		}
		else
		{
			float base = terrainMax > S.z ? terrainMax : S.z;
			base = base > E.z ? base : E.z;
			p1.z = b + base;
			p2.z = a + base;
		}
	}
	cp[0] = S;
	cp[1] = p1;
	cp[2] = p2;
	cp[3] = E;
}

namespace detail
{
inline double dist(const Vec &a, const Vec &b)
{
	const double dx = (double)b.x - a.x, dy = (double)b.y - a.y, dz = (double)b.z - a.z;
	return std::sqrt(dx * dx + dy * dy + dz * dz);
}

/// 870190: de Casteljau at t = 0.5
inline void split(const Vec cp[4], Vec left[4], Vec right[4])
{
	auto mid = [](const Vec &a, const Vec &b) { Vec m; m.x = (a.x + b.x) * 0.5f; m.y = (a.y + b.y) * 0.5f; m.z = (a.z + b.z) * 0.5f; return m; };
	const Vec p01 = mid(cp[0], cp[1]), p12 = mid(cp[1], cp[2]), p23 = mid(cp[2], cp[3]);
	const Vec p012 = mid(p01, p12), p123 = mid(p12, p23);
	const Vec p = mid(p012, p123);
	left[0] = cp[0]; left[1] = p01; left[2] = p012; left[3] = p;
	right[0] = p; right[1] = p123; right[2] = p23; right[3] = cp[3];
}
} // namespace detail

/// 870920 (§1.2: BezierSegment::getApproximateLength): the chord and the polygon; when they differ by more than the
/// tolerance, the two halves (the right one first, kept as a float), else their mean
inline double approximateLength(const Vec cp[4], double tolerance = 1.0)
{
	const double chord = detail::dist(cp[0], cp[3]);
	const double poly = detail::dist(cp[0], cp[1]) + detail::dist(cp[1], cp[2]) + detail::dist(cp[2], cp[3]);
	if (poly - chord <= tolerance)
		return (poly + chord) * 0.5;
	Vec l[4], r[4];
	detail::split(cp, l, r);
	const float right = (float)approximateLength(r, tolerance);
	return approximateLength(l, tolerance) + right;
}

/// §1.2: ceil(length / speed) + 1, at most 128 (an unsigned test: a negative count too), at least 3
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

/// 871AB0 + 870450 (§1.3): n points, t = i / (n - 1) (both ends), by third-order forward differences in float. The last
/// may miss E by a rounding (the object stays where it ends). The coefficients in the original's order of additions (the
/// t^3 one differs per axis; the others as the z axis's)
inline void samples(const Vec cp[4], int n, std::vector<Vec> &out)
{
	out.clear();
	if (n <= 0)
		return;
	out.reserve((size_t)n);
	const float d = 1.0f / (float)(n - 1), d2 = d * d, d3 = d2 * d;
	const float *p0 = &cp[0].x, *p1 = &cp[1].x, *p2 = &cp[2].x, *p3 = &cp[3].x;
	float pos[3], D1[3], D2[3], D3[3];
	for (int j = 0; j < 3; ++j)
	{
		const float P0 = p0[j], P1 = p1[j], P2 = p2[j], P3 = p3[j];
		float a;
		if (j == 0)
			a = ((P3 + P1 * 3.0f) - P0) - P2 * 3.0f;
		else if (j == 1)
			a = ((P3 - P2 * 3.0f) + P1 * 3.0f) - P0;
		else
			a = ((P1 * 3.0f - P2 * 3.0f) + P3) - P0;
		const float b = ((P1 * -6.0f + P2 * 3.0f) + P3 * 0.0f) + P0 * 3.0f;
		const float c = ((P1 * 3.0f + P2 * 0.0f) + P3 * 0.0f) + P0 * -3.0f;
		const float bd2 = b * d2, ad3 = a * d3;
		D1[j] = (c * d + bd2) + ad3;
		D3[j] = ad3 * 6.0f;
		D2[j] = bd2 * 2.0f + D3[j];
		pos[j] = P0;
	}
	for (int i = 0; i < n; ++i)
	{
		Vec v;
		v.x = pos[0];
		v.y = pos[1];
		v.z = pos[2];
		out.push_back(v);
		for (int j = 0; j < 3; ++j)
		{
			pos[j] += D1[j];
			D1[j] += D2[j];
			D2[j] += D3[j];
		}
	}
}

/// 6D4010 (§1.10): the gravity in a logic frame squared, (dt * dt) * -64 (15 frames a second: -0.28444448)
inline float gravity(float secondsPerFrame)
{
	return (secondsPerFrame * secondsPerFrame) * -64.0f;
}

/// 771420 (§1.12) steps 3-10 and 13: thrown with v (a logic frame) from h0 above the ground. nDown: the steps it would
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
