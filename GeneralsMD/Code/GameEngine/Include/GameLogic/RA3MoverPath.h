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

// RA3MoverPath.h -- CustomSageEngine (rules 4, M1): the path Red Alert 3's ground mover follows, kept as the original keeps it
// (IDA round 15, 15.4.1): a polyline whose corners a curve build rounds with arcs (6AD3A0, 6A7B70, 6A85C0, 69DC60), a
// cursor (a node and a fraction of its segment) that only a projection moves (69D770), and samples ahead of the cursor
// that do not move it (691A70, 691D70). The rules 4 design (the project doc of that name, 5.1).
//
// Engine-free and header-only like RA3Ballistic.h: the unit test (ra3mover_test, the round's hammer sample of 30 steps)
// builds it alone, and the per-unit mover (GameLogic/RA3Mover.h) holds one. What the original asks of the world (the
// random turning radius scale, passability, layers, the path worker) goes through RA3MoverEnv; what it reads from the
// object and its locomotor comes in RA3CurveParams.
//
// Float (32 bits) in the original's order of operations. Where the original used the x87 (segment lengths, the arc
// count, the random scale times the radius, the acos it keeps as double) double stands in: only a value on an integer
// step (an arc count) can differ. Transcendentals go through DetMath (the C runtime, or CORE-MATH with FEATURE_DET_MATH).
// dword_CB1200 is 2 pi, flt_CB1204 pi / 2 (E2, the program's data).
//
// The step (M2): RA3MoverStep at the end; its 777DC0 reads the disturbance queue (7559A0, M3: GameLogic/RA3Push.h).

#pragma once

#include "WWMath/DetMath.h"
#include "GameLogic/RA3Push.h"

#include <math.h>
#include <vector>

struct RA3MoverVec
{
	float x, y, z;
};

/// a way or a place on the map, seen from above: all a curve is made with
struct RA3MoverFlat
{
	float x, y;
};

enum { RA3_NODE_NORMAL = 0x7FFFFFFF };	///< a node's special value as an ordinary point (the original's default)

/// a path node, the original's 40 bytes: +8 next, +12 position, +24 layer, +28 flag, +32 special value, +36 cached
/// length. (+0 / +4 are the original's storage links; in a path this class builds +0 always equals +8.)
struct RA3MoverNode
{
	RA3MoverVec pos = { 0, 0, 0 };
	int layer = 0;
	int special = RA3_NODE_NORMAL;
	int next = -1;			///< the next node in the path (index), -1: the last
	int prev = -1;			///< +4: the one before it (7159F0 blends the tangent from it), -1: the first
	bool flag = false;		///< +28, copied with the node (its meaning is not known)
	float segLen = -1.0f;	///< +36: -1 when its next changes (nothing here reads it)
};

/// a sample (the original's 20-byte result of 691A70): the node whose segment it is on, the point, its layer (0 at the
/// path's end: the original classifies only points inside a segment)
struct RA3PathSample
{
	int node = -1;
	RA3MoverVec pos = { 0, 0, 0 };
	int layer = 0;
};

class RA3MoverPath;

/// what a path asks of the world. The defaults: open flat ground, no special nodes, the middle of the random range
class RA3MoverEnv
{
public:
	virtual ~RA3MoverEnv() {}
	/// the random turning radius scale (6AD3A0: 600B10 with 6DD000 / 6DD010): one draw of the logic random stream in
	/// [lo, hi) when hi - lo > 0, else hi. Double: the original multiplies it by the radius on the x87. IDA round 17
	/// (17.2.2) is to tell how many draws the original takes; override this then
	virtual double randomTurnRadiusScale(float lo, float hi)
	{
		const float range = hi - lo;
		if (range > 0.0f)
			return randomUnit() * (double)range + (double)lo;
		return hi;
	}
	/// a draw in [0, 1) (the original: Rand_next(CB0220) * flt_CE34B0)
	virtual double randomUnit() { return 0.5; }
	/// Pack_call440: the trial build's test of each arc point (6A7B70; mask: 6AD3A0's a4, 0xFFFF from 6A85C0)
	virtual bool isPassable(const RA3MoverVec &p, int layer, int surfaceMask) { return true; }
	/// CellQuery_dispatchChain: the trial build's line from the arc's end to the next node
	virtual bool isLineClear(const RA3MoverVec &from, const RA3MoverVec &to, int layer, int surfaceMask, bool flag)
	{
		return true;
	}
	/// 691A70: for a node whose special value is not RA3_NODE_NORMAL, the type (+96) of GameLogic_auxState's record for
	/// it: 1 or 3 change the sampling (sampleAhead); 0: no record
	virtual int specialNodeKind(int special) { return 0; }
	/// Point_classify (85F8C0): the layer at a sample inside a segment. Ours: its node's, which nothing reads (7DCFD0's layer step classifies the place
	/// itself: RA3AIUpdateInterface::doRA3MoverStep)
	virtual int classifyLayer(const RA3MoverVec &p, int nodeLayer) { return nodeLayer; }
	/// 69D770's tail after a projection with a speed above 0: 698960 (the owner's path request when the path's request
	/// record is unfinished and its rest is within 600) or else 695BE0 (queue the path worker)
	virtual void requestPathWork(RA3MoverPath &path, const RA3MoverVec &p, float speed) {}
	/// CustomSageEngine (the four-switch package B; r32 B R32-06 2) 777DC0's step on the path this frame, after its projection (69D770):
	/// speed the step's (after this frame's acceleration, 0 when the turn gate held it): the pathfinder's path's cursor moved as
	/// the original's (AIUpdateInterface::ra3PathStepped)
	virtual void pathStepped(float speed) {}
	/// map_Process (690470) as 715630 asks it of a point (true: the point is on the far side of the boundary)
	virtual bool boundaryHit(const RA3MoverVec &p) { return false; }
};

/// what the curve build (6AD3A0) reads from the object and its locomotor (M2 fills it from the LocomotorTemplate)
struct RA3CurveParams
{
	RA3MoverVec heading = { 1, 0, 0 };	///< a3: the direction the curve starts in (the object's facing)
	bool reversing = false;				///< Locomotor+164 (it moves backwards): the heading is turned round
	bool hasLocomotor = true;			///< false: no radius (straight lines, Path32 never set), corner arcs of 10
	bool fast = false;					///< 78D170: its speed is above a quarter of its top speed (with Loc36)
	float slowTurnRadius = 0;			///< 6FAC70: SlowTurnRadius (template +28) times attribute modifier 33
	float fastTurnRadius = 0;			///< 6FACD0: FastTurnRadius (+32) times attribute modifier 33
	float minRandomTurnRadiusScale = 1;	///< +36
	float maxRandomTurnRadiusScale = 1;	///< +40
	float maxTurnWithoutReform = 6.2831855f;	///< +132, radians
	float turnThresholdHS = 3.1415927f;		///< +48, radians (the limit when fast, if smaller)
	bool reorientIfTurnTooSharp = false;	///< +390: a failed curve sets Path32 instead
	bool canMoveBackward = false;		///< +376
	int appearance = -1;				///< +100 (FOUR_WHEELS 1 may back up to a node behind it: 6FAE20)
	int behaviorZ = 0;					///< +96 (Red Alert 3's LocoZ; FLOATING_Z 9 never retries the other turn)
	RA3MoverVec objectPos = { 0, 0, 0 };	///< Object+56 (6FAE20)
	RA3MoverVec objectDir = { 1, 0, 0 };	///< 7E2990: cos, sin of Object+68 (6FAE20)
	bool skipFinalLineCheck = false;	///< 6AD3A0 v53 / 6A85C0 v54: the AI's virtual +628 answered false
	int surfaceMask = 0;				///< 6AD3A0 a4 (the passability mask)
	bool lineFlag = false;				///< 6AD3A0 a5 (passed to the line query)
	bool quarterOld = false;			///< CSE_RA3_ARC_QUARTER_OLD=1 (planArc)
};

class RA3MoverPath
{
public:
	/// the path part of a step (777DC0 with a path): pose is where the step puts the locomotor's matrix (the object's
	/// position after the commit), candidate the point ahead it writes to Object+552
	struct Step
	{
		RA3PathSample pose;
		RA3PathSample candidate;
		bool stoppedForReorient = false;	///< Path32 was pending and the point ahead was more than 45 degrees off
	};

	RA3MoverPath() {}

