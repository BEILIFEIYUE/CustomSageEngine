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

// RA3DeployStyleAIUpdate.cpp -- the AI of a unit that unpacks to fight (RA3DeployStyleAIUpdate.h)

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3DeployStyleAIUpdate.h"

//-------------------------------------------------------------------------------------------------
void RA3DeployStyleAIUpdateModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3AIUpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "UnpackTime", INI::parseReal, nullptr, offsetof( RA3DeployStyleAIUpdateModuleData, m_unpackTime ) },
		{ "PackTime", INI::parseReal, nullptr, offsetof( RA3DeployStyleAIUpdateModuleData, m_packTime ) },
		{ "CannotUndeploy", INI::parseBool, nullptr, offsetof( RA3DeployStyleAIUpdateModuleData, m_cannotUndeploy ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3DeployStyleAIUpdate::RA3DeployStyleAIUpdate( Thing *thing, const ModuleData *moduleData ) : RA3AIUpdateInterface( thing, moduleData ) { }
RA3DeployStyleAIUpdate::~RA3DeployStyleAIUpdate() { }
void RA3DeployStyleAIUpdate::crc( Xfer *xfer ) { RA3AIUpdateInterface::crc( xfer ); }
/** Xfer method: version 1, initial version */
void RA3DeployStyleAIUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3AIUpdateInterface::xfer( xfer );
}
void RA3DeployStyleAIUpdate::loadPostProcess() { RA3AIUpdateInterface::loadPostProcess(); }

