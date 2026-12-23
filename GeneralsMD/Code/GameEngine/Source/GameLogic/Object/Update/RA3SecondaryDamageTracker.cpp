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

// RA3SecondaryDamageTracker.cpp -- the cold put into an object (RA3SecondaryDamageTracker.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3SecondaryDamageTracker.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ArmorTemplateSet.h"
#include "Common/GlobalData.h"	// (rules 4, E187 12-07, NBM-7: the entering effects)
#include "Common/LogicSwitch.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace
{
// GGC_RA3_COLD=1: every change of an object's level in the log
bool logCold()
{
	static const bool on = getenv("GGC_RA3_COLD") && getenv("GGC_RA3_COLD")[0] == '1';
	return on;
}

// OpenCNC (rules 4, E187 12-07, the damage package: NBM-7 / R44C-11; 7CEAB0, E1 + E2 7CEB37) the entering effects the original has besides
// the modifier, the disabling and the armor: Options DIE_ON_ENTER, OnEnterCancelSpecialAbilities. GGC_RA3_SDT_ENTER_OLD=1: not, as before
bool ra3SdtEnterOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SDT_ENTER_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

// (rules 4, E187 12-07, NBM-7; 727AC0 -> 6F6040, E1 + E2: every module of the SpecialAbilityUpdate family shares them) the object's abilities
// in their unpacking .. packing up (the ability machine's 99 .. 102) called off: ours RA3SpecialAbilityUpdate (its STATE_UNPACK / STATE_PACK)
// and RA3ToggleAbilityUpdate (its unpacking / packing up), one packing up whose power has no reload going on. STAND-IN: the family's
// others of ours (RA3EjectPassengersUpdate, RA3TimeBeltUpdate ...) not (their stages not mapped, E0); the abilities before the toggles,
// not in the object's module order
void ra3CancelAbilities(Object *obj)
{
	const Bool sa = RA3SpecialAbilityUpdate::ra3CancelForFreeze(obj);
	const Bool tg = RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze(obj);
	if (logCold())
		fprintf(stderr, "[ra3cold] frame %u %s %u: abilities called off:%s%s\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			(unsigned)obj->getID(), sa ? " ability" : "", tg ? " toggle" : "");
}
} // namespace

//-------------------------------------------------------------------------------------------------
/** "Effect = <part of the full health> <AttributeModifier | NONE> [DISABLE] [ARMOR]" */
//-------------------------------------------------------------------------------------------------
void RA3SecondaryDamageTrackerModuleData::parseEffect(INI *ini, void *, void *store, const void *)
{
	Effect e;
	e.fraction = INI::scanReal(ini->getNextToken());
	const char *name = ini->getNextToken();
	if (stricmp(name, "NONE") != 0)
		e.modifier = name;
	for (const char *t = ini->getNextTokenOrNull(); t; t = ini->getNextTokenOrNull())
	{
		if (stricmp(t, "DISABLE") == 0)
			e.disable = TRUE;
		else if (stricmp(t, "ARMOR") == 0)
			e.armor = TRUE;
		else if (stricmp(t, "CANCEL") == 0)	// (rules 4, E187 12-07, NBM-7) OnEnterCancelSpecialAbilities
			e.cancel = TRUE;
		else if (stricmp(t, "DIE") == 0)	// (NBM-7) Options DIE_ON_ENTER
			e.die = TRUE;
		else
			throw INI_INVALID_DATA;
	}
	std::vector<Effect> &list = *static_cast<std::vector<Effect> *>(store);
	list.push_back(e);
	std::stable_sort(list.begin(), list.end(), [](const Effect &a, const Effect &b) { return a.fraction < b.fraction; });
}

//-------------------------------------------------------------------------------------------------
void RA3SecondaryDamageTrackerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "UpdateDuration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SecondaryDamageTrackerModuleData, m_updateFrames) },
		{ "DissipateAmount", INI::parseReal, nullptr, offsetof(RA3SecondaryDamageTrackerModuleData, m_dissipate) },
		{ "MaxDamageClamp", INI::parsePercentToReal, nullptr, offsetof(RA3SecondaryDamageTrackerModuleData, m_maxClamp) },
		{ "Effect", parseEffect, nullptr, offsetof(RA3SecondaryDamageTrackerModuleData, m_effects) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SecondaryDamageTrackerModuleData, m_forbiddenStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SecondaryDamageTracker::RA3SecondaryDamageTracker( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3SecondaryDamageTracker::~RA3SecondaryDamageTracker()
{
}

//-------------------------------------------------------------------------------------------------
RA3SecondaryDamageTracker *RA3SecondaryDamageTracker::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3SecondaryDamageTracker");
	return obj ? static_cast<RA3SecondaryDamageTracker *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Int RA3SecondaryDamageTracker::levelFor(Real amount) const
{
	const RA3SecondaryDamageTrackerModuleData *d = getRA3SecondaryDamageTrackerModuleData();
	const BodyModuleInterface *body = getObject()->getBodyModule();
	const Real full = body ? body->getMaxHealth() : 0.0f;
	Int level = -1;
	if (full > 0.0f)
		for (size_t i = 0; i < d->m_effects.size(); ++i)
			if (amount >= d->m_effects[i].fraction * full)
				level = (Int)i;
	return level;
}

//-------------------------------------------------------------------------------------------------
void RA3SecondaryDamageTracker::setLevel(Int level)
{
	if (level == m_level)
		return;
	const RA3SecondaryDamageTrackerModuleData *d = getRA3SecondaryDamageTrackerModuleData();
	Object *obj = getObject();
	RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj);
	if (m_level >= 0 && m_level < (Int)d->m_effects.size())
	{
		const RA3SecondaryDamageTrackerModuleData::Effect &old = d->m_effects[m_level];
		if (pool && old.modifier.isNotEmpty())
			pool->remove(old.modifier);
		if (old.disable)
		{
			obj->clearDisabled(DISABLED_SUBDUED);
			if (m_frozen)	// (S-11) its frozen frames (frozenFrames)
				m_frozenTotal += TheGameLogic->getFrame() - m_frozenSince;
			m_frozen = FALSE;
		}
		if (old.armor)
			RA3ArmorTemplateSet::setObjectFlag(obj, RA3_ARMORSET_SECONDARY_DAMAGE, FALSE);
	}
	m_level = level;
	if (m_level >= 0 && m_level < (Int)d->m_effects.size())
	{
		const RA3SecondaryDamageTrackerModuleData::Effect &e = d->m_effects[m_level];
		// OpenCNC (rules 4, E187 12-07, the damage package: NBM-7 / R44C-11; 7CEAB0, E1 + E2 7CEB37) the original's order entering it:
		// Options DIE_ON_ENTER first -> 79EA50(it, UNRESISTABLE, SHATTERED): killed; the rest goes on (the modifier, the abilities, the
		// disabling, the armor) as there. GGC_RA3_SDT_ENTER_OLD=1: not
		if (e.die && ra3SdtEnterOn())
		{
			if (logCold())
				fprintf(stderr, "[ra3cold] frame %u %s %u: DIE_ON_ENTER\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
					(unsigned)obj->getID());
			obj->kill(DAMAGE_UNRESISTABLE, DEATH_SHATTERED);
		}
		if (pool && e.modifier.isNotEmpty())
			pool->add(e.modifier);
		// OpenCNC (rules 4, E187 12-07, NBM-7 / R44C-11; 7CEAB0 -> 727AC0, E1) OnEnterCancelSpecialAbilities, after the modifier and before
		// the disabling, as there: its abilities unpacking .. packing up called off (ra3CancelAbilities). GGC_RA3_SDT_ENTER_OLD=1: not
		if (e.cancel && ra3SdtEnterOn())
			ra3CancelAbilities(obj);
		// (round 26 D 26.6.5) the original's data has the full freeze level OnEnterDisable (BaseVehicle.xml 93-124); which
		// disabled type the SecondaryDamageTracker sets is in code not exported (round 27); Red Alert 3 has no SUBDUED:
		// DISABLED_SUBDUED is a stand-in (another type would move rules 3: the user's decision); UNDER_FROZEN does not
		// become a disabled type itself. OnEnterCancelSpecialAbilities: not done. (Round 27 D 27.5.1, E1 + E2) 74F200 and
		// 7B2580 do not set disabled (a module's own update: its +620 is an object id it turns to, not Object+620);
		// OnEnterDisable is a bool (SecondaryDamageTracker.xsd 18), so the type is fixed in the code: still to come from the
		// original (the tracker's update)
		// (rules 4, E187 12-07; r28 B 28.6.1, R44C-11, E1 + E2) the original's own: 7CEAB0 sets 7AE860(1 = USER_PARALYZED, 0x3FFFFFFF)
		// entering a level with OnEnterDisable and 745A50(1) leaving it (74F200 above is not it, R44C-11); ours stays DISABLED_SUBDUED
		// (STAND-IN, r28 8.5 not done); OnEnterCancelSpecialAbilities and DIE_ON_ENTER: above (NBM-7)
		// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) still the SUBDUED slot, read as type 1 USER_PARALYZED
		// (ours PARALYZED) by the readers that tell them apart (Object::ra3FreezeTypeOn: status 145, no tint, a tech source, a prerequisite,
		// the unpack / magnet masks; not SUBDUED's own tests); GGC_RA3_FREEZE_TYPE_OLD=1: SUBDUED's ways, as before
		if (e.disable)
		{
			obj->setDisabled(DISABLED_SUBDUED);
			if (!m_frozen)
				m_frozenSince = TheGameLogic->getFrame();
			m_frozen = TRUE;
		}
		if (e.armor)
			RA3ArmorTemplateSet::setObjectFlag(obj, RA3_ARMORSET_SECONDARY_DAMAGE, TRUE);
	}
	if (logCold())
		fprintf(stderr, "[ra3cold] frame %u %s %u: %.0f, level %d%s%s\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			(unsigned)obj->getID(), m_amount, (int)m_level, m_level >= 0 ? " " : "",
			m_level >= 0 ? d->m_effects[m_level].modifier.str() : "");
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E238 12-12, the third cycle's group 2 no. 11 L5b COLD_LEECH: R50-21 = r50_result_D R50-21 1 (R50D-19), E2: the
	parent's SecondaryDamageTracker +0x34, written by 7981CB as a LEECH_DAMAGE_FROM_PARENT drone picks the parent, cleared by 76F84E as any
	LEECH drone leaves it, saved by 6F55E0 (version >= 2), read only by 7D69F0, the cold put in (7D6A15-7D6A9C); D-B2: one id, the last
	picked, not a list: the original's, kept) rules 4 and GGC_RA3_COLD_LEECH_OLD not 1 */
//-------------------------------------------------------------------------------------------------
Bool RA3SecondaryDamageTracker::ra3ColdLeechOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_COLD_LEECH_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (E238, COLD_LEECH) the parent's +0x34 = drone (INVALID_ID: cleared); nothing without a tracker on it or with the switch at 1
void RA3SecondaryDamageTracker::ra3SetLeechDrone(Object *parent, ObjectID drone)
{
	RA3SecondaryDamageTracker *t = parent != nullptr && ra3ColdLeechOn() ? of(parent) : nullptr;
	if (t != nullptr)
		t->m_ra3LeechDrone = drone;
}

/// (E238, COLD_LEECH) 7D69F0's walk: at each object its own ObjectStatusValidation first (6EA2A0 with its ForbiddenStatus: one on, no cold
/// at all: nullptr); then its +0x34: a drone there, not dying (+0x471 bit 0), with a tracker of its own: on to it (its +0x34 next); else
/// the cold is this one's. STAND-IN: the walk stops after 8 drones (the original's loop has no bound; no drone in the data leeches from
/// a drone)
Object *RA3SecondaryDamageTracker::ra3ColdInto(Object *obj)
{
	for (Int step = 0; obj != nullptr; ++step)
	{
		const RA3SecondaryDamageTracker *t = of(obj);
		if (t == nullptr)
			return nullptr;
		for (const AsciiString &st : t->getRA3SecondaryDamageTrackerModuleData()->m_forbiddenStatus)
			if (RA3WeaponStatuses::isOn(obj, st.str()))
				return nullptr;
		Object *drone = t->m_ra3LeechDrone != INVALID_ID ? TheGameLogic->findObjectByID(t->m_ra3LeechDrone) : nullptr;
		if (drone == nullptr || drone == obj || drone->isEffectivelyDead() || of(drone) == nullptr || step >= 8)
			return obj;
		obj = drone;
	}
	return nullptr;
}
//-------------------------------------------------------------------------------------------------
/** That much secondary damage into the object: added up to the clamp, its level at once */
//-------------------------------------------------------------------------------------------------
void RA3SecondaryDamageTracker::add(Object *obj, Real amount)
{
	RA3SecondaryDamageTracker *t = of(obj);
	if (!t || amount <= 0.0f || obj->isEffectivelyDead())
		return;
	// OpenCNC (rules 4, E238 12-12, L5b COLD_LEECH: R50-21, 7D69F0, E2) the cold goes to the LEECH drone the object was picked by last (on
	// along the drone's own), each one's ForbiddenStatus first; the object none of it (an attached point-defence drone frozen and shattered,
	// DIE_ON_ENTER, its tank not cold). GGC_RA3_COLD_LEECH_OLD=1: the object's, as before
	if (ra3ColdLeechOn())
	{
		Object *into = ra3ColdInto(obj);
		if (into != obj && logCold())
			fprintf(stderr, "[ra3cold] frame %u %s %u: %.0f of cold %s %u\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
				(unsigned)obj->getID(), amount, into != nullptr ? "goes to its leech drone" : "kept off (a forbidden status on the way)",
				into != nullptr ? (unsigned)into->getID() : 0u);
		if (into == nullptr)
			return;
		obj = into;
		t = of(obj);
	}
	const RA3SecondaryDamageTrackerModuleData *d = t->getRA3SecondaryDamageTrackerModuleData();
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			return;
	const BodyModuleInterface *body = obj->getBodyModule();
	const Real clamp = body ? body->getMaxHealth() * d->m_maxClamp : amount;
	const Bool wasCold = t->m_amount > 0.0f;
	t->m_amount = std::min(t->m_amount + amount, clamp);
	t->setLevel(t->levelFor(t->m_amount));
	// (the first going down a whole UpdateDuration later)
	if (!wasCold)
	{
		t->setWakeFrame(obj, UPDATE_SLEEP(std::max(1u, d->m_updateFrames)));
		// (R11.1 (2)) Red Alert 3's HAS_SECONDARY_DAMAGE while there is any
		RA3WeaponStatuses::setByEngine(obj, "HAS_SECONDARY_DAMAGE", t->m_amount > 0.0f);
	}
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3SecondaryDamageTracker::frozenFrames(const Object *obj)
{
	const RA3SecondaryDamageTracker *t = of(obj);
	if (!t)
		return 0;
	return t->m_frozenTotal + (t->m_frozen ? TheGameLogic->getFrame() - t->m_frozenSince : 0);
}

//-------------------------------------------------------------------------------------------------
/** Every UpdateDuration while it has any: down by DissipateAmount */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SecondaryDamageTracker::update()
{
	const RA3SecondaryDamageTrackerModuleData *d = getRA3SecondaryDamageTrackerModuleData();
	if (m_amount <= 0.0f)
		return UPDATE_SLEEP_FOREVER;
	m_amount = std::max(0.0f, m_amount - d->m_dissipate);
	setLevel(levelFor(m_amount));
	if (m_amount <= 0.0f)
		RA3WeaponStatuses::setByEngine(getObject(), "HAS_SECONDARY_DAMAGE", FALSE);
	if (m_amount <= 0.0f || d->m_dissipate <= 0.0f)
		return UPDATE_SLEEP_FOREVER;
	return UPDATE_SLEEP(std::max(1u, d->m_updateFrames));
}

//-------------------------------------------------------------------------------------------------
void RA3SecondaryDamageTracker::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferReal( &m_amount );
	xfer->xferInt( &m_level );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the amount, the level
	* 2: (S-11) the frozen frames: frozen, since, the total
	* 3: (rules 4, E238 12-12, COLD_LEECH) its leech drone (+0x34, as 6F55E0's), in a rules-4 game's save only (elsewhere 2: the HEAD's) */
//-------------------------------------------------------------------------------------------------
void RA3SecondaryDamageTracker::xfer( Xfer *xfer )
{
	// (E238, COLD_LEECH) version 3 saved in a rules-4 game only, read back from any; the HEAD's 2 saved (and crc'd) elsewhere
	const XferVersion currentVersion = (XferVersion)((xfer->getXferMode() == XFER_LOAD || Pathfinder::ra3Rules4Game()) ? 3 : 2);
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferReal( &m_amount );
	xfer->xferInt( &m_level );
	if (version >= 2)
	{
		xfer->xferBool( &m_frozen );
		xfer->xferUnsignedInt( &m_frozenSince );
		xfer->xferUnsignedInt( &m_frozenTotal );
	}
	if (version >= 3)
		xfer->xferObjectID( &m_ra3LeechDrone );
}

//-------------------------------------------------------------------------------------------------
void RA3SecondaryDamageTracker::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
