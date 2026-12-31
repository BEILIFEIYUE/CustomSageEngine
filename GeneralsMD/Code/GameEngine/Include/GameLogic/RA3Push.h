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

// RA3Push.h -- CustomSageEngine (rules 4, M3): Red Alert 3's pushing, the algorithm only (like RA3MoverPath.h). IDA round 17
// (17.1.1, our checks 1 and 2 of its results): the disturbance queue every AI has at AI+340, the one channel by which a
// collision moves another unit. A moving non-infantry unit that bumps into a moving infantryman writes into the
// infantryman's queue (786210 -> the infantryman's AI 76D230, the bumper as the source); the infantryman's own step reads
// it (777DC0 -> 7559A0) and adds it to where it goes (RA3MoverStep::move). No mass, no speed, no random numbers.
//
// Engine-free and header-only: the unit test (ra3push_test, the round's samples S1, S2, S3a, S3b: their queue columns are
// the original 76D230 / 7559A0 run on given inputs) builds it alone; the engine's side is GameLogic/RA3PushGame.h.
//
// Float (32 bits) in the original's order of operations (its SSE); where it used the x87 (the length over the radii in
// 76D230, the reciprocal square root in 4D9D00 / 7E30A0) double stands in, each stored back to float as the original
// stores it. Against the samples: bit for bit (the prototype and the test).

#pragma once

#include <math.h>
#include <vector>

struct RA3PushVec
{
	float x, y, z;
};

/// a queue entry, the original's 16 bytes: +0 X, +4 Y (floats), +8 the source's ObjectID (not a Z), +12 its life (a byte)
struct RA3DisturbanceEntry
{
	float x = 0.0f;
	float y = 0.0f;
	unsigned int sourceID = 0;
	unsigned char life = 0;
};

/// AI+340 (a vector of entries; 7EC920 makes it empty)
class RA3DisturbanceQueue
{
public:
	/// CAF9D0's low byte: an entry's life when written (consumes, not frames: it does not age while its owner stands)
	static const unsigned char kLife = 15;

	bool empty() const { return m_entries.empty(); }
	size_t count() const { return m_entries.size(); }
	const RA3DisturbanceEntry &entry(size_t i) const { return m_entries[i]; }
	void clear() { m_entries.clear(); }
	/// a saved or test entry as it is
	void push(const RA3DisturbanceEntry &e) { m_entries.push_back(e); }

	/// 76D170: the source's entry takes the new X and Y in place and its life again; another source's is appended
	void add(float x, float y, unsigned int sourceID)
	{
		for (size_t i = 0; i < m_entries.size(); ++i)
		{
			if (m_entries[i].sourceID == sourceID)
			{
				m_entries[i].x = x;
				m_entries[i].y = y;
				m_entries[i].life = kLife;
				return;
			}
		}
		RA3DisturbanceEntry e;
		e.x = x;
		e.y = y;
		e.sourceID = sourceID;
		e.life = kLife;
		m_entries.push_back(e);
	}

	/// 7559A0: every entry's life less one (a byte: 0 would wrap to 255), those at 0 dropped (the order kept); the others'
	/// X and Y times life / 15 (CDBC58: BB3090 writes CAF9D0 as a float) summed, then times one over how many are left.
	/// Z is 0; nothing left: 0. (Its one caller: 777DC0.)
	RA3PushVec consume()
	{
		RA3PushVec out = { 0.0f, 0.0f, 0.0f };
		size_t i = 0;
		while (i < m_entries.size())
		{
			const unsigned char life = (unsigned char)(m_entries[i].life - 1);
			m_entries[i].life = life;
			if (life == 0)
			{
				m_entries.erase(m_entries.begin() + i);
				continue;
			}
			const float w = (float)life / kDivisor;
			out.x = m_entries[i].x * w + out.x;
			out.y = m_entries[i].y * w + out.y;
			++i;
		}
		const unsigned int n = (unsigned int)m_entries.size();
		if (n > 0)
		{
			const float r = 1.0f / (float)n;
			out.x = out.x * r;
			out.y = out.y * r;
			out.z = out.z * r;
		}
		return out;
	}

private:
	static constexpr float kDivisor = 15.0f;	///< CDBC58 (a NaN in the file; BB3090 writes 15.0 from CAF9D0)
	std::vector<RA3DisturbanceEntry> m_entries;
};

