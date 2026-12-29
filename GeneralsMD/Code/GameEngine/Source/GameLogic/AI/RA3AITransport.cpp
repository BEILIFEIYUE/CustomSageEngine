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

// RA3AITransport.cpp -- which units of the skirmish computer's can get to a target, and by which transport, as Red Alert 3 1.12 reckons it (E1).
//
//   - Before a unit comes into a team it is asked whether there is a way for it (hasWayTo; PathfindingCheckType: to the target, or to within its
//     weapon's range of it). One without a way comes only with a transport that has room for it and a way for both (8D9E20): Recruits.
//   - When the tactic begins its transports load those, and whoever else has room (loadUp, 8BC2C0); it goes when they are in (stillBoarding, 8BCEE0).
//   - They are let out as soon as the team sees its target or fights (unload, 8C9890, 8C97B0).
//
// GGC_RA3_AI_TRANSPORT_OLD=1: updateLift, and everyone is taken. Part of RA3AITactics.cpp's rules
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageGame.h"

#include "GameLogic/RA3AIPlayer.h"

#include "Common/ActionManager.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/SageSettings/SageAIDataSettings.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ConquerMetrics.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/SageStateMachine.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"	// the logic's transcendental functions

#include <algorithm>
#include <cfloat>
#include <cmath>

using namespace RA3GlobalSettings1C;

namespace
{

enum { SURFACE_AIR = 8, SURFACES_WALLS = 0x600 };	// (a locomotor's surfaces; the walls: for one who breaks them)

Bool hasKind( const Object *o, Int bit )
{
	return RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(bit);
}

Object *livingObject( ObjectID id )
{
	Object *o = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr;
	return o != nullptr && !o->isEffectivelyDead() ? o : nullptr;
}

/// (88ADF0) for how many more it has room
Int roomIn( const Object *o )
{
	const ContainModuleInterface *in = o->getContain();
	return in ? std::max(in->getContainMax() - static_cast<Int>(in->getContainCount()), 0) : 0;
}

/// (83AC60) the unit could get into that one now
Bool mayBoard( const Object *unit, const Object *carrier )
{
	return unit != carrier && TheActionManager->canEnterObject(unit, carrier, CMD_FROM_PLAYER, CHECK_CAPACITY);
}

/// GGC_RA3_AI_BOARDING_OLD=1: the walls are open to those who come only when one who was in the team before opens them, and he who cannot get into his
/// transport is left out
Bool boardsAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_BOARDING_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/// (89DA0D and 8BBA11, E2: its KindOf STRUCTURE) the way to a building goes to the cells round it (6AFAE0), so not through the buildings that shut it in.
/// GGC_RA3_AI_REACH_BUILDING_OLD=1: to its middle, and whatever buildings stand side by side join the ground on both sides (6AF3A0, 68C8E0)
Bool goesRound( const Object *target )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_REACH_BUILDING_OLD");
	static const Int structure = RA3GameObjectTemplate::kindOfBit("STRUCTURE");
	return target != nullptr && Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') && hasKind(target, structure);
}

/// (796A20: all of its locomotors; AI +528: those it can use now)
UnsignedInt allSurfaces( const Object *o )
{
	return o ? RA3ConquerMetrics::locomotorSurfaces(o->getTemplate()) : 0;
}

UnsignedInt surfacesNow( const Object *o )
{
	const RA3AIUpdateInterface *ai = o ? RA3AIUpdateInterface::fromAI(o->getAI()) : nullptr;
	return ai ? ai->getRA3LocomotorSet().getValidRA3Surfaces() : 0;
}

/// the first of these that is a kind of ground there are ways for: all of them, without the walls, those it can use now
UnsignedInt firstClass( UnsignedInt all, UnsignedInt now, UnsignedInt walls )
{
	for (const UnsignedInt some : {all | walls, all, now | walls, now})
		if (RA3Pathfinder::ra3IsSurfaceClass(some))
			return some;
	return 0;
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::transportsAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_TRANSPORT_OLD");
	return tacticsAsOriginal() && !(old != nullptr && old[0] == '1');
}

/// (889F90) what its tactic asks by itself, unless the state's data say another
Int RA3AIPlayer::pathCheckOf( const Operation &op ) const
{
	const RA3AI::StateDef &state = stateOf(op);
	if (state.view.has("PathfindingCheckType"))
		return state.view.integer("PathfindingCheckType");
	switch (tacticOf(op).kind)
	{
		case RA3AI::TK_SIMPLE_ATTACK:
		case RA3AI::TK_FLANK_ATTACK:
		case RA3AI::TK_DEFENSE_AVOIDANCE_ATTACK:
		case RA3AI::TK_SIMPLE_SIEGE:
			return CHECK_ATTACK_PATH;
		case RA3AI::TK_REACTIVE_DEFENSE:
		case RA3AI::TK_HUNT:
		case RA3AI::TK_NULL:
		case RA3AI::TK_SCRIPTED:
			return CHECK_NOTHING;
		default:
			return CHECK_PATH;
	}
}

