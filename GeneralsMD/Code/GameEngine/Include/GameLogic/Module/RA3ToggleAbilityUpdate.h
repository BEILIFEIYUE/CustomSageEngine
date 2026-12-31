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

// ---------------------------------------------------------------------------
// RA3ToggleAbilityUpdate.h -- CustomSageEngine (Red Alert 3, R5.9): Red Alert 3's ToggleStatusSpecialAbilityUpdate. Its
// special power (a SpecialPowerModule with UpdateModuleStartsAttack) switches the object to its next state; it starts
// in the first. A state: statuses (Red Alert 3's names: for its weapons, RA3WeaponStatuses, and the engine's status of
// that name, if any), model conditions, an armor set flag, an attribute modifier (SageAttributeModifierPool), a locomotor
// set (the Kirov's afterburners: NORMAL_UPGRADED; leaving it: NORMAL; the Japanese transformers' flying form:
// SUPERSONIC), the sound on entering it. The state is saved with the object. TriggerModifier: an attribute modifier on each
// switch (the transformers': TAKING_OFF USER_3 for 1.6 s, the transformation's animation).
// (R5.13) A state may disable the object while it is in it (DISABLED:HELD: the Allied engineer's medical tent, the Tesla
// trooper's short circuit: it stays where it is). UnpackTime: switching to a state but the first takes that long (the
// model UNPACKING), PackTime: back to the first (PACKING); the old state holds until then, and the ability cannot be
// used meanwhile.
// (R10.10) LUA:<data>: entering the state sends the object's scripts OnGenericEvent(self, data) (GenericLuaEventParameter:
// the Javelin soldier's laser_on / laser_off; GameClient/RA3ObjectScripts.h), the first state's when the object is made.
//
//   Behavior = RA3ToggleAbilityUpdate ModuleTag_RA3Toggle1
//     SpecialPowerTemplate = RA3_SpecialPower_ToggleRiotShield
//     State = SOUND:ALL_Peacekeeper_GunModeMS
//     State = STATUS:GENERIC_TOGGLE_STATE CONDITION:USER_6 ARMOR:PLAYER_UPGRADE MODIFIER:AttributeModifier_RiotShield
//     (State = ... LUA:laser_on)
//     (LOCOMOTOR:NORMAL_UPGRADED ...)
//     (TriggerModifier = AttributeModifier_JapanAntiAirVehicleTransformation)
//     (UnpackTime = 1000)  (PackTime = 1000)  (State = ... DISABLED:HELD)
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"

#include <vector>

class RA3SpecialPowerTemplate;
class AIUpdateInterface;

