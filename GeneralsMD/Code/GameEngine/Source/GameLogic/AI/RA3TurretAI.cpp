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

// RA3TurretAI.cpp
// The turret of a SAGE 2 AI (RA3TurretAI.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"
#include "Common/SageGame.h"

#define DEFINE_WEAPONSLOTTYPE_NAMES

#include "Common/GameAudio.h"
#include "Common/PerfTimer.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/RA3Pathfinder.h"	// OpenCNC (rules 4, E232 12-12, L6: RA3Pathfinder::ra3Rules4Game)
#include "GameLogic/Object.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/RA3TurretAI.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/SageAIStates.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
namespace RA3LosShot { Bool blocks( const Object *obj, const Object *victim, const Weapon *weapon ); }	// OpenCNC (rules 4, E200 12-07, 8b-1 UNIT_LOS_SHOT): RA3FsmTable.cpp
static Coord3D ra3TurretAimPlace( const Object *owner, const Object *target );
void ra3ContactLocalToWorld( const Object *victim, const Coord3D &local, Coord3D &world );	// RA3WeaponTemplate.cpp

/** TURRET_AIMPOINT (831410 -> 6FEDD0, E1): it turns and pitches at the point its weapon has chosen on the target, or at where that weapon will
	miss; without one at the target's place. Whether the target is in its arc is asked of the target's place all the same. Before (=1): the
	place always */
/// (831410, 6FEDD0, E1 + E2) a bridge is a target like any other: its place, or the point chosen on it. GGC_RA3_TURRET_BRIDGE_OLD=1: the nearer of its two ends
/// always, as Zero Hour
static Bool ra3BridgeApart( const Object *target )
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_BRIDGE_OLD" );
	return target->isKindOf( KINDOF_BRIDGE ) && ( !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || ( old != nullptr && old[0] == '1' ) );
}

static Coord3D ra3TurretAimPoint( const Object *target, const Weapon *weapon, const Coord3D &place )
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_AIMPOINT_OLD" );
	const RA3Weapon *own = target != nullptr && weapon != nullptr ? RA3Weapon::of( weapon ) : nullptr;
	if (own == nullptr || ra3BridgeApart( target ) || !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || ( old != nullptr && old[0] == '1' ))
		return place;
	Bool missed = FALSE, fixed = FALSE;
	Coord3D point;
	if (own->ra3KeptMiss( target, missed, point ) && missed)
		return point;
	Coord3D local;
	if (!own->ra3TakeAim( target, local, fixed ))
		return place;
	ra3ContactLocalToWorld( target, local, point );
	return point;
}
static Bool ra3TurretKeeps( const RA3TurretAI *turret, const Object *owner, AIUpdateInterface *ai, const Object *target, Bool inReach );
namespace RA3FireRound { void fireNow( Object *obj, Object *victim, const Coord3D *pos ); }	// 759DF0 and the weapon's machine: RA3FsmTable.cpp
static Bool ra3TurretFollows( RA3TurretAI *turret, Object *obj, Object *target, const Coord3D &place, Bool atPlace );
static Bool ra3TurretFireStateOn( const Object *owner );
static void ra3TurretSlotAsks( RA3TurretAI *turret, Object *obj );

/// a turret's rates without data's (8353F0: its +8 and +12, 0x3C23D70A, E1; the importer's data always has the turn rate)
static const Real RA3_DEFAULT_TURN_RATE = 0.01f;
static const Real RA3_DEFAULT_PITCH_RATE = 0.01f;


// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
/// a state's wait till the earlier of two frames; one already here or past: no wait
static StateReturnType sleepTillFirst( UnsignedInt a, UnsignedInt b )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt wake = min( a, b );
	return wake > now ? STATE_SLEEP( wake - now ) : STATE_CONTINUE;
}

/// one update's turn of an angle: on the goal when it is nearer than the step, else a step the short way round (80DE60, 7F2670, E1)
static Real turnStep( Real from, Real goal, Real step, Bool &turning )
{
	const Real left = normalizeAngle( goal - from );
	turning = fabs( left ) >= step;
	return normalizeAngle( turning ? from + ( left > 0.0f ? step : -step ) : goal );
}

//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------

//----------------------------------------------------------------------------------------------------------
/**
 * Create a RA3TurretAI state machine. Define all of the states the machine
 * can possibly be in, and set the initial (default) state.
 */
//----------------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, IDA round 26 D 26.6.1 (3), S-6: 8335E0, state_defs_r26.tsv, E1; who: the data's InvalidIdleScanObjectStatus,
// the Hammer's SWITCHED_WEAPONS (leech beam) and the Apocalypse's GENERIC_TOGGLE_STATE (harpoon), E2): the turret's busy
// family. 0 / 1 / 5 [7FF2F0 -> 6]; 2 [7FF2F0 -> 8]; 6 recenter -> 7; 7 waits [7FF350 -> 0, 833580 -> 8]; 8 recenter -> 9;
// 9 = AIM with the body aiming (within 0.1 rad: 7EE380) -> 10, failing -> 7; 10 may fire (6DBFF0 takes it as 3); 6 / 8 /
// 9 / 10 [7FF350 -> 0]. Ours: 10 is RA3TurretAIBusyFireState (r27 D S-6b (a): it stays and fires; GGC_RA3_TURRET_BUSY10_OLD=1:
// r26's stand-in, a shot and back to 9, 9 not looking at the body again for that target). Rules 4 only;
// GGC_RA3_TURRET_BUSY_OLD=1: none of it (S3-2's no-scan only)
static Bool ra3TurretBusyOn( const Object *owner )
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_TURRET_BUSY_OLD") && GGC_LOGIC_ENV("GGC_RA3_TURRET_BUSY_OLD")[0] == '1';
	if ( old || !TheGlobalData->m_ra3Only || !ra3WeaponPermit( owner ) )
		return FALSE;
	return OpenCNCRules::has( OpenCNCRules::FEATURE_NEW_PHYSICS ) || OpenCNCRules::has( OpenCNCRules::FEATURE_RA3_STATE_MACHINE );
}
// (rules 4, r26 D S-6) the original's hardpoint weapon that our import put in an engine slot this turret controls (the
// Apocalypse's harpoon: a WeaponSlotHardpoint, PRIMARY as the turret's cannon is) is not the turret's: the body aims it
// and the weapon set fires it (712EE0), the turret stays busy in 7 (833580 false). GGC_RA3_TURRET_HARDPOINT_OLD=1: the
// turret's, as before
static Bool ra3HardpointSplitOn( const Object *owner )
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_TURRET_HARDPOINT_OLD") && GGC_LOGIC_ENV("GGC_RA3_TURRET_HARDPOINT_OLD")[0] == '1';
	if ( old || !TheGlobalData->m_ra3Only || !ra3WeaponPermit( owner ) )
		return FALSE;
	return OpenCNCRules::has( OpenCNCRules::FEATURE_NEW_PHYSICS ) || OpenCNCRules::has( OpenCNCRules::FEATURE_RA3_STATE_MACHINE );
}
// OpenCNC (rules 4, E245 12-13, the third cycle's group 2 insert TURRET_LATER_WEAPONS = E240-D2; the Hammer's WeaponSlotTurret ID 1 holds its
// cannon and every Leech_* weapon, E2; the original's turret is its slot's: 6F7D10's slot gives the turret's target record, r28 B 28.5.1,
// E1 + E2; its slot interleaves them, 78B5F0, R49B-7, E1 + E2) a weapon of the turret's RA3TurretWeapons (the importer's: a later weapon
// set laid it outside ControlledWeaponSlots, the Hammer's leeched weapon in SECONDARY) makes the engine slot holding it the turret's: the
// turret aims and fires it, and E240's interleave pick (same turret) may give the cannon its turn while it reloads, as the original's.
// A Red Alert 3 game of rules 4 (RA3Pathfinder::ra3Rules4Game). GGC_RA3_TURRET_LATER_WEAPONS_OLD=1: ControlledWeaponSlots alone, as before
static Bool ra3TurretLaterWeaponsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TURRET_LATER_WEAPONS_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
// (E245 12-13) whether the weapon in wslot is one of the turret's RA3TurretWeapons; GGC_RA3_TURRET_LATER_LOG=1: [turretlater] (prints
// only; once per object per 30 frames)
static Bool ra3TurretLaterSlot( const Object *owner, const RA3TurretAIData *data, WeaponSlotType wslot )
{
	const Weapon *w = owner != nullptr ? owner->getWeaponInWeaponSlot( wslot ) : nullptr;
	if ( w == nullptr )
		return FALSE;
	for ( const AsciiString &n : data->m_ra3TurretWeapons )
		if ( n == w->getName() )
		{
			static const Bool s_log = getenv( "GGC_RA3_TURRET_LATER_LOG" ) != nullptr && getenv( "GGC_RA3_TURRET_LATER_LOG" )[0] == '1';
			static UnsignedInt s_logFrame = 0;
			static ObjectID s_logId = INVALID_ID;
			const UnsignedInt now = TheGameLogic->getFrame();
			if ( s_log && ( owner->getID() != s_logId || now >= s_logFrame + 30 ) )
			{
				s_logId = owner->getID();
				s_logFrame = now;
				fprintf( stderr, "[turretlater] f%u %u %s: slot %d's %s is the turret's (RA3TurretWeapons); the current %s\n", now,
					(unsigned)owner->getID(), owner->getTemplate()->getName().str(), (int)wslot, w->getName().str(),
					owner->getCurrentWeapon() != nullptr ? owner->getCurrentWeapon()->getName().str() : "none" );
			}
			return TRUE;
		}
	return FALSE;
}
// OpenCNC (rules 4, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM) a slot turret of the owner aims wslot (AIUpdateInterface::
// ra3HasSlotTurretFor: the weapon set's Red Alert 3 slot ID of wslot is a slot turret's)
static Bool ra3SlotTurretAims( const Object *owner, WeaponSlotType wslot )
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(owner);
	return ai != nullptr && ai->ra3HasSlotTurretFor( wslot );
}
// OpenCNC (rules 4, E254 12-14, the fourth cycle's no. 4 TURRET_ARC_PICK: R51-58 = R51E-84, 80E250, E2) a Red Alert 3 game of rules 4,
// GGC_RA3_TURRET_ARC_PICK_OLD not 1, a turret with a MaxDeflection and no CanPickTargetsOutOfTurretAngle (the data: none)
static Bool ra3ArcPickOn( const RA3TurretAIData *data )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TURRET_ARC_PICK_OLD");
	return data->m_ra3Deflects && !data->m_ra3PickOutOfArc && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
// (E254, TURRET_ARC_PICK) the look's candidate filter (80E250: its base position, +0x38, from the body's facing, through 7F2940): inside an
// arc of the owner's turrets (RA3AIUpdateInterface::ra3AnyTurretInArc: its own, or a slot turret's, STAND-IN for the slot turrets' own looks)
class PartitionFilterRA3TurretArc : public PartitionFilter
{
public:
	PartitionFilterRA3TurretArc( const Object *owner ) : m_owner( owner ) { }
	virtual Bool allow( Object *other ) override
	{
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(m_owner);
		return ai == nullptr || ai->ra3AnyTurretInArc( ThePartitionManager->getRelativeAngle2D( m_owner, other->getPosition() ) );
	}
#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterRA3TurretArc"; }
#endif
private:
	const Object *m_owner;
};
// (rules 4, r27 D S-6b) rules 4 proper: the Red Alert 3 rule set, rules version 3 up with the physics on (the r4 sets' form;
// rules 2 with the physics forced, r4g2, keeps r26's turret)
static Bool ra3TurretRules4( const Object *owner )
{
	return TheGlobalData->m_ra3Only && ra3WeaponPermit( owner ) && OpenCNCRules::version() >= 3 &&
		OpenCNCRules::has( OpenCNCRules::FEATURE_NEW_PHYSICS );
}
// (rules 4, r27 D S-6b (a); IDA r27 D 27.4.2 (3), E1: state_defs_r27 row 10, UnitAIBusyState C50E10, enter and update 8805C0
// (always 0), its success / failure 7 never reached, its one condition 7FF350 -> 0; 835540 takes 10 as 3 (the same target):
// the weapon may fire every frame) 10 stays in 10 and fires whenever its weapon is ready and the target in reach, until the
// turret is not busy (-> 0); it looks neither at the body again nor at a changed target (both follow the turret's record),
// and 9 always looks at the body (m_ra3BusyAimed unused). GGC_RA3_TURRET_BUSY10_OLD=1: r26's stand-in
static Bool ra3Busy10On( const Object *owner )
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_TURRET_BUSY10_OLD") && GGC_LOGIC_ENV("GGC_RA3_TURRET_BUSY10_OLD")[0] == '1';
	return !old && ra3TurretRules4( owner );
}
// (rules 4, r27 D S-6b (c); 27.4.2 (2), E1: 838150 updates the turret machine again the next frame when its state returns
// <= 0 (1889), and no state of 0-10 returns more (7EE450, 812F20, 7F1F30, 812FD0, 833900, 833AA0, 8805C0): it runs every
// frame, a change of InvalidIdleScanObjectStatus is seen the next frame; only a dead owner sleeps (15 frames)) ours idle
// (0) and hold (5) do not sleep till their next look either. GGC_RA3_TURRET_POLL_OLD=1: they sleep, as Generals'
static Bool ra3TurretPollOn( const Object *owner )
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_TURRET_POLL_OLD") && GGC_LOGIC_ENV("GGC_RA3_TURRET_POLL_OLD")[0] == '1';
	return !old && ra3TurretRules4( owner );
}
// OpenCNC (SAGE 2, 12-24: the turret cut from Zero Hour's; claude_docs 01_turret_weaponset.md) where Red Alert 3's turret is not Zero
// Hour's; each =1: as before
// TURRET_ALIGNED: 80DE60 first asks whether its angle is already within the threshold of the goal (not folded): then it stays as it is,
// TURRET_ROTATE too; and 831410 then asks 7F2940, the target in its arc. Before: the last 0.035 turned in a step, and an end of the arc
// within 0.035 of a target outside it was aimed
static Bool ra3TurretAlignedOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_ALIGNED_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
// TURRET_RECENTER_RATE: 8335E0 makes the state 8 with +0x20 = 0, 812FD0 then turns at 1.0. Before: at IdleTurnRateModifier, as 4 and 6
static Bool ra3TurretRecenterRateOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_RECENTER_RATE_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
// TURRET_CONSTRUCT: 812F20 (IdleScan) ends as done while its owner has the status 73 (+0x88 & 0x200) and 812FD0 (Recenter) asks no
// status. Before: Zero Hour's, both stand still while UNDER_CONSTRUCTION
static Bool ra3TurretConstructOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_CONSTRUCT_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
// TURRET_PITCHHEIGHT: 831410 reckons the pitch from PitchHeight (+0x0C) of its owner's height. Before: half of it, as Zero Hour
static Bool ra3TurretPitchHeightOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_PITCHHEIGHT_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
// TURRET_SCAN_TIME: 7EE450 (Idle) never scans when its MinIdleScanTime or its MaxIdleScanTime is 0 frames. Before: it scans at once
static Bool ra3TurretScanTimeOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_SCAN_TIME_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
// TURRET_DEAD: 838150 with its owner dead: no targets' step, no state's update, the turn sound off, the next in 15 frames (CAF9D0, E2).
// Before: it went on as if alive. TURRET_DISABLED: disabled, only the state 4 (RECENTER) still runs. Before: the busy family's 6 and 8 too
static Bool ra3TurretDeadOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_DEAD_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}
static Bool ra3TurretDisabledOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_DISABLED_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}
static Bool isRA3BusyState( StateID sid )
{
	return sid == TURRETAI_BUSY_RECENTER || sid == TURRETAI_BUSY || sid == TURRETAI_BUSY_RECENTER_AIM ||
		sid == TURRETAI_BUSY_AIM || sid == TURRETAI_BUSY_FIRE;
}
static RA3TurretAI *ra3TurretOf( State *st ) { return ((RA3TurretStateMachine *)st->getMachine())->getTurretAI(); }
static Bool ra3TurretBusyCond( State *st, void * ) { RA3TurretAI *t = ra3TurretOf( st ); return t != nullptr && t->isRA3Busy(); }
static Bool ra3TurretNotBusyCond( State *st, void * ) { RA3TurretAI *t = ra3TurretOf( st ); return t != nullptr && !t->isRA3Busy(); }
static Bool ra3TurretTargetCond( State *st, void * ) { RA3TurretAI *t = ra3TurretOf( st ); return t != nullptr && t->ra3BusyMayAim(); }
// (r27 D S-6b (a)) the original's 10 has no range condition (7FF350 alone); GGC_RA3_TURRET_BUSY10_OLD=1: out of range -> 9
static Bool ra3BusyFireOutOfRange( State *st, void *ud )
{
	return !ra3Busy10On( st->getMachineOwner() ) && sageOutOfWeaponRangeObject( st, ud );
}

//----------------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, r27 D S-6b (a)) 10, UnitAIBusyState: it stays. Each update, the target there and in reach (the weapon
	set's own test, sageOutOfWeaponRangeObject), the weapon's request is noted and FIRE's shot tried (SageAIAttackFireWeaponState:
	the PreFire, the clip, the sounds; it fires only when the weapon is ready); never a success or a failure (the turret
	leaves 10 by its condition, not busy -> 0). GGC_RA3_TURRET_BUSY10_OLD=1, or not rules 4 proper: FIRE's update as
	before (a shot, back to 9) */