/// (885970) it destroys any side's wall in MaxWallDestroyTimeToCountAsGoThroughWalls: walls do not stop it
Bool RA3AIPlayer::breaksWalls( const Object *unit ) const
{
	const UnsignedInt surfaces = allSurfaces(unit);
	if (unit->getAI() == nullptr || ((surfaces & 0x400) != 0 && (surfaces & SURFACE_AIR) == 0))
		return FALSE;
	const Real longest = m_personality->view.real("MaxWallDestroyTimeToCountAsGoThroughWalls", 1.0f);
	RA3ConquerMetrics::Army one;
	one.add(unit->getTemplate());
	for (const ThingTemplate *wall : RA3AI::wallPieces())
		if (RA3ConquerMetrics::dps(unit->getTemplate(), wall) <= 0.0001f || RA3ConquerMetrics::timeToKill(one, wall) > longest)
			return FALSE;
	return TRUE;
}

Bool RA3AIPlayer::teamBreaksWalls( const std::vector<Object *> &units ) const
{
	static const Int siege = RA3GameObjectTemplate::kindOfBit("SIEGE_WEAPON");
	return std::any_of(units.begin(), units.end(), [this](const Object *o) { return hasKind(o, siege) || breaksWalls(o); });
}

/** (8AFE80, 8AFB70) there is a way for the unit, or for what carries it, to the target, as the check asks: to it, or to a place from which its weapon
	* reaches it (6B2890: a ring at its least range, then one at its range). The answer is kept for a second */
Bool RA3AIPlayer::hasWayTo( Int check, const Object *unit, const Object *carrier, const Coord3D &to, const Object *target, Bool wallsOpen, Bool siegeOpens )
{
	const RA3Pathfinder *paths = RA3Pathfinder::get();
	if (check == CHECK_NOTHING || unit->getAI() == nullptr || paths == nullptr)
		return TRUE;
	// (88AAD0) the team, the unit as a SIEGE_WEAPON, or its weapon
	static const Int siege = RA3GameObjectTemplate::kindOfBit("SIEGE_WEAPON");
	const auto wallsOf = [this, wallsOpen, siegeOpens](const Object *o) -> UnsignedInt
	{
		return o && (wallsOpen || (siegeOpens && boardsAsOriginal() && hasKind(o, siege)) || breaksWalls(o)) ? SURFACES_WALLS : 0;
	};
	const UnsignedInt all = allSurfaces(unit) | allSurfaces(carrier), now = surfacesNow(unit) | surfacesNow(carrier), walls = wallsOf(unit) | wallsOf(carrier);
	if (all == 0 || (all & SURFACE_AIR) != 0)
		return TRUE;
	const UnsignedInt surfaces = firstClass(all, now, walls);
	if (surfaces == 0)
		return FALSE;
	const UnsignedInt frame = TheGameLogic->getFrame();
	const WayKey key = {unit->getID(), surfaces, check, target ? target->getID() : INVALID_ID, target ? 0.0f : to.x, target ? 0.0f : to.y};
	const auto kept = m_ways.find(key);
	if (kept != m_ways.end() && kept->second.until >= frame)
		return kept->second.there;
	const ObjectID ignore = target ? target->getID() : INVALID_ID;
	const Weapon *weapon = check == CHECK_ATTACK_PATH ? unit->getCurrentWeapon() : nullptr;
	Int code;
	// (one without a weapon: the plain way, 8AFC4E)
	if (weapon == nullptr && goesRound(target))		// (89D8B0 -> 6AFF90)
	{
		static const Int underWay = RA3WeaponStatuses::statusIndex("IS_MOVING_TO_RALLY_POINT");
		code = paths->ra3ObjectSurfacesCode(surfaces, RA3WeaponStatuses::isOn(unit, underWay) ? *SageStateKernel::point(*unit->getAI()->getRootStateMachine()) :
			*unit->getPosition(), target, INVALID_ID, TRUE);
	}
	else if (weapon == nullptr)
		code = paths->ra3SurfacesCode(surfaces, *unit->getPosition(), to, ignore);
	else
	{
		// (one on its way to the rally point: from there)
		static const Int rallying = RA3WeaponStatuses::statusIndex("IS_MOVING_TO_RALLY_POINT");
		const Coord3D *rally = RA3WeaponStatuses::isOn(unit, rallying) ? SageStateKernel::point(*unit->getAI()->getRootStateMachine()) : nullptr;
		const Coord3D from = rally ? *rally : *unit->getPosition();
		const RA3AI::SkAIInfo &info = RA3AI::skaiOf(unit->getTemplate());
		code = paths->ra3FireCode(unit, surfaces, from, to, ignore, info.hasInnerDistance ? info.innerDistance : std::max(weapon->getTemplate()->getMinimumAttackRange() - 5.0f, 0.0f),
			info.hasOuterDistance ? info.outerDistance : weapon->getAttackRange(unit));
	}
	const Bool there = code == 0 || code == 2 || code == 3 || code == 8;
	static const Int immobile = RA3GameObjectTemplate::kindOfBit("IMMOBILE");
	const SageAIDataSettings &data = SageAIDataSettings::get();
	if (m_ways.size() > 2000)
		for (auto it = m_ways.begin(); it != m_ways.end();)
			it = it->second.until < frame ? m_ways.erase(it) : std::next(it);
	// (the pathfinder has not got to it yet: asked again the next frame)
	const UnsignedInt keep = code == 6 || code == 7 ? 1 :
		static_cast<UnsignedInt>((target && !hasKind(target, immobile) ? data.m_timeToKeepWayToMobile : data.m_timeToKeepWayToImmobile) * LOGICFRAMES_PER_SECOND);
	m_ways[key] = {frame + keep, there};
	return there;
}

