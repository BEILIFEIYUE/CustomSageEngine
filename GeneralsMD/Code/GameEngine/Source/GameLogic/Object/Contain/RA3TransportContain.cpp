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

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/ThingFactory.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/RA3TransportContain.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"

//-------------------------------------------------------------------------------------------------
RA3TransportContainModuleData::RA3TransportContainModuleData()
{
	m_slotCapacity = 0;
	m_scatterNearbyOnExit = true;
	m_orientLikeContainerOnExit = false;
	m_keepContainerVelocityOnExit = false;
	m_goAggressiveOnExit = FALSE;
	m_armedRidersUpgradeWeaponSet = FALSE;
	m_resetMoodCheckTimeOnExit = true;
	m_destroyRidersWhoAreNotFreeToExit = false;
	m_exitPitchRate = 0.0f;
	m_initialPayload.count = 0;
	m_healthRegen = 0.0f;
	m_exitDelay = 0;
	m_isDelayExitInAir = FALSE;
	m_allowInsideKindOf = MAKE_KINDOF_MASK( KINDOF_INFANTRY );
}

void RA3TransportContainModuleData::parseInitialPayload( INI *ini, void *instance, void * /*store*/, const void * /*userData*/ )
{
	RA3TransportContainModuleData *self = (RA3TransportContainModuleData *)instance;
	const char *name = ini->getNextToken();
	const char *countStr = ini->getNextTokenOrNull();
	Int count = countStr ? INI::scanInt( countStr ) : 1;

	self->m_initialPayload.name.set( name );
	self->m_initialPayload.count = count;
}

