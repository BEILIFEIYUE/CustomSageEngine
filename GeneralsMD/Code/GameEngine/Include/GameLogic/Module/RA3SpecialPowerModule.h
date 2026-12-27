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
// RA3SpecialPowerModule.h -- Red Alert 3's SpecialPowerModule (1:1 module for
// SpecialPower.xsd, completely independent of Zero Hour SpecialPowerModule).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AudioEventRTS.h"
#include "Common/DisabledTypes.h"
#include "Common/Module.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/RA3ObjectFilter.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"

#include <vector>

class Object;
class RA3PlayerTech;
class RA3SpecialPowerTemplate;
class ThingTemplate;
class Waypoint;
struct FieldParse;

//-------------------------------------------------------------------------------------------------
class RA3SpecialPowerUpdateInterface
{
public:
	virtual ~RA3SpecialPowerUpdateInterface() {}
	virtual Bool initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) = 0;
	virtual Bool isSpecialAbility() const = 0;
	virtual Bool isSpecialPower() const = 0;
	virtual Bool isActive() const = 0;
	virtual Bool doesSpecialPowerUpdatePassScienceTest() const { return TRUE; }
	virtual Bool isPowerCurrentlyInUse() const = 0;
	virtual Bool ra3IsForPower( const RA3SpecialPowerTemplate *specialPowerTemplate ) const = 0;
	/// (its +24, for 7204C0) may the power be used at the place, turned so (INVALID_ANGLE: no turn asked for); nullptr: nowhere
	virtual Bool ra3CanUseAt( const Coord3D *at, Real angle ) const { return TRUE; }
};

//-------------------------------------------------------------------------------------------------
class RA3SpecialPowerModuleData : public BehaviorModuleData
{
public:
	RA3SpecialPowerModuleData();

	static void buildFieldParse(MultiIniFieldParse &p);

	const RA3SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	AudioEventRTS m_initiateSound;
	Bool m_updateModuleStartsAttack = FALSE;
	Bool m_startsPaused = FALSE;
	Bool m_startsReady = FALSE;
	Bool m_scriptedSpecialPowerOnly = FALSE;
	AsciiString m_selfAttributeModifier;
	AsciiString m_areaModifier;
	Real m_areaModifierRange = 0.0f;
	std::vector<AsciiString> m_areaModifierAffects;
	DisabledMaskType m_disabledTypesToIgnore;
	AsciiString m_leechTrigger;
	AsciiString m_leechFrom;
	RA3ObjectFilter m_areaModifierFilter;
	Bool m_idleWhenStarting = FALSE;
	Bool m_ignoreTemporarilyBusy = FALSE;
	Int m_objectFilterDistType = 0;
	Bool m_hasCanAffectFilter = FALSE;
	RA3ObjectFilter m_canAffectFilter;
	AsciiString m_setModelCondition;
	UnsignedInt m_setModelConditionTime = 0;
	UnsignedInt m_setModelConditionMs = 0;		///< (what it is made of; 0: not known)
};

//-------------------------------------------------------------------------------------------------
class RA3SpecialPowerModule : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SpecialPowerModule, "RA3SpecialPowerModule" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SpecialPowerModule, RA3SpecialPowerModuleData )

