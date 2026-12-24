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

// CC3Horde.cpp -- infantry squads of Command & Conquer 3 and Kane's Wrath (CC3Horde.h, multi-game 1.3)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/INI.h"
#include "Common/ActionManager.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "GameLogic/LogicRandomValue.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/TunnelTracker.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3DispatchSpecialPower.h"
#include "Common/LogicSwitch.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/CC3HordeGarrisonContain.h"
#include "GameLogic/Module/CC3HordeTransportContain.h"
#include "GameLogic/Module/CC3TunnelContain.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

namespace
{
// how often a squad looks at its members (more often while it moves), a member at its squad
const UnsignedInt SQUAD_FRAMES = 15;
const UnsignedInt MOVING_FRAMES = 5;
const UnsignedInt MEMBER_FRAMES = 15;
// where the ones the ranks have no place for stand: on a ring this far from the middle
const Real SPARE_RADIUS = 15.0f;
// (1.3.2) how far from its place a standing member may be, how far from the squad's way it may face, before it goes back
// or turns; how far the squad's goal may move before its members are sent again
const Real PLACE_TOLERANCE = 6.0f;
const Real FACING_TOLERANCE = 0.45f;		// (radians, about 25 degrees)
const Real GOAL_TOLERANCE = 5.0f;
// (63EC5F) at its place within this; its last step at most this part of its speed; it turns first when it is off by more (10 degrees)
const Real STANDS = 0.5f;
const Real STEP_OF_SPEED = 0.2f;
const Real TURNS_FIRST = 0.17453294f;
// (565398, 56539E: MaxNumMembersToForceToImmediatelyEnter, WaitToForceMemberToEnterDelay; Command & Conquer 3's data sets
// neither) so many members a frame are put into the container from where they are, this long after the last one got in
const Int FORCED_IN_AT_ONCE = 1;
const UnsignedInt FORCED_IN_AFTER = 5;
// (62D25D: A34448) out of a container, the squad goes to where it can stand when that is farther than this, but not too far
const Real STANDS_FARTHER = 10.0f;
const Real STANDS_AT_MOST = 150.0f;

/// the squad drives its members itself. GGC_CC3_HORDE_FORM_OLD=1: a move order to each
Bool hordeFormOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_HORDE_FORM_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// whether one may be given that target (599A03: PartitionFilterPossibleToAttack's 3 or 2; asked anew every time, the
/// original's answer stands for 12 frames)
Bool canAttack(const Object *attacker, const Object *target, CommandSourceType source)
{
	const CanAttackResult r = TheActionManager->getCanAttackObject(attacker, target, source, ATTACK_NEW_TARGET);
	return r == ATTACKRESULT_POSSIBLE || r == ATTACKRESULT_POSSIBLE_AFTER_MOVING;
}

/// a place (x forward, y to the left) around a middle, turned to a heading
Coord3D placeAt(const Coord3D &middle, const Coord2D &place, Real heading)
{
	const Real c = Cos(heading), s = Sin(heading);
	Coord3D pos = middle;
	pos.x += place.x * c - place.y * s;
	pos.y += place.x * s + place.y * c;
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	return pos;
}

Real distance2D(const Coord3D &a, const Coord3D &b)
{
	const Real dx = a.x - b.x, dy = a.y - b.y;
	return sqrtf(dx * dx + dy * dy);
}

/// the difference of two angles, in -PI..PI
Real angleBetween(Real a, Real b)
{
	Real d = a - b;
	while (d > PI)
		d -= 2 * PI;
	while (d < -PI)
		d += 2 * PI;
	return d;
}

/// (1.3.8, 1.3.9) what is inside a container that takes squads, as it counts it: the squads' members left out
UnsignedInt countWithoutMembers(const ContainedItemsList &list)
{
	UnsignedInt count = 0;
	for (const Object *rider : list)
		if (!CC3HordeTransportContain::isSquadMember(rider))
			++count;
	return count;
}

/// (1.3.16b) whether it is inside a container: in it, or (a subway station) anywhere in the network it is one of (one
/// list for all of a player's stations: in at one, out at another; the one it got in at is the one it is in)
Bool insideOf(const Object *container, const Object *obj)
{
	if (obj->getContainedBy() == container)
		return TRUE;
	const ContainModuleInterface *contain = container->getContain();
	return contain != nullptr && CC3TunnelContain::of(container) != nullptr && contain->isContained(obj);
}

/// a point in an object's own frame, in the world (5C1EE6)
Coord3D pointOf(const Object *obj, const Coord3D &offset)
{
	const Real c = Cos(obj->getOrientation()), s = Sin(obj->getOrientation());
	Coord3D at = *obj->getPosition();
	at.x += offset.x * c - offset.y * s;
	at.y += offset.x * s + offset.y * c;
	at.z += offset.z;
	return at;
}

/// (62E46A) one out of a building: at its entry, turned as it is; a unit or a squad walks to its way out, a squad's member
/// gets no order (its squad drives it: 6054EE). Not here: the object it was told to go to while inside (its AI's +1024)
void outOfBuilding(OpenContain *contain, Object *me, Object *obj, const Coord3D &entry, const Coord3D &exit)
{
	const Bool member = CC3HordeTransportContain::isSquadMember(obj);
	contain->removeFromContain(obj, FALSE);
	Coord3D start = pointOf(me, entry);
	AIUpdateInterface *ai = obj->getAI();
	if (ai != nullptr && ai->hasCurLocomotor())
	{
		const LocomotorSurfaceTypeMask surfaces = ai->getCurLocomotorLegalSurfaces();
		const Real c = Cos(me->getOrientation()), s = Sin(me->getOrientation());
		const Real radius = me->getGeometryInfo().getBoundingCircleRadius();
		if (!TheAI->pathfinder()->validMovementTerrain(LAYER_GROUND, surfaces, &start))
		{
			start.x -= c * radius;
			start.y -= s * radius;
			if (!TheAI->pathfinder()->validMovementTerrain(LAYER_GROUND, surfaces, &start))
			{
				start.x += 2 * c * radius;
				start.y += 2 * s * radius;
				if (!TheAI->pathfinder()->validMovementTerrain(LAYER_GROUND, surfaces, &start))
					start = *me->getPosition();
			}
		}
	}
	start.z = TheTerrainLogic->getGroundHeight(start.x, start.y);
	obj->setPosition(&start);
	obj->setOrientation(me->getOrientation());
	TheAI->pathfinder()->addObjectToPathfindMap(obj);
	if (ai == nullptr || member)
		return;
	Coord3D end;
	if (const Coord3D *rally = contain->getRallyPoint())
		end = *rally;
	else
	{
		end = pointOf(me, exit);
		TheAI->pathfinder()->adjustToPossibleDestination(obj, ai->getPathfindLocoProps(), &end);
	}
	std::vector<Coord3D> path;
	path.push_back(end);
	ai->aiFollowPath(&path, me, CMD_FROM_AI);
	TheAI->pathfinder()->updateGoal(obj, &end, TheTerrainLogic->getLayerForDestination(&end));
}

/// (1.3.8, 1.3.9) everyone out of a container that takes squads (as OpenContain's, the members left out: they go with
/// their squads; who first: a squad that goes out at once takes its members out of the list)
void orderOutWithoutMembers(Object *container, const ContainedItemsList &list, CommandSourceType commandSource, Bool instantly)
{
	std::vector<ObjectID> riders;
	for (const Object *rider : list)
		if (!CC3HordeTransportContain::isSquadMember(rider))
			riders.push_back(rider->getID());
	for (ObjectID id : riders)
	{
		Object *rider = TheGameLogic->findObjectByID(id);
		if (rider == nullptr || !insideOf(container, rider) || rider->getAI() == nullptr)
			continue;
		// (75 is 53's class: a squad goes out as its door lets its members)
		if (instantly && !(CC3HordeContain::enterOn() && CC3HordeContain::of(rider) != nullptr))
			RA3Orders::aiExitInstantly(rider->getAI(), RA3Orders::ORIGIN_SQUAD, container, commandSource );
		else
			RA3Orders::aiExit(rider->getAI(), RA3Orders::ORIGIN_SQUAD, container, commandSource );
	}
}
} // namespace

// ================================================================================================
// CC3HordeContain
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void CC3HordeContainModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Member", CC3HordeContainModuleData::parseMember, nullptr, offsetof(CC3HordeContainModuleData, m_members) },
		{ "Rank", CC3HordeContainModuleData::parseRank, nullptr, offsetof(CC3HordeContainModuleData, m_ranks) },
		{ "ReleaseRanks", CC3HordeContainModuleData::parseInts, nullptr, offsetof(CC3HordeContainModuleData, m_releaseRanks) },
		{ "MeleeAttackLeashDistance", INI::parseReal, nullptr, offsetof(CC3HordeContainModuleData, m_leashDistance) },
		{ "SlowHordeMovement", INI::parseBool, nullptr, offsetof(CC3HordeContainModuleData, m_slowHordeMovement) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/** "<object> <count>" */
void CC3HordeContainModuleData::parseMember(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	Member m;
	m.thing = ini->getNextToken();
	m.count = INI::scanInt(ini->getNextToken());
	static_cast<std::vector<Member> *>(store)->push_back(m);
}

//-------------------------------------------------------------------------------------------------
/** "<rank id> <object> <x> <y> <x> <y> ..." */
void CC3HordeContainModuleData::parseRank(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	Rank r;
	r.id = INI::scanInt(ini->getNextToken());
	r.thing = ini->getNextToken();
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		Coord2D place;
		place.x = INI::scanReal(token);
		place.y = INI::scanReal(ini->getNextToken());
		r.places.push_back(place);
	}
	static_cast<std::vector<Rank> *>(store)->push_back(r);
}