	// ---- building (the original's own appends) ----
	void clear()	///< 698B10
	{
		m_nodes.clear();
		m_head = m_tail = m_cursor = -1;
	}
	void setPolyline(const RA3MoverVec *pts, const int *layers, int count)	///< a fresh path: no cursor, fraction 0
	{
		clear();
		m_linked = true;
		m_fraction = 0.0f;
		for (int i = 0; i < count; ++i)
			appendPoint(pts[i], layers ? layers[i] : 1);
	}
	/// CustomSageEngine (P-D PF-04) setPolyline, each point with its +28 (the pathfinder's canOptimize; the curve's copies keep it,
	/// 698A40; only the curve written back into the path reads it)
	void setPolylineFlags(const RA3MoverVec *pts, const int *layers, const unsigned char *flags, int count)
	{
		clear();
		m_linked = true;
		m_fraction = 0.0f;
		for (int i = 0; i < count; ++i)
		{
			const size_t before = m_nodes.size();
			appendPoint(pts[i], layers ? layers[i] : 1);
			if (flags && m_nodes.size() > before)
				m_nodes[m_tail].flag = flags[i] != 0;
		}
	}
	void appendPoint(const RA3MoverVec &p, int layer, int special = RA3_NODE_NORMAL)	///< 6967B0
	{
		if (m_linked && m_tail >= 0 && p.x == m_nodes[m_tail].pos.x && p.y == m_nodes[m_tail].pos.y)
			return;
		RA3MoverNode n;
		n.pos = p;
		n.layer = layer;
		n.special = special;
		link(n);
	}
	void appendCopy(const RA3MoverNode &src)	///< 698A40
	{
		if (m_linked && m_tail >= 0 && src.pos.x == m_nodes[m_tail].pos.x && src.pos.y == m_nodes[m_tail].pos.y)
			return;
		RA3MoverNode n;
		n.pos = src.pos;
		n.layer = src.layer;
		n.special = src.special;
		n.flag = src.flag;
		link(n);
	}
	int prependPoint(const RA3MoverVec &p, int layer, int special)	///< 696730: also ends the linked appending
	{
		RA3MoverNode n;
		n.pos = p;
		n.layer = layer;
		n.special = special;
		n.next = m_head;
		m_nodes.push_back(n);
		const int i = (int)m_nodes.size() - 1;
		if (m_head >= 0)
			m_nodes[m_head].prev = i;
		m_head = i;
		if (m_tail < 0)
			m_tail = m_head;
		m_linked = false;
		m_flag30 = false;
		return m_head;
	}
	void copyFrom(const RA3MoverPath &src)	///< 698B70: the nodes, the flags, the cursor's node, the fraction, the cache
	{
		clear();
		m_linked = src.m_linked;
		m_flag30 = src.m_flag30;
		m_flag31 = src.m_flag31;
		m_reorient = src.m_reorient;
		m_fraction = src.m_fraction;
		m_cache = src.m_cache;
		m_cacheExtra = src.m_cacheExtra;
		for (int i = src.m_head; i >= 0; i = src.m_nodes[i].next)
		{
			appendCopy(src.m_nodes[i]);
			if (i == src.m_cursor)
				m_cursor = m_tail;
		}
		if (m_cursor < 0)
			m_cursor = m_head;
	}

	// ---- the curve: 6AD3A0 ----
	/// rebuilds the path with arcs: from the head (no cursor), or after the cursor's next node (the cursor's segment is
	/// kept, and the cursor moves to its copy). The path before is kept as the original reference (+64 / +68)
	void buildCurve(const RA3CurveParams &prm, RA3MoverEnv &env);

	// ---- sampling ----
	/// 691A70: the point dist (0.1 at least) ahead of the cursor along the path; writes the sample cache (+44..52), never
	/// moves the cursor. Past the end: the last node
	RA3PathSample sampleAhead(float dist, RA3MoverEnv &env);
	/// 691D70: sampleAhead by the locomotor's speed (its virtual +0x104: Locomotor+56), 80 without a locomotor
	RA3PathSample sampleLookahead(const float *speed, RA3MoverEnv &env)
	{
		return sampleAhead(speed ? *speed : 80.0f, env);
	}
	/// 69D770: puts the cursor on the segment nearest p in XY, searching on from the cursor (a segment must be nearer
	/// by 0.1 squared to win; the search stops once one within 0.2 squared is found and a later one is not nearer).
	/// followLinks: along +8 (777DC0) rather than +0 (the same here). false: no path / no segment
	bool projectAndCommit(const RA3MoverVec &p, float speed, bool followLinks, RA3MoverEnv &env);
	/// 777DC0's path part: Path32 (stops it dead when the point a step ahead is more than 45 degrees off its facing),
	/// then the point a step ahead (its speed), committed by projection, then the next point ahead (the candidate).
	/// speed: the locomotor's (+56), set to 0 by a Path32 stop
	Step step(float *speed, const RA3MoverVec &objPos, const RA3MoverVec &objDir, RA3MoverEnv &env);
	/// 715630: when `to` is across the boundary (env.boundaryHit), the first point across it on the way from `from` in
	/// steps of 5 (within the object's radius plus 25 a step), else `to`
	static RA3MoverVec boundaryCorrect(const RA3MoverVec &from, const RA3MoverVec &to, float objRadius, RA3MoverEnv &env);

	// ---- state ----
	int head() const { return m_head; }
	int tail() const { return m_tail; }
	int cursor() const { return m_cursor; }	///< -1: none yet (the head)
	float fraction() const { return m_fraction; }
	void setCursor(int node, float fraction) { m_cursor = node; m_fraction = fraction; }
	void setSpecial(int node, int special) { m_nodes[node].special = special; }	///< (69A070) the waypoint a node stands for
	const RA3MoverNode &node(int i) const { return m_nodes[i]; }
	int nodeIndexInPath(int node) const	///< 0 for the head ... (-1: not in the path)
	{
		int k = 0;
		for (int i = m_head; i >= 0; i = m_nodes[i].next, ++k)
			if (i == node)
				return k;
		return -1;
	}
	int countNodes() const
	{
		int k = 0;
		for (int i = m_head; i >= 0; i = m_nodes[i].next)
			++k;
		return k;
	}
	const RA3MoverVec &sampleCache() const { return m_cache; }
	bool reorientPending() const { return m_reorient; }	///< Path32
	void setReorientPending(bool on) { m_reorient = on; }
	bool specialEnd() const { return m_specialEnd; }	///< Path33 (6A0A10, from 6A56E0 as 7866A0 asks it again: it brakes before it turns)
	void setSpecialEnd(bool on) { m_specialEnd = on; }
	/// (e14_s56: S6; 8084B0, E1) +34: the path was asked again once for its Path33 (AIInternalMoveToState::update)
	bool specialEndRepathed() const { return m_specialEndRepathed; }
	void setSpecialEndRepathed(bool on) { m_specialEndRepathed = on; }
	int useCount() const { return m_useCount; }	///< +12
	const std::vector<RA3MoverNode> &originalNodes() const { return m_original; }	///< +64 / +68, in path order

private:
	void link(RA3MoverNode &n)
	{
		n.prev = m_tail;
		m_nodes.push_back(n);
		const int i = (int)m_nodes.size() - 1;
		if (m_tail >= 0 && m_linked)
		{
			m_nodes[m_tail].next = i;
			m_nodes[m_tail].segLen = -1.0f;
		}
		m_tail = i;
		if (m_head < 0)
			m_head = i;
	}
	struct ArcWay	///< which arc it is to leave on
	{
		float radius;
		float maxAngle;		///< turned away further than this it does not
		bool refuses;		///< and then, or when the next node is too near for the radius, it is not to go at all
		bool otherSide;		///< the long way round, to the side the next node is not on
		bool quarterOld;	///< not with exactly a quarter of a turn to make, as before
	};
	struct Arc	///< its points are the arm from the centre, turned by each, count times
	{
		RA3MoverFlat centre, arm;
		float radius, each;		///< each: to the left above 0
		int count;
	};
	static bool planArc(const RA3MoverVec &from, const RA3MoverVec &to, const RA3MoverVec &dir, const ArcWay &way, Arc &arc);
	static RA3MoverVec arcPoint(const Arc &arc, int i, float z);
	static bool arcIsClear(const RA3MoverNode &from, const RA3MoverVec &to, const RA3MoverVec &dir, const ArcWay &way,
		const RA3CurveParams &prm, RA3MoverEnv &env);
	bool layArc(RA3MoverNode &from, const RA3MoverVec &to, const RA3MoverVec &dir, const ArcWay &way);
	void reverseConnect(RA3MoverNode &from, const RA3MoverVec &to, const RA3MoverVec &dir, float radius);
	void fillet(const RA3MoverNode &prev, RA3MoverNode &cur, const RA3MoverNode &next, float radius);

	std::vector<RA3MoverNode> m_nodes;
	std::vector<RA3MoverNode> m_original;	///< the path before the last curve build (+64 / +68)
	int m_originalCursor = -1;
	int m_useCount = 0;			///< +12
	int m_head = -1;			///< +16
	int m_tail = -1;			///< +20
	bool m_linked = true;		///< +28: appends link and skip a point on the tail's XY
	bool m_flag30 = false;		///< +30
	bool m_flag31 = false;		///< +31
	bool m_reorient = false;	///< +32 Path32
	bool m_specialEnd = false;	///< +33 Path33
	bool m_specialEndRepathed = false;	///< +34 (8084B0: Path33's one more path asked)
	int m_cursor = -1;			///< +36
	float m_fraction = 0.0f;	///< +40
	RA3MoverVec m_cache = { 0, 0, 0 };	///< +44..52
	float m_cacheExtra = 0.0f;	///< +56 (copied by 698B70)
};

// ================================================================================================================
// the arithmetic (inline: header-only)

