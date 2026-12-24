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

// RA3RadarJamSpecialPower.cpp -- the enemies' radar jammed (RA3RadarJamSpecialPower.h)

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3RadarJamSpecialPower.h"
#include "GameLogic/Object.h"

void RA3RadarJamSpecialPowerModuleData::parseFrames( INI *ini, void *, void *store, const void * )
{
	const UnsignedInt ms = INI::scanUnsignedInt( ini->getNextToken() );
	*static_cast<UnsignedInt *>( store ) = (ms * 15u / 1000u) * (UnsignedInt)(LOGICFRAMES_PER_SECOND / 15);
}

//-------------------------------------------------------------------------------------------------
void RA3RadarJamSpecialPowerModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialPowerModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "JamDuration", RA3RadarJamSpecialPowerModuleData::parseFrames, nullptr, offsetof( RA3RadarJamSpecialPowerModuleData, m_duration ) },
		{ "JamRadius", INI::parseReal, nullptr, offsetof( RA3RadarJamSpecialPowerModuleData, m_radius ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3RadarJamSpecialPower::RA3RadarJamSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3SpecialPowerModule( thing, moduleData ) { }
RA3RadarJamSpecialPower::~RA3RadarJamSpecialPower() { }
void RA3RadarJamSpecialPower::crc( Xfer *xfer ) { RA3SpecialPowerModule::crc( xfer ); }
/** Xfer method: version 1, initial version */
void RA3RadarJamSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}
void RA3RadarJamSpecialPower::loadPostProcess() { RA3SpecialPowerModule::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
void RA3RadarJamSpecialPower::onTriggerSpecialPower( const Coord3D *location )
{
	const RA3RadarJamSpecialPowerModuleData *d = getRA3RadarJamSpecialPowerModuleData();
	if (const Player *owner = getObject()->getControllingPlayer())
		RA3Player::jamRA3Radar( owner, TheGameLogic->getFrame() + d->m_duration, location ? *location : *getObject()->getPosition(), d->m_radius );
}
