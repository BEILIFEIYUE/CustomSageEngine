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

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/Module/RA3AnimalAIUpdate.h"

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SagePathfindSettings.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3AnimalAIUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3AIUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "FleeRadius",                INI::parseInt,                 nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_fleeRadius) },
		{ "FleeDistance",              INI::parseInt,                 nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_fleeDistance) },
		{ "WanderPercentage",          INI::parseInt,                 nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_wanderPercentage) },
		{ "MinDistance",               INI::parseInt,                 nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_minDistance) },
		{ "MaxDistance",               INI::parseInt,                 nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_maxDistance) },
		{ "Radius",                    INI::parseInt,                 nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_radius) },
		{ "FleeUpdateTimer",           INI::parseDurationUnsignedInt, nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_fleeUpdateFrames) },
		{ "WanderUpdateTimer",         INI::parseDurationUnsignedInt, nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_wanderUpdateFrames) },
		{ "AfraidOfCastles",           INI::parseBool,                nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_afraidOfCastles) },
		{ "InitialFleeBlindlyRadius",  INI::parseReal,                nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_initialFleeBlindlyRadius) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3AnimalAIUpdate::RA3AnimalAIUpdate( Thing *thing, const ModuleData *moduleData ) : RA3AIUpdateInterface( thing, moduleData )
{
	m_homePos.zero();
}

//-------------------------------------------------------------------------------------------------
RA3AnimalAIUpdate::~RA3AnimalAIUpdate()
{
}

//-------------------------------------------------------------------------------------------------
//--- 7DBD90 (E1 + E2)
//-------------------------------------------------------------------------------------------------

/// GGC_RA3_ANIMAL_OLD=1: updateOld. Red Alert 3 and Uprising alone have the module
static Bool animal112()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ANIMAL_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && RA3Pathfinder::get() != nullptr && !(old != nullptr && old[0] == '1');
}

static Real flatDistance2( const Coord3D &a, const Coord3D &b )
{
	return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y);
}

/** (694200, 692F80, 68E630) to the free cell nearest to it, 2 past that cell's corner, on the ground: its own when that is free, else lap by lap round it, the
	first of the nearest of a lap; beyond the grid counts as free. Off the grid itself: as it is */
static void putInFreeCell( Coord3D &at )
{
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	const Int x0 = (Int)(at.x * 0.05f), y0 = (Int)(at.y * 0.05f);
	if (!grid->ra3In( x0, y0 ))
		return;
	const auto isFree = [grid]( Int x, Int y ) {
		const RA3Pathfinder::RA3Cell *cell = grid->ra3Cell( x, y );
		return cell == nullptr || (cell->type == 0 && (cell->flags & (RA3Pathfinder::RA3_CELL_HUMAN_CLOSED | RA3Pathfinder::RA3_CELL_PINCHED)) == 0);
	};
	Int best = 0, bestX = x0, bestY = y0;
	if (!isFree( x0, y0 ))
	{
		Int left = SagePathfindSettings::get().m_maxCellsAdjustToNearestValidCell, dx = 0, dy = 0;
		const auto look = [&]() {
			const Int d2 = dx * dx + dy * dy;
			if ((best == 0 || d2 < best) && isFree( x0 + dx, y0 + dy ))
			{
				best = d2;
				bestX = x0 + dx;
				bestY = y0 + dy;
			}
		};
		for (Int side = 1; best == 0; side += 2)
		{
			if (left <= 0)
				return;
			left -= 2 + 4 * side;
			for (Int i = 0; i < side; ++i)
				++dx, look();
			for (Int i = 0; i < side; ++i)
				++dy, look();
			for (Int i = 0; i <= side; ++i)
				--dx, look();
			for (Int i = 0; i <= side; ++i)
				--dy, look();
		}
	}
	at.x = 20.0f * bestX + 2.0f;
	at.y = 20.0f * bestY + 2.0f;
	at.z = TheTerrainLogic->getGroundHeight( at.x, at.y );
}

/// 54B0A0, 6D9380: it stands, its NORMAL locomotors again
void RA3AnimalAIUpdate::standStill()
{
	aiIdle( CMD_FROM_AI );
	chooseLocomotorSet( LOCOMOTORSET_NORMAL );
}

