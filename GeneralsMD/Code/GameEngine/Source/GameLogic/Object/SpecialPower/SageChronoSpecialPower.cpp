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

#include "GameLogic/Module/SageChronoSpecialPower.h"
#include "GameLogic/Module/RA3ChronoUpdate.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/GlobalData.h"	// OpenCNC (rules 4, E146 12-04) the chrono package
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "Common/SageAssetManager.h"	// OpenCNC (E260 12-14, RIFT_SHADER) the ShaderOverride by name

namespace
{
const char *const ChronoModeNames[] = {"STORE", "TELEPORT", nullptr};
const char *const TelefragNames[] = {"NONE", "HEALTH_SUBTRACTION", "INSTANT_DEATH_TELEPORTER_ONLY", "SWAP", nullptr};

/// GGC_RA3_ABILITY=1: what arrives and what it lands on, in the log
bool logArrivals()
{
	static const bool on = getenv("GGC_RA3_ABILITY") && getenv("GGC_RA3_ABILITY")[0] == '1';
	return on;
}

/// OpenCNC (rules 4, E238 12-12, the third cycle's group 2 no. 11 L5b RIFT_CRUSH: t50a r-b = r50_t50a_result_C 6-3 / 6-4 (R50TC-16), E2:
/// 7D4740's damage info (BE9508) +0x1C = 1 CRUSH, +0x34 = 2 CRUSHED (7D4DC7 / 7D4DD2); E3: dt = 1 on the three rifts) under the chrono's
/// time (PP_CHRONOTIME) the HEALTH_SUBTRACTION telefrag's two hits are CRUSH / CRUSHED, as ra3Kill's: the armor counts them (the data's
/// CRUSH 100 %, but MechaKingArmor 0 %, a frozen unit's CryoBeamFrozenArmor 90000 %, the side / rear scalars), the death modules see
/// CRUSHED. The amounts as before (each side's health taken before either hit: E3). GGC_RA3_RIFT_CRUSH_OLD=1: UNRESISTABLE / NORMAL
/// (R6.8 (3)) damage nothing resists, from `by`
void hurt(Object *victim, const Object *by, Real amount)
{
	if (amount <= 0.0f || victim->isEffectivelyDead())
		return;
	DamageInfo di;
	const char *crushOld = GGC_LOGIC_ENV("GGC_RA3_RIFT_CRUSH_OLD");	// (E238 RIFT_CRUSH)
	const Bool crush = SageChronoSpecialPower::ra3TimeOn() && !(crushOld != nullptr && crushOld[0] == '1');
	di.in.m_damageType = crush ? DAMAGE_CRUSH : DAMAGE_UNRESISTABLE;
	di.in.m_deathType = crush ? DEATH_CRUSHED : DEATH_NORMAL;
	di.in.m_sourceID = by ? by->getID() : INVALID_ID;
	di.in.m_amount = amount;
	victim->attemptDamage(&di);
}

void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

/// OpenCNC (rules 4, E146 12-04) a Red Alert 3 game of rules 4, the switch (its value: GGC_LOGIC_ENV) not 1
Bool ra3ChronoSwitch(const char *v)
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (rules 4, E146 12-04: 7D4740 / 6F3F00) where it stands: the water's top there, else the ground
Real ra3SurfaceZ(const Coord3D &p)
{
	Real water = 0.0f, ground = 0.0f;
	if (TheTerrainLogic->isUnderwater(p.x, p.y, &water, &ground))
		return water;
	return TheTerrainLogic->getGroundHeight(p.x, p.y);
}

/// (rules 4, E146 12-04: 79EA50(victim, 1, 2, its owner), the chrono's death at once) CRUSH / CRUSHED from `by`, its whole health,
/// killed whatever (the kill flag)
void ra3Kill(Object *victim, const Object *by)
{
	BodyModuleInterface *body = victim->getBodyModule();
	if (!body || victim->isEffectivelyDead())
		return;
	DamageInfo di;
	di.in.m_damageType = DAMAGE_CRUSH;
	di.in.m_deathType = DEATH_CRUSHED;
	di.in.m_sourceID = by ? by->getID() : INVALID_ID;
	di.in.m_amount = body->getMaxHealth();
	di.in.m_kill = TRUE;
	victim->attemptDamage(&di);
}
} // namespace

