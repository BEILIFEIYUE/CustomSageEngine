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
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"

#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/View.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Pathfinder.h"

#define RA3_MUZZLE_FLASH_LIFETIME ((Int)(LOGICFRAMES_PER_SECOND / 7))

//-------------------------------------------------------------------------------------------------
RA3GarrisonContainModuleData::RA3GarrisonContainModuleData()
{
	m_allowInsideKindOf = MAKE_KINDOF_MASK( KINDOF_INFANTRY );
	m_mobileGarrison = FALSE;
	m_doIHealObjects = false;
	m_framesForFullHeal = 1.0f;
	m_immuneToClearBuildingAttacks = false;
	m_isEnclosingContainer = TRUE;
	m_passengersHoldFire = FALSE;
	m_initialRoster.count = 0;
}

void RA3GarrisonContainModuleData::parseInitialRoster( INI *ini, void *instance, void * /*store*/, const void * /*userData*/ )
{
	RA3GarrisonContainModuleData *self = (RA3GarrisonContainModuleData *)instance;
	const char *name = ini->getNextToken();
	const char *countStr = ini->getNextTokenOrNull();
	Int count = countStr ? INI::scanInt( countStr ) : 1;

	self->m_initialRoster.templateName.set( name );
	self->m_initialRoster.count = count;
}

