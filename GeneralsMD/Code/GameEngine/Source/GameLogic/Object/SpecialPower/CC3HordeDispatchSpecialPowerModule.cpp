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

// CC3HordeDispatchSpecialPowerModule.cpp -- Command & Conquer 3 / Kane's Wrath SAGE 2.0 derived squad power dispatch

#include "PreRTS.h"

#include "GameLogic/Module/CC3HordeDispatchSpecialPowerModule.h"
#include "GameLogic/Module/RA3HordeContain.h"

//-------------------------------------------------------------------------------------------------
CC3HordeDispatchSpecialPowerModule::CC3HordeDispatchSpecialPowerModule( Thing *thing, const ModuleData *moduleData )
	: RA3HordeDispatchSpecialPower( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeDispatchSpecialPowerModule::~CC3HordeDispatchSpecialPowerModule()
{
}

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPowerModule::doSpecialPower( UnsignedInt commandOptions )
{
	if (RA3HordeContain::of( getObject() ) == nullptr)
		return;
	RA3SpecialPowerModule::doSpecialPower( commandOptions );
	CC3KWBodyFilterExtensions::dispatchPowerToHordeMembers(
		getObject(), getSpecialPowerTemplate(),
		getCC3HordeDispatchSpecialPowerModuleData()->m_maxMembersToDispatchTo, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPowerModule::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (obj == nullptr || RA3HordeContain::of( getObject() ) == nullptr)
		return;
	CC3KWBodyFilterExtensions::dispatchPowerAtObjectToHordeMembers(
		getObject(), getSpecialPowerTemplate(), obj,
		getCC3HordeDispatchSpecialPowerModuleData()->m_maxMembersToDispatchTo, commandOptions );
	RA3SpecialPowerModule::doSpecialPowerAtObject( obj, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPowerModule::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if (loc == nullptr || RA3HordeContain::of( getObject() ) == nullptr)
		return;
	const Coord3D at = *loc;
	RA3SpecialPowerModule::doSpecialPowerAtLocation( &at, angle, commandOptions );
	CC3KWBodyFilterExtensions::dispatchPowerAtLocationToHordeMembers(
		getObject(), getSpecialPowerTemplate(), &at, angle,
		getCC3HordeDispatchSpecialPowerModuleData()->m_maxMembersToDispatchTo, commandOptions );
}
