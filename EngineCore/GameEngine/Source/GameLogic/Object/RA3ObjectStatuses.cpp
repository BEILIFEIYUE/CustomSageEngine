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

// RA3ObjectStatuses.cpp -- Non-module per-Object Red Alert 3 / SAGE 2.0 ObjectStatus storage

#include "PreRTS.h"
#include "Common/LogicSwitch.h"

#include "GameLogic/RA3ObjectStatuses.h"
#include "Common/RA3Game.h"
#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/PlayerList.h"
#include "Common/SageEnums.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/CC3Stealth.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3DOTManager.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3ShieldBody.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3NameIndex.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{

enum DerivedStatus
{
	DERIVED_NONE,
	DERIVED_PARKED_AT_AIRFIELD,
	DERIVED_IN_NANOHIVE,
	DERIVED_DAMAGED,
	DERIVED_REALLYDAMAGED,
	DERIVED_RUBBLE,
	DERIVED_INVISIBLE_DETECTED,
	DERIVED_SURFACED_IMMOBILE,
	DERIVED_GARRISONED,
};

const Int MAX_STATUSES = 256;
const Int RAU_STATUS_IS_FLEEING = 250;

static const Sage::EnumName RAU_EXTRA_OBJECT_STATUSES[] =
{
	{ 223, "BLATTED" },
	{ 224, "BLAT_TRIGGER" },
	{ 225, "REFLECTING" },
	{ 226, "DESOLATION_ACTIVE" },
	{ 227, "OPEN" },
	{ 228, "SPECIAL_POWER_SELECTED" },
	{ 229, "BRIDGE_DEAD" },
	{ 230, "SKIP_PATH_CLAMPING" },
	{ 231, "AIRBORNE_PULLED_FROM_SKY" },
	{ 232, "DYNAMICS_SIMULATION_ACTIVE" },
	{ 233, "DYNAMICS_DISABLED" },
	{ 0, nullptr }
};

/// Red Alert 3's numbers in its own games and for the second game of a dual load (its names are looked up while it is the
/// current game, the statuses are read while Red Alert 3 is)
static Bool ra3StatusNumbers()
{
	return Sage::isRedAlert3Family() || Sage::inDualGame();
}

static const Sage::EnumName *canonicalObjectStatusTable()
{
	return ra3StatusNumbers() ? Sage::Enums::RedAlert3::ObjectStatusNames : Sage::ObjectStatusNames;
}

struct StatusTables
{
	Int engineBit[MAX_STATUSES];
	UnsignedByte derived[MAX_STATUSES];

	StatusTables()
	{
		for (Int i = 0; i < MAX_STATUSES; ++i)
		{
			engineBit[i] = -1;
			derived[i] = DERIVED_NONE;
		}
		for (const Sage::EnumName *e = canonicalObjectStatusTable(); e->name; ++e)
			if (e->value >= 0 && e->value < MAX_STATUSES)
				engineBit[e->value] = ObjectStatusMaskType::getSingleBitFromName(e->name);
		if (ra3StatusNumbers())
		{
			for (const Sage::EnumName *e = RAU_EXTRA_OBJECT_STATUSES; e->name; ++e)
				engineBit[e->value] = ObjectStatusMaskType::getSingleBitFromName(e->name);
			engineBit[RAU_STATUS_IS_FLEEING] = ObjectStatusMaskType::getSingleBitFromName("IS_FLEEING");
		}
		static const struct { const char *name; DerivedStatus kind; } DERIVED[] =
		{
			{ "PARKED_AT_AIRFIELD", DERIVED_PARKED_AT_AIRFIELD },
			{ "IN_NANOHIVE", DERIVED_IN_NANOHIVE },
			{ "DAMAGED", DERIVED_DAMAGED },
			{ "REALLYDAMAGED", DERIVED_REALLYDAMAGED },
			{ "RUBBLE", DERIVED_RUBBLE },
			{ "INVISIBLE_DETECTED", DERIVED_INVISIBLE_DETECTED },
			{ "SURFACED_IMMOBILE", DERIVED_SURFACED_IMMOBILE },
			{ "GARRISONED", DERIVED_GARRISONED },
		};
		for (const auto &d : DERIVED)
		{
			const Int index = RA3WeaponStatuses::statusIndex(d.name);
			if (index >= 0 && index < MAX_STATUSES)
				derived[index] = (UnsignedByte)d.kind;
		}
	}
};

const StatusTables &tables()
{
	static const StatusTables s_tables;
	return s_tables;
}

