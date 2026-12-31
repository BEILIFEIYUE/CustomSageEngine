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

// RA3FsmTableDockOld.inl -- CSE_RA3_QUEUE_DOCK_OLD=1 (and rules 2 / 3): the miner's states on Zero Hour's dock (RA3QueueDockBehaviorOld.inl).
// In RA3FsmTable.cpp's namespace. To be deleted with the switch.

/// the dock of the state's machine's goal (6112F0 the goal: the object by its id; ours its DockUpdateInterface)
DockUpdateInterface *goalDockOld( State *state )
{
	Object *goal = state->getMachineGoalObject();
	return goal ? goal->getDockUpdateInterface() : nullptr;
}

/// (rules 4, e14_s56: S5; IDA round 31 A 31.1.3 (2) / (5)) CSE_RA3_DOCK_IGNORE_OLD=1: the docks' ignored object as before
/// (the miner's moves to a passthrough dock's bones ignore it; Generals' dock moves only a passthrough dock)
Bool dockIgnoreOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_DOCK_IGNORE_OLD") && CSE_LOGIC_ENV("CSE_RA3_DOCK_IGNORE_OLD")[0] == '1';
	return old;
}

/// (F11) 7FDF80 (fminer.c 1281-1304, E1): the goal is there and the miner cannot reach it (6AFFC0 false) or the goal's
/// +620 has bit 4: true (105: -> 2002; the dock machines' moves: -> 9999). Stand-in: the goal's dock is closed
/// (isDockOpen false: AIDockMachine's failure) for the +620 bit (no goal, no dock: false)
Bool goalBlockedOld( State *state )
{
	DockUpdateInterface *dock = goalDockOld( state );
	if ( dock == nullptr )
		return false;
	const Object *goal = state->getMachineGoalObject();
	return !dock->isDockOpen() || ( RA3Pathfinder::ra3ObjectReachOn() && goal->getContain() == nullptr &&
		!RA3Pathfinder::get()->ra3ObjectReach( state->getMachineOwner(), goal ) );
}

/// CustomSageEngine (rules 4, M3b; 6D4EF0 bone38.c 4-133, E1) the enter bone free for the miner: the line's head (ra3LineHeadFree)
/// and the bones (STAND-IN: no other active docker, ra3DockFreeFor; read only, the dock claimed at the entry)
static Bool ra3EnterBoneFree( DockUpdateInterface *dock, const Object *obj )
{
	const RA3QueueDockBehavior *du = dynamic_cast<const RA3QueueDockBehavior *>( dock );
	return du != nullptr && du->lineHeadFree( obj ) && du->dockFreeFor( obj );
}

/// (F11) 7F2460 (fminer.c 1806-1836, E1): the goal's dock's best bone for the miner (6D4EF0) is not the one it goes to
/// (miner+924+28): true (-> its GetBestBone again). Ours (stand-in): going to a place in the line, the dock lets it in
/// (isClearToEnter: it is the active docker) or the place ahead is free for it (isClearToAdvance); going to the enter
/// bone, the dock is no longer its
Bool bestBoneChangedOld( State *state )
{
	DockUpdateInterface *dock = goalDockOld( state );
	if ( dock == nullptr )
		return false;
	const Object *obj = state->getMachineOwner();
	const Int bone = childOf( state )->getCursor();
	if ( bone >= BONE_LINE )
	{
		if ( dock->isClearToEnter( obj ) || ( bone > BONE_LINE && dock->isClearToAdvance( obj, bone - BONE_LINE ) ) )
			return true;
		// CustomSageEngine (rules 4, M3b; 7F2460 asks 6D4EF0 each frame, E1) the enter bone free for it now: its GetBestBone again
		// (straight to the enter bone, as M3). CSE_RA3_DOCK_BESTBONE_OLD=1: as before
		return !dockBestBoneOld() && ra3EnterBoneFree( dock, obj );
	}
	if ( bone != BONE_ENTER || dock->isClearToEnter( obj ) )
		return false;
	// CustomSageEngine (rules 4, M3b) on its way to the enter bone unclaimed (M3): changed when another took the dock or the line's
	// head (its GetBestBone again: the line). CSE_RA3_DOCK_BESTBONE_OLD=1: the dock not its, as before
	return dockBestBoneOld() || !ra3EnterBoneFree( dock, obj );
}

