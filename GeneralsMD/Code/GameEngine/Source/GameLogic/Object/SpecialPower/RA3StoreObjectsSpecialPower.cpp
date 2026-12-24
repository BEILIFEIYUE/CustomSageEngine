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

#include "GameLogic/Module/RA3StoreObjectsSpecialPower.h"
#include "GameLogic/Module/RA3TeleportStoredObjectsSpecialPower.h"
#include "GameLogic/Module/RA3TeleportStoredObjectsUpdate.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace
{
bool logStoreChrono()
{
	static const bool on = getenv("GGC_RA3_ABILITY") && getenv("GGC_RA3_ABILITY")[0] == '1';
	return on;
}

void parseStoreFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Bool ra3StoreChronoSwitch(const char *v)
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3StoreObjectsSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LinkID", INI::parseInt, nullptr, offsetof(RA3StoreObjectsSpecialPowerModuleData, m_linkID) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3StoreObjectsSpecialPowerModuleData, m_radius) },
		{ "Filter", parseStoreFilter, nullptr, offsetof(RA3StoreObjectsSpecialPowerModuleData, m_filter) },
		{ "OCL", RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof(RA3StoreObjectsSpecialPowerModuleData, m_ocl) },
		{ "RA3TargetMarker", INI::parseAsciiString, nullptr, offsetof(RA3StoreObjectsSpecialPowerModuleData, m_targetMarker) },
		{ "RA3InitiateFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3StoreObjectsSpecialPowerModuleData, m_initiateFX) },
		{ "RiftDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StoreObjectsSpecialPowerModuleData, m_riftDelay) },
		{ "RiftDuration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StoreObjectsSpecialPowerModuleData, m_riftDuration) },
		{ "RA3TeleportOCL", INI::parseAsciiString, nullptr, offsetof(RA3StoreObjectsSpecialPowerModuleData, m_legacyRiftBeaconOCL) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3StoreObjectsSpecialPower::RA3StoreObjectsSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData ), m_stored(INVALID_ID), m_hasPlace(FALSE), m_ra3Fx(INVALID_ID)
{
	m_place.zero();
}

RA3StoreObjectsSpecialPower::~RA3StoreObjectsSpecialPower() {}

//-------------------------------------------------------------------------------------------------
RA3StoreObjectsSpecialPower *RA3StoreObjectsSpecialPower::findByLink(const Object *obj, Int link)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3StoreObjectsSpecialPower");
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
	{
		if ((*m)->getModuleNameKey() == key)
		{
			RA3StoreObjectsSpecialPower *p = static_cast<RA3StoreObjectsSpecialPower *>(*m);
			if (p->linkID() == link)
				return p;
		}
	}
	return nullptr;
}

RA3TeleportStoredObjectsSpecialPower *RA3StoreObjectsSpecialPower::linkedTeleportPower() const
{
	return RA3TeleportStoredObjectsSpecialPower::findByLink(getObject(), linkID());
}

RA3TeleportStoredObjectsUpdate *RA3StoreObjectsSpecialPower::linkedTeleportUpdate() const
{
	return RA3TeleportStoredObjectsUpdate::findByLink(getObject(), linkID());
}

Bool RA3StoreObjectsSpecialPower::ra3TimeOn() { return ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_CHRONOTIME_OLD")); }
Bool RA3StoreObjectsSpecialPower::ra3MarkerOn() { return ra3TimeOn() && ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_CHRONOMARKER_OLD")); }
Bool RA3StoreObjectsSpecialPower::ra3MarkerDieOn() { return ra3MarkerOn() && ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_MARKERDIE_OLD")); }
Bool RA3StoreObjectsSpecialPower::ra3RestoreOn() { return ra3TimeOn() && ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_RESTORE_OLD")); }
Bool RA3StoreObjectsSpecialPower::ra3RiftTeleportOn() { return ra3TimeOn() && ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_RIFT_TELEPORT_OLD")); }
Bool RA3StoreObjectsSpecialPower::ra3AppearOrderOn() { return ra3TimeOn() && ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_APPEAR_ORDER_OLD")); }

Bool RA3StoreObjectsSpecialPower::ra3RiftSplit() const
{
	if (!ra3RiftTeleportOn())
		return FALSE;
	const RA3TeleportStoredObjectsSpecialPower *tp = linkedTeleportPower();
	return tp != nullptr && tp->data()->m_riftTeleport;
}

Bool RA3StoreObjectsSpecialPower::ra3NewWay() const
{
	if (!ra3TimeOn())
		return FALSE;
	const RA3TeleportStoredObjectsUpdate *upd = linkedTeleportUpdate();
	return upd != nullptr && upd->ra3HasTeleportData();
}

void RA3StoreObjectsSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	const RA3StoreObjectsSpecialPowerModuleData *d = data();
	if (!obj || getObject()->isDisabled() || obj->isEffectivelyDead() || !ra3ConditionsAllow(obj))
		return;
	if (d->m_filter.isSet() && !d->m_filter.matches(obj, getObject()))
		return;
	if (d->m_radius > 0)
	{
		doSpecialPowerAtLocation(obj->getPosition(), INVALID_ANGLE, commandOptions);
		return;
	}
	RA3SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	const Bool stage1CancelFix = ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD"));
	const Bool chronoSwapFxFix = ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD"));
	if (chronoSwapFxFix && d->m_initiateFX)
		SageFXList::doFXPos(d->m_initiateFX, obj->getPosition());
	if (ra3NewWay())
	{
		ra3AtObject(obj);
		if (stage1CancelFix && !ra3RiftSplit())
		{
			const RA3TeleportStoredObjectsSpecialPower *tp = linkedTeleportPower();
			if (tp && !tp->data()->m_riftTeleport)
				ra3ReadyNow();
		}
		return;
	}
	m_stored = obj->getID();
}

void RA3StoreObjectsSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	const RA3StoreObjectsSpecialPowerModuleData *d = data();
	if (!loc || getObject()->isDisabled() || !ra3ConditionsAllow(nullptr))
		return;
	RA3SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
	const Bool stage1CancelFix = ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD"));
	const Bool chronoSwapFxFix = ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD"));
	if (chronoSwapFxFix && d->m_initiateFX)
		SageFXList::doFXPos(d->m_initiateFX, loc);
	if (ra3NewWay())
	{
		const RA3TeleportStoredObjectsUpdate *upd = linkedTeleportUpdate();
		ra3AtLocation(*loc);
		if (stage1CancelFix && !ra3RiftSplit() && !(d->m_riftDuration > 0 && upd && upd->ra3HasTeleportData()))
		{
			const RA3TeleportStoredObjectsSpecialPower *tp = linkedTeleportPower();
			if (tp && !tp->data()->m_riftTeleport)
				ra3ReadyNow();
		}
		return;
	}
	RA3TeleportStoredObjectsUpdate *chrono = linkedTeleportUpdate();
	if (d->m_ocl)
		RA3ObjectCreationList::create(d->m_ocl, getObject(), loc, loc, INVALID_ANGLE);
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
		chrono->startRift(ids, d->m_riftDelay, d->m_riftDuration, linkID());
	else
	{
		m_place = *loc;
		m_hasPlace = TRUE;
		m_stored = ids.empty() ? INVALID_ID : ids.front();
	}
}

void RA3StoreObjectsSpecialPower::ra3Store(Object *obj)
{
	if (!obj)
		return;
	Object *keep = obj;
	if (Object *squad = CC3HordeMemberUpdate::squadOf(obj))
		keep = squad;
	if (std::find(m_ra3Stored.begin(), m_ra3Stored.end(), keep->getID()) != m_ra3Stored.end())
		return;
	m_ra3Stored.push_back(keep->getID());
	if (!ra3MarkerOn() || data()->m_targetMarker.isEmpty())
		return;
	const ThingTemplate *tt = TheThingFactory->findTemplate(data()->m_targetMarker, FALSE);
	Team *team = keep->getTeam();
	if (!team && keep->getControllingPlayer())
		team = keep->getControllingPlayer()->getDefaultTeam();
	if (!tt || !team)
		return;
	Object *marker = TheThingFactory->newObject(tt, team);
	if (!marker)
		return;
	Coord3D mpos = *keep->getPosition();
	if (ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_BEACON_OLD")))
		mpos.z += keep->getGeometryInfo().getMaxHeightAbovePosition();
	marker->setPosition(&mpos);
	marker->setOrientation(keep->getOrientation());
	m_ra3Markers.push_back(marker->getID());
	m_ra3Markers.push_back(keep->getID());
	if (RA3TeleportStoredObjectsUpdate *chrono = linkedTeleportUpdate())
		chrono->ra3WakeNow();
}

void RA3StoreObjectsSpecialPower::ra3ClearStore()
{
	for (size_t i = 0; i < m_ra3Markers.size(); i += 2)
		if (Object *marker = TheGameLogic->findObjectByID(m_ra3Markers[i]))
			TheGameLogic->destroyObject(marker);
	m_ra3Markers.clear();
	m_ra3Stored.clear();
}

void RA3StoreObjectsSpecialPower::ra3StoreAt(const Coord3D &at)
{
	const RA3StoreObjectsSpecialPowerModuleData *d = data();
	m_place = at;
	m_hasPlace = TRUE;
	ra3ClearStore();
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&at, d->m_radius, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == getObject() || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_MASKED))
			continue;
		if (d->m_filter.isSet() && !d->m_filter.matches(o, getObject()))
			continue;
		ra3Store(o);
	}
	if (m_ra3Fx == INVALID_ID && d->m_ocl)
		if (Object *fx = RA3ObjectCreationList::create(d->m_ocl, getObject(), &at, &at, INVALID_ANGLE))
			m_ra3Fx = fx->getID();
}

void RA3StoreObjectsSpecialPower::ra3UseAgain()
{
	if (m_pausedCount > 0 || getObject()->isDisabled())
		return;
	if (!data()->m_updateModuleStartsAttack)
		startPowerRecharge();
}

void RA3StoreObjectsSpecialPower::ra3ReadyNow()
{
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	if (m_pausedCount <= 0 && sp && !sp->ra3SharedSync() && !sp->isSharedNSync())
		setReadyFrame(TheGameLogic->getFrame());
}

void RA3StoreObjectsSpecialPower::ra3Refund()
{
	ra3ClearStore();
	ra3KillFx();
	ra3ReadyNow();
}

void RA3StoreObjectsSpecialPower::ra3KillFx()
{
	if (m_ra3Fx != INVALID_ID)
		if (Object *fx = TheGameLogic->findObjectByID(m_ra3Fx))
			if (!fx->isEffectivelyDead())
				fx->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
	m_ra3Fx = INVALID_ID;
}

Bool RA3StoreObjectsSpecialPower::ra3TendMarkers()
{
	for (size_t i = 0; i + 1 < m_ra3Markers.size(); )
	{
		Object *marker = TheGameLogic->findObjectByID(m_ra3Markers[i]);
		if (!marker || marker->isEffectivelyDead())
		{
			m_ra3Markers.erase(m_ra3Markers.begin() + i, m_ra3Markers.begin() + i + 2);
			continue;
		}
		Object *on = TheGameLogic->findObjectByID(m_ra3Markers[i + 1]);
		if (on && !on->isEffectivelyDead())
		{
			Coord3D mpos = *on->getPosition();
			if (ra3StoreChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_BEACON_OLD")))
				mpos.z += on->getGeometryInfo().getMaxHeightAbovePosition();
			marker->setPosition(&mpos);
		}
		else if (ra3MarkerDieOn())
		{
			marker->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
			if (!marker->isDestroyed())
				TheGameLogic->destroyObject(marker);
			m_ra3Markers.erase(m_ra3Markers.begin() + i, m_ra3Markers.begin() + i + 2);
			continue;
		}
		i += 2;
	}
	return !m_ra3Markers.empty();
}

std::vector<AsciiString> RA3StoreObjectsSpecialPower::markerObjectsOf(const ThingTemplate *t)
{
	std::vector<AsciiString> out;
	if (!t)
		return out;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (const RA3StoreObjectsSpecialPowerModuleData *d = dynamic_cast<const RA3StoreObjectsSpecialPowerModuleData *>(mi.getNthData(i)))
			if (d->m_targetMarker.isNotEmpty())
				out.push_back(d->m_targetMarker);
	return out;
}

void RA3StoreObjectsSpecialPower::ra3AtObject(Object *obj)
{
	ra3ClearStore();
	ra3Store(obj);
	m_stored = obj->getID();
}

void RA3StoreObjectsSpecialPower::ra3AtLocation(const Coord3D &loc)
{
	const RA3StoreObjectsSpecialPowerModuleData *d = data();
	RA3TeleportStoredObjectsUpdate *chrono = linkedTeleportUpdate();
	const Bool rift = d->m_riftDuration > 0 && chrono && chrono->ra3HasTeleportData() && !ra3RiftSplit();
	if (!rift)
	{
		const char *chronoSnapOld = GGC_LOGIC_ENV("GGC_RA3_CHRONO_OCL_SNAP_OLD");
		const Bool keepSphere = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(chronoSnapOld != nullptr && chronoSnapOld[0] == '1');
		if (!keepSphere)
		{
			m_ra3Fx = INVALID_ID;
		}
		else if (m_ra3Fx != INVALID_ID)
		{
			Object *fxObj = TheGameLogic->findObjectByID(m_ra3Fx);
			if (fxObj == nullptr || fxObj->isEffectivelyDead())
				m_ra3Fx = INVALID_ID;
			else
				fxObj->setPosition(&loc);
		}
		ra3StoreAt(loc);
		if (logStoreChrono() && ra3RiftSplit())
			fprintf(stderr, "[ra3chrono] frame %u the rift's store picks at %.1f %.1f: %u stored, nothing sent\n", TheGameLogic->getFrame(),
				loc.x, loc.y, (unsigned)m_ra3Stored.size());
		return;
	}
	if (!chrono)
		return;
	chrono->ra3StartTeleport(loc, loc, linkID(), TRUE);
	if (d->m_legacyRiftBeaconOCL.isNotEmpty() && TheRA3ObjectCreationListStore)
		if (const RA3ObjectCreationList *ocl = TheRA3ObjectCreationListStore->findObjectCreationList(d->m_legacyRiftBeaconOCL.str()))
			RA3ObjectCreationList::create(ocl, getObject(), &loc, &loc, INVALID_ANGLE);
}

void RA3StoreObjectsSpecialPower::crc( Xfer *xfer ) { RA3SpecialPowerModule::crc( xfer ); }

void RA3StoreObjectsSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
	xfer->xferObjectID( &m_stored );
	xfer->xferCoord3D( &m_place );
	xfer->xferBool( &m_hasPlace );
	UnsignedShort n = (UnsignedShort)m_ra3Stored.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_ra3Stored.resize(n);
	for (ObjectID &id : m_ra3Stored)
		xfer->xferObjectID( &id );
	UnsignedShort m = (UnsignedShort)m_ra3Markers.size();
	xfer->xferUnsignedShort( &m );
	if (xfer->getXferMode() == XFER_LOAD)
		m_ra3Markers.resize(m);
	for (ObjectID &id : m_ra3Markers)
		xfer->xferObjectID( &id );
	xfer->xferObjectID( &m_ra3Fx );
}

void RA3StoreObjectsSpecialPower::loadPostProcess() { RA3SpecialPowerModule::loadPostProcess(); }