namespace RA3MoverMath
{
const float kPi = 3.1415927f;
const float kTwoPi = 6.2831855f;	///< dword_CB1200
const float kHalfPi = 1.5707964f;	///< flt_CB1204
const float kShort = 0.000099999997f;	///< a way whose square is not over this has no direction

typedef RA3MoverFlat Flat;

inline Flat above(const RA3MoverVec &v) { return { v.x, v.y }; }
inline Flat operator+(const Flat &a, const Flat &b) { return { a.x + b.x, a.y + b.y }; }
inline Flat operator-(const Flat &a, const Flat &b) { return { a.x - b.x, a.y - b.y }; }
inline Flat operator-(const Flat &v) { return { -v.x, -v.y }; }
inline Flat operator*(const Flat &v, float k) { return { v.x * k, v.y * k }; }
inline float dot(const Flat &a, const Flat &b) { return a.x * b.x + a.y * b.y; }
inline float cross(const Flat &a, const Flat &b) { return a.x * b.y - a.y * b.x; }	///< above 0: b is to the left of a

inline float oneOver(float lengthSquared)	///< one over the length; 0 for none
{
	return lengthSquared == 0.0f ? 0.0f : (float)(1.0 / sqrt((double)lengthSquared));
}
inline Flat unit(const Flat &v) { return v * oneOver(dot(v, v)); }
inline Flat unitUnlessShort(const Flat &v) { return dot(v, v) > kShort ? unit(v) : v; }

inline RA3MoverVec unit(const RA3MoverVec &v)	///< 4D9D00
{
	const float k = oneOver((v.x * v.x + v.y * v.y) + v.z * v.z);
	return { v.x * k, v.y * k, v.z * k };
}

/// turned to the left by an angle
class Turn
{
public:
	explicit Turn(float angle) : m_cos((float)DetMath::cos((double)angle)), m_sin((float)DetMath::sin((double)angle)) {}
	Flat operator()(const Flat &v) const { return { v.x * m_cos - v.y * m_sin, v.y * m_cos + v.x * m_sin }; }

private:
	float m_cos, m_sin;
};

/// the angle a cosine stands for; as good as none from 0.99 on (double: 68C580 returns it so)
inline double angleOf(float cosine)
{
	if (!(cosine < 0.99000001f))
		return 0.0;
	return DetMath::acos(cosine < -1.0f ? -1.0 : (double)cosine);
}

inline int arcCount(float angle, float radius)	///< 688C00: the points of an arc: 16 for half a turn at a radius of 30, 1..128
{
	const int n = (int)ceil((double)radius * (double)0.033333335f * (double)angle * (double)5.092958f);
	return n < 1 ? 1 : (n > 128 ? 128 : n);
}

struct Leg	///< (5C83C0) a straight way: its direction, its length
{
	Flat dir;
	float length;
};

inline Leg legOf(const Flat &from, const Flat &to)
{
	const Flat way = to - from;
	const float length = (float)sqrt((double)way.x * (double)way.x + (double)way.y * (double)way.y);
	return { length > kShort ? unit(way) : way, length };
}

/// (938D20) where the line through a along u meets the one through b along v; false: they never do
inline bool meet(const Flat &a, const Flat &u, const Flat &b, const Flat &v, Flat &out)
{
	const float slant = cross(u, v), slantSquared = slant * slant;
	if (slantSquared == 0.0f)
		return false;
	out = a + u * (cross(b - a, v) * slant / slantSquared);
	return true;
}

/// the part'th of the way from a to b
inline RA3MoverVec along(const RA3MoverVec &a, const RA3MoverVec &b, float part)
{
	return { a.x + (b.x - a.x) * part, a.y + (b.y - a.y) * part, a.z + (b.z - a.z) * part };
}

/// a leg up or down steeper than it is long is gone along slower, by its share, and slower still under a half
inline float climbPace(float length, double rise)
{
	const double share = (double)length / (fabs(rise) + 1.0);
	if (!(share <= 1.0))
		return 1.0f;
	const float pace = (float)share;
	return pace < 0.5f ? pace * 0.85000002f : pace;
}

/// (6FD230) whether a place is more than 45 degrees off the way it faces
inline bool isOffToTheSide(const RA3MoverVec &from, const RA3MoverVec &facing, const RA3MoverVec &to)
{
	const Flat way = above(to) - above(from);
	const float lengthSquared = dot(way, way);
	if (lengthSquared == 0.0f)
		return false;
	const float cosine = dot(above(facing), way * (float)(1.0 / (float)sqrt((double)lengthSquared)));
	const float angle = (float)DetMath::acos(cosine < -1.0f ? -1.0 : (cosine > 1.0f ? 1.0 : (double)cosine));
	return (double)angle > 0.7853981633974483;
}

/// (68C5F0, 6FAE20) whether it backs up to where its first leg ends: a FOUR_WHEELS that may, with that behind it
inline bool backsUpTo(const RA3CurveParams &prm, const RA3MoverVec &to)
{
	return prm.canMoveBackward && prm.appearance == 1 && dot(above(to) - above(prm.objectPos), above(prm.objectDir)) < 0.0f;
}
}	// namespace RA3MoverMath

// ---- 691A70 ----
inline RA3PathSample RA3MoverPath::sampleAhead(float dist, RA3MoverEnv &env)
{
	RA3PathSample out;
	if (m_head < 0)
	{
		m_cache = out.pos;
		return out;
	}
	float left = dist < 0.1f ? 0.1f : dist;	// (what is still to go)
	float done = m_fraction;	// (how much of the leg is behind it)
	int at = m_cursor >= 0 ? m_cursor : m_head;
	for (; m_nodes[at].next >= 0; at = m_nodes[at].next, done = 0.0f)
	{
		const RA3MoverNode &from = m_nodes[at], &to = m_nodes[from.next];
		const double dx = (double)to.pos.x - (double)from.pos.x, dy = (double)to.pos.y - (double)from.pos.y;
		float length = (float)sqrt(dx * dx + dy * dy), pace = 1.0f;
		switch (to.special != RA3_NODE_NORMAL ? env.specialNodeKind(to.special) : 0)
		{
		case 1:	// (it never stops on such a leg: what is left of it is made a little too short)
			if ((1.0f - done) * length >= left)
				length = left / (1.0f - done) - 0.1f;
			break;
		case 3:
			pace = RA3MoverMath::climbPace(length, (double)to.pos.z - (double)from.pos.z);
			break;
		}
		const float rest = (1.0f - done) * length;
		if (rest >= pace * left)
		{
			out.node = at;
			out.pos = m_cache = RA3MoverMath::along(from.pos, to.pos, pace / length * left + done);
			out.layer = env.classifyLayer(out.pos, from.layer);
			return out;
		}
		left -= rest / pace;
	}
	out.node = m_tail;	// (past its end)
	out.pos = m_cache = m_nodes[m_tail].pos;
	return out;
}

// ---- 69D770 ----
inline bool RA3MoverPath::projectAndCommit(const RA3MoverVec &p, float speed, bool /*followLinks*/, RA3MoverEnv &env)
{
	using namespace RA3MoverMath;
	if (m_head < 0)
		return false;
	if (m_cursor < 0)
		m_cursor = m_head;
	const Flat place = above(p);
	float toBeat = 1.0e10f, bestPart = 0.0f;
	int best = -1;
	for (int at = m_cursor; m_nodes[at].next >= 0; at = m_nodes[at].next)
	{
		const Flat from = above(m_nodes[at].pos), leg = above(m_nodes[m_nodes[at].next].pos) - from;
		const float lengthSquared = dot(leg, leg);
		float part = lengthSquared != 0.0f ? dot(place - from, leg) / lengthSquared : 0.0f;
		part = part < 0.0f ? 0.0f : (part > 1.0f ? 1.0f : part);
		const Flat off = (leg * part + from) - place;
		const float distance = dot(off, off);
		if (distance < toBeat)
		{
			toBeat = distance + 0.1f;
			best = at;
			bestPart = part;
		}
		else if (toBeat < 0.2f)
			break;	// (it was as good as on that one, and it leads away again)
	}
	if (best < 0)
		return false;
	m_cursor = best;
	m_fraction = bestPart;
	if (speed > 0.0f)
		env.requestPathWork(*this, p, speed);
	return true;
}

// ---- 777DC0, the path part ----
inline RA3MoverPath::Step RA3MoverPath::step(float *speed, const RA3MoverVec &objPos, const RA3MoverVec &objDir,
	RA3MoverEnv &env)
{
	Step out;
	if (m_reorient)
	{
		m_reorient = false;
		out.stoppedForReorient = RA3MoverMath::isOffToTheSide(objPos, objDir, sampleAhead(*speed, env).pos);
		if (out.stoppedForReorient)
			*speed = 0.0f;
	}
	++m_useCount;
	out.pose = sampleLookahead(speed, env);
	projectAndCommit(out.pose.pos, *speed, true, env);
	env.pathStepped(*speed);
	out.candidate = sampleLookahead(speed, env);
	if (m_useCount)
		--m_useCount;
	return out;
}

// ---- 715630 ----
inline RA3MoverVec RA3MoverPath::boundaryCorrect(const RA3MoverVec &from, const RA3MoverVec &to, float objRadius,
	RA3MoverEnv &env)
{
	const float STRIDE = 5.0f;
	if (!env.boundaryHit(to))
		return to;
	const RA3MoverVec way = { to.x - from.x, to.y - from.y, to.z - from.z };
	const float farSquared = (way.x * way.x + way.z * way.z) + way.y * way.y;
	const float k = RA3MoverMath::oneOver(farSquared);
	float reach = objRadius * objRadius;	// (grows by a stride's square with each stride)
	if (!(farSquared > reach))
		return to;
	RA3MoverVec p = from;
	while (!env.boundaryHit(p))
	{
		p.x += way.x * k * STRIDE;
		p.y += way.y * k * STRIDE;
		p.z += way.z * k * STRIDE;
		reach += STRIDE * STRIDE;
		if (farSquared <= reach)
			return to;
	}
	return p;
}

