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

// RA3AIBuildChoice.cpp -- Red Alert 3's skirmish AI: what a producer is to make next (RA3AIBuild.h).
//
// Every build state that is on speaks for its entries (AIBuildStateDefinition's BuildEntry). An entry's worth is its heuristic's; a thing's is the
// sum over the states of its entry's worth times the state's score, and the best of all is made (8C5490). BEST_UNIT_* go by how much better one
// more of it makes the fight against the enemies there are, by the data of both sides (8939C0, RA3ConquerMetrics).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3AIBuild.h"
#include "GameLogic/RA3AIPlayer.h"

#include "Common/BuildAssistant.h"
#include "Common/Energy.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/CC3BuildAssistant.h"
#include "Common/RA3BuildAssistant.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/RA3Player.h"
#include "Common/SageAssetManager.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3LogicCommand.h"
#include "GameLogic/RA3LogicCommandSet.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3ParkingPlaceBehavior.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

using RA3AI::BuildEntry;
using RA3AI::same;
using RA3AI::unpacksOf;
using namespace RA3GlobalSettings1C;

namespace
{
const Real MOST_ADVANTAGE = 999.98999f;

Bool hasKind( const ThingTemplate *t, const char *kind ) { return RA3AIBuild::isKind( t, kind ); }

/// what it is once it stands: a nanocore's building, else itself
const ThingTemplate *standingOf( const ThingTemplate *t ) { return unpacksOf( t ).building ? unpacksOf( t ).building : t; }

UnsignedInt hashOf( const ThingTemplate *t )
{
	return RA3ConquerMetrics::numberOf( t );
}

Object *living( ObjectID id )
{
	Object *o = TheGameLogic->findObjectByID( id );
	return o != nullptr && !o->isEffectivelyDead() ? o : nullptr;
}

/// (4DF970) what a building of that kind has buttons to make
void eachMade( const ThingTemplate *maker, std::vector<const ThingTemplate *> &out )
{
	const RA3LogicCommandSet *set = TheRA3LogicCommandSetStore
		? TheRA3LogicCommandSetStore->findLogicCommandSet( maker->friend_getCommandSetString(), SageAssetManager::gameForEngineName( maker->getName().str() ) ) : nullptr;
	if (set == nullptr)
		return;
	for (const RA3LogicCommand *c : set->getCommands())
		if (c != nullptr && c->isUnitOrStructureBuild())
			if (const ThingTemplate *t = c->getThingTemplate())
				out.push_back( t );
}

/// (8BF3A0) the most money a second it can spend on one of what it makes
Real dearestRate( const ThingTemplate *maker, const Player *player, std::map<const ThingTemplate *, Real> &kept )
{
	const auto known = kept.find( maker );		// (8BF3A0)
	if (known != kept.end())
		return known->second;
	std::vector<const ThingTemplate *> made;
	eachMade( maker, made );
	Real most = 0.0f;
	for (const ThingTemplate *t : made)
	{
		const RA3ObjectResourceInfo &price = RA3ObjectResourceInfo::of( t );
		const Real cost = (Real)price.calcCost( player, RA3ObjectResourceInfo::NO_PRODUCER );
		const Real seconds = (Real)price.calcSeconds( player, RA3ObjectResourceInfo::NO_PRODUCER );
		most = std::max( most, seconds > 0.0f ? cost / seconds : cost );
	}
	return kept[maker] = most;
}

Real capped( Real ratio ) { return ratio < MOST_ADVANTAGE ? ratio : MOST_ADVANTAGE; }
}

//-------------------------------------------------------------------------------------------------
// Which one
//-------------------------------------------------------------------------------------------------
void RA3AIBuild::setStateScore( size_t state, Real score )
{
	if (m_stateScores.size() <= state)
		m_stateScores.resize( state + 1, 0.0f );
	m_stateScores[state] = score;
}

void RA3AIBuild::statesScored()
{
	Real sum = 0.0f;
	for (const Real s : m_stateScores)
		sum += s;
	for (Real &s : m_stateScores)
		s = sum > 0.0f ? s / sum : 0.0f;
}

/// (8C5490) the best sum; of several alike one at random (the number is drawn for a single one, too)
RA3AIBuild::Want RA3AIBuild::chooseFor( const Producer &p )
{
	Want best;
	const std::vector<const RA3AI::StateDef *> &states = personality().buildStates;
	if (std::none_of( m_stateScores.begin(), m_stateScores.end(), []( Real s ) { return s > 0.0f; } ))
		return best;
	m_dice = GameLogicRandomValueReal( 0.0f, 1.0f );
	m_mayMake.clear();
	std::vector<Want> sums, once;		// (nothing that is worth nothing: it adds nothing)
	for (size_t i = 0; i < states.size() && i < m_stateScores.size(); ++i)
	{
		if (m_stateScores[i] <= 0.0f)
			continue;
		once.clear();
		for (const BuildEntry &e : states[i]->entries)		// (8C53C0: a thing's later entry in the state counts, not its earlier one)
		{
			const Real score = scoreOf( e, p );
			auto it = std::find_if( once.begin(), once.end(), [&e]( const Want &w ) { return w.what == e.build && w.upgrade == e.upgrade; } );
			if (it == once.end() && score == 0.0f)
				continue;
			if (it == once.end())
				it = once.insert( once.end(), Want{ e.build, e.upgrade, 0.0f } );
			it->score = score;
		}
		for (const Want &w : once)
		{
			auto it = std::find_if( sums.begin(), sums.end(), [&w]( const Want &s ) { return w.what == s.what && w.upgrade == s.upgrade; } );
			if (it == sums.end() && w.score == 0.0f)
				continue;
			if (it == sums.end())
				it = sums.insert( sums.end(), Want{ w.what, w.upgrade, 0.0f } );
			it->score += w.score * m_stateScores[i];
		}
	}
	// (8C3B10) things before upgrades (the types' numbers are signed), each by its number
	const auto number = []( const Want &w ) { return w.what != nullptr ? hashOf( w.what ) : w.upgrade != nullptr ? w.upgrade->getInstanceId() : 0u; };
	std::stable_sort( sums.begin(), sums.end(), [&number]( const Want &a, const Want &b ) {
		return (a.what != nullptr) != (b.what != nullptr) ? a.what != nullptr : number( a ) < number( b ); } );
	std::vector<Want> alike;
	Real most = 0.0f;
	for (const Want &w : sums)
	{
		if (w.score <= 0.0f || w.score < most)
			continue;
		if (w.score > most)
			alike.clear();
		most = w.score;
		alike.push_back( w );
	}
	if (!alike.empty())
		best = alike[GameLogicRandomValue( 0, (Int)alike.size() - 1 )];
	return best;
}

