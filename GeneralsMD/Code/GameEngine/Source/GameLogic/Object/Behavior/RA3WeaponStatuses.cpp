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

// RA3WeaponStatuses.cpp -- the statuses an object's weapons depend on (RA3WeaponStatuses.h, R5.9)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "Common/RA3Game.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/SageEnums.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/RA3Superweapons.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/GameLogic.h"	// (rules 4, MC-1: the timed model conditions)
#include "GameLogic/AIPathfind.h"	// (rules 4, E103: Pathfinder::ra3Rules4Game)
#include "GameLogic/ExperienceTracker.h"	// (rules 4, E151 12-05, XP-3 / XP-4: the tracker's Red Alert 3 part saved here)
#include <algorithm>	// (E145 12-04, BHR-2: std::min / std::max)
#include "Common/Player.h"	// (E148 12-05, 4C: the player's power)
#include "Common/Energy.h"
#include "GameLogic/PartitionManager.h"	// (4C: the friends in NotifyRadius)
#include "GameLogic/Weapon.h"
#include "GameClient/Drawable.h"	// (rules 4, E201 12-07, 8b-2 AIM_WEAPON: AIM_HIGH as it is)
#include "GameLogic/Damage.h"	// (rules 4, E187 12-07, NBM-6: the HitReactionBehavior's hit)
#include "GameLogic/RA3Orders.h"	// (NBM-6: GoIdleWhenDamaged's command)
#include "Common/GlobalData.h"	// (NBM-6: m_ra3Only)
#include "WWMath/DetMath.h"	// (NBM-6: the turn's atan2)
#include <cstdio>
#include <cstdlib>
#include "Common/ThingTemplate.h"	// (4C: the friends' template names)