// ---- 69DC60: the arc at a corner ----
/// The corner is rounded by a circle that touches both its legs: its centre is where the two lines meet that run beside
/// them, a radius to the inner side. It is always walked as a right turn's circle is: a left turn's corner is taken from its far
/// end back, and its arc laid the other way round
inline void RA3MoverPath::fillet(const RA3MoverNode &prev, RA3MoverNode &cur, const RA3MoverNode &next, float radius)
{
	using namespace RA3MoverMath;
	const Flat before = above(prev.pos), corner = above(cur.pos), after = above(next.pos);
	Leg in = legOf(before, corner), out = legOf(corner, after);
	const float most = (in.length > out.length ? out.length : in.length) * 0.75f;	// three quarters of the shorter leg
	const bool leftTurn = cross(in.dir, out.dir) >= 0.0f;
	if (leftTurn)
	{
		in = legOf(after, corner);
		out = legOf(corner, before);
	}
	const float angle = (float)angleOf(dot(in.dir, out.dir));
	if (cur.special != RA3_NODE_NORMAL || angle > 2.8274333f)
	{
		appendCopy(cur);
		return;
	}
	float r = radius > most ? most : radius;
	if ((double)angle < 0.7225663304328919)	// (0.23 pi: a slight one is taken wider)
		r *= 1.75f;

	const Turn toTheRight(-kHalfPi);
	const Flat sideIn = toTheRight(in.dir * r), sideOut = toTheRight(out.dir * r);
	const float sweep = (float)angleOf(dot(unitUnlessShort(sideIn), unitUnlessShort(sideOut)));
	const int count = arcCount(sweep, r);
	if (count < 2)
	{
		appendCopy(cur);
		return;
	}
	const Flat startIn = sideIn + (leftTurn ? after : before), startOut = sideOut + corner;
	const Leg besideIn = legOf(startIn, sideIn + corner), besideOut = legOf(startOut, sideOut + (leftTurn ? before : after));
	Flat centre;
	if (!meet(startIn, besideIn.dir, startOut, besideOut.dir, centre))
		return;	// (the original appends nothing then)

	const auto put = [&](const Flat &p) { appendPoint({ p.x, p.y, cur.pos.z }, cur.layer); };
	Flat arm = -(leftTurn ? sideOut : sideIn);	// (from the centre to the point it is at)
	const Flat end = centre - (leftTurn ? sideIn : sideOut);
	const float each = sweep / (float)count;
	const Turn onward(leftTurn ? each : -each);
	put(centre + arm);
	for (int i = 1; i < count; ++i)
	{
		arm = onward(arm);
		put(centre + arm);
	}
	put(end);
	cur.pos.x = end.x;
	cur.pos.y = end.y;
}

// ---- 6A7B70: the arc from the start ----
/// It leaves along dir on a circle to the side the next node is on (or to the other one) till that node is straight ahead.
/// false: refused (way.refuses: too near for its radius, or turned away too far; or the other side, with less than a quarter of
/// a turn to make). An arc of no points: straight on
inline bool RA3MoverPath::planArc(const RA3MoverVec &from, const RA3MoverVec &to, const RA3MoverVec &dir, const ArcWay &way,
	Arc &arc)
{
	using namespace RA3MoverMath;
	arc.count = 0;
	arc.radius = way.radius;
	const RA3MoverVec leg = { to.x - from.x, to.y - from.y, to.z - from.z };
	const double half = 0.5 * sqrt((double)leg.x * (double)leg.x + (double)leg.z * (double)leg.z + (double)leg.y * (double)leg.y);
	if ((double)arc.radius > half)
	{
		if (way.refuses)
			return false;
		arc.radius = (float)half;
	}
	const float r = arc.radius;
	const RA3MoverVec ahead = unit(dir);
	const RA3MoverVec onLeg = (leg.x * leg.x + leg.z * leg.z) + leg.y * leg.y > kShort ? unit(leg) : leg;
	const float angle = (float)angleOf((ahead.x * onLeg.x + ahead.z * onLeg.z) + ahead.y * onLeg.y);
	if (angle > way.maxAngle)
		return !way.refuses;
	if (!(angle >= 0.19634955f))	// (a sixteenth of half a turn)
		return true;
	bool left = cross(above(ahead), above(onLeg)) > 0.0f;
	if (way.otherSide)
	{
		// (6A7E2D, E2: C18D88) a quarter of a turn is enough
		if (way.quarterOld ? !(angle > kHalfPi) : angle < kHalfPi)
			return false;
		left = !left;
	}

	const float side = left ? kHalfPi : -kHalfPi;
	const Turn outward(-side);
	const Flat toCentre = Turn(side)(above(ahead)) * r;
	const Flat target = above(to);
	arc.centre = above(from) + toCentre;
	arc.arm = -toCentre;
	// the circle's point beside the target, where a line from the centre to it is turned outward (its height counts in that)
	const Flat beside = outward(target - arc.centre);
	const Flat endArm = above(unit(RA3MoverVec{ beside.x, beside.y, to.z })) * r;
	const Flat first = unitUnlessShort(arc.arm), last = unitUnlessShort(endArm);
	float round = (float)angleOf(dot(first, last));
	if ((cross(last, first) > 0.0f) == left)
		round = kTwoPi - round;	// (the long way)
	// and on from there till it looks at the target
	const Flat rest = outward(unit(target - (endArm + arc.centre)));
	const double sum = angleOf(dot(rest, last)) + (double)round;
	float total = (float)sum;
	if (sum > (double)(kTwoPi - kHalfPi))
	{
		total -= kTwoPi;	// (it was there all but a quarter before)
		if (total < 0.0f)
			total = 0.0f;
	}
	const int count = arcCount(total, r);
	if (count >= 2)
	{
		arc.count = count;
		arc.each = (left ? total : -total) / (float)count;
	}
	return true;
}

inline RA3MoverVec RA3MoverPath::arcPoint(const Arc &arc, int i, float z)
{
	using namespace RA3MoverMath;
	const Flat p = Turn((float)i * arc.each)(arc.arm) + arc.centre;
	return { p.x, p.y, z };
}

/// whether it could go that way: every point of the arc, and straight on from its end
inline bool RA3MoverPath::arcIsClear(const RA3MoverNode &from, const RA3MoverVec &to, const RA3MoverVec &dir, const ArcWay &way,
	const RA3CurveParams &prm, RA3MoverEnv &env)
{
	Arc arc;
	if (from.special != RA3_NODE_NORMAL)
		return true;
	if (!planArc(from.pos, to, dir, way, arc))
		return false;
	for (int i = 1; i <= arc.count; ++i)
		if (!env.isPassable(arcPoint(arc, i, from.pos.z), from.layer, prm.surfaceMask))
			return false;
	return arc.count == 0 || prm.skipFinalLineCheck ||
		env.isLineClear(arcPoint(arc, arc.count, from.pos.z), to, from.layer, prm.surfaceMask, prm.lineFlag);
}

/// appends from and its arc, whose end from is at then; false: it goes straight on
inline bool RA3MoverPath::layArc(RA3MoverNode &from, const RA3MoverVec &to, const RA3MoverVec &dir, const ArcWay &way)
{
	Arc arc = {};
	if (from.special == RA3_NODE_NORMAL && !planArc(from.pos, to, dir, way, arc))
		return false;
	appendCopy(from);
	for (int i = 1; i <= arc.count; ++i)
	{
		const RA3MoverVec p = arcPoint(arc, i, from.pos.z);
		appendPoint(p, from.layer);
		if (i == arc.count)
			from.pos = p;
	}
	return arc.count > 0;
}

// ---- 6A85C0: backing up to a node behind it, then on ----
/// Backwards on one circle to a place two radii beside its way and half a radius on, then from there on a second one to the node
inline void RA3MoverPath::reverseConnect(RA3MoverNode &from, const RA3MoverVec &to, const RA3MoverVec &dir, float radius)
{
	using namespace RA3MoverMath;
	const RA3MoverVec back = { -dir.x, -dir.y, -dir.z };
	const RA3MoverVec leg = { to.x - from.pos.x, to.y - from.pos.y, to.z - from.pos.z };
	const float k = oneOver((leg.z * leg.z + leg.y * leg.y) + leg.x * leg.x);
	const Flat legDir = above(leg) * k, both = legDir + above(back);	// (halfway between the two)
	Flat aside = unit(Flat{ -both.y, both.x }) * (radius * 2.0f);
	if (cross(above(back), legDir) > 0.0f)
		aside = -aside;
	const float half = radius * 0.5f;
	const Flat place = (above(from.pos) + aside) + both * half;
	const ArcWay way = { radius, kPi, false, false, false };
	layArc(from, { place.x, place.y, from.pos.z + (leg.z * k + back.z) * half }, back, way);
	layArc(from, to, { -aside.x, -aside.y, 0.0f }, way);
}