//-------------------------------------------------------------------------------------------------
/** (8BB860 -> 6B2D40, or without a weapon 6AFA60; E1) as hasWayTo for a unit by itself, but reckoned at each look, by its kind (cells' middles, no grid of its
	* own); and it goes on as well when it stands where it could not (7), or behind a broken bridge (9): only no way (1), no such ground (2, 4, 5) or no map (6) is
	* none. GGC_RA3_AI_REACH_CODES_OLD=1: hasWayTo */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::staysOnWay( Int check, const Object *unit, const Coord3D &to, const Object *target, Bool wallsOpen ) const
{
	const RA3Pathfinder *paths = RA3Pathfinder::get();
	const UnsignedInt all = allSurfaces(unit);
	if (check == CHECK_NOTHING || unit->getAI() == nullptr || paths == nullptr || all == 0 || (all & SURFACE_AIR) != 0)
		return TRUE;
	const UnsignedInt surfaces = firstClass(all, surfacesNow(unit), wallsOpen ? SURFACES_WALLS : 0);
	if (surfaces == 0)
		return FALSE;
	const ObjectID ignore = target ? target->getID() : INVALID_ID;
	const Weapon *weapon = check == CHECK_ATTACK_PATH ? unit->getCurrentWeapon() : nullptr;
	const RA3AI::SkAIInfo &info = RA3AI::skaiOf(unit->getTemplate());
	const Int code = weapon == nullptr ? (goesRound(target) ? paths->ra3ObjectSurfacesCode(surfaces, *unit->getPosition(), target, ignore, FALSE)	// (8BBA37)
			: paths->ra3SurfacesCode(surfaces, *unit->getPosition(), to, ignore))
		: paths->ra3FireCode(unit, surfaces, *unit->getPosition(), to, ignore,
			info.hasInnerDistance ? info.innerDistance : std::max(weapon->getTemplate()->getMinimumAttackRange() - 5.0f, 0.0f),
			info.hasOuterDistance ? info.outerDistance : weapon->getAttackRange(unit), TRUE);
	return code == 0 || code == 3 || code == 7 || code == 8 || code == 9;
}

//-------------------------------------------------------------------------------------------------
/** (8BB860, 8BB650, E1 + E2) one of the tactic's gets there: by itself, the walls open when one of all its teams opens them, or, when it is no
	* SIEGE_WEAPON, by getting to one of its SIEGE_WEAPONs that goes nowhere it does not go itself but over walls. inReach: to where its weapon
	* reaches the target; else as the tactic asks */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::getsThere( const Operation &op, const Object *unit, const Coord3D &to, const Object *target, Bool inReach )
{
	static const Int siege = RA3GameObjectTemplate::kindOfBit("SIEGE_WEAPON");
	if (unit->getContainedBy() != nullptr)
		return TRUE;
	Bool wallsOpen = FALSE;
	std::vector<const Object *> weapons;
	for (const Team &team : op.teams)
		for (ObjectID id : team.members)
			if (const Object *o = livingObject(id))
			{
				wallsOpen = wallsOpen || breaksWalls(o);
				if (hasKind(o, siege))
					weapons.push_back(o);
			}
	const Int check = inReach ? static_cast<Int>(CHECK_ATTACK_PATH) : pathCheckOf(op);
	const char *codesOld = GGC_LOGIC_ENV("GGC_RA3_AI_REACH_CODES_OLD");
	if (codesOld != nullptr && codesOld[0] == '1' ? hasWayTo(check, unit, nullptr, to, target, wallsOpen, FALSE)	// (8BB650: only one that breaks them)
		: staysOnWay(check, unit, to, target, wallsOpen))
		return TRUE;
	const RA3Pathfinder *paths = RA3Pathfinder::get();
	const UnsignedInt mine = allSurfaces(unit), others = ~(mine | static_cast<UnsignedInt>(SURFACES_WALLS));
	return !hasKind(unit, siege) && std::any_of(weapons.begin(), weapons.end(), [&](const Object *o) {
		return paths->ra3SurfacesReach(mine, *unit->getPosition(), *o->getPosition(), o->getID()) && o->getAI() != nullptr && (allSurfaces(o) & others) == 0;
	});
}