//-------------------------------------------------------------------------------------------------
/** "<n> <n> ..." */
void CC3HordeContainModuleData::parseInts(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		static_cast<std::vector<Int> *>(store)->push_back(INI::scanInt(token));
}

//-------------------------------------------------------------------------------------------------
CC3HordeContain::CC3HordeContain( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_made(FALSE), m_goalSent(FALSE), m_lastIn(0), m_outUntil(0)
{
	m_goal.zero();
	// (1.3.3) nobody sees it and it cannot be hurt: the AI takes its members for targets, not it
	getObject()->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_ATTACK_FROM_AI));
	// (its first update: once the factory has let it out, or a script has put it down, where it stands is known)
	setWakeFrame(getObject(), UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
CC3HordeContain::~CC3HordeContain()
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeContain *CC3HordeContain::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("CC3HordeContain");
	return obj ? static_cast<CC3HordeContain *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
std::vector<ObjectID> CC3HordeContain::getMemberIDs() const
{
	std::vector<ObjectID> ids;
	for (const Slot &slot : m_members)
		ids.push_back(slot.id);
	return ids;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::makeMembers()
{
	const CC3HordeContainModuleData *d = getCC3HordeContainModuleData();
	Object *squad = getObject();
	m_made = TRUE;
	// the places of the ranks not yet taken
	std::vector<std::vector<Bool> > taken(d->m_ranks.size());
	for (size_t r = 0; r < d->m_ranks.size(); ++r)
		taken[r].assign(d->m_ranks[r].places.size(), FALSE);
	// a place for one of `thing`: in a rank of its own kind, else in any rank (the first not taken), else none
	auto takePlace = [&](const AsciiString &thing, Int &rank, Coord2D &place) -> Bool
	{
		for (int pass = 0; pass < 2; ++pass)
			for (size_t r = 0; r < d->m_ranks.size(); ++r)
			{
				if (pass == 0 && d->m_ranks[r].thing.compareNoCase(thing) != 0)
					continue;
				for (size_t i = 0; i < taken[r].size(); ++i)
					if (!taken[r][i])
					{
						taken[r][i] = TRUE;
						rank = d->m_ranks[r].id;
						place = d->m_ranks[r].places[i];
						return TRUE;
					}
			}
		return FALSE;
	};
	Int total = 0;
	for (const CC3HordeContainModuleData::Member &m : d->m_members)
		total += m.count;
	const Real angle = squad->getOrientation();
	Int spare = 0;
	std::string made;	// (the report below)
	for (const CC3HordeContainModuleData::Member &m : d->m_members)
	{
		const ThingTemplate *tt = TheThingFactory->findTemplate(m.thing);
		if (tt == nullptr)
		{
			made += std::string(" ") + m.thing.str() + " (no such object)";
			continue;
		}
		const size_t before = m_members.size();
		for (Int k = 0; k < m.count; ++k)
		{
			Slot slot;
			if (!takePlace(m.thing, slot.rank, slot.place))
			{
				// (around the middle, evenly)
				const Real a = 2 * PI * (Real)spare++ / (Real)std::max(1, total);
				slot.rank = 0;
				slot.place.x = SPARE_RADIUS * Cos(a);
				slot.place.y = SPARE_RADIUS * Sin(a);
			}
			Object *member = TheThingFactory->newObject(tt, squad->getTeam());
			if (member == nullptr)
				continue;
			const Coord3D pos = placeAt(*squad->getPosition(), slot.place, angle);
			member->setOrientation(angle);
			member->setPosition(&pos);
			member->setProducer(squad);
			if (CC3HordeMemberUpdate *mu = CC3HordeMemberUpdate::of(member))
				mu->onEnslave(squad);
			// (1.3.6) what it earns is its squad's (as a stinger soldier's is its site's); it is at least as seasoned as
			// its squad
			if (ExperienceTracker *xp = member->getExperienceTracker())
			{
				xp->setExperienceSink(squad->getID());
				xp->setMinVeterancyLevel(squad->getVeterancyLevel(), FALSE);
			}
			// (as a factory's unit: its create modules' build-complete work)
			for (BehaviorModule **bm = member->getBehaviorModules(); *bm; ++bm)
				if (CreateModuleInterface *create = (*bm)->getCreate())
					create->onBuildComplete();
			slot.id = member->getID();
			m_members.push_back(slot);
		}
		made += std::string(" ") + m.thing.str() + " x" + std::to_string((int)(m_members.size() - before));
	}
	// (GGC_RA3_DRAWREPORT=1: tools/sage/drawcheck.py counts a squad drawn when its members are) what each kind of squad
	// is made of, once
	static const bool report = getenv("GGC_RA3_DRAWREPORT") && getenv("GGC_RA3_DRAWREPORT")[0] == '1';
	static std::set<const ThingTemplate *> told;
	if (report && told.insert(squad->getTemplate()).second)
		fprintf(stderr, "[ra3horde] %s: %d members:%s\n", squad->getTemplate()->getName().str(), (int)m_members.size(), made.c_str());
}

//-------------------------------------------------------------------------------------------------
/** Places are taken from the front: the first gap, by the nearest of the first rank behind it that has one */
//-------------------------------------------------------------------------------------------------
Bool CC3HordeContain::fillGap()
{
	auto indexOf = [this]( const Slot &slot ) -> Int
	{
		Int n = 0;
		for (const CC3HordeContainModuleData::Rank &r : getCC3HordeContainModuleData()->m_ranks)
			for (const Coord2D &p : r.places)
			{
				if (r.id == slot.rank && p.x == slot.place.x && p.y == slot.place.y)
					return n;
				++n;
			}
		return n;
	};
	size_t first = m_gaps.size();
	for (size_t i = 0; i < m_gaps.size(); ++i)
		if (first == m_gaps.size() || indexOf(m_gaps[i]) < indexOf(m_gaps[first]))
			first = i;
	if (first == m_gaps.size())
		return FALSE;
	const Slot gap = m_gaps[first];
	const Int at = indexOf(gap);
	Slot *best = nullptr;
	Int rank = 99;
	Real nearest = 99999.0f;
	for (Slot &slot : m_members)
	{
		if (indexOf(slot) <= at || slot.rank > rank || slot.rank <= gap.rank)
			continue;
		const Real dx = gap.place.x - slot.place.x, dy = gap.place.y - slot.place.y;
		if (dx * dx + dy * dy < nearest)
		{
			nearest = dx * dx + dy * dy;
			rank = slot.rank;
			best = &slot;
		}
	}
	if (best == nullptr)
		return FALSE;
	m_gaps[first].rank = best->rank;
	m_gaps[first].place = best->place;
	best->rank = gap.rank;
	best->place = gap.place;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::driveMember( Object *member, const Coord3D &place, Real angle )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::fromAI(member->getAI());
	AIUpdateInterface *squadAI = getObject()->getAI();
	if (ai == nullptr || squadAI == nullptr || !ai->hasCurLocomotor())
		return;
	const Bool squadMoves = squadAI->isMoving();
	const Coord3D pos = *member->getPosition();
	const Real dist = distance2D(place, pos);
	const BodyDamageType condition = member->getBodyModule()->getDamageState();
	const Real off = angleBetween(angle, member->getOrientation());
	if (dist <= STANDS)
	{
		// there: round to its angle, as fast as it turns
		const Real turn = ai->getRA3CurLocomotor()->getMaxTurnRate(condition);
		ai->setLocomotorGoalNone();
		if (off != 0.0f)
			member->setOrientation(normalizeAngle(member->getOrientation() + std::max(-turn, std::min(turn, off))));
		return;
	}
	const Real step = std::min(ai->getRA3CurLocomotor()->getMaxAcceleration(condition), ai->getRA3CurLocomotor()->getMaxSpeedForCondition(condition) * STEP_OF_SPEED);
	if (step > dist)
	{
		if (fabs(off) > TURNS_FIRST)
		{
			ai->setLocomotorGoalOrientation(angle);
			ai->wakeAIUpNow();
		}
		else
		{
			ai->setLocomotorGoalNone();
			if (!squadMoves)
			{
				Coord3D to = place;
				to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
				member->setPosition(&to);
			}
		}
		return;
	}
	// (it goes on as far as its squad does; not here: what the original takes off that, its locomotor's +64)
	ai->setExplicitGoalDistance(dist + ( squadMoves ? squadAI->getLocomotorDistanceToGoal() : 0.0f ));
	ai->setLocomotorGoalPositionExplicit(place);
	// (its AI sleeps while it is idle: not an order, so nothing else wakes it)
	ai->wakeAIUpNow();
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::placeMembers()
{
	const CC3HordeContainModuleData *d = getCC3HordeContainModuleData();
	Object *squad = getObject();
	AIUpdateInterface *ai = squad->getAI();
	if (ai == nullptr)
		return;
	const Bool squadMoves = ai->isMoving();
	const Real heading = squad->getOrientation();
	const Real c = Cos(heading), s = Sin(heading);
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		AIUpdateInterface *mai = member ? member->getAI() : nullptr;
		if (mai == nullptr || member->isEffectivelyDead() || member->isDisabledByType(DISABLED_HELD))
			continue;
		const Coord3D place = placeAt(*squad->getPosition(), slot.place, heading);
		const Coord3D pos = *member->getPosition();
		// on the move no one stays behind to fight: too far from the squad and from its place, it gives up what it does
		const Bool busy = attackOn();	// (496, 45: busy, looking for no targets of its own)
		if (squadMoves && ( busy ? !mai->isBusy() : !mai->isIdle() ))
		{
			const Real apart = std::max(0.0f, distance2D(pos, *squad->getPosition()) - member->getGeometryInfo().getBoundingCircleRadius() -
				squad->getGeometryInfo().getBoundingCircleRadius());
			if (std::min(apart, distance2D(pos, place)) > d->m_leashDistance)
			{
				if (busy)
					RA3Orders::aiBusy(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
				else
					RA3Orders::aiIdle(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
			}
		}
		if (mai->isAttacking())
			continue;
		// (63EC5F) in formation it is the squad that looks for targets
		if (busy && !mai->isBusy() && ( squadMoves || mai->isIdle() ))
			RA3Orders::aiBusy(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
		// one ahead of its place waits for the squad
		if (squadMoves && d->m_slowHordeMovement && ( place.x - pos.x ) * c + ( place.y - pos.y ) * s < 0.0f)
		{
			mai->setLocomotorGoalNone();
			continue;
		}
		driveMember(member, place, heading);
	}
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeContain::attackOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_HORDE_ATTACK_OLD");
	return hordeFormOn() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::onOrder( AICommandType command, const Object *target )
{
	// (10, 48; not one in a container: 61BD26)
	if (!attackOn() || command == AICMD_FOLLOW_EXITPRODUCTION_PATH || command == AICMD_MOVE_AWAY_FROM_UNIT ||
	    getObject()->getContainedBy() != nullptr)
		return;
	if (command != AICMD_ATTACK_OBJECT && command != AICMD_FORCE_ATTACK_OBJECT)
		target = nullptr;
	const Object *targetSquad = CC3HordeMemberUpdate::squadOf(target);
	for (const Slot &slot : m_members)
	{
		Object *member = slot.away ? nullptr : TheGameLogic->findObjectByID(slot.id);
		AIUpdateInterface *mai = member && !member->isEffectivelyDead() && !member->isDisabledByType(DISABLED_HELD) ? member->getAI() : nullptr;
		if (mai == nullptr || mai->isBusy())
			continue;
		// (608E49) at it already, or at one of the same squad
		const Object *mine = mai->isAttacking() ? mai->getCurrentVictim() : nullptr;
		const Object *mineSquad = CC3HordeMemberUpdate::squadOf(mine);
		if (target != nullptr && mine != nullptr && ( mine == target || mineSquad == target || ( mineSquad != nullptr && mineSquad == targetSquad ) ))
			continue;
		RA3Orders::aiBusy(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
	}
}

//-------------------------------------------------------------------------------------------------
Object *CC3HordeContain::pickFor( const Object *attacker, CommandSourceType source ) const
{
	std::vector<Object *> left;
	for (const Slot &slot : m_members)
		if (Object *member = TheGameLogic->findObjectByID(slot.id))
			if (!member->isEffectivelyDead())
				left.push_back(member);
	while (!left.empty())
	{
		const Int i = GameLogicRandomValue(0, (Int)left.size() - 1);
		if (canAttack(attacker, left[i], source))
			return left[i];
		left[i] = left.back();
		left.pop_back();
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Object *CC3HordeContain::getSpeaker() const
{
	// (its members outside are a map by object id, the first one speaks; the melee's longest reach is dead code: +360)
	Object *first = nullptr;
	for (const Slot &slot : m_members)
		if (Object *member = TheGameLogic->findObjectByID(slot.id))
			if (!member->isEffectivelyDead() && (first == nullptr || member->getID() < first->getID()))
				first = member;
	return first;
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeContain::aimsAt( const Object *victim ) const
{
	const Object *squad = getObject();
	const Weapon *weapon = squad->getCurrentWeapon();
	// (its approach, 201, over: not its isMoving, which stays on while it hits back at someone)
	if (weapon == nullptr || !weapon->isWithinAttackRange(squad, victim))
		return FALSE;
	const Real aim = std::max(0.035f, weapon->getAimDelta());
	const Coord3D *from = squad->getPosition(), *to = victim->getPosition();
	return fabs(angleBetween(DETMATH_atan2f(to->y - from->y, to->x - from->x), squad->getOrientation())) <= aim;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::attackWith( Object *victim )
{
	const CommandSourceType source = getObject()->getAI()->getLastCommandSource();
	const CC3HordeContain *enemySquad = CC3HordeContain::of(victim);
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		AIUpdateInterface *mai = member ? member->getAI() : nullptr;
		if (mai == nullptr || member->isEffectivelyDead() || member->isDisabledByType(DISABLED_HELD))
			continue;
		Object *mine = mai->getCurrentVictim();
		if (mine != nullptr && mine->isEffectivelyDead())
			mine = nullptr;
		Object *target = nullptr;
		if (enemySquad == nullptr)
			target = canAttack(member, victim, source) ? victim : nullptr;
		else if (mine != nullptr && CC3HordeMemberUpdate::squadOf(mine) == victim && canAttack(member, mine, source))
			target = mine;	// (599BA3, 59E3B8) the one it has, while it can
		else
			target = enemySquad->pickFor(member, source);
		if (target == nullptr)
		{
			// (6158EA) free to find one of its own
			if (mai->isBusy())
				RA3Orders::aiIdle(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
			continue;
		}
		// ((1.3.11) with the source of the squad's order)
		if (target != mine || !mai->isAttacking())
			RA3Orders::aiAttackObject(mai, RA3Orders::ORIGIN_SQUAD, target, NO_MAX_SHOTS_LIMIT, source);
	}
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::setSlowest()
{
	Real slowest = FAST_AS_POSSIBLE;
	for (const Slot &slot : m_members)
		if (const Object *member = TheGameLogic->findObjectByID(slot.id))
			if (const AIUpdateInterface *mai = member->getAI())
				if (mai->hasCurLocomotor())
					slowest = std::min(slowest, mai->getCurLocomotorSpeed());
	if (slowest < FAST_AS_POSSIBLE)
		getObject()->getAI()->setDesiredSpeed(slowest);
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeContain::formUp()
{
	const CC3HordeContainModuleData *d = getCC3HordeContainModuleData();
	Object *squad = getObject();
	AIUpdateInterface *ai = squad->getAI();
	if (ai == nullptr)
		return FALSE;
	// (1.3.3) fighting: its members on its target (an enemy squad's: the nearest of its members); the ones of the
	// released ranks keep a target of their own, the others go on to the squad's
	if (Object *victim = ai->getCurrentVictim())
		if (!victim->isEffectivelyDead())
		{
			const Object *aimedAt = victim;
			// (1.3.4) one of another squad's members: that squad is the target (the interface shows the squad under the
			// mouse; the AI picks members, the squads being nobody's target by the AI). An order (the player's, a
			// script's) is turned on the squad itself, so that it goes on until the squad is gone; a target the AI
			// picked stays (an AI attack on a squad is refused), its members on the whole squad all the same
			if (Object *victimSquad = CC3HordeMemberUpdate::squadOf(victim))
				if (victimSquad != squad && !victimSquad->isEffectivelyDead() && CC3HordeContain::of(victimSquad))
				{
					if (ai->getLastCommandSource() != CMD_FROM_AI)
						RA3Orders::aiAttackObject(ai, RA3Orders::ORIGIN_SQUAD, victimSquad, NO_MAX_SHOTS_LIMIT, ai->getLastCommandSource());
					victim = victimSquad;
				}
			m_goalSent = FALSE;
			if (attackOn())
			{
				// (6158EA) let go once it stands within its reach, turned to it; till then they come along
				if (aimsAt(aimedAt))
				{
					attackWith(victim);
					return TRUE;
				}
				if (ai->isMoving() && d->m_slowHordeMovement)
					setSlowest();
				placeMembers();
				return TRUE;
			}
			const CC3HordeContain *enemySquad = CC3HordeContain::of(victim);
			for (const Slot &slot : m_members)
			{
				Object *member = TheGameLogic->findObjectByID(slot.id);
				AIUpdateInterface *mai = member ? member->getAI() : nullptr;
				// ((1.3.10) one held: in the air with its jump jets)
				if (mai == nullptr || member->isEffectivelyDead() || member->isDisabledByType(DISABLED_HELD))
					continue;
				const Object *mine = mai->getCurrentVictim();
				const Bool fighting = mine != nullptr && !mine->isEffectivelyDead();
				const CC3HordeMemberUpdate *mineAsMember = fighting ? CC3HordeMemberUpdate::of(mine) : nullptr;
				const Bool onSquadsTarget = fighting &&
					(mine == victim || (enemySquad && mineAsMember && mineAsMember->getSlaverID() == victim->getID()));
				const Bool released = std::find(d->m_releaseRanks.begin(), d->m_releaseRanks.end(), slot.rank) != d->m_releaseRanks.end();
				if (onSquadsTarget || (fighting && released))
					continue;
				Object *target = enemySquad ? enemySquad->getNearestMember(member) : victim;
				// (1.3.11) with the source of the squad's order: one the player or a script gave sends them after the
				// target (a human player's unit does not go after a target the AI gave it: they stood where they were
				// till the target was in their range; the fanatics 330 behind their squad)
				if (target != nullptr)
					RA3Orders::aiAttackObject(mai, RA3Orders::ORIGIN_SQUAD, target, NO_MAX_SHOTS_LIMIT, ai->getLastCommandSource());
			}
			return TRUE;
		}
	const Bool moving = ai->isMoving();
	// (SlowHordeMovement) as fast as its slowest member (a move sets the speed it wants anew: kept while it moves)
	if (moving && d->m_slowHordeMovement)
		setSlowest();
	if (hordeFormOn())
	{
		placeMembers();
		return moving;
	}
	if (moving)
	{
		// where it is going: each member to its place there, turned as the squad heads (sent again only for a new goal)
		const Coord3D *goal = ai->getGoalPosition();
		if (goal == nullptr || (m_goalSent && distance2D(*goal, m_goal) < GOAL_TOLERANCE))
			return TRUE;
		m_goal = *goal;
		m_goalSent = TRUE;
		const Coord3D *pos = squad->getPosition();
		const Real dx = goal->x - pos->x, dy = goal->y - pos->y;
		const Real heading = dx * dx + dy * dy > 1.0f ? DETMATH_atan2f(dy, dx) : squad->getOrientation();
		for (const Slot &slot : m_members)
		{
			Object *member = TheGameLogic->findObjectByID(slot.id);
			AIUpdateInterface *mai = member ? member->getAI() : nullptr;
			if (mai == nullptr || member->isEffectivelyDead() || member->isDisabledByType(DISABLED_HELD))
				continue;
			const Coord3D place = placeAt(*goal, slot.place, heading);
			RA3Orders::aiMoveToPosition(mai, RA3Orders::ORIGIN_SQUAD, &place, CMD_FROM_AI);
		}
		return TRUE;
	}
	// standing: each idle member back to its place, then facing as the squad does
	m_goalSent = FALSE;
	const Real heading = squad->getOrientation();
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		AIUpdateInterface *mai = member ? member->getAI() : nullptr;
		if (mai == nullptr || member->isEffectivelyDead() || !mai->isIdle() || member->isDisabledByType(DISABLED_HELD))
			continue;
		const Coord3D place = placeAt(*squad->getPosition(), slot.place, heading);
		if (distance2D(*member->getPosition(), place) > PLACE_TOLERANCE)
			RA3Orders::aiMoveToPosition(mai, RA3Orders::ORIGIN_SQUAD, &place, CMD_FROM_AI);
		else if (fabs(angleBetween(member->getOrientation(), heading)) > FACING_TOLERANCE)
		{
			Coord3D ahead = *member->getPosition();
			ahead.x += 50.0f * Cos(heading);
			ahead.y += 50.0f * Sin(heading);
			RA3Orders::aiFacePosition(mai, RA3Orders::ORIGIN_SQUAD, &ahead, CMD_FROM_AI);
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Real CC3HordeContain::getFarthestFromPlace() const
{
	const Object *squad = getObject();
	Real farthest = 0;
	for (const Slot &slot : m_members)
		if (const Object *member = TheGameLogic->findObjectByID(slot.id))
			farthest = std::max(farthest, distance2D(*member->getPosition(), placeAt(*squad->getPosition(), slot.place, squad->getOrientation())));
	return farthest;
}

//-------------------------------------------------------------------------------------------------
Object *CC3HordeContain::getNearestMember(const Object *from) const
{
	Object *best = nullptr;
	Real bestDist = 0;
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		// ((1.3.8) one in a transport cannot be got at)
		if (member == nullptr || member->isEffectivelyDead() || member->getContainedBy() != nullptr)
			continue;
		const Real dist = from ? distance2D(*member->getPosition(), *from->getPosition()) : 0;
		if (best == nullptr || dist < bestDist)
		{
			best = member;
			bestDist = dist;
		}
	}
	return best;
}

//-------------------------------------------------------------------------------------------------
Object *CC3HordeContain::getNearestMemberTo(const Coord3D &pos) const
{
	Object *best = nullptr;
	Real bestDist = 0;
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || member->isEffectivelyDead() || member->getContainedBy() != nullptr)
			continue;
		const Real dist = distance2D(*member->getPosition(), pos);
		if (best == nullptr || dist < bestDist)
		{
			best = member;
			bestDist = dist;
		}
	}
	return best;
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeContain::takesSquads(const Object *container)
{
	return CC3HordeTransportContain::of(container) != nullptr || CC3HordeGarrisonContain::of(container) != nullptr ||
	       CC3TunnelContain::of(container) != nullptr;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::membersTeleport(const Coord3D &to, Real heading)
{
	// (62DCBF, from 6271B2) places taken anew, then each member at its place as it is
	const char *old = GGC_LOGIC_ENV("GGC_CC3_TELEPORT_OLD");
	const Bool exact = hordeFormOn() && !(old != nullptr && old[0] == '1');
	if (exact)
		rerank();
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || member->isEffectivelyDead() || member->getContainedBy() != nullptr)
			continue;
		Coord3D place = placeAt(to, slot.place, heading);
		AIUpdateInterface *mai = member->getAI();
		if (exact)
			place.z = TheTerrainLogic->getGroundHeight(place.x, place.y);
		else if (mai != nullptr)
			TheAI->pathfinder()->adjustToPossibleDestination(member, mai->getPathfindLocoProps(), &place);
		member->setPosition(&place);
		member->setOrientation(heading);
		if (mai != nullptr)
			RA3Orders::aiIdle(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
	}
	m_goalSent = FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeContain::enterOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_HORDE_ENTER_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeContain::isMemberOfOneInside(const Object *obj, const Object *container)
{
	const Object *squad = CC3HordeMemberUpdate::squadOf(obj);
	return squad != nullptr && container != nullptr && insideOf(container, squad);
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeContain::anyAway() const
{
	for (const Slot &slot : m_members)
		if (slot.away)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeContain::mayEnter(const Object *container) const
{
	const Object *squad = getObject();
	const ContainModuleInterface *contain = container ? container->getContainFor(squad, TRUE) : nullptr;
	return contain != nullptr && squad->getContainedBy() == nullptr && contain->isValidContainerFor(squad, TRUE);
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeContain::isMemberWithin(const Coord3D &place, Real radius) const
{
	for (const Slot &slot : m_members)
	{
		const Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || member->isEffectivelyDead())
			continue;
		const Coord3D &pos = *member->getPosition();
		const Real dx = pos.x - place.x, dy = pos.y - place.y, dz = pos.z - place.z;
		if (radius * radius >= dx * dx + dy * dy + dz * dz)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::enter(Object *container, CommandSourceType cmdSource)
{
	Object *squad = getObject();
	ContainModuleInterface *contain = container->getContainFor(squad, TRUE);
	for (Slot &slot : m_members)
		slot.away = TRUE;
	m_lastIn = 0;
	m_goalSent = FALSE;
	contain->addToContain(squad);
	if (squad->getContainedBy() == nullptr)
	{
		for (Slot &slot : m_members)
			slot.away = FALSE;
		return;
	}
	for (const Slot &slot : m_members)
		if (Object *member = TheGameLogic->findObjectByID(slot.id))
			if (AIUpdateInterface *mai = member->getAI())
				if (!member->isEffectivelyDead())
					RA3Orders::aiEnter(mai, RA3Orders::ORIGIN_SQUAD, container, cmdSource);
	setWakeFrame(squad, UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::onMemberIn(ObjectID member)
{
	for (Slot &slot : m_members)
		if (slot.id == member && slot.away)
		{
			slot.away = FALSE;
			m_lastIn = anyAway() ? TheGameLogic->getFrame() : 0;
			return;
		}
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::sendIn(Object *container)
{
	ContainModuleInterface *contain = container->getContain();
	if (contain == nullptr || container->isEffectivelyDead())
		return;
	Int forced = 0;
	for (size_t i = 0; i < m_members.size(); ++i)
	{
		Object *member = m_members[i].away ? TheGameLogic->findObjectByID(m_members[i].id) : nullptr;
		if (member == nullptr || member->isEffectivelyDead())
			continue;
		if (member->getContainedBy() != nullptr)
		{
			if (insideOf(container, member))
				onMemberIn(member->getID());
			continue;
		}
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::fromAI(member->getAI());
		if (ai == nullptr)
			continue;
		// (5C1CCD) as near its middle as its locomotor stops
		const Real dx = member->getPosition()->x - container->getPosition()->x, dy = member->getPosition()->y - container->getPosition()->y;
		const RA3Locomotor *loco = ai->getRA3CurLocomotor();
		if (loco != nullptr && dx * dx + dy * dy < loco->getCloseEnoughDist() * loco->getCloseEnoughDist())
			contain->addToContain(member);
		else if (m_lastIn != 0 && forced < FORCED_IN_AT_ONCE && TheGameLogic->getFrame() - m_lastIn > FORCED_IN_AFTER)
		{
			++forced;
			contain->addToContain(member);
		}
		else if (ai->isIdle())
			RA3Orders::aiEnter(ai, RA3Orders::ORIGIN_SQUAD, container, CMD_FROM_AI);
	}
}

//-------------------------------------------------------------------------------------------------
Object *CC3HordeContain::nextInside(const Object *container) const
{
	for (const Slot &slot : m_members)
		if (!slot.away)
			if (Object *member = TheGameLogic->findObjectByID(slot.id))
				if (!member->isEffectivelyDead() && insideOf(container, member))
					return member;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::letOut(ObjectID member)
{
	for (Slot &slot : m_members)
		if (slot.id == member)
			slot.away = TRUE;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::rerank()
{
	const CC3HordeContainModuleData *d = getCC3HordeContainModuleData();
	const Object *squad = getObject();
	auto takes = [d](Int rank, const Object *member) -> Bool
	{
		for (const CC3HordeContainModuleData::Rank &r : d->m_ranks)
			if (r.id == rank)
				return r.thing.compareNoCase(member->getTemplate()->getName()) == 0;
		return TRUE;
	};
	std::vector<Slot> places = m_gaps;
	std::vector<size_t> who;
	for (size_t i = 0; i < m_members.size(); ++i)
		if (TheGameLogic->findObjectByID(m_members[i].id) != nullptr)
		{
			Slot place = m_members[i];
			place.id = INVALID_ID;
			place.away = FALSE;
			places.push_back(place);
			who.push_back(i);
		}
	while (!who.empty())
	{
		size_t pick = 0, to = 0;
		Real farthest = -1.0f;
		for (size_t w = 0; w < who.size(); ++w)
		{
			const Object *member = TheGameLogic->findObjectByID(m_members[who[w]].id);
			size_t best = places.size();
			Real nearest = 1.0e10f;
			for (size_t p = 0; p < places.size(); ++p)
			{
				if (!takes(places[p].rank, member))
					continue;
				const Coord3D at = placeAt(*squad->getPosition(), places[p].place, squad->getOrientation());
				const Real dx = member->getPosition()->x - at.x, dy = member->getPosition()->y - at.y;
				if (dx * dx + dy * dy < nearest)
				{
					nearest = dx * dx + dy * dy;
					best = p;
				}
			}
			if (best == places.size())
			{
				best = 0;
				nearest = 0;
			}
			if (nearest > farthest)
			{
				farthest = nearest;
				pick = w;
				to = best;
			}
		}
		Slot &slot = m_members[who[pick]];
		slot.rank = places[to].rank;
		slot.place = places[to].place;
		places.erase(places.begin() + to);
		who[pick] = who.back();
		who.pop_back();
	}
	m_gaps = places;
	while (fillGap())
		;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::membersIn(Object *container)
{
	ContainModuleInterface *contain = container ? container->getContain() : nullptr;
	if (contain == nullptr || container->isEffectivelyDead())
		return;
	// (one sound for the squad: not one for each of them)
	contain->enableLoadSounds(FALSE);
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || member->isEffectivelyDead() || member->isDestroyed() || member->getContainedBy() != nullptr || slot.away)
			continue;
		if (AIUpdateInterface *mai = member->getAI())
			RA3Orders::aiIdle(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
		contain->addToContain(member);
	}
	contain->enableLoadSounds(TRUE);
	m_goalSent = FALSE;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::membersOut(Object *container)
{
	ContainModuleInterface *contain = container ? container->getContain() : nullptr;
	if (contain == nullptr)
		return;
	// (1.3.16) a container being destroyed (removed from the game, the game's end) takes its squad out as its last
	// cleanup goes through what is inside (OpenContain::onDelete: it destroys them one after another, its loop already
	// on the next one): its members stay in for it to destroy them too. Taking them out of its list then would take the
	// one its loop is on from under it (with a squad in a player's own building, the dig-in, the game never ended).
	if (container->isDestroyed())
		return;
	if (enterOn())
	{
		// (62D25D) the squad is out: whoever is still inside comes with it (its door has let the others out before it), all
		// are its own again, their places given out anew; it stands where it can
		for (const Slot &slot : m_members)
		{
			Object *member = slot.away ? nullptr : TheGameLogic->findObjectByID(slot.id);
			if (member != nullptr && insideOf(container, member))
				contain->removeFromContain(member);
		}
		for (Slot &slot : m_members)
			slot.away = FALSE;
		m_lastIn = 0;
		rerank();
		Object *squad = getObject();
		AIUpdateInterface *ai = squad->getAI();
		Bool onGround = squad->getLayer() == LAYER_GROUND;
		for (const Slot &slot : m_members)
			if (const Object *member = TheGameLogic->findObjectByID(slot.id))
				onGround = onGround && member->getLayer() == LAYER_GROUND;
		if (ai != nullptr && onGround)
		{
			const Coord3D from = *squad->getPosition();
			Coord3D to = from;
			TheAI->pathfinder()->adjustDestination(squad, ai->getPathfindLocoProps(), &to);	// (713486)
			const Real dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
			const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
			if (dist > STANDS_FARTHER && dist < STANDS_AT_MOST)
				squad->setPosition(&to);
		}
		m_goalSent = FALSE;
		m_outUntil = 0;
		setWakeFrame(squad, UPDATE_SLEEP(1));
		return;
	}
	ExitInterface *exit = contain->getContainExitInterface();
	Bool sent = FALSE;
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || !insideOf(container, member))
			continue;
		if (exit != nullptr && member->getAI() != nullptr && !member->isEffectivelyDead() && !container->isEffectivelyDead())
		{
			// out through its door as its squad went (a transport's exit bones, a building's way out of its middle:
			// OpenContain / GarrisonContain::exitObjectViaDoor); its squad sends it to its place once it is out
			exit->exitObjectViaDoor(member, DOOR_1);
			sent = TRUE;
			continue;
		}
		// (where the container is; one that died scatters them, TransportContain)
		contain->removeFromContain(member);
	}
	m_goalSent = FALSE;
	m_outUntil = sent ? TheGameLogic->getFrame() + LOGICFRAMES_PER_SECOND : 0;
	setWakeFrame(getObject(), UPDATE_SLEEP(sent ? LOGICFRAMES_PER_SECOND : 1));
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::membersUsePower(const SpecialPowerTemplate *power, Object *target, const Coord3D *place, Real angle,
                                      UnsignedInt commandOptions)
{
	const Object *squad = getObject();
	Real heading = squad->getOrientation();
	if (place != nullptr)
	{
		const Real dx = place->x - squad->getPosition()->x, dy = place->y - squad->getPosition()->y;
		if (dx * dx + dy * dy > 1.0f)
			heading = DETMATH_atan2f(dy, dx);
	}
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || member->isEffectivelyDead() || member->getContainedBy() != nullptr)
			continue;
		SpecialPowerModuleInterface *spm = member->getSpecialPowerModule(power);
		if (spm == nullptr)
			continue;
		if (target != nullptr)
			spm->doSpecialPowerAtObject(target, commandOptions);
		else if (place != nullptr)
		{
			const Coord3D at = placeAt(*place, slot.place, heading);
			spm->doSpecialPowerAtLocation(&at, angle, commandOptions);
		}
		else
			spm->doSpecialPower(commandOptions);
	}
	m_goalSent = FALSE;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::onMemberDeath( ObjectID member, const DamageInfo *damageInfo )
{
	for (size_t i = 0; i < m_members.size(); ++i)
		if (m_members[i].id == member)
		{
			if (hordeFormOn())
				m_gaps.push_back(m_members[i]);
			m_members.erase(m_members.begin() + i);
			break;
		}
	while (hordeFormOn() && fillGap())
		;
	Object *squad = getObject();
	if (!m_made || !m_members.empty() || squad->isDestroyed())
		return;
	// (the last one: the squad goes, its killer scores it)
	Object *killer = damageInfo ? TheGameLogic->findObjectByID(damageInfo->in.m_sourceID) : nullptr;
	if (killer != nullptr)
		killer->scoreTheKill(squad);
	TheGameLogic->destroyObject(squad);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3HordeContain::update()
{
	Object *squad = getObject();
	if (squad->isEffectivelyDead() || squad->isDestroyed())
		return UPDATE_SLEEP_FOREVER;
	if (!m_made)
		makeMembers();
	// (a member taken away without dying: a script's remove)
	for (size_t i = 0; i < m_members.size();)
	{
		const Object *member = TheGameLogic->findObjectByID(m_members[i].id);
		if (member == nullptr || member->isDestroyed())
			m_members.erase(m_members.begin() + i);
		else
			++i;
	}
	if (m_members.empty())
	{
		TheGameLogic->destroyObject(squad);
		return UPDATE_SLEEP_FOREVER;
	}
	// (1.3.6) its members at least at its level (it gets what they earn; a member a level of its own ahead keeps it)
	const VeterancyLevel level = squad->getVeterancyLevel();
	if (level > LEVEL_REGULAR)
		for (const Slot &slot : m_members)
			if (Object *member = TheGameLogic->findObjectByID(slot.id))
				if (ExperienceTracker *xp = member->getExperienceTracker())
					if (xp->getVeterancyLevel() < level)
						xp->setMinVeterancyLevel(level, TRUE);
	// (1.3.8) in a transport: its members in it too (one made there, one left out), no formation, no targets of its giving
	if (Object *container = squad->getContainedBy())
	{
		if (enterOn() && anyAway())
		{
			// (57E647; on the way out its door does the rest)
			if (squad->getAI() == nullptr || squad->getAI()->getCurrentStateID() != AI_EXIT)
				sendIn(container);
			return UPDATE_SLEEP_NONE;
		}
		membersIn(container);
		return UPDATE_SLEEP(SQUAD_FRAMES);
	}
	// (1.3.9) its members on their way out of one (each its own way out of the middle of a building): not yet to their places
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_outUntil)
		return UPDATE_SLEEP(m_outUntil - now);
	const Bool moves = formUp();
	return hordeFormOn() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP(moves ? MOVING_FRAMES : SQUAD_FRAMES);
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferBool( &m_made );
	xfer->xferBool( &m_goalSent );
	Int count = (Int)m_members.size();
	xfer->xferInt( &count );
	for (Slot &slot : m_members)
		xfer->xferObjectID( &slot.id );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: whether its members are made; each member, its rank and place
	* 2: (1.3.2) where it is going, whether its members were sent there
	* 3: (1.3.9) until when its members are on their way out of a container
	* 4: the places of its dead
	* 5: which members are on their own (into its container or out of it), when the last one got in */
//-------------------------------------------------------------------------------------------------
void CC3HordeContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 5;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_made );
	UnsignedShort count = (UnsignedShort)m_members.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_members.assign(count, Slot());
	for (Slot &slot : m_members)
	{
		xfer->xferObjectID( &slot.id );
		xfer->xferInt( &slot.rank );
		xfer->xferReal( &slot.place.x );
		xfer->xferReal( &slot.place.y );
	}
	if (version >= 2)
	{
		xfer->xferBool( &m_goalSent );
		xfer->xferCoord3D( &m_goal );
	}
	if (version >= 3)
		xfer->xferUnsignedInt( &m_outUntil );
	if (version >= 4)
	{
		UnsignedShort gaps = (UnsignedShort)m_gaps.size();
		xfer->xferUnsignedShort( &gaps );
		if (xfer->getXferMode() == XFER_LOAD)
			m_gaps.assign(gaps, Slot());
		for (Slot &slot : m_gaps)
		{
			xfer->xferInt( &slot.rank );
			xfer->xferReal( &slot.place.x );
			xfer->xferReal( &slot.place.y );
		}
	}
	if (version >= 5)
	{
		for (Slot &slot : m_members)
			xfer->xferBool( &slot.away );
		xfer->xferUnsignedInt( &m_lastIn );
	}
}

//-------------------------------------------------------------------------------------------------
void CC3HordeContain::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// CC3HordeMemberUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void CC3HordeMemberUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
CC3HordeMemberUpdate::CC3HordeMemberUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_squad(INVALID_ID)
{
	// (a squad that makes it tells it at once; one made otherwise is a unit of its own)
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
CC3HordeMemberUpdate::~CC3HordeMemberUpdate()
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeMemberUpdate *CC3HordeMemberUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("CC3HordeMemberUpdate");
	return obj ? static_cast<CC3HordeMemberUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Object *CC3HordeMemberUpdate::squadOf(const Object *obj)
{
	// (only members are IGNORED_IN_GUI in these games' data: the module is looked for on those alone)
	if (obj == nullptr || !obj->isKindOf(KINDOF_IGNORED_IN_GUI) || TheGameLogic == nullptr)
		return nullptr;
	const CC3HordeMemberUpdate *m = of(obj);
	Object *squad = m && m->m_squad != INVALID_ID ? TheGameLogic->findObjectByID(m->m_squad) : nullptr;
	return squad && !squad->isDestroyed() ? squad : nullptr;
}

//-------------------------------------------------------------------------------------------------
Drawable *CC3HordeMemberUpdate::standIn(Drawable *draw)
{
	const Object *squad = draw ? squadOf(draw->getObject()) : nullptr;
	return squad && squad->getDrawable() ? squad->getDrawable() : draw;
}

//-------------------------------------------------------------------------------------------------
const Drawable *CC3HordeMemberUpdate::standIn(const Drawable *draw)
{
	return standIn(const_cast<Drawable *>(draw));
}

//-------------------------------------------------------------------------------------------------
void CC3HordeMemberUpdate::onEnslave( const Object *slaver )
{
	m_squad = slaver ? slaver->getID() : INVALID_ID;
	setWakeFrame(getObject(), m_squad != INVALID_ID ? UPDATE_SLEEP(MEMBER_FRAMES) : UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
void CC3HordeMemberUpdate::onDie( const DamageInfo *damageInfo )
{
	if (m_squad == INVALID_ID)
		return;
	if (Object *squad = TheGameLogic->findObjectByID(m_squad))
		if (CC3HordeContain *horde = CC3HordeContain::of(squad))
			horde->onMemberDeath(getObject()->getID(), damageInfo);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3HordeMemberUpdate::update()
{
	Object *me = getObject();
	if (me->isEffectivelyDead() || m_squad == INVALID_ID)
		return UPDATE_SLEEP_FOREVER;
	// (its squad is gone: it goes with it)
	const Object *squad = TheGameLogic->findObjectByID(m_squad);
	if (squad == nullptr || squad->isDestroyed() || squad->isEffectivelyDead())
	{
		me->kill();
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP(MEMBER_FRAMES);
}

//-------------------------------------------------------------------------------------------------
void CC3HordeMemberUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferObjectID( &m_squad );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: its squad */
//-------------------------------------------------------------------------------------------------
void CC3HordeMemberUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_squad );
}

//-------------------------------------------------------------------------------------------------
void CC3HordeMemberUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// CC3HordeTransportContain (1.3.8)
// ================================================================================================

//-------------------------------------------------------------------------------------------------
CC3HordeTransportContain::CC3HordeTransportContain( Thing *thing, const ModuleData *moduleData ) :
	TransportContain( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeTransportContain::~CC3HordeTransportContain()
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeTransportContain *CC3HordeTransportContain::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("CC3HordeTransportContain");
	return obj ? static_cast<CC3HordeTransportContain *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeTransportContain::isSquadMember(const Object *obj)
{
	if (obj == nullptr || !obj->isKindOf(KINDOF_IGNORED_IN_GUI))
		return FALSE;
	const CC3HordeMemberUpdate *m = CC3HordeMemberUpdate::of(obj);
	return m != nullptr && m->getSlaverID() != INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
/// status 58 of whoever is in a building or a vehicle for squads, a squad or a member of one alike: the longer range of
/// SageUnitAISettings (buildings 61751F, 62E245, 65ECAC; vehicles 653F7A, 649589)
static void markInside(Object *obj, Bool in)
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_GAMEDATA_OLD");
	if (obj != nullptr && (Sage::currentGame() == Sage::Game::TiberiumWars || (Sage::currentGame() == Sage::Game::KanesWrath && Sage::kwSage2())) && !(old != nullptr && old[0] == '1'))
		RA3WeaponStatuses::setByEngine(obj, "INSIDE_GARRISON", in);
}

//-------------------------------------------------------------------------------------------------
UnsignedInt CC3HordeTransportContain::getContainCount() const
{
	return countWithoutMembers(getContainList());
}

//-------------------------------------------------------------------------------------------------
void CC3HordeTransportContain::onContaining( Object *obj, Bool wasSelected )
{
	// (a member takes TransportSlotCount - 1 = 0 extra slots, and is not counted: its squad takes the slots)
	TransportContain::onContaining( obj, wasSelected );
	markInside( obj, TRUE );
	if (CC3HordeContain *horde = CC3HordeContain::of(obj))
		horde->membersIn(getObject());
	else if (CC3HordeContain *squad = CC3HordeContain::of(CC3HordeMemberUpdate::squadOf(obj)))
		squad->onMemberIn(obj->getID());
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeTransportContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if (CC3HordeContain::enterOn() && isSquadMember(obj))
		return CC3HordeContain::isMemberOfOneInside(obj, getObject()) && TransportContain::isValidContainerFor(obj, FALSE);
	return TransportContain::isValidContainerFor( obj, checkCapacity );
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeTransportContain::isSpecificRiderFreeToExit( Object *obj )
{
	if (!CC3HordeContain::enterOn())
		return TransportContain::isSpecificRiderFreeToExit( obj );
	if (obj == nullptr)
		return TRUE;
	// (5D323E: the engine's, with the locomotor the rider has)
	const Object *me = getObject();
	const AIUpdateInterface *ai = me->getAI();
	if (ai != nullptr && ai->getAiFreeToExit(obj) != FREE_TO_EXIT)
		return FALSE;
	if (me->isUsingAirborneLocomotor())
		return TRUE;
	const AIUpdateInterface *his = obj->getAI();
	return his != nullptr && his->hasCurLocomotor() &&
	       TheAI->pathfinder()->validMovementTerrain(me->getLayer(), his->getCurLocomotorLegalSurfaces(), me->getPosition());
}

//-------------------------------------------------------------------------------------------------
void CC3HordeTransportContain::exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor )
{
	// (63FB68) a squad's members first, each its way out, then the squad; a member gets no order there (62EB9B, 6054EE)
	CC3HordeContain *horde = CC3HordeContain::enterOn() ? CC3HordeContain::of(exitObj) : nullptr;
	while (Object *member = horde ? horde->nextInside(getObject()) : nullptr)
	{
		horde->letOut(member->getID());
		TransportContain::exitObjectViaDoor( member, exitDoor );
		if (AIUpdateInterface *mai = member->getAI())
			RA3Orders::aiIdle(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
	}
	TransportContain::exitObjectViaDoor( exitObj, exitDoor );
}

//-------------------------------------------------------------------------------------------------
void CC3HordeTransportContain::onRemoving( Object *obj )
{
	TransportContain::onRemoving( obj );
	markInside( obj, FALSE );
	if (CC3HordeContain *horde = CC3HordeContain::of(obj))
		horde->membersOut(getObject());
}

//-------------------------------------------------------------------------------------------------
void CC3HordeTransportContain::orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly )
{
	orderOutWithoutMembers(getObject(), getContainList(), commandSource, instantly);
}

//-------------------------------------------------------------------------------------------------
void CC3HordeTransportContain::crc( Xfer *xfer )
{
	TransportContain::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version (nothing of its own: TransportContain's) */
//-------------------------------------------------------------------------------------------------
void CC3HordeTransportContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	TransportContain::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void CC3HordeTransportContain::loadPostProcess()
{
	TransportContain::loadPostProcess();
}

// ================================================================================================
// CC3HordeGarrisonContain (1.3.9)
// ================================================================================================

//-------------------------------------------------------------------------------------------------
CC3HordeGarrisonContain::CC3HordeGarrisonContain( Thing *thing, const ModuleData *moduleData ) :
	GarrisonContain( thing, moduleData ), m_exitBusyUntil(0)
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeGarrisonContain::~CC3HordeGarrisonContain()
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeGarrisonContain *CC3HordeGarrisonContain::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("CC3HordeGarrisonContain");
	return obj ? static_cast<CC3HordeGarrisonContain *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt CC3HordeGarrisonContain::getContainCount() const
{
	// (how full it is, whose it is: GarrisonContain counts with this)
	return countWithoutMembers(getContainList());
}

//-------------------------------------------------------------------------------------------------
void CC3HordeGarrisonContain::onContaining( Object *obj, Bool wasSelected )
{
	GarrisonContain::onContaining( obj, wasSelected );
	markInside( obj, TRUE );
	if (CC3HordeContain *horde = CC3HordeContain::of(obj))
		horde->membersIn(getObject());
	else if (CC3HordeContain *squad = CC3HordeContain::of(CC3HordeMemberUpdate::squadOf(obj)))
		squad->onMemberIn(obj->getID());
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeGarrisonContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if (CC3HordeContain::enterOn() && CC3HordeTransportContain::isSquadMember(obj))
		return CC3HordeContain::isMemberOfOneInside(obj, getObject()) && GarrisonContain::isValidContainerFor(obj, FALSE);
	return GarrisonContain::isValidContainerFor( obj, checkCapacity );
}

//-------------------------------------------------------------------------------------------------
Bool CC3HordeGarrisonContain::isExitBusy() const
{
	// (5C1ED3)
	return CC3HordeContain::enterOn() && TheGameLogic->getFrame() < m_exitBusyUntil;
}

//-------------------------------------------------------------------------------------------------
void CC3HordeGarrisonContain::exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor )
{
	if (!CC3HordeContain::enterOn())
	{
		GarrisonContain::exitObjectViaDoor( exitObj, exitDoor );
		return;
	}
	// (63F996) a squad's members first, then the squad; with an ExitDelay one of them each time (the squad's 53 asks again)
	const CC3HordeGarrisonContainModuleData *d = getCC3HordeGarrisonContainModuleData();
	CC3HordeContain *horde = CC3HordeContain::of(exitObj);
	while (Object *member = horde ? horde->nextInside(getObject()) : nullptr)
	{
		horde->letOut(member->getID());
		outOfBuilding(this, getObject(), member, d->m_entryPosition, d->m_exitOffset);
		if (d->m_exitDelay > 0 && horde->nextInside(getObject()) != nullptr)
			return;
	}
	outOfBuilding(this, getObject(), exitObj, d->m_entryPosition, d->m_exitOffset);
}

//-------------------------------------------------------------------------------------------------
void CC3HordeGarrisonContain::onRemoving( Object *obj )
{
	// (a squad out: the building is empty by its count already; its members out after it, each one leaving it empty
	// again: GarrisonContain gives it back to its own team each time, the one it noted again, no harm)
	GarrisonContain::onRemoving( obj );
	markInside( obj, FALSE );
	// (6660D1)
	m_exitBusyUntil = TheGameLogic->getFrame() + getCC3HordeGarrisonContainModuleData()->m_exitDelay;
	if (CC3HordeContain *horde = CC3HordeContain::of(obj))
		horde->membersOut(getObject());
}

//-------------------------------------------------------------------------------------------------
void CC3HordeGarrisonContain::orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly )
{
	orderOutWithoutMembers(getObject(), getContainList(), commandSource, instantly);
}

//-------------------------------------------------------------------------------------------------
void CC3HordeGarrisonContain::crc( Xfer *xfer )
{
	GarrisonContain::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version (nothing of its own: GarrisonContain's)
	* 2: until when its exit is busy */
//-------------------------------------------------------------------------------------------------
void CC3HordeGarrisonContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	GarrisonContain::xfer( xfer );
	if (version >= 2)
		xfer->xferUnsignedInt( &m_exitBusyUntil );
}

//-------------------------------------------------------------------------------------------------
void CC3HordeGarrisonContain::loadPostProcess()
{
	GarrisonContain::loadPostProcess();
}

// ================================================================================================
// CC3TunnelContain (1.3.16b)
// ================================================================================================

//-------------------------------------------------------------------------------------------------
CC3TunnelContain::CC3TunnelContain( Thing *thing, const ModuleData *moduleData ) :
	TunnelContain( thing, moduleData ), m_exitBusyUntil(0)
{
}

//-------------------------------------------------------------------------------------------------
CC3TunnelContain::~CC3TunnelContain()
{
}

//-------------------------------------------------------------------------------------------------
CC3TunnelContain *CC3TunnelContain::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("CC3TunnelContain");
	return obj ? static_cast<CC3TunnelContain *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool CC3TunnelContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	// (who: its filter and who owns it, as OpenContain has them; the engine's tunnels take every unit but aircraft)
	Player *owner = getObject()->getControllingPlayer();
	if (obj == nullptr || owner == nullptr || owner->getTunnelSystem() == nullptr || obj->isKindOf(KINDOF_AIRCRAFT))
		return FALSE;
	if (!OpenContain::isValidContainerFor( obj, FALSE ))
		return FALSE;
	if (CC3HordeContain::enterOn() && CC3HordeTransportContain::isSquadMember(obj))
		return CC3HordeContain::isMemberOfOneInside(obj, getObject());
	// (how many: its own ContainMax, the squads' members not counted: they get in with their squads)
	if (checkCapacity && !CC3HordeTransportContain::isSquadMember(obj) && (Int)getContainCount() >= getContainMax())
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt CC3TunnelContain::getContainCount() const
{
	const ContainedItemsList *list = getContainedItemsList();
	return list ? countWithoutMembers(*list) : 0;
}

//-------------------------------------------------------------------------------------------------
Int CC3TunnelContain::getContainMax() const
{
	return getCC3TunnelContainModuleData()->m_containMax;
}

//-------------------------------------------------------------------------------------------------
void CC3TunnelContain::onContaining( Object *obj, Bool wasSelected )
{
	TunnelContain::onContaining( obj, wasSelected );
	if (CC3HordeContain *horde = CC3HordeContain::of(obj))
		horde->membersIn(getObject());
	else if (CC3HordeContain *squad = CC3HordeContain::of(CC3HordeMemberUpdate::squadOf(obj)))
		squad->onMemberIn(obj->getID());
}

//-------------------------------------------------------------------------------------------------
Bool CC3TunnelContain::isExitBusy() const
{
	// (5C1ED3: HordeGarrisonContain's)
	return CC3HordeContain::enterOn() ? TheGameLogic->getFrame() < m_exitBusyUntil : TunnelContain::isExitBusy();
}

//-------------------------------------------------------------------------------------------------
void CC3TunnelContain::onRemoving( Object *obj )
{
	// (a squad out of this station: its members, in the network wherever they got in, out of this one after it)
	TunnelContain::onRemoving( obj );
	m_exitBusyUntil = TheGameLogic->getFrame() + getCC3TunnelContainModuleData()->m_exitDelay;
	if (CC3HordeContain *horde = CC3HordeContain::of(obj))
		horde->membersOut(getObject());
}

//-------------------------------------------------------------------------------------------------
void CC3TunnelContain::orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly )
{
	const ContainedItemsList *list = getContainedItemsList();
	if (list != nullptr)
		orderOutWithoutMembers(getObject(), *list, commandSource, instantly);
}

//-------------------------------------------------------------------------------------------------
void CC3TunnelContain::walkOut( Object *obj )
{
	const Object *me = getObject();
	const Coord3D &offset = getCC3TunnelContainModuleData()->m_exitOffset;
	const Real c = Cos(me->getOrientation()), s = Sin(me->getOrientation());
	Coord3D out = *me->getPosition();
	out.x += offset.x * c - offset.y * s;
	out.y += offset.x * s + offset.y * c;
	out.z = TheTerrainLogic->getGroundHeight(out.x, out.y);
	AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
	{
		obj->setPosition(&out);
		return;
	}
	// (from its middle through the building, as TunnelContain::scatterToNearbyPosition: one after another, each to a
	// place of its own there)
	ai->ignoreObstacle(me);
	ai->setIgnoreCollisionTime(LOGICFRAMES_PER_SECOND);
	TheAI->pathfinder()->adjustToPossibleDestination(obj, ai->getPathfindLocoProps(), &out);
	RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_SQUAD, &out, CMD_FROM_AI);
}

//-------------------------------------------------------------------------------------------------
void CC3TunnelContain::exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor )
{
	(void)exitDoor;
	if (CC3HordeContain::enterOn())
	{
		// (63F996, as a garrison's)
		const CC3TunnelContainModuleData *d = getCC3TunnelContainModuleData();
		CC3HordeContain *horde = CC3HordeContain::of(exitObj);
		while (Object *member = horde ? horde->nextInside(getObject()) : nullptr)
		{
			horde->letOut(member->getID());
			outOfBuilding(this, getObject(), member, d->m_entryPosition, d->m_exitOffset);
			if (d->m_exitDelay > 0 && horde->nextInside(getObject()) != nullptr)
				return;
		}
		outOfBuilding(this, getObject(), exitObj, d->m_entryPosition, d->m_exitOffset);
		return;
	}
	// (in the world at its middle: TunnelContain::onRemoving)
	removeFromContain( exitObj );
	TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
	walkOut( exitObj );
}

//-------------------------------------------------------------------------------------------------
void CC3TunnelContain::ejectAll( Player *owner )
{
	TunnelTracker *tracker = owner ? owner->getTunnelSystem() : nullptr;
	if (tracker == nullptr)
		return;
	// (the network's list emptied first, as TunnelContain::removeAllContained: a squad going out then takes nothing out
	// of it under this loop; its members come out after it, each in its turn)
	ContainedItemsList list;
	tracker->swapContainedItemsList(list);
	for (ContainedItemsList::iterator it = list.begin(); it != list.end(); )
	{
		Object *rider = *it++;
		removeFromContain( rider, FALSE );
		walkOut( rider );
	}
}

//-------------------------------------------------------------------------------------------------
void CC3TunnelContain::onDie( const DamageInfo *damageInfo )
{
	// (the last station of the network destroyed: those inside come out of it alive, EjectPassengersOnDeath; the engine's
	// tunnels cave in on them. Not the last one: they are still in the network)
	if (m_isCurrentlyRegistered && getDamagePercentageToUnits() < 1.0f &&
	    getCC3TunnelContainModuleData()->m_dieMuxData.isDieApplicable(getObject(), damageInfo))
	{
		Player *owner = getObject()->getControllingPlayer();
		TunnelTracker *tracker = owner ? owner->getTunnelSystem() : nullptr;
		if (tracker != nullptr && tracker->friend_getTunnelCount() == 1)
			ejectAll(owner);
	}
	TunnelContain::onDie( damageInfo );
}

//-------------------------------------------------------------------------------------------------
void CC3TunnelContain::onCapture( Player *oldOwner, Player *newOwner )
{
	// (taken, the subway hub taken with its stations: the last station of the old owner's network lets those inside out
	// of it, alive; the engine's would cave in on them)
	if (m_isCurrentlyRegistered && oldOwner != nullptr && oldOwner != newOwner)
	{
		TunnelTracker *tracker = oldOwner->getTunnelSystem();
		if (tracker != nullptr && tracker->friend_getTunnelCount() == 1 && tracker->getContainCount() > 0)
			ejectAll(oldOwner);
	}
	const Bool wasRegistered = m_isCurrentlyRegistered;
	TunnelContain::onCapture( oldOwner, newOwner );
	// (the map's stations are neutral, and the neutral player has no network (Player::init): one joins its owner's when
	// it is taken (TunnelContain moves only one that was in a network); one given to the neutral player is in none)
	TunnelTracker *tracker = newOwner ? newOwner->getTunnelSystem() : nullptr;
	if (!wasRegistered && tracker != nullptr)
	{
		tracker->onTunnelCreated( getObject() );
		m_isCurrentlyRegistered = TRUE;
	}
	else if (wasRegistered && tracker == nullptr)
		m_isCurrentlyRegistered = FALSE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3TunnelContain::update()
{
	// (OpenContain's: not TunnelContain's healing of those inside, nor its nemesis for a tunnel's own guns)
	return OpenContain::update();
}

//-------------------------------------------------------------------------------------------------
void CC3TunnelContain::crc( Xfer *xfer )
{
	TunnelContain::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version (nothing of its own: TunnelContain's)
	* 2: until when its exit is busy */
//-------------------------------------------------------------------------------------------------
void CC3TunnelContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	TunnelContain::xfer( xfer );
	if (version >= 2)
		xfer->xferUnsignedInt( &m_exitBusyUntil );
}

//-------------------------------------------------------------------------------------------------
void CC3TunnelContain::loadPostProcess()
{
	TunnelContain::loadPostProcess();
}

// ================================================================================================
// CC3DispatchSpecialPower, CC3HordeDispatchSpecialPower (1.3.10)
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void CC3DispatchSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Power", CC3DispatchSpecialPowerModuleData::parsePower, nullptr, offsetof(CC3DispatchSpecialPowerModuleData, m_powers) },
		{ "PowerFilter", CC3DispatchSpecialPowerModuleData::parsePowerFilter, nullptr, offsetof(CC3DispatchSpecialPowerModuleData, m_powers) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/** "<SpecialPowerTemplate> [OBJECT | LOCATION | OBJECT_OR_LOCATION | NONE]" (one per line, in order) */
void CC3DispatchSpecialPowerModuleData::parsePower(INI *ini, void *instance, void *store, const void *userData)
{
	Power p;
	INI::parseSpecialPowerTemplate(ini, instance, &p.power, userData);
	if (const char *kind = ini->getNextTokenOrNull())
	{
		if (stricmp(kind, "OBJECT") == 0)
			p.targets = TARGETS_OBJECT;
		else if (stricmp(kind, "LOCATION") == 0)
			p.targets = TARGETS_LOCATION;
		else if (stricmp(kind, "OBJECT_OR_LOCATION") == 0)
			p.targets = TARGETS_OBJECT | TARGETS_LOCATION;
		else if (stricmp(kind, "NONE") == 0)
			p.targets = TARGETS_NONE;
	}
	if (p.power != nullptr)
		static_cast<std::vector<Power> *>(store)->push_back(p);
}

//-------------------------------------------------------------------------------------------------
/** (1.3.17c1) the filter of the power on the line before (the rest of the line: WeaponObjectFilter) */
void CC3DispatchSpecialPowerModuleData::parsePowerFilter(INI *ini, void *, void *store, const void *)
{
	std::vector<Power> *powers = static_cast<std::vector<Power> *>(store);
	WeaponObjectFilter f;
	f.parse(ini);
	if (!powers->empty())
		powers->back().filter = f;
}

//-------------------------------------------------------------------------------------------------
Bool CC3DispatchSpecialPowerModuleData::Power::takes(const Object *target, Bool atPlace, const Object *user) const
{
	if (target != nullptr)
		return (targets == 0 || (targets & TARGETS_OBJECT) != 0) && (!filter.isSet() || filter.matches(target, user));
	if (atPlace)
		return targets == 0 || (targets & TARGETS_LOCATION) != 0;
	return targets == 0 || (targets & TARGETS_NONE) != 0;
}

//-------------------------------------------------------------------------------------------------
CC3DispatchSpecialPower::CC3DispatchSpecialPower( Thing *thing, const ModuleData *moduleData ) :
	SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3DispatchSpecialPower::~CC3DispatchSpecialPower()
{
}

namespace
{
Int cc3DispatchPowerMoney( const SpecialPowerTemplate *sp )
{
	if (!sp)
		return 0;
	static std::map<const SpecialPowerTemplate *, Int> s_cache;
	const auto it = s_cache.find(sp);
	if (it != s_cache.end())
		return it->second;
	Int money = 0;
	SageAssetManager *mgr = SageAssetManager::forEngineName(sp->getName().str());
	if (mgr)
	{
		Sage::ScopedGame sg(mgr->game());
		const std::string rawName = Sage::stripDefinitionPrefix(sp->getName().str());
		const Sage::Asset *a = mgr->find("SpecialPowerTemplate", rawName.c_str());
		if (a && a->data)
			money = (Int)Sage::TokenObject::root(*a).getInt("Money");
	}
	s_cache[sp] = money;
	return money;
}

Bool cc3PowerBlockedOrUnfunded( const Object *obj, const SpecialPowerTemplate *sp )
{
	if (obj == nullptr)
		return TRUE;
	DisabledMaskType dis = obj->getDisabledFlags();
	dis.set(DISABLED_HELD, 0);
	if (dis.any())
		return TRUE;
	const Int cost = cc3DispatchPowerMoney(sp);
	if (cost < 0 && obj->getControllingPlayer() && obj->getControllingPlayer()->getMoney()->countMoney() < (UnsignedInt)-cost)
		return TRUE;
	return FALSE;
}
}

//-------------------------------------------------------------------------------------------------
void CC3DispatchSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	// (only when it goes off itself: SpecialPowerModule)
	if (m_pausedCount > 0 || cc3PowerBlockedOrUnfunded(getObject(), getSpecialPowerTemplate()))
		return;
	SpecialPowerModule::doSpecialPower( commandOptions );
	for (const CC3DispatchSpecialPowerModuleData::Power &p : getCC3DispatchSpecialPowerModuleData()->m_powers)
		if (p.takes(nullptr, FALSE, getObject()))
			if (SpecialPowerModuleInterface *spm = getObject()->getSpecialPowerModule(p.power))
				if (spm != this)
					spm->doSpecialPower( commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3DispatchSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (m_pausedCount > 0 || cc3PowerBlockedOrUnfunded(getObject(), getSpecialPowerTemplate()))
		return;
	SpecialPowerModule::doSpecialPowerAtObject( obj, commandOptions );
	for (const CC3DispatchSpecialPowerModuleData::Power &p : getCC3DispatchSpecialPowerModuleData()->m_powers)
		if (obj != nullptr && p.takes(obj, FALSE, getObject()))
			if (SpecialPowerModuleInterface *spm = getObject()->getSpecialPowerModule(p.power))
				if (spm != this)
					spm->doSpecialPowerAtObject( obj, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3DispatchSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if (m_pausedCount > 0 || cc3PowerBlockedOrUnfunded(getObject(), getSpecialPowerTemplate()))
		return;
	// (a copy: what it is given may be another power's)
	const Coord3D at = *loc;
	SpecialPowerModule::doSpecialPowerAtLocation( &at, angle, commandOptions );
	for (const CC3DispatchSpecialPowerModuleData::Power &p : getCC3DispatchSpecialPowerModuleData()->m_powers)
		if (p.takes(nullptr, TRUE, getObject()))
			if (SpecialPowerModuleInterface *spm = getObject()->getSpecialPowerModule(p.power))
				if (spm != this)
					spm->doSpecialPowerAtLocation( &at, angle, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void CC3DispatchSpecialPower::crc( Xfer *xfer )
{
	SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version (nothing of its own: SpecialPowerModule's) */
//-------------------------------------------------------------------------------------------------
void CC3DispatchSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void CC3DispatchSpecialPower::loadPostProcess()
{
	SpecialPowerModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
CC3HordeDispatchSpecialPower::CC3HordeDispatchSpecialPower( Thing *thing, const ModuleData *moduleData ) :
	SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3HordeDispatchSpecialPower::~CC3HordeDispatchSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	if (m_pausedCount > 0 || cc3PowerBlockedOrUnfunded(getObject(), getSpecialPowerTemplate()))
		return;
	SpecialPowerModule::doSpecialPower( commandOptions );
	if (CC3HordeContain *horde = CC3HordeContain::of(getObject()))
		horde->membersUsePower(getSpecialPowerTemplate(), nullptr, nullptr, INVALID_ANGLE, commandOptions);
}

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (m_pausedCount > 0 || cc3PowerBlockedOrUnfunded(getObject(), getSpecialPowerTemplate()))
		return;
	SpecialPowerModule::doSpecialPowerAtObject( obj, commandOptions );
	if (CC3HordeContain *horde = CC3HordeContain::of(getObject()))
		horde->membersUsePower(getSpecialPowerTemplate(), obj, nullptr, INVALID_ANGLE, commandOptions);
}

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if (m_pausedCount > 0 || cc3PowerBlockedOrUnfunded(getObject(), getSpecialPowerTemplate()))
		return;
	const Coord3D at = *loc;
	SpecialPowerModule::doSpecialPowerAtLocation( &at, angle, commandOptions );
	if (CC3HordeContain *horde = CC3HordeContain::of(getObject()))
		horde->membersUsePower(getSpecialPowerTemplate(), nullptr, &at, angle, commandOptions);
}

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPower::crc( Xfer *xfer )
{
	SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version (nothing of its own: SpecialPowerModule's) */
//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void CC3HordeDispatchSpecialPower::loadPostProcess()
{
	SpecialPowerModule::loadPostProcess();
}
