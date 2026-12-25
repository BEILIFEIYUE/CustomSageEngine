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

// RA3MoverPath.h -- OpenCNC (rules 4, M1): the path Red Alert 3's ground mover follows, kept as the original keeps it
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
// Assumed, not in the export (IDA round 17 to confirm): dword_CB1200 = 2 pi and flt_CB1204 = pi / 2, from their use.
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
	/// Point_classify (85F8C0): the layer at a sample inside a segment (the stand-in: its node's)
	virtual int classifyLayer(const RA3MoverVec &p, int nodeLayer) { return nodeLayer; }
	/// 69D770's tail after a projection with a speed above 0: 698960 (the owner's path request when the path's request
	/// record is unfinished and its rest is within 600) or else 695BE0 (queue the path worker)
	virtual void requestPathWork(RA3MoverPath &path, const RA3MoverVec &p, float speed) {}
	/// OpenCNC (the four-switch package B; r32 B R32-06 2) 777DC0's step on the path this frame, after its projection (69D770):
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
	/// OpenCNC (P-D PF-04) setPolyline, each point with its +28 (the pathfinder's canOptimize; the curve's copies keep it,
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
	bool specialEnd() const { return m_specialEnd; }	///< Path33 (who sets it: not known yet)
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
	struct Arc	// 6A7B70's a5
	{
		bool trial;		///< +0: test only (passability), append nothing
		bool flip;		///< +1: may turn the other way (a turn of 90 degrees or more)
		float radius;	///< +4
		bool noMiddle;	///< +8: no middle point after the arc (6A85C0)
	};
	bool initialArc(std::vector<RA3MoverNode> &old, int a3, const RA3MoverVec &dir, Arc &arc, float maxAngle,
		bool failIfSharp, bool skipLine, const RA3CurveParams &prm, RA3MoverEnv &env);
	void reverseConnect(std::vector<RA3MoverNode> &old, int a3, int a4, const RA3MoverVec &dir, float radius,
		const RA3CurveParams &prm, RA3MoverEnv &env);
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
const float kTwoPi = 6.2831855f;	///< dword_CB1200 (assumed)
const float kHalfPi = 1.5707964f;	///< flt_CB1204 (assumed)

inline RA3MoverVec rotZ(const RA3MoverVec &v, float a)	///< 546040 (Render_Math): z kept
{
	const float c = (float)DetMath::cos((double)a);
	const float s = (float)DetMath::sin((double)a);
	RA3MoverVec r;
	r.z = v.z;
	r.x = v.x * c - v.y * s;
	r.y = v.y * c + v.x * s;
	return r;
}

inline RA3MoverVec normalize(const RA3MoverVec &v)	///< 4D9D00
{
	const float l2 = (v.x * v.x + v.y * v.y) + v.z * v.z;
	const float k = l2 == 0.0f ? 0.0f : (float)(1.0 / sqrt((double)l2));
	RA3MoverVec r;
	r.x = v.x * k;
	r.y = k * v.y;
	r.z = k * v.z;
	return r;
}

/// the original's acos pattern: above 1 -> 0, below -1 -> acos(-1), below 0.99 -> acos, else 0 (double: 68C580 returns it so)
inline double acosCut(float c)
{
	if (c <= 1.0f)
	{
		if (c < -1.0f)
			return DetMath::acos(-1.0);
		if (c < 0.99000001f)
			return DetMath::acos((double)c);
	}
	return 0.0;
}

inline int arcCount(float angle, float radius)	///< 688C00: ceil(radius / 30 * angle * 16 / pi), 1..128
{
	int n = (int)ceil((double)radius * (double)0.033333335f * (double)angle * (double)5.092958f);
	if (n < 1)
		return 1;
	if (n > 128)
		return 128;
	return n;
}

struct MoverLine	///< 5C83C0's 13 floats: p0, p1, p1 - p0, its unit vector (when longer than 0.0001), its length
{
	RA3MoverVec p0, p1, d, u;
	float len;
};

inline MoverLine makeLine(const RA3MoverVec &p0, const RA3MoverVec &p1)
{
	MoverLine L;
	L.p0 = p0;
	L.p1 = p1;
	L.d.x = p1.x - p0.x;
	L.d.z = p1.z - p0.z;
	L.d.y = p1.y - p0.y;
	L.len = (float)sqrt((double)L.d.z * (double)L.d.z + (double)L.d.y * (double)L.d.y + (double)L.d.x * (double)L.d.x);
	L.u = L.d;
	if (L.len > 0.000099999997f)
		L.u = normalize(L.d);
	return L;
}

/// 938D20: the point of L1 nearest the line L2 (false: parallel)
inline bool closestOnLine(const MoverLine &L1, const MoverLine &L2, RA3MoverVec *out)
{
	const RA3MoverVec &a0 = L1.p0, &b0 = L2.p0, &u = L1.u, &v = L2.u;
	const float v9 = v.z * u.y - v.y * u.z;
	const float v46 = u.x * v.y - v.x * u.y;
	const float v14 = b0.x - a0.x;
	const float v15 = b0.y - a0.y;
	const float v16 = v.x * u.z - u.x * v.z;
	const float v17 = b0.z - a0.z;
	const float v42 = v.z * v15 - v.y * v17;
	const float v45 = v.y * v14 - v.x * v15;
	const float v43 = v.x * v17 - v.z * v14;
	const float v20 = (v46 * v46 + v16 * v16) + v9 * v9;
	const float v21 = u.z * v.y - u.y * v.z;
	const float v22 = u.x * v.z - v.x * u.z;
	const float v47 = v.x * u.y - u.x * v.y;
	const float v24 = (v47 * v47 + v22 * v22) + v21 * v21;
	if (v20 == 0.0f || v24 == 0.0f)
		return false;
	const float t = ((v45 * v46 + v43 * v16) + v42 * v9) / v20;
	out->x = a0.x + u.x * t;
	out->y = a0.y + u.y * t;
	out->z = a0.z + u.z * t;
	return true;
}

inline RA3MoverVec scale(const RA3MoverVec &v, float k)
{
	RA3MoverVec r = { v.x * k, v.y * k, v.z * k };
	return r;
}
}	// namespace RA3MoverMath

