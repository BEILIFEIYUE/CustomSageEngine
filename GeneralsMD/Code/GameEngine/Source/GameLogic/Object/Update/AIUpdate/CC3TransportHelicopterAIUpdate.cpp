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

// CC3TransportHelicopterAIUpdate.cpp -- Command & Conquer 3's transport helicopters (CC3TransportHelicopterAIUpdate.h)

#include "PreRTS.h"

#include "Common/NameKeyGenerator.h"
#include "Common/OpenCNCRules.h"
#include "Common/Team.h"
#include "Common/Xfer.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/SageAIStates.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3TransportHelicopterAIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/TerrainLogic.h"

#include <vector>

/// (5C5169) its states after the usual ones; each that fails goes to 0
enum
{
	TAKE_OFF = 1001, LAND = 1002, GO_AND_LAND = 1003, GO_AND_EVACUATE = 1004, LAND_AND_EVACUATE = 1005, EVACUATE = 1006,
	GO_EVACUATE_LEAVE = 1007, LAND_EVACUATE_LEAVE = 1008, EVACUATE_LEAVE = 1009, TAKE_OFF_LEAVE = 1010, HEAD_OFF_MAP = 1011,
	WAIT_FOR_EXIT = 1015
};

//-------------------------------------------------------------------------------------------------
static void setCondition( Object *obj, const char *name, Bool on )
{
	const Int bit = ModelConditionFlags::getSingleBitFromName( name );
	if (bit < 0)
		return;
	if (on)
		obj->setModelConditionState( (ModelConditionFlagType)bit );
	else
		obj->clearModelConditionState( (ModelConditionFlagType)bit );
}

//-------------------------------------------------------------------------------------------------
/// ChinookTakeoffOrLandingState (5FF629, 5E87CB, 5E88D3)
class CC3TakeoffOrLandingState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3TakeoffOrLandingState, "CC3TakeoffOrLandingState" )
public:
	CC3TakeoffOrLandingState( StateMachine *machine, Bool landing, Bool leaving ) :
		State( machine, "ChinookTakeoffOrLandingState" ), m_landing( landing ), m_leaving( leaving ), m_facing( 0.0f ) { m_dest.zero(); }

	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;

protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferCoord3D( &m_dest );
		xfer->xferReal( &m_facing );
	}
	virtual void loadPostProcess() override { }

private:
	const Bool m_landing;
	const Bool m_leaving;	///< on its way off the map: nobody may choose it any more
	Coord3D m_dest;
	Real m_facing;
};
CC3TakeoffOrLandingState::~CC3TakeoffOrLandingState() { }

StateReturnType CC3TakeoffOrLandingState::onEnter()
{
	Object *obj = getMachineOwner();
	CC3TransportHelicopterAIUpdate *ai = CC3TransportHelicopterAIUpdate::of( obj );
	if (ai == nullptr)
		return STATE_FAILURE;
	ai->setFlight( m_landing ? CC3TransportHelicopterAIUpdate::LANDING : CC3TransportHelicopterAIUpdate::TAKING_OFF );
	setCondition( obj, "DOOR_1_OPENING", m_landing );
	setCondition( obj, "DOOR_1_CLOSING", !m_landing );
	setCondition( obj, m_landing ? "LANDING" : "TAKING_OFF", TRUE );
	if (m_leaving)
	{
		if (!m_landing)
		{
			RA3WeaponStatuses::set( obj, "FLEE_OFF_MAP", TRUE );
			setCondition( obj, "RUNNING_OFF_MAP", TRUE );
		}
		obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_UNSELECTABLE ) );
	}
	ai->chooseLocomotorSet( LOCOMOTORSET_NORMAL );
	RA3Locomotor *loco = ai->getRA3CurLocomotor();
	if (loco != nullptr)
	{
		loco->setUsePreciseZPos( TRUE );
		loco->setUltraAccurate( TRUE );
	}
	m_facing = obj->getOrientation();
	m_dest = *obj->getPosition();
	if (m_landing)
	{
		// (someone waits for it here: here; else the nearest clear ground)
		Coord3D clear;
		FindPositionOptions options;
		options.maxRadius = obj->getGeometryInfo().getBoundingCircleRadius() * 100.0f;
		if (!CC3TransportHelicopterAIUpdate::isWantedInside( obj ) && ThePartitionManager->findPositionAround( &m_dest, &options, &clear ))
			m_dest = clear;
		m_dest.z = obj->getPosition()->z;
	}
	const PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination( &m_dest, TRUE );
	m_dest.z = TheTerrainLogic->getLayerHeight( m_dest.x, m_dest.y, layer );
	if (!m_landing && loco != nullptr)
		m_dest.z += loco->getPreferredHeight();
	obj->setLayer( m_landing ? layer : LAYER_GROUND );
	return STATE_CONTINUE;
}

