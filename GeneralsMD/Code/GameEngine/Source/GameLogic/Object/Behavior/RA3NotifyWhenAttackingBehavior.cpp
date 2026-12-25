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
#include "Common/DrawModule.h"
#include "Common/SageGame.h"

#include "GameLogic/Module/RA3NotifyWhenAttackingBehavior.h"
#include "Common/Energy.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AttackAssistResponseBehavior.h"
#include "GameLogic/Module/RA3LaserStateModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameClient/Drawable.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include <cstdio>
#include <cstdlib>

static Bool ra3NotifyAttackOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NOTIFY_ATTACK_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static Bool ra3NotifyDismaskOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NOTIFY_DISMASK_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static Bool ra3PowerDownAllOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_POWERDOWN_ALL_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static Bool ra3NotifyFilterExactOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NOTIFY_FILTER_EXACT_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (71C650's C1CC34 and 77C540's C1CC44, E1: KindOf 9, STRUCTURE) buildings are friends of another sort: linkBuildings. (Uprising: not read.)
/// GGC_RA3_NOTIFY_LINKS_OLD=1: all are told alike
static Bool linksBuildings()
{
	return ra3NotifyFilterExactOn() && Sage::currentGame() == Sage::Game::RedAlert3 &&
		RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_NOTIFY_LINKS_OLD") );
}

static Bool ra3AssistLog()
{
	static const Bool on = getenv("GGC_RA3_ASSIST_LOG") != nullptr && getenv("GGC_RA3_ASSIST_LOG")[0] == '1';
	return on;
}

static void parseRA3NotifyFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

