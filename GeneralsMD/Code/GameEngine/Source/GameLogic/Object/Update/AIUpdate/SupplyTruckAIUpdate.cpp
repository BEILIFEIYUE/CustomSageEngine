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

// SupplyTruckAIUpdate.cpp ////////////
// Author: Graham Smallwood, February 2002
// Desc:   State machine that controls when and with who a Truck docks

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/ResourceGatheringManager.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "Common/OpenCNCRules.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/Module/SupplyCenterDockUpdate.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Module/WorkerAIUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "Common/LogicSwitch.h"
#include "GameLogic/AIPathfind.h"	// (rules 4, MT-9) Pathfinder::ra3Rules4Game
#include "GameLogic/ObjectCreationList.h"	// (rules 4, MT-9) the ore dump's pile

#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"

#include <algorithm>


#if defined(RTS_DEBUG)
#define NO_DEBUG_SUPPLY_STATE
#endif

#ifdef DEBUG_SUPPLY_STATE
static const char* statenames[] =
{
	"ST_IDLE",						///< Not doing anything.  Should I autopilot?
	"ST_BUSY",						///< Direct player involvement (move) has taken me off autopilot
	"ST_WANTING",					///< Search for warehouse or center and dock with it
	"ST_REGROUPING",			///< Wanting failed, so hang out at base until something changes.  Still on autopilot, but resting.
	"ST_DOCKING"					///< Docking substates are running, wait for them to finish
};
#endif

// OpenCNC (rules 4, F11): Red Alert 3's miner loop native in the miner's SageMachine (RA3FsmTable.cpp, modes 9 / 10:
// 80FD40 OreMinerStateMachine, 810170 OreMinerOffensiveStateMachine): 2000 LocateNode -> 105 DockWithNode -> 2001
// LocateRefinery -> 14 DeliverOre, 2002 / 2003 their waits. The machine then finds the ore and the refinery itself, and
// the brain below (SupplyTruckStateMachine) stands aside. GGC_RA3_MINER_OLD=1: no such machine (the brain, as before)
enum { RA3_LOCATE_NODE = 2000, RA3_NODE_WAIT = 2002, RA3_DOCK_WITH_NODE = 105, RA3_LOCATE_REFINERY = 2001,
	RA3_REFINERY_WAIT = 2003, RA3_DELIVER_ORE = 14 };

/// (rules 4, F11 follow-up; IDA round 23 C 23.8.1-23.8.4, E1) mode 9's root 7, AIFollowExitProductionPathState (enter
/// 802610, cleanup 802690; success and failure 999997, the reset to the default 2000). The original has no way to send
/// a miner to work (SupplyTruckAIUpdate's own slots 35 / 67 / 68 / 69 / 154 ask for no 2000): a new miner reaches 2000
/// only when 7 ends. Ours keeps the brain's forced wanting while the root is 7 (below), so the exit path runs to its end.
/// GGC_RA3_MINER_EXIT_OLD=1: the wanting takes it out of 7 at once (F11's stand-in: 7 for one frame, then 2000)
enum { RA3_EXIT_PRODUCTION = 7 };
static Bool ra3MinerExitOld()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_MINER_EXIT_OLD");
	return v != nullptr && v[0] == '1';
}

/// does the miner's machine run the loop natively (a SageMachine with 2000 native)
static Bool ra3LoopNative( const AIStateMachine *machine )
{
	const SageMachine *sage = dynamic_cast<const SageMachine *>( machine );
	return sage != nullptr && sage->isNative( RA3_LOCATE_NODE );
}

/// the miner's SageMachine when it runs the loop natively (nullptr: Generals' machine and the brain)
static SageMachine *ra3MinerLoop( AIStateMachine *machine )
{
	return ra3LoopNative( machine ) ? static_cast<SageMachine *>( machine ) : nullptr;
}

/// the native loop at work: in one of its states (the original's mode 9 / 10 roots of the loop)
static Bool ra3AtWork( const AIStateMachine *machine )
{
	if( !ra3LoopNative( machine ) )
		return FALSE;
	switch( machine->getCurrentStateID() )
	{
		case RA3_LOCATE_NODE: case RA3_NODE_WAIT: case RA3_DOCK_WITH_NODE:
		case RA3_LOCATE_REFINERY: case RA3_REFINERY_WAIT: case RA3_DELIVER_ORE:
			return TRUE;
	}
	return FALSE;
}

enum {
	REGROUP_SUCCESS_DISTANCE_SQUARED = 225
};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
AIStateMachine* SupplyTruckAIUpdate::makeStateMachine()
{
	// OpenCNC (rules 4, F0): with fsm on, the machine of the object's game table (SageFsm) when it builds one for miners (F11; F0: none);
	// otherwise as before
	if (const SageFsm::GameTable *fsm = OpenCNCRules::fsmTable(getObject()))
		if (AIStateMachine *machine = SageFsm::makeMachine(fsm, SageFsm::SITE_SUPPLY_TRUCK, getObject(), getSupplyTruckAIUpdateModuleData()->m_ra3MachineMode, "SupplyTruckAIUpdateMachine"))
			return machine;
	return newInstance(AIStateMachine)( getObject(), "SupplyTruckAIUpdateMachine");
}