StateReturnType CC3TakeoffOrLandingState::update()
{
	Object *obj = getMachineOwner();
	CC3TransportHelicopterAIUpdate *ai = CC3TransportHelicopterAIUpdate::of( obj );
	if (obj->isEffectivelyDead() || ai == nullptr)
		return STATE_FAILURE;
	ai->setLocomotorGoalPositionExplicit( m_dest );
	obj->setOrientation( m_facing );
	const Coord3D &pos = *obj->getPosition();
	const Real dx = pos.x - m_dest.x, dy = pos.y - m_dest.y, dz = pos.z - m_dest.z;
	if (dx * dx + dy * dy + dz * dz <= 9.0f)
		return STATE_SUCCESS;
	// empty, and nobody waits for it any more: up again
	const ContainModuleInterface *contain = obj->getContain();
	if (m_landing && contain != nullptr && contain->getContainCount() == 0 && !CC3TransportHelicopterAIUpdate::isWantedInside( obj ))
		if (const RA3Locomotor *loco = ai->getRA3CurLocomotor())
			m_dest.z = TheTerrainLogic->getGroundHeight( m_dest.x, m_dest.y ) + loco->getPreferredHeight();
	return STATE_CONTINUE;
}

void CC3TakeoffOrLandingState::onExit( StateExitType )
{
	Object *obj = getMachineOwner();
	CC3TransportHelicopterAIUpdate *ai = CC3TransportHelicopterAIUpdate::of( obj );
	if (ai == nullptr)
		return;
	ai->setFlight( m_landing ? CC3TransportHelicopterAIUpdate::LANDED : CC3TransportHelicopterAIUpdate::FLYING );
	if (RA3Locomotor *loco = ai->getRA3CurLocomotor())
	{
		loco->setUsePreciseZPos( FALSE );
		loco->setUltraAccurate( FALSE );
		if (!obj->isEffectivelyDead())
			loco->setMaxLift( 99999.0f );	// (5E88D3)
	}
	ai->setLocomotorGoalNone();	// (else ours turns it to 0 on the spot it is told to go to)
	if (m_landing)
		ai->chooseLocomotorSet( LOCOMOTORSET_TAXIING );
	else
		obj->setLayer( LAYER_GROUND );
	setCondition( obj, m_landing ? "LANDING" : "TAKING_OFF", FALSE );
	setCondition( obj, "DOOR_1_CLOSING", FALSE );
}

//-------------------------------------------------------------------------------------------------
/// ChinookEvacuateState (5E866D): everyone out; the next frame it goes on
class CC3EvacuateState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3EvacuateState, "CC3EvacuateState" )
public:
	CC3EvacuateState( StateMachine *machine ) : State( machine, "ChinookEvacuateState" ) { }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		if (ContainModuleInterface *contain = obj->getContain())
			contain->orderAllPassengersToExit( CMD_FROM_PLAYER, FALSE );
		obj->getTeam()->setActive();
		return STATE_CONTINUE;
	}
	virtual StateReturnType update() override { return STATE_SUCCESS; }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override { }
	virtual void loadPostProcess() override { }
};
CC3EvacuateState::~CC3EvacuateState() { }

