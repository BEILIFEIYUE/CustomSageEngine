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

// RA3FsmTableOld.inl -- states of RA3FsmTable.cpp as they were before they were 1.12's own (Zero Hour's inside): Command & Conquer 3's and
// Kane's Wrath's machines, and Red Alert 3's with the switch at each state's factory. Included there, in its namespace.

/// (c5 triage, 2026-11-07) 7EEE50 is 14 bytes (functions.tsv: 7EEE50-7EEE5E) and draws no random number; Generals'
/// AIIdleState::onEnter draws the look's initial offset. CSE_RA3_IDLE_DRAW_OLD=1: the draw as before
static Bool idleDrawOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_IDLE_DRAW_OLD") && CSE_LOGIC_ENV("CSE_RA3_IDLE_DRAW_OLD")[0] == '1';
	return old;
}

/// 0 UnitAIIdleState (IDA round 15 b2, mode 7: enter 7EEE50, update 8805C0, exit 5FF8A0, xfer 7EDCC0; four conditions
/// 7F23C0). The original's enter keeps the object's place in the pathfinding grid (6FB400: the partition cell at its
/// position), its update does nothing and returns 0, its exit nothing: an object with a stance leaves it at once for that
/// stance's idle root (16 / 93 / 94 / 95), which looks for targets. (F5: 16 native, so on GUARD it leaves at once.) Gaps:
/// 93 / 94 / 95 are not native yet (F8), so there the
/// conditions do not fire and the state looks for targets as Generals' idle state does (inside; it also keeps its place:
/// AIIdleState::doInitIdleState); an object without stances never leaves it in the original and does not search there
class RA3UnitIdleOldState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitIdleOldState, "RA3UnitIdleOldState" )
public:
	RA3UnitIdleOldState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def )
	{
		m_idle = newInstance(SageAIIdleState)( machine, SageAIIdleState::LOOK_FOR_TARGETS );
		// the original's enter (7EEE50) draws no random number: no initial offset drawn (offset 0)
		if ( !idleDrawOld() )
			m_idle->setNoEnterDraw( TRUE );
	}
	virtual StateReturnType onEnter() override
	{
		if ( RA3Pathfinder::ra3MoveEndClaimOn() )
			RA3Pathfinder::get()->ra3ClaimOwnPlace( getMachineOwner() );	// (7EEE50 -> 6FB400)
		return m_idle->onEnter();
	}
	virtual StateReturnType update() override
	{
		m_idle->setLookForTargets( !aircraftOnGround( this ) );
		return m_idle->update();
	}
	virtual void onExit( StateExitType status ) override { m_idle->onExit( status ); }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferSnapshot( m_idle );
	}
	virtual void loadPostProcess() override { }
private:
	SageAIIdleState *m_idle;
};
RA3UnitIdleOldState::~RA3UnitIdleOldState() { deleteInstance( m_idle ); }

/// CustomSageEngine (rules 4, E221 12-12, the third cycle's 10'-a DEAD_LOCOGOAL: R47B-28, r47_result_B-cont 10 L2, E1 + E2; R50T-21 t50e R-d: Yuriko
/// killed walking moves 0 from her death's frame on, E3; CSE_RA3_DEAD_LOCOGOAL_OLD) the switch (unset: under rules 4 only)
static Bool deadLocoGoalNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DEAD_LOCOGOAL_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

/// (E221) CSE_RA3_DEAD_LOG=1: [ra3dead] lines (prints only)
static Bool deadLog()
{
	static const Bool on = getenv( "CSE_RA3_DEAD_LOG" ) != nullptr && getenv( "CSE_RA3_DEAD_LOG" )[0] == '1';
	return on;
}

