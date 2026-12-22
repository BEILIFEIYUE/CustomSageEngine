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
#include "Common/NameKeyGenerator.h"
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
	const UnsignedInt lt = getRA3LaserScatterUpdateModuleData()->m_laserLifetime;
	setWakeFrame(getObject(), UPDATE_SLEEP(lt > 0 ? lt : 1));
}

RA3LaserScatterUpdate::~RA3LaserScatterUpdate() {}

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

UpdateSleepTime RA3LaserScatterUpdate::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_endFrame == 0)
	{
		// Standalone LaserScatterUpdate without WeaponScatterEffectUpdate trigger
		const UnsignedInt lt = getRA3LaserScatterUpdateModuleData()->m_laserLifetime;
		m_endFrame = now;
		(void)lt;
	}
	if (now < m_endFrame)
		return UPDATE_SLEEP(m_endFrame - now);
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
