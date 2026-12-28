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
// RA3HordeDispatchSpecialPower.h -- SAGE 2.0 HordeDispatchSpecialPower
// (CC3 1.9: 0x630C7A / 0x640F57 / 0x630B68, ready when one member is: 0x5FD302).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"

//-------------------------------------------------------------------------------------------------
class RA3HordeDispatchSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	UnsignedInt m_maxMembersToDispatchTo = CC3KWBodyFilterExtensions::kDefaultMaxMembersToDispatchTo;

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3HordeDispatchSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3HordeDispatchSpecialPower, "RA3HordeDispatchSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3HordeDispatchSpecialPower, RA3HordeDispatchSpecialPowerModuleData )

public:
	RA3HordeDispatchSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;
	virtual Bool isReady() const override;

protected:
	std::vector<std::pair<Object *, RA3SpecialPowerModule *> > members() const;
};