void RA3GarrisonContainModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3OpenContainModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "MobileGarrison",               INI::parseBool,         nullptr, offsetof( RA3GarrisonContainModuleData, m_mobileGarrison ) },
		{ "HealObjects",                  INI::parseBool,         nullptr, offsetof( RA3GarrisonContainModuleData, m_doIHealObjects ) },
		{ "TimeForFullHeal",              INI::parseDurationReal, nullptr, offsetof( RA3GarrisonContainModuleData, m_framesForFullHeal ) },
		{ "InitialRoster",                parseInitialRoster,     nullptr, 0 },
		{ "ImmuneToClearBuildingAttacks", INI::parseBool,         nullptr, offsetof( RA3GarrisonContainModuleData, m_immuneToClearBuildingAttacks ) },
		{ "IsEnclosingContainer",         INI::parseBool,         nullptr, offsetof( RA3GarrisonContainModuleData, m_isEnclosingContainer ) },
		{ "PassengersHoldFire",           INI::parseBool,         nullptr, offsetof( RA3GarrisonContainModuleData, m_passengersHoldFire ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

namespace
{
inline Real ra3GarrisonDistSqr( const Coord3D &a, const Coord3D &b )
{
	return sqr( a.x - b.x ) + sqr( a.y - b.y ) + sqr( a.z - b.z );
}
}

//-------------------------------------------------------------------------------------------------
Int RA3GarrisonContain::findClosestFreeGarrisonPointIndex( Int conditionIndex, const Coord3D *targetPos )
{
	if ( targetPos == nullptr || m_garrisonPointsInUse == MAX_GARRISON_POINTS )
		return GARRISON_INDEX_INVALID;

	Int closestIndex = GARRISON_INDEX_INVALID;
	Real closestDistSq = -1.0f;
	for ( Int i = 0; i < MAX_GARRISON_POINTS; ++i )
	{
		if ( m_garrisonPointData[i].object == nullptr )
		{
			Real distSq = ra3GarrisonDistSqr( *targetPos, m_garrisonPoint[conditionIndex][i] );
			if ( distSq < closestDistSq || closestDistSq == -1.0f )
			{
				closestDistSq = distSq;
				closestIndex = i;
			}
		}
	}
	return closestIndex;
}

Int RA3GarrisonContain::getObjectGarrisonPointIndex( Object *obj )
{
	if ( obj == nullptr )
		return GARRISON_INDEX_INVALID;

	for ( Int i = 0; i < MAX_GARRISON_POINTS; ++i )
		if ( m_garrisonPointData[i].object == obj )
			return i;

	return GARRISON_INDEX_INVALID;
}

void RA3GarrisonContain::putObjectAtGarrisonPoint( Object *obj, ObjectID targetID, Int conditionIndex, Int pointIndex )
{
	if ( obj == nullptr || pointIndex < 0 || pointIndex >= MAX_GARRISON_POINTS ||
		conditionIndex < 0 || conditionIndex >= MAX_GARRISON_POINT_CONDITIONS )
		return;

	if ( m_garrisonPointData[pointIndex].object != nullptr )
		return;

	Coord3D pos = m_garrisonPoint[conditionIndex][pointIndex];
	obj->setPosition( &pos );

	m_garrisonPointData[pointIndex].object = obj;
	m_garrisonPointData[pointIndex].targetID = targetID;
	m_garrisonPointData[pointIndex].placeFrame = TheGameLogic->getFrame();
	++m_garrisonPointsInUse;

	static const ThingTemplate *muzzle = TheThingFactory->findTemplate( "GarrisonGun" );
	if ( muzzle && isEnclosingContainerFor( obj ) )
	{
		Drawable *draw = TheThingFactory->newDrawable( muzzle );
		if ( draw )
		{
			draw->setPosition( &pos );
			m_garrisonPointData[pointIndex].effect = draw;
			m_garrisonPointData[pointIndex].lastEffectFrame = 0;
			if ( Drawable *containerDrawable = getObject()->getDrawable() )
				draw->setFullyObscuredByShroud( containerDrawable->getFullyObscuredByShroud() );
		}
	}
}

Int RA3GarrisonContain::findConditionIndex()
{
	BodyModuleInterface *body = getObject()->getBodyModule();
	BodyDamageType bodyDamage = body->getDamageState();
	switch ( bodyDamage )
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

Bool RA3GarrisonContain::calcBestGarrisonPosition( Coord3D *sourcePos, const Coord3D *targetPos )
{
	if ( !sourcePos || !targetPos )
		return FALSE;

	Int conditionIndex = findConditionIndex();
	Int placeIndex = findClosestFreeGarrisonPointIndex( conditionIndex, targetPos );
	if ( placeIndex == GARRISON_INDEX_INVALID )
		return FALSE;

	sourcePos->set( m_garrisonPoint[conditionIndex][placeIndex] );
	return TRUE;
}

Bool RA3GarrisonContain::attemptBestFirePointPosition( Object *source, Weapon *weapon, Object *victim )
{
	if ( !source || !victim || !weapon )
		return FALSE;

	Int existingIndex = getObjectGarrisonPointIndex( source );
	if ( existingIndex != GARRISON_INDEX_INVALID )
		removeObjectFromGarrisonPoint( source, existingIndex );

	putObjectAtBestGarrisonPoint( source, victim, nullptr );

	if ( weapon->isWithinAttackRange( source, victim ) )
		return TRUE;

	existingIndex = getObjectGarrisonPointIndex( source );
	if ( existingIndex != GARRISON_INDEX_INVALID )
		removeObjectFromGarrisonPoint( source, existingIndex );
	return FALSE;
}

Bool RA3GarrisonContain::attemptBestFirePointPosition( Object *source, Weapon *weapon, const Coord3D *targetPos )
{
	if ( !source || !targetPos || !weapon )
		return FALSE;

	Int existingIndex = getObjectGarrisonPointIndex( source );
	if ( existingIndex != GARRISON_INDEX_INVALID )
		removeObjectFromGarrisonPoint( source, existingIndex );

	putObjectAtBestGarrisonPoint( source, nullptr, targetPos );

	if ( weapon->isWithinAttackRange( source, targetPos ) )
		return TRUE;

	existingIndex = getObjectGarrisonPointIndex( source );
	if ( existingIndex != GARRISON_INDEX_INVALID )
		removeObjectFromGarrisonPoint( source, existingIndex );
	return FALSE;
}

void RA3GarrisonContain::putObjectAtBestGarrisonPoint( Object *obj, Object *target, const Coord3D *targetPos )
{
	if ( obj == nullptr || ( target == nullptr && targetPos == nullptr ) )
		return;

	if ( target != nullptr )
		targetPos = target->getPosition();

	if ( getObjectGarrisonPointIndex( obj ) != GARRISON_INDEX_INVALID )
		return;

	Int conditionIndex = findConditionIndex();
	Int placeIndex = findClosestFreeGarrisonPointIndex( conditionIndex, targetPos );
	putObjectAtGarrisonPoint( obj, target ? target->getID() : INVALID_ID, conditionIndex, placeIndex );
}

void RA3GarrisonContain::removeObjectFromGarrisonPoint( Object *obj, Int index )
{
	if ( !isEnclosingContainerFor( obj ) || obj == nullptr )
		return;

	Int removeIndex = index;
	if ( removeIndex == SEARCH_FOR_REMOVE )
	{
		for ( Int i = 0; i < MAX_GARRISON_POINTS; ++i )
		{
			if ( m_garrisonPointData[i].object == obj )
			{
				removeIndex = i;
				break;
			}
		}
	}

	if ( removeIndex < 0 || removeIndex >= MAX_GARRISON_POINTS )
		return;

	m_garrisonPointData[removeIndex].object = nullptr;
	m_garrisonPointData[removeIndex].targetID = INVALID_ID;
	m_garrisonPointData[removeIndex].placeFrame = 0;
	m_garrisonPointData[removeIndex].lastEffectFrame = 0;
	--m_garrisonPointsInUse;

	if ( m_garrisonPointData[removeIndex].effect )
		TheGameClient->destroyDrawable( m_garrisonPointData[removeIndex].effect );
	m_garrisonPointData[removeIndex].effect = nullptr;

	obj->setPosition( getObject()->getPosition() );
}

RA3GarrisonContain::RA3GarrisonContain( Thing *thing, const ModuleData *moduleData ) :
	RA3OpenContain( thing, moduleData )
{
	m_originalTeam = nullptr;
	m_hideGarrisonedStateFromNonallies = FALSE;
	m_garrisonPointsInUse = 0;
	m_garrisonPointsInitialized = FALSE;
	m_stationGarrisonPointsInitialized = FALSE;

	for ( Int i = 0; i < MAX_GARRISON_POINTS; i++ )
	{
		m_garrisonPointData[i].object = nullptr;
		m_garrisonPointData[i].targetID = INVALID_ID;
		m_garrisonPointData[i].placeFrame = 0;
		m_garrisonPointData[i].lastEffectFrame = 0;
		m_garrisonPointData[i].effect = nullptr;

		for ( Int j = 0; j < MAX_GARRISON_POINT_CONDITIONS; ++j )
			m_garrisonPoint[j][i].zero();
	}

	m_rallyValid = FALSE;
	m_exitRallyPoint.zero();
	m_evacDisposition = EVAC_BURST_FROM_CENTER;
	m_stationPointList.clear();
}

RA3GarrisonContain::~RA3GarrisonContain()
{
}

Bool RA3GarrisonContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if ( RA3OpenContain::isValidContainerFor( obj, checkCapacity ) == false )
		return false;

	if ( getObject()->getBodyModule()->getHealth() <= 0.0f )
		return false;

	if ( getObject()->getBodyModule()->getDamageState() == BODY_REALLYDAMAGED &&
		!getObject()->isKindOf( KINDOF_GARRISONABLE_UNTIL_DESTROYED ) )
		return false;

	if ( obj && !obj->isKindOf( KINDOF_NO_GARRISON ) )
	{
		if ( checkCapacity )
		{
			Int garrisonMax = getContainMax();
			Int containCount = getContainCount();
			return ( containCount < garrisonMax );
		}
		return true;
	}
	return false;
}

void RA3GarrisonContain::removeInvalidObjectsFromGarrisonPoints()
{
	if ( m_garrisonPointsInUse == 0 )
		return;

	for ( Int i = 0; i < MAX_GARRISON_POINTS; ++i )
	{
		Object *obj = m_garrisonPointData[i].object;
		if ( obj )
		{
			AIUpdateInterface *ai = obj->getAIUpdateInterface();
			Bool targetIsValid = true;
			Object *goalObject = ai ? ai->getGoalObject() : nullptr;
			if ( goalObject )
			{
				Weapon *weapon = obj->getCurrentWeapon();
				if ( !weapon || !weapon->isWithinAttackRange( obj, goalObject ) )
					targetIsValid = false;
			}

			if ( !obj->testStatus( OBJECT_STATUS_IS_ATTACKING ) || !targetIsValid )
				removeObjectFromGarrisonPoint( obj, i );
		}
	}
}

void RA3GarrisonContain::addValidObjectsToGarrisonPoints()
{
	const ContainedItemsList &containList = getContainList();
	if ( containList.empty() )
		return;

	for ( ContainedItemsList::const_iterator it = containList.begin(); it != containList.end(); ++it )
	{
		Object *obj = *it;
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if ( ai )
		{
			Object *victim = ai->getCurrentVictim();
			const Coord3D *victimPos = ai->getCurrentVictimPos();
			if ( victim )
				putObjectAtBestGarrisonPoint( obj, victim, nullptr );
			else if ( victimPos )
				putObjectAtBestGarrisonPoint( obj, nullptr, victimPos );
		}
	}
}

void RA3GarrisonContain::trackTargets()
{
	if ( !isEnclosingContainerFor( nullptr ) )
		return;

	Int conditionIndex = findConditionIndex();
	const ContainedItemsList &containList = getContainList();

	for ( ContainedItemsList::const_iterator it = containList.begin(); it != containList.end(); ++it )
	{
		Object *obj = *it;
		Int ourIndex = getObjectGarrisonPointIndex( obj );
		if ( ourIndex != GARRISON_INDEX_INVALID )
		{
			AIUpdateInterface *ai = obj->getAIUpdateInterface();
			if ( ai )
			{
				Object *victim = ai->getCurrentVictim();
				const Coord3D *victimPos = ai->getCurrentVictimPos();
				if ( victim || victimPos )
				{
					if ( victim )
						victimPos = victim->getPosition();
					const Coord3D *ourPos = obj->getPosition();

					Int newIndex = findClosestFreeGarrisonPointIndex( conditionIndex, victimPos );
					if ( newIndex != GARRISON_INDEX_INVALID )
					{
						Real currentDistSq = ra3GarrisonDistSqr( *victimPos, *ourPos );
						Real newDistSq = ra3GarrisonDistSqr( *victimPos, m_garrisonPoint[conditionIndex][newIndex] );
						if ( newDistSq < currentDistSq )
						{
							removeObjectFromGarrisonPoint( obj, ourIndex );
							putObjectAtGarrisonPoint( obj, victim ? victim->getID() : INVALID_ID, conditionIndex, newIndex );
						}
					}

					if ( m_garrisonPointData[ourIndex].effect )
					{
						Coord2D v;
						v.x = victimPos->x - ourPos->x;
						v.y = victimPos->y - ourPos->y;
						m_garrisonPointData[ourIndex].effect->setOrientation( v.toAngle() );
					}
				}
			}
		}
	}
}

void RA3GarrisonContain::redeployOccupants()
{
	GarrisonPointData garrisonPointDataCopy[MAX_GARRISON_POINTS];
	for ( Int i = 0; i < MAX_GARRISON_POINTS; ++i )
		garrisonPointDataCopy[i] = m_garrisonPointData[i];

	m_stationGarrisonPointsInitialized = FALSE;
	matchObjectsToGarrisonPoints();

	for ( Int i = 0; i < MAX_GARRISON_POINTS; ++i )
	{
		if ( garrisonPointDataCopy[i].object )
		{
			Int index = getObjectGarrisonPointIndex( garrisonPointDataCopy[i].object );
			if ( index != GARRISON_INDEX_INVALID )
				m_garrisonPointData[index].placeFrame = garrisonPointDataCopy[i].placeFrame;
		}
	}
}

void RA3GarrisonContain::updateEffects()
{
	UnsignedInt currentFrame = TheGameLogic->getFrame();
	const ContainedItemsList &containList = getContainList();

	for ( ContainedItemsList::const_iterator it = containList.begin(); it != containList.end(); ++it )
	{
		Object *obj = *it;
		if ( obj->getLastShotFiredFrame() == currentFrame - 1 )
		{
			Int garrisonIndex = getObjectGarrisonPointIndex( obj );
			if ( garrisonIndex != GARRISON_INDEX_INVALID )
			{
				Drawable *effect = m_garrisonPointData[garrisonIndex].effect;
				if ( effect )
				{
					const Weapon *passengerWeapon = obj->getCurrentWeapon();
					if ( passengerWeapon && passengerWeapon->getDamageType() != DAMAGE_POISON )
					{
						effect->setModelConditionState( MODELCONDITION_FIRING_A );
						m_garrisonPointData[garrisonIndex].lastEffectFrame = currentFrame;
					}
				}
			}
		}
	}

	for ( Int i = 0; i < MAX_GARRISON_POINTS; ++i )
	{
		if ( m_garrisonPointData[i].effect &&
			m_garrisonPointData[i].lastEffectFrame != 0 &&
			currentFrame - m_garrisonPointData[i].lastEffectFrame > RA3_MUZZLE_FLASH_LIFETIME )
		{
			m_garrisonPointData[i].effect->clearModelConditionState( MODELCONDITION_FIRING_A );
			m_garrisonPointData[i].lastEffectFrame = 0;
		}
	}
}

UpdateSleepTime RA3GarrisonContain::update()
{
	const RA3GarrisonContainModuleData *modData = getRA3GarrisonContainModuleData();

	RA3OpenContain::update();

	const ContainedItemsList &containList = getContainList();
	for ( ContainedItemsList::const_iterator it = containList.begin(); it != containList.end(); )
	{
		Object *contained = *it;
		++it;
		if ( contained->isEffectivelyDead() )
		{
			removeFromContain( contained );
			contained->setSafeOcclusionFrame( TheGameLogic->getFrame() + ( LOGICFRAMES_PER_SECOND * 1000 ) );
		}
	}

	matchObjectsToGarrisonPoints();
	healObjects();

	if ( modData->m_mobileGarrison && ( getObject()->isMobile() == TRUE ) )
		moveObjectsWithMe();

	return UPDATE_SLEEP_NONE;
}

void RA3GarrisonContain::matchObjectsToGarrisonPoints()
{
	if ( isEnclosingContainerFor( nullptr ) == FALSE )
	{
		positionObjectsAtStationGarrisonPoints();
	}
	else
	{
		removeInvalidObjectsFromGarrisonPoints();
		addValidObjectsToGarrisonPoints();
		updateEffects();
		trackTargets();
	}
}

void RA3GarrisonContain::positionObjectsAtStationGarrisonPoints()
{
	if ( !m_stationGarrisonPointsInitialized )
		loadStationGarrisonPoints();

	const ContainedItemsList &containList = getContainList();
	for ( ContainedItemsList::const_iterator it = containList.begin(); it != containList.end(); ++it )
	{
		Object *contained = *it;
		Bool foundHisSpot = FALSE;
		for ( std::vector<StationPointData>::const_iterator pt = m_stationPointList.begin(); pt != m_stationPointList.end(); ++pt )
		{
			if ( pt->occupantID == contained->getID() )
			{
				contained->setPosition( &pt->position );
				foundHisSpot = TRUE;
				break;
			}
		}
		if ( !foundHisSpot )
			pickAStationForMe( contained );
	}
}

Bool RA3GarrisonContain::pickAStationForMe( const Object *obj )
{
	for ( std::vector<StationPointData>::iterator pt = m_stationPointList.begin(); pt != m_stationPointList.end(); ++pt )
	{
		if ( pt->occupantID == INVALID_ID )
		{
			pt->occupantID = obj->getID();
			return TRUE;
		}
	}
	return FALSE;
}

void RA3GarrisonContain::removeObjectFromStationPoint( const Object *obj )
{
	if ( obj == nullptr )
		return;

	for ( std::vector<StationPointData>::iterator pt = m_stationPointList.begin(); pt != m_stationPointList.end(); ++pt )
	{
		if ( pt->occupantID == obj->getID() )
		{
			pt->occupantID = INVALID_ID;
			return;
		}
	}
}

void RA3GarrisonContain::onDamage( DamageInfo * /*info*/ )
{
}

void RA3GarrisonContain::healObjects()
{
	const RA3GarrisonContainModuleData *modData = getRA3GarrisonContainModuleData();
	if ( !modData->m_doIHealObjects )
		return;

	const ContainedItemsList &containList = getContainList();
	for ( ContainedItemsList::const_iterator it = containList.begin(); it != containList.end(); ++it )
		healSingleObject( *it, modData->m_framesForFullHeal );
}

void RA3GarrisonContain::healSingleObject( Object *obj, Real framesForFullHeal )
{
	DamageInfo healInfo;
	healInfo.in.m_damageType = DAMAGE_HEALING;
	healInfo.in.m_deathType = DEATH_NONE;

	BodyModuleInterface *body = obj->getBodyModule();
	if ( TheGameLogic->getFrame() - obj->getContainedByFrame() >= framesForFullHeal )
		healInfo.in.m_amount = body->getMaxHealth();
	else
		healInfo.in.m_amount = body->getMaxHealth() / framesForFullHeal;

	body->attemptHealing( &healInfo );
}

const Player *RA3GarrisonContain::getApparentControllingPlayer( const Player *observingPlayer ) const
{
	const Player *myPlayer = getObject()->getControllingPlayer();

	if ( m_hideGarrisonedStateFromNonallies && m_originalTeam && myPlayer && observingPlayer )
	{
		Relationship r = myPlayer->getRelationship( observingPlayer->getDefaultTeam() );
		if ( r != ALLIES )
			return m_originalTeam->getControllingPlayer();
	}
	return myPlayer;
}

void RA3GarrisonContain::recalcApparentControllingPlayer()
{
	if ( m_originalTeam == nullptr )
		m_originalTeam = getObject()->getTeam();

	if ( getObject()->getTeam() == nullptr )
		m_originalTeam = nullptr;

	if ( getContainCount() > 0 )
	{
		Object *rider = *getContainList().begin();
		Bool detected = rider->getStatusBits().test( OBJECT_STATUS_DETECTED );
		m_hideGarrisonedStateFromNonallies = ( !detected && ( getStealthUnitsContained() == getContainCount() ) );

		Player *controller = rider->getControllingPlayer();
		Team *team = controller ? controller->getDefaultTeam() : nullptr;
		const Player *original = m_originalTeam ? m_originalTeam->getControllingPlayer() : nullptr;
		if ( original && original->isPlayableSide() )
			team = nullptr;
		if ( team )
			getObject()->setTeam( team );
	}
	else
	{
		getObject()->setTeam( m_originalTeam );
		m_hideGarrisonedStateFromNonallies = false;
	}

	Drawable *draw = getObject()->getDrawable();
	if ( draw )
	{
		Bool setModelGarrisoned = FALSE;
		if ( getContainCount() > 0 )
		{
			Object *occupant = *getContainList().begin();
			Bool detected = occupant->getStatusBits().test( OBJECT_STATUS_DETECTED );
			if ( detected || ( getApparentControllingPlayer( ThePlayerList->getLocalPlayer() ) == getObject()->getControllingPlayer() ) )
				setModelGarrisoned = TRUE;
		}

		if ( setModelGarrisoned )
			draw->setModelConditionState( MODELCONDITION_GARRISONED );
		else
			draw->clearModelConditionState( MODELCONDITION_GARRISONED );

		const Player *original = m_originalTeam ? m_originalTeam->getControllingPlayer() : nullptr;
		if ( !( original && original->isPlayableSide() ) )
		{
			ModelConditionFlags sides, side;
			sides.set( MODELCONDITION_USER_1 );
			sides.set( MODELCONDITION_USER_2 );
			sides.set( MODELCONDITION_USER_3 );
			if ( setModelGarrisoned )
			{
				const Player *p = getContainList().front()->getControllingPlayer();
				const AsciiString s = p ? p->getSide() : AsciiString::TheEmptyString;
				if ( s == "Allies" )
					side.set( MODELCONDITION_USER_1 );
				else if ( s == "Soviet" )
					side.set( MODELCONDITION_USER_2 );
				else if ( s == "Japan" )
					side.set( MODELCONDITION_USER_3 );
			}
			draw->clearAndSetModelConditionFlags( sides, side );
		}

		const Player *controller = getApparentControllingPlayer( ThePlayerList->getLocalPlayer() );
		if ( controller )
		{
			if ( TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT )
				draw->setIndicatorColor( controller->getPlayerNightColor() );
			else
				draw->setIndicatorColor( controller->getPlayerColor() );
		}

		if ( getContainCount() > 0 )
		{
			if ( isEnclosingContainerFor( nullptr ) )
			{
				if ( m_garrisonPointsInitialized == FALSE )
					loadGarrisonPoints();
			}
			else if ( m_stationGarrisonPointsInitialized == FALSE )
			{
				loadStationGarrisonPoints();
			}
		}
	}
}

void RA3GarrisonContain::loadGarrisonPoints()
{
	const RA3GarrisonContainModuleData *modData = getRA3GarrisonContainModuleData();
	Object *structure = getObject();

	for ( Int i = 0; i < MAX_GARRISON_POINT_CONDITIONS; ++i )
		for ( Int j = 0; j < MAX_GARRISON_POINTS; ++j )
			m_garrisonPoint[i][j] = *( structure->getPosition() );

	if ( Drawable *draw = structure->getDrawable() )
	{
		const ModelConditionFlags originalFlags = draw->getModelConditionFlags();
		ModelConditionFlags clearFlags;
		ModelConditionFlags setFlags;

		clearFlags.clear();
		setFlags.clear();
		clearFlags.set( MODELCONDITION_REALLY_DAMAGED );
		clearFlags.set( MODELCONDITION_RUBBLE );
		clearFlags.set( MODELCONDITION_SPECIAL_DAMAGED );
		clearFlags.set( MODELCONDITION_DAMAGED );
		setFlags.set( MODELCONDITION_GARRISONED );
		structure->clearAndSetModelConditionFlags( clearFlags, setFlags );
		structure->getMultiLogicalBonePosition( modData->m_firePointBone.str(), MAX_GARRISON_POINTS, m_garrisonPoint[GARRISON_POINT_PRISTINE], nullptr );

		clearFlags.clear();
		setFlags.clear();
		clearFlags.set( MODELCONDITION_REALLY_DAMAGED );
		clearFlags.set( MODELCONDITION_RUBBLE );
		clearFlags.set( MODELCONDITION_SPECIAL_DAMAGED );
		setFlags.set( MODELCONDITION_DAMAGED );
		structure->clearAndSetModelConditionFlags( clearFlags, setFlags );
		structure->getMultiLogicalBonePosition( modData->m_firePointBone.str(), MAX_GARRISON_POINTS, m_garrisonPoint[GARRISON_POINT_DAMAGED], nullptr );

		clearFlags.clear();
		setFlags.clear();
		clearFlags.set( MODELCONDITION_RUBBLE );
		clearFlags.set( MODELCONDITION_SPECIAL_DAMAGED );
		clearFlags.set( MODELCONDITION_DAMAGED );
		setFlags.set( MODELCONDITION_REALLY_DAMAGED );
		structure->clearAndSetModelConditionFlags( clearFlags, setFlags );
		structure->getMultiLogicalBonePosition( modData->m_firePointBone.str(), MAX_GARRISON_POINTS, m_garrisonPoint[GARRISON_POINT_REALLY_DAMAGED], nullptr );

		draw->replaceModelConditionFlags( originalFlags );
	}

	m_garrisonPointsInitialized = TRUE;
}

void RA3GarrisonContain::validateRallyPoint()
{
	if ( m_rallyValid == TRUE )
	{
		Coord3D result;
		FindPositionOptions options;
		options.flags = FPF_IGNORE_ALLY_OR_NEUTRAL_UNITS;
		options.minRadius = 0.0f;
		options.maxRadius = 0.0f;
		options.ignoreObject = getObject();
		options.relationshipObject = getObject();
		if ( ThePartitionManager->findPositionAround( &m_exitRallyPoint, &options, &result ) == FALSE )
			m_rallyValid = FALSE;
	}

	if ( m_rallyValid == FALSE )
	{
		FindPositionOptions options;
		options.flags = FPF_IGNORE_ALLY_OR_NEUTRAL_UNITS;
		options.minRadius = getObject()->getGeometryInfo().getBoundingCircleRadius();
		options.maxRadius = options.minRadius * 1.8f;
		options.ignoreObject = getObject();
		options.relationshipObject = getObject();
		m_rallyValid = ThePartitionManager->findPositionAround( getObject()->getPosition(), &options, &m_exitRallyPoint );
	}
}

void RA3GarrisonContain::onSelling()
{
	removeAllContained( FALSE );
	RA3OpenContain::onSelling();
}

void RA3GarrisonContain::removeAllContained( Bool exposeStealthUnits )
{
	if ( getContainCount() > 0 )
		validateRallyPoint();

	RA3OpenContain::removeAllContained( exposeStealthUnits );
	recalcApparentControllingPlayer();
}

void RA3GarrisonContain::exitObjectViaDoor( Object *exitObj, ExitDoorType /*exitDoor*/ )
{
	removeFromContain( exitObj );

	Coord3D startPosition = *getObject()->getPosition();
	Coord3D endPosition;
	Real exitAngle = getObject()->getOrientation();

	AIUpdateInterface *ai = exitObj->getAI();
	if ( ai && ai->hasCurLocomotor() )
	{
		// (7675D0, E1: 68B0B0 for its current locomotor; the building's +288, its bounding circle's radius, behind and in front)
		const Bool byMover = RA3Pathfinder::ra3ExitTerrainOn();
		const LocomotorSurfaceTypeMask legalSurf = ai->getCurLocomotorLegalSurfaces();
		auto mayStand = [&]( const Coord3D &at ) -> Bool
		{
			return byMover ? RA3Pathfinder::get()->ra3MoverMayBeOver( LAYER_GROUND, exitObj, at )
				: TheAI->pathfinder()->validMovementTerrain( LAYER_GROUND, legalSurf, &at );
		};
		if ( !mayStand( startPosition ) )
		{
			Real offset = byMover ? getObject()->getGeometryInfo().getBoundingCircleRadius() : getObject()->getGeometryInfo().getMajorRadius();
			startPosition.x -= offset * Cos( exitAngle );
			startPosition.y -= offset * Sin( exitAngle );
			if ( !mayStand( startPosition ) )
			{
				startPosition.x += 2 * offset * Cos( exitAngle );
				startPosition.y += 2 * offset * Sin( exitAngle );
				if ( !mayStand( startPosition ) )
					startPosition = *getObject()->getPosition();
			}
		}
	}

	if ( m_evacDisposition == EVAC_TO_LEFT || m_evacDisposition == EVAC_TO_RIGHT )
	{
		Real EVAC_SCALAR = ( m_evacDisposition == EVAC_TO_LEFT ? 1.0f : -1.0f );
		Real containerHalfLength = getObject()->getGeometryInfo().getMajorRadius();
		Real containerHalfWidth = getObject()->getGeometryInfo().getMinorRadius();

		Vector3 doorPosition;
		doorPosition.X = GameLogicRandomValueReal( -containerHalfLength / 4, containerHalfLength / 4 );
		doorPosition.Y = GameLogicRandomValueReal( containerHalfWidth / 2, containerHalfWidth * 2 ) * EVAC_SCALAR;
		doorPosition.Z = 0;

		Vector3 walkToPosition;
		walkToPosition.X = GameLogicRandomValueReal( -containerHalfLength, containerHalfLength );
		walkToPosition.Y = containerHalfWidth * 10 * EVAC_SCALAR;
		walkToPosition.Z = 0;

		const Matrix3D *mtx = getObject()->getTransformMatrix();
		mtx->Transform_Vector( *mtx, doorPosition, &doorPosition );
		startPosition.x = doorPosition.X;
		startPosition.y = doorPosition.Y;
		startPosition.z = doorPosition.Z;

		mtx->Transform_Vector( *mtx, walkToPosition, &walkToPosition );
		endPosition.x = walkToPosition.X;
		endPosition.y = walkToPosition.Y;
		endPosition.z = walkToPosition.Z;

		exitObj->setPosition( &startPosition );
		exitObj->setOrientation( exitAngle );
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
		if ( ai )
		{
			RA3Pathfinder::get()->adjustExitPoint( exitObj, ai->getPathfindLocoProps(), &endPosition );
			std::vector<Coord3D> exitPath;
			exitPath.push_back( endPosition );
			ai->aiFollowPath( &exitPath, getObject(), CMD_FROM_AI );
			TheAI->pathfinder()->updateGoal( exitObj, &endPosition, TheTerrainLogic->getLayerForDestination( &endPosition ) );
		}
	}
	else
	{
		if ( isEnclosingContainerFor( exitObj ) )
		{
			exitObj->setPosition( &startPosition );
			exitObj->setPositionZ( TheTerrainLogic->getGroundHeight( startPosition.x, startPosition.y ) );
		}
		exitObj->setOrientation( exitAngle );
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
		endPosition = startPosition;
		if ( ai )
		{
			RA3Pathfinder::get()->adjustExitPoint( exitObj, ai->getPathfindLocoProps(), &endPosition );
			std::vector<Coord3D> exitPath;
			exitPath.push_back( endPosition );
			ai->aiFollowPath( &exitPath, getObject(), CMD_FROM_AI );
			TheAI->pathfinder()->updateGoal( exitObj, &endPosition, TheTerrainLogic->getLayerForDestination( &endPosition ) );
		}
	}

	recalcApparentControllingPlayer();
}

void RA3GarrisonContain::onContaining( Object *obj, Bool wasSelected )
{
	RA3OpenContain::onContaining( obj, wasSelected );

	Object *structure = getObject();
	obj->setDisabled( DISABLED_HELD );
	RA3WeaponStatuses::setByEngine( obj, "INSIDE_GARRISON", TRUE );
	structure->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_CAN_ATTACK ) );
	obj->setWeaponBonusCondition( WEAPONBONUSCONDITION_GARRISONED );

	if ( isEnclosingContainerFor( obj ) )
		obj->setPosition( structure->getPosition() );

	obj->getControllingPlayer()->getAcademyStats()->recordBuildingGarrisoned();
	recalcApparentControllingPlayer();

	if ( Drawable *draw = obj->getDrawable() )
	{
		if ( draw->isSelected() )
			TheInGameUI->deselectDrawable( draw );
	}
}