/// (8A89C0, E1) whether the unit may get into that one, as a team that looks for its units asks: the answer holds for AIData's
/// Optimization_TimeToCacheCanEnterTransport, whatever becomes of the two. GGC_RA3_AI_BOARD_KEPT_OLD=1: asked anew each time
Bool RA3AIPlayer::keptMayBoard( const Object *unit, const Object *carrier )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_BOARD_KEPT_OLD");
	if (old != nullptr && old[0] == '1')
		return mayBoard(unit, carrier);
	const UnsignedInt frame = TheGameLogic->getFrame();
	const std::pair<ObjectID, ObjectID> key(carrier->getID(), unit->getID());
	const auto kept = m_boards.find(key);
	if (kept != m_boards.end() && kept->second.until >= frame)
		return kept->second.there;
	if (m_boards.size() > 4000)		// (ours: the original never forgets one)
		for (auto it = m_boards.begin(); it != m_boards.end();)
			it = it->second.until < frame ? m_boards.erase(it) : std::next(it);
	const Bool may = mayBoard(unit, carrier);
	m_boards[key] = {frame + static_cast<UnsignedInt>(SageAIDataSettings::get().m_timeToKeepMayBoard * LOGICFRAMES_PER_SECOND), may};
	return may;
}

/// (8D9E20, E1 + E2) one for whom the team is full, or that goes nowhere while the team is on foot, waits too: a siege weapon that comes may still open
/// him the way. GGC_RA3_AI_RECRUIT_WAIT_OLD=1: he is out, and the CreateUnits are never too many
Bool RA3AIPlayer::waitsAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_RECRUIT_WAIT_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/// (8BE700, E1) the first siege weapon that comes makes the list of those the others may follow: the team's own are in it. GGC_RA3_AI_SIEGE_LEADS_OLD=1:
/// only those that come
static Bool allSiegeLeads()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_SIEGE_LEADS_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** (8D9E20) whether the unit comes into the team: 1 it does (with whom it needs: r.coming), 0 it does not, 2 it has no way there and no transport has been
	* looked at yet that takes it: it waits for one */
//-------------------------------------------------------------------------------------------------
Int RA3AIPlayer::weigh( Recruits &r, Object *unit )
{
	static const Int siege = RA3GameObjectTemplate::kindOfBit("SIEGE_WEAPON");
	const auto isNew = [&r](const Object *o) { return std::find(r.kinds.begin(), r.kinds.end(), o->getTemplate()) == r.kinds.end(); };
	const auto fits = [&](const Object *a, const Object *b) -> Bool
	{
		if (r.count + (b ? 2 : 1) > r.most)
			return FALSE;
		const Int more = (isNew(a) ? 1 : 0) + (b && isNew(b) && b->getTemplate() != a->getTemplate() ? 1 : 0);
		return r.maxTypes < 0 || static_cast<Int>(r.kinds.size()) + more <= r.maxTypes;
	};
	const auto take = [&](Object *o)
	{
		if (isNew(o))
			r.kinds.push_back(o->getTemplate());
		r.coming.push_back(o);
		++r.count;
		if (hasKind(o, siege))
		{
			if (r.siege.empty() && allSiegeLeads())
				r.siege = r.siegeBefore;
			r.siege.push_back(o);
		}
		if (boardsAsOriginal() && !r.wallsOpen)		// (8D92A0, 8D40A0: from now on, and for those who wait: consider)
			r.wallsOpen = hasKind(o, siege) || breaksWalls(o);
		const Int room = roomIn(o);
		if (room > 0)
			r.rides.push_back({o->getID(), room, std::vector<ObjectID>()});
	};
	const auto ride = [&r](const Object *carrier, const Object *rider)
	{
		for (Ride &one : r.rides)
			if (one.carrier == carrier->getID() && std::find(one.riders.begin(), one.riders.end(), rider->getID()) == one.riders.end())
			{
				one.room -= rider->getTransportSlotCount();
				one.riders.push_back(rider->getID());
				return;
			}
	};
	// (8A3FF0, 8DA4A0) a miner that was made for a team comes for its CreateUnits, the others for the rest
	static const Int harvester = RA3GameObjectTemplate::kindOfBit("HARVESTER");
	if (hasKind(unit, harvester))
	{
		const auto made = m_minersMade.find(unit->getID());
		if ((made != m_minersMade.end() && made->second) != r.created)
			return 0;
	}
	// (for its CreateUnits the team's size is only asked once somebody waits)
	const Bool waits = waitsAsOriginal();
	if (!(waits && r.created && !r.again && r.waiting.empty()) && !fits(unit, nullptr))
		return waits ? 2 : 0;
	if (!r.asksWay || hasWayTo(r.check, unit, nullptr, r.to, r.target, r.wallsOpen))
	{
		take(unit);
		return 1;
	}
	// (88AB50) it follows a siege weapon that goes where it can go
	if (!hasKind(unit, siege))
		for (const Object *leader : r.siege)
		{
			const UnsignedInt own = allSurfaces(unit), his = allSurfaces(leader);
			const Int code = RA3Pathfinder::get()->ra3SurfacesCode(firstClass(own, surfacesNow(unit), breaksWalls(unit) ? SURFACES_WALLS : 0), *unit->getPosition(),
				*leader->getPosition(), leader->getID());
			if ((code >= 4 && code <= 7) || code == 9)
				break;
			if ((code == 0 || code == 3) && (his & ~own & ~SURFACES_WALLS) == 0)
			{
				take(unit);
				return 1;
			}
		}
	if (r.onFoot)
		return waits ? 2 : 0;
	for (const Ride &one : r.rides)
	{
		Object *carrier = one.room >= unit->getTransportSlotCount() ? livingObject(one.carrier) : nullptr;
		if (carrier == nullptr || !keptMayBoard(unit, carrier) || !hasWayTo(r.check, unit, carrier, r.to, r.target, r.wallsOpen))
			continue;
		take(unit);
		ride(carrier, unit);
		return 1;
	}
	for (size_t i = 0; i < r.waiting.size(); ++i)
	{
		Object *other = r.waiting[i];
		const Bool carried = keptMayBoard(unit, other), carries = keptMayBoard(other, unit);
		if ((!carried && !carries) || !hasWayTo(r.check, unit, other, r.to, r.target, r.wallsOpen) || !fits(unit, other))
			continue;
		r.waiting.erase(r.waiting.begin() + i);
		take(unit);
		take(other);
		if (carried)
			ride(other, unit);
		else
			ride(unit, other);
		return 1;
	}
	return 2;
}

