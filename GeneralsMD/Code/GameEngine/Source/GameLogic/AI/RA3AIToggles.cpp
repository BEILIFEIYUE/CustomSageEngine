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
// RA3AIToggles.cpp -- when the skirmish computer's units use their abilities, as Red Alert 3 1.12 has it (AIMicroManager 8C6440, 8CE590, 8CDA30, 8D2E80,
// E1), and the ones that switch between two states (AISpecialPowerToggle 8CEB60 and its branches, E1). What the others say: powerSays, RA3AIMicro.cpp.
//
//   - One power at a time for a team: after each its SpecialPowerDelay, and its use's own (a toggle's: by the hint of the state it goes to).
//   - A member that used one is busy until that is over. One that is sent at a target for the sake of a toggle asks again each time, till it toggled.
//   - A toggle goes over when what is said of the state it is in no longer holds, or by its hint: the state's it would go to, or, when that is the
//     default one, its own's.
//
// CSE_RA3_AI_TOGGLES_OLD=1: microPowers, and toggleWant's rules. TOGGLE_SHIELD and TOGGLE_HARPOON (883B70, 89A430): no data of Red Alert 3's has one;
// not here, such a unit never switches.
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageGame.h"

#include "GameLogic/RA3AIPlayer.h"

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3InvisibilityBroadcastUpdate.h"
#include "GameLogic/Module/RA3SecondaryObjectListenerModule.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ConquerMetrics.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Object/RA3ObjectResourceInfo.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/TerrainLogic.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace RA3WeaponReach { Bool ofAny( const Object *obj, const Object *target, Bool riders ); }	// RA3FsmTable.cpp

typedef RA3AI::ToggleStateDef ToggleState;

namespace
{

Bool switchOn( const char *old ) { return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'); }

/// (896CB0) a power's least advantage is asked only of one that has its target in reach. CSE_RA3_AI_POWER_REACH_OLD=1: of one that has a target
Bool reachAsked() { return switchOn(CSE_LOGIC_ENV("CSE_RA3_AI_POWER_REACH_OLD")); }

/// (8CE590, 8A4E80) who used a power leaves the free ones when all have been asked. CSE_RA3_AI_POWER_FREE_OLD=1: at once
Bool freeTillAsked() { return switchOn(CSE_LOGIC_ENV("CSE_RA3_AI_POWER_FREE_OLD")); }

/// (8B8CF0, 882760) where a power went is kept clear until its user is free again, and its time from then on. CSE_RA3_AI_POWER_BLOCK_OLD=1: from its use on
Bool blockTillFree() { return switchOn(CSE_LOGIC_ENV("CSE_RA3_AI_POWER_BLOCK_OLD")); }

/// (8D2E80's table) what holds a member: what it was sent at for a toggle's sake, a power it carries out
enum { ERRAND_REPAIR = 4, ERRAND_BACK_OFF = 5, ERRAND_FOR_POWER = 6, ERRAND_USES_POWER = 7 };

Real square( Real x ) { return x * x; }

Real space2( const Coord3D &a, const Coord3D &b )
{
	return square(a.x - b.x) + square(a.y - b.y) + square(a.z - b.z);
}

Real costOf( const Object *o )
{
	return static_cast<Real>(RA3ObjectResourceInfo::of(o->getTemplate()).getBuildCost());
}

Real healthOf( const Object *o )
{
	const BodyModuleInterface *body = o->getBodyModule();
	return body ? body->getHealth() : 0.0f;
}

Real healthPart( const Object *o )
{
	const BodyModuleInterface *body = o->getBodyModule();
	return body && body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : 1.0f;
}

UnsignedInt framesOf( Real seconds )
{
	return static_cast<UnsignedInt>(static_cast<Int>(std::ceil(seconds * LOGICFRAMES_PER_SECOND)));
}

/// (75C8C0) as fast as it can go now, a frame
Real speedOf( const Object *o )
{
	return o->getAI() ? o->getAI()->getCurLocomotorSpeed() : 0.0f;
}

/// a weapon a state has, as this unit's: the one in its slots, or one like it for as long as this lasts
class StateWeapon
{
public:
	StateWeapon( const Object *owner, const WeaponTemplate *kind )
	{
		for (Int slot = 0; kind != nullptr && m_weapon == nullptr && slot < owner->getWeaponSlotCount(); ++slot)
		{
			Weapon *w = owner->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(slot));
			if (w != nullptr && w->getTemplate() == kind)
				m_weapon = RA3Weapon::of(w);
		}
		if (kind == nullptr || m_weapon != nullptr)
			return;
		m_made = TheWeaponStore->allocateNewWeapon(kind, PRIMARY_WEAPON);
		m_weapon = RA3Weapon::of(m_made);
	}
	~StateWeapon() { deleteInstance(m_made); }
	StateWeapon( const StateWeapon & ) = delete;
	StateWeapon &operator=( const StateWeapon & ) = delete;
	operator RA3Weapon *() const { return m_weapon; }
	RA3Weapon *operator->() const { return m_weapon; }

private:
	RA3Weapon *m_weapon = nullptr;
	Weapon *m_made = nullptr;
};

/// (725BA0) its class of target, and one of its effects does something to it. CSE_RA3_AI_TAKES_OLD=1: and its RadiusDamageAffects names that side
Bool takes( const WeaponTemplate *weapon, const Object *owner, const Object *target )
{
	const RA3WeaponTemplate *t = RA3WeaponTemplate::cast(weapon);
	if (t != nullptr && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_AI_TAKES_OLD")))
		return t->ra3WouldDo(target, owner);
	return t != nullptr && RA3WeaponSet::antiMaskTakes(t->getAntiMask(), target, t->getForbiddenAntiMask()) && !t->ra3EffectsRefuse(target, owner);
}

/// (725950) from where it is
Bool reaches( const RA3Weapon *weapon, const Object *owner, const Object *target, Real apart = 0.0f )
{
	return weapon != nullptr && weapon->ra3ReachesFrom(owner, *owner->getPosition(), target, nullptr, TRUE, nullptr, apart);
}

/// (813A40; without its riders 711A10) one of its weapons does. CSE_RA3_AI_REACH_OLD=1: any in range, whether it takes such a target or not,
/// and no rider asked
Bool aWeaponReaches( const Object *owner, const Object *target, Bool riders = TRUE )
{
	if (switchOn(CSE_LOGIC_ENV("CSE_RA3_AI_REACH_OLD")))
		return RA3WeaponReach::ofAny(owner, target, riders);
	for (Int slot = 0; slot < owner->getWeaponSlotCount(); ++slot)
	{
		const Weapon *w = owner->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(slot));
		if (w != nullptr && w->isWithinAttackRange(owner, target))
			return TRUE;
	}
	return FALSE;
}

/// (7141F0) the widest of all its effects, a warhead's among them. CSE_RA3_AI_TOGGLE_WIDTH_OLD=1: its first damage's alone (a weapon that only
/// paralyzes: none)
Real widthOf( const RA3WeaponTemplate &weapon, const Object *owner )
{
	if (!switchOn(CSE_LOGIC_ENV("CSE_RA3_AI_TOGGLE_WIDTH_OLD")))
		return std::max(weapon.getPrimaryDamageRadius(WeaponBonus()), weapon.getSecondaryDamageRadius(WeaponBonus()));
	Real widest = 0.0f;
	for (const RA3WeaponEffectNugget *effect : weapon.getNuggets())
		widest = std::max(widest, effect->reachAround(weapon, owner));
	return widest;
}

/// (883B00) a hostile one that fights it has it in reach
Bool underFire( const Object *unit, const std::vector<Object *> &hostiles )
{
	return std::any_of(hostiles.begin(), hostiles.end(), [unit](const Object *h) {
		return h->getAI() != nullptr && h->getAI()->getCurrentVictim() == unit && aWeaponReaches(h, unit);
	});
}

/// (897390, 883AC0) the hint of the state a unit's toggle is in
Int hintNow( const Object *unit )
{
	for (const RA3AI::AbilityDef &a : RA3AI::abilitiesOf(unit->getTemplate()))
	{
		if (a.use != RA3AI::PU_TOGGLE)
			continue;
		const Int state = RA3ToggleAbilityUpdate::stateOf(unit, a.power);
		return state >= 0 && state < static_cast<Int>(a.states.size()) && a.states[state].hasInfo ? a.states[state].hint : RA3AI::TH_NO_HINT;
	}
	return RA3AI::TH_NO_HINT;
}

/// (8B8CF0) the time of what a unit keeps clear begins
template <class Blocks> void beginBlocks( Blocks &blocks, ObjectID by )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for (auto &b : blocks)
		if (b.by == by)
		{
			b.by = INVALID_ID;
			b.until = now + b.frames;
		}
}

