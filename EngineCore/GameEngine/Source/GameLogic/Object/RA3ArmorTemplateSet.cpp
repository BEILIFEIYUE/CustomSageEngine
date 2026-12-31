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
// RA3ArmorTemplateSet.cpp -- Standalone 1:1 Red Alert 3 / Uprising ArmorSet.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3ArmorTemplateSet.h"

#include "Common/BitFlagsIO.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/RA3PropBody.h"
#include "GameLogic/Object.h"

template<>
const char *const RA3ArmorSetFlags::s_bitNameList[] =
{
	"INVALID",
	"VETERAN",
	"ELITE",
	"HERO",
	"PLAYER_UPGRADE",
	"WEAK_VERSUS_BASEDEFENSES",
	"ALTERNATE_FORMATION",
	"MOUNTED",
	"PLAYER_UPGRADE_2",
	"PLAYER_UPGRADE_3",
	"UNBESIEGEABLE",
	"AS_TOWER",
	"AIRBORNE",
	"SECONDARY_DAMAGE",
	"SHRINK_EFFECT",
	"IN_SPIDER_HOLE",
	"UNUSED_05",
	"UNUSED_06",
	"UNUSED_07",
	"UNUSED_08",
	"UNUSED_09",
	"UNUSED_10",
	"SHIELDBODY_ENABLED",

	nullptr
};
static_assert(ARRAY_SIZE(RA3ArmorSetFlags::s_bitNameList) == RA3ArmorSetFlags::NumBits + 1, "Incorrect RA3ArmorSetFlags bitNameList size");

//-------------------------------------------------------------------------------------------------
Int RA3ArmorTemplateSet::flagFromName(const char *name)
{
	if (!name || !name[0])
		return -1;
	return RA3ArmorSetFlags::getSingleBitFromName(name);
}

//-------------------------------------------------------------------------------------------------
void RA3ArmorTemplateSet::setObjectFlag(Object *obj, RA3ArmorSetType flag, Bool on)
{
	if (!obj || (Int)flag <= (Int)RA3_ARMORSET_INVALID || (Int)flag >= (Int)RA3_ARMORSET_COUNT)
		return;
	BodyModuleInterface *body = obj->getBodyModule();
	if (!body)
		return;
	if (RA3ActiveBody *ab = dynamic_cast<RA3ActiveBody *>(body))
		ab->setRA3ArmorSetFlag(flag, on);
	else if (RA3PropBody *pb = dynamic_cast<RA3PropBody *>(body))
		pb->setRA3ArmorSetFlag(flag, on);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ArmorTemplateSet::testObjectFlag(const Object *obj, RA3ArmorSetType flag)
{
	if (!obj || (Int)flag <= (Int)RA3_ARMORSET_INVALID || (Int)flag >= (Int)RA3_ARMORSET_COUNT)
		return FALSE;
	const BodyModuleInterface *body = obj->getBodyModule();
	if (!body)
		return FALSE;
	if (const RA3ActiveBody *ab = dynamic_cast<const RA3ActiveBody *>(body))
		return ab->testRA3ArmorSetFlag(flag);
	if (const RA3PropBody *pb = dynamic_cast<const RA3PropBody *>(body))
		return pb->testRA3ArmorSetFlag(flag);
	return FALSE;
}