// ================================================================================================
// SageChronoSpecialPower
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3ChronoSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialPowerModuleData::buildFieldParse(p);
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
		{ "Telefrag", INI::parseIndexList, TelefragNames, offsetof(RA3ChronoSpecialPowerModuleData, m_telefrag) },
		{ "InstaKillFilter", parseFilter, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_instaKill) },
		{ "CollidesWith", parseFilter, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_collidesWith) },
		// OpenCNC (rules 4, E146 12-04, r45 2.1 / 2.2) the importer's, read only under rules 4
		{ "RA3InitialDelay", INI::parseReal, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3InitialDelay) },
		{ "RA3DelayTime", INI::parseReal, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3DelayTime) },
		{ "RA3FadeInTime", INI::parseReal, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3FadeInTime) },
		{ "RA3FadeScale", INI::parseReal, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3FadeScale) },
		{ "RA3GetObjectsAtStore", INI::parseBool, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3GetObjectsAtStore) },
		{ "RA3TeleportOCL", INI::parseAsciiString, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3TeleportOCL) },
		{ "RA3TargetMarker", INI::parseAsciiString, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3TargetMarker) },
		{ "RA3RiftTeleport", INI::parseBool, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3RiftTeleport) },	// (rules 4, E219 12-08)
		{ "RA3RiftShader", INI::parseAsciiString, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3RiftShader) },	// (rules 4, E260 12-14)
		{ "RA3InitiateFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3InitiateFX) },
		{ "RA3TriggerFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3TriggerFX) },
		{ "RA3TargetFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3TargetFX) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
SageChronoSpecialPower::SageChronoSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3SpecialPowerModule( thing, moduleData ),
	m_stored(INVALID_ID), m_hasPlace(FALSE), m_ra3Fx(INVALID_ID)
{
	m_place.zero();
}

//-------------------------------------------------------------------------------------------------
SageChronoSpecialPower::~SageChronoSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
/** A TELEPORT one's STORE one: on the same object, with the same LinkID */
//-------------------------------------------------------------------------------------------------
SageChronoSpecialPower *SageChronoSpecialPower::linkedStore() const
{
	const Int link = getRA3ChronoSpecialPowerModuleData()->m_linkID;
	static const NameKeyType key = NAMEKEY("SageChronoSpecialPower");
	for (BehaviorModule **m = getObject()->getBehaviorModules(); *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		SageChronoSpecialPower *p = static_cast<SageChronoSpecialPower *>(*m);
		const RA3ChronoSpecialPowerModuleData *d = p->getRA3ChronoSpecialPowerModuleData();
		if (d->m_mode == 0 && d->m_linkID == link)
			return p;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const SageChronoSpecialPower *SageChronoSpecialPower::find(const Object *obj, Int link, Int mode)
{
	static const NameKeyType key = NAMEKEY("SageChronoSpecialPower");
	if (!obj)
		return nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if ((*m)->getModuleNameKey() == key)
		{
			const SageChronoSpecialPower *p = static_cast<const SageChronoSpecialPower *>(*m);
			if (p->linkID() == link && p->mode() == mode)
				return p;
		}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void SageChronoSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	const RA3ChronoSpecialPowerModuleData *d = getRA3ChronoSpecialPowerModuleData();
	if (!obj || getObject()->isDisabled() || obj->isEffectivelyDead() || !ra3ConditionsAllow(obj))
		return;
	if (d->m_filter.isSet() && !d->m_filter.matches(obj, getObject()))
		return;
	if (d->m_mode == 0 && d->m_radius > 0)
	{
		// a place: round the unit
		doSpecialPowerAtLocation(obj->getPosition(), INVALID_ANGLE, commandOptions);
		return;
	}
	RA3SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	const Bool stage1CancelFix = ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD"));
	const Bool chronoSwapFxFix = ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD"));
	if (chronoSwapFxFix && d->m_ra3InitiateFX)
		SageFXList::doFXPos(d->m_ra3InitiateFX, obj->getPosition());
	// OpenCNC (rules 4, E146 12-04, r45 2.1 / 2.2) the original's (7B6080 / 7B62D0). GGC_RA3_PP_CHRONOTIME_OLD=1: as before
	if (ra3NewWay())
	{
		ra3AtObject(obj);
		if (stage1CancelFix && d->m_mode == 0 && !ra3RiftSplit())
		{
			const SageChronoSpecialPower *tp = find(getObject(), linkID(), 1);
			if (tp && !tp->data()->m_ra3RiftTeleport)
				ra3ReadyNow();
		}
		return;
	}
	if (d->m_mode == 0)
	{
		// the Chrono Swap's first pick
		m_stored = obj->getID();
		return;
	}
	// the second: the stored one and this one change places
	SageChronoSpecialPower *store = linkedStore();
	Object *first = store ? TheGameLogic->findObjectByID(store->storedObject()) : nullptr;
	if (store)
		store->clearStored();
	RA3ChronoUpdate *chrono = RA3ChronoUpdate::of(getObject());
	if (first && first != obj && !first->isEffectivelyDead() && chrono)
		chrono->startSwap(first->getID(), obj->getID(), d->m_swapDelay, this);
}

//-------------------------------------------------------------------------------------------------
void SageChronoSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	const RA3ChronoSpecialPowerModuleData *d = getRA3ChronoSpecialPowerModuleData();
	if (!loc || getObject()->isDisabled() || !ra3ConditionsAllow(nullptr))
		return;
	RA3SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
	const Bool stage1CancelFix = ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD"));
	const Bool chronoSwapFxFix = ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD"));
	if (chronoSwapFxFix && d->m_ra3InitiateFX)
		SageFXList::doFXPos(d->m_ra3InitiateFX, loc);
	// OpenCNC (rules 4, E146 12-04, r45 2.2: 7B61A0 / 76BD10) the original's. GGC_RA3_PP_CHRONOTIME_OLD=1: as before
	if (ra3NewWay())
	{
		ra3AtLocation(*loc);
		if (stage1CancelFix && d->m_mode == 0 && !ra3RiftSplit() && !(d->m_riftDuration > 0 && ra3HasTeleportData()))
		{
			const SageChronoSpecialPower *tp = find(getObject(), linkID(), 1);
			if (tp && !tp->data()->m_ra3RiftTeleport)
				ra3ReadyNow();
		}
		return;
	}
	RA3ChronoUpdate *chrono = RA3ChronoUpdate::of(getObject());
	if (d->m_ocl)
		ObjectCreationList::create(d->m_ocl, getObject(), loc, loc, INVALID_ANGLE);
	if (d->m_mode == 1)
	{
		SageChronoSpecialPower *store = linkedStore();
		Coord3D from;
		if (store && store->storedPlace(from))
		{
			// (R6.8) the Chronosphere: what is at the remembered place now goes there, as it stood. (Multi-game 1.3.17b: the
			// Mastermind's teleport) a squad's member goes with its squad: the squad is sent, once, its members with it
			// (RA3ChronoUpdate)
			const RA3ChronoSpecialPowerModuleData *sd = store->getRA3ChronoSpecialPowerModuleData();
			store->clearStored();
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&from, sd->m_radius, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
			MemoryPoolObjectHolder hold(iter);
			std::vector<ObjectID> sent;
			for (Object *o = iter->first(); o; o = iter->next())
			{
				if (o == getObject() || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_MASKED))
					continue;
				if (sd->m_filter.isSet() && !sd->m_filter.matches(o, getObject()))
					continue;
				Object *goes = o;
				if (Object *squad = CC3HordeMemberUpdate::squadOf(o))
					goes = squad;
				if (std::find(sent.begin(), sent.end(), goes->getID()) != sent.end())
					continue;
				sent.push_back(goes->getID());
				Coord3D to = *loc;
				to.x += goes->getPosition()->x - from.x;
				to.y += goes->getPosition()->y - from.y;
				if (chrono)
					chrono->startMove(goes->getID(), to, d->m_swapDelay, this);
			}
			return;
		}
		// the stored one goes there
		Object *first = store ? TheGameLogic->findObjectByID(store->storedObject()) : nullptr;
		if (store)
			store->clearStored();
		if (first && !first->isEffectivelyDead() && chrono)
			chrono->startMove(first->getID(), *loc, d->m_swapDelay, this);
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
		chrono->startRift(ids, d->m_riftDelay, d->m_riftDuration, this);
	else
	{
		// (R6.8) the Chronosphere's first pick: the place (what is there when the second comes goes)
		m_place = *loc;
		m_hasPlace = TRUE;
		m_stored = ids.empty() ? INVALID_ID : ids.front();
	}
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, E146 12-04, the chrono package: claude_docs/chronopkg_1204.md; r45_result_A 2-(a) / 2-(b), r46_result_A 2-(c) /
// 2-(d), t26a_decode 5: the Chrono Swap's two markers, gone at T, back at T + 15) the original's store / teleport
//-------------------------------------------------------------------------------------------------
Bool SageChronoSpecialPower::ra3TimeOn() { return ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_CHRONOTIME_OLD")); }
Bool SageChronoSpecialPower::ra3MarkerOn() { return ra3TimeOn() && ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_CHRONOMARKER_OLD")); }
Bool SageChronoSpecialPower::ra3MarkerDieOn() { return ra3MarkerOn() && ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_MARKERDIE_OLD")); }
Bool SageChronoSpecialPower::ra3RestoreOn() { return ra3TimeOn() && ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_RESTORE_OLD")); }
// OpenCNC (rules 4, E219 12-08, 10'-d: the 10' leftovers survey E217, #13 / #14) PP_RIFT_TELEPORT (OCP2-11 / CHR-R1 plan A; R47A-12) and
// CHRONO_APPEAR_ORDER (R47T-15), each with the chrono time's
Bool SageChronoSpecialPower::ra3RiftTeleportOn() { return ra3TimeOn() && ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_RIFT_TELEPORT_OLD")); }
Bool SageChronoSpecialPower::ra3AppearOrderOn() { return ra3TimeOn() && ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_APPEAR_ORDER_OLD")); }

Bool SageChronoSpecialPower::ra3RiftSplit() const
{
	if (mode() != 0 || !ra3RiftTeleportOn())
		return FALSE;
	const SageChronoSpecialPower *teleport = find(getObject(), linkID(), 1);
	return teleport != nullptr && teleport->data()->m_ra3RiftTeleport;
}

Bool SageChronoSpecialPower::isModuleForPower( const RA3SpecialPowerTemplate *specialPowerTemplate ) const
{
	// (rules 4, E219 12-08) the rift's teleport module (imported for PP_RIFT_TELEPORT) is not there but in a Red Alert 3 game of rules 4
	// with GGC_RA3_PP_RIFT_TELEPORT_OLD not 1 (rules 3, =1: no one finds it, as the HEAD had none)
	if (data()->m_ra3RiftTeleport && !ra3RiftTeleportOn())
		return FALSE;
	return RA3SpecialPowerModule::isModuleForPower(specialPowerTemplate);
}

Bool SageChronoSpecialPower::ra3NewWay() const
{
	if (!ra3TimeOn())
		return FALSE;
	if (ra3HasTeleportData())
		return TRUE;
	const SageChronoSpecialPower *teleport = mode() == 0 ? find(getObject(), linkID(), 1) : nullptr;
	return teleport != nullptr && teleport->ra3HasTeleportData();
}

void SageChronoSpecialPower::ra3Store(Object *obj)
{
	if (!obj)
		return;
	Object *keep = obj;
	if (Object *squad = CC3HordeMemberUpdate::squadOf(obj))
		keep = squad;
	if (std::find(m_ra3Stored.begin(), m_ra3Stored.end(), keep->getID()) != m_ra3Stored.end())
		return;
	m_ra3Stored.push_back(keep->getID());
	if (!ra3MarkerOn() || data()->m_ra3TargetMarker.isEmpty())
		return;
	// 76BA10: the marker of the stored object's team (its player's default team when it has none; STAND-IN for the team's +0x1F8
	// test), where it is, facing its way (an object: its id and its random draw, as the original's Object_create)
	const ThingTemplate *tt = TheThingFactory->findTemplate(data()->m_ra3TargetMarker, FALSE);
	Team *team = keep->getTeam();
	if (!team && keep->getControllingPlayer())
		team = keep->getControllingPlayer()->getDefaultTeam();
	if (!tt || !team)
		return;
	Object *marker = TheThingFactory->newObject(tt, team);
	if (!marker)
		return;
	Coord3D mpos = *keep->getPosition();
	if (ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_BEACON_OLD")))
		mpos.z += keep->getGeometryInfo().getMaxHeightAbovePosition(); // 0x0073B5E0 AttachUpdate USE_GEOMETRY
	marker->setPosition(&mpos);
	marker->setOrientation(keep->getOrientation());
	m_ra3Markers.push_back(marker->getID());
	m_ra3Markers.push_back(keep->getID());
	if (RA3ChronoUpdate *chrono = RA3ChronoUpdate::of(getObject()))
		chrono->ra3WakeNow();
}

void SageChronoSpecialPower::ra3ClearStore()
{
	for (size_t i = 0; i < m_ra3Markers.size(); i += 2)
		if (Object *marker = TheGameLogic->findObjectByID(m_ra3Markers[i]))
			TheGameLogic->destroyObject(marker);
	m_ra3Markers.clear();
	m_ra3Stored.clear();
}

void SageChronoSpecialPower::ra3StoreAt(const Coord3D &at)
{
	const RA3ChronoSpecialPowerModuleData *d = data();
	m_place = at;
	m_hasPlace = TRUE;
	ra3ClearStore();
	// 795680: what the Filter takes within Radius (as the old way took them: not its own object, the dead, the masked; near to far,
	// STAND-IN for the original's order)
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
		if (Object *fx = ObjectCreationList::create(d->m_ocl, getObject(), &at, &at, INVALID_ANGLE))
			m_ra3Fx = fx->getID();
}

void SageChronoSpecialPower::ra3UseAgain()
{
	if (m_pausedCount > 0 || getObject()->isDisabled())
		return;
	if (!getRA3ChronoSpecialPowerModuleData()->m_updateModuleStartsAttack)
		startPowerRecharge();
}

void SageChronoSpecialPower::ra3ReadyNow()
{
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	if (m_pausedCount <= 0 && sp && !sp->ra3SharedSync() && !sp->isSharedNSync())
		setReadyFrame(TheGameLogic->getFrame());
}

void SageChronoSpecialPower::ra3Refund()
{
	ra3ClearStore();
	ra3KillFx();
	ra3ReadyNow();
}

void SageChronoSpecialPower::ra3KillFx()
{
	if (m_ra3Fx != INVALID_ID)
		if (Object *fx = TheGameLogic->findObjectByID(m_ra3Fx))
			if (!fx->isEffectivelyDead())
				fx->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
	m_ra3Fx = INVALID_ID;
}

Bool SageChronoSpecialPower::ra3TendMarkers()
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
			if (ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_BEACON_OLD")))
				mpos.z += on->getGeometryInfo().getMaxHeightAbovePosition(); // 0x0073B5E0 AttachUpdate USE_GEOMETRY
			marker->setPosition(&mpos);	// STICK_TO_PARENT TELEPORT
		}
		else if (ra3MarkerDieOn())
		{
			// spec D (7A9BE0 -> 73BC40, Flags bit 13 DIE_WHEN_DETACH_ALWAYS -> 79EA50(marker, 6, 1)); gone too, nothing of it taking it
			// away (STAND-IN: the marker has no death module of ours)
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

std::vector<AsciiString> SageChronoSpecialPower::markerObjectsOf(const ThingTemplate *t)
{
	std::vector<AsciiString> out;
	if (!t)
		return out;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (const RA3ChronoSpecialPowerModuleData *d = dynamic_cast<const RA3ChronoSpecialPowerModuleData *>(mi.getNthData(i)))
			if (d->m_ra3TargetMarker.isNotEmpty())
				out.push_back(d->m_ra3TargetMarker);
	return out;
}

void SageChronoSpecialPower::ra3AtObject(Object *obj)
{
	if (mode() == 0)
	{
		// 7B6080: the old markers and list gone, this one stored (its marker)
		ra3ClearStore();
		ra3Store(obj);
		m_stored = obj->getID();
		return;
	}
	// 7B62D0: with the store's list not empty this one stored too (its marker), A = its place, B = the first one's; the teleport's
	// update woken InitialDelay later (6ED260); its OCL at A (70AEB0)
	SageChronoSpecialPower *store = linkedStore();
	RA3ChronoUpdate *chrono = RA3ChronoUpdate::of(getObject());
	if (!store || !chrono || store->ra3Stored().empty() || !ra3HasTeleportData())
		return;
	const Object *first = TheGameLogic->findObjectByID(store->ra3Stored().front());
	if (ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD")))
		store->ra3UseAgain();
	store->ra3Store(obj);
	const Coord3D a = *obj->getPosition();
	const Coord3D b = first ? *first->getPosition() : a;
	chrono->ra3StartTeleport(a, b, this);
	if (data()->m_ocl)
		ObjectCreationList::create(data()->m_ocl, getObject(), &a, &a, INVALID_ANGLE);
}

void SageChronoSpecialPower::ra3AtLocation(const Coord3D &loc)
{
	const RA3ChronoSpecialPowerModuleData *d = data();
	// OpenCNC (rules 4, E219 12-08, 10'-d PP_RIFT_TELEPORT: R47A-12, 7B6110 / 7B61A0 E1, LogicCommand.xml E2) with the rift's teleport its
	// own module (the human's button) its store only picks: 7B61A0 below (the place, its list; its recharge by the base class); nothing is
	// sent. The computer's rift (Command_ChronoRiftSelectLvlN, no NextLogicCommand; no rift teleport in its command set) so sends nothing:
	// the original's bug B-RIFT1, kept (rule 10). =1: the store does it all, as before
	const Bool rift = mode() == 0 && d->m_riftDuration > 0 && ra3HasTeleportData() && !ra3RiftSplit();
	if (mode() == 0 && !rift)
	{
		// OpenCNC (rules 4, Route 1 R1-1 CHRONO_OCL_SNAP: 0x7B61A0 line 122 checks `if (!ptr2[32])` before spawning OCL so re-selecting
		// the Chronosphere store point reuses/preserves the single persistent sphere handle until 0x7A7CA0 kills it, instead of dropping
		// m_ra3Fx and leaking an orphan persistent sphere; if the old sphere died meanwhile, allow recreating it; =1: reset m_ra3Fx as before, E1 + E2)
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
		if (logArrivals() && ra3RiftSplit())	// (E219) the rift's store: the pick only (B-RIFT1)
			fprintf(stderr, "[ra3chrono] frame %u the rift's store picks at %.1f %.1f: %u stored, nothing sent\n", TheGameLogic->getFrame(),
				loc.x, loc.y, (unsigned)m_ra3Stored.size());
		return;
	}
	// 76BD10: A = the store's place (none: this one), B = this one; woken InitialDelay later; its OCL here (the rift, whose store does it
	// all: its teleport's, RA3TeleportOCL)
	RA3ChronoUpdate *chrono = RA3ChronoUpdate::of(getObject());
	if (!chrono)
		return;
	Coord3D a = loc;
	Coord3D place;
	SageChronoSpecialPower *store = mode() == 1 ? linkedStore() : nullptr;
	if (store && ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD")))
		store->ra3UseAgain();
	if (store && store->storedPlace(place) && !(place.x == 0.0f && place.y == 0.0f && place.z == 0.0f))
		a = place;
	chrono->ra3StartTeleport(a, loc, this);
	const ObjectCreationList *ocl = mode() == 1 ? d->m_ocl : nullptr;
	// (rules 4, E219 12-08, PP_RIFT_TELEPORT) the rift's teleport module makes its OCL (the beacon, by name) here too (76BD10, R46A-7)
	if ((rift || d->m_ra3RiftTeleport) && d->m_ra3TeleportOCL.isNotEmpty() && TheObjectCreationListStore)
		ocl = TheObjectCreationListStore->findObjectCreationList(d->m_ra3TeleportOCL.str());
	if (ocl)
		ObjectCreationList::create(ocl, getObject(), &loc, &loc, INVALID_ANGLE);
}

//-------------------------------------------------------------------------------------------------
void SageChronoSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (R6.8) the place it remembers
	* 3: (rules 4, E146 12-04) the store's list, markers, persistent object */
//-------------------------------------------------------------------------------------------------
void SageChronoSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;	// (rules 4, E146 12-04: 3)
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
	xfer->xferObjectID( &m_stored );
	if (version >= 2)
	{
		xfer->xferCoord3D( &m_place );
		xfer->xferBool( &m_hasPlace );
	}
	// (rules 4, E146 12-04) the store's list, its markers, its persistent object
	if (version >= 3)
	{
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
}

//-------------------------------------------------------------------------------------------------
void SageChronoSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
