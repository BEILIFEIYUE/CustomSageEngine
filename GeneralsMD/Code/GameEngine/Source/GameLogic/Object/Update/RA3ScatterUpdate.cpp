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

// RA3ScatterUpdate.cpp -- see RA3ScatterUpdate.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/Module/RA3ScatterUpdate.h"

#include "Common/DrawModule.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"

#include <cstdio>
#include <cstdlib>

namespace
{

void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

bool logScatter()
{
	// GGC_RA3_SCATTER=1: what each node fires at
	static const bool on = getenv("GGC_RA3_SCATTER") && getenv("GGC_RA3_SCATTER")[0] == '1';
	return on;
}

} // namespace

//-------------------------------------------------------------------------------------------------
void RA3ScatterUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Weapon",        INI::parseAsciiString,         nullptr, offsetof( RA3ScatterUpdateModuleData, m_weaponName ) },
		{ "Amount",        INI::parseInt,                 nullptr, offsetof( RA3ScatterUpdateModuleData, m_amount ) },
		{ "Delay",         INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ScatterUpdateModuleData, m_delay ) },
		{ "LaserLifetime", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ScatterUpdateModuleData, m_laserLifetime ) },
		{ "Filter",        parseFilter,                   nullptr, offsetof( RA3ScatterUpdateModuleData, m_filter ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ScatterUpdate::RA3ScatterUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_excluded(INVALID_ID), m_endFrame(0)
{
	const UnsignedInt delay = getRA3ScatterUpdateModuleData()->m_delay;
	setWakeFrame(getObject(), delay > 0 ? UPDATE_SLEEP(delay) : UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3ScatterUpdate::~RA3ScatterUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ScatterUpdate::update()
{
	const RA3ScatterUpdateModuleData *d = getRA3ScatterUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_endFrame == 0)
	{
		scatter();
		m_endFrame = now + (d->m_laserLifetime > 0 ? d->m_laserLifetime : 1);
		return UPDATE_SLEEP(m_endFrame - now);
	}
	if (now < m_endFrame)
		return UPDATE_SLEEP(m_endFrame - now);
	TheGameLogic->destroyObject(getObject());
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3ScatterUpdate::scatter()
{
	const RA3ScatterUpdateModuleData *d = getRA3ScatterUpdateModuleData();
	if (d->m_amount <= 0 || d->m_weaponName.isEmpty() || !TheWeaponStore)
		return;
	const WeaponTemplate *wt = TheWeaponStore->findWeaponTemplate(d->m_weaponName);
	if (!wt)
		return;
	Object *self = getObject();
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(self->getPosition(), wt->getUnmodifiedAttackRange(),
	                                                                        FROM_BOUNDINGSPHERE_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	Int count = 0;
	for (Object *target = iter->first(); target && count < d->m_amount; target = iter->next())
	{
		if (target == self || target->getID() == m_excluded || target->isEffectivelyDead() ||
		    target->isKindOf(KINDOF_PROJECTILE) || target->isKindOf(KINDOF_INERT) || self->getRelationship(target) != ENEMIES ||
		    !d->m_filter.matches(target, self))
			continue;
		TheWeaponStore->createAndFireTempWeapon(wt, self, target);
		++count;
		// the beam from the node (for the eye)
		if (Drawable *draw = self->getDrawable())
		{
			Coord3D to;
			target->getGeometryInfo().getCenterPosition(*target->getPosition(), to);
			for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
				if (LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
					li->activateLaser(-1, PRIMARY_WEAPON, target->getID(), to, d->m_laserLifetime, 0);
		}
		if (logScatter())
		{
			fprintf(stderr, "[ra3scatter] frame %u %s: %s at %s (%.0f %.0f)\n", TheGameLogic->getFrame(), self->getTemplate()->getName().str(),
			        wt->getName().str(), target->getTemplate()->getName().str(), target->getPosition()->x, target->getPosition()->y);
			fflush(stderr);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ScatterUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3ScatterUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_excluded );
	xfer->xferUnsignedInt( &m_endFrame );
}

//-------------------------------------------------------------------------------------------------
void RA3ScatterUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
