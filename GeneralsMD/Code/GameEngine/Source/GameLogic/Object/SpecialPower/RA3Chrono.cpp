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
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/RA3Chrono.h"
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
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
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
	const Bool crush = RA3ChronoSpecialPower::ra3TimeOn() && !(crushOld != nullptr && crushOld[0] == '1');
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
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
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
		{ "RA3InitiateFX", INI::parseFXList, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3InitiateFX) },
		{ "RA3TriggerFX", INI::parseFXList, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3TriggerFX) },
		{ "RA3TargetFX", INI::parseFXList, nullptr, offsetof(RA3ChronoSpecialPowerModuleData, m_ra3TargetFX) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ChronoSpecialPower::RA3ChronoSpecialPower( Thing *thing, const ModuleData *moduleData ) : SpecialPowerModule( thing, moduleData ),
	m_stored(INVALID_ID), m_hasPlace(FALSE), m_ra3Fx(INVALID_ID)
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
const RA3ChronoSpecialPower *RA3ChronoSpecialPower::find(const Object *obj, Int link, Int mode)
{
	static const NameKeyType key = NAMEKEY("RA3ChronoSpecialPower");
	if (!obj)
		return nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if ((*m)->getModuleNameKey() == key)
		{
			const RA3ChronoSpecialPower *p = static_cast<const RA3ChronoSpecialPower *>(*m);
			if (p->linkID() == link && p->mode() == mode)
				return p;
		}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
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
	SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	const Bool stage1CancelFix = ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD"));
	const Bool chronoSwapFxFix = ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD"));
	if (chronoSwapFxFix && d->m_ra3InitiateFX)
		FXList::doFXPos(d->m_ra3InitiateFX, obj->getPosition());
	// OpenCNC (rules 4, E146 12-04, r45 2.1 / 2.2) the original's (7B6080 / 7B62D0). GGC_RA3_PP_CHRONOTIME_OLD=1: as before
	if (ra3NewWay())
	{
		ra3AtObject(obj);
		if (stage1CancelFix && d->m_mode == 0 && !ra3RiftSplit())
		{
			const RA3ChronoSpecialPower *tp = find(getObject(), linkID(), 1);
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
	RA3ChronoSpecialPower *store = linkedStore();
	Object *first = store ? TheGameLogic->findObjectByID(store->storedObject()) : nullptr;
	if (store)
		store->clearStored();
	RA3ChronoUpdate *chrono = RA3ChronoUpdate::of(getObject());
	if (first && first != obj && !first->isEffectivelyDead() && chrono)
		chrono->startSwap(first->getID(), obj->getID(), d->m_swapDelay, this);
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	const RA3ChronoSpecialPowerModuleData *d = getRA3ChronoSpecialPowerModuleData();
	if (!loc || getObject()->isDisabled() || !ra3ConditionsAllow(nullptr))
		return;
	SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
	const Bool stage1CancelFix = ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD"));
	const Bool chronoSwapFxFix = ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD"));
	if (chronoSwapFxFix && d->m_ra3InitiateFX)
		FXList::doFXPos(d->m_ra3InitiateFX, loc);
	// OpenCNC (rules 4, E146 12-04, r45 2.2: 7B61A0 / 76BD10) the original's. GGC_RA3_PP_CHRONOTIME_OLD=1: as before
	if (ra3NewWay())
	{
		ra3AtLocation(*loc);
		if (stage1CancelFix && d->m_mode == 0 && !ra3RiftSplit() && !(d->m_riftDuration > 0 && ra3HasTeleportData()))
		{
			const RA3ChronoSpecialPower *tp = find(getObject(), linkID(), 1);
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
		RA3ChronoSpecialPower *store = linkedStore();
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
Bool RA3ChronoSpecialPower::ra3TimeOn() { return ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_CHRONOTIME_OLD")); }
Bool RA3ChronoSpecialPower::ra3MarkerOn() { return ra3TimeOn() && ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_CHRONOMARKER_OLD")); }
Bool RA3ChronoSpecialPower::ra3MarkerDieOn() { return ra3MarkerOn() && ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_MARKERDIE_OLD")); }
Bool RA3ChronoSpecialPower::ra3RestoreOn() { return ra3TimeOn() && ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_RESTORE_OLD")); }
// OpenCNC (rules 4, E219 12-08, 10'-d: the 10' leftovers survey E217, #13 / #14) PP_RIFT_TELEPORT (OCP2-11 / CHR-R1 plan A; R47A-12) and
// CHRONO_APPEAR_ORDER (R47T-15), each with the chrono time's
Bool RA3ChronoSpecialPower::ra3RiftTeleportOn() { return ra3TimeOn() && ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_PP_RIFT_TELEPORT_OLD")); }
Bool RA3ChronoSpecialPower::ra3AppearOrderOn() { return ra3TimeOn() && ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONO_APPEAR_ORDER_OLD")); }

Bool RA3ChronoSpecialPower::ra3RiftSplit() const
{
	if (mode() != 0 || !ra3RiftTeleportOn())
		return FALSE;
	const RA3ChronoSpecialPower *teleport = find(getObject(), linkID(), 1);
	return teleport != nullptr && teleport->data()->m_ra3RiftTeleport;
}

Bool RA3ChronoSpecialPower::isModuleForPower( const SpecialPowerTemplate *specialPowerTemplate ) const
{
	// (rules 4, E219 12-08) the rift's teleport module (imported for PP_RIFT_TELEPORT) is not there but in a Red Alert 3 game of rules 4
	// with GGC_RA3_PP_RIFT_TELEPORT_OLD not 1 (rules 3, =1: no one finds it, as the HEAD had none)
	if (data()->m_ra3RiftTeleport && !ra3RiftTeleportOn())
		return FALSE;
	return SpecialPowerModule::isModuleForPower(specialPowerTemplate);
}

Bool RA3ChronoSpecialPower::ra3NewWay() const
{
	if (!ra3TimeOn())
		return FALSE;
	if (ra3HasTeleportData())
		return TRUE;
	const RA3ChronoSpecialPower *teleport = mode() == 0 ? find(getObject(), linkID(), 1) : nullptr;
	return teleport != nullptr && teleport->ra3HasTeleportData();
}

void RA3ChronoSpecialPower::ra3Store(Object *obj)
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

void RA3ChronoSpecialPower::ra3ClearStore()
{
	for (size_t i = 0; i < m_ra3Markers.size(); i += 2)
		if (Object *marker = TheGameLogic->findObjectByID(m_ra3Markers[i]))
			TheGameLogic->destroyObject(marker);
	m_ra3Markers.clear();
	m_ra3Stored.clear();
}

void RA3ChronoSpecialPower::ra3StoreAt(const Coord3D &at)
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

void RA3ChronoSpecialPower::ra3UseAgain()
{
	if (m_pausedCount > 0 || getObject()->isDisabled())
		return;
	if (!getRA3ChronoSpecialPowerModuleData()->m_updateModuleStartsAttack)
		startPowerRecharge();
}

void RA3ChronoSpecialPower::ra3ReadyNow()
{
	const SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	if (m_pausedCount <= 0 && sp && !sp->ra3SharedSync() && !sp->isSharedNSync())
		setReadyFrame(TheGameLogic->getFrame());
}

void RA3ChronoSpecialPower::ra3Refund()
{
	ra3ClearStore();
	ra3KillFx();
	ra3ReadyNow();
}

void RA3ChronoSpecialPower::ra3KillFx()
{
	if (m_ra3Fx != INVALID_ID)
		if (Object *fx = TheGameLogic->findObjectByID(m_ra3Fx))
			if (!fx->isEffectivelyDead())
				fx->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
	m_ra3Fx = INVALID_ID;
}

Bool RA3ChronoSpecialPower::ra3TendMarkers()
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

std::vector<AsciiString> RA3ChronoSpecialPower::markerObjectsOf(const ThingTemplate *t)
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

void RA3ChronoSpecialPower::ra3AtObject(Object *obj)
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
	RA3ChronoSpecialPower *store = linkedStore();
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

void RA3ChronoSpecialPower::ra3AtLocation(const Coord3D &loc)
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
		const Bool keepSphere = TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(chronoSnapOld != nullptr && chronoSnapOld[0] == '1');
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
	RA3ChronoSpecialPower *store = mode() == 1 ? linkedStore() : nullptr;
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
void RA3ChronoSpecialPower::crc( Xfer *xfer )
{
	SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (R6.8) the place it remembers
	* 3: (rules 4, E146 12-04) the store's list, markers, persistent object */
//-------------------------------------------------------------------------------------------------
void RA3ChronoSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;	// (rules 4, E146 12-04: 3)
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerModule::xfer( xfer );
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
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
	}
	else
		o->clearDisabled(DISABLED_HELD);
	if (Drawable *draw = o->getDrawable())
		draw->setDrawableHidden(on);
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::startRift(const std::vector<ObjectID> &ids, UnsignedInt delay, UnsignedInt duration, const RA3ChronoSpecialPower *by)
{
	Job j;
	j.kind = RIFT_LEAVE;
	j.link = by ? by->linkID() : 0;
	j.mode = by ? by->mode() : 0;
	j.frame = TheGameLogic->getFrame() + delay;
	j.duration = duration;
	j.ids = ids;
	j.to.zero();
	m_jobs.push_back(j);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::startSwap(ObjectID a, ObjectID b, UnsignedInt delay, const RA3ChronoSpecialPower *by)
{
	Job j;
	j.kind = SWAP;
	j.link = by ? by->linkID() : 0;
	j.mode = by ? by->mode() : 0;
	j.frame = TheGameLogic->getFrame() + delay;
	j.ids.push_back(a);
	j.ids.push_back(b);
	j.to.zero();
	m_jobs.push_back(j);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::startMove(ObjectID a, const Coord3D &to, UnsignedInt delay, const RA3ChronoSpecialPower *by)
{
	Job j;
	j.kind = MOVE;
	j.link = by ? by->linkID() : 0;
	j.mode = by ? by->mode() : 0;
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
	// OpenCNC (rules 4, E146 12-04, r45 2.2: 4F81F0, the zero mask) the original's teleports wait a frame while its object is disabled
	const Bool ra3Held = getObject()->isDisabled();
	m_ra3InUpdate = TRUE;
	std::vector<Job> later;
	// (R6.8 (3)) what arrives now, together by the power that sends it (and whether sent or back from out of time)
	struct Arrival
	{
		Int link;
		Int mode;
		Bool sent;
		std::vector<ObjectID> ids;
	};
	std::vector<Arrival> arrivals;
	auto arrive = [&](const Job &job, Bool sent, ObjectID id)
	{
		for (Arrival &a : arrivals)
			if (a.link == job.link && a.mode == job.mode && a.sent == sent)
			{
				a.ids.push_back(id);
				return;
			}
		Arrival a;
		a.link = job.link;
		a.mode = job.mode;
		a.sent = sent;
		a.ids.push_back(id);
		arrivals.push_back(a);
	};
	for (size_t i = 0; i < m_jobs.size(); ++i)
	{
		Job j = m_jobs[i];
		if (now < j.frame)
		{
			later.push_back(j);
			continue;
		}
		// OpenCNC (rules 4, E146 12-04, r45 2.2) the original's teleport: its first wake (7D4ED0), its second (7D4740)
		if (j.kind == RA3_TELEPORT)
		{
			if (ra3Held)
				j.frame = now + 1;
			else if (j.stage == 0)
			{
				if (!ra3FirstWake(j, now))
					continue;
			}
			else
			{
				ra3SecondWake(j);
				continue;
			}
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
				arrive(j, FALSE, j.ids[k]);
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
					RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
				if (AIUpdateInterface *ai = b->getAI())
					RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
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
					RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
				// (multi-game 1.3.17b) a squad: its members there too, in formation
				if (CC3HordeContain *squad = CC3HordeContain::of(a))
					squad->membersTeleport(to, a->getOrientation());
				arrive(j, TRUE, j.ids[0]);
			}
		}
	}
	m_jobs.swap(later);
	for (const Arrival &a : arrivals)
		arrived(a.ids, a.link, a.mode, a.sent);
	// OpenCNC (rules 4, E146 12-04, r45 2.1 / spec D) the stores' markers kept on their objects (killed when theirs are gone) each frame
	// while there are any (RA3ChronoSpecialPower::ra3TendMarkers; none unless GGC_RA3_PP_CHRONOMARKER_OLD is not 1)
	Bool tend = FALSE;
	if (RA3ChronoSpecialPower::ra3MarkerOn())
	{
		static const NameKeyType powerKey = NAMEKEY("RA3ChronoSpecialPower");
		for (BehaviorModule **m = getObject()->getBehaviorModules(); *m; ++m)
			if ((*m)->getModuleNameKey() == powerKey && static_cast<RA3ChronoSpecialPower *>(*m)->ra3TendMarkers())
				tend = TRUE;
	}
	m_ra3InUpdate = FALSE;
	if (m_jobs.empty())
		return tend ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
	UnsignedInt next = m_jobs.front().frame;
	for (const Job &j : m_jobs)
		if (j.frame < next)
			next = j.frame;
	return next > now && !tend ? UPDATE_SLEEP(next - now) : UPDATE_SLEEP_NONE;	// (rules 4, E146 12-04: tend)
}

//-------------------------------------------------------------------------------------------------
/** (R6.8 (3)) What arrived together (sent there, or back from out of time) and what is there: what the power's
	* InstaKillFilter takes dies on the way (sent); on something its CollidesWith takes (not one that came with it), by its
	* Telefrag: what arrives dies, or each loses as much health as the other had */
//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::arrived(const std::vector<ObjectID> &ids, Int link, Int mode, Bool sent)
{
	const RA3ChronoSpecialPower *by = RA3ChronoSpecialPower::find(getObject(), link, mode);
	if (!by)
		return;
	const RA3ChronoSpecialPowerModuleData *d = by->data();
	if (sent && d->m_instaKill.isSet())
		for (ObjectID id : ids)
		{
			Object *o = TheGameLogic->findObjectByID(id);
			if (o && !o->isEffectivelyDead() && d->m_instaKill.matches(o, getObject()))
			{
				if (logArrivals())
					fprintf(stderr, "[ra3chrono] frame %u %s %u dies on the way\n", TheGameLogic->getFrame(),
					        o->getTemplate()->getName().str(), (unsigned)o->getID());
				o->kill();
			}
		}
	if ((d->m_telefrag != RA3_TELEFRAG_HEALTH_SUBTRACTION && d->m_telefrag != RA3_TELEFRAG_INSTANT_DEATH_TELEPORTER_ONLY) ||
	    !d->m_collidesWith.isSet())
		return;
	for (ObjectID id : ids)
	{
		Object *a = TheGameLogic->findObjectByID(id);
		if (!a || a->isEffectivelyDead())
			continue;
		const Real reach = a->getGeometryInfo().getBoundingCircleRadius() + 250.0f;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(a->getPosition(), reach, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		for (Object *b = iter->first(); b && !a->isEffectivelyDead(); b = iter->next())
		{
			if (b == a || b == getObject() || b->isEffectivelyDead() || b->testStatus(OBJECT_STATUS_MASKED))
				continue;
			if (std::find(ids.begin(), ids.end(), b->getID()) != ids.end() || !d->m_collidesWith.matches(b, getObject()))
				continue;
			// (R8.7) on its footprint, whatever the heights (a building's ground levelled under it, the unit's not)
			Coord3D at = *a->getPosition();
			at.z = b->getPosition()->z;
			if (!ThePartitionManager->geomCollidesWithGeom(&at, a->getGeometryInfo(), a->getOrientation(),
			                                               b->getPosition(), b->getGeometryInfo(), b->getOrientation()))
				continue;
			if (logArrivals())
				fprintf(stderr, "[ra3chrono] frame %u %s %u at %.1f %.1f lands on %s %u at %.1f %.1f\n", TheGameLogic->getFrame(),
				        a->getTemplate()->getName().str(), (unsigned)a->getID(), a->getPosition()->x, a->getPosition()->y,
				        b->getTemplate()->getName().str(), (unsigned)b->getID(), b->getPosition()->x, b->getPosition()->y);
			if (d->m_telefrag == RA3_TELEFRAG_INSTANT_DEATH_TELEPORTER_ONLY)
			{
				// (rules 4, E146 12-04, r45 2-(a): 7D4740's 79EA50(it, 1, 2, its owner)) CRUSH / CRUSHED from the power's object
				if (RA3ChronoSpecialPower::ra3TimeOn())
					ra3Kill(a, getObject());
				else
					a->kill();
				break;
			}
			BodyModuleInterface *ba = a->getBodyModule();
			BodyModuleInterface *bb = b->getBodyModule();
			if (!ba || !bb)
				continue;
			const Real ha = ba->getHealth(), hb = bb->getHealth();
			hurt(a, b, hb);
			hurt(b, a, ha);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E146 12-04, the chrono package: claude_docs/chronopkg_1204.md; r45_result_A 2-(a), r46_result_A 2-(c); t26a_decode
	5: the Chrono Swap's two gone at T, back at T + 15) the original's teleport (76BD10 / 7B62D0 -> 6ED260; 7D9E50 -> 7D4ED0 / 7D4740) */
//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::ra3StartTeleport(const Coord3D &a, const Coord3D &b, const RA3ChronoSpecialPower *by)
{
	Job j;
	j.kind = RA3_TELEPORT;
	j.link = by->linkID();
	j.mode = by->mode();
	// 6ED260: now + trunc(15 x InitialDelayTime) (0: this frame, after the command)
	j.frame = TheGameLogic->getFrame() + (UnsignedInt)(Int)(15.0f * by->data()->m_ra3InitialDelay);
	j.from = a;
	j.to = b;
	j.stage = 0;
	j.partner = INVALID_ID;
	m_jobs.push_back(j);
	// its first wake this frame when that is now (its update after the command; UPDATE_SLEEP_NONE would be the next frame when it
	// sleeps), else as soon as it can (its update works out the frame)
	setWakeFrame(getObject(), j.frame <= TheGameLogic->getFrame() ? UPDATE_SLEEP(0) : UPDATE_SLEEP_NONE);
}

void RA3ChronoUpdate::ra3WakeNow()
{
	if (!m_ra3InUpdate)	// (its update keeps itself awake while there are markers)
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

/// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 RIFT_SHADER) a Red Alert 3 game of rules 4 with GGC_RA3_RIFT_SHADER_OLD unset
static Bool ra3RiftShaderOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_RIFT_SHADER_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

static Bool ra3ChronoRiftPhaseCollideOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E260, RIFT_SHADER: R51-87 = R51C-87; 7CAA70 7CABC7-7CABE1, E2: with its data's Shader the drawable 75D0B0 has just hidden is shown again
/// (529280(0)) and drawn with that ShaderOverride (539060)) what the teleport has just taken out of time drawn with it: shown, its look the
/// ShaderOverride of that name (the client's: Drawable::setRA3RiftShader; RA3ModelDraw's lookOf). Not saved (a game loaded in the rift:
/// drawn plain). STAND-IN: the shader's place among an attribute modifier's (frozen, the Iron Curtain): by Priority, as the pool's
static void ra3ShowInRift(const std::vector<ObjectID> &ids, const AsciiString &shader)
{
	const Sage::Asset *look = TheSageAssetManager ? TheSageAssetManager->find("ShaderOverride", shader.str()) : nullptr;
	for (ObjectID id : ids)
	{
		Object *o = TheGameLogic->findObjectByID(id);
		Drawable *draw = o ? o->getDrawable() : nullptr;
		if (!draw)
			continue;
		draw->setDrawableHidden(FALSE);
		draw->setRA3RiftShader(look);
	}
}

Bool RA3ChronoUpdate::ra3FirstWake(Job &j, UnsignedInt now)
{
	RA3ChronoSpecialPower *by = const_cast<RA3ChronoSpecialPower *>(RA3ChronoSpecialPower::find(getObject(), j.link, j.mode));
	RA3ChronoSpecialPower *store = j.mode == 0 ? by : const_cast<RA3ChronoSpecialPower *>(RA3ChronoSpecialPower::find(getObject(), j.link, 0));
	if (!by || !store)
		return FALSE;	// (7D4ED0's 1, no store: STAND-IN, nothing)
	const RA3ChronoSpecialPowerModuleData *d = by->data();
	// 7B6110 (GetObjectsCurrentlyAtStorePosition): spec C first (7B5F30: the store used again, its timer from now: the Chronosphere's
	// public timer; not the rift's, whose store is its button), then its list made anew at A
	if (d->m_ra3GetObjectsAtStore)
	{
		if (store != by && RA3ChronoSpecialPower::ra3RestoreOn())
			store->ra3UseAgain();
		store->ra3StoreAt(j.from);
	}
	const std::vector<ObjectID> ids = store->ra3Stored();
	Object *owner = getObject();
	j.ids.clear();
	j.wasIndestructible.clear();
	j.partner = INVALID_ID;
	// 7D4ED0's return: trunc(15 x DelayTime), 0 as 1 (4F81F0)
	Int delay = (Int)(15.0f * d->m_ra3DelayTime);
	if (delay < 1)
		delay = 1;
	for (size_t k = 0; k < ids.size(); ++k)
	{
		Object *o = TheGameLogic->findObjectByID(ids[k]);
		if (!o || o->isEffectivelyDead())
			continue;	// (STAND-IN: the original's with one dead, E0)
		if (d->m_instaKill.isSet() && d->m_instaKill.matches(o, owner))
		{
			// InstaKillObjectFilter: dead on the spot (79EA50(it, 1, 2, its owner)), not sent
			if (logArrivals())
				fprintf(stderr, "[ra3chrono] frame %u %s %u dies at once\n", now, o->getTemplate()->getName().str(), (unsigned)o->getID());
			ra3Kill(o, owner);
			continue;
		}
		if (d->m_telefrag == RA3_TELEFRAG_SWAP)
		{
			// the swap: the next one its partner; both standing: A, B their places, both gone (the partner first); else both steps'
			// recharges back now (6EBD40, 7B6240), nothing sent
			Object *partner = k + 1 < ids.size() ? TheGameLogic->findObjectByID(ids[k + 1]) : nullptr;
			if (!partner || partner->isEffectivelyDead())
			{
				if (logArrivals())
					fprintf(stderr, "[ra3chrono] frame %u swap without its pair: both recharges back\n", now);
				by->ra3ReadyNow();
				store->ra3Refund();
				return FALSE;
			}
			j.from = *o->getPosition();
			j.to = *partner->getPosition();
			j.partner = partner->getID();
			if (ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD")) && d->m_ra3TriggerFX)
			{
				FXList::doFXPos(d->m_ra3TriggerFX, partner->getPosition());
				FXList::doFXPos(d->m_ra3TriggerFX, o->getPosition());
			}
			ra3Vanish(j, partner);
			ra3Vanish(j, o);
			break;
		}
		if (ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD")) && d->m_ra3TriggerFX)
			FXList::doFXPos(d->m_ra3TriggerFX, o->getPosition());
		ra3Vanish(j, o);
	}
	// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 RIFT_SHADER: R51-87 = R51C-87, 7CAA70, E2 + E1; the rift's data
	// ShaderOverride_ObjectsChronoRift, PlayerSpellBook.xml 136 / 181 / 225, E2) what the rift took is seen, with its shader, not hidden (the
	// user's 12-13 playtest no. 5); the swap's and the Chronosphere's (no Shader) hidden as before. The client's look only (our out of time:
	// MASKED, UNSELECTABLE, NO_COLLISIONS, unhurt, as before). GGC_RA3_RIFT_SHADER_OLD=1 (and rules 2 / 3): hidden, as before
	if (ra3RiftShaderOn() && d->m_ra3RiftShader.isNotEmpty())
		ra3ShowInRift(j.ids, d->m_ra3RiftShader);
	if (logArrivals())
		fprintf(stderr, "[ra3chrono] frame %u first wake: %u gone, back at %u\n", now, (unsigned)j.ids.size(), now + (UnsignedInt)delay);
	j.stage = 1;
	j.frame = now + (UnsignedInt)delay;
	return TRUE;
}

void RA3ChronoUpdate::ra3SecondWake(Job &j)
{
	const RA3ChronoSpecialPower *by = RA3ChronoSpecialPower::find(getObject(), j.link, j.mode);
	RA3ChronoSpecialPower *store = const_cast<RA3ChronoSpecialPower *>(j.mode == 0 ? by : RA3ChronoSpecialPower::find(getObject(), j.link, 0));
	// 7D4740: their fade-in (PARALYZED that long): FadeInTime, times ceil(|A - B| / Scale) with a Scale; cut to frames
	Real secs = by ? by->data()->m_ra3FadeInTime : 0.0f;
	if (by && by->data()->m_ra3FadeScale != 0.0f)
	{
		const Real dx = j.to.x - j.from.x, dy = j.to.y - j.from.y, dz = j.to.z - j.from.z;
		const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
		secs = ceilf(dist / by->data()->m_ra3FadeScale) * secs;
	}
	const UnsignedInt frames = (UnsignedInt)(Int)(15.0f * secs);
	std::vector<ObjectID> back;
	// OpenCNC (rules 4, E219 12-08, 10'-d CHRONO_APPEAR_ORDER: R47T-15, t46q f12076 E3: 7D4740 -> 7CABF0 1063 first (caller 7D4C52), 1064
	// after (7D4CF7)) the swap's: the store's one (its first pick) back first, its partner (gone first) after; the others in their order.
	// =1: as they vanished (the loop head below kept as the order's: no line taken out, E219 12-09)
	std::vector<size_t> order;
	for (size_t k = 0; k < j.ids.size(); ++k)
		order.push_back(k);
	if (j.partner != INVALID_ID && RA3ChronoSpecialPower::ra3AppearOrderOn())
		std::stable_partition(order.begin(), order.end(), [&j](size_t k) { return j.ids[k] != j.partner; });
	for (size_t n = 0; n < order.size(); ++n)
	{
		const size_t k = order[n];
		Object *o = TheGameLogic->findObjectByID(j.ids[k]);
		if (!o)
			continue;
		// where it goes: its place - A + B (the swap's partner: A), on the water or the ground
		Coord3D to = *o->getPosition();
		if (o->getID() == j.partner)
			to = j.from;
		else
		{
			to.x += j.to.x - j.from.x;
			to.y += j.to.y - j.from.y;
		}
		to.z = ra3SurfaceZ(to);
		ra3Appear(o, to, frames, k < j.wasIndestructible.size() ? j.wasIndestructible[k] : FALSE);
		if (by && by->data()->m_ra3TargetFX && ra3ChronoSwitch(GGC_LOGIC_ENV("GGC_RA3_CHRONOSWAP_FX_OLD")))
			FXList::doFXPos(by->data()->m_ra3TargetFX, &to);
		if (logArrivals())	// (E219) the order they come back in
			fprintf(stderr, "[ra3chrono] frame %u appears %s %u\n", TheGameLogic->getFrame(), o->getTemplate()->getName().str(), (unsigned)o->getID());
		// (multi-game 1.3.17b) a squad: its members there too, in formation
		if (CC3HordeContain *squad = CC3HordeContain::of(o))
			squad->membersTeleport(to, o->getOrientation());
		back.push_back(j.ids[k]);
	}
	if (logArrivals())
		fprintf(stderr, "[ra3chrono] frame %u second wake: %u back, paralysed %u frames\n", TheGameLogic->getFrame(), (unsigned)back.size(), frames);
	// what lands on what (Telefrag: R6.8 (3)'s look round, STAND-IN for 7D4740's query by the store's Radius)
	if (!back.empty())
		arrived(back, j.link, j.mode, FALSE);
	// OpenCNC (rules 4, IDA displacement package 1: 0x7D4740 tel45.c 497-515 -> 0x7A7FC0, E1 + E2): after Telefrag / Swap
	// placement, each arrived unit runs 0x7A7FC0 (Pack_call440 cell gate on its 20-unit cell, KINDOF_HARVESTER exempted on
	// ground cell type 4; for Swap, partner first at 500 then first pick at 514), dying by 0x79EA50(o, 1, 2, ownerID)
	// (CRUSH / CRUSHED) when its destination terrain/water/obstacle is illegal. GGC_RA3_CHRONO_TERRAIN_KILL_OLD=1: HEAD.
	if (!back.empty() && Pathfinder::ra3ChronoTerrainKillOn())
	{
		std::vector<ObjectID> checkOrder = back;
		if (j.partner != INVALID_ID)
			std::stable_partition(checkOrder.begin(), checkOrder.end(), [&j](ObjectID id) { return id == j.partner; });
		for (ObjectID id : checkOrder)
		{
			Object *o = TheGameLogic->findObjectByID(id);
			if (o && !o->isEffectivelyDead() && !TheAI->pathfinder()->ra3ChronoArrivalLegal(o))
			{
				if (logArrivals())
					fprintf(stderr, "[ra3chrono] frame %u %s %u crushed by illegal arrival terrain at %.1f %.1f\n",
					        TheGameLogic->getFrame(), o->getTemplate()->getName().str(), (unsigned)o->getID(),
					        o->getPosition()->x, o->getPosition()->y);
				ra3Kill(o, getObject());
			}
		}
	}
	// 7D9E50's end: the store's list and markers gone (754060), its place forgotten, its persistent object killed (7A7CA0)
	if (store)
	{
		store->ra3ClearStore();
		store->ra3ForgetPlace();
		store->ra3KillFx();
	}
}

void RA3ChronoUpdate::ra3Vanish(Job &j, Object *o)
{
	// 7CAA70: out of the world (ours: masked, not to be chosen nor bumped into, hidden, unhurt: STAND-IN for NOT_IN_WORLD), PARALYZED
	// for ever (the original's PARALYZED and USER_PARALYZED: one type of ours), its AI stopped
	BodyModuleInterface *body = o->getBodyModule();
	j.ids.push_back(o->getID());
	j.wasIndestructible.push_back(body ? body->isIndestructible() : FALSE);
	if (body)
		body->setIndestructible(TRUE);
	o->setStatus(MAKE_OBJECT_STATUS_MASK3(OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_COLLISIONS), TRUE);
	if (ra3ChronoRiftPhaseCollideOn())
	{
		// Retail 0x007CAA70 -> 0x0075D0B0: sets NOT_IN_WORLD (bit 55) + NO_COLLISIONS and removes pathfind footprint & unit cell claims.
		RA3WeaponStatuses::setByEngine(o, "NOT_IN_WORLD", TRUE);
		if (TheAI && TheAI->pathfinder())
		{
			TheAI->pathfinder()->removeObjectFromPathfindMap(o);
			TheAI->pathfinder()->removePos(o);
			TheAI->pathfinder()->removeGoal(o);
		}
	}
	o->setDisabled(DISABLED_PARALYZED);
	TheGameLogic->deselectObject(o, PLAYERMASK_ALL, TRUE);
	if (AIUpdateInterface *ai = o->getAI())
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
	if (Drawable *draw = o->getDrawable())
		draw->setDrawableHidden(TRUE);
}

void RA3ChronoUpdate::ra3Appear(Object *o, const Coord3D &to, UnsignedInt frames, Bool wasIndestructible)
{
	// 7CABF0: back in the world there, PARALYZED again till now + its fade-in (745A50, then 7AE860 with that frame)
	const Bool phaseCollide = ra3ChronoRiftPhaseCollideOn() && RA3WeaponStatuses::isOn(o, "NOT_IN_WORLD");
	if (ra3ChronoRiftPhaseCollideOn())
		RA3WeaponStatuses::setByEngine(o, "NOT_IN_WORLD", FALSE);
	o->setStatus(MAKE_OBJECT_STATUS_MASK3(OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_COLLISIONS), FALSE);
	if (Drawable *draw = o->getDrawable())
		draw->setDrawableHidden(FALSE);
	// (E260 12-14, RIFT_SHADER: 7CABF0's 535FE0 takes the shader off, E1) its rift look gone (none set: nothing)
	if (Drawable *draw = o->getDrawable())
		draw->setRA3RiftShader(nullptr);
	if (BodyModuleInterface *body = o->getBodyModule())
		body->setIndestructible(wasIndestructible);
	o->setPosition(&to);
	if (phaseCollide && TheAI && TheAI->pathfinder())
	{
		TheAI->pathfinder()->addObjectToPathfindMap(o);
		TheAI->pathfinder()->updatePos(o, o->getPosition());
	}
	o->clearDisabled(DISABLED_PARALYZED);
	if (frames > 0 && !o->isEffectivelyDead())
		o->setDisabledUntil(DISABLED_PARALYZED, TheGameLogic->getFrame() + frames);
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
	// (rules 4, E146 12-04) the original's teleport's vanished ones back where they are, not paralysed (STAND-IN: its object gone in
	// between, E0)
	for (const Job &j : m_jobs)
		if (j.kind == RA3_TELEPORT && j.stage == 1)
			for (size_t k = 0; k < j.ids.size(); ++k)
				if (Object *o = TheGameLogic->findObjectByID(j.ids[k]))
					ra3Appear(o, *o->getPosition(), 0, k < j.wasIndestructible.size() ? j.wasIndestructible[k] : FALSE);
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
	* 1: Initial version
	* 2: (R6.8 (3)) each job's power
	* 3: (rules 4, E146 12-04) each job's A, stage, partner */
//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;	// (rules 4, E146 12-04: 3)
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
		if (version >= 2)
		{
			xfer->xferInt( &j.link );
			xfer->xferInt( &j.mode );
		}
		if (version >= 3)
		{
			xfer->xferCoord3D( &j.from );
			xfer->xferInt( &j.stage );
			xfer->xferObjectID( &j.partner );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ChronoUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