Real RA3AIBuild::scoreOf( const BuildEntry &e, const Producer &p )
{
	if (e.build != nullptr)
		return p.queue == queueOf( e.build ) ? thingScore( e, p ) : 0.0f;
	return e.upgrade != nullptr ? upgradeScore( e, p ) : 0.0f;
}

Bool RA3AIBuild::lacksHarvester( ObjectID refinery ) const
{
	const auto it = m_refineries.find( refinery );
	return it != m_refineries.end() && it->second == INVALID_ID;
}

/// (8B5A90) none beyond its own cap; what the producer may make now; a refinery only while it has no harvester, and what HARVESTER asks for
/// only at a refinery; without an income only what may be made then
Real RA3AIBuild::thingScore( const BuildEntry &e, const Producer &p )
{
	const ThingTemplate *t = e.build;
	std::map<const void *, Real> &worth = m_worth[e.heuristic];
	// (nothing this second: whatever the rest says, it stays nothing)
	const auto nothing = worth.find( t );
	if (nothing != worth.end() && nothing->second == 0.0f)
		return 0.0f;
	if (capped( t ))
		return worth[t] = 0.0f;
	Object *at = living( p.id );
	if (at == nullptr)
		return 0.0f;
	// (asked once a choice: more than one state has it)
	const auto asked = m_mayMake.find( t );
	Bool may;
	if (asked != m_mayMake.end())
		may = asked->second;
	else
	{
		const RA3ConstructionQueue *yard = RA3ProjectedBuildabilityInfo::of( t ) != nullptr ? RA3ConstructionQueue::of( at ) : nullptr;
		may = yard != nullptr ? yard->whyNot( t ) == nullptr : TheBuildAssistant->canMakeUnit( at, t ) == CANMAKE_OK;
		m_mayMake[t] = may;
	}
	if (!may)
		return 0.0f;
	const Bool refinery = hasKind( at->getTemplate(), "REFINERY" );
	if (refinery && !lacksHarvester( p.id ))
		return 0.0f;
	if (hasKind( t, "HARVESTER" ) && !refinery && e.heuristic == RA3AI::B_HARVESTER)
		return 0.0f;
	if (m_noIncome && !hasKind( t, "SKIRMISH_AI_CAN_BUILD_DURING_EMERGENCY_NO_INCOME" ))
		return worth[t] = 0.0f;
	// (89FCA0, 894220 -> 894020, E1) the campaign's rebuilding: only where one of that kind stood before
	if (m_ai.m_useRebuildSystem && (t->isKindOf( KINDOF_STRUCTURE ) || (unpacksOf( t ).building && RA3AI::skaiOf( t ).blockIfCannotRebuild)))
	{
		const char *rebOld = CSE_LOGIC_ENV("CSE_RA3_AI_REBUILD_PLACE_OLD");
		const Bool reb112 = !Sage::tiberiumGame() && !(rebOld != nullptr && rebOld[0] == '1');
		const ThingTemplate *building = standingOf( t );
		const Bool core = !t->isKindOf( KINDOF_STRUCTURE );
		const UnsignedInt opts = PLACE_BY_AI | (reb112 && core ? RA3BuildAssistant::PLACE_ANYWHERE : 0);
		Int room = (Int)std::count_if( m_ai.m_rebuildSlots.begin(), m_ai.m_rebuildSlots.end(), [&]( const RA3AIPlayer::RebuildSlot &s ) {
			if (s.liveId != INVALID_ID || s.tmpl != building)
				return false;
			if (!core && (reb112 || CC3BuildAssistant::freePlacementOn() ? TheTerrainLogic->isNoBuildCell( s.pos.x, s.pos.y ) : TheTerrainLogic->isCliffCell( s.pos.x, s.pos.y )))
				return false;
			if (CC3BuildAssistant::freePlacementOn())
				return TheBuildAssistant->isLocationLegalToBuild( &s.pos, building, s.angle,
					core ? CC3BuildAssistant::CC3_AI_REBUILD_CORE_OPTIONS : CC3BuildAssistant::CC3_AI_PLACE_OPTIONS,
					at, player() ) == LBC_OK;
			return RA3BuildAssistant::placeCode( s.pos, building, s.angle, opts, at, player() ) == 0; } );
		if (core)		// (894020) one place for each of them there is
			for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_UNPACKING_UNITS ))
				if (const Object *o = TheGameLogic->findObjectByID( id ))
					room -= unpacksOf( o->getTemplate() ).building == building ? 1 : 0;
		if (room <= 0)
			return worth[t] = 0.0f;
	}
	if (e.blockNear.isSet())
	{
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( at->getPosition(), e.blockDistance, FROM_BOUNDINGSPHERE_2D );
		MemoryPoolObjectHolder hold( iter );
		for (const Object *o = iter->first(); o != nullptr; o = iter->next())
			if (e.blockNear.matches( o, player() ))
				return 0.0f;
	}
	const auto known = worth.find( t );
	return known != worth.end() ? known->second : worth[t] = worthOf( e );
}