/// (8DA4A0) the next one: and, when it comes, those who waited are looked at again
void RA3AIPlayer::consider( Recruits &r, Object *unit )
{
	const Int answer = weigh(r, unit);
	if (answer == 2)
		r.waiting.push_back(unit);
	if (answer != 1)
		return;
	for (size_t i = 0; i < r.waiting.size();)
	{
		Object *one = r.waiting[i];
		r.waiting.erase(r.waiting.begin() + i);
		r.again = TRUE;
		const Int again = weigh(r, one);
		r.again = FALSE;
		if (again == 2)
			r.waiting.insert(r.waiting.begin() + i++, one);
		else if (again == 1)
			i = 0;
	}
}

/** (8A4790, 8A3FF0) a refinery is free till it has made its miner, and again when that is gone; a miner whose refinery is gone, or that comes from
	* elsewhere, has none. One that comes from elsewhere was made for a team if a team lacks one like it then */
void RA3AIPlayer::noteMiners()
{
	const Int me = m_player->getPlayerIndex();
	const std::set<ObjectID> &all = playerObjectSet(me, SET_HARVESTERS), &refineries = playerObjectSet(me, SET_REFINERIES);
	for (auto it = m_minersMade.begin(); it != m_minersMade.end();)
		it = all.count(it->first) ? std::next(it) : m_minersMade.erase(it);
	for (auto it = m_minerHome.begin(); it != m_minerHome.end();)
	{
		if (all.count(it->first))
		{
			++it;
			continue;
		}
		m_refineryMiner.erase(it->second);
		m_freeRefineries.insert(it->second);
		it = m_minerHome.erase(it);
	}
	for (auto it = m_refineriesSeen.begin(); it != m_refineriesSeen.end();)
	{
		const ObjectID id = *it;
		if (refineries.count(id))
		{
			++it;
			continue;
		}
		it = m_refineriesSeen.erase(it);
		const auto his = m_refineryMiner.find(id);
		if (m_freeRefineries.erase(id) != 0 || his == m_refineryMiner.end())
			continue;
		m_minersMade.insert({his->second, TRUE});
		m_minerHome.erase(his->second);
		m_refineryMiner.erase(his);
	}
	for (ObjectID id : refineries)
		if (m_refineriesSeen.insert(id).second)
			m_freeRefineries.insert(id);
	for (ObjectID id : all)
	{
		const Object *o = TheGameLogic->findObjectByID(id);
		if (o == nullptr || m_minersMade.count(id) || m_minerHome.count(id))
			continue;
		if (m_freeRefineries.erase(o->getProducerID()) != 0)
		{
			m_minerHome.insert({id, o->getProducerID()});
			m_refineryMiner.insert({o->getProducerID(), id});
			continue;
		}
		Bool lacked = FALSE;
		for (const Operation &op : m_ops)
			for (const Team &team : op.teams)
			{
				const RA3AI::TeamDef &def = tacticOf(op).teams[team.def];
				const Int k = team.waiting ? createdAs(def, o) : -1;
				lacked = lacked || (k >= 0 && missingOf(def, team, FALSE)[k] > 0);
			}
		m_minersMade[id] = lacked;
	}
}

/// (8A3E90) that refinery is the miner's now. It stays free, too (the original's own)
void RA3AIPlayer::giveRefinery( ObjectID miner, ObjectID refinery )
{
	const auto had = m_minerHome.find(miner);
	if (m_minersMade.erase(miner) == 0)
	{
		if (had == m_minerHome.end())
			return;
		if (m_refineryMiner.erase(had->second) != 0)
			m_freeRefineries.insert(had->second);
	}
	m_minerHome[miner] = refinery;
	m_refineryMiner.insert({refinery, miner});
}

