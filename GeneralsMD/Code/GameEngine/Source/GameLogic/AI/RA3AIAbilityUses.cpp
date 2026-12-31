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
// RA3AIAbilityUses.cpp -- when a member of a computer's team uses one of its abilities, and at what (E1: the uses' tables C5E088 .. C5E710). Each use
// answers for a unit: SAYS_NO, SAYS_ONCE (nobody else of the team this time), SAYS_YES, or SAYS_ALL (every member that has one like it).
// RA3AIToggles.cpp asks them and sends what they choose; the toggles are there as well.
//
//   AOE_ATTACK 8C7660, its place 8C7240          DUMB_FIRE 88EE60          RUSH_ATTACK 8992C0, its target 8991F0
//   ATTACHED_BOMB 8976E0                         INSTAKILL 883860, 883770  SPEED_BOOST 8839D0
//   DISCHARGE 897C70    DISGUISE 8A6230          INVULNERABILITY 897E90    TIME_WARP 8993D0    DOMINATE 8892C0
//
// CSE_RA3_AI_ABILITY_USES_OLD=1: powerSays (RA3AIMicro.cpp).
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3AIPlayer.h"

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3DominateEnemySpecialPower.h"
#include "GameLogic/Module/RA3ReconstituteStateSpecialAbility.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3StoreCurrentStateUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectResourceInfo.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"	// the logic's transcendental functions

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace RA3WeaponReach { Bool ofAny( const Object *obj, const Object *target, Bool riders ); }	// RA3FsmTable.cpp

namespace
{

Bool abilityStep112( const char *old ) { return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'); }

enum Answer { SAYS_NO, SAYS_ONCE, SAYS_YES, SAYS_ALL };
enum { NO_TARGET = 4 };		///< (a power's TargetType)
enum { AT_NEAREST, AT_CENTER_OF_ENEMIES, AT_MAXIMUM_DAMAGE };	///< AoeAttackPowerLocationPreference

typedef std::vector<Object *> Units;

Real square( Real x ) { return x * x; }

Real flat2( const Coord3D &a, const Coord3D &b )
{
	return square(a.x - b.x) + square(a.y - b.y);
}

Real space2( const Coord3D &a, const Coord3D &b )
{
	return flat2(a, b) + square(a.z - b.z);
}

Real healthOf( const Object *o )
{
	const BodyModuleInterface *body = o->getBodyModule();
	return body ? body->getHealth() : 0.0f;
}

Real healthPart( const Object *o )
{
	const BodyModuleInterface *body = o->getBodyModule();
	return body && body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : 0.0f;
}

Real costOf( const Object *o )
{
	return static_cast<Real>(RA3ObjectResourceInfo::of(o->getTemplate()).getBuildCost());
}

/// (7188A0) something hurt it that many seconds ago or less
Bool hurtWithin( const Object *o, Int seconds )
{
	const UnsignedInt *last = o->getBodyModule() ? o->getBodyModule()->getLastDamageTimestamp() : nullptr;
	return last != nullptr && *last != 0 && *last != 0xffffffff && *last + seconds * LOGICFRAMES_PER_SECOND >= TheGameLogic->getFrame();
}

/// (813A40) one of its weapons reaches that one
Bool inReach( const Object *unit, const Object *target )
{
	if (abilityStep112(CSE_LOGIC_ENV("CSE_RA3_AI_REACH_LEGAL_OLD")))
		return RA3WeaponReach::ofAny(unit, target, TRUE);
	for (Int slot = 0; slot < unit->getWeaponSlotCount(); ++slot)
		if (const Weapon *w = unit->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(slot)))
			if (w->isWithinAttackRange(unit, target))
				return TRUE;
	return FALSE;
}

/// TargetObjectInclude, TargetObjectExclude
Bool isOfItsKinds( const RA3AI::AbilityDef &use, const Object *o )
{
	return !((use.includeRA3.any() && !use.includeRA3.anyOf(o->getTemplate())) || use.excludeRA3.anyOf(o->getTemplate()));
}

/// (7142D0 -> 75B330) what one hit of it does to that one, with the source's damage bonus
Real hitOn( const WeaponTemplate *weapon, const Object *source, const Object *target )
{
	const RA3WeaponTemplate *t = RA3WeaponTemplate::cast(weapon);
	if (t == nullptr)
		return 0.0f;
	WeaponBonus bonus;
	if (abilityStep112(CSE_LOGIC_ENV("CSE_RA3_AI_HIT_BONUS_OLD")))
		if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(source))
			bonus.setField(WeaponBonus::DAMAGE, bonus.getField(WeaponBonus::DAMAGE) * pool->multiplier(SageAttributeModifierPool::DAMAGE_MULT));
	return t->ra3EstimateNuggets(source, target, bonus);
}