/// what 1.12 sets when it happens, and ours asks when it is read: PARKED_AT_AIRFIELD (727CF0, off 746AA0), IN_NANOHIVE (72F390, the
/// body's), the three of its damage (75CEA0), INVISIBLE_DETECTED (4D8AF0, off 4D8BC0), SURFACED_IMMOBILE (746B40: IMMOBILE and
/// at the water's height), GARRISONED (734070, off 7B3C00), E1
Bool derivedOn(const Object *obj, Int kind)
{
	switch (kind)
	{
		case DERIVED_PARKED_AT_AIRFIELD:
		{
			const RA3JetAIUpdate *jet = RA3JetAIUpdate::of(obj);
			return jet && jet->ra3ParkedAtAirfield();
		}
		case DERIVED_IN_NANOHIVE:
			return RA3EncloseUpdate::encloses(obj);
		// (75CEA0 with its table C40EA0, E2) the one status of the body's state; none while it is pristine
		case DERIVED_DAMAGED:
		case DERIVED_REALLYDAMAGED:
		case DERIVED_RUBBLE:
		{
			const BodyModuleInterface *body = obj->getBodyModule();
			if (!body)
				return FALSE;
			const BodyDamageType state = body->getDamageState();
			if (!RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_DAMAGE_STATUS_OLD")))
				return kind == DERIVED_REALLYDAMAGED && state >= BODY_REALLYDAMAGED;
			return state == (kind == DERIVED_DAMAGED ? BODY_DAMAGED : kind == DERIVED_RUBBLE ? BODY_RUBBLE : BODY_REALLYDAMAGED);
		}
		// (4D8AF0, E1) by an enemy; by a friend it is another status, 99. RA3InvisibilityManager sets the two as they are, and the engine's for both.
		// CSE_RA3_SEEN_BY_FRIEND_OLD=1: the engine's is enough
		case DERIVED_INVISIBLE_DETECTED:
			if (RA3InvisibilityManager::on() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SEEN_BY_FRIEND_OLD")))
				return FALSE;
			return obj->testStatus(OBJECT_STATUS_DETECTED);
		case DERIVED_SURFACED_IMMOBILE:
		{
			if (!obj->isKindOf(KINDOF_IMMOBILE) || !TheTerrainLogic)
				return FALSE;
			const Coord3D *pos = obj->getPosition();
			Real waterZ = 0.0f;
			if (!TheTerrainLogic->isUnderwater(pos->x, pos->y, &waterZ))
				return FALSE;
			return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SURFACED_EXACT_OLD")) ? pos->z == waterZ : fabs(pos->z - waterZ) <= 1.0f;
		}
		case DERIVED_GARRISONED:
		{
			const ContainModuleInterface *contain = obj->getContain();
			return contain && contain->isGarrisonable() && contain->getContainCount() > 0;
		}
	}
	return FALSE;
}

static std::vector<ObjectID> s_activeObjectIds;

static Bool abilityWeaponSetOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !(CSE_LOGIC_ENV("CSE_RA3_ABILITY_WEAPONSET_OLD") && CSE_LOGIC_ENV("CSE_RA3_ABILITY_WEAPONSET_OLD")[0] == '1');
}

static const char *statusNameOf(Int index)
{
	if (ra3StatusNumbers())
	{
		if (index == RAU_STATUS_IS_FLEEING)
			return "IS_FLEEING";
		for (const Sage::EnumName *e = RAU_EXTRA_OBJECT_STATUSES; e->name; ++e)
			if (e->value == index)
				return e->name;
	}
	for (const Sage::EnumName *e = canonicalObjectStatusTable(); e->name; ++e)
		if (e->value == index)
			return e->name;
	return nullptr;
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3WeaponStatuses::RA3WeaponStatuses(Object *obj)
	: m_obj(obj)
{
	for (Int i = 0; i < STATUS_WORDS; ++i)
		m_on[i] = 0;
}

RA3WeaponStatuses::~RA3WeaponStatuses()
{
	if (m_inActiveList && m_obj)
	{
		const ObjectID id = m_obj->getID();
		for (ObjectID &aid : s_activeObjectIds)
			if (aid == id)
				aid = INVALID_ID;
		m_inActiveList = FALSE;
	}
}

void RA3WeaponStatuses::initForObject(Object *obj)
{
	if (!obj || !obj->getTemplate() || !RA3GameObjectTemplate::of(obj->getTemplate()).hasObjectStatuses())
		return;
	if (!RA3ObjectExtension::weaponStatuses(obj))
		RA3ObjectExtension::setWeaponStatuses(obj, new RA3WeaponStatuses(obj));
	RA3Game::gapObjectCreated(obj);
	for (const AsciiString &s : RA3GameObjectTemplate::of(obj->getTemplate()).getInitialStatuses())
		set(obj, s.str(), TRUE);
	if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(obj))
		ra3Ai->applyRA3LocomotorState();
}

void RA3WeaponStatuses::destroyForObject(Object *obj)
{
	if (!obj)
		return;
	RA3WeaponStatuses *ws = RA3ObjectExtension::weaponStatuses(obj);
	RA3ObjectExtension::setWeaponStatuses(obj, nullptr);
	delete ws;
}

void RA3WeaponStatuses::clearActive()
{
	s_activeObjectIds.clear();
}

void RA3WeaponStatuses::registerActive()
{
	if (m_inActiveList || !m_obj)
		return;
	const ObjectID id = m_obj->getID();
	if (id == INVALID_ID)
		return;
	m_inActiveList = TRUE;
	s_activeObjectIds.push_back(id);
}

Bool RA3WeaponStatuses::hasActiveTimers() const
{
	return !m_timedConditions.empty() || !m_timedStatuses.empty() || !m_ra3LeechHits.empty() || m_fieldInvisEnabled;
}

void RA3WeaponStatuses::tickActive(UnsignedInt now)
{
	if (s_activeObjectIds.empty() || !TheGameLogic)
		return;
	const size_t n = s_activeObjectIds.size();
	for (size_t idx = 0; idx < n; ++idx)
	{
		const ObjectID id = s_activeObjectIds[idx];
		if (id == INVALID_ID)
			continue;
		Object *obj = TheGameLogic->findObjectByID(id);
		RA3WeaponStatuses *ws = obj && !obj->isDestroyed() ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
		if (!ws)
		{
			if (obj && RA3ObjectExtension::weaponStatuses(obj))
				RA3ObjectExtension::weaponStatuses(obj)->m_inActiveList = FALSE;
			s_activeObjectIds[idx] = INVALID_ID;
			continue;
		}
		ws->tickOne(now);
		obj = TheGameLogic->findObjectByID(id);
		ws = obj && !obj->isDestroyed() ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
		if (!ws || !ws->hasActiveTimers())
		{
			if (ws)
				ws->m_inActiveList = FALSE;
			s_activeObjectIds[idx] = INVALID_ID;
		}
	}
	s_activeObjectIds.erase(
		std::remove(s_activeObjectIds.begin(), s_activeObjectIds.end(), INVALID_ID),
		s_activeObjectIds.end());
}

void RA3WeaponStatuses::tickOne(UnsignedInt now)
{
	if (!m_ra3LeechHits.empty())
		ra3LeechDeliver(now);
	if (!m_obj || m_obj->isDestroyed())
		return;
	for (size_t i = 0; i < m_timedConditions.size();)
	{
		if (m_timedConditions[i].second <= now)
		{
			m_obj->clearModelConditionState((ModelConditionFlagType)m_timedConditions[i].first);
			m_timedConditions.erase(m_timedConditions.begin() + i);
			continue;
		}
		++i;
	}
	for (size_t i = 0; i < m_timedStatuses.size();)
	{
		if (m_timedStatuses[i].until <= now)
		{
			if (const char *name = statusNameOf(m_timedStatuses[i].index))
				set(m_obj, name, FALSE);
			m_timedStatuses.erase(m_timedStatuses.begin() + i);
			continue;
		}
		++i;
	}
	for (TimedStatus &t : m_timedStatuses)
	{
		if (!t.started && t.from <= now)
		{
			t.started = TRUE;
			if (const char *name = statusNameOf(t.index))
				set(m_obj, name, TRUE);
		}
	}
	if (m_fieldInvisEnabled)
		tickFieldInvisibility(now);
}

//-------------------------------------------------------------------------------------------------
Int RA3WeaponStatuses::slotOf(const char *status) const
{
	if (!m_obj || !m_obj->getTemplate())
		return -1;
	for (const AsciiString &r4 : RA3GameObjectTemplate::of(m_obj->getTemplate()).getRules4Statuses())
		if (r4.compareNoCase(status) == 0 && !abilityWeaponSetOn())
			return -1;
	const std::vector<AsciiString> &list = RA3GameObjectTemplate::of(m_obj->getTemplate()).getWeaponStatusSlots();
	const Int slots = WEAPONSET_STATUS_8 - WEAPONSET_STATUS_1 + 1;
	for (Int i = 0; i < (Int)list.size() && i < slots; ++i)
		if (list[i].compareNoCase(status) == 0)
			return i;
	return -1;
}

//-------------------------------------------------------------------------------------------------
Int RA3WeaponStatuses::statusIndex(const char *status)
{
	if (!status)
		return -1;
	if (!ra3StatusNumbers())
	{
		for (const Sage::EnumName *e = canonicalObjectStatusTable(); e->name; ++e)
			if (stricmp(e->name, status) == 0)
				return e->value;
	}
	else
	{
		static const RA3NameIndex s_names( Sage::Enums::RedAlert3::ObjectStatusNames, true );
		if (const Sage::EnumName *e = s_names.find( status ))
			return e->value;
		if (stricmp(status, "IS_FLEEING") == 0)
			return RAU_STATUS_IS_FLEEING;
		for (const Sage::EnumName *e = RAU_EXTRA_OBJECT_STATUSES; e->name; ++e)
			if (stricmp(e->name, status) == 0)
			{
				if ((e->value == 223 || e->value == 224) &&
				    ((CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD") && CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD")[0] == '1') ||
				     (CSE_LOGIC_ENV("CSE_RAU_STREAM_SLAVE_OLD") && CSE_LOGIC_ENV("CSE_RAU_STREAM_SLAVE_OLD")[0] == '1')))
					return -1;
				return e->value;
			}
	}
	return -1;
}

