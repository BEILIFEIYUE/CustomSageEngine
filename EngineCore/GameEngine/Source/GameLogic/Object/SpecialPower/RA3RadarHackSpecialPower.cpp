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

// RA3RadarHackSpecialPower.cpp -- the enemies' radar stopped (RA3RadarHackSpecialPower.h)

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3RadarJamSpecialPower.h"
#include "GameLogic/Module/RA3RadarHackSpecialPower.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3RadarHackSpecialPowerModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialPowerModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "HackDuration", RA3RadarJamSpecialPowerModuleData::parseFrames, nullptr, offsetof( RA3RadarHackSpecialPowerModuleData, m_duration ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3RadarHackSpecialPower::RA3RadarHackSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3SpecialPowerModule( thing, moduleData ) { }
RA3RadarHackSpecialPower::~RA3RadarHackSpecialPower() { }
void RA3RadarHackSpecialPower::crc( Xfer *xfer ) { RA3SpecialPowerModule::crc( xfer ); }
/** Xfer method: version 1, initial version */
void RA3RadarHackSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}
void RA3RadarHackSpecialPower::loadPostProcess() { RA3SpecialPowerModule::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
void RA3RadarHackSpecialPower::onTriggerSpecialPower( const Coord3D *location )
{
	(void)location;
	const RA3RadarHackSpecialPowerModuleData *d = getRA3RadarHackSpecialPowerModuleData();
	if (const Player *owner = getObject()->getControllingPlayer())
		RA3Player::hackRA3Radar( owner, TheGameLogic->getFrame() + d->m_duration );
}