void RA3TransportContainModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3OpenContainModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "Slots",                           INI::parseInt,                 nullptr, offsetof( RA3TransportContainModuleData, m_slotCapacity ) },
		{ "ScatterNearbyOnExit",             INI::parseBool,                nullptr, offsetof( RA3TransportContainModuleData, m_scatterNearbyOnExit ) },
		{ "OrientLikeContainerOnExit",       INI::parseBool,                nullptr, offsetof( RA3TransportContainModuleData, m_orientLikeContainerOnExit ) },
		{ "KeepContainerVelocityOnExit",     INI::parseBool,                nullptr, offsetof( RA3TransportContainModuleData, m_keepContainerVelocityOnExit ) },
		{ "GoAggressiveOnExit",              INI::parseBool,                nullptr, offsetof( RA3TransportContainModuleData, m_goAggressiveOnExit ) },
		{ "ResetMoodCheckTimeOnExit",        INI::parseBool,                nullptr, offsetof( RA3TransportContainModuleData, m_resetMoodCheckTimeOnExit ) },
		{ "DestroyRidersWhoAreNotFreeToExit",INI::parseBool,                nullptr, offsetof( RA3TransportContainModuleData, m_destroyRidersWhoAreNotFreeToExit ) },
		{ "ExitBone",                        INI::parseAsciiString,         nullptr, offsetof( RA3TransportContainModuleData, m_exitBone ) },
		{ "ExitPitchRate",                   INI::parseAngularVelocityReal, nullptr, offsetof( RA3TransportContainModuleData, m_exitPitchRate ) },
		{ "InitialPayload",                  parseInitialPayload,           nullptr, 0 },
		{ "HealthRegen%PerSec",              INI::parseReal,                nullptr, offsetof( RA3TransportContainModuleData, m_healthRegen ) },
		{ "ExitDelay",                       INI::parseDurationUnsignedInt, nullptr, offsetof( RA3TransportContainModuleData, m_exitDelay ) },
		{ "ArmedRidersUpgradeMyWeaponSet",   INI::parseBool,                nullptr, offsetof( RA3TransportContainModuleData, m_armedRidersUpgradeWeaponSet ) },
		{ "DelayExitInAir",                  INI::parseBool,                nullptr, offsetof( RA3TransportContainModuleData, m_isDelayExitInAir ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
Int RA3TransportContain::getContainMax() const
{
	if ( getRA3TransportContainModuleData() )
		return getRA3TransportContainModuleData()->m_slotCapacity;
	return 0;
}

RA3TransportContain::RA3TransportContain( Thing *thing, const ModuleData *moduleData ) :
	RA3OpenContain( thing, moduleData ),
	m_payloadCreated( FALSE ),
	m_extraSlotsInUse( 0 ),
	m_frameExitNotBusy( 0 )
{
}

RA3TransportContain::~RA3TransportContain()
{
}

Bool RA3TransportContain::isValidContainerFor( const Object *rider, Bool checkCapacity ) const
{
	if ( !rider )
		return false;

	if ( rider->getContain() && rider->getContain()->isSpecialZeroSlotContainer() )
	{
		const ContainedItemsList *items = rider->getContain()->getContainedItemsList();
		if ( items && !items->empty() && items->front() )
			rider = items->front();
	}

	if ( RA3OpenContain::isValidContainerFor( rider, checkCapacity ) == false )
		return false;

	// RA3 transports allow relationships permitted by RA3OpenContain (e.g. AllowAlliesInside)
	Int transportSlotCount = rider->getTransportSlotCount();
	if ( transportSlotCount == 0 )
		return false;

	if ( checkCapacity )
	{
		Int containMax = getContainMax();
		Int containCount = getContainCount();
		return ( m_extraSlotsInUse + containCount + transportSlotCount <= containMax );
	}
	return true;
}

void RA3TransportContain::letRidersUpgradeWeaponSet()
{
	const RA3TransportContainModuleData *d = getRA3TransportContainModuleData();
	if ( !d->m_armedRidersUpgradeWeaponSet )
		return;

	Object *self = getObject();
	if ( self == nullptr )
		return;

	Bool anyRiderHasViableWeapon = FALSE;
	const ContainedItemsList *riderList = getContainedItemsList();
	if ( riderList )
	{
		for ( ContainedItemsList::const_iterator it = riderList->begin(); it != riderList->end(); ++it )
		{
			Object *rider = *it;
			if ( rider && rider->isKindOf( KINDOF_INFANTRY ) )
			{
				for ( Int w = PRIMARY_WEAPON; w < RA3_WEAPONSLOT_COUNT; ++w )
				{
					Weapon *weapon = rider->getWeaponInWeaponSlot( (WeaponSlotType)w );
					if ( weapon && weapon->getTemplate()->isContactWeapon() == FALSE && weapon->isDamageWeapon() == TRUE )
					{
						anyRiderHasViableWeapon = TRUE;
						break;
					}
				}
			}
		}
	}

	if ( anyRiderHasViableWeapon )
		self->setWeaponSetFlag( WEAPONSET_PLAYER_UPGRADE );
	else
		self->clearWeaponSetFlag( WEAPONSET_PLAYER_UPGRADE );
}

void RA3TransportContain::onContaining( Object *rider, Bool wasSelected )
{
	RA3OpenContain::onContaining( rider, wasSelected );

	rider->setDisabled( DISABLED_HELD );

	Int transportSlotCount = rider->getTransportSlotCount();
	m_extraSlotsInUse += transportSlotCount - 1;

	if ( getContainCount() == 1 )
	{
		if ( Drawable *draw = getObject()->getDrawable() )
			draw->setModelConditionState( MODELCONDITION_LOADED );
	}

	if ( getRA3TransportContainModuleData()->m_armedRidersUpgradeWeaponSet )
		letRidersUpgradeWeaponSet();
}

void RA3TransportContain::onRemoving( Object *rider )
{
	RA3OpenContain::onRemoving( rider );

	rider->clearDisabled( DISABLED_HELD );

	const RA3TransportContainModuleData *d = getRA3TransportContainModuleData();

	if ( !d->m_exitBone.isEmpty() )
	{
		if ( Drawable *draw = getObject()->getDrawable() )
		{
			Coord3D bonePos, worldPos;
			if ( draw->getPristineBonePositions( d->m_exitBone.str(), 0, &bonePos, nullptr, 1 ) == 1 )
			{
				getObject()->convertBonePosToWorldPos( &bonePos, nullptr, &worldPos, nullptr );
				rider->setPosition( &worldPos );
			}
		}
	}

	if ( d->m_orientLikeContainerOnExit )
		rider->setOrientation( getObject()->getOrientation() );

	if ( d->m_keepContainerVelocityOnExit )
	{
		PhysicsBehavior *parent = getObject()->getPhysics();
		PhysicsBehavior *child = rider->getPhysics();
		if ( parent && child )
		{
			Coord3D startingForce = *parent->getVelocity();
			Real mass = child->getMass();
			startingForce.x *= mass;
			startingForce.y *= mass;
			startingForce.z *= mass;
			child->applyMotiveForce( &startingForce );

			Real pitchRate = child->getCenterOfMassOffset() * d->m_exitPitchRate;
			child->setPitchRate( pitchRate );
		}
	}

	Int transportSlotCount = rider->getTransportSlotCount();
	m_extraSlotsInUse -= transportSlotCount - 1;

	if ( getContainCount() == 0 )
	{
		if ( Drawable *draw = getObject()->getDrawable() )
			draw->clearModelConditionState( MODELCONDITION_LOADED );
	}

	if ( getObject()->isAboveTerrain() )
	{
		if ( PhysicsBehavior *physics = rider->getPhysics() )
			physics->setAllowToFall( true );
	}

	if ( d->m_goAggressiveOnExit && rider->getAI() )
		rider->getAI()->setAttitude( ATTITUDE_AGGRESSIVE );

	if ( getObject()->isEffectivelyDead() )
		scatterToNearbyPosition( rider );

	if ( d->m_resetMoodCheckTimeOnExit && rider->getAI() )
		rider->getAI()->wakeUpAndAttemptToTarget();

	m_frameExitNotBusy = TheGameLogic->getFrame() + d->m_exitDelay;

	if ( d->m_armedRidersUpgradeWeaponSet )
		letRidersUpgradeWeaponSet();
}

void RA3TransportContain::createPayload()
{
	const RA3TransportContainModuleData *self = getRA3TransportContainModuleData();

	Int count = self->m_initialPayload.count;
	const ThingTemplate *payloadTemplate = count > 0 ? TheThingFactory->findTemplate( self->m_initialPayload.name ) : nullptr;
	Object *object = getObject();
	ContainModuleInterface *contain = object->getContain();

	if ( contain && payloadTemplate )
	{
		contain->enableLoadSounds( FALSE );
		for ( int i = 0; i < count; i++ )
		{
			Object *payload = TheThingFactory->newObject( payloadTemplate, object->getControllingPlayer()->getDefaultTeam() );
			if ( contain->isValidContainerFor( payload, true ) )
				contain->addToContain( payload );
		}
		contain->enableLoadSounds( TRUE );
	}

	m_payloadCreated = TRUE;
}

UpdateSleepTime RA3TransportContain::update()
{
	const RA3TransportContainModuleData *moduleData = getRA3TransportContainModuleData();

	if ( m_payloadCreated == FALSE )
	{
#if RETAIL_COMPATIBLE_CRC
		createPayload();
#else
		if ( !getObject()->isDestroyed() )
			createPayload();
#endif
	}

	if ( moduleData && moduleData->m_healthRegen )
	{
		ContainModuleInterface *contain = getObject()->getContain();
		if ( contain )
		{
			const ContainedItemsList *items = contain->getContainedItemsList();
			if ( items )
			{
				for ( ContainedItemsList::const_iterator it = items->begin(); it != items->end(); )
				{
					Object *object = *it;
					++it;
					BodyModuleInterface *body = object->getBodyModule();
					if ( body->getHealth() < body->getMaxHealth() )
					{
						Real regen = body->getMaxHealth() * moduleData->m_healthRegen / 100.0f * SECONDS_PER_LOGICFRAME_REAL;
						object->attemptHealing( regen, getObject() );
					}
				}
			}
		}
	}

	return RA3OpenContain::update();
}

void RA3TransportContain::unreserveDoorForExit( ExitDoorType /*exitDoor*/ )
{
}

void RA3TransportContain::killRidersWhoAreNotFreeToExit()
{
	const RA3TransportContainModuleData *d = getRA3TransportContainModuleData();
	ContainedItemsList::const_iterator it = getContainList().begin();
	while ( it != getContainList().end() )
	{
		Object *obj = *it;
		++it;

		if ( !isSpecificRiderFreeToExit( obj ) )
		{
			if ( d->m_destroyRidersWhoAreNotFreeToExit )
				TheGameLogic->destroyObject( obj );
			else
#if RETAIL_COMPATIBLE_CRC
				obj->kill();
#else
				obj->kill( DAMAGE_UNRESISTABLE, d->m_isBurnedDeathToUnits ? DEATH_BURNED : DEATH_NORMAL );
#endif
		}
	}
}

Bool RA3TransportContain::isSpecificRiderFreeToExit( Object *specificObject )
{
	if ( specificObject == nullptr )
		return TRUE;

	const Object *me = getObject();
	const AIUpdateInterface *ai = me->getAIUpdateInterface();
	if ( ai && ai->getAiFreeToExit( specificObject ) != FREE_TO_EXIT )
		return FALSE;

#if !RETAIL_COMPATIBLE_CRC
	if ( me->isContained() )
		return FALSE;
#endif

	// Retail RA3 TransportContain 0x708940 + 0x68B0B0:
	if ( RA3Pathfinder::ra3TransportExitSurfOn() )
	{
		if ( me->isUsingAirborneLocomotor() )
			return FALSE;
		const Coord3D *myPosition = me->getPosition();
		const PathfindLayerEnum layer = RA3Pathfinder::get()->ra3LayerPickOn()
			? (PathfindLayerEnum)RA3Pathfinder::get()->ra3LayerOfPoint( *myPosition )
			: me->getLayer();
		if ( layer == LAYER_GROUND && TheTerrainLogic->isUnderwater( myPosition->x, myPosition->y ) )
			return FALSE;
		const RA3AIUpdateInterface *riderRA3AI = RA3AIUpdateInterface::of( specificObject );
		const RA3Locomotor *hisLocomotor = riderRA3AI ? riderRA3AI->getRA3CurLocomotor() : nullptr;
		if ( hisLocomotor == nullptr )
			return FALSE;
		if ( !RA3Pathfinder::get()->ra3TransportRiderCanExitAt( layer, hisLocomotor, myPosition ) )
			return FALSE;
		return TRUE;
	}

	if ( me->isUsingAirborneLocomotor() )
		return TRUE;

	const Coord3D *myPosition = me->getPosition();
	const AIUpdateInterface *riderAI = specificObject->getAIUpdateInterface();
	if ( !riderAI || !riderAI->hasCurLocomotor() )
		return FALSE;

	if ( !TheAI->pathfinder()->validMovementTerrain( me->getLayer(), riderAI->getCurLocomotorLegalSurfaces(), myPosition ) )
		return FALSE;

	return TRUE;
}

Bool RA3TransportContain::isPassengerAllowedToFire( ObjectID id ) const
{
	Object *passenger = TheGameLogic->findObjectByID( id );
	if ( passenger != nullptr && passenger->isKindOf( KINDOF_INFANTRY ) == FALSE )
		return FALSE;

	if ( !getObject() )
		return FALSE;

	const Object *heWhoContainsMe = getObject()->getContainedBy();
	if ( heWhoContainsMe )
	{
		ContainModuleInterface *hisContain = heWhoContainsMe->getContain();
		if ( hisContain && hisContain->isSpecialOverlordStyleContainer() )
			return hisContain->isPassengerAllowedToFire( id );
	}

	return RA3OpenContain::isPassengerAllowedToFire();
}

ExitDoorType RA3TransportContain::reserveDoorForExit( const ThingTemplate * /*objType*/, Object *specificObject )
{
	return isSpecificRiderFreeToExit( specificObject ) ? DOOR_1 : DOOR_NONE_AVAILABLE;
}

Bool RA3TransportContain::isExitBusy() const
{
	const RA3TransportContainModuleData *data = getRA3TransportContainModuleData();
	if ( data->m_isDelayExitInAir && getObject()->isAboveTerrain() )
		return TRUE;
	return TheGameLogic->getFrame() < m_frameExitNotBusy;
}

void RA3TransportContain::onCapture( Player *oldOwner, Player *newOwner )
{
	if ( oldOwner != newOwner )
	{
		if ( getObject()->isDisabledByType( DISABLED_UNMANNED ) )
		{
			removeAllContained();
		}
		else
		{
#if RETAIL_COMPATIBLE_CRC
			orderAllPassengersToExit( CMD_FROM_AI, FALSE );
#else
			if ( oldOwner->getRelationship( newOwner->getDefaultTeam() ) != ALLIES )
				orderAllPassengersToExit( CMD_FROM_AI, FALSE );
#endif
		}
	}
}

void RA3TransportContain::crc( Xfer *xfer )
{
	RA3OpenContain::crc( xfer );
}

void RA3TransportContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	RA3OpenContain::xfer( xfer );

	xfer->xferBool( &m_payloadCreated );
	xfer->xferInt( &m_extraSlotsInUse );
	xfer->xferUnsignedInt( &m_frameExitNotBusy );
}

void RA3TransportContain::loadPostProcess()
{
	RA3OpenContain::loadPostProcess();
}
