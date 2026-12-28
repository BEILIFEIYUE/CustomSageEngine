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
#include "Common/SageGame.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3SpawnBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "Common/SageAssetManager.h"
#include "Common/GlobalData.h"
#include <cstdio>
#include <cstdlib>
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3CombinedInfoModule.h"
#include "GameLogic/CC3Stealth.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3Orders.h"

#define RA3_NONE_SPAWNED_YET (0xffffffff)
#define RA3_SPAWN_DELAY_MIN_FRAMES (16)

/// Red Alert 3's own steps (7B1AC0, 77CC40, 6E5510, 7A2B80, 72D4E0 and the slots of C37C38); GGC_RA3_SPAWN_STEPS_OLD=1, Command & Conquer 3 and
/// Kane's Wrath: RA3SpawnBehaviorOld.inl
static Bool ownStepsOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_SPAWN_STEPS_OLD" );
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

/// Object +908's module: the first of its modules that knows whose slave it is
static SlavedUpdateInterface *slavery( const Object *slave )
{
	for ( BehaviorModule **m = slave->getBehaviorModules(); *m; ++m )
		if ( SlavedUpdateInterface *its = ( *m )->getSlavedUpdateInterface() )
			return its;
	return nullptr;
}

/** (77CC40 -> 7C1C90 -> 6D9220, E1) the constructor puts it where its maker is and starts its AI there, before the exit puts it where it comes out. A
	* refinery's own miner has chosen its mine and the way to it from the refinery's middle: too far from the mine for the way straight to the dock (81F0F0:
	* P 61 away, more than 40), so its first trip goes by the entry (t33c 989 and 999, t33c E 995 and 999, E3: the first goal is the entry's cell, the
	* dock's place the second). GGC_RA3_SPAWN_BEGINS_OLD=1: at its first update, from where it came out, straight to the dock */
static void minerBegins( Object *slave )
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_SPAWN_BEGINS_OLD" );
	if ( old != nullptr && old[0] == '1' )
		return;
	AIUpdateInterface *ai = RA3OreMinerBehavior::of( slave ) != nullptr ? slave->getAI() : nullptr;
	if ( ai != nullptr && ai->getRootStateMachine() != nullptr )
		ai->getRootStateMachine()->updateStateMachine();
}