/// (7141F0, 78CCA0) the widest of its effects, a warhead's among them, as wide as that unit makes it
Real widthOf( const WeaponTemplate *weapon, const Object *source )
{
	const RA3WeaponTemplate *t = RA3WeaponTemplate::cast(weapon);
	Real widest = 0.0f;
	if (t != nullptr)
		for (const RA3WeaponEffectNugget *effect : t->getNuggets())
			widest = std::max(widest, effect->reachAround(*t, source));
	return widest;
}

template <class Module> const Module *moduleOf( const Object *o )
{
	for (BehaviorModule **m = o->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
		if (const Module *found = dynamic_cast<const Module *>(*m))
			return found;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
//--- an area
//-------------------------------------------------------------------------------------------------

/// (88EBD0) what an area attack is worth at a place
class AreaAttack
{
public:
	AreaAttack( const RA3AI::AbilityDef &use, const Object *unit, const Units &hostiles, const Units &friends ) :
		m_use(use), m_unit(unit), m_hostiles(hostiles), m_friends(friends), m_weapon(RA3WeaponTemplate::cast(use.weapon)),
		m_radius(std::max(widthOf(use.specialWeapon, unit), widthOf(use.weapon, unit)))
	{
	}

	Real radius() const { return m_radius; }

	/// the hostile ones it takes, less its own side's (AffectsFriendlies) and itself (AffectsSelf): by number, for a disabling one by cost
	Real worthAt( const Coord3D &place ) const
	{
		Real worth = 0.0f;
		for (const Object *h : m_hostiles)
			worth += valueOf(h, place);
		if (m_use.affectsFriendlies)
			for (const Object *f : m_friends)
				worth -= f != m_unit || m_use.affectsSelf ? valueOf(f, place) : 0.0f;
		else if (m_use.affectsSelf)
			worth -= valueOf(m_unit, place);
		return worth;
	}

	Bool pays( const Coord3D &place ) const { return worthAt(place) > static_cast<Real>(m_use.totalValue); }

private:
	/// (8834E0) CSE_RA3_AI_TAKES_OLD=1: only what its RadiusDamageAffects names, and of whatever class
	Real valueOf( const Object *o, const Coord3D &place ) const
	{
		static const Int wall = RA3GameObjectTemplate::kindOfBit("WALL_SEGMENT");
		if (o->isEffectivelyDead() || space2(*o->getPosition(), place) > square(m_radius))
			return 0.0f;
		if (m_use.disabling && (o->isDisabled() || RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(wall)))
			return 0.0f;
		if (m_weapon != nullptr && (RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_AI_TAKES_OLD")) ? !m_weapon->ra3WouldDo(o, m_unit) :
				m_weapon->ra3EffectsRefuse(o, m_unit)))
			return 0.0f;
		return m_use.disabling ? costOf(o) : 1.0f;
	}

	const RA3AI::AbilityDef &m_use;
	const Object *m_unit;
	const Units &m_hostiles, &m_friends;
	const RA3WeaponTemplate *m_weapon;
	Real m_radius;
};

} // namespace

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::abilityUsesAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_ABILITY_USES_OLD");
	return togglesAsOriginal() && !(old != nullptr && old[0] == '1');
}

/** round itself, or its target: there or not. Else where a hostile one stands, in its power's range, where nobody used one a short while ago (8ADB70): the
	* nearest, the one nearest to the middle of them all, or where it does the most */
