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


#include "Common/Player.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3ProjectileUpdate.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"
#include "Common/GlobalData.h"	// CustomSageEngine (rules 4, E178 12-06) the shields and black hole armors package
#include "Common/LogicSwitch.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"

#include <algorithm>
#include <cmath>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/RA3TurretAI.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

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
		// CustomSageEngine (rules 4, E178 12-06: the importer's ra3MagneticEffectLines)
		{ "RA3MinPull", INI::parseReal, nullptr, offsetof(RA3MagneticEffectUpdateModuleData, m_ra3MinPull) },
		{ "RA3MaxPull", INI::parseReal, nullptr, offsetof(RA3MagneticEffectUpdateModuleData, m_ra3MaxPull) },
		{ "RA3ScalableDrawModuleId", INI::parseAsciiString, nullptr, offsetof(RA3MagneticEffectUpdateModuleData, m_ra3ScalableDrawModuleId) },
		{ "RA3ScaledBoneName", INI::parseAsciiString, nullptr, offsetof(RA3MagneticEffectUpdateModuleData, m_ra3ScaledBoneName) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3MagneticEffectUpdate::RA3MagneticEffectUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	if (!RA3ObjectExtension::looksWhenMade())		// (73D3A0, E2: no frame)
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3MagneticEffectUpdate::~RA3MagneticEffectUpdate()
{
}

Bool RA3MagneticEffectUpdate::ra3ScaledBone(AsciiString &drawModuleId, AsciiString &boneName, Real &amount) const
{
	const RA3MagneticEffectUpdateModuleData *d = getRA3MagneticEffectUpdateModuleData();
	if (d == nullptr || d->m_ra3ScalableDrawModuleId.isEmpty() || d->m_ra3ScaledBoneName.isEmpty())
		return FALSE;
	drawModuleId = d->m_ra3ScalableDrawModuleId;
	boneName = d->m_ra3ScaledBoneName;
	Bool active = m_ra3Active;
	if (!ra3PullOn())
	{
		const Object *obj = getObject();
		active = obj != nullptr && !obj->isEffectivelyDead();
		for (size_t i = 0; active && i < d->m_requiredStatus.size(); ++i)
			active = RA3WeaponStatuses::isOn(obj, d->m_requiredStatus[i].str());
	}
	amount = active ? d->m_radius : 0.0f;
	return TRUE;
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
	// CustomSageEngine (rules 4, E178 12-06, NBM-11 / MCB1-5: 7B9C60 each frame, E1 + E2) CSE_RA3_MAGNET_PULL_OLD=1: as before
	if (ra3PullOn())
		return ra3Update();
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
			if (RA3BezierProjectileUpdate *bezier = RA3BezierProjectileUpdate::of(o))
				bezier->ra3Redirect(obj);
			else if (RA3ProjectileUpdate *proj = RA3ProjectileUpdate::of(o))
				proj->ra3Redirect(obj);
			else
				continue;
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
	// CustomSageEngine (rules 4, E178 12-06: 7CDD00 / 7B9B70 / 73D4A0) all let go, the allies too
	if (ra3PullOn())
	{
		ra3ReleaseAll();
		ra3DropProtected();
	}
	release(TRUE);
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
/** 7570F0 (E2; by 6DD630 from 7AE860, as a kind of disabling comes on): one of those it goes on under (73D490) while it is on: the ability that
	* switches it goes to its first state (6FBC10, 7CBA40), or without one it is off itself (757010). CSE_RA3_DISABLED_TELLS_OLD=1: it stays on */
//-------------------------------------------------------------------------------------------------
void RA3MagneticEffectUpdate::ra3NoteDisabled(Object *obj, DisabledType type)
{
	static const NameKeyType key = NAMEKEY("RA3MagneticEffectUpdate"), toggleKey = NAMEKEY("RA3ToggleAbilityUpdate");
	RA3MagneticEffectUpdate *m = static_cast<RA3MagneticEffectUpdate *>(obj->findUpdateModule(key));
	if (m == nullptr || !m->m_ra3Active || !ra3PullOn() || !m->getDisabledTypesToProcess().test(type) ||
			!RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_DISABLED_TELLS_OLD")))
		return;
	if (obj->findUpdateModule(toggleKey) != nullptr)
	{
		RA3ToggleAbilityUpdate::backToFirst(obj);
		return;
	}
	m->m_ra3Active = FALSE;
	m->ra3DropProtected();
}

//-------------------------------------------------------------------------------------------------
Bool RA3MagneticEffectUpdate::isOnAt(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3MagneticEffectUpdate");
	const RA3MagneticEffectUpdate *m = obj != nullptr ? static_cast<const RA3MagneticEffectUpdate *>(obj->findUpdateModule(key)) : nullptr;
	return m != nullptr && m->m_ra3Active;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E178 12-06: claude_docs/pkg_shield_1206.md) rules 4 and CSE_RA3_MAGNET_PULL_OLD not 1 */
//-------------------------------------------------------------------------------------------------
Bool RA3MagneticEffectUpdate::ra3PullOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MAGNET_PULL_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E242 12-13, the third cycle's group 2 no. 14 L8 MAGNET_STICKY: R50-33 = R50A-16, R50-35 = R50B-20, E2; t50a b =
	R50TB-9, E3) ra3PullOn and CSE_RA3_MAGNET_STICKY_OLD not 1: a turned weapon stays turned till its next Ready entry (75A460) */
//-------------------------------------------------------------------------------------------------
Bool RA3MagneticEffectUpdate::ra3StickyOn()
{
	if (!ra3PullOn())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MAGNET_STICKY_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 MAGNET_MARK_WEAPON: R51-72 = R51C-72-1 / -2, E2; E242-D1) the mark read and written:
	with Weapon::ra3MagnetMarkWeaponOn the unit's current weapon's own (+0x3C: 757060 writes the current one, 75A460 lets go the one entering
	Ready, 75A5D0 reads the firing one; a weapon set change leaves each weapon's with it, WEAPON_CACHE); else the object's (RA3WeaponStatuses
	turnedTo) */
//-------------------------------------------------------------------------------------------------
static ObjectID ra3MarkGet(const Object *unit, UnsignedInt *frame)
{
	if (RA3Weapon::ra3MagnetMarkWeaponOn())
	{
		const Weapon *w = unit != nullptr ? unit->getCurrentWeapon() : nullptr;
		if (w == nullptr)
		{
			if (frame)
				*frame = 0;
			return INVALID_ID;
		}
		return RA3Weapon::orNone(w).ra3MarkTo(frame);
	}
	return RA3WeaponStatuses::turnedTo(unit, frame);
}

static void ra3MarkSet(Object *unit, ObjectID armor, UnsignedInt frame)
{
	if (RA3Weapon::ra3MagnetMarkWeaponOn())
	{
		if (Weapon *w = unit != nullptr ? unit->getCurrentWeapon() : nullptr)
			RA3Weapon::orNone(w).ra3MarkSet(armor, frame);
		return;
	}
	RA3WeaponStatuses::turnedToSet(unit, armor, frame);
}

/** CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 MAGNET_STEALTH_CLEAR: R51-31 = R51C-31-1..3, E1; E242-D9) ra3StickyOn and
	CSE_RA3_MAGNET_STEALTH_CLEAR_OLD not 1 */
static Bool ra3StealthClearOn()
{
	if (!RA3MagneticEffectUpdate::ra3StickyOn())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MAGNET_STEALTH_CLEAR_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (747130 E1) the target record a unit's weapon goes by: its turret's, for a weapon without a turret its unit's. nullptr: none, and with
/// CSE_RA3_MAGNET_TARGET_OLD=1
static const RA3TargetRecord *weaponsRecord(const AIUpdateInterface *ai, const WhichTurretType turret)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MAGNET_TARGET_OLD");
	if (ai == nullptr || !Sage::isRedAlert3Family() || !RA3TargetRecord::on() || (old != nullptr && old[0] == '1'))
		return nullptr;
	const RA3AIUpdateInterface *mind = dynamic_cast<const RA3AIUpdateInterface *>(ai);
	if (mind == nullptr)
		return nullptr;
	const RA3TurretAI *gun = turret != TURRET_INVALID ? mind->ra3TurretOf(turret) : nullptr;
	return gun != nullptr ? gun->ra3TargetRecord() : mind->ra3TargetRecord();
}

/** (E253, MAGNET_STEALTH_CLEAR: 75A460 -> 747130 -> 829640 -> 7FE650, E1) what its record does not take (hidden, unless 6FDA80 says that is nothing to
	it) is no target. Without a record: the shooter has an AI, the target is not on its team and is hidden from its player */
static Bool ra3HiddenFromShooter(const Object *unit, const Object *target)
{
	if (unit == nullptr || target == nullptr || unit->getAI() == nullptr)
		return FALSE;
	if (const RA3TargetRecord *record = weaponsRecord(unit->getAI(), unit->getAI()->getWhichTurretForCurWeapon()))
		return !record->takes(target);
	if (unit->getTeam() == target->getTeam())
		return FALSE;
	return RA3Visibility::hiddenFrom(target, unit->getControllingPlayer());
}

DisabledMaskType RA3MagneticEffectUpdate::getDisabledTypesToProcess() const
{
	// (E178 12-07, SHD-18: 73D490 = 0x26) the subset test (GameLogic's rules-4 update loop): run when every disabled type is one of these
	// CustomSageEngine (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) 0x26's USER_PARALYZED is the freeze too
	if (ra3PullOn() && RA3ObjectExtension::userParalyzed() == DISABLED_SUBDUED)
		return MAKE_DISABLED_MASK3(DISABLED_SUBDUED, DISABLED_EMP, DISABLED_UNMANNED);
	if (ra3PullOn() && RA3ObjectExtension::freezeTypeOn())
		return MAKE_DISABLED_MASK4(DISABLED_PARALYZED, DISABLED_EMP, DISABLED_UNMANNED, DISABLED_SUBDUED);
	return ra3PullOn() ? MAKE_DISABLED_MASK3(DISABLED_PARALYZED, DISABLED_EMP, DISABLED_UNMANNED) : UpdateModule::getDisabledTypesToProcess();
}

//-------------------------------------------------------------------------------------------------
/** (7B9C60's KindOf tests, E2: the template's +192 & 0x400 INFANTRY, +216 & 0x1000 VEHICLE; 6DDD00) a shot to pull: not INFANTRY or
	VEHICLE (Red Alert 3's KindOfs when it has them), with a projectile's module (ours: DumbProjectileBehavior) */
//-------------------------------------------------------------------------------------------------
RA3ProjectileUpdate *RA3MagneticEffectUpdate::ra3Pullable(Object *o) const
{
	const ThingTemplate *t = o->getTemplate();
	if (RA3GameObjectTemplate::of(t).hasKindOf())
	{
		const Int infantry = RA3GameObjectTemplate::kindOfBit("INFANTRY"), vehicle = RA3GameObjectTemplate::kindOfBit("VEHICLE");
		if ((infantry >= 0 && RA3GameObjectTemplate::of(t).hasKindOfBit(infantry)) || (vehicle >= 0 && RA3GameObjectTemplate::of(t).hasKindOfBit(vehicle)))
			return nullptr;
	}
	else if (o->isKindOf(KINDOF_INFANTRY) || o->isKindOf(KINDOF_VEHICLE))
		return nullptr;
	return RA3ProjectileUpdate::of(o);
}

RA3BezierProjectileUpdate *RA3MagneticEffectUpdate::ra3PullableBezier(Object *o) const
{
	if (!o || !o->isKindOf(KINDOF_PROJECTILE))
		return nullptr;
	const ThingTemplate *t = o->getTemplate();
	if (RA3GameObjectTemplate::of(t).hasKindOf())
	{
		const Int infantry = RA3GameObjectTemplate::kindOfBit("INFANTRY"), vehicle = RA3GameObjectTemplate::kindOfBit("VEHICLE");
		if ((infantry >= 0 && RA3GameObjectTemplate::of(t).hasKindOfBit(infantry)) || (vehicle >= 0 && RA3GameObjectTemplate::of(t).hasKindOfBit(vehicle)))
			return nullptr;
	}
	else if (o->isKindOf(KINDOF_INFANTRY) || o->isKindOf(KINDOF_VEHICLE))
		return nullptr;
	return RA3BezierProjectileUpdate::of(o);
}

//-------------------------------------------------------------------------------------------------
/** VictimStatusToSet (MAGNETIZED) on it: its Red Alert 3 status, a projectile's own flag (ours keep none of the statuses) */
//-------------------------------------------------------------------------------------------------
Bool RA3MagneticEffectUpdate::ra3IsDrawn(const Object *o) const
{
	const RA3MagneticEffectUpdateModuleData *d = getRA3MagneticEffectUpdateModuleData();
	if (o && o->isKindOf(KINDOF_PROJECTILE))
		if (const RA3BezierProjectileUpdate *bezier = RA3BezierProjectileUpdate::of(o))
			if (bezier->ra3IsMagnetized())
				return TRUE;
	if (const RA3ProjectileUpdate *proj = RA3ProjectileUpdate::of(o))
		if (proj->ra3IsMagnetized())
			return TRUE;
	return d->m_victimStatus.isNotEmpty() && RA3WeaponStatuses::isOn(o, d->m_victimStatus.str());
}

void RA3MagneticEffectUpdate::ra3SetDrawn(Object *o, Bool on)
{
	const RA3MagneticEffectUpdateModuleData *d = getRA3MagneticEffectUpdateModuleData();
	if (d->m_victimStatus.isNotEmpty())
		RA3WeaponStatuses::set(o, d->m_victimStatus.str(), on);
	if (o && o->isKindOf(KINDOF_PROJECTILE))
		if (RA3BezierProjectileUpdate *bezier = RA3BezierProjectileUpdate::of(o))
			bezier->ra3SetMagnetized(on);
	if (RA3ProjectileUpdate *proj = RA3ProjectileUpdate::of(o))
		proj->ra3SetMagnetized(on);
}

//-------------------------------------------------------------------------------------------------
/** (NBM-11 / MCB1-5 / WPN-19: 757060, E1) the unit's current weapon without NOT_ATTRACTED_BY_MAGNETS whose target has IN_SHIELD_SPHERE
	or the unit MAGNETIZED: its target made the armor's owner, TRUE; else that target none (+60 = 0). Its target (747130, E1): what
	its turret's target record holds, for a weapon without a turret its unit's (weaponsTarget); the AI's and the turret's
	targets, the order, the range and aim tests stay; its shots go to the armor's owner (turnedToSet: Object::fireCurrentWeapon). E178
	cal e178cal: a Kirov whose AI target was made the owner hovered over its order's target without bombing */
// (E249 12-13, the third cycle's group 2 no. 20 L9: R50-35 = r50_result_B R50B-20, 75A5D0 (75A5EB-75A679), E2: the mark's only reader,
// at the shot: the shot's target object and point made the owner's, the range not looked at, a shot at the ground not turned) the shots
// turned, the AI's and the turret's targets left: the original's (SHD-17)
//-------------------------------------------------------------------------------------------------
/** (747130, 829810 E1) what a unit's weapon is after: its turret's target record's, which has its unit's in it and leaves out what is beyond the
	turret; a weapon without a turret: its unit's record's. CSE_RA3_MAGNET_TARGET_OLD=1, and a unit without records: the turret's target, when it
	has none the AI's victim */
static Object *weaponsTarget(AIUpdateInterface *ai)
{
	const WhichTurretType turret = ai->getWhichTurretForCurWeapon();
	if (const RA3TargetRecord *record = weaponsRecord(ai, turret))
		return record->current();
	Object *target = turret != TURRET_INVALID ? ai->getTurretTargetObject(turret) : nullptr;
	return target != nullptr ? target : ai->getCurrentVictim();
}

/// (6F7C60 with -1, then 6F7C10; E1) the weapon in use of the unit's first weapon slot: the slots by their numbers
static RA3Weapon *firstSlotsWeapon(const Object *unit)
{
	const RA3WeaponSet &set = RA3WeaponSet::of(unit);
	Int first = 0;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		if (set.getWeaponInWeaponSlot((WeaponSlotType)i) != nullptr)
			if (const Int id = set.getRA3SlotIdOf((WeaponSlotType)i); id > 0 && (first == 0 || id < first))
				first = id;
	const AIUpdateInterface *ai = unit->getAI();
	return first > 0 ? const_cast<RA3Weapon *>(set.ra3WeaponInUseOf(first, unit, ai != nullptr ? ai->getCurrentVictim() : nullptr)) : nullptr;
}

Bool RA3MagneticEffectUpdate::ra3Retarget(Object *unit)
{
	// CSE_RA3_MAGNET_FIRST_SLOT_OLD=1: the weapon in hand, whichever slot's it is
	const Bool firstSlot = RA3Weapon::ra3MagnetMarkWeaponOn() && ra3StickyOn() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_MAGNET_FIRST_SLOT_OLD"));
	RA3Weapon *slots = unit != nullptr && firstSlot ? firstSlotsWeapon(unit) : nullptr;
	const Weapon *weapon = slots != nullptr ? slots : unit != nullptr ? unit->getCurrentWeapon() : nullptr;
	if (!weapon || RA3WeaponTemplate::of(weapon->getTemplate()).isRA3NotAttractedByMagnets())
		return FALSE;
	AIUpdateInterface *ai = unit->getAI();
	const RA3TargetRecord *record = slots != nullptr && ai != nullptr ? weaponsRecord(ai, ai->getWhichTurretForWeaponSlot(slots->getWeaponSlot(), nullptr)) : nullptr;
	const Object *target = record != nullptr ? record->current() : ai != nullptr ? weaponsTarget(ai) : nullptr;
	if (slots != nullptr)
	{
		const Bool drawn = target != nullptr && (RA3WeaponStatuses::isOn(target, "IN_SHIELD_SPHERE") || ra3IsDrawn(unit));
		slots->ra3MarkSet(drawn ? getObject()->getID() : INVALID_ID, drawn ? TheGameLogic->getFrame() : 0);
		return drawn;
	}
	Object *me = getObject();
	if (!target || !(RA3WeaponStatuses::isOn(target, "IN_SHIELD_SPHERE") || ra3IsDrawn(unit)))
	{
		// CustomSageEngine (rules 4, E242 12-13, L8 MAGNET_STICKY: 757060's else (757060-7570EA: "+0x3C = 0"), r50_result_A 4-2 (e), E2) the weapon's mark
		// cleared whichever armor wrote it. CSE_RA3_MAGNET_STICKY_OLD=1: only this armor's, as before
		if (ra3StickyOn())
		{
			ra3MarkSet(unit, INVALID_ID, 0);    // (E253, MAGNET_MARK_WEAPON: the current weapon's, 757060's; =1 the object's)
			return FALSE;
		}
		if (RA3WeaponStatuses::turnedTo(unit, nullptr) == me->getID())
			RA3WeaponStatuses::turnedToSet(unit, INVALID_ID, 0);
		return FALSE;
	}
	ra3MarkSet(unit, me->getID(), TheGameLogic->getFrame());    // (E253, MAGNET_MARK_WEAPON: the current weapon's; =1 the object's)
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (7AB430, E1) VictimStatus off; a unit: its weapons' target, the armor's owner, let go (ours: turnedTo cleared); a shot: its
	interface's 7ABC50, where it is */
//-------------------------------------------------------------------------------------------------
void RA3MagneticEffectUpdate::ra3Release(Object *o)
{
	ra3SetDrawn(o, FALSE);
	if (RA3BezierProjectileUpdate *bezier = ra3PullableBezier(o))
	{
		bezier->ra3MagnetRelease();
		return;
	}
	if (RA3ProjectileUpdate *proj = ra3Pullable(o))
	{
		proj->ra3MagnetRelease();
		return;
	}
	// CustomSageEngine (rules 4, E253 12-14, MAGNET_MARK_WEAPON: 7AB430 -> 78B9B0 for INFANTRY / VEHICLE or not a projectile, R51C-72-3, E2 + E1)
	// every weapon of its slots, the parked ones too, whose mark names this armor's owner (the others' kept); =1: the object's, below
	if (RA3Weapon::ra3MagnetMarkWeaponOn())
	{
		RA3WeaponSet::of(o).ra3ClearMarks(getObject()->getID());
		return;
	}
	if (RA3WeaponStatuses::turnedTo(o, nullptr) == getObject()->getID())
		RA3WeaponStatuses::turnedToSet(o, INVALID_ID, 0);
}

//-------------------------------------------------------------------------------------------------
Object *RA3MagneticEffectUpdate::ra3TurnedTo(const Object *unit)
{
	if (!unit || !ra3PullOn())
		return nullptr;
	// CustomSageEngine (rules 4, E242 12-13, L8 MAGNET_STICKY: 75A5D0, 75A5EB-75A679, E2) the mark read as the original's reader reads it: the shot
	// goes to the object it names while that object is there, its armor on or off, the mark's frame not looked at (it lasts till
	// ra3StickyReadyCheck lets it go); found by its id, dead or alive (a sinking destroyer is shot at too, as the original's).
	// CSE_RA3_MAGNET_STICKY_OLD=1: this frame or the last, while it is on
	if (ra3StickyOn())
	{
		const ObjectID marked = ra3MarkGet(unit, nullptr);    // (E253, MAGNET_MARK_WEAPON: the firing weapon's, 75A5D0's; =1 the object's)
		return marked != INVALID_ID ? TheGameLogic->findObjectByID(marked) : nullptr;
	}
	UnsignedInt frame = 0;
	const ObjectID id = RA3WeaponStatuses::turnedTo(unit, &frame);
	if (id == INVALID_ID || frame + 1 < TheGameLogic->getFrame())
		return nullptr;
	Object *armor = TheGameLogic->findObjectByID(id);
	if (!armor || armor->isEffectivelyDead())
		return nullptr;
	static const NameKeyType magnetKey = NAMEKEY("RA3MagneticEffectUpdate");
	const RA3MagneticEffectUpdate *m = static_cast<const RA3MagneticEffectUpdate *>(armor->findUpdateModule(magnetKey));
	return m && m->m_ra3Active ? armor : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E242 12-13, L8 MAGNET_STICKY: 75A460 (75A460-75A4BF, r50_result_A 4-2 (d), E2): the Ready entry, with +0x3C set: the
	owner MAGNETIZED (+0x9B bit 0, 216) -> kept; else the weapon's target (747130) there with IN_SHIELD_SPHERE (+0x94 bit 14, 174) -> kept;
	else +0x3C = 0. R50-33 (t26, E3): one Ready entry a clip, at its head (the Reload over, the same frame into the PreFire); a clip's
	shots go Fire -> CoolDown -> PreFire / Fire with the request there all along (6DC1F0), never Ready; with no request at the CoolDown's
	end (or the Fire's, or a PreFire ended) it rests in Ready.) Ours at a shot of the current weapon (Object::fireCurrentWeapon, before
	ra3TurnedTo; CSE_RA3_MAGNET_READY_OLD=1's way, else ra3WeaponIsReady: the entry found then, its test read then, at the shot's target): its CoolDown / Reload over at T
	(getPossibleNextShotFrame) after the mark's frame and by now, its PreFire over, and either a full clip (the Reload's end: always an
	entry) or this shot begun after T (its PreFire's start, or the shot itself: the weapon rested in Ready from T). CSE_RA3_MAGNET_MARK_WEAPON_OLD=1: the mark is
	the object's (RA3WeaponStatuses turnedTo), read at the current weapon's shots, not the weapon's own +0x3C. CSE_RA3_MAGNET_STICKY_LOG=1:
	a [magnetsticky] line at each entry found (prints only) */
// (E253 12-14, MAGNET_MARK_WEAPON) with it on the mark is the weapon's own (ra3MarkGet / ra3MarkSet: the one entering Ready, our current one
// at its shot), not the object's; CSE_RA3_MAGNET_MARK_WEAPON_OLD=1 as above. (E253, MAGNET_STEALTH_CLEAR) the target read as 747130
// reads it (ra3HiddenFromShooter)
//-------------------------------------------------------------------------------------------------
/// CSE_RA3_MAGNET_READY_OLD=1, and where the weapons are not run by their set: at the shot, as before
Bool RA3MagneticEffectUpdate::ra3AskedWhenReady()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MAGNET_READY_OLD");
	return ra3StickyOn() && RA3Weapon::ra3MagnetMarkWeaponOn() && RA3Weapon::ra3MachineOn() && Sage::isRedAlert3Family() && RA3TargetRecord::on() &&
		!(old != nullptr && old[0] == '1');
}

/** (75A460, E1 + E2) a weapon that is Ready keeps its mark only while its unit is MAGNETIZED or its target is IN_SHIELD_SPHERE. Its target is its target
	* record's (747130); none when it has lost it, or has a place to shoot at (+5Ch) */
void RA3MagneticEffectUpdate::ra3WeaponIsReady(const Object *unit, RA3Weapon *weapon)
{
	if (weapon->ra3MarkTo(nullptr) == INVALID_ID || RA3WeaponStatuses::isOn(unit, "MAGNETIZED"))
		return;
	const Object *target = nullptr;
	Int kind = 0;
	ObjectID setAt = INVALID_ID;
	Coord3D place;
	weapon->ra3GetSetCache(kind, setAt, place);
	const AIUpdateInterface *ai = unit->getAI();
	if (ai != nullptr && kind == 1 && !weapon->ra3TargetLost())
		if (const RA3TargetRecord *record = weaponsRecord(ai, ai->getWhichTurretForWeaponSlot(weapon->getWeaponSlot(), nullptr)))
			target = record->current();
	if (target == nullptr || !RA3WeaponStatuses::isOn(target, "IN_SHIELD_SPHERE"))
		weapon->ra3MarkSet(INVALID_ID, 0);
}

void RA3MagneticEffectUpdate::ra3StickyReadyCheck(Object *unit, const Object *target)
{
	if (!unit || !ra3StickyOn() || ra3AskedWhenReady())
		return;
	UnsignedInt markedAt = 0;
	const ObjectID marked = ra3MarkGet(unit, &markedAt);    // (E253, MAGNET_MARK_WEAPON: the weapon's; =1 the object's)
	const Weapon *w = unit->getCurrentWeapon();
	if (marked == INVALID_ID || !w)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt ready = w->getPossibleNextShotFrame();
	const UnsignedInt finish = w->getPreAttackFinishedFrame();
	if (ready <= markedAt || ready > now || now < finish)
		return;
	const Int total = RA3Weapon::orNone(w).ra3PreAttackTotalNow();
	const UnsignedInt begun = (total > 0 && finish > ready) ? finish - (UnsignedInt)total : now;
	const Bool fullClip = w->getClipSize() > 0 && (Int)RA3Weapon::orNone(w).ra3ShownAmmo(now) == w->getClipSize();
	if (!fullClip && begun <= ready)
		return;
	// CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 MAGNET_STEALTH_CLEAR: R51-31 = R51C-31-1..3, 75A460 reads its target through 747130,
	// none when the shooter has an AI and the target is stealthed and not detected (7185B0), E1: the Conscript at the Guardian in a Mirage
	// field let go each clip, t50a) such a target keeps no mark: the mark goes unless the unit is MAGNETIZED. CSE_RA3_MAGNET_STEALTH_CLEAR_OLD=1:
	// the target as it is, as before
	const Bool ra3Hidden = target != nullptr && ra3StealthClearOn() && ra3HiddenFromShooter(unit, target);
	const Object *ra3Seen = ra3Hidden ? nullptr : target;
	const Bool keep = RA3WeaponStatuses::isOn(unit, "MAGNETIZED") || (ra3Seen && RA3WeaponStatuses::isOn(ra3Seen, "IN_SHIELD_SPHERE"));
	if (ra3Hidden && getenv("CSE_RA3_MAGNET_STICKY_LOG") != nullptr && getenv("CSE_RA3_MAGNET_STICKY_LOG")[0] == '1')
		fprintf(stderr, "[magnetsticky] f%u %u %s: the target %u hidden from it (747130 none)\n", now, (unsigned)unit->getID(),
			unit->getTemplate()->getName().str(), (unsigned)target->getID());
	static const Bool s_log = getenv("CSE_RA3_MAGNET_STICKY_LOG") != nullptr && getenv("CSE_RA3_MAGNET_STICKY_LOG")[0] == '1';
	if (s_log)
		fprintf(stderr, "[magnetsticky] f%u %u %s %s: Ready entered at f%u (%s; marked f%u -> %u): %s\n", now, (unsigned)unit->getID(),
			unit->getTemplate()->getName().str(), w->getName().str(), ready, fullClip ? "its Reload over" : "rested", markedAt, (unsigned)marked,
			keep ? "kept (MAGNETIZED / the target IN_SHIELD_SPHERE)" : "let go");
	if (!keep)
		ra3MarkSet(unit, INVALID_ID, 0);    // (E253, MAGNET_MARK_WEAPON: the weapon's; =1 the object's)
}

void RA3MagneticEffectUpdate::ra3ReleaseAll()
{
	std::vector<ObjectID> drawn;
	drawn.swap(m_drawn);
	for (ObjectID id : drawn)
		if (Object *o = TheGameLogic->findObjectByID(id))
			ra3Release(o);
}

//-------------------------------------------------------------------------------------------------
/** (770D60, E1) the allies within Radius (2D, alive, not a PROJECTILE): a new one gets it as a protector, one not seen this time is
	let go (73D4A0 at its end: all). In whatever order: each has its own list of protectors */
//-------------------------------------------------------------------------------------------------
void RA3MagneticEffectUpdate::ra3Scan()
{
	const RA3MagneticEffectUpdateModuleData *d = getRA3MagneticEffectUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius, FROM_CENTER_2D, nullptr);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o->isEffectivelyDead() || o->isKindOf(KINDOF_PROJECTILE) || obj->getRelationship(o) != ALLIES)
			continue;
		std::map<ObjectID, UnsignedInt>::iterator it = m_ra3Protected.find(o->getID());
		if (it == m_ra3Protected.end())
		{
			RA3WeaponStatuses::protectorAdd(o, obj->getID());
			m_ra3Protected[o->getID()] = now;
		}
		else
			it->second = now;
	}
	for (std::map<ObjectID, UnsignedInt>::iterator it = m_ra3Protected.begin(); it != m_ra3Protected.end(); )
	{
		if (it->second == now)
		{
			++it;
			continue;
		}
		if (Object *o = TheGameLogic->findObjectByID(it->first))
			RA3WeaponStatuses::protectorRemove(o, obj->getID());
		m_ra3Protected.erase(it++);
	}
}

void RA3MagneticEffectUpdate::ra3DropProtected()
{
	const ObjectID me = getObject()->getID();
	for (std::map<ObjectID, UnsignedInt>::iterator it = m_ra3Protected.begin(); it != m_ra3Protected.end(); ++it)
		if (Object *o = TheGameLogic->findObjectByID(it->first))
			RA3WeaponStatuses::protectorRemove(o, me);
	m_ra3Protected.clear();
}

//-------------------------------------------------------------------------------------------------
/** (770CC0, E1) the attacker there, the victim not the armor's owner, not MELEE: 757060 on the attacker */
//-------------------------------------------------------------------------------------------------
Bool RA3MagneticEffectUpdate::ra3Negate(Object *victim, const DamageInfo *damage)
{
	Object *attacker = TheGameLogic->findObjectByID(damage->in.m_sourceID);
	if (!attacker || victim == getObject())
		return FALSE;
	const DamageType type = damage->in.m_damageType;
	if (type >= 0 && type < DAMAGE_NUM_TYPES)
	{
		const char *name = DamageTypeFlags::getBitNames()[type];
		if (name && stricmp(name, "MELEE") == 0)
			return FALSE;
	}
	if (!ra3Retarget(attacker))
		return FALSE;
	++m_ra3Negated;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (NBM-11 / MCB1-5: 7B9C60 / 7AB520, E1 + E2) each frame: the owner dead -> all let go (7B9B70), asleep; its RequiredStatus not all on
	-> all let go, off (757010: the allies let go), next frame (7B9C60 returns (int64)G = 1 there, E1: SHD-12 8, E178 12-07); on: the new ones within Radius
	(2D) its ObjectFilter takes, not drawn yet, drawn (VictimStatus) -- a shot pulled (723A10), a unit's weapon turned (757060); the ones
	drawn before (7AB520): gone -> out; dead -> let go; a shot pulled again; a unit turned again, or let go; then the new ones kept; the
	allies within Radius protected (770D60). In whatever order (the original's
	is a hash set's): what happens to each depends on none of the others. (E178 12-07,
	round 48 mag48 3-4, E1) the kept ones' distance not measured: a unit drawn and gone out of Radius stays turned till it has no target
	(7AB520 measures only the new ones, r48_result_A-cont 7-4); a unit with no target is let go and drawn again the frame after,
	MAGNETIZED every other frame (SHD-20, 7-5) */
// (E249 12-13, the third cycle's group 2 no. 20 L9: R49-20 (4) = r49_result_B R49B-20, E1: 7B9C60 takes only the not drawn, 7AB520
// lets one go whose 757060 finds no target (7AB430)) SHD-20's every other frame read in the original's code, no longer only inferred
// (the comment only); t50a b has no unit without a target (R50TB-12)
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3MagneticEffectUpdate::ra3Update()
{
	const RA3MagneticEffectUpdateModuleData *d = getRA3MagneticEffectUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
	{
		ra3ReleaseAll();
		return UPDATE_SLEEP_FOREVER;
	}
	Bool on = TRUE;
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			on = FALSE;
	if (!on)
	{
		ra3ReleaseAll();
		if (m_ra3Active)
		{
			m_ra3Active = FALSE;
			ra3DropProtected();
		}
		return UPDATE_SLEEP_NONE;
	}
	m_ra3Active = TRUE;
	std::vector<ObjectID> found;
	{
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius, FROM_CENTER_2D, nullptr);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			// (7B9C60: BE8FCC, E1) nobody dead. CSE_RA3_MAGNET_DEAD_OLD=1: a dead one is drawn too, and let go the frame after
			if (o == obj || ra3IsDrawn(o) || (o->isEffectivelyDead() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_MAGNET_DEAD_OLD"))))
				continue;
			if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
				continue;
			found.push_back(o->getID());
			ra3SetDrawn(o, TRUE);
			if (RA3BezierProjectileUpdate *bezier = ra3PullableBezier(o))
			{
				const Int pulled = bezier->ra3MagnetPull(obj, d->m_ra3MinPull, d->m_ra3MaxPull);
				m_ra3Pulls += pulled != 0 ? 1 : 0;
				m_ra3Reached += pulled == 2 ? 1 : 0;
			}
			else if (RA3ProjectileUpdate *proj = ra3Pullable(o))
			{
				const Int pulled = proj->ra3MagnetPull(obj, d->m_ra3MinPull, d->m_ra3MaxPull);
				m_ra3Pulls += pulled != 0 ? 1 : 0;
				m_ra3Reached += pulled == 2 ? 1 : 0;
			}
			else
				ra3Retarget(o);
		}
	}
	std::vector<ObjectID> kept;
	for (ObjectID id : m_drawn)
	{
		Object *o = TheGameLogic->findObjectByID(id);
		if (!o)
			continue;
		if (!o->isEffectivelyDead())
		{
			if (RA3BezierProjectileUpdate *bezier = ra3PullableBezier(o))
			{
				const Int pulled = bezier->ra3MagnetPull(obj, d->m_ra3MinPull, d->m_ra3MaxPull);
				m_ra3Pulls += pulled != 0 ? 1 : 0;
				m_ra3Reached += pulled == 2 ? 1 : 0;
				kept.push_back(id);
				continue;
			}
			if (RA3ProjectileUpdate *proj = ra3Pullable(o))
			{
				const Int pulled = proj->ra3MagnetPull(obj, d->m_ra3MinPull, d->m_ra3MaxPull);
				m_ra3Pulls += pulled != 0 ? 1 : 0;
				m_ra3Reached += pulled == 2 ? 1 : 0;
				kept.push_back(id);
				continue;
			}
			if (ra3Retarget(o))
			{
				kept.push_back(id);
				continue;
			}
		}
		ra3Release(o);
	}
	for (ObjectID id : found)
		kept.push_back(id);
	m_drawn.swap(kept);
	ra3Scan();
	return UPDATE_SLEEP_NONE;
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
	XferVersion currentVersion = 2;	// CustomSageEngine (rules 4, E178 12-06) 2: on, the allies it protects
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_drawn.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_drawn.resize(count);
	for (ObjectID &id : m_drawn)
		xfer->xferObjectID( &id );
	if (version >= 2)
	{
		xfer->xferBool( &m_ra3Active );
		UnsignedShort n = (UnsignedShort)m_ra3Protected.size();
		xfer->xferUnsignedShort( &n );
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_ra3Protected.clear();
			for (UnsignedShort k = 0; k < n; ++k)
			{
				ObjectID id = INVALID_ID;
				UnsignedInt seen = 0;
				xfer->xferObjectID( &id );
				xfer->xferUnsignedInt( &seen );
				m_ra3Protected[id] = seen;
			}
		}
		else
			for (std::map<ObjectID, UnsignedInt>::iterator it = m_ra3Protected.begin(); it != m_ra3Protected.end(); ++it)
			{
				ObjectID id = it->first;
				xfer->xferObjectID( &id );
				xfer->xferUnsignedInt( &it->second );
			}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3MagneticEffectUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