void RA3GarrisonContain::onRemoving( Object *obj )
{
	RA3OpenContain::onRemoving( obj );

	if ( isEnclosingContainerFor( obj ) )
	{
		removeObjectFromGarrisonPoint( obj );
	}
	else
	{
		removeObjectFromStationPoint( obj );
		obj->setPositionZ( TheTerrainLogic->getGroundHeight( obj->getPosition()->x, obj->getPosition()->y ) );
	}

	obj->clearWeaponBonusCondition( WEAPONBONUSCONDITION_GARRISONED );
	obj->clearDisabled( DISABLED_HELD );
	RA3WeaponStatuses::setByEngine( obj, "INSIDE_GARRISON", FALSE );

	if ( getContainCount() == 0 )
	{
		if ( getObject()->getTeam() != nullptr )
		{
			getObject()->setTeam( m_originalTeam );
			m_originalTeam = nullptr;
		}
		getObject()->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_CAN_ATTACK ) );
		m_hideGarrisonedStateFromNonallies = false;
		if ( Drawable *draw = getObject()->getDrawable() )
			draw->clearModelConditionState( MODELCONDITION_GARRISONED );
	}
	else if ( getStealthUnitsContained() != getContainCount() )
	{
		m_hideGarrisonedStateFromNonallies = false;
	}

	obj->setSafeOcclusionFrame( TheGameLogic->getFrame() + obj->getTemplate()->getOcclusionDelay() );
	recalcApparentControllingPlayer();
}

