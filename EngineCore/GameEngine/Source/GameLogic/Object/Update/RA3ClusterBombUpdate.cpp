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

// RA3ClusterBombUpdate.cpp -- Red Alert 3 1.12 (0x798680) / CC3 1.9 (0x66F58A,
// 0x64344D, 0x6434D0, 0x655D74, 0x64CD12, 0x5C6927, 0x61FB1C) ClusterBombUpdate.

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3ClusterBombUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

#include <cmath>

//-------------------------------------------------------------------------------------------------
void RA3ClusterBombUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "WeaponName", INI::parseWeaponTemplate, nullptr, offsetof(RA3ClusterBombUpdateModuleData, m_weapon) },
		{ "InitialWeaponName", INI::parseWeaponTemplate, nullptr, offsetof(RA3ClusterBombUpdateModuleData, m_initialWeapon) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3ClusterBombUpdateModuleData, m_radius) },
		{ "NumBomblets", INI::parseInt, nullptr, offsetof(RA3ClusterBombUpdateModuleData, m_numBomblets) },
		{ "MinDelay", INI::parseReal, nullptr, offsetof(RA3ClusterBombUpdateModuleData, m_minDelaySeconds) },
		{ "MaxDelay", INI::parseReal, nullptr, offsetof(RA3ClusterBombUpdateModuleData, m_maxDelaySeconds) },
		{ "BombletFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ClusterBombUpdateModuleData, m_bombletFX) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ClusterBombUpdate::RA3ClusterBombUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3ClusterBombUpdate::~RA3ClusterBombUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3ClusterBombUpdate::onObjectCreated()
{
	initBomblets();
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x6434D0 / RA3 1.12 0x798680: schedule NumBomblets random detonation frames in [now+MinDelay, now+MaxDelay].
void RA3ClusterBombUpdate::initBomblets()
{
	if (m_initialized)
		return;
	m_initialized = TRUE;

	const RA3ClusterBombUpdateModuleData *d = getRA3ClusterBombUpdateModuleData();
	if (d->m_numBomblets <= 0)
		return;

	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	UnsignedInt minFrame = now + (UnsignedInt)(d->m_minDelaySeconds > 0.0f ? d->m_minDelaySeconds * (Real)LOGICFRAMES_PER_SECOND : 0.0f);
	UnsignedInt maxFrame = now + (UnsignedInt)(d->m_maxDelaySeconds > 0.0f ? d->m_maxDelaySeconds * (Real)LOGICFRAMES_PER_SECOND : 0.0f);
	if (maxFrame < minFrame)
		maxFrame = minFrame;

	m_bombletFrames.resize((size_t)d->m_numBomblets, 0);
	for (Int i = 0; i < d->m_numBomblets; ++i)
	{
		UnsignedInt f = (UnsignedInt)GameLogicRandomValue((Int)minFrame, (Int)maxFrame);
		if (f == 0)
			f = 1;
		m_bombletFrames[(size_t)i] = f;
	}
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x655D74: fire every bomblet whose scheduled frame < current frame; sleep forever once all fired.
UpdateSleepTime RA3ClusterBombUpdate::update()
{
	if (!m_initialized)
		initBomblets();

	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	Bool allDone = TRUE;
	for (size_t i = 0; i < m_bombletFrames.size(); ++i)
	{
		UnsignedInt f = m_bombletFrames[i];
		if (f != 0)
		{
			if (f >= now)
			{
				allDone = FALSE;
			}
			else
			{
				m_bombletFrames[i] = 0;
				fireBomblet();
			}
		}
	}
	return allDone ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x64CD12 + 0x5C6927: fire InitialWeaponName once at self, then uniform disk sample within Radius.
void RA3ClusterBombUpdate::fireBomblet()
{
	const RA3ClusterBombUpdateModuleData *d = getRA3ClusterBombUpdateModuleData();
	Object *obj = getObject();
	if (obj == nullptr)
		return;

	const Coord3D pos = *obj->getPosition();
	if (!m_initialWeaponFired && d->m_initialWeapon != nullptr && TheWeaponStore != nullptr)
	{
		TheWeaponStore->createAndFireTempWeapon(d->m_initialWeapon, obj, &pos);
		m_initialWeaponFired = TRUE;
	}

	const Real angle = GameLogicRandomValueReal(0.0f, 6.2831855f);
	const Real radiusSq = d->m_radius > 0.0f ? d->m_radius * d->m_radius : 0.0f;
	const Real dist = radiusSq > 0.0f ? sqrtf(GameLogicRandomValueReal(0.0f, radiusSq)) : 0.0f;

	Coord3D target;
	target.x = sinf(angle) * dist + pos.x;
	target.y = cosf(angle) * dist + pos.y;
	target.z = TheTerrainLogic != nullptr ? TheTerrainLogic->getGroundHeight(target.x, target.y) : pos.z;

	if (d->m_weapon != nullptr && TheWeaponStore != nullptr)
		TheWeaponStore->createAndFireTempWeapon(d->m_weapon, obj, &target);

	if (d->m_bombletFX != nullptr)
		SageFXList::doFXPos(d->m_bombletFX, &target);
}

//-------------------------------------------------------------------------------------------------
void RA3ClusterBombUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x61FB1C: serialize initialWeaponFired and remaining bomblet schedule.
void RA3ClusterBombUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);

	xfer->xferBool(&m_initialized);
	xfer->xferBool(&m_initialWeaponFired);
	UnsignedShort count = (UnsignedShort)m_bombletFrames.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_bombletFrames.resize(count, 0);
	for (UnsignedShort i = 0; i < count; ++i)
		xfer->xferUnsignedInt(&m_bombletFrames[i]);
}

//-------------------------------------------------------------------------------------------------
void RA3ClusterBombUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