//-------------------------------------------------------------------------------------------------
SupplyTruckAIUpdate::SupplyTruckAIUpdate( Thing *thing, const ModuleData* moduleData ) : AIUpdateInterface( thing, moduleData )
{
	m_supplyTruckStateMachine = nullptr;
	m_preferredDock = INVALID_ID;
	m_numberBoxes = 0;
	m_forcePending = FALSE;
	m_forcedBusyPending = FALSE;
	m_ra3Cargo = 0;
	m_ra3Suspended = FALSE;
	m_ra3ResumeAfter = FALSE;
	// OpenCNC (Red Alert 3, R6.1): a miner goes to work by itself
	if( getSupplyTruckAIUpdateModuleData()->m_ra3StartsGathering )
		m_forcePending = TRUE;
	m_supplyTruckStateMachine = newInstance(SupplyTruckStateMachine)( getObject() );
	m_supplyTruckStateMachine->initDefaultState();

	m_suppliesDepletedVoice = getSupplyTruckAIUpdateModuleData()->m_suppliesDepletedVoice;

}

//-------------------------------------------------------------------------------------------------
SupplyTruckAIUpdate::~SupplyTruckAIUpdate()
{
	deleteInstance(m_supplyTruckStateMachine);
}


//-------------------------------------------------------------------------------------------------
UpdateSleepTime SupplyTruckAIUpdate::update()
{
	// OpenCNC (Red Alert 3, R6.1): no mining while a status forbids it (OreMinerBehavior's ObjectStatusValidation: the
	// Soviet miner's armour, the Japanese miner's gun); back to work once it is off, if it was at work
	const std::vector<AsciiString> &forbidden = getSupplyTruckAIUpdateModuleData()->m_ra3ForbiddenStatus;
	if( !forbidden.empty() )
	{
		Bool blocked = FALSE;
		for( std::vector<AsciiString>::const_iterator it = forbidden.begin(); it != forbidden.end(); ++it )
			if( RA3WeaponStatuses::isOn( getObject(), it->str() ) )
				blocked = TRUE;
		// OpenCNC (rules 4, F-21c corrected; R39-03 (c) / (d), E3: t22d-2 992 / 995 / 996, t22c 1021 / 1024: the toggle's give-back
		// (cmd 9, root 6) is what takes a working miner off its loop; the forbidding status only holds the loop's roots 2000 / 2001 /
		// 105 / 14 (7ED9D0 -> 0, R39B-4, E1: minerBlocked); nothing brings it back to work once the status goes) with the native
		// loop: not idled here, not sent back to work after. STAND-IN: one the status holds with nothing given back stays in 0
		// too (E0). GGC_RA3_STORED_ONESLOT_OLD=1: idled and back to work, as before (R6.1)
		const Bool ra3NoResume = AIUpdateInterface::ra3OneSlotOn() && ra3LoopNative( getStateMachine() );
		if( blocked && !m_ra3Suspended )
		{
			const Bool working = isCurrentlyFerryingSupplies();
			m_ra3ResumeAfter = working || m_forcePending;
			m_ra3Suspended = TRUE;
			if( working && !ra3NoResume )
				aiIdle( CMD_FROM_AI );
		}
		else if( !blocked && m_ra3Suspended )
		{
			m_ra3Suspended = FALSE;
			if( m_ra3ResumeAfter && !ra3NoResume )
				m_forcePending = TRUE;
		}
	}

	// OpenCNC (rules 4, F11): with the miner loop native the brain stands aside (its way back to work: below)
	StateReturnType stRet = STATE_CONTINUE;
	if( !ra3LoopNative( getStateMachine() ) )
		stRet = m_supplyTruckStateMachine->updateStateMachine();

	UpdateSleepTime mine = IS_STATE_SLEEP(stRet) ? UPDATE_SLEEP(GET_STATE_SLEEP_FRAMES(stRet)) : UPDATE_SLEEP_NONE;

	// extend
	UpdateSleepTime ret = AIUpdateInterface::update();

	// OpenCNC (rules 4, F11): the native loop told to go to work (the brain's forced wanting: a refinery's new miner, an
	// ability's end, a forbidding status gone, the skirmish AI) starts again at 2000 unless it is at work (stand-in: the
	// original's way back to work is not known). After the AI's update: a command given back there in the same frame
	// (RA3ToggleAbilityUpdate's stored one: the Japanese miner's gun put away gives back the AICMD_IDLE of its stop)
	// would stop it again (miner_loop.txt, mining.txt: m3 idle from frame 578 on)
	if( SageMachine *loop = ra3MinerLoop( getStateMachine() ) )
	{
		// (IDA round 23 C 23.8.4) not while the root is 7, the factory exit path: kept until 7's reset has put it in
		// 2000 (then at work: dropped). GGC_RA3_MINER_EXIT_OLD=1: at once, as before
		if( m_forcePending && !m_ra3Suspended && !getObject()->isEffectivelyDead()
			&& ( loop->getCurrentStateID() != RA3_EXIT_PRODUCTION || ra3MinerExitOld() ) )
		{
			m_forcePending = FALSE;
			if( !ra3AtWork( loop ) )
				loop->enterGameState( RA3_LOCATE_NODE );
		}
	}
	return (mine < ret) ? mine : ret;
}