template <class Module> const Module *moduleOf( const Object *o )
{
	for (BehaviorModule **m = o->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
		if (const Module *found = dynamic_cast<const Module *>(*m))
			return found;
	return nullptr;
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::togglesAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_TOGGLES_OLD");
	return teamMovesAsOriginal() && !(old != nullptr && old[0] == '1');
}

/// (8968A0) what it fights, else what its team gave it
Object *RA3AIPlayer::targetIn( const TeamMicro &ms, const Object *unit )
{
	if (Object *victim = unit->getAI() ? unit->getAI()->getCurrentVictim() : nullptr)
		return victim;
	const auto given = ms.assigned.find(unit->getID());
	return given != ms.assigned.end() ? TheGameLogic->findObjectByID(given->second.target) : nullptr;
}

/** (8CDA90's end, 8891C0) how it stands against the hostile ones about: by the time each side takes to destroy the other (+572), and by cost (+576). One in
	* the air whose locomotor does not fly, or under water, does not count among them. And no use of its powers is marked any more */
void RA3AIPlayer::weighTeam( const Operation &op, TeamMicro &ms, const RA3AI::MicroDef &micro, const std::vector<Object *> &members,
							 const std::vector<Object *> &hostiles )
{
	static const Int submerged = RA3WeaponStatuses::statusIndex("SUBMERGED");
	const UnsignedInt now = TheGameLogic->getFrame();
	std::vector<Object *> army, foes;
	Real cost = 0.0f, theirs = 0.0f;
	for (ObjectID id : ms.army)
		if (Object *o = TheGameLogic->findObjectByID(id))
			army.push_back(o);
	for (const Object *o : members)
		cost += costOf(o);
	for (Object *h : hostiles)
	{
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(h);
		const RA3Locomotor *loco = ai ? ai->getRA3CurLocomotor() : nullptr;
		if ((h->isAirborneTarget() && (loco == nullptr || (loco->getLegalSurfaces() & LOCOMOTORSURFACE_AIR) == 0)) || RA3WeaponStatuses::isOn(h, submerged))
			continue;
		foes.push_back(h);
		theirs += costOf(h);
	}
	ms.costAdvantage = theirs > 0.0f ? cost / theirs : FLT_MAX;
	const Real down = timeToDestroy(army, foes);
	ms.powerAdvantage = down > 0.0f ? timeToDestroy(foes, army) / down : FLT_MAX;
	ms.searchMultiplier = micro.searchMultiplier;
	ms.tactical = op.target;
	ms.used.clear();
	// (8C62C0) one that is no member any more
	std::vector<ObjectID> gone;
	for (const TeamMicro::Block &b : ms.blocks)
		if (b.by != INVALID_ID && std::none_of(members.begin(), members.end(), [&b](const Object *m) { return m->getID() == b.by; }))
			gone.push_back(b.by);
	for (const ObjectID id : gone)
		beginBlocks(ms.blocks, id);
	ms.blocks.erase(std::remove_if(ms.blocks.begin(), ms.blocks.end(), [now](const TeamMicro::Block &b) { return b.until <= now; }), ms.blocks.end());
}

/// (8D2E80: 8CDA30, 8ACC50) whether a member a power holds is free again
Bool RA3AIPlayer::powerLetsGo( size_t i, Team &team, const RA3AI::MicroDef &micro, const std::vector<Object *> &members, const std::vector<Object *> &hostiles,
							   const Coord3D &center, Object *unit )
{
	const auto errand = team.micro.errands.find(unit->getID());
	if (errand == team.micro.errands.end())
		beginBlocks(team.micro.blocks, unit->getID());
	if (errand == team.micro.errands.end() || (errand->second != ERRAND_FOR_POWER && errand->second != ERRAND_USES_POWER))
		return TRUE;
	if (errand->second == ERRAND_USES_POWER)
	{
		if (RA3AI::usingPower(unit))
			return FALSE;
	}
	else
	{
		if (tryPower(i, team, micro, members, hostiles, center, unit) == POWER_USED)
			team.micro.errands[unit->getID()] = ERRAND_USES_POWER;
		return FALSE;
	}
	team.micro.errands.erase(unit->getID());
	beginBlocks(team.micro.blocks, unit->getID());
	return TRUE;
}

/// (8CE590) the free members ask one after the other
void RA3AIPlayer::tryPowers( size_t i, Team &team, const RA3AI::MicroDef &micro, const std::vector<Object *> &members, const std::vector<Object *> &hostiles,
							 const Coord3D &center )
{
	TeamMicro &ms = team.micro;
	const std::vector<ObjectID> free = ms.idle;
	const Bool afterwards = freeTillAsked();
	std::vector<ObjectID> busy;
	for (ObjectID id : free)
	{
		Object *unit = TheGameLogic->findObjectByID(id);
		if (unit == nullptr)
			continue;
		const Int said = tryPower(i, team, micro, members, hostiles, center, unit);
		if (said != POWER_USED && said != POWER_SENT_AT)
			continue;
		ms.errands[id] = said == POWER_USED ? ERRAND_USES_POWER : ERRAND_FOR_POWER;
		if (afterwards)
			busy.push_back(id);
		else
			ms.idle.erase(std::remove(ms.idle.begin(), ms.idle.end(), id), ms.idle.end());
	}
	ms.idle.erase(std::remove_if(ms.idle.begin(), ms.idle.end(), [&busy](ObjectID id) { return std::find(busy.begin(), busy.end(), id) != busy.end(); }),
				  ms.idle.end());
}

/** (8C6440, 8A5CF0, 8A55C0) its powers in its command set's order: the first whose use says so, when neither the team's delay nor that use's runs. Before it a
	* toggle may name one that the unit is to go for (8C6370) */
Int RA3AIPlayer::tryPower( size_t i, Team &team, const RA3AI::MicroDef &micro, const std::vector<Object *> &members, const std::vector<Object *> &hostiles,
						   const Coord3D &center, Object *unit )
{
	TeamMicro &ms = team.micro;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < ms.powerNext || unit->getAI() == nullptr)
		return POWER_NOTHING;
	const auto errand = ms.errands.find(unit->getID());
	const Int task = errand != ms.errands.end() ? errand->second : 0;
	const RA3AI::AbilityDef *chosen = nullptr;
	Object *goFor = nullptr;
	PowerAim aim;
	Int says = 0;
	for (const RA3AI::AbilityDef &a : RA3AI::abilitiesOf(unit->getTemplate()))
	{
		if (a.manager != RA3AI::PM_MICRO_MANAGER || a.use < 0 || a.use >= RA3AI::PU_COUNT || ms.used.count(a.use) != 0)
			continue;
		const RA3SpecialPowerModule *module = RA3ObjectExtension::specialPowerModule(unit, a.power);
		if (module == nullptr || !module->isReady())
			continue;
		if ((a.notWhileRetreating && ms.state == 1) || (a.notWhilePullingBack && task == ERRAND_REPAIR) ||
		    (a.powerAdvantageAbove >= 0.0f && targetIn(ms, unit) != nullptr && a.powerAdvantageAbove >= ms.powerAdvantage &&
			 (!reachAsked() || aWeaponReaches(unit, targetIn(ms, unit)))))
			continue;
		aim = PowerAim();
		says = a.use == RA3AI::PU_TOGGLE ? toggleSays(team, unit, a, members, hostiles, goFor)
			: abilityUsesAsOriginal() ? abilitySays(m_ops[i], team, unit, a, members, hostiles, aim) : powerSays(i, team, unit, a, members, hostiles, center, ms.powerAdvantage, aim);
		if (says != 0)
		{
			chosen = &a;
			break;
		}
	}
	if (chosen == nullptr)
	{
		if (goFor == nullptr)
			return POWER_NOTHING;
		microOrder(team, micro, unit, goFor, 1);
		return POWER_SENT_AT;
	}
	Int hint = -1;
	if (chosen->use == RA3AI::PU_TOGGLE)
		hint = chosen->states[1 - RA3ToggleAbilityUpdate::stateOf(unit, chosen->power)].hint;		// (883A80)
	if (now < ms.useNext[chosen->use] || (hint >= 0 && now < ms.toggleNext[hint]))
		return POWER_NOTHING;
	if (goFor != nullptr)
		microOrder(team, micro, unit, goFor, 1);
	Bool sent = FALSE;
	if (says == 3)		// (897420)
	{
		for (Object *m : members)
			for (const RA3AI::AbilityDef &a : RA3AI::abilitiesOf(m->getTemplate()))
				if (a.manager == RA3AI::PM_MICRO_MANAGER && a.use == chosen->use && RA3ObjectExtension::specialPowerModule(m, a.power) != nullptr &&
				    RA3ObjectExtension::specialPowerModule(m, a.power)->isReady())
					sent = sendPower(m, a, m == unit ? aim : PowerAim()) || sent;
	}
	else
		sent = sendPower(unit, *chosen, aim);
	if (says == 1)
		ms.used[chosen->use] = {unit->getID(), chosen->power};
	if (aim.blockRadius >= 0.0f && aim.hasAt)
	{
		if (blockTillFree())
		{
			// (8C6F50) one a unit
			ms.blocks.erase(std::remove_if(ms.blocks.begin(), ms.blocks.end(), [unit](const TeamMicro::Block &b) { return b.by == unit->getID(); }), ms.blocks.end());
			ms.blocks.push_back({aim.at, aim.blockRadius, 0xffffffffu, unit->getID(), aim.blockFrames});
		}
		else
			ms.blocks.push_back({aim.at, aim.blockRadius, now + aim.blockFrames});
	}
	ms.powerNext = now + framesOf(GameLogicRandomValueReal(micro.powerDelayMin, micro.powerDelayMax));
	Real least = 0.0f, most = 0.0f;
	for (const RA3AI::MicroDef::PowerDelay &d : micro.powerDelays)
		if (d.use == chosen->use && (hint < 0 || d.hint == hint))
		{
			least = d.min;
			most = d.max;
			break;
		}
	(hint >= 0 ? ms.toggleNext[hint] : ms.useNext[chosen->use]) = now + framesOf(GameLogicRandomValueReal(least, most));
	static const Bool tell = getenv("RA3_AI_POWERS") != nullptr;	// (prints only)
	if (tell)
		fprintf(stderr, "[aipower] f%u %s team %d: %s %u uses %s (%s, %d)%s; next power %u\n", now, m_personality->strategicStates[m_ops[i].state]->name,
			static_cast<Int>(&team - &m_ops[i].teams[0]), unit->getTemplate()->getName().str(), static_cast<UnsignedInt>(unit->getID()), chosen->command,
			hint >= 0 ? RA3AI::toggleHintName(hint) : RA3AI::powerUseName(chosen->use), says, sent ? "" : " (nothing sent)", ms.powerNext);
	return goFor != nullptr ? POWER_SENT_AT : POWER_USED;
}