Int RA3AIPlayer::saysArea( const Team &team, Object *unit, const RA3AI::AbilityDef &use, const std::vector<Object *> &hostiles, PowerAim &aim ) const
{
	static const Int husk = RA3GameObjectTemplate::kindOfBit("HUSK");
	const TeamMicro &ms = team.micro;
	Units friends;
	if (use.affectsFriendlies)
	{
		const Bool friends112 = abilityStep112(CSE_LOGIC_ENV("CSE_RA3_AI_AREA_FRIENDS_OLD"));
		for (const Seen &s : m_seen)
			if ((s.relation == 8 || s.relation == 1) &&
			    (friends112 ? (!s.obj->isOffMap() && RA3AI::isAbout(s.obj) && !RA3GameObjectTemplate::of(s.obj->getTemplate()).hasKindOfBit(husk))
			                : !s.obj->isKindOf(KINDOF_PROJECTILE)))
				friends.push_back(s.obj);
	}
	const AreaAttack attack(use, unit, hostiles, friends);
	if (use.targetType == NO_TARGET)
	{
		const Object *round = use.emanation == 1 ? targetIn(ms, unit) : unit;
		return round != nullptr && attack.pays(*round->getPosition()) ? SAYS_ONCE : SAYS_NO;
	}
	std::vector<Coord3D> places;
	for (const Object *h : hostiles)
	{
		const Coord3D &at = *h->getPosition();
		const char *why = nullptr;
		if (space2(*unit->getPosition(), at) <= square(use.startRange) &&
		    std::none_of(ms.blocks.begin(), ms.blocks.end(), [&at](const TeamMicro::Block &b) { return space2(at, b.at) <= square(b.radius); }) &&
		    RA3SpecialPowerModule::ra3TargetValid(unit, use.power, &at, nullptr, &why))
			places.push_back(at);
	}
	if (std::none_of(places.begin(), places.end(), [&attack](const Coord3D &at) { return attack.pays(at); }))
		return SAYS_NO;
	Coord3D from = *unit->getPosition();
	if (use.locPref == AT_CENTER_OF_ENEMIES)
	{
		from.zero();
		for (const Object *h : hostiles)
			from.add(*h->getPosition());
		from.scale(1.0f / static_cast<Real>(hostiles.size()));
	}
	Real most = -FLT_MAX;
	for (const Coord3D &at : places)
	{
		const Real good = use.locPref == AT_MAXIMUM_DAMAGE ? attack.worthAt(at) : -space2(at, from);
		if (good > most)
		{
			most = good;
			aim.at = at;
		}
	}
	aim.hasAt = TRUE;
	aim.blockRadius = attack.radius();
	aim.blockFrames = static_cast<UnsignedInt>(static_cast<Int>(use.blockTime * LOGICFRAMES_PER_SECOND));
	return SAYS_YES;
}

/** at a garrison (UseToCounterGarrison), or at one of its kinds: when it is hurt, or that one could shoot at it from where it is and it is near. Only a power
	* with a filter of its own is told at whom */
Int RA3AIPlayer::saysRush( const Team &team, const Object *unit, const RA3AI::AbilityDef &use, PowerAim &aim ) const
{
	static const Int garrison = RA3GameObjectTemplate::kindOfBit("GARRISON");
	Object *target = targetIn(team.micro, unit);
	if (target == nullptr)
		return SAYS_NO;
	const Bool itsKind = isOfItsKinds(use, target);
	if (!(use.counterGarrison && RA3GameObjectTemplate::of(target->getTemplate()).hasKindOfBit(garrison)))
	{
		if (!itsKind)
			return SAYS_NO;
		const Real away = flat2(*unit->getPosition(), *target->getPosition());
		const Weapon *its = target->getCurrentWeapon();
		const Real itsReach = its == nullptr ? 0.0f
			: abilityStep112(CSE_LOGIC_ENV("CSE_RA3_AI_OWNER_REACH_OLD")) ? RA3Weapon::orNone(its).getReachOfOwner(target) : its->getAttackRange(target);
		if (!(hurtWithin(unit, 4) && use.healthFraction > healthPart(unit)) &&
		    !(its != nullptr && away <= square(itsReach) && square(use.distance) > away))
			return SAYS_NO;
	}
	const RA3ObjectFilter *filter = use.power->getRA3ObjectFilter();
	if (itsKind && filter != nullptr && filter->matches(target, unit))
		aim.target = target;
	return SAYS_YES;
}

/** the damage on its way to it and that of the last while, as a part of its health: less than the lower of the two fractions no, from the higher one yes. In
	* between: not when its way turns too far from where it looks, nor below the fraction for its being in reach of its target or not */
