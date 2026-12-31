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

// RA3SpecialPowerDispatchSpecialPower.cpp -- SAGE 2.0 SpecialPowerDispatchSpecialPower

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3SpecialPowerDispatchSpecialPower.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerDispatchSpecialPowerModuleData::parsePower( INI *ini, void *, void *store, const void * )
{
	const char *name = ini->getNextToken();
	// Drain optional legacy target-kind token on the same line if present
	while (ini->getNextTokenOrNull() != nullptr)
		;
	if (TheRA3SpecialPowerStore != nullptr && name != nullptr)
	{
		if (const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore->findSpecialPowerTemplate( name ))
			static_cast<std::vector<const RA3SpecialPowerTemplate *> *>( store )->push_back( sp );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerDispatchSpecialPowerModuleData::parsePowerFilterIgnore( INI *ini, void *, void *, const void * )
{
	// Filter lives on RA3SpecialPowerTemplate in SAGE 2.0; drain tokens if present in INI text
	while (ini->getNextTokenOrNull() != nullptr)
		;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerDispatchSpecialPowerModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialPowerModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "Power",                      RA3SpecialPowerDispatchSpecialPowerModuleData::parsePower,             nullptr, offsetof( RA3SpecialPowerDispatchSpecialPowerModuleData, m_powers ) },
		{ "PowerFilter",                RA3SpecialPowerDispatchSpecialPowerModuleData::parsePowerFilterIgnore, nullptr, 0 },
		{ "RequireAllPowersToFunction", INI::parseBool,                                                        nullptr, offsetof( RA3SpecialPowerDispatchSpecialPowerModuleData, m_requireAllPowersToFunction ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3SpecialPowerDispatchSpecialPower::RA3SpecialPowerDispatchSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3SpecialPowerDispatchSpecialPower::~RA3SpecialPowerDispatchSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerDispatchSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	for (const RA3SpecialPowerTemplate *p : getRA3SpecialPowerDispatchSpecialPowerModuleData()->m_powers)
	{
		if (p->getRA3TargetType() != RA3_SPTARGET_NONE)
			continue;
		RA3SpecialPowerModule *m = RA3ObjectExtension::specialPowerModule( getObject(), p );
		if (m != nullptr && m != this && ra3TargetValid( getObject(), p, nullptr, nullptr, nullptr ))
			m->doSpecialPower( commandOptions );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerDispatchSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (obj == nullptr)
		return;
	for (const RA3SpecialPowerTemplate *p : getRA3SpecialPowerDispatchSpecialPowerModuleData()->m_powers)
	{
		if (p->getRA3TargetType() != RA3_SPTARGET_OBJECT && p->getRA3TargetType() != RA3_SPTARGET_OBJECT_OR_LOCATION)
			continue;
		RA3SpecialPowerModule *m = RA3ObjectExtension::specialPowerModule( getObject(), p );
		if (m != nullptr && m != this && ra3TargetValid( getObject(), p, nullptr, obj, nullptr ))
			m->doSpecialPowerAtObject( obj, commandOptions );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerDispatchSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if (loc == nullptr)
		return;
	const Coord3D at = *loc;
	for (const RA3SpecialPowerTemplate *p : getRA3SpecialPowerDispatchSpecialPowerModuleData()->m_powers)
	{
		if (p->getRA3TargetType() != RA3_SPTARGET_LOCATION && p->getRA3TargetType() != RA3_SPTARGET_OBJECT_OR_LOCATION)
			continue;
		RA3SpecialPowerModule *m = RA3ObjectExtension::specialPowerModule( getObject(), p );
		if (m != nullptr && m != this && ra3TargetValid( getObject(), p, &at, nullptr, nullptr ))
			m->doSpecialPowerAtLocation( &at, angle, commandOptions );
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerDispatchSpecialPower::isReady() const
{
	for (const RA3SpecialPowerTemplate *p : getRA3SpecialPowerDispatchSpecialPowerModuleData()->m_powers)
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
Real RA3SpecialPowerDispatchSpecialPower::getPercentReady() const
{
	Real least = RA3SpecialPowerModule::getPercentReady();
	for (const RA3SpecialPowerTemplate *p : getRA3SpecialPowerDispatchSpecialPowerModuleData()->m_powers)
	{
		const RA3SpecialPowerModule *m = RA3ObjectExtension::specialPowerModule( getObject(), p );
		if (m == nullptr || m == this)
			break;
		least = min( least, m->getPercentReady() );
	}
	return least;
}

//-------------------------------------------------------------------------------------------------
// KW 1.02 0x00655E12: SpecialPowerDispatchSpecialPower::canUse aggregates child powers using
// RequireAllPowersToFunction (universal quantifier when TRUE, existential when FALSE).
Bool RA3SpecialPowerDispatchSpecialPower::ra3CanUse( const Coord3D *at ) const
{
	if (!RA3SpecialPowerModule::ra3CanUse( at ))
		return FALSE;
	if (!Sage::cc3UnitAbilityGateOn())
		return TRUE;
	const RA3SpecialPowerDispatchSpecialPowerModuleData *d = getRA3SpecialPowerDispatchSpecialPowerModuleData();
	if (d->m_powers.empty())
		return TRUE;
	const Bool reqAll = d->m_requireAllPowersToFunction != FALSE;
	for (const RA3SpecialPowerTemplate *p : d->m_powers)
	{
		const RA3SpecialPowerModule *m = p != nullptr ? RA3ObjectExtension::specialPowerModule( getObject(), p ) : nullptr;
		if (m != nullptr && m != this)
		{
			const Int tt = p->getRA3TargetType();
			const Coord3D *childAt = (tt == RA3_SPTARGET_LOCATION || tt == RA3_SPTARGET_LOCATION_AND_ANGLE || tt == RA3_SPTARGET_OBJECT_OR_LOCATION)
				? at : nullptr;
			const Bool childCan = (m->ra3CanUse( childAt ) != FALSE) &&
			                      (m->ra3UpdateAllows( childAt, INVALID_ANGLE ) != FALSE) &&
			                      (p->ra3UserAllows( getObject() ) != FALSE);
			if (childCan != reqAll)
				return childCan;
		}
	}
	return reqAll;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerDispatchSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerDispatchSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerDispatchSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