//-------------------------------------------------------------------------------------------------
//--- the toggles
//-------------------------------------------------------------------------------------------------

/// (88F140) what the data ask of the state, whatever its hint
Bool RA3AIPlayer::toggleMay( const Team &team, const Object *unit, const ToggleState &state, const std::vector<Object *> &hostiles, const Object *target ) const
{
	const TeamMicro &ms = team.micro;
	const auto errand = ms.errands.find(unit->getID());
	const Int task = errand != ms.errands.end() ? errand->second : 0;
	if (((state.neverInStates >> ms.state) & 1u) != 0 || ((state.neverInTasks >> task) & 1u) != 0)
		return FALSE;
	if ((state.powerAbove.given && state.powerAbove.value >= ms.powerAdvantage) || (state.powerBelow.given && ms.powerAdvantage >= state.powerBelow.value) ||
	    (state.costAbove.given && state.costAbove.value >= ms.costAdvantage) || (state.costBelow.given && ms.costAdvantage >= state.costBelow.value))
		return FALSE;
	if (state.onlyWithTarget && target == nullptr)
		return FALSE;
	Real away = 0.0f;
	if (target != nullptr)
	{
		if (state.maxZ.given && std::fabs(unit->getPosition()->z - target->getPosition()->z) > state.maxZ.value)
			return FALSE;
		const ThingTemplate *kind = target->getTemplate();
		if (state.hasNever && (RA3AI::ra3KindsFor(kind) ? state.neverRA3.anyOf(kind) : state.never.any() && kind->isAnyKindOf(state.never)))
			return FALSE;
		away = square(target->getPosition()->x - unit->getPosition()->x) + square(target->getPosition()->y - unit->getPosition()->y);
	}
	if ((state.notNearer.given && square(state.notNearer.value) > away) || (state.notFarther.given && away > square(state.notFarther.value)))
		return FALSE;
	if (state.healthAbove.given && unit->getBodyModule() != nullptr && state.healthAbove.value > healthOf(unit))
		return FALSE;
	if (!state.notWhenClear || ms.tacticalInRange)
		return TRUE;
	// (none about, or only what sits on it)
	const RA3AttachUpdate *sits = hostiles.size() == 1 ? RA3AttachUpdate::of(hostiles.front()) : nullptr;
	return !hostiles.empty() && !(sits != nullptr && sits->getParentID() == unit->getID());
}

