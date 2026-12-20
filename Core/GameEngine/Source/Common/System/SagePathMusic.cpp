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

// SagePathMusic.cpp -- Red Alert 3's music map and tracks (Pathfinder). See SagePathMusic.h.

#include "Common/SagePathMusic.h"

#include <cstdlib>
#include <cstring>

namespace Sage
{

namespace
{
uint16_t u16(const uint8_t *p)
{
	return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

uint32_t u32(const uint8_t *p)
{
	return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

enum
{
	KIND_SAMPLE = 0x10,
	KIND_MARKER = 0x40,
};
} // namespace

bool PathMusicMap::pathMusicDecodeNewOn()
{
	const char *env = std::getenv("GGC_RA3_PATHMUSIC_DECODE_OLD");
	return !(env && env[0] == '1');
}

bool PathMusicMap::load(const uint8_t *d, size_t size, std::string &error)
{
	m_nodes.clear();
	m_events.clear();
	m_samples.clear();
	m_variables.clear();
	m_varInit.clear();
	m_routers.clear();
	if (size < 0x3C || memcmp(d, "xDFP", 4) != 0 || d[4] != 5)
	{
		error = "not a Pathfinder map of version 5";
		return false;
	}
	const unsigned events = d[0x0F], routers = d[0x10], variables = d[0x11], nodes = u16(d + 0x12);
	uint32_t t[10];
	for (int i = 0; i < 10; ++i)
	{
		t[i] = u32(d + 0x14 + i * 4);
		if (t[i] > size)
		{
			error = "a table of the map lies outside it";
			return false;
		}
	}
	if (t[0] + nodes * 2u > size || t[2] + events * 2u > size || t[4] + variables * 20u > size || t[8] > t[9])
	{
		error = "the map's tables do not fit";
		return false;
	}

	const bool newDecode = pathMusicDecodeNewOn();

	m_nodes.resize(nodes);
	for (unsigned i = 0; i < nodes; ++i)
	{
		const size_t at = size_t(u16(d + t[0] + i * 2)) * 4;
		if (at + 16 > size)
		{
			error = "a node lies outside the map";
			return false;
		}
		const uint8_t *p = d + at;
		const uint32_t nw0 = u32(p + 0);
		const uint32_t nw1 = u32(p + 4);
		const unsigned branches = newDecode ? ((nw1 >> 12) & 0x1Fu) : unsigned(p[5] >> 4);
		if (at + 16 + branches * 4 > size)
		{
			error = "a node lies outside the map";
			return false;
		}
		Node &n = m_nodes[i];
		n.rawSample = static_cast<int16_t>(u16(p + 0));
		n.trackIdx = static_cast<uint8_t>(p[2] & 0x1Fu);
		n.section = static_cast<uint8_t>((nw0 >> 21) & 0x3Fu);
		n.repeatCount = static_cast<uint8_t>((nw0 >> 27) & 0x1Fu);
		n.partId = u16(p + 8);
		n.routerIdx = static_cast<uint16_t>(nw1 & 0xFFFu);
		n.subEventId = u32(p + 12) & 0xFFFFFFu;
		n.randomMarker0 = ((nw1 & 0xE0000u) == 0x20000u);
		if (newDecode)
		{
			// 0xB86A50 / 0xB86DD0: s16 at node+0 is 1-based sample index (1..732 -> 0..731); <= 0 are markers (0, -1, -2, -3).
			n.marker = (n.rawSample <= 0);
			n.sample = n.marker ? -1 : (static_cast<int>(n.rawSample) - 1);
		}
		else
		{
			n.marker = p[6] != KIND_SAMPLE;
			n.sample = n.marker ? -1 : u16(p + 8);
		}
		for (unsigned b = 0; b < branches; ++b)
		{
			const uint8_t *q = p + 16 + b * 4;
			Branch br;
			br.min = static_cast<int8_t>(q[0]);
			br.max = static_cast<int8_t>(q[1]);
			const int16_t to = static_cast<int16_t>(u16(q + 2));
			br.node = (to >= 0 && static_cast<unsigned>(to) < nodes) ? static_cast<int>(to) : -1;
			n.branches.push_back(br);
		}
	}

	m_events.resize(events);
	for (unsigned i = 0; i < events; ++i)
	{
		const size_t at = size_t(u16(d + t[2] + i * 2)) * 4;
		const size_t end = i + 1 < events ? size_t(u16(d + t[2] + (i + 1) * 2)) * 4 : t[4];
		if (at + 20 > end || end > size)
		{
			error = "an event lies outside the map";
			return false;
		}
		Event &e = m_events[i];
		e.id = u32(d + at + 12);
		for (size_t a = at + 20; a + 12 <= end; a += 12)
		{
			const uint8_t *q = d + a;
			Action act;
			act.track = q[0];
			act.kind = q[5];
			act.op = q[6];
			act.flag = q[7];
			memcpy(act.payload, q + 8, 4);
			act.w0 = u32(q + 0);
			act.w1 = u32(q + 4);
			act.w2 = u32(q + 8);
			e.actions.push_back(act);
		}
	}

	for (unsigned i = 0; i < variables; ++i)
	{
		const uint8_t *vp = d + t[4] + i * 20;
		const char *name = reinterpret_cast<const char *>(vp);
		m_variables.push_back(std::string(name, strnlen(name, 16)));
		// 0xB853A0: each 20-byte variable slot is 16-byte ASCII name + int32 initial value at +16.
		m_varInit.push_back(static_cast<int>(static_cast<int32_t>(u32(vp + 16))));
	}

	// 0xB869D0: router table at t[5] has (routers + 1) u32 word offsets into map base d.
	if (routers > 0 && t[5] + (routers + 1u) * 4u <= size)
	{
		m_routers.resize(routers);
		for (unsigned r = 0; r < routers; ++r)
		{
			const uint32_t wStart = u32(d + t[5] + r * 4u);
			const uint32_t wEnd = u32(d + t[5] + (r + 1u) * 4u);
			if (wEnd >= wStart && size_t(wEnd) * 4u <= size)
			{
				std::vector<RouterEntry> &entries = m_routers[r];
				for (uint32_t wi = wStart; wi < wEnd; ++wi)
				{
					const uint32_t rw = u32(d + size_t(wi) * 4u);
					RouterEntry re;
					re.fromDest = static_cast<int16_t>(static_cast<int32_t>(rw) >> 16);
					re.toDest = static_cast<uint16_t>(rw & 0xFFFFu);
					entries.push_back(re);
				}
			}
		}
	}

	for (uint32_t at = t[8]; at + 8 <= t[9]; at += 8)
	{
		Sample s;
		s.offset = u32(d + at);
		s.ms = u32(d + at + 4);
		m_samples.push_back(s);
	}
	return true;
}

int PathMusicMap::findEvent(uint32_t nameHash) const
{
	for (size_t i = 0; i < m_events.size(); ++i)
		if ((m_events[i].id & 0xFFFFFF) == (nameHash & 0xFFFFFF))
			return static_cast<int>(i);
	return -1;
}

int PathMusicMap::routeTarget(int fromNode, int destNode) const
{
	if (fromNode < 0 || static_cast<size_t>(fromNode) >= m_nodes.size())
		return destNode;
	const uint16_t rIdx = m_nodes[fromNode].routerIdx;
	if (rIdx == 0 || static_cast<size_t>(rIdx - 1u) >= m_routers.size())
		return destNode;
	int result = destNode;
	for (const RouterEntry &re : m_routers[rIdx - 1u])
	{
		if (result == static_cast<int>(re.fromDest))
			result = static_cast<int>(re.toDest);
	}
	return result;
}

PathMusicState::PathMusicState(const PathMusicMap &map)
	: m_map(map),
	  m_vars(PathMusicMap::pathMusicDecodeNewOn() && map.variableInitValues().size() == map.variables().size()
	             ? map.variableInitValues()
	             : std::vector<int>(map.variables().size(), 0))
{
}

int PathMusicState::branchNext(int node, int controlVal, bool commit)
{
	if (node < 0 || static_cast<size_t>(node) >= m_map.nodes().size())
		return -1;
	const PathMusicMap::Node &n = m_map.nodes()[node];
	int v10 = controlVal;
	// 0xB868C0: loop marker (-1) repeat counter overrides control value while m_loopNode == node.
	if (m_loopNode == node)
	{
		const int v9 = m_loopLeft;
		v10 = v9 & 0x7F;
		if (n.repeatCount > 0 && n.repeatCount < 16 && commit)
		{
			m_loopLeft = v9 - 1;
			if (v9 == 0)
				m_loopNode = -1;
		}
	}
	for (const PathMusicMap::Branch &b : n.branches)
	{
		if (v10 >= b.min && v10 <= b.max)
			return b.node;
	}
	// 0xB86860 closest-branch fallback when no [min, max] range contains v10.
	if (n.branches.empty())
		return -1;
	int bestNode = n.branches.front().node;
	int bestDist = 0x7FFFFFFF;
	for (const PathMusicMap::Branch &b : n.branches)
	{
		if (b.node < 0)
			continue;
		const int dist = (v10 < b.min) ? (b.min - v10) : ((v10 > b.max) ? (v10 - b.max) : 0);
		if (dist < bestDist)
		{
			bestDist = dist;
			bestNode = b.node;
		}
	}
	return bestNode;
}

int PathMusicState::resolvePlayable(int fromNode, int targetNode, int controlVal, bool commit, unsigned (*random)(unsigned below), int depth)
{
	if (targetNode < 0)
		return -1;
	int v6 = m_map.routeTarget(fromNode, targetNode);
	if (v6 < 0 || static_cast<size_t>(v6) >= m_map.nodes().size())
		return -1;
	if (!m_map.nodes()[v6].marker)
		return m_map.routeTarget(fromNode, v6);

	const size_t maxSteps = m_map.nodes().size() + 4u;
	for (size_t steps = 0; steps <= maxSteps; ++steps)
	{
		const PathMusicMap::Node &n = m_map.nodes()[v6];
		int v4 = controlVal;
		if (commit)
		{
			switch (n.rawSample)
			{
			case 0:
				if (n.randomMarker0)
					v4 = random ? static_cast<int>(random(128u)) : 0;
				break;
			case -1:
				if (n.repeatCount != 0 && v6 != m_loopNode)
				{
					m_loopNode = v6;
					m_loopLeft = static_cast<int>(n.repeatCount);
				}
				break;
			case -2:
				v4 = random ? static_cast<int>(random(128u)) : 0;
				break;
			case -3:
				if (depth < 8 && n.subEventId != 0)
				{
					const int subEv = m_map.findEvent(n.subEventId);
					if (subEv >= 0)
						triggerDepth(subEv, random, depth + 1);
				}
				break;
			default:
				break;
			}
		}
		const int v15 = branchNext(v6, v4, commit);
		if (v15 < 0)
			break;
		v6 = m_map.routeTarget(fromNode, v15);
		if (v6 < 0 || static_cast<size_t>(v6) >= m_map.nodes().size())
			break;
		if (!m_map.nodes()[v6].marker)
			return m_map.routeTarget(fromNode, v6);
	}
	return -1;
}

int PathMusicState::triggerDepth(int event, unsigned (*random)(unsigned below), int depth)
{
	if (event < 0 || static_cast<size_t>(event) >= m_map.events().size() || depth > 8)
		return -1;

	struct Level
	{
		bool outer;   ///< the actions around the "if" run
		bool taken;   ///< one of its branches ran
	};
	std::vector<Level> levels;
	bool active = true;
	int go = -1;

	auto evalOp = [&](int rawVal, unsigned mode) -> int {
		if (mode == 2u)
			return (rawVal >= 0 && static_cast<size_t>(rawVal) < m_vars.size()) ? m_vars[rawVal] : 0;
		if (mode != 1u)
			return rawVal;
		// 0xB853A0 system properties:
		switch (rawVal)
		{
		case 1:
			return m_control & 0x7F;
		case 2:
			return m_curNode;
		case 3:
			return (m_curNode >= 0 && static_cast<size_t>(m_curNode) < m_map.nodes().size())
			           ? static_cast<int>(m_map.nodes()[m_curNode].partId)
			           : -1;
		case 4:
			return (m_curNode >= 0 && static_cast<size_t>(m_curNode) < m_map.nodes().size())
			           ? static_cast<int>(m_map.nodes()[m_curNode].section)
			           : -1;
		case 11:
		{
			const int n1 = branchNext(m_curNode, m_control & 0x7F, false);
			return resolvePlayable(m_curNode, n1, m_control & 0x7F, false, random, depth + 1);
		}
		case 18:
			return random ? static_cast<int>(static_cast<uint16_t>(random(32768u) / 0x17u)) : 0;
		case 24:
			return 1;
		default:
			return 0;
		}
	};

	auto writeOp = [&](int targetIdx, unsigned mode, int val) {
		if (mode == 2u)
		{
			if (targetIdx >= 0 && static_cast<size_t>(targetIdx) < m_vars.size())
				m_vars[targetIdx] = val;
		}
		else if (mode == 1u && targetIdx == 1)
		{
			m_control = val & 0x7F;
		}
	};

	auto evalCmp = [&](const PathMusicMap::Action &a) -> bool {
		const int lhs = evalOp(static_cast<int>(static_cast<int16_t>(u16(a.payload))), (a.w1 >> 16) & 3u);
		const int rhs = evalOp(static_cast<int>(static_cast<int16_t>(u16(a.payload + 2))), (a.w1 >> 18) & 3u);
		switch ((a.w1 >> 23) & 7u)
		{
		case 0u:
			return true;
		case 1u:
			return lhs == rhs;
		case 2u:
			return lhs != rhs;
		case 3u:
			return lhs > rhs;
		case 4u:
			return lhs < rhs;
		case 5u:
			return lhs >= rhs;
		case 6u:
			return lhs <= rhs;
		default:
			return false;
		}
	};

	for (const PathMusicMap::Action &a : m_map.events()[event].actions)
	{
		if (a.track == 0xFF)
		{
			if (!levels.empty())
			{
				active = levels.back().outer;
				levels.pop_back();
			}
			continue;
		}
		const unsigned kind = (a.w1 >> 8) & 0x7Fu;
		if (kind == 1u)
		{
			const unsigned ifKind = (a.w1 >> 20) & 7u;
			if (ifKind == 4u) // end if
			{
				if (!levels.empty())
				{
					active = levels.back().outer;
					levels.pop_back();
				}
				continue;
			}
			if (ifKind == 1u) // if
			{
				const bool yes = active && evalCmp(a);
				levels.push_back(Level{active, yes});
				active = yes;
				continue;
			}
			if (ifKind == 2u || ifKind == 3u) // else if / else
			{
				if (levels.empty())
					continue;
				Level &l = levels.back();
				const bool yes = l.outer && !l.taken && (ifKind == 3u || evalCmp(a));
				l.taken = l.taken || yes;
				active = yes;
				continue;
			}
			// ifKind == 0 (wait-until): if condition fails, stop evaluating further actions in this trigger.
			if (active && !evalCmp(a))
				break;
			continue;
		}
		if (!active)
			continue;

		// Only apply track-0 actions (bit 0 of track mask w0) or track-independent variable actions.
		const bool forTrack0 = ((a.w0 & 1u) != 0u);
		switch (kind)
		{
		case 4u:
		{
			if (!forTrack0)
				break;
			int v9 = evalOp(static_cast<int>(static_cast<int16_t>(u16(a.payload))), (a.w1 >> 16) & 3u);
			const int v42 = evalOp(static_cast<int>(static_cast<int8_t>(a.payload[2])), (a.w1 >> 18) & 3u);
			const int totalNodes = static_cast<int>(m_map.nodes().size());
			if (v9 < -1 || v9 > totalNodes)
				v9 = -1;
			if (v9 < 0)
			{
				// 0xB85AB0: v9 == -1 stops track playback.
				m_curNode = -1;
				m_loopNode = -1;
				m_loopLeft = 0;
				go = -2;
				break;
			}
			int targetNode = -1;
			if (v42 < 0)
			{
				if (v9 < totalNodes)
					targetNode = v9;
			}
			else
			{
				// 0xB85AB0:2131-2146: scan for the v9-th section-entry marker (rawSample == 0 && section == v42).
				int ord = v9;
				for (int ni = 0; ni < totalNodes; ++ni)
				{
					const PathMusicMap::Node &cand = m_map.nodes()[ni];
					if (static_cast<int>(cand.section) == v42 && cand.rawSample == 0 && --ord == 0)
					{
						targetNode = ni;
						break;
					}
				}
			}
			if (targetNode >= 0 && targetNode < totalNodes && m_map.nodes()[targetNode].trackIdx == 0)
			{
				const int prevCur = m_curNode;
				const int prevLoopNode = m_loopNode;
				const int prevLoopLeft = m_loopLeft;
				if ((a.w2 & 0x1000000u) != 0u)
				{
					m_curNode = -1;
					m_loopNode = -1;
					m_loopLeft = 0;
				}
				const int resolved = resolvePlayable(m_curNode, targetNode, m_control & 0x7F, true, random, depth);
				if (resolved >= 0)
				{
					m_curNode = resolved;
					go = resolved;
				}
				else
				{
					m_curNode = prevCur;
					m_loopNode = prevLoopNode;
					m_loopLeft = prevLoopLeft;
				}
			}
			break;
		}
		case 7u:
		{
			if (forTrack0)
			{
				m_curNode = -1;
				m_loopNode = -1;
				m_loopLeft = 0;
				go = -2;
			}
			break;
		}
		case 8u:
		{
			const int val = evalOp(static_cast<int>(static_cast<int16_t>(u16(a.payload))), (a.w1 >> 18) & 3u);
			writeOp(static_cast<int>(a.payload[2]), (a.w1 >> 16) & 3u, val);
			break;
		}
		case 9u:
		{
			const int evHash = evalOp(static_cast<int>(a.w2 & 0xFFFFFFu), (a.w1 >> 16) & 3u);
			const int subEv = m_map.findEvent(static_cast<uint32_t>(evHash));
			if (subEv >= 0)
			{
				const int subGo = triggerDepth(subEv, random, depth + 1);
				if (subGo >= 0 || subGo == -2)
					go = subGo;
			}
			break;
		}
		case 14u:
		{
			const int lhs = evalOp(static_cast<int>(a.payload[0]), (a.w1 >> 16) & 3u);
			const int rhs = evalOp(static_cast<int>(static_cast<int16_t>(u16(a.payload + 2))), (a.w1 >> 18) & 3u);
			int res = lhs;
			switch (a.payload[1])
			{
			case 1u:
				res = lhs + rhs;
				break;
			case 2u:
				res = lhs - rhs;
				break;
			case 3u:
				res = lhs * rhs;
				break;
			case 4u:
				res = (rhs != 0) ? (lhs / rhs) : 0;
				break;
			case 5u:
				res = (rhs != 0) ? (lhs % rhs) : 0;
				break;
			default:
				break;
			}
			writeOp(static_cast<int>(a.payload[0]), (a.w1 >> 16) & 3u, res);
			break;
		}
		default:
			break;
		}
	}
	return go;
}

int PathMusicState::trigger(int event, unsigned (*random)(unsigned below))
{
	if (PathMusicMap::pathMusicDecodeNewOn())
		return triggerDepth(event, random, 0);

	if (event < 0 || static_cast<size_t>(event) >= m_map.events().size())
		return -1;
	struct Level
	{
		bool outer;   ///< the actions around the "if" run
		bool taken;   ///< one of its branches ran
	};
	std::vector<Level> levels;
	bool active = true;
	int go = -1;
	auto var = [&](unsigned i) -> int & {
		static int none = 0;
		none = 0;
		return i < m_vars.size() ? m_vars[i] : none;
	};
	auto test = [&](const PathMusicMap::Action &a) {
		const int v = var(u16(a.payload)), value = u16(a.payload + 2);
		switch (a.flag)
		{
			case 0: return v == value;
			case 1: return v > value;
			case 2: return v >= value;
			case 3: return v < value;
			case 4: return v <= value;
			default: return v != value;
		}
	};
	for (const PathMusicMap::Action &a : m_map.events()[event].actions)
	{
		if (a.track == 0xFF)   // end if
		{
			if (!levels.empty())
			{
				active = levels.back().outer;
				levels.pop_back();
			}
			continue;
		}
		if (a.kind == 1 && a.op == 0x9E)   // if
		{
			const bool yes = active && test(a);
			levels.push_back(Level{active, yes});
			active = yes;
			continue;
		}
		if (a.kind == 1 && (a.op == 0xAE || a.op == 0x30))   // else if, else
		{
			if (levels.empty())
				continue;
			Level &l = levels.back();
			const bool yes = l.outer && !l.taken && (a.op == 0x30 || test(a));
			l.taken = l.taken || yes;
			active = yes;
			continue;
		}
		if (!active)
			continue;
		if (a.kind == 4 && a.op == 0x03)   // go to a node (the first track's)
		{
			if (a.track == 1)
			{
				const unsigned to = u16(a.payload);
				go = to < m_map.nodes().size() ? static_cast<int>(to) : -1;
			}
		}
		else if (a.kind == 8 && a.op == 0x0E)   // variable = value
			var(u16(a.payload + 2)) = u16(a.payload);
		else if (a.kind == 14 && a.op == 0x0E)   // variable op= value
		{
			int &v = var(a.payload[0]);
			const unsigned value = u16(a.payload + 2);
			if (a.payload[1] == 1)
				v += static_cast<int>(value);
			else if (a.payload[1] == 5)
				v = random && value ? static_cast<int>(random(value)) : 0;
		}
	}
	return go;
}

int PathMusicState::stepNext(unsigned (*random)(unsigned below))
{
	if (m_curNode < 0 || static_cast<size_t>(m_curNode) >= m_map.nodes().size())
		return -1;
	const int n1 = branchNext(m_curNode, m_control & 0x7F, true);
	if (n1 < 0)
	{
		m_curNode = -1;
		return -1;
	}
	const int resolved = resolvePlayable(m_curNode, n1, m_control & 0x7F, true, random, 0);
	m_curNode = resolved;
	return resolved;
}

int PathMusicState::next(int node, int control) const
{
	if (node < 0 || static_cast<size_t>(node) >= m_map.nodes().size())
		return -1;
	const PathMusicMap::Node &n = m_map.nodes()[node];
	for (const PathMusicMap::Branch &b : n.branches)
		if (control >= b.min && control <= b.max)
			return b.node;
	return n.branches.empty() ? -1 : n.branches.front().node;
}

int PathMusicState::playable(int node, int control) const
{
	for (size_t steps = 0; node >= 0 && steps <= m_map.nodes().size(); ++steps)
	{
		const PathMusicMap::Node &n = m_map.nodes()[node];
		if (!n.marker)
			return node;
		node = next(node, control);
	}
	return -1;
}

size_t PathMusicTrackFile::headSize(const uint8_t *first8, size_t size)
{
	if (size < 8)
		return 0;
	return 0x28 + size_t(u32(first8 + 4)) * 28;
}

bool PathMusicTrackFile::load(const uint8_t *head, size_t size, std::string &error)
{
	entries.clear();
	const size_t need = headSize(head, size);
	if (need == 0 || need > size || u32(head + 4) > 100000)
	{
		error = "not a Pathfinder track";
		return false;
	}
	const uint32_t count = u32(head + 4);
	for (uint32_t i = 0; i < count; ++i)
	{
		const uint8_t *p = head + 0x28 + i * 28;
		Entry e;
		e.headerId = u32(p + 8);
		e.offset = u32(p + 12);
		e.size = u32(p + 20);
		entries.push_back(e);
	}
	return true;
}

} // namespace Sage
