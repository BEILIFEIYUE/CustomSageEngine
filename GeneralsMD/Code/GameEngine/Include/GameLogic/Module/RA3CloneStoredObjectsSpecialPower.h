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

// RA3CloneStoredObjectsSpecialPower.h -- copies of what is stored, for a while (CloneStoredObjectsSpecialPowerUpdate; Red Alert 3
// 1.12: 7C75F0, 795130: none of its units has it; the same in Command & Conquer 3 1.9: 640C22, 640A67: Nod's decoy army)
// One more of each thing its object's StoreObjectsSpecialPower has stored, on the user's team, round the place as
// RA3TeleportToCasterSpecialPower puts them: CLONED, with the upgrades of the one it is made after, no buttons
// (EmptyCommandSet) and TriggerAttributeModifierOnClones (a squad's members too). TargetFX on each, TriggerFX at the place.
// All of them die ClonedObjectLifetime later, or with their maker.
// (Not here: how the new ones are faded in: 46D18B, 472FF4, not looked at)

#pragma once

#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"

#include <vector>

class SageFXList;

//-------------------------------------------------------------------------------------------------
class RA3CloneStoredObjectsSpecialPowerModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	Real m_minRadius = 0.0f;	///< MinDestinationRadius
	Real m_maxRadius = 0.0f;	///< MaxDestinationRadius
	Real m_lifetime = 0.0f;	///< ClonedObjectLifetime, seconds
	AsciiString m_modifier;	///< TriggerAttributeModifierOnClones
	const SageFXList *m_triggerFX = nullptr;
	const SageFXList *m_targetFX = nullptr;

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3CloneStoredObjectsSpecialPower : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CloneStoredObjectsSpecialPower, "RA3CloneStoredObjectsSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3CloneStoredObjectsSpecialPower, RA3CloneStoredObjectsSpecialPowerModuleData )

public:
	RA3CloneStoredObjectsSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	/// (its DisabledTypesToProcess: USER_PARALYZED EMP HELD PARALYZED UNDERPOWERED TEMPORARILY_BUSY)
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }

protected:
	virtual void onTriggered( Object *target, const Coord3D &at ) override;
	/// (its vtable's +232) what its object's StoreObjectsSpecialPower has stored, and that one emptied; FALSE: nothing
	virtual Bool takeStored( std::vector<ObjectID> &out );

private:
	void clone( Object *what, const Coord3D &at, Real startAngle );
	void endClones();

	std::vector<ObjectID> m_clones;	///< (a squad's members too)
	UnsignedInt m_madeAt = 0;	///< 0: none
	UnsignedInt m_endsAt = 0;
};
