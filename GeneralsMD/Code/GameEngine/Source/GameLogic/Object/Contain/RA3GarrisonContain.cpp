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

#include "PreRTS.h"

#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"

#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3GarrisonContain.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3UpgradeModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"

#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RA3ObjectScripts.h"
#include "GameClient/View.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Orders.h"

//-------------------------------------------------------------------------------------------------
RA3GarrisonContainModuleData::RA3GarrisonContainModuleData() : m_mobileGarrison( FALSE ), m_immuneToClearBuildingAttacks( FALSE ),
	m_passengersHoldFire( FALSE )
{
	m_initialRoster.count = 0;
	m_allowInsideKindOf = MAKE_KINDOF_MASK( KINDOF_INFANTRY );
}

//-------------------------------------------------------------------------------------------------
/** GarrisonContain.xsd. PassengersHoldFire: NO_ATTACK of ObjectStatusOfContained, for GGC_RA3_GARRISON_POINTS_OLD=1 and Command & Conquer 3.
	* ResetInitialTeamOnCapture: no garrison of the data's has it */
void RA3GarrisonContainModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3OpenContainModuleData::buildFieldParse( p );
	typedef RA3GarrisonContainModuleData D;
	static const FieldParse fields[] =
	{
		{ "InitialRoster", []( INI *ini, void *instance, void *, const void * )
			{
				InitialRoster &roster = static_cast<D *>( instance )->m_initialRoster;
				roster.templateName = ini->getNextToken();
				const char *count = ini->getNextTokenOrNull();
				roster.count = count != nullptr ? INI::scanInt( count ) : 1;
			}, nullptr, 0 },
		{ "MobileGarrison", INI::parseBool, nullptr, offsetof( D, m_mobileGarrison ) },
		{ "ImmuneToClearBuildingAttacks", INI::parseBool, nullptr, offsetof( D, m_immuneToClearBuildingAttacks ) },
		{ "PassengersHoldFire", INI::parseBool, nullptr, offsetof( D, m_passengersHoldFire ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( fields );
}

namespace
{
Bool pointsOn() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_GARRISON_POINTS_OLD" ) ); }	///< where they stand in it
Bool ownerOn() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_GARRISON_OWNER_OLD" ) ); }	///< whose it is while they do
Bool outOn() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_GARRISON_OUT_OLD" ) ); }		///< how they come out

/// (4FDF20 and the like)
Real between( const Coord3D &a, const Coord3D &b )
{
	return sqr( a.x - b.x ) + sqr( a.y - b.y ) + sqr( a.z - b.z );
}

/// (6FC780, or the place AI +1156 has) what it shoots at; nullptr: nothing
const Coord3D *targetOf( const Object *obj )
{
	const AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if ( ai == nullptr || ( pointsOn() && obj->isEffectivelyDead() ) )
		return nullptr;
	const Object *victim = ai->getCurrentVictim();
	return victim != nullptr ? victim->getPosition() : ai->getCurrentVictimPos();
}
}

//-------------------------------------------------------------------------------------------------
/** (7A5200, E1) */
RA3GarrisonContain::RA3GarrisonContain( Thing *thing, const ModuleData *moduleData ) : RA3OpenContain( thing, moduleData ),
	m_originalTeam( TEAM_ID_INVALID ), m_garrisonPointsInUse( 0 ), m_garrisonPointsInitialized( FALSE ),
	m_hideGarrisonedStateFromNonallies( FALSE ), m_rallyValid( FALSE )
{
	for ( ObjectID &who : m_whoIsAt )
		who = INVALID_ID;
	for ( Int condition = 0; condition < MAX_GARRISON_POINT_CONDITIONS; ++condition )
	{
		m_pointCount[condition] = 0;
		for ( Int i = 0; i < MAX_GARRISON_POINTS_OLD; ++i )
		{
			m_garrisonPoint[condition][i].zero();
			m_garrisonFacing[condition][i].zero();
		}
	}
	m_exitRallyPoint.zero();
}

//-------------------------------------------------------------------------------------------------
RA3GarrisonContain::~RA3GarrisonContain()
{
}

//-------------------------------------------------------------------------------------------------
Team *RA3GarrisonContain::originalTeam() const
{
	return m_originalTeam != TEAM_ID_INVALID ? TheTeamFactory->findTeamByID( m_originalTeam ) : nullptr;		// (843260)
}

void RA3GarrisonContain::setOriginalTeam( Team *team )
{
	m_originalTeam = team != nullptr ? team->getID() : TEAM_ID_INVALID;		// (6D67D0, E1)
}

//-------------------------------------------------------------------------------------------------
/** (6D66D0, E1) which of the three sets of points its damage shows */
Int RA3GarrisonContain::findConditionIndex() const
{
	switch ( getObject()->getBodyModule()->getDamageState() )
	{
		case BODY_PRISTINE:
			return GARRISON_POINT_PRISTINE;
		case BODY_DAMAGED:
			return GARRISON_POINT_DAMAGED;
		case BODY_REALLYDAMAGED:
		case BODY_RUBBLE:
			return GARRISON_POINT_REALLY_DAMAGED;
		default:
			return GARRISON_INDEX_INVALID;
	}
}

//-------------------------------------------------------------------------------------------------
/** (733E40, E1, for one that is no squad) */
Int RA3GarrisonContain::getObjectGarrisonPointIndex( const Object *obj ) const
{
	if ( obj != nullptr )
		for ( Int i = 0; i < MAX_GARRISON_POINTS_OLD; ++i )
			if ( m_whoIsAt[i] == obj->getID() )
				return i;
	return GARRISON_INDEX_INVALID;
}

//-------------------------------------------------------------------------------------------------
/** (6E8160, E1) the nearest of the model's points nobody is at, the first of equals; none when as many are taken as there are.
	* GGC_RA3_GARRISON_POINTS_OLD=1: of forty, those the model has not are where the building is */
Int RA3GarrisonContain::findClosestFreeGarrisonPointIndex( Int conditionIndex, const Coord3D *targetPos ) const
{
	if ( targetPos == nullptr || conditionIndex < 0 )
		return GARRISON_INDEX_INVALID;
	const Int points = pointsOn() ? m_pointCount[conditionIndex] : (Int)MAX_GARRISON_POINTS_OLD;
	if ( m_garrisonPointsInUse >= points )
		return GARRISON_INDEX_INVALID;
	Int nearest = GARRISON_INDEX_INVALID;
	Real least = FLT_MAX;
	for ( Int i = 0; i < points; ++i )
	{
		if ( m_whoIsAt[i] != INVALID_ID )
			continue;
		const Real away = between( *targetPos, m_garrisonPoint[conditionIndex][i] );
		if ( least > away )
		{
			least = away;
			nearest = i;
		}
	}
	return nearest;
}

//-------------------------------------------------------------------------------------------------
/** (6E8340, E1) */
void RA3GarrisonContain::putObjectAtGarrisonPoint( Object *obj, Int conditionIndex, Int pointIndex )
{
	if ( obj == nullptr || pointIndex < 0 || pointIndex >= MAX_GARRISON_POINTS_OLD || conditionIndex < 0 ||
		conditionIndex >= MAX_GARRISON_POINT_CONDITIONS || m_whoIsAt[pointIndex] != INVALID_ID )
		return;
	m_whoIsAt[pointIndex] = obj->getID();
	++m_garrisonPointsInUse;
	obj->setPosition( &m_garrisonPoint[conditionIndex][pointIndex] );
}

//-------------------------------------------------------------------------------------------------
/** (6D6720, E1) the point is free; it stays where it is. GGC_RA3_GARRISON_POINTS_OLD=1: it goes back to the middle */
void RA3GarrisonContain::removeObjectFromGarrisonPoint( Object *obj )
{
	const Int index = getObjectGarrisonPointIndex( obj );
	if ( index == GARRISON_INDEX_INVALID )
		return;
	m_whoIsAt[index] = INVALID_ID;
	--m_garrisonPointsInUse;
	if ( !pointsOn() )
		obj->setPosition( getObject()->getPosition() );
}

//-------------------------------------------------------------------------------------------------
/** (6E8460, E1) one that is at none to the free one nearest to the target; there is none: where the building is */
void RA3GarrisonContain::putObjectAtBestGarrisonPoint( Object *obj, const Coord3D *targetPos )
{
	if ( obj == nullptr || targetPos == nullptr || getObjectGarrisonPointIndex( obj ) != GARRISON_INDEX_INVALID )
		return;
	const Int condition = findConditionIndex();
	const Int index = findClosestFreeGarrisonPointIndex( condition, targetPos );
	if ( index != GARRISON_INDEX_INVALID )
		putObjectAtGarrisonPoint( obj, condition, index );
	else if ( pointsOn() )
		obj->setPosition( getObject()->getPosition() );
}

//-------------------------------------------------------------------------------------------------
/** (7079C0, E1) one with nothing to shoot at to any free one: a random one of them, the next free one after it; none: as above. One random
	* number when there is more than one point */
void RA3GarrisonContain::putObjectAtAnyGarrisonPoint( Object *obj )
{
	const Int condition = findConditionIndex();
	const Int points = condition >= 0 ? m_pointCount[condition] : 0;
	Int index = points > 1 ? GameLogicRandomValue( 0, points - 1 ) : 0;
	for ( Int tried = 0; tried < points; ++tried, index = ( index + 1 ) % points )
		if ( m_whoIsAt[index] == INVALID_ID )
		{
			putObjectAtGarrisonPoint( obj, condition, index );
			return;
		}
	putObjectAtBestGarrisonPoint( obj, obj->getPosition() );
}

//-------------------------------------------------------------------------------------------------
/** (6E83F0, E1) */
Bool RA3GarrisonContain::calcBestGarrisonPosition( Coord3D *sourcePos, const Coord3D *targetPos )
{
	if ( sourcePos == nullptr || targetPos == nullptr )
		return FALSE;
	const Int condition = findConditionIndex();
	const Int index = findClosestFreeGarrisonPointIndex( condition, targetPos );
	if ( index == GARRISON_INDEX_INVALID )
		return FALSE;
	*sourcePos = m_garrisonPoint[condition][index];
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (750400, 7504B0, E1) from where it is to the point nearest to the target; out of reach from there: at none again */
Bool RA3GarrisonContain::attemptBestFirePointPosition( Object *source, Weapon *weapon, Object *victim )
{
	if ( source == nullptr || weapon == nullptr || victim == nullptr )
		return FALSE;
	removeObjectFromGarrisonPoint( source );
	putObjectAtBestGarrisonPoint( source, victim->getPosition() );
	if ( weapon->isWithinAttackRange( source, victim ) )
		return TRUE;
	removeObjectFromGarrisonPoint( source );
	return FALSE;
}

Bool RA3GarrisonContain::attemptBestFirePointPosition( Object *source, Weapon *weapon, const Coord3D *targetPos )
{
	if ( source == nullptr || weapon == nullptr || targetPos == nullptr )
		return FALSE;
	removeObjectFromGarrisonPoint( source );
	putObjectAtBestGarrisonPoint( source, targetPos );
	if ( weapon->isWithinAttackRange( source, targetPos ) )
		return TRUE;
	removeObjectFromGarrisonPoint( source );
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (6E84E0, 733FF0, E1) not into one that is packing or frozen; what 71F570 says; alive, not being sold, not really damaged unless it can be
	* garrisoned till the end; no KindOf NO_GARRISON; with room asked for, room */
Bool RA3GarrisonContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	const Object *us = getObject();
	if ( whoOn() && ( isParalyzed( us ) || RA3WeaponStatuses::isOn( us, "UNPACKING" ) || us->testStatus( OBJECT_STATUS_SOLD ) ) )
		return FALSE;
	if ( obj == nullptr || !RA3OpenContain::isValidContainerFor( obj, checkCapacity ) )
		return FALSE;
	const BodyModuleInterface *body = us->getBodyModule();
	if ( body->getHealth() <= 0.0f || ( body->getDamageState() == BODY_REALLYDAMAGED && !us->isKindOf( KINDOF_GARRISONABLE_UNTIL_DESTROYED ) ) )
		return FALSE;
	return !obj->isKindOf( KINDOF_NO_GARRISON ) && ( !checkCapacity || (Int)getContainCount() < getContainMax() );
}

//-------------------------------------------------------------------------------------------------
/** (707BC0, E1) each of them at a point: one that shoots at the free one nearest to its target, one that does not at any. Then (707E70 with
	* 707D80, E1; only every frame, 7B3980) one that shoots from a point to a free one that is nearer.
	* GGC_RA3_GARRISON_POINTS_OLD=1: only those that shoot */
void RA3GarrisonContain::matchObjectsToGarrisonPoints()
{
	const std::vector<Object *> riders( getContainList().begin(), getContainList().end() );
	if ( !pointsOn() )
		removeInvalidObjectsFromGarrisonPointsOld();
	for ( Object *rider : riders )
	{
		if ( pointsOn() && ( rider->getAI() == nullptr || RA3WeaponStatuses::isOn( rider, "CONTESTING_BUILDING" ) ) )
			continue;
		if ( const Coord3D *target = targetOf( rider ) )
			putObjectAtBestGarrisonPoint( rider, target );
		else if ( pointsOn() && getObjectGarrisonPointIndex( rider ) == GARRISON_INDEX_INVALID )
			putObjectAtAnyGarrisonPoint( rider );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GarrisonContain::trackTargets()
{
	const Int condition = findConditionIndex();
	const std::vector<Object *> riders( getContainList().begin(), getContainList().end() );
	for ( Object *rider : riders )
	{
		const Int here = getObjectGarrisonPointIndex( rider );
		const Coord3D *target = here != GARRISON_INDEX_INVALID ? targetOf( rider ) : nullptr;
		if ( target == nullptr )
			continue;
		const Int there = findClosestFreeGarrisonPointIndex( condition, target );
		if ( there == GARRISON_INDEX_INVALID )
			continue;
		const Coord3D &from = pointsOn() ? m_garrisonPoint[condition][here] : *rider->getPosition();
		if ( between( *target, from ) <= between( *target, m_garrisonPoint[condition][there] ) )
			continue;
		removeObjectFromGarrisonPoint( rider );
		putObjectAtGarrisonPoint( rider, condition, there );
	}
}

//-------------------------------------------------------------------------------------------------
/** (734070, E1) somebody in it, and it did not show it: it does (its status 108 is read off it), the scripts hear of it; then the points.
	* GGC_RA3_GARRISON_OWNER_OLD=1: recalcApparentControllingPlayer shows it */
void RA3GarrisonContain::redeployOccupants()
{
	Object *us = getObject();
	const Drawable *draw = us->getDrawable();
	if ( ownerOn() && !getContainList().empty() && draw != nullptr && !draw->getModelConditionFlags().test( MODELCONDITION_GARRISONED ) )
	{
		us->setModelConditionState( MODELCONDITION_GARRISONED );
		RA3ObjectScripts::genericEvent( us, "garrison_garrisoned" );
	}
	matchObjectsToGarrisonPoints();
	if ( !pointsOn() )
		trackTargets();
}

//-------------------------------------------------------------------------------------------------
/** (7B3980, E1) 7A56B0; the dead out; each at his point */
UpdateSleepTime RA3GarrisonContain::update()
{
	RA3OpenContain::update();
	const std::vector<Object *> riders( getContainList().begin(), getContainList().end() );
	for ( Object *rider : riders )
		if ( rider->isEffectivelyDead() )
			removeFromContain( rider, FALSE );
	matchObjectsToGarrisonPoints();
	trackTargets();
	if ( !pointsOn() && getRA3GarrisonContainModuleData()->m_mobileGarrison && getObject()->isMobile() )
		for ( Object *rider : getContainList() )
			rider->setPosition( getObject()->getPosition() );
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (707F60, E1) an invisible one with none but hidden ones in it (a GarrisonStealthContain: no data has one) looks to anybody but an ally as if
	* it were nobody's still */
const Player *RA3GarrisonContain::getApparentControllingPlayer( const Player *observingPlayer ) const
{
	const Player *owner = getObject()->getControllingPlayer();
	if ( !m_hideGarrisonedStateFromNonallies || owner == nullptr || observingPlayer == nullptr ||
		owner->getRelationship( observingPlayer->getDefaultTeam() ) == ALLIES )
		return owner;
	const Team *original = originalTeam();
	return original != nullptr ? original->getControllingPlayer() : owner;
}

//-------------------------------------------------------------------------------------------------
/** (7B3A50, E1) whose it was, once known, is kept as long as there is such a team; its colour; its points, with the first one in it. Somebody in
	* it: it is the first one's player's. Nobody: whose it was, and the looks its owner's upgrades gave it (the factions' flags) off again (6E8580).
	* GGC_RA3_GARRISON_OWNER_OLD=1: as before */
void RA3GarrisonContain::recalcApparentControllingPlayer()
{
	if ( !ownerOn() )
	{
		recalcApparentControllingPlayerOld();
		return;
	}
	Object *us = getObject();
	if ( us->getTeam() == nullptr )
		setOriginalTeam( nullptr );
	else if ( originalTeam() == nullptr )
		setOriginalTeam( us->getTeam() );
	if ( Drawable *draw = us->getDrawable() )
	{
		if ( const Player *shown = getApparentControllingPlayer( ThePlayerList->getLocalPlayer() ) )
			draw->setIndicatorColor( TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT ? shown->getPlayerNightColor() : shown->getPlayerColor() );
		if ( !m_garrisonPointsInitialized && getContainCount() > 0 )
			loadGarrisonPoints();
	}
	if ( getContainCount() > 0 )
	{
		const Object *first = getContainList().front();
		Team *his = RA3Player::givenTeam( first->getControllingPlayer() );
		if ( his != nullptr )
			us->setTeam( his );
		return;
	}
	if ( Team *was = originalTeam() )
		us->setTeam( was );
	else
		setOriginalTeam( nullptr );
	m_hideGarrisonedStateFromNonallies = FALSE;		// (6D67A0)
	for ( BehaviorModule **module = us->getBehaviorModules(); *module != nullptr; ++module )
		if ( RA3UpgradeMuxInterface *upgrade = dynamic_cast<RA3UpgradeMuxInterface *>( *module ) )
			upgrade->takeBack();
}

//-------------------------------------------------------------------------------------------------
/** (7080E0, 707FD0, E1) with somebody in it, whole, damaged and really damaged: the model's points (twenty at most) of the first PassengerData's
	* bones, ARROW_ without one, and which way each faces; a point it has not is where the building is. Then as it was */
void RA3GarrisonContain::loadGarrisonPoints()
{
	Object *us = getObject();
	for ( Int condition = 0; condition < MAX_GARRISON_POINT_CONDITIONS; ++condition )
		for ( Coord3D &point : m_garrisonPoint[condition] )
			point = *us->getPosition();
	m_garrisonPointsInitialized = TRUE;
	Drawable *draw = us->getDrawable();
	if ( draw == nullptr )
		return;
	const RA3GarrisonContainModuleData *d = getRA3GarrisonContainModuleData();
	const char *prefix = !pointsOn() ? d->m_firePointBone.str() : d->m_seats.empty() ? "ARROW_" : d->m_seats.front().bone.str();
	static const ModelConditionFlagType damage[MAX_GARRISON_POINT_CONDITIONS] =
		{ MODELCONDITION_GARRISONED, MODELCONDITION_DAMAGED, MODELCONDITION_REALLY_DAMAGED };
	const ModelConditionFlags before = draw->getModelConditionFlags();
	for ( Int condition = 0; condition < MAX_GARRISON_POINT_CONDITIONS; ++condition )
	{
		ModelConditionFlags off = MAKE_MODELCONDITION_MASK4( MODELCONDITION_DAMAGED, MODELCONDITION_REALLY_DAMAGED, MODELCONDITION_RUBBLE,
			MODELCONDITION_SPECIAL_DAMAGED );
		off.set( damage[condition], FALSE );
		us->clearAndSetModelConditionFlags( off, MAKE_MODELCONDITION_MASK( damage[condition] ) );
		Matrix3D turned[MAX_GARRISON_POINTS_OLD];
		m_pointCount[condition] = us->getMultiLogicalBonePosition( prefix, pointsOn() ? MAX_GARRISON_POINTS : MAX_GARRISON_POINTS_OLD, m_garrisonPoint[condition], turned );
		for ( Int i = 0; i < m_pointCount[condition]; ++i )
		{
			const Vector3 way = turned[i].Get_X_Vector();
			m_garrisonFacing[condition][i].set( way.X, way.Y, way.Z );
		}
	}
	draw->replaceModelConditionFlags( before );
}

//-------------------------------------------------------------------------------------------------
/** (6E85E0, E1) the last place found for them to gather at will do still, else one from its radius to 1.8 of it around it */
void RA3GarrisonContain::validateRallyPoint()
{
	const Object *us = getObject();
	FindPositionOptions options;
	options.flags = FPF_IGNORE_ALLY_OR_NEUTRAL_UNITS;
	options.minRadius = options.maxRadius = 0.0f;
	options.ignoreObject = us;
	options.relationshipObject = us;
	Coord3D at;
	if ( m_rallyValid && !ThePartitionManager->findPositionAround( &m_exitRallyPoint, &options, &at ) )
		m_rallyValid = FALSE;
	if ( m_rallyValid )
		return;
	options.minRadius = us->getGeometryInfo().getBoundingCircleRadius();
	options.maxRadius = options.minRadius * 1.8f;
	m_rallyValid = ThePartitionManager->findPositionAround( us->getPosition(), &options, &m_exitRallyPoint );
}

//-------------------------------------------------------------------------------------------------
/** (its slot is OpenContain's, 6D6AD0, E1) GGC_RA3_CONTAIN_EXIT_OLD=1: at once */
void RA3GarrisonContain::onSelling()
{
	if ( !exitOn() )
		removeAllContained( FALSE );
	RA3OpenContain::onSelling();
}

//-------------------------------------------------------------------------------------------------
/** (782900, E1) */
void RA3GarrisonContain::removeAllContained( Bool exposeStealthUnits )
{
	const Bool full = getContainCount() > 0;
	if ( full )
	{
		validateRallyPoint();
		RA3OpenContain::removeAllContained( exposeStealthUnits );
	}
	if ( full || !ownerOn() )
		recalcApparentControllingPlayer();
}

//-------------------------------------------------------------------------------------------------
/** (7675D0, E1) out of it; from where the building is or, where his mover may not be (68B0B0), its radius behind it, else in front; turned as it
	* is; by that place to where the building sends them, else to the nearest place he may stand; that is his. (AI +1160, somebody to go to:
	* only 6D92A0 writes it, not found who calls that.) GGC_RA3_GARRISON_OUT_OLD=1: as before */
void RA3GarrisonContain::exitObjectViaDoor( Object *exitObj, ExitDoorType /*exitDoor*/ )
{
	if ( !outOn() )
	{
		exitObjectViaDoorOld( exitObj );
		return;
	}
	Object *us = getObject();
	removeFromContain( exitObj, FALSE );
	const Real facing = us->getOrientation();
	Coord3D at = *us->getPosition();
	AIUpdateInterface *ai = exitObj->getAI();
	RA3Pathfinder *grid = RA3Pathfinder::get();
	if ( ai != nullptr && ai->hasCurLocomotor() && !grid->ra3MoverMayBeOver( LAYER_GROUND, exitObj, at ) )
	{
		const Real radius = us->getGeometryInfo().getBoundingCircleRadius();
		const Real dx = Cos( facing ) * radius, dy = Sin( facing ) * radius;
		at.x -= dx;
		at.y -= dy;
		if ( !grid->ra3MoverMayBeOver( LAYER_GROUND, exitObj, at ) )
		{
			at.x += dx * 2.0f;
			at.y += dy * 2.0f;
			if ( !grid->ra3MoverMayBeOver( LAYER_GROUND, exitObj, at ) )
				at = *us->getPosition();
		}
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	exitObj->setPosition( &at );
	RA3ObjectExtension::savePose( exitObj, now );
	RA3ObjectExtension::savePose( exitObj, now );
	exitObj->setOrientation( facing );
	grid->addObjectToPathfindMap( exitObj );
	if ( ai != nullptr )
	{
		std::vector<Coord3D> path( 1, at );
		Coord3D to = *us->getPosition();
		if ( const Coord3D *rally = getRallyPoint() )
			to = *rally;
		else
			grid->adjustExitPoint( exitObj, ai->getPathfindLocoProps(), &to );
		path.push_back( to );
		{
			const RA3Orders::AsCommand asCommand;	// (7675D0 -> 787500)
			ai->aiFollowPath( &path, us, CMD_FROM_AI );
		}
		grid->updateGoal( exitObj, &to, TheTerrainLogic->getLayerForDestination( &to ) );
	}
	recalcApparentControllingPlayer();
}

//-------------------------------------------------------------------------------------------------
/** (7C5B40, E1) HELD for good, INSIDE_GARRISON; the building can attack; whose it is now. (A team it was lent to for a time, 782B40: nothing
	* lends one.) GGC_RA3_GARRISON_POINTS_OLD=1: at its middle first */
void RA3GarrisonContain::onContaining( Object *obj, Bool wasSelected )
{
	RA3OpenContain::onContaining( obj, wasSelected );
	Object *us = getObject();
	obj->setDisabled( DISABLED_HELD );
	RA3WeaponStatuses::setByEngine( obj, "INSIDE_GARRISON", TRUE );
	us->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_CAN_ATTACK ) );
	if ( !pointsOn() )
	{
		obj->setWeaponBonusCondition( WEAPONBONUSCONDITION_GARRISONED );
		obj->setPosition( us->getPosition() );
	}
	recalcApparentControllingPlayer();
	if ( Drawable *draw = obj->getDrawable() )
		if ( draw->isSelected() )
			TheInGameUI->deselectDrawable( draw );		// (UNSELECTABLE)
}

//-------------------------------------------------------------------------------------------------
/** (7B3C00, E1) his point is free, he is not HELD nor INSIDE_GARRISON; the last one out: it is whose it was, cannot attack, does not show
	* anybody, the scripts hear of it. With KillPassengersOnDeath, from one that has died (and is not being sold): gone, when they were not seen;
	* else from where he was, stunned, thrown the way he faces, 2.5 to 5 a frame, and killed */
void RA3GarrisonContain::onRemoving( Object *obj )
{
	Object *us = getObject();
	const Coord3D was = *obj->getPosition();
	RA3OpenContain::onRemoving( obj );
	removeObjectFromGarrisonPoint( obj );
	if ( !pointsOn() )
	{
		obj->clearWeaponBonusCondition( WEAPONBONUSCONDITION_GARRISONED );
		obj->setSafeOcclusionFrame( TheGameLogic->getFrame() + obj->getTemplate()->getOcclusionDelay() );
	}
	obj->clearDisabled( DISABLED_HELD );
	RA3WeaponStatuses::setByEngine( obj, "INSIDE_GARRISON", FALSE );
	if ( getContainCount() == 0 )
	{
		if ( us->getTeam() != nullptr )
		{
			Team *before = originalTeam();
			if ( before != nullptr || !ownerOn() )
				us->setTeam( before );
			setOriginalTeam( nullptr );
		}
		us->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_CAN_ATTACK ) );
		m_hideGarrisonedStateFromNonallies = FALSE;
		us->clearModelConditionState( MODELCONDITION_GARRISONED );
		if ( ownerOn() )
			RA3ObjectScripts::genericEvent( us, "garrison_empty" );
	}
	else if ( getStealthUnitsContained() != getContainCount() )
		m_hideGarrisonedStateFromNonallies = FALSE;
	recalcApparentControllingPlayer();

	if ( !RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_CONTAIN_DEATH_OLD" ) ) || !m_diesWithThem ||
		!getRA3GarrisonContainModuleData()->m_killPassengersOnDeath || us->getBodyModule()->getHealth() > 0.0f )
		return;
	if ( hasStatusOfContained( "ENCLOSED" ) )
	{
		TheGameLogic->destroyObject( obj );
		return;
	}
	if ( RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of( obj ) )
	{
		obj->friend_setContainedBy( nullptr );
		obj->setPosition( &was );
		const Vector3 front = obj->getTransformMatrix()->Get_X_Vector();
		const Real speed = GameLogicRandomValueReal( 2.5f, 5.0f );
		Coord3D v;
		v.set( front.X * speed, front.Y * speed, speed );
		physics->setAllowToFall( TRUE );
		// (757950) and stunned: its body is DYING and SPLATTED where it lands (7CE130). GGC_RA3_THROWN_STUNNED_OLD=1: not
		if ( RA3PhysicsBehavior::ra3Own( GGC_LOGIC_ENV( "GGC_RA3_THROWN_STUNNED_OLD" ) ) )
			physics->setStunned( TRUE );
		obj->setModelConditionState( MODELCONDITION_STUNNED_FLAILING );
		physics->ra3LaunchWithVelocity( v, nullptr, nullptr, FALSE );
	}
	obj->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
}

//-------------------------------------------------------------------------------------------------
/** (6D67B0, E1) ResetInitialTeamOnCapture: no garrison of the data's has it */
void RA3GarrisonContain::onCapture( Player * /*oldOwner*/, Player * /*newOwner*/ )
{
}

//-------------------------------------------------------------------------------------------------
/** (its slot is OpenContain's, 751530, E1: CAN_ATTACK of ObjectStatusOfContained). GGC_RA3_GARRISON_POINTS_OLD=1: unless they hold their fire */
Bool RA3GarrisonContain::isPassengerAllowedToFire( ObjectID id ) const
{
	if ( pointsOn() )
		return RA3OpenContain::isPassengerAllowedToFire( id );
	return ( RA3ObjectExtension::freezeTypeOn() || !getObject()->isDisabledByType( DISABLED_SUBDUED ) ) &&
		!getRA3GarrisonContainModuleData()->m_passengersHoldFire;
}

//-------------------------------------------------------------------------------------------------
/** (6E86A0, E1) really damaged, and not one to be garrisoned till the end: all out */
void RA3GarrisonContain::onBodyDamageStateChange( const DamageInfo *, BodyDamageType, BodyDamageType newState )
{
	if ( newState == BODY_REALLYDAMAGED && !getObject()->isKindOf( KINDOF_GARRISONABLE_UNTIL_DESTROYED ) && getContainCount() > 0 )
		orderAllPassengersToExit( CMD_FROM_AI, FALSE );
}

//-------------------------------------------------------------------------------------------------
/** (708240, E1) InitialRoster: each of them made, of its owner's, and in it as far as there is room */
void RA3GarrisonContain::onObjectCreated()
{
	const RA3GarrisonContainModuleData::InitialRoster &roster = getRA3GarrisonContainModuleData()->m_initialRoster;
	const ThingTemplate *made = roster.count > 0 ? TheThingFactory->findTemplate( roster.templateName ) : nullptr;
	if ( made == nullptr )
		return;
	Object *us = getObject();
	for ( Int left = roster.count; left > 0; --left )
	{
		Object *one = TheThingFactory->newObject( made, RA3Player::givenTeam( us->getControllingPlayer() ) );
		ContainModuleInterface *contain = us->getContain();
		if ( contain != nullptr && contain->isValidContainerFor( one, TRUE ) )
			contain->addToContain( one );
	}
}

//-------------------------------------------------------------------------------------------------
/// (6E82C0, E1) the points as it is now, and which way they face; how many
Int RA3GarrisonContain::getGarrisonPoints( const Coord3D *&points, const Coord3D *&facing ) const
{
	const Int condition = findConditionIndex();
	if ( condition < 0 )
		return 0;
	points = m_garrisonPoint[condition];
	facing = m_garrisonFacing[condition];
	return m_pointCount[condition];
}

//-------------------------------------------------------------------------------------------------
void RA3GarrisonContain::crc( Xfer *xfer )
{
	RA3OpenContain::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** what 7B3F30 (E1) keeps: whose it was, whether it hides them, who is at which point, the points, how many, the place to gather at.
	* Version Info
	* 1: (forty points, each with a target, two frames and an effect: read, the points made again)
	* 2: who is at which point, which way they face, how many there are */
void RA3GarrisonContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3OpenContain::xfer( xfer );
	xfer->xferUser( &m_originalTeam, sizeof( m_originalTeam ) );
	xfer->xferBool( &m_hideGarrisonedStateFromNonallies );
	if ( version < 2 )
	{
		loadOldPoints( xfer );
		return;
	}
	for ( ObjectID &who : m_whoIsAt )
		xfer->xferObjectID( &who );
	xfer->xferInt( &m_garrisonPointsInUse );
	xfer->xferUser( m_garrisonPoint, sizeof( m_garrisonPoint ) );
	xfer->xferUser( m_garrisonFacing, sizeof( m_garrisonFacing ) );
	xfer->xferUser( m_pointCount, sizeof( m_pointCount ) );
	xfer->xferBool( &m_garrisonPointsInitialized );
	xfer->xferBool( &m_rallyValid );
	xfer->xferCoord3D( &m_exitRallyPoint );
}

//-------------------------------------------------------------------------------------------------
void RA3GarrisonContain::loadPostProcess()
{
	RA3OpenContain::loadPostProcess();
	if ( !m_garrisonPointsInitialized && getContainCount() > 0 )		// (version 1)
		loadGarrisonPoints();
}

#include "RA3GarrisonContainOld.inl"