/// (rules 4, M4 / MR-7; IDA round 38 R38-10: 827680 / 81F430 / 812D10 / 72CE80 / 6FB8D0, node38.c, E1 + E2) 2000's choice as
/// the original's: the player's preferred dock (STAND-IN, ours as before: the player's order; whether the original's harvest
/// command writes the remembered node is E0) still there; else the node the miner was last loaded at (81F430:
/// OreMinerBehavior +0x34; SageMachine::getRA3OreNode, 7EDEC0's) still there; else the objects within 10000 with an ore
/// node's dock, nearest first (9977E0 with 1: sorted ascending; 2D: STAND-IN, E0): the first whose recent user (72CE80: the last
/// miner loaded there within trunc(450 x G) frames, G 1) is none or not the miner's ally (6FB8D0 2: an ally, its own
/// player too, the miner itself too), else the first of them; none: failure. Not one it cannot get to (6AFF90's code
/// 1). STAND-IN: the filters BE8FCC / BE8FDC taken as alive, 7A8B70 (has ore) always true as there
static Object *ra3LocateNodeOld( Object *miner )
{
	AIUpdateInterface *ai = miner->getAI();
	SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr;
	if ( truck != nullptr )
		if ( Object *dock = TheGameLogic->findObjectByID( truck->getPreferredDockID() ) )
			if ( !dock->isEffectivelyDead() && RA3OreNodeBehavior::of( dock ) != nullptr )
				return dock;
	const SageMachine *root = ai ? dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) : nullptr;
	if ( root != nullptr && root->getRA3OreNode() != INVALID_ID )
		if ( Object *node = TheGameLogic->findObjectByID( root->getRA3OreNode() ) )
			if ( !node->isEffectivelyDead() && RA3OreNodeBehavior::of( node ) != nullptr )
				return node;
	return ra3SearchNode( miner );
}

/// CustomSageEngine (rules 4, M4 / SM-11) the ore mine's dock when its own machine (810440, RA3OreNodeState) drives its crane and
/// this is 801070's 2009 (param 0); nullptr: the dock's crane timeline as before (R6.1; CSE_RA3_ORENODE_OLD=1, or the
/// mine's machine out of the crane's loop). craneDock: the mine's dock with a crane, whoever drives it
RA3OreNodeBehavior *craneOreNode( SageState *state )
{
	if ( state->getDef().param != 0 )
		return nullptr;
	Object *goal = state->getMachineGoalObject();
	RA3OreNodeBehavior *node = goal ? RA3OreNodeBehavior::of( goal ) : nullptr;
	return node && node->hasRA3Crane() ? node : nullptr;
}
RA3OreNodeBehavior *nodeDrivenOreNode( SageState *state )
{
	RA3OreNodeBehavior *node = craneOreNode( state );
	return node && node->ra3NodeDriven() ? node : nullptr;
}

/// 2000: ResourceGatheringManager's choice (CSE_RA3_LOCATENODE_OLD=1), or the player's preferred dock first
StateReturnType RA3LocateNodeState::locateOld()
{
	Object *obj = getMachineOwner();
	// CustomSageEngine (rules 4, M4 / MR-7) as 812D10 (ra3LocateNode); CSE_RA3_LOCATENODE_OLD=1: findBestSupplyWarehouse, as before
	if ( !locateNodeOld() )
	{
		Object *found = ra3LocateNodeOld( obj );
		if ( found == nullptr )
			return STATE_FAILURE;
		getMachine()->setGoalObject( found );
		return STATE_SUCCESS;
	}
	Player *player = obj->getControllingPlayer();
	ResourceGatheringManager *manager = player ? player->getResourceGatheringManager() : nullptr;
	Object *node = manager ? manager->findBestSupplyWarehouse( obj ) : nullptr;
	if ( node == nullptr )
		return STATE_FAILURE;
	getMachine()->setGoalObject( node );
	return STATE_SUCCESS;
}

