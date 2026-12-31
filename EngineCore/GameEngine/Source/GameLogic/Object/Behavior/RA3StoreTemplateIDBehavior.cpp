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
// RA3StoreTemplateIDBehavior.cpp -- 1:1 module for StoreTemplateIDBehavior.xsd
// (retail StoreTemplateIDBehavior ctor 0x00705540, hash 0x50B8001C).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3StoreTemplateIDBehavior.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3StoreTemplateIDBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
RA3StoreTemplateIDBehavior::RA3StoreTemplateIDBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3StoreTemplateIDBehavior::~RA3StoreTemplateIDBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3StoreTemplateIDBehavior *RA3StoreTemplateIDBehavior::of( const Object *obj )
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3StoreTemplateIDBehavior");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3StoreTemplateIDBehavior *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3StoreTemplateIDBehavior::hasModule( const ThingTemplate *t )
{
	if (!t)
		return FALSE;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (mi.getNthName(i).compareNoCase("RA3StoreTemplateIDBehavior") == 0)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3StoreTemplateIDBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3StoreTemplateIDBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3StoreTemplateIDBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
