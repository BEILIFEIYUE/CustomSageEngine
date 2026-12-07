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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: LifetimeUpdate.cpp ///////////////////////////////////////////////////////////////////////
// Author: Colin Day, December 2001
// Desc:   Update that will count down a lifetime and destroy object when it reaches zero
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_DEATH_NAMES
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "GameLogic/Object.h"
#include "Common/LogicSwitch.h"	// OpenCNC (rules 4, E179 12-06, BHR-7)
#include "GameLogic/AIPathfind.h"	// (BHR-7) Pathfinder::ra3Rules4Game


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/* static */ void LifetimeUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MinLifetime",					INI::parseDurationUnsignedInt,		nullptr, offsetof( LifetimeUpdateModuleData, m_minFrames ) },
		{ "MaxLifetime",					INI::parseDurationUnsignedInt,		nullptr, offsetof( LifetimeUpdateModuleData, m_maxFrames ) },
		{ "RA3DeathType",					INI::parseIndexList,							TheDeathNames, offsetof( LifetimeUpdateModuleData, m_ra3DeathType ) },
		{ "MinLifetimeR4",				INI::parseDurationUnsignedInt,		nullptr, offsetof( LifetimeUpdateModuleData, m_ra3MinFramesR4 ) },	// (E179 12-06, BHR-7)
		{ "MaxLifetimeR4",				INI::parseDurationUnsignedInt,		nullptr, offsetof( LifetimeUpdateModuleData, m_ra3MaxFramesR4 ) },	// (BHR-7)
		{ "RA3LifetimeDeathNone",	INI::parseBool,	nullptr, offsetof( LifetimeUpdateModuleData, m_ra3DeathNone ) },	// (E188 / E194 12-07, R48C-7)
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
LifetimeUpdate::LifetimeUpdate( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{
	const LifetimeUpdateModuleData* d = getLifetimeUpdateModuleData();
	m_dieFrame = 0;
	UnsignedInt delay;
	if( getObject()->isKindOf( KINDOF_HULK ) && TheGameLogic->getHulkMaxLifetimeOverride() != -1 )
	{
		delay = calcSleepDelay( TheGameLogic->getHulkMaxLifetimeOverride(), TheGameLogic->getHulkMaxLifetimeOverride() );
	}
	else
	{
		// OpenCNC (rules 4, E179 12-06, the seconds-to-frames package: BHR-7 / MCA-6; 70E590 -> 6F3300, E1; claude_docs/pkg_s2f_1206.md)
		// the original draws Rand_rangeInt(trunc(15 x MinLifetime), trunc(15 x MaxLifetime)) (single precision; the HULK override above
		// alike, as ours; x G truncated, G STAND-IN 1): under rules 4 the import's MinLifetimeR4 / MaxLifetimeR4 (0.5 s 7, not 8; 0.1 s 1,
		// not 2; 3.6 s 54 either way). GGC_RA3_LIFETIME_TRUNC_OLD=1 (or no R4 key): as before
		const char *lifetimeTruncOld = GGC_LOGIC_ENV("GGC_RA3_LIFETIME_TRUNC_OLD");
		if (d->m_ra3MinFramesR4 != UINT_MAX && d->m_ra3MaxFramesR4 != UINT_MAX && Pathfinder::ra3Rules4Game() &&
			!(lifetimeTruncOld != nullptr && lifetimeTruncOld[0] == '1'))
			delay = calcSleepDelay(d->m_ra3MinFramesR4, d->m_ra3MaxFramesR4);
		else
			delay = calcSleepDelay(d->m_minFrames, d->m_maxFrames);
	}

	setWakeFrame(getObject(), UPDATE_SLEEP(delay));
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
LifetimeUpdate::~LifetimeUpdate()
{
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void LifetimeUpdate::setLifetimeRange( UnsignedInt minFrames, UnsignedInt maxFrames )
{
	UnsignedInt delay = calcSleepDelay(minFrames, maxFrames);
	setWakeFrame(getObject(), UPDATE_SLEEP(delay));
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
UnsignedInt LifetimeUpdate::calcSleepDelay(UnsignedInt minFrames, UnsignedInt maxFrames)
{
	UnsignedInt delay = GameLogicRandomValue( minFrames, maxFrames );
	if (delay < 1) delay = 1;
	m_dieFrame = TheGameLogic->getFrame() + delay;
	return delay;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
UpdateSleepTime LifetimeUpdate::update()
{
	// Kill (NOT destroy) if time is up
	// OpenCNC (Red Alert 3, 2026-10-31): with its own death (RA3DeathType; DEATH_NORMAL without one, as before)
	// OpenCNC (rules 4, E188 / E194 12-07, the playtest package: R48C-7, cst48 (c); 7AAEB0 -> 79EA50(obj, 6, data +0x10, 0), the module
	// data memset 0 = NONE when the data has no DeathType, E2) such a lifetime dies NONE. Its die modules (E194's census of the XML,
	// E2: ALL or TOPPLED only, none naming NORMAL) go off as before: the import's ALL takes NONE in (whether the data's ALL holds bit 0:
	// GGC_RA3_DIEMUX_LOG; the original's test with 0: E0, round 49). GGC_RA3_LIFETIME_NONE_OLD=1 (or not rules 4): as before
	const LifetimeUpdateModuleData *ld = getLifetimeUpdateModuleData();
	DeathType ra3Death = ld->m_ra3DeathType;
	if (ld->m_ra3DeathNone && Pathfinder::ra3Rules4Game())
	{
		const char *noneOld = GGC_LOGIC_ENV("GGC_RA3_LIFETIME_NONE_OLD");
		if (!(noneOld != nullptr && noneOld[0] == '1'))
			ra3Death = DEATH_NONE;
	}
	getObject()->kill( DAMAGE_UNRESISTABLE, ra3Death );
	return UPDATE_SLEEP_FOREVER;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void LifetimeUpdate::crc( Xfer *xfer )
{

	// extend base class
	UpdateModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void LifetimeUpdate::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	UpdateModule::xfer( xfer );

	// die frame
	xfer->xferUnsignedInt( &m_dieFrame );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void LifetimeUpdate::loadPostProcess()
{

	// extend base class
	UpdateModule::loadPostProcess();

}