// ---- 6AD3A0 ----
inline void RA3MoverPath::buildCurve(const RA3CurveParams &prm, RA3MoverEnv &env)
{
	using namespace RA3MoverMath;
	if (m_head < 0)
		return;
	int first = m_head;
	if (m_cursor >= 0)	// (it starts after the end of the leg it is on)
	{
		const int end = m_nodes[m_cursor].next;
		first = end >= 0 ? m_nodes[end].next : -1;
	}
	if (first < 0)
		return;
	// the path before, as the original reference (+64 / +68: 698B70)
	m_original.clear();
	m_originalCursor = -1;
	for (int i = m_head; i >= 0; i = m_nodes[i].next)
	{
		if (i == m_cursor)
			m_originalCursor = (int)m_original.size();
		m_original.push_back(m_nodes[i]);
	}
	const bool keepsLeg = first != m_head;
	const int oldCursor = m_cursor;
	std::vector<RA3MoverNode> old;
	old.swap(m_nodes);
	m_linked = true;
	m_head = m_tail = -1;

	const RA3MoverVec &h = prm.heading;
	const RA3MoverVec behind = { -h.x, -h.y, -h.z };
	const RA3MoverVec heading = prm.reversing ? behind : h;
	RA3MoverVec dir = heading;
	const int second = old[first].next;
	float radius = 0.0f, backRadius = 0.0f;
	bool backsRound = false;	// (behind it, and far enough for two circles)
	if (prm.hasLocomotor)
	{
		const double scale = env.randomTurnRadiusScale(prm.minRandomTurnRadiusScale, prm.maxRandomTurnRadiusScale);
		radius = (float)(scale * (double)(prm.fast ? prm.fastTurnRadius : prm.slowTurnRadius));
		if (second >= 0 && backsUpTo(prm, old[second].pos))
		{
			dir = { -dir.x, -dir.y, -dir.z };
			const Flat leg = above(old[second].pos) - above(old[first].pos);
			const float length = (float)sqrt((double)leg.x * (double)leg.x + (double)leg.y * (double)leg.y);
			backRadius = prm.slowTurnRadius <= prm.fastTurnRadius ? prm.fastTurnRadius : prm.slowTurnRadius;
			backsRound = (double)(length < 0.0099999998f ? 0.0099999998f : length) > (double)backRadius * 3.0;
		}
	}
	const bool reforms = prm.hasLocomotor && prm.reorientIfTurnTooSharp;
	const float cornerRadius = prm.hasLocomotor ? prm.fastTurnRadius : 10.0f;
	RA3MoverNode &from = old[first];
	if (backsRound)
		reverseConnect(from, old[second].pos, heading, backRadius);
	else if (radius <= 0.0f)
	{
		appendCopy(from);
		if (reforms)
			m_reorient = true;
	}
	else if (second < 0)
		appendCopy(from);
	else
	{
		const RA3MoverNode &to = old[second];
		ArcWay way = { radius, prm.maxTurnWithoutReform, reforms, false, prm.quarterOld };
		if (prm.fast && prm.turnThresholdHS <= way.maxAngle)
			way.maxAngle = prm.turnThresholdHS;
		const bool clear = arcIsClear(from, to.pos, dir, way, prm, env);
		if (!clear && reforms)
		{
			m_reorient = true;
			appendCopy(from);
		}
		else
		{
			if (!clear && prm.behaviorZ != 9)
			{
				way.otherSide = true;
				if (!arcIsClear(from, to.pos, dir, way, prm, env))	// (neither side: a small one on its own side)
				{
					way.otherSide = false;
					way.radius = 10.0f;
				}
			}
			if (layArc(from, to.pos, dir, way))
			{
				// the arc's end and the way on make a corner, too: half way to the next node
				RA3MoverNode end;
				end.pos = from.pos;
				end.layer = 1;
				from.pos = { (to.pos.x + end.pos.x) * 0.5f, (to.pos.y + end.pos.y) * 0.5f, (to.pos.z + end.pos.z) * 0.5f };
				fillet(end, from, to, cornerRadius);
			}
		}
	}
	// the corners after it
	for (int before = first, at = second; at >= 0; before = at, at = old[at].next)
	{
		const int after = old[at].next;
		if (after >= 0 && old[at].special == RA3_NODE_NORMAL && old[after].special == RA3_NODE_NORMAL)
			fillet(old[before], old[at], old[after], cornerRadius);
		else
			appendCopy(old[at]);
	}
	m_cursor = -1;	// (the original leaves +36 on the freed node; a fresh path has none)
	if (keepsLeg)	// the leg it is on stays in front, the cursor on its copy
	{
		const RA3MoverNode &on = old[oldCursor], &end = old[on.next];
		prependPoint(end.pos, end.layer, end.special);
		m_cursor = prependPoint(on.pos, on.layer, on.special);
	}
}

// ================================================================================================================
// the step (rules 4, M2): 7D7BA0 for the ground appearances and what it calls -- 79C930 (four wheels, ship; treads by
// 7ADEF0), 79CD10 (two legs), 79CFA0 (hover), each with 777DC0 (the speed, the braking, the path's samples) and 78D6C0
// (the facing along the path), 79C870 / 78D1D0 (a turn toward a point), 7159F0 (the path's tangent), 6FAD50 (slowing for
// a turn) -- and 68C720 (the rest of the path, as the brake chain measures it). Engine-free like the rest: the engine's
// mover (RA3Mover) fills RA3StepParams and RA3StepObject each step and applies what RA3MoverLoco holds after it.
// Not here, for no locomotor of Red Alert 3's or Uprising's data has them: CanMoveBackward's own backing up (79C930: unless where it was as its order came,
// Locomotor+12 / +16, is farther than BackingUpDistanceMin and its way longer than BackingUpDistanceMax, or the turn over BackingUpAngle), DownhillOnly
// (79CD10), the HOVER_TANK's and the HORDE's own steps (79D2C0, 7C1370). In RA3Mover and RA3Locomotor: the bridge ahead, the pitch, the timed cap.

enum
{
	RA3_APP_TWO_LEGS = 0, RA3_APP_FOUR_WHEELS = 1, RA3_APP_HOVER = 2, RA3_APP_HOVER_TANK = 3, RA3_APP_WINGS = 4,
	RA3_APP_HORDE = 5, RA3_APP_HUGE_TWO_LEGS = 6, RA3_APP_TREADS = 7, RA3_APP_SHIP = 8, RA3_APP_OTHER = 9
};

enum
{
	RA3_LOCO_BRAKING = 0x1,			///< Loc64 bit 1: it brakes for the end
	RA3_LOCO_NO_END_BRAKING = 0x10,	///< no braking for the end (73ABC0: a WINGS one; 800260 takes it off, 8009F0 puts it on again)
	RA3_LOCO_BACKWARDS = 0x80,		///< it moves backwards this step
	RA3_LOCO_START_ANGLE = 0x2000	///< 7159F0 took its facing at the path's first node (+192)
};

/// RA3MoverLoco::turnShown
enum { RA3_TURN_SHOWN_LEFT = 0x1, RA3_TURN_SHOWN_RIGHT = 0x2, RA3_TURN_SHOWN_LEFT_FAST = 0x4, RA3_TURN_SHOWN_RIGHT_FAST = 0x8 };

/// what the original's locomotor keeps between steps (Locomotor +56, +64, +160, +164, +184, +192) and its matrix
/// (+112..156: the x axis and the translation; the step builds the pose there, 7D7BA0's end puts it on the object)
struct RA3MoverLoco
{
	float speed = 0.0f;			///< +56: the distance of a step
	unsigned flags = 0;			///< +64 (RA3_LOCO_*)
	bool reverse = false;		///< +164: it moves backwards (the reverse move order)
	bool slowMove = false;		///< +160 (777DC0: DECELERATE may show once it went at speed)
	int turnDir = 0;			///< +184: which way it turns (-1, 0, 1)
	bool shortLeg = false;		///< +161 (7D7BA0, 6DFF40): the path's first leg is under 10
	unsigned turnShown = 0;		///< Object+188's TURN_* conditions as the last step left them (RA3_TURN_SHOWN_*), not the logic's
	float startAngle = 0.0f;	///< +192
	float m00 = 1.0f, m10 = 0.0f;	///< the matrix's x axis (cos, sin of its facing)
	RA3MoverVec pos = { 0, 0, 0 };	///< its translation (+124, +140, +156): where the step puts the object
	RA3MoverVec candidate = { 0, 0, 0 };	///< Object+552: the point a step further on
	bool hasCandidate = false;	///< Object+566
	bool walking = false;		///< Object+176 0x100000 WALKING (no such engine model condition: kept here)
	bool accelerate = false;	///< Object+188 0x1000 ACCELERATE
	bool decelerate = false;	///< Object+188 0x2000 DECELERATE
	bool moved = false;			///< this step ran the path part (777DC0 with a path)
	bool level = false;			///< this step set it along its path (78D6C0), its nose neither up nor down
	RA3PushVec disturbance = { 0.0f, 0.0f, 0.0f };	///< (M3) 7559A0's output this step (a log's)
};

/// a step's values: the template's and the locomotor's caps (the engine's override setters), a step's units
struct RA3StepParams
{
	int appearance = RA3_APP_TREADS;	///< +100
	float maxSpeed = 0.0f;			///< 75C8C0 with Loc36 (a step)
	float accelSeconds = 1.0f;		///< +52
	float brakeSeconds = 1.0f;		///< +64
	float accelCap = 1.0e30f;		///< Loc40
	float brakeCap = 1.0e30f;		///< Loc44
	float turnSeconds = 1.0f;		///< +20 (+24 damaged)
	float turnCap = 1.0e30f;		///< the engine's turn rate override (the original has none)
	float minSpeed = 0.0f;			///< +16
	float accDecTrigger = 0.0f;		///< +124 (times the top speed: ACCELERATE / DECELERATE below it)
	float walkDistance = 0.0f;		///< +128
	float circlingRadius = 0.0f;	///< +88 (79CD10)
	bool clamp = false;				///< +389 ClampOrientationToPathTangent
	float turnThreshold = 0.2617994f;	///< +44
	float pivot = 0.0f;				///< Object+288 x +196: the turn's pivot ahead of its centre
	bool backingUpStopWhenTurning = false;	///< +386
	bool halfTurn = false;			///< the AI's virtual +632 (half the turn)
	bool fastTurnFlags = false;		///< +384 EnableHighSpeedTurnFlags (showTurn)
	bool noTurnFlags = false;		///< the AI's virtual +632 again: no TURN_* condition (showTurn)
	bool shownTurns = false;		///< a path's short first leg counts for them (+161; CSE_RA3_TURN_SHOWN_OLD not 1)
	bool shortLegs = false;			///< ask whether the leg it is on is short (+161)
	bool legAtCursor = false;		///< (6DFF40, E1) one leg counts for both, the one it is on (CSE_RA3_SHORT_LEG_OLD not 1)
	float stepsPerSecond = 15.0f;	///< GameLogic_this[111] x flt_CDBC58
	bool segmentTangent = false;	///< a test: the round-15 harness's tangent (the segment's direction) instead of 7159F0
	float turnSizeScale = 1.0f;		///< 0x0070C700: COLLISION_GEOMETRY_SIZE_MULT (33) divides turnPerStep
	bool ignoreLowSpeedAngleMultiplier = false;	///< EP1 +392 (0x007B36E0)
	bool brakeBeforeReorienting = false;	///< +391 (0x00798760)
	bool toPoint = false;			///< no path: straight to the goal (777DC0's branch without AI+336)
	bool turnShownFirst = false;	///< (7C1C30) a winged one's first turn is on the object before the rest of its step
};