//-------------------------------------------------------------------------------------------------
/** (765470, E1) once each, in the order they came; IN_SHIELD_SPHERE (174) */
void RA3WeaponStatuses::protectorAdd(Object *obj, ObjectID protector)
{
	RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	if (!ws)
		return;
	if (std::find(ws->m_ra3Protectors.begin(), ws->m_ra3Protectors.end(), protector) != ws->m_ra3Protectors.end())
		return;
	ws->m_ra3Protectors.push_back(protector);
	set(obj, "IN_SHIELD_SPHERE", TRUE);
}

/** (72F4D0, E1) the status goes with the last one */
void RA3WeaponStatuses::protectorRemove(Object *obj, ObjectID protector)
{
	RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	if (!ws)
		return;
	std::vector<ObjectID>::iterator it = std::find(ws->m_ra3Protectors.begin(), ws->m_ra3Protectors.end(), protector);
	if (it != ws->m_ra3Protectors.end())
		ws->m_ra3Protectors.erase(it);
	if (ws->m_ra3Protectors.empty())
		set(obj, "IN_SHIELD_SPHERE", FALSE);
}

const std::vector<ObjectID> *RA3WeaponStatuses::protectors(const Object *obj)
{
	const RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	return ws ? &ws->m_ra3Protectors : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (765410, E1) once each, not itself */
void RA3WeaponStatuses::ra3LeecherAdd(Object *obj, ObjectID leecher)
{
	RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	if (!ws || leecher == obj->getID() || leecher == INVALID_ID)
		return;
	if (std::find(ws->m_ra3Leechers.begin(), ws->m_ra3Leechers.end(), leecher) == ws->m_ra3Leechers.end())
		ws->m_ra3Leechers.push_back(leecher);
}

/** (74DC80, E1) */
void RA3WeaponStatuses::ra3LeecherRemove(Object *obj, ObjectID leecher)
{
	RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	if (!ws)
		return;
	std::vector<ObjectID>::iterator it = std::find(ws->m_ra3Leechers.begin(), ws->m_ra3Leechers.end(), leecher);
	if (it != ws->m_ra3Leechers.end())
		ws->m_ra3Leechers.erase(it);
}

const std::vector<ObjectID> *RA3WeaponStatuses::ra3Leechers(const Object *obj)
{
	const RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	return ws ? &ws->m_ra3Leechers : nullptr;
}

void RA3WeaponStatuses::ra3LeechQueue(Object *obj, const DamageInfoInput &in, UnsignedInt due)
{
	RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	if (!ws)
		return;
	RA3LeechHit hit;
	hit.due = due;
	hit.in = in;
	if (TheRA3WeaponStore)
		hit.place = TheRA3WeaponStore->ra3TakeOrder();
	ws->m_ra3LeechHits.push_back(hit);
	ws->registerActive();
}

void RA3WeaponStatuses::ra3LeechDeliver(UnsignedInt now)
{
	std::vector<DamageInfoInput> due;
	for (size_t i = 0; i < m_ra3LeechHits.size();)
	{
		if (m_ra3LeechHits[i].due <= now)
		{
			due.push_back(m_ra3LeechHits[i].in);
			m_ra3LeechHits.erase(m_ra3LeechHits.begin() + i);
			continue;
		}
		++i;
	}
	for (const DamageInfoInput &in : due)
		ra3LeechDeal(in, now);
}

/*static*/ void RA3WeaponStatuses::ra3DueLeeched(const Object *obj, UnsignedInt now, std::vector<UnsignedInt> &places)
{
	if (const RA3WeaponStatuses *ws = RA3ObjectExtension::weaponStatuses(obj))
		for (const RA3LeechHit &hit : ws->m_ra3LeechHits)
			if (hit.due <= now)
				places.push_back(hit.place);
}

/*static*/ void RA3WeaponStatuses::ra3LeechDeliverOne(Object *obj, UnsignedInt place, UnsignedInt now)
{
	RA3WeaponStatuses *ws = RA3ObjectExtension::weaponStatuses(obj);
	if (!ws)
		return;
	std::vector<DamageInfoInput> dealt;
	std::vector<RA3LeechHit> &hits = ws->m_ra3LeechHits;
	for (size_t i = 0; i < hits.size();)
		if (hits[i].place == place && hits[i].due <= now)
		{
			dealt.push_back(hits[i].in);
			hits.erase(hits.begin() + i);
		}
		else
			++i;
	for (const DamageInfoInput &in : dealt)
		ws->ra3LeechDeal(in, now);
}

void RA3WeaponStatuses::ra3LeechDeal(const DamageInfoInput &in, UnsignedInt now)
{
	static const bool log = getenv("CSE_RA3_ATTACH_LOG") && getenv("CSE_RA3_ATTACH_LOG")[0] == '1';
	{
		if (!m_obj || m_obj->isDestroyed())
			return;
		DamageInfo hit;
		hit.in = in;
		const Real before = m_obj->getBodyModule() ? m_obj->getBodyModule()->getHealth() : 0.0f;
		m_obj->attemptDamage(&hit);
		if (log)
			fprintf(stderr, "[ra3leech] frame %u %u %s takes the leeched %.2f type %d: health %.2f -> %.2f\n", now, (unsigned)m_obj->getID(),
				m_obj->getTemplate()->getName().str(), in.m_amount, (int)in.m_damageType, before,
				m_obj->getBodyModule() ? m_obj->getBodyModule()->getHealth() : 0.0f);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::turnedToSet(Object *obj, ObjectID armor, UnsignedInt frame)
{
	if (RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr)
	{
		ws->m_ra3TurnedTo = armor;
		ws->m_ra3TurnedFrame = frame;
	}
}

ObjectID RA3WeaponStatuses::turnedTo(const Object *obj, UnsignedInt *frame)
{
	const RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	if (frame)
		*frame = ws ? ws->m_ra3TurnedFrame : 0;
	return ws ? ws->m_ra3TurnedTo : INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
/** (7274C0, E1) one status, by its number in 1.12's own table (SageEnums; the SDK's ObjectStatus.xsd has one more, TAKEOFF_IN_PROGRESS, from 207 on) */
/** 1.12 has one word for a status (727530, 7274C0: +128). CSE_RA3_STATUS_ONE_OLD=1: set only wrote this one, and what asks the engine
	* (testStatus) did not see it; what the engine took off stayed on here */
Int RA3WeaponStatuses::onlyInEngine(Int index)
{
	if (index < 0 || index >= MAX_STATUSES || !engineStatuses() || !RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_STATUS_ONE_OLD")))
		return -1;
	const Int bit = tables().engineBit[index];
	return mirrorsToEngine(bit) ? bit : -1;
}

Bool RA3WeaponStatuses::set(Object *obj, const char *status, Bool on)
{
	RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	if (!ws)
		return FALSE;
	const Int index = statusIndex(status);
	if (index >= 0 && index < STATUS_WORDS * 32)
	{
		if (on && RA3Game::gapLogging())
			RA3Game::gapStatusSet(index);
		const Int engineBit = onlyInEngine(index);
		if (on && engineBit < 0)
			ws->m_on[index >> 5] |= 1u << (index & 31);
		else
			ws->m_on[index >> 5] &= ~(1u << (index & 31));
		if (engineBit >= 0)
			obj->setStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)engineBit), on);
	}
	const Int slot = ws->slotOf(status);
	if (slot >= 0)
		RA3ObjectExtension::setWeaponSetFlag(obj, (WeaponSetType)(WEAPONSET_STATUS_1 + slot), on);
	else
		RA3ObjectExtension::refreshNativeWeaponSet(obj);
	if (status != nullptr && (stricmp(status, "SHIELDBODY_ENABLED") == 0 || stricmp(status, "CLONED") == 0))
		RA3ShieldBody::notifyShieldStatusChanged(obj);
	return index >= 0 || slot >= 0;
}

void RA3WeaponStatuses::takeAllOff(Object *obj)
{
	const RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	if (ws == nullptr)
		return;
	for (Int i = 0; i < STATUS_WORDS * 32; ++i)
		if (onlyInEngine(i) >= 0 ? isOn(obj, i) : (ws->m_on[i >> 5] & (1u << (i & 31))) != 0)
			if (const char *name = statusNameOf(i))
				set(obj, name, FALSE);
}

void RA3WeaponStatuses::setRA3PowersOnlyLow(Object *obj, Bool low)
{
	if (RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr)
		ws->m_powersOnlyLow = low;
}

Bool RA3WeaponStatuses::isRA3PowersOnlyLow(const Object *obj)
{
	const RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	return ws != nullptr && ws->m_powersOnlyLow;
}

Bool RA3WeaponStatuses::engineStatuses()
{
	const Bool on = !(CSE_LOGIC_ENV("CSE_RA3_ENGINESTATUS_OLD") && CSE_LOGIC_ENV("CSE_RA3_ENGINESTATUS_OLD")[0] == '1');
	return on;
}

Bool RA3WeaponStatuses::mirrorsToEngine(Int engineBit)
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_MIRROR_OLD") && CSE_LOGIC_ENV("CSE_RA3_MIRROR_OLD")[0] == '1';
	if (engineBit < 0)
		return FALSE;
	if (old)
		return TRUE;
	static ObjectStatusMaskType kept;
	static Bool made = FALSE;
	if (!made)
	{
		made = TRUE;
		static const char *const NAMES[] = { "DESTROYED", "UNDER_CONSTRUCTION", "SOLD", "IS_ATTACKING", "IS_FIRING_WEAPON",
			"IS_AIMING_WEAPON", "STEALTHED", "DETECTED", "CAN_STEALTH", "IGNORING_STEALTH" };
		for (const char *n : NAMES)
		{
			const Int b = ObjectStatusMaskType::getSingleBitFromName(n);
			if (b >= 0)
				kept.set(b);
		}
	}
	return !kept.test(engineBit);
}

void RA3WeaponStatuses::setByEngine(Object *obj, const char *status, Bool on)
{
	if (engineStatuses())
		set(obj, status, on);
}

void RA3WeaponStatuses::setByData(Object *obj, const char *status, Bool on)
{
	set(obj, status, on);
	const Int bit = ObjectStatusMaskType::getSingleBitFromName(status);
	if (mirrorsToEngine(bit))
		obj->setStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)bit), on);
}

