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
#include "Common/RA3Player.h"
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
#include "GameLogic/Module/RA3TransportContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
RA3TransportContainModuleData::RA3TransportContainModuleData() : m_slotCapacity( 0 ), m_healthRegen( 0.0f ), m_exitDelay( 0 ),
	m_scatterNearbyOnExit( TRUE ), m_orientLikeContainerOnExit( FALSE ), m_resetMoodCheckTimeOnExit( TRUE ),
	m_destroyRidersWhoAreNotFreeToExit( FALSE ), m_extendedExitChecks( FALSE )
{
	m_initialPayload.count = 0;
	m_allowInsideKindOf = MAKE_KINDOF_MASK( KINDOF_INFANTRY );
}

//-------------------------------------------------------------------------------------------------
/** TransportContain.xsd, by the engine's names. ResetMoodCheckTimeOnExit: only CSE_RA3_TRANSPORT_RIDER_OLD=1 and Command & Conquer 3 ask */
void RA3TransportContainModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3OpenContainModuleData::buildFieldParse( p );
	typedef RA3TransportContainModuleData D;
	static const FieldParse fields[] =
	{
		{ "Slots", INI::parseInt, nullptr, offsetof( D, m_slotCapacity ) },		// ContainMax
		{ "InitialPayload", []( INI *ini, void *instance, void *, const void * )
			{
				InitialPayload &payload = static_cast<D *>( instance )->m_initialPayload;
				payload.name = ini->getNextToken();
				const char *count = ini->getNextTokenOrNull();
				payload.count = count != nullptr ? INI::scanInt( count ) : 1;
			}, nullptr, 0 },
		{ "RA3InitialPayload", []( INI *ini, void *instance, void *, const void * )		// one of them; the count always there
			{
				InitialPayload payload;
				payload.name = ini->getNextToken();
				payload.count = INI::scanInt( ini->getNextToken() );
				static_cast<D *>( instance )->m_payloads.push_back( payload );
			}, nullptr, 0 },
		{ "ScatterNearbyOnExit", INI::parseBool, nullptr, offsetof( D, m_scatterNearbyOnExit ) },
		{ "OrientLikeContainerOnExit", INI::parseBool, nullptr, offsetof( D, m_orientLikeContainerOnExit ) },
		{ "DestroyRidersWhoAreNotFreeToExit", INI::parseBool, nullptr, offsetof( D, m_destroyRidersWhoAreNotFreeToExit ) },
		{ "ExitBone", INI::parseAsciiString, nullptr, offsetof( D, m_exitBone ) },
		{ "HealthRegen%PerSec", INI::parseReal, nullptr, offsetof( D, m_healthRegen ) },
		{ "ExitDelay", INI::parseDurationUnsignedInt, nullptr, offsetof( D, m_exitDelay ) },
		{ "RA3ExtendedExitChecks", INI::parseBool, nullptr, offsetof( D, m_extendedExitChecks ) },
		{ "ResetMoodCheckTimeOnExit", INI::parseBool, nullptr, offsetof( D, m_resetMoodCheckTimeOnExit ) },
		{ "KWTransportUpgradeOverride", CC3KWContainExtensions::parseTransportUpgradeOverride, nullptr, offsetof( D, m_kwTransportOverride ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( fields );
}

//-------------------------------------------------------------------------------------------------
RA3TransportContain::RA3TransportContain( Thing *thing, const ModuleData *moduleData ) : RA3OpenContain( thing, moduleData ),
	m_payloadCreated( FALSE ), m_extraSlotsInUse( 0 ), m_frameExitNotBusy( 0 )		// (794EF0)
{
}

//-------------------------------------------------------------------------------------------------
RA3TransportContain::~RA3TransportContain()
{
}

//-------------------------------------------------------------------------------------------------
Int RA3TransportContain::getContainMax() const
{
	const RA3TransportContainModuleData *d = getRA3TransportContainModuleData();
	return CC3KWContainExtensions::resolveTransportContainMax( getObject(), d->m_slotCapacity, d->m_kwTransportOverride );
}

namespace
{
/// CSE_RA3_TRANSPORT_RIDER_OLD=1: what one gets in it and as it comes out, as before
Bool ridersOn()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_TRANSPORT_RIDER_OLD" ) );
}
}

//-------------------------------------------------------------------------------------------------
/** (6E8CC0, E1) not into a frozen one, one that has changed sides for a time, or a shrunk one; what 71F570 says; what takes no slot does not
	* go in; with room asked for, its slots left. Not here: ConditionForEntry (all data INVALID) */
Bool RA3TransportContain::isValidContainerFor( const Object *rider, Bool checkCapacity ) const
{
	if ( rider == nullptr )
		return FALSE;
	const Object *us = getObject();
	if ( whoOn() && ( isParalyzed( us ) || RA3WeaponStatuses::isOn( rider, "TEMPORARILY_DEFECTED" ) ||
		( us->getDrawable() != nullptr && us->getDrawable()->getModelConditionFlags().test( MODELCONDITION_SHRINK_EFFECT ) ) ) )
		return FALSE;
	if ( !RA3OpenContain::isValidContainerFor( rider, checkCapacity ) )
		return FALSE;
	const Int slots = rider->getTransportSlotCount();
	return slots != 0 && ( !checkCapacity || m_extraSlotsInUse + (Int)getContainCount() + slots <= getContainMax() );
}

//-------------------------------------------------------------------------------------------------
/** (7C6060, E1) HELD for good, INSIDE_GARRISON, its slots; the first one in: LOADED. Not here: a rider's look in it (PASSENGER,
	* TRANSPORT_MOVING, TRANSPORT_STOPPED: no model of the data's knows them), ShouldThrowOutPassengers, FadePassengerOnEnter, TypeOneForWeaponState
	* (708AE0; no data has them) */
void RA3TransportContain::onContaining( Object *rider, Bool wasSelected )
{
	RA3OpenContain::onContaining( rider, wasSelected );
	rider->setDisabled( DISABLED_HELD );
	if ( ridersOn() )
		RA3WeaponStatuses::set( rider, "INSIDE_GARRISON", TRUE );
	m_extraSlotsInUse += rider->getTransportSlotCount() - 1;
	if ( getContainCount() == 1 )
		if ( Drawable *draw = getObject()->getDrawable() )
			draw->setModelConditionState( MODELCONDITION_LOADED );
}

//-------------------------------------------------------------------------------------------------
/** (782F30, E1) not HELD, nor INSIDE_GARRISON; at the ExitBone; turned as the container; its slots; the last one out: not LOADED; from a dead one a
	* living one to a place around it; nobody else for ExitDelay. It looks for nobody at once (ResetMoodCheckTimeOnExit is Zero Hour's), and it does
	* not fall by itself. CSE_RA3_TRANSPORT_RIDER_OLD=1: both */
void RA3TransportContain::onRemoving( Object *rider )
{
	RA3OpenContain::onRemoving( rider );
	const RA3TransportContainModuleData *d = getRA3TransportContainModuleData();
	Object *us = getObject();
	const Bool isNew = ridersOn();
	rider->clearDisabled( DISABLED_HELD );
	if ( isNew )
		RA3WeaponStatuses::set( rider, "INSIDE_GARRISON", FALSE );
	Coord3D at;
	if ( d->m_exitBone.isNotEmpty() && us->getSingleLogicalBonePosition( d->m_exitBone.str(), &at, nullptr ) )
		rider->setPosition( &at );
	if ( d->m_orientLikeContainerOnExit )
		rider->setOrientation( us->getOrientation() );
	m_extraSlotsInUse -= rider->getTransportSlotCount() - 1;
	if ( getContainCount() == 0 )
		if ( Drawable *draw = us->getDrawable() )
			draw->clearModelConditionState( MODELCONDITION_LOADED );
	if ( !isNew && us->isAboveTerrain() && rider->getPhysics() != nullptr )
		rider->getPhysics()->setAllowToFall( TRUE );
	if ( us->isEffectivelyDead() && !( isNew && rider->isEffectivelyDead() ) )
		scatterAround( rider );
	if ( !isNew && d->m_resetMoodCheckTimeOnExit && rider->getAI() != nullptr )
		rider->getAI()->wakeUpAndAttemptToTarget();
	m_frameExitNotBusy = TheGameLogic->getFrame() + d->m_exitDelay;
}

//-------------------------------------------------------------------------------------------------
/** Command & Conquer 3's payload, in its first update */
void RA3TransportContain::createPayload()
{
	m_payloadCreated = TRUE;
	putIn( getRA3TransportContainModuleData()->m_initialPayload );
}

//-------------------------------------------------------------------------------------------------
/** (6D6C80, 708800, E1) with the object itself: each InitialPayload in turn, till one of them is none or not known.
	* CSE_RA3_PAYLOAD_OLD=1: it comes empty, as before */
void RA3TransportContain::onObjectCreated()
{
	RA3OpenContain::onObjectCreated();
	if ( !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_PAYLOAD_OLD" ) ) )
		return;
	for ( const RA3TransportContainModuleData::InitialPayload &payload : getRA3TransportContainModuleData()->m_payloads )
	{
		if ( payload.count <= 0 || TheThingFactory->findTemplate( payload.name ) == nullptr )
			break;
		putIn( payload );
	}
}

//-------------------------------------------------------------------------------------------------
/// each of them made, of its own team (734730), without a sound, and in it as far as there is room
void RA3TransportContain::putIn( const RA3TransportContainModuleData::InitialPayload &payload )
{
	const ThingTemplate *made = payload.count > 0 ? TheThingFactory->findTemplate( payload.name ) : nullptr;
	Object *us = getObject();
	ContainModuleInterface *contain = us->getContain();
	if ( made == nullptr || contain == nullptr )
		return;
	contain->enableLoadSounds( FALSE );
	for ( Int left = payload.count; left > 0; --left )
	{
		Object *one = TheThingFactory->newObject( made, RA3Player::factoryTeam( us ) );
		if ( contain->isValidContainerFor( one, TRUE ) )
			contain->addToContain( one );
	}
	contain->enableLoadSounds( TRUE );
}

//-------------------------------------------------------------------------------------------------
/** (7A61F0, E1) HealthRegenPercentPerSec of its health to each of them that is hurt, then 7A56B0. Its payload before it all: the original makes it
	* with the object (6D6C80). Not here: ThrowOutPassengersDelay, UpgradeCreationTrigger (no data has them), its riders' TRANSPORT_MOVING */
UpdateSleepTime RA3TransportContain::update()
{
	if ( !m_payloadCreated )
		createPayload();
	const Real percent = getRA3TransportContainModuleData()->m_healthRegen;
	const ContainModuleInterface *contain = percent != 0.0f ? getObject()->getContain() : nullptr;
	if ( contain != nullptr && contain->getContainedItemsList() != nullptr )
	{
		const std::vector<Object *> riders( contain->getContainedItemsList()->begin(), contain->getContainedItemsList()->end() );
		for ( Object *rider : riders )
		{
			const BodyModuleInterface *body = rider->getBodyModule();
			if ( body->getMaxHealth() > body->getHealth() )
				rider->attemptHealing( body->getMaxHealth() * percent / 100.0f * SECONDS_PER_LOGICFRAME_REAL, getObject() );
		}
	}
	return RA3OpenContain::update();
}

/// CSE_RA3_RIDER_KILLER_OLD=1: nobody has killed those who cannot get out, he is only given the score
static Bool killerOn()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_RIDER_KILLER_OLD" ) );
}

//-------------------------------------------------------------------------------------------------
/** (7A6410, E1) those who may not get out where it is: gone with DestroyRidersWhoAreNotFreeToExit, else killed; whose kill it is */
void RA3TransportContain::killRidersWhoAreNotFreeToExit( ObjectID killer )
{
	const std::vector<Object *> riders( getContainList().begin(), getContainList().end() );
	for ( Object *rider : riders )
	{
		if ( isSpecificRiderFreeToExit( rider ) )
			continue;
		if ( !getRA3TransportContainModuleData()->m_destroyRidersWhoAreNotFreeToExit )
		{
			if ( !killerOn() )
			{
				rider->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
				creditKiller( killer, rider );
				continue;
			}
			DamageInfo end;			// (79EA50: killed by whoever killed us)
			end.in.m_damageType = DAMAGE_UNRESISTABLE;
			end.in.m_deathType = DEATH_NORMAL;
			end.in.m_sourceID = killer;
			end.in.m_amount = rider->getBodyModule()->getMaxHealth();
			end.in.m_kill = TRUE;
			rider->attemptDamage( &end );
			continue;
		}
		if ( killerOn() )
			creditKillerOrLoss( killer, rider );
		else
			creditKiller( killer, rider );
		TheGameLogic->destroyObject( rider );
	}
}

//-------------------------------------------------------------------------------------------------
/** (6E8D90, E1) the container's AI lets it; from one that flies always (its own way down is its AI's: 811530); else its mover may be where the
	* container is, on its layer (68B0B0). Not here: a SHIP's shore (693F40; no data gives a ship a TransportContain).
	* CSE_RA3_CONTAIN_EXIT_OLD=1: as before */
Bool RA3TransportContain::isSpecificRiderFreeToExit( Object *rider )
{
	if ( !exitOn() )
		return isSpecificRiderFreeToExitOld( rider );
	if ( rider == nullptr )
		return TRUE;
	const Object *us = getObject();
	if ( const AIUpdateInterface *ai = us->getAIUpdateInterface() )
	{
		if ( ai->getAiFreeToExit( rider ) != FREE_TO_EXIT )
			return FALSE;
		const RA3AIUpdateInterface *ours = RA3AIUpdateInterface::fromAI( ai );
		if ( ours != nullptr && ours->getRA3CurLocomotor() != nullptr && ( ours->getRA3CurLocomotor()->getLegalSurfaces() & LOCOMOTORSURFACE_AIR ) != 0 )
			return TRUE;
	}
	const Coord3D *at = us->getPosition();
	return RA3Pathfinder::get()->ra3MoverMayBeOver( us->getLayer(), rider, *at );
}

//-------------------------------------------------------------------------------------------------
/** (708940, E1) not out of phase nor disabled, nor from the ground under water. ExtendedExitContainerChecks: not on a cliff, a building or what
	* nobody passes (the cell's type 4, 5, 6), and only where each of them may be */
Bool RA3TransportContain::canLetOut() const
{
	if ( !RA3OpenContain::canLetOut() )
		return FALSE;
	const Object *us = getObject();
	const Coord3D &at = *us->getPosition();
	RA3Pathfinder *grid = RA3Pathfinder::get();
	const PathfindLayerEnum layer = (PathfindLayerEnum)grid->ra3LayerOfPoint( at );		// (85F8C0)
	if ( layer == LAYER_GROUND && TheTerrainLogic->isUnderwater( at.x, at.y ) )
		return FALSE;
	if ( !getRA3TransportContainModuleData()->m_extendedExitChecks )
		return TRUE;
	// (the cell of the layer found above.) CSE_RA3_EXIT_CHECKS_OLD=1: of the layer 2 higher up, as before
	if ( RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_EXIT_CHECKS_OLD") ) )
	{
		const RA3PathGrid::RA3Cell *cell = grid->ra3CellL( (Int)layer, (Int)( at.x * 0.05f ), (Int)( at.y * 0.05f ) );
		if ( cell != nullptr && ( cell->type == RA3PathGrid::RA3_TYPE_OBSTACLE || cell->type == RA3PathGrid::RA3_TYPE_NO_BRIDGE
				|| cell->type == RA3PathGrid::RA3_TYPE_IMPASSABLE ) )
			return FALSE;
	}
	else if ( grid->ra3PointObstructed( at ) )
		return FALSE;
	for ( const Object *rider : getContainList() )
	{
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( rider );
		if ( ai != nullptr && ai->getRA3CurLocomotor() != nullptr && !grid->ra3MoverMayBeOver( layer, rider, at ) )
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (751530, E1) as any container's, whoever it is. CSE_RA3_TRANSPORT_RIDER_OLD=1: only infantry */
Bool RA3TransportContain::isPassengerAllowedToFire( ObjectID id ) const
{
	const Object *rider = ridersOn() ? nullptr : TheGameLogic->findObjectByID( id );
	return ( rider == nullptr || rider->isKindOf( KINDOF_INFANTRY ) ) && RA3OpenContain::isPassengerAllowedToFire();
}

//-------------------------------------------------------------------------------------------------
/** (6D6C30, E1) */
ExitDoorType RA3TransportContain::reserveDoorForExit( const ThingTemplate * /*objType*/, Object *specificObject )
{
	return isSpecificRiderFreeToExit( specificObject ) ? DOOR_1 : DOOR_NONE_AVAILABLE;
}

//-------------------------------------------------------------------------------------------------
/** (6D6C50, E1) */
Bool RA3TransportContain::isExitBusy() const
{
	return TheGameLogic->getFrame() < m_frameExitNotBusy;
}

//-------------------------------------------------------------------------------------------------
/** (6E8ED0, E1) taken by another: nobody drives it (UNMANNED): those in it are out at once; else each is ordered out, unless the container
	* UNIT_WANTS_TO_REGARRISON */
void RA3TransportContain::onCapture( Player *oldOwner, Player *newOwner )
{
	if ( oldOwner == newOwner )
		return;
	if ( getObject()->isDisabledByType( DISABLED_UNMANNED ) )
		removeAllContained( FALSE );
	else if ( !exitOn() || !RA3WeaponStatuses::isOn( getObject(), "UNIT_WANTS_TO_REGARRISON" ) )
		orderAllPassengersToExit( CMD_FROM_AI, FALSE );
}

//-------------------------------------------------------------------------------------------------
void RA3TransportContain::crc( Xfer *xfer )
{
	RA3OpenContain::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** what 7A6590 (E1) keeps: the slots, when the next may go; ours too whether its payload is made
	* Version Info
	* 1: Initial version */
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

//-------------------------------------------------------------------------------------------------
void RA3TransportContain::loadPostProcess()
{
	RA3OpenContain::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
/** before CSE_RA3_CONTAIN_EXIT_OLD (and, as before that, by CSE_RA3_TRANSPORT_EXIT_SURF_OLD). Command & Conquer 3's too: 5F0AED was not read for it */
Bool RA3TransportContain::isSpecificRiderFreeToExitOld( Object *specificObject )
{
	if ( specificObject == nullptr )
		return TRUE;

	const Object *me = getObject();
	const AIUpdateInterface *ai = me->getAIUpdateInterface();
	if ( ai && ai->getAiFreeToExit( specificObject ) != FREE_TO_EXIT )
		return FALSE;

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