public:
	RA3SpecialPowerModule( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return 0; }

	virtual Bool isModuleForPower( const RA3SpecialPowerTemplate *specialPowerTemplate ) const;
	virtual Bool isReady() const;
	virtual Real getPercentReady() const;
	UnsignedInt getReadyFrame() const;
	UnsignedInt getReadyFrame() { return m_availableOnFrame; }
	AsciiString getPowerName() const;
	const RA3SpecialPowerTemplate *getSpecialPowerTemplate() const;
	const RA3PlayerTech *getRequiredPlayerTech() const;
	void onSpecialPowerCreation();
	virtual void onObjectCreated() override;
	void onPlayerTechUnlocked();
	void setReadyFrame( UnsignedInt frame );
	void setReadyNow();
	void pauseCountdown( Bool pause );
	virtual void doSpecialPower( UnsignedInt commandOptions );
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions );
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions );
	virtual void doSpecialPowerUsingWaypoints( const Waypoint *way, UnsignedInt commandOptions );
	virtual void doSpecialPowerAtPoints( const Coord3D *points, Int count, UnsignedInt commandOptions );
	/// recharge: FALSE: its ability starts it at its end (StartRechargeOnExit)
	void markSpecialPowerTriggered( const Coord3D *location, Bool recharge = TRUE );
	void startPowerRecharge( Real part = 1.0f );
	void firedByScriptIsOver() { m_firedByScript = FALSE; }		///< (its slot 21, 773E10)
	const AudioEventRTS &getInitiateSound() const;
	/// the owner's voice for this power, from the template's four voice names at firstSlot (0: when ordered, 4: when it starts);
	/// nullptr: none
	const AudioEventRTS *getNamedVoice( Int firstSlot ) const;
	/// the owner answers when the power is ordered, not when it starts (GGC_RA3_ABILITY_VOICE_CLICK_OLD=1: as before)
	static Bool ra3ClickVoiceOn();
	static Bool ra3VoiceSwitch( const char *old );	///< Red Alert 3 (not Command & Conquer 3), and the switch not 1
	Bool startsReady() const;
	Bool isScriptOnly() const;
	virtual const ThingTemplate *getReferenceThingTemplate() const { return nullptr; }

	Bool ignoresTemporarilyBusy() const { return getRA3SpecialPowerModuleData()->m_ignoreTemporarilyBusy; }
	Bool isCountdownPaused() const;
	const RA3SpecialPowerModuleData *getSpecialPowerData() const { return getRA3SpecialPowerModuleData(); }

	static RA3SpecialPowerModule *fromBehavior( BehaviorModule *bm );
	static const RA3SpecialPowerModule *fromBehavior( const BehaviorModule *bm );
	static Bool isUpdateForPower( const BehaviorModule *m, const RA3SpecialPowerTemplate *sp );

	static Bool ra3TargetValid( const Object *user, const RA3SpecialPowerTemplate *sp, const Coord3D *loc, const Object *target, const char **why,
								Bool only83FA00 = FALSE, Real angle = INVALID_ANGLE );
	static Bool ra3PathLineOn();
	static Bool ra3PointsUncheckedOn();
	static Bool ra3DisablePauseOn();
	static Bool ra3LeechOn();
	static Bool ra3AreaFilterOn();
	static Bool ra3DisabledGateOn();
	static Bool ra3BuiltChargeOn();
	static void ra3ChargeOnBuilt( Object *obj );
	static Bool ra3SharedBuiltOn();
	static Bool ra3SharedPauseOn();
	Bool ra3SharedSourceUsable() const;
	static Bool ra3SharedTimerLog();
	Bool ra3PausesFor( const DisabledMaskType &flags ) const;
	void ra3Leech( const RA3PlayerTech *tech );
	UnsignedInt ra3TotalFrames() const;
	/// (0x6EBA20, 0x70A610) its GameDependency is not asked for (PLAYER_UNIT_TYPE_SPECIAL_POWER_IGNORE_REQUIREMENTS)
	void setIgnoreRequirements( Bool ignore ) { m_ignoreRequirements = ignore; }
	Bool ignoresRequirements() const { return m_ignoreRequirements; }

	/// (7176C0) an order for the user's power; FALSE: not taken
	static Bool usableAt( const Object *user, const RA3SpecialPowerTemplate *sp, const Coord3D *at, Real angle );	///< (83FA00)
	static Bool order( Object *user, const RA3SpecialPowerTemplate *sp, Object *target, const Coord3D *at, Real angle, UnsignedInt options, Bool unasked = FALSE );
	virtual Bool ra3CanUse( const Coord3D *at ) const;		///< (7204C0) ready or not
	Bool ra3UpdateAllows( const Coord3D *at, Real angle ) const;		///< (7204C0's last question)
	Bool meetsRequirements( Bool moneyToo ) const;			///< (70A610)
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;
	static Bool ra3ChargeOn();
	static Bool ra3FireOn();

	static Bool s_ra3FromAI;

protected:
	virtual void onTriggerSpecialPower( const Coord3D *location ) { (void)location; }

	static Bool ownerComesLast();
	void beginClock();
	void startCounting();
	void startSharedClock( Player *player );
	UnsignedInt reloadFrames() const;
	UnsignedInt chargeFrames() const;
	UnsignedInt sharedFrames() const;
	void begin( Object *target, const Coord3D *at, UnsignedInt options );
	void fire( const Coord3D *at, const Coord3D *fxAt );
	void giveTo( Object *target );
	void giveAround( const Coord3D *at );
	void triggerSpecialPower( const Coord3D *location, Bool recharge = TRUE );
	Bool ra3CanAfford() const;
	Bool isBlockedByDisabled() const;
	Bool ra3GateBlocks() const;
	Bool ra3ConditionsAllow( const Object *target ) const;
	Bool ra3SharedSyncOnCreation();
	Int ra3ReloadFrames() const;
	static Bool ra3ReloadTruncOn( const RA3SpecialPowerTemplate *sp );

	// RA3SpecialPowerModuleOld.inl
	void constructOld();
	void setReadyFrameOld( UnsignedInt frame );
	void onSpecialPowerCreationOld();
	void onPlayerTechUnlockedOld();
	Bool isReadyOld() const;
	Real getPercentReadyOld() const;
	UnsignedInt getReadyFrameOld() const;
	void startPowerRechargeOld();
	Bool initiateIntentToDoSpecialPowerOld( const Object *targetObj, const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions );
	void triggerSpecialPowerOld( const Coord3D *location, Bool recharge );
	void createViewObject( const Coord3D *location );
	void aboutToDoSpecialPower( const Coord3D *location );
	Bool ra3SharedSourceUsableOld() const;
	static void chargeOnBuiltOld( Object *obj );
	void doSpecialPowerOld( UnsignedInt commandOptions );
	void doSpecialPowerAtObjectOld( Object *obj, UnsignedInt commandOptions );
	void doSpecialPowerAtLocationOld( const Coord3D *loc, Real angle, UnsignedInt commandOptions );
	void doSpecialPowerAtPointsOld( const Coord3D *points, Int count, UnsignedInt commandOptions );

	UnsignedInt m_availableOnFrame = 0;
	Int m_pausedCount = 0;
	UnsignedInt m_pausedOnFrame = 0;
	Real m_pausedPercent = 0.0f;
	UnsignedInt m_chargeFrames = 0;
	Bool m_ignoreRequirements = FALSE;
	Bool m_firedByScript = FALSE;			///< (+64) not ready till it is over
};