Bool RA3WeaponStatuses::has(const Object *obj, const char *status)
{
	if (isOn(obj, status))
		return TRUE;
	const Int bit = ObjectStatusMaskType::getSingleBitFromName(status);
	return bit >= 0 && obj->getStatusBits().test((ObjectStatusTypes)bit);
}

Bool RA3WeaponStatuses::setsReactionStates()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_REACTION_STATES_OLD");
	return TheGlobalData->m_ra3Only && !(old != nullptr && old[0] == '1');
}

Bool RA3WeaponStatuses::isOn(const Object *obj, const char *status)
{
	const RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	if (!ws)
		return FALSE;
	const Int index = statusIndex(status);
	if (index < 0 || index >= STATUS_WORDS * 32)
	{
		const Int slot = ws->slotOf(status);
		return slot >= 0 && obj->testWeaponSetFlag((WeaponSetType)(WEAPONSET_STATUS_1 + slot));
	}
	return isOn(obj, index);
}

Bool RA3WeaponStatuses::isOnForWeaponSlot(const Object *obj, const char *status)
{
	if (!obj || !status)
		return FALSE;
	const RA3WeaponStatuses *ws = RA3ObjectExtension::weaponStatuses(obj);
	if (!ws)
	{
		const Int engineBit = ObjectStatusMaskType::getSingleBitFromName(status);
		return engineBit >= 0 && obj->getStatusBits().test((ObjectStatusTypes)engineBit);
	}
	if (obj->getTemplate())
	{
		for (const AsciiString &r4 : RA3GameObjectTemplate::of(obj->getTemplate()).getRules4Statuses())
			if (r4.compareNoCase(status) == 0 && !abilityWeaponSetOn())
				return FALSE;
	}
	return isOn(obj, status);
}

