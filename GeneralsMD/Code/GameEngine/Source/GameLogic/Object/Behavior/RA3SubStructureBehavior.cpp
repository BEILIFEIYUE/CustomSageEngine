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
// RA3SubStructureBehavior.cpp -- 1:1 module for SubStructureBehavior.xsd
// (retail SubStructureBehavior ctor 0x006E5A10, hash 0x331E6DB8).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3SubStructureBehavior.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3SubStructureBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
RA3SubStructureBehavior::RA3SubStructureBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3SubStructureBehavior::~RA3SubStructureBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3SubStructureBehavior *RA3SubStructureBehavior::of( const Object *obj )
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3SubStructureBehavior");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3SubStructureBehavior *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3SubStructureBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SubStructureBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SubStructureBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
