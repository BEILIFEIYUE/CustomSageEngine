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
// RA3InvisibilityBehaviorModule.cpp -- 1:1 module for InvisibilityBehaviorModule.xsd
// (XML type InvisibilityBehavior, retail ctor 0x006E93C0, hash 0x054B09C4).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3InvisibilityBehaviorModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Invisibility.h"

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "InvisibilityTemplate", INI::parseAsciiString, nullptr, offsetof(RA3InvisibilityBehaviorModuleData, m_invisibilityTemplateName) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3InvisibilityBehaviorModule::RA3InvisibilityBehaviorModule( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3InvisibilityBehaviorModule::~RA3InvisibilityBehaviorModule()
{
}

//-------------------------------------------------------------------------------------------------
/// 6E93C0 (E1). Red Alert 3's (StealthGarrison) need the status GARRISON_CAN_STEALTH, which none of its units brings
void RA3InvisibilityBehaviorModule::onObjectCreated()
{
	if (RA3InvisibilityManager::on())
		RA3InvisibilityManager::add( getObject(), RA3InvisibilityManager::find( getInvisibilityTemplateName() ), 0 );
}

//-------------------------------------------------------------------------------------------------
RA3InvisibilityBehaviorModule *RA3InvisibilityBehaviorModule::of( const Object *obj )
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3InvisibilityBehaviorModule");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3InvisibilityBehaviorModule *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityBehaviorModule::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityBehaviorModule::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityBehaviorModule::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
