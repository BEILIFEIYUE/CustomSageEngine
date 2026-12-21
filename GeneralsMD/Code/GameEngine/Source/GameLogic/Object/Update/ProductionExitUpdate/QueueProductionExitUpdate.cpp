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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: QueueProductionExitUpdate.cpp /////////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood, January, 2002
// Desc:		Hand off produced Units to me so I can Exit them into the world with my specific style
//					This instance refuses to spit a second out until the first is clear
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"	// (S-A3) GGC_RA3_TIME_TRUNC_OLD
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/QueueProductionExitUpdate.h"

//-------------------------------------------------------------------------------------------------
/// (S-A3; Red Alert 3, rules 4) the delay before the next one comes out: the original's frames, truncated (ExitDelayR4,
/// the import's; IDA R34-06, E2), unless GGC_RA3_TIME_TRUNC_OLD=1; not given (every other game): ExitDelay as before
static UnsignedInt exitDelayOf(const QueueProductionExitUpdateModuleData *d)
{
	if (d->m_exitDelayR4 == ~0u || !Pathfinder::ra3Rules4Game())
		return d->m_exitDelayData;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TIME_TRUNC_OLD");
	return (old != nullptr && old[0] == '1') ? d->m_exitDelayData : d->m_exitDelayR4;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, the exit package P1; IDA round 37 R37-26' / C37-1, claude_docs/r37_result_C.md, E1 + E2; t35d
/// 1922, E3): the original's exit (7B6A00, QueueProductionExitUpdate's exit interface C1EB3C, built by 7E0BC0): its gate
/// (=1: as before); (the exit package 2, MR-1 a; the user 11-24 10:50 Toronto, after t22d / t22c / t22b, E3: the three
/// factions' naval yards' and the war factory's ends, and t38m's three refineries) the end of its path: 70C690's 40 out and
/// 691500's 20-unit snap (=1: as before). Not here: 7B6A00's one point without a rally point (2813; claude_docs/exit_rows.txt
/// X-10)
static Bool ra3ExitOld( const char *v ) { return v != nullptr && v[0] == '1'; }
/// (P1) the gate on the exit path's command, unless GGC_RA3_EXIT_EXPANSION_GATE_OLD=1
static Bool ra3ExpansionGateOn()
{
	return Pathfinder::ra3Rules4Game() && !ra3ExitOld( GGC_LOGIC_ENV("GGC_RA3_EXIT_EXPANSION_GATE_OLD") );
}
/// OpenCNC (rules 4, E255 12-13, the fourth cycle's no. 5: EXIT_HELD_CLEAR; R51-88) the factory's HELD cleared in the exit, unless
/// GGC_RA3_EXIT_HELD_CLEAR_OLD=1
static Bool ra3ExitHeldClearOn()
{
	return Pathfinder::ra3Rules4Game() && !ra3ExitOld( GGC_LOGIC_ENV("GGC_RA3_EXIT_HELD_CLEAR_OLD") );
}
/// (MR-1 a) the natural rally point pushed out 40 (70C690) and the exit snapped as 691500, unless GGC_RA3_RALLY_OFFSET40_OLD=1
static Bool ra3RallyOffset40On()
{
	return Pathfinder::ra3Rules4Game() && !ra3ExitOld( GGC_LOGIC_ENV("GGC_RA3_RALLY_OFFSET40_OLD") );
}

/// (P1; 76C560, r27 w27.c 1486-1503, E1: the AI's vt+0x208) idle as the original's exit asks it: dead (the object's +1137
/// bit 0, EFFECTIVELY_DEAD) -> idle; the root machine with no current state -> idle; else the current state's vt+36 (ours:
/// State::isIdle; a SageState's is its row's SF_IDLE or its child's current state's, 7F10A0). Not
/// AIUpdateInterface::isIdle: it reads neither the death nor the empty machine, and takes Generals' AI_IDLE number too.
/// The root machine: ra3RootMachine (the AI module's machine; getStateMachine is protected)
static Bool ra3IdleAsExitGate( const Object *obj, AIUpdateInterface *ai )
{
	if ( obj->isEffectivelyDead() )
		return TRUE;
	const StateMachine *machine = ai->ra3RootMachine();
	return machine == nullptr || machine->isInIdleState();
}

/// (P1; 7B6A00 fc31.c 2838-2840, machine code 7B6F9D-7B6FBF: `!(template KindOf word 7 & 0x100000) || AI->vt+0x208()`, E1 +
/// E2) the exit path's command (cmd 10; NoExitPath's cmd 5, which no Red Alert 3 structure sets) is given only to an object
/// that is not an EXPANSION_UNIT (KindOf 244) or whose AI is idle; else none, the object left where the exit put it. A
/// new object is in its machine's default state by then (Object 7C1C90 -> 6D9220, E1; ours: the AI module's
/// initDefaultState at its creation): the Allied miner (EXPANSION_UNIT; the refinery's free one and the war factory's) in
/// 2000 LocateNode, not idle: no command, 2000 finds its ore from where it stands (t35d 1922: no command, E3); the Soviet
/// and Imperial miners (no EXPANSION_UNIT) as before (cmd 10; D23's 979 / 981 / 985, E3); the MCVs and the Surveyor
/// (EXPANSION_UNIT, UnitAIStateMachine: mode 7, its default 0 Idle) as before. Only this exit's gate is known (the
/// Default / SupplyCenter / SpawnPoint exits' vt+8 not exported)
/// (E265 12-16, a comment; R52TA-20, r52_result_TA 9, 81E330, E2 + E3: "in 2000 whatever built it" holds for the miner a refinery
/// brings; one whose producer is no REFINERY, or made once the player's count 20 has reached count 39, starts in 0 Idle, takes the
/// exit path and stays idle (t52a 1167). Recorded only: ours keeps every Allied miner in 2000, the user's decision of 12-16)
static Bool ra3ExitPathHeld( const Object *obj, AIUpdateInterface *ai )
{
	if ( !obj->getTemplate()->hasRA3KindOfExtra( ThingTemplate::RA3_KIND_EXPANSION_UNIT ) || !ra3ExpansionGateOn() )
		return FALSE;
	return !ra3IdleAsExitGate( obj, ai );
}

/// (MR-1 a; 691500 exit37.c 29-64, the footprint's count 688400 r27 gs27.c 3260-3282, E1; t38m 7B6EA4 (1021, 1521) / (1181,
/// 1701) / (2581, 1101) and t22d / t22c / t22b's ten ends, E3) the exit path's first point on Red Alert 3's 20-unit cells by
/// the object's footprint: n = Pathfinder::ra3FootprintN (D = 2 x the bounding radius, 20 < D < 40: 40; int(D x 0.05 + 0.3),
/// at least 1; the template's PathfindDiameter (+272) not mapped, as there: no Red Alert 3 unit has one); odd n: the cell's
/// centre ((trunc(x / 20) + 0.5) x 20; the Shogun's (5810, 1130)), even n: the corner rounded to, (round(x / 20) + 0.05) x 20
/// = 20k + 1 (a miner, the Dreadnought, the Carrier). z: the ground's there, as snapPosition's
static void ra3SnapExitPoint( const Object *obj, Coord3D *pos )
{
	const Bool odd = ( Pathfinder::ra3FootprintN( obj ) & 1 ) != 0;
	const Int X = odd ? (Int)( pos->x * 0.05f ) : (Int)( pos->x * 0.05f + 0.5f );
	const Int Y = odd ? (Int)( pos->y * 0.05f ) : (Int)( pos->y * 0.05f + 0.5f );
	pos->x = ( (Real)X + ( odd ? 0.5f : 0.05f ) ) * 20.0f;
	pos->y = ( (Real)Y + ( odd ? 0.5f : 0.05f ) ) * 20.0f;
	pos->z = TheTerrainLogic->getLayerHeight( pos->x, pos->y, LAYER_GROUND );
}

//-------------------------------------------------------------------------------------------------
QueueProductionExitUpdate::QueueProductionExitUpdate( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{
	m_currentDelay = 0;

	m_creationClearDistance = 0;
	m_rallyPoint.zero();
	// no rally point has been set
	m_rallyPointExists = false;
	m_currentBurstCount = 0;
	const QueueProductionExitUpdateModuleData* md = getQueueProductionExitUpdateModuleData();
	if (md) //sanity
	{
		m_currentBurstCount = md->m_initialBurst;
	}
}

//-------------------------------------------------------------------------------------------------
QueueProductionExitUpdate::~QueueProductionExitUpdate()
{
}

//-------------------------------------------------------------------------------------------------
void QueueProductionExitUpdate::exitObjectViaDoor( Object *newObj, ExitDoorType exitDoor )
{
	DEBUG_ASSERTCRASH(exitDoor == DOOR_1, ("multiple exit doors not supported here"));

	Object *creationObject = getObject();
	if (creationObject)
	{
		const QueueProductionExitUpdateModuleData* md = getQueueProductionExitUpdateModuleData();

		Real exitAngle = creationObject->getOrientation();
		const Matrix3D *transform = creationObject->getTransformMatrix();
		Vector3 loc;
		Coord3D createPoint;

		//
		// calculate the position to create the object at, we take the coord specified
		// in INI which is in model space, rotate it to match the building angle
		// and translate for building location via a transform call
		//
		loc.Set( md->m_unitCreatePoint.x, md->m_unitCreatePoint.y, md->m_unitCreatePoint.z );
		transform->Transform_Vector( *transform, loc, &loc );

		Bool creationInAir = FALSE;
		Real waterZ = 0.0f;
		const char *akulaDiveOld = GGC_LOGIC_ENV("GGC_RA3_AKULA_EXIT_DIVE_OLD");
		const Bool ra3WaterSurfaceExit = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			!(akulaDiveOld != nullptr && akulaDiveOld[0] == '1');
		// OpenCNC (Soviet Playtest-20 S8: 0x007B6A00 QueueProductionExitUpdate::exitObjectViaDoor)
		// Retail checks TerrainLogic::isUnderwater first and places naval exits on the water surface (waterZ), so submarines
		// like Akula (PreferredHeight=-40, SEA_LEVEL_SMOOTH_Z) emerge at the Naval Yard surface and smoothly dive down
		// via Locomotor::ra3SeaStep + STATE_FromBreach (USER_4) instead of snapping to the seabed (-45).
		if (ra3WaterSurfaceExit && TheTerrainLogic && TheTerrainLogic->isUnderwater( loc.X, loc.Y, &waterZ ) && !md->m_allowAirborneCreationData)
		{
			loc.Z = waterZ;
			creationInAir = FALSE;
		}
		else
		{
			if( TheTerrainLogic )
			{
				if( loc.Z != TheTerrainLogic->getGroundHeight( loc.X, loc.Y ) )
					creationInAir = TRUE;
			}
			// make sure the point is on the terrain
			if( creationInAir && !md->m_allowAirborneCreationData )
				loc.Z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight( loc.X, loc.Y ) : 0.0f;
		}

		// we need it in Coord3D form
		createPoint.x = loc.X;
		createPoint.y = loc.Y;
		createPoint.z = loc.Z;

		newObj->setPosition( &createPoint );
		newObj->setOrientation( exitAngle );
		if (ra3WaterSurfaceExit && TheTerrainLogic && TheTerrainLogic->isUnderwater( createPoint.x, createPoint.y, &waterZ ))
		{
			if (AIUpdateInterface *newAI = newObj->getAI())
				if (const Locomotor *loco = newAI->getCurLocomotor())
					if (loco->ra3SeaStepOn() && loco->getPreferredHeight() < -5.0f)
					{
						newObj->setModelConditionState( MODELCONDITION_USER_4 );
					}
		}

		//
		// Objects that are created in the air from producers that are in the air get
		// a kick that will make their starting speed equal mine.
		//
		PhysicsBehavior *newObjectPhysics = newObj->getPhysics();
		PhysicsBehavior *myPhysics = creationObject->getPhysics();

		if( (myPhysics != nullptr) && creationInAir && (newObjectPhysics != nullptr) )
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


		/** @todo This really should be automatically wrapped up in an activation sequence
		for objects in general */
		// tell the AI about it
		TheAI->pathfinder()->addObjectToPathfindMap( newObj );
		Coord3D tmp;
		getNaturalRallyPoint(tmp);
		// Grid it.
		// OpenCNC (rules 4, MR-1 a): as 691500, on Red Alert 3's 20-unit cells (ra3SnapExitPoint); GGC_RA3_RALLY_OFFSET40_OLD=1:
		// our 10-unit cells, as before
		if (ra3RallyOffset40On())
			ra3SnapExitPoint(newObj, &tmp);
		else
			TheAI->pathfinder()->snapPosition(newObj, &tmp);
		std::vector<Coord3D> exitPath;
		exitPath.push_back(tmp);

		AIUpdateInterface  *ai = newObj->getAIUpdateInterface();
		// OpenCNC (rules 4, E255 12-13, the fourth cycle's no. 5: EXIT_HELD_CLEAR; R51-88, r51_result_C-cont, R51C-88-2, E2: 7B6A00's
		// 7B6FC5-7B6FF7, its exit data's byte +0x2D (no Red Alert 3 data writes it) 0 -> 745A50(obj, 3), before 74AB50's exit path command
		// at 7B7062; t25g, E3: cmd 10 in the HELD's own frame) the HELD ProductionUpdate set for a JustBuiltTime in this call (the ore
		// collectors, the King Oni) off now, before the exit path and its command; not for the EXPANSION_UNIT left without a command
		// (7B6F9D-7B6FBF skips both: ra3ExitPathHeld). MC JUST_BUILT keeps its n frames. The original's HELD lasts no frame (the playtest of
		// 12-13 item 7's first half; what it does with an order on the way is another matter: status 93). GGC_RA3_EXIT_HELD_CLEAR_OLD=1:
		// kept its n frames, as before
		// (E265 12-16, a comment; R52TA-18, E3 + E2: the original's order is 7B6F69 the rally point, 745A50(obj, 3), 7B7062 the exit path;
		// ours clears first, in the same call, nothing to see: E255-D4 final)
		if (ra3ExitHeldClearOn() && newObj->isDisabledByType(DISABLED_HELD) && !(ai != nullptr && ra3ExitPathHeld(newObj, ai)))
		{
			newObj->clearDisabled(DISABLED_HELD);
			if (getenv("GGC_RA3_EXIT_LOG") != nullptr)	// (a log, not a logic switch)
				fprintf(stderr, "[exit] f%u %u %s: HELD cleared at its exit (EXIT_HELD_CLEAR)\n", TheGameLogic ? TheGameLogic->getFrame() : 0u,
					(unsigned)newObj->getID(), newObj->getTemplate()->getName().str());
		}
		if (Pathfinder::ra3ExitRallyReachOn())
		{
			// OpenCNC (rules 4, Route 1 R1-4 12-19: EXIT_RALLY_REACH; E265-D2 / E265-IDA-1: 7B6A00 + 76C880 + 73A380, E2)
			// 6AF940 tests door->rally with factoryID ignored; rally pushed first; non-HARVESTER runs 76C880 (Pack_Op ignoring
			// factoryID), popping rally only when !76C880 && !6AF940. =1: Generals' isDoingGroundMovement + adjustDestination
			const Bool hasRally = m_rallyPointExists && !newObj->getTemplate()->hasRA3KindOfExtra(ThingTemplate::RA3_KIND_HORDE);
			Bool rallyReach = TRUE;
			if (hasRally)
			{
				if (ai != nullptr)
					rallyReach = TheAI->pathfinder()->ra3QuickReach("exit_rally", newObj, ai->getLocomotorSet(),
						&exitPath.front(), &m_rallyPoint, creationObject->getID());
				exitPath.push_back(m_rallyPoint);
			}
			if (ai != nullptr && !newObj->isKindOf(KINDOF_HARVESTER))
			{
				if (!TheAI->pathfinder()->ra3ExitPackAdjust(exitPath, hasRally, newObj, ai->getLocomotorSet(), creationObject->getID())
					&& hasRally && !rallyReach)
				{
					exitPath.pop_back();
					TheAI->pathfinder()->ra3ExitPackAdjust(exitPath, FALSE, newObj, ai->getLocomotorSet(), creationObject->getID());
				}
			}
			if (!hasRally && exitPath.size() == 1)
				exitPath.push_back(exitPath.front());
		}
		else if (m_rallyPointExists)
		{
			tmp = m_rallyPoint;
			if (ai && ai->isDoingGroundMovement())
			{
				if (TheAI->pathfinder()->adjustDestination(newObj, ai->getLocomotorSet(), &tmp))
					// OpenCNC (rules 4, E265 12-16, the fifth cycle's no. 1: EXIT_LEG1; R52TA-3, r52_result_TA 2, E3: t52a's point
					// lists hold the rally point as the player gave it (5123.29, 1990.44), the second leg's own move picks its
					// free cell, 6114D0) the rally point as it is; STAND-IN: whether it is put in at all still by Generals'
					// adjustDestination on the copy (the original's own test at 7B6F69 not read). GGC_RA3_EXIT_LEG1_OLD=1: the
					// adjusted copy, as before
					exitPath.push_back(AIUpdateInterface::ra3ExitLeg1On() ? m_rallyPoint : tmp);

			}
		} else {
			// Double the destination to keep redguards from stacking.
			exitPath.push_back(tmp);
		}
		// OpenCNC (rules 4, P1): an EXPANSION_UNIT whose AI is not idle gets no exit path command (ra3ExitPathHeld); the
		// place, the facing, the pathfind map, the delay and the burst as for every other
		const Bool ra3Held = ai != nullptr && ra3ExitPathHeld(newObj, ai);
		if (getenv("GGC_RA3_EXIT_LOG") != nullptr)	// (a log, not a logic switch)
			fprintf(stderr, "[exit] f%u %u %s from %u %s: %d point(s) (%.2f %.2f)%s state %u%s\n", TheGameLogic ? TheGameLogic->getFrame() : 0u,
				(unsigned)newObj->getID(), newObj->getTemplate()->getName().str(), (unsigned)creationObject->getID(),
				creationObject->getTemplate()->getName().str(), (int)exitPath.size(), exitPath.front().x, exitPath.front().y,
				m_rallyPointExists ? " rally" : "", ai ? (unsigned)ai->getMachineStateID() : 0u, ra3Held ? " held" : "");
		if (ai && !ra3Held) {
			ai->aiFollowExitProductionPath( &exitPath, creationObject, CMD_FROM_AI );
		}
		m_currentDelay = exitDelayOf(md);	// (S-A3)

		if (m_currentBurstCount)
			m_currentBurstCount--; // fewer and fewer units to burst

	}

}


Bool QueueProductionExitUpdate::getExitPosition( Coord3D& exitPosition ) const
{
	const Object *obj = getObject();
	if (!obj)
		return FALSE;

	const Matrix3D *transform = obj->getTransformMatrix();

	const QueueProductionExitUpdateModuleData *md = getQueueProductionExitUpdateModuleData();

	Vector3 loc;
	loc.Set( md->m_unitCreatePoint.x, md->m_unitCreatePoint.y, md->m_unitCreatePoint.z );
	transform->Transform_Vector( *transform, loc, &loc );

	exitPosition.x = loc.X;
	exitPosition.y = loc.Y;
	exitPosition.z = loc.Z;

	return TRUE;

}


//-------------------------------------------------------------------------------------------------
ExitDoorType QueueProductionExitUpdate::reserveDoorForExit( const ThingTemplate* objType, Object *specificObject )
{
	return isFreeToExit() ? DOOR_1 : DOOR_NONE_AVAILABLE;
}

//-------------------------------------------------------------------------------------------------
void QueueProductionExitUpdate::unreserveDoorForExit( ExitDoorType exitDoor )
{
	/* nothing */
}

//-------------------------------------------------------------------------------------------------
// (E265 12-16, a comment; R52TA-17, E2 + E3: a factory of this kind refuses while its countdown runs and its burst is used up; 7BA770
// asks again the next frame; the helicopters that never wait are KindOf 72, not a model condition: E238-D7 final)
Bool QueueProductionExitUpdate::isFreeToExit() const
{
	Bool stillBursting = (m_currentBurstCount > 0);
	Bool stillDelaying = (m_currentDelay != 0);

	if ( stillBursting )
	{
		return TRUE;
	}

	return ( ! stillDelaying );
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime QueueProductionExitUpdate::update()
{
	// This update needs to decide when we are again free to exit something
	if (isFreeToExit())
	{
		m_currentDelay = 0;
		return UPDATE_SLEEP_NONE;
	}

	m_currentDelay--;
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void QueueProductionExitUpdate::exitObjectByBudding( Object *newObj, Object *budHost )
{
	if (budHost) // object has provided a host for us
	{
		const Coord3D *newPos = budHost->getPosition();
		Real     newAngle = budHost->getOrientation();
		PathfindLayerEnum newLayer = budHost->getLayer();

		newObj->setPosition( newPos );
		newObj->setOrientation( newAngle );
		newObj->setLayer(newLayer);

	}
	else // we need to just copy the host object
	{
		newObj->setPosition( getObject()->getPosition() );
		newObj->setOrientation( getObject()->getOrientation() );
	}

	//This causes the formation to break like billard balls
	AIUpdateInterface *ai = newObj->getAI();
	if (ai)
	{
		ai->aiMoveToPosition( newObj->getPosition(), CMD_FROM_AI );// IOW, I cant stay here, if somebody else is here
	}

	const QueueProductionExitUpdateModuleData* data = getQueueProductionExitUpdateModuleData();
	m_currentDelay = exitDelayOf(data);	// (S-A3)

	if (m_currentBurstCount)
		m_currentBurstCount--; // fewer and fewer units to burst

}





Bool QueueProductionExitUpdate::getNaturalRallyPoint( Coord3D& rallyPoint, Bool offset )  const
{
	const QueueProductionExitUpdateModuleData *data = getQueueProductionExitUpdateModuleData();
	Vector3 p;

	//
	// get the natural rally point from the INI definition, this coord is in model space relative
	// to the model (0,0,0)
	//
	p.X = data->m_naturalRallyPoint.x;
	p.Y = data->m_naturalRallyPoint.y;
	p.Z = data->m_naturalRallyPoint.z;

	if ( offset )
	{
		Vector3 offset = p;
		offset.Normalize();
		// OpenCNC (rules 4, MR-1 a; 70C690 exit37.c 446-519, 70C707 movss xmm6,[BE6C40] = 40.0, E1 + E2): pushed out 40, not
		// two of our cells (20), unless GGC_RA3_RALLY_OFFSET40_OLD=1 (a refinery's (75, 0) -> (115, 0), a naval yard's (90, 0) ->
		// (130, 0), a war factory's (80, 20) -> (118.8, 29.7))
		offset *= ra3RallyOffset40On() ? 40.0f : (2*PATHFIND_CELL_SIZE_F);
		p+=offset;
	}

	// transform the point into world space
	const Matrix3D *transform = getObject()->getTransformMatrix();
	transform->Transform_Vector( *transform, p, &p );
	rallyPoint.x = p.X; rallyPoint.y = p.Y; rallyPoint.z = p.Z;
	return TRUE;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void QueueProductionExitUpdate::crc( Xfer *xfer )
{

	// extend base class
	UpdateModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void QueueProductionExitUpdate::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	UpdateModule::xfer( xfer );

	// current delay
	xfer->xferUnsignedInt( &m_currentDelay );

	// rally point
	xfer->xferCoord3D( &m_rallyPoint );

	// rally point exists
	xfer->xferBool( &m_rallyPointExists );

	// creation clear distance
	xfer->xferReal( &m_creationClearDistance );

	// current burst count
	xfer->xferUnsignedInt( &m_currentBurstCount );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void QueueProductionExitUpdate::loadPostProcess()
{

	// extend base class
	UpdateModule::loadPostProcess();

}