/// (8B6DD0 -> 8ADA60, 8B5D50) (our construction yard researches in one queue, its first: only that one is asked)
Real RA3AIBuild::upgradeScore( const BuildEntry &e, const Producer &p )
{
	const RA3UpgradeTemplate *u = e.upgrade;
	Object *at = living( p.id );
	const RA3ProductionUpdate *pu = at ? RA3ProductionUpdate::upgradeQueueOf( at ) : nullptr;
	if (pu == nullptr || (RA3ConstructionQueue::of( at ) != nullptr && p.queue != Q_MAIN_STRUCTURE) || !RA3ObjectExtension::canProduceUpgrade( at, u ))
		return 0.0f;
	const Player *me = player();
	const Bool ofPlayer = u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER;
	const Bool there = ofPlayer ? RA3Player::of( me )->hasRA3UpgradeComplete( u ) || RA3Player::of( me )->hasRA3UpgradeInProduction( u )
		: RA3ObjectExtension::hasUpgrade( at, u ) || pu->isRA3UpgradeInQueue( u );
	if (there || !u->allows( at ))
		return 0.0f;		// (8ADA60 -> 4D8C80 -> 779470: not cached)
	const char *cacheOld = CSE_LOGIC_ENV("CSE_RA3_AI_UPGRADE_CACHE_OLD");
	const Bool cache112 = !Sage::tiberiumGame() && !(cacheOld != nullptr && cacheOld[0] == '1');
	if (!cache112 && pu->canQueueRA3Upgrade( u ) != CANMAKE_OK)
		return 0.0f;
	std::map<const void *, Real> &worth = m_worth[e.heuristic];
	const auto known = worth.find( u );
	if (known != worth.end())
		return known->second;
	if (m_noIncome || pu->canQueueRA3Upgrade( u ) != CANMAKE_OK)
		return worth[u] = 0.0f;		// (8B5D50)
	return worth[u] = worthOf( e );
}

//-------------------------------------------------------------------------------------------------
// What each heuristic says
//-------------------------------------------------------------------------------------------------
Real RA3AIBuild::worthOf( const BuildEntry &e )
{
	const ThingTemplate *t = e.build;
	const Int me = player()->getPlayerIndex();
	const Bool defense = t != nullptr && hasKind( standingOf( t ), "FS_BASE_DEFENSE" );
	const Bool darkDefense = defense && !powerFor( t );
	switch (e.heuristic)
	{
		case RA3AI::B_CONSTANT:
			return e.score;
		case RA3AI::B_BEST_UNIT_EXPECTED:
			return t == nullptr || darkDefense ? 0.0f : expected( t );
		case RA3AI::B_BEST_UNIT_ACTUAL:
		{
			Real sample = 0.0f;
			return darkDefense ? 0.0f : actual( t, sample );		// (88DF50)
		}
		case RA3AI::B_BEST_UNIT_WEIGHTED:
			return t != nullptr && !darkDefense ? blended( t, e ) : 0.0f;		// (8B5E30)
		// (8943A0)
		case RA3AI::B_FEWEST_UNIT:
		{
			if (t == nullptr || e.countModifier <= 0.0f)
				return 0.0f;
			Real have = 0.0f;
			for (const ObjectID id : playerObjectSet( me, hasKind( t, "FS_BASE_DEFENSE" ) ? SET_BASE_DEFENSES : SET_UNITS ))
				if (const Object *o = TheGameLogic->findObjectByID( id ))
					have += same( o->getTemplate(), t ) ? 1.0f : 0.0f;
			return 100.0f / (have / e.countModifier + 1.0f);
		}
		case RA3AI::B_RANDOM_UNIT:
			return e.percentLow < m_dice && m_dice < e.percentHigh ? 10000.0f : 0.0f;
		case RA3AI::B_WORST_UNIT:
		{
			// (8B5EE0: by its own kind and its own power, not its building's)
			const Energy *energy = player()->getEnergy();
			const Bool dark = t != nullptr && hasKind( t, "FS_BASE_DEFENSE" ) &&
				energy->getProduction() - energy->getConsumption() + RA3GameObjectTemplate::of( t ).getEnergyProduction() < 0;
			const Real good = t == nullptr || dark ? 0.0f : expected( t );
			return good > 0.0f ? 1.0f / good : 0.0f;
		}
		case RA3AI::B_NEEDED_UNIT:
			return t != nullptr && isNeeded( t ) ? 10001.0f : 0.0f;
		case RA3AI::B_FACTORY:
			return t != nullptr ? factoryWorth( e ) : 0.0f;
		case RA3AI::B_TECH:
			return t != nullptr && !waitsForStart() ? techWorth( e ) : 0.0f;		// (8B6170)
		case RA3AI::B_POWER:
			return t != nullptr ? powerWorth( e ) : 0.0f;
		case RA3AI::B_REFINERY:
			return t != nullptr ? refineryWorth( e ) : 0.0f;
		case RA3AI::B_HARVESTER:
		{
			static const Int REFINERY[] = {RA3GameObjectTemplate::kindOfBit( "REFINERY" )};
			const Bool lacks = std::any_of( m_refineries.begin(), m_refineries.end(), []( const std::pair<const ObjectID, ObjectID> &r ) { return r.second == INVALID_ID; } );
			return lacks && !isMaking( REFINERY, 1 ) ? 10001.0f : 0.0f;
		}
		// (8945D0)
		case RA3AI::B_UNIQUE:
			for (const ObjectID id : playerObjectSet( me, SET_STRUCTURES ))
				if (const Object *o = TheGameLogic->findObjectByID( id ))
					if (o->getTemplate() == t)
						return 0.0f;
			return 100.0f;
		case RA3AI::B_UPGRADE:
			return 140.0f;
		case RA3AI::B_UPGRADE_TECH:
			return waitsForStart() || started() < e.minTime ? 0.0f : started() > e.forceTime ? 200.0f : worthTeching( e ) ? 140.0f : 0.0f;		// (8B6EB0)
		default:
			return 9999999.0f;
	}
}