Bool RA3GarrisonContain::isPassengerAllowedToFire( ObjectID /*id*/ ) const
{
	const Object *self = getObject();
	if ( self && self->isDisabledByType( DISABLED_SUBDUED ) && !RA3ObjectExtension::freezeTypeOn() )
		return FALSE;
	if ( getRA3GarrisonContainModuleData()->m_passengersHoldFire )
		return FALSE;
	return TRUE;
}

void RA3GarrisonContain::moveObjectsWithMe()
{
	if ( !getRA3GarrisonContainModuleData()->m_mobileGarrison )
		return;

	const ContainedItemsList &containList = getContainList();
	for ( ContainedItemsList::const_iterator it = containList.begin(); it != containList.end(); ++it )
		( *it )->setPosition( getObject()->getPosition() );
}

void RA3GarrisonContain::onBodyDamageStateChange( const DamageInfo *, BodyDamageType, BodyDamageType newState )
{
	if ( newState == BODY_REALLYDAMAGED && !getObject()->isKindOf( KINDOF_GARRISONABLE_UNTIL_DESTROYED ) )
	{
		if ( getContainCount() > 0 )
			orderAllPassengersToExit( CMD_FROM_AI, FALSE );
	}
}

void RA3GarrisonContain::onObjectCreated()
{
	const RA3GarrisonContainModuleData *self = getRA3GarrisonContainModuleData();
	Int count = self->m_initialRoster.count;
	const ThingTemplate *rosterTemplate = count > 0 ? TheThingFactory->findTemplate( self->m_initialRoster.templateName ) : nullptr;
	Object *object = getObject();
	if ( !rosterTemplate )
		return;

	for ( int i = 0; i < count; i++ )
	{
		Object *payload = TheThingFactory->newObject( rosterTemplate, object->getControllingPlayer()->getDefaultTeam() );
		if ( object->getContain() && object->getContain()->isValidContainerFor( payload, true ) )
			object->getContain()->addToContain( payload );
	}
}

