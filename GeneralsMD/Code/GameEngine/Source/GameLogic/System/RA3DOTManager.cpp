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
// manager (decoupled from RA3AttributeModifierPool).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3DOTManager.h"

#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"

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
void RA3DOTManager::addDOT(Object *victim, Real damage, UnsignedInt interval, UnsignedInt frames,
	ObjectID sourceID, Int damageType, Int deathType, Bool removeIfHealed)
{
	if (!victim || victim->getID() == INVALID_ID || !TheGameLogic)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	Entry d;
	d.damage = damage;
	d.interval = interval ? interval : 1u;
	d.next = now;
	d.until = frames ? (now + frames) : 0u;
	d.source = sourceID;
	d.damageType = damageType;
	d.deathType = deathType;
	d.removeIfHealed = removeIfHealed;
	d.health = victim->getBodyModule() ? victim->getBodyModule()->getHealth() : 0.0f;
	m_entriesByObject[victim->getID()].push_back(d);
}

//-------------------------------------------------------------------------------------------------
Bool RA3DOTManager::hasDOT(const Object *victim) const
{
	if (!victim || victim->getID() == INVALID_ID)
		return FALSE;
	std::map<ObjectID, std::vector<Entry> >::const_iterator it = m_entriesByObject.find(victim->getID());
	return (it != m_entriesByObject.end() && !it->second.empty()) ? TRUE : FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3DOTManager::clearForObject(ObjectID victimID)
{
	if (victimID != INVALID_ID)
		m_entriesByObject.erase(victimID);
}

//-------------------------------------------------------------------------------------------------
void RA3DOTManager::tickObject(Object *obj, UnsignedInt now)
{
	if (!obj || obj->getID() == INVALID_ID)
		return;
	std::map<ObjectID, std::vector<Entry> >::iterator it = m_entriesByObject.find(obj->getID());
	if (it == m_entriesByObject.end())
		return;
	std::vector<Entry> &dots = it->second;
	for (size_t i = 0; i < dots.size() && !obj->isEffectivelyDead();)
	{
		Entry &d = dots[i];
		const BodyModuleInterface *body = obj->getBodyModule();
		const Real health = body ? body->getHealth() : 0.0f;
		if ((d.until && now >= d.until) || (d.removeIfHealed && health > d.health))
		{
			dots.erase(dots.begin() + i);
			continue;
		}
		if (now >= d.next)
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
			obj->attemptDamage(&info);
			static const bool log = getenv("GGC_RA3_DAMAGE") && getenv("GGC_RA3_DAMAGE")[0] == '1';
			if (log)
				fprintf(stderr, "[ra3damage] frame %u DOT on %s %u: %.2f, dealt %.2f\n",
					now, obj->getTemplate()->getName().str(), (unsigned)obj->getID(),
					d.damage, info.out.m_actualDamageDealt);
			d.next = now + d.interval;
			d.health = obj->getBodyModule() ? obj->getBodyModule()->getHealth() : 0.0f;
		}
		++i;
	}
	if (obj->isEffectivelyDead() || dots.empty())
		m_entriesByObject.erase(it);
}

//-------------------------------------------------------------------------------------------------
void RA3DOTManager::update()
{
	if (m_entriesByObject.empty() || !TheGameLogic)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	std::vector<ObjectID> ids;
	ids.reserve(m_entriesByObject.size());
	for (const std::pair<const ObjectID, std::vector<Entry> > &kv : m_entriesByObject)
		ids.push_back(kv.first);

	for (ObjectID id : ids)
	{
		Object *obj = TheGameLogic->findObjectByID(id);
		if (!obj || obj->isDestroyed() || obj->isEffectivelyDead())
		{
			m_entriesByObject.erase(id);
			continue;
		}
		tickObject(obj, now);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3DOTManager::xferObjectDOTs(Xfer *xfer, ObjectID victimID)
{
	if (!xfer || victimID == INVALID_ID)
		return;
	std::vector<Entry> temp;
	if (xfer->getXferMode() != XFER_LOAD)
	{
		std::map<ObjectID, std::vector<Entry> >::const_iterator it = m_entriesByObject.find(victimID);
		if (it != m_entriesByObject.end())
			temp = it->second;
	}
	UnsignedShort count = (UnsignedShort)temp.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		temp.resize(count);
	for (Entry &d : temp)
	{
		xfer->xferReal(&d.damage);
		xfer->xferUnsignedInt(&d.interval);
		xfer->xferUnsignedInt(&d.next);
		xfer->xferUnsignedInt(&d.until);
		xfer->xferObjectID(&d.source);
		xfer->xferInt(&d.damageType);
		xfer->xferInt(&d.deathType);
		xfer->xferBool(&d.removeIfHealed);
		xfer->xferReal(&d.health);
	}
	if (xfer->getXferMode() == XFER_LOAD)
	{
		if (temp.empty())
			m_entriesByObject.erase(victimID);
		else
			m_entriesByObject[victimID] = temp;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3DOTManager::addDamageOverTime(Object *victim, Real damage, UnsignedInt interval, UnsignedInt frames,
	ObjectID sourceID, Int damageType, Int deathType, Bool removeIfHealed)
{
	if (TheRA3DOTManager)
		TheRA3DOTManager->addDOT(victim, damage, interval, frames, sourceID, damageType, deathType, removeIfHealed);
}

//-------------------------------------------------------------------------------------------------
Bool RA3DOTManager::hasDamageOverTime(const Object *victim)
{
	return TheRA3DOTManager ? TheRA3DOTManager->hasDOT(victim) : FALSE;
}