Bool RA3AIBuild::waitsForStart() const { return RA3AI::campaignSkirmishAINew() && m_ai.m_campaignMode && !m_ai.m_buildStarted; }

Real RA3AIBuild::started() const
{
	return (Real)(TheGameLogic->getFrame() - m_ai.m_startFrame) / LOGICFRAMES_PER_SECOND;
}

/// what it does to the power leaves none short; a nanocore's is its building's
Bool RA3AIBuild::powerFor( const ThingTemplate *t ) const
{
	const Energy *energy = player()->getEnergy();
	return energy->getProduction() - energy->getConsumption() + RA3GameObjectTemplate::of( standingOf( t ) ).getEnergyProduction() >= 0;
}

/// SpecificUnitCap: those there are and those on order
Bool RA3AIBuild::capped( const ThingTemplate *t )
{
	if (m_capsOf != &personality())
	{
		m_capsOf = &personality();
		m_caps.clear();
		for (const Sage::XmlView &e : personality().view.list( "SpecificUnitCap" ))
			if (e.flag( "Difficulty", personality().difficulty ))
				m_caps.insert( {RA3AI::thingOf( e.id( "Unit" ) ), e.integer( "Cap", 1 )} );
	}
	const auto cap = m_caps.find( t );
	if (cap == m_caps.end())
		return FALSE;
	Int have = 0;
	for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_UNITS ))
		if (const Object *o = living( id ))
			have += o->getTemplate() == t ? 1 : 0;
	for (const Item &i : m_items)
		have += i.what == t && std::find( m_begun.begin(), m_begun.end(), i.number ) != m_begun.end() ? 1 : 0;
	return have >= cap->second;
}

/// more than the smallest UnitCap for its difficulty
Bool RA3AIBuild::unitsCapped() const
{
	Int most = 0x7FFFFFFF;
	for (const Sage::XmlView &e : personality().view.list( "UnitCap" ))
		if (e.flag( "Difficulty", personality().difficulty ))
			most = std::min( most, (Int)e.integer( "Cap", -1 ) );
	return most < 0 ? FALSE : most < (Int)playerObjectSet( player()->getPlayerIndex(), SET_UNITS ).size();
}

Bool RA3AIBuild::isNeeded( const ThingTemplate *t ) const
{
	return std::any_of( m_needed.begin(), m_needed.end(), [t]( const ThingTemplate *n ) { return same( n, t ); } );
}

/// (8906E0, 890660) one of the waiting list's, begun and not over; not what it ordered by itself (8D2BE0)
Bool RA3AIBuild::isOrdered( const ThingTemplate *t ) const
{
	return std::any_of( m_items.begin(), m_items.end(), [t]( const Item &i ) { return i.tabled && i.state != ITEM_NEW && i.what == t; } );
}

Bool RA3AIBuild::expansionRuns() const
{
	for (const RA3AIPlayer::Operation &op : m_ai.m_ops)
		if (op.started && personality().strategicStates[op.state]->tactics[op.tactic].kind == RA3AI::TK_SIMPLE_EXPANSION)
			return TRUE;
	return FALSE;
}

/// (8A0AC0) enemies that can be seen, that near the middle of a base that was not taken from someone, and worth that much
Bool RA3AIBuild::enemyNearBase( Real radius, Int value, const RA3AI::ObjectFilter *filter ) const
{
	for (const Base &b : m_bases)
	{
		if ((b.flags & BASE_CAPTURED) != 0)
			continue;
		const Coord3D at = middleOf( b );
		Int worth = 0;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( &at, radius, FROM_BOUNDINGSPHERE_2D );
		MemoryPoolObjectHolder hold( iter );
		for (const Object *o = iter->first(); o != nullptr; o = iter->next())
		{
			if (o->isEffectivelyDead() || o->isOffMap() || player()->getRelationship( o->getTeam() ) != ENEMIES || RA3Visibility::hiddenInScan( o, player() ) ||
				(filter != nullptr && filter->isSet() && !filter->matches( o, player() )))
				continue;
			worth += RA3ObjectResourceInfo::of( o->getTemplate() ).getBuildCost();
			if (worth >= value)
				return TRUE;
		}
	}
	return FALSE;
}