/** the bit (object +128); else what the engine keeps under its own name, or what derivedOn asks */
Bool RA3WeaponStatuses::isOn(const Object *obj, Int index)
{
	const RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	if (!ws || index < 0 || index >= STATUS_WORDS * 32)
		return FALSE;
	const Int engineBit = onlyInEngine(index);
	if (engineBit >= 0)
		return obj->getStatusBits().test((ObjectStatusTypes)engineBit);
	if ((ws->m_on[index >> 5] >> (index & 31) & 1) != 0)
		return TRUE;
	if (!engineStatuses() || index >= MAX_STATUSES)
		return FALSE;
	const StatusTables &t = tables();
	if (t.engineBit[index] >= 0 && obj->getStatusBits().test((ObjectStatusTypes)t.engineBit[index]))
		return TRUE;
	if (t.derived[index] != DERIVED_NONE)
		return derivedOn(obj, t.derived[index]);
	if (t.engineBit[index] < 0 && RA3Game::gapLogging())
		RA3Game::gapStatusChecked(index, obj);
	return FALSE;
}

/** (734FC0, E1) a model condition for a time; one that is timed already: the later end of the two, and it is not put on again, were it off by now.
	* CSE_RA3_TIMED_CONDITION_OLD=1: it is */
Bool RA3WeaponStatuses::setTimedCondition(Object *obj, Int condition, UnsignedInt until)
{
	RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	if (!ws || condition < 0 || condition >= MODELCONDITION_COUNT)
		return FALSE;
	const Bool putAgain = !RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_TIMED_CONDITION_OLD"));
	if (putAgain)
		obj->setModelConditionState((ModelConditionFlagType)condition);
	Bool found = FALSE;
	for (std::pair<Int, UnsignedInt> &t : ws->m_timedConditions)
	{
		if (t.first == condition)
		{
			if (until > t.second)
				t.second = until;
			found = TRUE;
		}
	}
	if (!found)
	{
		ws->m_timedConditions.push_back(std::make_pair(condition, until));
		if (!putAgain)
			obj->setModelConditionState((ModelConditionFlagType)condition);
	}
	ws->registerActive();
	return TRUE;
}