void RA3GarrisonContain::crc( Xfer *xfer )
{
	RA3OpenContain::crc( xfer );
}

void RA3GarrisonContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	RA3OpenContain::xfer( xfer );

	TeamID teamID = m_originalTeam ? m_originalTeam->getID() : TEAM_ID_INVALID;
	xfer->xferUser( &teamID, sizeof( TeamID ) );
	if ( xfer->getXferMode() == XFER_LOAD )
		m_originalTeam = ( teamID != TEAM_ID_INVALID ) ? TheTeamFactory->findTeamByID( teamID ) : nullptr;

	xfer->xferBool( &m_hideGarrisonedStateFromNonallies );

	UnsignedShort pointDataCount = MAX_GARRISON_POINTS;
	xfer->xferUnsignedShort( &pointDataCount );
	for ( Int i = 0; i < pointDataCount; ++i )
	{
		if ( xfer->getXferMode() == XFER_SAVE )
		{
			Object *obj = m_garrisonPointData[i].object;
			ObjectID objectID = obj ? obj->getID() : INVALID_ID;
			xfer->xferObjectID( &objectID );
			xfer->xferObjectID( &m_garrisonPointData[i].targetID );
			xfer->xferUnsignedInt( &m_garrisonPointData[i].placeFrame );
			xfer->xferUnsignedInt( &m_garrisonPointData[i].lastEffectFrame );
			Drawable *draw = m_garrisonPointData[i].effect;
			DrawableID drawableID = draw ? draw->getID() : INVALID_DRAWABLE_ID;
			xfer->xferDrawableID( &drawableID );
		}
		else
		{
			ObjectID objectID;
			ObjectID targetID;
			UnsignedInt placeFrame;
			UnsignedInt lastEffectFrame;
			DrawableID drawableID;
			xfer->xferObjectID( &objectID );
			xfer->xferObjectID( &targetID );
			xfer->xferUnsignedInt( &placeFrame );
			xfer->xferUnsignedInt( &lastEffectFrame );
			xfer->xferDrawableID( &drawableID );
			if ( i < MAX_GARRISON_POINTS )
			{
				m_garrisonPointData[i].objectID = objectID;
				m_garrisonPointData[i].targetID = targetID;
				m_garrisonPointData[i].placeFrame = placeFrame;
				m_garrisonPointData[i].lastEffectFrame = lastEffectFrame;
				m_garrisonPointData[i].effectID = drawableID;
			}
		}
	}

	xfer->xferInt( &m_garrisonPointsInUse );
	xfer->xferUser( m_garrisonPoint, sizeof( Coord3D ) * MAX_GARRISON_POINT_CONDITIONS * MAX_GARRISON_POINTS );
	xfer->xferBool( &m_garrisonPointsInitialized );
	xfer->xferBool( &m_rallyValid );
	xfer->xferCoord3D( &m_exitRallyPoint );
}