/// (8B2A40 with 7188A0) the first one hit in that time decides: whoever hit it must still be there
Bool RA3AIBuild::wasHit( UnsignedInt seconds ) const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_FACTION_STRUCTURES ))
	{
		const Object *o = TheGameLogic->findObjectByID( id );
		const BodyModuleInterface *body = o ? o->getBodyModule() : nullptr;
		const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
		if (hit != nullptr && *hit != 0xffffffff && *hit + seconds * LOGICFRAMES_PER_SECOND >= now)
		{
			const DamageInfo *by = body->getLastDamageInfo();
			return by != nullptr && TheGameLogic->findObjectByID( by->in.m_sourceID ) != nullptr;
		}
	}
	return FALSE;
}

/// (8CA850) what its factories spend at most when all of them work, those that are being built too; an airfield without a place spends nothing
Real RA3AIBuild::spendingRate() const
{
	Real sum = 0.0f;
	for (const Producer &p : m_producers)
	{
		Object *o = living( p.id );
		if (o == nullptr || (p.queue != Q_INFANTRY && p.queue != Q_VEHICLE && p.queue != Q_AIRCRAFT && p.queue != Q_WATERCRAFT))
			continue;
		Bool room = TRUE;
		if (p.queue == Q_AIRCRAFT)
			for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
				if (ParkingPlaceBehaviorInterface *park = (*m)->getParkingPlaceBehaviorInterface())
				{
					const RA3ParkingPlaceBehavior *his = dynamic_cast<const RA3ParkingPlaceBehavior *>( park );
					room = his == nullptr || his->hasEmptySpace();
					break;
				}
		if (room)
			sum += dearestRate( o->getTemplate(), player(), m_dearest );
	}
	for (const Item &i : m_items)
		if (i.state == ITEM_BEGUN && i.queue == Q_MAIN_STRUCTURE && i.what != nullptr && hasKind( i.what, "FS_FACTORY" ) && !hasKind( i.what, "CONSTRUCTION_YARD" ))
			sum += dearestRate( i.what, player(), m_dearest );
	return sum;
}

/// (8CCE40) one it needs because nothing else makes what is needed; a second kind when it can make something better than all it has; else as many as
/// its income can keep busy, by how good what it makes is
Real RA3AIBuild::factoryWorth( const BuildEntry &e )
{
	const ThingTemplate *t = e.build, *building = standingOf( t );
	const Int me = player()->getPlayerIndex();
	if (!powerFor( t ) || isOrdered( t ))
		return 0.0f;
	if (building != t)
		for (const ObjectID id : playerObjectSet( me, SET_UNPACKING_UNITS ))
			if (const Object *o = TheGameLogic->findObjectByID( id ))
				if (o->getTemplate() == t)
					return 0.0f;
	Bool owned = FALSE;
	for (const ObjectID id : playerObjectSet( me, SET_FACTORIES ))
		if (const Object *o = TheGameLogic->findObjectByID( id ))
			owned = owned || o->getTemplate() == building;

	std::vector<const ThingTemplate *> made;
	eachMade( building, made );
	Real best = 0.0f;
	for (const ThingTemplate *unit : made)
	{
		if (!owned && isNeeded( unit ))
		{
			Bool makes = FALSE;		// (8944B0)
			for (const ObjectID id : playerObjectSet( me, SET_FACTORIES ))
				if (const Object *o = TheGameLogic->findObjectByID( id ))
				{
					std::vector<const ThingTemplate *> his;
					eachMade( o->getTemplate(), his );
					makes = makes || std::any_of( his.begin(), his.end(), [unit]( const ThingTemplate *h ) { return same( h, unit ); } );
				}
			if (!makes)
				return 150.0f;
		}
		if (RA3AI::skaiOf( unit ).combatUnit)
			best = std::max( best, sampled( unit, e ) );
	}
	if (!owned && TheGameLogic->getFrame() > (UnsignedInt)((Int)personality().buildExtraFactoryMinTime * LOGICFRAMES_PER_SECOND) && !enemyNearBase( 700.0f, 0, nullptr ))
	{
		static const Int DEAR[] = {RA3GameObjectTemplate::kindOfBit( "FS_TECHNOLOGY" ), RA3GameObjectTemplate::kindOfBit( "SUPER_WEAPON" )};
		if (!isMaking( DEAR, 2 ) && !expansionRuns() && best > bestOfFactories( e ) * 0.80000001f)
			return 145.0f;
	}
	const Real earned = (m_accounts[RA3AI::ACCOUNT_SLUSH_FUND].share + m_accounts[RA3AI::ACCOUNT_PRODUCTION].share) * income();
	return earned >= spendingRate() ? (1.0f - (Real)pow( 2.0, -(double)best )) * 50.0f + 75.0f : 0.0f;
}

Real RA3AIBuild::bestOfFactories( const BuildEntry &e )
{
	Real best = 0.0f;
	for (const ObjectID id : playerObjectSet( player()->getPlayerIndex(), SET_FACTORIES ))
		if (const Object *o = TheGameLogic->findObjectByID( id ))
		{
			std::vector<const ThingTemplate *> made;
			eachMade( o->getTemplate(), made );
			for (const ThingTemplate *unit : made)
				if (RA3AI::skaiOf( unit ).combatUnit)
					best = std::max( best, sampled( unit, e ) );
		}
	return best;
}

