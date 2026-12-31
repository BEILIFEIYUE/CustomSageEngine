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
// RA3TrackIncomingWeaponFireBehavior.cpp -- 1:1 module for TrackIncomingWeaponFireBehavior.xsd
// (retail TrackIncomingWeaponFireBehavior ctor 0x00705E60, hash 0x15E9B3E0).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3TrackIncomingWeaponFireBehavior.h"
#include "GameLogic/Object.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
void RA3TrackIncomingWeaponFireBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
RA3TrackIncomingWeaponFireBehavior::RA3TrackIncomingWeaponFireBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3TrackIncomingWeaponFireBehavior::~RA3TrackIncomingWeaponFireBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3TrackIncomingWeaponFireBehavior *RA3TrackIncomingWeaponFireBehavior::of( const Object *obj )
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3TrackIncomingWeaponFireBehavior");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3TrackIncomingWeaponFireBehavior *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3TrackIncomingWeaponFireBehavior::recordIncomingShooter( ObjectID shooterID )
{
	if (shooterID == INVALID_ID)
		return;
	if (std::find(m_incomingShooters.begin(), m_incomingShooters.end(), shooterID) == m_incomingShooters.end())
		m_incomingShooters.push_back(shooterID);
}

//-------------------------------------------------------------------------------------------------
void RA3TrackIncomingWeaponFireBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3TrackIncomingWeaponFireBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_incomingShooters.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_incomingShooters.resize( count, INVALID_ID );
	for (UnsignedShort i = 0; i < count; ++i)
		xfer->xferObjectID( &m_incomingShooters[i] );
}

//-------------------------------------------------------------------------------------------------
void RA3TrackIncomingWeaponFireBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