/// what all of a team's candidates are asked against
RA3AIPlayer::Recruits RA3AIPlayer::recruitsFor( Operation &op, const Team &team, Int most, Int maxTypes )
{
	Recruits r;
	const TargetSlot *slot = slotOfTactic(op);
	r.check = pathCheckOf(op);
	r.asksWay = transportsAsOriginal() && slot != nullptr && slot->valid;
	if (slot != nullptr)
	{
		r.target = livingObject(slot->object);
		r.to = slotPlace(*slot);
	}
	r.most = most;
	r.maxTypes = maxTypes;
	r.onFoot = team.onFoot;
	r.rides = team.rides;
	const std::vector<Object *> there = livingOf(team);
	r.count = static_cast<Int>(there.size());
	r.wallsOpen = r.asksWay && teamBreaksWalls(there);
	static const Int siege = RA3GameObjectTemplate::kindOfBit("SIEGE_WEAPON");
	for (Object *o : there)
	{
		if (std::find(r.kinds.begin(), r.kinds.end(), o->getTemplate()) == r.kinds.end())
			r.kinds.push_back(o->getTemplate());
		if (hasKind(o, siege))
			r.siegeBefore.push_back(o);
	}
	return r;
}

//-------------------------------------------------------------------------------------------------
/** (8BC2C0) the team's transports come to the middle of the others, and those get in who came for that, then whoever else has room. FALSE: nobody
	* gets in, the team goes on foot */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::loadUp( Team &team )
{
	static const Int fromAirfield = RA3GameObjectTemplate::kindOfBit("AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED");
	const std::vector<Object *> units = livingOf(team);
	std::vector<Object *> carriers;
	Coord3D middle = {0.0f, 0.0f, 0.0f};
	Int walkers = 0;
	for (Object *o : units)
	{
		if (o->getContain() != nullptr)
		{
			carriers.push_back(o);
			continue;
		}
		middle.x += o->getPosition()->x;
		middle.y += o->getPosition()->y;
		middle.z += o->getPosition()->z;
		++walkers;
	}
	if (walkers > 0)
	{
		middle.x /= walkers;
		middle.y /= walkers;
		middle.z /= walkers;
	}
	const auto goes = [&team](ObjectID id) { return std::any_of(team.boarding.begin(), team.boarding.end(), [id](const std::pair<ObjectID, ObjectID> &p) { return p.first == id; }); };
	std::map<ObjectID, std::vector<ObjectID> > called;
	for (const Ride &ride : team.rides)
	{
		if (livingObject(ride.carrier) == nullptr || std::find(team.members.begin(), team.members.end(), ride.carrier) == team.members.end())
			continue;
		for (ObjectID id : ride.riders)
		{
			const Object *o = livingObject(id);
			if (o == nullptr || o->getContainedBy() != nullptr || goes(id))
				continue;
			team.boarding.push_back({id, ride.carrier});
			called[ride.carrier].push_back(id);
		}
	}
	Bool any = FALSE;
	for (Object *carrier : carriers)
	{
		const ObjectID id = carrier->getID();
		if (walkers > 0)
		{
			const Object *airfield = nullptr;
			if (hasKind(carrier, fromAirfield))
			{
				Real nearest = FLT_MAX;
				if (m_army != nullptr && m_army->aircraftRepair != nullptr)
					for (ObjectID b : playerObjectSet(m_player->getPlayerIndex(), SET_STRUCTURES))
					{
						const Object *o = livingObject(b);
						const Real x = o ? o->getPosition()->x - carrier->getPosition()->x : 0.0f, y = o ? o->getPosition()->y - carrier->getPosition()->y : 0.0f;
						if (o != nullptr && RA3AI::same(o->getTemplate(), m_army->aircraftRepair) && x * x + y * y < nearest)
						{
							nearest = x * x + y * y;
							airfield = o;
						}
					}
				if (airfield != nullptr)
					RA3Orders::aiGroupEnter(std::vector<ObjectID>(1, id), airfield, m_player);
			}
			else
				RA3Orders::aiGroupMove(std::vector<ObjectID>(1, id), middle, m_player);
		}
		const Int most = carrier->getContain()->getContainMax();
		Int inside = static_cast<Int>(carrier->getContain()->getContainCount());
		for (const std::pair<ObjectID, ObjectID> &p : team.boarding)
			inside += p.second == id ? 1 : 0;
		for (Object *o : units)
		{
			if (inside >= most)
				break;
			// (one with room itself carries)
			if (o->getContainedBy() != nullptr || goes(o->getID()) || roomIn(o) > 0 || !mayBoard(o, carrier))
				continue;
			team.boarding.push_back({o->getID(), id});
			called[id].push_back(o->getID());
			++inside;
		}
		const auto those = called.find(id);
		if (those == called.end())
			continue;
		for (ObjectID rider : those->second)
			team.micro.assigned.erase(rider);
		RA3Orders::aiGroupEnter(those->second, carrier, m_player);
		any = TRUE;
	}
	if (!any)
		team.onFoot = TRUE;
	return any;
}

