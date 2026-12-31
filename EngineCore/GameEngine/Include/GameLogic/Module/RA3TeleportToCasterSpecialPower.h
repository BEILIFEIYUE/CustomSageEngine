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

// RA3TeleportToCasterSpecialPower.h -- a teleport (TeleportToCasterSpecialPower; Red Alert 3 1.12: 7CAE30, 7A8070; the
// same in Command & Conquer 3 1.9: 660922, 6606EA). No unit of Red Alert 3's has it; Command & Conquer 3's Mastermind does.
// What a StoreObjectsSpecialPower of the same object has stored goes to the place: each to a free spot between
// MinDestinationRadius and MaxDestinationRadius of it, the n-th looking from n / count of the circle on, turned away from
// the middle; with no free spot, to the place itself. TriggerFX where each was and where it is, TargetFX at the place.
// With KillObjectsIfPlacedInBadSpot, one with no free spot or on a cliff, in water or on a cell nothing can be on dies.
// (Not here: with nothing stored and RequireStoredObjects off, those within Radius of the place come to its user, not written:
// the Mastermind's Radius is 0, so there is never one; units that fly are tested against another map of the terrain, its
// slot 25: the one power's filter takes no aircraft.)

#pragma once

#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"

#include <vector>

class SageFXList;

//-------------------------------------------------------------------------------------------------
class RA3TeleportToCasterSpecialPowerModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	Real m_minRadius = 0.0f;
	Real m_maxRadius = 0.0f;
	const SageFXList *m_triggerFX = nullptr;
	const SageFXList *m_targetFX = nullptr;
	Bool m_killInBadSpot = FALSE;

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3TeleportToCasterSpecialPower : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TeleportToCasterSpecialPower, "RA3TeleportToCasterSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TeleportToCasterSpecialPower, RA3TeleportToCasterSpecialPowerModuleData )

public:
	RA3TeleportToCasterSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

protected:
	virtual void onTriggered( Object *target, const Coord3D &at ) override;
	/// (its vtable's +236) what its object's StoreObjectsSpecialPower has stored, and that one emptied; FALSE: nothing
	virtual Bool takeStored( std::vector<ObjectID> &out );

private:
	/// (6606EA)
	void teleport( const std::vector<ObjectID> &who, const Coord3D &at );
};
