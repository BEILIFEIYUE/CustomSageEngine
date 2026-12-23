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
// RA3DynamicsUpdate.cpp -- 1:1 module for DynamicsUpdate.xsd
// (retail DynamicsUpdate ctor 0x008E4770, hash 0x155A87BB).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3DynamicsUpdate.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3DynamicsUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Motion",             INI::parseInt,  nullptr, offsetof(RA3DynamicsUpdateModuleData, m_motion) },
		{ "Collision",          INI::parseInt,  nullptr, offsetof(RA3DynamicsUpdateModuleData, m_collision) },
		{ "IntuitiveCollision", INI::parseInt,  nullptr, offsetof(RA3DynamicsUpdateModuleData, m_intuitiveCollision) },
		{ "ContactTag",         INI::parseInt,  nullptr, offsetof(RA3DynamicsUpdateModuleData, m_contactTag) },
		{ "DrawPriority",       INI::parseInt,  nullptr, offsetof(RA3DynamicsUpdateModuleData, m_drawPriority) },
		{ "HasVolume",          INI::parseBool, nullptr, offsetof(RA3DynamicsUpdateModuleData, m_hasVolume) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3DynamicsUpdate::RA3DynamicsUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3DynamicsUpdate::~RA3DynamicsUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3DynamicsUpdate *RA3DynamicsUpdate::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("RA3DynamicsUpdate");
	return obj ? static_cast<RA3DynamicsUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3DynamicsUpdate::update()
{
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3DynamicsUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3DynamicsUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3DynamicsUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