/// the object as the step sees it (its values at the step's start)
struct RA3StepObject
{
	RA3MoverVec pos = { 0, 0, 0 };	///< +56
	float angle = 0.0f;				///< +68
	RA3MoverVec dir = { 1, 0, 0 };	///< its cached direction (cos, sin)
	bool blocked = false;			///< 7DCFD0: blocked this step (+400 > 0)
	bool noDisturbances = true;		///< AI+340 == AI+344 (M3): the queue is empty
	bool turning = false;			///< Object+188 0x4000 / 0x8000 (TURN_LEFT / TURN_RIGHT: 6FAD50)
	bool hasSpeed = false;			///< speed is set (CSE_RA3_POSE_NEXT_OLD=1: not)
	RA3MoverVec speed = { 0, 0, 0 };	///< 6FD340 as the step begins
	RA3DisturbanceQueue *disturbances = nullptr;	///< (M3) AI+340, 777DC0 consumes it (7559A0); none: no queue
	float radius = 0.0f;			///< its radius (715630's)
};

class RA3MoverStep
{
public:
	/// 6DFF40: from the cursor's node to the next one it is less than 10
	static bool onShortLeg(const RA3MoverPath &path)
	{
		if (path.head() < 0 || path.cursor() < 0)
			return false;
		const RA3MoverNode &from = path.node(path.cursor());
		if (from.next < 0)
			return false;
		const RA3MoverNode &to = path.node(from.next);
		const float dx = to.pos.x - from.pos.x, dy = to.pos.y - from.pos.y;
		return dx * dx + dy * dy < 100.0f;
	}
	/// 7D7BA0: one step toward goal (the point desired ahead on the path: 7DCFD0's 691A70), remaining the rest of the way
	/// (68C720 from goal, plus AI392). The pose is in loco (m00, m10, pos) when it returns
	static void run(RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj,
		const RA3MoverVec &goal, float remaining, float desired, RA3MoverEnv &env)
	{
		if (p.shortLegs && !p.legAtCursor && onShortLeg(path))
		{
			RA3StepParams q = p;
			q.shortLegs = false;
			q.turnThreshold *= 0.0625f;
			run(path, loco, q, obj, goal, remaining, desired, env);
			return;
		}
		loco.m00 = obj.dir.x;	// (the object's matrix into the locomotor's)
		loco.m10 = obj.dir.y;
		loco.pos = obj.pos;
		loco.moved = loco.level = false;
		// (6DFF40, E1: path +36, its cursor's node; none before its first step) not the path's first leg
		loco.shortLeg = p.legAtCursor ? onShortLeg(path) : p.shownTurns && firstLegUnder10(path);
		const float wanted = desired > p.maxSpeed ? p.maxSpeed : desired;
		if (obj.blocked && obj.noDisturbances)
		{
			// blocked, nothing pushing it: it turns toward the goal and does not move
			turnToward(loco, p, obj, goal, turnPerStep(p), nullptr);
			return;
		}
		switch (p.appearance)
		{
		case RA3_APP_TWO_LEGS:
		case RA3_APP_HUGE_TWO_LEGS:
			legs(path, loco, p, obj, goal, remaining, wanted, env);
			break;
		case RA3_APP_HOVER:
		case RA3_APP_HOVER_TANK:
			hover(path, loco, p, obj, goal, remaining, wanted, env);
			break;
		case RA3_APP_OTHER:	// (7D7BA0's default is the winged ones' 7C1C30)
		case RA3_APP_WINGS:	// (rules 4, S-E3 = r26 D W-2: the native aircraft on the mover, RA3Mover::wingsOn)
			wings(path, loco, p, obj, goal, remaining, wanted, env);
			break;
		default:	// FOUR_WHEELS, SHIP; TREADS (7ADEF0)
			wheels(path, loco, p, obj, goal, remaining, wanted, env);
			break;
		}
		loco.shortLeg = false;	// (its end; a blocked step leaves it as it is)
	}

	/// 79C930
	static void wheels(RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj,
		const RA3MoverVec &goal, float remaining, float wanted, RA3MoverEnv &env)
	{
		const float toGoal = goalAngle(obj, goal);
		const float off = turnThatSlows(loco, p, wrapPi(toGoal - obj.angle), !p.ignoreLowSpeedAngleMultiplier);
		turnAhead(loco, p, obj, frontFor(loco, toGoal));
		if (!(p.maxSpeed > 0.0f))
			return;
		move(path, loco, p, obj, goal, remaining, slowForTurn(loco, p, obj, off, wanted), env);
		faceTangent(path, loco, p, obj, env);
	}

	/// 79CD10: only the huge ones slow down for a turn, to a tenth of their speed at least
	static void legs(RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj,
		const RA3MoverVec &goal, float remaining, float wanted, RA3MoverEnv &env)
	{
		const float before = loco.speed;
		if (obj.noDisturbances)
			preTurn(loco, p, obj, goal);
		if (wanted <= 0.0f)
		{
			loco.speed = 0.0f;
			return;
		}
		if (p.appearance == RA3_APP_HUGE_TWO_LEGS)
		{
			float off = wrapPi(goalAngle(obj, goal) - obj.angle);
			if (p.circlingRadius > 0.0f)
			{
				if (accelPerStep(p) >= before)
					off *= 2.0f;
				else if (before > p.maxSpeed * 0.5f)
					off = 0.0f;
			}
			wanted = (1.0f - partOfSlowing(p, off, 0.89999998f)) * wanted;
		}
		move(path, loco, p, obj, goal, remaining, wanted, env);
		faceTangent(path, loco, p, obj, env);
	}

	/// (S-E3) 7C1C30 (r26 D 26.4.6 (3), E1; 7D7BA0 -> 7D02A0 for Appearance WINGS): 79C870 (the matrix turned toward the
	/// goal, unless it moves clamped to its path's tangent), 777DC0 (placed on its path, the speed's step further), 78D6C0
	/// (the facing along the path); no 6FAD50 (no slowing for a turn) and no going backwards
	/// The turn is put on the object at once (7E35D0, E1), so what follows starts from it: one that sets out from standing turns twice in that step
	static void wings(RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &was,
		const RA3MoverVec &goal, float remaining, float wanted, RA3MoverEnv &env)
	{
		RA3StepObject obj = was;
		loco.flags &= ~(unsigned)RA3_LOCO_BACKWARDS;
		preTurn(loco, p, obj, goal);
		if (p.turnShownFirst && (loco.m00 != obj.dir.x || loco.m10 != obj.dir.y))
		{
			obj.dir.x = loco.m00;
			obj.dir.y = loco.m10;
			obj.angle = (float)DetMath::atan2((double)loco.m10, (double)loco.m00);
		}
		move(path, loco, p, obj, goal, remaining, wanted, env);
		faceTangent(path, loco, p, obj, env);
	}

	/// 79CFA0 (its 744000 at the end not here)
	static void hover(RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj,
		const RA3MoverVec &goal, float remaining, float wanted, RA3MoverEnv &env)
	{
		const float toGoal = goalAngle(obj, goal);
		const float off = turnThatSlows(loco, p, wrapPi(toGoal - obj.angle), true);
		const float front = frontFor(loco, toGoal);
		if (goal.x != obj.pos.x || goal.y != obj.pos.y)
			turnAhead(loco, p, obj, front);
		move(path, loco, p, obj, goal, remaining, slowForTurn(loco, p, obj, off, wanted), env);
		faceTangent(path, loco, p, obj, env);
	}

	/// 777DC0: its speed, its place on its path a step on, what pushes it, and how it shows that it walks, sets out or slows down
	static void move(RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj,
		const RA3MoverVec &goal, float remaining, float wanted, RA3MoverEnv &env)
	{
		const float before = loco.speed;
		const bool still = p.appearance == RA3_APP_HOVER && hoversInPlace(loco, obj);
		changeSpeed(path, loco, p, remaining, wanted, env);
		if (path.head() >= 0)
		{
			const RA3MoverPath::Step on = path.step(&loco.speed, obj.pos, obj.dir, env);
			setPlace(loco, on.pose.pos, on.candidate.pos, obj.pos.z);
		}
		else if (p.toPoint)
			setPlace(loco, straightOn(loco, p, obj, goal), obj.pos, obj.pos.z);
		loco.pos.z = obj.pos.z;
		if (obj.disturbances != nullptr)
			pushAside(loco, obj, obj.disturbances->consume(), env);
		showGait(loco, p, before, remaining, still);
	}