/// (E221, DEAD_LOCOGOAL) 801FF0's 717480(owner, 0): the AI's target none and every turret's (as endAttack's, without its statuses)
static void deadClearTarget( Object *obj )
{
	AIUpdateInterface *ai = obj->getAI();
	if ( ai == nullptr )
		return;
	if ( deadLog() )
		fprintf( stderr, "[ra3dead] f%u %u %s: enters 13, its target %u none\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), ai->getCurrentVictim() ? (unsigned)ai->getCurrentVictim()->getID() : 0u );
	ai->setCurrentVictim( nullptr );
	for ( Int i = 0; i < MAX_TURRETS; ++i )
		ai->setTurretTargetObject( (WhichTurretType)i, nullptr, FALSE );
}

/// (E221, DEAD_LOCOGOAL) an infantry whose current locomotor works when dead (Generals' key, or Red Alert 3's under LOCODEAD:
/// Locomotor::ra3LocoDeadOn, as doLocomotor's gate): its locomotor runs while dead (7DCFD0 case 0, the hold: R50D-58)
static Bool deadLocoWorks( Object *obj )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	const RA3Locomotor *loco = ai ? ai->getRA3CurLocomotor() : nullptr;
	return loco != nullptr && obj->isKindOf( KINDOF_INFANTRY ) &&
		( loco->getLocomotorWorksWhenDead() || ( RA3Locomotor::ra3LocoDeadOn() && loco->getRA3LocomotorWorksWhenDead() ) );
}

/// 13 UnitAIDeadState (enter 801FF0, update 7EE860, exit 5FF8A0, xfer 7EDCC0). The original's enter clears the six weapon
/// slots' model conditions, MOVING and ENGAGED and sets DYING (as Generals': three slots, no ENGAGED), then tells
/// GameLogic (as the script engine's notice?) and, for a template with the flag 0x400 at +192, a list of its; the update
/// calls a module's +624 (the object's +884) and marks the object effectively dead (727890; Generals: setEffectivelyDead,
/// with the locomotor's goal cleared and infantry slowed down); the exit does nothing (Generals' clears DYING). Gaps: all
/// of those differences; it runs Generals' dead state (inside)
class RA3UnitDeadOldState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitDeadOldState, "RA3UnitDeadOldState" )
public:
	RA3UnitDeadOldState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def )
	{
		m_dead = newInstance(SageAIDeadState)( machine );
	}
	virtual StateReturnType onEnter() override
	{
		// CustomSageEngine (rules 4, E221 12-12, 10'-a DEAD_LOCOGOAL: 801FF0 calls 717480(owner, 0) first, E1 + E2; 8082B0, AIDeadState's, does not) the
		// AI's target and its turrets' none (deadClearTarget). CSE_RA3_DEAD_LOCOGOAL_OLD=1: not, as before
		if ( deadLocoGoalNew() )
			deadClearTarget( getMachineOwner() );
		return m_dead->onEnter();
	}
	virtual StateReturnType update() override
	{
		// CustomSageEngine (rules 4, E221 12-12, 10'-a DEAD_LOCOGOAL: 7EE860 = AI vt+0x270 (6D9420, the locomotor's goal none) and 727890 (effectively
		// dead), nothing more, E1 + E2; R50D-57: 727890 stops nobody; R50T-21: she moves 0 from her death on, E3) an infantry whose
		// locomotor works when dead (deadLocoWorks) is not slowed as Generals' dead state slows infantry: its locomotor's NONE holds it
		// (doLocomotor's NONE, 7DCFD0 case 0: maintainCurrentPosition scrubs the speed to 0). =1: AIDeadState's, as before
		Object *obj = getMachineOwner();
		if ( deadLocoGoalNew() && deadLocoWorks( obj ) )
		{
			obj->getAI()->setLocomotorGoalNone();
			obj->setEffectivelyDead( true );
			if ( deadLog() )
				fprintf( stderr, "[ra3dead] f%u %u %s: dead, its locomotor works: not slowed\n", TheGameLogic->getFrame(),
					(unsigned)obj->getID(), obj->getTemplate()->getName().str() );
			return STATE_CONTINUE;
		}
		return m_dead->update();
	}
	virtual void onExit( StateExitType status ) override { m_dead->onExit( status ); }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferSnapshot( m_dead );
	}
	virtual void loadPostProcess() override { }