namespace
{

// (R11.1 (2)) the statuses isOn works out from the engine's state, by Red Alert 3's index
enum DerivedStatus
{
	DERIVED_NONE,
	DERIVED_PARKED_AT_AIRFIELD,
	DERIVED_IN_NANOHIVE,
	DERIVED_REALLYDAMAGED,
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

static const Sage::EnumName *canonicalObjectStatusTable()
{
	return Sage::isRedAlert3Family() ? Sage::Enums::RedAlert3::ObjectStatusNames : Sage::ObjectStatusNames;
}

struct StatusTables
{
	Int engineBit[MAX_STATUSES];       ///< the engine's status of the same name, -1 when none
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
		if (Sage::isRedAlert3Family())
		{
			for (const Sage::EnumName *e = RAU_EXTRA_OBJECT_STATUSES; e->name; ++e)
				engineBit[e->value] = ObjectStatusMaskType::getSingleBitFromName(e->name);
			engineBit[RAU_STATUS_IS_FLEEING] = ObjectStatusMaskType::getSingleBitFromName("IS_FLEEING");
		}
		static const struct { const char *name; DerivedStatus kind; } DERIVED[] =
		{
			{ "PARKED_AT_AIRFIELD", DERIVED_PARKED_AT_AIRFIELD },
			{ "IN_NANOHIVE", DERIVED_IN_NANOHIVE },
			{ "REALLYDAMAGED", DERIVED_REALLYDAMAGED },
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

Bool derivedOn(const Object *obj, Int kind)
{
	switch (kind)
	{
		case DERIVED_PARKED_AT_AIRFIELD:
		{
			// in its place at its airfield (the original's parked state: an aircraft there dies where it is)
			const AIUpdateInterface *ai = obj->getAI();
			const JetAIUpdate *jet = ai ? ai->getJetAIUpdate() : nullptr;
			return jet && jet->ra3ParkedAtAirfield();
		}
		case DERIVED_IN_NANOHIVE:
			return RA3EncloseUpdate::encloses(obj);
		case DERIVED_REALLYDAMAGED:
		{
			const BodyModuleInterface *body = obj->getBodyModule();
			return body && body->getDamageState() >= BODY_REALLYDAMAGED;
		}
		case DERIVED_INVISIBLE_DETECTED:
			return obj->testStatus(OBJECT_STATUS_DETECTED);
		case DERIVED_SURFACED_IMMOBILE:
		{
			// an immobile thing standing at the water's surface (the original: its height is the water's there)
			if (!obj->isKindOf(KINDOF_IMMOBILE) || !TheTerrainLogic)
				return FALSE;
			const Coord3D *pos = obj->getPosition();
			Real waterZ = 0.0f;
			return TheTerrainLogic->isUnderwater(pos->x, pos->y, &waterZ) && fabs(pos->z - waterZ) <= 1.0f;
		}
		case DERIVED_GARRISONED:
		{
			// (multi-game 1.3.17c2) a building with someone in its garrison (Command & Conquer 3's booby traps go off then)
			const ContainModuleInterface *contain = obj->getContain();
			return contain && contain->isGarrisonable() && contain->getContainCount() > 0;
		}
	}
	return FALSE;
}

} // namespace

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E154 12-06, the package 10D: BHR-11) OCLMonitorUpdate's Options, by bit (the XSD's order: R45A-13)
static const char *const RA3MonitorOptionNames[] = { "MASTER", "KILL_WHEN_RELEASED", "RELEASE_WHEN_MASTER_CHANGES_TARGET", nullptr };

static void parseRA3NotifyFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

void RA3WeaponStatusesModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Statuses", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_statuses) },
		{ "Initial", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_initial) },
		{ "Rules4Statuses", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_rules4Statuses) },	// (rules 4, E103 AP1-3)
		{ "RA3ChargeFrames", INI::parseInt, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3ChargeFrames) },	// (E145 12-04, BHR-2)
		{ "RA3OverChargeFrames", INI::parseInt, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3OverChargeFrames) },
		{ "RA3OverChargePercent", INI::parseReal, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3OverChargePercent) },
		{ "RA3ChargeRequired", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3ChargeRequired) },
		{ "RA3ChargeForbidden", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3ChargeForbidden) },
		{ "RA3NotifyRadius", INI::parseReal, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3NotifyRadius) },	// (E148 12-05, 4C)
		{ "RA3NotifyMaxFriends", INI::parseInt, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3NotifyMax) },
		{ "RA3NotifyWeaponSlotType", INI::parseInt, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3NotifySlotType) },
		{ "RA3NotifyMobileFriends", INI::parseBool, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3NotifyMobile) },
		{ "RA3NotifyIgnoreDisabled", INI::parseBool, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3NotifyIgnoreDisabled) },
		{ "RA3NotifyFriends", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3NotifyFriends) },
		{ "RA3NotifyFilter", parseRA3NotifyFilter, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3NotifyFilter) },
		{ "RA3NotifyAssistModuleId", INI::parseAsciiString, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3NotifyAssistModuleId) },
		{ "RA3AssistResponse", INI::parseBool, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3Assist) },
		{ "RA3AssistStatus", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3AssistStatus) },
		{ "RA3AssistWeaponSlotType", INI::parseInt, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3AssistSlotType) },
		// OpenCNC (rules 4, E150 12-05, the OCL package 2 6B) its InvalidTargetsDeathUpdate (the importer)
		{ "RA3InvalidTargetsDeath", INI::parseBool, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3InvalidTargetsDeath) },
		{ "RA3InvalidStatus", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3InvalidStatus) },
		// OpenCNC (rules 4, E154 12-06, the package 10D: BHR-11) its OCLMonitorUpdate (the importer: ra3MonitorLines)
		{ "RA3Monitor", INI::parseBool, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3Monitor) },
		{ "RA3MonitorOptions", INI::parseBitString32, RA3MonitorOptionNames, offsetof(RA3WeaponStatusesModuleData, m_ra3MonitorOptions) },
		{ "RA3MonitorRequired", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3MonitorRequired) },
		// OpenCNC (rules 4, E187 12-07, the damage package: NBM-6) its HitReactionBehavior (the importer: ra3HitReactionLines)
		{ "RA3HitReaction", INI::parseBool, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3HitReact) },
		{ "RA3HitLightFrames", INI::parseInt, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3HitLightFrames) },
		{ "RA3HitMediumFrames", INI::parseInt, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3HitMediumFrames) },
		{ "RA3HitHeavyFrames", INI::parseInt, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3HitHeavyFrames) },
		{ "RA3HitLightThreshold", INI::parseReal, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3HitLight) },
		{ "RA3HitMediumThreshold", INI::parseReal, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3HitMedium) },
		{ "RA3HitHeavyThreshold", INI::parseReal, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3HitHeavy) },
		{ "RA3HitDeathTypes", INI::parseDeathTypeFlags, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3HitDeaths) },
		{ "RA3HitRequired", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3HitRequired) },
		{ "RA3HitForbidden", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3HitForbidden) },
		{ "RA3HitRotate", INI::parseBool, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3HitRotate) },
		{ "RA3HitIgnoreIdle", INI::parseBool, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3HitIgnoreIdle) },
		{ "RA3HitGoIdle", INI::parseBool, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3HitGoIdle) },
		// OpenCNC (rules 4, E201 12-07, 8b-2 AIM_WEAPON) its AimWeapon (the importer: ra3AimWeaponLines)
		{ "RA3AimWeapon", INI::parseBool, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3Aim) },
		{ "RA3AimLow", INI::parseReal, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3AimLow) },
		{ "RA3AimHigh", INI::parseReal, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3AimHigh) },
		{ "RA3AimNear", INI::parseReal, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3AimNear) },
		{ "RA3AimFar", INI::parseReal, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3AimFar) },
		// OpenCNC (rules 4, Phase 1C EMOTION_TRACKER: EmotionTrackerUpdate AddEmotion templates)
		{ "RA3Emotions", INI::parseAsciiStringVector, nullptr, offsetof(RA3WeaponStatusesModuleData, m_ra3Emotions) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3WeaponStatuses::RA3WeaponStatuses( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	for (Int i = 0; i < STATUS_WORDS; ++i)
		m_on[i] = 0;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3WeaponStatuses::~RA3WeaponStatuses()
{
	if (getObject() && getObject()->getRA3WeaponStatuses() == this)
		getObject()->setRA3WeaponStatuses(nullptr);
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E103 11-30, the ability leftovers package AP1-3; R42A-8) the flags of Rules4Statuses (a MovementSpecialPower's:
/// the Shogun's, the King Oni's SPECIALABILITY_ACTIVE, their ram weapons) turn only under rules 4. GGC_RA3_ABILITY_WEAPONSET_OLD=1:
/// never (the importer lists none then either)
static Bool abilityWeaponSetOn()
{
	return Pathfinder::ra3Rules4Game() && !(GGC_LOGIC_ENV("GGC_RA3_ABILITY_WEAPONSET_OLD") && GGC_LOGIC_ENV("GGC_RA3_ABILITY_WEAPONSET_OLD")[0] == '1');
}

/// (rules 4, E103 AP2-3) Red Alert 3's name of a status by its index, nullptr when none
static const char *statusNameOf(Int index)
{
	if (Sage::isRedAlert3Family())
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

//-------------------------------------------------------------------------------------------------
Int RA3WeaponStatuses::slotOf(const char *status) const
{
	// OpenCNC (rules 4, E103 AP1-3) one of Rules4Statuses (listed in m_statuses too): its flag only under rules 4 (abilityWeaponSetOn)
	for (const AsciiString &r4 : getRA3WeaponStatusesModuleData()->m_rules4Statuses)
		if (r4.compareNoCase(status) == 0 && !abilityWeaponSetOn())
			return -1;
	const std::vector<AsciiString> &list = getRA3WeaponStatusesModuleData()->m_statuses;
	const Int slots = WEAPONSET_RA3_STATUS_8 - WEAPONSET_RA3_STATUS_1 + 1;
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
	for (const Sage::EnumName *e = canonicalObjectStatusTable(); e->name; ++e)
		if (stricmp(e->name, status) == 0)
			return e->value;
	if (Sage::isRedAlert3Family())
	{
		if (stricmp(status, "IS_FLEEING") == 0)
			return RAU_STATUS_IS_FLEEING;
		for (const Sage::EnumName *e = RAU_EXTRA_OBJECT_STATUSES; e->name; ++e)
			if (stricmp(e->name, status) == 0)
			{
				if ((e->value == 223 || e->value == 224) &&
				    ((GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') ||
				     (GGC_LOGIC_ENV("GGC_RAU_STREAM_SLAVE_OLD") && GGC_LOGIC_ENV("GGC_RAU_STREAM_SLAVE_OLD")[0] == '1')))
					return -1;
				return e->value;
			}
	}
	return -1;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E178 12-06, R44C-7: the body's interface +0x1C 765470, E1 + E2) a protector at the list's end, if not in it;
	IN_SHIELD_SPHERE (174) on */
//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::protectorAdd(Object *obj, ObjectID protector)
{
	RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (!ws)
		return;
	if (std::find(ws->m_ra3Protectors.begin(), ws->m_ra3Protectors.end(), protector) != ws->m_ra3Protectors.end())
		return;
	ws->m_ra3Protectors.push_back(protector);
	set(obj, "IN_SHIELD_SPHERE", TRUE);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E178 12-06, R44C-7: +0x20 72F4D0, E1 + E2) that protector out; none left: IN_SHIELD_SPHERE off */
//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::protectorRemove(Object *obj, ObjectID protector)
{
	RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (!ws)
		return;
	std::vector<ObjectID>::iterator it = std::find(ws->m_ra3Protectors.begin(), ws->m_ra3Protectors.end(), protector);
	if (it != ws->m_ra3Protectors.end())
		ws->m_ra3Protectors.erase(it);
	if (ws->m_ra3Protectors.empty())
		set(obj, "IN_SHIELD_SPHERE", FALSE);
}

//-------------------------------------------------------------------------------------------------
const std::vector<ObjectID> *RA3WeaponStatuses::protectors(const Object *obj)
{
	const RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	return ws ? &ws->m_ra3Protectors : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E214 12-08, 9-2a ATTACH_ABSORB: R48B-2 3; 765410, E1) a leecher at the list's end: not the object itself, not twice */
//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::ra3LeecherAdd(Object *obj, ObjectID leecher)
{
	RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (!ws || leecher == obj->getID() || leecher == INVALID_ID)
		return;
	if (std::find(ws->m_ra3Leechers.begin(), ws->m_ra3Leechers.end(), leecher) == ws->m_ra3Leechers.end())
		ws->m_ra3Leechers.push_back(leecher);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E214 12-08, 9-2a ATTACH_ABSORB: 74DC80, E1) that leecher out */
//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::ra3LeecherRemove(Object *obj, ObjectID leecher)
{
	RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (!ws)
		return;
	std::vector<ObjectID>::iterator it = std::find(ws->m_ra3Leechers.begin(), ws->m_ra3Leechers.end(), leecher);
	if (it != ws->m_ra3Leechers.end())
		ws->m_ra3Leechers.erase(it);
}

//-------------------------------------------------------------------------------------------------
const std::vector<ObjectID> *RA3WeaponStatuses::ra3Leechers(const Object *obj)
{
	const RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	return ws ? &ws->m_ra3Leechers : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E214 12-08, 9-2a ATTACH_ABSORB: 79EA10 -> its event table, 78E360, E1) a leeched hit kept till the frame due; the
	module woken then (only made earlier, never later: its other timed things) */
//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::ra3LeechQueue(Object *obj, const DamageInfoInput &in, UnsignedInt due)
{
	RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (!ws)
		return;
	RA3LeechHit hit;
	hit.due = due;
	hit.in = in;
	ws->m_ra3LeechHits.push_back(hit);
	const UnsignedInt now = TheGameLogic->getFrame();
	UnsignedInt when = due;
	for (const std::pair<Int, UnsignedInt> &c : ws->m_timedConditions)
		if (c.second < when)
			when = c.second;
	when = ws->nextDue(when);
	if (when <= now)
		when = now + 1;
	if (now + (UnsignedInt)ws->getWakeFrame() > when)
		TheGameLogic->friend_awakenUpdateModule(obj, ws, when);
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3WeaponStatuses::ra3LeechFirstDue() const
{
	UnsignedInt first = 0;
	for (const RA3LeechHit &h : m_ra3LeechHits)
		if (first == 0 || h.due < first)
			first = h.due;
	return first;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E214 12-08, 9-2a ATTACH_ABSORB: 78E360, E1) the hits due now: taken out first, then each to the object in order
	(Object::attemptDamage: its own shields, leech list, armor). STAND-IN: at this module's place in the frame (the original: the frame's first
	segment) */
//-------------------------------------------------------------------------------------------------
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
	static const bool log = getenv("GGC_RA3_ATTACH_LOG") && getenv("GGC_RA3_ATTACH_LOG")[0] == '1';
	for (const DamageInfoInput &in : due)
	{
		DamageInfo hit;
		hit.in = in;
		Object *obj = getObject();
		const Real before = obj->getBodyModule() ? obj->getBodyModule()->getHealth() : 0.0f;
		obj->attemptDamage(&hit);
		if (log)
			fprintf(stderr, "[ra3leech] frame %u %u %s takes the leeched %.2f type %d: health %.2f -> %.2f\n", now, (unsigned)obj->getID(),
				obj->getTemplate()->getName().str(), in.m_amount, (int)in.m_damageType, before,
				obj->getBodyModule() ? obj->getBodyModule()->getHealth() : 0.0f);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::turnedToSet(Object *obj, ObjectID armor, UnsignedInt frame)
{
	if (RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr)
	{
		ws->m_ra3TurnedTo = armor;
		ws->m_ra3TurnedFrame = frame;
	}
}

ObjectID RA3WeaponStatuses::turnedTo(const Object *obj, UnsignedInt *frame)
{
	const RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (frame)
		*frame = ws ? ws->m_ra3TurnedFrame : 0;
	return ws ? ws->m_ra3TurnedTo : INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponStatuses::set(Object *obj, const char *status, Bool on)
{
	RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (!ws)
		return FALSE;
	const Int index = statusIndex(status);
	if (index >= 0 && index < STATUS_WORDS * 32)
	{
		if (on && RA3Game::gapLogging())
			RA3Game::gapStatusSet(index);
		if (on)
			ws->m_on[index >> 5] |= 1u << (index & 31);
		else
			ws->m_on[index >> 5] &= ~(1u << (index & 31));
	}
	const Int slot = ws->slotOf(status);
	if (slot >= 0)
		obj->setRA3WeaponSetFlag((WeaponSetType)(WEAPONSET_RA3_STATUS_1 + slot), on);
	else
		obj->ra3RefreshNativeWeaponSet();
	return index >= 0 || slot >= 0;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, result-A package 3 D) see the header */
//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::setRA3PowersOnlyLow(Object *obj, Bool low)
{
	if (RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr)
		ws->m_powersOnlyLow = low;
}

Bool RA3WeaponStatuses::isRA3PowersOnlyLow(const Object *obj)
{
	const RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	return ws != nullptr && ws->m_powersOnlyLow;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponStatuses::engineStatuses()
{
	// GGC_RA3_ENGINESTATUS_OLD=1: not the statuses the original engine sets by itself (R11.1 (2)), as before
	const Bool on = !(GGC_LOGIC_ENV("GGC_RA3_ENGINESTATUS_OLD") && GGC_LOGIC_ENV("GGC_RA3_ENGINESTATUS_OLD")[0] == '1');
	return on;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponStatuses::mirrorsToEngine(Int engineBit)
{
	// (11-02 audit, claude/红警3已生效改动审查.md 3.1) a Red Alert 3 status set by the data (an ability, a toggle, a shield,
	// an attachment, an upgrade, an attribute modifier) also sets the engine's status of the same name, but not those the
	// engine keeps itself (DESTROYED, UNDER_CONSTRUCTION, SOLD, IS_ATTACKING / IS_FIRING_WEAPON / IS_AIMING_WEAPON,
	// STEALTHED, DETECTED, CAN_STEALTH: the original's data writes none of them), nor IGNORING_STEALTH: the engine's "may
	// target the stealthed" (WeaponSet), Red Alert 3's "not disguised by a Mirage tank" (the Athena's shield sets it);
	// the engine's attack states clear their own bit, which left the two apart. Red Alert 3's status is set all the
	// same. GGC_RA3_MIRROR_OLD=1: all of them, as before
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_MIRROR_OLD") && GGC_LOGIC_ENV("GGC_RA3_MIRROR_OLD")[0] == '1';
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

//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::setByEngine(Object *obj, const char *status, Bool on)
{
	if (engineStatuses())
		set(obj, status, on);
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponStatuses::isOn(const Object *obj, const char *status)
{
	const RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (!ws)
		return FALSE;
	const Int index = statusIndex(status);
	if (index < 0 || index >= STATUS_WORDS * 32)
	{
		const Int slot = ws->slotOf(status);
		return slot >= 0 && obj->testWeaponSetFlag((WeaponSetType)(WEAPONSET_RA3_STATUS_1 + slot));
	}
	return isOn(obj, index);
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponStatuses::isOnForWeaponSlot(const Object *obj, const char *status)
{
	if (!obj || !status)
		return FALSE;
	const RA3WeaponStatuses *ws = obj->getRA3WeaponStatuses();
	if (!ws)
	{
		const Int engineBit = ObjectStatusMaskType::getSingleBitFromName(status);
		return engineBit >= 0 && obj->getStatusBits().test((ObjectStatusTypes)engineBit);
	}
	for (const AsciiString &r4 : ws->getRA3WeaponStatusesModuleData()->m_rules4Statuses)
		if (r4.compareNoCase(status) == 0 && !abilityWeaponSetOn())
			return FALSE;
	return isOn(obj, status);
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponStatuses::isOn(const Object *obj, Int index)
{
	const RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (!ws || index < 0 || index >= STATUS_WORDS * 32)
		return FALSE;
	if ((ws->m_on[index >> 5] >> (index & 31) & 1) != 0)
		return TRUE;
	if (!engineStatuses() || index >= MAX_STATUSES)
		return FALSE;
	// (R11.1 (2)) the engine's of the same name, or the engine's state
	const StatusTables &t = tables();
	if (t.engineBit[index] >= 0 && obj->getStatusBits().test((ObjectStatusTypes)t.engineBit[index]))
		return TRUE;
	if (t.derived[index] != DERIVED_NONE)
		return derivedOn(obj, t.derived[index]);
	// (R11.1) off, and nothing but set() turns it on: for the gap log (asked for, never set)
	if (t.engineBit[index] < 0 && RA3Game::gapLogging())
		RA3Game::gapStatusChecked(index, obj);
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::onObjectCreated()
{
	getObject()->setRA3WeaponStatuses(this);
	// (R11.1) what the importer left out of its kind, counted for the gap log
	RA3Game::gapObjectCreated(getObject());
	for (const AsciiString &s : getRA3WeaponStatusesModuleData()->m_initial)
		set(getObject(), s.str(), TRUE);
	// (R11.1) its locomotor's statuses (a water locomotor's WATER_LOCOMOTOR_ACTIVE), if its AI chose one before this
	if (AIUpdateInterface *ai = getObject()->getAI())
		ai->applyRA3LocomotorState();
	// OpenCNC (rules 4, E145 12-04, the weapon package two: BHR-2; 6F0F10: the charge 0, awake the next frame)
	if (hasCharge(getObject()))
		chargeReset(getObject());
	// OpenCNC (rules 4, E148 12-05, 4C) an initiator's update runs every frame (7C4400 returns 1 on every path)
	// OpenCNC (rules 4, E201 12-07, 8b-2 AIM_WEAPON) an AimWeapon looks from the next frame (STAND-IN: the original's first look E0)
	// (E249 12-13, the third cycle's group 2 no. 20 L9: R49-15 (2) = r49_result_B R49B-8, 7DFC60, E1: the constructor's wake now + 1)
	// the first look the next frame is the original's: no longer a STAND-IN (the comment only); its place in the frame still E0
	if (getRA3WeaponStatusesModuleData()->m_ra3Aim && ra3AimWeaponOn())
	{
		m_ra3AimDue = TheGameLogic->getFrame() + 1;
		TheGameLogic->friend_awakenUpdateModule(getObject(), this, m_ra3AimDue);
	}
	if (ra3Notifies())
		TheGameLogic->friend_awakenUpdateModule(getObject(), this, TheGameLogic->getFrame() + 1);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, MC-1): see the header */
Bool RA3WeaponStatuses::setTimedCondition(Object *obj, Int condition, UnsignedInt until)
{
	RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (!ws || condition < 0 || condition >= MODELCONDITION_COUNT)
		return FALSE;
	obj->setModelConditionState((ModelConditionFlagType)condition);
	Bool found = FALSE;
	UnsignedInt first = until;
	for (std::pair<Int, UnsignedInt> &t : ws->m_timedConditions)
	{
		if (t.first == condition)
		{
			if (until > t.second)
				t.second = until;
			found = TRUE;
		}
		if (t.second < first)
			first = t.second;
	}
	if (!found)
		ws->m_timedConditions.push_back(std::make_pair(condition, until));
	const UnsignedInt now = TheGameLogic->getFrame();
	first = ws->nextDue(first);	// (rules 4, E103: its timed statuses too; none: first)
	TheGameLogic->friend_awakenUpdateModule(obj, ws, first > now ? first : now + 1);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E103 11-30, AP2-3): see the header */
Bool RA3WeaponStatuses::setTimedStatus(Object *obj, Int index, UnsignedInt from, UnsignedInt until)
{
	RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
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
	UnsignedInt first = t.started ? until : from;
	for (const std::pair<Int, UnsignedInt> &c : ws->m_timedConditions)
		if (c.second < first)
			first = c.second;
	first = ws->nextDue(first);
	TheGameLogic->friend_awakenUpdateModule(obj, ws, first > now ? first : now + 1);
	return TRUE;
}

/** (rules 4, E103) the first frame due of the timed statuses, first when earlier */
/** OpenCNC (rules 4, E145 12-04, the weapon package two: BHR-2): see the header */
static Bool ra3ChargeOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CHARGE_WEAPON_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool RA3WeaponStatuses::hasCharge(const Object *obj)
{
	const RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (!ws || !ra3ChargeOn())
		return FALSE;
	const RA3WeaponStatusesModuleData *d = ws->getRA3WeaponStatusesModuleData();
	return d->m_ra3ChargeFrames > 0 || d->m_ra3OverChargeFrames > 0;
}

Real RA3WeaponStatuses::chargeOf(const Object *obj)
{
	const RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	return ws ? ws->m_ra3Charge : 0.0f;
}

void RA3WeaponStatuses::chargeReset(Object *obj)
{
	RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (!ws)
		return;
	set(obj, "CHARGING_WEAPON", FALSE);
	set(obj, "OVERCHARGING_WEAPON", FALSE);
	const UnsignedInt now = TheGameLogic->getFrame();
	ws->m_ra3Charge = 0.0f;
	ws->m_ra3ChargeStart = now;
	ws->m_ra3ChargeDue = now + 1;
	TheGameLogic->friend_awakenUpdateModule(obj, ws, now + 1);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E150 12-05, the OCL package 2 6B; claude_docs/oclpkg2_1205.md): see the header */
Bool RA3WeaponStatuses::ra3BeaconDeathOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PP_BEACONDEATH_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void RA3WeaponStatuses::ra3BeaconTake(Object *beacon, const std::vector<ObjectID> &targets)
{
	RA3WeaponStatuses *ws = beacon ? beacon->getRA3WeaponStatuses() : nullptr;
	if (ws == nullptr || !ws->getRA3WeaponStatusesModuleData()->m_ra3InvalidTargetsDeath || !ra3BeaconDeathOn())
		return;
	ws->m_ra3BeaconTargets = targets;
	const UnsignedInt now = TheGameLogic->getFrame();
	ws->m_ra3BeaconDue = now + 1;
	TheGameLogic->friend_awakenUpdateModule(beacon, ws, ws->nextDue(now + 1));
}

/** 7AAD90 (E1): any of its targets there, alive (+0x471 bit 0 off) and without its InvalidStatus (none given: any of them) -> looked at
	again in 15 frames (CAF9D0 = 15, E2); else (none left, or none given at all) it dies (79EA50 / 6, 1: UNRESISTABLE, NORMAL) */
UnsignedInt RA3WeaponStatuses::ra3BeaconStep()
{
	Object *beacon = getObject();
	const RA3WeaponStatusesModuleData *d = getRA3WeaponStatusesModuleData();
	if (!ra3BeaconDeathOn())
		return 0;
	for (ObjectID id : m_ra3BeaconTargets)
	{
		const Object *o = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr;
		if (o == nullptr || o->isEffectivelyDead())
			continue;
		Bool invalid = FALSE;
		for (const AsciiString &s : d->m_ra3InvalidStatus)
			invalid = invalid || isOn(o, s.str());
		if (!invalid)
			return TheGameLogic->getFrame() + 15;
	}
	if (!beacon->isEffectivelyDead())
		beacon->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
	return 0;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E154 12-06, the package 10D: BHR-11; from E150's 6B, claude_docs/oclpkg2_1205.md B1): see the header */
Bool RA3WeaponStatuses::ra3MonitorOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_OCLMONITOR_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/** (771170 / 771310, E1) the master's present target: its AI's (+0x374 -> +0x484), else its weapons'; ours, STAND-IN: its AI's
	current victim */
static const Object *ra3MasterTarget(const Object *master)
{
	const AIUpdateInterface *ai = master != nullptr ? master->getAI() : nullptr;
	return ai != nullptr ? ai->getCurrentVictim() : nullptr;
}
/** OpenCNC (rules 4, E219 12-09, 10'-d MONITOR_WEAPON_TARGET: R47T-1 1-2, 771170 E2: the master's target is its AI's (+0x484), else its
	weapon set's (6F7D90); t26 part N E3: a move order (f7784) lets nothing go, 14's end (f7787) does) the AI's none: the kept target, alive,
	when a weapon of the master's is still aimed at it (STAND-IN for the weapon set's target: Weapon::hasRA3AimedAt). GGC_RA3_MONITOR_
	WEAPON_TARGET_OLD=1: none, as before */
static Bool ra3MonitorWeaponTargetOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MONITOR_WEAPON_TARGET_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
static const Object *ra3WeaponsTarget(const Object *master, ObjectID kept)
{
	const Object *t = kept != INVALID_ID ? TheGameLogic->findObjectByID(kept) : nullptr;
	if (t == nullptr || t->isEffectivelyDead())
		return nullptr;
	for (Int s = 0; s < WEAPONSLOT_COUNT; ++s)
		if (const Weapon *w = master->getWeaponInWeaponSlot((WeaponSlotType)s))
			if (w->hasRA3AimedAt(t))
				return t;
	return nullptr;
}

Bool RA3WeaponStatuses::ra3MonitorTake(Object *owner, Object *made)
{
	RA3WeaponStatuses *ws = owner ? owner->getRA3WeaponStatuses() : nullptr;
	if (ws == nullptr || made == nullptr || !ws->getRA3WeaponStatusesModuleData()->m_ra3Monitor || !ra3MonitorOn())
		return TRUE;
	if (!ws->m_ra3Watched.empty())
	{
		TheGameLogic->destroyObject(made);
		return FALSE;
	}
	ws->m_ra3Watched.push_back(made->getID());
	if (!owner->isEffectivelyDead())
		if (const Object *t = ra3MasterTarget(owner))
			ws->m_ra3WatchedTarget = t->getID();
	const UnsignedInt now = TheGameLogic->getFrame();
	ws->m_ra3MonitorDue = now + 1;
	TheGameLogic->friend_awakenUpdateModule(owner, ws, ws->nextDue(now + 1));
	return TRUE;
}

/** OpenCNC (rules 4, E219 12-08 / 12-09, 10'-d MONITOR_SAME_FRAME) see the header */
void RA3WeaponStatuses::ra3MonitorFiringOff(Object *master)
{
	RA3WeaponStatuses *ws = master != nullptr ? master->getRA3WeaponStatuses() : nullptr;
	if (ws == nullptr || ws->m_ra3Watched.empty() || ws->m_ra3MonitorDue == 0 || !ra3MonitorOn())
		return;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MONITOR_SAME_FRAME_OLD");
	if (old != nullptr && old[0] == '1')
		return;
	ws->m_ra3MonitorDue = ws->ra3MonitorStep();
}

/** 7AB730 for a master (R45A-13, E1): 771170 lets them go when RequiredMasterObjectStatus is given and it has none of them, when
	RELEASE_WHEN_MASTER_CHANGES_TARGET and it has no target or another than the one kept, when it is not firing (IS_FIRING_WEAPON), or
	when it is dead (STAND-IN: disabled by more than HELD, 771250's event, looked at here each frame); 7575D0: each watched one gets 106
	OCLMONITOR_MONITOR_RELEASED (one whose own monitor has KILL_WHEN_RELEASED dies: its 7AB730, here at once: STAND-IN, no data), none
	watched any more. Else 7574A0 drops those gone, dead or with 105 OCLMONITOR_COMPLETED_TASK; each frame while any is left */
UnsignedInt RA3WeaponStatuses::ra3MonitorStep()
{
	Object *master = getObject();
	const RA3WeaponStatusesModuleData *d = getRA3WeaponStatusesModuleData();
	if (!ra3MonitorOn() || m_ra3Watched.empty())
	{
		m_ra3Watched.clear();
		return 0;
	}
	Bool release = FALSE;
	if (!d->m_ra3MonitorRequired.empty())
	{
		Bool any = FALSE;
		for (const AsciiString &s : d->m_ra3MonitorRequired)
			any = any || isOn(master, s.str());
		release = !any;
	}
	const Object *target = master->isEffectivelyDead() ? nullptr : ra3MasterTarget(master);
	// (rules 4, E219 12-09, MONITOR_WEAPON_TARGET) the AI's none: its weapons' (=1: none)
	if (target == nullptr && !master->isEffectivelyDead() && ra3MonitorWeaponTargetOn())
		target = ra3WeaponsTarget(master, m_ra3WatchedTarget);
	if ((d->m_ra3MonitorOptions & 4u) != 0 && (target == nullptr || target->getID() != m_ra3WatchedTarget))
		release = TRUE;
	if (!isOn(master, "IS_FIRING_WEAPON") || master->isEffectivelyDead())
		release = TRUE;
	for (Int k = 0; k < DISABLED_COUNT && !release; ++k)
		if (k != (Int)DISABLED_HELD && master->isDisabledByType((DisabledType)k))
			release = TRUE;
	if (release)
	{
		for (ObjectID id : m_ra3Watched)
			if (Object *o = TheGameLogic->findObjectByID(id))
			{
				set(o, "OCLMONITOR_MONITOR_RELEASED", TRUE);
				const RA3WeaponStatuses *ows = o->getRA3WeaponStatuses();
				if (ows != nullptr && ows->getRA3WeaponStatusesModuleData()->m_ra3Monitor &&
					(ows->getRA3WeaponStatusesModuleData()->m_ra3MonitorOptions & 2u) != 0 && !o->isEffectivelyDead())
					o->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
			}
		m_ra3Watched.clear();
		return 0;
	}
	for (size_t i = 0; i < m_ra3Watched.size();)
	{
		const Object *o = TheGameLogic->findObjectByID(m_ra3Watched[i]);
		if (o == nullptr || o->isEffectivelyDead() || isOn(o, "OCLMONITOR_COMPLETED_TASK"))
			m_ra3Watched.erase(m_ra3Watched.begin() + i);
		else
			++i;
	}
	return m_ra3Watched.empty() ? 0 : TheGameLogic->getFrame() + 1;
}

/** 73C140 (R45C-3, E1 + E2): not valid (its ObjectStatusValidation) -> in 15 frames, nothing else; CHARGING -> the charge
	(now - start) / F1 in [0, 1]; else OVERCHARGING -> (now - start) / F2 in [0, 1] x OCP + 1; else the start now and CHARGING on.
	Then charged (>= 1) and CHARGING: OVERCHARGING from now, the next frame; full (>= OCP + 1): no more looks; else the next frame */
UnsignedInt RA3WeaponStatuses::ra3ChargeStep()
{
	Object *obj = getObject();
	const RA3WeaponStatusesModuleData *d = getRA3WeaponStatusesModuleData();
	if (!hasCharge(obj))
		return 0;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (const AsciiString &s : d->m_ra3ChargeForbidden)
		if (isOn(obj, s.str()))
			return now + 15;
	for (const AsciiString &s : d->m_ra3ChargeRequired)
		if (!isOn(obj, s.str()))
			return now + 15;
	const Real ocp = d->m_ra3OverChargePercent;
	const Bool charging = isOn(obj, "CHARGING_WEAPON");
	if (charging)
		m_ra3Charge = std::min(1.0f, std::max(0.0f, (Real)(now - m_ra3ChargeStart) / (Real)std::max(d->m_ra3ChargeFrames, 1)));
	else if (isOn(obj, "OVERCHARGING_WEAPON"))
		m_ra3Charge = std::min(1.0f, std::max(0.0f, (Real)(now - m_ra3ChargeStart) / (Real)std::max(d->m_ra3OverChargeFrames, 1))) * ocp + 1.0f;
	else
	{
		m_ra3ChargeStart = now;
		set(obj, "CHARGING_WEAPON", TRUE);
	}
	if (m_ra3Charge >= 1.0f && charging)
	{
		m_ra3ChargeStart = now;
		set(obj, "CHARGING_WEAPON", FALSE);
		set(obj, "OVERCHARGING_WEAPON", TRUE);
		return now + 1;
	}
	if (m_ra3Charge >= ocp + 1.0f)
		return 0;
	return now + 1;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E148 12-05, the launch-point and garrison package C: AttackAssist): see the header */
static Bool ra3NotifyAttackOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NOTIFY_ATTACK_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
static Bool ra3AttackAssistOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ATTACK_ASSIST_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
/** OpenCNC (rules 4, E199 12-07, the 12-07 order's 8d: R47T-12, E3; R48-A2 / R48A-16, E2: NotifyWhenAttacking's update interface
	70E190 = 0x40, UNDERPOWERED only) GGC_RA3_NOTIFY_DISMASK_OLD=1: the notify step runs whatever the object's disabled types, as before */
static Bool ra3NotifyDismaskOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NOTIFY_DISMASK_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
/** OpenCNC (rules 4, E219 12-08, 10'-d POWERDOWN_ALL: R47T-14, t47t f9307 / 9639 / 9957 / 10384 E3: 992 / 994 / 996 type 6 in one frame,
	caller 7C2E6F; 845320 -> 841E40, E1 r44_result_B LUA-9) GGC_RA3_POWERDOWN_ALL_OLD=1: the tail powers this object only down, as before */
static Bool ra3PowerDownAllOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_POWERDOWN_ALL_OLD");
	return Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}
/** OpenCNC (rules 4, E202 12-07, 8b-3 ASSIST_EXACT: R47T-9 / R47T-10 / R47T-11, 7C34D0 / 72AD40 / 71C650, E2 + E3) see the header */
Bool RA3WeaponStatuses::ra3AssistExactOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ASSIST_EXACT_OLD");
	return ra3AttackAssistOn() && !(old != nullptr && old[0] == '1');
}
/// (E202) GGC_RA3_ASSIST_LOG=1: [assist] lines (prints only)
static Bool ra3AssistLog()
{
	static const Bool on = getenv("GGC_RA3_ASSIST_LOG") != nullptr && getenv("GGC_RA3_ASSIST_LOG")[0] == '1';
	return on;
}
Bool RA3WeaponStatuses::ra3Notifies() const
{
	return getRA3WeaponStatusesModuleData()->m_ra3NotifyRadius > 0.0f && ra3NotifyAttackOn();
}

Bool RA3WeaponStatuses::assistStart(Object *responder, Object *initiator)
{
	RA3WeaponStatuses *ws = responder ? responder->getRA3WeaponStatuses() : nullptr;
	if (!ws || !initiator || !ra3AttackAssistOn() || !ws->getRA3WeaponStatusesModuleData()->m_ra3Assist)
		return FALSE;
	const RA3WeaponStatusesModuleData *d = ws->getRA3WeaponStatusesModuleData();
	AIUpdateInterface *ai = responder->getAI();
	// OpenCNC (rules 4, E202 12-07, 8b-3 ASSIST_EXACT: R47T-10, 7C34D0, E2; E3 f5578 / 9819 / 9948 self-cancel, f9959.. TRUE with no
	// command) as the original: assisting already (+8) -> TRUE, nothing done; else idle or at the initiator: its id (+4), the status,
	// the target, the command (now), "assisting" after it: an attack it was in (at the initiator: charging) ends in that command, its end
	// (endAttack -> assistStop) clearing the status, the id and its target, so it is "assisting" without them (STAND-IN: its new attack
	// does not take the initiator back, AIUpdateInterface::ra3NoteAssistDropped; why the original's does not fire: E0, R47T-11). The slot
	// lock kept (STAND-IN: not in 7C34D0; it picks our charging weapon); the command ours (C-7). GGC_RA3_ASSIST_EXACT_OLD=1: as before
	// (E249 12-13, the third cycle's group 2 no. 20 L9: R49-16 = r49_result_B R49B-12, E1 + E2: the original's attack state (7FBC90) takes
	// its machine's target and writes no slot record back, only a command's entry (717480) does, so its slots have no target till the
	// next command: why it does not fire; R49T-9, E3: no 717480 till f10039's order, 7FBC90 0 times) the first STAND-IN above (the
	// initiator not taken back) is the original's, no longer a STAND-IN (the comment only); the slot lock's stays
	if (ra3AssistExactOn())
	{
		if (responder->isEffectivelyDead() || ai == nullptr)
			return FALSE;
		if (ws->m_ra3Assisting)
		{
			if (ra3AssistLog())
				fprintf(stderr, "[assist] f%u %u: already assisting (TRUE, nothing done)\n", TheGameLogic->getFrame(), (unsigned)responder->getID());
			return TRUE;
		}
		const Object *at = ai->getCurrentVictim();
		if (!ai->isIdle() && !(at != nullptr && at->getID() == initiator->getID()))
			return FALSE;
		ws->m_ra3AssistTarget = initiator->getID();
		for (const AsciiString &s : d->m_ra3AssistStatus)
			set(responder, s.str(), TRUE);
		if (d->m_ra3AssistSlotType >= 0 && d->m_ra3AssistSlotType < WEAPONSLOT_COUNT)
			responder->setWeaponLock((WeaponSlotType)d->m_ra3AssistSlotType, LOCKED_TEMPORARILY);
		ai->aiForceAttackObject(initiator, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		const Bool cut = ws->m_ra3AssistTarget != initiator->getID();
		if (cut)
		{
			// (72AD40 from the old attack's exit: 717480(responder, 0); our new root's enter has taken the initiator again as the
			// AI's target, the stand-in for 837E90: cleared, not taken back, e202dg1)
			ai->setCurrentVictim(nullptr);
			for (Int t = 0; t < MAX_TURRETS; ++t)
				ai->setTurretTargetObject((WhichTurretType)t, nullptr, FALSE);
			ai->ra3NoteAssistDropped(initiator->getID());
		}
		ws->m_ra3Assisting = TRUE;
		if (ra3AssistLog())
			fprintf(stderr, "[assist] f%u %u: start for %u%s\n", TheGameLogic->getFrame(), (unsigned)responder->getID(),
				(unsigned)initiator->getID(), cut ? " (cut by its own command: assisting, no status, no target)" : "");
		if (initiator->isDisabledByType(DISABLED_UNDERPOWERED))
		{
			set(initiator, "USER_POWERED_DOWN", FALSE);
			set(initiator, "IGNORING_POWER_DOWN", TRUE);
			initiator->clearDisabled(DISABLED_UNDERPOWERED);
		}
		return TRUE;
	}
	if (responder->isEffectivelyDead() || ws->m_ra3Assisting || ai == nullptr)
		return FALSE;
	const Object *victim = ai->getCurrentVictim();
	if (!ai->isIdle() && !(victim != nullptr && victim->getID() == initiator->getID()))
		return FALSE;
	ws->m_ra3Assisting = TRUE;
	ws->m_ra3AssistTarget = initiator->getID();
	for (const AsciiString &s : d->m_ra3AssistStatus)
		set(responder, s.str(), TRUE);
	if (d->m_ra3AssistSlotType >= 0 && d->m_ra3AssistSlotType < WEAPONSLOT_COUNT)
		responder->setWeaponLock((WeaponSlotType)d->m_ra3AssistSlotType, LOCKED_TEMPORARILY);
	ai->aiForceAttackObject(initiator, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	// 7C2E80: the initiator powered again and 200 on (Object::setDisabledUntil keeps it up while 200 is on)
	if (initiator->isDisabledByType(DISABLED_UNDERPOWERED))
	{
		set(initiator, "USER_POWERED_DOWN", FALSE);
		set(initiator, "IGNORING_POWER_DOWN", TRUE);
		initiator->clearDisabled(DISABLED_UNDERPOWERED);
	}
	return TRUE;
}

Bool RA3WeaponStatuses::assistStop(Object *responder)
{
	RA3WeaponStatuses *ws = responder ? responder->getRA3WeaponStatuses() : nullptr;
	// OpenCNC (rules 4, E202 12-07, 8b-3 ASSIST_EXACT: R47T-9 / R47T-10, 72AD40, E2) an assist module's stop whether it assists or not:
	// the status off, not assisting, the id none; TRUE (its target: endAttack's, or assistOff's). GGC_RA3_ASSIST_EXACT_OLD=1: as before
	if (ws != nullptr && ra3AssistExactOn() && ws->getRA3WeaponStatusesModuleData()->m_ra3Assist)
	{
		if (ra3AssistLog() && ws->m_ra3Assisting)
			fprintf(stderr, "[assist] f%u %u: stop (was assisting %u)\n", TheGameLogic->getFrame(), (unsigned)responder->getID(),
				(unsigned)ws->m_ra3AssistTarget);
		for (const AsciiString &s : ws->getRA3WeaponStatusesModuleData()->m_ra3AssistStatus)
			set(responder, s.str(), FALSE);
		ws->m_ra3Assisting = FALSE;
		ws->m_ra3AssistTarget = INVALID_ID;
		return TRUE;
	}
	if (!ws || !ws->m_ra3Assisting || !ra3AttackAssistOn())
		return FALSE;
	for (const AsciiString &s : ws->getRA3WeaponStatusesModuleData()->m_ra3AssistStatus)
		set(responder, s.str(), FALSE);
	ws->m_ra3Assisting = FALSE;
	ws->m_ra3AssistTarget = INVALID_ID;
	return TRUE;
}

Bool RA3WeaponStatuses::assistOff(Object *responder)
{
	if (!ra3AssistExactOn() || !assistStop(responder))
		return FALSE;
	AIUpdateInterface *ai = responder->getAI();
	if (ai == nullptr)
		return TRUE;
	const Object *v = ai->getCurrentVictim();
	if (v != nullptr && responder->getRelationship(v) != ENEMIES)
		ai->ra3NoteAssistDropped(v->getID());
	if (ra3AssistLog())
		fprintf(stderr, "[assist] f%u %u: off (its target %u cleared)\n", TheGameLogic->getFrame(), (unsigned)responder->getID(),
			(unsigned)(v ? v->getID() : INVALID_ID));
	ai->setCurrentVictim(nullptr);
	for (Int t = 0; t < MAX_TURRETS; ++t)
		ai->setTurretTargetObject((WhichTurretType)t, nullptr, FALSE);
	return TRUE;
}

static Bool ra3NotifyFilterExactOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_NOTIFY_FILTER_EXACT_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/** (4C) 71C650: the friends in NotifyRadius matching AcceptableFriends (+32 ObjectFilter) and carrying AttackAssistResponseBehavior (vt+280),
	near to far; on: told while fewer than MaxFriendsToNotify; off: each one that stops, one fewer */
void RA3WeaponStatuses::ra3NotifyFriends(Bool on)
{
	Object *obj = getObject();
	const RA3WeaponStatusesModuleData *d = getRA3WeaponStatusesModuleData();
	const Bool exactFilter = ra3NotifyFilterExactOn();
	PartitionFilterAlive filterAlive;
	PartitionFilter *filters[] = { &filterAlive, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_ra3NotifyRadius, FROM_CENTER_2D, filters,
		ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	for (Object *f = iter->first(); f != nullptr; f = iter->next())
	{
		if (f == obj)
			continue;
		if (exactFilter)
		{
			if (f->isEffectivelyDead() || f->testStatus(OBJECT_STATUS_MASKED))
				continue;
			if (d->m_ra3NotifyFilter.isSet() && !d->m_ra3NotifyFilter.matches(f, obj))
				continue;
			const RA3WeaponStatuses *fws = f->getRA3WeaponStatuses();
			if (fws == nullptr || !fws->getRA3WeaponStatusesModuleData()->m_ra3Assist)
				continue;
		}
		else
		{
			if (obj->getRelationship(f) != ALLIES)
				continue;
			Bool listed = FALSE;
			for (const AsciiString &n : d->m_ra3NotifyFriends)
				if (f->getTemplate()->getName() == n)
					listed = TRUE;
			if (!listed)
				continue;
		}
		if (on)
		{
			if (m_ra3NotifyCount >= d->m_ra3NotifyMax)
				break;
			if (assistStart(f, obj))
				++m_ra3NotifyCount;
		}
		// OpenCNC (rules 4, E202 12-07, 8b-3 ASSIST_EXACT: R47T-9, 71C650's off, E2; E3 f9958-10038: 41 times on 1002, not on the
		// assisting 1000) while the count is above 0, each friend in turn, assisting or not (assistOff). =1: as before
		else if (ra3AssistExactOn())
		{
			if (m_ra3NotifyCount > 0 && assistOff(f))
				--m_ra3NotifyCount;
		}
		else if (m_ra3NotifyCount > 0 && assistStop(f))
			--m_ra3NotifyCount;
	}
}

/** (4C) 7C4400 (r45_result_B-cont 4-(a), E2 + E1), every frame: the current weapon not the configured one: nothing. "On"
	turns by the weapon's request (+0x60; STAND-IN: 759DF0's request noted this frame or the last, Weapon::ra3RequestFrame)
	with HasMobileFriends (the friends looked for again each frame while on), else by its PreFire; disabled while on:
	IgnoreDisabledStatus turns it (the coil flips each frame while disabled), else the request is dropped (STAND-IN: ours
	lapses by itself). A turn tells the friends (the Spectrum towers' line: drawing only, not done). The tail, only with
	IgnoreDisabledStatus: disabled with 200 -> UNDERPOWERED off (745A50); disabled without -> the AI's target none, the
	command idle from the AI (the weapon's +0x5C = -1: STAND-IN, none; R47-T26A-1); not disabled, the player low, no 200 ->
	powered down again (845320 -> 841E40, ours: this object only) */
void RA3WeaponStatuses::ra3NotifyStep()
{
	Object *obj = getObject();
	const RA3WeaponStatusesModuleData *d = getRA3WeaponStatusesModuleData();
	// OpenCNC (rules 4, E199 12-07, 8d; R47T-12: 994 has no 7C4400 row while EMPed, f5381-5574, and one each underpowered frame, E3)
	// 4F81F0 runs it only when every disabled type of the object is in its mask (0x40: UNDERPOWERED); else not this frame (no flip, no
	// tail). Its other steps (this module's timed statuses, charge, beacon, monitor) as before. GGC_RA3_NOTIFY_DISMASK_OLD=1: as before
	if (ra3NotifyDismaskOn() && !MAKE_DISABLED_MASK( DISABLED_UNDERPOWERED ).testForAll(obj->getDisabledFlags()))
		return;
	WeaponSlotType slot = PRIMARY_WEAPON;
	Weapon *w = obj->getCurrentWeapon(&slot);
	if (w == nullptr || (Int)slot != d->m_ra3NotifySlotType)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	// (STAND-IN) +0x60: 759DF0's request noted this frame or the last (Weapon::ra3RequestFrame), or the AI at a target while the
	// object attacks (IS_ATTACKING): our coil's PreFire path notes no request, so "on" flipped each frame (the ai2 diagnosis 12-05)
	AIUpdateInterface *reqAi = obj->getAI();
	Bool request = (w->ra3RequestFrame() != 0 && w->ra3RequestFrame() + 1 >= now) ||
		(reqAi != nullptr && (reqAi->getCurrentVictim() != nullptr || reqAi->getCurrentVictimPos() != nullptr) &&
		 obj->testStatus(OBJECT_STATUS_IS_ATTACKING));
	// OpenCNC (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC: 759DFA, E2) a weapon without its target has no request (+0x60 stays 0): not
	// "on" by the stand-in's AI target either. =1: never lost
	if (w->ra3TargetLost())
		request = FALSE;
	Bool flip;
	if (d->m_ra3NotifyMobile && m_ra3NotifyOn)
	{
		ra3NotifyFriends(TRUE);
		flip = request != m_ra3NotifyOn;
	}
	else
		flip = (w->getStatus() == PRE_ATTACK) != m_ra3NotifyOn;
	if (obj->isDisabled() && m_ra3NotifyOn && d->m_ra3NotifyIgnoreDisabled)
		flip = TRUE;
	if (flip)
	{
		m_ra3NotifyOn = !m_ra3NotifyOn;
		ra3NotifyFriends(m_ra3NotifyOn);
	}
	if (!d->m_ra3NotifyIgnoreDisabled)
		return;
	const Bool has200 = isOn(obj, "IGNORING_POWER_DOWN");
	if (obj->isDisabled())
	{
		if (has200)
			obj->clearDisabled(DISABLED_UNDERPOWERED);
		else if (AIUpdateInterface *ai = obj->getAI())
		{
			// OpenCNC (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC: R47A-1 7C475D, E2; R47T-5, E3) the current weapon's +0x5C = -1 (its cache:
			// the AI's target before this clears it). GGC_RA3_WEAPON_TARGETSYNC_OLD=1: none, as before (the STAND-IN above)
			w->ra3MarkTargetLost(obj);
			ai->setCurrentVictim(nullptr);
			ai->aiIdle(CMD_FROM_AI);
		}
	}
	// OpenCNC (rules 4, E219 12-08, 10'-d POWERDOWN_ALL: R47T-14, E3) not disabled, its player low, no 200: 845320(player, 1) -> 841E40 on
	// every object of its player (Player::ra3PowerDownAll: the low-power callback, doPowerDisable; this one among them), not this one only
	// (the STAND-IN below). =1: as before
	else if (ra3PowerDownAllOn() && !has200 && obj->getControllingPlayer() != nullptr &&
		!obj->getControllingPlayer()->getEnergy()->hasSufficientPower())
	{
		if (ra3AssistLog())
			fprintf(stderr, "[powerdown] f%u %s %u: its player's objects powered down again (845320)\n", now,
				obj->getTemplate()->getName().str(), (unsigned)obj->getID());
		obj->getControllingPlayer()->ra3PowerDownAll();
	}
	else if (!has200 && obj->getControllingPlayer() != nullptr && !obj->getControllingPlayer()->getEnergy()->hasSufficientPower() &&
		obj->isKindOf(KINDOF_POWERED) && !isOn(obj, "USER_POWERED_DOWN"))
		obj->setDisabled(DISABLED_UNDERPOWERED);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E248 12-13, the third cycle's group 2 no. 18: HITREACT_WAKE; t50a e-1, r50_t50a_result_B 3-1, E3: 30071 = until, a
	hit, no reaction; every-frame hits react each 31 frames; D1 hitu_d, E3 ours: the wake cleared the until in its frame and that frame's
	hit reacted, each 30) a Red Alert 3 game of rules 4 with GGC_RA3_HITREACT_WAKE_OLD not 1: the HitReactionBehavior's until is cleared
	from the frame after it (72C4F0's now > until holds in the until frame: no reaction then). STAND-IN: the wake a frame later, not the
	original's order of its wake (703F20) and the hit in that frame (E0, R51-32) */
static Bool ra3HitWakeOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HITREACT_WAKE_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (E248, HITREACT_WAKE) the frame the until is cleared at (the module's wake for it): until + 1 with ra3HitWakeOn, else until (the HEAD's)
static UnsignedInt ra3HitDue(UnsignedInt until)
{
	return until != 0 && ra3HitWakeOn() ? until + 1 : until;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3WeaponStatuses::nextDue(UnsignedInt first) const
{
	for (const TimedStatus &t : m_timedStatuses)
	{
		const UnsignedInt due = t.started ? t.until : t.from;
		if (due < first)
			first = due;
	}
	if (m_ra3ChargeDue != 0 && m_ra3ChargeDue < first)	// (E145 12-04, BHR-2) the charge's look too
		first = m_ra3ChargeDue;
	if (m_ra3BeaconDue != 0 && m_ra3BeaconDue < first)	// (E150 12-05, the OCL package 2 6B) the beacon's looks too
		first = m_ra3BeaconDue;
	if (m_ra3MonitorDue != 0 && m_ra3MonitorDue < first)	// (rules 4, E154 12-06, the package 10D) the monitor's look too
		first = m_ra3MonitorDue;
	if (m_ra3HitUntil != 0 && ra3HitDue(m_ra3HitUntil) < first)	// (rules 4, E187 12-07, NBM-6) the HitReactionBehavior's wake at its until too (E248: ra3HitDue)
		first = ra3HitDue(m_ra3HitUntil);
	if (m_ra3AimDue != 0 && m_ra3AimDue < first)	// (rules 4, E201 12-07, 8b-2 AIM_WEAPON) the AimWeapon's look too
		first = m_ra3AimDue;
	if (!m_ra3LeechHits.empty() && ra3LeechFirstDue() < first)	// (rules 4, E214 12-08, 9-2a ATTACH_ABSORB) the leeched hits too
		first = ra3LeechFirstDue();
	if (m_ra3EmotionUntil != 0 && m_ra3EmotionUntil < first)	// (rules 4, Phase 1C EMOTION_TRACKER)
		first = m_ra3EmotionUntil;
	return first;
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::ra3EndEmotion()
{
	if (m_ra3EmotionActiveIdx < 0)
		return;
	Object *obj = getObject();
	const RA3WeaponStatusesModuleData *d = getRA3WeaponStatusesModuleData();
	const RA3GlobalSettings1C::EmotionTemplateData *tpl =
		(m_ra3EmotionActiveIdx < (Int)d->m_ra3Emotions.size())
			? RA3GlobalSettings1C::findEmotionTemplate(d->m_ra3Emotions[m_ra3EmotionActiveIdx].str())
			: nullptr;
	if (tpl && obj)
	{
		if (tpl->durationInactive > 0.0f && TheGameLogic)
		{
			if ((Int)m_ra3EmotionCooldownUntil.size() <= m_ra3EmotionActiveIdx)
				m_ra3EmotionCooldownUntil.resize(d->m_ra3Emotions.size(), 0u);
			const UnsignedInt cd = (UnsignedInt)(tpl->durationInactive * LOGICFRAMES_PER_SECONDS_REAL);
			if (cd > 0)
				m_ra3EmotionCooldownUntil[m_ra3EmotionActiveIdx] = TheGameLogic->getFrame() + cd;
		}
		for (Int bit : tpl->clearOnEnd)
			obj->clearModelConditionState((ModelConditionFlagType)bit);
		for (Int bit : tpl->setOnEnd)
			obj->setModelConditionState((ModelConditionFlagType)bit);
	}
	if (obj && m_ra3EmotionAddedMod.isNotEmpty())
	{
		if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj))
			pool->remove(m_ra3EmotionAddedMod);
	}
	m_ra3EmotionAddedMod.clear();
	m_ra3EmotionPreventPlayerCmds = FALSE;
	m_ra3EmotionActiveIdx = -1;
	m_ra3EmotionUntil = 0;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponStatuses::ra3TriggerEmotion(Object *obj, Int emotionType)
{
	if (!obj || obj->isEffectivelyDead() || !RA3GlobalSettings1C::emotionTrackerOn() || !TheGameLogic)
		return FALSE;
	RA3WeaponStatuses *ws = obj->getRA3WeaponStatuses();
	if (!ws)
		return FALSE;
	const RA3WeaponStatusesModuleData *d = ws->getRA3WeaponStatusesModuleData();
	if (d->m_ra3Emotions.empty())
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (ws->m_ra3EmotionActiveIdx >= 0)
	{
		if (ws->m_ra3EmotionUntil != 0 && ws->m_ra3EmotionUntil <= now)
			ws->ra3EndEmotion();
		else
			return FALSE;
	}
	const AIUpdateInterface *ai = obj->getAI();
	const Player *pl = obj->getControllingPlayer();
	const Bool isHuman = pl != nullptr && pl->getPlayerType() == PLAYER_HUMAN;
	for (size_t i = 0; i < d->m_ra3Emotions.size(); ++i)
	{
		const RA3GlobalSettings1C::EmotionTemplateData *tpl =
			RA3GlobalSettings1C::findEmotionTemplate(d->m_ra3Emotions[i].str());
		if (!tpl || tpl->type != emotionType)
			continue;
		if (i < ws->m_ra3EmotionCooldownUntil.size() && now < ws->m_ra3EmotionCooldownUntil[i])
			continue;
		// Retail 0x4DB510: IGNORE_IF_IDLE (0x1) / IGNORE_IF_BUSY (0x2) require non-null AIUpdateInterface
		if ((tpl->options & (RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_IDLE | RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_BUSY)) != 0)
		{
			if (!ai)
				continue;
			const Bool busy = !ai->isIdle() || ai->isMoving();
			if (busy && (tpl->options & RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_BUSY) != 0)
				continue;
			if (!busy && (tpl->options & RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_IDLE) != 0)
				continue;
		}
		if ((tpl->options & (RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_AI | RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_HUMAN)) != 0)
		{
			if (isHuman && (tpl->options & RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_HUMAN) != 0)
				continue;
			if (!isHuman && (tpl->options & RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_AI) != 0)
				continue;
		}
		if (tpl->enemyThreatComparison == RA3GlobalSettings1C::EMOTION_THREAT_VALID_IF_BELOW && 0 > tpl->enemyThreat)
			continue;
		if (tpl->enemyThreatComparison == RA3GlobalSettings1C::EMOTION_THREAT_VALID_IF_ABOVE && 0 < tpl->enemyThreat)
			continue;

		// Activate first matching template (0x4DE410 + 0x4DE580)
		ws->m_ra3EmotionActiveIdx = (Int)i;
		const Int durFrames = (Int)(tpl->durationActive * LOGICFRAMES_PER_SECONDS_REAL);
		ws->m_ra3EmotionUntil = durFrames > 0 ? (now + (UnsignedInt)durFrames) : (now + 1u);
		// Retail 0x4DE410 quirk: AI+1094 (PREVENT_PLAYER_COMMANDS) is set ONLY when AIState is 1 or 3..5.
		ws->m_ra3EmotionPreventPlayerCmds =
			(ai != nullptr &&
			 (tpl->aiState == 1 || (tpl->aiState >= 3 && tpl->aiState <= 5)) &&
			 (tpl->options & RA3GlobalSettings1C::EMOTION_OPT_PREVENT_PLAYER_COMMANDS) != 0) ? TRUE : FALSE;
		for (Int bit : tpl->clearOnStart)
			obj->clearModelConditionState((ModelConditionFlagType)bit);
		for (Int bit : tpl->setOnStart)
			obj->setModelConditionState((ModelConditionFlagType)bit);
		ws->m_ra3EmotionAddedMod.clear();
		if (tpl->attributeModifier.isNotEmpty())
		{
			if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj))
			{
				const Bool whileActive = (tpl->options & RA3GlobalSettings1C::EMOTION_OPT_ATTRMOD_WHILE_ACTIVE) != 0;
				const Int modFrames = whileActive ? 0 : (Int)(tpl->attributeModifierDuration * LOGICFRAMES_PER_SECONDS_REAL);
				if (pool->add(tpl->attributeModifier, modFrames) && whileActive)
					ws->m_ra3EmotionAddedMod = tpl->attributeModifier;
			}
		}
		UnsignedInt due = ws->m_ra3EmotionUntil;
		for (const std::pair<Int, UnsignedInt> &c : ws->m_timedConditions)
			if (c.second < due)
				due = c.second;
		due = ws->nextDue(due);
		if (due <= now)
			due = now + 1u;
		TheGameLogic->friend_awakenUpdateModule(obj, ws, due);
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponStatuses::ra3IsEmotionPreventingPlayerCommands(const Object *obj)
{
	if (!obj || !RA3GlobalSettings1C::emotionTrackerOn())
		return FALSE;
	const RA3WeaponStatuses *ws = obj->getRA3WeaponStatuses();
	return ws && ws->m_ra3EmotionActiveIdx >= 0 && ws->m_ra3EmotionPreventPlayerCmds;
}

//-------------------------------------------------------------------------------------------------
Int RA3WeaponStatuses::ra3ActiveEmotionIndex(const Object *obj)
{
	const RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	return ws ? ws->m_ra3EmotionActiveIdx : -1;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E187 12-07, the damage package: NBM-6): see the header */
Bool RA3WeaponStatuses::ra3HitReactionOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HIT_REACTION_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3WeaponStatuses::ra3HitUntil(const Object *obj)
{
	const RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	return ws ? ws->m_ra3HitUntil : 0;
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponStatuses::ra3HitKeepsTurn(Object *obj)
{
	RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (ws == nullptr || !ws->m_ra3HitKeepTurn)
		return FALSE;
	ws->m_ra3HitKeepTurn = FALSE;
	AIUpdateInterface *ai = obj->getAI();
	return ai != nullptr && ai->isLocomotorGoalAngle() && ra3HitReactionOn();
}

//-------------------------------------------------------------------------------------------------
Bool RA3WeaponStatuses::ra3HitTurnPending(const Object *obj)
{
	const RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	return ws != nullptr && ws->m_ra3HitKeepTurn && ra3HitReactionOn();
}

/** (rules 4, E187 12-07, NBM-6) GGC_RA3_HIT_LOG=1: each reaction in the log (stderr); it does not change the game */
static Bool ra3HitLog()
{
	static const Bool on = getenv("GGC_RA3_HIT_LOG") && getenv("GGC_RA3_HIT_LOG")[0] == '1';
	return on;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E187 12-07, the damage package: NBM-6 / R44C-10; 72C4F0, E1): see the header */
void RA3WeaponStatuses::ra3HitReaction(Object *obj, const DamageInfo *damageInfo)
{
	RA3WeaponStatuses *ws = obj ? obj->getRA3WeaponStatuses() : nullptr;
	if (ws == nullptr || damageInfo == nullptr)
		return;
	const RA3WeaponStatusesModuleData *d = ws->getRA3WeaponStatusesModuleData();
	if (!d->m_ra3HitReact || !ra3HitReactionOn())
		return;
	// 6EA2A0 (Mask_two7, E1): any of its ForbiddenStatus on -> not; RequiredStatus given and none of it on -> not
	for (const AsciiString &st : d->m_ra3HitForbidden)
		if (isOn(obj, st.str()))
			return;
	if (!d->m_ra3HitRequired.empty())
	{
		Bool any = FALSE;
		for (const AsciiString &st : d->m_ra3HitRequired)
			if (isOn(obj, st.str()))
				any = TRUE;
		if (!any)
			return;
	}
	// RequiredDeathTypes (data +32, two words, by the death's number): given -> this hit's death one of them (ours: the engine's flags)
	if (d->m_ra3HitDeaths != 0xffffffffu)
	{
		const Int dt = (Int)damageInfo->in.m_deathType;
		if (dt < 1 || dt > 32 || (d->m_ra3HitDeaths & (1u << (dt - 1))) == 0)
			return;
	}
	// not while it reacts (72C4F0: now > until, unsigned)
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!(now > ws->m_ra3HitUntil))
		return;
	// (703EC0 clears and 72C4F0 sets the model conditions 274 HIT_REACTION, 275..277 HIT_LEVEL_1..3: STAND-IN, the engine has none.) The
	// hit's amount (DamageInfo +0x38: ours in.m_amount, before the armor, as there) against Heavy, Medium, Light; that level's frames
	const Real amount = damageInfo->in.m_amount;
	Int level = 0;
	Int frames = 0;
	if (!(amount < d->m_ra3HitHeavy))
	{
		level = 3;
		frames = d->m_ra3HitHeavyFrames;
	}
	else if (!(amount < d->m_ra3HitMedium))
	{
		level = 2;
		frames = d->m_ra3HitMediumFrames;
	}
	else if (!(amount < d->m_ra3HitLight))
	{
		level = 1;
		frames = d->m_ra3HitLightFrames;
	}
	else
		return;
	if (frames == 0)
		return;
	ws->m_ra3HitUntil = now + (UnsignedInt)frames;
	AIUpdateInterface *ai = obj->getAI();
	Bool turned = FALSE;
	Real angle = 0.0f;
	if (ai != nullptr)
	{
		// GoIdleWhenDamaged: 54B0A0(AI + 36, 2), command 5 (stop: idle) from the AI through 787500 (ours: RA3Orders, an effect's)
		if (d->m_ra3HitGoIdle)
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
		// RotateToSourceWhenDamaged: a source (DamageInfo +8) found, and IgnoreIdleCheck or idle (AI vt+0x208 = 76C560: the dead count
		// as idle) -> AI vt+0x26C = 6EFBF0: its locomotor goal the angle atan2(the source - it) (a request, not a command; nothing woken)
		if (d->m_ra3HitRotate && damageInfo->in.m_sourceID != INVALID_ID &&
			(d->m_ra3HitIgnoreIdle || obj->isEffectivelyDead() || ai->isIdle()))
		{
			if (const Object *src = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID))
			{
				const Real dy = src->getPosition()->y - obj->getPosition()->y;
				const Real dx = src->getPosition()->x - obj->getPosition()->x;
				angle = (Real)DETMATH_atan2(dy, dx);
				ai->setLocomotorGoalOrientation(angle);
				turned = TRUE;
				ws->m_ra3HitKeepTurn = TRUE;	// (ours: AIIdleState's first update would clear it; 7EEE50 does not)
			}
		}
	}
	// 72C4F0's end: the module woken at until (703F20 then: the model conditions off, until 0). Ours: this module, its wake only made
	// earlier, never later (its other timed things)
	UnsignedInt due = ra3HitDue(ws->m_ra3HitUntil);	// (E248, HITREACT_WAKE: until + 1, the frame it is cleared)
	for (const std::pair<Int, UnsignedInt> &c : ws->m_timedConditions)
		if (c.second < due)
			due = c.second;
	due = ws->nextDue(due);
	if (due <= now)
		due = now + 1;
	if (now + (UnsignedInt)ws->getWakeFrame() > due)
		TheGameLogic->friend_awakenUpdateModule(obj, ws, due);
	if (ra3HitLog())
		fprintf(stderr, "[ra3hit] frame %u %s %u: amount %.2f death %d level %d until %u%s%s angle %.4f\n", now,
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), amount, (int)damageInfo->in.m_deathType, (int)level,
			ws->m_ra3HitUntil, d->m_ra3HitGoIdle ? " idle" : "", turned ? " turned" : "", angle);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, MC-1) the timed model conditions whose end has come: off */
/** OpenCNC (rules 4, E201 12-07, 8b-2 AIM_WEAPON): see the header */
Bool RA3WeaponStatuses::ra3AimWeaponOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AIM_WEAPON_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/** OpenCNC (rules 4, E201 12-07, 8b-2 AIM_WEAPON: MCB1-1; 7020E0, E1 (r47_result_A-cont 6-3)) AimWeaponBehavior's update: the target
	(the AI's victim, else the place it attacks; none: the five off), its slope dz / max(the horizontal distance, 10): above
	AimHighThreshold AIM_HIGH, else not (STAND-IN: AIM_LOW / AIM_STRAIGHT / AIM_NEAR / AIM_FAR the engine has not got: not set, no Red
	Alert 3 state reads them, E2); again in trunc(15 x 0.5) = 7 frames */
UnsignedInt RA3WeaponStatuses::ra3AimStep()
{
	Object *obj = getObject();
	const RA3WeaponStatusesModuleData *d = getRA3WeaponStatusesModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const AIUpdateInterface *ai = obj->getAI();
	const Coord3D *at = nullptr;
	if (ai != nullptr)
		at = ai->getCurrentVictim() != nullptr ? ai->getCurrentVictim()->getPosition() : ai->getCurrentVictimPos();
	Bool high = FALSE;
	Real slope = 0.0f;
	if (at != nullptr)
	{
		const Coord3D *own = obj->getPosition();
		const Real dx = at->x - own->x, dy = at->y - own->y;
		Real flat = sqrtf(dx * dx + dy * dy);
		if (flat < 10.0f)
			flat = 10.0f;
		slope = (at->z - own->z) / flat;
		high = slope > d->m_ra3AimHigh;
	}
	const Bool was = obj->getDrawable() != nullptr && obj->getDrawable()->getModelConditionFlags().test(MODELCONDITION_AIM_HIGH);
	if (high && !was)
		obj->setModelConditionState(MODELCONDITION_AIM_HIGH);
	else if (!high && was)
		obj->clearModelConditionState(MODELCONDITION_AIM_HIGH);
	static const Bool log = getenv("GGC_RA3_WEAPON_MC_LOG") != nullptr && getenv("GGC_RA3_WEAPON_MC_LOG")[0] == '1';
	if (log && high != was)
		fprintf(stderr, "[wmc] f%u %u %s AIM_HIGH %s (slope %.3f)\n", now, (unsigned)obj->getID(), obj->getTemplate()->getName().str(),
			high ? "on" : "off", slope);
	return now + 7;
}

UpdateSleepTime RA3WeaponStatuses::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	// OpenCNC (rules 4, E214 12-08, 9-2a ATTACH_ABSORB: 78E360, E1) the leeched hits due, first
	if (!m_ra3LeechHits.empty())
		ra3LeechDeliver(now);
	// OpenCNC (rules 4, E148 12-05, 4C) NotifyWhenAttackingBehavior's update (7C4400), every frame (STAND-IN: at this module's
	// place in the object's updates, not its own: a frame's order against the weapon / AI may differ, t26a T calibrates)
	const Bool notify = ra3Notifies();
	if (notify)
		ra3NotifyStep();
	// OpenCNC (rules 4, E145 12-04, the weapon package two: BHR-2) its ChargeWeaponUpdate's look (73C140) first
	if (m_ra3ChargeDue != 0 && m_ra3ChargeDue <= now)
		m_ra3ChargeDue = ra3ChargeStep();
	// OpenCNC (rules 4, E150 12-05, the OCL package 2 6B) the InvalidTargetsDeathUpdate's look (7AAD90: each 15 frames once it has its
	// targets); then it is due when the first of all is
	if (m_ra3BeaconDue != 0 && m_ra3BeaconDue <= now)
		m_ra3BeaconDue = ra3BeaconStep();
	// OpenCNC (rules 4, E154 12-06, the package 10D: BHR-11) the OCLMonitorUpdate's look (7AB730: each frame while it watches)
	if (m_ra3MonitorDue != 0 && m_ra3MonitorDue <= now)
		m_ra3MonitorDue = ra3MonitorStep();
	// OpenCNC (rules 4, E187 12-07, the damage package: NBM-6; 703F20, E1) the HitReactionBehavior's wake at its until: until back to 0
	// (a hit later in this frame reacts again). STAND-IN: at this module's place in the frame, not the original module's own (E0)
	// (E248, HITREACT_WAKE: ra3HitDue) from the frame after the until: a hit in the until frame takes no new reaction (72C4F0: now > until)
	if (m_ra3HitUntil != 0 && ra3HitDue(m_ra3HitUntil) <= now)
		m_ra3HitUntil = 0;
	// OpenCNC (rules 4, E201 12-07, 8b-2 AIM_WEAPON: MCB1-1; 7020E0, E1) the AimWeapon's look (each 7 frames). STAND-IN: at this module's
	// place in the frame, not the original module's own (E0)
	if (m_ra3AimDue != 0 && m_ra3AimDue <= now)
		m_ra3AimDue = ra3AimStep();
	if (m_ra3EmotionActiveIdx >= 0 && (getObject()->isEffectivelyDead() || (m_ra3EmotionUntil != 0 && m_ra3EmotionUntil <= now)))
		ra3EndEmotion();
	if (m_timedConditions.empty() && m_timedStatuses.empty() && m_ra3EmotionUntil != 0)	// (Phase 1C EMOTION_TRACKER)
	{
		const UnsignedInt due = nextDue(0xFFFFFFFFu);
		return notify ? UPDATE_SLEEP_NONE : due > now ? UPDATE_SLEEP(due - now) : UPDATE_SLEEP_NONE;
	}
	if (m_timedConditions.empty() && m_timedStatuses.empty() && !m_ra3LeechHits.empty())	// (E214) then due again as nextDue says
	{
		const UnsignedInt due = nextDue(0xFFFFFFFFu);
		return notify ? UPDATE_SLEEP_NONE : due > now ? UPDATE_SLEEP(due - now) : UPDATE_SLEEP_NONE;
	}
	if (m_timedConditions.empty() && m_timedStatuses.empty() && m_ra3AimDue != 0)	// (E201) then due again as nextDue says
	{
		const UnsignedInt due = nextDue(0xFFFFFFFFu);
		return notify ? UPDATE_SLEEP_NONE : due > now ? UPDATE_SLEEP(due - now) : UPDATE_SLEEP_NONE;
	}
	if (m_timedConditions.empty() && m_timedStatuses.empty() && m_ra3HitUntil != 0)	// (NBM-6) then due again as nextDue says
	{
		const UnsignedInt due = nextDue(0xFFFFFFFFu);
		return notify ? UPDATE_SLEEP_NONE : due > now ? UPDATE_SLEEP(due - now) : UPDATE_SLEEP_NONE;
	}
	if (m_timedConditions.empty() && m_timedStatuses.empty() && (m_ra3BeaconDue != 0 || m_ra3MonitorDue != 0))	// (E154 12-06, 10D: or the monitor)
	{
		const UnsignedInt due = nextDue(0xFFFFFFFFu);
		return notify ? UPDATE_SLEEP_NONE : due > now ? UPDATE_SLEEP(due - now) : UPDATE_SLEEP_NONE;	// (E148 12-05, 4C: notify)
	}
	if (m_timedConditions.empty() && m_timedStatuses.empty())	// (rules 4, E103: and no timed statuses)
		return notify ? UPDATE_SLEEP_NONE : m_ra3ChargeDue ? UPDATE_SLEEP(m_ra3ChargeDue - now) : UPDATE_SLEEP_FOREVER;	// (4C: notify)
	UnsignedInt next = 0;
	for (size_t i = 0; i < m_timedConditions.size();)
	{
		if (m_timedConditions[i].second <= now)
		{
			getObject()->clearModelConditionState((ModelConditionFlagType)m_timedConditions[i].first);
			m_timedConditions.erase(m_timedConditions.begin() + i);
			continue;
		}
		if (next == 0 || m_timedConditions[i].second < next)
			next = m_timedConditions[i].second;
		++i;
	}
	// OpenCNC (rules 4, E103 11-30, AP2-3) the timed statuses: those at their end off first (742590: whoever else set it), then
	// those at their start on
	for (size_t i = 0; i < m_timedStatuses.size();)
	{
		if (m_timedStatuses[i].until <= now)
		{
			if (const char *name = statusNameOf(m_timedStatuses[i].index))
				set(getObject(), name, FALSE);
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
				set(getObject(), name, TRUE);
		}
		const UnsignedInt due = t.started ? t.until : t.from;
		if (next == 0 || due < next)
			next = due;
	}
	if (m_ra3ChargeDue != 0 && (next == 0 || m_ra3ChargeDue < next))	// (E145 12-04, BHR-2)
		next = m_ra3ChargeDue;
	if (m_ra3BeaconDue != 0 && (next == 0 || m_ra3BeaconDue < next))	// (E150 12-05, the OCL package 2 6B)
		next = m_ra3BeaconDue;
	if (m_ra3MonitorDue != 0 && (next == 0 || m_ra3MonitorDue < next))	// (rules 4, E154 12-06, the package 10D)
		next = m_ra3MonitorDue;
	if (m_ra3HitUntil != 0 && (next == 0 || ra3HitDue(m_ra3HitUntil) < next))	// (rules 4, E187 12-07, NBM-6) its until (E248: ra3HitDue)
		next = ra3HitDue(m_ra3HitUntil);
	if (m_ra3AimDue != 0 && (next == 0 || m_ra3AimDue < next))	// (rules 4, E201 12-07, 8b-2 AIM_WEAPON) its look
		next = m_ra3AimDue;
	if (!m_ra3LeechHits.empty() && (next == 0 || ra3LeechFirstDue() < next))	// (rules 4, E214 12-08, 9-2a) the leeched hits
		next = ra3LeechFirstDue();
	if (m_ra3EmotionUntil != 0 && (next == 0 || m_ra3EmotionUntil < next))	// (rules 4, Phase 1C EMOTION_TRACKER)
		next = m_ra3EmotionUntil;
	return notify ? UPDATE_SLEEP_NONE : next ? UPDATE_SLEEP(next - now) : UPDATE_SLEEP_FOREVER;	// (E148 12-05, 4C: notify)
}

//-------------------------------------------------------------------------------------------------
DisabledMaskType RA3WeaponStatuses::getDisabledTypesToProcess() const
{
	// (E103: or timed statuses; E148 12-05, 4C: or an initiator, 7C4400 runs for a disabled owner too)
	// (E154 12-06, the package 10D: or a master that watches: its release when disabled is its own, 771250)
	// (rules 4, E214 12-08, 9-2a ATTACH_ABSORB: 78E360 in its onFrame, E1) or leeched hits waiting: delivered whatever disables it
	return m_timedConditions.empty() && m_timedStatuses.empty() && !ra3Notifies() && m_ra3MonitorDue == 0 && m_ra3LeechHits.empty() && m_ra3EmotionUntil == 0
		? UpdateModule::getDisabledTypesToProcess()
		: DISABLEDMASK_ALL;
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version (the flags are saved with the object)
	* 2: every status on (R5.9 (4))
	* 3: (rules 4, MC-1) its timed model conditions
	* 4: (rules 4, E103 AP2-3) its timed statuses */
//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::xfer( Xfer *xfer )
{
	const Bool saveV14 = xfer->getXferMode() == XFER_LOAD ||
		(RA3GlobalSettings1C::emotionTrackerOn() && (m_ra3EmotionActiveIdx >= 0 || !m_ra3EmotionCooldownUntil.empty()));
	XferVersion currentVersion = saveV14 ? 14 : 13;	// (rules 4, Phase 1C EMOTION_TRACKER: 14 when active; else 13 = E214 ATTACH_ABSORB)
	// (version 8:	// (rules 4, E151 12-05, XP-3 / XP-4: 8, the experience tracker's Red Alert 3 part; before: (E145 12-04, BHR-2: 5, the charge; E150 12-05, the OCL package 2 6B: 6, the beacon; E148 12-05, 4C: 7, AttackAssist)))
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	if (version >= 2)
		for (Int i = 0; i < STATUS_WORDS; ++i)
			xfer->xferUnsignedInt( &m_on[i] );
	if (version >= 3)
	{
		UnsignedShort count = (UnsignedShort)m_timedConditions.size();
		xfer->xferUnsignedShort( &count );
		if (xfer->getXferMode() == XFER_LOAD)
			m_timedConditions.assign(count, std::make_pair((Int)0, (UnsignedInt)0));
		for (std::pair<Int, UnsignedInt> &t : m_timedConditions)
		{
			xfer->xferInt( &t.first );
			xfer->xferUnsignedInt( &t.second );
		}
	}
	if (version >= 4)
	{
		UnsignedShort count = (UnsignedShort)m_timedStatuses.size();
		xfer->xferUnsignedShort( &count );
		if (xfer->getXferMode() == XFER_LOAD)
			m_timedStatuses.assign(count, TimedStatus());
		for (TimedStatus &t : m_timedStatuses)
		{
			xfer->xferInt( &t.index );
			xfer->xferUnsignedInt( &t.from );
			xfer->xferUnsignedInt( &t.until );
			xfer->xferBool( &t.started );
		}
	}
	if (version >= 5)
	{
		xfer->xferReal( &m_ra3Charge );
		xfer->xferUnsignedInt( &m_ra3ChargeStart );
		xfer->xferUnsignedInt( &m_ra3ChargeDue );
	}
	if (version >= 6)	// (E150 12-05, the OCL package 2 6B)
	{
		UnsignedShort count = (UnsignedShort)m_ra3BeaconTargets.size();
		xfer->xferUnsignedShort( &count );
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3BeaconTargets.assign(count, INVALID_ID);
		for (ObjectID &id : m_ra3BeaconTargets)
			xfer->xferObjectID( &id );
		xfer->xferUnsignedInt( &m_ra3BeaconDue );
	}
	if (version >= 7)	// (E148 12-05, 4C: AttackAssist)
	{
		xfer->xferBool( &m_ra3NotifyOn );
		xfer->xferInt( &m_ra3NotifyCount );
		xfer->xferBool( &m_ra3Assisting );
		xfer->xferObjectID( &m_ra3AssistTarget );
	}
	// (rules 4, E151 12-05, XP-3 / XP-4) the object's experience tracker's Red Alert 3 part (ExperienceTracker::ra3XferRA3)
	if (version >= 8)
		ExperienceTracker::ra3XferRA3( xfer, getObject() );
	if (version >= 9)	// (rules 4, E154 12-06, the package 10D: BHR-11)
	{
		UnsignedShort count = (UnsignedShort)m_ra3Watched.size();
		xfer->xferUnsignedShort( &count );
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Watched.assign(count, INVALID_ID);
		for (ObjectID &id : m_ra3Watched)
			xfer->xferObjectID( &id );
		xfer->xferObjectID( &m_ra3WatchedTarget );
		xfer->xferUnsignedInt( &m_ra3MonitorDue );
	}
	if (version >= 10)	// (rules 4, E178 12-06, R44C-7)
	{
		UnsignedShort count = (UnsignedShort)m_ra3Protectors.size();
		xfer->xferUnsignedShort( &count );
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Protectors.assign(count, INVALID_ID);
		for (ObjectID &id : m_ra3Protectors)
			xfer->xferObjectID( &id );
		xfer->xferObjectID( &m_ra3TurnedTo );	// (MCB1-5)
		xfer->xferUnsignedInt( &m_ra3TurnedFrame );
	}
	if (version >= 11)	// (rules 4, E187 12-07, NBM-6)
	{
		xfer->xferUnsignedInt( &m_ra3HitUntil );
		xfer->xferBool( &m_ra3HitKeepTurn );
	}
	if (version >= 12)	// (rules 4, E201 12-07, 8b-2 AIM_WEAPON)
		xfer->xferUnsignedInt( &m_ra3AimDue );
	if (version >= 13)	// (rules 4, E214 12-08, 9-2a ATTACH_ABSORB)
	{
		UnsignedShort count = (UnsignedShort)m_ra3Leechers.size();
		xfer->xferUnsignedShort( &count );
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Leechers.assign(count, INVALID_ID);
		for (ObjectID &id : m_ra3Leechers)
			xfer->xferObjectID( &id );
		UnsignedShort hits = (UnsignedShort)m_ra3LeechHits.size();
		xfer->xferUnsignedShort( &hits );
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3LeechHits.assign(hits, RA3LeechHit());
		for (RA3LeechHit &h : m_ra3LeechHits)
		{
			xfer->xferUnsignedInt( &h.due );
			xfer->xferSnapshot( &h.in );
		}
	}
	if (version >= 14)	// (rules 4, Phase 1C EMOTION_TRACKER)
	{
		xfer->xferInt( &m_ra3EmotionActiveIdx );
		xfer->xferUnsignedInt( &m_ra3EmotionUntil );
		xfer->xferBool( &m_ra3EmotionPreventPlayerCmds );
		xfer->xferAsciiString( &m_ra3EmotionAddedMod );
		UnsignedShort cds = (UnsignedShort)m_ra3EmotionCooldownUntil.size();
		xfer->xferUnsignedShort( &cds );
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3EmotionCooldownUntil.assign(cds, 0u);
		for (UnsignedInt &cd : m_ra3EmotionCooldownUntil)
			xfer->xferUnsignedInt( &cd );
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		m_ra3EmotionActiveIdx = -1;
		m_ra3EmotionUntil = 0;
		m_ra3EmotionPreventPlayerCmds = FALSE;
		m_ra3EmotionAddedMod.clear();
		m_ra3EmotionCooldownUntil.clear();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3WeaponStatuses::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	getObject()->setRA3WeaponStatuses(this);
}