/// 105 / 14: Zero Hour's dock told that the miner is out
void RA3OreDockState::onExitOld( StateExitType status )
{
	const Int bone = getChild() ? getChild()->getCursor() : -1;
	releaseChild();
	Object *obj = getMachineOwner();
	Object *goal = getMachineGoalObject();
	if ( DockUpdateInterface *dock = goal ? goal->getDockUpdateInterface() : nullptr )
	{
		if ( bone == BONE_EXIT && status == EXIT_NORMAL && dock->isClearToEnter( obj ) )
			dock->onExitReached( obj );
		dock->cancelDock( obj );
	// CustomSageEngine (rules 4, M4 / MR-7; IDA round 38 R38-10 (b): 7F3DC0 with exit type 1 -> 6D4980(node, 0): the node's recent
	// user cleared, E1 + E2; the 14's cleanup 7F3A70 does not) 105 reset: the node has no recent user from now
	if ( getDef().id == 105 && status == EXIT_RESET && !locateNodeOld() )
	{
		if ( RA3OreNodeBehavior *oreNode = goal ? RA3OreNodeBehavior::of( goal ) : nullptr )
			oreNode->ra3NoteRecentUser( INVALID_ID );
	}
	}
	AIUpdateInterface *ai = obj->getAI();
	if ( ai && goal && ai->getIgnoredObstacleID() == goal->getID() )
		ai->ignoreObstacle( nullptr );
}

/// UnitAIDockCanGoDirect: Zero Hour's dock's one docker
StateReturnType RA3DockCanGoDirectState::onEnterOld()
{
	DockUpdateInterface *dock = goalDockOld( this );
	if ( dock == nullptr )
		return STATE_SUCCESS;
	if ( goalBlocked( this, 0 ) )
		return STATE_FAILURE;
	if ( !dockPlacementOld() && dockPlacementFails( getMachineOwner(), getMachineGoalObject(), dock ) )
	{
		PerfStats::count( PerfStats::CNT_DOCK_PLACE_FAIL );	// -perfReport (reads only)
		return STATE_FAILURE;
	}
	// CustomSageEngine (rules 4, T22C-5 = R39B-28, E1 + E3: t22c 986 drove straight to node 971's bone 1 holding nothing, 1029 took the
	// bone over it at f10599 and 986 sat there with its cargo) 81F0F0 only looks at the three bones (6D50A0: none another's;
	// ours: no other active docker), it registers nothing: the dock is taken at the dock bone (UpdateNode). The user 11-27:
	// the original's bug copied. CSE_RA3_DOCK_REGISTER_OLD=1: claimed here, as before
	RA3QueueDockBehavior *qDock = dynamic_cast<RA3QueueDockBehavior *>( dock );
	if ( !minerDirectOld() && dockRegisterOn() && qDock != nullptr )
		return qDock->dockFreeFor( getMachineOwner() ) ? STATE_SUCCESS : STATE_FAILURE;
	if ( minerDirectOld() ? !dock->isClearToEnter( getMachineOwner() )
	                      : !( qDock ? qDock->claimDock( getMachineOwner() ) : dock->isClearToEnter( getMachineOwner() ) ) )
		return STATE_FAILURE;
	return STATE_SUCCESS;
}

/// UnitAIGetBestBoneState: the line as Zero Hour's approach positions
StateReturnType RA3GetBestBoneState::updateOld()
{
	DockUpdateInterface *dock = goalDockOld( this );
	if ( dock == nullptr )
		return STATE_FAILURE;
	Object *obj = getMachineOwner();
	SageChildMachine *machine = childOf( this );
	// CustomSageEngine (rules 4, M3 / MR-5; 6D4EF0, E1: with the line's first place free or its own, and the line one place long or
	// the second place free or the miner in the first, and the enter and dock bones free or its own, the best bone is 0, the
	// enter bone, wherever the miner is unless it waits further back in the line (one place up at a time); 7F3E40 then
	// succeeds: SetDestinationBone 0 at once, no move to the line's first place and GetBestBone again, MR-5's extra frame
	// at an entry). STAND-IN (M3b, the coordinator 11-23): the bones free as no other active docker (ra3EnterBoneFree, read
	// only: the dock is claimed at the entry, UpdateNode; D23 miner_rec_1122.md 5.4 / 6.2, E3: while 981 drove to 978's
	// bone 0 from 972, f1129-1350, 979 still docked there every 151 frames, so a miner on its way holds no bone; who
	// writes 6D4EF0's bones and when: IDA round 39); the line as DockUpdate's approach places (6D4EF0's own line rule
	// not made), a miner at a place >= 1 never straight to 0. CSE_RA3_DOCK_BESTBONE_OLD=1: only the active docker
	// (below), as before
	if ( !dockBestBoneOld() && ra3EnterBoneFree( dock, obj ) )
	{
		machine->setCursor( BONE_ENTER );
		return STATE_SUCCESS;
	}
	if ( dock->isClearToEnter( obj ) )
	{
		machine->setCursor( BONE_ENTER );
		return STATE_SUCCESS;
	}
	Coord3D pos;
	Int index = machine->getCursor() >= BONE_LINE ? machine->getCursor() - BONE_LINE : -1;
	Bool placed = false;
	if ( index > 0 && dock->isClearToAdvance( obj, index ) )
		placed = dock->advanceApproachPosition( obj, &pos, &index );
	if ( !placed )
		placed = dock->reserveApproachPosition( obj, &pos, &index );
	if ( !placed )
		return STATE_CONTINUE;
	machine->setCursor( BONE_LINE + index );
	machine->setGoalPosition( &pos );
	if ( !dockSnapOld() )
		setAdjust( machine, TRUE );	// (the dock package W2) 7F3E40: the line's place, +124 1
	return STATE_FAILURE;
}