/// not while it is hit, another such building is made or it expands; when it destroys more than it loses, or is the stronger
Bool RA3AIBuild::worthTeching( const BuildEntry &e ) const
{
	static const Int DEAR[] = {RA3GameObjectTemplate::kindOfBit( "FS_TECHNOLOGY" ), RA3GameObjectTemplate::kindOfBit( "SUPER_WEAPON" )};
	if (wasHit( 15 ) || isMaking( DEAR, 2 ) || expansionRuns())
		return FALSE;
	const Real efficiency = m_lostWorth != 0.0f ? m_destroyedWorth / m_lostWorth : m_destroyedWorth;		// (84E1E0)
	if (efficiency >= personality().buildTechEfficiencyThreshold)
		return TRUE;
	RA3ConquerMetrics::Army mine = unitsOf( player() ), theirs;
	const std::vector<Player *> enemies = enemiesInMind();
	if (enemies.empty())
		return FALSE;
	for (const Player *p : enemies)
		for (const ObjectID id : playerObjectSet( p->getPlayerIndex(), SET_UNITS ))
			if (const Object *o = living( id ))
				theirs.add( o->getTemplate() );
	const Real n = (Real)enemies.size();
	const Real winning = RA3ConquerMetrics::timeToKillAll( mine, theirs ) / n, losing = RA3ConquerMetrics::timeToKillAll( theirs, mine ) * n;
	return (winning <= 0.0f ? MOST_ADVANTAGE : ::capped( losing / winning )) > personality().buildTechMinPowerAdvantage;
}

Real RA3AIBuild::techWorth( const BuildEntry &e )
{
	const ThingTemplate *t = e.build, *building = standingOf( t );
	const Int me = player()->getPlayerIndex();
	if (started() < e.minTime || !powerFor( t ))
		return 0.0f;
	if (building != t)
		for (const ObjectID id : playerObjectSet( me, SET_UNPACKING_UNITS ))
			if (const Object *o = TheGameLogic->findObjectByID( id ))
				if (o->getTemplate() == t)
					return 0.0f;
	for (const ObjectID id : playerObjectSet( me, SET_TECH_CENTERS ))
		if (const Object *o = TheGameLogic->findObjectByID( id ))
			if (o->getTemplate() == t || (building != t && same( building, o->getTemplate() )))
				return 0.0f;
	if (isOrdered( t ))
		return 0.0f;
	if (started() > e.forceTime)
		return 200.0f;
	return worthTeching( e ) ? 140.0f : 0.0f;
}

Real RA3AIBuild::powerWorth( const BuildEntry &e )
{
	const ThingTemplate *building = standingOf( e.build );
	const Int me = player()->getPlayerIndex();
	Bool owned = FALSE;
	for (const ObjectID id : playerObjectSet( me, SET_STRUCTURES ))
		if (const Object *o = TheGameLogic->findObjectByID( id ))
			owned = owned || o->getTemplate() == building;
	if (!owned)
		return 10.0f;
	const Energy *energy = player()->getEnergy();
	const Int used = energy->getConsumption();
	Int made = energy->getProduction();
	for (const ObjectID id : playerObjectSet( me, SET_UNPACKING_UNITS ))
		if (const Object *o = TheGameLogic->findObjectByID( id ))
			if (const ThingTemplate *b = unpacksOf( o->getTemplate() ).building)
				made += RA3GameObjectTemplate::of( b ).getEnergyProduction();
	if (used > made)
		return 180.0f;
	return personality().view.integer( "DesiredExcessPowerBuffer" ) + used > made && !enemyNearBase( 500.0f, 1000, nullptr ) ? 10.0f : 0.0f;
}

/// (8B66A0) not when it is hit or threatened, a harvester is made, the last refinery or harvester is younger than 4 seconds, an outpost takes as
/// long still, or a refinery has only just opened (3 seconds); and there must be a mine for it
Real RA3AIBuild::refineryWorth( const BuildEntry &e )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const Int me = player()->getPlayerIndex();
	static const Int HARVESTER[] = {RA3GameObjectTemplate::kindOfBit( "HARVESTER" )};
	if (wasHit( 6 ) || enemyNearBase( 450.0f, 0, nullptr ) || isMaking( HARVESTER, 1 ) || now < m_refineryFrame + 4 * LOGICFRAMES_PER_SECOND || !powerFor( e.build ))
		return 0.0f;
	const Real takes = (Real)RA3ObjectResourceInfo::of( e.build ).calcSeconds( player(), RA3ObjectResourceInfo::NO_PRODUCER );
	for (const ObjectID id : playerObjectSet( me, SET_OUTPOSTS ))
	{
		const Object *o = TheGameLogic->findObjectByID( id );
		const RA3StructureUnpackUpdate *u = o ? RA3StructureUnpackUpdate::of( o ) : nullptr;
		const RA3StructureUnpackUpdateModuleData *data = o ? RA3StructureUnpackUpdate::dataOf( o->getTemplate() ) : nullptr;
		if (u != nullptr && data != nullptr && u->isActive() && (1.0f - u->ra3Fraction()) * (Real)data->m_unpackTime / LOGICFRAMES_PER_SECOND >= takes)
			return 0.0f;
	}
	for (const ObjectID id : playerObjectSet( me, SET_REFINERIES ))
	{
		const auto done = m_refineryDone.find( id );
		if (done == m_refineryDone.end() || now < done->second + 3 * LOGICFRAMES_PER_SECOND)
			return 0.0f;
	}
	return nearbyNodesFull() ? 0.0f : 150.0f;
}

