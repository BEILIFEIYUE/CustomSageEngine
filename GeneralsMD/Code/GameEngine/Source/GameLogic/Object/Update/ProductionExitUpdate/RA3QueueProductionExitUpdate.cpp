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
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3QueueProductionExitUpdate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

//-------------------------------------------------------------------------------------------------
static UnsignedInt exitDelayOf( const RA3QueueProductionExitUpdateModuleData *d )
{
	if ( d->m_exitDelayR4 == ~0u || !RA3Pathfinder::ra3Rules4Game() )
		return d->m_exitDelayData;
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TIME_TRUNC_OLD" );
	return ( old != nullptr && old[0] == '1' ) ? d->m_exitDelayData : d->m_exitDelayR4;
}

//-------------------------------------------------------------------------------------------------
static Bool ra3ExitOld( const char *v ) { return v != nullptr && v[0] == '1'; }

static Bool ra3ExpansionGateOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !ra3ExitOld( GGC_LOGIC_ENV( "GGC_RA3_EXIT_EXPANSION_GATE_OLD" ) );
}

static Bool ra3ExitHeldClearOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !ra3ExitOld( GGC_LOGIC_ENV( "GGC_RA3_EXIT_HELD_CLEAR_OLD" ) );
}

static Bool ra3RallyOffset40On()
{
	return RA3Pathfinder::ra3Rules4Game() && !ra3ExitOld( GGC_LOGIC_ENV( "GGC_RA3_RALLY_OFFSET40_OLD" ) );
}

static Bool ra3IdleAsExitGate( const Object *obj, AIUpdateInterface *ai )
{
	if ( obj->isEffectivelyDead() )
		return TRUE;
	const StateMachine *machine = ai->getRootStateMachine();
	return machine == nullptr || machine->isInIdleState();
}

static Bool ra3ExitPathHeld( const Object *obj, AIUpdateInterface *ai )
{
	if ( !RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_EXPANSION_UNIT ) || !ra3ExpansionGateOn() )
		return FALSE;
	return !ra3IdleAsExitGate( obj, ai );
}

static void ra3SnapExitPoint( const Object *obj, Coord3D *pos )
{
	const Bool odd = ( RA3Pathfinder::ra3FootprintN( obj ) & 1 ) != 0;
	const Int X = odd ? (Int)( pos->x * 0.05f ) : (Int)( pos->x * 0.05f + 0.5f );
	const Int Y = odd ? (Int)( pos->y * 0.05f ) : (Int)( pos->y * 0.05f + 0.5f );
	pos->x = ( (Real)X + ( odd ? 0.5f : 0.05f ) ) * 20.0f;
	pos->y = ( (Real)Y + ( odd ? 0.5f : 0.05f ) ) * 20.0f;
	pos->z = TheTerrainLogic->getLayerHeight( pos->x, pos->y, LAYER_GROUND );
}

//-------------------------------------------------------------------------------------------------
RA3QueueProductionExitUpdate::RA3QueueProductionExitUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	m_currentDelay = 0;
	m_creationClearDistance = 0;
	m_rallyPoint.zero();
	m_rallyPointExists = false;
	m_currentBurstCount = 0;
	const RA3QueueProductionExitUpdateModuleData *md = getRA3QueueProductionExitUpdateModuleData();
	if ( md )
	{
		m_currentBurstCount = md->m_initialBurst;
	}
}

