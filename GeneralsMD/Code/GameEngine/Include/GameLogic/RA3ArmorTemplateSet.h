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
// RA3ArmorTemplateSet.h -- Standalone 1:1 Red Alert 3 / Uprising ArmorSet
// condition flags and ArmorTemplateSet (completely decoupled from Zero Hour
// ArmorSet.h).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/BitFlags.h"
#include "Common/GameType.h"
#include "Common/SparseMatchFinder.h"

#include <vector>

class Object;
class RA3ArmorTemplate;

enum RA3ArmorSetType CPP_11(: Int)
{
	RA3_ARMORSET_INVALID = 0,
	RA3_ARMORSET_VETERAN = 1,
	RA3_ARMORSET_ELITE = 2,
	RA3_ARMORSET_HERO = 3,
	RA3_ARMORSET_PLAYER_UPGRADE = 4,
	RA3_ARMORSET_WEAK_VERSUS_BASEDEFENSES = 5,
	RA3_ARMORSET_ALTERNATE_FORMATION = 6,
	RA3_ARMORSET_MOUNTED = 7,
	RA3_ARMORSET_PLAYER_UPGRADE_2 = 8,
	RA3_ARMORSET_PLAYER_UPGRADE_3 = 9,
	RA3_ARMORSET_UNBESIEGEABLE = 10,
	RA3_ARMORSET_AS_TOWER = 11,
	RA3_ARMORSET_AIRBORNE = 12,
	RA3_ARMORSET_SECONDARY_DAMAGE = 13,
	RA3_ARMORSET_SHRINK_EFFECT = 14,
	RA3_ARMORSET_IN_SPIDER_HOLE = 15,
	RA3_ARMORSET_UNUSED_05 = 16,
	RA3_ARMORSET_UNUSED_06 = 17,
	RA3_ARMORSET_UNUSED_07 = 18,
	RA3_ARMORSET_UNUSED_08 = 19,
	RA3_ARMORSET_UNUSED_09 = 20,
	RA3_ARMORSET_UNUSED_10 = 21,
	RA3_ARMORSET_SHIELDBODY_ENABLED = 22,

	RA3_ARMORSET_COUNT
};

typedef BitFlags<RA3_ARMORSET_COUNT, struct RA3ArmorSetFlagsTag> RA3ArmorSetFlags;

class RA3ArmorTemplateSet
{
public:
	RA3ArmorTemplateSet()
	{
		clear();
	}

	void clear()
	{
		m_types.clear();
		m_template = nullptr;
		m_damageFX = 0;
	}

	void setConditions(const RA3ArmorSetFlags &flags) { m_types = flags; }
	void setConditionBit(RA3ArmorSetType bit, Bool on = TRUE) { m_types.set((Int)bit, on ? 1 : 0); }
	void setArmorTemplate(const RA3ArmorTemplate *tmpl) { m_template = tmpl; }
	void setDamageFX(UnsignedInt fxInstanceId) { m_damageFX = fxInstanceId; }

	const RA3ArmorTemplate *getArmorTemplate() const { return m_template; }
	UnsignedInt getDamageFX() const { return m_damageFX; }

	Int getConditionsYesCount() const { return 1; }
	const RA3ArmorSetFlags &getNthConditionsYes(Int /*i*/) const { return m_types; }
#if defined(RTS_DEBUG)
	inline AsciiString getDescription() const { return "RA3ArmorTemplateSet"; }
#endif

	/// Resolves an RA3 ArmorSet condition name ("PLAYER_UPGRADE", "IN_SPIDER_HOLE", etc.) -> RA3ArmorSetType, or -1
	static Int flagFromName(const char *name);
	/// Sets or clears an RA3ArmorSetType flag on an Object's RA3 body (RA3ActiveBody / RA3PropBody)
	static void setObjectFlag(Object *obj, RA3ArmorSetType flag, Bool on);
	static Bool testObjectFlag(const Object *obj, RA3ArmorSetType flag);

private:
	RA3ArmorSetFlags m_types;
	const RA3ArmorTemplate *m_template;
	UnsignedInt m_damageFX;
};

typedef std::vector<RA3ArmorTemplateSet> RA3ArmorTemplateSetVector;
typedef SparseMatchFinder<RA3ArmorTemplateSet, RA3ArmorSetFlags, SparseMatchFinderFlags_NoCopy> RA3ArmorTemplateSetFinder;