//-------------------------------------------------------------------------------------------------
// How good a unit is
//-------------------------------------------------------------------------------------------------
/// (88DD90) what it has destroyed for what was lost of it. Both are counted by its own price
Real RA3AIBuild::actual( const ThingTemplate *t, Real &sample ) const
{
	sample = 0.0f;
	if (t == nullptr || m_built.count( t ) == 0)
		return t != nullptr ? 1.0f : 0.0f;
	const Real price = (Real)RA3ObjectResourceInfo::of( t ).calcCost( player(), RA3ObjectResourceInfo::NO_PRODUCER );
	const auto kills = m_kills.find( t ), losses = m_losses.find( t );
	const Real destroyed = kills != m_kills.end() ? (Real)kills->second * price : 0.0f, lost = losses != m_losses.end() ? (Real)losses->second * price : 0.0f;
	sample = (Real)(Int)(destroyed + lost);
	if (lost <= 0.0f)
		return destroyed > 0.0f ? 9.9899998f : 1.0f;
	return destroyed / lost;
}

/// (8AC6E0) 0 until it has been reckoned: it is, soon
Real RA3AIBuild::expected( const ThingTemplate *t )
{
	const auto known = m_efficiency.find( hashOf( t ) );
	if (known != m_efficiency.end())
		return known->second.second;
	m_toRate.push_back( t );
	return 0.0f;
}

/// BEST_UNIT_WEIGHTED: the more of it has fought, the more what it did counts
Real RA3AIBuild::blended( const ThingTemplate *t, const BuildEntry &e )
{
	Real sample = 0.0f;
	const Real theory = expected( t ), did = actual( t, sample );
	const Real part = std::min( sample / (Real)e.sampleSize, 1.0f ) * e.actualWeight;
	return did * part + (1.0f - part) * theory;
}

/// (8CCE40, 8B5F50) the same, but the sample counts by whole sizes (the original divides whole numbers)
Real RA3AIBuild::sampled( const ThingTemplate *t, const BuildEntry &e )
{
	Real sample = 0.0f;
	const Real theory = expected( t ), did = actual( t, sample );
	const Real part = std::min( (Real)((UnsignedInt)sample / (UnsignedInt)std::max( e.sampleSize, 1 )), 1.0f ) * e.actualWeight;
	return (1.0f - part) * theory + part * did;
}

RA3ConquerMetrics::Army RA3AIBuild::unitsOf( const Player *p ) const
{
	RA3ConquerMetrics::Army army;
	for (const ObjectID id : playerObjectSet( p->getPlayerIndex(), SET_UNITS ))
		if (const Object *o = living( id ))
			army.add( o->getTemplate() );
	return army;
}

std::vector<Player *> RA3AIBuild::enemiesInMind() const
{
	std::vector<Player *> out;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer( i );
		if (m_ai.ra3EnemyValid( p ) && m_ai.considersEnemyWhenBuilding( p ))
			out.push_back( p );
	}
	return out;
}

/// (8939C0) how the fight stands with one more of it, against how it stands without: the time the enemies take to destroy its army over the time it takes
/// to destroy theirs. Enemies near a base count several times, their base defenses by EnemyTowerWeight; the unit's own part in both by its price
Real RA3AIBuild::efficiencyOf( const ThingTemplate *t )
{
	const RA3AI::Personality &p = personality();
	RA3ConquerMetrics::Army one, theirs, towers;
	const RA3ConquerMetrics::Army mine = unitsOf( player() ), none;
	one.add( t );
	Criteria home;
	readCriteria( p.view.child( "DefaultTacticHomeBaseCriteria" ), home );
	for (const Player *enemy : enemiesInMind())
	{
		for (const ObjectID id : playerObjectSet( enemy->getPlayerIndex(), SET_UNITS ))
			if (const Object *o = living( id ))
			{
				const Base *b = closestBase( home, *o->getPosition() );
				const Bool close = b != nullptr && RA3AI::distance2( middleOf( *b ), *o->getPosition() ) < sqr( p.enemyNearbyDistance );
				theirs.add( o->getTemplate(), close ? (Int)p.enemyNearbyMultiplier : 1 );
			}
		for (const ObjectID id : playerObjectSet( enemy->getPlayerIndex(), SET_BASE_DEFENSES ))
			if (const Object *o = TheGameLogic->findObjectByID( id ))
				towers.add( o->getTemplate() );
	}

	const RA3ObjectResourceInfo &price = RA3ObjectResourceInfo::of( t );
	const Real cost = (Real)price.calcCost( player(), RA3ObjectResourceInfo::NO_PRODUCER );
	const Real frames = (Real)(price.calcSeconds( player(), RA3ObjectResourceInfo::NO_PRODUCER ) * LOGICFRAMES_PER_SECOND);
	Real part = 1.0f;
	if (p.costWeight > 0.0f && cost > 0.0f && frames > 0.0f)
		part = (1200.0f / cost * (1.0f - p.moneyVersusTime) + 12.0f / frames * p.moneyVersusTime) * p.costWeight + (1.0f - p.costWeight);
	Real offense = part, defense = part;
	for (const Sage::XmlView &e : p.view.list( "UnitModifier" ))
		if (e.flag( "Difficulty", p.difficulty ) && RA3AI::thingOf( e.id( "Unit" ) ) == t)
		{
			offense *= e.real( "OffensiveModifier", 1.0f );
			defense *= e.real( "DefensiveModifier", 1.0f );
		}
	offense *= p.offensivePreference;
	defense *= p.defensivePreference;

	auto advantage = [&]( const RA3ConquerMetrics::Army &more ) {
		const Real winning = RA3ConquerMetrics::timeToKillAll( mine, more, offense, theirs, towers, p.towerWeight );
		const Real losing = RA3ConquerMetrics::timeToKillAll( theirs, towers, p.towerWeight, mine, more, defense );
		return winning <= 0.0f ? MOST_ADVANTAGE : ::capped( losing / winning );
	};
	if (m_baseline < 0.0f)
		m_baseline = advantage( none );
	const Real with = advantage( one );
	return m_baseline > 0.0f ? with / m_baseline : with;
}

