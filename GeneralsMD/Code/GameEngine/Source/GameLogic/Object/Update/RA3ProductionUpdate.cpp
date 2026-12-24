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
#include "Common/OpenCNCRules.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/Radar.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"

#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/RA3ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3TechUpgradeReceiver.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3GameDependency.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Scripts.h"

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

RA3ConstructionQueue *RA3ProductionUpdate::constructionQueueOf( const Object *obj )
{
	if ( obj == nullptr )
		return nullptr;
	for ( BehaviorModule **m = const_cast<Object *>( obj )->getBehaviorModules(); m && *m; ++m )
		if ( const RA3ProductionUpdate *pu = dynamic_cast<const RA3ProductionUpdate *>( *m ) )
			if ( pu->getConstructionQueue() != nullptr )
				return pu->getConstructionQueue();
	return nullptr;
}

Bool RA3ProductionUpdate::paysAsBuilt( const Object *factory )
{
	const Bool payOld = GGC_LOGIC_ENV( "GGC_RA3_PAY_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_PAY_OLD" )[0] == '1';
	return !payOld && factory && OpenCNCRules::ruleSetOf( factory ) == OpenCNCRules::RULESET_RA3;
}

Bool RA3ProductionUpdate::upgradePaysAsBuilt( const Object *factory )
{
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_UPGRADE_PAY_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' ) && factory &&
		OpenCNCRules::ruleSetOf( factory ) == OpenCNCRules::RULESET_RA3;
}