namespace RA3PushMath
{

/// 4D9D00 (and the tail of 7E30A0): x times one over its length (the length squared x x + y y, then + z z; zero: zero)
inline RA3PushVec normalize(const RA3PushVec &v)
{
	const float l2 = (v.x * v.x + v.y * v.y) + v.z * v.z;
	float inv = 0.0f;
	if (l2 != 0.0f)
		inv = (float)(1.0 / sqrt((double)l2));	// (x87: fsqrt, fld1, fdivrp, stored as a float)
	RA3PushVec out = { v.x * inv, v.y * inv, v.z * inv };
	return out;
}

/// 76D230's value (written to the receiver's queue, the source's ObjectID with it): f the source's facing (7E30A0: its
/// matrix's X column, normalized), n = (-f.y, f.x, 0) its side; d = source - receiver (with Z), u = d / |d|; R = the
/// two radii (Object+288) summed: -n x R x (1 - clamp(|d| / R, 0, 1)) x (n . u). It pushes the receiver on across the
/// source's front, to the side it is already on; most when they are at one point (there 0: u is 0), 0 from |d| >= R and
/// when the receiver is straight ahead of it (n . u = 0).
inline RA3PushVec disturbanceOf(const RA3PushVec &rcvPos, float rcvRadius, const RA3PushVec &srcPos,
	const RA3PushVec &srcXAxis, float srcRadius)
{
	const RA3PushVec f = normalize(srcXAxis);
	const float dz = srcPos.z - rcvPos.z;
	const float dy = srcPos.y - rcvPos.y;
	const float dx = srcPos.x - rcvPos.x;
	const float l2 = (dz * dz + dy * dy) + dx * dx;
	RA3PushVec d = { dx, dy, dz };
	const RA3PushVec u = normalize(d);
	const double R = (double)rcvRadius + (double)srcRadius;	// (x87 fld, fadd)
	const float Rf = (float)R;
	const float t = (float)(sqrt((double)l2) / R);			// (x87 fsqrt, fdivrp; fst)
	// n = f x... as the original forms it: (f.z 0 - f.y, f.x - f.z 0, f.y 0 - f.x 0)
	const float nx = f.z * 0.0f - f.y;
	const float ny = f.x - f.z * 0.0f;
	const float nz = f.y * 0.0f - f.x * 0.0f;
	const float dot = (nz * u.z + ny * u.y) + nx * u.x;
	float c = 0.0f;
	if (!(0.0f > t))
	{
		c = t;
		if (c > 1.0f)
			c = 1.0f;
	}
	const float k = ((1.0f - c) * Rf) * dot;
	const float s = -0.0f - k;	// (BE91A8 = -0.0)
	RA3PushVec out = { nx * s, ny * s, nz * s };
	return out;
}

}