void RA3GarrisonContain::loadPostProcess()
{
	RA3OpenContain::loadPostProcess();

	for ( Int i = 0; i < MAX_GARRISON_POINTS; i++ )
	{
		m_garrisonPointData[i].object = ( m_garrisonPointData[i].objectID != INVALID_ID )
			? TheGameLogic->findObjectByID( m_garrisonPointData[i].objectID )
			: nullptr;
		m_garrisonPointData[i].effect = ( m_garrisonPointData[i].effectID != INVALID_ID )
			? TheGameClient->findDrawableByID( m_garrisonPointData[i].effectID )
			: nullptr;
	}
}

void RA3GarrisonContain::loadStationGarrisonPoints()
{
	const RA3GarrisonContainModuleData *modData = getRA3GarrisonContainModuleData();
	Object *structure = getObject();

	if ( Drawable *draw = structure->getDrawable() )
	{
		const ModelConditionFlags originalFlags = draw->getModelConditionFlags();
		ModelConditionFlags clearFlags;
		ModelConditionFlags setFlags;
		clearFlags.set( MODELCONDITION_REALLY_DAMAGED );
		clearFlags.set( MODELCONDITION_RUBBLE );
		clearFlags.set( MODELCONDITION_SPECIAL_DAMAGED );
		clearFlags.set( MODELCONDITION_DAMAGED );
		setFlags.set( MODELCONDITION_GARRISONED );
		structure->clearAndSetModelConditionFlags( clearFlags, setFlags );

		Coord3D tempBuffer[MAX_GARRISON_POINTS];
		for ( int t = 0; t < MAX_GARRISON_POINTS; ++t )
			tempBuffer[t] = *( structure->getPosition() );

		Int count = structure->getMultiLogicalBonePosition( "STATION", modData->m_containMax, tempBuffer, nullptr );
		m_stationPointList.clear();
		for ( int t = 0; t < count; ++t )
		{
			StationPointData spd;
			spd.position = tempBuffer[t];
			spd.occupantID = INVALID_ID;
			m_stationPointList.push_back( spd );
		}
		draw->replaceModelConditionFlags( originalFlags );
	}

	m_stationGarrisonPointsInitialized = TRUE;
}
