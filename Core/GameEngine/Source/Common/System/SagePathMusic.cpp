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

bool PathMusicMap::load(const uint8_t *d, size_t size, std::string &error)
{
	m_nodes.clear();
	m_events.clear();
	m_samples.clear();
	m_variables.clear();
	if (size < 0x3C || memcmp(d, "xDFP", 4) != 0 || d[4] != 5)
	{
		error = "not a Pathfinder map of version 5";
		return false;
	}
	const unsigned events = d[0x0F], variables = d[0x11], nodes = u16(d + 0x12);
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
		const unsigned branches = p[5] >> 4;
		if (at + 16 + branches * 4 > size)
		{
			error = "a node lies outside the map";
			return false;
		}
		Node &n = m_nodes[i];
		n.marker = p[6] != KIND_SAMPLE;
		n.sample = n.marker ? -1 : u16(p + 8);
		for (unsigned b = 0; b < branches; ++b)
		{
			const uint8_t *q = p + 16 + b * 4;
			Branch br;
			br.min = static_cast<int8_t>(q[0]);
			br.max = q[1];
			const unsigned to = u16(q + 2);
			br.node = to < nodes ? static_cast<int>(to) : -1;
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
			e.actions.push_back(act);
		}
	}

	for (unsigned i = 0; i < variables; ++i)
	{
		const char *name = reinterpret_cast<const char *>(d + t[4] + i * 20);
		m_variables.push_back(std::string(name, strnlen(name, 20)));
	}

	for (uint32_t at = t[8]; at + 8 <= t[9]; at += 8)
	{
		Sample s;
		s.offset = u32(d + at);
		s.ms = u32(d + at + 4);
		m_samples.push_back(s);
	}
	// (the nodes number their samples 0 .. 813, the list has 732: past the menus' and the statistics' music, how
	// a node's number leads to its sample is not known yet; those nodes play nothing)
	return true;
}

int PathMusicMap::findEvent(uint32_t nameHash) const
{
	for (size_t i = 0; i < m_events.size(); ++i)
		if ((m_events[i].id & 0xFFFFFF) == (nameHash & 0xFFFFFF))
			return static_cast<int>(i);
	return -1;
}

PathMusicState::PathMusicState(const PathMusicMap &map) : m_map(map), m_vars(map.variables().size(), 0)
{
}

int PathMusicState::trigger(int event, unsigned (*random)(unsigned below))
{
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
