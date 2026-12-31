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

// FILE: RA3Weapon.cpp /////////////////////////////////////////////////////////////////////////////
// Desc:   a SAGE 2 weapon on an object: pre-fire, fire, cool down, reload
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "Common/crc.h"
#include "GameLogic/WeaponEffect.h"
#include "Common/CRCDebug.h"
#include "Common/GameAudio.h"
#include "Common/GameState.h"
#include "Common/INI.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameLogic/Damage.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/LaserUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/SpecialPowerCompletionDie.h"
#include "GameLogic/Module/AssaultTransportAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/RA3TurretAI.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/Module/AssistedTargetingUpdate.h"
#include "GameLogic/Module/ProjectileStreamUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3ChargeWeaponUpdate.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3BuildingDestruction.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3PrematureDischargeSpecialPower.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3WeaponSounds.h"
#include <cmath>
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameClient/RA3ObjectScripts.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace RA3FireRound	// RA3FsmTable.cpp
{
Bool placeSeen( const Object *obj, const Weapon *weapon, const Coord3D *pos );		// 7F7A40
void fireNow( Object *obj, Object *victim, const Coord3D *pos );								// 759DF0 (SHOT_GOES: it asks alone)
}
/// UNSEEN_FIRE (7AD5F0, 79BDE0; E1): a place that has gone out of view since it was asked for: the weapon goes into its Fire all the same, its times drawn
/// and the shot counted, but nothing is fired and no round spent. Before (=1): it waits, or, its aiming over, fires
static Bool s_ra3Unseen = FALSE;

#define RATIONALIZE_ATTACK_RANGE
#define ATTACK_RANGE_IS_2D


#ifdef ATTACK_RANGE_IS_2D
	const DistanceCalculationType ATTACK_RANGE_CALC_TYPE = FROM_BOUNDINGSPHERE_2D;
#else
	const DistanceCalculationType ATTACK_RANGE_CALC_TYPE = FROM_BOUNDINGSPHERE_3D;
#endif


// damage is ALWAYS 3d
const DistanceCalculationType DAMAGE_RANGE_CALC_TYPE = FROM_BOUNDINGSPHERE_3D;


//-------------------------------------------------------------------------------------------------
RA3Weapon::RA3Weapon(const RA3WeaponTemplate *tmpl, WeaponSlotType wslot) : Weapon(tmpl, wslot),
	m_ra3AimedAt(INVALID_ID),
	m_ra3FirstShotOfClip(FALSE)
{
	ra3Enter();
}

//-------------------------------------------------------------------------------------------------
RA3Weapon::~RA3Weapon()
{
	m_ra3ReloadsFor = INVALID_ID;	// (nobody is told)
	ra3Hold( STATE_READY, NEVER );
}

//-------------------------------------------------------------------------------------------------
/// FIRE_SHOWN (75A5D0, 6FBA90; E1) RevealShroudOnFire: only to a victim's player who does not see the shooter, whatever they are to each other.
/// Before (=1): to an enemy's player, seen or not
static Bool ra3FireShows( const Object *shooter, const Object *victim )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FIRE_SHOWN_OLD");
	if (Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		return shooter->getRelationship( victim ) == ENEMIES;
	const Player *player = victim->getControllingPlayer();
	if (player == nullptr)
		return FALSE;
	const ObjectShroudStatus seen = shooter->getShroudedStatus( player->getPlayerIndex() );
	return seen != OBJECTSHROUD_INVALID && seen != OBJECTSHROUD_CLEAR && seen != OBJECTSHROUD_PARTIAL_CLEAR;
}

//-------------------------------------------------------------------------------------------------
// WEAPON_MACHINE (6DED70, and the states' ends 6DC1F0, 6DC270, 742510, 7AD3E0; E1)
//-------------------------------------------------------------------------------------------------
/// the weapons in a state that will be over; in no order: a step changes only its own weapon and draws nothing
static std::vector<RA3Weapon *> s_ra3Waiting;

/*static*/ Bool RA3Weapon::ra3MachineOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WEAPON_MACHINE_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() &&
		!(old != nullptr && old[0] == '1');
}

/// (742590, E1) event 18, of a weapon with a clip
void RA3Weapon::clipFull()
{
	Object *owner = TheGameLogic->findObjectByID( m_ra3ReloadsFor );
	m_ra3ReloadsFor = INVALID_ID;
	if (owner != nullptr)
		RA3ObjectScripts::clipEvent( owner, TRUE );
}

void RA3Weapon::ra3Hold( MachineState state, UnsignedInt until )
{
	if (m_ra3ReloadsFor != INVALID_ID && state != STATE_RELOAD)
		clipFull();
	m_ra3State = state;
	m_ra3StateUntil = until;
	const Bool waits = until != NEVER;
	if (waits && m_ra3Waiting < 0)
	{
		m_ra3Waiting = (Int)s_ra3Waiting.size();
		s_ra3Waiting.push_back( this );
	}
	else if (!waits && m_ra3Waiting >= 0)
	{
		RA3Weapon *last = s_ra3Waiting.back();
		s_ra3Waiting[m_ra3Waiting] = last;
		last->m_ra3Waiting = m_ra3Waiting;
		s_ra3Waiting.pop_back();
		m_ra3Waiting = -1;
	}
}

void RA3Weapon::ra3Enter()
{
	const UnsignedInt now = TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0;
	if (now < m_whenPreAttackFinished)
		ra3Hold( STATE_PREFIRE, m_whenPreAttackFinished );
	else if (now < m_whenWeCanFireAgain && m_status == BETWEEN_FIRING_SHOTS)
		ra3Hold( STATE_COOLDOWN, m_whenWeCanFireAgain );
	else if (now < m_whenWeCanFireAgain && m_status == RELOADING_CLIP)
		ra3Hold( STATE_RELOAD, m_whenWeCanFireAgain );
	else if (now < m_whenWeCanFireAgain && m_status == OUT_OF_AMMO)
		ra3Hold( STATE_OUT_OF_AMMO, m_whenWeCanFireAgain );	// (NEVER, but for one that shares its reloads)
	else
	{
		ra3Hold( m_ammoInClip > 0 ? STATE_READY : STATE_OUT_OF_AMMO, NEVER );
		if (ra3MachineOn())
			m_status = m_ammoInClip > 0 ? READY_TO_FIRE : OUT_OF_AMMO;
	}
}

void RA3Weapon::ra3EnterFire( UnsignedInt until )
{
	if (TheGameLogic->getFrame() < until)
		ra3Hold( STATE_FIRE, until );
	else
		ra3Enter();
}

/// one whose Fire is over goes to what its owner's update enters then (ra3EnterAfterFire, 742510); without one, to what its times say
void RA3Weapon::ra3StepMachine( UnsignedInt now )
{
	if (now < m_ra3StateUntil || (m_ra3State == STATE_FIRE && m_ra3EnterDue != 0 && now <= m_ra3EnterDue))
		return;
	ra3Enter();
}

/*static*/ void RA3Weapon::ra3StepMachines( UnsignedInt now )
{
	if (!ra3MachineOn())
		return;
	for (size_t i = s_ra3Waiting.size(); i > 0; --i)	// (from the end: the last takes the place of one that leaves)
		if (!s_ra3Waiting[i - 1]->m_ra3SetSteps)
			s_ra3Waiting[i - 1]->ra3StepMachine( now );
}

//-------------------------------------------------------------------------------------------------
/*static*/ RA3Weapon &RA3Weapon::none()
{
	const RA3WeaponTemplate *const t = &RA3WeaponTemplate::of(nullptr);
	static RA3Weapon *const w = newInstance(RA3Weapon)(t, PRIMARY_WEAPON);
	w->clearRA3Aim();
	w->m_ra3TargetLost = FALSE;
	w->m_ra3RequestFrame = 0;
	w->m_ra3RequestBefore = 0;
	w->m_ra3Asked = FALSE;
	w->m_ra3PreFireBySet = FALSE;
	w->m_ra3LosRefusedAt = 0;
	return *w;
}

//-------------------------------------------------------------------------------------------------
static void clipToTerrainExtent(Coord3D& approachTargetPos)
{
	Region3D bounds;
	TheTerrainLogic->getExtent(&bounds);
	if (approachTargetPos.x < bounds.lo.x+PATHFIND_CELL_SIZE_F) {
		approachTargetPos.x = bounds.lo.x+PATHFIND_CELL_SIZE_F;
	}
	if (approachTargetPos.y < bounds.lo.y+PATHFIND_CELL_SIZE_F) {
		approachTargetPos.y = bounds.lo.y+PATHFIND_CELL_SIZE_F;
	}
	if (approachTargetPos.x > bounds.hi.x-PATHFIND_CELL_SIZE_F) {
		approachTargetPos.x = bounds.hi.x-PATHFIND_CELL_SIZE_F;
	}
	if (approachTargetPos.y > bounds.hi.y-PATHFIND_CELL_SIZE_F) {
		approachTargetPos.y = bounds.hi.y-PATHFIND_CELL_SIZE_F;
	}
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E222 12-12, the 10' leftovers 10'-b: E203-TW1, R47B-17, R50-28) see Weapon.h */
//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3Weapon::ra3TempDrawsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEMP_WEAPON_DRAWS_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (E222, TW1) CSE_RA3_TEMP_DRAWS_LOG=1: [tempdraw] lines (prints only)
Bool ra3TempDrawsLog()
{
	static const Bool on = getenv("CSE_RA3_TEMP_DRAWS_LOG") != nullptr && getenv("CSE_RA3_TEMP_DRAWS_LOG")[0] == '1';
	return on;
}

Bool RA3Weapon::ra3TempNoDraws( const Object *source, Bool detonation ) const
{
	if (!(m_ra3Temp || detonation) || source == nullptr || !ra3Template()->hasRA3Times() || !ra3TempDrawsOn() ||
		CustomSageRules::ruleSetOf(source) != CustomSageRules::RULESET_RA3)
		return FALSE;
	if (ra3TempDrawsLog())
		fprintf(stderr, "[tempdraw] f%u %u %s %s: a %s's shot: no FiringDuration, CoolDown or Reload drawn\n", TheGameLogic->getFrame(),
			(unsigned)source->getID(), source->getTemplate()->getName().str(), getName().str(), detonation ? "detonation" : "temporary weapon");
	return TRUE;
}