/// UnitAIUpdateNodeState: Zero Hour's dock told what the miner has reached
StateReturnType RA3UpdateNodeState::onEnterOld()
{
	DockUpdateInterface *dock = goalDockOld( this );
	if ( dock == nullptr )
		return STATE_FAILURE;
	Object *obj = getMachineOwner();
	const Int bone = childOf( this )->getCursor();
	// CustomSageEngine (rules 4, M3b, the coordinator 11-23) at the enter bone unclaimed (M3's way): the dock claimed here
	// (STAND-IN for 6D4EF0's bones; 7F2460 took it back to GetBestBone on the way had another taken it)
	RA3QueueDockBehavior *qDock = dynamic_cast<RA3QueueDockBehavior *>( dock );
	if ( bone == BONE_ENTER && !dockBestBoneOld() && !dock->isClearToEnter( obj ) && qDock != nullptr )
		qDock->claimDock( obj );
	if ( bone == BONE_DOCK && dockRegisterOn() && qDock != nullptr )
		qDock->takeDock( obj );
	if ( bone >= BONE_LINE )
		dock->onApproachReached( obj );
	else if ( bone == BONE_ENTER )
		dock->onEnterReached( obj );
	else if ( bone == BONE_DOCK )
		dock->onDockReached( obj );
	return STATE_SUCCESS;
}

/// UnitAISetDestinationBoneState: Zero Hour's dock's three positions, the dock claimed
StateReturnType RA3SetDestinationBoneState::setBoneOld()
{
	DockUpdateInterface *dock = goalDockOld( this );
	if ( dock == nullptr )
		return STATE_FAILURE;
	Object *obj = getMachineOwner();
	const Int bone = getDef().param;
	childOf( this )->setCursor( bone );
	if ( !dockSnapOld() )
		setAdjust( childOf( this ), bone == BONE_ENTER );	// (the dock package W2) 7F3F00: bone 0 +124 1, else 0
	Coord3D pos;
	if ( bone == BONE_ENTER )
		dock->getEnterPosition( obj, &pos );
	else if ( bone == BONE_DOCK )
		dock->getDockPosition( obj, &pos );
	else
		dock->getExitPosition( obj, &pos );
	getMachine()->setGoalPosition( &pos );
	// CustomSageEngine (rules 4, T22C-5) the dock bone is taken at UpdateNode only: here it waits while another holds the dock and
	// claims nothing (a miner going straight there holds none on its way). CSE_RA3_DOCK_REGISTER_OLD=1: as before (else)
	RA3QueueDockBehavior *qDock = dynamic_cast<RA3QueueDockBehavior *>( dock );
	if ( bone == BONE_DOCK && dockRegisterOn() && qDock != nullptr )
	{
		if ( !qDock->dockFreeFor( obj ) )
			return STATE_CONTINUE;
	}
	else
	{
		if ( bone == BONE_DOCK && !dockBestBoneOld() && !dock->isClearToEnter( obj ) && qDock != nullptr )
			qDock->claimDock( obj );
		if ( bone == BONE_DOCK && !dock->isClearToEnter( obj ) )
			return STATE_CONTINUE;
	}
	if ( !dockIgnoreOld() )
		if ( AIUpdateInterface *ai = obj->getAI() )
			ai->ignoreObstacle( bone == BONE_ENTER ? nullptr : getMachineGoalObject() );
	return STATE_SUCCESS;
}