class RA3TurretAIBusyFireState : public SageAIAttackFireWeaponState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3TurretAIBusyFireState, "RA3TurretAIBusyFireState")
public:
	RA3TurretAIBusyFireState( StateMachine *machine, NotifyWeaponFiredInterface *att ) : SageAIAttackFireWeaponState( machine, att ) { }
	/// (UnitAIBusyState, vtable C50E10, E1: enter 8805C0, exit 5FF8A0) it does nothing when it comes or goes; the shot is its slot's, in the same update,
	/// as 3's. GGC_RA3_TURRET_BUSY_ENTER_OLD=1: Zero Hour's fire state's, which asks the mood, starts a PreFire and calls one off
	virtual StateReturnType onEnter() override
	{
		if ( !doesNothing() )
			return SageAIAttackFireWeaponState::onEnter();
		ra3TurretSlotAsks( ra3TurretOf( this ), getMachineOwner() );
		return STATE_CONTINUE;
	}
	virtual void onExit( StateExitType status ) override
	{
		if ( !doesNothing() )
			SageAIAttackFireWeaponState::onExit( status );
	}
	virtual StateReturnType update() override
	{
		Object *obj = getMachineOwner();
		if ( !ra3Busy10On( obj ) )
			return SageAIAttackFireWeaponState::update();
		if ( ra3TurretFireStateOn( obj ) )
		{
			ra3TurretSlotAsks( ra3TurretOf( this ), obj );	// (10 itself does nothing: 8805C0)
			return STATE_CONTINUE;
		}
		Object *victim = getMachineGoalObject();
		if ( victim != nullptr && !victim->isEffectivelyDead() && !sageOutOfWeaponRangeObject( this, nullptr ) &&
			 !( obj->getCurrentWeapon() && RA3Weapon::orNone(obj->getCurrentWeapon()).ra3MoveGateBlocks( obj ) ) )	// (E145 12-04, WPN-1)
		{
			// OpenCNC (rules 4, E252 12-14, KNOCK_NOFIRE: R51-05, 759DF0's third gate, E2) thrown or lying: no request, no shot this frame
			// (RA3ObjectExtension::knockHoldsFire). GGC_RA3_KNOCK_NOFIRE_OLD=1: as before
			if ( RA3ObjectExtension::knockHoldsFire(obj) )
				return STATE_CONTINUE;
			if ( !ra3TurretOf( this )->ra3AllowsFireInAbility() )
				return STATE_CONTINUE;
			if ( obj->getCurrentWeapon() && !RA3WeaponTemplate::of(obj->getCurrentWeapon()->getTemplate()).ra3FiringStatusAllows( obj ) )
				return STATE_CONTINUE;
			// OpenCNC (rules 4, E200 12-07, 8b-1 UNIT_LOS_SHOT: R47A-9 759DF0 -> 6DD370, E1 + E2) the view to the target blocked: no
			// request, no shot this frame (RA3LosShot::blocks). GGC_RA3_UNIT_LOS_SHOT_OLD=1: as before
			if ( RA3LosShot::blocks( obj, victim, obj->getCurrentWeapon() ) )
				return STATE_CONTINUE;
			// OpenCNC (rules 4, E202 12-07, 8b-3 WEAPON_TARGETSYNC: 759DFA, E2) a weapon left without its target: no request
			// (Weapon::ra3TargetLost). GGC_RA3_WEAPON_TARGETSYNC_OLD=1: never lost
			if ( obj->getCurrentWeapon() && RA3Weapon::orNone(obj->getCurrentWeapon()).ra3TargetLost() )
				return STATE_CONTINUE;
			// OpenCNC (rules 4, E201 12-07, 8b-2 INTERLEAVE_NEXTFRAME: R48A-20 78B5F0, E1; R48T-16, E3) an interleaved slot's weapon in its
			// Reload: no request (Weapon::ra3InterleaveHolds). GGC_RA3_INTERLEAVE_NEXTFRAME_OLD=1: as before
			if ( obj->getCurrentWeapon() && RA3Weapon::orNone(obj->getCurrentWeapon()).ra3InterleaveHolds( obj ) )
				return STATE_CONTINUE;
			if ( Weapon *weapon = obj->getCurrentWeapon() )
				RA3Weapon::orNone(weapon).ra3NoteRequest();
			// (E201, INTERLEAVE_NEXTFRAME) its request new this frame: the shot the next
			if ( obj->getCurrentWeapon() && RA3Weapon::orNone(obj->getCurrentWeapon()).ra3InterleaveFresh( obj ) )
				return STATE_CONTINUE;
			(void)SageAIAttackFireWeaponState::update();
		}
		return STATE_CONTINUE;
	}
private:
	Bool doesNothing()
	{
		const char *old = GGC_LOGIC_ENV("GGC_RA3_TURRET_BUSY_ENTER_OLD");
		return !( old != nullptr && old[0] == '1' ) && ra3Busy10On( getMachineOwner() ) && ra3TurretFireStateOn( getMachineOwner() );
	}
};
EMPTY_DTOR(RA3TurretAIBusyFireState)

// GGC_RA3_TURRET_FIRE_STATE_OLD=1 (and Command & Conquer 3's games): Zero Hour's fire state, which fires itself and goes back to aim
static Bool ra3TurretFireStateOn( const Object *owner )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TURRET_FIRE_STATE_OLD");
	return !( old != nullptr && old[0] == '1' ) && Sage::isRedAlert3Family() && ra3TurretRules4( owner );
}

/// (7AD200 after 838150) what the turret's slot does once its state is 3 or 10: 759DF0 for its weapon at the turret's target. A shot tells the turret (+139)
static void ra3TurretSlotAsks( RA3TurretAI *turret, Object *obj )
{
	WeaponSlotType slot = PRIMARY_WEAPON;
	const Weapon *weapon = obj->getCurrentWeapon( &slot );
	Object *target = nullptr;
	Coord3D place;
	const TurretTargetType kind = turret->friend_getTurretTarget( target, place );
	if (weapon == nullptr || kind == TARGET_NONE || !turret->isWeaponSlotOkToFire( slot ))
		return;
	const UnsignedInt before = weapon->getLastShotFrame();
	RA3FireRound::fireNow( obj, kind == TARGET_OBJECT ? target : nullptr, kind == TARGET_OBJECT ? nullptr : &place );
	weapon = obj->getCurrentWeapon();
	if (weapon != nullptr && weapon->getLastShotFrame() != before)
		turret->notifyFired();
}

//----------------------------------------------------------------------------------------------------------
/** 3 TurretAIFireWeaponState (vtable C50B70, E1: enter 8805C0, update 833AA0, exit 5B8550; its rows 2 / 2 and no condition). The update: no target any more,
	done; else the turret follows it (831410, as 2 does), and one it is not on is a failure: either way to 2. The target's own upkeep (837E90, 8317C0: a
	target it may no longer attack is none) is asked here, as 2 asks it. The shot is its slot's, in the same update: entered or still on its target */
class RA3TurretAIFireState : public RA3TurretState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3TurretAIFireState, "RA3TurretAIFireState")
public:
	RA3TurretAIFireState( RA3TurretStateMachine *machine ) : RA3TurretState( machine, "RA3TurretAIFireState" ) { }
	virtual StateReturnType onEnter() override
	{
		ra3TurretSlotAsks( getTurretAI(), getMachineOwner() );
		return STATE_CONTINUE;
	}
	virtual StateReturnType update() override
	{
		RA3TurretAI *turret = getTurretAI();
		Object *obj = getMachineOwner();
		Object *target = nullptr;
		Coord3D place;
		const TurretTargetType kind = turret->friend_getTurretTarget( target, place );
		if (kind == TARGET_NONE)
			return STATE_SUCCESS;
		if (kind == TARGET_OBJECT)
		{
			if (!ra3TurretKeeps( turret, obj, obj->getAI(), target, turret->friend_isAnyWeaponInRangeOf( target ) ))
				return STATE_SUCCESS;
			place = ra3TurretAimPlace( obj, target );
		}
		if (!ra3TurretFollows( turret, obj, target, place, kind == TARGET_POSITION ))
			return STATE_FAILURE;
		ra3TurretSlotAsks( turret, obj );
		return STATE_CONTINUE;
	}
	virtual void onExit( StateExitType status ) override { }
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override { XferVersion cv = 1; XferVersion v = cv; xfer->xferVersion( &v, cv ); }
	virtual void loadPostProcess() override { }
};
EMPTY_DTOR(RA3TurretAIFireState)

RA3TurretStateMachine::RA3TurretStateMachine( RA3TurretAI* tai, Object *obj, AsciiString name ) : m_turretAI(tai), SageStateMachine( obj, name )
{
	static const StateConditionInfo fireConditions[] =
	{
		StateConditionInfo(sageOutOfWeaponRangeObject, TURRETAI_AIM, nullptr),
		StateConditionInfo(nullptr, INVALID_STATE_ID, nullptr)
	};

	// (rules 4, r26 D S-6) the busy family's condition rows (false outside it: RA3TurretAI::isRA3Busy)
	static const StateConditionInfo busyToRecenter[] =
	{
		StateConditionInfo(ra3TurretBusyCond, TURRETAI_BUSY_RECENTER, nullptr),
		StateConditionInfo(nullptr, INVALID_STATE_ID, nullptr)
	};
	static const StateConditionInfo busyToRecenterAim[] =
	{
		StateConditionInfo(ra3TurretBusyCond, TURRETAI_BUSY_RECENTER_AIM, nullptr),
		StateConditionInfo(nullptr, INVALID_STATE_ID, nullptr)
	};
	static const StateConditionInfo busyEnds[] =
	{
		StateConditionInfo(ra3TurretNotBusyCond, TURRETAI_IDLE, nullptr),
		StateConditionInfo(nullptr, INVALID_STATE_ID, nullptr)
	};
	static const StateConditionInfo busyWaits[] =
	{
		StateConditionInfo(ra3TurretNotBusyCond, TURRETAI_IDLE, nullptr),
		StateConditionInfo(ra3TurretTargetCond, TURRETAI_BUSY_RECENTER_AIM, nullptr),
		StateConditionInfo(nullptr, INVALID_STATE_ID, nullptr)
	};
	static const StateConditionInfo busyFires[] =
	{
		StateConditionInfo(ra3TurretNotBusyCond, TURRETAI_IDLE, nullptr),
		StateConditionInfo(ra3BusyFireOutOfRange, TURRETAI_BUSY_AIM, nullptr),
		StateConditionInfo(nullptr, INVALID_STATE_ID, nullptr)
	};

	// order matters: first state is the default state.
	defineState( TURRETAI_IDLE,					newInstance(RA3TurretAIIdleState)( this ), TURRETAI_IDLE, TURRETAI_IDLESCAN, busyToRecenter );
	defineState( TURRETAI_IDLESCAN,			newInstance(RA3TurretAIIdleScanState)( this ), TURRETAI_HOLD, TURRETAI_HOLD, busyToRecenter );
	defineState( TURRETAI_AIM,					newInstance(RA3TurretAIAimTurretState)( this ), TURRETAI_FIRE, TURRETAI_HOLD, busyToRecenterAim );
	if (ra3TurretFireStateOn( obj ))
		defineState( TURRETAI_FIRE, newInstance(RA3TurretAIFireState)( this ), TURRETAI_AIM, TURRETAI_AIM );
	else
		defineState( TURRETAI_FIRE,					newInstance(SageAIAttackFireWeaponState)( this, tai ), TURRETAI_AIM, TURRETAI_AIM, fireConditions );
	defineState( TURRETAI_RECENTER,			newInstance(RA3TurretAIRecenterTurretState)( this ), TURRETAI_IDLE, TURRETAI_IDLE );
	defineState( TURRETAI_HOLD,					newInstance(RA3TurretAIHoldTurretState)( this ), TURRETAI_RECENTER, TURRETAI_RECENTER, busyToRecenter );
	defineState( TURRETAI_BUSY_RECENTER,		newInstance(RA3TurretAIRecenterTurretState)( this ), TURRETAI_BUSY, TURRETAI_BUSY, busyEnds );
	defineState( TURRETAI_BUSY,					newInstance(RA3TurretAIBusyState)( this ), TURRETAI_IDLE, TURRETAI_BUSY_AIM, busyWaits );
	defineState( TURRETAI_BUSY_RECENTER_AIM,	newInstance(RA3TurretAIRecenterTurretState)( this, FALSE ), TURRETAI_BUSY_AIM, TURRETAI_BUSY_AIM, busyEnds );
	defineState( TURRETAI_BUSY_AIM,			newInstance(RA3TurretAIAimTurretState)( this, TRUE ), TURRETAI_BUSY_FIRE, TURRETAI_BUSY, busyEnds );
	defineState( TURRETAI_BUSY_FIRE,			newInstance(RA3TurretAIBusyFireState)( this, tai ), TURRETAI_BUSY_AIM, TURRETAI_BUSY_AIM, busyFires );
}

//----------------------------------------------------------------------------------------------------------
RA3TurretStateMachine::~RA3TurretStateMachine()
{
}

//----------------------------------------------------------------------------------------------------------
// (7F3070, E1)
void RA3TurretStateMachine::clear()
{
	SageStateMachine::clear();
	wakeTurret();
}

//----------------------------------------------------------------------------------------------------------
void RA3TurretStateMachine::wakeTurret()
{
	if (m_turretAI != nullptr)
		m_turretAI->friend_notifyStateMachineChanged();
}

//----------------------------------------------------------------------------------------------------------
// (7F30A0, E1) 6149D0, then the turret runs again this frame
StateReturnType RA3TurretStateMachine::resetToDefaultState()
{
	const StateReturnType entered = SageStateMachine::resetToDefaultState();
	wakeTurret();
	return entered;
}

