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
// CC3TransportPowers.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.3.16): the transport powers.
//
// CC3CreateAndEnterSpecialPower (the games' CreateAndEnterObjectSpecialPower): an OCLSpecialPower whose user, once the
// object is made, gets into it: GDI infantry digging in (the foxhole made at the target, CREATE_AT_LOCATION), a unit
// calling for a transport (an Ox made 300 above itself, CREATE_ABOVE_LOCATION: it comes down for it). A squad gets in with
// its members (CC3Horde.h).
//
//   Behavior = CC3CreateAndEnterSpecialPower ModuleTag_CC3CreateAndEnter1
//     SpecialPowerTemplate = CC3_SpecialPowerInfantryDigIn
//     OCL = CC3OCL_OCL_GDIInfantryDigIn
//     CreateLocation = CREATE_AT_LOCATION
//     StartsReady = Yes
//   End
//
// CC3MoveAndEvacuateSpecialPower (MoveToPositionAndEvacuateSpecialPower): to the target, then everyone out (the engine's
// move and evacuate; a transport helicopter lands first: JetAIUpdate's RA3TransportHelicopter).
//
//   Behavior = CC3MoveAndEvacuateSpecialPower ModuleTag_CC3MoveAndEvacuate
//     SpecialPowerTemplate = CC3_SpecialPowerMoveToPositionAndEvacuate
//     StartsReady = Yes
//   End
//
// CC3FlyOffAfterUnloadUpdate (a TransportHelicopterAIUpdate's FlyOffMapOnUnload: the Ox called for): once it has carried
// someone and is empty again, it flies to the nearest edge of the map and is gone.
//
//   Behavior = CC3FlyOffAfterUnloadUpdate ModuleTag_CC3FlyOff
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/Geometry.h"
#include "GameLogic/Module/OCLSpecialPower.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class CC3CreateAndEnterSpecialPower : public OCLSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3CreateAndEnterSpecialPower, "CC3CreateAndEnterSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3CreateAndEnterSpecialPower, OCLSpecialPowerModuleData )

public:
	CC3CreateAndEnterSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;

private:
	void createAndEnter( const Coord3D &target, Real angle, UnsignedInt commandOptions );
};

//-------------------------------------------------------------------------------------------------
class CC3MoveAndEvacuateSpecialPower : public SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3MoveAndEvacuateSpecialPower, "CC3MoveAndEvacuateSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO( CC3MoveAndEvacuateSpecialPower )

public:
	CC3MoveAndEvacuateSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
};

//-------------------------------------------------------------------------------------------------
class CC3FlyOffAfterUnloadUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3FlyOffAfterUnloadUpdate, "CC3FlyOffAfterUnloadUpdate" )
	MAKE_STANDARD_MODULE_MACRO( CC3FlyOffAfterUnloadUpdate )

public:
	CC3FlyOffAfterUnloadUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;

private:
	Bool m_carried;      ///< it has had someone inside
	Bool m_leaving;      ///< on its way off the map
	Coord3D m_edge;      ///< where it leaves
};