// ---- 691A70 ----
inline RA3PathSample RA3MoverPath::sampleAhead(float dist, RA3MoverEnv &env)
{
	RA3PathSample out;
	float a3 = dist;
	if (a3 < 0.1f)
		a3 = 0.1f;
	if (m_head < 0)
	{
		m_cache.x = m_cache.y = m_cache.z = 0.0f;
		return out;
	}
	int node = m_cursor >= 0 ? m_cursor : m_head;
	float frac = m_fraction;
	float v9 = 1.0f, v15 = 0.0f;
	for (;;)
	{
		if (m_nodes[node].next < 0)
		{
			out.node = m_tail;
			out.pos = m_nodes[m_tail].pos;
			m_cache = out.pos;
			return out;
		}
		const RA3MoverNode &a = m_nodes[node], &b = m_nodes[a.next];
		const double dx = (double)b.pos.x - (double)a.pos.x;
		const double dy = (double)b.pos.y - (double)a.pos.y;
		const float seg = (float)sqrt(dx * dx + dy * dy);
		v9 = 1.0f;
		v15 = seg;
		const int kind = b.special != RA3_NODE_NORMAL ? env.specialNodeKind(b.special) : 0;
		if (kind == 1 && (1.0f - frac) * seg >= a3)
			v15 = a3 / (1.0f - frac) - 0.1f;	// (then not reached: on to the next node with what is left)
		else if (kind == 3)
		{
			const double r = (double)seg / (fabs((double)b.pos.z - (double)a.pos.z) + 1.0);
			if (r <= 1.0)
			{
				v9 = (float)r;
				if (v9 < 0.5f)
					v9 = v9 * 0.85000002f;
			}
		}
		const float v16 = (1.0f - frac) * v15;
		if (v16 >= v9 * a3)
			break;
		a3 = a3 - v16 / v9;
		node = a.next;
		frac = 0.0f;
	}
	const RA3MoverNode &a = m_nodes[node], &b = m_nodes[a.next];
	const float t = v9 / v15 * a3 + frac;
	out.node = node;
	out.pos.x = a.pos.x + t * (b.pos.x - a.pos.x);
	out.pos.y = a.pos.y + (b.pos.y - a.pos.y) * t;
	out.pos.z = a.pos.z + (b.pos.z - a.pos.z) * t;
	m_cache = out.pos;
	out.layer = env.classifyLayer(out.pos, a.layer);
	return out;
}

// ---- 69D770 ----
inline bool RA3MoverPath::projectAndCommit(const RA3MoverVec &p, float speed, bool followLinks, RA3MoverEnv &env)
{
	if (m_head < 0)
		return false;
	if (m_cursor < 0)
		m_cursor = m_head;
	int a = m_cursor;
	int b = m_nodes[a].next;
	float best = 1.0e10f, bestT = 0.0f;
	int bestNode = -1;
	if (b < 0)
		return false;
	const float px = p.x, py = p.y;
	for (;;)
	{
		const RA3MoverNode &A = m_nodes[a], &E = m_nodes[b];	// (+0 and +8 agree in these paths: followLinks alike)
		const float dx = E.pos.x - A.pos.x;
		const float dy = E.pos.y - A.pos.y;
		const float l2 = dy * dy + dx * dx;
		float t = 0.0f;
		if (l2 != 0.0f)
		{
			t = ((py - A.pos.y) * dy + (px - A.pos.x) * dx) / l2;
			if (t < 0.0f)
				t = 0.0f;
			else if (t > 1.0f)
				t = 1.0f;
		}
		const float ey = (dy * t + A.pos.y) - py;
		const float ex = (dx * t + A.pos.x) - px;
		const float d2 = ey * ey + ex * ex;
		if (best > d2)
		{
			best = d2 + 0.1f;
			bestNode = a;
			bestT = t;
		}
		else if (best < 0.2f)
			break;
		a = b;
		b = m_nodes[a].next;
		if (b < 0)
			break;
	}
	(void)followLinks;
	if (bestNode < 0)
		return false;
	m_fraction = bestT;
	m_cursor = bestNode;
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
		const RA3PathSample s = sampleAhead(*speed, env);
		// 6FD230: the angle from its facing to the point
		const float lx = s.pos.x - objPos.x, ly = s.pos.y - objPos.y;
		float angle = 0.0f;
		if (lx * lx + ly * ly != 0.0f)
		{
			const float len = (float)sqrt((double)(lx * lx + ly * ly));
			const float nx = lx * (float)(1.0 / len), ny = ly * (float)(1.0 / len);
			float c = objDir.x * nx + objDir.y * ny;
			if (c < -1.0f)
				c = -1.0f;
			else if (c > 1.0f)
				c = 1.0f;
			angle = (float)DetMath::acos((double)c);
			if (objDir.x * ny - objDir.y * nx < 0.0f)
				angle = -angle;
		}
		if (fabs((double)angle) > 0.7853981633974483)
		{
			*speed = 0.0f;
			out.stoppedForReorient = true;
		}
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
	if (!env.boundaryHit(to))
		return to;
	const float dx = to.x - from.x, dz = to.z - from.z, dy = to.y - from.y;
	const float l2 = (dz * dz + dx * dx) + dy * dy;
	float k = 0.0f;
	if (l2 != 0.0f)
		k = (float)(1.0 / sqrt((double)((dz * dz + dx * dx) + dy * dy)));
	const float sx = (k * dx) * 5.0f, sy = (k * dy) * 5.0f, sz = (dz * k) * 5.0f;
	float reach = objRadius * objRadius;
	RA3MoverVec p = from;
	if (l2 > reach)
	{
		while (!env.boundaryHit(p))
		{
			p.x = p.x + sx;
			p.y = p.y + sy;
			p.z = p.z + sz;
			const bool done = l2 <= reach + 25.0f;
			reach = reach + 25.0f;
			if (done)
				return to;
		}
		return p;
	}
	return to;
}