/// one that got onto a bridge goes home, and one on its way there stands when it is within three quarters of its Radius. TRUE: just sent
Bool RA3AnimalAIUpdate::goHomeWhenOff()
{
	const Coord3D *me = getObject()->getPosition();
	if (!m_goesHome)
	{
		if (RA3Pathfinder::get()->ra3LayerOfPoint( *me ) <= 1)
			return FALSE;
		putInFreeCell( m_homePos );
		aiIdle( CMD_FROM_AI );
		aiMoveToPosition( &m_homePos, CMD_FROM_AI );
		chooseLocomotorSet( LOCOMOTORSET_NORMAL );
		m_goesHome = TRUE;
		return TRUE;
	}
	const StateID state = getMachineStateID();
	const Real back = (Real)getRA3AnimalAIUpdateModuleData()->m_radius * 0.75f;
	if (state != RA3States::MOVE_AWAY_PANIC && state != RA3States::PANIC && back * back > flatDistance2( m_homePos, *me ))
	{
		m_goesHome = FALSE;
		standStill();
	}
	return FALSE;
}

/// the nearest within FleeRadius, from middle to middle, that is no friend, and an infantry, a vehicle, a machine, cavalry or a monster
Object *RA3AnimalAIUpdate::nearestThreat() const
{
	static const Int kinds[] = {RA3GameObjectTemplate::kindOfBit( "INFANTRY" ), RA3GameObjectTemplate::kindOfBit( "VEHICLE" ),
		RA3GameObjectTemplate::kindOfBit( "CAVALRY" ), RA3GameObjectTemplate::kindOfBit( "MONSTER" ), RA3GameObjectTemplate::kindOfBit( "MACHINE" )};
	const Object *obj = getObject();
	const Player *player = obj->getControllingPlayer();
	const Coord3D *me = obj->getPosition();
	Object *best = nullptr;
	Real least = 0.0f;
	PartitionFilterAlive alive;
	PartitionFilter *filters[] = { &alive, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( me, (Real)getRA3AnimalAIUpdateModuleData()->m_fleeRadius, FROM_CENTER_2D, filters );
	MemoryPoolObjectHolder hold( iter );
	for (Object *o = iter->first(); o != nullptr; o = iter->next())
	{
		const RA3GameObjectTemplate &data = RA3GameObjectTemplate::of( o->getTemplate() );
		if (o == obj || obj->getRelationship( o ) == ALLIES || (player != nullptr && o->getTeam() != nullptr && player->getRelationship( o->getTeam() ) == ALLIES) ||
			std::none_of( std::begin( kinds ), std::end( kinds ), [&data]( Int kind ) { return data.hasKindOfBit( kind ); } ))
			continue;
		const Real away = flatDistance2( *o->getPosition(), *me );
		if (best != nullptr && away > least)
			continue;
		best = o;
		least = away;
	}
	return best;
}

/// each FleeUpdateTimer: away from it; not anew while it runs from the same one, or is not InitialFleeBlindlyRadius from where it took fright. FALSE: from nobody
Bool RA3AnimalAIUpdate::runs()
{
	const RA3AnimalAIUpdateModuleData *d = getRA3AnimalAIUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_nextFleeFrame || d->m_fleeUpdateFrames == 0)
		return FALSE;
	m_nextFleeFrame = now + d->m_fleeUpdateFrames;
	Object *threat = nearestThreat();
	if (threat == nullptr)
		return FALSE;
	const Coord3D me = *getObject()->getPosition();
	const StateID state = getMachineStateID();
	if ((state == RA3States::MOVE_AWAY_PANIC || state == RA3States::PANIC) && (threat->getID() == m_fearedLast ||
		(m_fearedLast != INVALID_ID && d->m_initialFleeBlindlyRadius * d->m_initialFleeBlindlyRadius > flatDistance2( m_fearedAt, me ))))
		return TRUE;
	m_fleeNow = d->m_fleeDistance;
	ra3PanicFrom( threat, CMD_FROM_SCRIPT );
	m_fearedLast = threat->getID();
	m_fearedAt = me;
	return TRUE;
}

/// (6D7D00) on the ground, in a free cell, with a way there
Bool RA3AnimalAIUpdate::mayGoTo( const Coord3D &to ) const
{
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	if (grid->ra3LayerOfPoint( to ) > 1)
		return FALSE;
	Coord3D spot = to;
	grid->ra3SnapToCell( getObject(), &spot );
	const RA3Pathfinder::RA3Cell *cell = grid->ra3Cell( (Int)(spot.x * 0.05f), (Int)(spot.y * 0.05f) );
	return cell != nullptr && cell->type == 0 && (cell->flags & RA3Pathfinder::RA3_CELL_PINCHED) == 0 &&
		grid->ra3SurfacesReach( getRA3LocomotorSet().getValidRA3Surfaces(), *getObject()->getPosition(), to, INVALID_ID );
}

/** each WanderUpdateTimer, WanderPercentage of the times: MinDistance to MaxDistance on; farther than Radius from home to a place within three quarters of that
	round it. (The turn that is drawn is added as its cosine and sine, 1 at most: it goes straight on. The original's bug, kept) */
