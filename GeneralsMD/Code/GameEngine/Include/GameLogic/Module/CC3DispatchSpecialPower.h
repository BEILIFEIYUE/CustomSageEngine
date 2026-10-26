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
// CC3DispatchSpecialPower.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.3.10): powers that use other
// powers (the games' SpecialPowerDispatchSpecialPower and HordeDispatchSpecialPower).
//
// CC3DispatchSpecialPower: a special power (its reload, its readiness: SpecialPowerModule) that, when it is used, uses
// each power of its list on the object itself, at the same target (a unit, a place, or none).
//
//   Behavior = CC3DispatchSpecialPower ModuleTag_CC3Dispatch1
//     SpecialPowerTemplate = CC3_SpecialPowerJumpJetDispatch
//     UpdateModuleStartsAttack = No
//     StartsReady = Yes
//     Power = CC3_SpecialPowerJumpJetHordeTrigger    ; the squad jumps
//     Power = CC3_SpecialPowerTriggerJumpJets        ; so do its members (below)
//   End
//
// CC3HordeDispatchSpecialPower (on an infantry squad, CC3Horde.h): when it is used, each member of the squad uses its
// own power of the same name; at a place, each at its own place there (its place in the squad's formation, turned the
// way the squad goes to it); at a unit or none, as given.
//
//   Behavior = CC3HordeDispatchSpecialPower ModuleTag_CC3Dispatch2
//     SpecialPowerTemplate = CC3_SpecialPowerTriggerJumpJets
//     UpdateModuleStartsAttack = No
//     StartsReady = Yes
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/SpecialPowerModule.h"

#include <vector>

class SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class CC3DispatchSpecialPowerModuleData : public SpecialPowerModuleData
{
public:
	std::vector<const SpecialPowerTemplate *> m_powers;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parsePower(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class CC3DispatchSpecialPower : public SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3DispatchSpecialPower, "CC3DispatchSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3DispatchSpecialPower, CC3DispatchSpecialPowerModuleData )

public:
	CC3DispatchSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;
};

//-------------------------------------------------------------------------------------------------
class CC3HordeDispatchSpecialPower : public SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3HordeDispatchSpecialPower, "CC3HordeDispatchSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO( CC3HordeDispatchSpecialPower )

public:
	CC3HordeDispatchSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;
};