/// 2009 / 2001: Zero Hour's dock's action() each time the miner's delay for it has passed, the refinery's pay frame by frame
Bool RA3DockActionState::minerDockOreDrawOn()
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_MINER_DOCK_ORE_DRAW_OLD" );
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

StateReturnType RA3DockActionState::onEnterOld()
{
	if ( goalDockOld( this ) == nullptr )
		return STATE_FAILURE;
	if ( getDef().param == 1 )
	{
		RA3WeaponStatuses::set( getMachineOwner(), "IMMOBILE_ALLOW_ROTATE", TRUE );
		// CustomSageEngine (Playtest-6 #1, 800EC0: Flag_set40(miner, 0xB7), E1) the miner's DOCKING_ACTIVE too: its load gone from
		// it as the refinery's arm takes it (its Draw_Ore's DOCKING_ACTIVE state, before the MONEY_STORED ones);
		// CSE_RA3_MINER_DOCK_ORE_DRAW_OLD=1: the refinery's only, as before
		if ( minerDockOreDrawOn() )
			getMachineOwner()->setModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
	}
	else if ( AIUpdateInterface *ai = getMachineOwner()->getAI() )
		if ( SageMachine *root = dynamic_cast<SageMachine *>( ai->getRootStateMachine() ) )
			root->setRA3OreNode( getMachineGoalObject()->getID() );
	// CustomSageEngine (rules 4, M4) the mine's own machine gives the load (7EDEC0, E1): its dock must serve the miner (6E4590),
	// else failure; the crane told that a miner waits (6D4940(crane, 0, 1)); no action() then
	if ( RA3OreNodeBehavior *oreNode = nodeDrivenOreNode( this ) )
	{
		if ( !oreNode->hasSupplies() )
			return STATE_FAILURE;
		oreNode->ra3MinerWaits( getMachineOwner()->getID() );
	}
	m_next = TheGameLogic->getFrame() + delay();
	// CustomSageEngine (rules 4, E234 12-12, the third cycle's P1 REFINE_STEP: R50-51 / R50C-2; 800EC0: the end now + D, E1) at the refinery
	// the load paid frame by frame from here (refineStepStart); CSE_RA3_REFINE_STEP_OLD=1 (and rules 2 / 3): at the end, as before
	m_ra3Step = refineStepStart();
	return STATE_CONTINUE;
}

StateReturnType RA3DockActionState::updateOld()
{
	DockUpdateInterface *dock = goalDockOld( this );
	if ( dock == nullptr )
		return STATE_FAILURE;
	// CustomSageEngine (rules 4, M4; 7EDF30, E1: success once the miner module's +56 says it is loaded) the load is the mine's
	// machine's (its 2003); the dock closed or empty: success, as action() false before
	if ( RA3OreNodeBehavior *oreNode = nodeDrivenOreNode( this ) )
		return ( !dock->isDockOpen() || !oreNode->hasSupplies() || oreNode->ra3MinerLoaded( getMachineOwner()->getID() ) )
			? STATE_SUCCESS : STATE_CONTINUE;
	// CustomSageEngine (rules 4, E234 12-12, P1 REFINE_STEP: 7F3AD0, E1 + E2) each frame a share of the load paid; the refinery disabled: none
	// and the end a frame later; the end: the rest too, then on as before (the dock's action)
	if ( m_ra3Step && !refineStep() )
		return STATE_CONTINUE;
	if ( TheGameLogic->getFrame() < m_next )
		return STATE_CONTINUE;
	m_next = TheGameLogic->getFrame() + delay();
	if ( !dock->isDockOpen() || !dock->action( getMachineOwner(), nullptr ) )
		return STATE_SUCCESS;
	return STATE_CONTINUE;
}