//-------------------------------------------------------------------------------------------------
RA3QueueProductionExitUpdate::~RA3QueueProductionExitUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void RA3QueueProductionExitUpdate::exitObjectViaDoor( Object *newObj, ExitDoorType exitDoor )
{
	DEBUG_ASSERTCRASH( exitDoor == DOOR_1, ( "multiple exit doors not supported here" ) );

	Object *creationObject = getObject();
	if ( creationObject )
	{
		const RA3QueueProductionExitUpdateModuleData *md = getRA3QueueProductionExitUpdateModuleData();

		Real exitAngle = creationObject->getOrientation();
		const Matrix3D *transform = creationObject->getTransformMatrix();
		Vector3 loc;
		Coord3D createPoint;

		loc.Set( md->m_unitCreatePoint.x, md->m_unitCreatePoint.y, md->m_unitCreatePoint.z );
		transform->Transform_Vector( *transform, loc, &loc );

		Bool creationInAir = FALSE;
		Real waterZ = 0.0f;
		const char *akulaDiveOld = GGC_LOGIC_ENV( "GGC_RA3_AKULA_EXIT_DIVE_OLD" );
		const Bool ra3WaterSurfaceExit = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!( akulaDiveOld != nullptr && akulaDiveOld[0] == '1' );
		if ( ra3WaterSurfaceExit && TheTerrainLogic && TheTerrainLogic->isUnderwater( loc.X, loc.Y, &waterZ ) && !md->m_allowAirborneCreationData )
		{
			loc.Z = waterZ;
			creationInAir = FALSE;
		}
		else
		{
			if ( TheTerrainLogic )
			{
				if ( loc.Z != TheTerrainLogic->getGroundHeight( loc.X, loc.Y ) )
					creationInAir = TRUE;
			}
			if ( creationInAir && !md->m_allowAirborneCreationData )
				loc.Z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight( loc.X, loc.Y ) : 0.0f;
		}

		createPoint.x = loc.X;
		createPoint.y = loc.Y;
		createPoint.z = loc.Z;

		newObj->setPosition( &createPoint );
		newObj->setOrientation( exitAngle );
		if ( ra3WaterSurfaceExit && TheTerrainLogic && TheTerrainLogic->isUnderwater( createPoint.x, createPoint.y, &waterZ ) )
		{
			if ( RA3AIUpdateInterface *newAI = RA3AIUpdateInterface::of( newObj ) )
				if ( const RA3Locomotor *loco = newAI->getRA3CurLocomotor() )
					if ( loco->ra3SeaStepOn() && loco->getPreferredHeight() < -5.0f )
					{
						newObj->setModelConditionState( MODELCONDITION_USER_4 );
					}
		}

		PhysicsBehavior *newObjectPhysics = newObj->getPhysics();
		PhysicsBehavior *myPhysics = creationObject->getPhysics();

		if ( RA3PhysicsBehavior::ra3ThrowOn() )
		{
			// (7B6A00 -> 771420) made in the air by something that moves: thrown along its front at its locomotor's speed
			const Real speed = creationInAir ? RA3PhysicsBehavior::ra3CarrierSpeed( creationObject ) : 0.0f;
			if ( speed > 0.01f )
			{
				Coord3D v = RA3PhysicsBehavior::ra3Facing( creationObject );
				v.x *= speed;
				v.y *= speed;
				v.z *= speed;
				RA3PhysicsBehavior::ra3Throw( newObj, v );
			}
		}
		else if ( ( myPhysics != nullptr ) && creationInAir && ( newObjectPhysics != nullptr ) )
		{
			Coord3D startingForce = *myPhysics->getVelocity();
			startingForce.x *= newObjectPhysics->getMass();
			startingForce.y *= newObjectPhysics->getMass();
			startingForce.z *= newObjectPhysics->getMass();
			newObjectPhysics->applyMotiveForce( &startingForce );

			const Real STARTING_PITCH_COEFF = 0.04f;
			Real pitchRate = newObjectPhysics->getCenterOfMassOffset() * STARTING_PITCH_COEFF;
			newObjectPhysics->setPitchRate( pitchRate );
		}

		TheAI->pathfinder()->addObjectToPathfindMap( newObj );
		Coord3D tmp;
		getNaturalRallyPoint( tmp );
		if ( ra3RallyOffset40On() )
			ra3SnapExitPoint( newObj, &tmp );
		else
			TheAI->pathfinder()->snapPosition( newObj, &tmp );
		std::vector<Coord3D> exitPath;
		exitPath.push_back( tmp );

		AIUpdateInterface *ai = newObj->getAIUpdateInterface();
		if ( ra3ExitHeldClearOn() && newObj->isDisabledByType( DISABLED_HELD ) && !( ai != nullptr && ra3ExitPathHeld( newObj, ai ) ) )
		{
			newObj->clearDisabled( DISABLED_HELD );
			if ( getenv( "GGC_RA3_EXIT_LOG" ) != nullptr )
				fprintf( stderr, "[exit] f%u %u %s: HELD cleared at its exit (EXIT_HELD_CLEAR)\n", TheGameLogic ? TheGameLogic->getFrame() : 0u,
					(unsigned)newObj->getID(), newObj->getTemplate()->getName().str() );
		}
		if ( RA3Pathfinder::ra3ExitRallyReachOn() )
		{
			const Bool hasRally = m_rallyPointExists && !RA3GameObjectTemplate::of(newObj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE );
			Bool rallyReach = TRUE;
			if ( hasRally )
			{
				if ( ai != nullptr )
					rallyReach = RA3Pathfinder::get()->ra3QuickReach( "exit_rally", newObj, ai->getPathfindLocoProps(),
						&exitPath.front(), &m_rallyPoint, creationObject->getID() );
				exitPath.push_back( m_rallyPoint );
			}
			if ( ai != nullptr && !newObj->isKindOf( KINDOF_HARVESTER ) )
			{
				if ( !RA3Pathfinder::get()->ra3ExitPackAdjust( exitPath, hasRally, newObj, ai->getPathfindLocoProps(), creationObject->getID() )
					&& hasRally && !rallyReach )
				{
					exitPath.pop_back();
					RA3Pathfinder::get()->ra3ExitPackAdjust( exitPath, FALSE, newObj, ai->getPathfindLocoProps(), creationObject->getID() );
				}
			}
			if ( !hasRally && exitPath.size() == 1 )
				exitPath.push_back( exitPath.front() );
		}
		else if ( m_rallyPointExists )
		{
			tmp = m_rallyPoint;
			if ( ai && ai->isDoingGroundMovement() )
			{
				if ( TheAI->pathfinder()->adjustDestination( newObj, ai->getPathfindLocoProps(), &tmp ) )
					exitPath.push_back( RA3AIUpdateInterface::ra3ExitLeg1On() ? m_rallyPoint : tmp );
			}
		}
		else
		{
			exitPath.push_back( tmp );
		}
		const Bool ra3Held = ai != nullptr && ra3ExitPathHeld( newObj, ai );
		if ( getenv( "GGC_RA3_EXIT_LOG" ) != nullptr )
			fprintf( stderr, "[exit] f%u %u %s from %u %s: %d point(s) (%.2f %.2f)%s state %u%s\n", TheGameLogic ? TheGameLogic->getFrame() : 0u,
				(unsigned)newObj->getID(), newObj->getTemplate()->getName().str(), (unsigned)creationObject->getID(),
				creationObject->getTemplate()->getName().str(), (int)exitPath.size(), exitPath.front().x, exitPath.front().y,
				m_rallyPointExists ? " rally" : "", ai ? (unsigned)ai->getMachineStateID() : 0u, ra3Held ? " held" : "" );
		if ( ai && !ra3Held )
		{
			ai->aiFollowExitProductionPath( &exitPath, creationObject, CMD_FROM_AI );
		}
		m_currentDelay = exitDelayOf( md );

		if ( m_currentBurstCount )
			m_currentBurstCount--;
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueProductionExitUpdate::getExitPosition( Coord3D &exitPosition ) const
{
	const Object *obj = getObject();
	if ( !obj )
		return FALSE;

	const Matrix3D *transform = obj->getTransformMatrix();
	const RA3QueueProductionExitUpdateModuleData *md = getRA3QueueProductionExitUpdateModuleData();

	Vector3 loc;
	loc.Set( md->m_unitCreatePoint.x, md->m_unitCreatePoint.y, md->m_unitCreatePoint.z );
	transform->Transform_Vector( *transform, loc, &loc );

	exitPosition.x = loc.X;
	exitPosition.y = loc.Y;
	exitPosition.z = loc.Z;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
ExitDoorType RA3QueueProductionExitUpdate::reserveDoorForExit( const ThingTemplate *objType, Object *specificObject )
{
	return isFreeToExit() ? DOOR_1 : DOOR_NONE_AVAILABLE;
}

//-------------------------------------------------------------------------------------------------
void RA3QueueProductionExitUpdate::unreserveDoorForExit( ExitDoorType exitDoor )
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueProductionExitUpdate::isFreeToExit() const
{
	Bool stillBursting = ( m_currentBurstCount > 0 );
	Bool stillDelaying = ( m_currentDelay != 0 );

	if ( stillBursting )
	{
		return TRUE;
	}

	return ( !stillDelaying );
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3QueueProductionExitUpdate::update()
{
	if ( isFreeToExit() )
	{
		m_currentDelay = 0;
		return UPDATE_SLEEP_NONE;
	}

	m_currentDelay--;
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3QueueProductionExitUpdate::exitObjectByBudding( Object *newObj, Object *budHost )
{
	if ( budHost )
	{
		const Coord3D *newPos = budHost->getPosition();
		Real newAngle = budHost->getOrientation();
		PathfindLayerEnum newLayer = budHost->getLayer();

		newObj->setPosition( newPos );
		newObj->setOrientation( newAngle );
		newObj->setLayer( newLayer );
	}
	else
	{
		newObj->setPosition( getObject()->getPosition() );
		newObj->setOrientation( getObject()->getOrientation() );
	}

	AIUpdateInterface *ai = newObj->getAI();
	if ( ai )
	{
		ai->aiMoveToPosition( newObj->getPosition(), CMD_FROM_AI );
	}

	const RA3QueueProductionExitUpdateModuleData *data = getRA3QueueProductionExitUpdateModuleData();
	m_currentDelay = exitDelayOf( data );

	if ( m_currentBurstCount )
		m_currentBurstCount--;
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueProductionExitUpdate::getNaturalRallyPoint( Coord3D &rallyPoint, Bool offset ) const
{
	const RA3QueueProductionExitUpdateModuleData *data = getRA3QueueProductionExitUpdateModuleData();
	Vector3 p;

	p.X = data->m_naturalRallyPoint.x;
	p.Y = data->m_naturalRallyPoint.y;
	p.Z = data->m_naturalRallyPoint.z;

	if ( offset )
	{
		Vector3 offsetVec = p;
		offsetVec.Normalize();
		offsetVec *= ra3RallyOffset40On() ? 40.0f : ( 2 * PATHFIND_CELL_SIZE_F );
		p += offsetVec;
	}

	const Matrix3D *transform = getObject()->getTransformMatrix();
	transform->Transform_Vector( *transform, p, &p );
	rallyPoint.x = p.X;
	rallyPoint.y = p.Y;
	rallyPoint.z = p.Z;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3QueueProductionExitUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3QueueProductionExitUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );

	xfer->xferUnsignedInt( &m_currentDelay );
	xfer->xferCoord3D( &m_rallyPoint );
	xfer->xferBool( &m_rallyPointExists );
	xfer->xferReal( &m_creationClearDistance );
	xfer->xferUnsignedInt( &m_currentBurstCount );
}

//-------------------------------------------------------------------------------------------------
void RA3QueueProductionExitUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