void RA3AnimalAIUpdate::wander()
{
	const RA3AnimalAIUpdateModuleData *d = getRA3AnimalAIUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	m_fearedLast = INVALID_ID;
	if (now < m_nextWanderFrame || d->m_wanderUpdateFrames == 0)
		return;
	m_nextWanderFrame = now + d->m_wanderUpdateFrames;
	if (GameLogicRandomValue( 0, 100 ) >= d->m_wanderPercentage)
		return;
	chooseLocomotorSet( LOCOMOTORSET_NORMAL );
	const Coord3D me = *getObject()->getPosition();
	const Bool isFar = flatDistance2( m_homePos, me ) > (Real)(d->m_radius * d->m_radius);
	Coord3D to;
	if (isFar)
	{
		putInFreeCell( m_homePos );
		const Real out = (Real)GameLogicRandomValue( 0, (Int)((Real)d->m_radius * 0.75f) ), angle = (Real)GameLogicRandomValue( 0, 359 ) * 0.017453292f;
		to.x = DETMATH_cosf( angle ) * out + m_homePos.x;
		to.y = DETMATH_sinf( angle ) * out + m_homePos.y;
	}
	else
	{
		const Coord3D *ahead = getObject()->getUnitDirectionVector2D();
		const Real turn = (Real)GameLogicRandomValue( -120, 120 ) * 0.017453292f;
		const Real on = (Real)GameLogicRandomValue( d->m_minDistance, d->m_maxDistance );
		to.x = DETMATH_cosf( turn ) + ahead->x * on + me.x;
		to.y = me.y + ahead->y * on + DETMATH_sinf( turn );
	}
	to.z = TheTerrainLogic->getGroundHeight( to.x, to.y );
	if (!mayGoTo( to ))
		return;
	aiMoveToPosition( &to, CMD_FROM_AI );
	m_goesHome = m_goesHome || isFar;
}

