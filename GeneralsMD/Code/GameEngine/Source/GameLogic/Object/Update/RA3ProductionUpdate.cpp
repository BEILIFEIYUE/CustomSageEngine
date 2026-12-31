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
#include "Common/LogicSwitch.h"

#include "Common/BitFlagsIO.h"
#include "Common/BuildAssistant.h"
#include "Common/CRCDebug.h"
#include "Common/GameState.h"
#include "Common/GameUtility.h"
#include "Common/CustomSageRules.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/Radar.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"

#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RA3FXList/SageFXList.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3ModuleCast.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3StorePurchasedUpgradeBehavior.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/SkirmishAI.h"
#include "GameLogic/SageStateMachine.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/RA3TechUpgradeReceiver.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3GameDependency.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Scripts.h"

//-------------------------------------------------------------------------------------------------
/// Red Alert 3's own steps (7BA770, 723F50, 7898A0, 7993D0, 6F48F0 and what they call); CSE_RA3_PRODUCTION_STEPS_OLD=1, Command &
/// Conquer 3 and Kane's Wrath: RA3ProductionUpdateOld.inl
static Bool ownStepsOn()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_PRODUCTION_STEPS_OLD" );
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

static Bool hasKind( const ThingTemplate *what, const char *kind )
{
	return RA3GameObjectTemplate::isNamedKindOf( what, kind );
}

/// (723F50, 7898A0, E1: 6DA710) "productionStarted" is said for the first one of an empty queue only. CSE_RA3_PRODUCTION_VOICE_OLD=1: for each
static Bool saysStarted( Bool queueEmpty )
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_PRODUCTION_VOICE_OLD" );
	return queueEmpty || ( old != nullptr && old[0] == '1' );
}

/// the money at once, or as the thing is made: what its entry has been charged
static Int upgradePriceAtOnce( const RA3UpgradeTemplate *upgrade, const Player *player, Bool paysAsBuilt )
{
	return paysAsBuilt ? 0 : upgrade->calcCostToBuild( player );
}

//-------------------------------------------------------------------------------------------------
static const ModelConditionFlagType theOpeningFlags[DOOR_COUNT_MAX] =
{
	MODELCONDITION_DOOR_1_OPENING,
	MODELCONDITION_DOOR_2_OPENING,
	MODELCONDITION_DOOR_3_OPENING,
	MODELCONDITION_DOOR_4_OPENING
};

static const ModelConditionFlagType theClosingFlags[DOOR_COUNT_MAX] =
{
	MODELCONDITION_DOOR_1_CLOSING,
	MODELCONDITION_DOOR_2_CLOSING,
	MODELCONDITION_DOOR_3_CLOSING,
	MODELCONDITION_DOOR_4_CLOSING
};

static const ModelConditionFlagType theWaitingOpenFlags[DOOR_COUNT_MAX] =
{
	MODELCONDITION_DOOR_1_WAITING_OPEN,
	MODELCONDITION_DOOR_2_WAITING_OPEN,
	MODELCONDITION_DOOR_3_WAITING_OPEN,
	MODELCONDITION_DOOR_4_WAITING_OPEN
};

//-------------------------------------------------------------------------------------------------
RA3ProductionUpdateModuleData::RA3ProductionUpdateModuleData()
{
	m_numDoorAnimations = 0;
	m_doorOpeningTime = 0;
	m_doorWaitOpenTime = 0;
	m_doorClosingTime = 0;
	m_constructionCompleteDuration = 0;
	m_quantityModifiers.clear();
	m_maxQueueEntries = 99;
	m_disabledTypesToProcess = MAKE_DISABLED_MASK( DISABLED_HELD );
	m_isConstructionYard = FALSE;
	m_doorOpeningTimeR4 = 0;
	m_doorWaitOpenTimeR4 = 0;
	m_doorClosingTimeR4 = 0;
	m_doorOpeningTimeMetaUnit = 0;
	m_doorOpeningTimeMetaUnitR4 = 0;
	m_doorTimesR4 = FALSE;
	m_giveNoXP = FALSE;
	m_newObjectFadeInFrames = 0;
}

void RA3ProductionUpdateModuleData::parseGiveUpgrade( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	std::vector<std::pair<AsciiString, AsciiString> > *pairs = static_cast<std::vector<std::pair<AsciiString, AsciiString> > *>( store );
	const AsciiString required = ini->getNextToken();
	const AsciiString provided = ini->getNextToken();
	pairs->push_back( std::make_pair( required, provided ) );
}

void RA3ProductionUpdateModuleData::parseDoorTimeR4( INI *ini, void *instance, void *store, const void *userData )
{
	INI::parseDurationUnsignedInt( ini, instance, store, userData );
	static_cast<RA3ProductionUpdateModuleData *>( instance )->m_doorTimesR4 = TRUE;
}

void RA3ProductionUpdateModuleData::parseAppendQuantityModifier( INI *ini, void *instance, void * /*store*/, const void * /*userData*/ )
{
	RA3ProductionUpdateModuleData *data = static_cast<RA3ProductionUpdateModuleData *>( instance );
	const char *name = ini->getNextToken();
	const char *countStr = ini->getNextTokenOrNull();
	Int count = countStr ? INI::scanInt( countStr ) : 1;

	QuantityModifier qm;
	qm.m_quantity = count;
	qm.m_templateName.set( name );
	data->m_quantityModifiers.push_back( qm );
}

