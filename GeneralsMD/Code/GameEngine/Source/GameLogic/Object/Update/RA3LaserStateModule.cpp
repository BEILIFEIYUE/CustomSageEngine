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
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include "GameLogic/Module/RA3LaserStateModule.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

#include <algorithm>

namespace
{
void parseEndOffset(INI *ini, void *instance, void *store, const void *)
{
	INI::parseCoord3D(ini, instance, store, nullptr);
	static_cast<RA3LaserStateModuleData *>(instance)->m_hasEndOffset = TRUE;
}

Bool rauLaserStateOn()
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *sweepOld = GGC_LOGIC_ENV("GGC_RAU_SWEEP_LASER_OLD");
	return !(compatOld && compatOld[0] == '1') && !(sweepOld && sweepOld[0] == '1');
}
}

//-------------------------------------------------------------------------------------------------
void RA3LaserStateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LaserId", INI::parseInt, nullptr, offsetof(RA3LaserStateModuleData, m_laserId) },
		{ "OriginBoneName", INI::parseAsciiString, nullptr, offsetof(RA3LaserStateModuleData, m_originBoneName) },
		{ "EndOffset", parseEndOffset, nullptr, offsetof(RA3LaserStateModuleData, m_endOffset) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LaserStateModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LaserStateModuleData, m_forbiddenStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LaserStateModule::RA3LaserStateModule( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	m_origin.zero();
	m_targetPos.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3LaserStateModule::~RA3LaserStateModule()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3LaserStateModule::statusesFit() const
{
	const RA3LaserStateModuleData *d = getRA3LaserStateModuleData();
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(getObject(), st.str()))
			return FALSE;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(getObject(), st.str()))
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3LaserStateModule::has(const Object *obj, Int laserId)
{
	for (BehaviorModule **m = obj->getBehaviorModules(); *m != nullptr; ++m)
		if (const RA3LaserStateModule *laser = dynamic_cast<const RA3LaserStateModule *>(*m))
			if (laser->getLaserId() == laserId)
				return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3LaserStateModule::activateLaser(Object *shooter, Int laserId, const Coord3D &target, UnsignedInt lifetime, Bool onlyIfInactive)
{
	// 7CF5E0, 6E35E0 (E1): the first one with that number is lit, whatever its statuses (it looks at them as it draws, 7C3B30) and whoever fires, dead or
	// not; a sweeping one draws its side then (7C3E80), so it is a number of the logic's. GGC_RA3_LASER_FIRST_OLD=1: each whose statuses fit, of a live one
	if (shooter != nullptr && !Sage::isUprisingData() && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_LASER_FIRST_OLD")))
	{
		for (BehaviorModule **m = shooter->getBehaviorModules(); *m != nullptr; ++m)
			if (RA3LaserStateModule *laser = dynamic_cast<RA3LaserStateModule *>(*m); laser != nullptr && laser->getLaserId() == laserId)
			{
				laser->onActivateLaser(target, lifetime, onlyIfInactive);
				return;
			}
		return;
	}
	if (!shooter || shooter->isEffectivelyDead())
		return;
	static const NameKeyType kBase = NAMEKEY("RA3LaserStateModule");
	static const NameKeyType kSweep = NAMEKEY("RA3SweepingLaserStateModule");
	static const NameKeyType kConv = NAMEKEY("RA3ConvergingLaserStateModule");
	for (BehaviorModule **m = shooter->getBehaviorModules(); m && *m; ++m)
	{
		const NameKeyType nk = (*m)->getModuleNameKey();
		if (nk != kBase && nk != kSweep && nk != kConv)
			continue;
		RA3LaserStateModule *ls = static_cast<RA3LaserStateModule *>(*m);
		if (ls->getLaserId() == laserId && ls->statusesFit())
			ls->onActivateLaser(target, lifetime, onlyIfInactive);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3LaserStateModule::onActivateLaser(const Coord3D &target, UnsignedInt lifetime, Bool onlyIfInactive)
{
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0u;
	if (onlyIfInactive && rauLaserStateOn() && m_active && now < m_endFrame)
		return;
	m_origin = *getObject()->getPosition();
	m_targetPos = target;
	m_active = TRUE;
	m_startFrame = now;
	m_endFrame = now + std::max<UnsignedInt>(lifetime, 1u);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3LaserStateModule::update()
{
	m_active = FALSE;
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3LaserStateModule::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3LaserStateModule::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
	xfer->xferCoord3D( &m_origin );
	xfer->xferCoord3D( &m_targetPos );
	xfer->xferUnsignedInt( &m_startFrame );
	xfer->xferUnsignedInt( &m_endFrame );
}

//-------------------------------------------------------------------------------------------------
void RA3LaserStateModule::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