//-------------------------------------------------------------------------------------------------
/// ChinookWaitForUnitsToExitState (5E86A1, 5E86DF): till it is empty, and the delay
class CC3WaitForUnitsToExitState : public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3WaitForUnitsToExitState, "CC3WaitForUnitsToExitState" )
public:
	CC3WaitForUnitsToExitState( StateMachine *machine ) : State( machine, "ChinookWaitForUnitsToExitState" ), m_emptySince( 0 ) { }
	virtual StateReturnType onEnter() override { return getMachineOwner()->getContain() != nullptr ? STATE_CONTINUE : STATE_FAILURE; }
	virtual StateReturnType update() override
	{
		const Object *obj = getMachineOwner();
		const CC3TransportHelicopterAIUpdate *ai = CC3TransportHelicopterAIUpdate::of( obj );
		const ContainModuleInterface *contain = obj->getContain();
		if (ai == nullptr || contain == nullptr || contain->getContainCount() != 0)
			return STATE_CONTINUE;
		// (the time stays from one use to the next, as the original's does)
		if (m_emptySince == 0)
			m_emptySince = TheGameLogic->getFrame();
		return TheGameLogic->getFrame() >= m_emptySince + ai->getDelay() ? STATE_SUCCESS : STATE_CONTINUE;
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferUnsignedInt( &m_emptySince );
	}
	virtual void loadPostProcess() override { }
private:
	UnsignedInt m_emptySince;
};
CC3WaitForUnitsToExitState::~CC3WaitForUnitsToExitState() { }

//-------------------------------------------------------------------------------------------------
/// ChinookHeadOffMapState (5D70B9, 5C5008): by FlyOffMap; gone once outside the map with its border
class CC3HeadOffMapState : public SageAIMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3HeadOffMapState, "CC3HeadOffMapState" )
public:
	CC3HeadOffMapState( StateMachine *machine ) : SageAIMoveToState( machine ), m_extended( FALSE ) { m_to.zero(); }
	virtual StateReturnType onEnter() override
	{
		Object *obj = getMachineOwner();
		CC3TransportHelicopterAIUpdate *ai = CC3TransportHelicopterAIUpdate::of( obj );
		if (ai == nullptr)
			return STATE_FAILURE;
		const Int way = ai->getFlyOffMap();
		Coord3D to = *obj->getPosition();
		if (way == 2)
		{
			const Coord3D edge = TheTerrainLogic->findClosestEdgePoint( &to );
			to.x = edge.x + (edge.x - to.x);
			to.y = edge.y + (edge.y - to.y);
			to.z = edge.z + (edge.z - to.z);
		}
		else
		{
			Region3D map;
			TheTerrainLogic->getExtent( &map );
			const Real wide = map.hi.x - map.lo.x, high = map.hi.y - map.lo.y;
			const Real length = sqrtf( wide * wide + high * high ) * (way == 1 ? -1.2f : 1.2f);
			const Coord3D *ahead = obj->getUnitDirectionVector2D();
			to.x += ahead->x * length;
			to.y += ahead->y * length;
			to.z = 0.0f;
		}
		getMachine()->setGoalObject( nullptr );
		getMachine()->setGoalPosition( &to );
		m_to = to;
		m_extended = FALSE;
		if (RA3Locomotor *loco = ai->getRA3CurLocomotor())
			loco->setAllowInvalidPosition( TRUE );
		return SageAIMoveToState::onEnter();
	}
	virtual StateReturnType update() override
	{
		Object *obj = getMachineOwner();
		Region3D map;
		TheTerrainLogic->getExtentIncludingBorder( &map );
		const Coord3D &pos = *obj->getPosition();
		if (pos.x > map.lo.x && pos.x < map.hi.x && pos.y > map.lo.y && pos.y < map.hi.y)
		{
			// (our paths end at the map's edge: on to the place, as AIMoveAndDeleteState goes)
			AIUpdateInterface *ai = obj->getAI();
			if (!m_extended && !ai->isWaitingForPath() && ai->getPath() != nullptr)
			{
				ai->getPath()->appendNode( &m_to, LAYER_GROUND );
				m_extended = TRUE;
			}
			return SageAIMoveToState::update();
		}
		TheGameLogic->destroyObject( obj );
		return STATE_SUCCESS;
	}