//-------------------------------------------------------------------------------------------------
class RA3ToggleAbilityUpdateModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	struct State
	{
		std::vector<AsciiString> statuses;
		ModelConditionFlags conditions;
		Int armorSet = -1;
		AsciiString modifier;
		AsciiString sound;
		Int locomotorSet = -1;     ///< LocomotorSetType, -1 none
		Bool setByModule = FALSE;  ///< that set is the one its SwitchLocomotorUpdate takes: its data names none
		std::vector<Int> disabled; ///< (R5.13) DisabledType, while in it
		AsciiString luaEvent;      ///< (R10.10) the scripts' OnGenericEvent on entering it
		std::vector<AsciiString> ra3WakeSwitchLocoIds; ///< SwitchLocomotorUpdate ModuleIds woken on entering, asleep on leaving
		Bool ra3WakeLoseHealth = FALSE;   ///< its list names the LoseHealthUpdate
		Bool ra3WakeSpiderHole = FALSE;   ///< its list names the SpiderHoleUpdate
		AsciiString ra3AIModule;          ///< (rules 4, E168 12-06, FIRSTMODULE) AIMODULE:<tag>, its AI module (AIUpdateModuleId), empty none
		std::vector<AsciiString> activeGeometries; ///< Uprising <ActiveGeometry> list (RU1-10: 0x6FEBF0): GEOMETRY:<shapeName>
	};

	RA3ToggleAbilityUpdateModuleData() { m_triggerModifierTime = (UnsignedInt)-1; }
	/// UnpackTime and PackTime, in milliseconds: the old way rounds them up
	void setUnpackTime( UnsignedInt ms, UnsignedInt oldFrames ) { m_unpackFrames = oldFrames; m_unpackTime = framesOf( ms ); }
	void setPackTime( UnsignedInt ms, UnsignedInt oldFrames ) { m_packFrames = oldFrames; m_packTime = framesOf( ms ); }
	/// a TriggerModifier's own time, -1 its own
	void setModifierFrames( Int frames ) { m_ra3TriggerModFrames = frames; m_triggerModifierTime = (UnsignedInt)frames; }

	std::vector<State> m_states;
	UnsignedInt m_unpackFrames = 0;   ///< (R5.13) to a state but the first
	UnsignedInt m_packFrames = 0;     ///< back to the first
	Bool m_handOver = FALSE;          ///< (S-A4) a state with its own AI module (AIUpdateModuleId): the command handed over at the switch
	Bool m_forceIdleAfterToggle = FALSE; ///< Uprising ForceIdleAfterToggle (0x7D4590): active AI forced idle on switch
	Bool m_ra3ReloadAll = TRUE;       ///< (rules 4, E145 12-04, BHR-1) ReloadAllWeaponsOnToggle (RA3ReloadAllOnToggle): a switch reloads its weapons
	Int m_ra3TriggerModFrames = -1;  ///< (rules 4, E188 / E194 12-07, R48B-8) RA3TriggerModifierFrames: the trigger modifier's frames (-1: its own)
	/// CustomSageEngine (rules 4, E228 12-11, the third cycle's L3 TOGGLE_RELOAD_UNMADE / TOGGLE_BIRTH_UNMADE: R49-25 (4), 78B830 / 79A980) RA3ReloadEntry
	/// (one a line): every weapon of its object's weapon slots in the original's order (the importer's ra3ReloadEntryLines)
	std::vector<AsciiString> m_ra3ReloadEntries;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ToggleAbilityUpdate : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ToggleAbilityUpdate, "RA3ToggleAbilityUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ToggleAbilityUpdate, RA3ToggleAbilityUpdateModuleData )

public:
	RA3ToggleAbilityUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	// RA3SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool ra3IsForPower( const RA3SpecialPowerTemplate *sp ) const override { return sp != nullptr && getRA3ToggleAbilityUpdateModuleData()->m_specialPowerTemplate == sp; }
	virtual Bool ra3CanUseAt( const Coord3D *at, Real angle ) const override;
	virtual Bool isActive() const override { return ownMachine() && RA3SpecialAbilityUpdate::isActive(); }
	virtual Bool isPowerCurrentlyInUse() const override { return FALSE; }

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

	/// the state it is in (0: the first)
	Int getState() const { return m_state; }
	/// (7CBA40) in the first of its states at once, if it is in another
	static void backToFirst( Object *obj );
	/// (R7.6) the state of an object's toggle of that power (0: the first), -1 if it has none (the interface's button)
	static Int stateOf( const Object *obj, const RA3SpecialPowerTemplate *sp );
	/// (R10.10) the scripts' events of the states an object's toggle abilities are in (LUA:)
	static void luaEventsOf( const Object *obj, std::vector<AsciiString> &out );
	/// CustomSageEngine (rules 4, R40D-5 / R40D-17; CSE_RA3_TOGGLE_FLOW_OLD) a toggle of that power unpacking or packing up: its unit stays
	/// in 96 meanwhile (RA3FsmTable's 96 goes on, as 7EEA00 for a running ability)
	static Bool ra3FlowActiveFor( const Object *obj, UnsignedInt powerID );
	/// (rules 4, R40D-5) its unit taken out of 96 by a command: that toggle's sequence called off (7EEA40 -> 773E10's abort)
	static void ra3FlowCallOffFor( Object *obj, UnsignedInt powerID );
	/// CustomSageEngine (rules 4, E187 12-07, the damage package: NBM-7 / R44C-11; 727AC0 -> 6F6040, E1 + E2: ToggleStatusSpecialAbilityUpdate
	/// shares the family's 758730 / 758550 / 774230 and 773E10) a cold level with OnEnterCancelSpecialAbilities entered: each of obj's
	/// toggles unpacking called off (ra3FlowEnd: 773E10's abort, no switch); one packing up only when its power has a reload (the data's
	/// toggles have none: they pack up on). TRUE if one was
	static Bool ra3FlowCancelForFreeze( Object *obj );
	/// CustomSageEngine (rules 4, E203 12-07, 8c TOGGLE_BIRTH_RELOAD: R47T-18 / R47T3-11, E3: 742470 then 7CB660 (state 0, caller 4D84AB) -> 7A8420,
	/// two reloads at birth, the second's time kept; the Conscript's 4 draws in its frame) the state 0's reload (ra3ReloadAll) once its
	/// weapons are made (Object::initObject), not at onObjectCreated. Not with "loadclips" (TEST-ONLY). CSE_RA3_TOGGLE_BIRTH_RELOAD_OLD=1:
	/// nothing here (onObjectCreated's, before the weapons), as before
	static void ra3BirthReload( Object *obj );
	/// (745030) put into a container: its toggle is back in its first state at once
	static void entered( Object *obj );
	static Bool ra3BirthReloadOn();	///< (E203) rules 4 unless CSE_RA3_TOGGLE_BIRTH_RELOAD_OLD=1

	virtual void trigger() override;

