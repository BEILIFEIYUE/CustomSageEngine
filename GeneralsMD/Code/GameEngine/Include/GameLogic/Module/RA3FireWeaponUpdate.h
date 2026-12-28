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
// RA3FireWeaponUpdate.h -- Red Alert 3's FireWeaponUpdate (1:1 module per XML <FireWeaponUpdate>,
// holding all <FireWeaponNugget> entries in a single module instance, matching retail 0x00788A80).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3FireWeaponUpdateModuleData : public UpdateModuleData
{
public:
	struct Nugget
	{
		AsciiString weaponName;
		UnsignedInt initialDelay = 0;       ///< logic frames
		UnsignedInt initialDelayR4 = ~0u;   ///< rules 4 truncated frames (~0u: not given)
		UnsignedInt interval = 2;           ///< logic frames
		Bool oneShot = FALSE;
	};

	std::vector<Nugget> m_nuggets;
	// Legacy single-nugget fallback fields for standalone INI snippets
	AsciiString m_weaponName;
	UnsignedInt m_initialDelay;
	UnsignedInt m_initialDelayR4 = ~0u;
	UnsignedInt m_interval;
	Bool m_oneShot;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;
	DisabledMaskType m_activeWhenDisabled;
	Bool m_aliveOnly = FALSE;		///< a dead one fires no more; else it goes on till it is taken away

	RA3FireWeaponUpdateModuleData() : m_initialDelay(0), m_interval(2), m_oneShot(FALSE), m_activeWhenDisabled(DISABLEDMASK_NONE) {}

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3FireWeaponUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3FireWeaponUpdate, "RA3FireWeaponUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3FireWeaponUpdate, RA3FireWeaponUpdateModuleData )

public:
	RA3FireWeaponUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return getRA3FireWeaponUpdateModuleData()->m_activeWhenDisabled; }

	/// (7CFCF7, E2) that object's first one shoots at that target from now on, its delays from now too; not when it has one already
	static void aimAt( Object *obj, ObjectID target );
	/// (5F8424, CC3 E2) TiberiumFieldBehavior toggles its crystals' FireWeaponUpdate off while no DamageFilter target is near
	static void setFieldActive( Object *obj, Bool active );

private:
	ObjectID m_target = INVALID_ID;		///< +64 (73C780, 7AA700): while it is there the shots go at it, not at the object's own place
	Bool m_fieldActive = TRUE;
	std::vector<UnsignedInt> m_nextFireFrames;
	std::vector<Bool> m_fired;
};