protected:
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		SageAIMoveToState::xfer( xfer );
		xfer->xferCoord3D( &m_to );
		xfer->xferBool( &m_extended );
	}
private:
	Coord3D m_to;
	Bool m_extended;
};
CC3HeadOffMapState::~CC3HeadOffMapState() { }

//-------------------------------------------------------------------------------------------------
static State *makeFlight( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(CC3TakeoffOrLandingState)( machine, (def.param & 1) != 0, (def.param & 2) != 0 ); }
static State *makeEvacuate( StateMachine *machine, const SageFsm::StateDef & ) { return newInstance(CC3EvacuateState)( machine ); }
static State *makeWait( StateMachine *machine, const SageFsm::StateDef & ) { return newInstance(CC3WaitForUnitsToExitState)( machine ); }
static State *makeHeadOff( StateMachine *machine, const SageFsm::StateDef & ) { return newInstance(CC3HeadOffMapState)( machine ); }

/// ChinookAIStateMachine (5C5169): the usual machine's states, then its own. (Not here: 1012 to 1014, its passengers into another
/// container: nothing of the game orders that)
static const SageFsm::MachineDef *machineFor( const SageFsm::MachineDef *usual, Bool fliesOff )
{
	static std::vector<SageFsm::StateDef> s_rows[2];
	static SageFsm::MachineDef s_machines[2];
	std::vector<SageFsm::StateDef> &rows = s_rows[fliesOff ? 1 : 0];
	SageFsm::MachineDef &machine = s_machines[fliesOff ? 1 : 0];
	if (rows.empty())
	{
		rows.assign( usual->rows, usual->rows + usual->count );
		SageFsm::StateDef move = rows[0];
		for (const SageFsm::StateDef &row : rows)
			if (row.id == 1)
				move = row;
		const auto fly = [&rows, move]( StateID id, StateID next ) { SageFsm::StateDef d = move; d.id = id; d.onSuccess = next; d.onFailure = 0; rows.push_back( d ); };
		const auto own = [&rows]( StateID id, const char *name, SageFsm::Factory make, Int param, StateID next )
			{ const SageFsm::StateDef d = { id, name, make, param, next, 0, nullptr, 0, nullptr, 0 }; rows.push_back( d ); };
		const char *flight = "ChinookTakeoffOrLandingState";
		own( TAKE_OFF, flight, makeFlight, 0, 0 );
		own( LAND, flight, makeFlight, 1, 0 );
		fly( GO_AND_LAND, LAND );
		fly( GO_AND_EVACUATE, LAND_AND_EVACUATE );
		own( LAND_AND_EVACUATE, flight, makeFlight, 1, EVACUATE );
		own( EVACUATE, "ChinookEvacuateState", makeEvacuate, 0, TAKE_OFF );
		fly( GO_EVACUATE_LEAVE, LAND_EVACUATE_LEAVE );
		own( LAND_EVACUATE_LEAVE, flight, makeFlight, 1 | 2, EVACUATE_LEAVE );
		own( EVACUATE_LEAVE, "ChinookEvacuateState", makeEvacuate, 0, WAIT_FOR_EXIT );
		own( WAIT_FOR_EXIT, "ChinookWaitForUnitsToExitState", makeWait, 0, TAKE_OFF_LEAVE );
		own( TAKE_OFF_LEAVE, flight, makeFlight, fliesOff ? 2 : 0, fliesOff ? HEAD_OFF_MAP : 0 );
		own( HEAD_OFF_MAP, "ChinookHeadOffMapState", makeHeadOff, 0, 0 );
		machine.name = "ChinookAIStateMachine";
		machine.origCtor = 0x5C5169;
		machine.rows = &rows[0];
		machine.count = (UnsignedShort)rows.size();
	}
	return &machine;
}