/** (8A67A0) TOGGLE_WEAPON: whether the other state's weapon does more. The one against garrisons at one, not one that strays by more than the target is
	* wide, not one that is too slow for it; else by the most either does a second to any of the hostile ones, its target and the team's */
Bool RA3AIPlayer::otherWeaponBetter( const Team &team, const Object *unit, const ToggleState &now, const ToggleState &other, const std::vector<Object *> &hostiles ) const
{
	static const Int garrison = RA3GameObjectTemplate::kindOfBit("GARRISON");
	const TeamMicro &ms = team.micro;
	if (other.weapon == nullptr)
		return FALSE;
	if (now.weapon == nullptr)
		return TRUE;
	Object *target = targetIn(ms, unit);
	if (target != nullptr)
	{
		const RA3ConquerMetrics::Hints mine = RA3ConquerMetrics::hintsOf(now.weapon), its = RA3ConquerMetrics::hintsOf(other.weapon);
		if (RA3GameObjectTemplate::of(target->getTemplate()).hasKindOfBit(garrison) && mine.antiGarrison != its.antiGarrison)
			return its.antiGarrison;
		const Real wide = target->getGeometryInfo().getBoundingCircleRadius() * 2.0f;
		const Bool straysNow = RA3WeaponTemplate::of(now.weapon).ra3ScatterAt(unit, target) > wide;
		const Bool straysThen = RA3WeaponTemplate::of(other.weapon).ra3ScatterAt(unit, target) > wide;
		if (straysNow != straysThen)
			return straysNow;
		if (target->getAI() != nullptr)
		{
			const Real speed = speedOf(target) * LOGICFRAMES_PER_SECOND;
			const Bool hitsNow = !mine.hasMaxSpeed || mine.maxSpeed >= speed, hitsThen = !its.hasMaxSpeed || its.maxSpeed >= speed;
			if (hitsNow != hitsThen)
				return hitsThen;
		}
	}
	else if (hostiles.empty() && ms.target == INVALID_ID && !ms.tacticalInRange)
		return FALSE;
	std::vector<Object *> all = hostiles;
	const ObjectID teams = ms.target != INVALID_ID ? ms.target : ms.tacticalInRange ? ms.tactical : INVALID_ID;
	for (Object *more : {target, teams != INVALID_ID ? TheGameLogic->findObjectByID(teams) : nullptr})
		if (more != nullptr && std::find(all.begin(), all.end(), more) == all.end())
			all.push_back(more);
	const StateWeapon has(unit, now.weapon), would(unit, other.weapon);
	const Real sight = square(unit->getVisionRange() * ms.searchMultiplier);
	Real doesNow = 0.0f, doesThen = 0.0f;
	for (Object *h : all)
	{
		const Bool seen = sight > square(h->getPosition()->x - unit->getPosition()->x) + square(h->getPosition()->y - unit->getPosition()->y);
		if (seen || !now.mustSee)
			doesNow = std::max(doesNow, weaponRate(unit, has, h));
		if (seen || !other.mustSee)
			doesThen = std::max(doesThen, weaponRate(unit, would, h));
	}
	return doesThen > doesNow;
}