/// (8BCEE0) TRUE: the team waits for those who get in. Who stands about is told again; when one of the two is lost, or he may not get in any more, it is
/// worked out anew
Bool RA3AIPlayer::stillBoarding( Team &team )
{
	if (team.boarding.empty())
	{
		team.onFoot = TRUE;
		return FALSE;
	}
	if (team.micro.state != 8)
		return TRUE;
	Bool lost = FALSE;
	for (size_t i = 0; i < team.boarding.size();)
	{
		Object *rider = livingObject(team.boarding[i].first), *carrier = livingObject(team.boarding[i].second);
		Bool on = FALSE;
		if (rider == nullptr || carrier == nullptr)
			lost = TRUE;
		else if (rider->getContainedBy() != carrier)
		{
			AIUpdateInterface *ai = rider->getAI();
			on = ai != nullptr && !ai->isIdle() && ai->getGoalObject() == carrier;
			if (!on && mayBoard(rider, carrier))
			{
				RA3Orders::aiGroupEnter(std::vector<ObjectID>(1, rider->getID()), carrier, m_player);
				on = TRUE;
			}
			else if (!on && boardsAsOriginal())
				lost = TRUE;
		}
		if (on)
			++i;
		else
			team.boarding.erase(team.boarding.begin() + i);
	}
	if (lost)
		loadUp(team);
	if (!team.boarding.empty())
		return TRUE;
	team.onFoot = TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (8A5DB0, E1) where a transport throws its passengers to: the target, or without one the end of its path (AI+336, its +20), or on the way to it as near as the
	power goes; else round itself; else where it is. GGC_RA3_AI_THROW_PATH_OLD=1: its goal in place of the path's end, with a path or without */
//-------------------------------------------------------------------------------------------------
Coord3D RA3AIPlayer::throwTo( const Object *unit, const RA3AI::AbilityDef &a, const Team &team, const Coord3D *target ) const
{
	const Coord3D at = *unit->getPosition();
	const Real most = a.maxCastRange, least = a.minCastRange;
	const auto may = [&](const Coord3D &p)
	{
		const char *why = nullptr;
		return RA3SpecialPowerModule::ra3TargetValid(unit, a.power, &p, nullptr, &why);
	};
	const Coord3D *goal = team.micro.tacticalInRange ? target : nullptr;
	const char *goalOld = GGC_LOGIC_ENV("GGC_RA3_AI_THROW_PATH_OLD");
	if (goal == nullptr && unit->getAI() != nullptr)
	{
		Path *path = const_cast<Path *>(unit->getAI()->getPath());
		const PathNode *last = path != nullptr ? path->getLastNode() : nullptr;
		if (!(goalOld != nullptr && goalOld[0] == '1'))
			goal = last != nullptr ? last->getPosition() : nullptr;
		else if (!unit->getAI()->isIdle())
			goal = unit->getAI()->getGoalPosition();
	}
	if (goal != nullptr)
	{
		const Real x = goal->x - at.x, y = goal->y - at.y, z = goal->z - at.z, away = std::sqrt(x * x + y * y + z * z);
		Coord3D p;
		const auto along = [&](Real distance)
		{
			p.x = at.x + x * distance / away;
			p.y = at.y + y * distance / away;
			p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
			return may(p);
		};
		if (most >= away && away >= least)
		{
			if (may(*goal))
				return *goal;
		}
		else if (away > 0.0001f && along(away <= most ? least : most))
			return p;
		if (away > 0.0001f)
		{
			const Real far_ = std::min(most, away), step = far_ / 6.0f;
			for (Real d = far_ - step; step > 0.0f && d >= least; d -= step)
				if (along(d))
					return p;
			Real d = std::max(away, least) + step;
			for (Int n = 0; n < 6 && most >= d; ++n, d += step)
				if (along(d))
					return p;
		}
	}
	const Real round = std::max(std::min(most, 300.0f), least);
	for (Int n = 0; n < 5; ++n)
	{
		const Real distance = GameLogicRandomValueReal(least, round), angle = GameLogicRandomValueReal(0.0f, 6.2831855f);
		Coord3D p = {at.x + DETMATH_cosf(angle) * distance, at.y + DETMATH_sinf(angle) * distance, 0.0f};
		p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
		if (may(p))
			return p;
	}
	return at;
}

/// GGC_RA3_AI_UNLOAD_PLACE_OLD=1: by a power anywhere, by the command on any clear cell, and that again and again
static Bool unloadsAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_UNLOAD_PLACE_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/// (8835C0, E1) they can get out under it: a clear cell, neither by the water nor in a dome nor closed by a script (+12: 0xF, 0x800000, 0x20000, 0x40000)
static Bool roomBelow( const RA3Pathfinder *paths, const Object *o )
{
	const RA3Pathfinder::RA3Cell *cell = paths ? paths->ra3NearestCell(*o->getPosition()) : nullptr;
	if (!unloadsAsOriginal())
		return cell == nullptr || cell->type == 0;
	return cell != nullptr && cell->type == 0 && (cell->flags & (RA3Pathfinder::RA3_CELL_WATER_EDGE | RA3Pathfinder::RA3_CELL_HUMAN_CLOSED)) == 0 &&
		RA3EncloseUpdate::domeAt(*o->getPosition()) == nullptr;
}

/** (8C9890, 8C97B0) its transports let everyone out: by their power (DEPLOY: the Bullfrog's), else by the command (883700, E1), and are about that
	* till it is over. Where there is room below, unless the power is aimed at a place. Not those whose passengers are their weapon
	* (ContainedMembersProvideWeapon) */
void RA3AIPlayer::unload( Team &team, const Coord3D *target )
{
	const RA3Pathfinder *paths = RA3Pathfinder::get();
	for (Object *o : livingOf(team))
	{
		const ContainModuleInterface *in = o->getContain();
		if (in == nullptr || in->getContainCount() == 0 || o->getContainedBy() != nullptr || o->getAI() == nullptr || in->isGarrisonable() ||
		    RA3AI::skaiOf(o->getTemplate()).containedProvideWeapon || RA3AI::usingPower(o))
			continue;
		const auto errand = team.micro.errands.find(o->getID());
		if (unloadsAsOriginal() && errand != team.micro.errands.end() && errand->second == 8)
			continue;		// (8C9840) he is at it
		Bool byPower = FALSE;
		for (const RA3AI::AbilityDef &a : RA3AI::abilitiesOf(o->getTemplate()))
		{
			if (a.use != RA3AI::PU_DEPLOY || a.power == nullptr)
				continue;
			byPower = TRUE;
			RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(o, a.power);
			if (spm == nullptr || !spm->isReady() || (unloadsAsOriginal() && !a.atPosition && !roomBelow(paths, o)))
				continue;
			PowerAim aim;
			aim.at = throwTo(o, a, team, target);
			aim.hasAt = TRUE;
			if (sendPower(o, a, aim) && teamMicroAsOriginal())
				team.micro.errands[o->getID()] = 8;		// (8C97B0; 8D2E80's DEPLOYING)
			break;
		}
		if (byPower)
			continue;
		if (!roomBelow(paths, o))
			continue;
		RA3Orders::aiEvacuate(o->getAI(), RA3Orders::ORIGIN_AI_PLAYER, FALSE, CMD_FROM_AI);
		if (unloadsAsOriginal() && teamMicroAsOriginal())
			team.micro.errands[o->getID()] = 8;
	}
	stopBoarding(team);
}

/// (8C9890's end: 8C98F6 to 8C9A4E, E2) original 1.12 has cmp edi, edi; jz 0x8C9A4E skipping the stop loop and only clearing boarding.
/// GGC_RA3_AI_STOP_BOARDING_OLD=1: runs the stop loop (GGC_RA3_AI_UNLOAD_STOP_OLD=1: neither)
void RA3AIPlayer::stopBoarding( Team &team )
{
	const char *stopOld = GGC_LOGIC_ENV("GGC_RA3_AI_STOP_BOARDING_OLD");
	const Bool originalSkip = Sage::isRedAlert3Family() && !(stopOld != nullptr && stopOld[0] == '1');
	if (!originalSkip && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_AI_UNLOAD_STOP_OLD")))
		for (const std::pair<ObjectID, ObjectID> &pair : team.boarding)
		{
			const Object *rider = TheGameLogic->findObjectByID(pair.first), *carrier = TheGameLogic->findObjectByID(pair.second);
			if (rider == nullptr || carrier == nullptr || rider->getAI() == nullptr ||
				const_cast<AIUpdateInterface *>(rider->getAI())->getEnterTarget() != carrier)
				continue;
			RA3Orders::aiGroupStop(std::vector<ObjectID>(1, pair.first), m_player);
			team.micro.assigned.erase(pair.first);
		}
	team.boarding.clear();
}

/// (8C8FF0, 8826E0) none of them gets to the target: it is more than 35 above them, there is no way up, and none fires up cliffs
Bool RA3AIPlayer::cannotGetUp( const Operation &op, const Object *target ) const
{
	const RA3Pathfinder *paths = RA3Pathfinder::get();
	if (target->isAirborneTarget() || paths == nullptr)
		return FALSE;
	for (const Team &team : op.teams)
		for (const Object *o : livingOf(team))
		{
			const RA3AI::SkAIInfo &info = RA3AI::skaiOf(o->getTemplate());
			if (!info.present || info.canFireUpCliffs || o->isAirborneTarget() || target->getPosition()->z - o->getPosition()->z <= 35.0f ||
			    paths->ra3SurfacesReach(surfacesNow(o), *o->getPosition(), *target->getPosition(), target->getID()))
				return FALSE;
		}
	return TRUE;
}
