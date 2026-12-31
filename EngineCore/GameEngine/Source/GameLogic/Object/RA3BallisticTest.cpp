// RA3BallisticTest.cpp -- CustomSageEngine (P2): ra3ballistic_test, the unit test of GameLogic/RA3Ballistic.h: the four CPU fixtures
// of IDA round 11 batch 2 (evidence/cpu_results.json, PHYS_CURVE_*: 6F4210 and the sampler run by the original's code)
// bit for bit, and the launch examples of claude/P2 ballistic motion spec sec. 1.12. Exit code: the number of failures.

#include "GameLogic/RA3Ballistic.h"

#include <cstdio>
#include <cstring>

using namespace RA3Ballistic;

static int s_fail = 0, s_pass = 0;

static void checkF(const char *what, float got, double want)
{
	const float w = (float)want;
	if (memcmp(&got, &w, 4) != 0)
	{
		++s_fail;
		printf("FAIL %s: %.9g, want %.9g\n", what, got, w);
	}
	else
		++s_pass;
}

static void checkI(const char *what, long long got, long long want)
{
	if (got != want)
	{
		++s_fail;
		printf("FAIL %s: %lld, want %lld\n", what, got, want);
	}
	else
		++s_pass;
}

struct Fixture { int bounce; bool ignore; float h; double control[12]; double points[15]; };

int main()
{
	// (cpu_round11.py curves(): S (0,0,0), E (12,6,9); data+36 1.3 1.3 .33 .66, +60 .4 .7 .2 .8, +84 .25 .75 0; the ground
	// along the line 3; five samples)
	const Fixture fx[4] =
	{
		{ 0, true, 2.0f, { 0, 0, 0, 3.9600000381469727, 1.9800000190734863, 2.25, 7.920000076293945, 3.9600000381469727, 6.75, 12, 6, 9 },
		  { 0, 0, 0, 2.971874952316284, 1.485937476158142, 2.0390625, 5.954999923706055, 2.9774999618530273, 4.5, 8.960624694824219, 4.480312347412109, 6.9609375, 12, 6, 9 } },
		{ 1, true, 2.0f, { 0, 0, 0, 2.4000000953674316, 1.2000000476837158, 2.25, 9.600000381469727, 4.800000190734863, 6.75, 12, 6, 9 },
		  { 0, 0, 0, 2.549999952316284, 1.274999976158142, 2.0390625, 6.0, 3.0, 4.5, 9.449999809265137, 4.724999904632568, 6.9609375, 12, 6, 9 } },
		{ 0, false, 2.0f, { 0, 0, 0, 3.9600000381469727, 1.9800000190734863, 11.600000381469727, 7.920000076293945, 3.9600000381469727, 11.600000381469727, 12, 6, 9 },
		  { 0, 0, 0, 2.971874952316284, 1.485937476158142, 6.66562557220459, 5.954999923706055, 2.9774999618530273, 9.825000762939453, 8.960624694824219, 4.480312347412109, 10.32187557220459, 12, 6, 9 } },
		{ 0, false, 0.1f, { 0, 0, 0, 3.9600000381469727, 1.9800000190734863, 9.649999618530273, 7.920000076293945, 3.9600000381469727, 9.649999618530273, 12, 6, 9 },
		  { 0, 0, 0, 2.971874952316284, 1.485937476158142, 5.568749904632568, 5.954999923706055, 2.9774999618530273, 8.362500190734863, 8.960624694824219, 4.480312347412109, 9.225000381469727, 12, 6, 9.000000953674316 } },
	};
	Shape s;
	s.firstHeight = 1.3f; s.secondHeight = 1.3f; s.firstIndent = 0.33f; s.secondIndent = 0.66f;
	s.bounceFirstHeight = 0.4f; s.bounceSecondHeight = 0.7f; s.bounceFirstIndent = 0.2f; s.bounceSecondIndent = 0.8f;
	s.firstPercentHeight = 0.25f; s.secondPercentHeight = 0.75f; s.flattenMinDist = 0.0f;
	const Vec S = { 0, 0, 0 }, E = { 12, 6, 9 };
	for (int k = 0; k < 4; ++k)
	{
		s.ignoreTerrainHeight = fx[k].ignore;
		Vec cp[4];
		float apex = 0;
		controlPoints(s, S, E, fx[k].h, fx[k].bounce != 0, false, 3.0f, cp, &apex);
		char what[64];
		for (int i = 0; i < 12; ++i)
		{
			snprintf(what, sizeof(what), "fixture %d control %d", k, i);
			checkF(what, (&cp[i / 3].x)[i % 3], fx[k].control[i]);
		}
		std::vector<Vec> pts;
		samples(cp, 5, pts);
		checkI("five samples", (long long)pts.size(), 5);
		for (int i = 0; i < 15 && i / 3 < (int)pts.size(); ++i)
		{
			snprintf(what, sizeof(what), "fixture %d point %d", k, i);
			checkF(what, (&pts[i / 3].x)[i % 3], fx[k].points[i]);
		}
	}
	// sec. 1.12's examples (15 frames a second, flat ground at 0, GravityMultiplier 1): nDown, up, T, H, speed, N
	const float g = gravity(1.0f / 15.0f);
	checkF("gravity", g, -0.28444448);
	struct L { const char *what; Vec v; float h0; int nDown, up, T; float H, speed; int N; };
	const L ls[] =
	{
		{ "Peacekeeper", { 3.333333f, 0, 0 }, 0, 0, 5, 5, 1.042f, 3.75f, 6 },
		{ "lifted 45", { 0, 0, 0 }, 45, 19, 1, 20, 0, 2.25f, 22 },
		{ "lifted 200", { 0, 0, 0 }, 200, 39, 1, 40, 0, 5.0f, 42 },
		{ "crash 45", { 0, 0, -15 }, 45, 19, 105, 124, 0, 0.363f, 126 },
	};
	for (const L &l : ls)
	{
		const VelocityLaunch r = velocityLaunch(l.v, l.h0, 1.0f, g, 45);
		char what[96];
		snprintf(what, sizeof(what), "%s nDown", l.what); checkI(what, r.nDown, l.nDown);
		snprintf(what, sizeof(what), "%s up", l.what); checkI(what, r.up, l.up);
		snprintf(what, sizeof(what), "%s T", l.what); checkI(what, (long long)r.T, l.T);
		if (fabsf(r.H - l.H) > 0.01f) { ++s_fail; printf("FAIL %s H %.4f want %.3f\n", l.what, r.H, l.H); } else ++s_pass;
		if (fabsf(r.speed - l.speed) > 0.01f) { ++s_fail; printf("FAIL %s speed %.4f want %.3f\n", l.what, r.speed, l.speed); } else ++s_pass;
		// the curve: from h0 up (flat ground) to disp on the ground, apex H (0.5 at least)
		Shape d;
		Vec cp[4];
		const Vec from = { 0, 0, l.h0 }, to = { r.disp.x, r.disp.y, 0 };
		controlPoints(d, from, to, r.H, false, false, 0.0f, cp, nullptr);
		const int n = sampleCount(approximateLength(cp), r.speed);
		snprintf(what, sizeof(what), "%s N", l.what); checkI(what, n, l.N);
	}
	printf("ra3ballistic_test: %d passed, %d failed\n", s_pass, s_fail);
	return s_fail;
}