// ---- 69DC60: the arc at a corner ----
inline void RA3MoverPath::fillet(const RA3MoverNode &prev, RA3MoverNode &cur, const RA3MoverNode &next, float radius)
{
	using namespace RA3MoverMath;
	const RA3MoverVec A = { prev.pos.x, prev.pos.y, 0.0f }, B = { cur.pos.x, cur.pos.y, 0.0f },
		C = { next.pos.x, next.pos.y, 0.0f };
	const float Bz = cur.pos.z;
	MoverLine L1 = makeLine(A, B), L2 = makeLine(B, C);
	float r = radius;
	const float lim = (L1.len > L2.len ? L2.len : L1.len) * 0.75f;	// three quarters of the shorter leg
	if (r > lim)
		r = lim;
	RA3MoverVec S, E;
	bool right;
	if (L1.u.x * L2.u.y - L2.u.x * L1.u.y >= 0.0f)	// a left turn (or none): the lines reversed
	{
		S = C;
		E = A;
		L1 = makeLine(C, B);
		L2 = makeLine(B, A);
		right = false;
	}
	else
	{
		S = A;
		E = C;
		right = true;
	}
	const RA3MoverVec &u1 = L1.u, &u2 = L2.u;
	const float c = (u2.z * u1.z + u2.x * u1.x) + u1.y * u2.y;
	const float angle = (float)acosCut(c);
	if ((double)angle < 0.7225663304328919)
		r = r * 1.75f;
	if (cur.special != RA3_NODE_NORMAL || angle > 2.8274333f)
	{
		appendCopy(cur);
		return;
	}
	const RA3MoverVec n1 = rotZ(scale(u1, r), -kHalfPi), n2 = rotZ(scale(u2, r), -kHalfPi);
	const RA3MoverVec o1a = { n1.x + S.x, n1.y + S.y, n1.z }, o1b = { n1.x + B.x, n1.y + B.y, n1.z };
	const RA3MoverVec o2a = { n2.x + B.x, n2.y + B.y, n2.z }, o2b = { n2.x + E.x, n2.y + E.y, n2.z };
	const MoverLine Lo1 = makeLine(o1a, o1b), Lo2 = makeLine(o2a, o2b);
	RA3MoverVec a1 = n1, a2 = n2;
	if ((n1.z * n1.z + n1.y * n1.y) + n1.x * n1.x > 0.000099999997f)
		a1 = normalize(n1);
	if ((n2.z * n2.z + n2.y * n2.y) + n2.x * n2.x > 0.000099999997f)
		a2 = normalize(n2);
	const float sweep = (float)acosCut((a2.z * a1.z + a2.y * a1.y) + a2.x * a1.x);
	const int k = arcCount(sweep, r);
	if (k < 2)
	{
		appendCopy(cur);
		return;
	}
	const float step = sweep / (float)k;
	RA3MoverVec O;
	if (!closestOnLine(Lo1, Lo2, &O))
		return;	// (the original appends nothing then)
	float vx, vy, st;
	RA3MoverVec endp;
	if (right)
	{
		appendPoint({ O.x - n1.x, O.y - n1.y, Bz }, cur.layer);
		vx = n1.x * -1.0f;
		vy = n1.y * -1.0f;
		st = -0.0f - step;
		endp = { O.x - n2.x, O.y - n2.y, Bz };
	}
	else
	{
		appendPoint({ O.x - n2.x, O.y - n2.y, Bz }, cur.layer);
		vx = n2.x * -1.0f;
		vy = n2.y * -1.0f;
		st = step;
		endp = { O.x - n1.x, O.y - n1.y, Bz };
	}
	for (int j = 1; j < k; ++j)
	{
		const float cs = (float)DetMath::cos((double)st), sn = (float)DetMath::sin((double)st);
		const float nx = cs * vx - vy * sn;
		const float ny = vy * cs + sn * vx;
		vx = nx;
		vy = ny;
		appendPoint({ O.x + vx, O.y + vy, Bz }, cur.layer);
	}
	appendPoint(endp, cur.layer);
	cur.pos = endp;
}

// ---- 6A7B70: the arc from the start (the trial and the real build) ----
inline bool RA3MoverPath::initialArc(std::vector<RA3MoverNode> &old, int i3, const RA3MoverVec &dir, Arc &arc,
	float maxAngle, bool failIfSharp, bool skipLine, const RA3CurveParams &prm, RA3MoverEnv &env)
{
	using namespace RA3MoverMath;
	RA3MoverNode &a3 = old[i3];
	const int iN = a3.next;
	if (a3.special != RA3_NODE_NORMAL || iN < 0)
	{
		if (!arc.trial)
			appendCopy(a3);
		return true;
	}
	const RA3MoverNode &N = old[iN];
	const RA3MoverVec P0 = a3.pos;
	RA3MoverVec P1 = N.pos;
	float r = arc.radius;
	const float dx = P1.x - P0.x, dy = P1.y - P0.y, dz = P1.z - P0.z;
	const double half = sqrt((double)dx * (double)dx + (double)dz * (double)dz + (double)dy * (double)dy) * 0.5;
	if ((double)r > half)
	{
		if (failIfSharp)
			return false;
		r = (float)half;
	}
	const RA3MoverVec h = normalize(dir);
	RA3MoverVec u = { dx, dy, dz };
	if ((dx * dx + dz * dz) + dy * dy > 0.000099999997f)
		u = normalize(u);
	float side = (u.y * h.x - h.y * u.x) <= 0.0f ? -1.0f : 1.0f;
	const float c = (u.x * h.x + u.z * h.z) + u.y * h.y;
	const float angle = (float)acosCut(c);
	bool left = true;
	if (failIfSharp && angle > maxAngle)
		return false;
	if (angle >= 0.19634955f && angle <= maxAngle)
	{
		float rot = kHalfPi;
		if (arc.flip)
		{
			if ((double)angle >= 1.570796370506287)
				side = -0.0f - side;
			else
			{
				arc.flip = false;
				if (arc.trial)
					return false;
			}
		}
		if (side < 0.0f)
		{
			left = false;
			rot = -kHalfPi;
		}
		const RA3MoverVec nrm = scale(rotZ(h, rot), r);	// from P0 to the circle's centre
		if (!arc.trial)
			appendCopy(a3);
		const float Cx = P0.x + nrm.x, Cy = P0.y + nrm.y;
		const float rneg = -rot;
		RA3MoverVec w = { P1.x - Cx, P1.y - Cy, P1.z };
		w = normalize(rotZ(w, rneg));
		const float Tx = w.x * r + Cx, Ty = w.y * r + Cy;
		const RA3MoverVec mn = scale(nrm, -1.0f);	// from the centre to P0
		RA3MoverVec q99 = { mn.x, mn.y, 0.0f };
		if (q99.x * q99.x + q99.y * q99.y > 0.000099999997f)
			q99 = normalize(q99);
		RA3MoverVec q94 = { w.x * r, w.y * r, 0.0f };
		if (q94.x * q94.x + q94.y * q94.y > 0.000099999997f)
			q94 = normalize(q94);
		float a = (float)acosCut((q99.z * q94.z + q99.y * q94.y) + q99.x * q94.x);
		const float s2 = (q99.y * q94.x - q94.y * q99.x) <= 0.0f ? -1.0f : 1.0f;
		if (s2 == side)
			a = kTwoPi - a;
		RA3MoverVec g = { P1.x - Tx, P1.y - Ty, 0.0f };
		if (g.x * g.x + g.y * g.y != 0.0f)
			g = normalize(g);
		g = rotZ(g, rneg);
		const double totalD = acosCut((g.z * q94.z + g.y * q94.y) + g.x * q94.x) + (double)a;
		float total = (float)totalD;
		if (totalD > (double)(kTwoPi - kHalfPi))
		{
			total = total - kTwoPi;
			if (total < 0.0f)
				total = 0.0f;
		}
		const int n = arcCount(total, r);
		if (n >= 2)
		{
			const float step = (left ? total : -0.0f - total) / (float)n;
			const float z0 = P0.z;
			for (int i = 1; i <= n; ++i)
			{
				const RA3MoverVec v = rotZ(mn, (float)i * step);
				const RA3MoverVec p = { v.x + Cx, v.y + Cy, z0 };
				if (!arc.trial)
				{
					appendPoint(p, a3.layer);
					a3.pos = p;
				}
				else
				{
					if (!env.isPassable(p, a3.layer, prm.surfaceMask))
						return false;
					if (i == n && !skipLine && !env.isLineClear(p, P1, a3.layer, prm.surfaceMask, prm.lineFlag))
						return false;
				}
			}
			if (!arc.trial && !arc.noMiddle)
			{
				RA3MoverNode tmp;	// the arc's end (the original's temporary node: layer 1)
				tmp.pos = a3.pos;
				tmp.layer = 1;
				const RA3MoverVec mid = { (P1.x + a3.pos.x) * 0.5f, (a3.pos.y + P1.y) * 0.5f, (a3.pos.z + P1.z) * 0.5f };
				a3.pos = mid;
				const float r2 = prm.hasLocomotor ? prm.fastTurnRadius : r;
				fillet(tmp, a3, N, r2);
			}
		}
		return true;
	}
	if (arc.trial)
		return true;
	appendCopy(a3);
	return true;
}