//-------------------------------------------------------------------------------------------------
void CC3TransportHelicopterAIUpdateModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3AIUpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "FlyOffMapOnUnload", INI::parseBool, nullptr, offsetof(CC3TransportHelicopterAIUpdateModuleData, m_flyOffMapOnUnload) },
		{ "FlyOffMap", INI::parseInt, nullptr, offsetof(CC3TransportHelicopterAIUpdateModuleData, m_flyOffMap) },
		{ "DelayAfterLoadingOrUnloading", INI::parseReal, nullptr, offsetof(CC3TransportHelicopterAIUpdateModuleData, m_delay) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
CC3TransportHelicopterAIUpdate::CC3TransportHelicopterAIUpdate( Thing *thing, const ModuleData *moduleData ) : RA3AIUpdateInterface( thing, moduleData ) { }
CC3TransportHelicopterAIUpdate::~CC3TransportHelicopterAIUpdate() { }

//-------------------------------------------------------------------------------------------------
CC3TransportHelicopterAIUpdate *CC3TransportHelicopterAIUpdate::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY( "CC3TransportHelicopterAIUpdate" );
	return obj != nullptr ? static_cast<CC3TransportHelicopterAIUpdate *>( obj->findUpdateModule( key ) ) : nullptr;
}

//-------------------------------------------------------------------------------------------------
AIStateMachine *CC3TransportHelicopterAIUpdate::makeStateMachine()
{
	const SageFsm::GameTable *table = OpenCNCRules::fsmTable( getObject() );
	if (table == nullptr || table->root[0] == nullptr)
		return RA3AIUpdateInterface::makeStateMachine();
	return newInstance(SageMachine)( getObject(), table, 0, machineFor( table->root[0], getCC3TransportHelicopterAIUpdateModuleData()->m_flyOffMapOnUnload ),
		"ChinookAIStateMachine" );
}

//-------------------------------------------------------------------------------------------------
UnsignedInt CC3TransportHelicopterAIUpdate::getDelay() const
{
	return (UnsignedInt)(Int)(getCC3TransportHelicopterAIUpdateModuleData()->m_delay * (Real)LOGICFRAMES_PER_SECOND);
}

//-------------------------------------------------------------------------------------------------
Bool CC3TransportHelicopterAIUpdate::isWantedInside( const Object *obj )
{
	const RA3OpenContain *contain = obj->getContain() != nullptr ? dynamic_cast<const RA3OpenContain *>( obj->getContain() ) : nullptr;
	return contain != nullptr && contain->hasObjectsWantingToEnter();
}

//-------------------------------------------------------------------------------------------------
/// (5E89B6)
void CC3TransportHelicopterAIUpdate::enter( StateID state, const Coord3D *where )
{
	getStateMachine()->clear();
	getStateMachine()->setGoalObject( nullptr );
	setGoalPositionClipped( where, CMD_FROM_AI );
	setLastCommandSource( CMD_FROM_AI );
	if (SageMachine *machine = dynamic_cast<SageMachine *>( getStateMachine() ))
		machine->enterGameState( state );
}