//----------------------------------------------------------------------------------------------------------
// (7F30D0, E1) the turret runs again this frame when its state is another one, not when the same is entered again
StateReturnType RA3TurretStateMachine::setState(StateID newStateID)
{
	const Bool another = getCurrentStateID() != newStateID;
	const StateReturnType entered = SageStateMachine::setState( newStateID );
	if (another)
		wakeTurret();
	return entered;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void RA3TurretStateMachine::crc( Xfer *xfer )
{
}

// ------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info:
	* 1: Initial version
	* 2: TheSuperHackers @bugfix bobtista 19/07/2026 Serialize the base StateMachine state.
	*    Without this the turret reverts to its default state on load.
	*/
// ------------------------------------------------------------------------------------------------
void RA3TurretStateMachine::xfer( Xfer *xfer )
{
	// version
#if RETAIL_COMPATIBLE_XFER_SAVE
	XferVersion currentVersion = 1;
#else
	XferVersion currentVersion = 2;
#endif
	if (xfer->getXferMode() != XFER_CRC)		// (Zero Hour reads none of Red Alert 3's saved games)
		currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	if (version >= 2)
	{
		StateMachine::xfer(xfer);
	}
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void RA3TurretStateMachine::loadPostProcess()
{
	StateMachine::loadPostProcess();
}

//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------

//----------------------------------------------------------------------------------------------------------
// (4AB6C0's defaults, E1; RecenterTime is no data of Red Alert 3's: 7EE3C0 holds 2 seconds)
RA3TurretAIData::RA3TurretAIData()
{
	// TURRET_DEFAULTS (4AB6C0, E1): what its data leave out is 0: no turn, no pitch, and an interval of 0 never scans. Before (=1): 0.01, 9999999
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_DEFAULTS_OLD" );
	const Bool none = !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
	m_turnRate = none ? 0.0f : RA3_DEFAULT_TURN_RATE;
	m_pitchRate = none ? 0.0f : RA3_DEFAULT_PITCH_RATE;
	m_minIdleScanInterval = m_maxIdleScanInterval = none ? 0 : 9999999;
	m_recenterTime = 2 * LOGICFRAMES_PER_SECOND;
}

//-------------------------------------------------------------------------------------------------
static void parseTWS(INI* ini, void * /*instance*/, void * store, const void* /*userData*/)
{
	UnsignedInt* tws = (UnsignedInt*)store;
	for (const char* token = ini->getNextToken(); token; token = ini->getNextTokenOrNull())
	{
		WeaponSlotType wslot = (WeaponSlotType)INI::scanIndexList(token, TheRA3WeaponSlotTypeNames);
		*tws |= (1 << wslot);
	}
}

//----------------------------------------------------------------------------------------------------------
/** OpenCNC (S3-2): "RA3MaxDeflection = <clockwise> <anticlockwise>" (degrees): how far it turns either way from its
	natural angle */
void RA3TurretAIData::parseRA3Deflection(INI* ini, void *instance, void * /*store*/, const void* /*userData*/)
{
	RA3TurretAIData* self = (RA3TurretAIData*)instance;
	self->m_ra3DeflectionCW = INI::scanReal(ini->getNextToken()) * PI / 180.0f;
	self->m_ra3DeflectionACW = INI::scanReal(ini->getNextToken()) * PI / 180.0f;
	self->m_ra3Deflects = TRUE;
}

//----------------------------------------------------------------------------------------------------------
void RA3TurretAIData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse dataFieldParse[] =
	{
		{ "TurretTurnRate",					INI::parseAngularVelocityReal,				nullptr, offsetof( RA3TurretAIData, m_turnRate ) },
		{ "TurretPitchRate",				INI::parseAngularVelocityReal,				nullptr, offsetof( RA3TurretAIData, m_pitchRate ) },
		{ "NaturalTurretAngle",			INI::parseAngleReal,									nullptr, offsetof( RA3TurretAIData, m_naturalTurretAngle ) },
		{ "NaturalTurretPitch",			INI::parseAngleReal,									nullptr, offsetof( RA3TurretAIData, m_naturalTurretPitch ) },
		{ "MinPhysicalPitch",				INI::parseAngleReal,									nullptr, offsetof( RA3TurretAIData, m_minPitch ) },
		{ "ControlledWeaponSlots",	parseTWS,															nullptr, offsetof( RA3TurretAIData, m_turretWeaponSlots ) },
		{ "AllowsPitch",						INI::parseBool,												nullptr, offsetof( RA3TurretAIData, m_isAllowsPitch ) },
		{ "MinIdleScanAngle",				INI::parseAngleReal,									nullptr, offsetof( RA3TurretAIData, m_minIdleScanAngle ) },
		{ "MaxIdleScanAngle",				INI::parseAngleReal,									nullptr, offsetof( RA3TurretAIData, m_maxIdleScanAngle ) },
		{ "MinIdleScanInterval",		INI::parseDurationUnsignedInt,				nullptr, offsetof( RA3TurretAIData, m_minIdleScanInterval ) },
		{ "MaxIdleScanInterval",		INI::parseDurationUnsignedInt,				nullptr, offsetof( RA3TurretAIData, m_maxIdleScanInterval ) },
		{ "RecenterTime",						INI::parseDurationUnsignedInt,				nullptr, offsetof( RA3TurretAIData, m_recenterTime ) },
		{ "InitiallyDisabled",			INI::parseBool,												nullptr, offsetof( RA3TurretAIData, m_initiallyDisabled ) },
		{ "FiresWhileTurning",			INI::parseBool,												nullptr, offsetof( RA3TurretAIData, m_firesWhileTurning ) },
		{ "RA3HaltJiggle",	INI::parseAngleReal,	nullptr, offsetof( RA3TurretAIData, m_ra3HaltJiggle ) },
		{ "RA3PitchHeight",	INI::parseReal,											nullptr, offsetof( RA3TurretAIData, m_ra3PitchHeight ) },
		{ "RA3IdleTurnRateModifier",	INI::parseReal,											nullptr, offsetof( RA3TurretAIData, m_ra3IdleTurnRate ) },
		{ "RA3MaxDeflection",				RA3TurretAIData::parseRA3Deflection,			nullptr, 0 },
		{ "RA3RecenterWhenOutOfTurnRange", INI::parseBool,									nullptr, offsetof( RA3TurretAIData, m_ra3RecenterOutOfRange ) },
		{ "RA3InvalidIdleScanStatus",	INI::parseAsciiStringVectorAppend,		nullptr, offsetof( RA3TurretAIData, m_ra3InvalidIdleScanStatus ) },
		{ "RA3HardpointWeapons",	INI::parseAsciiStringVectorAppend,		nullptr, offsetof( RA3TurretAIData, m_ra3HardpointWeapons ) },
		{ "RA3TurretWeapons",	INI::parseAsciiStringVectorAppend,		nullptr, offsetof( RA3TurretAIData, m_ra3TurretWeapons ) },	// OpenCNC (E245 12-13)
		{ "RA3BlindFireDistance",	INI::parseReal,										nullptr, offsetof( RA3TurretAIData, m_ra3BlindFireDistance ) },
		{ "RA3ParentTurret",	INI::parseUnsignedInt,	nullptr, offsetof( RA3TurretAIData, m_ra3ParentTurret ) },
		{ "RA3SlotTurret",	INI::parseUnsignedInt,	nullptr, offsetof( RA3TurretAIData, m_ra3SlotTurret ) },	// OpenCNC (E254 12-14, SLOT_TURRET_AIM)
		{ "RA3CanPickTargetsOutOfTurretAngle",	INI::parseBool,	nullptr, offsetof( RA3TurretAIData, m_ra3PickOutOfArc ) },	// OpenCNC (E254 12-14, TURRET_ARC_PICK)
		// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": the turret's own chooser, TurretAI.h)
		{ "RA3AcquireDynamicOutOfRange",	INI::parseBool,	nullptr, offsetof( RA3TurretAIData, m_ra3DynOutOfRange ) },
		{ "RA3TurretVisionMultiplier",	INI::parseReal,	nullptr, offsetof( RA3TurretAIData, m_ra3VisionMult ) },
		{ "RA3TurretIdleScanDelay",	INI::parseReal,	nullptr, offsetof( RA3TurretAIData, m_ra3ScanDelay ) },
		{ "RA3TurretReacquireDelay",	INI::parseReal,	nullptr, offsetof( RA3TurretAIData, m_ra3ReacquireDelay ) },
		{ "RA3TurretStartupDelay",	INI::parseReal,	nullptr, offsetof( RA3TurretAIData, m_ra3StartupDelay ) },
		{ "RA3TurretNoDynamicTargets",	INI::parseBool,	nullptr, offsetof( RA3TurretAIData, m_ra3NoDynamic ) },
		{ "RA3TurretTakesNotAutoAcquirable",	INI::parseBool,	nullptr, offsetof( RA3TurretAIData, m_ra3TakesNotAuto ) },
		{ "RA3ActiveWhenPerformingSpecialAbility",	INI::parseBool,	nullptr, offsetof( RA3TurretAIData, m_ra3ActiveInAbility ) },
		{ "RA3TurretCheckVisionRange",	INI::parseBool,	nullptr, offsetof( RA3TurretAIData, m_ra3CheckVisionRange ) },
		{ "RA3TurretTargetingCompare",	INI::parseQuotedAsciiString,	nullptr, offsetof( RA3TurretAIData, m_ra3CompareList ) },
		{ "RA3TurretVisionRule",	RA3TurretAIData::parseRA3TurretVisionRule,	nullptr, 0 },
		{ "RA3ForceRotateObjectToMaintainFiringArc",	INI::parseBool,	nullptr, offsetof( RA3TurretAIData, m_ra3ForceRotateHull ) },	// OpenCNC (Uprising RU1-13)
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);

}

//----------------------------------------------------------------------------------------------------------
void RA3TurretAIData::parseRA3TurretVisionRule(INI* ini, void *instance, void * /*store*/, const void* /*userData*/)
{
	RA3TurretAIData *self = static_cast<RA3TurretAIData *>(instance);
	const char *multTok = ini->getNextTokenOrNull();
	if (multTok == nullptr)
		return;
	RA3TurretVisionRule rule;
	rule.mult = (Real)atof(multTok);
	rule.filter.parse(ini);
	self->m_ra3VisionRules.push_back(rule);
}

//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------

//----------------------------------------------------------------------------------------------------------
RA3TurretAI::RA3TurretAI(Object* owner, const RA3TurretAIData* data, WhichTurretType tur) :
	TurretAI(owner, data, tur),
	m_data(data),
	m_turretStateMachine(nullptr),
	m_enableSweepUntil(0),
	m_victimInitialTeam(nullptr),
	m_sleepUntil(0),
	m_playRotSound(false),
	m_playPitchSound(false),
	m_positiveSweep(true),
	m_didFire(false),
	m_firesWhileTurning(data->m_firesWhileTurning),
	m_isForceAttacking(false),
	m_targetWasSetByIdleMood(false)
{
	m_continuousFireExpirationFrame = -1;	// (8353F0: +0x7C = -1)
	m_turretRotOrPitchSound = *(m_owner->getTemplate()->getPerUnitSound("TurretMoveLoop"));	// (7F2890: its owner's sound 35)
#ifdef RTS_DEBUG
	char smbuf[256];
	sprintf(smbuf, "TurretStateMachine for tur %08lx slot %d",this,tur);
	const char* smname = smbuf;
#else
	const char* smname = "TurretStateMachine";
#endif
	m_turretStateMachine = newInstance(RA3TurretStateMachine)(this, m_owner, smname);
	m_turretStateMachine->initDefaultState();
}

//----------------------------------------------------------------------------------------------------------
RA3TurretAI::~RA3TurretAI()
{
	stopRotOrPitchSound();

	deleteInstance(m_turretStateMachine);
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void RA3TurretAI::crc( Xfer *xfer )
{
}

// ------------------------------------------------------------------------------------------------
/** Xfer Method */
// ------------------------------------------------------------------------------------------------
void RA3TurretAI::xfer( Xfer *xfer )
{
  // version
  // OpenCNC (rules 4, E254 12-14, SLOT_TURRET_AIM) 3 = 2 and a slot turret's aim (m_ra3SlotAimFrame, m_ra3SlotAimTarget), written by a slot
  // turret only (made in a rules-4 game with it on): the others write 2, as before
  // OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets") 4 = 3 and the assigned target, its force flag, given up,
  // its own held, its own look's next frame: written in a rules-4 game by a turret with its chooser's data (the switches not looked
  // at: the format is the game's, not the switch's); the others 3 / 2, as before
  const Bool ra3V4 = RA3Pathfinder::ra3Rules4Game() && ( m_data->m_ra3DynOutOfRange || m_data->m_ra3ScanDelay >= 0.0f );
  const XferVersion currentVersion = ra3V4 ? 4 : ( isRA3SlotTurret() ? 3 : 2 );
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

/* These 4 are loaded on creation, and don't change. jba.
	const RA3TurretAIData*				m_data;
	WhichTurretType						m_whichTurret;
	Object*										m_owner;
	AudioEventRTS							m_turretRotOrPitchSound;		///< Sound of turret rotation
	*/
	xfer->xferSnapshot(m_turretStateMachine);

	xfer->xferReal(&m_angle);
	xfer->xferReal(&m_pitch);
	xfer->xferUnsignedInt(&m_enableSweepUntil);

	xfer->xferUser(&m_target, sizeof(m_target));
	xfer->xferUnsignedInt(&m_continuousFireExpirationFrame);
	Bool tmpBool;
#define UNPACK_AND_XFER(val) {tmpBool = val; xfer->xferBool(&tmpBool); val = tmpBool;}
	UNPACK_AND_XFER(m_playRotSound);
	UNPACK_AND_XFER(m_playPitchSound);
	UNPACK_AND_XFER(m_positiveSweep);
	UNPACK_AND_XFER(m_didFire);
	UNPACK_AND_XFER(m_enabled);
	UNPACK_AND_XFER(m_firesWhileTurning);
	UNPACK_AND_XFER(m_targetWasSetByIdleMood);
#undef UNPACK_AND_XFER

	if (version >= 2)
		xfer->xferUnsignedInt(&m_sleepUntil);
	if (version >= 3)	// (E254, SLOT_TURRET_AIM)
	{
		xfer->xferUnsignedInt(&m_ra3SlotAimFrame);
		xfer->xferObjectID(&m_ra3SlotAimTarget);
	}
	if (version >= 4)	// (E267 12-16)
	{
		xfer->xferObjectID(&m_ra3Assigned);
		xfer->xferBool(&m_ra3AssignedForce);
		xfer->xferBool(&m_ra3Dropped);
		xfer->xferBool(&m_ra3OwnHeld);
		xfer->xferUnsignedInt(&m_ra3ScanNext);
	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void RA3TurretAI::loadPostProcess()
{
	Object *victim = m_turretStateMachine->getGoalObject();
	if (victim) {
		m_victimInitialTeam = victim->getTeam();
	}
}

//----------------------------------------------------------------------------------------------------------
/** OpenCNC (S3-2): see NotifyWeaponFiredInterface::firesOnEntry */
Bool RA3TurretAI::firesOnEntry()
{
	const Bool fire = m_ra3FireOnEntry;
	m_ra3FireOnEntry = FALSE;
	return fire;
}

void RA3TurretAI::notePermitted()
{
	m_ra3PermitFrame = TheGameLogic->getFrame();
}

//----------------------------------------------------------------------------------------------------------
Bool RA3TurretAI::isRA3IdleScanBlocked() const
{
	for (const AsciiString &st : m_data->m_ra3InvalidIdleScanStatus)
		if (RA3WeaponStatuses::isOn(getOwner(), st.str()))
			return TRUE;
	return FALSE;
}

//----------------------------------------------------------------------------------------------------------
Bool RA3TurretAI::isRA3Busy() const
{
	return !m_data->m_ra3InvalidIdleScanStatus.empty() && ra3TurretBusyOn( getOwner() ) && isRA3IdleScanBlocked();
}

//----------------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E235 12-12, the third cycle's P2 TURRET_ARC_AIM: R50-58 / R50C-14; 7F2940, tu28.c E1; MaxDeflectionClockwise +0x44,
	MaxDeflectionAntiClockwise +0x48, NaturalTurretAngle +0x4C, E2) the target at bodyAngle (from the body's facing) is in its turn range:
	bodyAngle less its NaturalTurretAngle (STAND-IN: no parent turret's angle, 7F2940's +100: none in ours), folded to (-pi, pi] as
	7F2940 folds it (2 pi off while over pi, on while at most -pi), strictly between -MaxDeflectionClockwise and MaxDeflectionAntiClockwise.
	A turret without a MaxDeflection (S3-2's m_ra3Deflects: the default 180 / 180): TRUE (STAND-IN: the original's pi itself, a target
	exactly behind, is outside 180 / 180; not taken)
	(E254 12-14, comments only: R51-58 = R51E-81, 6FD230 Vec_angleFrom = acos of the clamped dot product, negative while the cross product is,
	6FD2F4 / 6FD31B, E2: our bodyAngle's PartitionManager::getRelativeAngle2D is the same algorithm; E235-D5's angle half the original's) */
Bool RA3TurretAI::ra3HierarchicalOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HIER_TURRET_OLD");
	return !( old != nullptr && old[0] == '1' );
}

/// (7BDEB0, 6F8CB0: when its target is in its slot's reach too, a turret makes its parent follow it, by +156, till the parent's next update. Not here: a
/// parent has the lower slot ID in all data, so it has been updated in that frame and +156 is cleared again unread)
Real RA3TurretAI::ra3ParentAngle() const
{
	Real angle = 0.0f;
	const RA3AIUpdateInterface *ai = m_data->m_ra3ParentTurret != 0 ? RA3AIUpdateInterface::of( m_owner ) : nullptr;
	if (ai != nullptr)
		ai->ra3GetTurretRotAndPitchBySlotId( (Int)m_data->m_ra3ParentTurret, &angle, nullptr );
	return angle;
}

Bool RA3TurretAI::isRA3InArc(Real bodyAngle) const
{
	bodyAngle -= ra3ParentAngle();		// (7F2940: the arc's middle is its natural angle and its parent's)
	// TURRET_BEHIND: one without a MaxDeflection has 180 and 180, and either end is outside: what is right behind it. Before (=1): inside
	const char *behindOld = GGC_LOGIC_ENV( "GGC_RA3_TURRET_BEHIND_OLD" );
	if (!m_data->m_ra3Deflects && ( !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || ( behindOld != nullptr && behindOld[0] == '1' ) ))
		return TRUE;
	const Real pi = 3.1415927f, twoPi = 6.2831855f;
	Real a = bodyAngle - getNaturalTurretAngle();
	while (a > pi)
		a -= twoPi;
	while (a <= -pi)
		a += twoPi;
	if (!m_data->m_ra3Deflects)
		return a < pi;
	return a > -m_data->m_ra3DeflectionCW && m_data->m_ra3DeflectionACW > a;
}

Bool RA3TurretAI::ra3HasTurretTargetObject()
{
	const Object *goal = m_turretStateMachine->getGoalObject();
	// (E254, SLOT_TURRET_AIM) a slot turret's: a weapon in its slot (ra3TakesTarget; another turret: the current weapon on it, as before)
	return m_target == TARGET_OBJECT && goal != nullptr && !goal->isEffectivelyDead() && ra3TakesTarget();
}

//----------------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E254 12-14, the fourth cycle's no. 4 SLOT_TURRET_AIM: R51-29 = R51C-29-1..5, r51_result_C 1-4 item 1; the original's
	every WeaponSlotTurret has its own RA3TurretAI (its slot's vt+0x3C record, 80DE60 its turn in its arc), E1 + E2) TurretAI.h */
Bool RA3TurretAI::ra3SlotTurretsOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SLOT_TURRET_AIM_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

//----------------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E254 12-14, SLOT_TURRET_AIM: 717480 gives every slot the target, not looking at its arc, R51C-29-2, E1 + E2) a slot
	turret takes an object target while a slot of its Red Alert 3 slot holds a weapon (the Riptide's torpedoes on the water only: on land
	its weapon set has none there); another turret while the current weapon is on it (Generals') */
Bool RA3TurretAI::ra3TakesTarget() const
{
	if (ra3HasNoWeapon())
		return TRUE;		// (831880 asks for none)
	if (!isRA3SlotTurret())
		return isOwnersCurWeaponOnTurret() || ( ra3AnyWeaponOn() && ra3OwnWeapon( nullptr ) != nullptr );
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		if (RA3WeaponSet::of(m_owner).getRA3SlotIdOf((WeaponSlotType)i) == (Int)m_data->m_ra3SlotTurret && m_owner->getWeaponInWeaponSlot((WeaponSlotType)i) != nullptr)
			return TRUE;
	return FALSE;
}

//----------------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E254 12-14, SLOT_TURRET_AIM: 835540, the turret machine in 3 or 10 and its target this one, 835540-835589, E2) a slot
	turret aimed at victim at its last update. STAND-IN: the original's turret AI runs before its slot's request in the same frame (SM-15:
	7AD3C0 -> 838150, then 7AD200); ours after the weapon set's shots (AIUpdateInterface's fire round): this frame's or the frame before's
	aim (the first shot a frame later than the original's at most) */
Bool RA3TurretAI::ra3SlotAimedAt(const Object *victim) const
{
	return victim != nullptr && m_ra3SlotAimTarget != INVALID_ID && m_ra3SlotAimTarget == victim->getID() &&
		m_ra3SlotAimFrame + 1 >= TheGameLogic->getFrame();
}

Bool RA3TurretAI::ra3SlotAimedAtPos(const Coord3D *pos) const
{
	if (pos == nullptr || m_target != TARGET_POSITION || m_ra3SlotAimTarget != INVALID_ID ||
	    m_ra3SlotAimFrame + 1 < TheGameLogic->getFrame())
		return FALSE;
	const Coord3D *gp = m_turretStateMachine ? m_turretStateMachine->getGoalPosition() : nullptr;
	if (gp == nullptr)
		return FALSE;
	const Real dx = gp->x - pos->x, dy = gp->y - pos->y;
	return dx * dx + dy * dy <= 4.0f;
}

//----------------------------------------------------------------------------------------------------------
/// TURRET_BEGINS (833580, E1): it asks each update, not only once for a target just given, and of its weapon. GGC_RA3_TURRET_BEGINS_OLD=1: once,
/// whatever the weapon
static Bool beginsWhenItMay()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_BEGINS_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}

//----------------------------------------------------------------------------------------------------------
Bool RA3TurretAI::ra3SlotKeeps( const Object *target ) const
{
	const Object *owner = getOwner();
	const AIUpdateInterface *ai = owner->getAI();
	if (target == nullptr || ai == nullptr || !owner->isAbleToAttack())
		return FALSE;
	// (833580, 833900: only that there is one; 837E90, E1: its record lets go of it) as ra3TurretKeeps. GGC_RA3_SLOT_TARGET_OLD=1: asked here again
	if (RA3AIUpdateInterface::ra3WeaponRecordOn() && !Sage::tiberiumGame() && RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_SLOT_TARGET_OLD" ) ))
	{
		const RA3TargetRecord *record = ra3TargetRecord();
		if (const Object *fought = record != nullptr ? record->current() : nullptr)
			return fought == target && ra3TakesTarget();
	}
	if (target->getTeam() != m_victimInitialTeam || !ra3TakesTarget())
		return FALSE;
	const Bool forced = isForceAttacking() || RA3WeaponSet::ra3IsTargetForceAttacked( owner, target );
	const CanAttackResult can = owner->getAbleToAttackSpecificObject( forced ? ATTACK_CONTINUED_TARGET_FORCED : ATTACK_CONTINUED_TARGET, target,
		forced ? CMD_FROM_PLAYER : ai->getLastCommandSource() );
	return can == ATTACKRESULT_POSSIBLE || can == ATTACKRESULT_POSSIBLE_AFTER_MOVING;
}

//----------------------------------------------------------------------------------------------------------
/** 833580 (E1), the condition of its states 0, 1, 4 and 5 for 2: it has an object for a target and the weapon its slot has in use can do something
	to it. (Ours too: the target still stands, as its aiming asks) */
Bool RA3TurretAI::ra3MayBeginToAim()
{
	Object *target = m_turretStateMachine->getGoalObject();
	if (target == nullptr || !ra3HasTurretTargetObject())
		return FALSE;
	const RA3Weapon *weapon = isRA3SlotTurret() || ra3AnyWeaponOn() ? ra3OwnWeapon( target ) : RA3Weapon::of( m_owner->getCurrentWeapon() );
	if (weapon == nullptr || !RA3WeaponSet::ra3CanHit( weapon, m_owner, target ))
		return FALSE;
	return isRA3SlotTurret() ? ra3SlotKeeps( target ) :
		m_owner->getAI() != nullptr && ra3TurretKeeps( this, m_owner, m_owner->getAI(), target, friend_isAnyWeaponInRangeOf( target ) );
}

//----------------------------------------------------------------------------------------------------------
/// (8335E0's row 7, E1) the same question there as when it is not busy: a target its weapon can do nothing to leaves it waiting.
/// GGC_RA3_TURRET_BUSY_BEGINS_OLD=1: any target object that lives
Bool RA3TurretAI::ra3BusyMayAim()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_BUSY_BEGINS_OLD" );
	if (ra3HasNoWeapon() || !beginsWhenItMay() || ( old != nullptr && old[0] == '1' ))
		return ra3HasTurretTargetObject();
	return ra3MayBeginToAim();
}

//----------------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E254 12-14, SLOT_TURRET_AIM: 8338C0 -> 831410, aimed when turned to the target and its base position inside the arc,
	R51E-86, E1; 80DE60 the turn kept inside NaturalTurretAngle +- MaxDeflection, R51C-29-4, E1) a slot turret's AIM (RA3TurretAIAimTurretState):
	the target gone, not attackable or of another team now: a failure (HOLD), as the first turret's; else it turns at its full rate (and
	pitches) at the target (a bridge: its nearer attack point) and is aimed when both are there (friend_turnTowardsAngle's arc: never out of
	it, R51E-86's equivalent). It never succeeds: its slot's weapons fire from the weapon set (WeaponSet::fireIndependentWeapons, and
	weaponSetFireNow for the current one), not from a FIRE state. STAND-IN: no sweep, no blind fire
	(none of them the data's for a later turret slot); the pitch straight at the target's position (no GroundUnitPitch: none in the data) */
StateReturnType RA3TurretAI::ra3SlotAimUpdate()
{
	Object *obj = getOwner();
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	Object *enemy = nullptr;
	Coord3D at;
	const TurretTargetType tt = friend_getTurretTarget(enemy, at);
	if (tt == TARGET_NONE || ai == nullptr)
	{
		m_ra3SlotAimTarget = INVALID_ID;
		return STATE_FAILURE;
	}
	if (tt == TARGET_OBJECT)
	{
		if (!ra3SlotKeeps(enemy))
		{
			m_ra3SlotAimTarget = INVALID_ID;
			return STATE_FAILURE;
		}
		at = *enemy->getPosition();
		if (ra3BridgeApart( enemy ))
		{
			TBridgeAttackInfo info;
			TheTerrainLogic->getBridgeAttackPoints(enemy, &info);
			at = ThePartitionManager->getDistanceSquared(obj, &info.attackPoint1, FROM_BOUNDINGSPHERE_3D) >
				ThePartitionManager->getDistanceSquared(obj, &info.attackPoint2, FROM_BOUNDINGSPHERE_3D) ? info.attackPoint2 : info.attackPoint1;
		}
	}
	const Real bearing = ThePartitionManager->getRelativeAngle2D(obj, &at);
	const Weapon *weapon = enemy != nullptr ? RA3WeaponSet::of(m_owner).ra3WeaponInUseOf((Int)m_data->m_ra3SlotTurret, m_owner, enemy) : nullptr;
	const Coord3D point = ra3TurretAimPoint(enemy, weapon, at);
	Bool turned = friend_turnTowardsAngle(ThePartitionManager->getRelativeAngle2D(obj, &point), 1.0f, 0.035f);
	if (turned && ra3TurretAlignedOn())
		turned = isRA3InArc(bearing);	// (831410 -> 7F2940)
	Bool pitched = TRUE;
	if (isAllowsPitch())
		pitched = friend_turnTowardsPitch(ra3AimPitch(point), 1.0f);
	if (turned && pitched && enemy != nullptr)
	{
		m_ra3SlotAimFrame = TheGameLogic->getFrame();
		m_ra3SlotAimTarget = enemy->getID();
	}
	else if (turned && pitched && tt == TARGET_POSITION &&
	         (RA3TurretAI::ra3SlotTurretsOn() ||
	          (!(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
	           !(GGC_LOGIC_ENV("GGC_RAU_GUNSHIP_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_GUNSHIP_FSM_OLD")[0] == '1'))))
	{
		m_ra3SlotAimFrame = TheGameLogic->getFrame();
		m_ra3SlotAimTarget = INVALID_ID;
	}
	else
		m_ra3SlotAimTarget = INVALID_ID;
	return STATE_CONTINUE;
}

//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets"; r52_result_TB / -A)
// (GGC_LOGIC_ENV takes the name as a literal: one function each)
Bool RA3TurretAI::ra3DropOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_SLOT_TURRET_DROP_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
Bool RA3TurretAI::ra3ScanOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_SLOT_TURRET_SCAN_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
Bool RA3TurretAI::ra3ShortWayOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_SHORT_WAY_OLD" );
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
/// (E267) GGC_RA3_SLOT_TURRET_LOG=1 (E254's): [slotturret] lines (prints only)
static Bool ra3E267Log()
{
	static const Bool on = getenv( "GGC_RA3_SLOT_TURRET_LOG" ) != nullptr && getenv( "GGC_RA3_SLOT_TURRET_LOG" )[0] == '1';
	return on;
}
/// (E267, SCAN) its own look's candidates: inside this turret's arc (80E250; a turret with a MaxDeflection and no
/// CanPickTargetsOutOfTurretAngle)
class PartitionFilterRA3OwnTurretArc : public PartitionFilter
{
public:
	PartitionFilterRA3OwnTurretArc( const RA3TurretAI *turret ) : m_turret( turret ) { }
	virtual Bool allow( Object *other ) override
	{
		return !m_turret->ra3PicksInArc() ||
			m_turret->isRA3InArc( ThePartitionManager->getRelativeAngle2D( m_turret->getOwner(), other->getPosition() ) );
	}
#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterRA3OwnTurretArc"; }
#endif
private:
	const RA3TurretAI *m_turret;
};

//----------------------------------------------------------------------------------------------------------
/// 7FE210 (E1), of the one it is given: what its unit sees times the record's multiple, and its arc; how far its weapons reach is not asked.
/// GGC_RA3_TURRET_GIVEN_REACH_OLD=1, and without a target record: ra3AssignedInReach
Bool RA3TurretAI::ra3GivenInReach(const Object *victim)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TURRET_GIVEN_REACH_OLD");
	const RA3TargetRecord *chooser = RA3TargetRecord::on() && !(old != nullptr && old[0] == '1') ? ra3TargetRecord() : nullptr;
	return chooser != nullptr ? chooser->inReach(victim) : ra3AssignedInReach(victim);
}

/// as before the target record (GGC_RA3_CHOOSER_OLD=1, or a unit without one): the same circle and arc, and for a forced attack as far as its
/// longest weapon
Bool RA3TurretAI::ra3AssignedInReach(const Object *victim) const
{
	const Object *owner = getOwner();
	if (owner == nullptr || victim == nullptr)
		return FALSE;
	const char *aiFsmOld = GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD");
	const Bool rulesNew = !(aiFsmOld != nullptr && aiFsmOld[0] == '1');
	Real mult = m_data->m_ra3VisionMult > 1.0f ? m_data->m_ra3VisionMult : 1.0f;
	if (rulesNew && !m_data->m_ra3VisionRules.empty())
	{
		mult = 1.0f;
		for (const RA3TurretAIData::RA3TurretVisionRule &r : m_data->m_ra3VisionRules)
		{
			if (!r.filter.isSet() || r.filter.matches(victim, owner))
			{
				mult = r.mult;
				break;
			}
		}
	}
	Real baseReach = owner->getVisionRange() * mult;
	const char *multiPosOld = GGC_LOGIC_ENV("GGC_RA3_MULTI_TURRET_POS_OLD");
	if (!(multiPosOld != nullptr && multiPosOld[0] == '1') &&
	    (m_ra3AssignedForce || RA3WeaponSet::ra3IsTargetForceAttacked(owner, victim)))
	{
		for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
			if (ra3OwnsSlot((WeaponSlotType)i))
				if (const Weapon *w = owner->getWeaponInWeaponSlot((WeaponSlotType)i))
					if (w->getAttackRange(owner) > baseReach)
						baseReach = w->getAttackRange(owner);
	}
	const Real reach = baseReach + owner->getGeometryInfo().getBoundingCircleRadius()
		+ victim->getGeometryInfo().getBoundingCircleRadius();
	const Real dx = victim->getPosition()->x - owner->getPosition()->x, dy = victim->getPosition()->y - owner->getPosition()->y;
	if (dx * dx + dy * dy > reach * reach)
		return FALSE;
	return isRA3InArc( ThePartitionManager->getRelativeAngle2D( owner, victim->getPosition() ) );
}

Bool RA3TurretAI::ra3HoldsTarget() const
{
	if (m_target == TARGET_OBJECT)
	{
		const Object *goal = m_turretStateMachine->getGoalObject();
		return goal != nullptr && !goal->isEffectivelyDead();
	}
	const char *multiPosOld = GGC_LOGIC_ENV("GGC_RA3_MULTI_TURRET_POS_OLD");
	if (m_target == TARGET_POSITION && !(multiPosOld != nullptr && multiPosOld[0] == '1') && m_owner != nullptr)
	{
		const Coord3D *gp = m_turretStateMachine ? m_turretStateMachine->getGoalPosition() : nullptr;
		if (gp != nullptr)
			return isRA3InArc(ThePartitionManager->getRelativeAngle2D(m_owner, gp));
	}
	return FALSE;
}

Object *RA3TurretAI::ra3OwnTarget() const
{
	Object *goal = ( m_target == TARGET_OBJECT && m_ra3OwnHeld ) ? m_turretStateMachine->getGoalObject() : nullptr;
	return ( goal != nullptr && !goal->isEffectivelyDead() ) ? goal : nullptr;
}

Bool RA3TurretAI::ra3OwnsSlot(WeaponSlotType wslot) const
{
	if (isRA3SlotTurret())
		return RA3WeaponSet::of(m_owner).getRA3SlotIdOf( wslot ) == (Int)m_data->m_ra3SlotTurret;
	return isWeaponSlotOnTurret( wslot );
}

Bool RA3TurretAI::ra3AbilityActiveOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TURRET_ABILITY_ACTIVE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool RA3TurretAI::ra3AllowsFireInAbility() const
{
	if (!ra3AbilityActiveOn() || m_owner == nullptr)
		return TRUE;
	// (6FB7A0, E1) the status 73 alone. ABILITY_STATUS before (=1): IS_USING_ABILITY as well
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ABILITY_STATUS_OLD");
	const Bool usingToo = Sage::tiberiumGame() || ( old != nullptr && old[0] == '1' );
	if (!RA3WeaponStatuses::isOn( m_owner, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING" ) &&
		!( usingToo && m_owner->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) ))
		return TRUE;
	return m_data->m_ra3ActiveInAbility;
}

//----------------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets")
/// 1 DROP (835610, R52TB-2 / R52A-44, E1 + E2 + E3 t52b): each frame the AI's assigned target is the turret's unless its chooser has
///   CanAcquireDynamicIfAssignedOutOfRange and the target fails 7FE210 (ra3AssignedInReach): then none (+0xA0 = 1, "its own"), the
///   turret goes Hold -> Recenter -> Idle -> IdleScan (its draws as any idle turret's) and may look for itself (2); back in reach:
///   the assigned one again, the next update. Asked each frame while it has an assigned target (the turret wakes for it).
/// 2 SCAN (R52A-22 / -23, R52TB-4, E1 + E2 + E3): its own look every trunc(15 x IdleScanDelay) + 1 frames of the original's 15 a
///   second, the first at the owner's ID mod that; a slot turret whenever it holds no assigned target (the unit attacking, moving or
///   idle), the first turret only while its assigned target is given up (idle, its look is RA3TurretAIIdleState's, as before); not
///   while the owner has SPECIALABILITY_ACTIVE (status 73) unless ActiveWhenPerformingSpecialAbility (6FB7A0). What it holds of its
///   own is kept while alive, in its arc and in a weapon's range, looked at when the look is due (R52TB-2's "replaced at the rescan").
/// STAND-INS: the look is the unit's (AIUpdateInterface::getNextMoodTarget, not by the AI: no timer of the unit's, no stance) within
/// this turret's longest weapon range and its arc (836A80 per turret not rebuilt; ReacquireDelay / StartupDelay not used); the
/// timer's phase counts from the turret's first step that needs it, not from the object's first update, and stands still while not
/// needed (the first turret); IS_USING_ABILITY stops the look whatever ActiveWhenPerformingSpecialAbility (getNextMoodTarget's
/// own test: the Aircraft Carrier's turret, the data's one true)
UnsignedInt RA3TurretAI::ra3TargetStep(UnsignedInt now)
{
	Object *owner = getOwner();
	if (owner == nullptr || owner->isEffectivelyDead() || !m_enabled || !RA3Pathfinder::ra3Rules4Game())
		return 0;
	if (RA3TargetRecord::on())
	{
		RA3TargetRecord *chooser = ra3TargetRecord();
		return chooser != nullptr ? ra3TargetRecordStep( *chooser, now ) : 0;
	}
	UnsignedInt wake = 0;
	const Bool drop = m_data->m_ra3DynOutOfRange && ra3DropOn();
	if (!drop)
		m_ra3Dropped = FALSE;
	else if (m_ra3Assigned != INVALID_ID)
	{
		Object *as = TheGameLogic->findObjectByID( m_ra3Assigned );
		if (as == nullptr || as->isEffectivelyDead())
		{
			m_ra3Assigned = INVALID_ID;
			m_ra3Dropped = FALSE;
		}
		else
		{
			const Bool in = ra3AssignedInReach( as );
			Object *goal = m_target == TARGET_OBJECT ? m_turretStateMachine->getGoalObject() : nullptr;
			if (in)
			{
				if ((goal != as || m_ra3OwnHeld) && ra3TakesTarget())
				{
					m_ra3OwnSet = TRUE;
					setTurretTargetObject( as, m_ra3AssignedForce );
					m_ra3OwnSet = FALSE;
					m_ra3OwnHeld = FALSE;
					if (ra3E267Log())
						fprintf( stderr, "[slotturret] f%u %u %s turret %d: its assigned target %u in reach again: taken (835610)\n", now,
							(unsigned)owner->getID(), owner->getTemplate()->getName().str(), (int)m_whichTurret, (unsigned)as->getID() );
				}
				m_ra3Dropped = FALSE;
			}
			else
			{
				if (goal == as && !m_ra3OwnHeld)
				{
					m_ra3OwnSet = TRUE;
					setTurretTargetObject( nullptr, FALSE );
					m_ra3OwnSet = FALSE;
					if (ra3E267Log())
						fprintf( stderr, "[slotturret] f%u %u %s turret %d: its assigned target %u out of reach (the circle or its arc): given up (835610)\n",
							now, (unsigned)owner->getID(), owner->getTemplate()->getName().str(), (int)m_whichTurret, (unsigned)as->getID() );
				}
				m_ra3Dropped = TRUE;
				// (the calibration, 12-16) asked again each frame only while given up: the frame it is in reach again counts. While
				// held in reach the turret keeps its own sleep (its leaving is seen at its next update: only here, with
				// GGC_RA3_CHOOSER_OLD=1; 835610, the target record's, asks each frame), or its shots' frames move with the sleep (the Kirov's fourth bomb, bomb_fall_t24)
				wake = now + 1;
			}
		}
	}

	if (m_data->m_ra3ScanDelay < 0.0f || !ra3ScanOn() || m_target == TARGET_POSITION)
		return wake;
	Object *goal = m_target == TARGET_OBJECT ? m_turretStateMachine->getGoalObject() : nullptr;
	if (goal != nullptr && goal->isEffectivelyDead())
		goal = nullptr;
	const Bool own = goal != nullptr && m_ra3OwnHeld;
	const RA3AIUpdateInterface *ownerAi = RA3AIUpdateInterface::of(owner);
	const Bool abilityActiveNew = ra3AbilityActiveOn();
	const Bool carrierMainIndependent = !isRA3SlotTurret() && abilityActiveNew && m_data->m_ra3ActiveInAbility &&
		ownerAi != nullptr && !ownerAi->ra3HullCanPickDynamicTargets();
	const Bool rauMainIndependent = !isRA3SlotTurret() && ownerAi != nullptr &&
		RA3AIUpdateInterface::rauMultiTurretOn( owner );
	if ((isRA3SlotTurret() || rauMainIndependent || carrierMainIndependent) ? ( goal != nullptr && !own ) : !m_ra3Dropped)
		return wake;
	AIUpdateInterface *ai = owner->getAIUpdateInterface();
	if (abilityActiveNew)
	{
		// OpenCNC (rules 4, Route 1 R1-2 TURRET_ABILITY_ACTIVE: 0x837E90 -> 0x7FE520 -> 0x6FB7A0, E1 + E2; closes E267-D5 & E267-D11):
		// 1) HOLD_FIRE (+159) bars the turret chooser unless owner has MODELCONDITION_ATTACK_MOVING (MC 153).
		// 2) 0x6FB7A0 bars while status 73 SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING is active unless ActiveWhenPerformingSpecialAbility.
		// 3) NO_ATTACK (bit 5) bars always; NO_AUTO_ACQUIRE (bit 25) bars only when *(this+36)==0 (!own).
		// 4) While barred, 0x837E90 clears own target and freezes the scan timer without consuming period.
		const Bool holdFireBarred = ai != nullptr && RA3AIUpdateInterface::fromAI(ai)->isHoldFireStance() &&
			!(owner->getDrawable() != nullptr && owner->getDrawable()->getModelConditionFlags().test( MODELCONDITION_ATTACK_MOVING ));
		const Bool abilityBarred = !m_data->m_ra3ActiveInAbility &&
			(RA3WeaponStatuses::isOn( owner, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING" ) ||
			 owner->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) ||
			 RA3WeaponStatuses::isOn( owner, "SPECIALABILITY_ACTIVE" ));
		const Bool statusBarred = owner->testStatus( OBJECT_STATUS_NO_ATTACK ) ||
			(!own && RA3WeaponStatuses::isOn( owner, "NO_AUTO_ACQUIRE" )) || !RA3Visibility::looksForTargets( owner );
		if (holdFireBarred || abilityBarred || statusBarred)
		{
			if (own)
			{
				m_ra3OwnSet = TRUE;
				setTurretTargetObject( nullptr, FALSE );
				m_ra3OwnSet = FALSE;
			}
			if (m_ra3ScanFrozenSince == ~0u)
				m_ra3ScanFrozenSince = now;
			return wake;
		}
		if (m_ra3ScanFrozenSince != ~0u)
		{
			if (m_ra3ScanNext != 0 && now > m_ra3ScanFrozenSince)
				m_ra3ScanNext += (now - m_ra3ScanFrozenSince);
			m_ra3ScanFrozenSince = ~0u;
		}
	}
	const UnsignedInt scale = LOGICFRAMES_PER_SECOND > 15 ? (UnsignedInt)( LOGICFRAMES_PER_SECOND / 15 ) : 1u;
	const UnsignedInt period15 = (UnsignedInt)( m_data->m_ra3ScanDelay * 15.0f ) + 1u;
	if (m_ra3ScanNext == 0)
		m_ra3ScanNext = now + ( (UnsignedInt)owner->getID() % period15 ) * scale;
	if (now >= m_ra3ScanNext)
	{
		m_ra3ScanNext = now + period15 * scale;
		Real range = 0.0f;
		for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		{
			const Weapon *w = owner->getWeaponInWeaponSlot( (WeaponSlotType)i );
			if (w != nullptr && ra3OwnsSlot( (WeaponSlotType)i ) && w->getAttackRange( owner ) > range)
				range = w->getAttackRange( owner );
		}
		auto reaches = [this, owner]( const Object *o )
		{
			for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
			{
				const Weapon *w = owner->getWeaponInWeaponSlot( (WeaponSlotType)i );
				if (w != nullptr && ra3OwnsSlot( (WeaponSlotType)i ) && w->isWithinAttackRange( owner, o ))
					return true;
			}
			return false;
		};
		const Bool barred = abilityActiveNew ? FALSE :
			( ( !m_data->m_ra3ActiveInAbility && RA3WeaponStatuses::isOn( owner, "SPECIALABILITY_ACTIVE" ) ) ||
			  ( ai != nullptr && RA3AIUpdateInterface::fromAI(ai)->isHoldFireStance() ) );
		const Bool keep = own && !barred && reaches( goal ) &&
			( !ra3PicksInArc() || isRA3InArc( ThePartitionManager->getRelativeAngle2D( owner, goal->getPosition() ) ) );
		if (own && !keep)
		{
			m_ra3OwnSet = TRUE;
			setTurretTargetObject( nullptr, FALSE );
			m_ra3OwnSet = FALSE;
		}
		if (!keep && !barred && ai != nullptr && range > 0.0f && ra3TakesTarget())
		{
			const char *aiFsmOld = GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD");
			const Bool rulesNew = !(aiFsmOld != nullptr && aiFsmOld[0] == '1');
			Real scanRange = range;
			if (rulesNew && m_data->m_ra3CheckVisionRange)
			{
				const Real vis = owner->getVisionRange() * (m_data->m_ra3VisionMult > 1.0f ? m_data->m_ra3VisionMult : 1.0f);
				if (vis > scanRange)
					scanRange = vis;
			}
			PartitionFilterRA3OwnTurretArc arc( this );
			if (RA3AIUpdateInterface *ra3ScanAi = RA3AIUpdateInterface::fromAI(ai))
				ra3ScanAi->ra3SetActiveTurretScan( this, (rulesNew || abilityActiveNew) && m_data->m_ra3ActiveInAbility, rulesNew ? m_data->m_ra3CompareList.str() : nullptr );
			Object *enemy = ai->getNextMoodTarget( FALSE, FALSE, scanRange, &arc );
			if (RA3AIUpdateInterface *ra3ScanAi = RA3AIUpdateInterface::fromAI(ai))
				ra3ScanAi->ra3SetActiveTurretScan( nullptr, FALSE, nullptr );
			if (enemy != nullptr && !enemy->isEffectivelyDead() && (reaches( enemy ) || (rulesNew && m_data->m_ra3CheckVisionRange)))
			{
				m_ra3OwnSet = TRUE;
				setTurretTargetObject( enemy, FALSE );
				m_ra3OwnSet = FALSE;
				if (!isRA3SlotTurret())
				{
					owner->chooseBestWeaponForTarget( enemy, PREFER_MOST_DAMAGE, CMD_FROM_AI );
					m_targetWasSetByIdleMood = true;
				}
				if (ra3E267Log())
					fprintf( stderr, "[slotturret] f%u %u %s turret %d: its own look takes %u %s (range %.1f)\n", now, (unsigned)owner->getID(),
						owner->getTemplate()->getName().str(), (int)m_whichTurret, (unsigned)enemy->getID(),
						enemy->getTemplate()->getName().str(), range );
			}
		}
	}
	if (wake == 0 || m_ra3ScanNext < wake)
		wake = m_ra3ScanNext > now ? m_ra3ScanNext : now + 1;
	return wake;
}
/** (80DE60, E1) there: it swings by ComeToHaltJiggle, back over the way it came, when it turned at less than its full rate (a scan, a
	recentring); at the full rate (it aims) not at all */
Bool RA3TurretAI::friend_turnTowardsAngle(Real desiredAngle, Real rateModifier, Real relThresh)
{
	if (ra3OnTurret())
		desiredAngle -= ra3ParentAngle();		// (80DE60: asked for from the hull, kept from the parent)
	return turnOwnAngle( desiredAngle, rateModifier, relThresh );
}

Bool RA3TurretAI::turnOwnAngle(Real desiredAngle, Real rateModifier, Real relThresh)
{
	const Bool wasThere = fabs( m_angle - normalizeAngle( desiredAngle ) ) <= relThresh;
	Bool leftwards = normalizeAngle( desiredAngle - m_angle ) < 0.0f;
	const Real before = m_angle;
	const Bool there = turnAngle( desiredAngle, rateModifier, relThresh );
	// (80DE60, E1) by the turn just made: at the end of its arc that is not the way to the angle asked for. GGC_RA3_TURRET_SWING_OLD=1: that one
	if (there && !Sage::tiberiumGame() && RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_TURRET_SWING_OLD" ) ))
		leftwards = normalizeAngle( m_angle - before ) < 0.0f;
	if (there)
	{
		const Real swing = rateModifier < 1.0f ? m_data->m_ra3HaltJiggle : 0.0f;
		m_ra3Jiggle = leftwards && !wasThere ? -swing : swing;
	}
	return there;
}

//----------------------------------------------------------------------------------------------------------
/// (80DE60, E1; from the hull) an arc of a full circle or more (one head of the Mecha King's: 55 and 555 degrees) does not end. Outside it: its middle with
/// RecenterWhenOutOfTurnRange, else an end by the angles' values, not the nearer one
static Real ra3GoalInArc( Real asked, Real middle, Real clockwise, Real anticlockwise, Bool recenters )
{
	if (clockwise + anticlockwise >= 6.2831855f)
		return asked;
	middle = normalizeAngle( middle );
	const Real from = normalizeAngle( middle - clockwise ), to = normalizeAngle( middle + anticlockwise );
	const Bool across = from > to;		// (it holds the half turn)
	if (across ? asked >= from || asked <= to : asked >= from && asked <= to)
		return asked;
	if (recenters)
		return middle;
	return across ? ( asked <= 0.0f ? to : from ) : ( asked < from ? from : to );
}

Bool RA3TurretAI::turnAngle(Real desiredAngle, Real rateModifier, Real relThresh)
{
	desiredAngle = normalizeAngle(desiredAngle);

	if (ra3TurretAlignedOn() && fabs(m_angle - desiredAngle) <= relThresh)	// (80DE60: there already)
		return TRUE;

	// OpenCNC (S3-2, Red Alert 3's MaxDeflection*): it turns only within its range about its natural angle, never through
	// the rest (the long way round when need be); a goal out of range: the nearest end, or its natural angle when it
	// recenters out of range (RecenterWhenOutOfTurnRange). Aligned only on the goal itself.
	// OpenCNC (rules 4, E267 12-16, TURRET_SHORT_WAY: R52TB-17, E3 t52b: the Athena's turret from -86 to 101 degrees went -110, -134,
	// -158, 178, 154, 130, 106, 101: behind, outside its arc; 80DE60 keeps only the goal angle in the arc) the comment above is the
	// HEAD's way (R51C-29-4's "the turn stays inside the arc": overturned); new: the goal as below, the turn the short way round the
	// circle from where it is. GGC_RA3_TURRET_SHORT_WAY_OLD=1: as before
	if (m_data->m_ra3Deflects)
	{
		const Real natural = getNaturalTurretAngle();
		const Real lo = -m_data->m_ra3DeflectionCW, hi = m_data->m_ra3DeflectionACW;
		Real cur = normalizeAngle(m_angle - natural);
		if (cur < lo) cur = lo;
		if (cur > hi) cur = hi;
		Real goal = normalizeAngle(desiredAngle - natural);
		// (80DE60, E1) the two make a full circle: it has no ends. GGC_RA3_TURRET_FULL_ARC_OLD=1: it has
		const char *fullOld = GGC_LOGIC_ENV("GGC_RA3_TURRET_FULL_ARC_OLD");
		const Bool allRound = hi - lo >= 6.2831855f && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( fullOld != nullptr && fullOld[0] == '1' );
		if (!allRound && (goal < lo || goal > hi))
		{
			if (m_data->m_ra3RecenterOutOfRange)
				goal = 0.0f;
			else
				goal = (goal < lo) ? lo : hi;
		}
		const char *arcEndOld = GGC_LOGIC_ENV("GGC_RA3_TURRET_ARC_END_OLD");
		const Bool arcEnd = !( arcEndOld != nullptr && arcEndOld[0] == '1' ) && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
		const Real asked = normalizeAngle(desiredAngle - natural);
		Real aim = goal == asked ? desiredAngle : normalizeAngle(natural + goal);	// (80DE60: the angle asked for, or the end of its arc)
		if (arcEnd)
		{
			const Real parent = ra3ParentAngle(), body = normalizeAngle(desiredAngle + parent);
			const Real to = ra3GoalInArc(body, natural + parent, m_data->m_ra3DeflectionCW, m_data->m_ra3DeflectionACW, m_data->m_ra3RecenterOutOfRange);
			aim = to == body ? desiredAngle : to == normalizeAngle(natural + parent) ? normalizeAngle(natural) : normalizeAngle(to - parent);
			goal = normalizeAngle(aim - natural);
		}
		const Real origAngle = m_angle;
		const Real turnRate = getTurnRate() * rateModifier;
		const Bool ra3Short = ra3ShortWayOn();	// (E267 12-16, TURRET_SHORT_WAY)
		if (ra3Short)
			cur = normalizeAngle(m_angle - natural);	// where it is, in the arc or passing outside it
		const Real diff = ra3Short ? normalizeAngle(goal - cur) : goal - cur;
		if (fabs(diff) < turnRate)
		{
			cur = goal;
			getOwner()->clearModelConditionState(MODELCONDITION_TURRET_ROTATE);
		}
		else
		{
			cur += diff > 0 ? turnRate : -turnRate;
			getOwner()->setModelConditionState(MODELCONDITION_TURRET_ROTATE);
			m_playRotSound = true;
		}
		m_angle = arcEnd && fabs(diff) < turnRate ? aim : normalizeAngle(natural + cur);
		if( m_angle != origAngle )
			getOwner()->reactToTurretChange( m_whichTurret, origAngle, m_pitch );
		return fabs(arcEnd ? m_angle - aim : normalizeAngle(m_angle - desiredAngle)) <= relThresh;
	}

	// rotate turret back to zero angle
	Real origAngle = getTurretAngle();
	Real actualAngle = origAngle;
	Real turnRate = getTurnRate() * rateModifier;
	Real angleDiff = normalizeAngle(desiredAngle - actualAngle);

	// Are we close enough to the desired angle to just snap there?
	if (fabs(angleDiff) < turnRate)
	{
		// we are centered
		actualAngle = desiredAngle;

		getOwner()->clearModelConditionState(MODELCONDITION_TURRET_ROTATE);
	}
	else
	{
		if (angleDiff > 0)
			actualAngle += turnRate;
		else
			actualAngle -= turnRate;

		getOwner()->setModelConditionState(MODELCONDITION_TURRET_ROTATE);
		m_playRotSound = true;
	}

	m_angle = normalizeAngle(actualAngle);

	if( m_angle != origAngle )
		getOwner()->reactToTurretChange( m_whichTurret, origAngle, m_pitch );

	Bool aligned = fabs(m_angle - desiredAngle) <= relThresh;

	return aligned;
}

//----------------------------------------------------------------------------------------------------------
// (7F2670, E1) a turret without AllowsPitch is always there; TURRET_ROTATE is the angle's alone
Bool RA3TurretAI::friend_turnTowardsPitch(Real desiredPitch, Real rateModifier)
{
	if (!isAllowsPitch())
		return TRUE;
	const Real goal = normalizeAngle( desiredPitch );
	Bool turning = FALSE;
	m_pitch = turnStep( m_pitch, goal, getPitchRate() * rateModifier, turning );
	if (turning)
		m_playPitchSound = TRUE;
	return m_pitch == goal;
}

//----------------------------------------------------------------------------------------------------------
Real RA3TurretAI::ra3AimPitch(const Coord3D &at) const
{
	Coord3D v;
	ThePartitionManager->getVectorTo(m_owner, &at, FROM_CENTER_3D, v);
	v.z -= m_owner->getGeometryInfo().getMaxHeightAbovePosition() * (ra3TurretPitchHeightOn() ? m_data->m_ra3PitchHeight : 0.5f);
	const Real pitch = v.length() > 0 ? ASin(v.z / v.length()) : 0.0f;
	return pitch < getMinPitch() ? getMinPitch() : pitch;
}

//----------------------------------------------------------------------------------------------------------
Bool RA3TurretAI::isWeaponSlotOkToFire(WeaponSlotType wslot) const
{
	return isWeaponSlotOnTurret(wslot);
}

//----------------------------------------------------------------------------------------------------------
/// a turn to that angle from its natural one, and level: both there
Bool RA3TurretAI::turnFromNatural( Real angle, Real rateModifier )
{
	const Bool turned = turnOwnAngle( getNaturalTurretAngle() + angle, rateModifier, 0.0f );		// (812F20, 812FD0: and its parent's, both ways)
	const Bool level = friend_turnTowardsPitch( getNaturalTurretPitch(), rateModifier );
	return turned && level;
}

//----------------------------------------------------------------------------------------------------------
void RA3TurretAI::notifyFired()
{
	m_didFire = true;
}

//----------------------------------------------------------------------------------------------------------
void RA3TurretAI::notifyNewVictimChosen(Object* victim)
{
	setTurretTargetObject(victim, FALSE);
}

//----------------------------------------------------------------------------------------------------------
Bool RA3TurretAI::isTryingToAimAtTarget(const Object* victim) const
{
	StateID sid = m_turretStateMachine->getCurrentStateID();

	Object* obj;
	Coord3D pos;
	return (sid == TURRETAI_AIM && friend_getTurretTarget(obj, pos) == TARGET_OBJECT && obj == victim);
}

//----------------------------------------------------------------------------------------------------------
Bool RA3TurretAI::ra3AnyWeaponOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TURRET_ANY_WEAPON_OLD");
	return RA3TargetRecord::on() && !( old != nullptr && old[0] == '1' );
}

Bool RA3TurretAI::ra3HoldsSlot(WeaponSlotType wslot) const
{
	const Weapon *w = m_owner->getWeaponInWeaponSlot(wslot);
	if (w == nullptr || !isWeaponSlotOnTurret(wslot))
		return FALSE;
	if (!m_data->m_ra3HardpointWeapons.empty() && ra3HardpointSplitOn(m_owner))
		for (const AsciiString &n : m_data->m_ra3HardpointWeapons)
			if (n == w->getName())
				return FALSE;
	return TRUE;
}

const RA3Weapon *RA3TurretAI::ra3OwnWeapon(const Object *victim) const
{
	const RA3WeaponSet &set = RA3WeaponSet::of(m_owner);
	if (isRA3SlotTurret())
		return set.ra3WeaponInUseOf((Int)m_data->m_ra3SlotTurret, m_owner, victim);
	if (isOwnersCurWeaponOnTurret())
		return RA3Weapon::of(m_owner->getCurrentWeapon());
	if (ra3AnyWeaponOn())
		for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
			if (ra3HoldsSlot((WeaponSlotType)i))
				return set.ra3WeaponInUseOf(set.getRA3SlotIdOf((WeaponSlotType)i), m_owner, victim);
	return nullptr;
}

//----------------------------------------------------------------------------------------------------------
Bool RA3TurretAI::isOwnersCurWeaponOnTurret() const
{
	WeaponSlotType wslot;
	Weapon* w = m_owner->getCurrentWeapon(&wslot);
	if (w == nullptr || !isWeaponSlotOnTurret(wslot))
		return false;
	// (OpenCNC rules 4, r26 D S-6) not a hardpoint slot's weapon (ra3HardpointSplitOn)
	if (!m_data->m_ra3HardpointWeapons.empty() && ra3HardpointSplitOn(m_owner))
		for (const AsciiString &n : m_data->m_ra3HardpointWeapons)
			if (n == w->getName())
				return false;
	return true;
}

//----------------------------------------------------------------------------------------------------------
Bool RA3TurretAI::isWeaponSlotOnTurret(WeaponSlotType wslot) const
{
	// OpenCNC (rules 4, E254 12-14, SLOT_TURRET_AIM) a slot turret is no engine slot's turret in the asks before (getWhichTurretForWeaponSlot /
	// ForCurWeapon: the launch place, the interleave, the aim; RA3AIUpdateInterface::ra3HasSlotTurretFor finds it), and a slot a slot turret
	// aims is not another turret's by RA3TurretWeapons (E245, by name: the Sickle's and the Shogun's later slots hold the first slot's weapon).
	// With it =1 no slot turret is made: as before
	if (isRA3SlotTurret())
		return FALSE;
	if (RA3AIUpdateInterface::rauMultiTurretOn(m_owner) && ra3SlotTurretAims(m_owner, wslot))
		return FALSE;
	if ((m_data->m_turretWeaponSlots & (1 << wslot)) == 0 && ra3SlotTurretAims(m_owner, wslot))
		return FALSE;
	// OpenCNC (rules 4, E245 12-13, TURRET_LATER_WEAPONS: ra3TurretLaterWeaponsOn) a slot not controlled that holds one of RA3TurretWeapons
	if (!m_data->m_ra3TurretWeapons.empty() && (m_data->m_turretWeaponSlots & (1 << wslot)) == 0 && ra3TurretLaterWeaponsOn())
		return ra3TurretLaterSlot(m_owner, m_data, wslot);
	return (m_data->m_turretWeaponSlots & (1 << wslot)) != 0;
}

//----------------------------------------------------------------------------------------------------------
TurretTargetType RA3TurretAI::friend_getTurretTarget( Object*& obj, Coord3D& pos, Bool clearDeadTargets ) const
{
	obj = nullptr;
	pos.zero();

	if (m_target == TARGET_OBJECT)
	{
		obj = m_turretStateMachine->getGoalObject();
		// clear it explicitly if null -- could be deceased but holding the
		// old (bogus) objectid internally
		if( clearDeadTargets )
		{
			if (obj == nullptr || obj->isEffectivelyDead())
			{
				m_turretStateMachine->setGoalObject(nullptr);
				m_target = TARGET_NONE;
				m_targetWasSetByIdleMood = false;
			}
		}
	}
	else if (m_target == TARGET_POSITION)
	{
		obj = nullptr;
		pos = *m_turretStateMachine->getGoalPosition();
	}

	return m_target;
}

//----------------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, round 25 D (a) change 2, E1: 838150 / 8335E0 / 6039A0; round 26 D S-4) an object target goes into AIM
// by the turret's own update only, after its state's update (833580: a target object, the weapon on this turret, able to
// hit it), so AIM's first update is the next one; a point target (setTurretTargetPosition) goes into AIM at once (838150
// 1632-1636 -> 7F27A0 10-41 -> 7F30D0 262-282; the original reads the point again at each turret update, ours sets it once
// as ordered: a small difference, noted). GGC_RA3_TURRET_AIM_LATENCY_OLD=1: at once for both, as before
// (E251 12-14: R51-07 = R51B-18 / -20, r51_result_B 3-2, E2: 6039A0 / 6016A0 / 609B20 (a new state's enter, not its update), 835540 (the
// turret in 3 or 10, its target the weapon's) and 838216 (the turret AI's frame gate) for the object; 7F27A0 / 7F30D0 for the point; E3:
// t50a r the Guardian 19904 -> 19906, c + 2) the object's c + 2 and the point's c + 1 are the original's: the object branch E2 + E3 now
static Bool ra3AimLatencyOn( Object *owner )
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_TURRET_AIM_LATENCY_OLD") && GGC_LOGIC_ENV("GGC_RA3_TURRET_AIM_LATENCY_OLD")[0] == '1';
	if ( old || !TheGlobalData->m_ra3Only || !ra3WeaponPermit( owner ) )
		return FALSE;
	// rules 4 only (as change 1's gate, Weapon::ra3PreFireRequestMatured): ra3WeaponPermit holds in rules 3 too (S3-2)
	return OpenCNCRules::has( OpenCNCRules::FEATURE_NEW_PHYSICS ) || OpenCNCRules::has( OpenCNCRules::FEATURE_RA3_STATE_MACHINE );
}

//----------------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, IDA round 26 D 26.6.1 (4), S-5: 833900 1333-1350, E1; BlindFireDistance = RA3TurretAIData +80, 4AB6C0
// 17480-17485, E1): AIM's update, before it turns: with BlindFireDistance set (only the Kirov's, 100: E2) and the aim point
// within it of the owner (XY), the weapon's request (+96) is there this update, aimed or not (so its PreFire need not
// wait the frame for a request new at alignment: Weapon::ra3PreFireRequestMatured). GGC_RA3_BLINDFIRE_OLD=1: not.
// (r27 D 27.4.1 / S-5b (a), E1 + E2) 833900's gate Bits_or128(owner) is 746380, Generals' Object::isAbleToAttack's twin
// (NO_ATTACK; a passenger its container does not let fire; UNDER_CONSTRUCTION, SOLD; then CAN_ATTACK or a weapon): ours
// isAbleToAttack. STAND-INS: 746380's passenger branch is Generals' (isPassengerAllowedToFire: the container's vt+172 & 2
// and vt+184(owner, target) not mapped further); its AIRCRAFT + SELECTABLE test of GameLogic +164 not ours; Generals'
// extra tests kept (SUBDUED, a portable structure's HACKED / EMP, all turreted weapons disabled). An object target has
// passed isAbleToAttack already in AIM's update; the gate tells only for a point. GGC_RA3_BLINDFIRE_GATE_OLD=1: true (the
// r26 stand-in)
static Bool ra3BlindFireOn( Object *owner )
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_BLINDFIRE_OLD") && GGC_LOGIC_ENV("GGC_RA3_BLINDFIRE_OLD")[0] == '1';
	if ( old || !TheGlobalData->m_ra3Only || !ra3WeaponPermit( owner ) )
		return FALSE;
	if ( !OpenCNCRules::has( OpenCNCRules::FEATURE_NEW_PHYSICS ) && !OpenCNCRules::has( OpenCNCRules::FEATURE_RA3_STATE_MACHINE ) )
		return FALSE;
	const Bool gateOld = GGC_LOGIC_ENV("GGC_RA3_BLINDFIRE_GATE_OLD") && GGC_LOGIC_ENV("GGC_RA3_BLINDFIRE_GATE_OLD")[0] == '1';
	return gateOld || owner->isAbleToAttack();
}

//----------------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, r27 D 27.4.1 / S-5b (b), E1: 833900 49-66, 7AD200 12586-12627, 7AD3C0 (r25), 75A4C0 8681) the request
// BlindFire sets in the turret's update (+96) meets the weapon's own machine in the same slot update (7AD3C0 runs 7AD200
// right after): READY sees it -> PreFire (the Kirov's bombs: no PreAttackDelay, N = 0, 7AD3E0 goes on at once) -> FIRE this
// frame at the slot's target (an object or a point), with no range or aim test (759DF0 is not asked); +36 (the shots left,
// Generals' m_maxShotCount) = 0x7FFFFFFF. Ours: setMaxShotCount(NO_MAX_SHOTS_LIMIT); READY_TO_FIRE -> the attack states'
// shot (setFiringConditionForCurrentWeapon, fireCurrentWeapon: the clip, the reload and the sounds as ever; the turret
// told as its FIRE tells it); a weapon with a PreFire due (ra3WantsPreFire) begins it this frame instead (no wait for a
// matured request: the request is there) and fires when it ends (READY again, the request still there).
// GGC_RA3_BLINDFIRE_FIRE_OLD=1: the request only, as before (c27dfb194)
static Bool ra3BlindFireFireOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_BLINDFIRE_FIRE_OLD") && GGC_LOGIC_ENV("GGC_RA3_BLINDFIRE_FIRE_OLD")[0] == '1';
	return old;
}

//----------------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, E232 12-12, the third cycle's L6 BLINDFIRE_NORANGE: R49-05 / R49T-1 (t24 f6218 / f6297) and R50-31 / R50A-18
// (t24 f5617), E3: the first bomb in the frame the Kirov comes within 100 of its target's middle (flat, after that frame's move),
// PRE / FIRE / 79BDE0 / the bomb made in that frame, 98.6 off the power plant's middle; r27 D S-5b (b), E1: 7AD5F0 -> 79BDE0 asks
// no range and no aim; the diagnosis D0 (diag/e223), E3 ours: the shot below went through Weapon::fireWeapon's range test, the
// bomb's AttackRange 5 between the two bounding spheres, so no bomb came out at 98 while the clip, the reload and IS_FIRING_WEAPON
// went on as for a real shot) the BlindFire shot fires whatever the range (Object::fireCurrentWeapon's ra3NoRange ->
// Weapon::ra3FireWeaponNoRange). Under GGC_RA3_BLINDFIRE_FIRE_OLD (the shot itself); a Red Alert 3 game of rules 4
// (RA3Pathfinder::ra3Rules4Game). GGC_RA3_BLINDFIRE_NORANGE_OLD=1: the range tested, as before
static Bool ra3BlindFireNoRangeOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BLINDFIRE_NORANGE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

// (E232 12-12, L6) the process print (GGC_RA3_BLINDFIRE_LOG=1, prints only): the shot's frame, the flat distance from the owner
// (after this frame's move) to its aim point, the range way, the weapon's next shot
static void ra3BlindFireLog( const Object *obj, const Weapon *weapon, const Object *victim, const Coord3D *pos, Bool noRange )
{
	static const Bool s_log = getenv("GGC_RA3_BLINDFIRE_LOG") != nullptr && getenv("GGC_RA3_BLINDFIRE_LOG")[0] == '1';
	if ( !s_log || pos == nullptr )
		return;
	const Coord3D *own = obj->getPosition();
	const Real dx = pos->x - own->x, dy = pos->y - own->y;
	fprintf( stderr, "[blindfire] f%u %u %s BlindFire shot at %u, flat %.2f from its aim point %.2f %.2f, from %.4f %.4f %.4f, %s; next shot %u\n",
		TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(), victim ? (unsigned)victim->getID() : 0u,
		sqrtf( dx * dx + dy * dy ), pos->x, pos->y, own->x, own->y, own->z, noRange ? "no range test" : "range tested (BLINDFIRE_NORANGE_OLD)",
		weapon->getPossibleNextShotFrame() );
}

static void ra3BlindFireShot( RA3TurretAI *turret, Object *obj, Weapon *weapon, Object *victim, const Coord3D *pos )
{
	weapon->setMaxShotCount( NO_MAX_SHOTS_LIMIT );
	if ( weapon->getStatus() != READY_TO_FIRE || !RA3WeaponTemplate::of(weapon->getTemplate()).ra3FiringStatusAllows( obj ) )
		return;
	if ( victim == nullptr && pos != nullptr && RA3Weapon::orNone(weapon).rauPointPreFireOn() )
	{
		if ( RA3Weapon::orNone(weapon).ra3WantsPreFireAt( pos, obj ) )
		{
			RA3Weapon::orNone(weapon).preFireWeaponAt( obj, pos );
			if ( weapon->getStatus() == PRE_ATTACK )
				return;
		}
	}
	else if ( RA3Weapon::orNone(weapon).ra3WantsPreFire( victim, obj ) )
	{
		weapon->preFireWeapon( obj, victim );
		if ( weapon->getStatus() == PRE_ATTACK )
			return;
	}
	if ( !RA3Weapon::ra3FireMcAfter( obj ) )	// (rules 4, E201 12-07, 8b-2 FIRE_MC_AFTER: after the shot, below)
		obj->setFiringConditionForCurrentWeapon();
	const Bool ra3NoRange = ra3BlindFireNoRangeOn();	// (rules 4, E232 12-12, L6 BLINDFIRE_NORANGE)
	// OpenCNC (rules 4, E251 12-14, SHOT_NORANGE: R51-06, E2) every shot asks no range now (Weapon::ra3ShotNoRangeOn): this its case; with
	// GGC_RA3_BLINDFIRE_NORANGE_OLD=1 in a rules-4 game this shot tests the range as the HEAD's (Weapon::RA3KeepRangeScope)
	const RA3Weapon::RA3KeepRangeScope ra3KeepRange( !ra3NoRange && RA3Pathfinder::ra3Rules4Game() );
	if ( victim != nullptr )
		obj->fireCurrentWeapon( victim, ra3NoRange );
	else
		obj->fireCurrentWeapon( pos, ra3NoRange );
	// OpenCNC (rules 4, E201 12-07, 8b-2 FIRE_MC_AFTER: R48A-21 79BDE0, E1) the firing model condition after the shot
	if ( RA3Weapon::ra3FireMcAfter( obj ) )
		obj->setFiringConditionForCurrentWeapon();
	turret->notifyFired();
	ra3BlindFireLog( obj, weapon, victim, pos, ra3NoRange );	// (E232 12-12, L6: prints only)
}

void RA3TurretAI::setTurretTargetObject( Object *victim, Bool forceAttacking )
{
	// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": DROP, 835610) the target its AI gives it is noted (its
	// own calls, m_ra3OwnSet, are not the AI's); out of 7FE210's reach for a turret that gives it up: not taken (what it holds of its
	// own stays; the assigned one it held goes), ra3TargetStep takes it the frame it is in reach. The corrections of E254's notes
	// (R52TB-2): 717480 gives every slot's turret the target, and 835610 takes it back by the circle and the arc the same frame;
	// R51E-85's caller is 835610
	if (m_ra3OwnSet)
	{
		m_ra3OwnHeld = victim != nullptr;
		if (victim != nullptr && m_owner != nullptr && (RA3AIUpdateInterface::rauMultiTurretOn( m_owner ) || ra3AbilityActiveOn()))
		{
			for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
				if (Weapon *w = m_owner->getWeaponInWeaponSlot( (WeaponSlotType)i ))
					if (ra3OwnsSlot( (WeaponSlotType)i ))
						RA3Weapon::orNone(w).ra3ClearTargetLost();
		}
	}
	else
	{
		Object *ra3As = ( victim != nullptr && !victim->isEffectivelyDead() && ra3TakesTarget() ) ? victim : nullptr;
		m_ra3Assigned = ra3As != nullptr ? ra3As->getID() : INVALID_ID;
		m_ra3AssignedForce = forceAttacking;
		m_ra3Dropped = FALSE;
		if (ra3As != nullptr && m_data->m_ra3DynOutOfRange && ra3DropOn() && !ra3GivenInReach( ra3As ))
		{
			m_ra3Dropped = TRUE;
			friend_notifyStateMachineChanged();	// woken: ra3TargetStep asks each frame
			if (m_target != TARGET_OBJECT || m_turretStateMachine->getGoalObject() != ra3As || m_ra3OwnHeld)
				return;
			victim = nullptr;
		}
		m_ra3OwnHeld = FALSE;
	}
	// (E254, SLOT_TURRET_AIM: ra3TakesTarget, the current weapon on it for any turret but a slot turret, as before)
	if( !victim || victim->isEffectivelyDead() ||	!ra3TakesTarget() )
		victim = nullptr;

	if (victim != m_turretStateMachine->getGoalObject() || m_target != TARGET_OBJECT)
		m_ra3BusyAimed = FALSE;	// (r26 D S-6) another target: 9 looks at the body again
	m_turretStateMachine->setGoalObject( victim );	// could be null! this is OK!
	m_target = victim ? TARGET_OBJECT : TARGET_NONE;
	m_targetWasSetByIdleMood = false;
	m_isForceAttacking = forceAttacking;

	StateID sid = m_turretStateMachine->getCurrentStateID();
	m_ra3AimPending = FALSE;
	if (victim != nullptr)
	{
		// if we're already in the aim state, don't call setState, since
		// it would go thru the exit/enter stuff, which we don't really want
		// to do...
		// (OpenCNC rules 4, r26 D S-6) nor in the busy family: an object target is its condition's (7: 833580 -> 8)
		if (sid != TURRETAI_AIM && sid != TURRETAI_FIRE && !isRA3BusyState( sid ))
		{
			if (ra3AimLatencyOn( getOwner() ))
			{
				// (OpenCNC rules 4, change 2) AIM at the turret's next update (woken for it)
				m_ra3AimPending = TRUE;
				friend_notifyStateMachineChanged();
			}
			else
				m_turretStateMachine->setState( TURRETAI_AIM );
		}
		m_victimInitialTeam = victim->getTeam();
	}
	else
	{
		// only change states if we are aiming.
		if (sid == TURRETAI_AIM || sid == TURRETAI_FIRE)
			m_turretStateMachine->setState(TURRETAI_HOLD);
		m_victimInitialTeam = nullptr;
	}
}

//----------------------------------------------------------------------------------------------------------
void RA3TurretAI::setTurretTargetPosition( const Coord3D* pos )
{
	const char *multi2Old = GGC_LOGIC_ENV("GGC_RA3_MULTITURRET_2PLUS_OLD");
	if (!m_ra3OwnSet && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	    !(multi2Old != nullptr && multi2Old[0] == '1'))
	{
		m_ra3Assigned = INVALID_ID;
		m_ra3Dropped = FALSE;
		m_ra3OwnHeld = FALSE;
	}
	const Bool rauSlotPos = isRA3SlotTurret() &&
		(RA3TurretAI::ra3SlotTurretsOn() ||
		 (!(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
		  !(GGC_LOGIC_ENV("GGC_RAU_GUNSHIP_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_GUNSHIP_FSM_OLD")[0] == '1')));
	if (!pos || !(rauSlotPos || ra3AnyWeaponOn() ? ra3TakesTarget() : isOwnersCurWeaponOnTurret()))
		pos = nullptr;

	m_turretStateMachine->setGoalObject( nullptr );
	m_ra3AimPending = FALSE;	// (OpenCNC rules 4, r26 D S-4: a point target into AIM at once, below)
	m_ra3BusyAimed = FALSE;	// (r26 D S-6) a point: 9 looks at the body (7F27A0 sets 2 from any state but 2 / 3)
	if (pos)
		m_turretStateMachine->setGoalPosition( pos );
	m_target = pos ? TARGET_POSITION : TARGET_NONE;
	m_targetWasSetByIdleMood = false;

	StateID sid = m_turretStateMachine->getCurrentStateID();
	if (pos != nullptr)
	{
		// if we're already in the aim state, don't call setState, since
		// it would go thru the exit/enter stuff, which we don't really want
		// to do...
		if (sid != TURRETAI_AIM && sid != TURRETAI_FIRE)
			m_turretStateMachine->setState( TURRETAI_AIM );
		m_victimInitialTeam = nullptr;
	}
	else
	{
		// only change states if we are aiming.
		if (sid == TURRETAI_AIM || sid == TURRETAI_FIRE)
			m_turretStateMachine->setState(TURRETAI_HOLD);
		m_victimInitialTeam = nullptr;
	}
}

//----------------------------------------------------------------------------------------------------------
void RA3TurretAI::recenterTurret()
{
	m_turretStateMachine->setState( TURRETAI_RECENTER );
}

//----------------------------------------------------------------------------------------------------------
Bool RA3TurretAI::isTurretInNaturalPosition() const
{

  if( this->getOwner()->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION))
    return true;//ML so that under-construction base-defenses do not re-center while under construction



	if( getNaturalTurretAngle() == getTurretAngle() &&
			getNaturalTurretPitch() == getTurretPitch() )
	{
		return true;
	}
	return false;
}

//----------------------------------------------------------------------------------------------------------
void RA3TurretAI::friend_notifyStateMachineChanged()
{
	m_sleepUntil = TheGameLogic->getFrame();
}

//----------------------------------------------------------------------------------------------------------
/*
	Note that RA3TurretAI isn't a behavior at all, so doesn't really "sleep"; however, it does return
	this information so that its AIUpdate owner can decide how long it (the AIUpdate) should sleep.
	So it behooves you to maximize "sleep" potential here! (srj)
*/
DECLARE_PERF_TIMER(RA3TurretAI)
UpdateSleepTime RA3TurretAI::updateTurretAI()
{
	USE_PERF_TIMER(RA3TurretAI)

	// (838150, E1) the swing: over to the other side by half, each update, till it is nothing
	m_ra3Jiggle *= -0.5f;
	if (fabs( m_ra3Jiggle ) < 0.0001f)
		m_ra3Jiggle = 0.0f;

	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_sleepUntil > now)
		return UPDATE_SLEEP( m_sleepUntil - now );

	if (m_owner->isEffectivelyDead() && ra3TurretDeadOn())
	{
		const Int DEAD_WAIT = 15;	// (CAF9D0 times the game's rate, 1)
		if (!m_firesWhileTurning || m_continuousFireExpirationFrame <= now)
			m_playRotSound = m_playPitchSound = FALSE;
		stopRotOrPitchSound();
		m_sleepUntil = now + DEAD_WAIT;
		return UPDATE_SLEEP( DEAD_WAIT );
	}

	// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets": DROP / SCAN) its targets' step, before its machine
	// (835610 before the turret's state update); the frame it asks to run again at caps this update's sleep below
	const UnsignedInt look = ra3TargetStep( now );

	// (838150, E1) the turn sound's two causes are asked anew each update; while it fires on the move they last over the shot
	if (!m_firesWhileTurning || m_continuousFireExpirationFrame <= now)
		m_playRotSound = m_playPitchSound = FALSE;

	UpdateSleepTime wait = UPDATE_SLEEP_FOREVER;
	if (m_enabled || isRecentering())
		wait = runMachine( now );
	if (look != 0)	// (E267 12-16)
	{
		const UnsignedInt till = look > now + 1 ? look - now : 1;
		if ((UnsignedInt)wait > till)
			wait = UPDATE_SLEEP( till );
	}
	m_sleepUntil = now + wait;
	return wait;
}

//-------------------------------------------------------------------------------------------------
/// it goes home though disabled (838150, E1)
Bool RA3TurretAI::isRecentering() const
{
	const StateID sid = m_turretStateMachine->getCurrentStateID();
	if (sid == TURRETAI_RECENTER)
		return TRUE;
	return ( sid == TURRETAI_BUSY_RECENTER || sid == TURRETAI_BUSY_RECENTER_AIM ) && !ra3TurretDisabledOn();
}

//-------------------------------------------------------------------------------------------------
/// (838150, E1) its state's update, the shot's timers (3 frames), the turn sound; how long till the next
UpdateSleepTime RA3TurretAI::runMachine( UnsignedInt now )
{
	m_didFire = FALSE;
	StateReturnType result = m_turretStateMachine->updateStateMachine();
	if (takePendingAim())
		result = STATE_CONTINUE;

	if (m_didFire)
		m_enableSweepUntil = m_continuousFireExpirationFrame = now + 3;

	if (m_playRotSound || m_playPitchSound)
		startRotOrPitchSound();
	else
		stopRotOrPitchSound();

	// a state that does not sleep, or has just ended, runs again the next frame
	return IS_STATE_SLEEP( result ) ? UPDATE_SLEEP( GET_STATE_SLEEP_FRAMES( result ) ) : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, round 25 D (a) change 2: 833580 after the state's update) an object target set since: into AIM now (its entry
	only; AIM's first update next time) when idle, scanning, holding or recentring, the target still there and one this turret takes
	("able to hit it": not mapped further); else nothing. TRUE: it went into AIM */
Bool RA3TurretAI::takePendingAim()
{
	// (one without a weapon has nothing to ask)
	const Bool asks = !ra3HasNoWeapon() && beginsWhenItMay();
	if (!asks && !m_ra3AimPending)
		return FALSE;
	m_ra3AimPending = FALSE;
	const StateID sid = m_turretStateMachine->getCurrentStateID();
	const Bool free = sid == TURRETAI_IDLE || sid == TURRETAI_IDLESCAN || sid == TURRETAI_HOLD || sid == TURRETAI_RECENTER;
	if (!free || !( asks ? ra3MayBeginToAim() : ra3HasTurretTargetObject() ))
		return FALSE;
	m_turretStateMachine->setState( TURRETAI_AIM );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3TurretAI::setTurretEnabled( Bool enabled )
{
	if (enabled && !m_enabled)
	{
		// be sure we wake up!
		m_sleepUntil = TheGameLogic->getFrame();
	}
	m_enabled = enabled;
}

//-------------------------------------------------------------------------------------------------
/**
 * Start turret rotation sound
 */
void RA3TurretAI::startRotOrPitchSound()	// (7F2890, E1) once, till it has ended
{
	if (m_turretRotOrPitchSound.isCurrentlyPlaying())
		return;
	m_turretRotOrPitchSound.setObjectID( m_owner->getID() );
	m_turretRotOrPitchSound.setPlayingHandle( TheAudio->addAudioEvent( &m_turretRotOrPitchSound ) );
}

//-------------------------------------------------------------------------------------------------
/**
 * Stop turret rotation sound
 */
void RA3TurretAI::stopRotOrPitchSound()
{
	if (m_turretRotOrPitchSound.isCurrentlyPlaying())
	{
		TheAudio->removeAudioEvent(m_turretRotOrPitchSound.getPlayingHandle());
	}
}

//----------------------------------------------------------------------------------------------------------
/** ANY_RANGE (833900, 833580, 833AA0, E1): the aiming asks for the range of the weapon in use alone, and is not over when that does not reach: whether a target is
	still one is its record's business. So this question is answered yes. Before (=1), Command & Conquer 3's and Kane's Wrath's: whether one of the turret's weapons
	reaches it; a target that is neither its AI's nor the record's is let go when none does */
Bool RA3TurretAI::friend_isAnyWeaponInRangeOf(const Object* o) const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TURRET_ANY_RANGE_OLD");
	if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1'))
		return TRUE;
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
	{
		const Weapon *weapon = getOwner()->getWeaponInWeaponSlot( (WeaponSlotType)i );
		if (weapon != nullptr && isWeaponSlotOnTurret( (WeaponSlotType)i ) && weapon->isWithinAttackRange( getOwner(), o ))
			return TRUE;
	}
	return FALSE;
}

//----------------------------------------------------------------------------------------------------------
UnsignedInt RA3TurretAI::friend_getNextIdleMoodTargetFrame() const
{
	const Object* obj = getOwner();
	const AIUpdateInterface *ai = obj->getAIUpdateInterface();
	// ai can be null during object construction.
	return ai ? ai->getNextMoodCheckTime() : TheGameLogic->getFrame();
}

//----------------------------------------------------------------------------------------------------------
void RA3TurretAI::friend_checkForIdleMoodTarget()
{
	if (RA3TargetRecord::on())
		return;	// (838150: ra3TargetRecordStep)
	Object* obj = getOwner();
	AIUpdateInterface *ai = obj->getAIUpdateInterface();

	// This state is used internally some places, so we don't necessarily want to be looking for targets
	// Places that use AI_IDLE internally should set this to false in the constructor. jkmcd
	UnsignedInt moodAdjust = ai->getMoodMatrixActionAdjustment(MM_Action_Idle);
	if (moodAdjust & MAA_Affect_Range_IgnoreAll)
		return;
	// OpenCNC (rules 4, F8): an idle unit whose stance root is native (93 / 94 / 95; not GUARD: see
	// RA3AIUpdateInterface::ra3StanceRootNative) chooses its victim there
	// (7FDBF0 / 820700, the targeting module's stand-in lookRound) and its weapon set fires from there: the look below
	// (the idle's stand-in) stands aside. GGC_RA3_STANCE_ROOTS_OLD=1: as before
	if (TheGlobalData->m_ra3Only && ai->isIdle() && RA3AIUpdateInterface::fromAI(ai) != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3StanceRootNative())
		return;

	// OpenCNC (rules 4, E254 12-14, SLOT_TURRET_AIM) a slot turret has no look of its own. STAND-IN: the original's every turret's chooser
	// scans on its own timer and its slot fires at what it finds, the unit not attacking (836A80 per turret, R51C-29-2, E1); ours: the AI's
	// one timer (getNextMoodTarget's) and the independent slots firing at the AI's victim only: its look would be the first turret's again.
	// The first turret's look takes what any turret's arc holds (TURRET_ARC_PICK below)
	// (E267 12-16, SCAN: R52A-22) the substitute above is gone with GGC_RA3_SLOT_TURRET_SCAN_OLD unset: a slot turret looks on its own
	// timer (ra3TargetStep) and its slot fires at what it found (RA3AIUpdateInterface::ra3FireSlotTurretsOwn); this look stays the first
	// turret's
	if (isRA3SlotTurret())
		return;
	if (ra3AbilityActiveOn() && !ra3AllowsFireInAbility())
		return;
	if (ra3AbilityActiveOn() && m_data->m_ra3ActiveInAbility && RA3AIUpdateInterface::fromAI(ai) != nullptr && !RA3AIUpdateInterface::fromAI(ai)->ra3HullCanPickDynamicTargets())
		return;

	// If we're supposed to attack based on mood, etc, then we will do so.
	// OpenCNC (rules 4, E254 12-14, the fourth cycle's no. 4 TURRET_ARC_PICK: R51-58 = R51E-84, 80E250, the turret chooser's candidate filter
	// (C5A2B8[3]; 80E28A +0x2A CanPickTargetsOutOfTurretAngle, 80E29A the candidate's base position through 7F2940), E2; 836A80 asks it per
	// candidate, E1) a turret with a MaxDeflection takes no candidate outside an arc: its own or, STAND-IN for their own looks, a slot
	// turret's (RA3AIUpdateInterface::ra3AnyTurretInArc: the Sickle's three and the Shogun's two cover all round, the Athena's / the Hydrofoil's
	// one does not); the guard / attack below as ever. GGC_RA3_TURRET_ARC_PICK_OLD=1: any, as before
	PartitionFilterRA3TurretArc ra3ArcFilter( obj );
	Object* enemy = ai->getNextMoodTarget( true, true, 0.0f, ra3ArcPickOn( m_data ) ? &ra3ArcFilter : nullptr );
	// OpenCNC (test9): a Red Alert 3 unit whose AI is idle takes what this look finds as its own target, as its AI's
	// idle state would (GUARD: guard-retaliate, else attack: AIIdleState::update). Since S3-2 the turrets update before
	// the machine, so this look came first and kept the target for the turret alone: the unit fired from where it stood
	// and never went after it (stancechange's g1). In test9.1 the original's idle Guardians fight as their stance says.
	// GGC_RA3_TURRET_IDLE_OLD=1: the turret's alone, as before
	const Bool turretIdleOld = GGC_LOGIC_ENV("GGC_RA3_TURRET_IDLE_OLD") && GGC_LOGIC_ENV("GGC_RA3_TURRET_IDLE_OLD")[0] == '1';
	// (its root has no 60 to go to: the turret alone, 837E90)
	const SageMachine *root = dynamic_cast<const SageMachine *>( ai->getRootStateMachine() );
	const Bool alone = root != nullptr && root->rowFor( RA3States::GUARD_RETALIATE ) == nullptr;
	if (enemy && !turretIdleOld && !alone && TheGlobalData->m_ra3Only && RA3StateMachine::usedFor(obj) && ai->isIdle())
	{
		if (RA3AIUpdateInterface::fromAI(ai)->getUnitStance() == RA3AIUpdateInterface::UNIT_STANCE_GUARD && !obj->isKindOf(KINDOF_IMMOBILE) && !obj->getContainedBy())
			ai->aiGuardRetaliate(enemy, obj->getPosition(), NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		else
			ai->aiAttackObject(enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		return;
	}
	if (enemy)
	{
		m_ra3OwnSet = TRUE;	// (E267 12-16) its own look's, not its AI's (setTurretTargetObject's note)
		setTurretTargetObject(enemy, FALSE);
		m_ra3OwnSet = FALSE;
		obj->chooseBestWeaponForTarget(enemy, PREFER_MOST_DAMAGE, CMD_FROM_AI);
		// set this magic flag to indicate that this was an independent attack-of-opportunity,
		// and we should check to see if out-of-range, and if so, nuke it
		m_targetWasSetByIdleMood = true;
	}
}

//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------

//----------------------------------------------------------------------------------------------------------
StateReturnType RA3TurretAIAimTurretState::onEnter()
{
	// don't set the "turret-rotate" bit here; wait and see if we really turn or not.
	if (!m_ra3Busy)
		getTurretAI()->m_ra3BusyAimed = FALSE;	// (r26 D S-6)
	return STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
/// where it aims at an object: its place; a bridge has two, the nearer
static Coord3D ra3TurretAimPlace( const Object *owner, const Object *target )
{
	if (!ra3BridgeApart( target ))
		return *target->getPosition();
	TBridgeAttackInfo ends;
	TheTerrainLogic->getBridgeAttackPoints( target, &ends );
	const Real first = ThePartitionManager->getDistanceSquared( owner, &ends.attackPoint1, FROM_BOUNDINGSPHERE_3D );
	const Real second = ThePartitionManager->getDistanceSquared( owner, &ends.attackPoint2, FROM_BOUNDINGSPHERE_3D );
	return first > second ? ends.attackPoint2 : ends.attackPoint1;
}

//-------------------------------------------------------------------------------------------------
/** whether its object target still stands. Not AIM's in the original (833900 only asks that it is there) but the target record's
	(7FE650, 826310, through 835610), which we do not have: so it is asked here. An object its AI does not attack must be in reach too */
static Bool ra3TurretKeeps( const RA3TurretAI *turret, const Object *owner, AIUpdateInterface *ai, const Object *target, Bool inReach )
{
	if (target == nullptr || !owner->isAbleToAttack())
		return FALSE;
	// WEAPON_RECORD (833900, 837E90; E1): its record lets go of one that no longer counts; here it only has to be the record's still. A target
	// the record does not know (set by an ability) is asked as before
	const RA3TargetRecord *record = RA3AIUpdateInterface::ra3WeaponRecordOn() ? turret->ra3TargetRecord() : nullptr;
	if (const Object *fought = record != nullptr ? record->current() : nullptr)
		return fought == target;
	const CanAttackResult can = owner->getAbleToAttackSpecificObject(
		turret->isForceAttacking() ? ATTACK_CONTINUED_TARGET_FORCED : ATTACK_CONTINUED_TARGET, target, ai->getLastCommandSource() );
	if (can != ATTACKRESULT_POSSIBLE && can != ATTACKRESULT_POSSIBLE_AFTER_MOVING)
		return FALSE;
	return ( inReach || target == ai->getGoalObject() ) && target->getTeam() == turret->friend_getVictimInitialTeam();
}

//-------------------------------------------------------------------------------------------------
/** what stops a weapon's request though its turret is aimed and its target in reach (759DF0, E1); victim: nullptr at a place */
static Bool ra3TurretMayRequest( const RA3TurretAI *turret, Object *owner, Weapon *weapon, const Object *victim )
{
	RA3Weapon &own = RA3Weapon::orNone( weapon );
	// (R51-05, KNOCK_NOFIRE) its owner thrown or lying; (6FB7A0, TURRET_ABILITY_ACTIVE) an ability under way
	if (RA3ObjectExtension::knockHoldsFire( owner ) || !turret->ra3AllowsFireInAbility())
		return FALSE;
	// (E145, WPN-1) its owner moves, without CanFireWhileMoving or MeleeWeapon
	if (own.ra3MoveGateBlocks( owner ))
		return FALSE;
	// (6DD370, UNIT_LOS_SHOT) the view to an object blocked
	if (victim != nullptr && RA3LosShot::blocks( owner, victim, weapon ))
		return FALSE;
	// (759DFA, WEAPON_TARGETSYNC) the weapon left without its target; (78B5F0, INTERLEAVE_NEXTFRAME) an interleaved one in its Reload
	return !own.ra3TargetLost() && !own.ra3InterleaveHolds( owner );
}

//-------------------------------------------------------------------------------------------------
/// (E267; Uprising's units of several turrets) what the turret is aimed at now, for its slot's weapons
void RA3TurretAI::noteSlotAim( Bool aimed, const Object *target, Bool atPlace )
{
	m_ra3SlotAimTarget = aimed && !atPlace && target != nullptr ? target->getID() : INVALID_ID;
	if (aimed && ( atPlace || target != nullptr ))
		m_ra3SlotAimFrame = TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
/** (833900, E1) its target; the blind fire; the turn and the pitch (9: the body's); then the request: a success goes on to FIRE, a
	failure to HOLD, else it aims on */
/// 831410 (E1): the turn to the target (0.035: near enough), the target in its arc (7F2940), then the pitch: the turn is made whatever the pitch
static Bool ra3TurretFollows( RA3TurretAI *turret, Object *obj, Object *target, const Coord3D &place, Bool atPlace )
{
	// (831410 -> 716950, E1) the point is its own slot's weapon's, the one in use there; with none, the target's place. The unit's current weapon may be
	// one that is not on it. GGC_RA3_TURRET_OWN_AIM_OLD=1: the current one's
	const Weapon *weapon = obj->getCurrentWeapon();
	if (target != nullptr && RA3TurretAI::ra3AnyWeaponOn() && !Sage::tiberiumGame() && RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_TURRET_OWN_AIM_OLD" ) ))
		weapon = turret->ra3OwnWeapon( target );
	const Coord3D point = ra3TurretAimPoint( target, weapon, place );
	const Real bearing = ThePartitionManager->getRelativeAngle2D( obj, &place );
	Bool aimed = turret->friend_turnTowardsAngle( ThePartitionManager->getRelativeAngle2D( obj, &point ), 1.0f, 0.035f );
	if (aimed && ra3TurretAlignedOn())
		aimed = turret->isRA3InArc( bearing );
	if (turret->isAllowsPitch() && !turret->friend_turnTowardsPitch( turret->ra3AimPitch( point ), 1.0f ))
		aimed = FALSE;

	const char *multi2Old = GGC_LOGIC_ENV("GGC_RA3_MULTITURRET_2PLUS_OLD");
	if (RA3AIUpdateInterface::rauMultiTurretOn( obj ) && !( multi2Old != nullptr && multi2Old[0] == '1' ))
		turret->noteSlotAim( aimed, target, atPlace );
	return aimed;
}

const RA3TurretAI *RA3AIUpdateInterface::ra3TurretOf( WhichTurretType which ) const
{
	return which >= 0 && which < MAX_TURRETS && m_turretAI[which] != nullptr ? RA3TurretAI::of( m_turretAI[which] ) : nullptr;
}

/// Of the four kinds of slot the two with a turret ask it and nobody else (6DBFF0), the two without ask the body (712EE0); E1 + E2. A slot turret
/// has an answer of its own (ra3SlotAimedAt); without the original's fire state there is none to ask for.
/// GGC_RA3_TURRET_ALONE_AIMS_OLD=1: the body is asked when the turret says no
Bool RA3TurretAI::ra3SpeaksForSlot() const
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_ALONE_AIMS_OLD" );
	return !isRA3SlotTurret() && m_turretStateMachine != nullptr && ra3TurretFireStateOn( m_owner ) && !( old != nullptr && old[0] == '1' );
}

/// 835540: its state is 3 or 10, and its target this one. 8355A0 (E1), at a place: only in 3, and at that very place.
/// GGC_RA3_TURRET_PLACE_FIRE_OLD=1: in 10 too, and at any place
Bool RA3TurretAI::ra3FiresAt( const Object *target, const Coord3D *at ) const
{
	if (m_turretStateMachine == nullptr || !ra3TurretFireStateOn( m_owner ))
		return FALSE;
	const StateID state = m_turretStateMachine->getCurrentStateID();
	if (state != TURRETAI_FIRE && state != TURRETAI_BUSY_FIRE)
		return FALSE;
	Object *mine = nullptr;
	Coord3D place;
	const TurretTargetType kind = friend_getTurretTarget( mine, place );
	if (target != nullptr)
		return kind == TARGET_OBJECT && mine == target;
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TURRET_PLACE_FIRE_OLD" );
	if (kind != TARGET_POSITION || at == nullptr || ( old != nullptr && old[0] == '1' ))
		return kind == TARGET_POSITION;
	return state == TURRETAI_FIRE && place.x == at->x && place.y == at->y && place.z == at->z;
}

StateReturnType RA3TurretAIAimTurretState::update()
{
	RA3TurretAI *turret = getTurretAI();
	Object *obj = turret->getOwner();
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == nullptr)
		return STATE_FAILURE;
	// OpenCNC (rules 4, E254 12-14, SLOT_TURRET_AIM) a slot turret only aims (RA3TurretAI::ra3SlotAimUpdate): its slot's weapons fire from the
	// weapon set, which asks it (WeaponSet::fireIndependentWeapons, weaponSetFireNow), never from its FIRE state
	if (!m_ra3Busy && turret->isRA3SlotTurret())
		return turret->ra3SlotAimUpdate();

	Object *target = nullptr;
	Coord3D place;
	const TurretTargetType kind = turret->friend_getTurretTarget( target, place );
	if (kind == TARGET_NONE)
		return STATE_FAILURE;
	const Bool atPlace = kind == TARGET_POSITION;
	Bool inReach = TRUE;
	if (!atPlace)
	{
		inReach = turret->friend_isAnyWeaponInRangeOf( target );
		const RA3TargetRecord *record = RA3TargetRecord::pickStays() ? turret->ra3TargetRecord() : nullptr;
		if (!ra3TurretKeeps( turret, obj, ai, target, inReach || ( record != nullptr && record->current() == target ) ))	// (833900)
		{
			if (turret->friend_getTargetWasSetByIdleMood())
				turret->setTurretTargetObject( nullptr, FALSE );
			return STATE_FAILURE;
		}
		place = ra3TurretAimPlace( obj, target );
	}

	Weapon *weapon = obj->getCurrentWeapon();
	// (833900, E1) its own slot's weapon. (Ours: one that is not the current one is turned to the target, its slot does not fire from here)
	const RA3Weapon *its = RA3TurretAI::ra3AnyWeaponOn() ? turret->ra3OwnWeapon( target ) : nullptr;
	const Bool inHand = its == nullptr || its == weapon;
	if (!inHand)
		weapon = const_cast<RA3Weapon *>( its );
	if (weapon == nullptr)
	{
		DEBUG_CRASH(("RA3TurretAIAimTurretState::update: no current weapon"));
		return STATE_FAILURE;
	}

	// OpenCNC (rules 4, r26 D S-5) BlindFireDistance: the request within it, before turning (ra3BlindFireOn); (r27 D S-5b
	// (b)) and the shot this frame at the turret's target (ra3BlindFireShot)
	const Real blind = turret->getRA3BlindFireDistance();
	if (blind > 0.0f && inHand && ra3BlindFireOn( obj ) && !RA3Weapon::orNone( weapon ).ra3MoveGateBlocks( obj ))	// (E145 12-04, WPN-1)
	{
		const Coord3D *own = obj->getPosition();
		// (833900, E1; the original's bug) a bridge's place is not taken for this test: it is asked of the map's corner, 0 0, so none is fired blind at it
		const Bool noPlace = !atPlace && target->isKindOf( KINDOF_BRIDGE ) && !ra3BridgeApart( target );
		if (sqr( ( noPlace ? 0.0f : place.x ) - own->x ) + sqr( ( noPlace ? 0.0f : place.y ) - own->y ) <= sqr( blind ))
		{
			RA3Weapon::orNone( weapon ).ra3NoteRequest();
			if (!ra3BlindFireFireOld())
				ra3BlindFireShot( turret, obj, weapon, atPlace ? nullptr : getMachineGoalObject(), &place );
		}
	}

	const Real bearing = ThePartitionManager->getRelativeAngle2D( obj, &place );
	Bool aimed;
	if (m_ra3Busy)
	{
		// OpenCNC (rules 4, r26 D S-6) 9 (TurretAIAimTurretStateWhenBusy: 833900 with vt+0x50 = 7EE380): the turret is not turned (8
		// recentred it); aimed = the body faces the aim point within 0.1 rad (the body turns: AIAttackAimAtTargetState's ra3BodyAims).
		// GGC_RA3_TURRET_BUSY10_OLD=1 (r26's stand-in): once passed for this target, not looked at again (m_ra3BusyAimed); r27 D S-6b
		// (a): 10 stays, so 9 always looks
		aimed = fabs( bearing ) <= 0.1f || ( turret->m_ra3BusyAimed && !ra3Busy10On( obj ) );
	}
	else
	{
		aimed = ra3TurretFollows( turret, obj, target, place, atPlace );
	}

	if (!aimed || !( atPlace ? weapon->isWithinAttackRange( obj, &place ) : weapon->isWithinAttackRange( obj, target ) ) || !inReach)
		return STATE_CONTINUE;
	if (ra3WeaponPermit( obj ) && !ra3TurretFireStateOn( obj ))	// (833900 asks only for the range, 747220, 728540)
	{
		if (!ra3TurretMayRequest( turret, obj, weapon, target ))
			return STATE_CONTINUE;
		if (!ra3AimPermits( weapon, turret->m_ra3PermitFrame, turret->m_ra3FireOnEntry ))	// OpenCNC (S3-2) it fires a frame ahead
			return STATE_CONTINUE;
	}
	if (m_ra3Busy)
		turret->m_ra3BusyAimed = TRUE;	// (r26 D S-6) 9 -> 10
	return STATE_SUCCESS;
}

//-------------------------------------------------------------------------------------------------
void RA3TurretAIAimTurretState::onExit( StateExitType status )
{
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, r26 D S-6) 7: waiting, busy; the next target is aimed at by the body anew */
StateReturnType RA3TurretAIBusyState::onEnter()
{
	getTurretAI()->m_ra3BusyAimed = FALSE;
	return STATE_CONTINUE;
}

StateReturnType RA3TurretAIRecenterTurretState::onEnter()
{
	return STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Rotate the owner's turret to its home orientation.
 */

// (812FD0, E1) to its natural angle and pitch; the rate is its state's (m_idleRate)
StateReturnType RA3TurretAIRecenterTurretState::update()
{
	if (!ra3TurretConstructOn() && getMachineOwner()->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ))
		return STATE_CONTINUE;
	RA3TurretAI *turret = getTurretAI();
	const Bool fullRate = !m_idleRate && ra3TurretRecenterRateOn();
	return turret->turnFromNatural( 0.0f, fullRate ? 1.0f : turret->getIdleTurnRateModifier() ) ? STATE_SUCCESS : STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Stop rotation sound
 */
void RA3TurretAIRecenterTurretState::onExit( StateExitType status )
{
}

//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void RA3TurretAIIdleState::crc( Xfer *xfer )
{
}

// ------------------------------------------------------------------------------------------------
/** Xfer Method */
// ------------------------------------------------------------------------------------------------
void RA3TurretAIIdleState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	xfer->xferUnsignedInt(&m_nextIdleScan);
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void RA3TurretAIIdleState::loadPostProcess()
{
}

//----------------------------------------------------------------------------------------------------------
void RA3TurretAIIdleState::resetIdleScan()	// (7EE410, E1: one logic random value)
{
	const RA3TurretAI *turret = getTurretAI();
	m_nextIdleScan = TheGameLogic->getFrame() + GameLogicRandomValue( turret->getMinIdleScanInterval(), turret->getMaxIdleScanInterval() );
}

//----------------------------------------------------------------------------------------------------------
/// till the next scan or its AI's next look; every frame under rules 4 (r27 D S-6b (c): 7EE450)
StateReturnType RA3TurretAIIdleState::waitOn()
{
	if (ra3TurretPollOn( getMachineOwner() ))
		return STATE_CONTINUE;
	return sleepTillFirst( getTurretAI()->friend_getNextIdleMoodTargetFrame(), m_nextIdleScan );
}

//----------------------------------------------------------------------------------------------------------
StateReturnType RA3TurretAIIdleState::onEnter()
{
	// OpenCNC (rules 4, E254 12-14, SLOT_TURRET_AIM) not a slot turret's: the original's each turret's chooser has its own timer, ours is the
	// AI's (the first turret's)
	AIUpdateInterface *ai = getMachineOwner()->getAIUpdateInterface();
	if (ai != nullptr && !getTurretAI()->isRA3SlotTurret())
		ai->resetNextMoodCheckTime();
	resetIdleScan();
	return waitOn();
}

//----------------------------------------------------------------------------------------------------------
// (7EE450, E1) its scan's time come: a failure, on to IDLESCAN; a turret with a scan time of 0 never scans (ra3TurretScanTimeOn)
StateReturnType RA3TurretAIIdleState::update()
{
	RA3TurretAI *turret = getTurretAI();
	const Bool scans = !ra3TurretScanTimeOn() || ( turret->getMinIdleScanInterval() != 0 && turret->getMaxIdleScanInterval() != 0 );
	if (scans && TheGameLogic->getFrame() >= m_nextIdleScan)
		return STATE_FAILURE;
	turret->friend_checkForIdleMoodTarget();
	return waitOn();
}

//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void RA3TurretAIIdleScanState::crc( Xfer *xfer )
{
}

// ------------------------------------------------------------------------------------------------
/** Xfer Method */
// ------------------------------------------------------------------------------------------------
void RA3TurretAIIdleScanState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	xfer->xferReal(&m_desiredAngle);
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void RA3TurretAIIdleScanState::loadPostProcess()
{
}

//----------------------------------------------------------------------------------------------------------
// (7EE4C0, E1) no scan angles: done; else an angle between them, then its side: two logic random values in that order
StateReturnType RA3TurretAIIdleScanState::onEnter()
{
	const RA3TurretAI *turret = getTurretAI();
	const Real least = turret->getMinIdleScanAngle(), most = turret->getMaxIdleScanAngle();
	if (least == 0.0f && most == 0.0f)
		return STATE_SUCCESS;

	m_desiredAngle = 0.0f;
	// OpenCNC (S3-2, IDA round 13 13.6.5): with an InvalidIdleScanObjectStatus (the Hammer's leech beam on) the original's
	// busy branch recenters instead of scanning
	if (turret->isRA3IdleScanBlocked())
		return STATE_CONTINUE;

	const Real angle = least + GameLogicRandomValueReal( 0, most - least );
	const Bool otherSide = GameLogicRandomValue( 0, 1 ) == 0;
	m_desiredAngle = otherSide ? -angle : angle;
	return STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Rotate the owner's turret to its scan orientation.
 */

// (812F20, E1) at IdleTurnRateModifier, level; SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING ends it
StateReturnType RA3TurretAIIdleScanState::update()
{
	const Object *owner = getMachineOwner();
	if (!ra3TurretConstructOn())
	{
		if (owner->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ))
			return STATE_CONTINUE;
	}
	else if (RA3WeaponStatuses::isOn( owner, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING" ))
		return STATE_SUCCESS;
	return getTurretAI()->turnFromNatural( m_desiredAngle, getTurretAI()->getIdleTurnRateModifier() ) ? STATE_SUCCESS : STATE_CONTINUE;
}

//-------------------------------------------------------------------------------------------------
/**
 * Stop rotation sound
 */
void RA3TurretAIIdleScanState::onExit( StateExitType status )
{
}

//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------
//----------------------------------------------------------------------------------------------------------

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void RA3TurretAIHoldTurretState::crc( Xfer *xfer )
{
}

// ------------------------------------------------------------------------------------------------
/** Xfer Method */
// ------------------------------------------------------------------------------------------------
void RA3TurretAIHoldTurretState::xfer( Xfer *xfer )
{
  // version
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

	xfer->xferUnsignedInt(&m_timestamp);
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void RA3TurretAIHoldTurretState::loadPostProcess()
{
}

//----------------------------------------------------------------------------------------------------------
StateReturnType RA3TurretAIHoldTurretState::onEnter()	// (7EE3C0, E1)
{
	m_timestamp = TheGameLogic->getFrame() + getTurretAI()->getRecenterTime();
	return waitOn();
}

//----------------------------------------------------------------------------------------------------------
/// till its time is up or its AI's next look; every frame under rules 4 (r27 D S-6b (c): 7F1F30)
StateReturnType RA3TurretAIHoldTurretState::waitOn()
{
	if (ra3TurretPollOn( getMachineOwner() ))
		return STATE_CONTINUE;
	return sleepTillFirst( getTurretAI()->friend_getNextIdleMoodTargetFrame(), m_timestamp );
}

//-------------------------------------------------------------------------------------------------
void RA3TurretAIHoldTurretState::onExit( StateExitType status )
{
}

//----------------------------------------------------------------------------------------------------------
/**
 * Hold the turret's position for a short time before returning to center.
 */

StateReturnType RA3TurretAIHoldTurretState::update()	// (7F1F30, E1) its time up: done, on to RECENTER
{
	const Bool timeUp = TheGameLogic->getFrame() >= m_timestamp;
	if (timeUp)
		return STATE_SUCCESS;
	getTurretAI()->friend_checkForIdleMoodTarget();
	return waitOn();
}

//----------------------------------------------------------------------------------------------------------
/** (rules 4, E254 12-14, SLOT_TURRET_AIM) a slot turret only while ra3SlotTurretsOn */
//----------------------------------------------------------------------------------------------------------
TurretAI *RA3TurretAIData::createTurret(Object *owner, WhichTurretType tur) const
{
	if (m_ra3SlotTurret != 0 && !RA3TurretAI::ra3SlotTurretsOn())
		return nullptr;
	return newInstance(RA3TurretAI)(owner, this, tur);
}

//----------------------------------------------------------------------------------------------------------
/** the data of a SAGE game's object whose AI module is Zero Hour's too (Command & Conquer 3's) */
//----------------------------------------------------------------------------------------------------------
static TurretAIData *newSageTurretData()
{
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only ? newInstance(RA3TurretAIData) : nullptr;
}
static const Bool s_turretFactorySet = (TurretAIData::setFactory(newSageTurretData), TRUE);
