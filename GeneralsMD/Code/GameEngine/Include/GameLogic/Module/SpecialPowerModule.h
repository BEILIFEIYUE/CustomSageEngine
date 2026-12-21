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

// FILE: SpecialPowerModule.h /////////////////////////////////////////////////////////////////////
// Author: Colin Day, April 2002
// Desc:	 Special power module interface
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "Common/AudioEventRTS.h"
#include "Common/Module.h"
#include "Common/Science.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "Common/DisabledTypes.h"	// OpenCNC (rules 4, E146 12-04) RA3DisabledTypesToIgnore
#include "GameLogic/WeaponEffect.h"	// OpenCNC (rules 4, E146 12-04) RA3AreaModifierFilter

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class Object;
class SpecialPowerTemplate;
class SpecialPowerModuleData;
struct FieldParse;


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class SpecialPowerModuleInterface
{
public:

	virtual Bool isModuleForPower( const SpecialPowerTemplate *specialPowerTemplate ) const = 0;
	virtual Bool isReady() const = 0;
//  This is the althernate way to one-at-a-time BlackLotus' specials; we'll keep it commented her until Dustin decides, or until 12/10/02
//	virtual Bool isBusy() const = 0;
	virtual Real getPercentReady() const = 0;
	virtual UnsignedInt getReadyFrame() const = 0;
	virtual AsciiString getPowerName() const = 0;
	virtual const SpecialPowerTemplate* getSpecialPowerTemplate() const = 0;
	virtual ScienceType getRequiredScience() const = 0;
	virtual void onSpecialPowerCreation() = 0;
	virtual void setReadyFrame( UnsignedInt frame ) = 0;
	virtual void pauseCountdown( Bool pause ) = 0;
	virtual void doSpecialPower( UnsignedInt commandOptions ) = 0;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) = 0;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) = 0;
	virtual void doSpecialPowerUsingWaypoints( const Waypoint *way, UnsignedInt commandOptions ) = 0;
	/// OpenCNC (rules 4, E133 12-01, BTN-2's logic half: r44_result_A-cont 8.2 / 8.3) the power at more places than one (the
	/// original's 562 -> its interface's +0x3C: 709EB0, 7B6010), count of them (RA3Commands MSG_RA3_POWER with places after the
	/// first, the scenario tool's "then"; only under rules 4, GGC_RA3_SWEEP_PATHLINE_OLD not 1: SpecialPowerModule::ra3PathLineOn)
	virtual void ra3DoSpecialPowerAtPoints( const Coord3D *points, Int count, UnsignedInt commandOptions ) = 0;
	virtual void markSpecialPowerTriggered( const Coord3D *location ) = 0;
	virtual void startPowerRecharge() = 0;
	virtual const AudioEventRTS& getInitiateSound() const = 0;
	virtual Bool startsReady() const = 0;
	virtual Bool isScriptOnly() const = 0;
	virtual Bool ra3IgnoresTemporarilyBusy() const { return FALSE; }
	/// OpenCNC (rules 4, E273 12-18, CLOCK_RUNNING: R52-78 = R52C-19, 6D4AF0, E2) pause count > 0 (or shared timer held)
	virtual Bool ra3IsCountdownPaused() const { return FALSE; }
	virtual const SpecialPowerModuleData *ra3GetModuleData() const { return nullptr; }

	//If the special power launches a construction site, we need to know the final product for placement purposes.
	virtual const ThingTemplate* getReferenceThingTemplate() const = 0;
};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class SpecialPowerModuleData : public BehaviorModuleData
{
public:

	SpecialPowerModuleData();

	static void buildFieldParse(MultiIniFieldParse& p);

	const SpecialPowerTemplate *m_specialPowerTemplate;		///< pointer to the special power template
	AudioEventRTS			m_initiateSound;
	Bool							m_updateModuleStartsAttack;	///< update module determines when the special power actually starts! If true, update module is required.
	Bool							m_startsPaused; ///< Paused on creation, someone else will have to unpause (like upgrade module, or script)
	Bool							m_startsReady; ///< If true, the special power will be ready immediately, otherwise it will have a reload time on creation.
	Bool							m_scriptedSpecialPowerOnly;
	AsciiString				m_selfAttributeModifier;	///< OpenCNC (Red Alert 3, R5.9): an attribute modifier on the object itself when it triggers (AttributeModifierAffectsSelf)
	Bool							m_ra3ReturnToProducer;		///< OpenCNC (Red Alert 3, R6.6): the aircraft flies back to its airfield (ReturnToProducerSpecialPower)
	Bool							m_ra3RecallUnits;					///< OpenCNC (Red Alert 3, R6.6): the airfield's aircraft fly back to it (RecallUnitsSpecialPower)
	/// OpenCNC (Red Alert 3, R6.7): an attribute modifier on the objects around where it goes off (AttributeModifier with
	/// AttributeModifierRange: the Emperor's Rage), those of these relationships (AffectAllies: ALLIES, the player's own too)
	AsciiString				m_ra3AreaModifier;
	Real							m_ra3AreaModifierRange;
	std::vector<AsciiString> m_ra3AreaModifierAffects;
	/// OpenCNC (Red Alert 3, 2026-10-31): the object see-through this much for that long when it triggers (the
	/// TimedOpacityUpdate its ActivateModuleSpecialPower switches on: the Shinobi's smoke bomb); 0 frames: not
	Real							m_ra3SelfOpacity;
	UnsignedInt				m_ra3SelfOpacityTime;
	/// OpenCNC (rules 4, E146 12-04, spec B: SpecialPower.xsd DisabledTypesToIgnore, its +0x54; 70AB10) a new disabled type does not
	/// pause it while one of its object's disabled bits is one of these (RA3DisabledTypesToIgnore; HELD unless written)
	DisabledMaskType	m_ra3DisabledTypesToIgnore;
	/// (rules 4, E146 12-04, PPW-1: LeechRechargePercentPlayerTechTrigger / FromSpecialPower, 70AAA0) that protocol bought, it takes the
	/// charge of that lower rank power (by names: a science, a special power)
	AsciiString				m_ra3LeechTrigger;
	AsciiString				m_ra3LeechFrom;
	/// (rules 4, E146 12-04, PPW-4: AttributeModifierAffects, 737F00) what its area modifier takes, any player's
	WeaponObjectFilter	m_ra3AreaModifierFilter;
	/// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: POWER_NUGGET; R46B-17, 76B600 E1) IdleWhenStartingPower (the importer's
	/// RA3IdleWhenStartingPower: the Burst Drone's attach dummy): its AI told to idle as it triggers, under rules 4 (GGC_RA3_POWER_NUGGET_OLD)
	Bool				m_ra3IdleWhenStarting = FALSE;
	/// OpenCNC (Uprising RU1-12, Grinder): SpecialPower DisabledTypesToIgnore="TEMPORARILY_BUSY"
	Bool				m_ra3IgnoreTemporarilyBusy = FALSE;
	Int					m_ra3MaxAircraftToRecall = 0;	///< RecallUnitsSpecialPower MaxAircraftToRecall (0 = unlimited)
	Bool				m_ra3PlayReturnVoice = FALSE;	///< RecallUnitsSpecialPower PlayReturnVoiceFromRecalledUnit
	Int					m_ra3ObjectFilterDistType = 0;	///< ObjectFilterDistType (0=CENTER_2D, 1=CIRCLE; 0x709FF0)
	Bool				m_ra3HasCanAffectFilter = FALSE;
	WeaponObjectFilter	m_ra3CanAffectFilter;			///< SpecialPower CanAffectObjectFilter (0x00709FD0 / 0x00AB2450)
	AsciiString			m_ra3SetModelCondition;			///< SpecialPower SetModelCondition (e.g. USER_7 on Javelin RadarLock)
	UnsignedInt			m_ra3SetModelConditionTime = 0;	///< SpecialPower SetModelConditionTime (logic frames)
};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class SpecialPowerModule : public BehaviorModule,
													 public SpecialPowerModuleInterface
{

	MEMORY_POOL_GLUE_ABC( SpecialPowerModule )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( SpecialPowerModule, SpecialPowerModuleData )

public:

	SpecialPowerModule( Thing* thing, const ModuleData* moduleData );

	static Int getInterfaceMask() { return MODULEINTERFACE_SPECIAL_POWER; }

	// BehaviorModule
	virtual SpecialPowerModuleInterface* getSpecialPower() override { return this; }
	virtual const SpecialPowerModuleData *ra3GetModuleData() const override { return getSpecialPowerModuleData(); }

	virtual Bool isModuleForPower( const SpecialPowerTemplate *specialPowerTemplate ) const override;	///< is this module for the specified special power
	virtual Bool isReady() const override; 						///< is this special power available now
//  This is the althernate way to one-at-a-time BlackLotus' specials; we'll keep it commented her until Dustin decides, or until 12/10/02
//	Bool isBusy() const { return FALSE; }

	virtual Real getPercentReady() const override;		///< get the percent ready (1.0 = ready now, 0.5 = half charged up etc.)

	virtual UnsignedInt getReadyFrame() const override;		///< get the frame at which we are ready
	virtual AsciiString getPowerName() const override;
	void syncReadyFrameToStatusQuo();

	virtual const SpecialPowerTemplate* getSpecialPowerTemplate() const override;
	virtual ScienceType getRequiredScience() const override;

	virtual void onSpecialPowerCreation() override;	// called by a create module to start our countdown
	//
	// The following methods are for use by the scripting engine ONLY
	//

	virtual void setReadyFrame( UnsignedInt frame ) override;
	UnsignedInt getReadyFrame() { return m_availableOnFrame; }// USED BY PLAYER TO KEEP RECHARGE TIMERS IN SYNC
	virtual void pauseCountdown( Bool pause ) override;

	//
	// the following methods should be *EXTENDED* for any special power module implementations
	// and carry out the special power executions
	//
	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerUsingWaypoints( const Waypoint *way, UnsignedInt commandOptions ) override;
	/// OpenCNC (rules 4, E133 12-01, BTN-2's logic half: r44_result_A-cont 8.2) at more places than one: the original's base
	/// (7B6010) hands the list whole to its "use" (76B600); ours each place in turn, no angle (doSpecialPowerAtLocation; STAND-IN:
	/// no class of ours takes a list). OCLSpecialPower: its path line (709EB0)
	virtual void ra3DoSpecialPowerAtPoints( const Coord3D *points, Int count, UnsignedInt commandOptions ) override;

	/**
	 Now, there are special powers that require some preliminary processing before the actual
	 special power triggers. When the ini setting "UpdateModuleStartsAttack" is true, then
	 the update module will call the doSpecialPower a second time. This function then resets
	 the power recharge, and tells the scriptengine that the attack has started.

	 A good example of something that uses this is the Black Lotus - capture building hack attack.
	 When the user initiates the attack, the doSpecialPower is called, which triggers the update
	 module. The update module then orders the unit to move within range, and it isn't until the
	 hacker start the physical attack, that the timer is reset and the attack technically begins.
	*/
	virtual void markSpecialPowerTriggered( const Coord3D *location ) override;

	/** start the recharge process for this special power. public because some powers call it repeatedly.
	*/
	virtual void startPowerRecharge() override;
	virtual const AudioEventRTS& getInitiateSound() const override;

	virtual Bool startsReady() const override;
	virtual Bool isScriptOnly() const override;
	virtual Bool ra3IgnoresTemporarilyBusy() const override { return getSpecialPowerModuleData()->m_ra3IgnoreTemporarilyBusy; }
	virtual Bool ra3IsCountdownPaused() const override;

	//If the special power launches a construction site, we need to know the final product for placement purposes.
	virtual const ThingTemplate* getReferenceThingTemplate() const override { return nullptr; }

	/// OpenCNC (rules 4, E114 11-30, the special-power target validity package; claude_docs/sptpkg_1130.md, r43_result_A 4.0-4.2)
	/// the original's per-unit check of a power command (7D9910 at a place, 7D9C50 at an object, 7D9DB0 none), the parts asked
	/// nowhere else, in its order: FALSE (and why) when the command is to be dropped (no recharge, no cost). For the command paths
	/// only (RA3Commands, RA3Orders), never the modules (the original's scripts do not go through it). loc: a place (its z the
	/// ground's), else target: an object, else none. TRUE outside rules 4 and for a power without the importer's RA3TargetType.
	/// (E114 round 2, STP-12: the human interface's TargetType misfit only logged; E121 11-30, STP-20: removed with BTN-3, every
	/// command's TargetType asked alike)
	/// (rules 4, E133 12-01, R44A-16; GGC_RA3_SP_MULTIPOINT_OLD) only83FA00: a command at more places than one (the original's
	/// 562: 8051A0 drops the place checks' answer, 838460 / 805230 E2): only 7204C0's part (70A610's, CLONED / OUT_OF_PHASE), as
	/// 7176C0 -> 83FA00 asks it at the first place; loc and target not looked at
	static Bool ra3TargetValid( const Object *user, const SpecialPowerTemplate *sp, const Coord3D *loc, const Object *target, const char **why,
								Bool only83FA00 = FALSE );
	/// OpenCNC (rules 4, E133 12-01, BTN-2's logic half / R44A-15) a command's places after the first go to the power
	/// (ra3DoSpecialPowerAtPoints), the path line from two, one place makes nothing: a Red Alert 3 game of rules 4 and
	/// GGC_RA3_SWEEP_PATHLINE_OLD not 1
	static Bool ra3PathLineOn();
	/// (rules 4, E133 12-01, R44A-16) a command at more places than one is not checked per place (ra3TargetValid's only83FA00): a
	/// Red Alert 3 game of rules 4 and GGC_RA3_SP_MULTIPOINT_OLD not 1
	static Bool ra3PointsUncheckedOn();
	/// OpenCNC (rules 4, E146 12-04, the chrono / protocol package: claude_docs/chronopkg_1204.md) a Red Alert 3 game of rules 4 with the
	/// switch not 1: GGC_RA3_PP_DISABLEPAUSE_OLD (spec B), GGC_RA3_PP_LEECH_OLD (PPW-1), GGC_RA3_PP_AREAMOD_FILTER_OLD (PPW-4)
	static Bool ra3DisablePauseOn();
	static Bool ra3LeechOn();
	static Bool ra3AreaFilterOn();
	/// OpenCNC (rules 4, E256 12-14, the fourth cycle's no. 6 SP_DISABLED_GATE: R51-16 = R51B-52, 70AB10 / 6EBA40, E2) a Red Alert 3 game of
	/// rules 4 with GGC_RA3_SP_DISABLED_GATE_OLD not 1: a power's command meets the original's disabled gate (ra3GateBlocks), and a press in
	/// the frozen time is dropped (AIUpdateInterface::ra3KeepPowerOrder)
	static Bool ra3DisabledGateOn();
	/// OpenCNC (rules 4, E248 12-13, the third cycle's group 2 no. 18: BUILT_POWER_CHARGE; R50-12, r50_result_D: 775270 -> 6FB280 -> 737EE0
	/// -> 720300 at a player's building's finish, E2 + E1) a Red Alert 3 game of rules 4 with GGC_RA3_BUILT_POWER_CHARGE_OLD not 1
	static Bool ra3BuiltChargeOn();
	/// (E248, BUILT_POWER_CHARGE) a building put down under construction is finished (RA3StructureUnpackUpdate::complete): each of its
	/// powers that its constructor did not start (not a shared timer) starts its charge now, as the constructor does for one made whole
	static void ra3ChargeOnBuilt( Object *obj );
	/// OpenCNC (rules 4, E271 12-16, the fifth cycle's no. 7 SHARED_SYNC_BUILT: R52-38 = R52B-12 / -14, ppm52: the entry makers 845430 /
	/// 8455D0 are called by 720300 only, whose callers are 737EA0 (a SPELL_BOOK's making), 737EC0 (the waking of one with 134) and 737EE0
	/// (the finish of one without); the PlayerPowerManager makes none, E2 + E1; E248-D3) a Red Alert 3 game of rules 4 with
	/// GGC_RA3_SHARED_SYNC_BUILT_OLD not 1 and ra3BuiltChargeOn: a shared timer's entry of a building put down under construction is
	/// made at its finish (ra3ChargeOnBuilt) when its player has none, not at the module's making; without an entry the module is not
	/// ready and asking makes none; the entry of a power no source is left of is taken out (Player::ra3UpdateSharedPowerTimers)
	static Bool ra3SharedBuiltOn();
	/// OpenCNC (rules 4, E271 12-16, PP_SHAREDPAUSE: R52B-13 / PPW-7 / R45A-5, pp45 6E40E0 -> 83EBB0, E2) a Red Alert 3 game of rules 4
	/// with GGC_RA3_PP_SHAREDPAUSE_OLD not 1: a shared timer with sources of which none may be used stands still
	/// (Player::ra3UpdateSharedPowerTimers)
	static Bool ra3SharedPauseOn();
	/// (E271, PP_SHAREDPAUSE; 6E4070 -> 70AA40, E1 + E2: the owner not dead, its disabled word 0, not DESTROYED, 70A610) its object may
	/// use it now as a source of its shared timer: alive, no disabled type at all (HELD too), its conditions met. STAND-IN: 70AA40's
	/// owner bit +0x471.0 and byte +0x300 are not named: ours "being sold"
	Bool ra3SharedSourceUsable() const;
	/// (E271) GGC_RA3_SHARED_TIMER_LOG=1: a shared entry made at a finish, taken out, held, a line each (prints only)
	static Bool ra3SharedTimerLog();
	/// (spec B: 6DD730(1) -> 70AB10) a new disabled type on its object, which has these disabled bits now: paused unless one of them is
	/// one it ignores (RA3DisabledTypesToIgnore)
	Bool ra3PausesFor( const DisabledMaskType &flags ) const;
	/// (PPW-1: 70AAA0 -> 6EC980) that science bought: when it is its trigger, its ready frame from the lower rank's
	void ra3Leech( ScienceType science );
	/// (PPW-1: the interface's +0x1C) this charge's frames: m_ra3ChargeFrames, else its template's
	UnsignedInt ra3TotalFrames() const;
	/// (rules 4, E133 12-01, SWP12; a STAND-IN till the AI sends two places) TRUE while RA3Orders carries out an AI player's power
	/// at a place: a path-line power at one place is made as before for it (our AI sends the sweep one place; the original's AI
	/// two, 899060 / 8A5670 562, and it is made)
	static Bool s_ra3FromAI;

protected:

	Bool initiateIntentToDoSpecialPower( const Object *targetObj, const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions );
	void triggerSpecialPower( const Coord3D *location );
	Bool ra3CanAfford() const;	///< OpenCNC (Red Alert 3, R5.9)
	Bool isBlockedByDisabled() const;	///< OpenCNC (R5.13): whether being disabled stops it (Red Alert 3: not HELD)
	/// OpenCNC (rules 4, E256 12-14, SP_DISABLED_GATE) the disabled gate of a command to it (doSpecialPower*): ra3DisabledGateOn: 70AB10's
	/// (ra3PausesFor: a disabled bit and none it ignores -> refused); else isBlockedByDisabled, as before
	Bool ra3GateBlocks() const;
	/// OpenCNC (Red Alert 3, R11.2 (7)): its power's conditions on its user and on the target (nullptr: none) allow it now
	/// (SpecialPowerTemplate::ra3UserAllows, ra3TargetAllows)
	Bool ra3ConditionsAllow( const Object *target ) const;
	/// OpenCNC (rules 4, E114 11-30, SPT-10) a shared timer of Red Alert 3's (SpecialPowerTemplate::ra3SharedSync): its player's
	/// entry made when the module is made or its object finished (720300), if the player has none; FALSE when it is not one
	Bool ra3SharedSyncOnCreation();
	/// OpenCNC (rules 4, E114 11-30, SPT-9) its ReloadTime in frames: (Int)(RA3ReloadSeconds x 15.0f) (ra3ReloadTruncOn), else the
	/// template's
	Int ra3ReloadFrames() const;
	static Bool ra3ReloadTruncOn( const SpecialPowerTemplate *sp );
	void createViewObject( const Coord3D *location );
	void resolveSpecialPower();
	void aboutToDoSpecialPower( const Coord3D *location );

	UnsignedInt m_availableOnFrame;			///< on this frame, this special power is available
	Int m_pausedCount;									///< Reference count of sources pausing me
	UnsignedInt m_pausedOnFrame;
	Real m_pausedPercent;
	UnsignedInt m_ra3ChargeFrames;	///< OpenCNC (Red Alert 3, R6.10 (4)): how long this charge takes (its attribute modifiers'); 0: the template's

};