Int RA3AIPlayer::saysInvulnerable( const Team &team, const Object *unit, const RA3AI::AbilityDef &use ) const
{
	const auto framesOf = [](Real seconds) { return static_cast<UnsignedInt>(static_cast<Int>(std::ceil(seconds * LOGICFRAMES_PER_SECOND))); };
	const RA3AI::DamageTracking &kept = RA3AI::damageTrackingOf(unit->getTemplate());
	const Real damage = (kept.incoming ? RA3AI::incomingDamage(unit, framesOf(use.invLookAhead)) : 0.0f) +
		(kept.taken ? RA3AI::takenDamage(unit, framesOf(use.invLookBehind)) : 0.0f);
	const Real health = healthOf(unit);
	if (health <= 0.0f || damage / health < std::min(use.invOut, use.invIn))
		return SAYS_NO;
	const Real part = damage / health;
	if (part >= std::max(use.invOut, use.invIn))
		return SAYS_YES;
	const Object *target = targetIn(team.micro, unit);
	if (use.invAngle < 2.0f * PI - 0.0001f)
	{
		// (AI +0x150 -> +20: its path's last node)
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(unit);
		const RA3Mover *mover = ai ? ai->getRA3Mover() : nullptr;
		Coord3D to;
		if (mover != nullptr && mover->getPath().tail() >= 0)
			to.set(mover->getPath().node(mover->getPath().tail()).pos.x, mover->getPath().node(mover->getPath().tail()).pos.y, 0.0f);
		else if (target != nullptr)
			to = *target->getPosition();
		else
			return SAYS_YES;
		const Real x = to.x - unit->getPosition()->x, y = to.y - unit->getPosition()->y, length = std::sqrt(x * x + y * y);
		const Coord3D *looks = unit->getUnitDirectionVector2D();
		if (length > 0.0f && DETMATH_cosf(use.invAngle) > (looks->x * x + looks->y * y) / length)
			return SAYS_NO;
	}
	if (target != nullptr && unit->getRelationship(target) != ALLIES)
	{
		const Weapon *weapon = unit->getCurrentWeapon();
		if ((weapon != nullptr && weapon->isWithinAttackRange(unit, target) ? use.invIn : use.invOut) > part)
			return SAYS_NO;
	}
	return SAYS_YES;
}

/** alone, sent at an object: as a unit of that one's owner that the power's filter takes, unless he looks like something that owner can build already. With
	* others: as the first of the team that the filter takes, unless he looks like something his own side can build */
Int RA3AIPlayer::saysDisguise( const Operation &op, const Object *unit, const RA3AI::AbilityDef &use, const std::vector<Object *> &members, PowerAim &aim ) const
{
	const RA3SpecialDisguiseUpdate *disguise = RA3SpecialDisguiseUpdate::of(unit);
	const RA3ObjectFilter *filter = use.power->getRA3ObjectFilter();
	if (disguise == nullptr || filter == nullptr)
		return SAYS_NO;
	// (845250: whether he has what it takes for it does not matter)
	const auto passesFor = [disguise](const Player *who) {
		const ThingTemplate *looks = disguise->getDisguisedTemplate();
		if (looks == nullptr || !who->allowedToBuild(looks))
			return false;
		const BuildableStatus buildable = RA3GameObjectTemplate::buildableOf(looks);
		return buildable != BSTATUS_NO && (buildable != BSTATUS_ONLY_BY_AI || who->getPlayerType() == PLAYER_COMPUTER);
	};
	if (members.size() != 1)
	{
		if (passesFor(m_player))
			return SAYS_NO;
		for (Object *m : members)
			if (filter->matches(m, unit))
			{
				aim.target = m;
				return SAYS_YES;
			}
		return SAYS_NO;
	}
	const Object *goal = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
	const Player *theirs = goal ? goal->getControllingPlayer() : nullptr;
	if (theirs == nullptr || passesFor(theirs))
		return SAYS_NO;
	for (ObjectID id : RA3GlobalSettings1C::playerObjectSet(theirs->getPlayerIndex(), RA3GlobalSettings1C::SET_UNITS))
	{
		Object *o = TheGameLogic->findObjectByID(id);
		if (o != nullptr && filter->matches(o, unit))
		{
			aim.target = o;
			return SAYS_YES;
		}
	}
	return SAYS_NO;
}