/*static*/ Bool RA3Weapon::ra3ReacquireOrderOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_REACQUIRE_ORDER_OLD");
	return TheGlobalData->m_ra3Only && ra3ReacquireOn() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool RA3Weapon::ra3ReacquireTempOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_REACQUIRE_TEMP_OLD");
	return TheGlobalData->m_ra3Only && ra3ReacquireOn() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E251 12-14, the fourth cycle's no. 1 TEMP_AIM_BASE: R51-12 = R51B-40 / -41, r51_result_B-cont 8: Weapon_ctor 6FE7D0
	leaves +0x62 (a kept point) 0, the point -1 and +0x5C -1, E2; 79F930 / 79F9F0 call neither 747810 nor 75A070, E1; 790D80 -> 75A5D0
	takes the victim's +0x38 (its position) and 6FEDD0 with +0x62 == 0 leaves it, E2 + E1; the projectiles 7BB870 / 7B0040 fall to the
	victim's +56 too, E1) a temporary weapon's (not an ability's: 7CBA60 keeps its one point) projectile at an object: at the victim's
	position, no contact point drawn (before E251 the projectile drew one itself). Under
	CSE_RA3_REACQUIRE_TEMP_OLD; CSE_RA3_TEMP_AIM_BASE_OLD=1: as before */
//-------------------------------------------------------------------------------------------------
Bool RA3Weapon::ra3AimsAtBase() const
{
	if (!m_ra3Temp || m_ra3Ability || !ra3ReacquireTempOn())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TEMP_AIM_BASE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (E222, R47B-17) CSE_RA3_REACQUIRE_LOG=1: [reacq] lines (prints only)
static Bool ra3ReacqLog()
{
	static const Bool on = getenv("CSE_RA3_REACQUIRE_LOG") != nullptr && getenv("CSE_RA3_REACQUIRE_LOG")[0] == '1';
	return on;
}

/// TARGET_LATCH. Before (=1, and Command & Conquer 3's and Kane's Wrath's): a change of target leaves the request, and only the first three
/// weapons are looked at
static Bool ra3TargetLatchOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TARGET_LATCH_OLD");
	return RA3AIUpdateInterface::ra3WeaponRecordOn() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// AMMO_STATE (6F8D80, the machine's table: a PreFire that fails goes to 4 OutOfAmmo, not to Ready; a Fire with no round left does; E1). 75A540, entering it: a
/// PER_CLIP weapon chooses its point on the target its slot has now again, then leaves for Ready when it has rounds. Before (=1, and Command & Conquer
/// 3's): a PreFire that ends chooses none; that of a clip's end is on the target of its last shot; one that does not reload by itself is there as it
/// fires its last round, not at that shot's end
static Bool ammoStateOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AMMO_STATE_OLD");
	return ra3TargetLatchOn() && !(old != nullptr && old[0] == '1');
}

/// (747130, E1) the object its slot is at now (75A070 keeps it); nullptr: none, or a place
Object *RA3Weapon::ra3SlotVictim() const
{
	return m_ra3SetKind == 1 ? TheGameLogic->findObjectByID(m_ra3SetID) : nullptr;
}

/*static*/ Bool RA3Weapon::ra3EachSlotNoted()
{
	return ra3ReacquireOrderOn() && ra3TargetLatchOn() && RA3WeaponSet::ra3EverySlotOn();
}

/*static*/ void RA3Weapon::ra3ReacquireStep( Object *owner )
{
	if (owner == nullptr || !ra3ReacquireOrderOn() || owner->isEffectivelyDead() || CustomSageRules::ruleSetOf(owner) != CustomSageRules::RULESET_RA3)
		return;
	// (R48-A2, E2; R48T-13, E3) the weapon set's update (mask 0x8) runs only while HELD is the most its object is disabled by: a change
	// is seen when it runs again
	if (!RA3AIUpdateInterface::ra3ObjectWeaponSetAllowsDisabled(owner))
		return;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(owner);
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool latch = ra3TargetLatchOn();
	const Int slots = latch && RA3WeaponSet::ra3EverySlotOn() ? RA3_WEAPONSLOT_COUNT : WEAPONSLOT_COUNT;
	for (Int k = 0; k < slots; ++k)
	{
		RA3Weapon *w = RA3Weapon::of(owner->getWeaponInWeaponSlot((WeaponSlotType)k));
		if (w == nullptr || !RA3WeaponSet::of(owner).ra3StepTakes(k))
			continue;
		ObjectID id = INVALID_ID;
		Coord3D pos = { 0.0f, 0.0f, 0.0f };
		const Int kind = ai ? ai->ra3SlotTarget((WeaponSlotType)k, id, pos) : 0;
		Object *victim = kind == 1 ? TheGameLogic->findObjectByID(id) : nullptr;
		// 75A070: the target against the one stored (+32 / +48 / +36..+44): another object or another point (4FDC00) -> changed. (R50-28
		// (2)) the cache is the slot's: a new weapon set's weapons have it carried (WeaponSet::updateWeaponSet), so nothing is chosen again
		// for the change of set
		const Bool changed = kind != w->m_ra3SetKind || (kind == 1 && id != w->m_ra3SetID) ||
			(kind == 2 && (pos.x != w->m_ra3SetPos.x || pos.y != w->m_ra3SetPos.y || pos.z != w->m_ra3SetPos.z));
		if (!changed)
			continue;
		// CustomSageEngine (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": DROP, R52TB-2: the weapon of a turret that gave
		// the assigned target up does not choose its contact point again) not noted either: chosen when its turret takes the target
		// back. CSE_RA3_SLOT_TURRET_DROP_OLD=1: as before
		if (victim != nullptr && ai != nullptr && ai->ra3TurretDroppedFor((WeaponSlotType)k))
		{
			w->m_ra3Asked = FALSE;
			continue;
		}
		w->m_ra3SetKind = kind;
		w->m_ra3SetID = kind == 1 ? id : INVALID_ID;
		if (kind == 2)
			w->m_ra3SetPos = pos;
		// (75A070, E1) what was asked for was for the target before: a PreFire under way at it ends at its next step (6F9100)
		w->m_ra3Asked = FALSE;
		if (latch)
		{
			w->m_ra3RequestFrame = 0;
			w->m_ra3RequestBefore = 0;
		}
		if (victim != nullptr)
		{
			// chosen on it since the change already (its shot or its PreFire came first) -> not again: 75A070 chooses once for a change, before
			// the slot's machine can shoot (7AD200), so one choice, and one draw, either way
			if (w->m_ra3AimVictim == victim->getID())
				continue;
			w->ra3Reacquire(owner, victim);
			if (ra3ReacqLog())
				fprintf(stderr, "[reacq] f%u %u %s %s: the target changed to %u %s: chosen again (75A070)\n", now, (unsigned)owner->getID(),
					owner->getTemplate()->getName().str(), w->getName().str(), (unsigned)victim->getID(), victim->getTemplate()->getName().str());
		}
		else
		{
			// none or a point (+98 / +88 cleared): the kept point dropped; an object later is a new victim
			w->m_ra3AimValid = FALSE;
			w->m_ra3AimVictim = INVALID_ID;
			if (ra3ReacqLog())
				fprintf(stderr, "[reacq] f%u %u %s %s: the target changed to %s: the kept point dropped (75A070)\n", now, (unsigned)owner->getID(),
					owner->getTemplate()->getName().str(), w->getName().str(), kind == 2 ? "a point" : "none");
		}
	}
}

void RA3Weapon::ra3ReacquireAtFireEnd( const Object *owner )
{
	if (owner == nullptr || !ra3ReacquireOrderOn() || CustomSageRules::ruleSetOf(owner) != CustomSageRules::RULESET_RA3)
		return;
	const Int when = ra3Template()->getRA3ReAcquire();
	const Bool postFire = when == RA3_REACQUIRE_POST_FIRE;
	const Bool perClip = when == RA3_REACQUIRE_PER_CLIP && m_ammoInClip <= 0;
	if (!postFire && !perClip)
		return;
	// the shot's victim (privateFireWeapon's, as the HEAD's), still there and its target not lost (+0x5C == 0; TARGETSYNC's -1: none)
	Object *victim = m_ra3AimedAt != INVALID_ID && !m_ra3TargetLost ? TheGameLogic->findObjectByID(m_ra3AimedAt) : nullptr;
	if (ammoStateOn())		// (75A4C0 asks +0x5C, 75A540 does not)
		victim = perClip || !m_ra3TargetLost ? ra3SlotVictim() : nullptr;
	if (victim == nullptr || victim->isEffectivelyDead())
		return;
	ra3Reacquire(owner, victim);
	if (ra3ReacqLog())
		fprintf(stderr, "[reacq] f%u %u %s %s: its Fire's end, %s at %u %s\n", TheGameLogic->getFrame(), (unsigned)owner->getID(),
			owner->getTemplate()->getName().str(), getName().str(), postFire ? "POST_FIRE (75A4C0)" : "PER_CLIP (75A540)",
			(unsigned)victim->getID(), victim->getTemplate()->getName().str());
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E101 11-30, the garrison aura package: AM-3; claude_docs/aurapkg_1130.md) the new way in a Red Alert 3 game of
	rules 4 unless CSE_RA3_WEAPON_INCOMPAT_MOD_OLD=1 */
static Bool ra3IncompatModOn()
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	       !( CSE_LOGIC_ENV("CSE_RA3_WEAPON_INCOMPAT_MOD_OLD") && CSE_LOGIC_ENV("CSE_RA3_WEAPON_INCOMPAT_MOD_OLD")[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
/// its owner's attribute modifiers and nothing else (6F9260, 6F8FE0, 75B330 fold them; E1): 1.12 has no weapon bonus conditions, and no data gives any
void RA3Weapon::computeBonus(const Object *source, WeaponBonusConditionFlags, WeaponBonus& bonus) const
{
	bonus.clear();
	// (CustomSageEngine) a Red Alert 3 object's attribute modifiers: DAMAGE_MULT, RATE_OF_FIRE (no less than 1%: delays are
	// divided by it), RANGE
	if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(source))
	{
		const Real rof = pool->multiplier(SageAttributeModifierPool::RATE_OF_FIRE);
		bonus.setField(WeaponBonus::DAMAGE, bonus.getField(WeaponBonus::DAMAGE) * pool->multiplier(SageAttributeModifierPool::DAMAGE_MULT));
		// CustomSageEngine (rules 4, E92 11-30, AM-5: 6F8FE0, E2) no least rate of fire: 0 makes the delays 0 frames (getRA3Frames).
		// CSE_RA3_ATTRMOD_ZERO_OLD=1: no less than 1 %, as before
		const Bool ra3Zero = SageAttributeModifierPool::zeroOn();
		bonus.setField(WeaponBonus::RATE_OF_FIRE, bonus.getField(WeaponBonus::RATE_OF_FIRE) * (rof < 0.01f && !ra3Zero ? 0.01f : rof));
		// CustomSageEngine (rules 4, E101 11-30, AM-3; 6F9260 -> 4D7410, E1) a weapon with IncompatibleAttributeModifier: its RANGE fold
		// leaves out the records of those modifiers' Category (the two anti-air _Aircraft weapons: AttributeModifier_Garrisoned,
		// NONE: the garrison's 1.75 not theirs). The original's other step, times [CE9808]+64 inside a garrison (INSIDE_GARRISON):
		// below. CSE_RA3_WEAPON_INCOMPAT_MOD_OLD=1: every record, as before
		const std::vector<AsciiString> &incompatible = ra3Template()->getRA3IncompatibleModifiers();
		if (!incompatible.empty() && ra3IncompatModOn())
		{
			std::vector<Int> categories;
			for (const AsciiString &name : incompatible)
			{
				const Int category = SageAttributeModifierPool::modifierCategory(name);
				if (category >= 0)
					categories.push_back(category);
			}
			bonus.setField(WeaponBonus::RANGE, bonus.getField(WeaponBonus::RANGE) *
			               pool->multiplier(SageAttributeModifierPool::RANGE, categories));
		}
		else
			bonus.setField(WeaponBonus::RANGE, bonus.getField(WeaponBonus::RANGE) * pool->multiplier(SageAttributeModifierPool::RANGE));
	}
	// 6F9260's other step, for one with no pool too: times UnitAISettings' GarrisonedRangeMultiplier inside a garrison
	if (source != nullptr)
		bonus.setField(WeaponBonus::RANGE, bonus.getField(WeaponBonus::RANGE) * SageUnitAISettings::get().garrisonedRange(source));
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3Weapon::ra3FireMoveOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FIREMOVE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E145 12-04, the weapon package two: WPN-1) Weapon.h; claude_docs/wpnpkg2_1204.md
Bool RA3Weapon::ra3MoveGateBlocks(const Object *owner) const
{
	if (owner == nullptr || !ra3FireMoveOn() || CustomSageRules::ruleSetOf(owner) != CustomSageRules::RULESET_RA3)
		return FALSE;
	if (ra3Template()->isRA3CanFireWhileMoving() || ra3Template()->isRA3MeleeWeapon())
		return FALSE;
	// MOVE_CARRIER (755BD0, E1): one inside something with an AI, no HORDE, asks whether that moves, a turn on the spot too; an IMMOBILE one never
	// does. (The Sudden Transport's riders may fire.) Before (=1): whether he moves himself
	const char *carrierOld = CSE_LOGIC_ENV("CSE_RA3_MOVE_CARRIER_OLD");
	if (Sage::tiberiumGame() || (carrierOld != nullptr && carrierOld[0] == '1'))
		return RA3Push::stillMoving(owner, TRUE);
	const Object *mover = owner;
	while (!mover->isKindOf(KINDOF_IMMOBILE))
	{
		const Object *carrier = mover->getContainedBy();
		if (carrier == nullptr || carrier->getAI() == nullptr || RA3GameObjectTemplate::isNamedKindOf(carrier->getTemplate(), "HORDE"))
			return RA3Push::stillMoving(mover, mover == owner);
		mover = carrier;
	}
	return FALSE;
}

/// PRESHOT_POINT (7AD3E0, E2): a PRE_SHOT weapon's point is chosen as its aiming begins, none when that takes no time. (No weapon of the data is
/// PRE_SHOT.) CSE_RA3_PRESHOT_POINT_OLD=1, Command & Conquer 3's: at its shot
static Bool ra3PreShotAtAim()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PRESHOT_POINT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME; R48A-20 / R48T-16 / R47T3-14) the switch: a Red Alert 3 game of rules 4,
/// CSE_RA3_INTERLEAVE_NEXTFRAME_OLD not 1
static Bool ra3InterleaveOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_INTERLEAVE_NEXTFRAME_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (E201) the owner's own weapon, Red Alert 3's times, in a weapon set with AllowInterleavedFiring (NoInterleavedFiring not set: the
/// Hammer's, the tutorial Hammer's, the Japanese infiltrator's)
static Bool ra3InterleaveOwn(const RA3Weapon *w, const Object *owner)
{
	return owner != nullptr && ra3InterleaveOn() && RA3WeaponTemplate::of(w->getTemplate()).hasRA3Times() && RA3WeaponSet::of(owner).isRA3InterleavedFiring() &&
		owner->getWeaponInWeaponSlot(w->getWeaponSlot()) == w;
}

static Bool ra3InterleaveLogs()
{
	static const Bool log = getenv("CSE_RA3_INTERLEAVE_LOG") != nullptr && getenv("CSE_RA3_INTERLEAVE_LOG")[0] == '1';
	return log;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME): Weapon.h. Its Reload (RELOADING_CLIP once its shot's Fire is over: the
/// original's state 5); its CoolDown (3) and Fire (2) are picked (78B5F0: not state 5)
Bool RA3Weapon::ra3InterleaveHolds(const Object *owner) const
{
	if (!ra3InterleaveOwn(this, owner))
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (getStatus() != RELOADING_CLIP || now < m_ra3FireUntil)
		return FALSE;
	if (ra3InterleaveLogs())
		fprintf(stderr, "[interleave] f%u %u %s %s: reloading, no request\n", now, (unsigned)owner->getID(),
			owner->getTemplate()->getName().str(), getName().str());
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME): Weapon.h (the shot that does not aim; one that aims waits in
/// ra3PreFireRequestMatured already)
Bool RA3Weapon::ra3InterleaveFresh(const Object *owner) const
{
	if (!ra3InterleaveOwn(this, owner) || getStatus() != READY_TO_FIRE)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool fresh = !(m_ra3RequestBefore != 0 && m_ra3RequestBefore + 1 == now);
	if (fresh && ra3InterleaveLogs())
		fprintf(stderr, "[interleave] f%u %u %s %s: ready, the request new: the shot next frame\n", now, (unsigned)owner->getID(),
			owner->getTemplate()->getName().str(), getName().str());
	return fresh;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E240 12-12, the third cycle's group 2 no. 13 L8): Weapon.h. 6DED70 reads the machine's state (6F8DA0's table: 0 Ready,
/// 1 PreFire, 2 Fire, 3 CoolDown, 4 OutOfAmmo, 5 Reload, R49B-9 E2); ours from the times and the status, getStatus()'s rule without its write
Int RA3Weapon::ra3MachineStateNow() const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (ra3MachineOn())
	{
		if (m_ra3State != STATE_FIRE && ra3PreFireUnderWay())
			return STATE_PREFIRE;	// (aimed, its shot still to come: the original goes on to its Fire in one step)
		return m_ra3State == STATE_OUT_OF_AMMO && !ra3RestsOutOfAmmo() ? STATE_READY : m_ra3State;
	}
	if (now < m_ra3FireUntil)
		return 2;
	if (now < m_whenPreAttackFinished || ra3PreFireUnderWay())
		return 1;
	WeaponStatus st = m_status;
	if (now >= m_whenWeCanFireAgain)
		st = m_ammoInClip > 0 ? READY_TO_FIRE : OUT_OF_AMMO;
	switch (st)
	{
		case PRE_ATTACK: return 1;
		case BETWEEN_FIRING_SHOTS: return 3;
		case RELOADING_CLIP: return 5;
		case OUT_OF_AMMO: return ra3RestsOutOfAmmo() ? 4 : 0;
		default: return 0;
	}
}

/// (E240, AMMO_PICK) Weapon.h: getStatus() first, as the HEAD's test (its write of m_status at the same place)
Bool RA3Weapon::ra3PickSkipsEmpty() const
{
	// (79BA6E-79BA93, E2) in 4: only one whose AutoReloadsClip is AUTO and that has no IdleAfterFiringDelaySeconds is no less for it
	return getStatus() == OUT_OF_AMMO && ( !ra3Template()->getAutoReloadsClip() || ra3Template()->getRA3IdleAfterFiring() >= 0 ) &&
		TheGameLogic->getFrame() >= m_ra3FireUntil;
}

/*static*/ Bool RA3Weapon::ra3WeaponStateOoaOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WEAPON_STATE_OOA_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool RA3Weapon::ra3AmmoPickOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AMMO_PICK_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool RA3Weapon::ra3InterleavePickOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_INTERLEAVE_PICK_OLD");
	return ra3InterleaveOn() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E201 12-07, 8b-2 FIRE_MC_AFTER): Weapon.h
/*static*/ Bool RA3Weapon::ra3FireMcAfter(const Object *owner)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FIRE_MC_AFTER_OLD");
	return owner != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1') &&
		CustomSageRules::ruleSetOf(owner) == CustomSageRules::RULESET_RA3;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3Weapon::ra3ReacquireOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_REACQUIRE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** SHOT_RECORD (741F10, E1): whom, or what place, its last shot was at, and how many it has had at it since its unit began to aim. Its shots alone write
	it: aiming at another in between, without a shot, leaves it as it was. CSE_RA3_SHOT_RECORD_OLD=1: aiming at another clears it */
static Bool shotRecordOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOT_RECORD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Bool RA3Weapon::ra3ShotAtLast( const Object *victim, const Coord3D *pos ) const
{
	if (victim != nullptr)
		return !m_ra3ShotAtPlace && m_ra3ShotOf == victim->getID();
	return m_ra3ShotAtPlace && pos != nullptr && pos->x == m_ra3ShotPlace.x && pos->y == m_ra3ShotPlace.y && pos->z == m_ra3ShotPlace.z;
}

void RA3Weapon::ra3RecordShot( const Object *victim, const Coord3D *pos )
{
	m_ra3ShotsAtAimed = ra3ShotAtLast( victim, pos ) ? m_ra3ShotsAtAimed + 1 : 1;
	m_ra3ShotAtPlace = victim == nullptr && pos != nullptr;
	m_ra3ShotOf = victim != nullptr ? victim->getID() : INVALID_ID;
	if (m_ra3ShotAtPlace)
		m_ra3ShotPlace = *pos;
}

// CustomSageEngine (rules 4, E145 12-04, WPN-2) the weapon firing now (privateFireWeapon, around its fireWeaponTemplate)
static const RA3Weapon *s_ra3FiringWeapon = nullptr;

/*static*/ const RA3Weapon *RA3Weapon::ra3FiringNow()
{
	return s_ra3FiringWeapon;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E145 12-04, the weapon package two: WPN-2) Weapon.h; claude_docs/wpnpkg2_1204.md
void RA3Weapon::ra3Reacquire(const Object *source, const Object *victim)
{
	if (source == nullptr || victim == nullptr || !ra3ReacquireOn() || CustomSageRules::ruleSetOf(source) != CustomSageRules::RULESET_RA3)
		return;
	Coord3D local;
	local.zero();
	Bool fixed = FALSE;
	m_ra3AimVictim = victim->getID();
	// (747810, E1) nothing is chosen with IgnoresContactPoints, a miss neither; a miss leaves no point on the victim, and draws none
	m_ra3AimMissed = ra3Template()->ra3KeepsMisses() && !ra3Template()->isRA3IgnoresContactPoints() &&
		ra3Template()->ra3RollMiss(source, victim, m_ra3AimLands);
	m_ra3AimValid = !m_ra3AimMissed && ra3PickContactPoint(source->getPosition(), victim, ra3Template(),
		FALSE, local, fixed);	// (747810 does not ask the projectile: its IGNORE_CONTACT_POINTS counts at its launch, 7B0040)
	m_ra3AimLocal = local;
	m_ra3AimFixed = fixed;
	// (diagnosis, reads only) CSE_RA3_CONTACT_LOG=1: each point chosen
	if (getenv("CSE_RA3_CONTACT_LOG") != nullptr)
		fprintf(stderr, "[contact] f%u %s (ReAcquire %d) -> %s %u: %s, local %.1f %.1f %.1f\n", TheGameLogic->getFrame(),
			ra3Template()->getName().str(), ra3Template()->getRA3ReAcquire(), victim->getTemplate()->getName().str(), (unsigned)victim->getID(),
			m_ra3AimValid ? (fixed ? "kept, fixed" : "kept") : "none", local.x, local.y, local.z);
}

//-------------------------------------------------------------------------------------------------
Bool RA3Weapon::ra3KeptMiss(const Object *victim, Bool &missed, Coord3D &lands) const
{
	if (!ra3ReacquireOn() || !ra3Template()->ra3KeepsMisses())
		return FALSE;
	const Bool chosen = m_ra3AimVictim == victim->getID();
	if (!chosen && !( m_ra3Temp && !m_ra3Ability ))		// (a temporary weapon chooses nothing: it does not miss, 79F930)
		return FALSE;
	missed = chosen && m_ra3AimMissed;
	lands = m_ra3AimLands;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Weapon::ra3TakeAim(const Object *victim, Coord3D &local, Bool &fixed) const
{
	if (victim == nullptr || !ra3ReacquireOn() || !m_ra3AimValid || m_ra3AimVictim != victim->getID())
		return FALSE;
	local = m_ra3AimLocal;
	fixed = m_ra3AimFixed;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3Weapon::ra3ChargeOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CHARGE_WEAPON_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool RA3Weapon::ra3ChargeScalarOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CHARGE_SCALAR_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

// CustomSageEngine (rules 4, E145 12-04, BHR-2) the shot's multiplier (privateFireWeapon, around its fireWeaponTemplate)
static Real s_ra3FireScalar = 1.0f;

/*static*/ Real RA3Weapon::ra3FireScalarNow()
{
	return s_ra3FireScalar;
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (E145 12-04; TEST-ONLY) see ra3SetScenarioLoadedClips (not saved, not in the CRC: one scenario's whole run)
static Bool s_ra3ScenarioLoadedClips = FALSE;

/*static*/ void RA3Weapon::ra3SetScenarioLoadedClips(Bool on)
{
	s_ra3ScenarioLoadedClips = on;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E203 12-07, the 12-07 order's 8c, the draws' timing: WEAPON_DRAW_ENTER, RELOAD_STOPS, TOGGLE_FIRE_CUT;
	TOGGLE_BIRTH_RELOAD's "loadclips" test) see Weapon.h */
//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3Weapon::ra3ScenarioLoadedClipsOn()
{
	return s_ra3ScenarioLoadedClips;
}

/*static*/ Bool RA3Weapon::ra3DrawEnterOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_WEAPON_DRAW_ENTER_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/*static*/ Bool RA3Weapon::ra3ReloadStopsOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_RELOAD_STOPS_OLD");
	return ra3DrawEnterOn() && !(v != nullptr && v[0] == '1');
}

/*static*/ Bool RA3Weapon::ra3ToggleFireCutOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_TOGGLE_FIRE_CUT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E203) CSE_RA3_DRAW_ENTER_LOG=1: [drawenter] lines (prints only)
static Bool ra3DrawEnterLog()
{
	static const Bool on = getenv("CSE_RA3_DRAW_ENTER_LOG") != nullptr && getenv("CSE_RA3_DRAW_ENTER_LOG")[0] == '1';
	return on;
}

/// ENTER_SLOTS (7AD200, E1: every weapon of every slot goes through its states): how many of a weapon set's weapons do. Before (=1, and Command &
/// Conquer 3's): its first three; the fourth on (the Multigunner IFV's, a Hammer Tank's stolen one) had no CoolDown and, their clip empty, no Reload
static Int steppedWeapons()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ENTER_SLOTS_OLD");
	return (Sage::isRedAlert3Family() || Sage::sage2PathsOn()) && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1') ? RA3_WEAPONSLOT_COUNT : WEAPONSLOT_COUNT;
}

/*static*/ UnsignedInt RA3Weapon::ra3EnterPending(const Object *owner)
{
	if (owner == nullptr || !ra3DrawEnterOn())
		return 0;
	UnsignedInt soonest = 0;
	const Int weapons = steppedWeapons();
	for (Int k = 0; k < weapons; ++k)
		if (const RA3Weapon *w = RA3Weapon::of(owner->getWeaponInWeaponSlot((WeaponSlotType)k)))
			if (w->m_ra3EnterDue != 0 && (soonest == 0 || w->m_ra3EnterDue < soonest))
				soonest = w->m_ra3EnterDue;
	// CustomSageEngine (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28, E2 + E3) and its parked weapons'
	if (ra3ParkedStepOn())
	{
		const UnsignedInt ra3Parked = RA3WeaponSet::of(owner).ra3ParkedEnterPending();
		if (ra3Parked != 0 && (soonest == 0 || ra3Parked < soonest))
			soonest = ra3Parked;
	}
	return soonest;
}

/*static*/ void RA3Weapon::ra3EnterStep(Object *owner)
{
	if (owner == nullptr || !ra3DrawEnterOn())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Int weapons = steppedWeapons();
	for (Int k = 0; k < weapons; ++k)
		if (RA3Weapon *w = RA3Weapon::of(owner->getWeaponInWeaponSlot((WeaponSlotType)k)))
			if (w->m_ra3EnterDue != 0 && now >= w->m_ra3EnterDue && RA3WeaponSet::of(owner).ra3StepTakes(k))
				w->ra3EnterAfterFire(owner);
	// CustomSageEngine (rules 4, E268 12-16, PARKED_STEP: R52TB-28) the parked ones after the slots' (WeaponSet::ra3ParkedStep)
	if (ra3ParkedStepOn())
		RA3WeaponSet::of(owner).ra3ParkedStep(owner);
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28 = R52-46, r52_result_TB-cont 10) Weapon.h
static Bool s_ra3ParkedEntering = FALSE;

/*static*/ Bool RA3Weapon::ra3ParkedStepOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PARKED_STEP_OLD");
	return ra3WeaponCacheOn() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool RA3Weapon::ra3AbilityPostTargetExactOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ABILITY_POST_TARGET_EXACT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

UnsignedInt RA3Weapon::ra3ParkedReadyDueFrame() const
{
	if (!ra3AbilityPostTargetExactOn() || !ra3ParkedStepOn() || !ra3MagnetMarkWeaponOn())
		return 0;
	if (m_ra3MarkTo == INVALID_ID || m_ra3EnterDue != 0 || m_whenWeCanFireAgain <= m_ra3MarkFrame)
		return 0;
	return m_whenWeCanFireAgain;
}

/*static*/ void RA3Weapon::ra3ParkedEnter(RA3Weapon *w, const Object *owner)
{
	if (w == nullptr || owner == nullptr)
		return;
	s_ra3ParkedEntering = TRUE;
	w->ra3EnterAfterFire(owner);
	s_ra3ParkedEntering = FALSE;
}

void RA3Weapon::ra3ParkedReadyMark(const Object *owner)
{
	if (owner == nullptr || m_ra3MarkTo == INVALID_ID || !ra3MagnetMarkWeaponOn() || RA3MagneticEffectUpdate::ra3AskedWhenReady())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_ra3EnterDue != 0 || m_whenWeCanFireAgain <= m_ra3MarkFrame || m_whenWeCanFireAgain > now || now < m_whenPreAttackFinished)
		return;
	const Bool keep = RA3WeaponStatuses::isOn(owner, "MAGNETIZED");
	if (getenv("CSE_RA3_MAGNET_STICKY_LOG") != nullptr && getenv("CSE_RA3_MAGNET_STICKY_LOG")[0] == '1')
		fprintf(stderr, "[magnetsticky] f%u %u %s %s: parked, Ready entered at f%u (marked f%u -> %u): %s\n", now, (unsigned)owner->getID(),
			owner->getTemplate()->getName().str(), getName().str(), m_whenWeCanFireAgain, m_ra3MarkFrame, (unsigned)m_ra3MarkTo,
			keep ? "kept (MAGNETIZED)" : "let go");
	if (!keep)
		ra3MarkSet(INVALID_ID, 0);
	else if (ra3AbilityPostTargetExactOn())
		m_ra3MarkFrame = m_whenWeCanFireAgain;
}

/// REQUEST_ONLY (742510, 7AD200; E1): the request of the update before, which its slot gives only a weapon that passes all of 759DF0. Before (=1, and
/// where the slots beside the current weapon's note none: CSE_RA3_EVERY_SLOT_OLD=1): its turret's target, or its unit's attack, too
static Bool requestOnlyOn(const Object *owner)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_REQUEST_ONLY_OLD");
	return owner != nullptr && RA3WeaponSet::of(owner).ra3SlotsAsk() && !(old != nullptr && old[0] == '1');
}

Bool RA3Weapon::ra3RequestHeld(const Object *owner) const
{
	if (s_ra3ParkedEntering)	// (rules 4, E268 12-16, PARKED_STEP: a parked weapon's Fire end, Weapon::ra3ParkedEnter)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_ra3RequestFrame != 0 && m_ra3RequestFrame + 1 >= now)
		return TRUE;
	if (requestOnlyOn(owner))
		return FALSE;
	AIUpdateInterface *ai = owner != nullptr ? const_cast<Object *>(owner)->getAI() : nullptr;
	if (ai == nullptr)
		return FALSE;
	// CustomSageEngine (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": DROP / SCAN; 742510's +0x60, E1) a slot with its own
	// slot turret is asked to fire while that turret holds a target (717480 gives each slot's turret the target, R52TB-2; the first
	// turret may hold none now: given up, or the unit idle and the slot's own look). Before: the first turret's target, so a
	// RELOAD_WHEN_ATTACK_STOPS clip (the Shogun's) reloaded after one shot. (Red Alert 3 is through above, by the request alone: REQUEST_ONLY)
	// CSE_RA3_SLOT_TURRET_DROP_OLD=1 and CSE_RA3_SLOT_TURRET_SCAN_OLD=1 both: as before
	if (RA3AIUpdateInterface::fromAI(ai) != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3HasSlotTurretFor(m_wslot) && (RA3TurretAI::ra3DropOn() || RA3TurretAI::ra3ScanOn()))
	{
		const RA3TurretAI *ra3St = RA3AIUpdateInterface::fromAI(ai)->ra3SlotTurretFor(m_wslot);
		return ra3St != nullptr && ra3St->ra3HoldsTarget();
	}
	const WhichTurretType t = ai->getWhichTurretForWeaponSlot(m_wslot, nullptr);
	if (t != TURRET_INVALID)
	{
		const Object *tt = ai->getTurretTargetObject(t, FALSE);
		return tt != nullptr && !tt->isEffectivelyDead();
	}
	return owner->getCurrentWeapon() != this && owner->testStatus(OBJECT_STATUS_IS_ATTACKING);
}

void RA3Weapon::ra3EnterAfterFire(const Object *owner)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	m_ra3EnterDue = 0;
	WeaponBonus bonus;
	computeBonus(owner, 0, bonus);
	// CustomSageEngine (rules 4, E222 12-12, 10'-b R47B-17) 75A4C0's POST_FIRE / 75A540's PER_CLIP, before the next state's draw.
	// CSE_RA3_REACQUIRE_ORDER_OLD=1: nothing (after the shot, as before)
	ra3ReacquireAtFireEnd(owner);
	const char *what = "CoolDown";
	if (m_ammoInClip <= 0)
	{
		// 742510 -> 4 OutOfAmmo (75A540) -> with AutoReloadsClip 5 the Reload (7BDF60: its draw now, from now)
		if (ra3Template()->getAutoReloadsClip())
		{
			reloadWithBonus(owner, bonus, FALSE);
			what = "Reload";
		}
		else
		{
			m_status = OUT_OF_AMMO;
			m_whenWeCanFireAgain = 0x7fffffff;
			what = "OutOfAmmo";
		}
	}
	else if (m_maxShotCount <= 0 && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SHOTS_SPENT_OLD")))
	{
		// 742510 with +36 at 0 (E1): the shots its order gave it are fired: the request is dropped, 0 Ready, and no CoolDown is drawn.
		// CSE_RA3_SHOTS_SPENT_OLD=1: the CoolDown as after any shot
		m_ra3RequestFrame = 0;
		m_ra3RequestBefore = 0;
		m_status = READY_TO_FIRE;
		m_whenWeCanFireAgain = now;
		what = "Ready (its shots are fired)";
	}
	else if (ra3ReloadStopsOn() && !ra3RequestHeld(owner))
	{
		// 742510: rounds left, no request: RELOAD_WHEN_ATTACK_STOPS -> 5 the Reload (7BDF60 enters none with no clip), else 0 Ready
		if (ra3Template()->isRA3ReloadWhenAttackStops() && ra3Template()->getClipSize() > 0 && (Sage::isRedAlert3Family() || ra3Template()->getAutoReloadsClip()))
		{
			reloadWithBonus(owner, bonus, FALSE);
			what = "Reload (the attack stopped)";
		}
		else
		{
			m_status = READY_TO_FIRE;
			m_whenWeCanFireAgain = now;
			what = "Ready (the attack stopped)";
			if (owner->isReloadTimeShared())
				for (Int wt = 0; wt < WEAPONSLOT_COUNT; wt++)
					if (RA3Weapon *weapon = RA3Weapon::of(owner->getWeaponInWeaponSlot((WeaponSlotType)wt)))
					{
						weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
						weapon->setStatus(READY_TO_FIRE);
						weapon->ra3Enter();
					}
		}
	}
	else
	{
		// 742510 -> 3 the CoolDown (7136A0: its draw now, from now)
		const Int delay = ra3Template()->hasRA3Times()
			? ra3Template()->getRA3Frames(RA3WeaponTemplate::RA3_TIME_COOLDOWN, bonus.getField(WeaponBonus::RATE_OF_FIRE))
			: ra3Template()->getDelayBetweenShots(bonus);
		m_status = BETWEEN_FIRING_SHOTS;
		m_whenLastReloadStarted = now;
		m_whenWeCanFireAgain = now + delay;
		if (owner->isReloadTimeShared())
			for (Int wt = 0; wt < WEAPONSLOT_COUNT; wt++)
				if (RA3Weapon *weapon = RA3Weapon::of(owner->getWeaponInWeaponSlot((WeaponSlotType)wt)))
				{
					weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
					weapon->setStatus(BETWEEN_FIRING_SHOTS);
					weapon->ra3Enter();
				}
	}
	ra3Enter();
	if (ra3DrawEnterLog())
		fprintf(stderr, "[drawenter] f%u %u %s %s: the Fire over, %s: next shot %u (rounds %d)\n", now, (unsigned)owner->getID(),
			owner->getTemplate()->getName().str(), getName().str(), what, m_whenWeCanFireAgain, (int)m_ammoInClip);
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3Weapon::ra3InstantClipOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_INSTANT_CLIP_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3Weapon::ra3ToggleReloadOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TOGGLE_RELOAD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 BIRTH_RELOAD_ALL: R51-02 = R51A-8, E2 + E3): Weapon.h
/*static*/ Bool RA3Weapon::ra3BirthReloadAllOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_BIRTH_RELOAD_ALL_OLD");
	return ra3InstantClipOn() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool RA3Weapon::ra3BirthReloads(const RA3WeaponTemplate *t, const Object *obj)
{
	// (TEST-ONLY: a scenario's "loadclips", ra3SetScenarioLoadedClips: its units ready from their making, as before)
	if (t == nullptr || obj == nullptr || s_ra3ScenarioLoadedClips || !ra3InstantClipOn() ||
		CustomSageRules::ruleSetOf(obj) != CustomSageRules::RULESET_RA3 || t->isRA3InstantLoadClip() || t->getClipSize() <= 0)
		return FALSE;
	// (725830 reads neither AutoReloadsClip nor the aircraft, E2) CSE_RA3_BIRTH_RELOAD_ALL_OLD=1: as it was before that was read (a weapon
	// not reloading by itself, NONE / RETURN_TO_BASE, and an aircraft's full and ready at once, for our aircraft went home for a weapon
	// reloading: getRemainingAmmo 0; ra3ReadsClipRounds now)
	if (ra3BirthReloadAllOn())
		return TRUE;
	return t->getAutoReloadsClip() && !obj->isKindOf(KINDOF_AIRCRAFT);
}

/*static*/ Bool RA3Weapon::ra3ReadsClipRounds(const Object *owner)
{
	return owner != nullptr && ra3BirthReloadAllOn() && CustomSageRules::ruleSetOf(owner) == CustomSageRules::RULESET_RA3;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 SYNC_AMMO: R51-82 = R51E-14 / -15, 75A210 75A2D3-75A357, E2): Weapon.h
/*static*/ Bool RA3Weapon::ra3SyncAmmoOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SYNC_AMMO_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void RA3Weapon::ra3SyncAmmoFrom(const Object *owner, const RA3Weapon &before)
{
	const Int clip = ra3Template()->getClipSize();
	if (clip <= 0)
		return;    // (no clip: 75A210 divides by it; the data's two have 9 and 3)
	// (75A2D3-75A350: fild the old +0x1C, fdivr by the new clip +0x70, clamped to [0, 1], mulss, cvttss2si: min(before's, clip) for every
	// count, checked in single precision, E2; written when it differs, 75A350)
	const UnsignedInt n = before.m_ammoInClip < (UnsignedInt)clip ? before.m_ammoInClip : (UnsignedInt)clip;
	static const Bool s_log = getenv("CSE_RA3_WEAPON_CACHE_LOG") != nullptr && getenv("CSE_RA3_WEAPON_CACHE_LOG")[0] == '1';
	if (s_log && owner != nullptr)
		fprintf(stderr, "[wcache] f%u %u %s: synced %s from %s: rounds %u -> %u (clip %d)\n", TheGameLogic->getFrame(), (unsigned)owner->getID(),
			owner->getTemplate()->getName().str(), getName().str(), before.getName().str(), m_ammoInClip, n, clip);
	if (n != m_ammoInClip)
		ra3RoundsNow( n );    // (0: out of ammo once its timer is over, getStatus; a RETURN_TO_BASE one rearms at its pad)
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 WEAPON_CACHE: R47B-14, E1 + E2): Weapon.h
/*static*/ Bool RA3Weapon::ra3WeaponCacheOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WEAPON_CACHE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/*static*/ Bool RA3Weapon::ra3WeaponCacheFor(const Object *obj)
{
	return obj != nullptr && ra3WeaponCacheOn() && CustomSageRules::ruleSetOf(obj) == CustomSageRules::RULESET_RA3;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 MAGNET_MARK_WEAPON: R51-72, E2): Weapon.h
/*static*/ Bool RA3Weapon::ra3MagnetMarkWeaponOn()
{
	if (!RA3MagneticEffectUpdate::ra3StickyOn())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MAGNET_MARK_WEAPON_OLD");
	return !(old != nullptr && old[0] == '1');
}

void RA3Weapon::ra3XferMark(Xfer *xfer)
{
	xfer->xferObjectID(&m_ra3MarkTo);
	xfer->xferUnsignedInt(&m_ra3MarkFrame);
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 INTERLEAVE_PICK_AFTER: R51-82 = R51E-13, E2): Weapon.h
/*static*/ Bool RA3Weapon::ra3InterleavePickAfterOn()
{
	if (!ra3InterleavePickOn())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_INTERLEAVE_PICK_AFTER_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E145 12-04, the weapon package one: WPN-3) a new weapon: claude_docs/wpnpkg_1204.md, Weapon.h
void RA3Weapon::ra3StartNew(const Object *sourceObj)
{
	// CustomSageEngine (rules 4, E253 12-14, the fourth cycle's no. 3 BIRTH_RELOAD_ALL: R51-02 = R51A-8, 742470 -> 725830 -> 7BDF60, E2 + E3) whether it
	// enters its Reload now: Weapon::ra3BirthReloads (with BIRTH_RELOAD_ALL on a RETURN_TO_BASE / NONE weapon and an aircraft's too: the
	// before that was read those were full)
	// (TEST-ONLY: a scenario's "loadclips", ra3SetScenarioLoadedClips: its units ready from their making, as before)
	if (!ra3BirthReloads(ra3Template(), sourceObj))
	{
		loadAmmoNow(sourceObj);
		return;
	}
	m_ammoInClip = 0;	// (6FE7FD: the clip's +0x1C 0)
	reloadAmmo(sourceObj);	// (742470 -> 725830: ClipSize > 0, the clip not full -> state 5, its reload from now)
	// (then 7BDF60 fills the clip at once, 7BE04E-7BE074, and it is ready R frames later: reloadWithBonus; R51A-8, E2)
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E145 12-04, the weapon package one: BHR-1) its unit's toggle switched: claude_docs/wpnpkg_1204.md, Weapon.h
void RA3Weapon::ra3ToggleReload(const Object *sourceObj)
{
	if (ra3Template()->isRA3InstantLoadClip())
	{
		// (7A8420: the clip full, its machine not touched: one reloading goes on with it)
		if (getStatus() != RELOADING_CLIP)
		{
			m_ammoInClip = ra3Template()->getClipSize() > 0 ? ra3Template()->getClipSize() : 0x7fffffff;
			if (m_whenWeCanFireAgain == 0x7fffffff)
				m_whenWeCanFireAgain = TheGameLogic->getFrame();	// (out of ammo: ready again)
			ra3RoundsNow( m_ammoInClip );
		}
		return;
	}
	// (7A8420, 725830; E1) no clip, no reload; one that does not reload by itself is reloaded all the same. (No unit of the data with such a weapon
	// has a toggle.) CSE_RA3_TOGGLE_RELOAD_NONE_OLD=1, Command & Conquer 3's and Uprising's: it is not
	const char *noneOld = CSE_LOGIC_ENV("CSE_RA3_TOGGLE_RELOAD_NONE_OLD");
	const Bool selfOnly = !Sage::isRedAlert3Family() || ra3Template()->isRA3FromUprising() || (noneOld != nullptr && noneOld[0] == '1');
	if (ra3Template()->getClipSize() <= 0 || (selfOnly && !ra3Template()->getAutoReloadsClip()))
		return;
	// CustomSageEngine (rules 4, E203 12-07, 8c TOGGLE_FIRE_CUT: R47T-19 / R47T-17, E3: the Fire left after 3 / 7 / 1 frames, 989 f4044 / f4842 /
	// f5004; 75A4C0 takes 14 off as the Fire is left, 7424D0 as the PreFire is, E1) the switch leaves the state it is in now: a Fire under
	// way ends this frame and the owner's IS_FIRING_WEAPON is off now (RA3AIUpdateInterface::ra3EndPreFireFiring; a PreFire's, put on with
	// PREFIRE_STATUS, too). Its own weapon set's weapon. CSE_RA3_TOGGLE_FIRE_CUT_OLD=1: 14 kept to its deadline, as before
	if (ra3ToggleFireCutOn() && sourceObj != nullptr && sourceObj->getWeaponInWeaponSlot(m_wslot) == this)
	{
		const UnsignedInt ra3Now = TheGameLogic->getFrame();
		if (ra3Now < m_ra3FireUntil || ra3Now < m_whenPreAttackFinished)
		{
			if (ra3DrawEnterLog())
				fprintf(stderr, "[drawenter] f%u %u %s %s: the toggle cuts its %s (it ended at %u)\n", ra3Now, (unsigned)sourceObj->getID(),
					sourceObj->getTemplate()->getName().str(), getName().str(), ra3Now < m_ra3FireUntil ? "Fire" : "PreFire",
					ra3Now < m_ra3FireUntil ? m_ra3FireUntil : m_whenPreAttackFinished);
			if (ra3Now < m_ra3FireUntil)
				m_ra3FireUntil = ra3Now;
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
				ai->ra3EndPreFireFiring( m_wslot );
		}
	}
	// (6DC0A0 -> 609B20: the state it is in left for the reload: its aiming cut short)
	if (TheGameLogic->getFrame() < m_whenPreAttackFinished)
	{
		m_whenPreAttackFinished = 0;
		clearRA3Aim();
	}
	m_ammoInClip = 0;	// (7A8420: 0, then 725830: its Reload entered there)
	reloadAmmo(sourceObj);
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3Weapon::ra3PadRoundsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PAD_ROUNDS_OLD");
	return ra3MachineOn() && !(old != nullptr && old[0] == '1');
}

/** 7256D0 (E1), an aircraft at its pad: whole rounds, never fewer than it has; one that was out of them has some to fire now, and what else it waits
	* for goes on. (1.12 also plays SingleAmmoReloadedNotFullSound or ClipReloadedSound here, 6FE8E0: their only two lines in Red Alert 3's data are
	* commented out) */
void RA3Weapon::ra3LoadTo( Real share )
{
	const Int rounds = REAL_TO_INT_FLOOR( ra3Template()->getClipSize() * share );
	if (rounds <= (Int)m_ammoInClip)
		return;
	if (getStatus() == OUT_OF_AMMO)
		m_whenWeCanFireAgain = TheGameLogic->getFrame();
	ra3RoundsNow( rounds );
}

//-------------------------------------------------------------------------------------------------
void RA3Weapon::setClipPercentFull(Real percent, Bool allowReduction)
{
	if (ra3Template()->getClipSize() == 0)
		return;

	Int ammo = REAL_TO_INT_FLOOR(ra3Template()->getClipSize() * percent);
	if (ammo > m_ammoInClip || (allowReduction && ammo < m_ammoInClip))
	{
		m_ra3EnterDue = 0;	// (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: its times set now; 0 already with CSE_RA3_WEAPON_DRAW_ENTER_OLD=1)
		m_ammoInClip = ammo;
		m_status = m_ammoInClip ? OUT_OF_AMMO : READY_TO_FIRE;
		//CRCDEBUG_LOG(("Weapon::setClipPercentFull() just set m_status to %d (ammo in clip is %d)", m_status, m_ammoInClip));
		m_whenLastReloadStarted = TheGameLogic->getFrame();
		m_whenWeCanFireAgain = m_whenLastReloadStarted;
		//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d in Weapon::setClipPercentFull", m_whenWeCanFireAgain));
		ra3Enter();
	}
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, result-A package 2 A; R40A-2 / R41B-1) a HoldDuringReload weapon's reload freezes its unit.
/// CSE_RA3_HOLD_RELOAD_OLD=1: not, as before
static Bool ra3HoldReloadOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !( CSE_LOGIC_ENV("CSE_RA3_HOLD_RELOAD_OLD") && CSE_LOGIC_ENV("CSE_RA3_HOLD_RELOAD_OLD")[0] == '1' );
}

/// CustomSageEngine (rules 4, result-A package 2 B; R40A-4 / R41B-2) a FORCE_EMPTY_ENTIRE_CLIP weapon's shot makes its unit busy for
/// its Fire. CSE_RA3_EMPTY_CLIP_HOLD_OLD=1: not, as before
static Bool ra3EmptyClipHoldOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !( CSE_LOGIC_ENV("CSE_RA3_EMPTY_CLIP_HOLD_OLD") && CSE_LOGIC_ENV("CSE_RA3_EMPTY_CLIP_HOLD_OLD")[0] == '1' );
}

/// CustomSageEngine (rules 4, E103 11-30, the ability leftovers package AP2-3; R42A-10) every clip's reload with R > 0 frames puts status
/// 15 IS_RELOADING_WEAPON on its unit. CSE_RA3_RELOAD15_ALL_OLD=1: only a HoldDuringReload weapon's, as before
static Bool ra3Reload15AllOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !( CSE_LOGIC_ENV("CSE_RA3_RELOAD15_ALL_OLD") && CSE_LOGIC_ENV("CSE_RA3_RELOAD15_ALL_OLD")[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
void RA3Weapon::reloadWithBonus(const Object *sourceObj, const WeaponBonus& bonus, Bool loadInstantly)
{
	// CustomSageEngine (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER) a reload now (a toggle's, a rearm, its own at its Fire's end): no state left to
	// enter later. 0 already with CSE_RA3_WEAPON_DRAW_ENTER_OLD=1
	m_ra3EnterDue = 0;
	if (ra3Template()->getClipSize() > 0 &&
			m_ammoInClip == ra3Template()->getClipSize() &&
			!sourceObj->isReloadTimeShared())
		return;	// don't restart our reload delay.

	// (7BDF60, E1) event 17 as a clip's Reload is entered, before its time is drawn; a toggle's enters it anew, so the one under way is left first. Its own
	// weapon set's weapons alone: one made for a shot has no states
	if (!loadInstantly && !m_ra3Temp && ra3Template()->getClipSize() > 0 && Sage::isRedAlert3Family() && ra3MachineOn())
	{
		if (m_ra3ReloadsFor != INVALID_ID)
			clipFull();
		RA3ObjectScripts::clipEvent( const_cast<Object *>(sourceObj), FALSE );
		m_ra3ReloadsFor = sourceObj->getID();
	}

	m_ammoInClip = ra3Template()->getClipSize();
	if (m_ammoInClip <= 0)
		m_ammoInClip = 0x7fffffff;	// 0 == unlimited (or effectively so)

	m_status = RELOADING_CLIP;
	Real reloadTime = loadInstantly ? 0 : ra3Template()->getClipReloadTimeForReload(bonus);
	if (!loadInstantly)
		reloadTime += m_ra3FiringBeforeReload;	// CustomSageEngine (S3-2): 0 but after a Red Alert 3 weapon's last shot of a clip
	m_whenLastReloadStarted = TheGameLogic->getFrame();
	m_whenWeCanFireAgain = m_whenLastReloadStarted + reloadTime;
	ra3Enter();
	//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d in Weapon::reloadWithBonus 1", m_whenWeCanFireAgain));
	// CustomSageEngine (rules 4, result-A package 2 A; R40A-2 / R41B-1: 7BDF60 WeaponReloadState's entry, pg28.c, E1; masks41 7BE0BF /
	// 7425BB, E2) the original's Reload begins when the shot's Fire (its FiringDuration) is over: with R > 0 reload frames a
	// HoldDuringReload weapon (the template's +297: the dog's maul, the terror drone's leap) disables its unit TEMPORARILY_BUSY
	// (8) till then + R, and status 15 IS_RELOADING_WEAPON is on till the Reload's exit (742590). Ours: its unit frozen
	// (ra3StartFreezeFrom: no AI update, commands kept, the kept one run at the end) from the Fire's end to the reload's,
	// status 15 meanwhile (every other weapon's: RELOAD15_ALL below). Only
	// its unit's own weapon (its slot's): not the temporary one of a projectile's detonation (WeaponStore::
	// handleProjectileDetonation: the dog's landing fires its maul again)
	if (!loadInstantly && ra3Template()->isRA3HoldDuringReload() && ra3HoldReloadOn() && sourceObj->getWeaponInWeaponSlot(m_wslot) == this)
	{
		const UnsignedInt ra3From = m_whenLastReloadStarted + (UnsignedInt)m_ra3FiringBeforeReload;
		if (m_whenWeCanFireAgain > ra3From)
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
				ai->ra3StartFreezeFrom(ra3From, m_whenWeCanFireAgain);
	}

	// CustomSageEngine (rules 4, E103 11-30, the ability leftovers package AP2-3; R42A-10: 7BDF60, WeaponReloadState's entry, pg28.c, E1:
	// ClipSize > 0, the clip not full, R = the reload's frames (the rate of fire in) not 0 -> the owner's status 15
	// IS_RELOADING_WEAPON on; 742590, its exit, reacq34.c, E1: 15 off, whatever other weapon still reloads) each reload of a clip
	// with R > 0 frames of its unit's own weapon (not a detonation's temporary one) puts 15 on from the shot's Fire's end (the
	// Reload's start) till the reload's end, off then (RA3WeaponStatuses::setTimedStatus). A HoldDuringReload weapon's of a unit
	// with an AI as before (above: its frozen time, 15 with it). (742590's event 18: clipFull.)
	// CSE_RA3_RELOAD15_ALL_OLD=1: not
	if (!loadInstantly && ra3Template()->getClipSize() > 0 && ra3Reload15AllOn() && sourceObj->getWeaponInWeaponSlot(m_wslot) == this &&
	    !(ra3Template()->isRA3HoldDuringReload() && ra3HoldReloadOn() && sourceObj->getAI() != nullptr))
	{
		static const Int ra3Reloading15 = RA3WeaponStatuses::statusIndex("IS_RELOADING_WEAPON");
		const UnsignedInt ra3From = m_whenLastReloadStarted + (UnsignedInt)m_ra3FiringBeforeReload;
		if (ra3Reloading15 >= 0 && m_whenWeCanFireAgain > ra3From)
			RA3WeaponStatuses::setTimedStatus(const_cast<Object *>(sourceObj), ra3Reloading15, ra3From, m_whenWeCanFireAgain);
	}

			// if we are sharing reload times
			// go through other weapons in weapon set
			// set their m_whenWeCanFireAgain to this guy's delay
			// set their m_status to this guy's status
	if (sourceObj->isReloadTimeShared())
	{
		for (Int wt = 0; wt<WEAPONSLOT_COUNT; wt++)
		{
			RA3Weapon *weapon = RA3Weapon::of(sourceObj->getWeaponInWeaponSlot((WeaponSlotType)wt));
			if (weapon)
			{
				weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
				//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d in Weapon::reloadWithBonus 2", m_whenWeCanFireAgain));
				weapon->setStatus(RELOADING_CLIP);
				weapon->ra3Enter();
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Weapon::onWeaponBonusChange(const Object *source)
{
	// CustomSageEngine (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: 6F8FE0 reads the rate of fire as each state is entered, E1 + E2) a Fire under
	// way: its next state's draw takes the rate then; nothing set now. Never with CSE_RA3_WEAPON_DRAW_ENTER_OLD=1 (0)
	if (m_ra3EnterDue != 0)
		return;
	// ROF_CHANGE: nor a CoolDown or a Reload under way: its length is drawn at the rate it is entered at (7136A0, 7BDF60) and only waited for
	// then (6DC1F0, 6DC270; E1). Before (=1, and a weapon without Red Alert 3's times): begun again at the new rate, its shortest
	const char *rofOld = CSE_LOGIC_ENV("CSE_RA3_ROF_CHANGE_OLD");
	if (ra3Template()->hasRA3Times() && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(rofOld != nullptr && rofOld[0] == '1'))
		return;

	WeaponBonus bonus;
	computeBonus(source, 0, bonus); // The middle arg is for projectiles to inherit damage bonus from launcher

	Int newDelay;
	Bool needUpdate = FALSE;

	// CustomSageEngine (S3-2): Red Alert 3's times: the shortest Reload or CoolDown (no random number, as Zero Hour's)
	const Real rof = bonus.getField(WeaponBonus::RATE_OF_FIRE);
	if( getStatus() == RELOADING_CLIP )
	{
		newDelay = ra3Template()->hasRA3Times() ? ra3Template()->getRA3Frames(RA3WeaponTemplate::RA3_TIME_RELOAD, rof, TRUE)
			: ra3Template()->getClipReloadTime(bonus);
		needUpdate = TRUE;
	}
	else if( getStatus() == BETWEEN_FIRING_SHOTS )
	{
		newDelay = ra3Template()->hasRA3Times() ? ra3Template()->getRA3Frames(RA3WeaponTemplate::RA3_TIME_COOLDOWN, rof, TRUE)
			: ra3Template()->getDelayBetweenShots(bonus);
		needUpdate = TRUE;
	}

	if( needUpdate )
	{
		m_whenLastReloadStarted = TheGameLogic->getFrame();
		m_whenWeCanFireAgain = m_whenLastReloadStarted + newDelay;
		ra3Enter();

		if (source->isReloadTimeShared())
		{
			for (Int wt = 0; wt<WEAPONSLOT_COUNT; wt++)
			{
				RA3Weapon *weapon = RA3Weapon::of(source->getWeaponInWeaponSlot((WeaponSlotType)wt));
				if (weapon)
				{
					weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
					weapon->setStatus(RELOADING_CLIP);
					weapon->ra3Enter();
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// 727E90: asked for by 786C80, for what flies only. TRUE: it is there already
static Bool ra3ApproachPoint(const RA3Weapon *weapon, const Object *source, const Object *target, const Coord3D *pos, Real angleOffset, Coord3D &out)
{
	const Coord3D me = *source->getPosition();
	const Coord3D it = target ? *target->getPosition() : *pos;
	const GeometryInfo &myGeom = source->getGeometryInfo();

	// from it to me on the map, less both radii
	Coord3D dir;
	dir.x = me.x - it.x;
	dir.y = me.y - it.y;
	dir.z = 0.0f;
	const Real radii = myGeom.getBoundingCircleRadius() + (target ? target->getGeometryInfo().getBoundingCircleRadius() : 0.0f);
	const Real apart = sqrtf(dir.x * dir.x + dir.y * dir.y);
	const Real less = radii < apart ? (apart - radii) / apart : 0.0f;
	dir.x *= less;
	dir.y *= less;
	const Real dist = sqrtf(dir.x * dir.x + dir.y * dir.y);

	auto turn = [&dir, angleOffset]()
	{
		if (angleOffset != 0.0f)
		{
			const Real angle = DETMATH_atan2(dir.y, dir.x) + angleOffset;
			dir.x = (Real)Cos(angle);
			dir.y = (Real)Sin(angle);
		}
	};

	const Real minRange = weapon->ra3Template()->getMinimumAttackRange();
	if (minRange > 20.0f && minRange > dist)
	{
		// too near: to halfway between its nearest and its farthest, on the far side when that is ahead
		dir.x = me.x - it.x;
		dir.y = me.y - it.y;
		dir.z = me.z - it.z;
		dir.normalize();
		if (source->isAboveTerrain())
		{
			Real off = source->getOrientation() - DETMATH_atan2(-dir.y, -dir.x);
			if (off > 2 * PI)
				off -= 2 * PI;
			if (off < -2 * PI)
				off += 2 * PI;
			if (fabs(off) < PI / 2)
			{
				dir.x = -dir.x;
				dir.y = -dir.y;
				dir.z = -dir.z;
			}
		}
		turn();
		Real range = (weapon->getRA3Reach(source, it.z - me.z) + minRange) * 0.5f;
		for (Int i = 0; i < 10; ++i)
		{
			if (target)
				range += target->getGeometryInfo().getBoundingSphereRadius();
			range += myGeom.getBoundingSphereRadius();
			const Real most = weapon->getRA3Reach(source, -(dir.z * range));
			if (range <= most)
				break;
			range = most;
		}
		out.x = dir.x * range + it.x;
		out.y = dir.y * range + it.y;
		out.z = dir.z * range + it.z;
		Region3D extent;
		TheTerrainLogic->getExtent(&extent);
		if (extent.lo.x + 20.0f > out.x)
			out.x = extent.lo.x + 20.0f;
		if (extent.lo.y + 20.0f > out.y)
			out.y = extent.lo.y + 20.0f;
		if (out.x > extent.hi.x - 20.0f)
			out.x = extent.hi.x - 20.0f;
		if (out.y > extent.hi.y - 20.0f)
			out.y = extent.hi.y - 20.0f;
		return FALSE;
	}
	if (dist < 0.001f)
	{
		out = me;
		return TRUE;
	}
	if (weapon->ra3Template()->isRA3ContactWeapon())
	{
		out = it;
		return FALSE;
	}
	dir.x *= 1.0f / dist;
	dir.y *= 1.0f / dist;
	turn();
	const Real range = weapon->getRA3Reach(source, it.z - me.z) * 0.9f;
	out.x = dir.x * range + it.x;
	out.y = dir.y * range + it.y;
	out.z = it.z;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Weapon::computeApproachTarget(const Object *source, const Object *target, const Coord3D *pos, Real angleOffset, Coord3D& approachTargetPos) const
{
	const char *approachOld = CSE_LOGIC_ENV("CSE_RA3_APPROACH_POINT_OLD");
	if ((target || pos) && Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && ra3RangeRules() && !(approachOld != nullptr && approachOld[0] == '1'))
	{
		Coord3D at;
		const Bool there = ra3ApproachPoint(this, source, target, pos, angleOffset, at);
		// (786C80: 6D9430, then 690F20 with the target and the weapon)
		if (source->getAI() && source->getAI()->isAircraftThatAdjustsDestination())
		{
			if (RA3Pathfinder::ra3AirAttackSpotOn())
				RA3Pathfinder::get()->ra3AdjustAttackSpot(const_cast<Object *>(source), this, target, &at);
			else
				TheAI->pathfinder()->adjustTargetDestination(source, target, pos, this, &at);
		}
		approachTargetPos = at;
		return there;
	}

	// compute unit direction vector from us to our victim
	const Coord3D *targetPos;
	Coord3D dir;
	if (target)
	{
		targetPos = target->getPosition();
		ThePartitionManager->getVectorTo( target, source, ATTACK_RANGE_CALC_TYPE, dir );
	}
	else if (pos)
	{
		targetPos = pos;
		ThePartitionManager->getVectorTo( source, pos, ATTACK_RANGE_CALC_TYPE, dir );
		// Flip the vector to get from source to pos.
		dir.x = -dir.x;
		dir.y = -dir.y;
		dir.z = -dir.z;
	}
	else
	{
		DEBUG_CRASH(("error"));
		approachTargetPos.zero();
		return false;
	}

	Real dist = dir.length();
	Real minAttackRange = ra3Template()->getMinimumAttackRange();
	if (minAttackRange > PATHFIND_CELL_SIZE_F && dist < minAttackRange)
	{
		// We aret too close, so move away from the target.
		DEBUG_ASSERTCRASH((minAttackRange<0.9f*getAttackRange(source)), ("Min attack range is too near attack range."));
		// Recompute dir, cause if the bounding spheres touch, it will be 0.
		Coord3D srcPos = *source->getPosition();
		dir.x = srcPos.x-targetPos->x;
		dir.y = srcPos.y-targetPos->y;
#ifdef ATTACK_RANGE_IS_2D
		dir.z = 0.0f;
#else
		dir.z = srcPos.z-targetPos->z;
#endif
		dir.normalize();

		// if we're airborne and too close, just head for the opposite side.
		if (source->isAboveTerrain())
		{
			// Don't do a 180 degree turn.
			Real angle = DETMATH_atan2(-dir.y, -dir.x);
			Real relAngle = source->getOrientation()- angle;
			if (relAngle>2*PI) relAngle -= 2*PI;
			if (relAngle<-2*PI) relAngle += 2*PI;
			if (fabs(relAngle)<PI/2) {
				dir.x = -dir.x;
				dir.y = -dir.y;
				dir.z = -dir.z;
			}
		}

		if (angleOffset != 0.0f)
		{
			Real angle = DETMATH_atan2(dir.y, dir.x);
			dir.x = (Real)Cos(angle + angleOffset);
			dir.y = (Real)Sin(angle + angleOffset);
		}

		// select a spot along the line between us, halfway between the min & max range.
		Real attackRange = (getAttackRange(source) + minAttackRange)/2.0f;
#ifdef ATTACK_RANGE_IS_2D
		if (target)
			attackRange += target->getGeometryInfo().getBoundingCircleRadius();
		attackRange += source->getGeometryInfo().getBoundingCircleRadius();
#else
		if (target)
			attackRange += target->getGeometryInfo().getBoundingSphereRadius();
		attackRange += source->getGeometryInfo().getBoundingSphereRadius();
#endif
		approachTargetPos.x = attackRange * dir.x + targetPos->x;
		approachTargetPos.y = attackRange * dir.y + targetPos->y;
		approachTargetPos.z = attackRange * dir.z + targetPos->z;
		///@todo - make sure we can get to the approach position.
		clipToTerrainExtent(approachTargetPos);
		return false;
	}

	const Real FUDGE = 0.001f;
	if (dist < FUDGE)
	{
		// we're close enough!
		approachTargetPos = *source->getPosition();
		return true;
	}
	else
	{
		if (isContactWeapon())
		{
			// Weapon is basically a contact weapon, like a car bomb.  The approach target logic
			// has been modified to let it approach the object, so just return the target position.	jba.
			approachTargetPos = *targetPos;
			return false;
		}

		dir.x /= dist;
		dir.y /= dist;
		dir.z /= dist;

		if (angleOffset != 0.0f)
		{
			Real angle = DETMATH_atan2(dir.y, dir.x);
			dir.x = (Real)Cos(angle + angleOffset);
			dir.y = (Real)Sin(angle + angleOffset);
		}

		// select a spot along the line between us, in range of our weapon
		const Real ATTACK_RANGE_APPROACH_FUDGE = 0.9f;
		Real attackRange = getAttackRange(source) * ATTACK_RANGE_APPROACH_FUDGE;
		approachTargetPos.x = attackRange * dir.x + targetPos->x;
		approachTargetPos.y = attackRange * dir.y + targetPos->y;
		approachTargetPos.z = attackRange * dir.z + targetPos->z;

		if (source->getAI() && source->getAI()->isAircraftThatAdjustsDestination()) {
			// Adjust the target so that we are not stacked atop another aircraft.
			TheAI->pathfinder()->adjustTargetDestination(source, target, pos, this, &approachTargetPos);
		}

		return false;
	}
}

//-------------------------------------------------------------------------------------------------
/// the square of the distance to the first of a bridge's two attack points within reach, else to the second; dist measures one
template< class Measure >
static Real bridgeDistSqr( const Object *bridge, Real reachSqr, Measure dist )
{
	TBridgeAttackInfo ends;
	TheTerrainLogic->getBridgeAttackPoints( bridge, &ends );
	const Real first = dist( &ends.attackPoint1 );
	return first <= reachSqr ? first : dist( &ends.attackPoint2 );
}

//-------------------------------------------------------------------------------------------------
/** WEAPON_REACH: 725950 is asked for where the owner stands too (ra3ReachesFrom). Before (=1, Command & Conquer 3's and Kane's Wrath's):
	the bounding circles alone, no height, no centre rule, no box's edge, no layers, no slack on the least range */
/*static*/ Bool RA3Weapon::ra3ReachOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WEAPON_REACH_OLD");
	return ra3GoalRangeOn() && !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
Bool RA3Weapon::isWithinAttackRange(const Object *source, const Coord3D* pos) const
{
	if (ra3ReachOn())
		return ra3ReachesFrom( source, *source->getPosition(), nullptr, pos );
	Real reach = getAttackRange( source );
	if (ra3RangeRules() && RA3WeaponTemplate::ra3Round14On())	// (81C350, 6F7E20: 5 less again at a place)
		reach = max( 0.0f, reach - 5.0f );
	const Real distSqr = ThePartitionManager->getDistanceSquared( source, pos, ATTACK_RANGE_CALC_TYPE );
	return distSqr <= sqr( reach ) && distSqr >= sqr( ra3Template()->getMinimumAttackRange() );
}

//-------------------------------------------------------------------------------------------------
/// BRIDGE_REACH: a bridge measured by its attack points, only before (=1, and Command & Conquer 3's and Kane's Wrath's). 725950 and 804620 know
/// no bridge (E1)
static Bool measuredAsBridge( const Object *target )
{
	if (target == nullptr || !target->isKindOf( KINDOF_BRIDGE ))
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_BRIDGE_REACH_OLD");
	return !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1');
}

/// a bridge (measuredAsBridge): at either of its two attack points, as the attack machine has it
Bool RA3Weapon::isWithinAttackRange(const Object *source, const Object *target) const
{
	const Bool bridge = measuredAsBridge( target );
	if (!bridge && ra3ReachOn())
		return ra3ReachesFrom( source, *source->getPosition(), target, nullptr );

	const Real reachSqr = sqr( getAttackRange( source ) );
	auto dist = [source]( const auto *to ) { return ThePartitionManager->getDistanceSquared( source, to, ATTACK_RANGE_CALC_TYPE ); };
	const Real distSqr = bridge ? bridgeDistSqr( target, reachSqr, dist ) : dist( target );
	if (distSqr > reachSqr || distSqr < sqr( ra3Template()->getMinimumAttackRange() ))
		return FALSE;

	// CSE_RA3_CONTACT_OLD=1, and an object of Red Alert 3's in Zero Hour's game: a contact weapon must touch a building
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CONTACT_OLD");
	const Bool rangeAlone = TheGlobalData->m_ra3Only && !( old != nullptr && old[0] == '1' );
	if (rangeAlone || !isContactWeapon() || !target->isKindOf( KINDOF_STRUCTURE ))
		return TRUE;
	ObjectIterator *touching = ThePartitionManager->iteratePotentialCollisions( source->getPosition(), source->getGeometryInfo(), 0.0f );
	MemoryPoolObjectHolder hold( touching );
	const Object *it = touching->first();
	while (it != nullptr && it != target)
		it = touching->next();
	return it != nullptr;
}

//-------------------------------------------------------------------------------------------------
Real RA3Weapon::getAttackRange(const Object *source) const
{
	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	// CustomSageEngine (Red Alert 3, R11.5; the original's 0x713770): ScaleAttackRangeByAmmoRemaining, times the shots left of
	// its clip (the Century bomber: its range falls as it drops its bombs)
	if (ra3Template()->isRA3ScaleRangeByAmmo() && ra3Template()->getClipSize() > 0 && ra3RangeRules())
		return ra3Template()->getAttackRange(bonus) * (Real)m_ammoInClip / (Real)ra3Template()->getClipSize();
	return SageUnitAISettings::get().garrisonedReach(source, bonus.getField(WeaponBonus::RANGE), ra3Template()->getAttackRange(bonus));

	//Contained objects have longer ranges.
	//const Object *container = source->getContainedBy();
	//if( container )
	//{
	//	attackRange += container->getGeometryInfo().getBoundingCircleRadius();
	//}
	//return attackRange;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, f3d; IDA round 23 B 23.3.3, fa23.c E1): Red Alert 3's reach 713770 against a target dz above the
	shooter (the target's height less the shooter's place's): AttackRange less 5; when the shooter is at least
	RangeBonusMinHeight above it (-dz >= +12), plus RangeBonus (+16) and RangeBonusPerFoot (+20) for every foot beyond; 0
	when RestrictedHeightRange (+168) is above 0 and |dz| beyond it, or the sum below 0; times the range bonus (6F9260:
	ours the weapon bonus's RANGE, as getAttackRange); one INSIDE_GARRISON (+132 0x20000000, status 61) with a bonus above 1 sees no
	farther than its vision and its own circle (7EF6F0: garrisonedReach), and that is all of it, whatever its clip; with
	ScaleAttackRangeByAmmoRemaining (+295) times the clip's share left (as getAttackRange). With none of the height
	fields it is getAttackRange (the same arithmetic). Without Red Alert 3's range rules (ra3RangeRules: CSE_RA3_RANGE_OLD=1,
	not Red Alert 3): getAttackRange */
Real RA3Weapon::getRA3Reach(const Object *source, Real dz) const
{
	if (!ra3RangeRules())
		return getAttackRange(source);
	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	const Real minHeight = ra3Template()->getRA3RangeBonusMinHeight();
	Real reach = ra3Template()->getUnmodifiedAttackRange() - 5.0f;
	if (-dz >= minHeight)
		reach += ra3Template()->getRA3RangeBonus() + (-dz - minHeight) * ra3Template()->getRA3RangeBonusPerFoot();
	const Real restricted = ra3Template()->getRA3RestrictedHeightRange();
	if ((restricted > 0.0f && fabs(dz) > restricted) || reach < 0.0f)
		reach = 0.0f;
	reach = reach * bonus.getField(WeaponBonus::RANGE);
	const Real capped = SageUnitAISettings::get().garrisonedReach(source, bonus.getField(WeaponBonus::RANGE), reach);
	if (capped < reach && ra3ReachOn())
		return capped;
	reach = capped;
	if (ra3Template()->isRA3ScaleRangeByAmmo() && ra3Template()->getClipSize() > 0)
		return reach * (Real)m_ammoInClip / (Real)ra3Template()->getClipSize();
	return reach;
}

//-------------------------------------------------------------------------------------------------
/** (719C60, and in 725490; E1) its reach at something at height 0 (not at the ground's: the original's own), and times what lengthens it (6F9260) once more
	* than 713770 has it already */
Real RA3Weapon::getReachOfOwner(const Object *source) const
{
	WeaponBonus bonus;
	computeBonus( source, 0, bonus );
	return getRA3Reach( source, -source->getPosition()->z ) * bonus.getField( WeaponBonus::RANGE );
}

//-------------------------------------------------------------------------------------------------
/** 7142D0 as 86D730 asks it (E1): what each of its effects would do to that one, added: each says itself whether it takes it. SHOT_AT: whether the weapon as a
	whole may be aimed at it (RadiusDamageAffects) is not asked. CSE_RA3_SHOT_AT_OLD=1: it is, first */
Real RA3Weapon::ra3ShotAt(const Object *source, const Object *target) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOT_AT_OLD");
	if ((Sage::tiberiumGame() || (old != nullptr && old[0] == '1')) && ra3Template()->ra3EffectsRefuse(target, source))
		return 0.0f;
	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	return ra3Template()->estimateWeaponTemplateDamage(source, target, nullptr, bonus);
}

//-------------------------------------------------------------------------------------------------
/// (the shared interface's: 7142D0's sum, with a weapon out of ammo and one that does nothing to it asked first. Red Alert 3's own steps do not come here)
Real RA3Weapon::estimateWeaponDamage(const Object *sourceObj, const Object *victimObj, const Coord3D* victimPos, Bool isForced)
{
	if (!m_template)
		return 0.0f;

	// if the weapon is just reloading, it's ok. if it's out of ammo
	// (and won't autoreload), then we aren't gonna do any damage.
	if (getStatus() == OUT_OF_AMMO && !ra3Template()->getAutoReloadsClip())
		return 0.0f;

	// (R11.2 (3)) Red Alert 3: nothing against what all of its effects refuse
	const RA3DrawnShot::Asks asks(ra3MarkTo(nullptr) != INVALID_ID);	// (747260 with its +60)
	if (victimObj && ra3Template()->ra3EffectsRefuse(victimObj, sourceObj, 0, isForced))
		return 0.0f;

	WeaponBonus bonus;
	computeBonus(sourceObj, 0, bonus);

	const Real est = ra3Template()->estimateWeaponTemplateDamage(sourceObj, victimObj, victimPos, bonus);
	// CustomSageEngine (rules 4, E272 12-18, FRIEND_WEAPON_TARGET: R52-79 = R52C-17, 747260 -> 79C150 / 79C670, E2 + test29-1-p40 E3) when the
	// importer gave RA3Nuggets, ra3EffectsRefuse above has already asked every DamageNugget's estimate (> 0, 0 on full-health healing) and
	// every non-damage attack nugget's filter (AttributeModifierNugget on AAGA_RepairWeapon accepts a full-health friendly vehicle): do
	// not let the legacy template-level healing estimate 0 reject a target an attack nugget accepted
	if (est <= 0.0f && victimObj != nullptr && ra3Template()->hasRA3Nuggets() && RA3WeaponSet::ra3FriendWeaponTargetOn())
		return 1.0f;
	return est;
}

//-------------------------------------------------------------------------------------------------
// return true if we auto-reloaded our clip after firing.
/// CustomSageEngine (rules 4: the physics or the state machine on; IDA round 23 B 23.3.1, E1; test16-7b, E3): the original's Fire
/// state asks no range: a FinishAttackOnceStarted shot begun (Weapon::ra3Finishing) goes off out of range too.
/// CSE_RA3_FINISHATTACK_OLD=1: Generals' range test, as before
/// (E251 12-14, SHOT_NORANGE: R51-06, 6FED50 is the latch's, 79BDE0 asks no range for any shot, E2) the general rule's case now
/// (Weapon::ra3ShotNoRangeOn); with CSE_RA3_FINISHATTACK_OLD=1 its case still tested (privateFireWeapon)
static Bool ra3FinishIgnoresRange()
{
	if (CSE_LOGIC_ENV("CSE_RA3_FINISHATTACK_OLD") && CSE_LOGIC_ENV("CSE_RA3_FINISHATTACK_OLD")[0] == '1')
		return FALSE;
	return CustomSageRules::has(CustomSageRules::FEATURE_NEW_PHYSICS) || CustomSageRules::has(CustomSageRules::FEATURE_RA3_STATE_MACHINE);
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E251 12-14, the fourth cycle's no. 1 SHOT_NORANGE: R51-06 = R51B-9 / -10 / -11 / -13, r51_result_B 6-2: 7AD5F0
	(the Fire state's enter) asks only the request latch +0x60 and the target mode, then 79BDE0; 79BDE0's and 790D80's call tables have no
	range test (725950 / 7471E0 / 747220 / 759420), E2, the analysis session checked 7AD5F0-7AD67F again; the range is asked where the latch
	is set, 759DF0 at the end of each slot update (E1 + E2: ours the request, Weapon::ra3NoteRequest / PREFIRE_ABORT); the clip's -1 is
	790ED1-790ED4, in the shot only, E2 + t51n E3: a latch down fires nothing and spends nothing) a Red Alert 3 game of rules 4: no shot
	asks the range. FINISHATTACK (here), BLINDFIRE_NORANGE (TurretAI) and STRAFE_FIRE_FRAME (RA3StrafeAreaUpdate) were its special
	cases; each of their switches =1 keeps its own case's range test (RA3KeepRangeScope). CSE_RA3_SHOT_NORANGE_OLD=1: Generals' range
	test at the shot, as before (and the special cases by their own switches) */
//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3Weapon::ra3ShotNoRangeOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHOT_NORANGE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static Int s_ra3KeepRange = 0;	// (E251, SHOT_NORANGE) RA3KeepRangeScope's count (not saved: within one call)

/*static*/ void RA3Weapon::ra3KeepRange( Int delta )
{
	s_ra3KeepRange += delta;
}

/// (E251, SHOT_NORANGE) CSE_RA3_FINISHATTACK_OLD=1 (its own case kept as the HEAD's, below)
static Bool ra3FinishAttackOld()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FINISHATTACK_OLD");
	return old != nullptr && old[0] == '1';
}

//DECLARE_PERF_TIMER(fireWeapon)
Bool RA3Weapon::privateFireWeapon(
	const Object *sourceObj,
	Object *victimObj,
	const Coord3D* victimPos,
	Bool isProjectileDetonation,
	Bool ignoreRanges,
	WeaponBonusConditionFlags extraBonusFlags,
	ObjectID* projectileID,
	Bool inflictDamage
)
{
	//CRCDEBUG_LOG(("Weapon::privateFireWeapon() for %s", DescribeObject(sourceObj).str()));
	//USE_PERF_TIMER(fireWeapon)
	if (projectileID)
		*projectileID = INVALID_ID;
	const Bool unseen = s_ra3Unseen && victimObj == nullptr;		// (UNSEEN_FIRE)
	s_ra3Unseen = FALSE;

	if (!m_template)
		return false;

	// CustomSageEngine (rules 4, test16-7b): a shot of FinishAttackOnceStarted begun goes off whatever the range: while finishing,
	// and the clip's later shots in the frame of its first (both of the Stingray's, FiringDuration 0)
	if (!ignoreRanges && ra3Template()->isRA3FinishAttackOnceStarted() && ra3FinishIgnoresRange()
		&& (ra3Finishing() || m_lastFireFrame == TheGameLogic->getFrame()))
		ignoreRanges = TRUE;
	// CustomSageEngine (rules 4, E251 12-14, the fourth cycle's no. 1 SHOT_NORANGE: R51-06, 7AD5F0 -> 79BDE0 -> 790D80, E2) a rules-4 game's shot asks
	// no range (min or max): the weapon set's, a temporary weapon's, a detonation's, so no "empty shot" (fireWeaponTemplate's range return
	// with the clip, the reload, IS_FIRING_WEAPON going on: E251's census diag/e251/out/e251fd1_result.md). FinishAttackOnceStarted's
	// case above is this rule now; with CSE_RA3_FINISHATTACK_OLD=1 its case keeps the range test (the HEAD's), as BlindFire's and
	// StrafeAreaUpdate's with theirs (RA3KeepRangeScope). CSE_RA3_SHOT_NORANGE_OLD=1: as before
	if (!ignoreRanges && ra3ShotNoRangeOn() && s_ra3KeepRange == 0 && !(ra3Template()->isRA3FinishAttackOnceStarted() && ra3FinishAttackOld() &&
		(ra3Finishing() || m_lastFireFrame == TheGameLogic->getFrame())))
		ignoreRanges = TRUE;


	WeaponBonus bonus;
	computeBonus(sourceObj, extraBonusFlags, bonus);

	DEBUG_ASSERTCRASH(getStatus() != OUT_OF_AMMO, ("Hmm, firing weapon that is OUT_OF_AMMO"));
	DEBUG_ASSERTCRASH(getStatus() == READY_TO_FIRE, ("Hmm, Weapon is firing more often than should be possible"));
	DEBUG_ASSERTCRASH(m_ammoInClip > 0, ("Hmm, firing an empty weapon"));

	if (getStatus() != READY_TO_FIRE)
		return false;

	UnsignedInt now = TheGameLogic->getFrame();
	Bool reloaded = false;
	if (m_ammoInClip > 0)
	{
		// TheSuperHackers @logic-client-separation helmutbuhler 11/04/2025
		// barrelCount shouln't depend on Drawable, which belongs to client.
		Int barrelCount = sourceObj->getDrawable()->getBarrelCount(m_wslot);
		if (m_curBarrel >= barrelCount)
		{
			m_curBarrel = 0;
			m_numShotsForCurBarrel = ra3Template()->getShotsPerBarrel();
		}

		// CustomSageEngine (rules 4, E145 12-04, the weapon package two: WPN-2; 747810's callers, E1) before the shot: another target (75A070),
		// the PreFire's end (7AD3E0: PRE_SHOT), each shot (79BDE0 before 790D80: PRE_FIRE); the projectile launched now takes the
		// kept point (ra3FiringNow / ra3TakeAim). Not a projectile's detonation. CSE_RA3_REACQUIRE_OLD=1: nothing
		// CustomSageEngine (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: R47A-18; 79BDE0 draws the FiringDuration (6F8FE0) first, then 747810's
		// PRE_FIRE point and the shot 790D80, E1) the FiringDuration drawn before the shot's own draws: its own weapon set's weapon (one
		// with a state machine, 722E40's), Red Alert 3's times, not a projectile's detonation; after another target's / PRE_SHOT's point
		// (75A070 / 7AD3E0: before the Fire is entered). CSE_RA3_WEAPON_DRAW_ENTER_OLD=1: after the shot, as before
		// (E249 12-13, the third cycle's group 2 no. 20 L9: a correction, the R49 overview 9) "722E40's" above: 722E40 is
		// ClusterBombUpdate's weapon construct, not the weapon set's; the set's hard-point slots are 78B830's (the reading unchanged)
		const Bool ra3DrawEarly = !isProjectileDetonation && ra3Template()->hasRA3Times() && ra3DrawEnterOn() &&
			sourceObj->getWeaponInWeaponSlot(m_wslot) == this;
		Int ra3FiringEarly = -1;
		const RA3Weapon *ra3FiringBefore = s_ra3FiringWeapon;
		if (victimObj != nullptr && !isProjectileDetonation && ra3ReacquireOn())
		{
			// CustomSageEngine (rules 4, E222 12-12, 10'-b R50-28 (1): 747810's 9 callers, none of them 79F930 / 79F9F0 / 790D80, E2) a temporary
			// weapon chooses none, but an ability's (7CBA60's: each time at its victim). CSE_RA3_REACQUIRE_TEMP_OLD=1: as before
			if (victimObj->getID() != m_ra3AimVictim && !(m_ra3Temp && !m_ra3Ability && ra3ReacquireTempOn()))
				ra3Reacquire(sourceObj, victimObj);
			const Int ra3When = ra3Template()->getRA3ReAcquire();
			if (ra3DrawEarly && ra3When == RA3_REACQUIRE_PRE_FIRE)	// (E203: 79BDE0's draw before its 747810)
				ra3FiringEarly = ra3Template()->getRA3Frames(RA3WeaponTemplate::RA3_TIME_FIRING, bonus.getField(WeaponBonus::RATE_OF_FIRE));
			// CustomSageEngine (rules 4, E222 12-12, 10'-b R47B-17: 79BDE0 / 7AD3E0 are a state machine's, E1) a temporary weapon's: none.
			// CSE_RA3_REACQUIRE_TEMP_OLD=1: as before
			if ((ra3When == RA3_REACQUIRE_PRE_FIRE || (ra3When == RA3_REACQUIRE_PRE_SHOT && m_ra3PreFired && !ra3PreShotAtAim())) && !(m_ra3Temp && ra3ReacquireTempOn()))
				ra3Reacquire(sourceObj, victimObj);
		}
		if (ra3DrawEarly && ra3FiringEarly < 0)	// (E203: the others' here, before the shot)
			ra3FiringEarly = ra3Template()->getRA3Frames(RA3WeaponTemplate::RA3_TIME_FIRING, bonus.getField(WeaponBonus::RATE_OF_FIRE));
		s_ra3FiringWeapon = isProjectileDetonation ? ra3FiringBefore : this;
		// CustomSageEngine (rules 4, E145 12-04, the weapon package two: BHR-2; 742380 / 7423E0, R45C-4 / R45C-5, E1 + E2) the shot's damage
		// multiplier: PREEMPT_PRE_ATTACK (a premature discharge) -> the PreFire's progress, then OVERCHARGING -> the charge (and the
		// charge again from 0). CSE_RA3_CHARGE_SCALAR_OLD=1: none (the charge still reset unless CSE_RA3_CHARGE_WEAPON_OLD=1)
		Real ra3Scalar = 1.0f;
		if (!isProjectileDetonation && !unseen && CustomSageRules::ruleSetOf(sourceObj) == CustomSageRules::RULESET_RA3)
		{
			Object *ra3Src = const_cast<Object *>(sourceObj);
			if (ra3ChargeScalarOn() && RA3WeaponStatuses::isOn(sourceObj, "PREEMPT_PRE_ATTACK"))
			{
				ra3Scalar = m_ra3PreProgress;
				RA3WeaponStatuses::set(ra3Src, "PREEMPT_PRE_ATTACK", FALSE);
			}
			if (RA3ChargeWeaponUpdate::hasCharge(sourceObj) && RA3WeaponStatuses::isOn(sourceObj, "OVERCHARGING_WEAPON"))
			{
				if (ra3ChargeScalarOn())
					ra3Scalar = RA3ChargeWeaponUpdate::chargeOf(sourceObj);
				RA3ChargeWeaponUpdate::chargeReset(ra3Src);
			}
		}
		const Real ra3ScalarBefore = s_ra3FireScalar;
		s_ra3FireScalar = ra3Scalar;
		// CustomSageEngine (rules 4, Phase 1B-2: WeaponTemplate::RevealShroudOnFire, 0x75A5D0 -> 0x6FBA90 -> 0x839170 -> 0x992EC0, E1/E2)
		if (!isProjectileDetonation && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(CSE_LOGIC_ENV("CSE_RA3_REVEAL_SHROUD_FIRE_OLD") && CSE_LOGIC_ENV("CSE_RA3_REVEAL_SHROUD_FIRE_OLD")[0] == '1') &&
			ra3Template()->isRA3RevealShroudOnFire() && sourceObj && victimObj && ra3FireShows(sourceObj, victimObj))
		{
			if (Player *vp = victimObj->getControllingPlayer())
			{
				const PlayerMaskType mask = ThePlayerList ? ThePlayerList->getPlayersWithRelationship(vp->getPlayerIndex(), ALLOW_SAME_PLAYER | ALLOW_ALLIES) : vp->getPlayerMask();
				const Real r = std::max(1.0f, sourceObj->getGeometryInfo().getBoundingCircleRadius() * 0.5f);
				const Coord3D *sp = sourceObj->getPosition();
				if (sp && ThePartitionManager)
				{
					ThePartitionManager->doShroudReveal(sp->x, sp->y, r, mask);
					ThePartitionManager->queueUndoShroudReveal(sp->x, sp->y, r, mask);
				}
			}
		}
		// CustomSageEngine (Red Alert 3, 2026-10-31, test5): a weapon whose projectile is its shooter (ProjectileSelf) fired in a
		// plain attack: the shooter flies there itself, as with an ability's (RA3SelfProjectileUpdate: the Burst Drone told
		// to attack, or force attack, a vehicle flies onto it and sticks, the original's f6442). CSE_RA3_SELF_ATTACK_OLD=1:
		// fired as a weapon without a projectile, as before
		const Bool selfAttackOld = CSE_LOGIC_ENV("CSE_RA3_SELF_ATTACK_OLD") && CSE_LOGIC_ENV("CSE_RA3_SELF_ATTACK_OLD")[0] == '1';
		RA3BezierProjectileUpdate *selfProjectile = TheGlobalData->m_ra3Only && ra3Template()->isRA3ProjectileSelf() && !selfAttackOld &&
			!RA3BezierProjectileUpdate::isDetonating() ? RA3BezierProjectileUpdate::of(sourceObj) : nullptr;
		if (selfProjectile && !unseen && (victimObj || victimPos))
		{
			const Coord3D at = victimObj ? *victimObj->getPosition() : *victimPos;
			const Bool ra3Flies = selfProjectile->launch(m_template, victimObj, at, FALSE);	// (E248: whether it flies)
			// CustomSageEngine (rules 4, E248 12-13, BITE_SPLIT: t50a e-2 E3, the dog's 1.0 BITTEN and its victim's reaction in the fire frame; its
			// nuggets, Weapon.xml E2) a weapon with a warhead and other nuggets: those others now, at its target; the warheads where it lands
			// (RA3BezierProjectileUpdate::ra3FireHalf). CSE_RA3_BITE_SPLIT_OLD=1: all of them where it lands, as before
			if (ra3Flies && RA3BezierProjectileUpdate::ra3BiteSplitOn() && ra3Template()->ra3HasSplitEffects())
				selfProjectile->ra3FireHalf(m_template, sourceObj, victimObj, at, bonus);
		}
		else
		{
			// (79BDE0, E1) at a place: PRE_FIRE strays each shot as it is fired, PER_SHOT the next one once this is fired, so the first at a new
			// place does not; the others never. A temporary weapon has no such states (79F930, 79F9F0)
			const Bool atPlace = victimObj == nullptr && victimPos != nullptr && !isProjectileDetonation && !m_ra3Temp && ra3Template()->ra3PlaceStrays();
			const Int when = ra3Template()->getRA3ReAcquire();
			if (!atPlace || m_ra3StrayOf.x != victimPos->x || m_ra3StrayOf.y != victimPos->y || m_ra3StrayOf.z != victimPos->z)
				m_ra3StrayOn = FALSE;
			if (atPlace && when == RA3_REACQUIRE_PRE_FIRE)
				ra3StrayFor(*victimPos);
			const Coord3D strayed = m_ra3StrayTo;
			if (!unseen)
				ra3Template()->fireWeaponTemplate(sourceObj, m_wslot, m_curBarrel, victimObj, m_ra3StrayOn ? &strayed : victimPos, bonus,
					isProjectileDetonation, ignoreRanges, this, projectileID, inflictDamage );
			if (atPlace && when == RA3_REACQUIRE_PER_SHOT)
				ra3StrayFor(*victimPos);
		}

		m_lastFireFrame = now;
		m_ra3ShotFrom = *sourceObj->getPosition();	// (E192 12-07, FIRE_ROUND test aid: ra3LastShotFrom; reads only)
		s_ra3FiringWeapon = ra3FiringBefore;	// (E145 12-04, WPN-2)
		s_ra3FireScalar = ra3ScalarBefore;	// (E145 12-04, BHR-2)
		// (IDA round 14, 14.2.4) the shots at this target since the unit began aiming (a PER_TARGET weapon's history)
		if (shotRecordOn())
			ra3RecordShot(victimObj, victimPos);
		else
		{
			const ObjectID shotAt = victimObj ? victimObj->getID() : INVALID_ID;
			m_ra3ShotsAtAimed = shotAt != INVALID_ID && shotAt == m_ra3AimedAt ? m_ra3ShotsAtAimed + 1 : 1;
		}
		m_ra3AimedAt = victimObj ? victimObj->getID() : INVALID_ID;
		// CustomSageEngine (rules 4, E221 12-12, 10'-a COIL-PT-1) a shot at an object: no point aimed at (a point's shot keeps preFireWeaponAt's)
		if( m_ra3AimedAt != INVALID_ID )
			m_ra3AimedPointOn = FALSE;
		m_ra3PreFired = FALSE;
		// (S3-2, IDA round 11 11.5) Red Alert 3's times: the shot holds the weapon in Fire for its FiringDuration, then
		// CoolDown before the next of the clip or Reload after the last: each its own random time, divided by the rate of
		// fire (truncated)
		// (E203, WEAPON_DRAW_ENTER) drawn above (ra3FiringEarly), else here as before
		// CustomSageEngine (rules 4, E222 12-12, 10'-b TW1: 79BDE0's draw is the Fire state's, E1 + E2) a temporary weapon's or a detonation's shot:
		// none (ra3TempNoDraws). CSE_RA3_TEMP_WEAPON_DRAWS_OLD=1: as before
		const Bool ra3NoDraws = ra3TempNoDraws(sourceObj, isProjectileDetonation);
		const Int ra3Firing = ra3FiringEarly >= 0 ? ra3FiringEarly : (ra3Template()->hasRA3Times() && !ra3NoDraws)
			? ra3Template()->getRA3Frames(RA3WeaponTemplate::RA3_TIME_FIRING, bonus.getField(WeaponBonus::RATE_OF_FIRE)) : 0;
		m_ra3FireUntil = now + (UnsignedInt)ra3Firing;
		// CustomSageEngine (rules 4, E154 12-05, the package 10D: OCP2-14; 7AD5F0 puts 14 on entering WeaponFireState, 742510 takes it off once now >=
		// its start + FiringDuration, E1: R40A-4 / R41B-2 / R42A-11) the shooter's IS_FIRING_WEAPON for this shot's Fire: its own weapon set's
		// weapon (not a projectile's detonation, a temporary weapon), a FiringDuration (0: on and off in one update, not seen), an AI that
		// takes it off (RA3AIUpdateInterface::ra3NoteFiring). CSE_RA3_FIRING_STATUS_OLD=1: not (only Generals' AIAttackFireWeaponState puts it
		// on: Red Alert 3's units never, as before)
		if (ra3Firing > 0 && RA3AIUpdateInterface::ra3FiringStatusOn() && sourceObj->getWeaponInWeaponSlot(m_wslot) == this)
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
				ai->ra3NoteFiring(now + (UnsignedInt)ra3Firing, m_wslot);
		// (IDA round 14, 14.2.1: 79BDE0 -> 76CC20, E1) a FinishAttackOnceStarted weapon's Fire: its unit picks no new target by itself for the
		// FiringDuration, unless it holds one it picked (7FE520). CSE_RA3_AI_TIMED_STATUS_OLD=1: it does
		if (ra3Template()->isRA3FinishAttackOnceStarted() && RA3WeaponTemplate::ra3Round14On() && ra3Firing > 0)
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
			{
				ai->ra3NoAutoAcquireFor((UnsignedInt)ra3Firing);
				ai->ra3StatusFor("NO_AUTO_ACQUIRE", (UnsignedInt)ra3Firing);
			}
		// CustomSageEngine (rules 4, result-A package 2 B; R40A-4 / R41B-2: 7AD5F0 WeaponFireState's entry, busy34.c, and 742510 its
		// update, reacq34.c, E1; masks41 7AD659 / 74257F, E2) a FORCE_EMPTY_ENTIRE_CLIP weapon's Fire (Flags bit 9: the Century
		// bomber's bombs, the Shogun's guns) puts 77 IGNORE_AI_COMMAND on its unit, off once the FiringDuration is over: each
		// shot's, not the clip's. Ours: its busy time (ra3StartBusy: commands kept meanwhile, the kept one run at its end).
		// Only its unit's own weapon (not a projectile's detonation, a temporary weapon)
		if (ra3Template()->isRA3ForceEmptyEntireClip() && ra3Firing > 0 && ra3EmptyClipHoldOn() &&
			sourceObj->getWeaponInWeaponSlot(m_wslot) == this)
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
				ai->ra3StartBusy(now + (UnsignedInt)ra3Firing);
		// CustomSageEngine (rules 4, E103 11-30, AP2-4; R42A-11: 742510, E1) that busy time noted as this shot's: it ends on its deadline's
		// frame (RA3AIUpdateInterface::ra3NoteClipBusy). CSE_RA3_CLIP77_END_OLD=1: not noted
		if (ra3Template()->isRA3ForceEmptyEntireClip() && ra3Firing > 0 && ra3EmptyClipHoldOn() &&
		    sourceObj->getWeaponInWeaponSlot(m_wslot) == this)
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
				ai->ra3NoteClipBusy(now + (UnsignedInt)ra3Firing, (Int)m_wslot);
		// (CustomSageEngine, Red Alert 3) the first shot of a clip (its FireSoundPerClip); without a clip, every one
		// (741F10 -> 6E0230, E1: no clip, or all of it but one there after the shot; one that nobody sees takes no round, 79BDE0)
		m_ra3FirstShotOfClip = ra3Template()->getClipSize() <= 0 || (!unseen && (Int)m_ammoInClip >= ra3Template()->getClipSize());
		if (!unseen)
			--m_ammoInClip;
		// CustomSageEngine (rules 4, E145 12-04, the weapon package two: WPN-2) after the shot (79BDE0 after 790D80: PER_SHOT; POST_FIRE: ours
		// here only when no Fire state's end follows (ra3AtEnd, below); else at that end, as 75A4C0) or the clip's last (75A540: PER_CLIP)
		if (victimObj != nullptr && !isProjectileDetonation && ra3ReacquireOn())
		{
			const Int ra3When = ra3Template()->getRA3ReAcquire();
			// CustomSageEngine (rules 4, E222 12-12, 10'-b R47B-17: 75A4C0 POST_FIRE / 75A540 PER_CLIP are the Fire's end's, E1) when its next state is
			// entered at its Fire's end (WEAPON_DRAW_ENTER's deferred entry below): then (ra3EnterAfterFire -> ra3ReacquireAtFireEnd), not now;
			// a temporary weapon (no states): none (CSE_RA3_REACQUIRE_TEMP_OLD=1: by its type). CSE_RA3_REACQUIRE_ORDER_OLD=1: now, as before
			const Bool ra3AtEnd = ra3ReacquireOrderOn() && ra3DrawEarly && ra3Firing > 0 && sourceObj->getAI() != nullptr &&
				(m_ammoInClip > 0 || ra3Template()->getAutoReloadsClip() || ammoStateOn());
			const Bool ra3NoStates = m_ra3Temp && ra3ReacquireTempOn();
			if (!ra3NoStates && (ra3When == RA3_REACQUIRE_PER_SHOT ||
				(!ra3AtEnd && (ra3When == RA3_REACQUIRE_POST_FIRE || (ra3When == RA3_REACQUIRE_PER_CLIP && m_ammoInClip <= 0)))))
				ra3Reacquire(sourceObj, victimObj);
		}
		if (!unseen)		// (790D80 counts them, which was not called)
		{
			--m_maxShotCount;
			--m_numShotsForCurBarrel;
		}
		if (m_numShotsForCurBarrel <= 0 && !unseen)
		{
			++m_curBarrel;
			m_numShotsForCurBarrel = ra3Template()->getShotsPerBarrel();
		}

		// CustomSageEngine (rules 4, E222 12-12, 10'-b TW1: 79F9F0 / 79F930 / FireWeaponCollide make a weapon with Weapon_ctor only, +0x64 = 0: no
		// state entered after its shot, E1) a temporary weapon's or a detonation's shot: no CoolDown or Reload drawn or entered (its maker
		// deletes it now); ready again at once while rounds are left. CSE_RA3_TEMP_WEAPON_DRAWS_OLD=1: as before
		if (ra3NoDraws)
		{
			m_status = m_ammoInClip > 0 ? READY_TO_FIRE : OUT_OF_AMMO;
			m_whenLastReloadStarted = now;
			m_whenWeCanFireAgain = now;
			ra3Enter();
			return reloaded;
		}
		// CustomSageEngine (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: R47A-18 / R47T3-11; 742510 -> 7136A0 / 75A540 -> 7BDF60, E1 + E2, E3) a Fire of
		// more than 0 frames of an AI's own weapon set weapon (ra3DrawEarly): its CoolDown or Reload, and their draws, entered when the
		// Fire ends (ra3EnterAfterFire, from its fire round's first step); till then CoolDown or Reload by status (a clip's last: its
		// rounds 0 till then), not ready before the Fire's last frame's next. Without an AI, of 0 frames, or out of ammo for good: as
		// before. CSE_RA3_WEAPON_DRAW_ENTER_OLD=1: as before
		const Bool forGood = m_ammoInClip <= 0 && !ra3Template()->getAutoReloadsClip();
		if (ra3DrawEarly && ra3Firing > 0 && sourceObj->getAI() != nullptr && (!forGood || ammoStateOn()))
		{
			m_ra3EnterDue = now + (UnsignedInt)ra3Firing;
			m_status = forGood ? OUT_OF_AMMO : m_ammoInClip > 0 ? BETWEEN_FIRING_SHOTS : RELOADING_CLIP;
			m_whenLastReloadStarted = now;
			m_whenWeCanFireAgain = forGood ? 0x7fffffff : m_ra3EnterDue + 1;
			if (m_ammoInClip <= 0 && !forGood)
				reloaded = true;
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(sourceObj)))
				ai->ra3WakeNow();	// (its update each frame till then: AIUpdateInterface::update keeps it so)
			if (sourceObj->isReloadTimeShared())
				for (Int wt = 0; wt < WEAPONSLOT_COUNT; wt++)
					if (RA3Weapon *weapon = RA3Weapon::of(sourceObj->getWeaponInWeaponSlot((WeaponSlotType)wt)))
					{
						weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
						weapon->setStatus(m_status);
						weapon->ra3Enter();
					}
			if (ra3DrawEnterLog())
				fprintf(stderr, "[drawenter] f%u %u %s %s: shot, its Fire %d frames (drawn before it), its next state at %u (rounds %d)\n",
					now, (unsigned)sourceObj->getID(), sourceObj->getTemplate()->getName().str(), getName().str(), ra3Firing, m_ra3EnterDue,
					(int)m_ammoInClip);
		}
		else
		if (m_ammoInClip <= 0)
		{
			if (ra3Template()->getAutoReloadsClip())
			{
				m_ra3FiringBeforeReload = ra3Firing;	// (S3-2) Fire, then Reload (shared reload times too)
				reloadAmmo(sourceObj);
				m_ra3FiringBeforeReload = 0;
				reloaded = true;
			}
			else
			{
				m_status = OUT_OF_AMMO;
				m_whenWeCanFireAgain = 0x7fffffff;
				//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d in Weapon::privateFireWeapon 1", m_whenWeCanFireAgain));
			}
		}
		else
		{
			m_status = BETWEEN_FIRING_SHOTS;
			//CRCDEBUG_LOG(("Weapon::privateFireWeapon() just set m_status to BETWEEN_FIRING_SHOTS"));
			Int delay = ra3Template()->hasRA3Times()
				? ra3Firing + ra3Template()->getRA3Frames(RA3WeaponTemplate::RA3_TIME_COOLDOWN, bonus.getField(WeaponBonus::RATE_OF_FIRE))
				: ra3Template()->getDelayBetweenShots(bonus);
			m_whenLastReloadStarted = now;
			m_whenWeCanFireAgain = now + delay;
			//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d (delay is %d) in Weapon::privateFireWeapon", m_whenWeCanFireAgain, delay));

			// if we are sharing reload times
			// go through other weapons in weapon set
			// set their m_whenWeCanFireAgain to this guy's delay
			// set their m_status to this guy's status

			if ( sourceObj->isReloadTimeShared() )
			{
				for (Int wt = 0; wt<WEAPONSLOT_COUNT; wt++)
				{
					RA3Weapon *weapon = RA3Weapon::of(sourceObj->getWeaponInWeaponSlot((WeaponSlotType)wt));
					if (weapon)
					{
						weapon->setPossibleNextShotFrame(m_whenWeCanFireAgain);
						//CRCDEBUG_LOG(("Just set m_whenWeCanFireAgain to %d in Weapon::privateFireWeapon 3", m_whenWeCanFireAgain));
						weapon->setStatus(BETWEEN_FIRING_SHOTS);
						weapon->ra3Enter();
					}
				}
			}

		}
		ra3EnterFire( m_ra3FireUntil );
	}

	return reloaded;
}


//-------------------------------------------------------------------------------------------------
/** 790F30 (E1, from 7C8940: the ram's first contact): its nuggets on that one, no more of a shot. RAM_READY (790D80): only of a weapon that is Ready or in
	its Fire, so not while it reloads (a King Oni just built). (Not here: the clip, full before (719BF0), is a round less after; the ram's weapon is not in use
	but for this, and has one round.) CSE_RA3_RAM_READY_OLD=1: whatever its state */
void RA3Weapon::ra3FireStraight( const Object *source, ObjectID sourceID, ObjectID victimID, const Coord3D *victimPos ) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RAM_READY_OLD");
	const Int state = ra3MachineStateNow();
	if (ra3MachineOn() && state != STATE_READY && state != STATE_FIRE && !(old != nullptr && old[0] == '1'))
		return;
	WeaponBonus bonus;
	computeBonus( source, 0, bonus );
	// (790E87, 714170; E1 + E2) the weapon is asked with the shooter's FORCE_ATTACKING, as any shot's. RAM_REFUSED's switch: never forced
	const Bool forced = RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_RAM_REFUSED_OLD") ) && RA3WeaponSet::ra3IsSourceForceAttacking( source );
	ra3Template()->ra3DealNow( sourceID, victimID, victimPos, bonus, forced );
}

//-------------------------------------------------------------------------------------------------
Bool RA3Weapon::hasRA3AimedAt( const Object *victim ) const
{
	return victim && m_ra3AimedAt == victim->getID();
}

//-------------------------------------------------------------------------------------------------
Bool RA3Weapon::ra3PreFireRequestMatured( const Object *source, const Object *victim )
{
	if ( CSE_LOGIC_ENV("CSE_RA3_PREFIRE_LATENCY_OLD") && CSE_LOGIC_ENV("CSE_RA3_PREFIRE_LATENCY_OLD")[0] == '1' )
		return TRUE;
	if ( !TheGlobalData->m_ra3Only || !ra3Template()->hasRA3Times() || getStatus() != READY_TO_FIRE || !ra3WantsPreFire( victim, source ) )
		return TRUE;
	if ( source == nullptr || CustomSageRules::ruleSetOf( source ) != CustomSageRules::RULESET_RA3 )
		return TRUE;
	if ( !CustomSageRules::has( CustomSageRules::FEATURE_NEW_PHYSICS ) && !CustomSageRules::has( CustomSageRules::FEATURE_RA3_STATE_MACHINE ) )
		return TRUE;
	ra3NoteRequest();
	return m_ra3RequestBefore != 0 && m_ra3RequestBefore + 1 == TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
void RA3Weapon::ra3NoteRequest() const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if ( m_ra3RequestFrame == now )
		return;
	m_ra3RequestBefore = m_ra3RequestFrame;
	m_ra3RequestFrame = now;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E202 12-07, 8b-3, the 12-07 scoping note's 8b: WEAPON_TARGETSYNC, PREFIRE_STATUS, PREATTACK_ROF) see Weapon.h */
//-------------------------------------------------------------------------------------------------
Bool RA3Weapon::ra3TargetSyncOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_WEAPON_TARGETSYNC_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool RA3Weapon::ra3PrefireStatusOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_PREFIRE_STATUS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1') && RA3AIUpdateInterface::ra3FiringStatusOn();
}

Bool RA3Weapon::ra3PreAttackRofOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_PREATTACK_ROF_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E202) CSE_RA3_TARGETSYNC_LOG=1: [tsync] lines (prints only)
static Bool ra3TargetSyncLog()
{
	static const Bool on = getenv("CSE_RA3_TARGETSYNC_LOG") != nullptr && getenv("CSE_RA3_TARGETSYNC_LOG")[0] == '1';
	return on;
}

void RA3Weapon::ra3MarkTargetLost(const Object *owner)
{
	if (owner == nullptr || !ra3TargetSyncOn())
		return;
	if (!m_ra3TargetLost)
	{
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(owner);
		m_ra3SyncKind = ai ? ai->ra3SlotTarget(m_wslot, m_ra3SyncID, m_ra3SyncPos) : 0;
		m_ra3TargetLost = TRUE;
		if (ra3TargetSyncLog())
			fprintf(stderr, "[tsync] f%u %u %s: %s lost (+0x5C -1), the cache %s %u\n", TheGameLogic->getFrame(), (unsigned)owner->getID(),
				owner->getTemplate()->getName().str(), getName().str(), m_ra3SyncKind == 1 ? "object" : m_ra3SyncKind == 2 ? "point" : "none",
				(unsigned)(m_ra3SyncKind == 1 ? m_ra3SyncID : INVALID_ID));
	}
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(owner)))
		ai->ra3WakeNow();
}


Bool RA3Weapon::ra3TargetSyncStep(Object *owner)
{
	if (owner == nullptr || !ra3TargetSyncOn())
		return FALSE;
	Bool any = FALSE;
	const RA3WeaponSet &set = RA3WeaponSet::of(owner);
	const Int weapons = steppedWeapons();
	for (Int k = 0; k < weapons; ++k)
		if (const RA3Weapon *c = RA3Weapon::of(owner->getWeaponInWeaponSlot((WeaponSlotType)k)))
			if (c->m_ra3TargetLost && set.ra3StepTakes(k))
				any = TRUE;
	if (!any)
		return FALSE;
	// (R48-A2, E2; R48T-13, E3) the weapon set's update (mask 0x8, or Uprising ActiveWhenDisabledBy)
	if (!RA3AIUpdateInterface::ra3ObjectWeaponSetAllowsDisabled(owner))
		return TRUE;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(owner);
	const UnsignedInt now = TheGameLogic->getFrame();
	Bool still = FALSE;
	for (Int k = 0; k < weapons; ++k)
	{
		RA3Weapon *w = RA3Weapon::of(owner->getWeaponInWeaponSlot((WeaponSlotType)k));
		if (w == nullptr || !w->m_ra3TargetLost || !set.ra3StepTakes(k))
			continue;
		ObjectID id = INVALID_ID;
		Coord3D pos = { 0.0f, 0.0f, 0.0f };
		const Int kind = ai ? ai->ra3SlotTarget((WeaponSlotType)k, id, pos) : 0;
		// 75A070: a target or none against the cache's, another object, or another point (4FDC00) -> synced: +0x5C from the target
		const Bool changed = kind != w->m_ra3SyncKind || (kind == 1 && id != w->m_ra3SyncID) ||
			(kind == 2 && (pos.x != w->m_ra3SyncPos.x || pos.y != w->m_ra3SyncPos.y || pos.z != w->m_ra3SyncPos.z));
		if (changed)
		{
			w->m_ra3TargetLost = FALSE;
			if (ra3TargetSyncLog())
				fprintf(stderr, "[tsync] f%u %u %s: %s found again (the target %s %u)\n", now, (unsigned)owner->getID(),
					owner->getTemplate()->getName().str(), w->getName().str(), kind == 1 ? "object" : kind == 2 ? "point" : "none",
					(unsigned)(kind == 1 ? id : INVALID_ID));
			continue;
		}
		still = TRUE;
		// 6F9100 (6F9110): its PreFire under way reads -1 -> -2, back to Ready
		if (w->getStatus() == PRE_ATTACK)
		{
			w->ra3CancelPreFire(owner);
			if (ra3TargetSyncLog())
				fprintf(stderr, "[tsync] f%u %u %s: %s PreFire ended (still lost)\n", now, (unsigned)owner->getID(),
					owner->getTemplate()->getName().str(), w->getName().str());
		}
	}
	return still;
}

void RA3Weapon::ra3SyncAt(const Object *owner, const Object *victim, const Coord3D *pos)
{
	if (!m_ra3TargetLost || owner == nullptr)
		return;
	const Int kind = victim ? 1 : pos ? 2 : 0;
	const Bool changed = kind != m_ra3SyncKind || (kind == 1 && victim->getID() != m_ra3SyncID) ||
		(kind == 2 && (pos->x != m_ra3SyncPos.x || pos->y != m_ra3SyncPos.y || pos->z != m_ra3SyncPos.z));
	if (!changed)
		return;
	m_ra3TargetLost = FALSE;
	if (ra3TargetSyncLog())
		fprintf(stderr, "[tsync] f%u %u %s: %s found again at its request (the target %s %u)\n", TheGameLogic->getFrame(),
			(unsigned)owner->getID(), owner->getTemplate()->getName().str(), getName().str(), kind == 1 ? "object" : kind == 2 ? "point" : "none",
			(unsigned)(kind == 1 ? victim->getID() : INVALID_ID));
}

void RA3Weapon::ra3CancelPreFire(const Object *owner)
{
	setPreAttackFinishedFrame(0);
	clearRA3Aim();
	ra3Enter();
	ra3PreFireCut(owner);
	if (owner == nullptr || !ammoStateOn() || !ra3ReacquireOrderOn() || ra3Template()->getRA3ReAcquire() != RA3_REACQUIRE_PER_CLIP)
		return;
	if (const Object *victim = ra3SlotVictim())
		if (!victim->isEffectivelyDead())
			ra3Reacquire(owner, victim);
}

void RA3Weapon::ra3PreFireCut(const Object *owner)
{
	if (owner == nullptr || !ra3Template()->hasRA3Times() || !ra3PrefireStatusOn() || owner->getWeaponInWeaponSlot(m_wslot) != this)
		return;
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(const_cast<Object *>(owner)))
		ai->ra3EndPreFireFiring( m_wslot );
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E221 12-12, the third cycle's 10'-a: COIL-PT-1, LOS-10-1 (b), PREFIRE_ABORT) see Weapon.h */
//-------------------------------------------------------------------------------------------------
/// (E221, COIL-PT-1) the point a PreFire is asked about now (ra3WantsPreFireAt, ra3PreFireRequestMaturedAt, preFireWeaponAt), read by
/// ra3WantsPreFire and preFireWeapon when they have no victim; nullptr outside those calls (the HEAD's ways as they were)
static const Coord3D *s_ra3PreFirePoint = nullptr;
struct Ra3PreFirePointScope
{
	const Coord3D *before;
	explicit Ra3PreFirePointScope( const Coord3D *pos ) : before( s_ra3PreFirePoint ) { s_ra3PreFirePoint = pos; }
	~Ra3PreFirePointScope() { s_ra3PreFirePoint = before; }
};

Bool RA3Weapon::ra3PointPreFireOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_POINT_PREFIRE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool RA3Weapon::rauPointPreFireOn() const
{
	if (m_template == nullptr || !ra3Template()->isRA3FromUprising())
		return FALSE;
	const char *rauCompatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
	const char *rauWpnOld = CSE_LOGIC_ENV("CSE_RAU_WEAPON_MISC_OLD");
	return !(rauCompatOld != nullptr && rauCompatOld[0] == '1') && !(rauWpnOld != nullptr && rauWpnOld[0] == '1');
}

Bool RA3Weapon::ra3PreAttackWeaponOn() const
{
	if (rauPointPreFireOn())
		return TRUE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PREATTACK_WEAPON_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(old != nullptr && old[0] == '1');
}

/// (E221) CSE_RA3_PREFIRE_LOG=1: [prefire] lines (prints only)
static Bool ra3PreFireLog()
{
	static const Bool on = getenv("CSE_RA3_PREFIRE_LOG") != nullptr && getenv("CSE_RA3_PREFIRE_LOG")[0] == '1';
	return on;
}

Bool RA3Weapon::ra3AimedAtPoint( const Coord3D *pos ) const
{
	return m_ra3AimedPointOn && pos != nullptr && pos->x == m_ra3AimedPoint.x && pos->y == m_ra3AimedPoint.y && pos->z == m_ra3AimedPoint.z;
}

void RA3Weapon::ra3AimAtPoint( const Coord3D &pos )
{
	if( !ra3AimedAtPoint( &pos ) && !shotRecordOn() )
		m_ra3ShotsAtAimed = 0;	// (as an object's: another target, none at it yet)
	m_ra3AimedAt = INVALID_ID;
	m_ra3AimedPointOn = TRUE;
	m_ra3AimedPoint = pos;
}

Bool RA3Weapon::ra3WantsPreFireAt( const Coord3D *pos, const Object *source ) const
{
	if( pos == nullptr || !ra3Template()->hasRA3Times() )
		return FALSE;
	Ra3PreFirePointScope scope( pos );
	return ra3WantsPreFire( nullptr, source );
}

Bool RA3Weapon::ra3PreFireRequestMaturedAt( const Object *source, const Coord3D *pos )
{
	Ra3PreFirePointScope scope( pos );
	return ra3PreFireRequestMatured( source, nullptr );
}

void RA3Weapon::preFireWeaponAt( const Object *source, const Coord3D *pos )
{
	{
		Ra3PreFirePointScope scope( pos );
		preFireWeapon( source, nullptr );
	}
	if( ra3PreFireLog() && source != nullptr && pos != nullptr )
		fprintf(stderr, "[prefire] f%u %u %s %s: at the point %.2f %.2f %.2f: %s (%d frames)\n", TheGameLogic->getFrame(),
			(unsigned)source->getID(), source->getTemplate()->getName().str(), getName().str(), pos->x, pos->y, pos->z,
			TheGameLogic->getFrame() < m_whenPreAttackFinished ? "its PreFire" : "no PreFire", m_ra3PreAttackTotal);	// (not getStatus(): no write)
}

Bool RA3Weapon::ra3LosPreFireCancelOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_LOS_PREFIRE_CANCEL_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E221) CSE_RA3_UNIT_LOS_SHOT_LOG=1 (E200's): the [losshot] line of the mark too (prints only)
static Bool ra3LosShotLog()
{
	static const Bool on = getenv("CSE_RA3_UNIT_LOS_SHOT_LOG") != nullptr;
	return on;
}

void RA3Weapon::ra3NoteLosRefused( const Object *owner ) const
{
	// (its PreFire under way: getStatus()'s PRE_ATTACK test, without getStatus()'s write of m_status, which Weapon::crc reads)
	if( owner == nullptr || !ra3Template()->hasRA3Times() || !ra3LosPreFireCancelOn() || TheGameLogic->getFrame() >= m_whenPreAttackFinished )
		return;
	m_ra3LosRefusedAt = TheGameLogic->getFrame();
	if( ra3LosShotLog() )
		fprintf(stderr, "[losshot] f%u %u %s %s: in its PreFire (to f%u): marked, it ends the next frame\n", m_ra3LosRefusedAt,
			(unsigned)owner->getID(), owner->getTemplate()->getName().str(), getName().str(), m_whenPreAttackFinished);
	if( RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( const_cast<Object *>( owner ) ) )
		ai->ra3WakeNow();
}

/// CustomSageEngine (rules 4, E268 12-16, the fifth cycle's no. 4 PREFIRE_CMD_CLEAR: R52TB-14 / -15) Weapon.h
Bool RA3Weapon::ra3PreFireCmdClearOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_PREFIRE_CMD_CLEAR_OLD");
	return ra3PreFireAbortOn() && !(v != nullptr && v[0] == '1');
}

Bool RA3Weapon::ra3PreFireAbortOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_PREFIRE_ABORT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool RA3Weapon::ra3RequestedAt( UnsignedInt f ) const
{
	return f != 0 && ( m_ra3RequestFrame == f || ( m_ra3RequestFrame > f && m_ra3RequestBefore == f ) );
}

Bool RA3Weapon::ra3PreFireUnderWay() const
{
	return ra3Template()->hasRA3Times() && m_ra3PreFired && m_ra3PreAttackTotal > 0 && m_whenPreAttackFinished != 0;
}

/// its beginning stays where it was (what a command has done since is asked from there: ra3PreFireStep), and its machine goes on to its shot
Bool RA3Weapon::ra3LetGo()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if( !ra3PreFireUnderWay() || now >= m_whenPreAttackFinished )
		return FALSE;
	const Int total = m_ra3PreAttackTotal, charged = max( total - (Int)( m_whenPreAttackFinished - now ), 1 );
	m_ra3PreProgress = min( (Real)charged / (Real)total, 1.0f );
	m_whenPreAttackFinished -= (UnsignedInt)( total - charged );
	m_ra3PreAttackTotal = charged;
	m_ra3LetGoOf = total;
	m_ra3LetGo = TRUE;
	ra3Enter();
	if( ra3PreFireLog() )
		fprintf( stderr, "[prefire] f%u %s: let go after %d of %d\n", now, getName().str(), (int)charged, (int)total );
	return TRUE;
}

Bool RA3Weapon::ra3PreFireDueNow( const Object *owner ) const
{
	if( owner == nullptr || !ra3PreFireAbortOn() || !ra3PreFireUnderWay() || m_ra3TargetLost )
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if( now < m_whenPreAttackFinished )
		return FALSE;
	// the latch the step read this frame; before it this frame (a neutral FIRE in the AI update): the frame the step last ran, or its begin
	const UnsignedInt begun = m_whenPreAttackFinished - (UnsignedInt)m_ra3PreAttackTotal;
	const UnsignedInt latch = m_ra3PreFireStepAt == now ? m_ra3PreFireLatch : m_ra3PreFireStepAt > begun ? m_ra3PreFireStepAt : begun;
	return ra3RequestedAt( latch );
}

Int RA3Weapon::ra3AimedTargetFor( Object *owner, Object *&victim, Coord3D &pos ) const
{
	victim = nullptr;
	if( owner == nullptr )
		return 0;
	Object *aimed = m_ra3AimedAt != INVALID_ID ? TheGameLogic->findObjectByID( m_ra3AimedAt ) : nullptr;
	if( m_ra3AimedAt != INVALID_ID && ( aimed == nullptr || aimed->isEffectivelyDead() ) )
		return 0;	// (+92 == -1: its target gone)
	if( !m_ra3PreFireBySet )
	{
		victim = aimed;
		return 3;	// (the turret's FIRE / a neutral attack's: its own state leaves it, and ends it, when its target goes)
	}
	// whether the slot's record is still on it is ra3ReacquireStep's question (75A070): a change lets go of the request, which ends the
	// PreFire. Asked here against the AI's own target it ended every PreFire (e221fk2: ra3SyncTarget is a point for the attack-move root and another
	// z for the ground: it ended every PreFire): the object it aimed at still there, or the point; another target at the request ends it
	// there (ra3PreFireRetarget: 75A070). An order clearing the target (R50TA-2 12096) is not followed: E221-IDA-4
	if( aimed != nullptr )
	{
		victim = aimed;
		return 1;
	}
	if( m_ra3AimedPointOn )
	{
		pos = m_ra3AimedPoint;
		return 2;
	}
	return 0;
}

void RA3Weapon::ra3PreFireRetarget( const Object *owner, const Object *victim, const Coord3D *pos )
{
	if( owner == nullptr || !m_ra3PreFireBySet || !ra3PreFireAbortOn() || !ra3PreFireUnderWay() )
		return;
	const Bool same = victim != nullptr ? m_ra3AimedAt == victim->getID() : ( pos != nullptr && ra3AimedAtPoint( pos ) );
	if( same )
		return;
	ra3CancelPreFire( owner );
	m_ra3Asked = FALSE;
	m_ra3RequestFrame = 0;	// (75A070 clears the latch: a PreFire at the new target not before the next frame)
	m_ra3RequestBefore = 0;
	if( ra3PreFireLog() )
		fprintf(stderr, "[prefire] f%u %u %s %s: PreFire ended (its target changed at the request)\n", TheGameLogic->getFrame(),
			(unsigned)owner->getID(), owner->getTemplate()->getName().str(), getName().str());
}

/// (E221, PREFIRE_ABORT; R50TA-2 f-4) the weapon set's own PreFire due: its shot as weaponSetFireNow's (the firing condition, the shot),
/// asked no gate of this frame (7AD200's machine step before 759DF0), the range neither (7AD5F0 -> 79BDE0 asks none: r27 D S-5b (b), E1;
/// E232's ra3NoRange)
Bool RA3Weapon::ra3AskedBefore() const
{
	return m_ra3RequestBefore != 0 && m_ra3RequestBefore + 1 == TheGameLogic->getFrame();
}

static Bool unseenFireOn()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_UNSEEN_FIRE_OLD" ) );
}

static void ra3PreFireShot( Object *owner, Object *victim, const Coord3D *pos )
{
	s_ra3Unseen = victim == nullptr && pos != nullptr && unseenFireOn() && !RA3FireRound::placeSeen( owner, owner->getCurrentWeapon(), pos );
	if( !RA3Weapon::ra3FireMcAfter( owner ) )	// (rules 4, E201 12-07, 8b-2 FIRE_MC_AFTER: after the shot, below)
		owner->setFiringConditionForCurrentWeapon();
	if( victim != nullptr )
		owner->fireCurrentWeapon( victim, TRUE );
	else if( pos != nullptr )
		owner->fireCurrentWeapon( pos, TRUE );
	s_ra3Unseen = FALSE;
	if( RA3Weapon::ra3FireMcAfter( owner ) )
		owner->setFiringConditionForCurrentWeapon();
}

/** CLIP_STRAIGHT (79BDE0, 742510, 7136A0, 6DC1F0; E1 + E2): a shot that was asked for, and those that no time parts from it: its Fire and its CoolDown are over
	as they begin, the request is still there, so the next one goes in the same step, at the same target, dead by now or not: the second of a clip of two (the Stingray's
	gun, the leeched Tesla coil, the Brighton coastal gun: all there are in a unit's slots). One
	that has to aim again first (PER_SHOT and its like) begins that, unless its target is gone (7AD3E0), and goes on when it takes no time. At most 19 states are
	entered in a step (6016A0):
	fromReady: the first of them is its PreFire. CSE_RA3_CLIP_STRAIGHT_OLD=1: the first shot alone, the next asked for again */
static void ra3ShotAndItsClip( Object *owner, Object *victim, const Coord3D *pos, Bool fromReady )
{
	const Int DEPTH = 19;
	const UnsignedInt now = TheGameLogic->getFrame();
	RA3Weapon *weapon = RA3Weapon::of( owner->getCurrentWeapon() );
	const Int kept = weapon != nullptr ? weapon->ra3StraightFrom( now ) : 0;
	Int entered = kept != 0 ? kept : fromReady ? 2 : 1;
	ra3PreFireShot( owner, victim, pos );
	if (weapon == nullptr || !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_CLIP_STRAIGHT_OLD" ) ))
		return;
	for (;;)
	{
		if (RA3Weapon::of( owner->getCurrentWeapon() ) != weapon || weapon->getLastShotFrame() != now || weapon->getStatus() != READY_TO_FIRE ||
			weapon->getMaxShotCount() <= 0 || weapon->ra3TargetLost() || owner->isEffectivelyDead())
			return;
		const Int clip = weapon->getClipSize();
		const UnsignedInt left = weapon->getRemainingAmmo();
		if (left == 0 || ( clip > 0 && (Int)left >= clip ))		// (out of rounds, or loaded anew: its Reload is over, that is another round of the machine)
			return;
		const Bool aims = victim != nullptr ? weapon->ra3WantsPreFire( victim, owner ) : weapon->ra3WantsPreFireAt( pos, owner );
		if (aims && victim != nullptr && ( victim->isEffectivelyDead() || victim->isDestroyed() ))
			return;		// (7AD3E0: 747130 finds none; the request is off, the machine Ready)
		const Int states = aims ? 3 : 2;		// (CoolDown, PreFire, Fire)
		if (entered + states > DEPTH)
		{
			weapon->ra3StraightStops( now, states - ( DEPTH - entered ) );
			return;
		}
		entered += states;
		if (aims)
		{
			if (victim != nullptr)
				weapon->preFireWeapon( owner, victim );
			else
				weapon->preFireWeaponAt( owner, pos );
			weapon->ra3MarkPreFireBySet();
			if (weapon->getStatus() == PRE_ATTACK)
				return;
		}
		ra3PreFireShot( owner, victim, pos );
		if (clip > 0 && weapon->getRemainingAmmo() == left)
			return;
	}
}

/// (75A070, 759DF0; E1) the first that asks in an update is the one (ours: a slot may be asked for more than once in it)
void RA3Weapon::ra3Ask( const Object *victim, const Coord3D *pos )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_ra3Asked && m_ra3AskedOn == now)
		return;
	m_ra3Asked = TRUE;
	m_ra3AskedOn = now;
	m_ra3AskedAt = victim != nullptr ? victim->getID() : INVALID_ID;
	if (pos != nullptr)
		m_ra3AskedPlace = *pos;
}

/** SHOT_GOES (7AD200, E1): a weapon that is Ready, a CoolDown just over too (6DC1F0), and asked for (75A460) goes on to its PreFire (7AD3E0) and, with none,
	to its Fire (7AD5F0): 79BDE0 asks nothing of an object, of a place that it is in view (7F7A40). Whether it is still in reach, aimed at and seen
	was asked when the shot was. Every one's asking is over then */
void RA3Weapon::ra3ReadyStep( Object *owner )
{
	RA3WeaponSet &set = RA3WeaponSet::of( owner );
	for( Int k = 0; k < RA3_WEAPONSLOT_COUNT; ++k )
	{
		RA3Weapon *w = RA3Weapon::of(owner->getWeaponInWeaponSlot( (WeaponSlotType)k ));
		if( w == nullptr || !w->m_ra3Asked || !set.ra3StepTakes( k ) )
			continue;
		w->m_ra3Asked = FALSE;
		// (6F9100) a PreFire that is over is ra3PreFireStep's
		if( w->getStatus() != READY_TO_FIRE || w->m_ra3TargetLost || ( ra3PreFireAbortOn() && w->m_ra3PreFireBySet && w->ra3PreFireUnderWay() ) )
			continue;
		Object *victim = w->m_ra3AskedAt != INVALID_ID ? TheGameLogic->findObjectByID( w->m_ra3AskedAt ) : nullptr;
		if( w->m_ra3AskedAt != INVALID_ID && ( victim == nullptr || victim->isEffectivelyDead() ) )
			continue;
		const Coord3D place = w->m_ra3AskedPlace;
		if( victim != nullptr ? w->ra3WantsPreFire( victim, owner ) : ( ra3PointPreFireOn() && w->ra3WantsPreFireAt( &place, owner ) ) )
		{
			if( victim != nullptr )
				w->preFireWeapon( owner, victim );
			else
				w->preFireWeaponAt( owner, &place );
			w->ra3MarkPreFireBySet();
			if( w->getStatus() == PRE_ATTACK )
				continue;
		}
		if( victim == nullptr && !unseenFireOn() && !RA3FireRound::placeSeen( owner, w, &place ) )
			continue;
		const WeaponLockType lock = set.ra3LockNow();
		const Int hand = owner->getCurrentWeapon() != w ? set.ra3TakeInHand( k ) : -1;
		ra3ShotAndItsClip( owner, victim, victim == nullptr ? &place : nullptr, TRUE );
		if( hand >= 0 && owner->getCurrentWeapon() == w )
		{
			set.ra3TakeInHand( hand );
			set.ra3LockAs( lock );
		}
		if( owner->isEffectivelyDead() )
			return;
	}
}

void RA3Weapon::ra3PreFireStep( Object *owner )
{
	if( owner == nullptr || owner->isEffectivelyDead() )
		return;
	const Bool abortOn = ra3PreFireAbortOn(), losOn = ra3LosPreFireCancelOn();
	if( !abortOn && !losOn )
		return;
	// (R48-A2, E2; R48T-13, E3) the weapon set's update (mask 0x8, or Uprising ActiveWhenDisabledBy): kept till then
	if( !RA3AIUpdateInterface::ra3ObjectWeaponSetAllowsDisabled( owner ) )
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool everySlot = RA3WeaponSet::ra3EverySlotOn();
	const Int slots = everySlot ? RA3_WEAPONSLOT_COUNT : WEAPONSLOT_COUNT;
	for( Int k = 0; k < slots; ++k )
	{
		RA3Weapon *w = RA3Weapon::of(owner->getWeaponInWeaponSlot( (WeaponSlotType)k ));
		if( w == nullptr || !w->ra3Template()->hasRA3Times() || !RA3WeaponSet::of( owner ).ra3StepTakes( k ) )
			continue;
		const UnsignedInt marked = w->m_ra3LosRefusedAt;
		if( marked != 0 && marked < now )
			w->m_ra3LosRefusedAt = 0;
		if( !w->ra3PreFireUnderWay() )
			continue;
		const UnsignedInt finish = w->m_whenPreAttackFinished;
		if( abortOn )
		{
			const UnsignedInt begun = finish - (UnsignedInt)w->m_ra3PreAttackTotal;
			if( begun >= now )
				continue;	// (begun this frame: its request is this frame's)
			// 6F9100: the latch +96 is the request of the frame the weapon set last ran (7AD200 pushes the machines before 759DF0 sets it)
			const UnsignedInt latch = w->m_ra3PreFireStepAt > begun ? w->m_ra3PreFireStepAt : begun;
			w->m_ra3PreFireStepAt = now;
			w->m_ra3PreFireLatch = latch;
			Object *victim = nullptr;
			Coord3D pos = { 0.0f, 0.0f, 0.0f };
			const Int kind = w->ra3AimedTargetFor( owner, victim, pos );
			const char *why = !w->ra3RequestedAt( latch ) ? "no request" : kind == 0 ? "its target gone" :
				w->m_ra3TargetLost ? "its target lost" : nullptr;
			// CustomSageEngine (rules 4, E268 12-16, the fifth cycle's no. 4 PREFIRE_CMD_CLEAR: R52TB-14 / -15, t52a, E3; 837E90 / 75A070, E1) the
			// weapon set's own PreFire at an object (kind 1; a point's, the turret's / a neutral FIRE's not: e221fk2): a command since it
			// began cleared the AI's target, and neither an attack command at this object nor the chooser's scan (its timer due) gave it
			// back: it ends now, no round spent (35860 -> 35862); given back: on (35926 -> 35928), with no request of its own asked
			// while the scan's target stands. CSE_RA3_PREFIRE_CMD_CLEAR_OLD=1: the order not followed
			if( kind == 1 && w->m_ra3PreFireBySet && ra3PreFireCmdClearOn() && ( why == nullptr || !w->ra3RequestedAt( latch ) ) )
				if( RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(owner) )
				{
					UnsignedInt ra3Note[4] = { 0, 0, 0, 0 };
					const Int ra3Cleared = ra3Ai->ra3OrderClearedFor( victim->getID(), begun, ra3Note );
					if( ra3Cleared == 1 )
						why = "its target cleared by a command, not found again";
					if( ra3Cleared != 0 && ra3PreFireLog() )
						fprintf(stderr, "[prefire] f%u %u %s %s: a command at f%u cleared its target %u: %s (way %u, the scan due f%u, stood %u)\n", now,
							(unsigned)owner->getID(), owner->getTemplate()->getName().str(), w->getName().str(), ra3Note[1], (unsigned)victim->getID(),
							ra3Cleared == 2 ? "the same one again, its PreFire goes on" : "not found again", ra3Note[0], ra3Note[2], ra3Note[3]);
					// (837E90 wrote the record's target again: 7AD200 asks for it each frame) the scan gave it back: no request of the
					// command's own state is needed for the rest of this PreFire (ra3OrderKeeps; till the next command)
					// PREFIRE_KEPT (7AD200, 759DF0; E1): its slot asks again in each update, with all that is asked of a shot (does it move, is it in
					// reach, seen, aimed at): asked here for what no state of its AI asks for now. Before (=1): goes on, nothing asked
					const Bool keeps = ra3Cleared != 1 && ra3Ai->ra3OrderKeeps( victim->getID(), begun );
					const Bool asks = ra3Ai->ra3ShotsGo() && RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_PREFIRE_KEPT_OLD" ) );
					if( keeps && !asks && !w->ra3RequestedAt( latch ) )
						why = w->m_ra3TargetLost ? "its target lost" : nullptr;
					if( keeps && asks && why == nullptr && now < finish )
					{
						const Int held = owner->getCurrentWeapon() != w ? RA3WeaponSet::of( owner ).ra3TakeInHand( k ) : -1;
						RA3FireRound::fireNow( owner, victim, nullptr );
						if( held >= 0 )
							RA3WeaponSet::of( owner ).ra3TakeInHand( held );
					}
				}
			// (6F9100, 7AD5F0, E1) let go: its request still there and its target too, it fires in this step; whether its turret is on the aim now is
			// not asked, only the request asks that. (A turret's or a neutral FIRE's else fires it itself, in the frame it is due)
			const Bool letGo = w->m_ra3LetGo && now >= finish;
			if( now >= finish )
				w->m_ra3LetGo = FALSE;
			// (6F9100, E1) how much of it was charged is reckoned in this step, not when it was told to let go (CSE_RA3_LETGO_FIRST_OLD=1: then)
			const char *firstOld = letGo ? CSE_LOGIC_ENV("CSE_RA3_LETGO_FIRST_OLD") : nullptr;
			if( letGo && !(firstOld != nullptr && firstOld[0] == '1') )
				w->m_ra3PreProgress = min( (Real)( now - begun ) / (Real)max( w->m_ra3LetGoOf, 1 ), 1.0f );
			if( why == nullptr && now >= finish )
			{
				if( letGo || ( w->m_ra3PreFireBySet && ( everySlot || owner->getCurrentWeapon() == w ) && ( kind == 1 || kind == 2 ) ) )
				{
					// (R50TA-2, f-4) due with the latch: the shot now, from where this frame's move put it (the round), whatever its gates
					// (7AD200) another slot's too: put in hand for it
					const Int hand = owner->getCurrentWeapon() != w ? RA3WeaponSet::of( owner ).ra3TakeInHand( k ) : -1;
					if( letGo )		// (no request of its slot's)
						ra3PreFireShot( owner, victim, kind == 2 ? &pos : w->m_ra3AimedPointOn ? &w->m_ra3AimedPoint : nullptr );
					else
						ra3ShotAndItsClip( owner, victim, kind == 2 ? &pos : nullptr, FALSE );
					if( hand >= 0 )
						RA3WeaponSet::of( owner ).ra3TakeInHand( hand );
					if( ra3PreFireLog() )
						fprintf(stderr, "[prefire] f%u %u %s %s: PreFire over, the request at f%u: %s from %.2f %.2f\n", now, (unsigned)owner->getID(),
							owner->getTemplate()->getName().str(), w->getName().str(), latch, w->m_ra3PreFired ? "not fired" : "fired",
							owner->getPosition()->x, owner->getPosition()->y);
					if( !w->m_ra3PreFired )
						continue;
					why = "its shot not fired";
				}
				else if( now > finish )
					why = "over, not fired";	// (a turret's / a neutral FIRE's: its state fires it in the frame it is due)
			}
			if( why == nullptr )
				continue;
			w->ra3CancelPreFire( owner );
			if( ra3PreFireLog() )
				fprintf(stderr, "[prefire] f%u %u %s %s: PreFire ended (%s; the request read f%u, due f%u)\n", now, (unsigned)owner->getID(),
					owner->getTemplate()->getName().str(), w->getName().str(), why, latch, finish);
			continue;
		}
		// LOS_PREFIRE_CANCEL alone: marked in an earlier frame, no request since, its PreFire under way then (6F9100's -2)
		if( marked == 0 || marked >= now || w->m_ra3RequestFrame >= marked || finish <= marked )
			continue;
		w->ra3CancelPreFire( owner );
		if( ra3LosShotLog() || ra3PreFireLog() )
			fprintf(stderr, "[losshot] f%u %u %s %s: PreFire ended (its request refused by the view at f%u)\n", now, (unsigned)owner->getID(),
				owner->getTemplate()->getName().str(), w->getName().str(), marked);
	}
	// (rules 4, E268 12-16, PREFIRE_CMD_CLEAR) the command noted is judged: through with it
	if( abortOn && ra3PreFireCmdClearOn() && RA3WeaponSet::ra3StepEnds() )
		if( RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(owner) )
			ra3Ai->ra3OrderClearDone();
}

Bool RA3Weapon::ra3PreFirePending( const Object *owner )
{
	if( owner == nullptr )
		return FALSE;
	const Bool abortOn = ra3PreFireAbortOn(), losOn = ra3LosPreFireCancelOn();
	if( !abortOn && !losOn )
		return FALSE;
	const Int slots = RA3WeaponSet::ra3EverySlotOn() ? RA3_WEAPONSLOT_COUNT : WEAPONSLOT_COUNT;
	for( Int k = 0; k < slots; ++k )
		if( const RA3Weapon *w = RA3Weapon::of(owner->getWeaponInWeaponSlot( (WeaponSlotType)k )) )
			if( ( abortOn && w->ra3PreFireUnderWay() ) || ( losOn && w->m_ra3LosRefusedAt != 0 ) )
				return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3Weapon::preFireWeapon( const Object *source, const Object *victim )
{
	Int delay;
	Bool overAtOnce = FALSE;
	// CustomSageEngine (rules 4, E145 12-04, the weapon package two: WPN-2; 75A070, E1) another target: its contact point again (any
	// ReAcquireDetailType). CSE_RA3_REACQUIRE_OLD=1: nothing
	if( victim != nullptr && victim->getID() != m_ra3AimVictim && ra3ReacquireOn() )
		ra3Reacquire( source, victim );
	if( ra3Template()->hasRA3Times() )
	{
		// (S3-2) Red Alert 3's PreFire: a random PreAttackDelay each time it aims (ra3WantsPreFire says when)
		delay = 0;
		if( ra3WantsPreFire( victim, source ) )
		{
			WeaponBonus bonus;
			computeBonus( source, 0, bonus );
			// CustomSageEngine (rules 4, E202 12-07, 8b-3 PREATTACK_ROF: R47A-14; 7AD3E0 -> 7132E0 -> 6F8FE0, as the other three times, E1 + E2) the
			// PreFire's frames: the one draw divided by the rate of fire, truncated (a rate of 0: 0, AM-5), not times the PRE_ATTACK
			// bonus. CSE_RA3_PREATTACK_ROF_OLD=1: as before
			// (E240 12-12, L8: t50a f-3 = r50_t50a_result_A 4-1 / 4-3 / 4-5 (R50TA-9 / 11 / 13), E3: the PreFire trunc(draw / rate) 219 of 220;
			// the rate read as the state is entered, not again while it runs; the hero's 1.2: 2 -> 1, the cryo half-freeze's 0.4 / 0.6: 8 -> 20 /
			// 13) the rule above sampled in the original: no longer a 0-sample rule (the comment only)
			delay = ra3PreAttackRofOn()
				? ra3Template()->getRA3Frames( RA3WeaponTemplate::RA3_TIME_PREATTACK, bonus.getField( WeaponBonus::RATE_OF_FIRE ) )
				: ra3Template()->getRA3PreAttackFrames( bonus.getField( WeaponBonus::PRE_ATTACK ) );
			// CustomSageEngine (rules 4, E145 12-04, the weapon package two: BHR-2; 7AD3E0 / R45C-3, E1 + E2) its owner's charge at the
			// PreFire's start: CHARGING -> (1 - charge) of it (a double product, truncated) and the charge again from 0;
			// OVERCHARGING -> none (the shot at once). CSE_RA3_CHARGE_WEAPON_OLD=1: as before
			if( RA3ChargeWeaponUpdate::hasCharge( source ) )
			{
				if( RA3WeaponStatuses::isOn( source, "CHARGING_WEAPON" ) )
				{
					delay = (Int)( ( 1.0 - (double)RA3ChargeWeaponUpdate::chargeOf( source ) ) * (double)delay );
					RA3ChargeWeaponUpdate::chargeReset( const_cast<Object *>( source ) );
				}
				else if( RA3WeaponStatuses::isOn( source, "OVERCHARGING_WEAPON" ) )
					delay = 0;
			}
			// (7AD3E0's last step, 6F9100; E1) told to let go before it charged: over as it is entered, nothing of it charged, so its shot, in this very step,
			// does no harm (742380, 7AD680: its damage times 0). Before (CSE_RA3_LETGO_FIRST_OLD=1): in the next frame, with one frame's charge
			if( delay > 0 && RA3WeaponStatuses::isOn( source, "PREEMPT_PRE_ATTACK" ) && RA3PrematureDischargeSpecialPower::ownSteps() )
			{
				const char *firstOld = CSE_LOGIC_ENV("CSE_RA3_LETGO_FIRST_OLD");
				overAtOnce = !(firstOld != nullptr && firstOld[0] == '1');
				if( overAtOnce )
					m_ra3PreProgress = 0.0f;
				else if( delay > 1 )
				{
					m_ra3PreProgress = 1.0f / (Real)delay;
					delay = 1;
				}
			}
			m_ra3PreFired = TRUE;
			m_ra3PreAttackTotal = delay;
			m_ra3PreFireBySet = FALSE;	// CustomSageEngine (rules 4, E221 12-12, 10'-a PREFIRE_ABORT) the weapon set's only once it says so (ra3MarkPreFireBySet)
		}
	}
	else
		delay = getPreAttackDelay( source, victim );
	if( victim )
	{
		if( m_ra3AimedAt != victim->getID() && !shotRecordOn() )
			m_ra3ShotsAtAimed = 0;	// (IDA round 14) another target: none at it yet
		m_ra3AimedAt = victim->getID();// (CustomSageEngine, Red Alert 3) aimed at it: hasRA3AimedAt
		m_ra3AimedPointOn = FALSE;	// CustomSageEngine (rules 4, E221 12-12, 10'-a COIL-PT-1) no point aimed at (read only with CSE_RA3_POINT_PREFIRE_OLD unset)
	}
	// CustomSageEngine (rules 4, E221 12-12, 10'-a COIL-PT-1) a point's PreFire (preFireWeaponAt; never else): that point aimed at (ra3AimAtPoint)
	if( victim == nullptr && s_ra3PreFirePoint != nullptr )
		ra3AimAtPoint( *s_ra3PreFirePoint );
	if( delay > 0 )
	{
		setStatus( PRE_ATTACK );
		setPreAttackFinishedFrame( TheGameLogic->getFrame() + delay );
		ra3Enter();
		RA3WeaponSounds::preFires( source, this );
		if( source != nullptr && source->getWeaponInWeaponSlot( m_wslot ) == this && RA3ObjectExtension::preFireBegins( source ) )	// (727740: before 14 is on)
			m_ra3Shown = -1;
		// CustomSageEngine (rules 4, E202 12-07, 8b-3 PREFIRE_STATUS: R47A-15, 727740 puts 14 on as a PreFire of more than 0 frames begins, 7424D0
		// takes it off at its end, 7AD5F0 puts it on again at the shot in the same update, E1; R47T3-10 61 / 61, E3) the owner's
		// IS_FIRING_WEAPON over the PreFire: its own weapon set's weapon, Red Alert 3's times, an AI (ra3NoteFiring: off at the PreFire's
		// end unless the shot moves it on; cut short: ra3PreFireCut). CSE_RA3_PREFIRE_STATUS_OLD=1 (or CSE_RA3_FIRING_STATUS_OLD=1): not
		if( ra3Template()->hasRA3Times() && ra3PrefireStatusOn() && source != nullptr && source->getWeaponInWeaponSlot( m_wslot ) == this )
			if( RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( const_cast<Object *>( source ) ) )
				ai->ra3NoteFiring( TheGameLogic->getFrame() + (UnsignedInt)delay, m_wslot );
		// RAU 1.0 E2 (0x007BE5C0 -> 0x007B5FA0) & RA3 1.12 E1 + E2 (E275 PREATTACK_WEAPON: WPN-8 / WC16-9, 7AD3E0 -> 79FAC0):
		// when pre-attack delay > 0, fires PreAttackWeapon as a temporary weapon from source toward victim / target point.
		if( ra3PreAttackWeaponOn() && ra3Template()->getRA3PreAttackWeaponName().isNotEmpty() && source != nullptr && TheRA3WeaponStore != nullptr )
		{
			if( const RA3WeaponTemplate *preTmpl = TheRA3WeaponStore->findRA3WeaponTemplate( ra3Template()->getRA3PreAttackWeaponName() ) )
			{
				if( victim != nullptr )
					TheRA3WeaponStore->createAndForceFireTempWeapon( preTmpl, source, const_cast<Object *>( victim ) );
				else if( s_ra3PreFirePoint != nullptr )
				{
					// PREATTACK_PLACE (79FAC0, E1): at a place it goes off at the shooter's own. Before (=1), Uprising's: at that place
					const char *placeOld = CSE_LOGIC_ENV("CSE_RA3_PREATTACK_PLACE_OLD");
					const Bool there = Sage::tiberiumGame() || ra3Template()->isRA3FromUprising() || ( placeOld != nullptr && placeOld[0] == '1' );
					TheRA3WeaponStore->createAndForceFireTempWeapon( preTmpl, source, there ? s_ra3PreFirePoint : source->getPosition() );
				}
			}
		}
		// PREATTACK_FX (79FAC0's end, E2: the template's +108): PreAttackFX once, at the shooter's own drawing and as it is turned; that is its target
		// place too, its speed the WeaponSpeed as written (the King Oni's and the Tankbuster's charge). Only drawn. CSE_RA3_PREATTACK_FX_OLD=1: not
		const Drawable *drawn = source != nullptr ? source->getDrawable() : nullptr;
		const char *preFXOld = CSE_LOGIC_ENV("CSE_RA3_PREATTACK_FX_OLD");
		if( drawn != nullptr && ra3Template()->getRA3PreAttackFX() != nullptr && !(preFXOld != nullptr && preFXOld[0] == '1') )
			SageFXList::doFXPos( ra3Template()->getRA3PreAttackFX(), drawn->getPosition(), drawn->getTransformMatrix(), ra3Template()->getRA3SpeedAsWritten(),
				drawn->getPosition() );
		if( victim != nullptr && ra3Template()->hasRA3Times() && ra3Template()->getRA3ReAcquire() == RA3_REACQUIRE_PRE_SHOT && ra3PreShotAtAim() )
			ra3Reacquire( source, victim );
		if( overAtOnce )
		{
			setPreAttackFinishedFrame( TheGameLogic->getFrame() );
			ra3Enter();
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3Weapon::ra3PreFirePerTargetSetOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PREFIRE_PERTARGET_SET_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Int RA3Weapon::ra3ShotsAtTarget( const Object *victim, const Coord3D *pos ) const
{
	if (m_ra3ShotsAtAimed <= 0)
		return 0;
	if (shotRecordOn())
		return ra3ShotAtLast( victim, pos ) ? m_ra3ShotsAtAimed : 0;
	if (victim != nullptr)
		return hasRA3AimedAt( victim ) ? m_ra3ShotsAtAimed : 0;
	if (pos != nullptr)
		return ra3AimedAtPoint( pos ) ? m_ra3ShotsAtAimed : 0;
	return 0;
}

Bool RA3Weapon::ra3WantsPreFire( const Object *victim, const Object *source ) const
{
	if( !ra3Template()->hasRA3Times() )
		return victim && !hasRA3AimedAt( victim );
	if( m_ra3PreFired )
		return FALSE;
	const Int clip = ra3Template()->getClipSize();
	const Bool firstOfClip = clip > 0 && (Int)m_ammoInClip >= clip;
	const Bool fromReady = firstOfClip || TheGameLogic->getFrame() > m_whenWeCanFireAgain;
	switch( ra3Template()->getPrefireType() )
	{
		case PREFIRE_PER_SHOT:
			return TRUE;
		case PREFIRE_PER_CLIP:
			return fromReady;
		default:
			// (IDA round 14, 14.2.4: 7AD3E0) PER_TARGET (711A80, 6F8A80): unless its hardpoints have shot at this target since
			// the unit began aiming (a reload keeps that; leaving the aiming clears it), Ready or not. PER_POSITION (717AD0):
			// the original writes no new time (equal shooter position: 0; another: the field as it was, 0 in the usual run of
			// things): it does not aim
			// (E249 12-13, the third cycle's group 2 no. 20 L9: r50_result_D R50D-59, 711A80 -> 6F8A80 x 6, E2) "its hardpoints":
			// the original sums the records of the weapon set's 6 slots: RA3WeaponSet::ra3ShotsFiredAtTarget (this weapon's own only with
			// CSE_RA3_PREFIRE_PERTARGET_SET_OLD=1). The point branch below (an exact compare) the original's
			if( RA3WeaponTemplate::ra3Round14On() && ra3Template()->getRA3PreAttackPer() == 4 )
				return FALSE;
			// CustomSageEngine (rules 4, E221 12-12, 10'-a COIL-PT-1) a point (no victim: s_ra3PreFirePoint, set only by the point functions):
			// PER_TARGET as at an object with another point = another target (R50D-59: 6F8A80 compares the three parts exactly, E2); the
			// rest as an object's that it has not aimed at
			if( victim == nullptr && s_ra3PreFirePoint != nullptr )
			{
				if ( RA3WeaponTemplate::ra3Round14On() && ra3Template()->getRA3PreAttackPer() == 3 )
				{
					const Int fired = ( source != nullptr && ra3PreFirePerTargetSetOn() )
						? RA3WeaponSet::of(source).ra3ShotsFiredAtTarget( nullptr, s_ra3PreFirePoint )
						: ( ra3AimedAtPoint( s_ra3PreFirePoint ) ? m_ra3ShotsAtAimed : 0 );
					return fired <= 0;
				}
				return fromReady && !ra3AimedAtPoint( s_ra3PreFirePoint );
			}
			if( RA3WeaponTemplate::ra3Round14On() && ra3Template()->getRA3PreAttackPer() == 3 )
			{
				if ( !victim )
					return FALSE;
				const Int fired = ( source != nullptr && ra3PreFirePerTargetSetOn() )
					? RA3WeaponSet::of(source).ra3ShotsFiredAtTarget( victim, nullptr )
					: ( hasRA3AimedAt( victim ) ? m_ra3ShotsAtAimed : 0 );
				return fired <= 0;
			}
			return fromReady && victim && !hasRA3AimedAt( victim );
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3Weapon::ra3Finishing() const
{
	if( !ra3Template()->isRA3FinishAttackOnceStarted() || !RA3WeaponTemplate::ra3Round14On() )
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if( getStatus() == PRE_ATTACK || m_ra3PreFired || now < m_ra3FireUntil )
		return TRUE;
	// FINISH_ASKED (6FED50, E1): one that is Ready and whose shot was asked for, too, till its weapon set's next update. Before (=1): not
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FINISH_ASKED_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1') && getStatus() == READY_TO_FIRE &&
		m_ra3RequestFrame != 0 && m_ra3RequestFrame + 1 >= now;
}

//-------------------------------------------------------------------------------------------------
Int RA3Weapon::getRA3PreAttackTotal( const Object *source, const Object *victim ) const
{
	return ra3Template()->hasRA3Times() ? m_ra3PreAttackTotal : getPreAttackDelay( source, victim );
}

//-------------------------------------------------------------------------------------------------
Int RA3Weapon::getPreAttackDelay( const Object *source, const Object *victim ) const
{
	// Look for a reason to return zero and have no delay.
	WeaponPrefireType type = ra3Template()->getPrefireType();
	if( type == PREFIRE_PER_CLIP )
	{
		if( ra3Template()->getClipSize() > 0  &&  m_ammoInClip < ra3Template()->getClipSize() )
			return 0;// I only delay once a clip, and this is not the first shot
	}
	else if( type == PREFIRE_PER_ATTACK )
	{
		// CustomSageEngine (Red Alert 3): once for this weapon: Tanya's charge goes off a second after she has attached
		// herself to the target with another weapon
		if( source->getNumConsecutiveShotsFiredAtTarget( victim ) > 0 &&
				( !TheGlobalData->m_ra3Only || m_ra3AimedAt == victim->getID() ) )
			return 0;// I only delay once an attack, and I have already shot this guy
	}
	//else it is per shot, so it always applies

	WeaponBonus bonus;
	computeBonus(source, 0, bonus);
	return ra3Template()->getPreAttackDelay( bonus );
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": FIREPOINT, R52A-25, E2: the launch bone turns with the
/// slot turret's logical angle where the model's state has the Turret entry of the slot's ID: the Shogun's 1 / 2, the Sickle's
/// 1 / 2 / 3) the weapon slot's slot turret's angle and pitch instead of the old interface's (the first turret's: the importer puts
/// every turret slot's engine slot in the first turret's ControlledWeaponSlots, and the slot turrets are not the old interface's,
/// E254's decision 2). SLOT_BONE_ANGLE (8EE6F0, 8353F0; E1): by the turret's whole angle, which starts at its NaturalTurretAngle, wherever
/// the bone rests. Uprising's own units, and all with CSE_RA3_SLOT_BONE_ANGLE_OLD=1: a bone that rests on the natural angle's side of
/// the pivot by the angle less the natural. CSE_RA3_SLOT_TURRET_FIREPOINT_OLD=1: as before
static void ra3SlotFirePoint( const Object *launcher, WeaponSlotType wslot, const Coord3D &pivot, const Matrix3D &bone, Real &angle, Real &pitch )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SLOT_TURRET_FIREPOINT_OLD");
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(launcher);
	Real a = 0.0f, p = 0.0f, natural = 0.0f;
	if (ai == nullptr || (old != nullptr && old[0] == '1') || !ai->ra3SlotTurretAngles( wslot, &a, &p, &natural ))
		return;
	const Real dx = bone.Get_X_Translation() - pivot.x, dy = bone.Get_Y_Translation() - pivot.y;
	Bool atNatural = FALSE;
	if (natural != 0.0f && dx * dx + dy * dy > 0.0001f)
	{
		const Real boneAngle = (Real)atan2( dy, dx );
		Real d = boneAngle - natural;
		while (d > PI)
			d -= 2.0f * PI;
		while (d <= -PI)
			d += 2.0f * PI;
		const RA3Weapon *slotWpn = RA3Weapon::of(launcher->getWeaponInWeaponSlot( wslot ));
		const char *rauCompatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
		const char *rauMultiOld = CSE_LOGIC_ENV("CSE_RAU_MULTITURRET_OLD");
		const Bool rauExactRest = slotWpn != nullptr && slotWpn->getTemplate()->isRA3FromUprising() &&
			!(rauCompatOld != nullptr && rauCompatOld[0] == '1') && !(rauMultiOld != nullptr && rauMultiOld[0] == '1');
		const char *wholeOld = CSE_LOGIC_ENV("CSE_RA3_SLOT_BONE_ANGLE_OLD");
		const Bool whole = !(slotWpn != nullptr && slotWpn->getTemplate()->isRA3FromUprising()) && !Sage::tiberiumGame() &&
			!(wholeOld != nullptr && wholeOld[0] == '1');
		atNatural = rauExactRest ? (fabs( d ) < fabs( boneAngle )) : (!whole && fabs( d ) < PI / 2.0f);
	}
	static const Bool s_log = getenv("CSE_RA3_SLOT_TURRET_LOG") != nullptr && getenv("CSE_RA3_SLOT_TURRET_LOG")[0] == '1';
	if (s_log)
		fprintf(stderr, "[slotturret] f%u %u %s: slot %d's launch bone by its slot turret: angle %.1f (natural %.1f, the bone %.1f / %.1f off the pivot: %s), pitch %.1f; the old interface's %.1f\n",
			TheGameLogic->getFrame(), (unsigned)launcher->getID(), launcher->getTemplate()->getName().str(), (int)wslot, a * 57.29578f,
			natural * 57.29578f, dx, dy, atNatural ? "modelled at its natural angle: less it" : "as it is", p * 57.29578f, angle * 57.29578f);
	angle = atNatural ? a - natural : a;
	pitch = p;
}
//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E148 12-04, DRW-2) CSE_RA3_LAUNCH_TURRET_OLD=1, or not rules 4: the turret turns every launch bone as before
static Bool ra3LaunchTurretOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_LAUNCH_TURRET_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3Weapon::calcProjectileLaunchPosition(
	const Object* launcher,
	WeaponSlotType wslot,
	Int specificBarrelToUse,
	Matrix3D& worldTransform,
	Coord3D& worldPos
)
{
	if( launcher->getContainedBy() )
	{
		// If we are in an enclosing container, our launch position is our actual position.  Yes, I am putting
		// a minor case and an oft used function, but the major case is huge and full of math.
		if(launcher->getContainedBy()->getContain()->isEnclosingContainerFor(launcher))
		{
			worldTransform = *launcher->getTransformMatrix();
			Vector3 tmp = worldTransform.Get_Translation();
			worldPos.x = tmp.X;
			worldPos.y = tmp.Y;
			worldPos.z = tmp.Z;
			return;
		}
	}

	Real turretAngle = 0.0f;
	Real turretPitch = 0.0f;
	const AIUpdateInterface* ai = launcher->getAIUpdateInterface();
	WhichTurretType tur = ai ? ai->getWhichTurretForWeaponSlot(wslot, &turretAngle, &turretPitch) : TURRET_INVALID;
	//CRCDEBUG_LOG(("calcProjectileLaunchPosition(): Turret %d, slot %d, barrel %d for %s", tur, wslot, specificBarrelToUse, DescribeObject(launcher).str()));

	Matrix3D attachTransform(true);
	Coord3D turretRotPos = {0.0f, 0.0f, 0.0f};
	Coord3D turretPitchPos = {0.0f, 0.0f, 0.0f};
	const Drawable* draw = launcher->getDrawable();
	//CRCDEBUG_LOG(("Do we have a drawable? %d", (draw != nullptr)));
	if (!draw || !draw->getProjectileLaunchOffset(wslot, specificBarrelToUse, &attachTransform, tur, &turretRotPos, &turretPitchPos))
	{
		//CRCDEBUG_LOG(("ProjectileLaunchPos %d %d not found!",wslot, specificBarrelToUse));
		DEBUG_CRASH(("ProjectileLaunchPos %d %d not found!",wslot, specificBarrelToUse));
		attachTransform.Make_Identity();
		turretRotPos.zero();
		turretPitchPos.zero();
	}
	// CustomSageEngine (rules 4, E148 12-04, DRW-2: 8F40F0 8F425C / 8EE6F0; r45_result_B 2-(a) / (f); t24 E3: the Kirov's bombs) the original
	// turns the launch bone only when the model's state has a Turret entry whose TurretID is the weapon's slot ID and that slot has
	// a TurretAI (not a hardpoint): about the turret bone, R = Rz(yaw) Ry(-pitch), its place pivot + R (bone - pivot), its
	// direction R alone (the bone's own lost); else the bone as it is. The angles are its own slot's turret's (ra3SlotFirePoint). Not here, for no
	// data has them on a drawing that fires: a parent turret's yaw (8EE6F0's last turn: only the Shogun Executioner's heads have a parent, and no
	// weapon) and the place of AttachToBoneInAnotherModule. CSE_RA3_LAUNCH_TURRET_OLD=1: as before
	if (ra3LaunchTurretOn() && draw)
	{
		Coord3D pivot = {0.0f, 0.0f, 0.0f};
		if (RA3DrawableExtension::launchTurretPivot(draw, wslot, &pivot) == 1)
		{
			ra3SlotFirePoint( launcher, wslot, pivot, attachTransform, turretAngle, turretPitch );	// (E267 12-16, FIREPOINT: R52A-25)
			Matrix3D turn(true);
			turn.Translate( pivot.x, pivot.y, pivot.z );
			turn.In_Place_Pre_Rotate_Y(-turretPitch);
			turn.In_Place_Pre_Rotate_Z(turretAngle);
			turn.Translate( -pivot.x, -pivot.y, -pivot.z );
			Matrix3D bonePlace(true);
			bonePlace.Set_Translation(attachTransform.Get_Translation());
			attachTransform.mul(turn, bonePlace);
		}
	}
	else if (tur != TURRET_INVALID)
	{
		// The attach transform is the pristine front and center position of the fire point
		// We can't read from the client, so we need to reproduce the actual point that
		// takes turn and pitch into account.
		Matrix3D turnAdjustment(1);
		Matrix3D pitchAdjustment(1);

		// To rotate about a point, move that point to 0,0, rotate, then move it back.
		// Pre rotate will keep the first twist from screwing the angle of the second pitch
		pitchAdjustment.Translate( turretPitchPos.x, turretPitchPos.y, turretPitchPos.z );
		pitchAdjustment.In_Place_Pre_Rotate_Y(-turretPitch);
		pitchAdjustment.Translate( -turretPitchPos.x, -turretPitchPos.y, -turretPitchPos.z );

		turnAdjustment.Translate( turretRotPos.x, turretRotPos.y, turretRotPos.z );
		turnAdjustment.In_Place_Pre_Rotate_Z(turretAngle);
		turnAdjustment.Translate( -turretRotPos.x, -turretRotPos.y, -turretRotPos.z );

#ifdef ALLOW_TEMPORARIES
		attachTransform = turnAdjustment * pitchAdjustment * attachTransform;
#else
		Matrix3D tmp = attachTransform;
		attachTransform.mul(turnAdjustment, pitchAdjustment);
		attachTransform.postMul(tmp);
#endif
	}

//#if defined(RTS_DEBUG)
//  Real muzzleHeight = attachTransform.Get_Z_Translation();
//  DEBUG_ASSERTCRASH( muzzleHeight > 0.001f, ("YOUR TURRET HAS A VERY LOW PROJECTILE LAUNCH POSITION, BUT FOUND A VALID BONE. DID YOU PICK THE WRONG ONE? %s", launcher->getTemplate()->getName().str()));
//#endif

  launcher->convertBonePosToWorldPos(nullptr, &attachTransform, nullptr, &worldTransform);

	Vector3 tmp = worldTransform.Get_Translation();
	worldPos.x = tmp.X;
	worldPos.y = tmp.Y;
	worldPos.z = tmp.Z;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3Weapon::positionProjectileForLaunch(
	Object* projectile,
	const Object* launcher,
	WeaponSlotType wslot,
	Int specificBarrelToUse
)
{
	//CRCDEBUG_LOG(("Weapon::positionProjectileForLaunch() for %s from %s",
		//DescribeObject(projectile).str(), DescribeObject(launcher).str()));

	// if our launch vehicle is gone, destroy ourselves
	if (launcher == nullptr)
	{
		TheGameLogic->destroyObject( projectile );
		return;
	}

	Matrix3D worldTransform(true);
	Coord3D worldPos;

	RA3Weapon::calcProjectileLaunchPosition(launcher, wslot, specificBarrelToUse, worldTransform, worldPos);

	projectile->getDrawable()->setDrawableHidden(false);
	projectile->setTransformMatrix(&worldTransform);
	projectile->setPosition(&worldPos);
	if (RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(projectile))
		ra3Xp->setExperienceSink( launcher->getID() );
	else if (ExperienceTracker *xp = projectile->getExperienceTracker())
		xp->setExperienceSink( launcher->getID() );

	const PhysicsBehavior* launcherPhys = launcher->getPhysics();
	PhysicsBehavior* missilePhys = projectile->getPhysics();
	if (launcherPhys && missilePhys)
	{
		if (!RA3PhysicsBehavior::ra3NewUpdate())	// (7AF7F0: placed and turned, the launcher's speed not given to it)
			launcherPhys->transferVelocityTo(missilePhys);
		missilePhys->setIgnoreCollisionsWith(launcher);
	}
}

//-------------------------------------------------------------------------------------------------
/** (6DED70, E1) the state its machine is in, only read; a Fire as what follows it (Generals' statuses have none). Before (=1): as the frames
	kept here say it: aiming till m_whenPreAttackFinished, then what the shot left till m_whenWeCanFireAgain, then ready while rounds are left */
WeaponStatus RA3Weapon::getStatus() const
{
	if (ra3MachineOn())
		switch (m_ra3State)
		{
			case STATE_PREFIRE:			return PRE_ATTACK;
			case STATE_FIRE:			return m_status;
			case STATE_COOLDOWN:		return BETWEEN_FIRING_SHOTS;
			case STATE_RELOAD:			return RELOADING_CLIP;
			case STATE_OUT_OF_AMMO:		return OUT_OF_AMMO;
			default:					return READY_TO_FIRE;
		}
	const UnsignedInt now = TheGameLogic->getFrame();
	if( now < m_whenPreAttackFinished )
		return PRE_ATTACK;
	if( now >= m_whenWeCanFireAgain )
		m_status = m_ammoInClip > 0 ? READY_TO_FIRE : OUT_OF_AMMO;
	return m_status;
}

//-------------------------------------------------------------------------------------------------
/** how much of its CoolDown or Reload is over (1: ready). Only Generals' control bar and its weapon shortcuts ask it */
Real RA3Weapon::getPercentReadyToFire() const
{
	switch (getStatus())
	{
		case READY_TO_FIRE:
			return 1.0f;

		case BETWEEN_FIRING_SHOTS:
		case RELOADING_CLIP:
		{
			const UnsignedInt now = TheGameLogic->getFrame();
			const UnsignedInt nextShot = getPossibleNextShotFrame();
			if (now >= nextShot || nextShot == m_whenLastReloadStarted)
				return 1.0f;
			const UnsignedInt totalTime = nextShot - m_whenLastReloadStarted;
			const UnsignedInt timeSoFar = totalTime - (nextShot - now);
			return timeSoFar >= totalTime ? 1.0f : (Real)timeSoFar / (Real)totalTime;
		}

		default:
			return 0.0f;
	}
}

//-------------------------------------------------------------------------------------------------
/** (6FEA10 -> 68A450, E1) nearer than its least range (MinimumAttackRange less 5, more than 0): the 2D distance between the bounding
	circles from the two objects' places */
Bool RA3Weapon::isTooClose(const Object *source, const Object *target) const
{
	const Real minAttackRange = ra3Template()->getMinimumAttackRange();
	return minAttackRange != 0.0f && ThePartitionManager->getDistanceSquared( source, target, ATTACK_RANGE_CALC_TYPE ) < sqr(minAttackRange);
}

//-------------------------------------------------------------------------------------------------
/// the same for a place (nobody asks it in a SAGE 2 game)
Bool RA3Weapon::isTooClose( const Object *source, const Coord3D *pos ) const
{
	const Real minAttackRange = ra3Template()->getMinimumAttackRange();
	return minAttackRange != 0.0f && ThePartitionManager->getDistanceSquared( source, pos, ATTACK_RANGE_CALC_TYPE ) < sqr(minAttackRange);
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3Weapon::ra3GoalRangeOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_GOAL_RANGE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && ra3RangeRules() && !(old != nullptr && old[0] == '1');
}

/// (9860B0, E1) a geometry of one shape, a BOX
static Bool ra3SingleBox(const GeometryInfo &g)
{
	return g.getShapeCount() == 1 && g.getGeomType() == GEOMETRY_BOX;
}

//-------------------------------------------------------------------------------------------------
/** (725950's 68A3E0 / 7189B0, E1; which: 7259E9-725A44, E2) how far apart the two are in 2D, squared, 0 when they meet: their bounding
	circles' edges; but from one that is not a single BOX to a target that is: its circle's edge to the box as the target faces */
static Real ra3EdgeDistSqr(const Object *source, const Coord3D &from, const Object *target, const Coord3D &to)
{
	const GeometryInfo &g = target->getGeometryInfo();
	const Real own = source->getGeometryInfo().getBoundingCircleRadius();
	Real edge;
	if (ra3SingleBox(source->getGeometryInfo()) || !ra3SingleBox(g))
	{
		const Real dx = from.x - to.x, dy = from.y - to.y;
		edge = sqrtf(dx * dx + dy * dy) - own - g.getBoundingCircleRadius();
	}
	else
	{
		// (9876D0) the box's middle: its offset turned with the target
		Real cx = to.x, cy = to.y;
		const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g);
		if (shapes != nullptr && !shapes->empty() && ((*shapes)[0].x != 0.0f || (*shapes)[0].y != 0.0f))
		{
			const Real c = Cos(target->getOrientation()), s = Sin(target->getOrientation());
			cx += c * (*shapes)[0].x - s * (*shapes)[0].y;
			cy += s * (*shapes)[0].x + c * (*shapes)[0].y;
		}
		const Real dx = from.x - cx, dy = from.y - cy;
		const Vector3 ax = target->getTransformMatrix()->Get_X_Vector(), ay = target->getTransformMatrix()->Get_Y_Vector();
		const Real x = fabs(dx * ax.X + dy * ax.Y), y = fabs(dx * ay.X + dy * ay.Y);
		const Real major = g.getMajorRadius(), minor = g.getMinorRadius();
		if (x < major && y < minor)
			return 0.0f;
		if (y < minor)
			edge = x - major - own;
		else if (x < major)
			edge = y - minor - own;
		else
		{
			// past a corner: less the box's reach that way
			const Real d = sqrtf(dx * dx + dy * dy);
			const Real nx = dx / d, ny = dy / d;
			edge = d - (fabs(nx * ax.X + ny * ax.Y) * major + fabs(nx * ay.X + ny * ay.Y) * minor) - own;
		}
	}
	return edge > 0.0f ? edge * edge : 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** 725950, in its order: a MeleeWeapon (+303) not between two layers more than 10 apart in height (its layer 1 against 18 and above: no
	such layer here); the distance: with UseCenterForRangeCheck (+325) between the owner's own place (not from) and the target's, else
	between their edges (a place: the owner's circle, 558CC0); 713770's reach with the height between them, 5 less at a place; the least
	range, MinimumAttackRange less 5, none for one CONTESTING_BUILDING (+132 bit 7), and 1 of slack on its square; a ContactWeapon (+324) at
	a STRUCTURE only when the two shapes touch (9881D0, the owner's as if facing 0). least (its last argument): the least range is asked */
Bool RA3Weapon::ra3ReachesFrom(const Object *source, const Coord3D &from, const Object *target, const Coord3D *at, Bool least, const Coord3D *asIfAt, Real apart) const
{
	const RA3WeaponTemplate *t = ra3Template();
	const Coord3D &own = *source->getPosition();
	if (target != nullptr)
		at = asIfAt != nullptr ? asIfAt : target->getPosition();
	Real distSqr;
	if (target != nullptr && t->isRA3MeleeWeapon() && source->getLayer() != target->getLayer() && fabs(from.z - at->z) > 10.0f)
		return FALSE;
	if (t->isRA3UseCenterForRangeCheck())
	{
		// CENTRE_ASIF (725950, E1): the target's own place, also when it is taken to stand elsewhere (asIfAt). Before (=1): there
		const Coord3D *centre = target != nullptr && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_CENTRE_ASIF_OLD")) ? target->getPosition() : at;
		distSqr = sqr(centre->x - own.x) + sqr(centre->y - own.y);
	}
	else if (target != nullptr)
		distSqr = ra3EdgeDistSqr(source, from, target, *at);
	else
	{
		const Real edge = sqrtf(sqr(from.x - at->x) + sqr(from.y - at->y)) - source->getGeometryInfo().getBoundingCircleRadius();
		distSqr = edge > 0.0f ? edge * edge : 0.0f;
	}
	distSqr += apart * apart;	// (its last but one argument: ToggleRangeHysteresis)
	Real reach = getRA3Reach(source, at->z - from.z);
	if (target == nullptr)
		reach -= 5.0f;

	const Real tooNear = RA3WeaponStatuses::isOn(source, "CONTESTING_BUILDING") ? 0.0f : t->getRA3MinimumAttackRange();
	if (( least && tooNear * tooNear - 1.0f > distSqr ) || reach * reach < distSqr)
		return FALSE;
	if (!t->isRA3ContactWeapon() || target == nullptr || !target->isKindOf(KINDOF_STRUCTURE))
		return TRUE;
	return ThePartitionManager->geomCollidesWithGeom(&from, source->getGeometryInfo(), 0.0f, at, target->getGeometryInfo(), target->getOrientation());
}

//-------------------------------------------------------------------------------------------------
/// whether it reaches the target from another place of its owner's (a path's end, a cell)
// (804620: the attack's places are asked with 725950 from each. CSE_RA3_GOAL_RANGE_OLD=1, and a bridge: a quarter of a cell off either end)
Bool RA3Weapon::isGoalPosWithinAttackRange(const Object *source, const Coord3D* goalPos, const Object *target, const Coord3D* targetPos) const
{
	const Bool bridge = measuredAsBridge( target );
	if (!bridge && ra3GoalRangeOn())
		return ra3ReachesFrom( source, *goalPos, target, targetPos );
	const Real margin = PATHFIND_CELL_SIZE_F * 0.25f;
	const Real reachSqr = sqr( getAttackRange( source ) - margin );
	auto dist = [source, goalPos]( const auto *to )
	{
		return ThePartitionManager->getGoalDistanceSquared( source, goalPos, to, ATTACK_RANGE_CALC_TYPE );
	};
	const Real distSqr = bridge ? bridgeDistSqr( target, reachSqr, dist ) : target != nullptr ? dist( target ) : dist( targetPos );
	return distSqr <= reachSqr && distSqr >= sqr( ra3Template()->getMinimumAttackRange() + margin );
}

//-------------------------------------------------------------------------------------------------
/// the same for one in a garrison, from the window it would fire at
Bool RA3Weapon::isSourceObjectWithGoalPositionWithinAttackRange( const Object *source, const Coord3D *goalPos, const Object *target, const Coord3D *targetPos ) const
{
	if (ra3GoalRangeOn() && (target != nullptr || targetPos != nullptr) && !measuredAsBridge( target ))
		return ra3ReachesFrom(source, *goalPos, target, targetPos);
	Real distSqr;
	if( target )
		distSqr = ThePartitionManager->getGoalDistanceSquared( source, goalPos, target, ATTACK_RANGE_CALC_TYPE );
	else if( targetPos )
		distSqr = ThePartitionManager->getGoalDistanceSquared( source, goalPos, targetPos, ATTACK_RANGE_CALC_TYPE );
	else
		return false;

	if (distSqr < sqr(ra3Template()->getMinimumAttackRange()))
		return false;
	return (distSqr <= sqr( getAttackRange( source ) ));
}

//-------------------------------------------------------------------------------------------------
/** (719CA0, E1) how far apart the two centres may be: its reach with the height between them, and both circles; at a place the reach alone, not even its
	owner's circle (the path to an attack's place asks it: 68AAC0, 696C30). CSE_RA3_ATTACK_DISTANCE_OLD=1, Command & Conquer 3's and Kane's Wrath's: its
	range whatever the height, and at a place 5 less, from its circle's edge */
Real RA3Weapon::getAttackDistance(const Object *source, const Object *victimObj, const Coord3D* victimPos) const
{
	if (!RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_ATTACK_DISTANCE_OLD") ))
	{
		const Real range = getAttackRange( source ), own = source->getGeometryInfo().getBoundingCircleRadius();
		if (victimObj != nullptr)
			return range + own + victimObj->getGeometryInfo().getBoundingCircleRadius();
		return ra3GoalRangeOn() ? max( 0.0f, range - 5.0f ) + own : range;
	}
	if (victimObj != nullptr)
		return getRA3Reach( source, victimObj->getPosition()->z - source->getPosition()->z ) + source->getGeometryInfo().getBoundingCircleRadius() +
			victimObj->getGeometryInfo().getBoundingCircleRadius();
	return getRA3Reach( source, victimPos != nullptr ? victimPos->z - source->getPosition()->z : 0.0f );
}

//-------------------------------------------------------------------------------------------------
/** (6FEBE0 -> 987650, E1) MinTargetPitch / MaxTargetPitch: not a contact weapon, limited (6FE7D0: MinTargetPitch above -180 or
	MaxTargetPitch below 180 degrees) and the two places 10 or more apart in height: refused when neither the lowest nor the highest
	pitch to the target's shape is within them nor the two pitches take them both in */
Bool RA3Weapon::isWithinTargetPitch(const Object *source, const Object *victim) const
{
	if (isContactWeapon() || !isPitchLimited())
		return true;

	const Coord3D* src = source->getPosition();
	const Coord3D* dst = victim->getPosition();
	if (fabs(dst->z - src->z) < 10.0f)
		return true;

	Real minPitch, maxPitch;
	source->getGeometryInfo().calcPitches(*src, victim->getGeometryInfo(), *dst, minPitch, maxPitch);
	const Real least = ra3Template()->getMinTargetPitch(), most = ra3Template()->getMaxTargetPitch();
	return (minPitch >= least && minPitch <= most) || (maxPitch >= least && maxPitch <= most) || (minPitch <= least && maxPitch >= most);
}

//-------------------------------------------------------------------------------------------------
/** a weapon that hurts by itself (its damage summary more than 0): what the unit's weapon set and a transport's riders are asked */
Bool RA3Weapon::isDamageWeapon() const
{
	WeaponBonus none;
	return ra3Template()->getPrimaryDamage( none ) > 0.0f || ra3Template()->getSecondaryDamage( none ) > 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** the terrain's view from its owner's top at that place to the target's middle. The attack machine's own (719D10 / 6FECA0) is
	RA3FsmTable.cpp's losTerrainClear; this one is for the grid's attack path and CSE_RA3_UNIT_LOS_TERRAIN_OLD=1 */
Bool RA3Weapon::isClearGoalFiringLineOfSightTerrain(const Object* source, const Coord3D& goalPos, const Object* victim) const
{
	Coord3D victimPos;
	victim->getGeometryInfo().getCenterPosition( *victim->getPosition(), victimPos );
	return isClearGoalFiringLineOfSightTerrain( source, goalPos, victimPos );
}

//-------------------------------------------------------------------------------------------------
Bool RA3Weapon::isClearGoalFiringLineOfSightTerrain(const Object* source, const Coord3D& goalPos, const Coord3D& victimPos) const
{
	Coord3D origin = goalPos;
	origin.z += source->getGeometryInfo().getMaxHeightAbovePosition();
	return ThePartitionManager->isClearLineOfSightTerrain(nullptr, origin, nullptr, victimPos);
}

//-------------------------------------------------------------------------------------------------
/** the logic's check: these fields in this order (a change of either makes the recorded games differ) */
void RA3Weapon::crc( Xfer *xfer )
{
	AsciiString tmplName = ra3Template()->getName();
	xfer->xferAsciiString(&tmplName);
	xfer->xferUser( &m_wslot, sizeof( WeaponSlotType ) );
	xfer->xferUnsignedInt( &m_ammoInClip );
	xfer->xferUnsignedInt( &m_whenWeCanFireAgain );
	xfer->xferUnsignedInt( &m_whenPreAttackFinished );
	xfer->xferUnsignedInt( &m_whenLastReloadStarted );
	xfer->xferUnsignedInt( &m_lastFireFrame );
	xfer->xferObjectID( &m_projectileStreamID );
	ObjectID laserIDUnused = INVALID_ID;
	xfer->xferObjectID( &laserIDUnused );
	xfer->xferInt( &m_maxShotCount );
	xfer->xferInt( &m_curBarrel );
	xfer->xferInt( &m_numShotsForCurBarrel );
	UnsignedShort scatterCount = m_scatterTargetsUnused.size();	// (always 0: Red Alert 3 has no ScatterTarget, Command & Conquer 3's is not imported)
	xfer->xferUnsignedShort( &scatterCount );
	for( std::vector< Int >::const_iterator it = m_scatterTargetsUnused.begin(); it != m_scatterTargetsUnused.end(); ++it )
	{
		Int intData = *it;
		xfer->xferInt( &intData );
	}
	xfer->xferBool( &m_pitchLimited );
	xfer->xferBool( &m_leechWeaponRangeActive );

#ifdef DEBUG_CRC
	if (g_logObjectCRCs)
	{
		CRCDEBUG_LOG(("CRC of weapon %s: m_wslot %d m_ammoInClip %d m_whenWeCanFireAgain %d m_whenPreAttackFinished %d m_whenLastReloadStarted %d "
			"m_lastFireFrame %d projectileStreamID %d laserID %d m_maxShotCount %d m_curBarrel %d m_numShotsForCurBarrel %d scatterCount %d "
			"m_pitchLimited %d m_leechWeaponRangeActive %d ", tmplName.str(), m_wslot, m_ammoInClip, m_whenWeCanFireAgain, m_whenPreAttackFinished,
			m_whenLastReloadStarted, m_lastFireFrame, m_projectileStreamID, laserIDUnused, m_maxShotCount, m_curBarrel, m_numShotsForCurBarrel,
			scatterCount, m_pitchLimited, m_leechWeaponRangeActive));
	}
#endif // DEBUG_CRC
}

//-------------------------------------------------------------------------------------------------
//Kris: Patch 1.01 - November 10, 2003
//This function was added to transfer key weapon stats for Jarmen Kell to and from the bike for
//the sniper attack, so he can share the stats.
//-------------------------------------------------------------------------------------------------
void RA3Weapon::transferNextShotStatsFrom( const Weapon &weapon )
{
	m_whenWeCanFireAgain = weapon.getPossibleNextShotFrame();
	m_whenLastReloadStarted = weapon.getLastReloadStartedFrame();
	m_status = weapon.getStatus();
	if (const RA3Weapon *own = of(&weapon))
		m_ra3EnterDue = own->m_ra3EnterDue;	// (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER: its Fire's end goes on with it; 0 with it off)
	ra3Enter();
}

/// its rounds counted anew, its times as they are; at rest it is ready or out of them at once
void RA3Weapon::ra3RoundsNow( UnsignedInt rounds )
{
	m_ammoInClip = rounds;
	if (m_ra3State != STATE_FIRE)
		ra3Enter();
}

//-------------------------------------------------------------------------------------------------
void RA3Weapon::ra3StrayFor( const Coord3D &place )
{
	m_ra3StrayOf = place;
	m_ra3StrayTo = ra3Template()->ra3StrayedFrom( place );
	m_ra3StrayOn = TRUE;
}

// ------------------------------------------------------------------------------------------------
/** Xfer
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
/** Version 8, what 7910A0 (E1) keeps of a weapon and ours held in fields of its own: that it is asked for (+96) and at what (+92, +64), the point it aims at
	(+76 to +88, +98, +99), its machine (+100: the state, since when, for how long) and its last target (+104) */
void RA3Weapon::xferMachine( Xfer *xfer )
{
	for( Bool *b : { &m_ra3Asked, &m_ra3AimedPointOn, &m_ra3AimValid, &m_ra3AimFixed, &m_ra3AimMissed, &m_ra3PreFired, &m_ra3PreFireBySet, &m_ra3LetGo,
			&m_ra3ShotAtPlace } )
		xfer->xferBool( b );
	for( UnsignedInt *u : { &m_ra3AskedOn, &m_ra3RequestFrame, &m_ra3RequestBefore, &m_ra3LosRefusedAt, &m_ra3PreFireStepAt, &m_ra3PreFireLatch, &m_ra3FireUntil } )
		xfer->xferUnsignedInt( u );
	for( ObjectID *id : { &m_ra3AskedAt, &m_ra3AimVictim, &m_ra3ShotOf, &m_ra3SetID, &m_ra3ReloadsFor } )
		xfer->xferObjectID( id );
	for( Coord3D *c : { &m_ra3AskedPlace, &m_ra3AimedPoint, &m_ra3AimLocal, &m_ra3AimLands, &m_ra3ShotPlace, &m_ra3SetPos } )
		xfer->xferCoord3D( c );
	for( Int *i : { &m_ra3PreAttackTotal, &m_ra3LetGoOf, &m_ra3ShotsAtAimed, &m_ra3SetKind } )
		xfer->xferInt( i );
	xfer->xferReal( &m_ra3PreProgress );
	Int state = m_ra3State;
	UnsignedInt until = m_ra3StateUntil;
	xfer->xferInt( &state );
	xfer->xferUnsignedInt( &until );
	if( xfer->getXferMode() == XFER_LOAD )
		ra3Hold( (MachineState)state, until );
}

void RA3Weapon::xfer( Xfer *xfer )
{
	// version
	// version 4: CustomSageEngine's m_ra3AimedAt
	// CustomSageEngine (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC) version 5: and the lost flag (+0x5C = -1) with its cache, written only in a
	// rules-4 game with it on (CSE_RA3_WEAPON_TARGETSYNC_OLD unset); the others write 4
	XferVersion currentVersion = 4;
	if( xfer->getXferMode() != XFER_CRC && ra3TargetSyncOn() )
		currentVersion = 5;
	// CustomSageEngine (rules 4, E203 12-07, 8c WEAPON_DRAW_ENTER) version 6: and the frame its shot's Fire ends (m_ra3EnterDue), written only in a
	// rules-4 game with it on (CSE_RA3_WEAPON_DRAW_ENTER_OLD unset); version 5's fields with it
	if( xfer->getXferMode() != XFER_CRC && ra3DrawEnterOn() )
		currentVersion = 6;
	// version 7: and where its next shot at a place strays to, written only by a weapon whose shots at a place do; version 6's fields with it
	if( xfer->getXferMode() != XFER_CRC && ra3Template()->ra3PlaceStrays() )
		currentVersion = 7;
	// version 8: and its machine (xferMachine), written by Red Alert 3's and Uprising's weapons; version 7's fields with it
	if( xfer->getXferMode() != XFER_CRC && Sage::isRedAlert3Family() )
		currentVersion = 8;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	if (version >= 2)
	{
		AsciiString tmplName = ra3Template()->getName();
		xfer->xferAsciiString(&tmplName);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_template = TheRA3WeaponStore->findWeaponTemplate(tmplName);
			if (m_template == nullptr)
				throw INI_INVALID_DATA;
		}
	}

	// slot
	xfer->xferUser( &m_wslot, sizeof( WeaponSlotType ) );

	// status
	xfer->xferUser( &m_status, sizeof( WeaponStatus ) );

	// ammo
	xfer->xferUnsignedInt( &m_ammoInClip );

	// when can fire again
	xfer->xferUnsignedInt( &m_whenWeCanFireAgain );

	// when pre attack finished
	xfer->xferUnsignedInt( &m_whenPreAttackFinished );

	// when last reload started
	xfer->xferUnsignedInt( &m_whenLastReloadStarted );

	// last fire frame
	xfer->xferUnsignedInt( &m_lastFireFrame );

	// suspendFXFrame, this affects client only
	if ( version >= 3 )
		xfer->xferUnsignedInt( &m_suspendFXFrame );
	else
		m_suspendFXFrame = 0;

	// projectile stream object
	xfer->xferObjectID( &m_projectileStreamID );

	// laser object
	ObjectID laserIDUnused = INVALID_ID;
	xfer->xferObjectID( &laserIDUnused );

	// max shot count
	xfer->xferInt( &m_maxShotCount );

	// current barrel
	xfer->xferInt( &m_curBarrel );

	// num shots for current barrel
	xfer->xferInt( &m_numShotsForCurBarrel );

	// scatter targets unused
	UnsignedShort scatterCount = m_scatterTargetsUnused.size();
	xfer->xferUnsignedShort( &scatterCount );
	Int intData;
	if( xfer->getXferMode() == XFER_SAVE )
	{
		std::vector< Int >::const_iterator it;

		for( it = m_scatterTargetsUnused.begin(); it != m_scatterTargetsUnused.end(); ++it )
		{

			intData = *it;
			xfer->xferInt( &intData );

		}

	}
	else
	{

		// sanity, the scatter targets must be empty
		m_scatterTargetsUnused.clear();

		for( UnsignedShort i = 0; i < scatterCount; ++i )
		{

			xfer->xferInt( &intData );
			m_scatterTargetsUnused.push_back( intData );

		}

	}

	// pitch limited
	xfer->xferBool( &m_pitchLimited );

	// leech weapon range active
	xfer->xferBool( &m_leechWeaponRangeActive );

	if( version >= 4 )
		xfer->xferObjectID( &m_ra3AimedAt );
	else
		m_ra3AimedAt = INVALID_ID;

	// (E202, 8b-3 WEAPON_TARGETSYNC) the lost flag and its cache
	if( version >= 5 )
	{
		xfer->xferBool( &m_ra3TargetLost );
		xfer->xferInt( &m_ra3SyncKind );
		xfer->xferObjectID( &m_ra3SyncID );
		xfer->xferCoord3D( &m_ra3SyncPos );
	}
	else
	{
		m_ra3TargetLost = FALSE;
		m_ra3SyncKind = 0;
		m_ra3SyncID = INVALID_ID;
	}
	// (E203, 8c WEAPON_DRAW_ENTER) the frame its shot's Fire ends
	if( version >= 6 )
		xfer->xferUnsignedInt( &m_ra3EnterDue );
	else
		m_ra3EnterDue = 0;
	if( version >= 7 )
	{
		xfer->xferBool( &m_ra3StrayOn );
		xfer->xferCoord3D( &m_ra3StrayOf );
		xfer->xferCoord3D( &m_ra3StrayTo );
	}
	else
		m_ra3StrayOn = FALSE;

	if (version >= 8)
		xferMachine( xfer );
	else if (xfer->getXferMode() == XFER_LOAD)
		ra3Enter();
}