// ---- 6A85C0: backing up to a node behind it, then on ----
inline void RA3MoverPath::reverseConnect(std::vector<RA3MoverNode> &old, int i3, int i4, const RA3MoverVec &dir,
	float radius, const RA3CurveParams &prm, RA3MoverEnv &env)
{
	RA3MoverNode &a3 = old[i3];
	RA3MoverNode &a4 = old[i4];
	const float hx = dir.x * -1.0f, hy = dir.y * -1.0f, hz = dir.z * -1.0f;
	const float v7 = a4.pos.x - a3.pos.x, v9 = a4.pos.z - a3.pos.z, v10 = a4.pos.y - a3.pos.y;
	const float l2 = (v9 * v9 + v10 * v10) + v7 * v7;
	const float k = l2 == 0.0f ? 0.0f : (float)(1.0 / sqrt((double)l2));
	const bool side = (v10 * k) * hx - hy * (k * v7) > 0.0f;
	const float half = radius * 0.5f;
	const float v13 = k * v7 + hx;
	const float v49 = (v10 * k + hy) * half;
	const float v14 = (v9 * k + hz) * half;
	const float v15 = (-0.0f - v10 * k) - hy;
	const float l2b = v13 * v13 + v15 * v15;
	const float k2 = l2b == 0.0f ? 0.0f : (float)(1.0 / sqrt((double)l2b));
	float v19 = k2 * v15, v20 = v13 * k2, v18 = k2 * 0.0f;
	if (side)
	{
		v19 = v19 * -1.0f;
		v20 = v20 * -1.0f;
		v18 = v18 * -1.0f;
	}
	const float twice = radius * 2.0f;
	const float v21 = v18 * twice, v22 = v19 * twice, v24 = v20 * twice;
	const RA3MoverVec save = a4.pos;
	a4.pos.x = (a3.pos.x + v22) + v13 * half;
	a4.pos.y = (a3.pos.y + v24) + v49;
	a4.pos.z = (a3.pos.z + v21) + v14;
	Arc arc = { false, false, radius, true };
	const RA3MoverVec back = { hx, hy, hz };
	initialArc(old, i3, back, arc, 3.1415927f, false, prm.skipFinalLineCheck, prm, env);
	a4.pos = save;
	const RA3MoverVec on = { v22 * -1.0f, v24 * -1.0f, v21 * -1.0f };
	initialArc(old, i3, on, arc, 3.1415927f, false, prm.skipFinalLineCheck, prm, env);
}

// ---- 6AD3A0 ----
inline void RA3MoverPath::buildCurve(const RA3CurveParams &prm, RA3MoverEnv &env)
{
	using namespace RA3MoverMath;
	if (m_head < 0)
		return;
	int first = m_head;
	if (m_cursor >= 0)
	{
		const int nx = m_nodes[m_cursor].next;
		if (nx < 0)
			return;
		first = m_nodes[nx].next;	// the original: +0 of the cursor's next (IDA round 17 to confirm +0 is forward)
	}
	if (first < 0)
		return;
	RA3MoverVec heading = prm.heading;
	if (prm.reversing)
		heading = scale(heading, -1.0f);
	// the path before, as the original reference (+64 / +68: 698B70)
	m_original.clear();
	m_originalCursor = -1;
	for (int i = m_head; i >= 0; i = m_nodes[i].next)
	{
		if (i == m_cursor)
			m_originalCursor = (int)m_original.size();
		m_original.push_back(m_nodes[i]);
	}
	const int oldHead = m_head, oldCursor = m_cursor;
	std::vector<RA3MoverNode> old;
	old.swap(m_nodes);
	m_linked = true;
	m_head = m_tail = -1;
	RA3MoverVec dir = heading;
	float radius = 0.0f, backRadius = 10.0f, fastRadius = 10.0f;
	bool back = false, farBack = false, reorient = false;
	if (prm.hasLocomotor)
	{
		const float base = prm.fast ? prm.fastTurnRadius : prm.slowTurnRadius;
		const double s = env.randomTurnRadiusScale(prm.minRandomTurnRadiusScale, prm.maxRandomTurnRadiusScale);
		radius = (float)(s * (double)base);
		if (prm.canMoveBackward)
		{
			const int nx = old[first].next;	// 68C5F0: the first leg, its XY length (0.01 at least)
			if (nx >= 0)
			{
				const float lx = old[nx].pos.x - old[first].pos.x;
				const float ly = old[nx].pos.y - old[first].pos.y;
				float len = (float)sqrt((double)ly * (double)ly + (double)lx * (double)lx);
				if (len < 0.0099999998f)
					len = 0.0099999998f;
				// 6FAE20: FOUR_WHEELS backing up, the leg's end behind it
				if (prm.appearance == 1 &&
					(old[nx].pos.x - prm.objectPos.x) * prm.objectDir.x + prm.objectDir.y * (old[nx].pos.y - prm.objectPos.y) < 0.0f)
				{
					dir = scale(dir, -1.0f);
					back = true;
					backRadius = prm.slowTurnRadius <= prm.fastTurnRadius ? prm.fastTurnRadius : prm.slowTurnRadius;
					if ((double)len > (double)backRadius * 3.0)
						farBack = true;
				}
			}
		}
		fastRadius = prm.fastTurnRadius;
		reorient = prm.reorientIfTurnTooSharp;
	}
	const int second = old[first].next;
	if (back && farBack)
		reverseConnect(old, first, second, heading, backRadius, prm, env);
	else if (radius <= 0.0f)
	{
		appendCopy(old[first]);
		if (reorient)
			m_reorient = true;
	}
	else
	{
		float maxAngle = prm.maxTurnWithoutReform;
		if (prm.fast && prm.turnThresholdHS <= maxAngle)
			maxAngle = prm.turnThresholdHS;
		Arc arc = { true, false, radius, false };
		const bool ok = initialArc(old, first, dir, arc, maxAngle, reorient, prm.skipFinalLineCheck, prm, env);
		if (ok || !reorient)
		{
			if (prm.behaviorZ != 9 && !ok)
			{
				arc.flip = true;
				if (!initialArc(old, first, dir, arc, maxAngle, reorient, prm.skipFinalLineCheck, prm, env))
				{
					arc.flip = false;
					arc.radius = 10.0f;
				}
			}
			arc.trial = false;
			initialArc(old, first, dir, arc, maxAngle, reorient, prm.skipFinalLineCheck, prm, env);
		}
		else
		{
			m_reorient = true;
			appendCopy(old[first]);
		}
	}
	// the corners after it
	int prev = first;
	for (int cur = second; cur >= 0;)
	{
		const int nn = old[cur].next;
		if (nn >= 0 && old[cur].special == RA3_NODE_NORMAL && old[nn].special == RA3_NODE_NORMAL)
			fillet(old[prev], old[cur], old[nn], fastRadius);
		else
			appendCopy(old[cur]);
		prev = cur;
		if (nn < 0)
			break;
		cur = nn;
	}
	if (first != oldHead)	// (only with a cursor) its segment kept in front, the cursor on its copy
	{
		const RA3MoverNode &cn = old[old[oldCursor].next];
		prependPoint(cn.pos, cn.layer, cn.special);
		const RA3MoverNode &cc = old[oldCursor];
		prependPoint(cc.pos, cc.layer, cc.special);
		m_cursor = m_head;
	}
	else
		m_cursor = -1;	// (the original leaves +36 on the freed node; a fresh path has none)
}

