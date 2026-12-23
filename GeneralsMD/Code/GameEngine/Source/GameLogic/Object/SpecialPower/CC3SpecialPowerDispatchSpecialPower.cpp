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

// CC3SpecialPowerDispatchSpecialPower.cpp -- Command & Conquer 3: a power that uses others of its object

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/Module/CC3SpecialPowerDispatchSpecialPower.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
CC3SpecialPowerDispatchSpecialPower::CC3SpecialPowerDispatchSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3SpecialPowerDispatchSpecialPower::~CC3SpecialPowerDispatchSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
void CC3SpecialPowerDispatchSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	for (const RA3SpecialPowerTemplate *p : getCC3SpecialPowerDispatchSpecialPowerModuleData()->m_powers)
	{
		if (p->getRA3TargetType() != RA3_SPTARGET_NONE)
			continue;
		RA3SpecialPowerModule *m = RA3ObjectExtension::specialPowerModule( getObject(), p );
		if (m != nullptr && m != this && ra3TargetValid( getObject(), p, nullptr, nullptr, nullptr ))
			m->doSpecialPower( commandOptions );
	}
}

//-------------------------------------------------------------------------------------------------
void CC3SpecialPowerDispatchSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (obj == nullptr)
		return;
	for (const RA3SpecialPowerTemplate *p : getCC3SpecialPowerDispatchSpecialPowerModuleData()->m_powers)
	{
		if (p->getRA3TargetType() != RA3_SPTARGET_OBJECT && p->getRA3TargetType() != RA3_SPTARGET_OBJECT_OR_LOCATION)
			continue;
		RA3SpecialPowerModule *m = RA3ObjectExtension::specialPowerModule( getObject(), p );
		if (m != nullptr && m != this && ra3TargetValid( getObject(), p, nullptr, obj, nullptr ))
			m->doSpecialPowerAtObject( obj, commandOptions );
	}
}

//-------------------------------------------------------------------------------------------------
void CC3SpecialPowerDispatchSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if (loc == nullptr)
		return;
	const Coord3D at = *loc;
	for (const RA3SpecialPowerTemplate *p : getCC3SpecialPowerDispatchSpecialPowerModuleData()->m_powers)
	{
		if (p->getRA3TargetType() != RA3_SPTARGET_LOCATION && p->getRA3TargetType() != RA3_SPTARGET_OBJECT_OR_LOCATION)
			continue;
		RA3SpecialPowerModule *m = RA3ObjectExtension::specialPowerModule( getObject(), p );
		if (m != nullptr && m != this && ra3TargetValid( getObject(), p, &at, nullptr, nullptr ))
			m->doSpecialPowerAtLocation( &at, angle, commandOptions );
	}
}

//-------------------------------------------------------------------------------------------------
/** a power of the list the object has no module for ends the search: not ready */
//-------------------------------------------------------------------------------------------------
Bool CC3SpecialPowerDispatchSpecialPower::isReady() const
{
	for (const RA3SpecialPowerTemplate *p : getCC3SpecialPowerDispatchSpecialPowerModuleData()->m_powers)
	{
		const RA3SpecialPowerModule *m = RA3ObjectExtension::specialPowerModule( getObject(), p );
		if (m == nullptr || m == this)
			return FALSE;
		if (m->isReady())
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Real CC3SpecialPowerDispatchSpecialPower::getPercentReady() const
{
	Real least = RA3SpecialPowerModule::getPercentReady();
	for (const RA3SpecialPowerTemplate *p : getCC3SpecialPowerDispatchSpecialPowerModuleData()->m_powers)
	{
		const RA3SpecialPowerModule *m = RA3ObjectExtension::specialPowerModule( getObject(), p );
		if (m == nullptr || m == this)
			break;
		least = min( least, m->getPercentReady() );
	}
	return least;
}

//-------------------------------------------------------------------------------------------------
void CC3SpecialPowerDispatchSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void CC3SpecialPowerDispatchSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void CC3SpecialPowerDispatchSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
