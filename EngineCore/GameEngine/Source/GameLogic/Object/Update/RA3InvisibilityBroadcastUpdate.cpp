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


// RA3InvisibilityBroadcastUpdate.cpp -- the Mirage tank's field (RA3InvisibilityBroadcastUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/LogicSwitch.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "GameLogic/Module/RA3InvisibilityBroadcastUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"	// (rules 4, E92 11-30, AM-11: BROADCAST_RANGE)
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/WeaponSetType.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
static void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityBroadcastUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "BroadcastRange", INI::parseReal, nullptr, offsetof(RA3InvisibilityBroadcastUpdateModuleData, m_range) },
		{ "UpdatePeriod", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3InvisibilityBroadcastUpdateModuleData, m_period) },
		{ "AffectsSelf", INI::parseBool, nullptr, offsetof(RA3InvisibilityBroadcastUpdateModuleData, m_affectsSelf) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3InvisibilityBroadcastUpdateModuleData, m_filter) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3InvisibilityBroadcastUpdateModuleData, m_requiredStatus) },
		{ "InvisibilityTemplate", INI::parseAsciiString, nullptr, offsetof(RA3InvisibilityBroadcastUpdateModuleData, m_invisibilityTemplate) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/// (C2A390's slot 8: 6EAA50, what CDBC90 holds; nothing writes it, so 0: no kind of disabling; 4F8792, E2) the module does not run while its object is disabled
/// in any way, HELD too. CSE_RA3_INVIS_FIELD_MASK_OLD=1: it runs under all of them and gives nothing but under HELD (6EAA50 read the wrong way round)
static Bool standsStill()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_INVIS_FIELD_MASK_OLD"));
}

RA3InvisibilityBroadcastUpdate::RA3InvisibilityBroadcastUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	// (6F24B0, E2) for the first time one UpdatePeriod after it is made
	const RA3InvisibilityBroadcastUpdateModuleData *d = getRA3InvisibilityBroadcastUpdateModuleData();
	setWakeFrame(getObject(), standsStill() && d->m_period > 0 ? UPDATE_SLEEP(d->m_period) : UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3InvisibilityBroadcastUpdate::~RA3InvisibilityBroadcastUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/// (6EAA50, 6DA1B0, 6DA1C0, E2) it goes on under any disabling, and gives nothing under any but HELD (3). (There the end of one lets it go on, though
/// another is left.) CSE_RA3_INVIS_FIELD_HELD_OLD=1: it stands still under all of them
static Bool goesOnHeld()
{
	return !standsStill() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_INVIS_FIELD_HELD_OLD"));
}

DisabledMaskType RA3InvisibilityBroadcastUpdate::getDisabledTypesToProcess() const
{
	return goesOnHeld() ? DISABLEDMASK_ALL : UpdateModule::getDisabledTypesToProcess();
}

//-------------------------------------------------------------------------------------------------
/** Every UpdatePeriod: the stealth of the ones around it, till a little after the next time */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3InvisibilityBroadcastUpdate::update()
{
	const RA3InvisibilityBroadcastUpdateModuleData *d = getRA3InvisibilityBroadcastUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt period = d->m_period > 0 ? d->m_period : 1;
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			return UPDATE_SLEEP(period);
	DisabledMaskType stops = obj->getDisabledFlags();
	if (goesOnHeld())
		stops.set(DISABLED_HELD, FALSE);
	const RA3AIUpdateInterface *ai = goesOnHeld() ? RA3AIUpdateInterface::of(obj) : nullptr;	// (TEMPORARILY_BUSY, 8, is the AI's here)
	if (stops.any() || (ai != nullptr && ai->ra3FrozenNow()))
		return UPDATE_SLEEP(period);
	// CustomSageEngine (rules 4, E92 11-30, AM-11; R42B-21: 6F2800, E1) its radius times its BROADCAST_RANGE fold when it has one (the
	// Shrink ray's 0.5). CSE_RA3_ATTRMOD_BROADCAST_OLD=1: BroadcastRange alone, as before
	Real range = d->m_range;
	if (SageAttributeModifierPool::broadcastOn())
		if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
		{
			Real fold = 1.0f;
			if (pool->fold(SageAttributeModifierPool::BROADCAST_RANGE, fold))
				range = fold * d->m_range;
		}
	// (723290, E1) whatever its filter takes: a reason for the period, the same one from every such field
	const Bool managed = RA3InvisibilityManager::on();
	const RA3InvisibilityTemplate *why = managed ? RA3InvisibilityManager::find(d->m_invisibilityTemplate) : nullptr;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, range, FROM_CENTER_2D, nullptr);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o->isEffectivelyDead() || (o == obj && !d->m_affectsSelf))
			continue;
		if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
			continue;
		if (managed)
		{
			RA3InvisibilityManager::add(o, why, period);
			if (o->isKindOf(KINDOF_STRUCTURE))
			{
				if (const RA3CompositeStructureInfoModule *comp = RA3CompositeStructureInfoModule::of(o))
				{
					for (ObjectID cid : comp->getChildren())
						if (Object *child = TheGameLogic ? TheGameLogic->findObjectByID(cid) : nullptr)
							if (!child->isEffectivelyDead())
								RA3InvisibilityManager::add(child, why, period);
				}
			}
		}
		else
			RA3WeaponStatuses::grantFieldInvisibility(o, period + 2);
	}
	if (!managed && d->m_affectsSelf && d->m_range <= 0.0f)
		RA3WeaponStatuses::grantFieldInvisibility(obj, period + 2);
	return UPDATE_SLEEP(period);
}

//-------------------------------------------------------------------------------------------------
Bool RA3InvisibilityBroadcastUpdate::takes( const Object *o ) const
{
	const RA3InvisibilityBroadcastUpdateModuleData *d = getRA3InvisibilityBroadcastUpdateModuleData();
	const Coord3D &a = *getObject()->getPosition(), &b = *o->getPosition();
	return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z) <= d->m_range * d->m_range &&
		(!d->m_filter.isSet() || d->m_filter.matches(o, getObject()));
}

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityBroadcastUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3InvisibilityBroadcastUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityBroadcastUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
