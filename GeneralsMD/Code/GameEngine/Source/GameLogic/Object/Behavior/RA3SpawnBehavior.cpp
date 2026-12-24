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
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/AIUpdate.h"
#include "Common/LogicSwitch.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3SpawnBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "Common/SageAssetManager.h"
#include "Common/GlobalData.h"
#include <cstdio>
#include <cstdlib>
#include "GameLogic/Module/BodyModule.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Scripts.h"

#define RA3_NONE_SPAWNED_YET (0xffffffff)
#define RA3_SPAWN_DELAY_MIN_FRAMES (16)

//-------------------------------------------------------------------------------------------------
RA3SpawnBehavior::RA3SpawnBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	const RA3SpawnBehaviorModuleData *md = getRA3SpawnBehaviorModuleData();

	m_templateNameIterator = md->m_spawnTemplateNameData.begin();
	m_spawnTemplate = ( m_templateNameIterator != md->m_spawnTemplateNameData.end() )
		? TheThingFactory->findTemplate( *m_templateNameIterator )
		: nullptr;

	m_framesToWait = 0;
	m_firstBatchCount = 0;
	if ( md->m_isOneShotData )
		m_oneShotCountdown = md->m_spawnNumberData;
	else
		m_oneShotCountdown = -1;

	m_active = TRUE;

	m_replacementTimes.clear();
	m_initialBurstCountdown = md->m_initialBurst;
	m_initialBurstTimesInited = FALSE;
	m_aggregateHealth = md->m_aggregateHealth;
	m_spawnCount = RA3_NONE_SPAWNED_YET;
	m_selfTaskingSpawnCount = 0;
}

