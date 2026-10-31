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


// RA3MagneticEffectUpdate.cpp -- the Assault destroyer's black hole armor (RA3MagneticEffectUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/DumbProjectileBehavior.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"

#include <algorithm>
#include <cmath>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

namespace
{
const UnsignedInt SCAN_FRAMES = 3;

void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3MagneticEffectUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3MagneticEffectUpdateModuleData, m_radius) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3MagneticEffectUpdateModuleData, m_requiredStatus) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3MagneticEffectUpdateModuleData, m_filter) },
		{ "VictimStatus", INI::parseAsciiString, nullptr, offsetof(RA3MagneticEffectUpdateModuleData, m_victimStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3MagneticEffectUpdate::RA3MagneticEffectUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3MagneticEffectUpdate::~RA3MagneticEffectUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/** VictimStatus off the ones it drew: all of them, or those out of Radius (or gone) */
//-------------------------------------------------------------------------------------------------
void RA3MagneticEffectUpdate::release(Bool all)
{
	const RA3MagneticEffectUpdateModuleData *d = getRA3MagneticEffectUpdateModuleData();
	const Object *obj = getObject();
	std::vector<ObjectID> kept;
	for (ObjectID id : m_drawn)
	{
		Object *o = TheGameLogic->findObjectByID(id);
		if (!o)
			continue;
		if (!all && !o->isEffectivelyDead() &&
		    ThePartitionManager->getDistanceSquared(obj, o, FROM_CENTER_2D) <= d->m_radius * d->m_radius)
		{
			kept.push_back(id);
			continue;
		}
		if (d->m_victimStatus.isNotEmpty())
			RA3WeaponStatuses::set(o, d->m_victimStatus.str(), FALSE);
	}
	m_drawn.swap(kept);
}

//-------------------------------------------------------------------------------------------------
/** Every few frames while it is on: what is around it is drawn to it */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3MagneticEffectUpdate::update()
{
	const RA3MagneticEffectUpdateModuleData *d = getRA3MagneticEffectUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
	{
		release(TRUE);
		return UPDATE_SLEEP_FOREVER;
	}
	Bool on = TRUE;
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			on = FALSE;
	if (!on)
	{
		release(TRUE);
		return UPDATE_SLEEP(SCAN_FRAMES);
	}
	release(FALSE);
	static const NameKeyType dumbKey = NAMEKEY("DumbProjectileBehavior");
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius, FROM_CENTER_2D, nullptr);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == obj || o->isEffectivelyDead())
			continue;
		// (a unit it drew before is made to again, if it has been told otherwise since)
		if (std::find(m_drawn.begin(), m_drawn.end(), o->getID()) != m_drawn.end())
		{
			AIUpdateInterface *ai = o->getAI();
			if (ai && ai->getCurrentVictim() != obj &&
			    o->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, obj, CMD_FROM_AI) != ATTACKRESULT_NOT_POSSIBLE)
				RA3Orders::aiAttackObject(ai, RA3Orders::ORIGIN_EFFECT, obj, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			continue;
		}
		if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
			continue;
		if (o->isKindOf(KINDOF_PROJECTILE) || o->isKindOf(KINDOF_SMALL_MISSILE))
		{
			// a shot turns to it
			DumbProjectileBehavior *dumb = static_cast<DumbProjectileBehavior *>(o->findUpdateModule(dumbKey));
			if (!dumb)
				continue;
			dumb->ra3Redirect(obj);
		}
		else
		{
			// a unit that can attack it is made to
			AIUpdateInterface *ai = o->getAI();
			if (!ai || o->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, obj, CMD_FROM_AI) == ATTACKRESULT_NOT_POSSIBLE)
				continue;
			if (ai->getCurrentVictim() != obj)
				RA3Orders::aiAttackObject(ai, RA3Orders::ORIGIN_EFFECT, obj, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
		if (d->m_victimStatus.isNotEmpty())
			RA3WeaponStatuses::set(o, d->m_victimStatus.str(), TRUE);
		m_drawn.push_back(o->getID());
	}
	return UPDATE_SLEEP(SCAN_FRAMES);
}

//-------------------------------------------------------------------------------------------------
void RA3MagneticEffectUpdate::onDelete()
{
	release(TRUE);
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3MagneticEffectUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the ones it has drawn */
//-------------------------------------------------------------------------------------------------
void RA3MagneticEffectUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_drawn.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_drawn.resize(count);
	for (ObjectID &id : m_drawn)
		xfer->xferObjectID( &id );
}

//-------------------------------------------------------------------------------------------------
void RA3MagneticEffectUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