/// (88EE60) the nearest one of its kinds in the 2D circle ahead of it (Distance across), no farther than 0.8 off its nose: an enemy, on land or water as Location has it
Int RA3AIPlayer::saysDumbFire( const Object *unit, const RA3AI::AbilityDef &use, const std::vector<Object *> &hostiles ) const
{
	if (hostiles.empty())
		return SAYS_NO;
	const Bool vis112 = abilityStep112(CSE_LOGIC_ENV("CSE_RA3_AI_DUMBFIRE_VIS_OLD"));
	static const Real narrow = square(DETMATH_cosf(0.8f));
	const Coord3D &at = *unit->getPosition(), *ahead = unit->getUnitDirectionVector2D();
	const Real half = use.distance * 0.5f;
	const Coord3D middle = {at.x + ahead->x * half, at.y + ahead->y * half, at.z};
	const Seen *nearest = nullptr;
	Real least = FLT_MAX;
	for (const Seen &s : m_seen)
	{
		const Object *o = s.obj;
		if (o == unit || o->isEffectivelyDead() || !isOfItsKinds(use, o))
			continue;
		if (vis112 && (o->isOffMap() || !RA3AI::isAbout(o) || RA3Visibility::hiddenInScan(o, unit)))
			continue;
		const Coord3D &there = *o->getPosition();
		const Real away = space2(there, at), along = (there.x - at.x) * ahead->x + (there.y - at.y) * ahead->y;
		const Bool outOfQuery = vis112
			? flat2(there, middle) > square(half + o->getGeometryInfo().getBoundingCircleRadius())
			: space2(there, middle) > square(half + o->getGeometryInfo().getBoundingSphereRadius());
		if (away >= least || square(along) < narrow * away || outOfQuery)
			continue;
		nearest = &s;
		least = away;
	}
	if (nearest == nullptr || (vis112 ? nearest->obj->getRelationship(unit) : unit->getRelationship(nearest->obj)) != ENEMIES)
		return SAYS_NO;
	const Coord3D &there = *nearest->obj->getPosition();
	return (use.location & (TheTerrainLogic->isUnderwater(there.x, there.y) ? RA3AI::LOCATION_WATER : RA3AI::LOCATION_LAND)) != 0 ? SAYS_YES : SAYS_NO;
}

/// it would soon be dead (its target in reach), run over, or gets back more than a third of its health
static Int saysTimeWarp( const Object *unit, const Object *target, const RA3AI::AbilityDef &use, const Units &hostiles )
{
	if (target != nullptr && inReach(unit, target) && healthPart(unit) < 0.1f)
		return SAYS_YES;
	for (const Object *h : hostiles)
		if (RA3Push::crushes(h, unit, TRUE) && flat2(*h->getPosition(), *unit->getPosition()) < 2500.0f)
			return SAYS_YES;
	// (720020)
	const RA3ReconstituteStateSpecialAbility *warp = moduleOf<RA3ReconstituteStateSpecialAbility>(unit);
	const RA3StoreCurrentStateUpdate *store = moduleOf<RA3StoreCurrentStateUpdate>(unit);
	const RA3StoreCurrentStateUpdate::Snapshot *then = warp && store ? store->findSnapshotStepsBack(warp->stepsBack()) : nullptr;
	const BodyModuleInterface *body = unit->getBodyModule();
	return then != nullptr && body != nullptr && (then->health - body->getHealth()) / body->getMaxHealth() > 0.33f ? SAYS_YES : SAYS_NO;
}

/// those it would win over cost more than half as much as it does
static Int saysDominate( const Object *unit, const RA3AI::AbilityDef &use, const Units &hostiles )
{
	const RA3DominateEnemySpecialPower *module = moduleOf<RA3DominateEnemySpecialPower>(unit);
	const RA3ObjectFilter *filter = use.power->getRA3ObjectFilter();
	if (module == nullptr)
		return SAYS_NO;
	Real worth = 0.0f;
	for (const Object *h : hostiles)
		if (flat2(*h->getPosition(), *unit->getPosition()) < square(module->radius()) && (filter == nullptr || filter->matches(h, unit)))
			worth += costOf(h);
	return worth > static_cast<Real>(-use.power->getRA3Money()) * 0.5f
		? (abilityStep112(CSE_LOGIC_ENV("CSE_RA3_AI_DOMINATE_ONCE_OLD")) ? SAYS_ONCE : SAYS_YES) : SAYS_NO;	// (8892C0, E1: returns 1)
}

/// (weapon +100 -> +136) how much of its aiming is done
static Real chargedPart( const Object *unit )
{
	const Weapon *w = unit->getCurrentWeapon();
	if (w == nullptr || w->getStatus() != PRE_ATTACK)
		return 0.0f;
	const Int total = RA3Weapon::orNone(w).getRA3PreAttackTotal(unit, unit->getAI() ? unit->getAI()->getCurrentVictim() : nullptr);
	const Int left = static_cast<Int>(w->getPreAttackFinishedFrame()) - static_cast<Int>(TheGameLogic->getFrame());
	return total > 0 && left > 0 ? std::max(0.0f, static_cast<Real>(total - left) / static_cast<Real>(total)) : 1.0f;
}