//-------------------------------------------------------------------------------------------------
RA3SpawnBehavior::~RA3SpawnBehavior()
{
	m_replacementTimes.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::wakeOnUnpack( UnsignedInt now )
{
	if ( !getRA3SpawnBehaviorModuleData()->m_spawnOnUnpack || TheGameLogic->isLoadingSave() )		// (a saved game has them)
		return;
	m_framesToWait = 0;
	if ( !m_initialBurstTimesInited )
		return;
	m_framesToWait = SPAWN_UPDATE_RATE;
	if ( !shouldTryToSpawn() )
		return;
	for ( intListIterator it = m_replacementTimes.begin(); it != m_replacementTimes.end(); )
	{
		if ( now > (UnsignedInt)*it && createSpawn() )
			it = m_replacementTimes.erase( it );
		else
			++it;
	}
	if ( getRA3SpawnBehaviorModuleData()->m_isOneShotData && m_oneShotCountdown <= 0 )
		stopSpawning();
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::wakeLoadedFromMap( Object *obj, UnsignedInt now )
{
	if ( obj == nullptr || !RA3WeaponStatuses::isOn( obj, "LOADED_FROM_MAP" ) )
		return;
	for ( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
		if ( RA3SpawnBehavior *spawn = dynamic_cast<RA3SpawnBehavior *>( *m ) )
			spawn->wakeOnUnpack( now );
}

namespace
{
bool ra3SpawnLog()
{
	static const bool on = getenv( "GGC_RA3_SPAWN_LOG" ) && getenv( "GGC_RA3_SPAWN_LOG" )[0] == '1';
	return on;
}
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpawnBehavior::killOn()
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!( GGC_LOGIC_ENV( "GGC_RA3_SPAWN_KILL_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_SPAWN_KILL_OLD" )[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
DisabledMaskType RA3SpawnBehavior::getDisabledTypesToProcess() const
{
	if ( killOn() )
		return MAKE_DISABLED_MASK2( DISABLED_EMP, DISABLED_UNDERPOWERED );
	return DISABLEDMASK_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::slavesOf( const Object *obj, std::vector<ObjectID> &out )
{
	out.clear();
	if ( obj == nullptr )
		return;
	for ( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
		if ( RA3SpawnBehavior *spawn = dynamic_cast<RA3SpawnBehavior *>( *m ) )
		{
			out.assign( spawn->m_spawnIDs.begin(), spawn->m_spawnIDs.end() );
			return;
		}
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::killSlaves( const char *why )
{
	const std::vector<ObjectID> slaves( m_spawnIDs.begin(), m_spawnIDs.end() );
	Int killed = 0;
	for ( ObjectID id : slaves )
	{
		Object *s = TheGameLogic->findObjectByID( id );
		if ( s == nullptr || s->isEffectivelyDead() )
			continue;
		s->kill();
		++killed;
	}
	if ( killed > 0 && ra3SpawnLog() )
		fprintf( stderr, "[ra3spawn] frame %u %u %s kills its %d slaves (%s)\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
			getObject()->getTemplate()->getName().str(), (int)killed, why );
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::onCapture( Player *oldOwner, Player *newOwner )
{
	if ( !getRA3SpawnBehaviorModuleData()->m_killOnCaptured || oldOwner == newOwner || !killOn() )
		return;
	killSlaves( "captured" );
	m_active = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::onDelete()
{
	const RA3SpawnBehaviorModuleData *modData = getRA3SpawnBehaviorModuleData();

	if ( modData->m_spawnedRequireSpawner )
	{
		for ( objectIDListIterator it = m_spawnIDs.begin(); it != m_spawnIDs.end(); )
		{
			Object *obj = TheGameLogic->findObjectByID( *it );
			++it;
			if ( obj && obj->isEffectivelyDead() == FALSE )
				TheGameLogic->destroyObject( obj );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::onDie( const DamageInfo *damageInfo )
{
	const RA3SpawnBehaviorModuleData *modData = getRA3SpawnBehaviorModuleData();

	if ( modData->m_dieMuxData.isDieApplicable( getObject(), damageInfo ) == FALSE )
		return;

	for ( objectIDListIterator iter = m_spawnIDs.begin(); iter != m_spawnIDs.end(); iter++ )
	{
		Object *currentSpawn = TheGameLogic->findObjectByID( *iter );
		if ( currentSpawn )
		{
			for ( BehaviorModule **update = currentSpawn->getBehaviorModules(); *update; ++update )
			{
				SlavedUpdateInterface *sdu = ( *update )->getSlavedUpdateInterface();
				if ( sdu != nullptr )
				{
					sdu->onSlaverDie( damageInfo );
					break;
				}
			}
			currentSpawn->setProducer( nullptr );
		}
	}

	if ( modData->m_spawnedRequireSpawner )
	{
		for ( objectIDListIterator it = m_spawnIDs.begin(); it != m_spawnIDs.end(); )
		{
			Object *obj = TheGameLogic->findObjectByID( *it );
			++it;
			if ( obj && obj->isEffectivelyDead() == FALSE )
				obj->kill();
		}
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SpawnBehavior::update()
{
	if ( getRA3SpawnBehaviorModuleData()->m_killOnDisabled && killOn() &&
		( getObject()->isDisabledByType( DISABLED_EMP ) || getObject()->isDisabledByType( DISABLED_UNDERPOWERED ) ) )
	{
		killSlaves( "EMPed or underpowered" );
		return UPDATE_SLEEP_NONE;
	}
	const Bool rauStreamSlave = !( GGC_LOGIC_ENV( "GGC_RAU_COMPAT_OLD" ) && GGC_LOGIC_ENV( "GGC_RAU_COMPAT_OLD" )[0] == '1' ) &&
		!( GGC_LOGIC_ENV( "GGC_RAU_STREAM_SLAVE_OLD" ) && GGC_LOGIC_ENV( "GGC_RAU_STREAM_SLAVE_OLD" )[0] == '1' );
	if ( getRA3SpawnBehaviorModuleData()->m_killWhenInvalid && rauStreamSlave )
	{
		Bool statusValid = TRUE;
		for ( const AsciiString &st : getRA3SpawnBehaviorModuleData()->m_requiredStatus )
			if ( !RA3WeaponStatuses::isOn( getObject(), st.str() ) )
				statusValid = FALSE;
		for ( const AsciiString &st : getRA3SpawnBehaviorModuleData()->m_forbiddenStatus )
			if ( RA3WeaponStatuses::isOn( getObject(), st.str() ) )
				statusValid = FALSE;
		if ( !statusValid )
		{
			if ( !m_spawnIDs.empty() )
				killSlaves( "object status invalid" );
			return UPDATE_SLEEP_NONE;
		}
	}

	if ( m_aggregateHealth )
	{
		computeAggregateStates();
	}

	const RA3SpawnBehaviorModuleData *md = getRA3SpawnBehaviorModuleData();
	if ( !m_initialBurstTimesInited )
	{
		m_initialBurstTimesInited = TRUE;

		Bool runtimeProduced = getObject()->getProducerID() != INVALID_ID;
		Int now = TheGameLogic->getFrame();
		Int burstInitCount = m_initialBurstCountdown;
		for ( int listIndex = 0; listIndex < md->m_spawnNumberData; listIndex++ )
		{
			if ( md->m_initialBurst > 0 )
			{
				UnsignedInt birthFrame = now;
				if ( runtimeProduced && burstInitCount > 0 )
				{
					--burstInitCount;
					birthFrame += ( listIndex * RA3_SPAWN_DELAY_MIN_FRAMES );
				}
				m_replacementTimes.push_back( runtimeProduced );
			}
			else
			{
				m_replacementTimes.push_back( listIndex );
			}
		}
	}

	const Bool fastUnitSpawn = md->m_killWhenInvalid && rauStreamSlave;
	if ( !fastUnitSpawn && --m_framesToWait > 0 )
	{
		return UPDATE_SLEEP_NONE;
	}

	m_framesToWait = fastUnitSpawn ? 1 : SPAWN_UPDATE_RATE;

	if ( shouldTryToSpawn() )
	{
		intListIterator iterator = m_replacementTimes.begin();
		while ( iterator != m_replacementTimes.end() )
		{
			Int replacementTime = *iterator;
			UnsignedInt currentTime = TheGameLogic->getFrame();
			if ( fastUnitSpawn ? ( currentTime >= (UnsignedInt)replacementTime ) : ( currentTime > (UnsignedInt)replacementTime ) )
			{
				if ( createSpawn() )
					iterator = m_replacementTimes.erase( iterator );
				else
					iterator++;
			}
			else
				iterator++;
		}

		if ( md->m_isOneShotData && ( m_oneShotCountdown <= 0 ) )
			stopSpawning();
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpawnBehavior::maySpawnSelfTaskAI( Real maxSelfTaskersRatio )
{
	if ( m_spawnCount == 0 || maxSelfTaskersRatio == 0 )
		return FALSE;

	Object *obj = getObject();
	if ( !obj )
		return FALSE;
	AIUpdateInterface *ai = obj->getAI();
	if ( !ai )
		return FALSE;

	if ( ai->getLastCommandSource() != CMD_FROM_AI )
		return FALSE;

	Real curSelfTaskersRatio = (Real)m_selfTaskingSpawnCount / (Real)m_spawnCount;
	return ( curSelfTaskersRatio < maxSelfTaskersRatio );
}

//-------------------------------------------------------------------------------------------------
Object *RA3SpawnBehavior::getClosestSlave( const Coord3D *pos )
{
	Object *closest = nullptr;
	Real closestDistance;
	for ( objectIDListIterator it = m_spawnIDs.begin(); it != m_spawnIDs.end(); ++it )
	{
		Object *obj = TheGameLogic->findObjectByID( *it );
		if ( obj )
		{
			Real distance = ThePartitionManager->getDistanceSquared( obj, pos, FROM_CENTER_2D );
			if ( !closest || closestDistance > distance )
			{
				closest = obj;
				closestDistance = distance;
			}
		}
	}
	return closest;
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::orderSlavesToAttackTarget( Object *target, Int maxShotsToFire, CommandSourceType cmdSource )
{
	for ( objectIDListIterator it = m_spawnIDs.begin(); it != m_spawnIDs.end(); ++it )
	{
		Object *obj = TheGameLogic->findObjectByID( *it );
		if ( obj )
		{
			AIUpdateInterface *ai = obj->getAI();
			if ( ai )
				ai->aiForceAttackObject( target, maxShotsToFire, cmdSource );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::orderSlavesToAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	for ( objectIDListIterator it = m_spawnIDs.begin(); it != m_spawnIDs.end(); ++it )
	{
		Object *obj = TheGameLogic->findObjectByID( *it );
		if ( obj )
		{
			AIUpdateInterface *ai = obj->getAI();
			if ( ai )
				ai->aiAttackPosition( pos, maxShotsToFire, cmdSource );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::orderSlavesToGoIdle( CommandSourceType cmdSource )
{
	for ( objectIDListIterator it = m_spawnIDs.begin(); it != m_spawnIDs.end(); ++it )
	{
		Object *obj = TheGameLogic->findObjectByID( *it );
		if ( obj )
		{
			AIUpdateInterface *ai = obj->getAI();
			if ( ai )
				ai->aiIdle( cmdSource );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::orderSlavesDisabledUntil( DisabledType type, UnsignedInt frame )
{
	for ( objectIDListIterator it = m_spawnIDs.begin(); it != m_spawnIDs.end(); ++it )
	{
		Object *obj = TheGameLogic->findObjectByID( *it );
		if ( obj )
		{
			AIUpdateInterface *ai = obj->getAI();
			if ( ai )
				ai->aiIdle( CMD_FROM_AI );
			obj->setDisabledUntil( type, frame );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::orderSlavesToClearDisabled( DisabledType type )
{
	for ( objectIDListIterator it = m_spawnIDs.begin(); it != m_spawnIDs.end(); ++it )
	{
		Object *obj = TheGameLogic->findObjectByID( *it );
		if ( obj )
			obj->clearDisabled( type );
	}
}

//-------------------------------------------------------------------------------------------------
CanAttackResult RA3SpawnBehavior::getCanAnySlavesAttackSpecificTarget( AbleToAttackType attackType, const Object *target, CommandSourceType cmdSource )
{
	Bool invalidShot = FALSE;
	for ( objectIDListIterator it = m_spawnIDs.begin(); it != m_spawnIDs.end(); ++it )
	{
		Object *obj = TheGameLogic->findObjectByID( *it );
		if ( obj )
		{
			CanAttackResult result = obj->getAbleToAttackSpecificObject( attackType, target, cmdSource );
			switch ( result )
			{
				case ATTACKRESULT_POSSIBLE:
				case ATTACKRESULT_POSSIBLE_AFTER_MOVING:
					return result;
				case ATTACKRESULT_NOT_POSSIBLE:
					break;
				case ATTACKRESULT_INVALID_SHOT:
					invalidShot = TRUE;
					break;
				default:
					DEBUG_CRASH( ( "RA3SpawnBehavior::getCanAnySlavesAttackSpecificTarget encountered unhandled CanAttackResult of %d.", result ) );
					break;
			}
		}
	}
	if ( invalidShot )
		return ATTACKRESULT_INVALID_SHOT;
	return ATTACKRESULT_NOT_POSSIBLE;
}

//-------------------------------------------------------------------------------------------------
CanAttackResult RA3SpawnBehavior::getCanAnySlavesUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *victim, const Coord3D *pos, CommandSourceType cmdSource )
{
	Bool invalidShot = FALSE;
	for ( objectIDListIterator it = m_spawnIDs.begin(); it != m_spawnIDs.end(); ++it )
	{
		Object *obj = TheGameLogic->findObjectByID( *it );
		if ( obj )
		{
			CanAttackResult result = obj->getAbleToUseWeaponAgainstTarget( attackType, victim, pos, cmdSource );
			switch ( result )
			{
				case ATTACKRESULT_POSSIBLE:
				case ATTACKRESULT_POSSIBLE_AFTER_MOVING:
					return result;
				case ATTACKRESULT_NOT_POSSIBLE:
					break;
				case ATTACKRESULT_INVALID_SHOT:
					invalidShot = TRUE;
					break;
				default:
					DEBUG_CRASH( ( "RA3SpawnBehavior::getCanAnySlavesUseWeaponAgainstTarget encountered unhandled CanAttackResult of %d.", result ) );
					break;
			}
		}
	}
	if ( invalidShot )
		return ATTACKRESULT_INVALID_SHOT;
	return ATTACKRESULT_NOT_POSSIBLE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::giveSlavesStealthUpgrade( Bool grantStealth )
{
	for ( objectIDListIterator it = m_spawnIDs.begin(); it != m_spawnIDs.end(); ++it )
	{
		Object *obj = TheGameLogic->findObjectByID( *it );
		if ( obj )
			obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_CAN_STEALTH ), grantStealth );
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpawnBehavior::canAnySlavesAttack()
{
	for ( objectIDListIterator it = m_spawnIDs.begin(); it != m_spawnIDs.end(); ++it )
	{
		Object *obj = TheGameLogic->findObjectByID( *it );
		if ( obj && obj->isAbleToAttack() )
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
namespace
{
struct RA3OrphanData
{
	const ThingTemplate *m_matchTemplate = nullptr;
	Object *m_source = nullptr;
	Object *m_closest = nullptr;
	Real m_closestDistSq = 99999999.9f;
};

static void findClosestRA3Orphan( Object *obj, void *userData )
{
	RA3OrphanData *orphanData = static_cast<RA3OrphanData *>( userData );
	if ( obj->getTemplate()->isEquivalentTo( orphanData->m_matchTemplate ) == FALSE )
		return;
	if ( obj->getProducerID() != INVALID_ID )
		return;
	Real distSq = ThePartitionManager->getDistanceSquared( orphanData->m_source, obj, FROM_CENTER_2D );
	if ( distSq < orphanData->m_closestDistSq )
	{
		orphanData->m_closest = obj;
		orphanData->m_closestDistSq = distSq;
	}
}
}

Object *RA3SpawnBehavior::reclaimOrphanSpawn()
{
	Player *player = getObject()->getControllingPlayer();
	const RA3SpawnBehaviorModuleData *md = getRA3SpawnBehaviorModuleData();

	RA3OrphanData orphanData;
	AsciiString prevName;
	for ( std::vector<AsciiString>::const_iterator tempName = md->m_spawnTemplateNameData.begin();
		tempName != md->m_spawnTemplateNameData.end();
		++tempName )
	{
		if ( prevName.compare( *tempName ) )
			continue;
		orphanData.m_matchTemplate = TheThingFactory->findTemplate( *tempName );
		orphanData.m_source = getObject();
		orphanData.m_closest = nullptr;
		orphanData.m_closestDistSq = 99999999.9f;
		player->iterateObjects( findClosestRA3Orphan, &orphanData );
		prevName = *tempName;
	}

	return orphanData.m_closest;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpawnBehavior::createSpawn()
{
	Object *parent = getObject();
	const RA3SpawnBehaviorModuleData *md = getRA3SpawnBehaviorModuleData();
	if ( md->m_spawnTemplateNameData.empty() )
		return FALSE;

	ExitInterface *exitInterface = parent->getObjectExitInterface();
	ExitDoorType exitDoor = DOOR_NONE_NEEDED;
	if ( exitInterface == nullptr )
	{
		const Bool ra3AllowNoExit = TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!( GGC_LOGIC_ENV( "GGC_RA3_SPAWN_NOEXIT_INSIDE_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_SPAWN_NOEXIT_INSIDE_OLD" )[0] == '1' );
		if ( !ra3AllowNoExit && ( !TheGlobalData->m_ra3Only ||
			SageAssetManager::gameForEngineName( parent->getTemplate()->getName().str() ) != Sage::Game::Uprising ) )
		{
			DEBUG_ASSERTCRASH( exitInterface != nullptr, ( "Something cannot have RA3SpawnBehavior without an exit interface" ) );
			return FALSE;
		}
	}
	else
	{
		exitDoor = exitInterface->reserveDoorForExit( nullptr, nullptr );
		if ( exitDoor == DOOR_NONE_AVAILABLE )
			return FALSE;
	}

	Object *newSpawn = nullptr;
	Bool reclaimedOrphan = FALSE;
	if ( md->m_canReclaimOrphans && md->m_isOneShotData == FALSE )
	{
		newSpawn = reclaimOrphanSpawn();
		if ( newSpawn )
			reclaimedOrphan = TRUE;
	}

	if ( newSpawn == nullptr )
	{
		m_spawnTemplate = TheThingFactory->findTemplate( *m_templateNameIterator );
		newSpawn = TheThingFactory->newObject( m_spawnTemplate, parent->getTeam() );
		if ( newSpawn != nullptr )
		{
			if ( RA3ObjectExtension::purchasePriceOn() && md->m_setPurchasePrice && parent->getControllingPlayer() != nullptr )
				RA3ObjectExtension::setPurchasePrice(newSpawn, (Real)m_spawnTemplate->calcCostToBuild( parent->getControllingPlayer() ) );
			if ( TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
				!( GGC_LOGIC_ENV( "GGC_RA3_SPAWN_PRODUCE_FADE_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_SPAWN_PRODUCE_FADE_OLD" )[0] == '1' ) &&
				md->m_fadeInFrames > 0 )
			{
				if ( Drawable *dr = newSpawn->getDrawable() )
					dr->fadeIn( md->m_fadeInFrames );
			}
		}

		newSpawn->getControllingPlayer()->onUnitCreated( parent, newSpawn );

		++m_templateNameIterator;
		if ( m_templateNameIterator == md->m_spawnTemplateNameData.end() )
		{
			m_templateNameIterator = md->m_spawnTemplateNameData.begin();
		}
	}

	newSpawn->setProducer( parent );

	for ( BehaviorModule **update = newSpawn->getBehaviorModules(); *update; ++update )
	{
		SlavedUpdateInterface *sdu = ( *update )->getSlavedUpdateInterface();
		if ( sdu != nullptr )
		{
			sdu->onEnslave( parent );
			break;
		}
	}

	m_spawnIDs.push_back( newSpawn->getID() );
	if ( ra3SpawnLog() )
		fprintf( stderr, "[ra3spawn] frame %u %u %s makes %u %s for player %d\n", TheGameLogic->getFrame(), (unsigned)parent->getID(),
			parent->getTemplate()->getName().str(), (unsigned)newSpawn->getID(), newSpawn->getTemplate()->getName().str(),
			newSpawn->getControllingPlayer() ? (int)newSpawn->getControllingPlayer()->getPlayerIndex() : -1 );

	if ( reclaimedOrphan == FALSE )
	{
		if ( exitInterface == nullptr )
		{
			Coord3D at = *parent->getPosition();
			newSpawn->setPosition( &at );
			newSpawn->setOrientation( parent->getOrientation() );
		}
		else if ( md->m_exitByBudding )
		{
			Bool barracksExitSuccess = FALSE;
			if ( m_initialBurstCountdown > 0 )
			{
				Object *barracks = TheGameLogic->findObjectByID( parent->getProducerID() );
				if ( barracks && barracks->isKindOf( KINDOF_STRUCTURE ) )
				{
					ExitInterface *barracksExitInterface = barracks->getObjectExitInterface();
					if ( barracksExitInterface )
					{
						ExitDoorType barracksDoor = barracksExitInterface->reserveDoorForExit( nullptr, nullptr );
						barracksExitInterface->exitObjectViaDoor( newSpawn, barracksDoor );
						newSpawn->setProducer( parent );
						--m_initialBurstCountdown;
						barracksExitSuccess = TRUE;
					}
				}
			}

			if ( !barracksExitSuccess )
			{
				Object *budHost = nullptr;
				Real closest = 999999.9f;
				for ( objectIDListIterator iter = m_spawnIDs.begin(); iter != m_spawnIDs.end(); iter++ )
				{
					Object *curSpawn = TheGameLogic->findObjectByID( *iter );
					if ( curSpawn && curSpawn != newSpawn )
					{
						Real tapeMeasure = ThePartitionManager->getDistanceSquared( curSpawn, parent, FROM_CENTER_2D );
						if ( tapeMeasure < closest )
						{
							closest = tapeMeasure;
							budHost = curSpawn;
						}
					}
				}
				exitInterface->exitObjectByBudding( newSpawn, budHost );
			}
		}
		else
		{
			exitInterface->exitObjectViaDoor( newSpawn, exitDoor );
			if ( md->m_spawnInsideBuilding && RA3Pathfinder::ra3Rules4Game() &&
				!( GGC_LOGIC_ENV( "GGC_RA3_SPAWN_INSIDE_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_SPAWN_INSIDE_OLD" )[0] == '1' ) )
			{
				Coord3D at = *parent->getPosition();
				newSpawn->setPosition( &at );
				if ( TheGlobalData != nullptr && TheGlobalData->m_ra3Only &&
					!( GGC_LOGIC_ENV( "GGC_RA3_SPAWN_NOEXIT_INSIDE_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_SPAWN_NOEXIT_INSIDE_OLD" )[0] == '1' ) )
				{
					newSpawn->setOrientation( parent->getOrientation() );
				}
			}
		}
		RA3Scripts::notifyObjectReady( newSpawn );
	}
	else if ( exitInterface != nullptr )
	{
		exitInterface->unreserveDoorForExit( exitDoor );
	}

	if ( md->m_isOneShotData )
		m_oneShotCountdown--;

	if ( m_spawnCount == RA3_NONE_SPAWNED_YET )
		m_spawnCount = 1;
	else
		++m_spawnCount;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::onSpawnDeath( ObjectID deadSpawn, DamageInfo *damageInfo )
{
	objectIDListIterator it = std::find( m_spawnIDs.begin(), m_spawnIDs.end(), deadSpawn );
	if ( it == m_spawnIDs.end() )
		return;

	const RA3SpawnBehaviorModuleData *md = getRA3SpawnBehaviorModuleData();
	Int replacementTime = md->m_spawnReplaceDelayData + TheGameLogic->getFrame();
	m_replacementTimes.push_back( replacementTime );
	m_spawnIDs.erase( it );
	--m_spawnCount;

	if ( ( m_spawnCount == 0 ) && m_aggregateHealth )
	{
		Object *killer = TheGameLogic->findObjectByID( damageInfo->in.m_sourceID );
		if ( killer != nullptr )
			killer->scoreTheKill( getObject() );
		TheGameLogic->destroyObject( getObject() );
		return;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::stopSpawning()
{
	m_active = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::startSpawning()
{
	m_active = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::onDamage( DamageInfo *info )
{
	for ( objectIDListIterator iter = m_spawnIDs.begin(); iter != m_spawnIDs.end(); iter++ )
	{
		Object *currentSpawn = TheGameLogic->findObjectByID( *iter );
		if ( currentSpawn )
		{
			for ( BehaviorModule **update = currentSpawn->getBehaviorModules(); *update; ++update )
			{
				SlavedUpdateInterface *sdu = ( *update )->getSlavedUpdateInterface();
				if ( sdu != nullptr )
				{
					sdu->onSlaverDamage( info );
					break;
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpawnBehavior::shouldTryToSpawn()
{
	const RA3SpawnBehaviorModuleData *modData = getRA3SpawnBehaviorModuleData();

	if ( !m_active )
		return FALSE;
	if ( getObject()->getStatusBits().test( OBJECT_STATUS_RECONSTRUCTING ) && modData->m_isOneShotData )
	{
		stopSpawning();
		return FALSE;
	}
	if ( getObject()->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || getObject()->testStatus( OBJECT_STATUS_SOLD ) )
		return FALSE;
	if ( getObject()->isNeutralControlled() )
		return FALSE;
	for ( const AsciiString &st : modData->m_requiredStatus )
		if ( !RA3WeaponStatuses::isOn( getObject(), st.str() ) )
			return FALSE;
	for ( const AsciiString &st : modData->m_forbiddenStatus )
		if ( RA3WeaponStatuses::isOn( getObject(), st.str() ) )
			return FALSE;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::computeAggregateStates()
{
	if ( !m_aggregateHealth )
		return;

	Object *obj = getObject();
	const RA3SpawnBehaviorModuleData *md = getRA3SpawnBehaviorModuleData();

	Int spawnCount = 0;
	Int spawnCountMax = md->m_spawnNumberData;
	Coord3D avgSpawnPos;
	avgSpawnPos.set( 0, 0, 0 );
	Real acrHealth = 0.0f;
	Real avgHealthMax = 0.0f;

	RA3ExperienceTracker *expTracker = RA3ObjectExtension::experienceTracker(obj);
	VeterancyLevel vetLevel = expTracker ? expTracker->getVeterancyLevel() : LEVEL_REGULAR;

	Bool SomebodyIsSelected = FALSE;
	Bool SomebodyIsNotSelected = FALSE;

	Drawable *spawnDraw = nullptr;
	Object *currentSpawn = nullptr;

	m_selfTaskingSpawnCount = 0;

	for ( objectIDListIterator iter = m_spawnIDs.begin(); iter != m_spawnIDs.end(); iter++ )
	{
		currentSpawn = TheGameLogic->findObjectByID( *iter );
		if ( currentSpawn )
		{
			for ( BehaviorModule **update = currentSpawn->getBehaviorModules(); *update; ++update )
			{
				SlavedUpdateInterface *sdu = ( *update )->getSlavedUpdateInterface();
				if ( sdu != nullptr )
				{
					m_selfTaskingSpawnCount += ( sdu->isSelfTasking() );
					break;
				}
			}

			VeterancyLevel spawnVetLevel = currentSpawn->getVeterancyLevel();
			if ( spawnVetLevel > vetLevel && expTracker )
				expTracker->setVeterancyLevel( spawnVetLevel );
			else if ( spawnVetLevel < vetLevel && RA3ObjectExtension::experienceTracker(currentSpawn) )
				RA3ObjectExtension::experienceTracker(currentSpawn)->setVeterancyLevel( vetLevel );

			avgSpawnPos.add( *currentSpawn->getPosition() );

			BodyModuleInterface *body = currentSpawn->getBodyModule();
			acrHealth += body->getHealth();
			avgHealthMax += body->getMaxHealth();

			spawnDraw = currentSpawn->getDrawable();
			if ( spawnDraw->isSelected() )
				SomebodyIsSelected = TRUE;
			else
				SomebodyIsNotSelected = TRUE;

			spawnCount++;
		}
	}

	if ( SomebodyIsSelected && ( !obj->getDrawable()->isSelected() || SomebodyIsNotSelected ) )
	{
		GameMessage *teamMsg = TheMessageStream->appendMessage( GameMessage::MSG_CREATE_SELECTED_GROUP );
		teamMsg->appendBooleanArgument( FALSE );

		if ( SomebodyIsNotSelected )
		{
			for ( objectIDListIterator iter = m_spawnIDs.begin(); iter != m_spawnIDs.end(); iter++ )
			{
				currentSpawn = TheGameLogic->findObjectByID( *iter );
				if ( currentSpawn )
				{
					spawnDraw = currentSpawn->getDrawable();
					if ( !spawnDraw->isSelected() )
					{
						TheInGameUI->selectDrawable( spawnDraw );
						TheInGameUI->setDisplayedMaxWarning( FALSE );
						teamMsg->appendBooleanArgument( FALSE );
						teamMsg->appendObjectIDArgument( currentSpawn->getID() );
					}
				}
			}
		}
		if ( !obj->getDrawable()->isSelected() )
		{
			TheInGameUI->selectDrawable( obj->getDrawable() );
			TheInGameUI->setDisplayedMaxWarning( FALSE );
			teamMsg->appendBooleanArgument( FALSE );
			teamMsg->appendObjectIDArgument( obj->getID() );
		}
	}

	avgSpawnPos.scale( 1.0f / spawnCount );
	avgSpawnPos.sub( *obj->getPosition() );
	obj->setHealthBoxOffset( avgSpawnPos );

	if ( spawnCount )
	{
		avgHealthMax /= spawnCount;
		Real perfectTotalHealth = avgHealthMax * spawnCountMax;
		Real actualHealth = acrHealth / perfectTotalHealth;
		obj->getBodyModule()->setInitialHealth( 100.0f * actualHealth );
	}
	else
	{
		obj->getBodyModule()->setInitialHealth( 0 );
	}

	obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_MASKED ) );
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpawnBehavior::areAllSlavesStealthed() const
{
	for ( std::list<ObjectID>::const_iterator iter = m_spawnIDs.begin(); iter != m_spawnIDs.end(); iter++ )
	{
		Object *currentSpawn = TheGameLogic->findObjectByID( *iter );
		if ( currentSpawn )
		{
			const StealthUpdate *stealthUpdate = currentSpawn->getStealth();
			if ( !stealthUpdate || !stealthUpdate->allowedToStealth( currentSpawn ) )
				return FALSE;
		}
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::revealSlaves()
{
	for ( objectIDListIterator iter = m_spawnIDs.begin(); iter != m_spawnIDs.end(); iter++ )
	{
		Object *currentSpawn = TheGameLogic->findObjectByID( *iter );
		if ( currentSpawn )
		{
			StealthUpdate *stealthUpdate = currentSpawn->getStealth();
			if ( stealthUpdate )
				stealthUpdate->markAsDetected();
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::xfer( Xfer *xfer )
{
	AsciiString name;

#if RETAIL_COMPATIBLE_XFER_SAVE
	XferVersion currentVersion = 2;
#else
	XferVersion currentVersion = 3;
#endif
	if (xfer->getXferMode() != XFER_CRC)		// (Zero Hour reads none of Red Alert 3's saved games)
		currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	BehaviorModule::xfer( xfer );

	if ( version >= 2 )
		xfer->xferBool( &m_initialBurstTimesInited );

	if ( version >= 3 )
		xfer->xferUnsignedInt( &m_initialBurstCountdown );

	name = m_spawnTemplate ? m_spawnTemplate->getName() : AsciiString::TheEmptyString;
	xfer->xferAsciiString( &name );
	if ( xfer->getXferMode() == XFER_LOAD )
	{
		m_spawnTemplate = nullptr;
		if ( name.isEmpty() == FALSE )
		{
			m_spawnTemplate = TheThingFactory->findTemplate( name );
			if ( m_spawnTemplate == nullptr )
			{
				DEBUG_CRASH( ( "RA3SpawnBehavior::xfer - Unable to find template '%s'", name.str() ) );
				throw SC_INVALID_DATA;
			}
		}
	}

	xfer->xferInt( &m_oneShotCountdown );
	xfer->xferInt( &m_framesToWait );
	xfer->xferInt( &m_firstBatchCount );

	if ( xfer->getXferMode() == XFER_LOAD )
		m_replacementTimes.clear();
	xfer->xferSTLIntList( &m_replacementTimes );

	if ( xfer->getXferMode() == XFER_LOAD )
		m_spawnIDs.clear();
	xfer->xferSTLObjectIDList( &m_spawnIDs );
	xfer->xferBool( &m_active );
	xfer->xferBool( &m_aggregateHealth );
	xfer->xferInt( &m_spawnCount );
	xfer->xferUnsignedInt( &m_selfTaskingSpawnCount );
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