void RA3NotifyWhenAttackingBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RA3NotifyRadius", INI::parseReal, nullptr, offsetof(RA3NotifyWhenAttackingBehaviorModuleData, m_notifyRadius) },
		{ "RA3NotifyMaxFriends", INI::parseInt, nullptr, offsetof(RA3NotifyWhenAttackingBehaviorModuleData, m_notifyMax) },
		{ "RA3NotifyWeaponSlotType", INI::parseInt, nullptr, offsetof(RA3NotifyWhenAttackingBehaviorModuleData, m_notifySlotType) },
		{ "RA3NotifyMobileFriends", INI::parseBool, nullptr, offsetof(RA3NotifyWhenAttackingBehaviorModuleData, m_notifyMobile) },
		{ "RA3NotifyIgnoreDisabled", INI::parseBool, nullptr, offsetof(RA3NotifyWhenAttackingBehaviorModuleData, m_notifyIgnoreDisabled) },
		{ "RA3NotifyFriends", INI::parseAsciiStringVector, nullptr, offsetof(RA3NotifyWhenAttackingBehaviorModuleData, m_notifyFriends) },
		{ "RA3NotifyFilter", parseRA3NotifyFilter, nullptr, offsetof(RA3NotifyWhenAttackingBehaviorModuleData, m_notifyFilter) },
		{ "RA3NotifyAssistModuleId", INI::parseAsciiString, nullptr, offsetof(RA3NotifyWhenAttackingBehaviorModuleData, m_assistModuleId) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3NotifyWhenAttackingBehavior::RA3NotifyWhenAttackingBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3NotifyWhenAttackingBehavior::~RA3NotifyWhenAttackingBehavior() {}

Bool RA3NotifyWhenAttackingBehavior::notifies() const
{
	return getRA3NotifyWhenAttackingBehaviorModuleData()->m_notifyRadius > 0.0f && ra3NotifyAttackOn();
}

void RA3NotifyWhenAttackingBehavior::onObjectCreated()
{
	if (notifies())
		TheGameLogic->friend_awakenUpdateModule(getObject(), this, TheGameLogic->getFrame() + 1);
}

void RA3NotifyWhenAttackingBehavior::notifyFriends(Bool on)
{
	Object *obj = getObject();
	const RA3NotifyWhenAttackingBehaviorModuleData *d = getRA3NotifyWhenAttackingBehaviorModuleData();
	const Bool exactFilter = ra3NotifyFilterExactOn();
	PartitionFilterAlive filterAlive;
	PartitionFilter *filters[] = { &filterAlive, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_notifyRadius, FROM_CENTER_2D, filters,
		ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	for (Object *f = iter->first(); f != nullptr; f = iter->next())
	{
		if (f == obj)
			continue;
		if (exactFilter)
		{
			if (f->isEffectivelyDead() || f->testStatus(OBJECT_STATUS_MASKED) || (f->isKindOf(KINDOF_STRUCTURE) && linksBuildings()))
				continue;
			if (d->m_notifyFilter.isSet() && !d->m_notifyFilter.matches(f, obj))
				continue;
			if (!RA3AttackAssistResponseBehavior::hasAssist(f))
				continue;
		}
		else
		{
			if (obj->getRelationship(f) != ALLIES)
				continue;
			Bool listed = FALSE;
			for (const AsciiString &n : d->m_notifyFriends)
				if (f->getTemplate()->getName() == n)
					listed = TRUE;
			if (!listed)
				continue;
		}
		if (on)
		{
			if (m_notifyCount >= d->m_notifyMax)
				break;
			if (RA3AttackAssistResponseBehavior::assistStart(f, obj))
				++m_notifyCount;
		}
		else if (RA3AttackAssistResponseBehavior::ra3AssistExactOn())
		{
			if (m_notifyCount > 0 && RA3AttackAssistResponseBehavior::assistOff(f))
				--m_notifyCount;
		}
		else if (m_notifyCount > 0 && RA3AttackAssistResponseBehavior::assistStop(f))
			--m_notifyCount;
	}
}

/** (77C540, 762250, E1) the buildings linked to it: 1.12 makes the list as either is finished, each in the other's; they do not move, so it is
	* looked up here when it is needed (one that has changed sides since would still be in 1.12's) */
std::vector<Object *> RA3NotifyWhenAttackingBehavior::linkedBuildings() const
{
	std::vector<Object *> all;
	Object *obj = const_cast<Object *>(getObject());
	const RA3NotifyWhenAttackingBehaviorModuleData *d = getRA3NotifyWhenAttackingBehaviorModuleData();
	PartitionFilterAlive filterAlive;
	PartitionFilter *filters[] = { &filterAlive, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_notifyRadius, FROM_CENTER_2D, filters,
		ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	for (Object *f = iter->first(); f != nullptr; f = iter->next())
		if (f != obj && f->isKindOf(KINDOF_STRUCTURE) && RA3AttackAssistResponseBehavior::hasAssist(f) &&
			(!d->m_notifyFilter.isSet() || d->m_notifyFilter.matches(f, obj)))
			all.push_back(f);
	return all;
}

/** (7C4400, E1) as it turns on or off: each of them that does nothing, or is at it already, gets it for its target, or none, and its beam 1 goes to
	* it or ends. None of them counts for MaxFriendsToNotify; one without a LaserState 1 (a Tesla Coil) does nothing. 1.12 gives only the target,
	* and its weapon sets fire at a target whatever the AI does; ours fire from an attack, so it is told to attack (assistStart) */
void RA3NotifyWhenAttackingBehavior::linkBuildings(Bool on)
{
	enum { LINK = 1, BEAM_FRAMES = 1000 };
	Object *obj = getObject();
	for (Object *f : linkedBuildings())
	{
		const AIUpdateInterface *ai = f->getAI();
		if (ai == nullptr || (!ai->isIdle() && ai->getCurrentVictim() != obj) || !RA3LaserStateModule::has(f, LINK))
			continue;
		if (on)
			RA3AttackAssistResponseBehavior::assistStart(f, obj);
		else
			RA3AttackAssistResponseBehavior::assistOff(f);
		if (Drawable *draw = f->getDrawable())
			for (DrawModule **m = draw->getDrawModules(); *m != nullptr; ++m)
				if (LaserBeamDrawInterface *beam = (*m)->getLaserBeamDrawInterface())
					beam->activateLaser(LINK, PRIMARY_WEAPON, obj->getID(), *obj->getPosition(), on ? BEAM_FRAMES : 0, 0.0f);
	}
}

/// (72CD70, E1) at an attack order they are told as the others are, and do count
void RA3NotifyWhenAttackingBehavior::notifyBuildings()
{
	const Int most = getRA3NotifyWhenAttackingBehaviorModuleData()->m_notifyMax;
	for (Object *f : linkedBuildings())
		if (m_notifyOn)
			m_notifyCount += m_notifyCount < most && RA3AttackAssistResponseBehavior::assistStart(f, getObject()) ? 1 : 0;
		else
			m_notifyCount -= m_notifyCount > 0 && RA3AttackAssistResponseBehavior::assistOff(f) ? 1 : 0;
}

/// 72CD70 (E1) from the attack order: the friends' list made again, and each told, or let go, by what it last said (+65)
void RA3NotifyWhenAttackingBehavior::onAttackOrder( Object *obj )
{
	static const NameKeyType key = NAMEKEY("RA3NotifyWhenAttackingBehavior");
	RA3NotifyWhenAttackingBehavior *module = static_cast<RA3NotifyWhenAttackingBehavior *>(obj->findUpdateModule(key));
	if (module != nullptr && module->notifies())
	{
		module->notifyFriends(module->m_notifyOn);
		if (linksBuildings())
			module->notifyBuildings();
	}
}

void RA3NotifyWhenAttackingBehavior::notifyStep()
{
	Object *obj = getObject();
	const RA3NotifyWhenAttackingBehaviorModuleData *d = getRA3NotifyWhenAttackingBehaviorModuleData();
	if (ra3NotifyDismaskOn() && !MAKE_DISABLED_MASK( DISABLED_UNDERPOWERED ).testForAll(obj->getDisabledFlags()))
		return;
	WeaponSlotType slot = PRIMARY_WEAPON;
	Weapon *w = obj->getCurrentWeapon(&slot);
	if (w == nullptr || (Int)slot != d->m_notifySlotType)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	AIUpdateInterface *reqAi = obj->getAI();
	Bool request = (RA3Weapon::orNone(w).ra3RequestFrame() != 0 && RA3Weapon::orNone(w).ra3RequestFrame() + 1 >= now) ||
		(reqAi != nullptr && (reqAi->getCurrentVictim() != nullptr || reqAi->getCurrentVictimPos() != nullptr) &&
		 obj->testStatus(OBJECT_STATUS_IS_ATTACKING));
	if (RA3Weapon::orNone(w).ra3TargetLost())
		request = FALSE;
	Bool flip;
	if (d->m_notifyMobile && m_notifyOn)
	{
		notifyFriends(TRUE);
		flip = request != m_notifyOn;
	}
	else
		flip = (w->getStatus() == PRE_ATTACK) != m_notifyOn;
	if (obj->isDisabled() && m_notifyOn && d->m_notifyIgnoreDisabled)
		flip = TRUE;
	if (flip)
	{
		m_notifyOn = !m_notifyOn;
		if (linksBuildings())
			linkBuildings(m_notifyOn);
		notifyFriends(m_notifyOn);
	}
	if (!d->m_notifyIgnoreDisabled)
		return;
	const Bool has200 = RA3WeaponStatuses::isOn(obj, "IGNORING_POWER_DOWN");
	if (obj->isDisabled())
	{
		if (has200)
			obj->clearDisabled(DISABLED_UNDERPOWERED);
		else if (AIUpdateInterface *ai = obj->getAI())
		{
			RA3Weapon::orNone(w).ra3MarkTargetLost(obj);
			ai->setCurrentVictim(nullptr);
			ai->aiIdle(CMD_FROM_AI);
		}
	}
	else if (ra3PowerDownAllOn() && !has200 && obj->getControllingPlayer() != nullptr &&
		!obj->getControllingPlayer()->getEnergy()->hasSufficientPower())
	{
		if (ra3AssistLog())
			fprintf(stderr, "[powerdown] f%u %s %u: its player's objects powered down again (845320)\n", now,
				obj->getTemplate()->getName().str(), (unsigned)obj->getID());
		RA3Player::of(obj->getControllingPlayer())->ra3PowerDownAll();
	}
	else if (!has200 && obj->getControllingPlayer() != nullptr && !obj->getControllingPlayer()->getEnergy()->hasSufficientPower() &&
		obj->isKindOf(KINDOF_POWERED) && !RA3WeaponStatuses::isOn(obj, "USER_POWERED_DOWN"))
		obj->setDisabled(DISABLED_UNDERPOWERED);
}

UpdateSleepTime RA3NotifyWhenAttackingBehavior::update()
{
	if (!notifies())
		return UPDATE_SLEEP_FOREVER;
	notifyStep();
	return UPDATE_SLEEP_NONE;
}

DisabledMaskType RA3NotifyWhenAttackingBehavior::getDisabledTypesToProcess() const
{
	return notifies() ? DISABLEDMASK_ALL : UpdateModule::getDisabledTypesToProcess();
}

void RA3NotifyWhenAttackingBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void RA3NotifyWhenAttackingBehavior::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_notifyOn );
	xfer->xferInt( &m_notifyCount );
}

void RA3NotifyWhenAttackingBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