protected:
	virtual Bool ownMachine() const override { return kindsOn(); }
	virtual Bool countsAsAbility() const override { return ownMachine(); }
	virtual Bool keepsForLater( AIUpdateInterface *ai, const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *at, UnsignedInt options ) override;
	virtual void end( Bool over, Bool aborted ) override;

private:
	void enterState( Bool born = FALSE );	///< m_state's, out of the one before it
	Bool m_switching = FALSE;	///< (within a call)
	Bool pressOld( const RA3SpecialPowerTemplate *power, UnsignedInt options );

	/// (rules 4, E168 12-06, FIRSTMODULE) swapTo: the switch hands the object to that AI module (leaving: the old one takes swapSet)
	void applyStateOld( Int state, Bool on, AIUpdateInterface *swapTo = nullptr, Int swapSet = -1 );
	/// (rules 4, E168 12-06, FIRSTMODULE) the AI module a state names (made: AIUpdateInterface::ra3FirstModuleOn), nullptr none
	AIUpdateInterface *ra3StateAI( Int state );
	void switchToOld( Int next );
	void giveToggleBackOld();	///< (test11b T3 / T4) RECONSTITUTE_STORED_COMMAND: the unit's command again
	/// (rules 4, R40D-5 / R40D-17; CSE_RA3_TOGGLE_FLOW_OLD) the ability machine's steps: a press, the switch, the end, the call-off
	Bool ra3FlowPressOld( const RA3SpecialPowerTemplate *sp );
	void ra3FlowSwitchOld( Int next, Bool handOver, Bool atPress );
	void ra3FlowDoneOld( Bool handOver, Bool atPress );
	void ra3FlowEndOld();
	void ra3TriggeredOld();	///< the button's time and the TriggerModifier (7BBFD0's trigger)
	/// CustomSageEngine (rules 4, E145 12-04, the weapon package one: BHR-1) 7CB660's end, 7A8420: every weapon of its unit reloaded
	void ra3ReloadAll();
	/// CustomSageEngine (rules 4, E153 12-05, package 9 Kirov: BHR-4 / BHR-5 / R45C-6; 70B170 E1) a state's Module list woken (entering it:
	/// the next frame) or put to sleep for good (leaving it)
	void ra3ListWake( Int state, Bool on );
	UpdateSleepTime stepOld();	///< (R5.13 / R40D-5) the update before package 9 (unpacked, packed up)
	enum { RA3_FLOW_NONE = 0, RA3_FLOW_UNPACK = 1, RA3_FLOW_PACK = 2 };

	Int m_state;
	Int m_pending;                ///< (R5.13) the state it is unpacking / packing to, -1 none
	UnsignedInt m_pendingFrame;   ///< when it gets there
	Int m_flowStage;              ///< (rules 4, R40D-5) RA3_FLOW_NONE, _UNPACK (to switch to m_flowNext at m_flowEnd), _PACK
	Int m_flowNext;               ///< (rules 4, R40D-5) the state it switches to once unpacked
	UnsignedInt m_flowEnd;        ///< (rules 4, R40D-5) when its unpacking / packing up is over
	Bool m_ra3Swapped = FALSE;    ///< (rules 4, E168 12-06, FIRSTMODULE) the last switch handed the object to another AI module (not saved)
	Bool m_ra3LoadedOld = FALSE;  ///< (rules 4, E168 12-06, FIRSTMODULE) loaded from a save before version 5 (loadPostProcess)
};
