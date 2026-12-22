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

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdateInfoModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
RA3ProductionUpdateInfo::RA3ProductionUpdateInfo( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3ProductionUpdateInfo::~RA3ProductionUpdateInfo()
{
}

//-------------------------------------------------------------------------------------------------
RA3ProductionUpdateInfo *RA3ProductionUpdateInfo::of( const Object *obj )
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3ProductionUpdateInfo");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3ProductionUpdateInfo *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdateInfo::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdateInfo::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdateInfo::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