Bool RA3WeaponStatuses::setTimedStatus(Object *obj, Int index, UnsignedInt from, UnsignedInt until)
{
	RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	const char *name = statusNameOf(index);
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!ws || index < 0 || index >= STATUS_WORDS * 32 || name == nullptr || until <= now || until <= from)
		return FALSE;
	TimedStatus t;
	t.index = index;
	t.from = from;
	t.until = until;
	t.started = from <= now;
	if (t.started)
		set(obj, name, TRUE);
	ws->m_timedStatuses.push_back(t);
	ws->registerActive();
	return TRUE;
}

Bool RA3WeaponStatuses::addOrExtendTimedStatus(Object *obj, const char *status, UnsignedInt durationFrames)
{
	if (!obj || !status || durationFrames == 0 || !TheGameLogic)
		return FALSE;
	RA3WeaponStatuses *ws = RA3ObjectExtension::weaponStatuses(obj);
	if (!ws)
		return FALSE;
	const Int index = statusIndex(status);
	if (index < 0 || index >= STATUS_WORDS * 32)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt until = now + durationFrames;
	for (TimedStatus &t : ws->m_timedStatuses)
	{
		if (t.index == index)
		{
			if (until > t.until)
				t.until = until;
			return TRUE;
		}
	}
	if (has(obj, status))
		return FALSE;
	return setTimedStatus(obj, index, now, until);
}

void RA3WeaponStatuses::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 4;	// 3: its InvisibilityManager's record; 4: the leeched hits' places
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	for (Int i = 0; i < STATUS_WORDS; ++i)
		xfer->xferUnsignedInt(&m_on[i]);
	// (a save with two places) what was on here only is on in the one place now; the object has read its own already
	if (xfer->getXferMode() == XFER_LOAD && m_obj)
		for (Int i = 0; i < STATUS_WORDS * 32; ++i)
			if ((m_on[i >> 5] & (1u << (i & 31))) != 0 && onlyInEngine(i) >= 0)
			{
				RA3ObjectExtension::loadStatus(m_obj, onlyInEngine(i));
				m_on[i >> 5] &= ~(1u << (i & 31));
			}
	{
		UnsignedShort count = (UnsignedShort)m_timedConditions.size();
		xfer->xferUnsignedShort(&count);
		if (xfer->getXferMode() == XFER_LOAD)
			m_timedConditions.assign(count, std::make_pair((Int)0, (UnsignedInt)0));
		for (std::pair<Int, UnsignedInt> &t : m_timedConditions)
		{
			xfer->xferInt(&t.first);
			xfer->xferUnsignedInt(&t.second);
		}
	}
	{
		UnsignedShort count = (UnsignedShort)m_timedStatuses.size();
		xfer->xferUnsignedShort(&count);
		if (xfer->getXferMode() == XFER_LOAD)
			m_timedStatuses.assign(count, TimedStatus());
		for (TimedStatus &t : m_timedStatuses)
		{
			xfer->xferInt(&t.index);
			xfer->xferUnsignedInt(&t.from);
			xfer->xferUnsignedInt(&t.until);
			xfer->xferBool(&t.started);
		}
	}
	if (m_obj)
		RA3ExperienceTracker::xferRA3State(xfer, m_obj);
	{
		UnsignedShort count = (UnsignedShort)m_ra3Protectors.size();
		xfer->xferUnsignedShort(&count);
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Protectors.assign(count, INVALID_ID);
		for (ObjectID &id : m_ra3Protectors)
			xfer->xferObjectID(&id);
		xfer->xferObjectID(&m_ra3TurnedTo);
		xfer->xferUnsignedInt(&m_ra3TurnedFrame);
	}
	{
		UnsignedShort count = (UnsignedShort)m_ra3Leechers.size();
		xfer->xferUnsignedShort(&count);
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Leechers.assign(count, INVALID_ID);
		for (ObjectID &id : m_ra3Leechers)
			xfer->xferObjectID(&id);
		UnsignedShort hits = (UnsignedShort)m_ra3LeechHits.size();
		xfer->xferUnsignedShort(&hits);
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3LeechHits.assign(hits, RA3LeechHit());
		for (RA3LeechHit &h : m_ra3LeechHits)
		{
			xfer->xferUnsignedInt(&h.due);
			xfer->xferSnapshot(&h.in);
			if (version >= 4)
				xfer->xferUnsignedInt(&h.place);
		}
	}
	if (version >= 2)
	{
		xfer->xferBool(&m_fieldInvisEnabled);
		xfer->xferUnsignedInt(&m_fieldInvisFrames);
		xfer->xferUnsignedInt(&m_fieldInvisReinvisFrame);
		xfer->xferUnsignedInt(&m_fieldInvisDetectionExpiresFrame);
		xfer->xferReal(&m_fieldInvisPulsePhase);
	}
	if (version >= 3 && m_obj)
		RA3InvisibilityManager::xfer(xfer, m_obj);
	if (xfer->getXferMode() == XFER_LOAD && hasActiveTimers())
		registerActive();
}

