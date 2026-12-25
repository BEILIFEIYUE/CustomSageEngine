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

namespace RA3TargetScan
{

/// Red Alert 3's (and Uprising's) rules. FALSE: Command & Conquer 3 and Generals, whose look is AI::findClosestEnemy
Bool on();

/** The enemy a unit takes within range of it (qualifiers: AI's): by its chooser's compare list (836A80 sorts what it found by it), else the
	nearest. extra: one more filter */
Object *find( const Object *me, Real range, UnsignedInt qualifiers, PartitionFilter *extra );

/** A unit's own look (836A80): not at who has the status INSIDE_GARRISON (61) or NON_AUTOACQUIRABLE (176).
	GGC_RA3_SCAN_STATUS_OLD=1: at them too */
Object *findByItself( const Object *me, Real range, UnsignedInt qualifiers, PartitionFilter *extra );
/// a map script's priorities are nothing to that look. GGC_RA3_SCAN_PRIORITY_OLD=1: they are (AI::findClosestEnemy)
Bool ignoresPriorities();

/** 814480, the attack of an area: the highest priority, less 1 for each 80 of the way (at least 1 is left); of two alike the one that had
	more; its passengers' priorities count for a container; 0 is never attacked. GGC_RA3_AREA_PRIORITY_OLD=1: AI::findClosestEnemy */
Object *findByPriority( const Object *me, Real range, const AttackPriorityInfo &priorities, PartitionFilter *extra );

/** 814480 whole: by findByPriority, or without priorities the nearest; never one that runs off the map (the status FLEE_OFF_MAP, 54).
	GGC_RA3_AREA_FLEEING_OLD=1: that one too. GGC_RA3_AREA_CLOSEST_OLD=1: without priorities find */
Object *findInArea( const Object *me, const AttackPriorityInfo *priorities, PartitionFilter *area );

/// how far it looks (factors: AI's AI_VISIONFACTOR_*): in a container its longest weapon range; asleep 0
Real vision( const Object *obj, Int factors );

}