// ================================================================================================================
// the step (rules 4, M2): 7D7BA0 for the ground appearances and what it calls -- 79C930 (four wheels, ship; treads by
// 7ADEF0), 79CD10 (two legs), 79CFA0 (hover), each with 777DC0 (the speed, the braking, the path's samples) and 78D6C0
// (the facing along the path), 79C870 / 78D1D0 (a turn toward a point), 7159F0 (the path's tangent), 6FAD50 (slowing for
// a turn) -- and 68C720 (the rest of the path, as the brake chain measures it). Engine-free like the rest: the engine's
// mover (RA3Mover) fills RA3StepParams and RA3StepObject each step and applies what RA3MoverLoco holds after it.
// Not here yet: CanMoveBackward's own backing up (79C930 v18: its distances need Locomotor+12/+16, not known), the path
// layer checks of 7D7BA0, the pitch (Loc64 0x1000), the disturbances (7559A0: M3), 7D7BA0's timed speed cap (+100/+104).

enum
{
	RA3_APP_TWO_LEGS = 0, RA3_APP_FOUR_WHEELS = 1, RA3_APP_HOVER = 2, RA3_APP_HOVER_TANK = 3, RA3_APP_WINGS = 4,
	RA3_APP_HORDE = 5, RA3_APP_HUGE_TWO_LEGS = 6, RA3_APP_TREADS = 7, RA3_APP_SHIP = 8, RA3_APP_OTHER = 9
};