Bool RA3ProductionUpdate::holdByType()
{
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_PROD_HOLD_SKIP_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3JustBuiltHeldOn()
{
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_JUSTBUILT_HELD_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3SpawnProduceFadeOn()
{
	if ( !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_SPAWN_PRODUCE_FADE_OLD" );
	return !( v != nullptr && v[0] == '1' );
}

static void ra3GiveProduceXP( const RA3ProductionUpdateModuleData *d, Object *factory, Int amount )
{
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_VET_PRODUCE_XP_OLD" );
	if ( !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || ( v != nullptr && v[0] == '1' ) )
		return;
	if ( d == nullptr || d->m_giveNoXP || factory == nullptr || amount <= 0 )
		return;
	RA3ExperienceTracker *xp = RA3ObjectExtension::experienceTracker(factory);
	if ( xp != nullptr && xp->isAcceptingExperiencePoints() )
		xp->addExperiencePoints( amount, TRUE );
}

//-------------------------------------------------------------------------------------------------
RA3ProductionUpdate::RA3ProductionUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	m_productionQueue = nullptr;
	m_productionQueueTail = nullptr;
	m_productionCount = 0;
	m_uniqueID = (ProductionID)1;
	for ( Int i = 0; i < DOOR_COUNT_MAX; ++i )
	{
		m_doors[i].m_doorOpenedFrame = 0;
		m_doors[i].m_doorWaitOpenFrame = 0;
		m_doors[i].m_doorClosedFrame = 0;
		m_doors[i].m_holdOpen = false;
	}
	m_constructionCompleteFrame = 0;
	m_clearFlags.clear();
	m_setFlags.clear();
	m_flagsDirty = FALSE;
	m_specialPowerConstructionCommandButton = nullptr;
	m_constructionQueue = nullptr;
}

RA3ProductionUpdate::~RA3ProductionUpdate()
{
	delete m_constructionQueue;
	m_constructionQueue = nullptr;

	RA3ProductionEntry *production;
	while ( m_productionQueue )
	{
		production = m_productionQueue;
		removeFromProductionQueue( production );
		deleteInstance( production );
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

CanMakeType RA3ProductionUpdate::canQueueRA3Upgrade( const RA3UpgradeTemplate * /*upgrade*/ ) const
{
	if ( m_productionCount >= getRA3ProductionUpdateModuleData()->m_maxQueueEntries )
		return CANMAKE_QUEUE_FULL;

	return CANMAKE_OK;
}

CanMakeType RA3ProductionUpdate::canQueueCreateUnit( const ThingTemplate *unitType ) const
{
	ParkingPlaceBehaviorInterface *pp = nullptr;
	for ( BehaviorModule **i = getObject()->getBehaviorModules(); *i; ++i )
	{
		if ( ( pp = ( *i )->getParkingPlaceBehaviorInterface() ) != nullptr )
		{
			if ( pp->shouldReserveDoorWhenQueued( unitType ) && !pp->hasAvailableSpaceFor( unitType ) )
				return CANMAKE_PARKING_PLACES_FULL;
		}
	}

	if ( RA3ParkingPlaceBehavior::aircraftSpotsFull( getObject()->getControllingPlayer(), unitType ) )
		return CANMAKE_PARKING_PLACES_FULL;

	if ( m_productionCount >= getRA3ProductionUpdateModuleData()->m_maxQueueEntries )
		return CANMAKE_QUEUE_FULL;

	return CANMAKE_OK;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProductionUpdate::queueUpgrade( const UpgradeTemplate * /*upgrade*/ )
{
	return FALSE;
}

Bool RA3ProductionUpdate::queueRA3Upgrade( const RA3UpgradeTemplate *upgrade )
{
	if ( upgrade == nullptr || !TheRA3UpgradeCenter )
		return FALSE;

	Player *player = getObject()->getControllingPlayer();

	if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER &&
		!upgradePaysAsBuilt( getObject() ) && TheRA3UpgradeCenter->canAffordUpgrade( player, upgrade ) == FALSE )
		return FALSE;
	else if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT &&
		( RA3ObjectExtension::hasUpgrade(getObject(), upgrade ) == TRUE || RA3ObjectExtension::affectedByUpgrade(getObject(), upgrade ) == FALSE ) )
		return FALSE;

	if ( isRA3UpgradeInQueue( upgrade ) == TRUE )
		return FALSE;

	if ( !RA3ObjectExtension::canProduceUpgrade(getObject(), upgrade ) )
		return FALSE;

	if ( !upgrade->allows( getObject() ) )
		return FALSE;

	if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER &&
		( RA3Player::of(player)->hasRA3UpgradeComplete( upgrade ) || RA3Player::of(player)->hasRA3UpgradeInProduction( upgrade ) ) )
		return FALSE;

	if ( m_productionCount >= getRA3ProductionUpdateModuleData()->m_maxQueueEntries )
	{
		DEBUG_CRASH( ( "Production Queue is full... how did we get here?" ) );
		return FALSE;
	}

	Money *money = player->getMoney();
	const Bool ra3Pays = upgradePaysAsBuilt( getObject() );
	if ( !ra3Pays )
		money->withdraw( upgrade->calcCostToBuild( player ) );

	RA3ProductionEntry *production = newInstance( RA3ProductionEntry );
	production->m_type = PRODUCTION_UPGRADE;
	production->m_ra3UpgradeToResearch = upgrade;
	production->m_productionID = PRODUCTIONID_INVALID;
	if ( ra3Pays )
	{
		production->m_paysAsBuilt = TRUE;
		production->m_cost = upgrade->calcCostToBuild( player );
		production->m_paid = 0;
	}

	addToProductionQueue( production );
	RA3Player::of(player)->addRA3Upgrade( upgrade, RA3_UPGRADE_STATUS_IN_PRODUCTION );

	if ( TheGlobalData && TheGlobalData->m_ra3Only && TheEva )
		RA3Eva::get()->playRA3Upgrade( upgrade, "productionStarted", player );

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
Bool RA3ProductionUpdate::queueCreateUnit( const ThingTemplate *unitType, ProductionID productionID )
{
	const RA3ProductionUpdateModuleData *data = getRA3ProductionUpdateModuleData();

	const CanMakeType canMake = TheBuildAssistant->canMakeUnit( getObject(), unitType );
	if ( canMake != CANMAKE_OK )
	{
		if ( canMake == CANMAKE_QUEUE_FULL && TheGlobalData->m_ra3Only && TheEva )
			RA3Eva::get()->playRA3Of( unitType, "cannotBuildDueToFullBuildQueue", getObject()->getControllingPlayer() );
		return FALSE;
	}

	ExitDoorType exitDoor = DOOR_NONE_AVAILABLE;

	ParkingPlaceBehaviorInterface *pp = nullptr;
	for ( BehaviorModule **i = getObject()->getBehaviorModules(); *i; ++i )
	{
		if ( ( pp = ( *i )->getParkingPlaceBehaviorInterface() ) != nullptr )
		{
			if ( pp->shouldReserveDoorWhenQueued( unitType ) )
			{
				ExitInterface *exitInterface = getObject()->getObjectExitInterface();
				if ( exitInterface )
					exitDoor = exitInterface->reserveDoorForExit( unitType, nullptr );
				if ( exitDoor == DOOR_NONE_AVAILABLE )
					return FALSE;
				break;
			}
		}
	}

	if ( m_productionCount >= data->m_maxQueueEntries )
	{
		DEBUG_CRASH( ( "Production Queue is full... how did we get here?" ) );
		return FALSE;
	}

	Player *player = getObject()->getControllingPlayer();
	Money *money = player->getMoney();
	const Bool payBuilt = paysAsBuilt( getObject() );
	const Int cost = unitType->calcCostToBuild( player );
	if ( !payBuilt )
		money->withdraw( cost );

	RA3ProductionEntry *production = newInstance( RA3ProductionEntry );
	production->m_paysAsBuilt = payBuilt;
	production->m_cost = cost;
	production->m_paid = payBuilt ? 0 : cost;

	production->m_productionQuantityTotal = 1;
	production->m_productionQuantityProduced = 0;
	for ( std::vector<QuantityModifier>::const_iterator it = data->m_quantityModifiers.begin(); it != data->m_quantityModifiers.end(); ++it )
	{
		const ThingTemplate *productionTemplate = TheThingFactory->findTemplate( it->m_templateName );
		if ( productionTemplate && productionTemplate->isEquivalentTo( unitType ) )
		{
			production->m_productionQuantityTotal = it->m_quantity;
			break;
		}
	}

	production->m_type = PRODUCTION_UNIT;
	production->m_objectToProduce = unitType;
	production->m_productionID = productionID;
	production->m_exitDoor = exitDoor;

	addToProductionQueue( production );

	if ( TheGlobalData->m_ra3Only && TheEva )
		RA3Eva::get()->playRA3Of( unitType, "productionStarted", player );

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProductionUpdate::cancelUnitCreate( ProductionID productionID )
{
	for ( RA3ProductionEntry *production = m_productionQueue; production;
		production = static_cast<RA3ProductionEntry *>( production->m_next ) )
	{
		if ( production->m_productionID == productionID )
			return cancelUnitCreate( production );
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdate::cancelAllUnitsOfType( const ThingTemplate *unitType )
{
	for ( RA3ProductionEntry *production = m_productionQueue; production; )
	{
		if ( production->getProductionType() == PRODUCTION_UNIT &&
			production->getProductionObject() == unitType )
		{
			RA3ProductionEntry *temp = static_cast<RA3ProductionEntry *>( production->m_next );
			cancelUnitCreate( production );
			production = temp;
		}
		else
		{
			production = static_cast<RA3ProductionEntry *>( production->m_next );
		}
	}
}

//-------------------------------------------------------------------------------------------------
static Bool ra3DoorTruncOn()
{
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_DOOR_TRUNC_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

void RA3ProductionUpdate::updateDoors()
{
	const RA3ProductionUpdateModuleData *d = getRA3ProductionUpdateModuleData();

	UnsignedInt now = TheGameLogic->getFrame();
	const Bool doorR4 = d->m_doorTimesR4 && ra3DoorTruncOn();
	const UnsignedInt openingTime = doorR4 ? d->m_doorOpeningTimeR4 : d->m_doorOpeningTime;
	const UnsignedInt waitOpenTime = doorR4 ? d->m_doorWaitOpenTimeR4 : d->m_doorWaitOpenTime;
	const UnsignedInt closingTime = doorR4 ? d->m_doorClosingTimeR4 : d->m_doorClosingTime;
	for ( Int i = 0; i < DOOR_COUNT_MAX; ++i )
	{
		if ( m_doors[i].m_doorOpenedFrame )
		{
			if ( now - m_doors[i].m_doorOpenedFrame > openingTime )
			{
				m_doors[i].m_doorOpenedFrame = 0;
				m_doors[i].m_doorWaitOpenFrame = now;

				m_clearFlags.set( theOpeningFlags[i], true );
				m_setFlags.set( theOpeningFlags[i], false );
				m_setFlags.set( theWaitingOpenFlags[i] );
				m_flagsDirty = TRUE;
			}
		}
		else if ( m_doors[i].m_doorWaitOpenFrame )
		{
			if ( now - m_doors[i].m_doorWaitOpenFrame > waitOpenTime && !m_doors[i].m_holdOpen )
			{
				m_doors[i].m_doorWaitOpenFrame = 0;
				m_doors[i].m_doorClosedFrame = now;

				m_clearFlags.set( theWaitingOpenFlags[i], true );
				m_setFlags.set( theWaitingOpenFlags[i], false );
				m_setFlags.set( theClosingFlags[i] );
				m_flagsDirty = TRUE;
			}
		}
		else if ( m_doors[i].m_doorClosedFrame && !m_doors[i].m_holdOpen )
		{
			if ( now - m_doors[i].m_doorClosedFrame > closingTime )
			{
				m_doors[i].m_doorClosedFrame = 0;

				m_clearFlags.set( theClosingFlags[i], true );
				m_setFlags.set( theClosingFlags[i], false );
				m_flagsDirty = TRUE;
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
static Bool ra3DepQueueCancelOn()
{
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_DEP_QUEUE_CANCEL_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3UpgradeFloatSumOn()
{
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_PROD_FLOATSUM_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3UnitFloatSumOn()
{
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_UNIT_FLOATSUM_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3AttrModProductionOn()
{
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_ATTRMOD_PRODUCTION_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

static Bool ra3DepQueueTailOn()
{
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_DEP_QUEUE_TAIL_OLD" );
	return ra3DepQueueCancelOn() && !( v != nullptr && v[0] == '1' );
}

static Int ra3UnitDepCode( const Player *player, const Object *factory, const ThingTemplate *unit )
{
	const RA3GameDependency *dep = RA3GameDependency::findForTemplate( unit );
	if ( dep == nullptr || dep->isEmpty() )
		return 0;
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
	if ( unit == nullptr || unit->getBuildable() == BSTATUS_IGNORE_PREREQUISITES )
		return FALSE;
	const RA3GameDependency *dep = RA3GameDependency::findForTemplate( unit );
	if ( dep == nullptr || dep->isEmpty() )
		return FALSE;
	if ( RA3TechUpgradeReceiver::ra3TechSourceOn() && ra3UnitDepCode( player, factory, unit ) == RA3GameDependency::DEP_TECH_SOURCE_BROKEN )
		return FALSE;
	return !dep->evaluateForPlayer( player ) || !dep->evaluateForProducer( factory );
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ProductionUpdate::update()
{
	Object *us = getObject();
	if ( m_constructionQueue != nullptr && m_constructionQueue->isAwake() && !us->getDisabledFlags().any() )
		m_constructionQueue->stepUpdate();

	RA3ProductionEntry *production = m_productionQueue;
	const RA3ProductionUpdateModuleData *d = getRA3ProductionUpdateModuleData();
	UnsignedInt now = TheGameLogic->getFrame();

	if ( d->m_numDoorAnimations > 0 )
		updateDoors();

	if ( m_constructionCompleteFrame )
	{
		if ( now - m_constructionCompleteFrame > d->m_constructionCompleteDuration )
		{
			m_constructionCompleteFrame = 0;
			m_clearFlags.set( MODELCONDITION_CONSTRUCTION_COMPLETE, true );
			m_setFlags.set( MODELCONDITION_CONSTRUCTION_COMPLETE, false );
			m_flagsDirty = TRUE;
		}
	}

	if ( m_flagsDirty == TRUE )
	{
		Drawable *draw = us->getDrawable();
		if ( draw )
			draw->clearAndSetModelConditionFlags( m_clearFlags, m_setFlags );
		m_clearFlags.clear();
		m_setFlags.clear();
		m_flagsDirty = FALSE;
	}

	if ( production == nullptr )
		return UPDATE_SLEEP_NONE;

	if ( us->getStatusBits().test( OBJECT_STATUS_SOLD ) )
		return UPDATE_SLEEP_NONE;

	Player *player = us->getControllingPlayer();
	if ( player == nullptr )
	{
		removeFromProductionQueue( production );
		deleteInstance( production );
		return UPDATE_SLEEP_NONE;
	}

	if ( production->getProductionType() == PRODUCTION_UNIT &&
		player->allowedToBuild( production->getProductionObject() ) == FALSE )
	{
		if ( !production->getProductionObject()->isKindOf( KINDOF_DOZER ) )
		{
			if ( cancelUnitCreate( production ) )
				return UPDATE_SLEEP_NONE;
		}
	}

	const Bool ra3Tail = ra3DepQueueTailOn();
	auto ra3Current = [&]() -> RA3ProductionEntry *
	{
		RA3ProductionEntry *e = m_productionQueue;
		const Bool byType = RA3ProductionUpdate::holdByType();
		while ( e != nullptr && ( ( byType && e->m_onHold ) || ra3Code6( player, us, e ) ) )
			e = static_cast<RA3ProductionEntry *>( e->m_next );
		return e;
	};
	if ( ra3Tail )
	{
		production = ra3Current();
		if ( production == nullptr || production->m_onHold )
			return UPDATE_SLEEP_NONE;
		const RA3UpgradeTemplate *cur = production->m_type == PRODUCTION_UPGRADE ? production->m_ra3UpgradeToResearch : nullptr;
		if ( cur && cur->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && ( !RA3ObjectExtension::affectedByUpgrade(us, cur ) || !cur->allows( us ) ) )
		{
			if ( getenv( "GGC_RA3_DEP_LOG" ) )
				fprintf( stderr, "[ra3dep] f%u %s %u: %s cancelled\n", now, us->getTemplate()->getName().str(), (unsigned)us->getID(),
					cur->getUpgradeName().str() );
			cancelUpgrade( production );
			return UPDATE_SLEEP_NONE;
		}
		const ThingTemplate *unit = production->m_type == PRODUCTION_UNIT ? production->m_objectToProduce : nullptr;
		const RA3GameDependency *unitDep = unit ? RA3GameDependency::findForTemplate( unit ) : nullptr;
		if ( unit && unit->getBuildable() == BSTATUS_YES && unitDep && !unitDep->isEmpty() && ra3UnitDepCode( player, us, unit ) != 0 )
			for ( RA3ProductionEntry *e = m_productionQueueTail; e; e = static_cast<RA3ProductionEntry *>( e->m_prev ) )
			{
				const Int code = e->m_type == PRODUCTION_UNIT ? ra3UnitDepCode( player, us, e->m_objectToProduce ) : 0;
				if ( code != 0 && code != 6 )
				{
					if ( getenv( "GGC_RA3_DEP_LOG" ) )
						fprintf( stderr, "[ra3dep] f%u %s %u: %s cancelled (code %d, from the tail)\n", now, us->getTemplate()->getName().str(),
							(unsigned)us->getID(), e->m_objectToProduce->getName().str(), (int)code );
					cancelUnitCreate( e );
					return UPDATE_SLEEP_NONE;
				}
			}
	}
	if ( !ra3Tail && ra3DepQueueCancelOn() )
	{
		const RA3UpgradeTemplate *head = production->m_type == PRODUCTION_UPGRADE ? production->m_ra3UpgradeToResearch : nullptr;
		if ( head && head->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && ( !RA3ObjectExtension::affectedByUpgrade(us, head ) || !head->allows( us ) ) )
		{
			if ( getenv( "GGC_RA3_DEP_LOG" ) )
				fprintf( stderr, "[ra3dep] f%u %s %u: %s cancelled\n", now, us->getTemplate()->getName().str(), (unsigned)us->getID(),
					head->getUpgradeName().str() );
			cancelUpgrade( production );
			return UPDATE_SLEEP_NONE;
		}
		if ( production->m_type == PRODUCTION_UNIT && ra3UnitDepFails( player, us, production->m_objectToProduce ) )
			for ( RA3ProductionEntry *e = m_productionQueue; e; e = static_cast<RA3ProductionEntry *>( e->m_next ) )
				if ( e->m_type == PRODUCTION_UNIT && ra3UnitDepFails( player, us, e->m_objectToProduce ) )
				{
					if ( getenv( "GGC_RA3_DEP_LOG" ) )
						fprintf( stderr, "[ra3dep] f%u %s %u: %s cancelled\n", now, us->getTemplate()->getName().str(), (unsigned)us->getID(),
							e->m_objectToProduce->getName().str() );
					cancelUnitCreate( e );
					return UPDATE_SLEEP_NONE;
				}
	}
	if ( !ra3Tail && ( RA3ProductionUpdate::holdByType() || RA3TechUpgradeReceiver::ra3TechSourceOn() ) )
	{
		production = ra3Current();
		if ( production == nullptr )
			return UPDATE_SLEEP_NONE;
	}
	if ( production->m_onHold )
		return UPDATE_SLEEP_NONE;

	Int totalProductionFrames;
	if ( production->m_type == PRODUCTION_UNIT )
		totalProductionFrames = production->m_objectToProduce->calcTimeToBuild( player );
	else
		totalProductionFrames = production->m_ra3UpgradeToResearch ? production->m_ra3UpgradeToResearch->calcTimeToBuild( player ) : 1;

	if ( ra3AttrModProductionOn() )
	{
		const SageAttributeModifierPool *pool = SageAttributeModifierPool::of( us );
		if ( pool && pool->has( SageAttributeModifierPool::PRODUCTION ) )
		{
			totalProductionFrames = (Int)( INT_TO_REAL( totalProductionFrames ) / pool->multiplier( SageAttributeModifierPool::PRODUCTION ) );
			if ( totalProductionFrames < 1 )
				totalProductionFrames = 1;
		}
	}

	const Bool ra3FloatSum = ( production->m_type == PRODUCTION_UPGRADE && ra3UpgradeFloatSumOn() ) ||
		( production->m_type == PRODUCTION_UNIT && ra3UnitFloatSumOn() );
	if ( ra3FloatSum )
	{
		const Real step = 100.0f / INT_TO_REAL( totalProductionFrames < 1 ? 1 : totalProductionFrames );
		Real next = production->m_percentComplete + step;
		if ( next >= 100.0f )
			next = 100.0f;
		if ( production->m_paysAsBuilt )
		{
			Real share = INT_TO_REAL( production->m_cost ) * next;
			share = share * 0.01f;
			Int due = (Int)(Real)ceil( (double)share );
			if ( due > production->m_cost )
				due = production->m_cost;
			if ( production->m_paid < due )
			{
				const Int pay = due - production->m_paid;
				Money *money = player->getMoney();
				if ( money->countMoney() < (UnsignedInt)pay )
					return UPDATE_SLEEP_NONE;
				money->withdraw( pay, FALSE );
				production->m_paid += pay;
			}
		}
		production->m_percentComplete = next;
		production->m_framesUnderConstruction++;
		const Bool notedPrice = production->m_type == PRODUCTION_UNIT || ( ra3UnitFloatSumOn() && production->m_paysAsBuilt );
		if ( ( notedPrice ? production->m_cost : ( production->m_ra3UpgradeToResearch ? production->m_ra3UpgradeToResearch->calcCostToBuild( player ) : 0 ) ) == 0 )
			production->m_percentComplete += step;
	}

	if ( !ra3FloatSum && production->m_paysAsBuilt && production->m_paid < production->m_cost )
	{
		Real next = totalProductionFrames > 0
			? INT_TO_REAL( production->m_framesUnderConstruction + 1 ) / INT_TO_REAL( totalProductionFrames ) * 100.0f : 100.0f;
		if ( next > 100.0f )
			next = 100.0f;
		Int due = (Int)ceilf( INT_TO_REAL( production->m_cost ) * next / 100.0f );
		if ( due > production->m_cost )
			due = production->m_cost;
		const Int step = due - production->m_paid;
		if ( step > 0 )
		{
			Money *money = player->getMoney();
			if ( money->countMoney() < (UnsignedInt)step )
				return UPDATE_SLEEP_NONE;
			money->withdraw( step, FALSE );
			production->m_paid += step;
		}
	}

	if ( !ra3FloatSum )
	{
		production->m_framesUnderConstruction++;
		production->m_percentComplete = INT_TO_REAL( production->m_framesUnderConstruction ) /
			INT_TO_REAL( totalProductionFrames ) * 100.0f;
	}

	if ( production->m_percentComplete >= 100.0f )
	{
		if ( production->m_type == PRODUCTION_UNIT )
		{
			Object *creationBuilding = us;
			ExitInterface *exitInterface = creationBuilding->getObjectExitInterface();
			if ( exitInterface )
			{
				Int numberToTry = production->getProductionQuantityRemaining();
				for ( int i = 0; i < numberToTry; i++ )
				{
					ExitDoorType exitDoor = production->getExitDoor();
					if ( exitDoor == DOOR_NONE_AVAILABLE )
					{
						exitDoor = exitInterface->reserveDoorForExit( production->m_objectToProduce, nullptr );
						production->setExitDoor( exitDoor );
					}

					if ( exitDoor != DOOR_NONE_AVAILABLE )
					{
						DoorInfo *door = ( exitDoor >= 0 && exitDoor < DOOR_COUNT_MAX ) ? &m_doors[exitDoor] : nullptr;

						if ( d->m_numDoorAnimations > 0 && door != nullptr )
						{
							if ( door->m_doorOpenedFrame == 0 && door->m_doorWaitOpenFrame == 0 && door->m_doorClosedFrame == 0 )
							{
								door->m_doorOpenedFrame = now;
								m_setFlags.set( theOpeningFlags[exitDoor] );
								m_flagsDirty = TRUE;
							}
							else if ( door->m_doorWaitOpenFrame != 0 )
							{
								door->m_doorWaitOpenFrame = now;
							}
							else if ( door->m_doorClosedFrame != 0 )
							{
								door->m_doorWaitOpenFrame = now;

								m_clearFlags.set( theOpeningFlags[exitDoor], true );
								m_clearFlags.set( theClosingFlags[exitDoor], true );
								m_setFlags.set( theOpeningFlags[exitDoor], false );
								m_setFlags.set( theClosingFlags[exitDoor], false );

								m_setFlags.set( theWaitingOpenFlags[exitDoor] );
								m_flagsDirty = TRUE;
							}
						}

						if ( m_constructionCompleteFrame == 0 )
						{
							m_constructionCompleteFrame = now;
							m_setFlags.set( MODELCONDITION_CONSTRUCTION_COMPLETE );
							m_flagsDirty = TRUE;
						}

						if ( d->m_numDoorAnimations == 0 || door == nullptr || door->m_doorWaitOpenFrame != 0 )
						{
							Object *newObj = TheThingFactory->newObject( production->m_objectToProduce,
								creationBuilding->getControllingPlayer()->getDefaultTeam() );

							newObj->setProducer( creationBuilding );
							if ( RA3ObjectExtension::purchasePriceOn() )
							{
								const Int paidPrice = production->m_cost > 0
									? production->m_cost
									: production->m_objectToProduce->calcCostToBuild( creationBuilding->getControllingPlayer() );
								RA3ObjectExtension::setPurchasePrice(newObj, (Real)paidPrice );
							}
							if ( ra3SpawnProduceFadeOn() && d->m_newObjectFadeInFrames > 0 )
							{
								if ( Drawable *dr = newObj->getDrawable() )
									dr->fadeIn( d->m_newObjectFadeInFrames );
							}

							if ( ra3JustBuiltHeldOn() )
							{
								const Int held = (Int)( RA3GameObjectTemplate::of(newObj->getTemplate()).getJustBuiltTime() * 15.0f );
								if ( held > 0 )
								{
									RA3WeaponStatuses::setTimedCondition( newObj, MODELCONDITION_JUST_BUILT, now + held );
									newObj->setDisabledUntil( DISABLED_HELD, now + held );
								}
							}
							// (0x007BB46A) every new unit: a second of COMING_OUT_OF_FACTORY
							RA3WeaponStatuses::setTimedCondition( newObj, MODELCONDITION_COMING_OUT_OF_FACTORY, now + LOGICFRAMES_PER_SECOND );

							ra3GiveProduceXP( d, creationBuilding, RA3ObjectResourceInfo::of(production->m_objectToProduce).getBuildCost() );

							exitInterface->exitObjectViaDoor( newObj, exitDoor );

							if ( const RA3StancesBehavior *factoryStance = RA3StancesBehavior::of( creationBuilding ) )
								if ( RA3StancesBehavior *unitStance = RA3StancesBehavior::of( newObj ) )
									unitStance->setStance( factoryStance->currentStance() );

							for ( const std::pair<AsciiString, AsciiString> &give : d->m_giveUpgrades )
							{
								const RA3UpgradeTemplate *required = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade( give.first ) : nullptr;
								const RA3UpgradeTemplate *provided = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade( give.second ) : nullptr;
								if ( !required || !provided )
									continue;
								const Bool has = required->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER
									? RA3Player::of(creationBuilding->getControllingPlayer())->hasRA3UpgradeComplete( required )
									: RA3ObjectExtension::hasUpgrade(creationBuilding, required );
								if ( has && !RA3ObjectExtension::hasUpgrade(newObj, provided ) )
									RA3ObjectExtension::giveUpgrade(newObj, provided );
							}

							production->setExitDoor( DOOR_NONE_AVAILABLE );

							AudioEventRTS voiceCreate = *newObj->getTemplate()->getVoiceCreated();
							voiceCreate.setObjectID( newObj->getID() );
							TheAudio->addAudioEvent( &voiceCreate );

							creationBuilding->getControllingPlayer()->onUnitCreated( creationBuilding, newObj );

							for ( BehaviorModule **m = newObj->getBehaviorModules(); *m; ++m )
							{
								CreateModuleInterface *create = ( *m )->getCreate();
								if ( !create )
									continue;
								create->onBuildComplete();
							}
							RA3Scripts::notifyObjectReady( newObj );

							if ( production->getProductionQuantity() == production->getProductionQuantityRemaining() )
							{
								AudioEventRTS sound = *newObj->getTemplate()->getPerUnitSound( "VoiceCreate" );
								sound.setObjectID( newObj->getID() );
								TheAudio->addAudioEvent( &sound );
							}

							creationBuilding->getControllingPlayer()->getAcademyStats()->recordProduction( newObj, creationBuilding );
							production->oneProductionSuccessful();
						}
					}
				}

				if ( production->getProductionQuantityRemaining() == 0 )
				{
					removeFromProductionQueue( production );
					deleteInstance( production );
				}
			}
			else
			{
				DEBUG_CRASH( ( "Cannot create '%s', there is no ExitUpdate interface defined for producer object '%s'",
					production->m_objectToProduce->getName().str(),
					creationBuilding->getTemplate()->getName().str() ) );
				removeFromProductionQueue( production );
				deleteInstance( production );
			}
		}
		else if ( production->m_type == PRODUCTION_UPGRADE )
		{
			const RA3UpgradeTemplate *upgrade = production->m_ra3UpgradeToResearch;
			if ( upgrade == nullptr )
			{
				removeFromProductionQueue( production );
				deleteInstance( production );
				return UPDATE_SLEEP_NONE;
			}

			ra3GiveProduceXP( d, us, upgrade->calcCostToBuild( nullptr ) );
			player->getScoreKeeper()->addMoneySpent( upgrade->calcCostToBuild( player ) );

			TheScriptEngine->notifyOfCompletedUpgrade(
				us->getControllingPlayer()->getPlayerIndex(),
				upgrade->getUpgradeName(),
				us->getID() );

			const char *evaOld = GGC_LOGIC_ENV( "GGC_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD" );
			const Bool ra3EvaCompleteAlways = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
				!( evaOld != nullptr && evaOld[0] == '1' );
			if ( us->isLocallyViewed() && ( !upgrade->getDisplayName().isEmpty() || ra3EvaCompleteAlways ) )
			{
				if ( !upgrade->getDisplayName().isEmpty() )
				{
					UnicodeString msg;
					UnicodeString format = TheGameText->fetch( "UPGRADE:UpgradeComplete" );
					UnicodeString upgradeName = TheGameText->fetch( upgrade->getDisplayName().str() );
					msg.format( format.str(), upgradeName.str() );
					TheInGameUI->message( msg );
				}

				TheRadar->createEvent( us->getPosition(), RADAR_EVENT_UPGRADE );

				AudioEventRTS sound = *upgrade->getResearchCompleteSound();
				if ( TheAudio->isValidAudioEvent( &sound ) )
				{
					sound.setObjectID( us->getID() );
					TheAudio->addAudioEvent( &sound );
				}
				else if ( !upgrade->getResearchCompleteEvaEvent().isEmpty() && TheEva )
				{
					RA3Eva::get()->playRA3( upgrade->getResearchCompleteEvaEvent() );
				}
				else if ( TheEva )
				{
					TheEva->setShouldPlay( EVA_UpgradeComplete );
				}

				sound = *upgrade->getUnitSpecificSound();
				sound.setObjectID( us->getID() );
				TheAudio->addAudioEvent( &sound );
			}

			if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER )
				RA3Player::of(player)->addRA3Upgrade( upgrade, RA3_UPGRADE_STATUS_COMPLETE );
			else
				RA3ObjectExtension::giveUpgrade(us, upgrade );

			if ( TheControlBar && TheInGameUI && TheInGameUI->getFirstSelectedDrawable() )
				TheControlBar->markUIDirty();

			removeFromProductionQueue( production );
			deleteInstance( production );
		}
	}

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdate::addToProductionQueue( RA3ProductionEntry *production )
{
	if ( m_productionQueue == nullptr )
		m_productionQueue = production;

	if ( m_productionQueueTail )
	{
		m_productionQueueTail->m_next = production;
		production->m_prev = m_productionQueueTail;
	}

	m_productionQueueTail = production;
	++m_productionCount;

	Drawable *draw = getObject()->getDrawable();
	if ( draw )
	{
		ModelConditionFlags condition = draw->getModelConditionFlags();
		if ( condition.test( MODELCONDITION_ACTIVELY_CONSTRUCTING ) == FALSE )
		{
			m_setFlags.set( MODELCONDITION_ACTIVELY_CONSTRUCTING );
			m_flagsDirty = TRUE;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdate::removeFromProductionQueue( RA3ProductionEntry *production )
{
	if ( production->m_type == PRODUCTION_UNIT && production->m_exitDoor != DOOR_NONE_AVAILABLE )
	{
		ExitInterface *exitInterface = getObject()->getObjectExitInterface();
		if ( exitInterface )
			exitInterface->unreserveDoorForExit( production->m_exitDoor );
	}

	RA3ProductionEntry *prevEntry = static_cast<RA3ProductionEntry *>( production->m_prev );
	RA3ProductionEntry *nextEntry = static_cast<RA3ProductionEntry *>( production->m_next );

	if ( prevEntry )
		prevEntry->m_next = nextEntry;
	else
		m_productionQueue = nextEntry;

	if ( nextEntry )
		nextEntry->m_prev = prevEntry;
	else
		m_productionQueueTail = prevEntry;

	--m_productionCount;

	Drawable *draw = getObject()->getDrawable();
	if ( draw )
	{
		ModelConditionFlags condition = draw->getModelConditionFlags();
		if ( m_productionCount == 0 && condition.test( MODELCONDITION_ACTIVELY_CONSTRUCTING ) == TRUE )
		{
			m_clearFlags.set( MODELCONDITION_ACTIVELY_CONSTRUCTING, true );
			m_setFlags.set( MODELCONDITION_ACTIVELY_CONSTRUCTING, false );
			m_flagsDirty = TRUE;
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProductionUpdate::cancelUpgrade( RA3ProductionEntry *production )
{
	DEBUG_ASSERTCRASH( production->getProductionType() == PRODUCTION_UPGRADE,
		( "RA3ProductionUpdate::cancelUpgrade - called with wrong production type" ) );

	Player *player = getObject()->getControllingPlayer();
	const RA3UpgradeTemplate *upgrade = production->m_ra3UpgradeToResearch;
	if ( upgrade == nullptr )
		return FALSE;

	if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER && RA3Player::of(player)->hasRA3UpgradeInProduction( upgrade ) == FALSE )
		return FALSE;

	Money *money = player->getMoney();
	if ( production->m_paysAsBuilt )
	{
		if ( production->m_paid > 0 )
			money->deposit( production->m_paid, TRUE, FALSE );
	}
	else
	{
		money->deposit( upgrade->calcCostToBuild( player ), TRUE, FALSE );
	}

	if ( TheGlobalData && TheGlobalData->m_ra3Only && TheEva && !getObject()->testStatus( OBJECT_STATUS_SOLD ) )
		RA3Eva::get()->playRA3Upgrade( upgrade, "buildCancelled", player );

	removeFromProductionQueue( production );
	deleteInstance( production );

	if ( upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER )
		RA3Player::of(player)->removeRA3Upgrade( upgrade );

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProductionUpdate::cancelUnitCreate( RA3ProductionEntry *production )
{
	DEBUG_ASSERTCRASH( production->getProductionType() == PRODUCTION_UNIT,
		( "RA3ProductionUpdate::cancelUnitCreate - called with wrong production type" ) );

	Player *player = getObject()->getControllingPlayer();

#if !RETAIL_COMPATIBLE_CRC
	if ( production->getProductionQuantityRemaining() < production->getProductionQuantity() )
		return FALSE;
#endif

	Money *money = player->getMoney();
	if ( production->m_paysAsBuilt )
	{
		if ( production->m_paid > 0 )
			money->deposit( production->m_paid, TRUE, FALSE );
	}
	else
	{
		money->deposit( production->m_objectToProduce->calcCostToBuild( player ), TRUE, FALSE );
	}

	if ( TheGlobalData->m_ra3Only && TheEva && !getObject()->testStatus( OBJECT_STATUS_SOLD ) )
		RA3Eva::get()->playRA3Of( production->m_objectToProduce, "buildCancelled", player );

	removeFromProductionQueue( production );
	deleteInstance( production );

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ProductionUpdate::isUpgradeInQueue( const UpgradeTemplate * /*upgrade*/ ) const
{
	return FALSE;
}

Bool RA3ProductionUpdate::isRA3UpgradeInQueue( const RA3UpgradeTemplate *upgrade ) const
{
	for ( const ProductionEntry *production = firstProduction(); production; production = nextProduction( production ) )
		if ( production->getProductionType() == PRODUCTION_UPGRADE &&
			getEntryRA3Upgrade( production ) == upgrade )
			return TRUE;

	return FALSE;
}

UnsignedInt RA3ProductionUpdate::countUnitTypeInQueue( const ThingTemplate *unitType ) const
{
	UnsignedInt count = 0;
	for ( const ProductionEntry *production = firstProduction(); production; production = nextProduction( production ) )
		if ( production->getProductionType() == PRODUCTION_UNIT &&
			production->getProductionObject() == unitType )
			count++;
	return count;
}

void RA3ProductionUpdate::onDie( const DamageInfo *damageInfo )
{
	if ( m_constructionQueue != nullptr )
		m_constructionQueue->onDie( damageInfo );
	cancelAndRefundAllProduction();
}

void RA3ProductionUpdate::cancelAndRefundAllProduction()
{
	const Int productionLimit = 100;
	for ( Int i = 0; i < productionLimit && m_productionQueue; ++i )
	{
		RA3ProductionEntry *production = m_productionQueue;
		if ( production->getProductionType() == PRODUCTION_UNIT )
		{
			if ( !cancelUnitCreate( production ) )
			{
#if RETAIL_COMPATIBLE_CRC
				DEBUG_CRASH( ( "This code path cannot be reached" ) );
#endif
				removeFromProductionQueue( production );
				deleteInstance( production );
			}
		}
		else if ( production->getProductionType() == PRODUCTION_UPGRADE )
		{
			if ( !cancelUpgrade( production ) )
			{
#if RETAIL_COMPATIBLE_CRC
				return;
#else
				removeFromProductionQueue( production );
				deleteInstance( production );
#endif
			}
		}
		else
		{
			DEBUG_CRASH( ( "RA3ProductionUpdate::cancelAndRefundAllProduction - Unknown production type '%d'", production->getProductionType() ) );
			return;
		}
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
void RA3ProductionUpdate::setHoldDoorOpen( ExitDoorType exitDoor, Bool holdIt )
{
	if ( exitDoor >= DOOR_1 && exitDoor < DOOR_COUNT_MAX )
	{
		DoorInfo &door = m_doors[exitDoor];
		door.m_holdOpen = holdIt;
		if ( holdIt && door.m_doorOpenedFrame == 0 && door.m_doorWaitOpenFrame == 0 && door.m_doorClosedFrame == 0 )
		{
			door.m_doorOpenedFrame = TheGameLogic->getFrame();
			m_setFlags.set( theOpeningFlags[exitDoor] );
			m_flagsDirty = TRUE;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );

	RA3ProductionEntry *production;
	UnsignedShort productionCount = 0;
	for ( production = m_productionQueue; production; production = static_cast<RA3ProductionEntry *>( production->m_next ) )
		productionCount++;
	xfer->xferUnsignedShort( &productionCount );

	if ( xfer->getXferMode() == XFER_SAVE )
	{
		AsciiString name;
		for ( production = m_productionQueue; production; production = static_cast<RA3ProductionEntry *>( production->m_next ) )
		{
			xfer->xferUser( &production->m_type, sizeof( ProductionType ) );
			if ( production->m_type == PRODUCTION_UNIT )
				name = production->m_objectToProduce->getName();
			else
				name = production->m_ra3UpgradeToResearch ? production->m_ra3UpgradeToResearch->getUpgradeName() : AsciiString::TheEmptyString;
			xfer->xferAsciiString( &name );
			xfer->xferUser( &production->m_productionID, sizeof( ProductionID ) );
			xfer->xferReal( &production->m_percentComplete );
			xfer->xferInt( &production->m_framesUnderConstruction );
			xfer->xferInt( &production->m_productionQuantityTotal );
			xfer->xferInt( &production->m_productionQuantityProduced );
			xfer->xferInt( (Int *)&production->m_exitDoor );
			if ( version >= 2 )
				xfer->xferBool( &production->m_onHold );
			if ( version >= 3 )
			{
				xfer->xferBool( &production->m_paysAsBuilt );
				xfer->xferInt( &production->m_cost );
				xfer->xferInt( &production->m_paid );
			}
		}
	}
	else
	{
		AsciiString name;
		if ( m_productionQueue != nullptr )
		{
			DEBUG_CRASH( ( "RA3ProductionUpdate::xfer - m_productionQueue is not empty, but should be" ) );
			throw SC_INVALID_DATA;
		}
		for ( UnsignedShort i = 0; i < productionCount; ++i )
		{
			production = newInstance( RA3ProductionEntry );
			if ( m_productionQueue == nullptr )
				m_productionQueue = production;
			if ( m_productionQueueTail )
			{
				m_productionQueueTail->m_next = production;
				production->m_prev = m_productionQueueTail;
			}
			m_productionQueueTail = production;

			xfer->xferUser( &production->m_type, sizeof( ProductionType ) );
			xfer->xferAsciiString( &name );
			if ( production->m_type == PRODUCTION_UNIT )
			{
				production->m_objectToProduce = TheThingFactory->findTemplate( name );
				if ( production->m_objectToProduce == nullptr )
				{
					DEBUG_CRASH( ( "RA3ProductionUpdate::xfer - Cannot find template '%s'", name.str() ) );
					throw SC_INVALID_DATA;
				}
			}
			else
			{
				production->m_ra3UpgradeToResearch = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade( name ) : nullptr;
				if ( production->m_ra3UpgradeToResearch == nullptr )
				{
					DEBUG_CRASH( ( "RA3ProductionUpdate::xfer - Cannot find upgrade '%s'", name.str() ) );
					throw SC_INVALID_DATA;
				}
			}

			xfer->xferUser( &production->m_productionID, sizeof( ProductionID ) );
			xfer->xferReal( &production->m_percentComplete );
			xfer->xferInt( &production->m_framesUnderConstruction );
			xfer->xferInt( &production->m_productionQuantityTotal );
			xfer->xferInt( &production->m_productionQuantityProduced );
			xfer->xferInt( (Int *)&production->m_exitDoor );
			if ( version >= 2 )
				xfer->xferBool( &production->m_onHold );
			if ( version >= 3 )
			{
				xfer->xferBool( &production->m_paysAsBuilt );
				xfer->xferInt( &production->m_cost );
				xfer->xferInt( &production->m_paid );
			}
		}
	}

	xfer->xferUser( &m_uniqueID, sizeof( ProductionID ) );
	xfer->xferUnsignedInt( &m_productionCount );
	xfer->xferUnsignedInt( &m_constructionCompleteFrame );
	xfer->xferUser( &m_doors, sizeof( DoorInfo ) * DOOR_COUNT_MAX );
	m_clearFlags.xfer( xfer );
	m_setFlags.xfer( xfer );
	xfer->xferBool( &m_flagsDirty );

	if ( version >= 4 )
	{
		Bool hasCQ = ( m_constructionQueue != nullptr );
		xfer->xferBool( &hasCQ );
		if ( hasCQ )
		{
			if ( xfer->getXferMode() == XFER_LOAD && m_constructionQueue == nullptr )
			{
				std::vector<AsciiString> queues;
				queues.push_back( "MAIN_STRUCTURE" );
				m_constructionQueue = new RA3ConstructionQueue( getObject(), queues );
			}
			m_constructionQueue->xfer( xfer );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ProductionUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
