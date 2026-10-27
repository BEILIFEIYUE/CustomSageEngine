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
// each power of its list on the object itself, at the same target (a unit, a place, or none). (1.3.17c1) Each one that
// takes that target: what its template's TargetType takes (after the name: OBJECT, LOCATION, OBJECT_OR_LOCATION or NONE;
// none given: any), and at a unit, the one its PowerFilter takes (its template's ObjectFilter): the Orca's sensor pod on
// the ground or stuck on a unit, the saboteur's booby trap for a building, a tech building, a bridge, a husk.
//
//   Behavior = CC3DispatchSpecialPower ModuleTag_CC3Dispatch1
//     SpecialPowerTemplate = CC3_SpecialPowerJumpJetDispatch
//     UpdateModuleStartsAttack = No
//     StartsReady = Yes
//     Power = CC3_SpecialPowerJumpJetHordeTrigger LOCATION              ; the squad jumps
//     Power = CC3_SpecialPowerTriggerJumpJets OBJECT_OR_LOCATION        ; so do its members (below)
//   End
//
//   Behavior = CC3DispatchSpecialPower ModuleTag_CC3Dispatch1
//     SpecialPowerTemplate = CC3_SpecialPower_PlaceBoobyTrapDispatch
//     ...
//     Power = CC3_SpecialPower_PlaceBoobyTrapAtBuilding OBJECT
//     PowerFilter = NONE +GARRISON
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
#include "GameLogic/WeaponEffect.h"

#include <vector>

class SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class CC3DispatchSpecialPowerModuleData : public SpecialPowerModuleData
{
public:
	/// (1.3.17c1) one power of its list: the targets it takes (TARGETS_*; 0: any) and, at a unit, which (its filter)
	enum { TARGETS_OBJECT = 1, TARGETS_LOCATION = 2, TARGETS_NONE = 4 };
	struct Power
	{
		const SpecialPowerTemplate *power = nullptr;
		UnsignedInt targets = 0;
		WeaponObjectFilter filter;

		/// whether it is used at that unit (by `user`), at a place (atPlace), or with no target
		Bool takes(const Object *target, Bool atPlace, const Object *user) const;
	};
	std::vector<Power> m_powers;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parsePower(INI *ini, void *instance, void *store, const void *userData);
	static void parsePowerFilter(INI *ini, void *instance, void *store, const void *userData);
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