//-------------------------------------------------------------------------------------------------
Bool SupplyTruckAIUpdate::isCurrentlyFerryingSupplies() const
{
	if (m_ra3Suspended)
		return false;	// (OpenCNC, Red Alert 3: a status keeps it from work)
	// OpenCNC (rules 4, F11): the native miner loop: at work in its states
	if (ra3LoopNative(getStateMachine()))
		return ra3AtWork(getStateMachine());
	if (m_supplyTruckStateMachine)
	{
		switch (m_supplyTruckStateMachine->getCurrentStateID())
		{
			case ST_IDLE:
			case ST_BUSY:
			case ST_REGROUPING:
				return false;
			case ST_WANTING:
			case ST_DOCKING:
				return true;
		}
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
Bool SupplyTruckAIUpdate::isAvailableForSupplying() const
{
	return !m_ra3Suspended;	// (OpenCNC, Red Alert 3: not while a status forbids it)
}

//-------------------------------------------------------------------------------------------------
Bool SupplyTruckAIUpdate::ra3ForbiddenNow() const
{
	for (const AsciiString &s : getSupplyTruckAIUpdateModuleData()->m_ra3ForbiddenStatus)
		if (RA3WeaponStatuses::isOn(getObject(), s.str()))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool SupplyTruckAIUpdate::loseOneBox()
{
	if( m_numberBoxes == 0 )
		return FALSE;
	--m_numberBoxes;

	Drawable *draw = getObject()->getDrawable();
	if( draw )
	{
		draw->updateDrawableSupplyStatus( getSupplyTruckAIUpdateModuleData()->m_maxBoxesData, m_numberBoxes );
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool SupplyTruckAIUpdate::gainOneBox( Int remainingStock )
{
	if( getSupplyTruckAIUpdateModuleData() && m_numberBoxes >= getSupplyTruckAIUpdateModuleData()->m_maxBoxesData )
		return FALSE;
	++m_numberBoxes;


	//if I just took the last box,
	//i will announce that this supply source is now empty
	if (remainingStock == 0)
	{
		Object* bestWarehouse = getObject()->getControllingPlayer()->getResourceGatheringManager()->findBestSupplyWarehouse( getObject() );

		Bool playDepleted = FALSE;
		if ( bestWarehouse )
		{
			//figure out whether the best one is considerably far from the previous one (current position)
			Coord3D delta = *getObject()->getPosition();
			delta.sub( *bestWarehouse->getPosition() );
			if ( delta.length() > getWarehouseScanDistance()/4)
			playDepleted = TRUE;
		}
		else
			playDepleted = TRUE;

		if (playDepleted && m_suppliesDepletedVoice.getEventName().isEmpty() == false)
		{
			m_suppliesDepletedVoice.setObjectID(getObject()->getID());
			m_suppliesDepletedVoice.setPlayingHandle(TheAudio->addAudioEvent(&m_suppliesDepletedVoice));
		}
	}

	Drawable *draw = getObject()->getDrawable();
	if( draw )
	{
		draw->updateDrawableSupplyStatus( getSupplyTruckAIUpdateModuleData()->m_maxBoxesData, m_numberBoxes );
	}

	return TRUE;
}

//----------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E265 12-16, the fifth cycle's no. 1: EXIT_LEG1; see SupplyTruckAIUpdate.h) */
void SupplyTruckAIUpdate::aiDoCommand(const AICommandParms* parms)
{
	SageMachine *loop = AIUpdateInterface::ra3ExitLeg1On() ? ra3MinerLoop( getStateMachine() ) : nullptr;
	const Bool in7 = loop != nullptr && loop->getCurrentStateID() == RA3_EXIT_PRODUCTION;
	AIUpdateInterface::aiDoCommand(parms);
	if( in7 && m_forcePending )
	{
		loop = ra3MinerLoop( getStateMachine() );
		if( loop != nullptr && loop->getCurrentStateID() != RA3_EXIT_PRODUCTION )
			m_forcePending = FALSE;	// (the command has taken it out of 7: it does what it was told)
	}
}

//----------------------------------------------------------------------------------------
void SupplyTruckAIUpdate::privateIdle(CommandSourceType cmdSource)
{
	// If the user gives a stop command, I have to turn off autopilot
	if( cmdSource == CMD_FROM_PLAYER )
		setForceBusyState(TRUE);

	AIUpdateInterface::privateIdle(cmdSource);
}

//----------------------------------------------------------------------------------------
void SupplyTruckAIUpdate::privateDock( Object *dock, CommandSourceType cmdSource )
{
	// OpenCNC (rules 4, F11): with the miner loop native, an order to an ore mine starts 105 (UnitAIDockWithNodeState, its
	// goal the mine; stand-in: the root the original's order starts is not known); to a refinery 14 (AI_DOCK:
	// UnitAIDeliverOreState) as before
	static const NameKeyType key_ra3WarehouseUpdate = NAMEKEY("SupplyWarehouseDockUpdate");
	SageMachine *loop = ra3MinerLoop( getStateMachine() );
	if( loop && dock && getObject()->isMobile() && dock->findUpdateModule( key_ra3WarehouseUpdate ) )
	{
		loop->clear();
		loop->setGoalObject( dock );
		setLastCommandSource( cmdSource );
		loop->enterGameState( RA3_DOCK_WITH_NODE );
	}
	else
		AIUpdateInterface::privateDock( dock, cmdSource );

	// If this is a command from a player, I will remember this as my favorite dock to override
	// ResourceManager searches.
	if ((cmdSource == CMD_FROM_PLAYER) && dock)
	{
		// Please note, there is not a separate Warehouse and Center memory by Design.  Because
		// we lack a UI way to click Warehouse and drag to center to set up a specific path, the
		// practical realization has been made that you do not want separate memory.
		m_preferredDock = dock->getID();
	}
}

//----------------------------------------------------------------------------------------
UnsignedInt SupplyTruckAIUpdate::getActionDelayForDock( Object *dock )
{
	// Decide whether to use my Center or Warehouse delay time
	static const NameKeyType key_warehouseUpdate = NAMEKEY("SupplyWarehouseDockUpdate");
	SupplyWarehouseDockUpdate *warehouseModule = (SupplyWarehouseDockUpdate*) dock->findUpdateModule( key_warehouseUpdate );
	if (warehouseModule) {
		// OpenCNC (Red Alert 3, the miner module): the ore mine's crane says when it is done (asked each frame)
		if (warehouseModule->hasRA3Crane())
			return 1;
		// OpenCNC (Red Alert 3, R6.1): the ore mine's time
		if (warehouseModule->getRA3ActionTime() > 0)
			return warehouseModule->getRA3ActionTime();
		// OpenCNC (multi-game 1.4.1): a Command & Conquer 3 crystal's boxes in the harvester's time for a full one
		const UnsignedInt cc3Time = getSupplyTruckAIUpdateModuleData()->m_cc3HarvestTime;
		if (cc3Time > 0)
		{
			const Int full = warehouseModule->getStartingBoxes();
			return full > 0 ? std::max<UnsignedInt>(1, (cc3Time + full / 2) / full) : cc3Time;
		}
		return getSupplyTruckAIUpdateModuleData()->m_warehouseDelay;
	}
	static const NameKeyType key_centerUpdate = NAMEKEY("SupplyCenterDockUpdate");
	SupplyCenterDockUpdate *centerModule = (SupplyCenterDockUpdate*) dock->findUpdateModule( key_centerUpdate );
	if (centerModule) {
		// OpenCNC (multi-game 1.4.1): docked at least the refinery's MinDockTime (Command & Conquer 3)
		return std::max<UnsignedInt>( getSupplyTruckAIUpdateModuleData()->m_centerDelay, centerModule->getCC3MinDockTime() );
	}

	return 0;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real SupplyTruckAIUpdate::getWarehouseScanDistance() const
{
	// Ai players get larger scan range.  jba.
	if (getObject()->getControllingPlayer()->getPlayerType() == PLAYER_COMPUTER) {
		return 2 * getSupplyTruckAIUpdateModuleData()->m_warehouseScanDistance;
	}
	return getSupplyTruckAIUpdateModuleData()->m_warehouseScanDistance;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void SupplyTruckAIUpdate::crc( Xfer *xfer )
{
	// extend base class
	AIUpdateInterface::crc(xfer);
}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: OpenCNC (Red Alert 3, R6.1): what its load is worth, whether a status keeps it from work */
// ------------------------------------------------------------------------------------------------
void SupplyTruckAIUpdate::xfer( Xfer *xfer )
{
  XferVersion currentVersion = 2;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

 // extend base class
	AIUpdateInterface::xfer(xfer);

	xfer->xferSnapshot(m_supplyTruckStateMachine);
	xfer->xferObjectID(&m_preferredDock);
	xfer->xferInt(&m_numberBoxes);
	xfer->xferBool(&m_forcePending);
	if( version >= 2 )
	{
		xfer->xferInt(&m_ra3Cargo);
		xfer->xferBool(&m_ra3Suspended);
		xfer->xferBool(&m_ra3ResumeAfter);
	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void SupplyTruckAIUpdate::loadPostProcess()
{
 // extend base class
	AIUpdateInterface::loadPostProcess();
}

//----------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------

class SupplyTruckBusyState :  public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SupplyTruckBusyState, "SupplyTruckBusyState")
protected:
	// snapshot interface STUBBED.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {};
	virtual void loadPostProcess() override {};

public:
	SupplyTruckBusyState( StateMachine *machine ) : State( machine, "SupplyTruckBusyState" ) { }
	virtual StateReturnType onEnter() override
	{
		if( getMachineOwner() && getMachineOwner()->getAI() )
		{
			// Have to check, since constructor sets a state.  Phhbbt. Constructor = set up, init = do first thing.
			SupplyTruckAIInterface *update = getMachineOwner()->getAI()->getSupplyTruckAIInterface();
			if( update )
			{
				// Turn off the Busy latch when we make it to Busy
				update->setForceBusyState( FALSE );
			}
		}

#ifdef DEBUG_SUPPLY_STATE
TheInGameUI->DEBUG_addFloatingText("entering busy state", getMachineOwner()->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
		return STATE_CONTINUE;
	}
	virtual StateReturnType update() override
	{
		return STATE_CONTINUE;
	}
	virtual void onExit(StateExitType status) override
	{
#ifdef DEBUG_SUPPLY_STATE
TheInGameUI->DEBUG_addFloatingText("exiting busy state", getMachineOwner()->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
	}

};
EMPTY_DTOR(SupplyTruckBusyState)

//-----------------------------------------------------------------------------------------------------------
class SupplyTruckIdleState :  public State
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SupplyTruckIdleState, "SupplyTruckIdleState")
protected:
	// snapshot interface STUBBED.
	virtual void crc( Xfer *xfer ) override {};
	virtual void xfer( Xfer *xfer ) override {};
	virtual void loadPostProcess() override {};

public:
	SupplyTruckIdleState( StateMachine *machine ) : State( machine, "SupplyTruckIdleState" ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override
	{
		return STATE_CONTINUE;
	}
	virtual void onExit(StateExitType status) override
	{
#ifdef DEBUG_SUPPLY_STATE
TheInGameUI->DEBUG_addFloatingText("exiting idle state", getMachineOwner()->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
	}

};
EMPTY_DTOR(SupplyTruckIdleState)

StateReturnType SupplyTruckIdleState::onEnter()
{
#ifdef DEBUG_SUPPLY_STATE
TheInGameUI->DEBUG_addFloatingText("entering idle state", getMachineOwner()->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif

 	Object *owner = getMachineOwner();
 	if (owner != nullptr) {
 		AIUpdateInterface * ownerAI = owner->getAIUpdateInterface();
 		if (ownerAI != nullptr) {
 			// This is to get idle workers to always show up on the
 			// "idle worker button."
 			// Basically if you have a worker interface, and we are entering
 			// the idle state for the supply truck, we let the worker interface
 			// know so it can decide which idle state it wants us to actually
 			// be in from its perspective.
 			WorkerAIInterface *workerAI = ownerAI->getWorkerAIInterface();
 			if (workerAI != nullptr) {
 				workerAI->exitingSupplyTruckState();
 			}
 		}
 	}

	return STATE_CONTINUE;
}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
SupplyTruckStateMachine::SupplyTruckStateMachine( Object *owner ) : StateMachine( owner, "SupplyTruckStateMachine" )
{
	static const StateConditionInfo busyConditions[] =
	{
		StateConditionInfo(ownerIdle, ST_IDLE, nullptr),
		StateConditionInfo(ownerDocking, ST_DOCKING, nullptr),
		StateConditionInfo(nullptr, INVALID_STATE_ID, nullptr)
	};

	static const StateConditionInfo idleConditions[] =
	{
		StateConditionInfo(isForcedIntoBusyState, ST_BUSY, nullptr),
		StateConditionInfo(isForcedIntoWantingState, ST_WANTING, nullptr),
		StateConditionInfo(ownerDocking, ST_DOCKING, nullptr),
		StateConditionInfo(ownerNotDockingOrIdle, ST_BUSY, nullptr),
		StateConditionInfo(nullptr, INVALID_STATE_ID, nullptr)
	};

	static const StateConditionInfo wantingConditions[] =
	{
		StateConditionInfo(ownerDocking, ST_DOCKING, nullptr),
		StateConditionInfo(ownerNotDockingOrIdle, ST_BUSY, nullptr),
		StateConditionInfo(nullptr, INVALID_STATE_ID, nullptr)
	};

	static const StateConditionInfo regroupingConditions[] =
	{
		StateConditionInfo(ownerPlayerCommanded, ST_BUSY, nullptr),
		StateConditionInfo(nullptr, INVALID_STATE_ID, nullptr)
	};

	static const StateConditionInfo dockingConditions[] =
	{
		StateConditionInfo(isForcedIntoBusyState, ST_BUSY, nullptr),
		StateConditionInfo(ownerAvailableForSupplying, ST_WANTING, nullptr),
		StateConditionInfo(ownerNotDockingOrIdle, ST_BUSY, nullptr),
		StateConditionInfo(nullptr, INVALID_STATE_ID, nullptr)
	};

	// order matters: first state is the default state.
	defineState( ST_BUSY,							newInstance(SupplyTruckBusyState)( this ),												ST_BUSY,		ST_BUSY,					busyConditions );
	defineState( ST_IDLE,							newInstance(SupplyTruckIdleState)( this ),												ST_BUSY,		ST_BUSY,					idleConditions );
	defineState( ST_WANTING,					newInstance(SupplyTruckWantsToPickUpOrDeliverBoxesState)( this ),	ST_BUSY,		ST_REGROUPING,		wantingConditions );
	defineState( ST_REGROUPING,				newInstance(RegroupingState)( this ),															ST_WANTING, ST_BUSY,					regroupingConditions );
	defineState( ST_DOCKING,					newInstance(DockingState)( this ),																ST_BUSY,		ST_BUSY,					dockingConditions );
}

//-------------------------------------------------------------------------------------------------
SupplyTruckStateMachine::~SupplyTruckStateMachine()
{
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void SupplyTruckStateMachine::crc( Xfer *xfer )
{
	StateMachine::crc(xfer);
}

// ------------------------------------------------------------------------------------------------
/** Xfer Method */
// ------------------------------------------------------------------------------------------------
void SupplyTruckStateMachine::xfer( Xfer *xfer )
{
	XferVersion cv = 1;
	XferVersion v = cv;
	xfer->xferVersion( &v, cv );

	StateMachine::xfer(xfer);
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void SupplyTruckStateMachine::loadPostProcess()
{
	StateMachine::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
StateReturnType SupplyTruckWantsToPickUpOrDeliverBoxesState::onEnter()
{
#ifdef DEBUG_SUPPLY_STATE
TheInGameUI->DEBUG_addFloatingText("entering wanting state", getMachineOwner()->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
	Object *owner = getMachineOwner();
	SupplyTruckAIInterface *update = owner->getAIUpdateInterface()->getSupplyTruckAIInterface();
	if( !update )
	{
		return STATE_FAILURE;
	}

	// We can only force Wanting for one go at Wanting.  It could fail and we would be stuck forever.
	// So a force means one try at the wanting state, then back to normal.
	update->setForceWantingState(false);

	return STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
void SupplyTruckWantsToPickUpOrDeliverBoxesState::onExit(StateExitType status)
{
#ifdef DEBUG_SUPPLY_STATE
TheInGameUI->DEBUG_addFloatingText("exiting wanting state", getMachineOwner()->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
}

//-------------------------------------------------------------------------------------------------
StateReturnType SupplyTruckWantsToPickUpOrDeliverBoxesState::update()
{
	Object* owner = getMachineOwner();
	AIUpdateInterface* ownerAI = owner->getAIUpdateInterface();
	if (!ownerAI)
		return STATE_FAILURE;

	Player* ownerPlayer = owner->getControllingPlayer();
	ResourceGatheringManager *manager = ownerPlayer->getResourceGatheringManager();

	SupplyTruckAIInterface* update = ownerAI->getSupplyTruckAIInterface();
	if (!update)
		return STATE_FAILURE;

	if (!update->isAvailableForSupplying())
	{
		DEBUG_CRASH(("SupplyTruckWantsToPickUpOrDeliverBoxesState: isAvailableForSupplying==false; should not get here"));
		return STATE_FAILURE;
	}

	Int numBoxes = update->getNumberBoxes();
	// OpenCNC (multi-game 1.4.1): a Command & Conquer 3 harvester not yet full goes on to the next crystal near it (of the
	// same field) first
	const Real nearRange = update->cc3HarvestNearRange();
	if (numBoxes > 0 && nearRange > 0.0f && numBoxes < update->getMaxBoxes())
	{
		Object* nextCrystal = manager->findBestSupplyWarehouse( owner );
		if( nextCrystal && ThePartitionManager->getDistanceSquared( owner, nextCrystal, FROM_CENTER_2D ) <= nearRange * nearRange )
		{
			ownerAI->aiDock( nextCrystal, CMD_FROM_AI );
			return STATE_SUCCESS;
		}
	}
	if (numBoxes > 0)
	{
		// want a center.
		Object *bestCenter = manager->findBestSupplyCenter( owner );
		if( bestCenter )
		{
			ownerAI->aiDock( bestCenter, CMD_FROM_AI );
			return STATE_SUCCESS;
		}
	}
	else
	{
		// want a warehouse.
		Object* bestWarehouse = manager->findBestSupplyWarehouse( owner );
		if( bestWarehouse )
		{
			ownerAI->aiDock( bestWarehouse, CMD_FROM_AI );
			return STATE_SUCCESS;
		}
	}
	return STATE_FAILURE;// we aren't going to wait right here, we will go back to base and wait for
	// wanting to succeed some place safe.
}

//-------------------------------------------------------------------------------------------------
StateReturnType RegroupingState::onEnter()
{
#ifdef DEBUG_SUPPLY_STATE
TheInGameUI->DEBUG_addFloatingText("entering regrouping state", getMachineOwner()->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
	// I have failed to find a dock, so my first choice is to go hang out at a Supply Center (I may have
	// failed to find a Warehouse).  My second choices is to go to a ConYard.  My last choice is just to
	// go to a friendly building.

	Object* owner = getMachineOwner();
	AIUpdateInterface* ownerAI = owner->getAIUpdateInterface();
	Player* ownerPlayer = owner->getControllingPlayer();
	if( !ownerPlayer || !ownerAI )
		return STATE_FAILURE;

	ownerAI->ignoreObstacle( nullptr );
	SupplyTruckAIInterface *update = owner->getAIUpdateInterface()->getSupplyTruckAIInterface();
	if( !update )
	{
		return STATE_FAILURE;
	}

	Object *destinationObject = nullptr;

	KindOfMaskType kindof;
	KindOfMaskType kindofnot;
	kindof.set(KINDOF_CASH_GENERATOR);
	kindofnot.clear();
	// can't do best supply center of the player's resource brain, because that adds canTransfer checks.
	destinationObject = ownerPlayer->findClosestByKindOf( owner, kindof, kindofnot );
	if( !destinationObject )
	{
		kindof.clear();
		kindof.set(KINDOF_COMMANDCENTER);
		kindofnot.clear();
		destinationObject = ownerPlayer->findClosestByKindOf( owner, kindof, kindofnot );
	}
	if( !destinationObject )
	{
		kindof.clear();
		kindof.set( KINDOF_STRUCTURE );
		kindofnot.clear();
		destinationObject = ownerPlayer->findClosestByKindOf( owner, kindof, kindofnot );
	}
	if( !destinationObject )
	{
		return STATE_FAILURE;
	}

	if( ThePartitionManager->getDistanceSquared(owner, destinationObject, FROM_BOUNDINGSPHERE_2D) < REGROUP_SUCCESS_DISTANCE_SQUARED )
		return STATE_CONTINUE; // Don't say Success so we don't spin the machine.  After one update we'll go back.

	Coord3D destination;
	FindPositionOptions fpOptions;
	fpOptions.minRadius = 0.0f;
	fpOptions.maxRadius = 100.0f;

	if( ! ThePartitionManager->findPositionAround( destinationObject->getPosition(), &fpOptions, &destination ) )
		return STATE_FAILURE;

	ownerAI->aiMoveToPosition( &destination, CMD_FROM_AI );
	return STATE_CONTINUE;// Remember to say continue when you change ai command inside a state
}

//-------------------------------------------------------------------------------------------------
StateReturnType RegroupingState::update()
{
	Object *owner = getMachineOwner();

	if( owner->getAI()->isIdle() )
		return STATE_SUCCESS; // Once we have regrouped, chill with the regrouping.  We will succeed to Wanting, which can handle Busy.

	return STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
void RegroupingState::onExit(StateExitType status)
{
#ifdef DEBUG_SUPPLY_STATE
	TheInGameUI->DEBUG_addFloatingText("exiting regroup state", getMachineOwner()->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
}


//-------------------------------------------------------------------------------------------------
StateReturnType DockingState::onEnter()
{
#ifdef DEBUG_SUPPLY_STATE
TheInGameUI->DEBUG_addFloatingText("entering docking state", getMachineOwner()->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
	Object *owner = getMachineOwner();
	SupplyTruckAIInterface *update = owner->getAIUpdateInterface()->getSupplyTruckAIInterface();
	if( !update )
	{
		return STATE_FAILURE;
	}

	// after we dock the first time, we clear this, and then follow our normal state machine path
	update->setForceWantingState(false);

	return STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
StateReturnType DockingState::update()
{
	return STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
void DockingState::onExit(StateExitType status)
{
#ifdef DEBUG_SUPPLY_STATE
TheInGameUI->DEBUG_addFloatingText("exiting docking state", getMachineOwner()->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
/* static */ Bool SupplyTruckStateMachine::isForcedIntoWantingState( State *thisState, void* userData )
{
	Object *owner = thisState->getMachineOwner();
	AIUpdateInterface *ai = owner->getAIUpdateInterface();
	if( !ai )
		return false;
	SupplyTruckAIInterface *update = ai->getSupplyTruckAIInterface();
	if( !update )
		return false;

	if (update->isForcedIntoWantingState())
	{
#ifdef DEBUG_SUPPLY_STATE
AsciiString tmp;
tmp.format("isForcedIntoWantingState returns true (%s)",statenames[thisState->getID()]);
TheInGameUI->DEBUG_addFloatingText(tmp, owner->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
		return true;
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
/* static */ Bool SupplyTruckStateMachine::isForcedIntoBusyState( State *thisState, void* userData )
{
	Object *owner = thisState->getMachineOwner();
	AIUpdateInterface *ai = owner->getAIUpdateInterface();
	if( !ai )
		return false;
	SupplyTruckAIInterface *update = ai->getSupplyTruckAIInterface();
	if( !update )
		return false;

	if (update->isForcedIntoBusyState())
	{
#ifdef DEBUG_SUPPLY_STATE
AsciiString tmp;
tmp.format("isForcedIntoBusytate returns true (%s)",statenames[thisState->getID()]);
TheInGameUI->DEBUG_addFloatingText(tmp, owner->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
		return true;
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
/* static */ Bool SupplyTruckStateMachine::ownerDocking( State *thisState, void* userData )
{
	Object *owner = thisState->getMachineOwner();
	AIUpdateInterface *ai = owner->getAIUpdateInterface();
	if( !ai )
		return false;

	AIStateType masterState = ai->getAIStateType();

	if (masterState == AI_DOCK)
	{
#ifdef DEBUG_SUPPLY_STATE
AsciiString tmp;
tmp.format("ownerDocking returns true (%s)",statenames[thisState->getID()]);
TheInGameUI->DEBUG_addFloatingText(tmp, owner->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
		return true;
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
/* static */ Bool SupplyTruckStateMachine::ownerPlayerCommanded( State *thisState, void* userData )
{
	Object *owner = thisState->getMachineOwner();
	AIUpdateInterface *ai = owner->getAIUpdateInterface();
	if( !ai )
		return false;

	if( ai->getLastCommandSource() == CMD_FROM_PLAYER )
	{
#ifdef DEBUG_SUPPLY_STATE
AsciiString tmp;
tmp.format("ownerPlayerCommanded returns true (%s)",statenames[thisState->getID()]);
TheInGameUI->DEBUG_addFloatingText(tmp, owner->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
		return true;
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
/* static */ Bool SupplyTruckStateMachine::ownerIdle( State *thisState, void* userData )
{
	Object *owner = thisState->getMachineOwner();
	AIUpdateInterface *ai = owner->getAIUpdateInterface();
	if( !ai )
		return false;

	if (ai->isIdle())
	{
#ifdef DEBUG_SUPPLY_STATE
AsciiString tmp;
tmp.format("ownerIdle returns true (%s)",statenames[thisState->getID()]);
TheInGameUI->DEBUG_addFloatingText(tmp, owner->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
		return true;
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
/* static */ Bool SupplyTruckStateMachine::ownerAvailableForSupplying( State *thisState, void* userData )
{
	Object *owner = thisState->getMachineOwner();
	AIUpdateInterface *ai = owner->getAIUpdateInterface();
	if( !ai )
		return false;
	SupplyTruckAIInterface *update = ai->getSupplyTruckAIInterface();
	if( !update )
		return false;

	if (update->isAvailableForSupplying() && ai->isIdle())
	{
#ifdef DEBUG_SUPPLY_STATE
AsciiString tmp;
tmp.format("ownerAvailableForSupplying returns true (%s)",statenames[thisState->getID()]);
TheInGameUI->DEBUG_addFloatingText(tmp, owner->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
		return true;
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
/* static */ Bool SupplyTruckStateMachine::ownerNotDockingOrIdle( State *thisState, void* userData )
{
	Object *owner = thisState->getMachineOwner();
	AIUpdateInterface *ai = owner->getAIUpdateInterface();
	if( !ai )
		return false;

	if (!ai->isIdle() && ai->getAIStateType() != AI_DOCK)
	{
#ifdef DEBUG_SUPPLY_STATE
AsciiString tmp;
tmp.format("ownerNotDockingOrIdle returns true (%s)",statenames[thisState->getID()]);
TheInGameUI->DEBUG_addFloatingText(tmp, owner->getPosition(), GameMakeColor(255, 0, 0, 255));
#endif
		return true;
	}

	return false;
}

// ================================================================================================
// OpenCNC (rules 4, E82 11-29, MT-9 / R41B-16; GGC_RA3_DUMP_ORE_OLD) RA3MonitorConditionUpdate: SupplyTruckAIUpdate.h
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3MonitorConditionUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ModelConditionFlags", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3MonitorConditionUpdateModuleData, m_conditions) },
		{ "PreDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3MonitorConditionUpdateModuleData, m_preDelay) },
		{ "PostDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3MonitorConditionUpdateModuleData, m_postDelay) },
		{ "DumpOre", INI::parseBool, nullptr, offsetof(RA3MonitorConditionUpdateModuleData, m_dumpOre) },
		{ "OCL", INI::parseObjectCreationList, nullptr, offsetof(RA3MonitorConditionUpdateModuleData, m_ocl) },
		{ "LaterObject", RA3MonitorConditionUpdateModuleData::parseNames, nullptr, offsetof(RA3MonitorConditionUpdateModuleData, m_laterObjects) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

/// the rest of the line's names, added to the list
/*static*/ void RA3MonitorConditionUpdateModuleData::parseNames(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<AsciiString> *names = static_cast<std::vector<AsciiString> *>(store);
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		names->push_back(AsciiString(token));
}

//-------------------------------------------------------------------------------------------------
RA3MonitorConditionUpdate::RA3MonitorConditionUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_off(FALSE), m_triggered(FALSE)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

RA3MonitorConditionUpdate::~RA3MonitorConditionUpdate()
{
}

/*static*/ std::vector<AsciiString> RA3MonitorConditionUpdate::laterObjectsOf( const ThingTemplate *t )
{
	std::vector<AsciiString> out;
	if (!t)
		return out;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (const RA3MonitorConditionUpdateModuleData *d = dynamic_cast<const RA3MonitorConditionUpdateModuleData *>(mi.getNthData(i)))
			out.insert(out.end(), d->m_laterObjects.begin(), d->m_laterObjects.end());
	return out;
}

/// (after every module is made, before GameLogic::registerObject asks for the update, which its removal asks again): not rules
/// 4 (or GGC_RA3_DUMP_ORE_OLD=1): no update at all, so that the update heap / arrays are as they were without it
void RA3MonitorConditionUpdate::onObjectCreated()
{
	UpdateModule::onObjectCreated();
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DUMP_ORE_OLD");
	m_off = !Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1');
}

/// (51CC70) all of its conditions on: CARRYING by its load (boxes > 0, as the look shows it), the others on its drawable
Bool RA3MonitorConditionUpdate::conditionsOn()
{
	Object *obj = getObject();
	ModelConditionFlags have;
	if (const Drawable *draw = obj->getDrawable())
		have = draw->getModelConditionFlags();
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	const SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr;
	have.set(MODELCONDITION_CARRYING, truck != nullptr && truck->getNumberBoxes() > 0 ? 1 : 0);
	return have.testForAll(getRA3MonitorConditionUpdateModuleData()->m_conditions);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3MonitorConditionUpdate::update()
{
	const RA3MonitorConditionUpdateModuleData *d = getRA3MonitorConditionUpdateModuleData();
	Object *obj = getObject();
	static const Bool s_log = getenv("GGC_RA3_DUMP_ORE_LOG") != nullptr;	// (reads only)
	if (!m_triggered)
	{
		// (757220) not triggered: its conditions all on -> triggered, asleep PreDelay; else the next frame
		if (!conditionsOn())
			return UPDATE_SLEEP_NONE;
		m_triggered = TRUE;
		if (s_log)
			fprintf(stderr, "[ra3dump] f%u %u %s: triggered, asleep %u\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			        obj->getTemplate()->getName().str(), (unsigned)d->m_preDelay);
		return d->m_preDelay > 0 ? UPDATE_SLEEP(d->m_preDelay) : UPDATE_SLEEP_NONE;
	}
	// woken triggered: its actions (the conditions not looked at again), then asleep PostDelay
	m_triggered = FALSE;
	if (d->m_dumpOre)
	{
		// (723E30) its OCL at the object; its load emptied, its look with it (the last box: CARRYING off)
		ObjectCreationList::create(d->m_ocl, obj, nullptr);
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr)
		{
			truck->ra3TakeCargo();
			while (truck->loseOneBox())
				;
		}
		if (s_log)
			fprintf(stderr, "[ra3dump] f%u %u %s: ore dumped, asleep %u\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			        obj->getTemplate()->getName().str(), (unsigned)d->m_postDelay);
	}
	return d->m_postDelay > 0 ? UPDATE_SLEEP(d->m_postDelay) : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3MonitorConditionUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferBool( &m_triggered );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: whether it is triggered */
//-------------------------------------------------------------------------------------------------
void RA3MonitorConditionUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_triggered );
}

//-------------------------------------------------------------------------------------------------
void RA3MonitorConditionUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
