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
#include "Common/LogicSwitch.h"

#include "GameLogic/Module/RA3AimWeaponBehavior.h"
#include "Common/GlobalData.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

void RA3AimWeaponBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RA3AimLow", INI::parseReal, nullptr, offsetof(RA3AimWeaponBehaviorModuleData, m_aimLowThreshold) },
		{ "RA3AimHigh", INI::parseReal, nullptr, offsetof(RA3AimWeaponBehaviorModuleData, m_aimHighThreshold) },
		{ "RA3AimNear", INI::parseReal, nullptr, offsetof(RA3AimWeaponBehaviorModuleData, m_aimNearDistance) },
		{ "RA3AimFar", INI::parseReal, nullptr, offsetof(RA3AimWeaponBehaviorModuleData, m_aimFarDistance) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3AimWeaponBehavior::RA3AimWeaponBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3AimWeaponBehavior::~RA3AimWeaponBehavior() {}

Bool RA3AimWeaponBehavior::ra3AimWeaponOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AIM_WEAPON_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void RA3AimWeaponBehavior::onObjectCreated()
{
	if (ra3AimWeaponOn())
	{
		m_aimDue = TheGameLogic->getFrame() + 1;
		TheGameLogic->friend_awakenUpdateModule(getObject(), this, m_aimDue);
	}
}

UnsignedInt RA3AimWeaponBehavior::aimStep()
{
	Object *obj = getObject();
	const RA3AimWeaponBehaviorModuleData *d = getRA3AimWeaponBehaviorModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const AIUpdateInterface *ai = obj->getAI();
	const Coord3D *at = nullptr;
	if (ai != nullptr)
		at = ai->getCurrentVictim() != nullptr ? ai->getCurrentVictim()->getPosition() : ai->getCurrentVictimPos();
	Bool high = FALSE;
	Real slope = 0.0f;
	if (at != nullptr)
	{
		const Coord3D *own = obj->getPosition();
		const Real dx = at->x - own->x, dy = at->y - own->y;
		Real flat = sqrtf(dx * dx + dy * dy);
		if (flat < 10.0f)
			flat = 10.0f;
		slope = (at->z - own->z) / flat;
		high = slope > d->m_aimHighThreshold;
	}
	const Bool was = obj->getDrawable() != nullptr && obj->getDrawable()->getModelConditionFlags().test(MODELCONDITION_AIM_HIGH);
	if (high && !was)
		obj->setModelConditionState(MODELCONDITION_AIM_HIGH);
	else if (!high && was)
		obj->clearModelConditionState(MODELCONDITION_AIM_HIGH);
	static const Bool log = getenv("GGC_RA3_WEAPON_MC_LOG") != nullptr && getenv("GGC_RA3_WEAPON_MC_LOG")[0] == '1';
	if (log && high != was)
		fprintf(stderr, "[wmc] f%u %u %s AIM_HIGH %s (slope %.3f)\n", now, (unsigned)obj->getID(), obj->getTemplate()->getName().str(),
			high ? "on" : "off", slope);
	return now + 7;
}

UpdateSleepTime RA3AimWeaponBehavior::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_aimDue != 0 && m_aimDue <= now)
		m_aimDue = aimStep();
	if (m_aimDue == 0)
		return UPDATE_SLEEP_FOREVER;
	return m_aimDue > now ? UPDATE_SLEEP(m_aimDue - now) : UPDATE_SLEEP_NONE;
}

void RA3AimWeaponBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void RA3AimWeaponBehavior::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_aimDue );
}

void RA3AimWeaponBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
