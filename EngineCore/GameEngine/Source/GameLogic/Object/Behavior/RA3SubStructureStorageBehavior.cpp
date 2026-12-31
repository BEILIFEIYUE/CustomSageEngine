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
// RA3SubStructureStorageBehavior.cpp -- 1:1 module for SubStructureStorageBehavior.xsd
// (retail SubStructureStorageBehavior ctor 0x00705800, hash 0x64B1001A).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3SubStructureStorageBehavior.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3SubStructureStorageBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
RA3SubStructureStorageBehavior::RA3SubStructureStorageBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3SubStructureStorageBehavior::~RA3SubStructureStorageBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3SubStructureStorageBehavior *RA3SubStructureStorageBehavior::of( const Object *obj )
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3SubStructureStorageBehavior");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3SubStructureStorageBehavior *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3SubStructureStorageBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SubStructureStorageBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_storedSubStructures.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_storedSubStructures.resize( count, INVALID_ID );
	for (UnsignedShort i = 0; i < count; ++i)
		xfer->xferObjectID( &m_storedSubStructures[i] );
}

//-------------------------------------------------------------------------------------------------
void RA3SubStructureStorageBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