	/// (777DC0) toward the speed wanted by a step's share. It brakes for the end once that is as near as it needs to get down to its
	/// least speed (5% more), till the end is three times as far off again
	static void changeSpeed(RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepParams &p, float remaining, float wanted, RA3MoverEnv &env)
	{
		const float down = brakePerStep(p), less = loco.speed - down, over = loco.speed - p.minSpeed;
		const float needs = over > 0.0f ? ((over / down + 1.0f) * (over * 0.5f + p.minSpeed)) * 1.05f : 0.0f;
		if (remaining > needs * 3.0f)
			loco.flags &= ~(unsigned)RA3_LOCO_BRAKING;
		const bool nearEnd = !(needs <= remaining) && !(loco.flags & RA3_LOCO_NO_END_BRAKING);
		if (nearEnd || (path.specialEnd() && path.head() >= 0 && path.sampleAhead(0.0f, env).node == path.head()))
		{
			loco.flags |= RA3_LOCO_BRAKING;
			wanted = less >= down ? less : down;
		}
		else
		{
			if (wanted > p.maxSpeed)
				wanted = p.maxSpeed;
			if (less >= wanted)
				wanted = less < 0.000099999997f ? 0.0f : less;
		}
		if (loco.speed < wanted && !(loco.flags & RA3_LOCO_BRAKING))
			loco.speed += accelPerStep(p);
		if (loco.speed > wanted)
			loco.speed = loco.speed - down < wanted ? wanted : loco.speed - down;
	}

	/// (777DC0 without a path) straight at the goal: its speed, 20 a second at least, the way left at most
	static RA3MoverVec straightOn(const RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj, const RA3MoverVec &goal)
	{
		const float dx = goal.x - obj.pos.x, dy = goal.y - obj.pos.y;
		const float way = (float)sqrt((double)(dx * dx + dy * dy)), least = 20.0f / p.stepsPerSecond;
		if (!(way > 0.001f))
			return loco.pos;
		float length = loco.speed > least ? loco.speed : least;
		if (length > way)
			length = way;
		return { obj.pos.x + dx / way * length, obj.pos.y + dy / way * length, obj.pos.z };
	}

	static void setPlace(RA3MoverLoco &loco, const RA3MoverVec &place, const RA3MoverVec &next, float z)
	{
		loco.pos.x = place.x;
		loco.pos.y = place.y;
		loco.candidate = { next.x, next.y, z };
		loco.hasCandidate = true;
		loco.moved = true;
	}

	/// (7559A0, M3) the disturbances move where it goes and the point a step on (where it stands when there is none), each as far as
	/// the boundary (715630). Next to nothing: neither
	static void pushAside(RA3MoverLoco &loco, const RA3StepObject &obj, const RA3PushVec &push, RA3MoverEnv &env)
	{
		loco.disturbance = push;
		const auto nothing = [](float part) { return fabsf(part) <= 1.1920929e-07f; };
		if (nothing(push.x) && nothing(push.y) && nothing(push.z))
			return;
		const auto pushed = [&](const RA3MoverVec &at)
		{
			return RA3MoverPath::boundaryCorrect(at, { push.x + at.x, push.y + at.y, push.z + at.z }, obj.radius, env);
		};
		const RA3MoverVec place = pushed(loco.pos), next = pushed(loco.hasCandidate ? loco.candidate : obj.pos);
		loco.pos.x = place.x;
		loco.pos.y = place.y;
		loco.candidate = { next.x, next.y, obj.pos.z };
		loco.hasCandidate = true;
	}

	/// (6FD340 as the step begins; CSE_RA3_POSE_NEXT_OLD=1: the last step's candidate less its place) up or down and hardly on, or not
	/// going anywhere on the map
	static bool hoversInPlace(const RA3MoverLoco &loco, const RA3StepObject &obj)
	{
		RA3MoverVec v = { 0.0f, 0.0f, 0.0f };
		if (obj.hasSpeed)
			v = obj.speed;
		else if (loco.hasCandidate)
			v = { loco.candidate.x - obj.pos.x, loco.candidate.y - obj.pos.y, loco.candidate.z - obj.pos.z };
		const float across = v.x * v.x + v.y * v.y;
		return across == 0.0f || (across <= 4.0f && v.z * v.z > 0.1f);
	}

	/// (777DC0's end) ACCELERATE, DECELERATE or WALKING: under AccDecTrigger of its top speed it shows that it sets out (WALKING when the end
	/// is nearer than WalkDistance) and that it brakes (WALKING when it never went at speed)
	static void showGait(RA3MoverLoco &loco, const RA3StepParams &p, float before, float remaining, bool still)
	{
		const float slow = p.accDecTrigger * p.maxSpeed;
		const bool setsOut = slow > before && loco.speed - before > accelPerStep(p) * 0.40000001f;
		const bool slowsDown = !setsOut && slow > loco.speed && (loco.flags & RA3_LOCO_BRAKING);
		loco.accelerate = setsOut && !still && remaining >= p.walkDistance;
		loco.decelerate = slowsDown && !still && loco.slowMove;
		if (setsOut || slowsDown)
			loco.walking = !loco.accelerate && !loco.decelerate;
		else if (before > slow)
		{
			if (remaining > p.walkDistance)
				loco.walking = false;
			if (!loco.walking)
				loco.slowMove = true;
		}
	}

	/// 78D6C0: along the path's tangent at the cursor, at its turn rate (ClampOrientationToPathTangent, moving)
	static void faceTangent(RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj,
		RA3MoverEnv &env)
	{
		if (!p.clamp || loco.speed == 0.0f || path.head() < 0)
			return;
		loco.turnDir = 0;
		const int leg = path.sampleAhead(0.0f, env).node;
		float way = 0.0f;
		if (!path.specialEnd() && tangent(path, loco, obj, leg, loco.pos, &way, p.segmentTangent))
		{
			const float most = turnPerStep(p), front = loco.reverse ? wrapPi(obj.angle - RA3MoverMath::kPi) : obj.angle;
			const float off = wrapPi(front - way);	// 555610
			const float to = fabsf(off) <= most ? way : (off > 0.0f ? front - most : front + most);
			const float c = (float)DetMath::cos((double)to), s = (float)DetMath::sin((double)to);
			loco.m00 = loco.reverse ? -c : c;
			loco.m10 = loco.reverse ? -s : s;
			loco.level = true;
		}
		showTurn(loco, p);
	}

	/// (CSE_RA3_SHORT_LEG_OLD=1) from the path's first node to its second
	static bool firstLegUnder10(const RA3MoverPath &path)
	{
		const int first = path.head();
		const int second = first >= 0 ? path.node(first).next : -1;
		if (second < 0)
			return false;
		const float dx = path.node(second).pos.x - path.node(first).pos.x, dy = path.node(second).pos.y - path.node(first).pos.y;
		return (float)sqrt((double)(dx * dx + dy * dy)) < 10.0f;
	}

	/// 7788C0: the TURN_* conditions after a turn. On a short leg (+161) those there stay till others take their
	/// place. Over half the top speed only with EnableHighSpeedTurnFlags, then the fast one too; none at a special node (the AI's +632)
	static void showTurn(RA3MoverLoco &loco, const RA3StepParams &p)
	{
		const bool fast = loco.speed > p.maxSpeed * 0.5f;
		if (!loco.shortLeg)
			loco.turnShown = 0;
		if (loco.turnDir == 0 || (fast && !p.fastTurnFlags) || p.noTurnFlags)
			return;
		const unsigned left = RA3_TURN_SHOWN_LEFT | (fast ? RA3_TURN_SHOWN_LEFT_FAST : 0);
		const unsigned right = RA3_TURN_SHOWN_RIGHT | (fast ? RA3_TURN_SHOWN_RIGHT_FAST : 0);
		loco.turnShown = loco.turnDir > 0 ? (loco.turnShown & ~right) | left : (loco.turnShown & ~left) | right;
	}

	/// which way its front is to be for it to go that way: the other way round when it goes backwards
	static float frontFor(RA3MoverLoco &loco, float way)
	{
		if (!loco.reverse)
		{
			loco.flags &= ~(unsigned)RA3_LOCO_BACKWARDS;
			return way;
		}
		loco.flags |= RA3_LOCO_BACKWARDS;
		return wrapPi(way - RA3MoverMath::kPi);
	}

	/// turned (preTurn) toward a far point that way
	static void turnAhead(RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj, float way)
	{
		preTurn(loco, p, obj, { (float)DetMath::cos((double)way) * 1000.0f + obj.pos.x, (float)DetMath::sin((double)way) * 1000.0f + obj.pos.y, obj.pos.z });
	}

	/// how much of the turn it has to make holds it back (79C930, 79CFA0): none along its path, or once it is over a quarter of its top
	/// speed; twice as much in the first step from standing
	static float turnThatSlows(const RA3MoverLoco &loco, const RA3StepParams &p, float off, bool twiceAtFirst)
	{
		if (p.clamp && loco.speed > 0.0f)
			return 0.0f;
		if (accelPerStep(p) < loco.speed)
			return loco.speed <= p.maxSpeed * 0.25f ? off : 0.0f;
		return twiceAtFirst ? off * 2.0f : off;
	}

	/// the part of its speed a turn takes away
	static float partOfSlowing(const RA3StepParams &p, float off, float most)
	{
		const double part = fabs((double)off) / (double)(p.clamp ? 0.2617994f : kSlowDivisor);
		return part <= (double)most ? (float)part : most;
	}