/// f( slave ) for each that is still there, as they were made; what f does to them does not change the round. It ends when f answers FALSE
template <class F> void RA3SpawnBehavior::eachSlave( F f ) const
{
	const std::vector<ObjectID> ids( m_spawnIDs.begin(), m_spawnIDs.end() );
	for ( ObjectID id : ids )
		if ( Object *slave = TheGameLogic->findObjectByID( id ) )
			if ( !f( slave ) )
				return;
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
/// 72D2E0 (E1): the first of its templates, what is left of a one-shot's number, active, nothing made. (Its first update is the unpacking's,
/// SpawnOnUnpack, or InitialDelay from now, which no object of the data's has: wakeOnUnpack)
RA3SpawnBehavior::RA3SpawnBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ),
	  m_spawnTemplate( nullptr ),
	  m_oneShotCountdown( -1 ),
	  m_framesToWait( 0 ),
	  m_firstBatchCount( 0 ),
	  m_active( TRUE ),
	  m_initialBurstTimesInited( FALSE ),
	  m_spawnCount( RA3_NONE_SPAWNED_YET ),
	  m_selfTaskingSpawnCount( 0 )
{
	const RA3SpawnBehaviorModuleData *d = getRA3SpawnBehaviorModuleData();
	m_aggregateHealth = d->m_aggregateHealth;
	m_initialBurstCountdown = d->m_initialBurst;
	if ( d->m_isOneShotData )
		m_oneShotCountdown = d->m_spawnNumberData;
	m_templateNameIterator = d->m_spawnTemplateNameData.begin();
	if ( !d->m_spawnTemplateNameData.empty() )
		m_spawnTemplate = TheThingFactory->findTemplate( *m_templateNameIterator );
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
	if ( !statusAllows() || !shouldTryToSpawn() )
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
/// 6E53B0 (E1): one the map brought makes its own at once, no unpacking to wait for
void RA3SpawnBehavior::wakeLoadedFromMap( Object *obj, UnsignedInt now )
{
	if ( obj != nullptr && RA3WeaponStatuses::isOn( obj, "LOADED_FROM_MAP" ) )
		for ( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
			if ( RA3SpawnBehavior *its = dynamic_cast<RA3SpawnBehavior *>( *m ) )
				its->wakeOnUnpack( now );
}

//-------------------------------------------------------------------------------------------------
DisabledMaskType RA3SpawnBehavior::getDisabledTypesToProcess() const
{
	if ( killOn() )
		return MAKE_DISABLED_MASK2( DISABLED_EMP, DISABLED_UNDERPOWERED );
	return DISABLEDMASK_NONE;
}

//-------------------------------------------------------------------------------------------------
/// (its list, C37C38 +52, of the first such module)
void RA3SpawnBehavior::slavesOf( const Object *obj, std::vector<ObjectID> &out )
{
	out.clear();
	const RA3SpawnBehavior *its = nullptr;
	if ( obj != nullptr )
		for ( BehaviorModule **m = obj->getBehaviorModules(); *m && its == nullptr; ++m )
			its = dynamic_cast<const RA3SpawnBehavior *>( *m );
	if ( its != nullptr )
		out.assign( its->m_spawnIDs.begin(), its->m_spawnIDs.end() );
}

//-------------------------------------------------------------------------------------------------
/// 7A2F90 (E1), all of them: each living one dies (UNRESISTABLE, NORMAL)
void RA3SpawnBehavior::killSlaves( const char *why )
{
	Int killed = 0;
	eachSlave( [&killed]( Object *slave ) -> Bool
	{
		if ( !slave->isEffectivelyDead() )
		{
			slave->kill();
			++killed;
		}
		return TRUE;
	} );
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
/// 72D4E0 (E1): those that cannot be without it belong to nobody and go with it
void RA3SpawnBehavior::onDelete()
{
	if ( !getRA3SpawnBehaviorModuleData()->m_spawnedRequireSpawner )
		return;
	const Bool freed = ownStepsOn();
	eachSlave( [freed]( Object *slave ) -> Bool
	{
		if ( freed )
			slave->setProducer( nullptr );
		if ( !slave->isEffectivelyDead() )
			TheGameLogic->destroyObject( slave );
		return TRUE;
	} );
}

//-------------------------------------------------------------------------------------------------
/// 7A2B80 (E1), for a death its Die takes (734E00): each hears of it and belongs to nobody; then those that cannot be without it die
void RA3SpawnBehavior::onDie( const DamageInfo *damageInfo )
{
	const RA3SpawnBehaviorModuleData *d = getRA3SpawnBehaviorModuleData();
	if ( !d->m_dieMuxData.isDieApplicable( getObject(), damageInfo ) )
		return;
	eachSlave( [damageInfo]( Object *slave ) -> Bool
	{
		if ( SlavedUpdateInterface *its = slavery( slave ) )
			its->onSlaverDie( damageInfo );
		slave->setProducer( nullptr );
		return TRUE;
	} );
	if ( d->m_spawnedRequireSpawner )
		killSlaves( "it is dead" );
}

//-------------------------------------------------------------------------------------------------
/// the module's ObjectStatusValidation (6EA2A0, E1): one of these on (the data never has two), none of those
Bool RA3SpawnBehavior::statusAllows() const
{
	const RA3SpawnBehaviorModuleData *d = getRA3SpawnBehaviorModuleData();
	const Object *us = getObject();
	const auto on = [us]( const AsciiString &status ) { return RA3WeaponStatuses::isOn( us, status.str() ); };
	return std::none_of( d->m_forbiddenStatus.begin(), d->m_forbiddenStatus.end(), on ) &&
		( d->m_requiredStatus.empty() || std::any_of( d->m_requiredStatus.begin(), d->m_requiredStatus.end(), on ) );
}

/// 7B1AC0's first time: when each of its number is due. With an InitialBurst: now; for one that was itself made, as many as the burst 16 frames
/// after each other. Without: from the game's first frames, that is at once
void RA3SpawnBehavior::planFirstSpawns( UnsignedInt now )
{
	const RA3SpawnBehaviorModuleData *d = getRA3SpawnBehaviorModuleData();
	Int inBurst = getObject()->getProducerID() != INVALID_ID ? m_initialBurstCountdown : 0;
	for ( Int i = 0; i < d->m_spawnNumberData; ++i )
	{
		Int due = i;
		if ( d->m_initialBurst > 0 )
			due = (Int)now + ( inBurst-- > 0 ? i * RA3_SPAWN_DELAY_MIN_FRAMES : 0 );
		m_replacementTimes.push_back( due );
	}
	m_initialBurstTimesInited = TRUE;
}

/// 7B1AC0 (E1). EMPed or without power it makes nothing, and with KillSpawnsOnDisabled what it has dies. Every half second those that are due
/// (a frame after their time) are made. (AggregateHealth, ShareUpgrades, KillSpawnBasedOnModelConditionState, CanReclaimOrphans: nothing in the
/// data has them)
UpdateSleepTime RA3SpawnBehavior::update()
{
	if ( !ownStepsOn() )
		return updateOld();
	const RA3SpawnBehaviorModuleData *d = getRA3SpawnBehaviorModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	// (Uprising's KillSpawnsWhenObjectInvalid, its 1.0: 0x7F3320, E2: they die with its status; made as any others are.
	// GGC_RAU_SPAWN_CADENCE_OLD=1: and made as soon as they are due)
	const char *rauOld = GGC_LOGIC_ENV( "GGC_RAU_COMPAT_OLD" ), *streamOld = GGC_LOGIC_ENV( "GGC_RAU_STREAM_SLAVE_OLD" );
	const Bool byStatus = d->m_killWhenInvalid && !( rauOld != nullptr && rauOld[0] == '1' ) && !( streamOld != nullptr && streamOld[0] == '1' );
	const char *cadenceOld = GGC_LOGIC_ENV( "GGC_RAU_SPAWN_CADENCE_OLD" );
	const Bool atOnce = byStatus && cadenceOld != nullptr && cadenceOld[0] == '1';
	const Bool statusFirst = byStatus && !atOnce && !statusAllows();	// (0x7F333A)
	if ( !statusFirst && ( getObject()->isDisabledByType( DISABLED_EMP ) || getObject()->isDisabledByType( DISABLED_UNDERPOWERED ) ) )
	{
		if ( d->m_killOnDisabled )
			killSlaves( "EMPed or underpowered" );
		return UPDATE_SLEEP_NONE;
	}
	if ( !statusAllows() )
	{
		if ( byStatus )
			killSlaves( "object status invalid" );
		return UPDATE_SLEEP_NONE;
	}

	if ( !m_initialBurstTimesInited )
		planFirstSpawns( now );
	if ( !atOnce && --m_framesToWait > 0 )
		return UPDATE_SLEEP_NONE;
	m_framesToWait = atOnce ? 1 : SPAWN_UPDATE_RATE;
	if ( !shouldTryToSpawn() )
		return UPDATE_SLEEP_NONE;
	for ( intListIterator due = m_replacementTimes.begin(); due != m_replacementTimes.end(); )
	{
		const Bool time = atOnce ? now >= (UnsignedInt)*due : now > (UnsignedInt)*due;
		if ( time && createSpawn() )
			due = m_replacementTimes.erase( due );
		else
			++due;
	}
	if ( d->m_isOneShotData && m_oneShotCountdown <= 0 )
		stopSpawning();
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/// 6D5450 (E1): only while it does what its own AI wants, and fewer of them than that share do
Bool RA3SpawnBehavior::maySpawnSelfTaskAI( Real maxSelfTaskersRatio )
{
	const AIUpdateInterface *ai = m_spawnCount != 0 && maxSelfTaskersRatio != 0.0f ? getObject()->getAI() : nullptr;
	return ai != nullptr && ai->getLastCommandSource() == CMD_FROM_AI && maxSelfTaskersRatio > (Real)m_selfTaskingSpawnCount / (Real)m_spawnCount;
}

//-------------------------------------------------------------------------------------------------
/// 72D5F0 (E1): on the ground's plane, the first of two as near
Object *RA3SpawnBehavior::getClosestSlave( const Coord3D *pos )
{
	Object *nearest = nullptr;
	Real least = 0.0f;
	eachSlave( [&]( Object *slave ) -> Bool
	{
		const Real far2 = ThePartitionManager->getDistanceSquared( slave, pos, FROM_CENTER_2D );
		if ( nearest == nullptr || least > far2 )
		{
			nearest = slave;
			least = far2;
		}
		return TRUE;
	} );
	return nearest;
}

//-------------------------------------------------------------------------------------------------
/// 74CC60 (E1): not one that is at it already
void RA3SpawnBehavior::orderSlavesToAttackTarget( Object *target, Int maxShotsToFire, CommandSourceType cmdSource )
{
	const Bool all = !ownStepsOn();
	eachSlave( [=]( Object *slave ) -> Bool
	{
		AIUpdateInterface *ai = slave->getAI();
		if ( ai != nullptr && ( all || slave->isEffectivelyDead() || ai->getCurrentVictim() != target ) )
			{
				const RA3Orders::AsCommand asCommand;	// (74CC60 -> 787500)
				ai->aiForceAttackObject( target, maxShotsToFire, cmdSource );
			}
		return TRUE;
	} );
}

//-------------------------------------------------------------------------------------------------
/// 72D6E0 (E1)
void RA3SpawnBehavior::orderSlavesToAttackPosition( const Coord3D *pos, Int maxShotsToFire, CommandSourceType cmdSource )
{
	eachSlave( [=]( Object *slave ) -> Bool
	{
		if ( AIUpdateInterface *ai = slave->getAI() )
			{
				const RA3Orders::AsCommand asCommand;	// (72D6E0 -> 787500)
				ai->aiAttackPosition( pos, maxShotsToFire, cmdSource );
			}
		return TRUE;
	} );
}

//-------------------------------------------------------------------------------------------------
/// 72D7D0 (E1)
void RA3SpawnBehavior::orderSlavesToGoIdle( CommandSourceType cmdSource )
{
	eachSlave( [cmdSource]( Object *slave ) -> Bool
	{
		if ( AIUpdateInterface *ai = slave->getAI() )
			{
				const RA3Orders::AsCommand asCommand;	// (72D7D0 -> 787500)
				ai->aiIdle( cmdSource );
			}
		return TRUE;
	} );
}

//-------------------------------------------------------------------------------------------------
/// 7B1E50, 72D930 (E1): the first that can, now or after moving, speaks for all; else a shot that does nothing is better than none
template <class F> CanAttackResult RA3SpawnBehavior::askSlaves( F ask ) const
{
	CanAttackResult answer = ATTACKRESULT_NOT_POSSIBLE;
	eachSlave( [&]( Object *slave ) -> Bool
	{
		const CanAttackResult his = ask( slave );
		if ( his != ATTACKRESULT_NOT_POSSIBLE )
			answer = his;
		return his == ATTACKRESULT_NOT_POSSIBLE || his == ATTACKRESULT_INVALID_SHOT;
	} );
	return answer;
}

CanAttackResult RA3SpawnBehavior::getCanAnySlavesAttackSpecificTarget( AbleToAttackType attackType, const Object *target, CommandSourceType cmdSource )
{
	return askSlaves( [=]( const Object *slave ) { return slave->getAbleToAttackSpecificObject( attackType, target, cmdSource ); } );
}

CanAttackResult RA3SpawnBehavior::getCanAnySlavesUseWeaponAgainstTarget( AbleToAttackType attackType, const Object *victim, const Coord3D *pos, CommandSourceType cmdSource )
{
	return askSlaves( [=]( const Object *slave ) { return slave->getAbleToUseWeaponAgainstTarget( attackType, victim, pos, cmdSource ); } );
}

//-------------------------------------------------------------------------------------------------
/// 74CDA0 (E1)
Bool RA3SpawnBehavior::canAnySlavesAttack()
{
	Bool can = FALSE;
	eachSlave( [&can]( Object *slave ) -> Bool { can = slave->isAbleToAttack(); return !can; } );
	return can;
}

//-------------------------------------------------------------------------------------------------
/// 77CC40 (E1): the next of its templates, made where it stands and of its team, through its exit when it has one and that has a door for it. Its
/// player is told, its price is kept (SetPurchasePrice), it may stand inside the building (SpawnInsideBuilding: the building is no obstacle to
/// it), it fades in, it is this one's from now on, it goes out, and its creation is done. It is not one his player has built in the tally
/// (7B1AC0 -> 839AF0; GGC_RA3_SPAWN_SCORED_OLD=1: it is). (RespectCommandLimit, ExitByBudding, CombineOnCreate,
/// PassExperienceToSpawned: nothing in the data has them)
Bool RA3SpawnBehavior::createSpawn()
{
	if ( !ownStepsOn() )
		return createSpawnOld();
	const RA3SpawnBehaviorModuleData *d = getRA3SpawnBehaviorModuleData();
	Object *us = getObject();
	if ( d->m_spawnTemplateNameData.empty() )
		return FALSE;
	m_spawnTemplate = TheThingFactory->findTemplate( *m_templateNameIterator );

	ExitInterface *exit = us->getObjectExitInterface();
	const ExitDoorType door = exit != nullptr ? exit->reserveDoorForExit( m_spawnTemplate, nullptr ) : DOOR_NONE_AVAILABLE;
	if ( exit != nullptr && door == DOOR_NONE_AVAILABLE )
		return FALSE;
	Object *slave = TheThingFactory->newObject( m_spawnTemplate, us->getTeam() );
	if ( slave == nullptr )
		return FALSE;
	slave->setPosition( us->getPosition() );
	if ( RA3Pathfinder::get() != nullptr )
		RA3Pathfinder::get()->ra3ClaimBirthPlace( slave, *us->getPosition() );
	minerBegins( slave );

	Player *player = slave->getControllingPlayer();
	player->onUnitCreated( us, slave );
	if ( Sage::isRedAlert3Family() && RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_SPAWN_SCORED_OLD" ) ) )
		player->getScoreKeeper()->removeObjectBuilt( slave );
	if ( d->m_setPurchasePrice && RA3ObjectExtension::purchasePriceOn() )
		RA3ObjectExtension::setPurchasePrice( slave, (Real)m_spawnTemplate->calcCostToBuild( player ) );
	if ( d->m_spawnInsideBuilding && slave->getAI() != nullptr )
		slave->getAI()->ignoreObstacleID( us->getID() );
	if ( Drawable *draw = d->m_fadeInFrames > 0 ? slave->getDrawable() : nullptr )
		draw->fadeIn( d->m_fadeInFrames );
	if ( ++m_templateNameIterator == d->m_spawnTemplateNameData.end() )
		m_templateNameIterator = d->m_spawnTemplateNameData.begin();

	slave->setProducer( us );
	if ( SlavedUpdateInterface *its = slavery( slave ) )
		its->onEnslave( us );
	m_spawnIDs.push_back( slave->getID() );
	if ( ra3SpawnLog() )
		fprintf( stderr, "[ra3spawn] frame %u %u %s makes %u %s for player %d\n", TheGameLogic->getFrame(), (unsigned)us->getID(),
			us->getTemplate()->getName().str(), (unsigned)slave->getID(), m_spawnTemplate->getName().str(), (int)player->getPlayerIndex() );

	if ( exit != nullptr )
		exit->exitObjectViaDoor( slave, door );
	else
	{
		slave->setPosition( us->getPosition() );
		slave->setOrientation( us->getOrientation() );
	}
	for ( BehaviorModule **m = slave->getBehaviorModules(); *m; ++m )		// (727270)
		if ( CreateModuleInterface *create = ( *m )->getCreate() )
			create->onBuildComplete();
	if ( RA3CombinedInfoModule::combinedInfoOn() )
	{
		if ( d->m_passExperienceToSpawned )
		{
			const VeterancyLevel parentVet = us->getVeterancyLevel();
			RA3ObjectExtension *ext = RA3ObjectExtension::get( slave );
			if ( RA3ExperienceTracker *rxp = ext ? static_cast<RA3ExperienceTracker *>( ext->getExperienceSnapshot() ) : nullptr )
				rxp->setVeterancyLevel( parentVet, FALSE );
			else if ( ExperienceTracker *xp = slave->getExperienceTracker() )
				xp->setVeterancyLevel( parentVet, FALSE );
		}
		if ( d->m_combineOnCreate )
		{
			if ( RA3AIUpdateInterface *sai = RA3AIUpdateInterface::of( slave ) )
				sai->combineWith( us );
		}
	}
	RA3Scripts::notifyObjectReady( slave );

	if ( d->m_isOneShotData )
		--m_oneShotCountdown;
	m_spawnCount = m_spawnCount == RA3_NONE_SPAWNED_YET ? 1 : m_spawnCount + 1;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// 7A2DD0 (E1): another one is due SpawnReplaceDelayData from now. (The last of an AggregateHealth one is its own end: he who killed it has
/// killed this)
void RA3SpawnBehavior::onSpawnDeath( ObjectID deadSpawn, DamageInfo *damageInfo )
{
	const objectIDListIterator dead = std::find( m_spawnIDs.begin(), m_spawnIDs.end(), deadSpawn );
	if ( dead == m_spawnIDs.end() )
		return;
	m_replacementTimes.push_back( (Int)TheGameLogic->getFrame() + getRA3SpawnBehaviorModuleData()->m_spawnReplaceDelayData );
	m_spawnIDs.erase( dead );
	if ( --m_spawnCount != 0 || !m_aggregateHealth )
		return;
	if ( Object *killer = damageInfo != nullptr ? TheGameLogic->findObjectByID( damageInfo->in.m_sourceID ) : nullptr )
		killer->scoreTheKill( getObject() );
	if ( ownStepsOn() )
		getObject()->kill();
	else
		TheGameLogic->destroyObject( getObject() );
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
/// 72DAF0 (E1)
void RA3SpawnBehavior::onDamage( DamageInfo *info )
{
	eachSlave( [info]( Object *slave ) -> Bool
	{
		if ( SlavedUpdateInterface *its = slavery( slave ) )
			its->onSlaverDamage( info );
		return TRUE;
	} );
}

//-------------------------------------------------------------------------------------------------
/// 6E5510 (E1): active, finished, not sold, alive and not standing up still (JUST_BUILT); a one-shot that is built again has made its own
Bool RA3SpawnBehavior::shouldTryToSpawn()
{
	if ( !ownStepsOn() )
		return shouldTryToSpawnOld();
	const Object *us = getObject();
	if ( !m_active )
		return FALSE;
	if ( getRA3SpawnBehaviorModuleData()->m_isOneShotData && us->testStatus( OBJECT_STATUS_RECONSTRUCTING ) )
	{
		stopSpawning();
		return FALSE;
	}
	if ( us->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || us->testStatus( OBJECT_STATUS_SOLD ) || us->isEffectivelyDead() )
		return FALSE;
	const Drawable *draw = us->getDrawable();
	return draw == nullptr || !draw->getModelConditionFlags().test( MODELCONDITION_JUST_BUILT );
}

//-------------------------------------------------------------------------------------------------
void RA3SpawnBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** 759D80's order of the module's own (our numbers' format). Version Info:
	* 2: whether the first times are set; 3: what is left of the burst (not in the checksum's version 2) */
void RA3SpawnBehavior::xfer( Xfer *xfer )
{
#if RETAIL_COMPATIBLE_XFER_SAVE
	const XferVersion summed = 2;
#else
	const XferVersion summed = 3;
#endif
	const XferVersion newest = xfer->getXferMode() == XFER_CRC ? summed : (XferVersion)3;		// (Zero Hour reads none of Red Alert 3's saved games)
	XferVersion version = newest;
	xfer->xferVersion( &version, newest );
	BehaviorModule::xfer( xfer );
	if ( version >= 2 )
		xfer->xferBool( &m_initialBurstTimesInited );
	if ( version >= 3 )
		xfer->xferUnsignedInt( &m_initialBurstCountdown );

	const Bool loads = xfer->getXferMode() == XFER_LOAD;
	AsciiString made = m_spawnTemplate != nullptr ? m_spawnTemplate->getName() : AsciiString::TheEmptyString;
	xfer->xferAsciiString( &made );
	if ( loads )
	{
		m_replacementTimes.clear();
		m_spawnIDs.clear();
		m_spawnTemplate = made.isEmpty() ? nullptr : TheThingFactory->findTemplate( made );
		if ( m_spawnTemplate == nullptr && !made.isEmpty() )
		{
			DEBUG_CRASH( ( "RA3SpawnBehavior::xfer - no '%s' to make", made.str() ) );
			throw SC_INVALID_DATA;
		}
	}
	xfer->xferInt( &m_oneShotCountdown );
	xfer->xferInt( &m_framesToWait );
	xfer->xferInt( &m_firstBatchCount );
	xfer->xferSTLIntList( &m_replacementTimes );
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

//-------------------------------------------------------------------------------------------------
// GGC_RA3_SPAWN_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath
#include "RA3SpawnBehaviorOld.inl"
