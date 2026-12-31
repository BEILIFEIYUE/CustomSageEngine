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
#include "Common/SageGame.h"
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
#include "GameLogic/Module/RA3QueueProductionExitUpdate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Orders.h"

//-------------------------------------------------------------------------------------------------
static UnsignedInt exitDelayOf( const RA3QueueProductionExitUpdateModuleData *d )
{
	if ( d->m_exitDelayR4 == ~0u || !RA3Pathfinder::ra3Rules4Game() )
		return d->m_exitDelayData;
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_TIME_TRUNC_OLD" );
	return ( old != nullptr && old[0] == '1' ) ? d->m_exitDelayData : d->m_exitDelayR4;
}

//-------------------------------------------------------------------------------------------------
static Bool ra3ExitOld( const char *v ) { return v != nullptr && v[0] == '1'; }

static Bool ra3ExpansionGateOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !ra3ExitOld( CSE_LOGIC_ENV( "CSE_RA3_EXIT_EXPANSION_GATE_OLD" ) );
}

static Bool ra3ExitHeldClearOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !ra3ExitOld( CSE_LOGIC_ENV( "CSE_RA3_EXIT_HELD_CLEAR_OLD" ) );
}

/// (7B6A00, E1) it comes out turned by the module's PlacementViewAngle (45 degrees at the three barracks). CSE_RA3_EXIT_ANGLE_OLD=1, or
/// Command & Conquer 3's games: as the building stands
static Bool ra3ExitAngleOn()
{
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !ra3ExitOld( CSE_LOGIC_ENV( "CSE_RA3_EXIT_ANGLE_OLD" ) );
}

/// (7B6A00, E1) no rally point: the exit path is the natural rally point alone. CSE_RA3_EXIT_ONE_POINT_OLD=1, or Command & Conquer 3's
/// games (theirs not read): that point twice, Generals' way
static Bool ra3ExitOnePointOn()
{
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !ra3ExitOld( CSE_LOGIC_ENV( "CSE_RA3_EXIT_ONE_POINT_OLD" ) );
}

static Bool ra3RallyOffset40On()
{
	return RA3Pathfinder::ra3Rules4Game() && !ra3ExitOld( CSE_LOGIC_ENV( "CSE_RA3_RALLY_OFFSET40_OLD" ) );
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

/// (7B6F00 to 7B6F61, E1) can it get from the way out to the rally point: with the set it leaves factories by (17), if it has one (ships: shallow
/// water too), else with the one in use. CSE_RA3_EXIT_REACH_SET_OLD=1: always with the one in use
static Bool ra3RallyReached( Object *obj, const AIUpdateInterface *ai, const Coord3D *from, const Coord3D *rally, ObjectID factory )
{
	LocomotorSurfaceTypeMask surfaces;
	UnsignedInt ra3Surfaces;
	if ( Sage::isRedAlert3Family() && !ra3ExitOld( CSE_LOGIC_ENV( "CSE_RA3_EXIT_REACH_SET_OLD" ) ) &&
			RA3AIUpdateInterface::fromAI( ai )->ra3SurfacesOfSet( LOCOMOTORSET_EXITING_PRODUCTION, surfaces, ra3Surfaces ) && ra3Surfaces != 0 )
		return RA3Pathfinder::get()->ra3QuickReachInteraction( obj, surfaces, ra3Surfaces, from, rally, factory );
	return RA3Pathfinder::get()->ra3QuickReach( "exit_rally", obj, ai->getPathfindLocoProps(), from, rally, factory );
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
/** (7E0BC0, E1) no delay, no rally point; its first ones come out without one between them */
RA3QueueProductionExitUpdate::RA3QueueProductionExitUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ),
	m_currentDelay( 0 ), m_rallyPointExists( FALSE ), m_creationClearDistance( 0.0f ),
	m_currentBurstCount( static_cast<const RA3QueueProductionExitUpdateModuleData *>( moduleData )->m_initialBurst )
{
	m_rallyPoint.zero();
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

		const Real exitAngle = normalizeAngle( creationObject->getOrientation() + ( ra3ExitAngleOn() ? md->m_placementViewAngle : 0.0f ) );
		const Matrix3D *transform = creationObject->getTransformMatrix();
		Vector3 loc;
		Coord3D createPoint;

		loc.Set( md->m_unitCreatePoint.x, md->m_unitCreatePoint.y, md->m_unitCreatePoint.z );
		transform->Transform_Vector( *transform, loc, &loc );

		Bool creationInAir = FALSE;
		Real waterZ = 0.0f;
		const char *akulaDiveOld = CSE_LOGIC_ENV( "CSE_RA3_AKULA_EXIT_DIVE_OLD" );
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
				// (7B6A00) in the air: more than 1 over the ground. CSE_RA3_EXIT_AIR_OLD=1: anywhere but right on it, under it as well
				const Real ground = TheTerrainLogic->getGroundHeight( loc.X, loc.Y );
				creationInAir = RA3PhysicsBehavior::ra3Own( CSE_LOGIC_ENV( "CSE_RA3_EXIT_AIR_OLD" ) ) ? loc.Z > ground + 1.0f : loc.Z != ground;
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
					if ( RA3Locomotor::ra3BreachShownOld() && loco->ra3SeaStepOn() && loco->getPreferredHeight() < -5.0f )
					{
						newObj->setModelConditionState( MODELCONDITION_USER_4 );
					}
		}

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
			if ( getenv( "CSE_RA3_EXIT_LOG" ) != nullptr )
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
					rallyReach = ra3RallyReached( newObj, ai, &exitPath.front(), &m_rallyPoint, creationObject->getID() );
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
			if ( !hasRally && exitPath.size() == 1 && !ra3ExitOnePointOn() )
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
		else if ( !ra3ExitOnePointOn() )
		{
			exitPath.push_back( tmp );
		}
		const Bool ra3Held = ai != nullptr && ra3ExitPathHeld( newObj, ai );
		if ( getenv( "CSE_RA3_EXIT_LOG" ) != nullptr )
			fprintf( stderr, "[exit] f%u %u %s from %u %s: %d point(s) (%.2f %.2f)%s state %u%s\n", TheGameLogic ? TheGameLogic->getFrame() : 0u,
				(unsigned)newObj->getID(), newObj->getTemplate()->getName().str(), (unsigned)creationObject->getID(),
				creationObject->getTemplate()->getName().str(), (int)exitPath.size(), exitPath.front().x, exitPath.front().y,
				m_rallyPointExists ? " rally" : "", ai ? (unsigned)ai->getMachineStateID() : 0u, ra3Held ? " held" : "" );
		if ( ai && !ra3Held )
		{
			{
				const RA3Orders::AsCommand asCommand;	// (7B6A00 -> 787500)
				ai->aiFollowExitProductionPath( &exitPath, creationObject, CMD_FROM_AI );
			}
		}
		oneCameOut();
	}
}

