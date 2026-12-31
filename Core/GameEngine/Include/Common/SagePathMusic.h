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

// ---------------------------------------------------------------------------
// SagePathMusic.h -- Red Alert 3's music ("Pathfinder", CustomSageEngine R7.7): the map of the music and
// its tracks, as worked out from the data.
//
//  * PathMusicMap:PC_RA3PathMusicMap (static stream): +4 pointer to the map, +8 its size. The map
//    ("PFDx", version 5.3): +0x0D tracks, +0x0E sections, +0x0F events, +0x10 routers, +0x11
//    variables (u8 each), +0x12 nodes (u16); then ten u32 offsets: node index, nodes, event index,
//    events, variables, routers, tracks, (?), samples, end.
//  * Node index: u16 per node, offset / 4. A node: +0 u16 (0, 0xFFFF, or a marker's number),
//    +5 branches << 4, +6 kind (0x10: plays a sample; 0x40: a marker, plays nothing), +8 u16 the
//    sample (the sample nodes number them in order, 0 .. 813; for the menus' and the statistics'
//    music that is the sample list's index, which has 732: how the later ones lead to theirs is not
//    known yet), or the node a marker belongs to, 16 bytes, then per branch [min s8][max u8][u16 node]:
//    the branch whose range holds the control value is taken (one branch: [0, 127], always; two:
//    [0, 0] goes on, [1, 127] goes back round a loop: the samples join going on, not going round).
//    No branch: the path ends there.
//  * Event index: u16 per event, offset / 4. An event: 12 bytes 0, u32 id (low 24 bits: the
//    EventNameHash of the PathMusicEvent asset of that name, e.g. MenuTrack), 4 bytes 0, then
//    actions of 12 bytes: [track u8][0 0 0x11][0][kind][op][flag][4 bytes], or FF FF FF FF ... for
//    "end if". Kinds/ops seen: 1/0x9E "if variable <flag> value" (payload: variable, 0, value, 0;
//    flag 0 ==, 1 >, 2 >=), 1/0xAE "else if", 1/0x30 "else", 4/0x03 "go to node" (u16), 8/0x0E
//    "variable = value" (u16 value, u16 variable), 14/0x0E "variable op= value" (variable, op: 1
//    add, 5 random below the value, value), 4/0x0F transition (FF FF FF 01), and volume/fade
//    settings (0x0C, 0x0D, 0x06, 0x04) not used here. Track 2's actions drive an overlay.
//  * Variables: 20 bytes each, the name first ("player", "variation", "shelltrack", ...).
//  * Samples: u32 offset (128-byte units into the track's file), u32 length in milliseconds; the
//    samples of the first track come first (715), then those of the second (17).
//  * PathMusicTrack assets (Track: the samples streamed; Track_Mem: short ones): +0x18 handle (low
//    byte: the track number); the asset's cdata file is the track ("MUS"): u32 hash, u32 count,
//    ..., from 0x28 entries of 28 bytes [hash][index][header id][offset /128][8][size][0]. The
//    sound's codec header (EAAC: EALayer3 version 1) is 16 bytes at header id * 16, its blocks at
//    offset * 128 (Common/SageAudio.h plays them).
//
// Only the standard library is used.
// ---------------------------------------------------------------------------

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Sage
{

class PathMusicMap
{
public:
	struct Branch
	{
		int min = 0;
		int max = 127;
		int node = -1;
	};
	struct Node
	{
		bool marker = false;        ///< plays nothing (rawSample <= 0)
		int sample = -1;            ///< 0-based index into m_samples
		int16_t rawSample = 0;      ///< 0xB86A50: s16 at node+0 (1..N sample, 0/-1/-2/-3 markers)
		uint8_t trackIdx = 0;       ///< node+2 bits 0..4
		uint8_t section = 0;        ///< node+0 bits 21..26
		uint8_t repeatCount = 0;    ///< node+0 bits 27..31 (-1 loop marker count; >=16 infinite)
		uint16_t partId = 0;        ///< u16 at node+8
		uint16_t routerIdx = 0;     ///< node+4 bits 0..11 (1-based into m_routers; 0 = none)
		uint32_t subEventId = 0;    ///< u32 at node+12 (low 24 bits: sub-event hash for -3 marker)
		bool randomMarker0 = false; ///< (u32(node+4) & 0xE0000) == 0x20000
		std::vector<Branch> branches;
	};
	struct RouterEntry
	{
		int16_t fromDest = -1;
		uint16_t toDest = 0;
	};
	struct Action
	{
		unsigned track = 0;    ///< 0xFF: "end if"
		unsigned kind = 0;
		unsigned op = 0;
		unsigned flag = 0;
		uint8_t payload[4] = {0, 0, 0, 0};
		uint32_t w0 = 0;       ///< raw action word 0 (track mask)
		uint32_t w1 = 0;       ///< raw action word 1 (kind / operand modes / ifKind / cmpOp)
		uint32_t w2 = 0;       ///< raw action word 2 (payload)
	};
	struct Event
	{
		uint32_t id = 0;       ///< low 24 bits: the name's hash
		std::vector<Action> actions;
	};
	struct Sample
	{
		uint32_t offset = 0;   ///< 128-byte units into its track's file
		uint32_t ms = 0;
	};

	static bool pathMusicDecodeNewOn();

	bool load(const uint8_t *data, size_t size, std::string &error);

	const std::vector<Node> &nodes() const { return m_nodes; }
	const std::vector<Event> &events() const { return m_events; }
	const std::vector<Sample> &samples() const { return m_samples; }
	const std::vector<std::string> &variables() const { return m_variables; }
	const std::vector<int> &variableInitValues() const { return m_varInit; }
	const std::vector<std::vector<RouterEntry>> &routers() const { return m_routers; }
	/// the event of a PathMusicEvent's EventNameHash; -1 when there is none
	int findEvent(uint32_t nameHash) const;
	/// 0xB869D0: router table redirect when transitioning from fromNode to destNode
	int routeTarget(int fromNode, int destNode) const;

private:
	std::vector<Node> m_nodes;
	std::vector<Event> m_events;
	std::vector<Sample> m_samples;
	std::vector<std::string> m_variables;
	std::vector<int> m_varInit;
	std::vector<std::vector<RouterEntry>> m_routers;
};

/// where the music is: its variables (kept from event to event)
class PathMusicState
{
public:
	explicit PathMusicState(const PathMusicMap &map);
	/// runs an event's actions (the first track's): the node it goes to, -1 when it names none, -2 when explicitly stopped
	int trigger(int event, unsigned (*random)(unsigned below));
	/// the node after one (control: the value the branches are chosen by); -1 at the end of a path
	int next(int node, int control = 127) const;
	/// from a node on: the first node that plays a sample (markers passed); -1 when the path ends
	int playable(int node, int control = 127) const;
	/// 0xB868C0 + 0xB86DD0 stateful step from current playing node to next playable sample node
	int stepNext(unsigned (*random)(unsigned below));
	int variable(size_t i) const { return i < m_vars.size() ? m_vars[i] : 0; }
	int currentNode() const { return m_curNode; }
	int control() const { return m_control; }

private:
	int triggerDepth(int event, unsigned (*random)(unsigned below), int depth);
	bool isNode(int node) const { return node >= 0 && static_cast<size_t>(node) < m_map.nodes().size(); }
	int branchNext(int node, int controlVal, bool commit);
	int passMarker(int node, int controlVal, unsigned (*random)(unsigned below), int depth);
	int entryNode(int number, int section) const;
	void stop();
	int resolvePlayable(int fromNode, int targetNode, int controlVal, bool commit, unsigned (*random)(unsigned below), int depth);

	const PathMusicMap &m_map;
	std::vector<int> m_vars;
	int m_curNode = -1;
	int m_control = 0;
	int m_loopNode = -1;
	int m_loopLeft = 0;
};

/// a Pathfinder track file (MUS): where its sounds are
struct PathMusicTrackFile
{
	struct Entry
	{
		uint32_t headerId = 0;   ///< the codec header at headerId * 16
		uint32_t offset = 0;     ///< the blocks at offset * 128
		uint32_t size = 0;
	};
	std::vector<Entry> entries;
	/// head: the first 0x28 + count * 28 bytes of the file (at least)
	bool load(const uint8_t *head, size_t size, std::string &error);
	/// bytes needed for load (0 when even the count is not there)
	static size_t headSize(const uint8_t *first8, size_t size);
};

} // namespace Sage
