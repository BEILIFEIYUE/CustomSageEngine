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

// CC3HordeDispatchSpecialPowerModule.cpp -- Command & Conquer 3: a squad's power its members use

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/CC3HordeDispatchSpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPowerModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialPowerModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "MaxMembersToDispatchTo", INI::parseUnsignedInt, nullptr, offsetof( CC3HordeDispatchSpecialPowerModuleData, m_maxMembersToDispatchTo ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
CC3HordeDispatchSpecialPowerModule::CC3HordeDispatchSpecialPowerModule( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeDispatchSpecialPowerModule::~CC3HordeDispatchSpecialPowerModule()
{
}

//-------------------------------------------------------------------------------------------------
std::vector<std::pair<Object *, RA3SpecialPowerModule *> > CC3HordeDispatchSpecialPowerModule::members() const
{
	std::vector<std::pair<Object *, RA3SpecialPowerModule *> > out;
	const CC3HordeContain *squad = CC3HordeContain::of( getObject() );
	for (Int i = 0; squad != nullptr && i < squad->getMemberCount(); ++i)
		if (Object *member = TheGameLogic->findObjectByID( squad->getMember( i ) ))
			if (RA3SpecialPowerModule *m = RA3ObjectExtension::specialPowerModule( member, getSpecialPowerTemplate() ))
				out.push_back( std::make_pair( member, m ) );
	return out;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPowerModule::doSpecialPower( UnsignedInt commandOptions )
{
	if (CC3HordeContain::of( getObject() ) == nullptr)
		return;
	RA3SpecialPowerModule::doSpecialPower( commandOptions );
	CC3KWBodyFilterExtensions::dispatchPowerToHordeMembers(
		getObject(), getSpecialPowerTemplate(),
		getCC3HordeDispatchSpecialPowerModuleData()->m_maxMembersToDispatchTo, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPowerModule::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (obj == nullptr || CC3HordeContain::of( getObject() ) == nullptr)
		return;
	CC3KWBodyFilterExtensions::dispatchPowerAtObjectToHordeMembers(
		getObject(), getSpecialPowerTemplate(), obj,
		getCC3HordeDispatchSpecialPowerModuleData()->m_maxMembersToDispatchTo, commandOptions );
	RA3SpecialPowerModule::doSpecialPowerAtObject( obj, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPowerModule::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if (loc == nullptr || CC3HordeContain::of( getObject() ) == nullptr)
		return;
	const Coord3D at = *loc;
	RA3SpecialPowerModule::doSpecialPowerAtLocation( &at, angle, commandOptions );
	CC3KWBodyFilterExtensions::dispatchPowerAtLocationToHordeMembers(
		getObject(), getSpecialPowerTemplate(), &at, angle,
		getCC3HordeDispatchSpecialPowerModuleData()->m_maxMembersToDispatchTo, commandOptions );
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeDispatchSpecialPowerModule::isReady() const
{
	for (const auto &m : members())
		if (m.second->isReady())
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPowerModule::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPowerModule::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPowerModule::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