/// what those of its kind at the same target have charged up would destroy it; or it is hurt
Int RA3AIPlayer::saysDischarge( const Team &team, const Object *unit, const RA3AI::AbilityDef &use, const std::vector<Object *> &members ) const
{
	const Object *target = targetIn(team.micro, unit);
	const Weapon *weapon = unit->getCurrentWeapon();
	if (target == nullptr || weapon == nullptr || target->isEffectivelyDead())
		return SAYS_NO;
	const Real hit = hitOn(weapon->getTemplate(), unit, target);
	Real damage = chargedPart(unit) * hit;
	if (damage == 0.0f)
		return SAYS_NO;
	for (const Object *m : members)
		if (m != unit && m->getTemplate() == unit->getTemplate() && targetIn(team.micro, m) == target)
			damage += chargedPart(m) * hit;
	return damage > healthOf(target) || (hurtWithin(unit, 2) && use.healthFraction > healthPart(unit)) ? SAYS_YES : SAYS_NO;
}

/// one that its power may be used at: the one that costs the most, by its health
static Int saysInstakill( const Object *unit, const RA3AI::AbilityDef &use, const Units &hostiles, Object *&target )
{
	Real most = 0.0f;
	Bool any = FALSE;
	for (Object *h : hostiles)
	{
		const char *why = nullptr;
		if (!RA3SpecialPowerModule::ra3TargetValid(unit, use.power, nullptr, h, &why))
			continue;
		any = TRUE;
		if (costOf(h) * healthOf(h) > most)
		{
			most = costOf(h) * healthOf(h);
			target = h;
		}
	}
	return any ? SAYS_YES : SAYS_NO;
}

/// it sits on somebody: it is not alone, nearly dead, or its bomb is enough for that one
static Int saysAttachedBomb( const Object *unit, const RA3AI::AbilityDef &use, const Units &members )
{
	const RA3AttachUpdate *sits = RA3AttachUpdate::of(unit);
	const Object *on = sits && sits->getParentID() != INVALID_ID ? TheGameLogic->findObjectByID(sits->getParentID()) : nullptr;
	if (on == nullptr)
		return SAYS_NO;
	return members.size() > 1 || (healthPart(unit) < 0.5f && hurtWithin(unit, 5)) || hitOn(use.specialWeapon, unit, on) > healthOf(on) ? SAYS_YES : SAYS_NO;
}

/// in one of its states, or near what the team is sent at: all of them; one that flies home to reload, once it is out of ammunition
static Int saysSpeedBoost( const Object *unit, const RA3AI::AbilityDef &use, Int state, Bool atTactical )
{
	if (((use.useInStates >> state) & 1u) != 0 || (use.useNearTactical && atTactical))
		return SAYS_ALL;
	const Weapon *weapon = use.useWhenOutOfAmmo ? unit->getCurrentWeapon() : nullptr;
	return weapon != nullptr && weapon->getReloadType() == RETURN_TO_BASE_TO_RELOAD && weapon->getRemainingAmmo() == 0 ? SAYS_YES : SAYS_NO;
}

//-------------------------------------------------------------------------------------------------
Int RA3AIPlayer::abilitySays( const Operation &op, const Team &team, Object *unit, const RA3AI::AbilityDef &use, const std::vector<Object *> &members,
							  const std::vector<Object *> &hostiles, PowerAim &aim ) const
{
	switch (use.use)
	{
		case RA3AI::PU_AOE_ATTACK:
			return saysArea(team, unit, use, hostiles, aim);
		case RA3AI::PU_ATTACHED_BOMB:
			return saysAttachedBomb(unit, use, members);
		case RA3AI::PU_DISCHARGE:
			return saysDischarge(team, unit, use, members);
		case RA3AI::PU_DISGUISE:
			return saysDisguise(op, unit, use, members, aim);
		case RA3AI::PU_DOMINATE:
			return saysDominate(unit, use, hostiles);
		case RA3AI::PU_DUMB_FIRE:
			return saysDumbFire(unit, use, hostiles);
		case RA3AI::PU_INSTAKILL:
			return saysInstakill(unit, use, hostiles, aim.target);
		case RA3AI::PU_INVULNERABILITY:
			return saysInvulnerable(team, unit, use);
		case RA3AI::PU_RUSH_ATTACK:
			return saysRush(team, unit, use, aim);
		case RA3AI::PU_SPEED_BOOST:
			return saysSpeedBoost(unit, use, team.micro.state, team.micro.tacticalInRange);
		case RA3AI::PU_TIME_WARP:
			return saysTimeWarp(unit, targetIn(team.micro, unit), use, hostiles);
		default:
			return SAYS_NO;
	}
}
