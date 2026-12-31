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


// RA3LoseHealthUpdate.cpp -- health lost while a status is on (RA3LoseHealthUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_DEATH_NAMES

#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3LoseHealthUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "Common/LogicSwitch.h"	// (rules 4, E153 12-05, package 9 Kirov: BHR-5)
#include "Common/Player.h"
#include "GameLogic/RA3Pathfinder.h"	// (rules 4, E153 12-05) RA3Pathfinder::ra3Rules4Game
#include "GameLogic/Module/BodyModule.h"	// (rules 4, E153 12-05) HealthTrigger's ratio
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <algorithm>

namespace
{
const UnsignedInt STEP_FRAMES = 5;
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3LoseHealthUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "DamagePerSecond", INI::parseReal, nullptr, offsetof(RA3LoseHealthUpdateModuleData, m_damagePerSecond) },
		{ "DeathType", INI::parseIndexList, TheDeathNames, offsetof(RA3LoseHealthUpdateModuleData, m_deathType) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LoseHealthUpdateModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LoseHealthUpdateModuleData, m_forbiddenStatus) },
		{ "RA3HealthTrigger", INI::parseReal, nullptr, offsetof(RA3LoseHealthUpdateModuleData, m_ra3HealthTrigger) },	// (E153 12-05, BHR-5)
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LoseHealthUpdate::RA3LoseHealthUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	// (rules 4, E153 12-05, BHR-5: 6F35F0 E1) asleep from birth till its toggle state's list wakes it; CSE_RA3_LOSEHEALTH_TICK_OLD=1:
	// every 5 frames from birth, as before
	setWakeFrame(getObject(), ra3TickOn() ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP(STEP_FRAMES));
}

//-------------------------------------------------------------------------------------------------
RA3LoseHealthUpdate::~RA3LoseHealthUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3LoseHealthUpdate::update()
{
	if (ra3TickOn())
		return ra3Tick();	// (rules 4, E153 12-05, package 9 Kirov: BHR-5)
	const RA3LoseHealthUpdateModuleData *d = getRA3LoseHealthUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			return UPDATE_SLEEP(STEP_FRAMES);
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			return UPDATE_SLEEP(STEP_FRAMES);
	DamageInfo damage;
	damage.in.m_damageType = DAMAGE_UNRESISTABLE;
	damage.in.m_deathType = d->m_deathType;
	damage.in.m_sourceID = obj->getID();
	if (obj->getControllingPlayer())
		damage.in.m_sourcePlayerMask = obj->getControllingPlayer()->getPlayerMask();
	damage.in.m_amount = d->m_damagePerSecond * (Real)STEP_FRAMES / (Real)LOGICFRAMES_PER_SECOND;
	obj->attemptDamage(&damage);
	return UPDATE_SLEEP(STEP_FRAMES);
}

//-------------------------------------------------------------------------------------------------
/// (C2AD28's slot 8: 7114B0, E1) under HELD too. CSE_RA3_LOSEHEALTH_HELD_OLD=1: under no disabling
DisabledMaskType RA3LoseHealthUpdate::getDisabledTypesToProcess() const
{
	return ra3TickOn() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_LOSEHEALTH_HELD_OLD")) ? MAKE_DISABLED_MASK(DISABLED_HELD) : DISABLEDMASK_NONE;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E153 12-05, package 9 Kirov: BHR-5; claude_docs/pkg9_1205.md) CSE_RA3_LOSEHEALTH_TICK_OLD (=1: as before)
Bool RA3LoseHealthUpdate::ra3TickOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_LOSEHEALTH_TICK_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3LoseHealthUpdate::ra3ListWake( Object *obj, Bool on )
{
	static const NameKeyType key = NAMEKEY("RA3LoseHealthUpdate");
	if (obj == nullptr)
		return;
	if (RA3LoseHealthUpdate *m = static_cast<RA3LoseHealthUpdate *>(obj->findUpdateModule(key)))
		m->setWakeFrame(obj, on ? UPDATE_SLEEP(1) : UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
Bool RA3LoseHealthUpdate::ra3Validated() const
{
	const RA3LoseHealthUpdateModuleData *d = getRA3LoseHealthUpdateModuleData();
	const Object *obj = getObject();
	// (6EA2A0 E1) none of the forbidden ones, and any one of the required, when there are some
	const auto on = [obj](const AsciiString &status) { return RA3WeaponStatuses::isOn(obj, status.str()); };
	if (std::any_of(d->m_forbiddenStatus.begin(), d->m_forbiddenStatus.end(), on))
		return FALSE;
	return d->m_requiredStatus.empty() || std::any_of(d->m_requiredStatus.begin(), d->m_requiredStatus.end(), on);
}

//-------------------------------------------------------------------------------------------------
Real RA3LoseHealthUpdate::ra3HealthRatio() const
{
	const BodyModuleInterface *body = getObject()->getBodyModule();
	const Real maxHealth = body != nullptr ? body->getMaxHealth() : 0.0f;
	return maxHealth > 0.0f ? body->getHealth() / maxHealth : 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, BHR-5; 6F36D0 E1) validated: UNRESISTABLE, its DeathType, DPS / trunc(15 x G) this frame, again the next; not: a look
	again in trunc(15 x G) frames */
UpdateSleepTime RA3LoseHealthUpdate::ra3Tick()
{
	const RA3LoseHealthUpdateModuleData *d = getRA3LoseHealthUpdateModuleData();
	Object *obj = getObject();
	if (!ra3Validated())
		return UPDATE_SLEEP(15);
	DamageInfo damage;
	damage.in.m_damageType = DAMAGE_UNRESISTABLE;
	damage.in.m_deathType = d->m_deathType;
	damage.in.m_sourceID = obj->getID();
	if (obj->getControllingPlayer())
		damage.in.m_sourcePlayerMask = obj->getControllingPlayer()->getPlayerMask();
	damage.in.m_amount = d->m_damagePerSecond / 15.0f;
	obj->attemptDamage(&damage);
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, BHR-5; 6F3820 E1) hit: asleep (its wake later than the next frame), validated and HealthTrigger above health / max
	-> the next frame */
void RA3LoseHealthUpdate::onDamage( DamageInfo * )
{
	if (!ra3TickOn())
		return;
	if ((UnsignedInt)getWakeFrame() > 1 && ra3Validated() && getRA3LoseHealthUpdateModuleData()->m_ra3HealthTrigger > ra3HealthRatio())
		setWakeFrame(getObject(), UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, BHR-5; 6F3890 E1 + E2: the body's healing, 7650A8) healed: awake and health / max above HealthTrigger -> validated: the
	next frame, else asleep for good */
void RA3LoseHealthUpdate::onHealing( DamageInfo * )
{
	if (!ra3TickOn())
		return;
	if ((UnsignedInt)getWakeFrame() <= 1 && ra3HealthRatio() > getRA3LoseHealthUpdateModuleData()->m_ra3HealthTrigger)
		setWakeFrame(getObject(), ra3Validated() ? UPDATE_SLEEP(1) : UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
void RA3LoseHealthUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3LoseHealthUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3LoseHealthUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