//-------------------------------------------------------------------------------------------------
/** (7B6A00's and 721100's end, E1) ExitDelaySeconds till the next one; one less without it */
void RA3QueueProductionExitUpdate::oneCameOut()
{
	m_currentDelay = exitDelayOf( getRA3QueueProductionExitUpdateModuleData() );
	if ( m_currentBurstCount > 0 )
		--m_currentBurstCount;
}

//-------------------------------------------------------------------------------------------------
/** (6EE7E0, E1) UnitCreatePoint in the world */
Bool RA3QueueProductionExitUpdate::getExitPosition( Coord3D &exitPosition ) const
{
	getObject()->convertBonePosToWorldPos( &getRA3QueueProductionExitUpdateModuleData()->m_unitCreatePoint, nullptr, &exitPosition, nullptr );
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
/** (6EE910, E1) */
Bool RA3QueueProductionExitUpdate::isFreeToExit() const
{
	return m_currentBurstCount != 0 || m_currentDelay == 0;
}

//-------------------------------------------------------------------------------------------------
/** (6D8CB0, E1) none left to come out at once: the delay runs; else there is none */
UpdateSleepTime RA3QueueProductionExitUpdate::update()
{
	m_currentDelay = m_currentBurstCount == 0 && m_currentDelay > 0 ? m_currentDelay - 1 : 0;
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (721100, E1) out of another, where it stands and on its layer; without one, where the building stands. It is told to go where it is */
void RA3QueueProductionExitUpdate::exitObjectByBudding( Object *newObj, Object *budHost )
{
	const Object *from = budHost != nullptr ? budHost : getObject();
	newObj->setPosition( from->getPosition() );
	newObj->setOrientation( from->getOrientation() );
	if ( budHost != nullptr )
		newObj->setLayer( budHost->getLayer() );
	if ( AIUpdateInterface *ai = newObj->getAI() )
		{
			const RA3Orders::AsCommand asCommand;	// (721100 -> 787500)
			ai->aiMoveToPosition( newObj->getPosition(), CMD_FROM_AI );
		}
	oneCameOut();
}

//-------------------------------------------------------------------------------------------------
/** (70C690, E1) NaturalRallyPoint, 40 further out if asked (none: there), in the world */
Bool RA3QueueProductionExitUpdate::getNaturalRallyPoint( Coord3D &rallyPoint, Bool offset ) const
{
	Coord3D p = getRA3QueueProductionExitUpdateModuleData()->m_naturalRallyPoint;
	if ( offset )
	{
		Vector3 further( p.x, p.y, p.z );
		further.Normalize();
		further *= ra3RallyOffset40On() ? 40.0f : 2 * PATHFIND_CELL_SIZE_F;
		p.x += further.X;
		p.y += further.Y;
		p.z += further.Z;
	}
	getObject()->convertBonePosToWorldPos( &p, nullptr, &rallyPoint, nullptr );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3QueueProductionExitUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** (6EE940; its +68, the squad whose last member is to come, no Red Alert 3 building makes) */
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
