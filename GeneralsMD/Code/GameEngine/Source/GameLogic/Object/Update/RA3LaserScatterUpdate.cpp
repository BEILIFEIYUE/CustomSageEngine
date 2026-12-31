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

#include "PreRTS.h"

#include "GameLogic/Module/RA3LaserScatterUpdate.h"
#include "Common/DrawModule.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

void RA3LaserScatterUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LaserLifetime", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3LaserScatterUpdateModuleData, m_laserLifetime ) },
		{ "LaserHitGroundWidthMultiplier", INI::parsePercentToReal, nullptr, offsetof( RA3LaserScatterUpdateModuleData, m_groundWidthMultiplier ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3LaserScatterUpdate::RA3LaserScatterUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ), m_endFrame(0)
{
	// (6F2E50, E2) it sleeps until its beam is lit
	const UnsignedInt lt = getRA3LaserScatterUpdateModuleData()->m_laserLifetime;
	setWakeFrame(getObject(), ownNodes() ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP(lt > 0 ? lt : 1));
}

RA3LaserScatterUpdate::~RA3LaserScatterUpdate() {}

//-------------------------------------------------------------------------------------------------
Bool RA3LaserScatterUpdate::ownNodes()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SCATTER_NODE_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// 6F2F00 (E1): the seconds times the frames of a second, the rest cut off: a Prism node's 0.5s is 7 frames, not 8
//-------------------------------------------------------------------------------------------------
UnsignedInt RA3LaserScatterUpdate::lifetimeFrames(UnsignedInt ms)
{
	return (UnsignedInt)((Real)ms * 0.001f * LOGICFRAMES_PER_SECONDS_REAL);
}

RA3LaserScatterUpdate *RA3LaserScatterUpdate::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("RA3LaserScatterUpdate");
	return obj ? static_cast<RA3LaserScatterUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

void RA3LaserScatterUpdate::activateScatterLaser( ObjectID targetID, const Coord3D &to )
{
	const UnsignedInt lt = getRA3LaserScatterUpdateModuleData()->m_laserLifetime;
	if (Drawable *draw = getObject()->getDrawable())
	{
		for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
			if (LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
				li->activateLaser(-1, PRIMARY_WEAPON, targetID, to, lt, 0);
	}
}

void RA3LaserScatterUpdate::scheduleDestroyAfterLifetime()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt lt = getRA3LaserScatterUpdateModuleData()->m_laserLifetime;
	m_endFrame = now + (lt > 0 ? lt : 1);
	setWakeFrame(getObject(), UPDATE_SLEEP(m_endFrame - now));
}

/** 7B93C0 -> 7AAE60 (E1 + E2): its beam's time is over, and it dies: 6 UNRESISTABLE, 1 NORMAL. (There a node still to scatter is left to
	* do it itself; ours lights its beam only when that is done.) CSE_RA3_SCATTER_NODE_OLD=1, Command & Conquer 3: destroyed */
UpdateSleepTime RA3LaserScatterUpdate::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_endFrame)
		return UPDATE_SLEEP(m_endFrame - now);
	if (ownNodes())
		getObject()->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
	else
		TheGameLogic->destroyObject(getObject());
	return UPDATE_SLEEP_FOREVER;
}

void RA3LaserScatterUpdate::crc( Xfer *xfer ) { UpdateModule::crc( xfer ); }
void RA3LaserScatterUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_endFrame );
}
void RA3LaserScatterUpdate::loadPostProcess() { UpdateModule::loadPostProcess(); }
