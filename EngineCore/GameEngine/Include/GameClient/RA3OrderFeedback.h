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
// RA3OrderFeedback.h -- SAGE 2.0 client-only tactical order feedback state:
//   1. UIDecalDestinationMarker (RA3 1.12 IDA 0x00A9D1C0, 0x00A97760,
//      0x00A90DE0, 0x00A846E0, 0x00A847B0, 0x008E5230): single active
//      destination confirmation arrow (0 = Normal green, 1 = Aggressive red),
//      1.5s client-frame lifetime.
//   2. OrdersManager (RA3 1.12 IDA 0x005DAD80, 0x005DACC0, 0x005F0C80,
//      0x005FD6D0, 0x005FC330, 0x005FC660, 0x005F0970, 0x005EA080,
//      0x005EA110): executing / queued / planned / patrol / attack order
//      streak lines and node decals driven by OrdersManagerSettings.
//
// Strictly client-side (0-CRC): never touches GameLogic simulation state,
// RNG, Xfer, or GgcPoolTable. Gated behind CSE_RA3_ORDER_FEEDBACK_RENDER_OLD.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"
#include "Lib/BaseType.h"

#include <vector>

class GameMessage;

namespace RA3OrderFeedback
{

enum MarkerType
{
	MARKER_NORMAL = 0,
	MARKER_AGGRESSIVE = 1
};

/// OrdersManagerSettings line slots (0x005DAD80 -> OrdersManager::this[1..6])
enum LineType
{
	LINE_EXECUTING = 0,
	LINE_PENDING = 1,
	LINE_PATROL = 2,
	LINE_PATROL_PENDING = 3,
	LINE_TARGET_MOVE = 4,
	LINE_TARGET_ATTACK = 5,
	LINE_TYPE_COUNT = 6
};

/// OrdersManager node decal types (0x005FC330 -> 0x005F0970 switch 0..3)
enum NodeDecalType
{
	NODE_PENDING_START = 0,
	NODE_PENDING_NODE = 1,
	NODE_PATROL_START = 2,
	NODE_PATROL_NODE = 3
};

struct DestinationMarkerState
{
	Bool active = FALSE;
	Int type = MARKER_NORMAL;
	Coord3D pos = {0.0f, 0.0f, 0.0f};
	UnsignedInt spawnClientFrame = 0;
	UnsignedInt spawnCount = 0;
	Real ageSeconds = 0.0f;
};

/// 32-byte retail streak record (0x005F0C80 / 0x005FC330 / 0x005EA080)
struct OrderLineSegment
{
	Int lineType = LINE_EXECUTING;
	Real alpha = 1.0f;
	Coord3D target = {0.0f, 0.0f, 0.0f};
	Coord3D start = {0.0f, 0.0f, 0.0f};
};

/// 16-byte retail node decal record + fade alpha (0x005FC330 / 0x005EA110)
struct OrderNodeDecal
{
	Coord3D pos = {0.0f, 0.0f, 0.0f};
	Int decalType = NODE_PENDING_START;
	Real alpha = 1.0f;
};

/// True in RA3 1.12 / Uprising 1.0 unless CSE_RA3_ORDER_FEEDBACK_RENDER_OLD=1
Bool orderFeedbackOn();

/// True unless CSE_RA3_ORDER_LINE_FADE_OLD=1 (real client dt stepping for 0x005EA080 / 0x005EA110 / 0x00A846E0)
Bool orderLineFadeOn();

/// Clear all client order feedback state (map load / game reset)
void reset();

/// Spawn or replace the single active UIDecalDestinationMarker (0x00A9D1C0)
void spawnDestinationMarker(const Coord3D &pos, Int markerType);

/// Inspect outgoing local-player client GameMessages on HintSpyTranslator
void onClientOrderMessage(const GameMessage *msg);

/// Push newly activated AiOrder streak lines (0x005F0C80 listener)
void emitOrderLines(const std::vector<OrderLineSegment> &segments);

/// Per-client-frame update (0x00A846E0 + 0x005FD6D0 + 0x005FC660 + 0x005EA080 + 0x005EA110)
void update();

/// Read-only state accessors for RA3OrderFeedbackRender & Lua diagnostics
const DestinationMarkerState &destinationMarker();
Real destinationMarkerAgeSeconds();
const std::vector<OrderLineSegment> &activeLines();
const std::vector<OrderLineSegment> &fadingLines();
const std::vector<OrderLineSegment> &pendingNewLines();
const std::vector<OrderNodeDecal> &activeNodeDecals();
const std::vector<OrderNodeDecal> &fadingNodeDecals();
UnsignedInt totalLinesSpawned();
Int lastLineType();

} // namespace RA3OrderFeedback
