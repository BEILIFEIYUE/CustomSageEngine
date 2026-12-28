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
// RA3KeepObjectDie.cpp -- Red Alert 3 1.12 KeepObjectDie (0x6E9D60 ctor,
// 0x7523E0 onDie; CC3 1.9 0x5D39CE ctor, 0x609D71 onDie).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/Player.h"
#include "Common/Radar.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3KeepObjectDie.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void RA3KeepObjectDieModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3DieModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "CollapsingTimeSeconds", INI::parseReal, nullptr, offsetof(RA3KeepObjectDieModuleData, m_collapsingTimeSeconds) },
		{ "StayOnRadar", INI::parseBool, nullptr, offsetof(RA3KeepObjectDieModuleData, m_stayOnRadar) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3KeepObjectDie::RA3KeepObjectDie(Thing *thing, const ModuleData *moduleData)
	: RA3DieModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3KeepObjectDie::~RA3KeepObjectDie()
{
}

//-------------------------------------------------------------------------------------------------
/// 0x7523E0 (RA3 E2) / 0x609D71 (CC3 E2): when applicable, destroys the object immediately if its
/// controlling player is defeated/inactive; otherwise leaves the object alive as an
/// isEffectivelyDead() husk and sets timed MODELCONDITION_COLLAPSING for CollapsingTime.
void RA3KeepObjectDie::onDie(const DamageInfo *damageInfo)
{
	if (!isDieApplicable(damageInfo))
		return;

	Object *obj = getObject();
	if (obj == nullptr)
		return;

	const Player *player = obj->getControllingPlayer();
	if (player != nullptr && !player->isPlayerActive())
	{
		TheGameLogic->destroyObject(obj);
		return;
	}

	const RA3KeepObjectDieModuleData *d = getRA3KeepObjectDieModuleData();
	if (d->m_stayOnRadar && TheRadar != nullptr)
		TheRadar->addObject(obj);
	const Int secs = (Int)d->m_collapsingTimeSeconds;
	const Int frames = secs * (Int)LOGICFRAMES_PER_SECOND;
	if (frames > 0 && TheGameLogic != nullptr)
		RA3WeaponStatuses::setTimedCondition(obj, MODELCONDITION_COLLAPSING, TheGameLogic->getFrame() + (UnsignedInt)frames);
}

//-------------------------------------------------------------------------------------------------
Bool RA3KeepObjectDie::keepsOnRadar(const Object *obj, const DamageInfo *damageInfo)
{
	if (obj == nullptr)
		return FALSE;
	static const NameKeyType ra3Key = NAMEKEY("RA3KeepObjectDie");
	static const NameKeyType cc3Key = NAMEKEY("CC3KeepObjectDie");
	for (BehaviorModule **m = obj->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
	{
		const NameKeyType k = (*m)->getModuleNameKey();
		if (k != ra3Key && k != cc3Key)
			continue;
		const RA3KeepObjectDie *kod = static_cast<const RA3KeepObjectDie *>(*m);
		const RA3KeepObjectDieModuleData *d = kod->getRA3KeepObjectDieModuleData();
		if (d->m_stayOnRadar && (damageInfo == nullptr || d->isDieApplicable(obj, damageInfo)))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3KeepObjectDie::crc(Xfer *xfer)
{
	RA3DieModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3KeepObjectDie::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3DieModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3KeepObjectDie::loadPostProcess()
{
	RA3DieModule::loadPostProcess();
}