//-------------------------------------------------------------------------------------------------
namespace
{

Bool fieldReinvisRuleOn(const Object *obj)
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_REINVIS_OLD");
	const Real delay = (obj && obj->getTemplate()) ? RA3GameObjectTemplate::of(obj->getTemplate()).getReinvisibilityDelay() : -1.0f;
	return delay >= 0.0f && !(v != nullptr && v[0] == '1') && RA3Pathfinder::ra3Rules4Game();
}

Bool fieldFireStatusRuleOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_FIELD_FIRESTATUS_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

void fieldInvisLog(const Object *self, const char *what, UnsignedInt reinvisFrame)
{
	static const Bool s_log = getenv("CSE_RA3_FIELD_LOG") != nullptr && getenv("CSE_RA3_FIELD_LOG")[0] == '1';
	if (!s_log || !self)
		return;
	fprintf(stderr, "[ra3field] f%u %u %s %s; the weapon states at the frame's start %d %d %d, IS_FIRING_WEAPON %d, reinvisibility frame %u, %s\n",
		(unsigned)TheGameLogic->getFrame(), (unsigned)self->getID(), self->getTemplate()->getName().str(), what,
		RA3ObjectExtension::weaponStateAtFrameStart(self, 0), RA3ObjectExtension::weaponStateAtFrameStart(self, 1), RA3ObjectExtension::weaponStateAtFrameStart(self, 2),
		self->getStatusBits().test(OBJECT_STATUS_IS_FIRING_WEAPON) ? 1 : 0, (unsigned)reinvisFrame,
		fieldFireStatusRuleOn() ? "the weapons' states (FIELD_FIRESTATUS)" : "IS_FIRING_WEAPON (FIELD_FIRESTATUS_OLD)");
}

StealthLookType calcFieldStealthLook(const Object *obj, const Player *player)
{
	if (!obj || !player || obj->isEffectivelyDead() || !obj->getStatusBits().test(OBJECT_STATUS_STEALTHED))
		return STEALTHLOOK_NONE;
	const Team *team = obj->getTeam();
	Relationship r = team ? team->getRelationship(player->getDefaultTeam()) : NEUTRAL;
	if (!player->isPlayerActive())
		r = ALLIES;
	if (obj->getStatusBits().test(OBJECT_STATUS_DETECTED))
		return r == ALLIES ? STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED : STEALTHLOOK_VISIBLE_DETECTED;
	return r == ALLIES ? STEALTHLOOK_VISIBLE_FRIENDLY : STEALTHLOOK_INVISIBLE;
}

} // namespace

void RA3WeaponStatuses::noteFieldSeen(UnsignedInt now)
{
	if (m_obj && fieldReinvisRuleOn(m_obj))
	{
		const Real delay = RA3GameObjectTemplate::of(m_obj->getTemplate()).getReinvisibilityDelay();
		m_fieldInvisReinvisFrame = now + 1 + (UnsignedInt)(Int)(1.0f * 15.0f * delay);
	}
}

Bool RA3WeaponStatuses::fieldReinvisWaits(UnsignedInt now) const
{
	return m_obj && fieldReinvisRuleOn(m_obj) && now < m_fieldInvisReinvisFrame;
}

Bool RA3WeaponStatuses::allowedToFieldStealth() const
{
	if (!m_obj || !m_obj->getStatusBits().test(OBJECT_STATUS_CAN_STEALTH))
		return FALSE;
	const Int ra3Busy = fieldFireStatusRuleOn() ? RA3ObjectExtension::weaponBusyAtFrameStart(m_obj) : -1;
	if (ra3Busy > 0)
		return FALSE;
	if (ra3Busy < 0 && m_obj->getStatusBits().test(OBJECT_STATUS_IS_FIRING_WEAPON))
		return FALSE;
	if (const Object *containedBy = m_obj->getContainedBy())
	{
		ContainModuleInterface *contain = const_cast<Object *>(containedBy)->getContain();
		if (contain && !contain->isGarrisonable())
			return FALSE;
	}
	if (m_obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNSTEALTHED))
		return FALSE;
	return TRUE;
}

void RA3WeaponStatuses::grantFieldInvisibility(Object *obj, UnsignedInt frames)
{
	if (!obj || (!obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_INFANTRY)))
		return;
	if (RA3SpecialDisguiseUpdate::of(obj) != nullptr)
		return;
	if (CC3Stealth::has(obj))
	{
		CC3Stealth::grant(obj, frames);
		return;
	}
	RA3WeaponStatuses *ws = RA3ObjectExtension::weaponStatuses(obj);
	if (!ws)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool wasOn = ws->m_fieldInvisEnabled;
	ws->m_fieldInvisEnabled = TRUE;
	ws->m_fieldInvisFrames = frames;
	if (!wasOn && ws->m_fieldInvisPulsePhase == 0.0f)
		ws->m_fieldInvisPulsePhase = GameClientRandomValueReal(0.0f, PI);
	if (fieldReinvisRuleOn(obj))
	{
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_CAN_STEALTH));
		if (!wasOn && !ws->fieldReinvisWaits(now) && ws->allowedToFieldStealth())
			obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_STEALTHED));
	}
	else
	{
		obj->setStatus(MAKE_OBJECT_STATUS_MASK2(OBJECT_STATUS_CAN_STEALTH, OBJECT_STATUS_STEALTHED));
	}
	ws->registerActive();
}