void RA3ProductionUpdateModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	UpdateModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "MaxQueueEntries",              INI::parseInt,                 nullptr, offsetof( RA3ProductionUpdateModuleData, m_maxQueueEntries ) },
		{ "NumDoorAnimations",            INI::parseInt,                 nullptr, offsetof( RA3ProductionUpdateModuleData, m_numDoorAnimations ) },
		{ "DoorOpeningTime",              INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ProductionUpdateModuleData, m_doorOpeningTime ) },
		{ "DoorWaitOpenTime",             INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ProductionUpdateModuleData, m_doorWaitOpenTime ) },
		{ "DoorCloseTime",                INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ProductionUpdateModuleData, m_doorClosingTime ) },
		{ "ConstructionCompleteDuration", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ProductionUpdateModuleData, m_constructionCompleteDuration ) },
		{ "QuantityModifier",             parseAppendQuantityModifier,   nullptr, offsetof( RA3ProductionUpdateModuleData, m_quantityModifiers ) },
		{ "DisabledTypesToProcess",       DisabledMaskType::parseFromINI,nullptr, offsetof( RA3ProductionUpdateModuleData, m_disabledTypesToProcess ) },
		{ "QueueType",                    INI::parseAsciiString,         nullptr, offsetof( RA3ProductionUpdateModuleData, m_queueType ) },
		{ "ConstructionYard",             INI::parseBool,                nullptr, offsetof( RA3ProductionUpdateModuleData, m_isConstructionYard ) },
		{ "GiveUpgrade",                  parseGiveUpgrade,              nullptr, offsetof( RA3ProductionUpdateModuleData, m_giveUpgrades ) },
		{ "RA3GiveUpgrade",               parseGiveUpgrade,              nullptr, offsetof( RA3ProductionUpdateModuleData, m_giveUpgrades ) },
		{ "DoorOpeningTimeR4",            parseDoorTimeR4,               nullptr, offsetof( RA3ProductionUpdateModuleData, m_doorOpeningTimeR4 ) },
		{ "DoorWaitOpenTimeR4",           parseDoorTimeR4,               nullptr, offsetof( RA3ProductionUpdateModuleData, m_doorWaitOpenTimeR4 ) },
		{ "DoorCloseTimeR4",              parseDoorTimeR4,               nullptr, offsetof( RA3ProductionUpdateModuleData, m_doorClosingTimeR4 ) },
		{ "DoorOpeningTimeMetaUnit",      INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ProductionUpdateModuleData, m_doorOpeningTimeMetaUnit ) },
		{ "DoorOpeningTimeMetaUnitR4",    parseDoorTimeR4,               nullptr, offsetof( RA3ProductionUpdateModuleData, m_doorOpeningTimeMetaUnitR4 ) },
		{ "GiveNoXP",                     INI::parseBool,                nullptr, offsetof( RA3ProductionUpdateModuleData, m_giveNoXP ) },
		{ "RA3GiveNoXP",                  INI::parseBool,                nullptr, offsetof( RA3ProductionUpdateModuleData, m_giveNoXP ) },
		{ "NewObjectFadeInTime",          INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ProductionUpdateModuleData, m_newObjectFadeInFrames ) },
		{ "RA3NewObjectFadeInTime",       INI::parseDurationUnsignedInt, nullptr, offsetof( RA3ProductionUpdateModuleData, m_newObjectFadeInFrames ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3ProductionEntry::RA3ProductionEntry()
	: ProductionEntry(),
	  m_ra3UpgradeToResearch( nullptr ),
	  m_onHold( FALSE ),
	  m_paysAsBuilt( FALSE ),
	  m_cost( 0 ),
	  m_paid( 0 )
{
}

RA3ProductionEntry::~RA3ProductionEntry()
{
}

//-------------------------------------------------------------------------------------------------
RA3ProductionUpdate *RA3ProductionUpdate::of( Object *obj )
{
	return obj != nullptr ? dynamic_cast<RA3ProductionUpdate *>( obj->getProductionUpdateInterface() ) : nullptr;
}

const RA3ProductionUpdate *RA3ProductionUpdate::of( const Object *obj )
{
	return obj != nullptr ? dynamic_cast<const RA3ProductionUpdate *>( const_cast<Object *>( obj )->getProductionUpdateInterface() ) : nullptr;
}

std::vector<RA3ProductionUpdate *> RA3ProductionUpdate::queuesOf( const Object *obj )
{
	std::vector<RA3ProductionUpdate *> all;
	RA3ProductionUpdate *first = of( const_cast<Object *>( obj ) );
	if ( first == nullptr )
		return all;
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_QUEUE_BY_TYPE_OLD" );
	if ( !Sage::isRedAlert3Family() || ( old != nullptr && old[0] == '1' ) )
	{
		all.push_back( first );
		return all;
	}
	for ( BehaviorModule **m = const_cast<Object *>( obj )->getBehaviorModules(); *m; ++m )
		if ( RA3ProductionUpdate *queue = dynamic_cast<RA3ProductionUpdate *>( *m ) )
			all.push_back( queue );
	return all;
}

RA3ProductionUpdate *RA3ProductionUpdate::queueFor( Object *obj, const ThingTemplate *what )
{
	const std::vector<RA3ProductionUpdate *> all = queuesOf( obj );
	if ( what != nullptr && all.size() > 1 )
	{
		const AsciiString &type = RA3GameObjectTemplate::of( what ).getQueueType();
		for ( RA3ProductionUpdate *queue : all )
			if ( !type.isEmpty() && queue->getQueueType().compareNoCase( type.str() ) == 0 )
				return queue;
	}
	return all.empty() ? nullptr : all.front();
}

RA3ProductionUpdate *RA3ProductionUpdate::upgradeQueueOf( const Object *obj )
{
	const std::vector<RA3ProductionUpdate *> all = queuesOf( obj );
	for ( RA3ProductionUpdate *queue : all )
		if ( all.size() > 1 && queue->getQueueType().compareNoCase( "UPGRADE" ) == 0 )
			return queue;
	return all.empty() ? nullptr : all.front();
}

Bool RA3ProductionUpdate::isEntryOnHold( const ProductionEntry *e )
{
	const RA3ProductionEntry *re = dynamic_cast<const RA3ProductionEntry *>( e );
	return re != nullptr ? re->isOnHold() : FALSE;
}

Int RA3ProductionUpdate::getEntryUnpaid( const ProductionEntry *e )
{
	const RA3ProductionEntry *re = dynamic_cast<const RA3ProductionEntry *>( e );
	return re != nullptr ? re->getUnpaid() : 0;
}

const RA3UpgradeTemplate *RA3ProductionUpdate::getEntryRA3Upgrade( const ProductionEntry *e )
{
	const RA3ProductionEntry *re = dynamic_cast<const RA3ProductionEntry *>( e );
	return re != nullptr ? re->getProductionRA3Upgrade() : nullptr;
}

const char *RA3ProductionUpdate::hold( ProductionUpdateInterface *pu, const ThingTemplate *unitType, const RA3UpgradeTemplate *upgrade, Bool onHold )
{
	RA3ProductionUpdate *rpu = dynamic_cast<RA3ProductionUpdate *>( pu );
	return rpu != nullptr ? rpu->hold( unitType, upgrade, onHold ) : "no hold here";
}

/// (717A60 with -1: the first of the object's queues, which are kept by their type; BED030's order) FALSE: it has none
static RA3ProductionUpdate *firstQueueOf( Object *obj )
{
	static const char *const TYPES[] = { "INVALID", "MAIN_STRUCTURE", "OTHER_STRUCTURE", "INFANTRY", "VEHICLE", "AIRCRAFT", "UPGRADE", "WATERCRAFT" };
	RA3ProductionUpdate *first = nullptr;
	size_t lowest = 0;
	for ( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
	{
		RA3ProductionUpdate *queue = dynamic_cast<RA3ProductionUpdate *>( *m );
		if ( queue == nullptr )
			continue;
		size_t type = ARRAY_SIZE( TYPES );
		while ( --type > 0 && queue->getQueueType().compareNoCase( TYPES[type] ) != 0 )
			;		// (none given: 0)
		if ( first == nullptr || type < lowest )
		{
			first = queue;
			lowest = type;
		}
	}
	return first;
}

/// (73E2F0's end does nothing in the data: the building at +236, 7AB840's, is one with BuildTime 0 that still goes up, the Soviets'. Each has
/// ACTIVATE_AFTER_UNPACK, so the cancel above has taken it down and forgotten it: 7993D0 -> 7ABA60 with 3 -> 799360, E1 + E2)
void RA3ProductionUpdate::giveUpFirstQueue( Object *obj )
{
	RA3ProductionUpdate *queue = firstQueueOf( obj );
	if ( queue == nullptr )
		return;
	queue->cancelAndRefundAllProduction();
	if ( RA3ConstructionQueue *yard = constructionQueueOf( obj ) )
		yard->cancelQueue( queue->getQueueType() );
}

RA3ConstructionQueue *RA3ProductionUpdate::constructionQueueOf( const Object *obj )
{
	if ( obj == nullptr )
		return nullptr;
	for ( BehaviorModule **m = const_cast<Object *>( obj )->getBehaviorModules(); m && *m; ++m )
		if ( const RA3ProductionUpdate *pu = ra3ModuleAs<RA3ProductionUpdate>( *m ) )
			if ( pu->getConstructionQueue() != nullptr )
				return pu->getConstructionQueue();
	return nullptr;
}

Bool RA3ProductionUpdate::paysAsBuilt( const Object *factory )
{
	const Bool payOld = CSE_LOGIC_ENV( "CSE_RA3_PAY_OLD" ) && CSE_LOGIC_ENV( "CSE_RA3_PAY_OLD" )[0] == '1';
	return !payOld && factory && CustomSageRules::ruleSetOf( factory ) == CustomSageRules::RULESET_RA3;
}

Bool RA3ProductionUpdate::upgradePaysAsBuilt( const Object *factory )
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_UPGRADE_PAY_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' ) && factory &&
		CustomSageRules::ruleSetOf( factory ) == CustomSageRules::RULESET_RA3;
}

Bool RA3ProductionUpdate::holdByType()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_PROD_HOLD_SKIP_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3JustBuiltHeldOn()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_JUSTBUILT_HELD_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3SpawnProduceFadeOn()
{
	if ( !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_SPAWN_PRODUCE_FADE_OLD" );
	return !( v != nullptr && v[0] == '1' );
}

static void ra3GiveProduceXP( const RA3ProductionUpdateModuleData *d, Object *factory, Int amount )
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_VET_PRODUCE_XP_OLD" );
	if ( !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || ( v != nullptr && v[0] == '1' ) )
		return;
	if ( d == nullptr || d->m_giveNoXP || factory == nullptr || amount <= 0 )
		return;
	RA3ExperienceTracker *xp = RA3ObjectExtension::experienceTracker(factory);
	if ( xp != nullptr && xp->isAcceptingExperiencePoints() )
		xp->addExperiencePoints( amount, TRUE );
}

//-------------------------------------------------------------------------------------------------
/// 7896A0 (E1): nothing in the queue, every door shut, no model state to change, the first number 1
RA3ProductionUpdate::RA3ProductionUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ),
	  m_specialPowerConstructionCommandButton( nullptr ),
	  m_productionQueue( nullptr ),
	  m_productionQueueTail( nullptr ),
	  m_uniqueID( (ProductionID)1 ),
	  m_productionCount( 0 ),
	  m_constructionCompleteFrame( 0 ),
	  m_doors(),
	  m_flagsDirty( FALSE ),
	  m_constructionQueue( nullptr )
{
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_QUEUE_LEAVE_OLD=1 (and with the older steps): what leaves a queue is gone at once, and the computer player is not told of it
Bool RA3ProductionUpdate::leavesLate()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_QUEUE_LEAVE_OLD" );
	return ownStepsOn() && !( old != nullptr && old[0] == '1' );
}

namespace
{
/// (CE59C0, and each queue's +316) what left a queue this frame
struct LeftEntry
{
	ObjectID factory;
	RA3ProductionUpdate *queue;		///< nullptr: a construction yard's (RA3ConstructionQueue)
	ExitDoorType door;
	AsciiString queueType;
};
std::vector<LeftEntry> theLeft;

/// the computer player whose a building is (his +144)
SkirmishAI *brainOf( const Object *factory )
{
	const Player *owner = factory != nullptr ? factory->getControllingPlayer() : nullptr;
	return owner != nullptr ? owner->getSkirmishAI() : nullptr;
}
}

/// 789BF0 (E1): from now on nothing sees it; the queue is as long as it was, and its door kept, until all the frame's updates are done
void RA3ProductionUpdate::dropEntry( RA3ProductionEntry *entry )
{
	if ( leavesLate() )
	{
		theLeft.push_back( { getObject()->getID(), this, entry->m_type == PRODUCTION_UNIT ? entry->m_exitDoor : DOOR_NONE_AVAILABLE, getQueueType() } );
		countLeft( entry );
		unlinkEntry( entry );
	}
	else
		removeFromProductionQueue( entry );
	deleteInstance( entry );
}

/// (a yard's list: the original has a queue of this kind for each of them)
void RA3ProductionUpdate::noteLeftYard( const Object *yard, const AsciiString &queueType )
{
	if ( leavesLate() )
		theLeft.push_back( { yard->getID(), nullptr, DOOR_NONE_AVAILABLE, queueType } );
}

/// 771BF0 -> 7243D0 (E1), after the updates, before what was destroyed goes: each one's door is free, the queue is shorter, the building no
/// longer looks at work after the last; and its computer player hears of it (890BE0: the building and the queue). 7243D0 also calls 86BF60, slot +12 of
/// whoever listens on CE9188: two do (86C040), the screen's texts (C7ECAC) and the radar (C894D8), and that slot of both is empty (6D8CF0)
void RA3ProductionUpdate::settleQueues()
{
	std::vector<LeftEntry> left;
	left.swap( theLeft );
	for ( const LeftEntry &one : left )
	{
		Object *factory = TheGameLogic->findObjectByID( one.factory );
		if ( factory == nullptr )
			continue;
		if ( one.queue != nullptr )
			one.queue->settleOne( one.door );
		if ( SkirmishAI *brain = brainOf( factory ) )
			brain->onProductionLeft( factory, one.queueType );
	}
}

void RA3ProductionUpdate::settleOne( ExitDoorType door )
{
	if ( door != DOOR_NONE_AVAILABLE )
		if ( ExitInterface *exit = getObject()->getObjectExitInterface() )
			exit->unreserveDoorForExit( door );
	if ( --m_productionCount == 0 && looksAtWork() )
		swapDoorState( MODELCONDITION_ACTIVELY_CONSTRUCTING, -1 );
}

/// (789BF0, E1) the player whose the building is by now makes one aircraft less
void RA3ProductionUpdate::countLeft( const RA3ProductionEntry *entry )
{
	if ( entry->m_type == PRODUCTION_UNIT )
		RA3ParkingPlaceBehavior::aircraftUnqueued( getObject()->getControllingPlayer(), entry->m_objectToProduce );
}

/// its neighbours meet
void RA3ProductionUpdate::unlinkEntry( RA3ProductionEntry *entry )
{
	RA3ProductionEntry *before = static_cast<RA3ProductionEntry *>( entry->m_prev ), *next = after( entry );
	if ( before != nullptr )
		before->m_next = next;
	else
		m_productionQueue = next;
	if ( next != nullptr )
		next->m_prev = before;
	else
		m_productionQueueTail = before;
}

//-------------------------------------------------------------------------------------------------
RA3ProductionUpdate::~RA3ProductionUpdate()
{
	delete m_constructionQueue;
	m_constructionQueue = nullptr;
	theLeft.erase( std::remove_if( theLeft.begin(), theLeft.end(), [this]( const LeftEntry &one ) { return one.queue == this; } ), theLeft.end() );
	while ( RA3ProductionEntry *entry = m_productionQueue )
	{
		// (73DFA0 -> 7243D0, not 789BF0: what was being made stays on its player's count, E2. The building has its player still: 7C2700, its team goes last)
		unlinkEntry( entry );
		settleOne( entry->m_type == PRODUCTION_UNIT ? entry->m_exitDoor : DOOR_NONE_AVAILABLE );
		deleteInstance( entry );
	}
}

void RA3ProductionUpdate::onObjectCreated()
{
	UpdateModule::onObjectCreated();
	if ( getRA3ProductionUpdateModuleData()->m_isConstructionYard && m_constructionQueue == nullptr )
	{
		std::vector<AsciiString> queues;
		for ( BehaviorModule **m = getObject()->getBehaviorModules(); m && *m; ++m )
		{
			if ( const RA3ProductionUpdate *pu = dynamic_cast<const RA3ProductionUpdate *>( *m ) )
			{
				const AsciiString &q = pu->getQueueType();
				if ( !q.isEmpty() && q.compareNoCase( "INVALID" ) != 0 )
					queues.push_back( q );
			}
		}
		if ( queues.empty() )
			queues.push_back( "MAIN_STRUCTURE" );
		m_constructionQueue = new RA3ConstructionQueue( getObject(), queues );
	}
}

//-------------------------------------------------------------------------------------------------
CanMakeType RA3ProductionUpdate::canQueueUpgrade( const UpgradeTemplate * /*upgrade*/ ) const
{
	return CANMAKE_NO_PREREQ;
}

CanMakeType RA3ProductionUpdate::canQueueRA3Upgrade( const RA3UpgradeTemplate *upgrade ) const
{
	if ( upgrade != nullptr && upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER )
	{
		if ( const RA3StorePurchasedUpgradeBehavior *spu = RA3StorePurchasedUpgradeBehavior::of( getObject() ) )
		{
			if ( !spu->hasRoomForUpgrade() || m_productionCount > 0 )
				return CANMAKE_QUEUE_FULL;
		}
	}
	if ( m_productionCount >= getRA3ProductionUpdateModuleData()->m_maxQueueEntries )
		return CANMAKE_QUEUE_FULL;

	return CANMAKE_OK;
}

/// 6F48F0 (E1)
CanMakeType RA3ProductionUpdate::canQueueCreateUnit( const ThingTemplate *unitType ) const
{
	if ( !ownStepsOn() )
		return canQueueCreateUnitOld( unitType );

	const Object *us = getObject();
	const Player *player = us->getControllingPlayer();

	// (+308: put out of work, 7CE7A0, by something its DisabledTypesToProcess does not have)
	DisabledMaskType stopping = us->getDisabledFlags();
	stopping.clear( getDisabledTypesToProcess() );
	if ( stopping.any() || RA3WeaponStatuses::isOn( us, "UNPACKING" ) )
		return CANMAKE_FACTORY_IS_DISABLED;

	// an aircraft of a limited number: the player's places for them, then this building's own
	if ( hasKind( unitType, "LIMITED_PRODUCTION_AIRCRAFT" ) )
	{
		if ( RA3ParkingPlaceBehavior::aircraftSpotsFull( player, unitType ) )
			return CANMAKE_PARKING_PLACES_FULL;
		for ( BehaviorModule **m = us->getBehaviorModules(); *m; ++m )
			if ( ParkingPlaceBehaviorInterface *places = ( *m )->getParkingPlaceBehaviorInterface() )
			{
				if ( places->shouldReserveDoorWhenQueued( unitType ) && !places->hasAvailableSpaceFor( unitType ) )
					return CANMAKE_PARKING_PLACES_FULL;
				break;
			}
	}

	if ( isQueueFull() )
		return CANMAKE_QUEUE_FULL;
	return player != nullptr && !player->canBuildMoreOfType( unitType ) ? CANMAKE_MAXED_OUT_FOR_PLAYER : CANMAKE_OK;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProductionUpdate::queueUpgrade( const UpgradeTemplate * /*upgrade*/ )
{
	return FALSE;
}

/// 7898A0 (E1). What the player may order is his command's to ask (805320)
Bool RA3ProductionUpdate::queueRA3Upgrade( const RA3UpgradeTemplate *upgrade )
{
	if ( !ownStepsOn() )
		return queueRA3UpgradeOld( upgrade );
	if ( upgrade == nullptr )
		return FALSE;

	Object *us = getObject();
	RA3Player *player = RA3Player::of( us->getControllingPlayer() );
	const Bool ofObject = upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT;

	if ( ofObject && ( RA3ObjectExtension::hasUpgrade( us, upgrade ) || !isAffectedBy( upgrade ) ) )
		return FALSE;
	if ( isRA3UpgradeInQueue( upgrade ) )
		return FALSE;
	if ( !ofObject && ( player->hasRA3UpgradeComplete( upgrade ) || player->hasRA3UpgradeInProduction( upgrade ) ) )
		return FALSE;
	if ( !ofObject )
	{
		if ( const RA3StorePurchasedUpgradeBehavior *spu = RA3StorePurchasedUpgradeBehavior::of( us ) )
		{
			if ( !spu->hasRoomForUpgrade() || m_productionCount > 0 )
				return FALSE;
		}
	}
	if ( isQueueFull() )
		return FALSE;

	RA3ProductionEntry *entry = newInstance( RA3ProductionEntry );
	entry->m_type = PRODUCTION_UPGRADE;
	entry->m_ra3UpgradeToResearch = upgrade;
	entry->m_productionID = PRODUCTIONID_INVALID;
	entry->m_cost = upgrade->calcCostToBuild( player );
	entry->m_paysAsBuilt = upgradePaysAsBuilt( us );
	entry->m_paid = upgradePriceAtOnce( upgrade, player, entry->m_paysAsBuilt );
	if ( entry->m_paid > 0 )
	{
		RA3Player::pay( player, entry->m_paid );
		RA3AIPlayer::notePayment( player, nullptr, TRUE, entry->m_paid );
	}

	if ( TheEva && saysStarted( m_productionCount == 0 ) )
		RA3Eva::get()->playRA3Upgrade( upgrade, "productionStarted", player );
	addToProductionQueue( entry );
	player->addRA3Upgrade( upgrade, RA3_UPGRADE_STATUS_IN_PRODUCTION );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProductionUpdate::cancelUpgrade( const UpgradeTemplate * /*upgrade*/ )
{
	return FALSE;
}

Bool RA3ProductionUpdate::cancelRA3Upgrade( const RA3UpgradeTemplate *upgrade )
{
	if ( upgrade == nullptr )
		return FALSE;

	for ( RA3ProductionEntry *production = m_productionQueue; production;
		production = static_cast<RA3ProductionEntry *>( production->m_next ) )
	{
		if ( production->m_type == PRODUCTION_UPGRADE && production->m_ra3UpgradeToResearch == upgrade )
			return cancelUpgrade( production );
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (723F50) its price, once and for all: nothing for a BUILD_FOR_FREE; a PRODUCTION_COST of the building's divides it
Int RA3ProductionUpdate::priceFor( const Object *factory, const ThingTemplate *what )
{
	const Int cost = hasKind( what, "BUILD_FOR_FREE" ) ? 0 : what->calcCostToBuild( factory->getControllingPlayer() );
	const SageAttributeModifierPool *pool = SageAttributeModifierPool::of( factory );
	if ( pool == nullptr || !pool->has( SageAttributeModifierPool::PRODUCTION_COST ) )
		return cost;
	const Real part = pool->multiplier( SageAttributeModifierPool::PRODUCTION_COST );
	return part == 0.0f ? 0x7FFFFFFF : (Int)( INT_TO_REAL( cost ) / part );
}

/// 723F50 (E1), for one unit: five of them (the player's shift) are five calls of the command's. It does not ask whether the
/// player's buildings allow the unit: the update takes it off again (7BA770)
Bool RA3ProductionUpdate::queueCreateUnit( const ThingTemplate *unitType, ProductionID productionID )
{
	if ( !ownStepsOn() )
		return queueCreateUnitOld( unitType, productionID );

	Object *us = getObject();
	Player *player = us->getControllingPlayer();
	const RA3ProductionUpdateModuleData *data = getRA3ProductionUpdateModuleData();

	const CanMakeType can = isQueueFull() ? CANMAKE_QUEUE_FULL : canQueueCreateUnit( unitType );
	if ( can != CANMAKE_OK )
	{
		// (ours: the order's refusal is heard where the interface is not asked first)
		if ( can == CANMAKE_QUEUE_FULL && TheEva )
			RA3Eva::get()->playRA3Of( unitType, "cannotBuildDueToFullBuildQueue", player );
		return FALSE;
	}

	const Int cost = priceFor( us, unitType );

	// a building with places for its units: one of them is kept for this one
	Int door = DOOR_NONE_AVAILABLE;
	for ( BehaviorModule **m = us->getBehaviorModules(); *m; ++m )
	{
		ParkingPlaceBehaviorInterface *places = ( *m )->getParkingPlaceBehaviorInterface();
		if ( places == nullptr )
			continue;
		if ( places->shouldReserveDoorWhenQueued( unitType ) )
		{
			if ( ExitInterface *exit = us->getObjectExitInterface() )
				door = exit->reserveDoorForExit( unitType, nullptr );
			if ( door == DOOR_NONE_AVAILABLE )
				return FALSE;
		}
		break;
	}

	RA3ProductionEntry *entry = newInstance( RA3ProductionEntry );
	entry->m_type = PRODUCTION_UNIT;
	entry->m_objectToProduce = unitType;
	entry->m_productionID = productionID;
	entry->m_exitDoor = (ExitDoorType)door;
	entry->m_productionQuantityTotal = 1;
	entry->m_productionQuantityProduced = 0;
	for ( const QuantityModifier &many : data->m_quantityModifiers )
	{
		const ThingTemplate *named = TheThingFactory->findTemplate( many.m_templateName );
		if ( named != nullptr && named->isEquivalentTo( unitType ) )
		{
			entry->m_productionQuantityTotal = many.m_quantity;
			break;
		}
	}
	entry->m_cost = cost;
	entry->m_paysAsBuilt = paysAsBuilt( us );
	entry->m_paid = entry->m_paysAsBuilt ? 0 : cost;
	if ( entry->m_paid > 0 )
	{
		RA3Player::pay( player, entry->m_paid );
		RA3AIPlayer::notePayment( player, unitType, FALSE, entry->m_paid );
	}

	if ( TheEva && saysStarted( m_productionCount == 0 ) )
		RA3Eva::get()->playRA3Of( unitType, "productionStarted", player );
	if ( door != DOOR_NONE_AVAILABLE )
		RA3ParkingPlaceBehavior::aircraftQueued( player, unitType );
	addToProductionQueue( entry );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (the shared interface's: by its number. The original takes the entry itself, 7993D0)
Bool RA3ProductionUpdate::cancelUnitCreate( ProductionID productionID )
{
	RA3ProductionEntry *entry = m_productionQueue;
	while ( entry != nullptr && entry->m_productionID != productionID )
		entry = after( entry );
	return entry != nullptr && cancelUnitCreate( entry );
}

//-------------------------------------------------------------------------------------------------
/// 6DA780 (E1) with its flag on: from the last one, as many as the queue may hold
void RA3ProductionUpdate::cancelAllUnitsOfType( const ThingTemplate *unitType )
{
	if ( !ownStepsOn() )
	{
		cancelAllUnitsOfTypeOld( unitType );
		return;
	}
	Int left = getRA3ProductionUpdateModuleData()->m_maxQueueEntries;
	for ( RA3ProductionEntry *entry = m_productionQueueTail; entry != nullptr && left != 0; )
	{
		if ( entry->m_type == PRODUCTION_UNIT && unitType->isEquivalentTo( entry->m_objectToProduce ) )
		{
			cancelUnitCreate( entry );
			entry = m_productionQueueTail;		// (from the last again)
			--left;
		}
		else
			entry = static_cast<RA3ProductionEntry *>( entry->m_prev );
	}
}

//-------------------------------------------------------------------------------------------------
static Bool ra3DoorTruncOn()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_DOOR_TRUNC_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
/// a model state goes, another comes, when the update puts them on (+172 and +232, +309)
void RA3ProductionUpdate::swapDoorState( Int gone, Int come )
{
	if ( gone >= 0 )
	{
		m_clearFlags.set( gone, true );
		m_setFlags.set( gone, false );
	}
	if ( come >= 0 )
		m_setFlags.set( come );
	m_flagsDirty = TRUE;
}

/// 70F600 (E1): each door opens, stands open, closes, a time each (longer than it, not as long); held open it goes no further than
/// standing open
void RA3ProductionUpdate::updateDoors()
{
	const RA3ProductionUpdateModuleData *d = getRA3ProductionUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool cut = d->m_doorTimesR4 && ra3DoorTruncOn();		// (its seconds cut to frames)
	const UnsignedInt normalOpens = cut ? d->m_doorOpeningTimeR4 : d->m_doorOpeningTime;
	const UnsignedInt metaOpens = cut ? d->m_doorOpeningTimeMetaUnitR4 : d->m_doorOpeningTimeMetaUnit;
	const UnsignedInt opens = CC3KWBodyFilterExtensions::selectDoorOpeningFrames( getObject(), normalOpens, metaOpens );
	const UnsignedInt stands = cut ? d->m_doorWaitOpenTimeR4 : d->m_doorWaitOpenTime;
	const UnsignedInt closes = cut ? d->m_doorClosingTimeR4 : d->m_doorClosingTime;

	for ( Int i = 0; i < DOOR_COUNT_MAX; ++i )
	{
		DoorInfo &door = m_doors[i];
		if ( door.m_doorOpenedFrame != 0 )
		{
			if ( now - door.m_doorOpenedFrame > opens )
			{
				door.m_doorOpenedFrame = 0;
				door.m_doorWaitOpenFrame = now;
				swapDoorState( theOpeningFlags[i], theWaitingOpenFlags[i] );
			}
		}
		else if ( door.m_doorWaitOpenFrame != 0 )
		{
			if ( now - door.m_doorWaitOpenFrame > stands && !door.m_holdOpen )
			{
				door.m_doorWaitOpenFrame = 0;
				door.m_doorClosedFrame = now;
				swapDoorState( theWaitingOpenFlags[i], theClosingFlags[i] );
			}
		}
		else if ( door.m_doorClosedFrame != 0 && !door.m_holdOpen && now - door.m_doorClosedFrame > closes )
		{
			door.m_doorClosedFrame = 0;
			swapDoorState( theClosingFlags[i], -1 );
			CC3KWBodyFilterExtensions::syncMetaUnitDoorBuildModelCondition( getObject(), nullptr );
		}
	}
}

/// 7BA770's door for a unit that is done: it opens, is kept open, or opens again as it was closing; TRUE: open now, or there is none
Bool RA3ProductionUpdate::doorStandsOpenFor( Int exitDoor, UnsignedInt now )
{
	if ( getRA3ProductionUpdateModuleData()->m_numDoorAnimations <= 0 || exitDoor < 0 || exitDoor >= DOOR_COUNT_MAX )
		return TRUE;
	DoorInfo &door = m_doors[exitDoor];
	if ( door.m_doorWaitOpenFrame != 0 )
		door.m_doorWaitOpenFrame = now;
	else if ( door.m_doorOpenedFrame == 0 && door.m_doorClosedFrame == 0 )
	{
		door.m_doorOpenedFrame = now;
		swapDoorState( -1, theOpeningFlags[exitDoor] );
	}
	else if ( door.m_doorClosedFrame != 0 )
	{
		door.m_doorWaitOpenFrame = now;
		swapDoorState( theOpeningFlags[exitDoor], -1 );
		swapDoorState( theClosingFlags[exitDoor], theWaitingOpenFlags[exitDoor] );
	}
	return door.m_doorWaitOpenFrame != 0;
}

//-------------------------------------------------------------------------------------------------
static Bool ra3DepQueueCancelOn()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_DEP_QUEUE_CANCEL_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3UpgradeFloatSumOn()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_PROD_FLOATSUM_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3UnitFloatSumOn()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_UNIT_FLOATSUM_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3AttrModProductionOn()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_ATTRMOD_PRODUCTION_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3DepQueueTailOn()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_DEP_QUEUE_TAIL_OLD" );
	return ra3DepQueueCancelOn() && !( v != nullptr && v[0] == '1' );
}

static Int ra3UnitDepCode( const Player *player, const Object *factory, const ThingTemplate *unit )
{
	const RA3GameDependency *dep = RA3GameDependency::findForTemplate( unit );
	if ( dep == nullptr || dep->isEmpty() )
		return 0;
	// (4E2C10, 4DEA60, E1) what it needs of upgrades before its buildings: one whose tech building is out of work waits (6), whatever else is missing.
	// CSE_RA3_DEP_CODE_ORDER_OLD=1: the buildings first, as before
	const char *orderOld = CSE_LOGIC_ENV( "CSE_RA3_DEP_CODE_ORDER_OLD" );
	if ( Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !( orderOld != nullptr && orderOld[0] == '1' ) )
		return dep->evaluate( factory, player );
	for ( const AsciiString &reqName : dep->getRequiredObjects() )
	{
		const ThingTemplate *tt = TheThingFactory ? TheThingFactory->findTemplate( reqName, FALSE ) : nullptr;
		Int count = 0;
		if ( tt && player )
			RA3Player::of(player)->ra3DepCountObjects( 1, &tt, &count, FALSE, !TheGlobalData->m_ra3Only );
		if ( count == 0 )
			return RA3GameDependency::DEP_MISSING_REQUIRED_OBJECT;
	}
	const Int upgCode = dep->evaluateNeededUpgrades( player, factory );
	if ( upgCode != 0 )
		return upgCode;
	if ( !dep->evaluateForPlayer( player ) || !dep->evaluateForProducer( factory ) )
		return 1;
	return 0;
}

static Bool ra3Code6( const Player *player, const Object *factory, const ProductionEntry *e )
{
	if ( !RA3TechUpgradeReceiver::ra3TechSourceOn() || e->getProductionType() != PRODUCTION_UNIT || !e->getProductionObject() )
		return FALSE;
	const ThingTemplate *unit = e->getProductionObject();
	const RA3GameDependency *dep = RA3GameDependency::findForTemplate( unit );
	if ( dep == nullptr )
		return FALSE;
	return dep->evaluateNeededUpgrades( player, factory ) == RA3GameDependency::DEP_TECH_SOURCE_BROKEN &&
		ra3UnitDepCode( player, factory, unit ) == RA3GameDependency::DEP_TECH_SOURCE_BROKEN;
}

static Bool ra3UnitDepFails( const Player *player, const Object *factory, const ThingTemplate *unit )
{
	if ( unit == nullptr || RA3GameObjectTemplate::buildableOf( unit ) == BSTATUS_IGNORE_PREREQUISITES )
		return FALSE;
	const RA3GameDependency *dep = RA3GameDependency::findForTemplate( unit );
	if ( dep == nullptr || dep->isEmpty() )
		return FALSE;
	if ( RA3TechUpgradeReceiver::ra3TechSourceOn() && ra3UnitDepCode( player, factory, unit ) == RA3GameDependency::DEP_TECH_SOURCE_BROKEN )
		return FALSE;
	return !dep->evaluateForPlayer( player ) || !dep->evaluateForProducer( factory );
}

//-------------------------------------------------------------------------------------------------
/// 779470: a module of the building's takes the upgrade and the upgrade's own conditions hold
Bool RA3ProductionUpdate::isAffectedBy( const RA3UpgradeTemplate *upgrade ) const
{
	return upgrade->allows( getObject() ) && RA3ObjectExtension::affectedByUpgrade( getObject(), upgrade );
}

/// 6F4BA0: the first entry that is worked on: not one on hold, nor a unit whose tech building is there but out of work (code 6)
RA3ProductionEntry *RA3ProductionUpdate::currentEntry() const
{
	RA3ProductionEntry *entry = m_productionQueue;
	while ( entry != nullptr && ( entry->m_onHold || ra3Code6( getObject()->getControllingPlayer(), getObject(), entry ) ) )
		entry = after( entry );
	return entry;
}

/// 7BA770, before a unit is worked on. A unit whose conditions no longer hold takes the last entry of the queue off for which the same is
/// true (code 6 is none), an aircraft without a place for it goes itself; one the player may not build now waits. TRUE: go on
Bool RA3ProductionUpdate::mayWorkOnUnit( RA3ProductionEntry *entry )
{
	const Object *us = getObject();
	Player *player = us->getControllingPlayer();
	const ThingTemplate *unit = entry->m_objectToProduce;

	if ( RA3GameObjectTemplate::buildableOf( unit ) == BSTATUS_YES && ra3UnitDepCode( player, us, unit ) != 0 )
		for ( RA3ProductionEntry *last = m_productionQueueTail; last != nullptr; last = static_cast<RA3ProductionEntry *>( last->m_prev ) )
		{
			const Int code = last->m_type == PRODUCTION_UNIT ? ra3UnitDepCode( player, us, last->m_objectToProduce ) : 0;
			if ( code != 0 && code != RA3GameDependency::DEP_TECH_SOURCE_BROKEN )
			{
				cancelUnitCreate( last );
				return FALSE;
			}
		}

	if ( hasKind( unit, "LIMITED_PRODUCTION_AIRCRAFT" ) && RA3ParkingPlaceBehavior::aircraftSpotsExceeded( player ) )
	{
		cancelUnitCreate( entry );
		return FALSE;
	}

	return mayBuildNow( us, unit );
}

/// 4E2C10 (E1): 0, its GameDependency holds for that building; else what of it does not
Int RA3ProductionUpdate::conditionCodeOf( const Object *factory, const ThingTemplate *what )
{
	return ra3UnitDepCode( factory->getControllingPlayer(), factory, what );
}

/// 8451F0 (E1): allowed by the scripts, and of a UNIQUE_UNIT there is none yet (844DF0 with 1 and 0: whatever lives counts). CSE_RA3_UNIQUE_COUNT_OLD=1:
/// only a building, and one that works
Bool RA3ProductionUpdate::mayBuildNow( const Object *factory, const ThingTemplate *what )
{
	const Player *player = factory->getControllingPlayer();
	if ( hasKind( factory->getTemplate(), "IGNORE_CAN_NOT_BUILD" ) )
		return TRUE;
	if ( !player->allowedToBuild( what ) )
		return FALSE;
	Int there = 0;
	const char *countOld = CSE_LOGIC_ENV( "CSE_RA3_UNIQUE_COUNT_OLD" );
	if ( Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !( countOld != nullptr && countOld[0] == '1' ) )
		return !hasKind( what, "UNIQUE_UNIT" ) || !RA3Player::of( player )->ownsAny( what );
	if ( hasKind( what, "UNIQUE_UNIT" ) )
		RA3Player::of( player )->ra3DepCountObjects( 1, &what, &there, FALSE, FALSE );
	return there == 0;
}

/// 6F4C30: the frames it takes in all, by the player's rate and the building's PRODUCTION
static Int framesAt( const Object *factory, Int frames )
{
	const SageAttributeModifierPool *pool = ra3AttrModProductionOn() ? SageAttributeModifierPool::of( factory ) : nullptr;
	if ( pool == nullptr || !pool->has( SageAttributeModifierPool::PRODUCTION ) )
		return frames;
	return (Int)( INT_TO_REAL( frames ) / pool->multiplier( SageAttributeModifierPool::PRODUCTION ) );
}

Int RA3ProductionUpdate::framesFor( const Object *factory, const ThingTemplate *what )
{
	return framesAt( factory, what->calcTimeToBuild( factory->getControllingPlayer() ) );
}

Int RA3ProductionUpdate::framesFor( const RA3ProductionEntry *entry ) const
{
	return entry->m_type == PRODUCTION_UNIT ? framesFor( getObject(), entry->m_objectToProduce )
		: framesAt( getObject(), entry->m_ra3UpgradeToResearch->calcTimeToBuild( getObject()->getControllingPlayer() ) );
}

/// 70F440 (E1): MiscEvaEvents' BuildQueuePausedDueToFunds, to the player who watches. CSE_RA3_EVA_FUNDS_OLD=1: nothing said, as before
void RA3ProductionUpdate::sayNoMoney( const Player *player )
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_EVA_FUNDS_OLD" );
	if ( !Sage::tiberiumGame() && RA3Eva::get() != nullptr && player == rts::getObservedOrLocalPlayer() && !( old != nullptr && old[0] == '1' ) )
		RA3Eva::get()->playRA3Misc( "BuildQueuePausedDueToFunds" );
}

/// 70F440 (E1): the next frame's part of it, paid for: what its share of the price (rounded up) has over what was paid. Not enough money
/// for that: FALSE, and nothing of it is made
Bool RA3ProductionUpdate::payNextFrame( RA3ProductionEntry *entry, Real step )
{
	Real percent = entry->m_percentComplete + step;
	if ( percent >= 100.0f )
		percent = 100.0f;
	Real share = INT_TO_REAL( entry->m_cost ) * percent;
	share *= 0.01f;
	Int due = (Int)(Real)ceil( (double)share );
	if ( due > entry->m_cost )
		due = entry->m_cost;
	if ( entry->m_paid < due )
	{
		Money *money = getObject()->getControllingPlayer()->getMoney();
		const Int part = due - entry->m_paid;
		if ( money->countMoney() < (UnsignedInt)part )
		{
			sayNoMoney( getObject()->getControllingPlayer() );
			return FALSE;
		}
		RA3Player::pay( getObject()->getControllingPlayer(), part, FALSE );
		RA3AIPlayer::notePayment( getObject()->getControllingPlayer(), entry->m_objectToProduce, entry->m_type == PRODUCTION_UPGRADE, part );
		entry->m_paid += part;
	}
	entry->m_percentComplete = percent;
	return TRUE;
}

/// 7BA770 (E1), step by step: the entry it works on, the doors, the model states that changed, whether it may go on, its frame's price, a
/// frame's work; a thing that is done comes out (an upgrade is given), when a door takes it
UpdateSleepTime RA3ProductionUpdate::update()
{
	if ( !ownStepsOn() )
		return updateOld();

	Object *us = getObject();
	// (the yard's own lists: RA3ConstructionQueue)
	if ( m_constructionQueue != nullptr && m_constructionQueue->isAwake() && !us->getDisabledFlags().any() )
		m_constructionQueue->stepUpdate();

	const RA3ProductionUpdateModuleData *d = getRA3ProductionUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	RA3ProductionEntry *entry = currentEntry();
	CC3KWBodyFilterExtensions::syncMetaUnitQueueModelCondition(
		us, ( entry != nullptr && entry->m_type == PRODUCTION_UNIT ) ? entry->m_objectToProduce : nullptr );
	if ( d->m_numDoorAnimations > 0 )
		updateDoors();
	if ( m_constructionCompleteFrame != 0 && now - m_constructionCompleteFrame > d->m_constructionCompleteDuration )
		m_constructionCompleteFrame = 0;
	if ( m_flagsDirty )
	{
		if ( Drawable *draw = us->getDrawable() )
			draw->clearAndSetModelConditionFlags( m_clearFlags, m_setFlags );
		m_clearFlags.clear();
		m_setFlags.clear();
		m_flagsDirty = FALSE;
	}

	if ( entry == nullptr || us->testStatus( OBJECT_STATUS_SOLD ) )
		return UPDATE_SLEEP_NONE;
	Player *player = us->getControllingPlayer();
	if ( player == nullptr )
	{
		dropEntry( entry );
		return UPDATE_SLEEP_NONE;
	}

	if ( entry->m_type == PRODUCTION_UNIT )
	{
		if ( !mayWorkOnUnit( entry ) )
			return UPDATE_SLEEP_NONE;
	}
	else if ( entry->m_ra3UpgradeToResearch->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && !isAffectedBy( entry->m_ra3UpgradeToResearch ) )
	{
		cancelUpgrade( entry );
		return UPDATE_SLEEP_NONE;
	}

	const Int frames = framesFor( entry );
	const Real step = 100.0f / INT_TO_REAL( frames < 1 ? 1 : frames );		// (6F4870)
	const Bool wasDone = entry->m_percentComplete >= 100.0f;
	if ( !payNextFrame( entry, step ) )
		return UPDATE_SLEEP_NONE;
	++entry->m_framesUnderConstruction;
	if ( entry->m_cost == 0 )		// (what costs nothing takes half the time)
		entry->m_percentComplete += step;
	if ( entry->m_percentComplete < 100.0f )
		return UPDATE_SLEEP_NONE;
	if ( !wasDone )
		tellFinished( entry );
	if ( !wasDone && entry->m_type == PRODUCTION_UNIT && !hasKind( entry->m_objectToProduce, "ACTIVATE_AFTER_UNPACK" ) && TheEva )
		RA3Eva::get()->playRA3Of( entry->m_objectToProduce, "productionComplete", player );

	if ( entry->m_type == PRODUCTION_UPGRADE )
	{
		giveResearched( entry );
		return UPDATE_SLEEP_NONE;
	}

	ExitInterface *exit = us->getObjectExitInterface();
	if ( exit == nullptr )
	{
		dropEntry( entry );
		return UPDATE_SLEEP_NONE;
	}
	if ( entry->m_exitDoor == DOOR_NONE_AVAILABLE )
		entry->m_exitDoor = exit->reserveDoorForExit( entry->m_objectToProduce, nullptr );
	if ( entry->m_exitDoor == DOOR_NONE_AVAILABLE )
		return UPDATE_SLEEP_NONE;
	CC3KWBodyFilterExtensions::syncMetaUnitDoorBuildModelCondition( us, entry->m_objectToProduce );
	const Bool open = doorStandsOpenFor( entry->m_exitDoor, now );
	if ( m_constructionCompleteFrame == 0 )
	{
		m_constructionCompleteFrame = now;
		m_flagsDirty = TRUE;
	}
	if ( open )
		makeUnit( entry, exit );
	return UPDATE_SLEEP_NONE;
}

/// 7BA770 (E1), as it is done: its computer player hears of it. (The engine's own AI first, 838BB0 -> 7F8630, for a building of its build list
/// that a yard has made: ours puts those down itself, without a queue, and there is nothing it could take)
void RA3ProductionUpdate::tellFinished( const RA3ProductionEntry *entry )
{
	SkirmishAI *brain = leavesLate() ? brainOf( getObject() ) : nullptr;
	if ( brain != nullptr )
		brain->onProductionFinished( getObject(), entry->m_objectToProduce, entry->m_ra3UpgradeToResearch, entry->m_productionID );
}

/// (86BE10: the command bar and the radar hear of an upgrade that is done, A8B430 and B18A90, E1) one of the local player's: its message, its
/// announcement, its two sounds, a point on the radar. Then its UpgradeFX. CSE_RA3_UPGRADE_SHOWN_OLD=1: the announcement only, and only for a
/// PLAYER upgrade
static Bool showsResearched()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_UPGRADE_SHOWN_OLD" );
	return !( old != nullptr && old[0] == '1' );
}

static void showResearched( Object *us, const RA3UpgradeTemplate *upgrade )
{
	if ( us->isLocallyViewed() )
	{
		UnicodeString text;
		const UnicodeString name = upgrade->getDisplayName().isEmpty() ? UnicodeString::TheEmptyString : TheGameText->fetch( upgrade->getDisplayName() );
		text.format( TheGameText->fetch( "UPGRADE:UpgradeComplete" ), name.str() );
		TheInGameUI->message( text );
		if ( TheEva != nullptr )
		{
			if ( upgrade->getResearchCompleteEvaEvent().isNotEmpty() )
				RA3Eva::get()->playRA3( upgrade->getResearchCompleteEvaEvent() );
			else
				TheEva->setShouldPlay( EVA_UpgradeComplete );
		}
		for ( const AudioEventRTS *sound : { upgrade->getResearchCompleteSound(), upgrade->getUnitSpecificSound() } )
		{
			AudioEventRTS its = *sound;
			if ( !TheAudio->isValidAudioEvent( &its ) )
				continue;
			its.setObjectID( us->getID() );
			TheAudio->addAudioEvent( &its );
		}
		TheRadar->createEvent( us->getPosition(), RADAR_EVENT_UPGRADE );
	}
	if ( upgrade->getUpgradeFXId() != 0 && TheSageFXListStore != nullptr )
		SageFXList::doFXObj( TheSageFXListStore->findFXListById( upgrade->getUpgradeFXId() ), us );
}

/// 7BA770, an upgrade that is done
void RA3ProductionUpdate::giveResearched( RA3ProductionEntry *entry )
{
	Object *us = getObject();
	Player *player = us->getControllingPlayer();
	const RA3UpgradeTemplate *upgrade = entry->m_ra3UpgradeToResearch;

	ra3GiveProduceXP( getRA3ProductionUpdateModuleData(), us, upgrade->calcCostToBuild( nullptr ) );
	TheScriptEngine->notifyOfCompletedUpgrade( player->getPlayerIndex(), upgrade->getUpgradeName(), us->getID() );
	if ( showsResearched() )
		showResearched( us, upgrade );
	if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT )
		RA3ObjectExtension::giveUpgrade( us, upgrade );
	else
	{
		RA3Player::of( player )->addRA3Upgrade( upgrade, RA3_UPGRADE_STATUS_COMPLETE );
		if ( RA3StorePurchasedUpgradeBehavior *spu = RA3StorePurchasedUpgradeBehavior::of( us ) )
			spu->recordPurchasedUpgrade( upgrade );
		if ( TheEva && us->isLocallyViewed() && !showsResearched() )
		{
			if ( upgrade->getResearchCompleteEvaEvent().isNotEmpty() )
				RA3Eva::get()->playRA3( upgrade->getResearchCompleteEvaEvent() );
			else
				TheEva->setShouldPlay( EVA_UpgradeComplete );
		}
	}
	if ( TheControlBar && TheInGameUI && TheInGameUI->getFirstSelectedDrawable() )
		TheControlBar->markUIDirty();
	dropEntry( entry );
}

/// 7BA770, a unit that is done, its door open: one unit an entry. Made, its price and maker noted, the building's experience, the upgrades
/// it hands on, put where units come out, its player told, its creation done, the building's stance, held while it stands up
/// (JustBuiltTime), then out of the door
void RA3ProductionUpdate::makeUnit( RA3ProductionEntry *entry, ExitInterface *exit )
{
	const RA3ProductionUpdateModuleData *d = getRA3ProductionUpdateModuleData();
	Object *us = getObject();
	Player *player = us->getControllingPlayer();
	const ThingTemplate *what = entry->m_objectToProduce;
	const UnsignedInt now = TheGameLogic->getFrame();

	Coord3D at = *us->getPosition();
	Bool placed = exit->getExitPosition( at );
	for ( BehaviorModule **m = us->getBehaviorModules(); *m && !placed; ++m )		// (71CAD0: an airfield without a helipad: where it stands)
		if ( ( *m )->getParkingPlaceBehaviorInterface() != nullptr )
		{
			at = *us->getPosition();
			placed = TRUE;
		}
	Object *unit = TheThingFactory->newObject( what, RA3Player::factoryTeam( us ) );
	if ( unit == nullptr )
	{
		dropEntry( entry );
		return;
	}
	if ( placed && RA3Pathfinder::get() != nullptr )
		RA3Pathfinder::get()->ra3ClaimBirthPlace( unit, at );		// (7BAFF9: 73E390 is given the place)
	// (7BA770, E1) made with status 149: on till it is out on its path (7F5C30) or takes off (8006A0). CSE_RA3_MADE149_OLD=1: not, as before
	const char *no149 = CSE_LOGIC_ENV("CSE_RA3_MADE149_OLD");
	if ( Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !( no149 != nullptr && no149[0] == '1' ) )
		RA3WeaponStatuses::set( unit, "IS_MOVING_TO_RALLY_POINT", TRUE );
	if ( RA3ObjectExtension::purchasePriceOn() )
		RA3ObjectExtension::setPurchasePrice( unit, (Real)entry->m_cost );
	unit->setProducer( us );

	ra3GiveProduceXP( d, us, RA3ObjectResourceInfo::of( what ).getBuildCost() );
	for ( const std::pair<AsciiString, AsciiString> &give : d->m_giveUpgrades )
	{
		const RA3UpgradeTemplate *had = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade( give.first ) : nullptr;
		const RA3UpgradeTemplate *given = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade( give.second ) : nullptr;
		if ( had != nullptr && given != nullptr && ( RA3ObjectExtension::hasUpgrade( us, had ) || RA3Player::of( player )->hasRA3UpgradeComplete( had ) ) )
			RA3ObjectExtension::giveUpgrade( unit, given );
	}

	if ( placed )
	{
		unit->setOrientation( us->getOrientation() );
		Real seaZ;
		if ( TheTerrainLogic->isUnderwater( at.x, at.y, &seaZ ) )
			at.z = seaZ;
		unit->setPosition( &at );
	}
	const Real standsUp = RA3GameObjectTemplate::of( what ).getJustBuiltTime();
	Coord3D way;
	if ( standsUp > 0.0f && exit->getNaturalRallyPoint( way, TRUE ) )
		clearWayOut( unit, *us->getPosition(), way );

	AudioEventRTS made = *what->getVoiceCreated();
	made.setObjectID( unit->getID() );
	TheAudio->addAudioEvent( &made );
	player->onUnitCreated( us, unit );
	for ( BehaviorModule **m = unit->getBehaviorModules(); *m; ++m )		// (727270)
		if ( CreateModuleInterface *create = ( *m )->getCreate() )
			create->onBuildComplete();
	RA3Scripts::notifyObjectReady( unit );
	if ( entry->m_productionQuantityProduced == 0 )
	{
		AudioEventRTS voice = *what->getPerUnitSound( "VoiceCreate" );
		voice.setObjectID( unit->getID() );
		TheAudio->addAudioEvent( &voice );
	}
	if ( const RA3StancesBehavior *ours = RA3StancesBehavior::of( us ) )		// (771F40)
		if ( RA3StancesBehavior *its = RA3StancesBehavior::of( unit ) )
			its->setStance( ours->currentStance() );

	const Int held = ra3JustBuiltHeldOn() ? (Int)( standsUp * 15.0f ) : 0;		// (4D45D0: cut)
	if ( held > 0 )
	{
		RA3WeaponStatuses::setTimedCondition( unit, MODELCONDITION_JUST_BUILT, now + held );
		unit->setDisabledUntil( DISABLED_HELD, now + held );
	}
	RA3WeaponStatuses::setTimedCondition( unit, MODELCONDITION_COMING_OUT_OF_FACTORY, now + LOGICFRAMES_PER_SECOND );
	if ( d->m_newObjectFadeInFrames > 0 && ra3SpawnProduceFadeOn() )
		if ( Drawable *draw = unit->getDrawable() )
			draw->fadeIn( d->m_newObjectFadeInFrames );

	exit->exitObjectViaDoor( unit, entry->m_exitDoor );
	entry->oneProductionSuccessful();
	entry->m_exitDoor = DOOR_NONE_AVAILABLE;
	dropEntry( entry );
}

/// 6A0570 -> 69F2F0 -> 69ACC0 -> 697FE0 (E1): the friends standing in the cells between the building and where a unit that stands up first
/// will come out are told to go: in each cell the first that may. Not one that is on its way and either goes out of this one's way
/// already or has its goal clear of that place, not one that moves for no one or that is packing or unpacking
void RA3ProductionUpdate::clearWayOut( Object *unit, const Coord3D &from, const Coord3D &to )
{
	RA3Pathfinder *grid = RA3Pathfinder::get();
	if ( grid == nullptr || !grid->claimsOn() )
		return;
	const Int layer = unit->getLayer() != LAYER_GROUND ? (Int)unit->getLayer() : (Int)TheTerrainLogic->getLayerForDestination( &to );
	const ObjectID passes = unit->getAI() ? unit->getAI()->getIgnoredObstacleID() : INVALID_ID;
	const Real radius = unit->getGeometryInfo().getBoundingCircleRadius();
	RA3PathGrid::ra3WalkLine( (Int)( from.x * 0.05f ), (Int)( from.y * 0.05f ), (Int)( to.x * 0.05f ), (Int)( to.y * 0.05f ), [&]( Int x, Int y ) -> Bool
	{
		if ( grid->ra3CellL( layer, x, y ) == nullptr )
			return TRUE;
		Object *there[32];
		const Int n = grid->claimsInCell( layer, x, y, RA3PathGrid::CLAIM_POS, there, ARRAY_SIZE( there ) );
		for ( Int i = 0; i < n; ++i )
		{
			Object *friendly = there[i];
			AIUpdateInterface *ai = friendly->getAI();
			if ( friendly == unit || friendly->getID() == passes || ai == nullptr || unit->getRelationship( friendly ) != ALLIES )
				continue;
			if ( RA3Push::stillMoving( friendly ) )
			{
				const Coord3D *goal = SageStateKernel::point( *ai->getRootStateMachine() );
				const Real dx = goal->x - to.x, dy = goal->y - to.y, dz = goal->z - to.z;
				if ( ai->isMovingAwayFrom( unit ) || dx * dx + dy * dy + dz * dz >= radius * radius )
					continue;
			}
			if ( hasKind( friendly->getTemplate(), "MOVE_FOR_NOONE" ) ||
					RA3WeaponStatuses::isOn( friendly, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING" ) )
				continue;
			ai->aiMoveAwayFromUnit( unit, CMD_FROM_AI );
			break;
		}
		return FALSE;
	} );
}

//-------------------------------------------------------------------------------------------------
/// its ACTIVELY_CONSTRUCTING
Bool RA3ProductionUpdate::looksAtWork() const
{
	const Drawable *draw = getObject()->getDrawable();
	return draw != nullptr && draw->getModelConditionFlags().test( MODELCONDITION_ACTIVELY_CONSTRUCTING );
}

/// 70F910 (E1): the last one; the first makes the building look at work
void RA3ProductionUpdate::addToProductionQueue( RA3ProductionEntry *production )
{
	if ( m_productionQueue == nullptr )
		m_productionQueue = production;
	if ( RA3ProductionEntry *last = m_productionQueueTail )
	{
		last->m_next = production;
		production->m_prev = last;
	}
	m_productionQueueTail = production;
	++m_productionCount;
	if ( !looksAtWork() )
	{
		m_setFlags.set( MODELCONDITION_ACTIVELY_CONSTRUCTING );
		m_flagsDirty = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
/// 7243D0 at once (CSE_RA3_QUEUE_LEAVE_OLD=1, the older steps, and as the building goes)
void RA3ProductionUpdate::removeFromProductionQueue( RA3ProductionEntry *production )
{
	countLeft( production );
	unlinkEntry( production );
	settleOne( production->m_type == PRODUCTION_UNIT ? production->m_exitDoor : DOOR_NONE_AVAILABLE );
}

//-------------------------------------------------------------------------------------------------
/// 799250 (E1), its second press: what was paid comes back; nothing at all when the player does not have it in the making
Bool RA3ProductionUpdate::cancelUpgrade( RA3ProductionEntry *production )
{
	if ( !ownStepsOn() )
		return cancelUpgradeOld( production );
	RA3Player *player = RA3Player::of( getObject()->getControllingPlayer() );
	const RA3UpgradeTemplate *upgrade = production->m_ra3UpgradeToResearch;
	const Bool ofPlayer = upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER;
	if ( ofPlayer && !player->hasRA3UpgradeInProduction( upgrade ) )
		return FALSE;
	RA3Player::payBack( player, production->m_paid, TRUE, FALSE );
	dropEntry( production );
	if ( ofPlayer )
		player->removeRA3Upgrade( upgrade );
	if ( TheEva )
		RA3Eva::get()->playRA3Upgrade( upgrade, "buildCancelled", player );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// 7993D0 (E1), for what is not put down yet: what was paid comes back, the player hears it, it is off the queue
Bool RA3ProductionUpdate::cancelUnitCreate( RA3ProductionEntry *production )
{
	if ( !ownStepsOn() )
		return cancelUnitCreateOld( production );
	Player *player = getObject()->getControllingPlayer();
	RA3Player::payBack( player, production->m_paid, TRUE, FALSE );
	if ( TheEva )
		RA3Eva::get()->playRA3Of( production->m_objectToProduce, "buildCancelled", player );
	if ( SkirmishAI *brain = leavesLate() ? brainOf( getObject() ) : nullptr )		// (88E7F0, 88E7B0)
		brain->onProductionCancelled( getObject(), production->m_objectToProduce, production->m_productionID );
	dropEntry( production );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProductionUpdate::isUpgradeInQueue( const UpgradeTemplate * /*upgrade*/ ) const
{
	return FALSE;
}

/// 6DA8B0 (E1), one on hold too
Bool RA3ProductionUpdate::isRA3UpgradeInQueue( const RA3UpgradeTemplate *upgrade ) const
{
	const RA3ProductionEntry *entry = m_productionQueue;
	while ( entry != nullptr && !( entry->m_type == PRODUCTION_UPGRADE && entry->m_ra3UpgradeToResearch == upgrade ) )
		entry = after( entry );
	return entry != nullptr;
}

/// 6DAA00, 6DA930 (E1): with its variants
UnsignedInt RA3ProductionUpdate::countUnitTypeInQueue( const ThingTemplate *unitType ) const
{
	const Bool variants = ownStepsOn();
	UnsignedInt n = 0;
	for ( const RA3ProductionEntry *entry = m_productionQueue; entry != nullptr; entry = after( entry ) )
		if ( entry->m_type == PRODUCTION_UNIT && ( variants ? unitType->isEquivalentTo( entry->m_objectToProduce ) : entry->m_objectToProduce == unitType ) )
			++n;
	return n;
}

void RA3ProductionUpdate::onDie( const DamageInfo *damageInfo )
{
	if ( m_constructionQueue != nullptr )
		m_constructionQueue->onDie( damageInfo );
	cancelAndRefundAllProduction();
}

/// 6DA9A0 (E1): the queue from its head; an upgrade the player does not have in the making stays (799250)
void RA3ProductionUpdate::cancelAndRefundAllProduction()
{
	if ( !ownStepsOn() )
	{
		cancelAndRefundAllProductionOld();
		return;
	}
	for ( RA3ProductionEntry *entry = m_productionQueue, *next; entry != nullptr; entry = next )
	{
		next = after( entry );
		if ( entry->m_type == PRODUCTION_UNIT )
			cancelUnitCreate( entry );
		else
			cancelUpgrade( entry );
	}
}

//-------------------------------------------------------------------------------------------------
const char *RA3ProductionUpdate::hold( const ThingTemplate *unitType, const RA3UpgradeTemplate *upgrade, Bool onHold )
{
	if ( unitType && holdByType() )
	{
		Int changed = 0;
		Int found = 0;
		for ( RA3ProductionEntry *production = m_productionQueue; production;
			production = static_cast<RA3ProductionEntry *>( production->m_next ) )
		{
			if ( production->m_type != PRODUCTION_UNIT || !production->m_objectToProduce->isEquivalentTo( unitType ) )
				continue;
			++found;
			if ( onHold ? ( production->m_onHold || production->m_percentComplete >= 100.0f ) : !production->m_onHold )
				continue;
			production->m_onHold = onHold;
			if ( onHold && changed == 0 && TheEva )
				RA3Eva::get()->playRA3Of( production->m_objectToProduce, "buildOnHold", getObject()->getControllingPlayer() );
			++changed;
		}
		if ( changed > 0 )
			return nullptr;
		if ( !onHold )
			return found > 0 ? "not on hold" : "not making it";
		for ( RA3ProductionEntry *production = m_productionQueueTail; production;
			production = static_cast<RA3ProductionEntry *>( production->m_prev ) )
			if ( production->m_type == PRODUCTION_UNIT && production->m_objectToProduce->isEquivalentTo( unitType ) )
				return cancelUnitCreate( production ) ? nullptr : "it cannot be taken off";
		return "not making it";
	}
	for ( RA3ProductionEntry *production = m_productionQueue; production;
		production = static_cast<RA3ProductionEntry *>( production->m_next ) )
	{
		const Bool match = unitType
			? production->m_type == PRODUCTION_UNIT && production->m_objectToProduce->isEquivalentTo( unitType )
			: upgrade && production->m_type == PRODUCTION_UPGRADE && production->m_ra3UpgradeToResearch == upgrade;
		if ( !match )
			continue;
		if ( production->m_onHold == onHold )
			return onHold ? "on hold already" : "not on hold";
		production->m_onHold = onHold;
		if ( onHold && TheEva && production->m_type == PRODUCTION_UNIT )
			RA3Eva::get()->playRA3Of( production->m_objectToProduce, "buildOnHold", getObject()->getControllingPlayer() );
		else if ( onHold && TheEva && production->m_type == PRODUCTION_UPGRADE )
			RA3Eva::get()->playRA3Upgrade( production->m_ra3UpgradeToResearch, "buildOnHold", getObject()->getControllingPlayer() );
		return nullptr;
	}
	return "not making it";
}

//-------------------------------------------------------------------------------------------------
/// 70F9D0 (E1): one that is shut opens
void RA3ProductionUpdate::setHoldDoorOpen( ExitDoorType exitDoor, Bool holdIt )
{
	if ( exitDoor < DOOR_1 || exitDoor >= DOOR_COUNT_MAX )
		return;
	DoorInfo &door = m_doors[exitDoor];
	door.m_holdOpen = holdIt;
	const Bool shut = door.m_doorOpenedFrame == 0 && door.m_doorWaitOpenFrame == 0 && door.m_doorClosedFrame == 0;
	if ( holdIt && shut )
	{
		door.m_doorOpenedFrame = TheGameLogic->getFrame();
		swapDoorState( -1, theOpeningFlags[exitDoor] );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/// 771F70's loop over its entries, one of them: what it is by its name, then its numbers. (Ours is another format: the doors' and the
/// frames' counts are this game's)
void RA3ProductionUpdate::xferEntry( Xfer *xfer, RA3ProductionEntry *entry, XferVersion version )
{
	const Bool loads = xfer->getXferMode() != XFER_SAVE;
	xfer->xferUser( &entry->m_type, sizeof( ProductionType ) );
	AsciiString name;
	if ( !loads && entry->m_type == PRODUCTION_UNIT )
		name = entry->m_objectToProduce->getName();
	else if ( !loads && entry->m_ra3UpgradeToResearch != nullptr )
		name = entry->m_ra3UpgradeToResearch->getUpgradeName();
	xfer->xferAsciiString( &name );
	if ( loads )
	{
		if ( entry->m_type == PRODUCTION_UNIT )
			entry->m_objectToProduce = TheThingFactory->findTemplate( name );
		else
			entry->m_ra3UpgradeToResearch = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade( name ) : nullptr;
		if ( entry->m_type == PRODUCTION_UNIT ? entry->m_objectToProduce == nullptr : entry->m_ra3UpgradeToResearch == nullptr )
		{
			DEBUG_CRASH( ( "RA3ProductionUpdate::xfer - no '%s' to make", name.str() ) );
			throw SC_INVALID_DATA;
		}
	}
	xfer->xferUser( &entry->m_productionID, sizeof( ProductionID ) );
	xfer->xferReal( &entry->m_percentComplete );
	xfer->xferInt( &entry->m_framesUnderConstruction );
	xfer->xferInt( &entry->m_productionQuantityTotal );
	xfer->xferInt( &entry->m_productionQuantityProduced );
	xfer->xferInt( (Int *)&entry->m_exitDoor );
	if ( version >= 2 )
		xfer->xferBool( &entry->m_onHold );
	if ( version >= 3 )
	{
		xfer->xferBool( &entry->m_paysAsBuilt );
		xfer->xferInt( &entry->m_cost );
		xfer->xferInt( &entry->m_paid );
	}
}

/** Version Info:
	* 2: on hold; 3: paid for as it is made; 4: the construction yard's lists */
void RA3ProductionUpdate::xfer( Xfer *xfer )
{
	const XferVersion newest = 4;
	XferVersion version = newest;
	xfer->xferVersion( &version, newest );
	UpdateModule::xfer( xfer );

	const Bool saves = xfer->getXferMode() == XFER_SAVE;
	UnsignedShort n = 0;
	for ( const RA3ProductionEntry *entry = m_productionQueue; entry != nullptr; entry = after( entry ) )
		++n;
	xfer->xferUnsignedShort( &n );
	if ( saves )
	{
		for ( RA3ProductionEntry *entry = m_productionQueue; entry != nullptr; entry = after( entry ) )
			xferEntry( xfer, entry, version );
	}
	else
	{
		if ( m_productionQueue != nullptr )
		{
			DEBUG_CRASH( ( "RA3ProductionUpdate::xfer - its queue is not empty" ) );
			throw SC_INVALID_DATA;
		}
		for ( ; n != 0; --n )
		{
			RA3ProductionEntry *entry = newInstance( RA3ProductionEntry );
			if ( m_productionQueueTail != nullptr )
			{
				m_productionQueueTail->m_next = entry;
				entry->m_prev = m_productionQueueTail;
			}
			else
				m_productionQueue = entry;
			m_productionQueueTail = entry;
			xferEntry( xfer, entry, version );
		}
	}

	xfer->xferUser( &m_uniqueID, sizeof( ProductionID ) );
	xfer->xferUnsignedInt( &m_productionCount );
	xfer->xferUnsignedInt( &m_constructionCompleteFrame );
	xfer->xferUser( &m_doors, sizeof( m_doors ) );
	m_clearFlags.xfer( xfer );
	m_setFlags.xfer( xfer );
	xfer->xferBool( &m_flagsDirty );
	if ( version < 4 )
		return;

	Bool yard = m_constructionQueue != nullptr;
	xfer->xferBool( &yard );
	if ( !yard )
		return;
	if ( m_constructionQueue == nullptr )
		m_constructionQueue = new RA3ConstructionQueue( getObject(), std::vector<AsciiString>( 1, AsciiString( "MAIN_STRUCTURE" ) ) );
	m_constructionQueue->xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
// CSE_RA3_PRODUCTION_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath
#include "RA3ProductionUpdateOld.inl"