/// (8C4FB0) so many every frame (AIData's Optimization_NumEfficiencyUpdates): those asked for first, the last one asked for before the others; then the ones
/// known already in their turn
void RA3AIBuild::updateEfficiency()
{
	if (m_ratings == 0)
	{
		m_ratings = 1;
		for (const Sage::XmlView &data : RA3AI::all( "AIData" ))
			m_ratings = std::max( (Int)data.integer( "Optimization_NumEfficiencyUpdates", 1 ), 1 );
	}
	const Int most = m_ratings;
	m_baseline = -1.0f;
	Int done = 0;
	while (!m_toRate.empty() && done < most)
	{
		const ThingTemplate *t = m_toRate.back();
		m_toRate.pop_back();
		const UnsignedInt id = hashOf( t );
		if (m_efficiency.count( id ) != 0)
			continue;
		m_efficiency[id] = {t, efficiencyOf( t )};
		++done;
	}
	if (m_efficiency.empty() || done >= most)
		return;
	const auto last = m_efficiency.find( m_lastRated );
	auto next = last == m_efficiency.end() ? m_efficiency.begin() : std::next( last );
	while (next != last && done < most)
	{
		if (next == m_efficiency.end())
			next = m_efficiency.begin();
		m_lastRated = next->first;
		next->second.second = efficiencyOf( next->second.first );
		++done;
		++next;
	}
}

/// (887F70) the time each enemy takes to destroy its units over the time they take to destroy his, on the average; nothing to go by: 1
Real RA3AIBuild::powerAdvantage() const
{
	const RA3ConquerMetrics::Army mine = unitsOf( player() );
	Real sum = 0.0f;
	const std::vector<Player *> enemies = enemiesInMind();
	for (const Player *p : enemies)
	{
		const RA3ConquerMetrics::Army his = unitsOf( p );
		const Real winning = RA3ConquerMetrics::timeToKillAll( mine, his ), losing = RA3ConquerMetrics::timeToKillAll( his, mine );
		sum += winning <= 0.0f ? (losing == 0.0f ? 1.0f : 10000.0f) : std::min( losing / winning, 10000.0f );
	}
	return enemies.empty() ? 1.0f : sum / (Real)enemies.size();
}

//-------------------------------------------------------------------------------------------------
// What became of what it made
//-------------------------------------------------------------------------------------------------
enum Scored { SCORED_NOT, SCORED_UNIT, SCORED_BUILDING };

/// (857890, 84DF90; the kinds: 8538F0) a base's building counts, but not its price; anything else with SCORE, and its price
static Scored scoredAs( const Object *victim )
{
	static const char *const BUILDINGS[] = {"FS_POWER", "FS_FACTORY", "FS_BASE_DEFENSE", "FS_TECHNOLOGY", "FS_CASH_PRODUCER", "FS_MONEY_STORAGE", "FS_WAR_FACTORY",
		"FS_BARRACKS", "FS_RADAR", "FS_AIR_FIELD", "FS_TECH_CENTER", "SUPER_WEAPON", "OUTPOST"};
	const ThingTemplate *t = victim->getTemplate();
	if (!TheGameLogic->isScoringEnabled() || RA3WeaponStatuses::isOn( victim, "DO_NOT_SCORE" ))
		return SCORED_NOT;
	if (!hasKind( t, "UNPACKS_INTO_BUILDING" ) && std::any_of( std::begin( BUILDINGS ), std::end( BUILDINGS ), [t]( const char *kind ) { return hasKind( t, kind ); } ))
		return SCORED_BUILDING;
	return hasKind( t, "SCORE" ) ? SCORED_UNIT : SCORED_NOT;
}

/// (857890) its kill, by what was made for it; a projectile's by what sent it
void RA3AIBuild::noteKill( const Object *killer, const Object *victim )
{
	const Scored as = scoredAs( victim );
	if (as == SCORED_NOT)
		return;
	if (as == SCORED_UNIT)
		m_destroyedWorth += (Real)RA3ObjectResourceInfo::of( victim->getTemplate() ).getBuildCost();
	const Object *by = hasKind( killer->getTemplate(), "PROJECTILE" ) ? TheGameLogic->findObjectByID( killer->getProducerID() ) : killer;
	if (by != nullptr)
		++m_kills[by->getTemplate()];
}

/// (84E1E0, 84DF90)
void RA3AIBuild::noteLoss( const Object *victim )
{
	const Scored as = scoredAs( victim );
	if (as == SCORED_NOT)
		return;
	if (as == SCORED_UNIT)
		m_lostWorth += (Real)RA3ObjectResourceInfo::of( victim->getTemplate() ).getBuildCost();
	++m_losses[victim->getTemplate()];
}

void RA3AIBuild::noteBuilt( const ThingTemplate *what )
{
	m_built.insert( what );
}
