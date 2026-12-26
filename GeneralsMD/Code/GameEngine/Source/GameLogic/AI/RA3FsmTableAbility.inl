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

// RA3FsmTableAbility.inl -- 8107C0, the machine a special ability has of its own (RA3SpecialAbilityUpdate, 73F4D0). Included by RA3FsmTable.cpp.
// It walks its unit there, turns it, unpacks, gets ready, triggers and packs up, while the unit's own machine waits in 96. The machine keeps the
// power's number (+128: getCursor), by which its states find the ability (839C30, 6DDDD0)

static RA3SpecialAbilityUpdate *abilityOf( State *state )
{
	return RA3SpecialAbilityUpdate::ofPower( state->getMachineOwner(), (UnsignedInt)childOf( state )->getCursor() );
}

/// 7EE0B0, 7F4410: the machine's angle is to its goal object, else its point
static void turnToGoal( State *state )
{
	const Object *obj = state->getMachineOwner(), *goal = state->getMachineGoalObject();
	const Coord3D *to = goal != nullptr ? goal->getPosition() : SageStateKernel::point( *state->getMachine() );
	childOf( state )->setAngle( ThePartitionManager->getRelativeAngle2D( obj, to ) + obj->getOrientation() );		// (6FD230)
}

/// 1 SA_AIApproachTargetState (C57670: enter 81F990, update 7F49B0, exit 7F6D30, its machine 803E90 the move's 803CB0): nothing to do where the
/// range is met; else to the first place on the line there from which it is (81F800), its goal kept as it is, or without one to the goal itself
class RA3AbilityApproachState : public RA3UnitMoveToGoalState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AbilityApproachState, "RA3AbilityApproachState" )
public:
	RA3AbilityApproachState( StateMachine *machine, const SageFsm::StateDef &def ) : RA3UnitMoveToGoalState( machine, def ) { }
	virtual StateReturnType onEnter() override
	{
		SageChildMachine *machine = childOf( this );
		UnsignedInt flags = machine->getFlags() & ~CHILD_NO_PICK;
		if ( const RA3SpecialAbilityUpdate *ability = abilityOf( this ) )
		{
			if ( ability->inStartRange() )
				return STATE_SUCCESS;
			const Object *goal = getMachineGoalObject();
			Coord3D spot;
			if ( ability->approachSpot( goal != nullptr ? *goal->getPosition() : *getMachineGoalPosition(), spot ) )
			{
				flags |= CHILD_NO_PICK;
				machine->setGoalPoint( &spot, FLT_MAX );
			}
		}
		machine->setFlags( flags );
		return RA3UnitMoveToGoalState::onEnter();
	}
protected:
	/// 609A70: the point and the angle, never the object
	virtual void prepareChild( SageChildMachine *child ) override
	{
		RA3UnitMoveToGoalState::prepareChild( child );
		child->setGoalObject( nullptr );
	}
};
RA3AbilityApproachState::~RA3AbilityApproachState() { }

/// The machine's other states. They keep nothing: what they do is the ability's
class RA3AbilityStepState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AbilityStepState, "RA3AbilityStepState" )
public:
	enum { SET_GOAL = 83, FACE = 87, UNPACK = 99, PREPARE = 100, TRIGGER = 101, PACK = 102, FINISH = 103, VALIDATE = 110 };

	RA3AbilityStepState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def ) { }

	virtual StateReturnType onEnter() override
	{
		RA3SpecialAbilityUpdate *ability = abilityOf( this );
		SageChildMachine *machine = childOf( this );
		switch ( getDef().id )
		{
			case SET_GOAL:			// 7EF210
			{
				const Object *goal = getMachineGoalObject();
				if ( goal == nullptr )
					return STATE_FAILURE;
				machine->setGoalPoint( goal->getPosition(), machine->getAngle() );
				if ( ability != nullptr )
					ability->sawTargetAt( *goal->getPosition() );
				return STATE_SUCCESS;
			}
			case VALIDATE:			// 7F44D0: FAIL_WITH_INVALID_APPROACH
				if ( ability == nullptr || !ability->mustBeInRange() || ability->inStartRange() )
					return STATE_SUCCESS;
				ability->noteFailed( 1 );
				return STATE_FAILURE;
			case FACE:					// 8014D0
				if ( ability == nullptr || !ability->facesTarget() )
					return STATE_SUCCESS;
				turnToGoal( this );
				return rotateStep( this );
			case UNPACK:				// 7EE300
				if ( ability == nullptr )
					return STATE_FAILURE;
				if ( !ability->needsUnpacking() )
					return STATE_SUCCESS;
				ability->startUnpacking();
				return STATE_CONTINUE;
			case PREPARE:				// 7F4450
				if ( ability == nullptr )
					return STATE_FAILURE;
				ability->startPreparing();
				return ability->isPrepared() ? STATE_SUCCESS : STATE_CONTINUE;
			case TRIGGER:				// 7EE2A0: once more after PersistentPrepTime, PersistentCount times
				if ( ability == nullptr )
					return STATE_SUCCESS;
				ability->trigger();
				return ability->preparesAgain() ? STATE_FAILURE : STATE_SUCCESS;
			case PACK:					// 7EE150
				if ( ability == nullptr )
					return STATE_FAILURE;
				if ( !ability->needsPacking() )
					return STATE_SUCCESS;
				ability->startPacking();
				return STATE_CONTINUE;
			case FINISH:				// 7EE100
				if ( ability != nullptr )
					ability->finished();
				return STATE_SUCCESS;
		}
		return STATE_SUCCESS;
	}

	virtual StateReturnType update() override
	{
		RA3SpecialAbilityUpdate *ability = abilityOf( this );
		switch ( getDef().id )
		{
			case FACE:					// 7F4410
				turnToGoal( this );
				return rotateStep( this );
			case UNPACK:				// 7EE1B0
			case PACK:
				return ability == nullptr ? STATE_FAILURE : ability->stepAnimation() ? STATE_CONTINUE : STATE_SUCCESS;
			case PREPARE:				// 7EE210
				return ability == nullptr ? STATE_FAILURE : ability->isPrepared() ? STATE_SUCCESS : STATE_CONTINUE;
		}
		return STATE_SUCCESS;
	}

	virtual void onExit( StateExitType status ) override
	{
		AIUpdateInterface *ai = getMachineOwner()->getAI();
		if ( getDef().id == FACE && ai != nullptr && ai->isLocomotorGoalAngle() )		// 7EF140
			ai->setLocomotorGoalNone();
		if ( getDef().id == PREPARE )		// 7EE250
			if ( RA3SpecialAbilityUpdate *ability = abilityOf( this ) )
				ability->stopPreparing();
	}

protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
	}
	virtual void loadPostProcess() override { }
};
RA3AbilityStepState::~RA3AbilityStepState() { }

static State *makeAbilityApproach( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3AbilityApproachState)( machine, def ); }
static State *makeAbilityStep( StateMachine *machine, const SageFsm::StateDef &def ) { return newInstance(RA3AbilityStepState)( machine, def ); }

/// 7FDC60 with 157 (not goalMovedAway, whose machine's point is where its target was: this one's is the place it walks to)
static Bool abilityTargetMoved( State *state, Int arg )
{
	const RA3SpecialAbilityUpdate *ability = abilityOf( state );
	const Object *target = state->getMachineGoalObject();
	if ( ability == nullptr || target == nullptr || target->isKindOf( KINDOF_IMMOBILE ) )
		return FALSE;
	Object *obj = state->getMachineOwner();
	const Coord3D *t = target->getPosition(), &was = ability->targetSeenAt(), *at = obj->getPosition();
	const Real mx = t->x - was.x, my = t->y - was.y, ox = t->x - at->x, oy = t->y - at->y;
	if ( mx * mx + my * my <= ox * ox * 0.16f + oy * oy * 0.16f )
		return FALSE;
	RA3WeaponStatuses::set( obj, "RESET_GOAL_POSITION", TRUE );
	return TRUE;
}

/// 7F23F0
static Bool abilityInRange( State *state, Int arg )
{
	const RA3SpecialAbilityUpdate *ability = abilityOf( state );
	return ability != nullptr && ability->inStartRange();
}

/// C5932C
static const SageFsm::CondDef ABILITY_APPROACH_CONDS[] =
{
	{ &abilityTargetMoved, 83, 157, "its target moved away (7FDC60, 157)" },
	{ &abilityInRange, 110, 0, "in range (7F23F0)" },
};

static const SageFsm::StateDef ABILITY_ROWS[] =
{
	{ 1,   "SA_AIApproachTargetState",            &makeAbilityApproach, 0, 110, EXIT_MACHINE_WITH_FAILURE, ABILITY_APPROACH_CONDS, 2, &MOVE_TO_GOAL_MACHINE, 0 },
	{ 83,  "UnitAISetGoalPositionToTargetState",  &makeAbilityStep, 0, 1,   EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 110, "SA_AIValidateApproachTargetState",    &makeAbilityStep, 0, 87,  EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 87,  "SA_AIFaceTargetState",                &makeAbilityStep, 0, 99,  EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 99,  "SA_AIUnpackState",                    &makeAbilityStep, 0, 100, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 100, "SA_AIPrepareState",                   &makeAbilityStep, 0, 101, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 101, "SA_AITriggerState",                   &makeAbilityStep, 0, 102, 100, nullptr, 0, nullptr, 0 },
	{ 102, "SA_AIPackState",                      &makeAbilityStep, 0, 103, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
	{ 103, "SA_AIFinishState",                    &makeAbilityStep, 0, EXIT_MACHINE_WITH_SUCCESS, EXIT_MACHINE_WITH_FAILURE, nullptr, 0, nullptr, 0 },
};
static const SageFsm::MachineDef ABILITY_MACHINE =
{
	"SpecialAbilityUpdateStateMachine", 0x8107C0, ABILITY_ROWS, (UnsignedShort)( sizeof(ABILITY_ROWS) / sizeof(ABILITY_ROWS[0]) )
};
