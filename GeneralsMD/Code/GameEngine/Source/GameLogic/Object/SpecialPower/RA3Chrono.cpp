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

// RA3Chrono.cpp -- the Allies' Chrono Swap and Chronal Rift (RA3Chrono.h, R6.7 (6))

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3Chrono.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"

namespace
{
const char *const ChronoModeNames[] = {"STORE", "TELEPORT", nullptr};

void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}
} // namespace

// ================================================================================================
// RA3ChronoSpecialPower
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3ChronoSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Mode", INI::parseIndexList, ChronoModeNames, offsetof(RA3ChronoSpecialPowerModuleData, m_mode) },
		{ "LinkID", INI::parseInt, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_linkID) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_radius) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_filter) },
		{ "RiftDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_riftDelay) },
		{ "RiftDuration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_riftDuration) },
		{ "SwapDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_swapDelay) },
		{ "OCL", INI::parseObjectCreationList, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ocl) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ChronoSpecialPower::RA3ChronoSpecialPower( Thing *thing, const ModuleData *moduleData ) : SpecialPowerModule( thing, moduleData ),
	m_stored(INVALID_ID), m_hasPlace(FALSE)
{
	m_place.zero();
}

//-------------------------------------------------------------------------------------------------
RA3ChronoSpecialPower::~RA3ChronoSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
/** A TELEPORT one's STORE one: on the same object, with the same LinkID */
//-------------------------------------------------------------------------------------------------
RA3ChronoSpecialPower *RA3ChronoSpecialPower::linkedStore() const
{
	const Int link = getRA3ChronoSpecialPowerModuleData()->m_linkID;
	static const NameKeyType key = NAMEKEY("RA3ChronoSpecialPower");
	for (BehaviorModule **m = getObject()->getBehaviorModules(); *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3ChronoSpecialPower *p = static_cast<RA3ChronoSpecialPower *>(*m);
		const RA3ChronoSpecialPowerModuleData *d = p->getRA3ChronoSpecialPowerModuleData();
		if (d->m_mode == 0 && d->m_linkID == link)
			return p;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	const RA3ChronoSpecialPowerModuleData *d = getRA3ChronoSpecialPowerModuleData();
	if (!obj || getObject()->isDisabled() || obj->isEffectivelyDead())
		return;
	if (d->m_filter.isSet() && !d->m_filter.matches(obj, getObject()))
		return;
	if (d->m_mode == 0 && d->m_radius > 0)
	{
		// a place: round the unit
		doSpecialPowerAtLocation(obj->getPosition(), INVALID_ANGLE, commandOptions);
		return;
	}
	SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	if (d->m_mode == 0)
	{
		// the Chrono Swap's first pick
		m_stored = obj->getID();
		return;
	}
	// the second: the stored one and this one change places
	RA3ChronoSpecialPower *store = linkedStore();
	Object *first = store ? TheGameLogic->findObjectByID(store->storedObject()) : nullptr;
	if (store)
		store->clearStored();
	RA3ChronoUpdate *chrono = RA3ChronoUpdate::of(getObject());
	if (first && first != obj && !first->isEffectivelyDead() && chrono)
		chrono->startSwap(first->getID(), obj->getID(), d->m_swapDelay);
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	const RA3ChronoSpecialPowerModuleData *d = getRA3ChronoSpecialPowerModuleData();
	if (!loc || getObject()->isDisabled())
		return;
	SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
	RA3ChronoUpdate *chrono = RA3ChronoUpdate::of(getObject());
	if (d->m_ocl)
		ObjectCreationList::create(d->m_ocl, getObject(), loc, loc, INVALID_ANGLE);
	if (d->m_mode == 1)
	{
		RA3ChronoSpecialPower *store = linkedStore();
		Coord3D from;
		if (store && store->storedPlace(from))
		{
			// (R6.8) the Chronosphere: what is at the remembered place now goes there, as it stood
			const RA3ChronoSpecialPowerModuleData *sd = store->getRA3ChronoSpecialPowerModuleData();
			store->clearStored();
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&from, sd->m_radius, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
			MemoryPoolObjectHolder hold(iter);
			for (Object *o = iter->first(); o; o = iter->next())
			{
				if (o == getObject() || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_MASKED))
					continue;
				if (sd->m_filter.isSet() && !sd->m_filter.matches(o, getObject()))
					continue;
				Coord3D to = *loc;
				to.x += o->getPosition()->x - from.x;
				to.y += o->getPosition()->y - from.y;
				if (chrono)
					chrono->startMove(o->getID(), to, d->m_swapDelay);
			}
			return;
		}
		// the stored one goes there
		Object *first = store ? TheGameLogic->findObjectByID(store->storedObject()) : nullptr;
		if (store)
			store->clearStored();
		if (first && !first->isEffectivelyDead() && chrono)
			chrono->startMove(first->getID(), *loc, d->m_swapDelay);
		return;
	}
	// what the filter takes there (the Chronal Rift: out of time for a while)
	std::vector<ObjectID> ids;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(loc, d->m_radius, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == getObject() || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_MASKED))
			continue;
		if (d->m_filter.isSet() && !d->m_filter.matches(o, getObject()))
			continue;
		ids.push_back(o->getID());
	}
	if (d->m_riftDuration > 0 && chrono && !ids.empty())
		chrono->startRift(ids, d->m_riftDelay, d->m_riftDuration);
	else
	{
		// (R6.8) the Chronosphere's first pick: the place (what is there when the second comes goes)
		m_place = *loc;
		m_hasPlace = TRUE;
		m_stored = ids.empty() ? INVALID_ID : ids.front();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoSpecialPower::crc( Xfer *xfer )
{
	SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (R6.8) the place it remembers */
//-------------------------------------------------------------------------------------------------
void RA3ChronoSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerModule::xfer( xfer );
	xfer->xferObjectID( &m_stored );
	if (version >= 2)
	{
		xfer->xferCoord3D( &m_place );
		xfer->xferBool( &m_hasPlace );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoSpecialPower::loadPostProcess()
{
	SpecialPowerModule::loadPostProcess();
}

// ================================================================================================
// RA3ChronoUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
RA3ChronoUpdate::RA3ChronoUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3ChronoUpdate::~RA3ChronoUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3ChronoUpdate *RA3ChronoUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3ChronoUpdate");
	return obj ? static_cast<RA3ChronoUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** Out of time: hidden, held, not to be targeted, chosen, bumped into or hurt */
//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::setOutOfTime(Object *o, Bool on)
{
	o->setStatus(MAKE_OBJECT_STATUS_MASK3(OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_COLLISIONS), on);
	if (on)
	{
		o->setDisabled(DISABLED_HELD);
		TheGameLogic->deselectObject(o, PLAYERMASK_ALL, TRUE);
		if (AIUpdateInterface *ai = o->getAI())
			ai->aiIdle(CMD_FROM_AI);
	}
	else
		o->clearDisabled(DISABLED_HELD);
	if (Drawable *draw = o->getDrawable())
		draw->setDrawableHidden(on);
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::startRift(const std::vector<ObjectID> &ids, UnsignedInt delay, UnsignedInt duration)
{
	Job j;
	j.kind = RIFT_LEAVE;
	j.frame = TheGameLogic->getFrame() + delay;
	j.duration = duration;
	j.ids = ids;
	j.to.zero();
	m_jobs.push_back(j);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::startSwap(ObjectID a, ObjectID b, UnsignedInt delay)
{
	Job j;
	j.kind = SWAP;
	j.frame = TheGameLogic->getFrame() + delay;
	j.ids.push_back(a);
	j.ids.push_back(b);
	j.to.zero();
	m_jobs.push_back(j);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::startMove(ObjectID a, const Coord3D &to, UnsignedInt delay)
{
	Job j;
	j.kind = MOVE;
	j.frame = TheGameLogic->getFrame() + delay;
	j.ids.push_back(a);
	j.to = to;
	m_jobs.push_back(j);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ChronoUpdate::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	std::vector<Job> later;
	for (size_t i = 0; i < m_jobs.size(); ++i)
	{
		Job j = m_jobs[i];
		if (now < j.frame)
		{
			later.push_back(j);
			continue;
		}
		if (j.kind == RIFT_LEAVE)
		{
			// out of time, unhurt, till they come back where they were
			Job back = j;
			back.kind = RIFT_RETURN;
			back.frame = now + j.duration;
			back.ids.clear();
			for (ObjectID id : j.ids)
			{
				Object *o = TheGameLogic->findObjectByID(id);
				if (!o || o->isEffectivelyDead())
					continue;
				BodyModuleInterface *body = o->getBodyModule();
				back.ids.push_back(id);
				back.wasIndestructible.push_back(body ? body->isIndestructible() : FALSE);
				if (body)
					body->setIndestructible(TRUE);
				setOutOfTime(o, TRUE);
			}
			if (!back.ids.empty())
				later.push_back(back);
		}
		else if (j.kind == RIFT_RETURN)
		{
			for (size_t k = 0; k < j.ids.size(); ++k)
			{
				Object *o = TheGameLogic->findObjectByID(j.ids[k]);
				if (!o)
					continue;
				setOutOfTime(o, FALSE);
				if (BodyModuleInterface *body = o->getBodyModule())
					body->setIndestructible(k < j.wasIndestructible.size() ? j.wasIndestructible[k] : FALSE);
			}
		}
		else if (j.kind == SWAP && j.ids.size() == 2)
		{
			Object *a = TheGameLogic->findObjectByID(j.ids[0]);
			Object *b = TheGameLogic->findObjectByID(j.ids[1]);
			if (a && b && !a->isEffectivelyDead() && !b->isEffectivelyDead())
			{
				const Coord3D pa = *a->getPosition(), pb = *b->getPosition();
				a->setPosition(&pb);
				b->setPosition(&pa);
				if (AIUpdateInterface *ai = a->getAI())
					ai->aiIdle(CMD_FROM_AI);
				if (AIUpdateInterface *ai = b->getAI())
					ai->aiIdle(CMD_FROM_AI);
			}
		}
		else if (j.kind == MOVE && !j.ids.empty())
		{
			Object *a = TheGameLogic->findObjectByID(j.ids[0]);
			if (a && !a->isEffectivelyDead())
			{
				Coord3D to = j.to;
				to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
				a->setPosition(&to);
				if (AIUpdateInterface *ai = a->getAI())
					ai->aiIdle(CMD_FROM_AI);
			}
		}
	}
	m_jobs.swap(later);
	if (m_jobs.empty())
		return UPDATE_SLEEP_FOREVER;
	UnsignedInt next = m_jobs.front().frame;
	for (const Job &j : m_jobs)
		if (j.frame < next)
			next = j.frame;
	return next > now ? UPDATE_SLEEP(next - now) : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::onDelete()
{
	// what is out of time when it goes comes back
	for (const Job &j : m_jobs)
		if (j.kind == RIFT_RETURN)
			for (size_t k = 0; k < j.ids.size(); ++k)
				if (Object *o = TheGameLogic->findObjectByID(j.ids[k]))
				{
					setOutOfTime(o, FALSE);
					if (BodyModuleInterface *body = o->getBodyModule())
						body->setIndestructible(k < j.wasIndestructible.size() ? j.wasIndestructible[k] : FALSE);
				}
	m_jobs.clear();
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	UnsignedShort n = (UnsignedShort)m_jobs.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_jobs.resize(n);
	for (Job &j : m_jobs)
	{
		xfer->xferInt( &j.kind );
		xfer->xferUnsignedInt( &j.frame );
		xfer->xferUnsignedInt( &j.duration );
		UnsignedShort c = (UnsignedShort)j.ids.size();
		xfer->xferUnsignedShort( &c );
		if (xfer->getXferMode() == XFER_LOAD)
			j.ids.resize(c);
		for (ObjectID &id : j.ids)
			xfer->xferObjectID( &id );
		UnsignedShort w = (UnsignedShort)j.wasIndestructible.size();
		xfer->xferUnsignedShort( &w );
		if (xfer->getXferMode() == XFER_LOAD)
			j.wasIndestructible.resize(w);
		for (size_t k = 0; k < j.wasIndestructible.size(); ++k)
		{
			Bool b = j.wasIndestructible[k];
			xfer->xferBool( &b );
			j.wasIndestructible[k] = b;
		}
		xfer->xferCoord3D( &j.to );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