UpdateSleepTime RA3AnimalAIUpdate::update()
{
	if (!animal112())
		return updateOld();
	Object *obj = getObject();
	const StateID before = getMachineStateID();
	RA3AIUpdateInterface::update();
	if (obj->isDestroyed() || obj->isEffectivelyDead())
		return UPDATE_SLEEP_NONE;
	if (!m_hasHome)
	{
		m_homePos = *obj->getPosition();
		putInFreeCell( m_homePos );
		m_hasHome = TRUE;
		m_nextFleeFrame = TheGameLogic->getFrame() + (UnsignedInt)obj->getID() % 16;
		m_nextWanderFrame = m_nextFleeFrame + 1;
	}
	if (!obj->isOffMap() && !goHomeWhenOff() && !runs() && before == RA3States::IDLE)
		wander();
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AnimalAIUpdate::updateOld()
{
	Object *obj = getObject();
	const Bool fsmOld = GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1';
	if (!fsmOld && RA3Pathfinder::ra3Rules4Game() && obj != nullptr && !obj->isEffectivelyDead())
	{
		const RA3AnimalAIUpdateModuleData *d = getRA3AnimalAIUpdateModuleData();
		const UnsignedInt now = TheGameLogic->getFrame();
		const Coord3D *myPos = obj->getPosition();
		if (!m_hasHome)
		{
			m_homePos = *myPos;
			m_hasHome = TRUE;
			m_nextFleeFrame = now + std::max<UnsignedInt>(1u, d->m_fleeUpdateFrames);
			m_nextWanderFrame = now + std::max<UnsignedInt>(1u, d->m_wanderUpdateFrames);
		}
		// 1. Flee scan (IDA 0x007DBD90)
		if (d->m_fleeRadius > 0 && d->m_fleeDistance > 0 && now >= m_nextFleeFrame)
		{
			m_nextFleeFrame = now + std::max<UnsignedInt>(1u, d->m_fleeUpdateFrames);
			const Object *closestThreat = nullptr;
			Real closestD2 = 1e30f;
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(myPos, (Real)d->m_fleeRadius, FROM_CENTER_2D);
			MemoryPoolObjectHolder hold(iter);
			for (Object *other = iter->first(); other != nullptr; other = iter->next())
			{
				if (other == obj || other->isEffectivelyDead() || other->getTemplate() == obj->getTemplate())
					continue;
				const Bool isEnemy = obj->getRelationship(other) == ENEMIES;
				const Bool isArmed = other->isKindOf(KINDOF_CAN_ATTACK) && other->isKindOf(KINDOF_SELECTABLE);
				const Bool isCastle = d->m_afraidOfCastles && other->isKindOf(KINDOF_STRUCTURE) && !other->isKindOf(KINDOF_SHRUBBERY);
				if (!isEnemy && !isArmed && !isCastle)
					continue;
				const Real dx = myPos->x - other->getPosition()->x;
				const Real dy = myPos->y - other->getPosition()->y;
				const Real d2 = dx * dx + dy * dy;
				if (d2 < closestD2)
				{
					closestD2 = d2;
					closestThreat = other;
				}
			}
			if (closestThreat != nullptr)
			{
				Real dx = myPos->x - closestThreat->getPosition()->x;
				Real dy = myPos->y - closestThreat->getPosition()->y;
				const Real len = (Real)sqrt(dx * dx + dy * dy);
				if (len > 0.01f)
				{
					dx /= len;
					dy /= len;
				}
				else
				{
					const Real ang = GameLogicRandomValueReal(0.0f, TWO_PI);
					dx = DETMATH_cos(ang);
					dy = DETMATH_sin(ang);
				}
				Coord3D dest = *myPos;
				dest.x += dx * (Real)d->m_fleeDistance;
				dest.y += dy * (Real)d->m_fleeDistance;
				if (!chooseLocomotorSet(LOCOMOTORSET_PANIC))
					chooseLocomotorSet(LOCOMOTORSET_NORMAL);
				aiMoveToPosition(&dest, CMD_FROM_AI);
				m_fleeing = TRUE;
			}
		}
		// 2. Idle wander around homePos (IDA 0x007DBD90)
		if (isIdle())
		{
			if (m_fleeing)
			{
				m_fleeing = FALSE;
				if (!chooseLocomotorSet(LOCOMOTORSET_WANDER))
					chooseLocomotorSet(LOCOMOTORSET_NORMAL);
			}
			if (now >= m_nextWanderFrame)
			{
				m_nextWanderFrame = now + std::max<UnsignedInt>(1u, d->m_wanderUpdateFrames);
				if (d->m_wanderPercentage > 0 && GameLogicRandomValue(0, 99) < d->m_wanderPercentage)
				{
					Coord3D dest = *myPos;
					const Real hdx = myPos->x - m_homePos.x;
					const Real hdy = myPos->y - m_homePos.y;
					const Real maxR = (Real)std::max(0, d->m_radius);
					if (maxR > 0.0f && hdx * hdx + hdy * hdy > maxR * maxR)
					{
						const Real r = GameLogicRandomValueReal(0.0f, 0.75f * maxR);
						const Real ang = GameLogicRandomValueReal(0.0f, TWO_PI);
						dest.x = m_homePos.x + r * DETMATH_cos(ang);
						dest.y = m_homePos.y + r * DETMATH_sin(ang);
					}
					else
					{
						const Int minD = std::max(1, d->m_minDistance);
						const Int maxD = std::max(minD, d->m_maxDistance);
						const Real dist = (Real)GameLogicRandomValue(minD, maxD);
						const Real turn = GameLogicRandomValueReal(-2.0f * PI / 3.0f, 2.0f * PI / 3.0f);
						const Real ang = obj->getOrientation() + turn;
						dest.x = myPos->x + dist * DETMATH_cos(ang);
						dest.y = myPos->y + dist * DETMATH_sin(ang);
						if (maxR > 0.0f)
						{
							const Real ndx = dest.x - m_homePos.x;
							const Real ndy = dest.y - m_homePos.y;
							const Real nd = (Real)sqrt(ndx * ndx + ndy * ndy);
							if (nd > maxR && nd > 0.01f)
							{
								dest.x = m_homePos.x + ndx * (maxR / nd);
								dest.y = m_homePos.y + ndy * (maxR / nd);
							}
						}
					}
					aiMoveToPosition(&dest, CMD_FROM_AI);
				}
			}
		}
	}
	return RA3AIUpdateInterface::update();
}

//-------------------------------------------------------------------------------------------------
void RA3AnimalAIUpdate::crc( Xfer *xfer )
{
	RA3AIUpdateInterface::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3AnimalAIUpdate::xfer( Xfer *xfer )
{
	// 2: what it ran from
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3AIUpdateInterface::xfer(xfer);
	xfer->xferBool(&m_hasHome);
	xfer->xferCoord3D(&m_homePos);
	xfer->xferUnsignedInt(&m_nextFleeFrame);
	xfer->xferUnsignedInt(&m_nextWanderFrame);
	xfer->xferBool(&m_fleeing);
	if (version >= 2)
	{
		xfer->xferObjectID(&m_fearedLast);
		xfer->xferCoord3D(&m_fearedAt);
		xfer->xferInt(&m_fleeNow);
		xfer->xferBool(&m_goesHome);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AnimalAIUpdate::loadPostProcess()
{
	RA3AIUpdateInterface::loadPostProcess();
}