//-------------------------------------------------------------------------------------------------
void CC3TransportHelicopterAIUpdate::keep( const AICommandParms &parms )
{
	m_order.store( parms );
	m_kept = TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (61C3ED)
void CC3TransportHelicopterAIUpdate::aiDoCommand( const AICommandParms *parms )
{
	if (!isAllowedToRespondToAiCommands( parms ))
		return;
	if (m_flight == TAKING_OFF || m_flight == LANDING)
	{
		keep( *parms );
		return;
	}
	switch (parms->m_cmd)
	{
		case AICMD_MOVE_TO_POSITION_AND_EVACUATE:
		case AICMD_MOVE_TO_POSITION_AND_EVACUATE_AND_EXIT:
		{
			const Coord3D &pos = *getObject()->getPosition();
			const Real dx = pos.x - parms->m_pos.x, dy = pos.y - parms->m_pos.y, dz = pos.z - parms->m_pos.z;
			if (m_flight == LANDED && dx * dx + dy * dy + dz * dz > 9.0f)
			{
				keep( *parms );
				enter( TAKE_OFF );
				return;
			}
			const Bool leaves = getCC3TransportHelicopterAIUpdateModuleData()->m_flyOffMapOnUnload || parms->m_cmd == AICMD_MOVE_TO_POSITION_AND_EVACUATE_AND_EXIT;
			enter( leaves ? GO_EVACUATE_LEAVE : GO_AND_EVACUATE, &parms->m_pos );
			return;
		}
		case AICMD_IDLE:
		case AICMD_FOLLOW_EXITPRODUCTION_PATH:
		case AICMD_BUSY:
			break;
		case AICMD_EXIT:
			enter( WAIT_FOR_EXIT );
			return;
		case AICMD_EVACUATE:
			if (m_flight == LANDED)
				break;
			keep( *parms );
			enter( LAND_AND_EVACUATE );
			return;
		default:
			if (m_flight == FLYING)
				break;
			keep( *parms );
			enter( TAKE_OFF );
			return;
	}
	m_kept = FALSE;
	RA3AIUpdateInterface::aiDoCommand( parms );
}

//-------------------------------------------------------------------------------------------------
/// (66C845; not here: the airfield that repairs it)
UpdateSleepTime CC3TransportHelicopterAIUpdate::update()
{
	Object *obj = getObject();
	const ContainModuleInterface *contain = obj->getContain();
	if (contain != nullptr && !obj->isEffectivelyDead())
	{
		const Bool empty = contain->getContainedItemsList() == nullptr || contain->getContainedItemsList()->empty();
		if (m_kept)
		{
			AICommandParms parms( AICMD_MOVE_TO_POSITION, CMD_FROM_AI );
			m_order.reconstitute( parms );
			m_kept = FALSE;
			aiDoCommand( &parms );
		}
		else if (contain->hasObjectsWantingToEnterOrExit())
		{
			if (m_flight != LANDED && m_flight != LANDING)
				enter( empty || !getCC3TransportHelicopterAIUpdateModuleData()->m_flyOffMapOnUnload ? LAND : LAND_EVACUATE_LEAVE );
		}
		else if (m_flight == LANDED)
		{
			if (m_quietSince == 0)
				m_quietSince = TheGameLogic->getFrame();
			if (TheGameLogic->getFrame() >= m_quietSince + getDelay())
			{
				m_quietSince = 0;
				enter( empty ? TAKE_OFF_LEAVE : TAKE_OFF );
				if (!empty)
					obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_UNSELECTABLE ) );
			}
		}
	}
	RA3AIUpdateInterface::update();
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/// (60AA89)
Bool CC3TransportHelicopterAIUpdate::isIdle() const
{
	if (m_kept || !RA3AIUpdateInterface::isIdle())
		return FALSE;
	const ContainModuleInterface *contain = getObject()->getContain();
	return !(m_flight == LANDED && contain != nullptr && contain->hasObjectsWantingToEnterOrExit());
}

//-------------------------------------------------------------------------------------------------
/// (5D7258)
AIFreeToExitType CC3TransportHelicopterAIUpdate::getAiFreeToExit( const Object * ) const
{
	return m_flight == LANDED ? FREE_TO_EXIT : WAIT_TO_EXIT;
}

//-------------------------------------------------------------------------------------------------
/// (64B896)
Bool CC3TransportHelicopterAIUpdate::chooseLocomotorSet( LocomotorSetType wst )
{
	return RA3AIUpdateInterface::chooseLocomotorSet( m_flight == LANDED ? LOCOMOTORSET_TAXIING : wst );
}

//-------------------------------------------------------------------------------------------------
void CC3TransportHelicopterAIUpdate::crc( Xfer *xfer )
{
	RA3AIUpdateInterface::crc( xfer );
	xfer->xferInt( &m_flight );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method: version 1, initial version (642129) */
//-------------------------------------------------------------------------------------------------
void CC3TransportHelicopterAIUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3AIUpdateInterface::xfer( xfer );
	xfer->xferBool( &m_kept );
	if (m_kept)
		m_order.doXfer( xfer );
	xfer->xferInt( &m_flight );
	xfer->xferUnsignedInt( &m_quietSince );
}

//-------------------------------------------------------------------------------------------------
void CC3TransportHelicopterAIUpdate::loadPostProcess()
{
	RA3AIUpdateInterface::loadPostProcess();
}