enum
{
	RA3_LOCO_BRAKING = 0x1,			///< Loc64 bit 1: it brakes for the end
	RA3_LOCO_NO_END_BRAKING = 0x10,	///< no braking for the end (who sets it: not known)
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
	bool shownTurns = false;		///< a path's short first leg counts for them (+161; GGC_RA3_TURN_SHOWN_OLD not 1)
	bool shortLegs = false;			///< ask whether the leg it is on is short (+161)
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
	bool hasSpeed = false;			///< speed is set (GGC_RA3_POSE_NEXT_OLD=1: not)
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
		if (p.shortLegs && onShortLeg(path))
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
		loco.moved = false;
		loco.shortLeg = p.shownTurns && firstLegUnder10(path);
		float a5 = desired;
		if (a5 > p.maxSpeed)
			a5 = p.maxSpeed;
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
			legs(path, loco, p, obj, goal, remaining, a5, env);
			break;
		case RA3_APP_HOVER:
		case RA3_APP_HOVER_TANK:
			hover(path, loco, p, obj, goal, remaining, a5, env);
			break;
		case RA3_APP_OTHER:	// (7D7BA0's default is the winged ones' 7C1C30)
		case RA3_APP_WINGS:	// (rules 4, S-E3 = r26 D W-2: the native aircraft on the mover, RA3Mover::wingsOn)
			wings(path, loco, p, obj, goal, remaining, a5, env);
			break;
		default:	// FOUR_WHEELS, SHIP; TREADS (7ADEF0)
			wheels(path, loco, p, obj, goal, remaining, a5, env);
			break;
		}
		loco.shortLeg = false;	// (its end; a blocked step leaves it as it is)
	}

	/// 79C930
	static void wheels(RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj,
		const RA3MoverVec &goal, float a4, float a5, RA3MoverEnv &env)
	{
		const float v28 = p.maxSpeed;
		if (a5 > v28)
			a5 = v28;
		float v37 = goalAngle(obj, goal);
		const float v30 = wrapPi(v37 - obj.angle);
		float v31 = v30;
		if (loco.reverse)	// (79C930 v18: CanMoveBackward's own backing up not yet)
			loco.flags |= RA3_LOCO_BACKWARDS;
		else
			loco.flags &= ~(unsigned)RA3_LOCO_BACKWARDS;
		if (loco.flags & RA3_LOCO_BACKWARDS)
			v37 = wrapPi(v37 - 3.1415927f);
		const float v33 = loco.speed;
		const RA3MoverVec ahead = { (float)DetMath::cos((double)v37) * 1000.0f + obj.pos.x,
			(float)DetMath::sin((double)v37) * 1000.0f + obj.pos.y, obj.pos.z };
		preTurn(loco, p, obj, ahead);
		if (v33 <= 0.0f || !p.clamp)
		{
			if (accelPerStep(p) < v33)
			{
				if (!(v33 <= v28 * 0.25f))
					v31 = 0.0f;
			}
			else if (!p.ignoreLowSpeedAngleMultiplier)
				v31 = v30 * 2.0f;
		}
		else
			v31 = 0.0f;
		if (v28 > 0.0f)
		{
			move(path, loco, p, obj, goal, a4, slowForTurn(loco, p, obj, v31, a5), env);
			faceTangent(path, loco, p, obj, env);
		}
	}

	/// 79CD10 (its +374 check, a goal above it, not known)
	static void legs(RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj,
		const RA3MoverVec &goal, float a4, float a5, RA3MoverEnv &env)
	{
		const float v29 = p.maxSpeed;
		if (a5 > v29)
			a5 = v29;
		const float v25 = loco.speed;
		const float v28 = wrapPi(goalAngle(obj, goal) - obj.angle);
		float v24 = v28;
		if (obj.noDisturbances)
			preTurn(loco, p, obj, goal);
		if (p.circlingRadius > 0.0f)
		{
			if (accelPerStep(p) >= v25)
				v24 = v28 * 2.0f;
			else if (v25 > v29 * 0.5f)
				v24 = 0.0f;
		}
		const float div = p.clamp ? 0.2617994f : kSlowDivisor;
		const double q = fabs((double)v24) / (double)div;
		const float v22 = q <= 0.89999998 ? (float)q : 0.89999998f;
		const float v23 = a5;
		if (p.appearance == RA3_APP_HUGE_TWO_LEGS)
			a5 = (1.0f - v22) * a5;
		if (v23 <= 0.0f)
			loco.speed = 0.0f;
		else
		{
			move(path, loco, p, obj, goal, a4, a5, env);
			faceTangent(path, loco, p, obj, env);
		}
	}

	/// (S-E3) 7C1C30 (r26 D 26.4.6 (3), E1; 7D7BA0 -> 7D02A0 for Appearance WINGS): 79C870 (the matrix turned toward the
	/// goal, unless it moves clamped to its path's tangent), 777DC0 (placed on its path, the speed's step further), 78D6C0
	/// (the facing along the path); no 6FAD50 (no slowing for a turn) and no going backwards
	/// The turn is put on the object at once (7E35D0, E1), so what follows starts from it: one that sets out from standing turns twice in that step
	static void wings(RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &was,
		const RA3MoverVec &goal, float a4, float a5, RA3MoverEnv &env)
	{
		RA3StepObject obj = was;
		loco.flags &= ~(unsigned)RA3_LOCO_BACKWARDS;
		if (a5 > p.maxSpeed)
			a5 = p.maxSpeed;
		preTurn(loco, p, obj, goal);
		if (p.turnShownFirst && (loco.m00 != obj.dir.x || loco.m10 != obj.dir.y))
		{
			obj.dir.x = loco.m00;
			obj.dir.y = loco.m10;
			obj.angle = (float)DetMath::atan2((double)loco.m10, (double)loco.m00);
		}
		move(path, loco, p, obj, goal, a4, a5, env);
		faceTangent(path, loco, p, obj, env);
	}

	/// 79CFA0 (its 744000 at the end not here)
	static void hover(RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj,
		const RA3MoverVec &goal, float a4, float a5, RA3MoverEnv &env)
	{
		float v27 = goalAngle(obj, goal);
		const float v12 = wrapPi(v27 - obj.angle);
		float v23 = v12;
		if (loco.speed > 0.0f && p.clamp)
			v23 = 0.0f;
		else if (accelPerStep(p) < loco.speed)
		{
			if (!(loco.speed <= p.maxSpeed * 0.25f))
				v23 = 0.0f;
		}
		else
			v23 = v12 * 2.0f;
		if (loco.reverse)
			loco.flags |= RA3_LOCO_BACKWARDS;
		else
			loco.flags &= ~(unsigned)RA3_LOCO_BACKWARDS;
		if (loco.flags & RA3_LOCO_BACKWARDS)
			v27 = wrapPi(v27 - 3.1415927f);
		if (goal.x != obj.pos.x || goal.y != obj.pos.y)
		{
			const RA3MoverVec ahead = { (float)DetMath::cos((double)v27) * 1000.0f + obj.pos.x,
				(float)DetMath::sin((double)v27) * 1000.0f + obj.pos.y, obj.pos.z };
			preTurn(loco, p, obj, ahead);
		}
		move(path, loco, p, obj, goal, a4, slowForTurn(loco, p, obj, v23, a5), env);
		faceTangent(path, loco, p, obj, env);
	}

	/// 777DC0 with a path: the speed (accelerating, braking for the end), Path32's stop, the point a step ahead (the pose,
	/// committed by projection) and the next (the candidate), the model conditions
	static void move(RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj,
		const RA3MoverVec &goal, float a4, float a5, RA3MoverEnv &env)
	{
		// 6FD340 at its start (the hover's model conditions). GGC_RA3_POSE_NEXT_OLD=1: the last step's candidate less its position
		float hintX = 0.0f, hintY = 0.0f, hintZ = 0.0f;
		if (obj.hasSpeed)
		{
			hintX = obj.speed.x;
			hintY = obj.speed.y;
			hintZ = obj.speed.z;
		}
		else if (loco.hasCandidate)
		{
			hintX = loco.candidate.x - obj.pos.x;
			hintY = loco.candidate.y - obj.pos.y;
			hintZ = loco.candidate.z - obj.pos.z;
		}
		const float v58 = p.maxSpeed;
		if (a5 > v58)
			a5 = v58;
		float v79 = a5;
		const float v59 = loco.speed;
		const float v57 = brakePerStep(p);
		const float m = p.minSpeed;
		const float dv = v59 - m;
		const float D = dv > 0.0f ? ((dv / v57 + 1.0f) * (dv * 0.5f + m)) * 1.05f : 0.0f;
		if (a4 > D * 3.0f)
			loco.flags &= ~(unsigned)RA3_LOCO_BRAKING;
		float v12 = loco.speed - v57;
		if (v12 < a5)
			v12 = a5;
		else
		{
			v79 = v12;
			if (v12 < 0.000099999997f)
			{
				v12 = 0.0f;
				v79 = 0.0f;
			}
		}
		bool brake = !(D <= a4) && !(loco.flags & RA3_LOCO_NO_END_BRAKING);
		if (path.specialEnd() && path.head() >= 0)
		{
			const RA3PathSample s = path.sampleAhead(0.0f, env);
			if (s.node == path.head())
				brake = true;
		}
		if (brake)
		{
			loco.flags |= RA3_LOCO_BRAKING;
			const float v17 = loco.speed - brakePerStep(p);
			v79 = v57 <= v17 ? v17 : v57;
			v12 = v79;
		}
		if (v12 > loco.speed && !(loco.flags & RA3_LOCO_BRAKING))
		{
			v12 = v79;
			loco.speed = accelPerStep(p) + loco.speed;
		}
		if (loco.speed > v12)
		{
			loco.speed = loco.speed - v57;
			if (v12 > loco.speed)
				loco.speed = v12;
		}
		// the path
		if (path.head() >= 0)
		{
			const RA3MoverPath::Step st = path.step(&loco.speed, obj.pos, obj.dir, env);
			loco.pos.x = st.pose.pos.x;
			loco.pos.y = st.pose.pos.y;
			loco.candidate.x = st.candidate.pos.x;
			loco.candidate.y = st.candidate.pos.y;
			loco.candidate.z = obj.pos.z;
			loco.hasCandidate = true;
			loco.moved = true;
		}
		else if (p.toPoint)
		{
			// (777DC0 without a path) straight at the goal: the speed, 20 a second at least, the way left at most
			const float gx = goal.x - obj.pos.x, gy = goal.y - obj.pos.y;
			const float way = (float)sqrt((double)(gx * gx + gy * gy));
			float len = 20.0f / p.stepsPerSecond;
			if (len < loco.speed)
				len = loco.speed;
			if (len > way)
				len = way;
			if (way > 0.001f)
			{
				loco.pos.x = obj.pos.x + gx / way * len;
				loco.pos.y = obj.pos.y + gy / way * len;
			}
			loco.candidate = obj.pos;
			loco.hasCandidate = true;
			loco.moved = true;
		}
		loco.pos.z = obj.pos.z;
		// 7559A0 (M3): the disturbances, added to the pose and to the point a step on (or where it stands when there is
		// none), each through 715630 from where it was; a vector with every part within 2^-23 is none (both calls skipped)
		if (obj.disturbances != nullptr)
		{
			const RA3PushVec d = obj.disturbances->consume();
			loco.disturbance = d;
			const float e = 1.1920929e-07f;
			if (!(d.x <= e && d.x >= -e && d.y <= e && d.y >= -e && d.z <= e && d.z >= -e))
			{
				const RA3MoverVec s1 = loco.pos;
				const RA3MoverVec to1 = { d.x + s1.x, d.y + s1.y, d.z + s1.z };
				const RA3MoverVec p1 = RA3MoverPath::boundaryCorrect(s1, to1, obj.radius, env);
				loco.pos.x = p1.x;
				loco.pos.y = p1.y;
				const RA3MoverVec s2 = loco.hasCandidate ? loco.candidate : obj.pos;
				const RA3MoverVec to2 = { d.x + s2.x, d.y + s2.y, d.z + s2.z };
				const RA3MoverVec p2 = RA3MoverPath::boundaryCorrect(s2, to2, obj.radius, env);
				loco.candidate.x = p2.x;
				loco.candidate.y = p2.y;
				loco.candidate.z = obj.pos.z;
				loco.hasCandidate = true;
			}
		}
		// the model conditions (WALKING, ACCELERATE, DECELERATE)
		const float v84 = p.accDecTrigger * v58;
		bool v53 = false;
		if (p.appearance == RA3_APP_HOVER)
		{
			const float v54 = hintX * hintX + hintY * hintY;
			v53 = v54 == 0.0f || (v54 <= 4.0f && hintZ * hintZ > 0.1f);
		}
		const float v80 = loco.speed - v59;
		if (v80 > accelPerStep(p) * 0.40000001f && v84 > v59)
		{
			loco.decelerate = false;
			if (p.walkDistance <= a4 && !v53)
			{
				loco.walking = false;
				loco.accelerate = true;
				return;
			}
			loco.accelerate = false;
			loco.walking = true;
			return;
		}
		if ((loco.flags & RA3_LOCO_BRAKING) && v84 > loco.speed)
		{
			loco.accelerate = false;
			if (!loco.slowMove || v53)
			{
				loco.decelerate = false;
				loco.walking = true;
				return;
			}
			loco.walking = false;
			loco.decelerate = true;
			return;
		}
		loco.accelerate = false;
		loco.decelerate = false;
		if (v59 > v84)
		{
			if (a4 > p.walkDistance && loco.walking)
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
		const RA3PathSample s = path.sampleAhead(0.0f, env);
		loco.turnDir = 0;
		float tangentAngle = 0.0f;
		if (path.specialEnd() || !tangent(path, loco, obj, s.node, loco.pos, &tangentAngle, p.segmentTangent))
		{
			showTurn(loco, p);
			return;
		}
		const float v11 = turnPerStep(p);
		float v22 = obj.angle;
		if (loco.reverse)
			v22 = wrapPi(obj.angle - 3.1415927f);
		const float v14 = wrapPi(v22 - tangentAngle);	// 555610
		float v10;
		if (fabs((double)v14) <= (double)v11)
			v10 = tangentAngle;
		else if (v14 <= 0.0f)
			v10 = v22 + v11;
		else
			v10 = v22 - v11;
		float c = (float)DetMath::cos((double)v10), s2 = (float)DetMath::sin((double)v10);
		if (loco.reverse)
		{
			c = c * -1.0f;
			s2 = s2 * -1.0f;
		}
		loco.m00 = c;
		loco.m10 = s2;
		showTurn(loco, p);
	}

	/// 6DFF40, 68C5F0: from the path's first node to its second
	static bool firstLegUnder10(const RA3MoverPath &path)
	{
		const int first = path.head();
		const int second = first >= 0 ? path.node(first).next : -1;
		if (second < 0)
			return false;
		const float dx = path.node(second).pos.x - path.node(first).pos.x, dy = path.node(second).pos.y - path.node(first).pos.y;
		return (float)sqrt((double)(dx * dx + dy * dy)) < 10.0f;
	}

	/// 7788C0: the TURN_* conditions after a turn. On a path with a short first leg (+161) those there stay till others take their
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

	/// 78D1D0: the matrix turned toward target (from the pivot) by at most maxTurn
	static void turnToward(RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj, const RA3MoverVec &target,
		float maxTurn, float *relOut)
	{
		const float v35 = obj.angle;
		const float v33 = loco.shortLeg ? p.turnThreshold * 0.0625f : p.turnThreshold;	// (only turnDir is by it)
		loco.turnDir = 0;
		const float v34 = p.pivot;
		const float v11 = loco.reverse ? -1.0f : 1.0f;
		const float v14 = target.x - ((obj.dir.x * v11) * v34 + obj.pos.x);
		const float v15 = target.y - ((obj.dir.y * v11) * v34 + obj.pos.y);
		if (!(v14 > 0.1f || v14 < -0.1f || v15 > 0.1f || v15 < -0.1f))
			return;
		float rel = wrapPi((float)(DetMath::atan2((double)v15, (double)v14) - (double)v35));
		if (relOut)
			*relOut = rel;
		float limit;
		bool within;
		if (rel <= 0.0f)
		{
			if (-0.0f - v33 > rel)
				loco.turnDir = v11 <= 0.0f ? 1 : -1;
			limit = -0.0f - maxTurn;
			within = limit <= rel;
		}
		else
		{
			if (rel > v33)
				loco.turnDir = v11 > 0.0f ? 1 : -1;
			limit = maxTurn;
			within = rel <= maxTurn;
		}
		if (!within)
			rel = limit;
		if (p.halfTurn)
			rel = rel * 0.5f;
		const float c = (float)DetMath::cos((double)rel), s = (float)DetMath::sin((double)rel);
		const float m00 = loco.m00, m10 = loco.m10;
		loco.m00 = c * m00 - s * m10;
		loco.m10 = c * m10 + s * m00;
		showTurn(loco, p);
	}

	/// 7159F0: the path's direction at the pose, blended from the segment before it over its first 10 (or its length);
	/// at the first node from the facing it had there. segmentOnly: the round-15 harness's substitute (the segment's own)
	static bool tangent(const RA3MoverPath &path, RA3MoverLoco &loco, const RA3StepObject &obj, int node,
		const RA3MoverVec &pos, float *angleOut, bool segmentOnly)
	{
		if (node < 0)
			return false;
		const RA3MoverNode &a = path.node(node);
		if (segmentOnly)
		{
			double dx, dy;
			if (a.next >= 0)
			{
				dx = (double)path.node(a.next).pos.x - a.pos.x;
				dy = (double)path.node(a.next).pos.y - a.pos.y;
			}
			else if (a.prev >= 0)
			{
				dx = (double)a.pos.x - path.node(a.prev).pos.x;
				dy = (double)a.pos.y - path.node(a.prev).pos.y;
			}
			else
				return false;
			*angleOut = (float)DetMath::atan2(dy, dx);
			return true;
		}
		if (a.next < 0)
			return false;
		const RA3MoverNode &b = path.node(a.next);
		RA3MoverVec d = { b.pos.x - a.pos.x, b.pos.y - a.pos.y, 0.0f };
		const float len2 = d.y * d.y + d.x * d.x;
		if (len2 < 0.000099999997f)
			return false;
		d = RA3MoverMath::normalize(d);
		const float dist = (float)sqrt(((double)pos.x - a.pos.x) * ((double)pos.x - a.pos.x) +
			((double)pos.y - a.pos.y) * ((double)pos.y - a.pos.y));
		const float seg = (float)sqrt((double)len2);
		const float span = seg >= 10.0f ? 10.0f : seg;
		const bool rev = loco.reverse;
		if (a.prev >= 0)
		{
			loco.flags &= ~(unsigned)RA3_LOCO_START_ANGLE;
			loco.startAngle = 0.0f;
			const RA3MoverNode &pv = path.node(a.prev);
			RA3MoverVec q = { a.pos.x - pv.pos.x, a.pos.y - pv.pos.y, 0.0f };
			if (q.y * q.y + q.x * q.x < 0.000099999997f)
				return false;
			q = RA3MoverMath::normalize(q);
			if (fabs((double)(q.x * d.x + q.y * d.y + q.z * d.z)) == 1.0 || dist > 10.0f)
			{
				*angleOut = (float)DetMath::atan2((double)d.y, (double)d.x);
				return true;
			}
			float t = dist / span;
			if (t >= 1.0f)
				t = 1.0f;
			RA3MoverVec bl = { (d.x - q.x) * t + q.x, (d.y - q.y) * t + q.y, (d.z - q.z) + q.z };
			bl = RA3MoverMath::normalize(bl);
			*angleOut = (float)DetMath::atan2((double)bl.y, (double)bl.x);
			const float cross = d.y * q.x - q.y * d.x;
			loco.turnDir = cross >= 0.0f ? (rev ? -1 : 1) : (rev ? 1 : -1);
			return true;
		}
		if (!(loco.flags & RA3_LOCO_START_ANGLE))
		{
			loco.startAngle = rev ? wrapPi(obj.angle - 3.1415927f) : obj.angle;
			loco.flags |= RA3_LOCO_START_ANGLE;
		}
		const float v32 = loco.startAngle;
		const float a5 = (float)DetMath::atan2((double)d.y, (double)d.x);
		float v33 = a5;
		if (v32 > a5)
			v33 = RA3MoverMath::kTwoPi + a5;
		float v34 = dist / span;
		if (v34 >= 0.0f)
		{
			if (v34 > 1.0f)
				v34 = 1.0f;
		}
		else
			v34 = 0.0f;
		if (v33 - v32 >= 3.1415927f)
			*angleOut = (v32 - (v33 - RA3MoverMath::kTwoPi)) * (1.0f - v34) + (v33 - RA3MoverMath::kTwoPi);
		else
			*angleOut = (v33 - v32) * v34 + v32;
		return true;
	}

	/// 6FAD50: the speed it may go at, turning by a3 (clamped: down from 15 degrees off, 1 at least)
	static float slowForTurn(const RA3MoverLoco &loco, const RA3StepParams &p, const RA3StepObject &obj, float a3, float a4)
	{
		const float div = p.clamp ? 0.2617994f : kSlowDivisor;
		const double q = fabs((double)a3) / (double)div;
		const float v8 = q <= 1.0 ? (float)q : 1.0f;
		float v10;
		if (p.backingUpStopWhenTurning && (loco.flags & RA3_LOCO_BACKWARDS))
			v10 = obj.turning ? 0.0f : a4;
		else if (loco.flags & RA3_LOCO_BACKWARDS)
			v10 = a4;
		else
			v10 = (1.0f - v8) * a4;
		if (p.clamp && v10 < 1.0f)
			return 1.0f;
		return v10;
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

	/// the angle loops of 79C930 / 555610 / 4D4190: into (-pi, pi]
	static float wrapPi(float v)
	{
		if (v > 3.1415927f)
		{
			do
				v = v - RA3MoverMath::kTwoPi;
			while (v > 3.1415927f);
		}
		while (v <= -3.1415927f)
			v = RA3MoverMath::kTwoPi + v;
		return v;
	}

	/// 6FAD50's divisor without ClampOrientationToPathTangent (flt_CB1668 = pi / 4, 0x3F490FDB): read from the original's
	/// .data (IDA round 17 delivery, replay/snapshot/segment_CAB000.bin), E2; the same constant as 76CEB0's gate
	/// (RA3PushGame.cpp). Before: assumed pi / 2
	static constexpr float kSlowDivisor = 0.78539819f;

private:
	static float goalAngle(const RA3StepObject &obj, const RA3MoverVec &goal)
	{
		const float dx = goal.x - obj.pos.x, dy = goal.y - obj.pos.y;
		if (dx > 0.1f || dx < -0.1f || dy > 0.1f || dy < -0.1f)
			return (float)DetMath::atan2((double)dy, (double)dx);
		return obj.angle;
	}
	static float perStep(float top, float seconds, float cap, float stepsPerSecond)
	{
		const unsigned n = (unsigned)(long long)ceil((double)stepsPerSecond * (double)seconds);
		const float v = top / (float)n;
		return v > cap ? cap : v;
	}
	static float quarter(const RA3MoverVec &a, const RA3MoverVec &b)	// 68C6B0
	{
		const double ay = fabs((double)a.y - (double)b.y), ax = fabs((double)a.x - (double)b.x);
		const float fy = (float)ay, fx = (float)ax;
		if (ax <= ay)
			return fx * 0.25f + fy;
		return fy * 0.25f + fx;
	}
};
