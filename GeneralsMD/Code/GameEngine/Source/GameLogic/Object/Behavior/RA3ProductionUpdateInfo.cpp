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
// RA3ProductionUpdateInfo.cpp -- 1:1 module for ProductionUpdateInfoModule.xsd
// (retail ProductionUpdateInfo ctor 0x006E43F0, hash 0x1B337783).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3ProductionUpdateInfo.h"
#include "GameLogic/Object.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdateInfoModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
RA3ProductionUpdateInfo::RA3ProductionUpdateInfo( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
	std::fill( m_places, m_places + PAGES, -1 );
}

//-------------------------------------------------------------------------------------------------
RA3ProductionUpdateInfo::~RA3ProductionUpdateInfo()
{
}

//-------------------------------------------------------------------------------------------------
/// 6E43B0
RA3ProductionUpdateInfo *RA3ProductionUpdateInfo::of( const Object *obj )
{
	if (obj != nullptr)
		for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
			if (RA3ProductionUpdateInfo *its = dynamic_cast<RA3ProductionUpdateInfo *>( *m ))
				return its;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/// 6D4C40, 6D4C50 (E1): its place among the producers of a page of the build bar; -1: none given yet
Int RA3ProductionUpdateInfo::getPlace( Int page ) const
{
	return page >= 0 && page < PAGES ? m_places[page] : -1;
}

void RA3ProductionUpdateInfo::setPlace( Int page, Int place )
{
	if (page >= 0 && page < PAGES)
		m_places[page] = place;
}

//-------------------------------------------------------------------------------------------------
/// 6FCC30 (E1; 7D8FA0, 7BD650): what a yard or its vehicle becomes keeps the places
void RA3ProductionUpdateInfo::carry( const Object *from, Object *to )
{
	const RA3ProductionUpdateInfo *old = of( from );
	RA3ProductionUpdateInfo *its = of( to );
	if (old != nullptr && its != nullptr)
		std::copy( old->m_places, old->m_places + PAGES, its->m_places );
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdateInfo::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** (6D4C60, E1: its version, its base's, and, but in the checksum, the seven places: they are the interface's) Version Info:
	* 2: the places */
void RA3ProductionUpdateInfo::xfer( Xfer *xfer )
{
	const XferVersion newest = xfer->getXferMode() == XFER_CRC ? 1 : 2;
	XferVersion version = newest;
	xfer->xferVersion( &version, newest );
	BehaviorModule::xfer( xfer );
	if (version >= 2)
		for (Int &place : m_places)
			xfer->xferInt( &place );
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdateInfo::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