/** (8999C0) TOGGLE_DEFENSE_SELF_ONLY: with SelfDefenseDamageFraction, that much of its health is taken from it (while a hostile one has it in reach) and
	* coming; else, but for an idle team, a hostile one has it in reach (DontUseIfInRange: and it has not its own target in reach) */
Bool RA3AIPlayer::defendsItself( const TeamMicro &ms, const Object *unit, const ToggleState &state, const std::vector<Object *> &hostiles ) const
{
	if (state.damagePart.given)
	{
		Real damage = state.lookAhead.given ? RA3AI::incomingDamage(unit, framesOf(state.lookAhead.value)) : 0.0f;
		if (state.lookBehind.given && underFire(unit, hostiles))
			damage += RA3AI::takenDamage(unit, framesOf(state.lookBehind.value));
		return healthOf(unit) > 0.0f && damage / healthOf(unit) >= state.damagePart.value;
	}
	if (ms.state == 8 || !underFire(unit, hostiles))
		return FALSE;
	const Object *target = targetIn(ms, unit);
	return !state.dontUseIfInRange || target == nullptr || unit->getRelationship(target) != ENEMIES || !aWeaponReaches(unit, target, FALSE);
}

/// (899F30, 89A090) another member that is in a state of that hint already has it; first: unless this one goes for it, too, and is nearer
Bool RA3AIPlayer::heldAlready( const Team &team, const Object *unit, const Object *target, Int hint, Bool first, const std::vector<Object *> &members ) const
{
	const Coord3D at = *target->getPosition();
	for (const Object *m : members)
	{
		if (m == unit || targetIn(team.micro, m) != target || hintNow(m) != hint)
			continue;
		if (targetIn(team.micro, unit) != target || !first)
			return TRUE;
		const Real mine = space2(*unit->getPosition(), at), his = space2(*m->getPosition(), at);
		if (mine > his || (mine == his && unit->getID() < m->getID()))
			return TRUE;
	}
	return FALSE;
}

/** (8B9910) TOGGLE_IMMOBILIZE: of what the others go for the one worth holding: one they do not reach and are not faster than, then one they do not reach,
	* then one at the edge of their reach that they are not faster than; the nearest of those alike. Not one that runs away from them */
Object *RA3AIPlayer::worthHolding( const Team &team, const Object *unit, const WeaponTemplate *weapon, Bool first, const std::vector<Object *> &members ) const
{
	std::vector<const Object *> held;
	Object *best = nullptr, *own = targetIn(team.micro, unit);
	Int rank = 0;
	Real nearest = FLT_MAX;
	if (members.size() < 2)
		return nullptr;
	for (const Object *m : members)
	{
		Object *t = m != unit ? targetIn(team.micro, m) : nullptr;
		if (t == nullptr || (t == best && rank >= 3) || std::find(held.begin(), held.end(), t) != held.end() || (weapon != nullptr && !takes(weapon, unit, t)) ||
		    RA3AIUpdateInterface::of(t) == nullptr || RA3AIUpdateInterface::of(t)->getRA3CurLocomotor() == nullptr)
			continue;
		Coord3D goes = {0.0f, 0.0f, 0.0f};
		if (!RA3ObjectExtension::speedToNext(t, goes))		// (6FD340)
			if (const PhysicsBehavior *physics = t->getPhysics())
				goes = *physics->getVelocity();
		const Coord3D &from = *m->getPosition(), &at = *t->getPosition();
		const Real speed2 = square(goes.x) + square(goes.y) + square(goes.z), away2 = space2(at, from);
		const Real along = speed2 > 0.0f && away2 > 0.0f ? (goes.x * (at.x - from.x) + goes.y * (at.y - from.y) + goes.z * (at.z - from.z)) / std::sqrt(speed2 * away2) : 0.0f;
		if (along > 0.70710677f && square(1.2f / LOGICFRAMES_PER_SECOND) <= speed2)
			continue;
		const RA3Weapon *his = RA3Weapon::of(m->getCurrentWeapon());
		if (his == nullptr)
			continue;
		const Bool faster = speedOf(t) >= speedOf(m);
		Int now;
		if (reaches(his, m, t))
		{
			if (!faster || away2 <= square(his->getRA3Reach(m, at.z - from.z) * 0.75f))
				continue;
			now = 1;
		}
		else
			now = faster ? 3 : 2;
		if (t == own && first)
		{
			if (!heldAlready(team, unit, t, RA3AI::TH_IMMOBILIZE, TRUE, members))
				return t;
			held.push_back(t);
			continue;
		}
		const Real distance = std::sqrt(space2(at, *unit->getPosition()));
		if (now < rank || (now == rank && nearest <= distance))
			continue;
		if (heldAlready(team, unit, t, RA3AI::TH_IMMOBILIZE, first, members))
			held.push_back(t);
		else
		{
			best = t;
			rank = now;
			nearest = distance;
		}
	}
	return best;
}