	/// 79C870: backwards, not along the path, or standing: the object's matrix, turned toward target
	static void preTurn(RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj, const RA3MoverVec &target)
	{
		if ((loco.flags & RA3_LOCO_BACKWARDS) || !p.clamp || loco.speed == 0.0f)
		{
			loco.m00 = obj.dir.x;
			loco.m10 = obj.dir.y;
			loco.pos = obj.pos;
			turnToward(loco, p, obj, target, turnPerStep(p), nullptr);
		}
	}

	/// 78D1D0: turned toward target, as seen from its pivot, by at most maxTurn. relOut: how far that is off (nothing when it is there)
	static void turnToward(RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj, const RA3MoverVec &target,
		float maxTurn, float *relOut)
	{
		loco.turnDir = 0;
		const float ahead = loco.reverse ? -1.0f : 1.0f;
		const float dx = target.x - (obj.dir.x * ahead * p.pivot + obj.pos.x), dy = target.y - (obj.dir.y * ahead * p.pivot + obj.pos.y);
		if (isHere(dx, dy))
			return;
		const float off = wrapPi((float)(DetMath::atan2((double)dy, (double)dx) - (double)obj.angle));
		if (relOut)
			*relOut = off;
		// (only what it shows goes by the threshold, a sixteenth of it on a short first leg)
		if (fabsf(off) > (loco.shortLeg ? p.turnThreshold * 0.0625f : p.turnThreshold))
			loco.turnDir = (off > 0.0f) != loco.reverse ? 1 : -1;
		float turn = off > maxTurn ? maxTurn : (off < -maxTurn ? -maxTurn : off);
		if (p.halfTurn)
			turn *= 0.5f;
		const RA3MoverMath::Flat front = RA3MoverMath::Turn(turn)({ loco.m00, loco.m10 });
		loco.m00 = front.x;
		loco.m10 = front.y;
		showTurn(loco, p);
	}

	/// 7159F0: which way the path goes at the pose. Over a leg's first 10 (or all of a shorter one) it swings round from the leg before,
	/// or, on the first one, from the way the object faced as it came on it. segmentOnly: the round-15 harness's substitute (the leg's own)
	static bool tangent(const RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepObject &obj, int node,
		const RA3MoverVec &pos, float *angleOut, bool segmentOnly)
	{
		using namespace RA3MoverMath;
		if (node < 0)
			return false;
		const RA3MoverNode &from = path.node(node);
		if (segmentOnly)
			return legAngle(path, from, angleOut);
		if (from.next < 0)
			return false;
		const Flat leg = above(path.node(from.next).pos) - above(from.pos);
		if (dot(leg, leg) < kShort)
			return false;
		const Flat dir = unit(leg);
		const float length = (float)sqrt((double)dot(leg, leg)), swing = length >= 10.0f ? 10.0f : length;
		const double gx = (double)pos.x - from.pos.x, gy = (double)pos.y - from.pos.y;
		const float gone = (float)sqrt(gx * gx + gy * gy);
		const float part = gone / swing >= 1.0f ? 1.0f : gone / swing;
		const float ownAngle = (float)DetMath::atan2((double)dir.y, (double)dir.x);
		if (from.prev < 0)
		{
			if (!(loco.flags & RA3_LOCO_START_ANGLE))
			{
				loco.flags |= RA3_LOCO_START_ANGLE;
				loco.startAngle = loco.reverse ? wrapPi(obj.angle - kPi) : obj.angle;
			}
			const float start = loco.startAngle, end = start > ownAngle ? kTwoPi + ownAngle : ownAngle;	// (to the left of it)
			const float endToRight = end - kTwoPi;
			*angleOut = end - start >= kPi ? (start - endToRight) * (1.0f - part) + endToRight : (end - start) * part + start;
			return true;
		}
		loco.flags &= ~(unsigned)RA3_LOCO_START_ANGLE;
		loco.startAngle = 0.0f;
		const Flat legBefore = above(from.pos) - above(path.node(from.prev).pos);
		if (dot(legBefore, legBefore) < kShort)
			return false;
		const Flat dirBefore = unit(legBefore);
		if (gone > 10.0f || fabsf(dot(dirBefore, dir)) == 1.0f)
		{
			*angleOut = ownAngle;
			return true;
		}
		const Flat now = unit((dir - dirBefore) * part + dirBefore);
		*angleOut = (float)DetMath::atan2((double)now.y, (double)now.x);
		loco.turnDir = (cross(dirBefore, dir) >= 0.0f) != loco.reverse ? 1 : -1;
		return true;
	}

	/// the way a node's leg goes, or the one to it when it is the last
	static bool legAngle(const RA3MoverPath &path, const RA3MoverNode &node, float *angleOut)
	{
		const RA3MoverNode &from = node.next >= 0 || node.prev < 0 ? node : path.node(node.prev);
		if (from.next < 0)
			return false;
		const RA3MoverVec &a = from.pos, &b = path.node(from.next).pos;
		*angleOut = (float)DetMath::atan2((double)b.y - a.y, (double)b.x - a.x);
		return true;
	}

	/// 6FAD50: the speed it may go at with a turn of that much to make: none of it at 15 degrees with ClampOrientationToPathTangent (1 at
	/// least then), at 45 without; backwards all of it, or none while it turns with BackingUpStopWhenTurning
	static float slowForTurn(const RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj, float off, float wanted)
	{
		float speed = wanted;
		if (!(loco.flags & RA3_LOCO_BACKWARDS))
			speed = (1.0f - partOfSlowing(p, off, 1.0f)) * wanted;
		else if (p.backingUpStopWhenTurning && obj.turning)
			speed = 0.0f;
		return p.clamp && speed < 1.0f ? 1.0f : speed;
	}

	/// 777A80 / 777B80: the top speed over the whole steps of AccelerationSeconds / BrakingSeconds, at most Loc40 / Loc44
	static float accelPerStep(const RA3StepParams &p) { return perStep(p.maxSpeed, p.accelSeconds, p.accelCap, p.stepsPerSecond); }
	static float brakePerStep(const RA3StepParams &p) { return perStep(p.maxSpeed, p.brakeSeconds, p.brakeCap, p.stepsPerSecond); }

	/// 6FAA90 / EP1 0x0070C700: a whole turn over the steps of TurnTimeSeconds (none: a whole turn a step), divided by
	/// COLLISION_GEOMETRY_SIZE_MULT (33) when active
	static float turnPerStep(const RA3StepParams &p)
	{
		const unsigned n = (unsigned)(long long)ceil((double)p.stepsPerSecond * (double)p.turnSeconds);
		float r = RA3MoverMath::kTwoPi;
		if (n)
			r = (float)((double)RA3MoverMath::kTwoPi / (double)n);
		if (p.turnSizeScale != 1.0f)
		{
			const float s = p.turnSizeScale >= 0.000099999997f ? p.turnSizeScale : 0.000099999997f;
			r = r / s;
		}
		return r > p.turnCap ? p.turnCap : r;
	}

	/// 68C720: the rest of the path from a sample, each leg max(|dx|, |dy|) + min / 4 (68C6B0 for the first)
	static float lenWalk(const RA3MoverPath &path, const RA3PathSample &s)
	{
		if (s.node < 0)
			return 0.0f;
		const int n2 = path.node(s.node).next;
		if (n2 < 0 || n2 == s.node)
			return 0.0f;
		float total = quarter(path.node(n2).pos, s.pos);
		for (int a = n2, b = path.node(n2).next; b >= 0; a = b, b = path.node(b).next)
			total = quarter(path.node(b).pos, path.node(a).pos) + total;
		return total;
	}

	/// (79C930 / 555610 / 4D4190) into (-pi, pi], a whole turn at a time
	static float wrapPi(float v)
	{
		while (v > RA3MoverMath::kPi)
			v -= RA3MoverMath::kTwoPi;
		while (v <= -RA3MoverMath::kPi)
			v += RA3MoverMath::kTwoPi;
		return v;
	}

	/// 6FAD50's divisor without ClampOrientationToPathTangent (flt_CB1668 = pi / 4, 0x3F490FDB): read from the original's
	/// .data (IDA round 17 delivery, replay/snapshot/segment_CAB000.bin), E2; the same constant as 76CEB0's gate
	/// (RA3PushGame.cpp). Before: assumed pi / 2
	static constexpr float kSlowDivisor = 0.78539819f;

private:
	/// as good as there: within a tenth both ways
	static bool isHere(float dx, float dy) { return !(fabsf(dx) > 0.1f || fabsf(dy) > 0.1f); }
	static float goalAngle(const RA3StepObject &obj, const RA3MoverVec &goal)
	{
		const float dx = goal.x - obj.pos.x, dy = goal.y - obj.pos.y;
		return isHere(dx, dy) ? obj.angle : (float)DetMath::atan2((double)dy, (double)dx);
	}
	static float perStep(float top, float seconds, float cap, float stepsPerSecond)
	{
		const unsigned n = (unsigned)(long long)ceil((double)stepsPerSecond * (double)seconds);
		const float v = top / (float)n;
		return v > cap ? cap : v;
	}
	static float quarter(const RA3MoverVec &a, const RA3MoverVec &b)	// 68C6B0
	{
		const float dx = fabsf(a.x - b.x), dy = fabsf(a.y - b.y);
		return dx <= dy ? dx * 0.25f + dy : dy * 0.25f + dx;
	}
};