void RA3WeaponStatuses::revokeFieldInvisibility(Object *obj)
{
	RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	if (!ws || !ws->m_fieldInvisEnabled)
		return;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	if (obj->getStatusBits().test(OBJECT_STATUS_STEALTHED))
		ws->noteFieldSeen(now);
	ws->m_fieldInvisEnabled = FALSE;
	ws->m_fieldInvisFrames = 0;
	obj->clearStatus(MAKE_OBJECT_STATUS_MASK2(OBJECT_STATUS_CAN_STEALTH, OBJECT_STATUS_STEALTHED));
	if (Drawable *draw = obj->getDrawable())
	{
		draw->setEffectiveOpacity(1.0f);
		draw->setStealthLook(STEALTHLOOK_NONE);
	}
}

void RA3WeaponStatuses::markFieldInvisibilityDetected(Object *obj, UnsignedInt numFrames)
{
	if (RA3InvisibilityManager::on())
	{
		RA3InvisibilityManager::detect(obj, nullptr, numFrames);
		return;
	}
	RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	if (!ws || !ws->m_fieldInvisEnabled || !TheGameLogic)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (numFrames > 0 && ws->m_fieldInvisDetectionExpiresFrame < now + numFrames)
		ws->m_fieldInvisDetectionExpiresFrame = now + numFrames;
}

Bool RA3WeaponStatuses::hasFieldInvisibilityGrant(const Object *obj)
{
	if (RA3InvisibilityManager::on())
		return RA3InvisibilityManager::isInvisible(obj) || RA3InvisibilityManager::isDetected(obj);
	const RA3WeaponStatuses *ws = obj ? RA3ObjectExtension::weaponStatuses(obj) : nullptr;
	return ws != nullptr && ws->m_fieldInvisEnabled;
}

Real RA3WeaponStatuses::getFieldInvisibilityFriendlyOpacity(const Object * /*obj*/)
{
	const Bool fieldOpacityOld = CSE_LOGIC_ENV("CSE_RA3_FIELD_OPACITY_OLD") && CSE_LOGIC_ENV("CSE_RA3_FIELD_OPACITY_OLD")[0] == '1';
	return fieldOpacityOld ? 0.5f : 1.0f;
}

void RA3WeaponStatuses::tickFieldInvisibility(UnsignedInt now)
{
	if (!m_fieldInvisEnabled || !m_obj)
		return;
	Drawable *draw = m_obj->getDrawable();
	if (draw)
	{
		if (m_obj->isKindOf(KINDOF_MINE))
			draw->setEffectiveOpacity(0.0f, 0.0f);
		else
		{
			draw->setEffectiveOpacity(0.5f + (Sin(m_fieldInvisPulsePhase) * 0.5f));
			m_fieldInvisPulsePhase += SageUnitAISettings::get().opacityPhasePerFrame();
		}
	}
	if (m_fieldInvisFrames > 0)
	{
		--m_fieldInvisFrames;
		if (m_fieldInvisFrames == 0)
			revokeFieldInvisibility(m_obj);
	}
	if (allowedToFieldStealth())
	{
		if (fieldReinvisWaits(now))
			return;
		if (!m_obj->getStatusBits().test(OBJECT_STATUS_STEALTHED))
		{
			AudioEventRTS soundEvent = *m_obj->getTemplate()->getSoundStealthOn();
			soundEvent.setObjectID(m_obj->getID());
			TheAudio->addAudioEvent(&soundEvent);
			fieldInvisLog(m_obj, "stealthed", m_fieldInvisReinvisFrame);
		}
		m_obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_STEALTHED));
	}
	else
	{
		if (m_obj->getStatusBits().test(OBJECT_STATUS_STEALTHED))
		{
			noteFieldSeen(now);
			fieldInvisLog(m_obj, "seen", m_fieldInvisReinvisFrame);
			AudioEventRTS soundEvent = *m_obj->getTemplate()->getSoundStealthOn();
			soundEvent.setObjectID(m_obj->getID());
			TheAudio->addAudioEvent(&soundEvent);
		}
		m_obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_STEALTHED));
	}

	Bool detectedChanged = FALSE;
	if (m_fieldInvisDetectionExpiresFrame > now)
	{
		if (!m_obj->getStatusBits().test(OBJECT_STATUS_DETECTED))
		{
			detectedChanged = TRUE;
			AudioEventRTS soundEvent = *m_obj->getTemplate()->getSoundStealthOff();
			soundEvent.setObjectID(m_obj->getID());
			TheAudio->addAudioEvent(&soundEvent);
		}
		m_obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_DETECTED));
	}
	else
	{
		if (m_obj->getStatusBits().test(OBJECT_STATUS_DETECTED))
		{
			detectedChanged = TRUE;
			if (m_obj->isLocallyControlled())
			{
				AudioEventRTS soundEvent = *m_obj->getTemplate()->getSoundStealthOn();
				soundEvent.setObjectID(m_obj->getID());
				TheAudio->addAudioEvent(&soundEvent);
			}
		}
		m_obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_DETECTED));
	}

	if (detectedChanged && m_obj->isContained())
	{
		if (Object *container = m_obj->getContainedBy())
		{
			ContainModuleInterface *contain = container->getContain();
			if (contain && contain->isGarrisonable())
				contain->recalcApparentControllingPlayer();
		}
	}

	if (draw)
		draw->setStealthLook(calcFieldStealthLook(m_obj, rts::getObservedOrLocalPlayer()));
}