/** (8A6440) TOGGLE_LOCKDOWN: in a fight, of the hostile ones that weapon can hold the one that does the most to a member, if that is more than the unit
	* itself does to any with its plain weapon; its own target stays unless another does a quarter more */
Object *RA3AIPlayer::worthLocking( const Team &team, const Object *unit, const ToggleState &plain, const ToggleState &holds, Bool first, const std::vector<Object *> &members,
								   const std::vector<Object *> &hostiles ) const
{
	if (team.micro.state == 8 || members.size() < 2 || (!first && team.micro.idle.size() < 2) || holds.weapon == nullptr)
		return nullptr;
	const StateWeapon own(unit, plain.weapon);
	Object *target = targetIn(team.micro, unit), *worst = nullptr;
	Real does = 0.0f, targets = 0.0f, most = 0.0f;
	for (Object *h : hostiles)
	{
		does = std::max(does, weaponRate(unit, own, h));
		if (!takes(holds.weapon, unit, h) || (!h->isAbleToAttack() && !(h == target && first)) ||
		    heldAlready(team, unit, h, RA3AI::TH_LOCKDOWN, first, members))
			continue;
		for (Object *m : members)
		{
			if (h == target)
			{
				targets = std::max(targets, weaponRate(h, RA3Weapon::of(h->getCurrentWeapon()), m));
				continue;
			}
			const Real rate = damageRate(h, m);
			if (rate > most)
			{
				most = rate;
				worst = h;
			}
		}
	}
	if (target != nullptr && targets * 1.25f > most)
		return target;
	return most > does ? worst : nullptr;
}

/** (89A280) TOGGLE_SHORT_RANGE_WEAPON: that weapon reaches the unit's target; with ToggleShortRangeTargetForcesTarget the dearest of the hostile ones it
	* reaches and does something to: the unit goes for that */
Bool RA3AIPlayer::shortRangeServes( const TeamMicro &ms, const Object *unit, const ToggleState &state, const std::vector<Object *> &hostiles, Object *&goFor ) const
{
	goFor = nullptr;
	if (state.weapon == nullptr)
		return FALSE;
	const StateWeapon weapon(unit, state.weapon);
	// (89A280, 725950, E1) ToggleRangeHysteresis, negative while the other state is on: only its square is used, added to the distance's, so it
	// makes the reach shorter in both states (the original's error, kept). CSE_RA3_AI_TOGGLE_HYSTERESIS_OLD=1: not asked
	const Real apart = switchOn(CSE_LOGIC_ENV("CSE_RA3_AI_TOGGLE_HYSTERESIS_OLD")) ? state.hysteresis : 0.0f;
	if (!state.forcesTarget)
	{
		const Object *target = targetIn(ms, unit);
		return target != nullptr && reaches(weapon, unit, target, apart);
	}
	Real most = -1.0f;
	for (Object *h : hostiles)
		if (costOf(h) > most && reaches(weapon, unit, h, apart) && takes(state.weapon, unit, h))
		{
			goFor = h;
			most = costOf(h);
		}
	return goFor != nullptr;
}

/** (8B96D0, 8B97E0, 88EBD0, 8834E0) TOGGLE_AOE_ATTACK: round the unit, or its target, within its radii of straying and damage, it strikes more than
	* TotalValueGreaterThan: each hostile one 1 (IsDisablingAttack: its cost, not a wall's, nor, when it is to go on, one's that is disabled already), less
	* its own side's with AffectsFriendlies, less itself with AffectsSelf. None: there is nothing to ask */
Bool RA3AIPlayer::strikesEnough( const TeamMicro &ms, const Object *unit, const ToggleState &state, Bool goesOn, const std::vector<Object *> &hostiles ) const
{
	static const Int wall = RA3GameObjectTemplate::kindOfBit("WALL_SEGMENT"), husk = RA3GameObjectTemplate::kindOfBit("HUSK");
	const Object *target = targetIn(ms, unit);
	const RA3WeaponTemplate &weapon = RA3WeaponTemplate::of(state.weapon);
	const Real scatter = target ? weapon.ra3ScatterAt(unit, target) : weapon.getScatterRadius();
	const Real radius = scatter + widthOf(weapon, unit);
	const Coord3D at = state.atTarget ? *target->getPosition() : *unit->getPosition();
	const auto struck = [&](const Object *o)
	{
		return !o->isEffectivelyDead() && space2(*o->getPosition(), at) <= radius * radius &&
			(!state.disabling || ((!o->isDisabled() || !goesOn) && !RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(wall))) &&
			takes(state.weapon, unit, o);
	};
	const auto worth = [&state](const Object *o) { return state.disabling ? costOf(o) : 1.0f; };
	Real value = 0.0f;
	for (const Object *h : hostiles)
		value += struck(h) ? worth(h) : 0.0f;
	if (!state.affectsFriendlies && state.affectsSelf && struck(unit))
		value -= worth(unit);
	if (state.affectsFriendlies)
	{
		const Bool friends112 = switchOn(CSE_LOGIC_ENV("CSE_RA3_AI_AREA_FRIENDS_OLD"));
		for (const Seen &s : m_seen)
			if ((s.relation == 8 || s.relation == 1) && (s.obj != unit || state.affectsSelf) && !RA3GameObjectTemplate::of(s.obj->getTemplate()).hasKindOfBit(husk) &&
			    (!friends112 || (!s.obj->isOffMap() && RA3AI::isAbout(s.obj))) && struck(s.obj))
				value -= worth(s.obj);
	}
	return value > static_cast<Real>(state.totalValue);
}