/// (M3 item 2) a unit's state of the pushing's response (786210 and what it calls), the AI's bytes the original keeps
struct RA3PushState
{
	int blockCount = 0;				///< AI+400 (0x190): frames blocked in a row (7DCFD0); 786210 adds 2n+1 after a failed detour
	bool blockedMark = false;		///< AI+1082 (= AI+0x43A: one byte): blocked this frame (73B040 and 73B0A0 set it; 7DCFD0 counts and clears it)
	bool gaveUp = false;			///< AI+0x1A9: a detour tried this frame (76F200) or the count ran over: no more responses
									///< this frame. Each AI update clears it first (7D9F99, round 18; round 17's scan missed it)
	bool yieldRefused = false;		///< (M3 item 3) AI+1084: one it asked to give way refused (755CD0); 26's cleanup clears it
	unsigned char capReason = 0;	///< AI+0x1A8 (424): 2 when it capped its speed behind another (76CCC0, 786210 class 4); the AI update counts it down (7DA1E4-7DA240)
	unsigned int obstacle = 0;		///< AI+0x470: the ObjectID the detour is about (76F200)
	unsigned int lastRepathFrame = 0;	///< AI+416 (0x1A0): the frame of the last detour search
	int pauseFrames = 0;			///< AI+0x1A4: 73B040's frames (counted down by the AI's update, 7D9F10)
	bool pausing = false;			///< the object's status 53 PAUSING (73B040; 7DCFD0 does not move it)
	bool rebuildPath = false;		///< (ours) 76F200 found no way round (its 2: the object's status 201): the move state
									///< makes its path again, once (803CB0's 37 / 86: 7FDEB0(201) -> 83); not saved (the next AI update takes it)
	struct Ignore
	{
		unsigned int id;
		unsigned int until;
		bool flagged;	///< 76F200 spliced a detour round it (the byte 6F04D0 tests); stalledOn's entries are not
		float x, y;		///< (M3 commit C) 76F100 (headon.c 3628-3660, E1): where the other was (the entry's +0 / +4); 7560C0
						///< drops the entry once the other is more than 1.0 from it (aiupd.c 583-587, E1)
	};
	std::vector<Ignore> ignore;		///< AI+1140 (AI+0x474, 76F100): after a detour, the other for 2 seconds (7B78D0 drops collisions with it)
	bool countsUpdates = false;		///< (7560C0) a flagged entry lives by its AI's updates, not by the frames: one asleep keeps it
	unsigned int lastUpdate = 0;	///< (for that) the frame of the last of them; not saved
	unsigned int stalledOn = 0;		///< (ours, off in a rules-4 game: CSE_RA3_STALL_IGNORE_OLD) the unit a pause after a failed detour is against: ignored 2 s when it ends
	unsigned int queryExcept = 0;	///< (M3 commit C) AI+0x180 (384): the unit 69D240's query does not count (6F0360 -> 690680,
									///< headon.c 4056, E1); 786210 classes 5 / 6 name the other round the ahead check and 76F200
									///< (70CA90). 0: none (then AI+0x184: getIgnoredObstacleID). Not saved (set and put back in one call)
	bool onPathFlag = false;		///< (M3 commit D) AI+1081: following a path (803CB0's 86 MoveOnPath): 76D470 sets it as the
									///< path following starts (ours: a new path handed to the mover, RA3Push::onPathEnter); 6D9320
									///< clears it as the move ends or 86 is left for a re-plan (status 201; ours: friend_endingMove,
									///< onMoveStateExit). 755BD0 reads it first (RA3Push::stillMoving). Saved (AIUpdate xfer 10)
	int formationPrio = 0;			///< (M3 commit D) AI+324 (0x144): the formation slot priority (54E780 as a formation is assigned,
									///< swapped with the slot by 54E810, kept round a re-issued move by 82AD10, cleared by 6D9320):
									///< 6EF7A0's step 1: rows + 1 - r for the slot's row r (round 21 B 21.5.4). Saved (AIUpdate xfer 10)

	bool ignoring(unsigned int id, unsigned int now) const
	{
		for (size_t i = 0; i < ignore.size(); ++i)
			if (ignore[i].id == id && ((ignore[i].flagged && countsUpdates) || ignore[i].until > now))
				return true;
		return false;
	}
	/// 6F04D0 (round 18, E1 / E2: it reads no argument): any flagged entry still running (classes 3, 5 and 6 do not react)
	bool ignoringAny(unsigned int now) const
	{
		for (size_t i = 0; i < ignore.size(); ++i)
			if (ignore[i].flagged && (countsUpdates || ignore[i].until > now))
				return true;
		return false;
	}
	void addIgnore(unsigned int id, unsigned int until, unsigned int now, bool flagged, float x = 0.0f, float y = 0.0f)
	{
		for (size_t i = 0; i < ignore.size();)
		{
			if (ignore[i].until <= now || ignore[i].id == id)
				ignore.erase(ignore.begin() + i);
			else
				++i;
		}
		Ignore e = { id, until, flagged, x, y };
		ignore.push_back(e);
	}
};

namespace RA3PushMath
{

/// 6FAA50, the setter of Loc36 (the locomotor's speed cap): exactly -1 is "none", any other value at least 0.1
inline float speedCap(float v)
{
	if (v == -1.0f)
		return -1.0f;
	return v > 0.1f ? v : 0.1f;
}

}
