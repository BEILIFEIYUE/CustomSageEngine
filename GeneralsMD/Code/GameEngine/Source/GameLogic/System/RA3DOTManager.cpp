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
// RA3DOTManager.cpp -- Standalone 1:1 Red Alert 3 / Uprising Damage-Over-Time
// manager (decoupled from SageAttributeModifierPool).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3DOTManager.h"
#include "GameLogic/RA3ArmorTemplate.h"

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <cstdio>
#include <cstdlib>

RA3DOTManager *TheRA3DOTManager = nullptr;

//-------------------------------------------------------------------------------------------------
RA3DOTManager::RA3DOTManager()
{
}

//-------------------------------------------------------------------------------------------------
RA3DOTManager::~RA3DOTManager()
{
	m_entriesByObject.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3DOTManager::init()
{
	m_entriesByObject.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3DOTManager::reset()
{
	m_entriesByObject.clear();
}

//-------------------------------------------------------------------------------------------------
// (4F7320 EventTree_putDue, 4D4EC0 Event_outranks)
void RA3DOTManager::put(ObjectID victimID, const Entry &entry)
{
	std::map<ObjectID, Entry>::iterator it = m_entriesByObject.find(victimID);
	if (it == m_entriesByObject.end())
	{
		m_entriesByObject[victimID] = entry;
		return;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	// (4D4EC0, E2: the event's +160, when it is over, not its +164, the next hit) the one with more left to do: the same one again starts anew,
	// whose it is now. GGC_RA3_DOT_RANK_OLD=1: by the next hit
	const Bool byEnd = RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_DOT_RANK_OLD"));
	auto left = [now, byEnd](const Entry &e) { return (double)(byEnd ? (e.until != 0 ? e.until - now : 0u) : e.next - now) * e.damage; };
	if (left(entry) > left(it->second))
		it->second = entry;
}

//-------------------------------------------------------------------------------------------------
void RA3DOTManager::addDOT(Object *victim, Real damage, UnsignedInt interval, UnsignedInt frames,
	ObjectID sourceID, Int damageType, Int deathType, Bool removeIfHealed, Int damageFXType)
{
	if (!victim || victim->getID() == INVALID_ID || !TheGameLogic)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	Entry d;
	d.damage = damage;
	d.interval = interval ? interval : 1u;
	d.next = now + d.interval;
	d.until = frames ? (now + frames) : 0u;
	d.source = sourceID;
	d.damageType = damageType;
	d.deathType = deathType;
	d.damageFXType = damageFXType;
	d.removeIfHealed = removeIfHealed;
	put(victim->getID(), d);
}

//-------------------------------------------------------------------------------------------------
Bool RA3DOTManager::hasDOT(const Object *victim) const
{
	return victim && m_entriesByObject.find(victim->getID()) != m_entriesByObject.end();
}

//-------------------------------------------------------------------------------------------------
void RA3DOTManager::clearForObject(ObjectID victimID)
{
	m_entriesByObject.erase(victimID);
}

//-------------------------------------------------------------------------------------------------
void RA3DOTManager::onHealed(const Object *victim)
{
	if (!victim)
		return;
	std::map<ObjectID, Entry>::iterator it = m_entriesByObject.find(victim->getID());
	if (it != m_entriesByObject.end() && it->second.removeIfHealed)
		m_entriesByObject.erase(it);
}

//-------------------------------------------------------------------------------------------------
void RA3DOTManager::hit(Object *victim, const Entry &d, UnsignedInt now)
{
	DamageInfo info;
	info.in.m_damageType = (DamageType)d.damageType;
	info.in.m_deathType = (DeathType)d.deathType;
	info.in.m_sourceID = d.source;
	const Object *source = TheGameLogic->findObjectByID(d.source);
	info.in.m_sourcePlayerMask = (source && source->getControllingPlayer())
		? source->getControllingPlayer()->getPlayerMask()
		: 0;
	info.in.m_amount = d.damage;
	RA3DamageHitScope fx(d.damageFXType);
	victim->attemptDamage(&info);
	static const bool log = getenv("GGC_RA3_DAMAGE") && getenv("GGC_RA3_DAMAGE")[0] == '1';
	if (log)
		fprintf(stderr, "[ra3damage] frame %u DOT on %s %u: %.2f, dealt %.2f\n",
			now, victim->getTemplate()->getName().str(), (unsigned)victim->getID(),
			d.damage, info.out.m_actualDamageDealt);
}

//-------------------------------------------------------------------------------------------------
/** (4E91F0) in the victims' order: one that is gone is dropped; the hit when it is due; then a dead one (+0x471 bit 0), or one
	* whose time is up, is dropped */
void RA3DOTManager::update()
{
	if (m_entriesByObject.empty() || !TheGameLogic)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	std::vector<ObjectID> ids;
	ids.reserve(m_entriesByObject.size());
	for (const std::pair<const ObjectID, Entry> &kv : m_entriesByObject)
		ids.push_back(kv.first);

	for (ObjectID id : ids)
	{
		std::map<ObjectID, Entry>::iterator it = m_entriesByObject.find(id);
		if (it == m_entriesByObject.end())	// (dropped by another's hit)
			continue;
		Object *obj = TheGameLogic->findObjectByID(id);
		if (obj && now >= it->second.next)
		{
			const Entry d = it->second;	// (the hit may drop it)
			it->second.next = now + d.interval;
			hit(obj, d, now);
			it = m_entriesByObject.find(id);
			if (it == m_entriesByObject.end())
				continue;
		}
		if (!obj || obj->isEffectivelyDead() || (it->second.until && now >= it->second.until))
			m_entriesByObject.erase(it);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3DOTManager::xferObjectDOTs(Xfer *xfer, ObjectID victimID)
{
	if (!xfer || xfer->getXferMode() != XFER_LOAD)
		return;
	UnsignedShort count = 0;
	xfer->xferUnsignedShort(&count);
	for (UnsignedShort i = 0; i < count; ++i)
	{
		Entry d;
		Real health = 0.0f;	// (what it had after the last hit: no more used)
		xfer->xferReal(&d.damage);
		xfer->xferUnsignedInt(&d.interval);
		xfer->xferUnsignedInt(&d.next);
		xfer->xferUnsignedInt(&d.until);
		xfer->xferObjectID(&d.source);
		xfer->xferInt(&d.damageType);
		xfer->xferInt(&d.deathType);
		xfer->xferBool(&d.removeIfHealed);
		xfer->xferReal(&health);
		if (victimID != INVALID_ID)
			m_entriesByObject[victimID] = d;
	}
}

//-------------------------------------------------------------------------------------------------
/// (the original's: 4F7410)
void RA3DOTManager::xferAll(Xfer *xfer)
{
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UnsignedInt count = (UnsignedInt)m_entriesByObject.size();
	xfer->xferUnsignedInt(&count);
	auto one = [xfer](ObjectID &id, Entry &d)
	{
		xfer->xferObjectID(&id);
		xfer->xferReal(&d.damage);
		xfer->xferUnsignedInt(&d.interval);
		xfer->xferUnsignedInt(&d.next);
		xfer->xferUnsignedInt(&d.until);
		xfer->xferObjectID(&d.source);
		xfer->xferInt(&d.damageType);
		xfer->xferInt(&d.deathType);
		xfer->xferInt(&d.damageFXType);
		xfer->xferBool(&d.removeIfHealed);
	};
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_entriesByObject.clear();
		for (UnsignedInt i = 0; i < count; ++i)
		{
			ObjectID id = INVALID_ID;
			Entry d;
			one(id, d);
			m_entriesByObject[id] = d;
		}
	}
	else
		for (std::pair<const ObjectID, Entry> &kv : m_entriesByObject)
		{
			ObjectID id = kv.first;
			one(id, kv.second);
		}
}

//-------------------------------------------------------------------------------------------------
void RA3DOTManager::addDamageOverTime(Object *victim, Real damage, UnsignedInt interval, UnsignedInt frames,
	ObjectID sourceID, Int damageType, Int deathType, Bool removeIfHealed, Int damageFXType)
{
	if (TheRA3DOTManager)
		TheRA3DOTManager->addDOT(victim, damage, interval, frames, sourceID, damageType, deathType, removeIfHealed, damageFXType);
}

//-------------------------------------------------------------------------------------------------
Bool RA3DOTManager::hasDamageOverTime(const Object *victim)
{
	return TheRA3DOTManager ? TheRA3DOTManager->hasDOT(victim) : FALSE;
}