/// (883EA0) it can still take such a one's weapon: it has not LeechWeaponUpgrade, and its listener knows that kind
Bool RA3AIPlayer::mayTakeWeapon( const Object *unit, const Object *target, const ToggleState &state )
{
	if (state.leechUpgrade != nullptr && RA3ObjectExtension::hasUpgrade(unit, state.leechUpgrade))
		return FALSE;
	const RA3SecondaryObjectListenerModule *listener = state.leechBySecondary ? moduleOf<RA3SecondaryObjectListenerModule>(unit) : nullptr;
	return listener == nullptr || listener->knows(target);
}

/** (899B90, 899DF0) TOGGLE_LEECH_HEALTH_AND_WEAPON: its target is an enemy nearly dead whose weapon it can take, and (when it is to go on) no other member is
	* better placed to: in reach, then healthier, then nearer; or it is hurt by a quarter itself and the team stands well enough, retreats, or it is on its way to be
	* repaired */
Bool RA3AIPlayer::leeches( const Team &team, const Object *unit, const ToggleState &state, Bool goesOn, const std::vector<Object *> &members ) const
{
	const TeamMicro &ms = team.micro;
	const Object *target = targetIn(ms, unit);
	if (target == nullptr)
		return FALSE;
	const auto reachesWith = [target](const Object *o, const ToggleState &s) { return s.weapon != nullptr && reaches(StateWeapon(o, s.weapon), o, target); };
	Bool takesWeapon = target->getBodyModule() != nullptr && healthPart(target) <= state.leechTargetPart && unit->getRelationship(target) == ENEMIES &&
		mayTakeWeapon(unit, target, state);
	if (takesWeapon && goesOn)
	{
		const Bool mine = reachesWith(unit, state);
		const Real health = healthOf(unit), away = space2(*unit->getPosition(), *target->getPosition());
		for (const Object *m : members)
		{
			if (m == unit || targetIn(ms, m) != target)
				continue;
			const ToggleState *his = nullptr;
			for (const RA3AI::AbilityDef &a : RA3AI::abilitiesOf(m->getTemplate()))
				for (const ToggleState &s : a.states)
					if (s.hasInfo && s.hint == RA3AI::TH_LEECH_HEALTH_AND_WEAPON)
						his = &s;
			if (his == nullptr || !mayTakeWeapon(m, target, *his))
				continue;
			const Bool does = reachesWith(m, *his);
			if (does != mine ? mine : healthOf(m) < health || (healthOf(m) == health && away <= space2(*m->getPosition(), *target->getPosition())))
				continue;
			takesWeapon = FALSE;
			break;
		}
	}
	if (takesWeapon)
		return TRUE;
	const auto errand = ms.errands.find(unit->getID());
	return healthPart(unit) < 0.75f && (ms.powerAdvantage >= (goesOn ? state.leechOn : state.leechOff) || ms.state == 1 ||
		(errand != ms.errands.end() && errand->second == ERRAND_REPAIR));
}

/// (8C7A30) TOGGLE_STEALTH_OTHERS: an idle team has a member in its field that no other member's field has
Bool RA3AIPlayer::hidesSomebody( const TeamMicro &ms, const Object *unit, const ToggleState &state, const std::vector<Object *> &members ) const
{
	const RA3InvisibilityBroadcastUpdate *field = state.stealthsOthers ? moduleOf<RA3InvisibilityBroadcastUpdate>(unit) : nullptr;
	if (ms.state != 8 || field == nullptr)
		return FALSE;
	std::vector<const RA3InvisibilityBroadcastUpdate *> others;
	for (const Object *m : members)
		if (m != unit && hintNow(m) == RA3AI::TH_STEALTH_OTHERS)
			if (const RA3InvisibilityBroadcastUpdate *his = moduleOf<RA3InvisibilityBroadcastUpdate>(m))
				others.push_back(his);
	return std::any_of(members.begin(), members.end(), [&](const Object *m) {
		return field->takes(m) && std::none_of(others.begin(), others.end(), [m](const RA3InvisibilityBroadcastUpdate *his) { return his->takes(m); });
	});
}

