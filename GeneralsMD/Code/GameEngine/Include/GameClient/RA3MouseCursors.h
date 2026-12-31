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

// FILE: RA3MouseCursors.h
// Desc: Red Alert 3's own cursors, after Generals' (Mouse::addGameCursors)

#pragma once

#include "GameClient/Mouse.h"

namespace RA3Cursor
{
	/// CustomSageEngine: the command modes (R10.2), the Chrono Swap's two picks (2026-10-29) and the rest of the retail MouseCursors.xml
	enum Number : Int
	{
		SELL_ALLIES = Mouse::NUM_MOUSE_CURSORS,
		SELL_SOVIET,
		SELL_JAPAN,
		CANT_SELL_ALLIES,
		CANT_SELL_SOVIET,
		CANT_SELL_JAPAN,
		CANT_REPAIR,
		CHRONO_SWAP_SELECT,
		CHRONO_SWAP_TELEPORT,
		CLEAR_GARRISON,
		CALL_AIRSTRIKE,
		GET_CRATE,
		MINE_ORE,
		FORCE_MOVETO,
		FORCE_ATTACKMOVETO,
		REVERSE_MOVETO,
		CHARGE_DEFENSES,
		TELESTRATOR_DRAW,
		PING_RADAR,
		ENTER_TEXT,
		PLACE_MP_BEACON_ATTACHED,
		PLACE_ASSAULT_BEACON,
		PLACE_ASSAULT_BEACON_ATTACHED,
		PLACE_HOLD_BEACON,
		PLACE_HOLD_BEACON_ATTACHED,
		INFILTRATE_VISION_STRUCTURE,
		INFILTRATE_ENERGY,
		INFILTRATE_STEAL_MONEY,
		INFILTRATE_VISION_UNITS,
		INFILTRATE_RESET_TIMER,
		LAST
	};
	enum { COUNT = LAST - Mouse::NUM_MOUSE_CURSORS };

	inline constexpr const char *Names[] =
	{
		"SellAllies",
		"SellSoviet",
		"SellJapan",
		"CantSellAllies",
		"CantSellSoviet",
		"CantSellJapan",
		"CantRepair",
		"RA3ChronoSwapSelect",
		"RA3ChronoSwapTeleport",
		"RA3ClearGarrison",
		"RA3CallAirstrike",
		"RA3GetCrate",
		"RA3MineOre",
		"RA3ForceMoveTo",
		"RA3ForceAttackMoveTo",
		"RA3ReverseMoveTo",
		"RA3ChargeDefenses",
		"RA3TelestratorDraw",
		"RA3PingRadar",
		"RA3EnterText",
		"RA3PlaceMpBeaconAttached",
		"RA3PlaceAssaultBeacon",
		"RA3PlaceAssaultBeaconAttached",
		"RA3PlaceHoldBeacon",
		"RA3PlaceHoldBeaconAttached",
		"RA3InfiltrateVisionStructure",
		"RA3InfiltrateEnergy",
		"RA3InfiltrateStealMoney",
		"RA3InfiltrateVisionUnits",
		"RA3InfiltrateResetTimer",
	};
	static_assert(ARRAY_SIZE(Names) == COUNT, "Incorrect array size");
	static_assert((Int)COUNT <= (Int)Mouse::MAX_MOUSE_CURSORS - (Int)Mouse::NUM_MOUSE_CURSORS, "MAX_MOUSE_CURSORS is too small");

	/// in Red Alert 3 mode, before the mouse reads its INI
	inline void add() { Mouse::addGameCursors( Names, COUNT ); }
}
