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

// RA3HordeDispatchSpecialPower.cpp -- SAGE 2.0 HordeDispatchSpecialPower

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3HordeDispatchSpecialPower.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
void RA3HordeDispatchSpecialPowerModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialPowerModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "MaxMembersToDispatchTo", INI::parseUnsignedInt, nullptr, offsetof( RA3HordeDispatchSpecialPowerModuleData, m_maxMembersToDispatchTo ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3HordeDispatchSpecialPower::RA3HordeDispatchSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3HordeDispatchSpecialPower::~RA3HordeDispatchSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
std::vector<std::pair<Object *, RA3SpecialPowerModule *> > RA3HordeDispatchSpecialPower::members() const
{
	std::vector<std::pair<Object *, RA3SpecialPowerModule *> > out;
	const RA3HordeContain *squad = RA3HordeContain::of( getObject() );
	for (Int i = 0; squad != nullptr && i < squad->getMemberCount(); ++i)
		if (Object *member = TheGameLogic->findObjectByID( squad->getMember( i ) ))
			if (RA3SpecialPowerModule *m = RA3ObjectExtension::specialPowerModule( member, getSpecialPowerTemplate() ))
				out.push_back( std::make_pair( member, m ) );
	return out;
}

//-------------------------------------------------------------------------------------------------
void RA3HordeDispatchSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	if (RA3HordeContain::of( getObject() ) == nullptr)
		return;
	RA3SpecialPowerModule::doSpecialPower( commandOptions );
	for (const auto &m : members())
		m.second->doSpecialPower( commandOptions );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeDispatchSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (obj == nullptr || RA3HordeContain::of( getObject() ) == nullptr)
		return;
	for (const auto &m : members())
		m.second->doSpecialPowerAtObject( obj, commandOptions );
	RA3SpecialPowerModule::doSpecialPowerAtObject( obj, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeDispatchSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if (loc == nullptr || RA3HordeContain::of( getObject() ) == nullptr)
		return;
	const Coord3D at = *loc;
	RA3SpecialPowerModule::doSpecialPowerAtLocation( &at, angle, commandOptions );
	const Coord3D from = *getObject()->getPosition();
	for (const auto &m : members())
	{
		Coord3D own = *m.first->getPosition();
		own.x += at.x - from.x;
		own.y += at.y - from.y;
		own.z += at.z - from.z;
		m.second->doSpecialPowerAtLocation( &own, angle, commandOptions );
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3HordeDispatchSpecialPower::isReady() const
{
	for (const auto &m : members())
		if (m.second->isReady())
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3HordeDispatchSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeDispatchSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeDispatchSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
