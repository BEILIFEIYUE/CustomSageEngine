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

// CC3HordeDispatchSpecialPowerModule.h -- Command & Conquer 3: a squad's power its members use
// (HordeDispatchSpecialPower; 1.9: 630C7A / 640F57 / 630B68, ready when one member is: 5FD302).
// At a place: the squad's goes off, then each member's as far from the place as the member is from the squad; at an
// object: the members' first, then the squad's; with no target: the squad's first.
// (Not here: 640F57 takes the farthest of the objects the members' modules recorded for the squad's own; who records them
// is not known yet, so the squad's own goes off at the target.)

#pragma once

#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"

//-------------------------------------------------------------------------------------------------
class CC3HordeDispatchSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	UnsignedInt m_maxMembersToDispatchTo = CC3KWBodyFilterExtensions::kDefaultMaxMembersToDispatchTo;

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class CC3HordeDispatchSpecialPowerModule : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3HordeDispatchSpecialPowerModule, "CC3HordeDispatchSpecialPowerModule" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3HordeDispatchSpecialPowerModule, CC3HordeDispatchSpecialPowerModuleData )

public:
	CC3HordeDispatchSpecialPowerModule( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;
	virtual Bool isReady() const override;

private:
	/// the members that have a module of this power, with it
	std::vector<std::pair<Object *, RA3SpecialPowerModule *> > members() const;
};
