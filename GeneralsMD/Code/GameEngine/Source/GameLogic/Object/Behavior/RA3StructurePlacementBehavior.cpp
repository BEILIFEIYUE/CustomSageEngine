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
// RA3StructurePlacementBehavior.cpp -- 1:1 module for StructurePlacementBehavior.xsd
// (retail StructurePlacementBehavior ctor 0x006E5990, hash 0xE9D1B7EB).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3StructurePlacementBehavior.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3StructurePlacementBehaviorModuleData::parseRestrictedArea(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	RestrictedAreaShape *a = static_cast<RestrictedAreaShape *>(store);
	const char *t = ini->getNextToken();
	a->shape = stricmp(t, "BOX") == 0 ? 3 : (stricmp(t, "CYLINDER") == 0 ? 2 : 1);
	a->major = INI::scanReal(ini->getNextToken());
	a->minor = INI::scanReal(ini->getNextToken());
	a->height = INI::scanReal(ini->getNextToken());
	a->x = INI::scanReal(ini->getNextToken());
	a->y = INI::scanReal(ini->getNextToken());
	a->z = INI::scanReal(ini->getNextToken());
}

//-------------------------------------------------------------------------------------------------
void RA3StructurePlacementBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RestrictedAreaShape", RA3StructurePlacementBehaviorModuleData::parseRestrictedArea, nullptr, offsetof(RA3StructurePlacementBehaviorModuleData, m_restrictedArea) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3StructurePlacementBehavior::RA3StructurePlacementBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3StructurePlacementBehavior::~RA3StructurePlacementBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3StructurePlacementBehavior *RA3StructurePlacementBehavior::of( const Object *obj )
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3StructurePlacementBehavior");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3StructurePlacementBehavior *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3StructurePlacementBehaviorModuleData *RA3StructurePlacementBehavior::dataOf( const ThingTemplate *t )
{
	if (!t)
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (mi.getNthName(i).compareNoCase("RA3StructurePlacementBehavior") == 0)
			return static_cast<const RA3StructurePlacementBehaviorModuleData *>(mi.getNthData(i));
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3StructurePlacementBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3StructurePlacementBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3StructurePlacementBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
