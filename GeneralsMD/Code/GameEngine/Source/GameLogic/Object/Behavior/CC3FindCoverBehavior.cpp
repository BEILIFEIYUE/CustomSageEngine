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
// CC3FindCoverBehavior.cpp -- infantry in cover (CC3FindCoverBehavior.h, multi-game 1.3.14)
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "Common/KindOf.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3FindCoverBehavior.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

//-------------------------------------------------------------------------------------------------
void CC3FindCoverBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "CoverScanRange", INI::parseReal, nullptr, offsetof(CC3FindCoverBehaviorModuleData, m_range) },
		{ "AttributeModifierInCover", INI::parseAsciiString, nullptr, offsetof(CC3FindCoverBehaviorModuleData, m_modifier) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3FindCoverBehavior::CC3FindCoverBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ), m_inCover(FALSE)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
CC3FindCoverBehavior::~CC3FindCoverBehavior()
{
}

//-------------------------------------------------------------------------------------------------
/** Every second: whether something marked COVER is near enough */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3FindCoverBehavior::update()
{
	const CC3FindCoverBehaviorModuleData *d = getCC3FindCoverBehaviorModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	Bool cover = FALSE;
	if (obj->getContainedBy() == nullptr && !obj->isAirborneTarget() && !d->m_modifier.isEmpty())
	{
		PartitionFilterAcceptByKindOf kind(MAKE_KINDOF_MASK(KINDOF_COVER), KINDOFMASK_NONE);
		PartitionFilter *filters[] = { &kind, nullptr };
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_range, FROM_BOUNDINGSPHERE_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o && !cover; o = iter->next())
			cover = o != obj && !o->isEffectivelyDead();
	}
	if (cover != m_inCover)
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
		{
			if (cover)
				pool->add(d->m_modifier);
			else
				pool->remove(d->m_modifier);
			m_inCover = cover;
		}
	return UPDATE_SLEEP(LOGICFRAMES_PER_SECOND);
}

//-------------------------------------------------------------------------------------------------
void CC3FindCoverBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferBool( &m_inCover );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: whether its modifier is on */
//-------------------------------------------------------------------------------------------------
void CC3FindCoverBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_inCover );
}

//-------------------------------------------------------------------------------------------------
void CC3FindCoverBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