/// (8CEB60) 0: it stays; 1: over, and no other member's power of that use this time; 2: over. goFor: one the unit is to go for
Int RA3AIPlayer::toggleSays( Team &team, Object *unit, const RA3AI::AbilityDef &a, const std::vector<Object *> &members, const std::vector<Object *> &hostiles,
							 Object *&goFor )
{
	TeamMicro &ms = team.micro;
	const Int in = RA3ToggleAbilityUpdate::stateOf(unit, a.power);
	if (in < 0 || in > 1 || a.states.size() < 2 || !a.states[0].hasInfo || !a.states[1].hasInfo)
		return 0;
	const ToggleState &now = a.states[in], &other = a.states[1 - in];
	const Object *target = targetIn(ms, unit);
	if (!toggleMay(team, unit, other, hostiles, target))
		return 0;
	if (!toggleMay(team, unit, now, hostiles, target))
		return 2;
	const auto others = [&](Int hint) {		// (6DDDD0, vt+120) another one like it is in such a state
		return std::any_of(members.begin(), members.end(), [&](const Object *m) {
			return m != unit && m->getTemplate() == unit->getTemplate() && hintNow(m) == hint && (hint != RA3AI::TH_ONE_PER_TARGET ||
				(targetIn(ms, m) == target && (now.hint == hint || aWeaponReaches(m, target))));
		});
	};
	const auto fighting = [&]() {			// (8994C0, 8995D0) how many others have the target in reach
		return static_cast<Int>(std::count_if(members.begin(), members.end(), [&](const Object *m) {
			return m != unit && targetIn(ms, m) == target && aWeaponReaches(m, target);
		}));
	};
	const auto protects = [&]() {			// (899740, 899880) hostile ones, not hurt to a quarter, three others that do something to their targets
		return ms.state != 1 && !hostiles.empty() && healthPart(unit) >= 0.25f && !others(RA3AI::TH_DEFENSE_PROTECT_OTHERS) &&
			std::count_if(members.begin(), members.end(), [&](Object *m) { return m != unit && damageRate(m, targetIn(ms, m)) > 0.0f; }) >= 3;
	};
	const auto backsOff = [&]() {
		const auto errand = ms.errands.find(unit->getID());
		return errand != ms.errands.end() && errand->second == ERRAND_BACK_OFF;
	};
	const auto fewForThat = [&](const ToggleState &s) {	// (8B96D0, 8B97E0) no weapon, one that only disables and nobody else, no target to aim round
		return s.weapon == nullptr || (s.disabling && members.size() < 2) || (s.atTarget && target == nullptr);
	};
	// by the hint of the state it would go to
	switch (other.hint)
	{
		case RA3AI::TH_DEFAULT:
			break;
		case RA3AI::TH_ALWAYS:
			return 2;
		case RA3AI::TH_ONE_PER_TARGET:
			return target != nullptr && !others(RA3AI::TH_ONE_PER_TARGET) && fighting() >= other.otherAttackers ? 1 : 0;
		case RA3AI::TH_DEFENSE_PROTECT_OTHERS:
			if (ms.state == 1 && switchOn(CSE_LOGIC_ENV("CSE_RA3_AI_PROTECT_RETREAT_OLD")))
				return 2;	// (899740, E2: 899755 mov eax, 2 while retreating)
			return protects() ? 1 : 0;
		case RA3AI::TH_DEFENSE_SELF_ONLY:
			return defendsItself(ms, unit, other, hostiles) ? 2 : 0;
		case RA3AI::TH_WEAPON:
			return otherWeaponBetter(team, unit, now, other, hostiles) ? 2 : 0;
		case RA3AI::TH_TRANSFORM:
			break;
		case RA3AI::TH_SHORT_RANGE_WEAPON:
			return shortRangeServes(ms, unit, other, hostiles, goFor) ? 2 : 0;
		case RA3AI::TH_IMMOBILIZE:
			goFor = worthHolding(team, unit, other.weapon, FALSE, members);
			return goFor != nullptr ? 1 : 0;
		case RA3AI::TH_LOCKDOWN:
			goFor = worthLocking(team, unit, now, other, FALSE, members, hostiles);
			return goFor != nullptr ? 1 : 0;
		case RA3AI::TH_AOE_ATTACK:
			return !fewForThat(other) && strikesEnough(ms, unit, other, TRUE, hostiles) ? 1 : 0;
		case RA3AI::TH_LEECH_HEALTH_AND_WEAPON:
			return leeches(team, unit, other, TRUE, members) ? 2 : 0;
		case RA3AI::TH_STEALTH_OTHERS:
			return !backsOff() && hidesSomebody(ms, unit, other, members) ? 1 : 0;
		default:
			return 0;
	}
	// (8A6DB0) TOGGLE_TRANSFORM, to it or from it: with somebody about, where the other state may be, for the better weapon
	if (other.hint == RA3AI::TH_TRANSFORM || now.hint == RA3AI::TH_TRANSFORM)
	{
		const Coord3D &at = *unit->getPosition();
		return (!hostiles.empty() || ms.target != INVALID_ID || ms.tacticalInRange) &&
			(other.location & (TheTerrainLogic->isUnderwater(at.x, at.y) ? RA3AI::LOCATION_WATER : RA3AI::LOCATION_LAND)) != 0 &&
			otherWeaponBetter(team, unit, now, other, hostiles) ? 2 : 0;
	}
	// by the hint of the state it is in
	switch (now.hint)
	{
		case RA3AI::TH_ONE_PER_TARGET:
			return target == nullptr ? 2 : others(RA3AI::TH_ONE_PER_TARGET) ? 1 : fighting() >= now.otherAttackers ? 0 : 2;
		case RA3AI::TH_DEFENSE_PROTECT_OTHERS:
			if (ms.state == 1 && switchOn(CSE_LOGIC_ENV("CSE_RA3_AI_PROTECT_RETREAT_OLD")))
				return 0;	// (899880, E2: 899895 xor eax, eax stays on while retreating)
			return protects() ? 0 : 1;
		case RA3AI::TH_DEFENSE_SELF_ONLY:
			return defendsItself(ms, unit, now, hostiles) ? 0 : 2;
		case RA3AI::TH_WEAPON:
			return otherWeaponBetter(team, unit, now, other, hostiles) ? 2 : 0;
		case RA3AI::TH_SHORT_RANGE_WEAPON:
		{
			// (89A1F0) without a target it waits a second while hostile ones are about
			UnsignedInt &until = ms.toggleWaits[unit->getID()];
			const UnsignedInt frame = TheGameLogic->getFrame();
			if (now.weapon != nullptr && !now.forcesTarget && target == nullptr && !hostiles.empty())
			{
				if (until == 0)
					until = frame + LOGICFRAMES_PER_SECOND;
				if (until >= frame)
					return 0;
			}
			until = 0;
			return shortRangeServes(ms, unit, now, hostiles, goFor) ? 0 : 2;
		}
		case RA3AI::TH_IMMOBILIZE:
			goFor = worthHolding(team, unit, now.weapon, TRUE, members);
			return goFor != nullptr ? 0 : 2;
		case RA3AI::TH_LOCKDOWN:
			goFor = worthLocking(team, unit, other, now, TRUE, members, hostiles);
			return goFor != nullptr ? 0 : 2;
		case RA3AI::TH_AOE_ATTACK:
			return fewForThat(now) || !strikesEnough(ms, unit, now, FALSE, hostiles) ? 2 : 0;
		case RA3AI::TH_LEECH_HEALTH_AND_WEAPON:
			return leeches(team, unit, now, FALSE, members) ? 0 : 2;
		case RA3AI::TH_STEALTH_OTHERS:
			return !backsOff() && !hidesSomebody(ms, unit, now, members) ? 1 : 0;
		default:
			return 0;
	}
}
