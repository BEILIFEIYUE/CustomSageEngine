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

// FILE: RA3TargetScan.h
// Desc: whom a Red Alert 3 unit finds by itself, and how far it looks. The addresses are Red Alert 3 1.12's

#pragma once

#include "Common/GameType.h"

class AttackPriorityInfo;
class Object;
class PartitionFilter;
class PolygonTrigger;

namespace RA3TargetScan
{

/// Red Alert 3's (and Uprising's) rules. FALSE: Command & Conquer 3 and Generals, whose look is AI::findClosestEnemy
Bool on();

/** The enemy a unit takes within range of it (qualifiers: AI's): by its chooser's compare list (836A80 sorts what it found by it), else the
	nearest. extra: one more filter */
Object *find( const Object *me, Real range, UnsignedInt qualifiers, PartitionFilter *extra );

/** A unit's own look (836A80): not at who has the status INSIDE_GARRISON (61) or NON_AUTOACQUIRABLE (176).
	CSE_RA3_SCAN_STATUS_OLD=1: at them too */
Object *findByItself( const Object *me, Real range, UnsignedInt qualifiers, PartitionFilter *extra );
/// a map script's priorities are nothing to that look. CSE_RA3_SCAN_PRIORITY_OLD=1: they are (AI::findClosestEnemy)
Bool ignoresPriorities();

/** 814480, the attack of an area: the highest priority, less 1 for each 80 of the way (at least 1 is left); of two alike the one that had
	more; its passengers' priorities count for a container; 0 is never attacked. CSE_RA3_AREA_PRIORITY_OLD=1: AI::findClosestEnemy */
Object *findByPriority( const Object *me, Real range, const AttackPriorityInfo &priorities, PartitionFilter *extra );

/** 814480 whole (E1): of the enemies in the area that it can attack and sees through no disguise nor hiding, that run off no map (the status
	FLEE_OFF_MAP, 54) and are not flung about: with priorities the highest, less 1 for each 80 of the way (at least 1 is left), of two alike the
	one that had more, then the one that comes first in the queries' trees; its passengers' priorities count for a container; 0 is never
	attacked. Without priorities the nearest. A man's unit takes no building but a defence or one that is manned and armed (746E80); what a
	unit does not take by itself (NOT_AUTOACQUIRABLE) is nothing to this look.
	CSE_RA3_AREA_PICK_OLD=1: by findByPriority or the nearest, the ones alike by their distance, with a unit's own rule for buildings */
Object *findInArea( const Object *me, const AttackPriorityInfo *priorities, const PolygonTrigger *area );

/// (81BD30, E2: 81BDFE) for the attack of an area, state 31: without priorities, whatever the unit's script set is.
/// CSE_RA3_AREA_PICK_OLD=1: with them
Object *findForAreaAttack( const Object *me, const AttackPriorityInfo *priorities, const PolygonTrigger *area );

/// 7F75F0 (E1), who is a foe to be looked at: alive, on the map, not flung about (6F4620), no UNATTACKABLE (55), no HORDE (106), an enemy; and in the
/// trees its query goes through (7F75B0): those of the player's enemies and nobody's (6FCE50: a mine, one of a team with relations of its own)
Bool isFoe( const Object *me, const Object *other );

/// how far it looks (factors: AI's AI_VISIONFACTOR_*): in a container its longest weapon range; asleep 0
Real vision( const Object *obj, Int factors );

}