private:
	SageAIDeadState *m_dead;
};
RA3UnitDeadOldState::~RA3UnitDeadOldState() { deleteInstance( m_dead ); }

/// 86 UnitAIMoveOnPathState (enter 8136B0, update 813800, cleanup 802FD0: Loc36 back to -1; its condition 7FDA00). Ours:
/// Generals' AIMoveOutOfTheWayState inside, on the root machine (the move along the AI's path to its end), its update
/// run once in the enter (F2 part 2: 8136B0 ends with 7F6940, the update's arrival check, so the move starts on the frame
/// 86 is entered, as in 803CB0); its exit also lets the speed cap go (RA3Push::onMoveStateExit, M3 item 2)
class RA3MoveOnPathOldState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MoveOnPathOldState, "RA3MoveOnPathOldState" )
public:
	RA3MoveOnPathOldState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def )
	{
		AIUpdateInterface *ai = machine->getOwner()->getAI();
		m_move = newInstance(SageAIMoveOutOfTheWayState)( ai ? ai->getRootStateMachine() : machine );
	}
	virtual StateReturnType onEnter() override
	{
		StateReturnType ret = m_move->onEnter();
		if ( ret == STATE_CONTINUE )
			ret = m_move->update();
		return ret;
	}
	virtual StateReturnType update() override { return m_move->update(); }
	virtual void onExit( StateExitType status ) override
	{
		m_move->onExit( status );
		// (rules 4, R40D-6) this 86 is the original's 802FD0 too (803120's row): its path goes at the move's end without
		// status 157 RESET_GOAL_POSITION (AIUpdateInterface::update, as before), not kept as AIInternalMoveToState's
		static const Int resetGoal = ra3Status( "RESET_GOAL_POSITION" );
		if ( AIUpdateInterface *ai = getMachineOwner()->getAI() )
			RA3AIUpdateInterface::fromAI(ai)->ra3SetMoveEndKeep( resetGoal >= 0 && RA3WeaponStatuses::isOn( getMachineOwner(), resetGoal ) );
	}
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferSnapshot( m_move );
	}
	virtual void loadPostProcess() override { }
private:
	SageAIMoveOutOfTheWayState *m_move;
};
RA3MoveOnPathOldState::~RA3MoveOnPathOldState() { deleteInstance( m_move ); }

/// (F10) 1011 UnitAIPArkedState (C542A8: enter 7F3730, update 8805C0, cleanup 7EDB60; E1 rows, the enter / cleanup E0):
/// it stays (its update 0) till 80DDD0 sends it to reload or another command comes. Ours: Generals' idle state inside,
/// on the root machine (as Generals' jets after RELOAD_AMMO: AI_IDLE); it looks for no targets (8805C0), but with
/// CSE_RA3_AIR_STANCE_OLD=1, as before
class RA3ParkedOldState : public SageState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ParkedOldState, "RA3ParkedOldState" )
public:
	RA3ParkedOldState( StateMachine *machine, const SageFsm::StateDef &def ) : SageState( machine, def )
	{
		m_idle = newInstance(SageAIIdleState)( rootMachineOf( machine ), airStanceRootsOn() ? SageAIIdleState::DO_NOT_LOOK_FOR_TARGETS : SageAIIdleState::LOOK_FOR_TARGETS );
	}
	virtual StateReturnType onEnter() override
	{
		if ( RA3Pathfinder::ra3MoveEndClaimOn() )
			RA3Pathfinder::get()->ra3ClaimOwnPlace( getMachineOwner() );	// (7F3730 -> 6FB400)
		m_idle->onEnter();
		return STATE_CONTINUE;
	}
	virtual StateReturnType update() override { m_idle->update(); return STATE_CONTINUE; }
	virtual void onExit( StateExitType status ) override { m_idle->onExit( status ); }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		xfer->xferSnapshot( m_idle );
	}
	virtual void loadPostProcess() override { }
private:
	SageAIIdleState *m_idle;
};
RA3ParkedOldState::~RA3ParkedOldState() { deleteInstance( m_idle ); }
