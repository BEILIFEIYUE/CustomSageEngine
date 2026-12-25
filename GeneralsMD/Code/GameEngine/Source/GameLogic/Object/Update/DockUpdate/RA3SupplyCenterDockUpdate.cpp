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

// RA3SupplyCenterDockUpdate.cpp -- a refinery's dock (RA3SupplyCenterDockUpdate.h)

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3SupplyCenterDockUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
void RA3SupplyCenterDockUpdateModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3DockUpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "MinDockTime", INI::parseReal, nullptr, offsetof( RA3SupplyCenterDockUpdateModuleData, m_minDockTime ) },
		{ "ObjectsInLineWeight", INI::parseReal, nullptr, offsetof( RA3SupplyCenterDockUpdateModuleData, m_objectsInLineWeight ) },
		{ "DistributedDeposit", INI::parseBool, nullptr, offsetof( RA3SupplyCenterDockUpdateModuleData, m_distributedDeposit ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3SupplyCenterDockUpdate::RA3SupplyCenterDockUpdate( Thing *thing, const ModuleData *moduleData ) : RA3DockUpdate( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3SupplyCenterDockUpdate::~RA3SupplyCenterDockUpdate()
{
}

//-------------------------------------------------------------------------------------------------
NameKeyType RA3SupplyCenterDockUpdate::getModuleNameKey() const
{
	static const NameKeyType key = NAMEKEY( "SupplyCenterDockUpdate" );
	return key;
}

//-------------------------------------------------------------------------------------------------
void RA3SupplyCenterDockUpdate::onCapture( Player *oldOwner, Player *newOwner )
{
	RA3DockUpdate::onCapture( oldOwner, newOwner );
	Object *docker = TheGameLogic->findObjectByID( m_activeDocker );
	if (docker != nullptr && newOwner != nullptr && docker->getControllingPlayer() != newOwner)
		docker->defect( RA3Player::givenTeam( newOwner ), RA3ObjectExtension::capturedTime() );
}

//-------------------------------------------------------------------------------------------------
Real RA3SupplyCenterDockUpdate::getLineCost() const
{
	Int count = m_activeDocker != INVALID_ID ? 1 : 0;
	for (const ObjectID id : m_approachPositionOwners)
		if (id != INVALID_ID)
			++count;
	const RA3SupplyCenterDockUpdateModuleData *d = static_cast<const RA3SupplyCenterDockUpdateModuleData *>( getModuleData() );
	return (Real)LOGICFRAMES_PER_SECOND * d->m_objectsInLineWeight * (Real)count;
}

//-------------------------------------------------------------------------------------------------
void RA3SupplyCenterDockUpdate::crc( Xfer *xfer )
{
	RA3DockUpdate::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method: version 1, initial version (7963F0; as Zero Hour's SupplyCenterDockUpdate) */
//-------------------------------------------------------------------------------------------------
void RA3SupplyCenterDockUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3DockUpdate::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SupplyCenterDockUpdate::loadPostProcess()
{
	RA3DockUpdate::loadPostProcess();
}