void RA3DockActionState::onExitOld()
{
	if ( getDef().param == 1 )
	{
		RA3WeaponStatuses::set( getMachineOwner(), "IMMOBILE_ALLOW_ROTATE", FALSE );
		// CustomSageEngine (Playtest-6 #1, 800FD0, E1) and its DOCKING_ACTIVE off
		if ( minerDockOreDrawOn() )
			getMachineOwner()->clearModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
	}
	// CustomSageEngine (rules 4, M4; 7EDF60, E1: +56 cleared) the miner no longer waits (whoever drives the crane now: a wait set
	// while the mine's machine drove it is not left behind; nothing to clear else)
	if ( RA3OreNodeBehavior *oreNode = craneOreNode( this ) )
		oreNode->ra3MinerLeaves( getMachineOwner()->getID() );
}

UnsignedInt RA3DockActionState::delay()
{
	AIUpdateInterface *ai = getMachineOwner()->getAI();
	SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr;
	Object *goal = getMachineGoalObject();
	return truck && goal ? truck->getActionDelayForDock( goal ) : 0;
}
/// CustomSageEngine (rules 4, E234 12-12, the third cycle's P1 REFINE_STEP: R50-51 = R50C-2 / R50C-4 (claude_docs/r50_result_C.md 1); 800EC0 /
/// 7F3AD0, E1 + E2; t24 / t50a, E3: 30 frames of 8, the last also the rest 10) the refinery's dock (param 1), else nullptr
RA3QueueDockBehavior *RA3DockActionState::ra3RefineryDock()
{
	if ( getDef().param != 1 )
		return nullptr;
	Object *goal = getMachineGoalObject();
	return ( goal && RA3OreNodeBehavior::of( goal ) == nullptr ) ? RA3QueueDockBehavior::of( goal ) : nullptr;
}

RA3OreMinerBehavior *RA3DockActionState::minerBehavior()
{
	return RA3OreMinerBehavior::of( getMachineOwner() );
}

UnsignedInt RA3DockActionState::stepFrames()
{
	return RA3OreNodeBehavior::ra3WholeSecondsFrames( delay() );
}

Bool RA3DockActionState::refineStepStart()
{
	const Bool stepOn = RA3QueueDockBehavior::ra3RefineStepOn();
	RA3QueueDockBehavior *qCenter = stepOn ? ra3RefineryDock() : nullptr;
	RA3OreMinerBehavior *miner = qCenter ? minerBehavior() : nullptr;
	if ( miner == nullptr || miner->getDeliveryCapacity() <= 0 || miner->getCargoValue() <= 0 || stepFrames() == 0 )
		return FALSE;
	if ( !RA3QueueDockBehavior::ra3RefineNoFoldOn() )
		qCenter->ra3FoldLoad( getMachineOwner() );
	if ( RA3QueueDockBehavior::ra3RefineLog() )
		fprintf( stderr, "[ra3refine] f%u miner %u refinery %u: enter, end f%u, %u a frame (capacity %d / D %u), load %d\n",
			TheGameLogic->getFrame(), (unsigned)getMachineOwner()->getID(), (unsigned)getMachineGoalObject()->getID(), m_next,
			(UnsignedInt)miner->getDeliveryCapacity() / stepFrames(), miner->getDeliveryCapacity(), stepFrames(), miner->getCargoValue() );
	return TRUE;
}

Bool RA3DockActionState::refineStep()
{
	RA3QueueDockBehavior *qCenter = ra3RefineryDock();
	RA3OreMinerBehavior *miner = minerBehavior();
	Object *refinery = getMachineGoalObject();
	const UnsignedInt d = stepFrames();
	if ( qCenter == nullptr || miner == nullptr || refinery == nullptr || d == 0 )
		return TRUE;
	if ( refinery->isDisabled() )
	{
		++m_next;
		if ( RA3QueueDockBehavior::ra3RefineLog() )
			fprintf( stderr, "[ra3refine] f%u miner %u refinery %u: disabled, not paid, end f%u\n", TheGameLogic->getFrame(),
				(unsigned)getMachineOwner()->getID(), (unsigned)refinery->getID(), m_next );
		return FALSE;
	}
	const Int stepUnits = (Int)( (UnsignedInt)miner->getDeliveryCapacity() / d );
	qCenter->ra3PayStep( getMachineOwner(), stepUnits );
	if ( TheGameLogic->getFrame() < m_next )
		return FALSE;
	qCenter->ra3PayStep( getMachineOwner(), -1 );
	return TRUE;
}
