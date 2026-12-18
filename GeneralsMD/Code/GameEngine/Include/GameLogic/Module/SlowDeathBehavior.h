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

// FILE: SlowDeathBehavior.h /////////////////////////////////////////////////////////////////////////
// Author: Colin Day, December 2001
// Desc:   Update that will count down a lifetime and destroy object when it reaches zero
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/ModelState.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpdateModule.h"

class FXList;
class ObjectCreationList;
class WeaponTemplate;
class DamageInfo;

//-------------------------------------------------------------------------------------------------
typedef std::vector<const FXList*> FXListVec;
typedef std::vector<const ObjectCreationList*> OCLVec;
typedef std::vector<const WeaponTemplate*> WeaponTemplateVec;

//-------------------------------------------------------------------------------------------------
enum SlowDeathPhaseType CPP_11(: Int)
{
	SDPHASE_INITIAL = 0,
	SDPHASE_MIDPOINT,
	SDPHASE_FINAL,

	SD_PHASE_COUNT
};

#ifdef DEFINE_SLOWDEATHPHASE_NAMES
static const char *const TheSlowDeathPhaseNames[] =
{
	"INITIAL",
	"MIDPOINT",
	"FINAL",

	nullptr
};
static_assert(ARRAY_SIZE(TheSlowDeathPhaseNames) == SD_PHASE_COUNT + 1, "Incorrect array size");
#endif


//-------------------------------------------------------------------------------------------------
class SlowDeathBehaviorModuleData : public UpdateModuleData
{
public:
	DieMuxData				m_dieMuxData;
	Real							m_sinkRate;
	Int								m_probabilityModifier;
	Real							m_modifierBonusPerOverkillPercent;
	UnsignedInt				m_sinkDelay;
	UnsignedInt				m_sinkDelayVariance;
	Real							m_destructionAltitude;
	UnsignedInt				m_destructionDelay;
	UnsignedInt				m_destructionDelayVariance;
	FXListVec					m_fx[SD_PHASE_COUNT];
	OCLVec						m_ocls[SD_PHASE_COUNT];
	WeaponTemplateVec	m_weapons[SD_PHASE_COUNT];
	Real							m_flingForce;
	Real							m_flingForceVariance;
	Real							m_flingPitch;
	Real							m_flingPitchVariance;
	ModelConditionFlags	m_ra3DeathFlags;	///< OpenCNC (Red Alert 3, R5.11): its DeathFlags, the model conditions of this death (DEATH_1...)
	std::vector<AsciiString>	m_ra3Sounds[SD_PHASE_COUNT];	///< OpenCNC (Red Alert 3, R5.12): its sounds at each phase (all of them play)
	Bool							m_ra3Fade;				///< OpenCNC (Red Alert 3, V4 step 4): Fade: the drawable fades out, after FadeDelay over FadeTime
	UnsignedInt				m_ra3FadeTime;		///< (frames)
	UnsignedInt				m_ra3FadeDelay;		///< (frames)
	Real							m_ra3ShipSeconds;	///< OpenCNC (rules 4, E153 12-05, package 9 Kirov: NBM-13) RA3ShipSlowDeath: a ShipSlowDeath, its DestructionDelay's seconds; below 0: not one
	Real m_ra3WreckDetonate;	///< OpenCNC (rules 4, E258 12-14, WRECK_DETONATE) RA3WreckDetonate: its ProjectileUpdate's MinDetonationHeight; below 0: none
	/// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 WRECK_FALL: R52-23 = R52B-20) RA3WreckFallAccel / RA3WreckFallTerminal /
	/// RA3WreckFallDamping: that ProjectileUpdate's MoveToGround (Acceleration, TerminalVelocity, ForwardVelocityDamping as a fraction);
	/// below 0: none
	Real m_ra3WreckFallAccel;
	Real m_ra3WreckFallTerminal;
	Real m_ra3WreckFallDamping;
	UnsignedInt				m_ra3SinkDelayR4;		///< OpenCNC (rules 4, E179 12-06, MCA-1; 7C4790 E1 + E2) RA3SinkDelayR4: the original's frames (trunc(15 x s)); UINT_MAX: none
	UnsignedInt				m_ra3DestructionDelayR4;	///< (MCA-1) RA3DestructionDelayR4, the same
	UnsignedInt				m_ra3FadeDelayR4;		///< (MCA-1) RA3FadeDelayR4, the same
	Real							m_ra3SinkRatePerFrame;	///< (rules 4, E179 12-06, R32-28; 7C4E40 E2) RA3SinkRatePerFrame: the asset's SinkRate (XML / 5), a frame's sink; below 0: none

	enum
	{
		//flags used by m_maskOfLoadedEffects
		HAS_FX							= 1,
		HAS_OCL							= 2,
		HAS_WEAPON					= 4,
		HAS_NON_LOD_EFFECTS = (HAS_OCL | HAS_WEAPON)
	};
	Byte							m_maskOfLoadedEffects;	///<used to keep track of whether m_fx,m_ocls,m_weapons actually contain anything.

	SlowDeathBehaviorModuleData();
	static void buildFieldParse(MultiIniFieldParse& p);
	Bool hasNonLodEffects() const
	{
		return (m_maskOfLoadedEffects & SlowDeathBehaviorModuleData::HAS_NON_LOD_EFFECTS) != 0;
	}

private:

};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class SlowDeathBehaviorInterface
{
public:
	virtual void beginSlowDeath( const DamageInfo *damageInfo ) = 0;
	virtual Int getProbabilityModifier( const DamageInfo *damageInfo ) const = 0;
	virtual Bool isDieApplicable(const DamageInfo *damageInfo) const = 0;
};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class SlowDeathBehavior : public UpdateModule,
													public DieModuleInterface,
													public SlowDeathBehaviorInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SlowDeathBehavior, "SlowDeathBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( SlowDeathBehavior, SlowDeathBehaviorModuleData )

public:

	SlowDeathBehavior( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DIE); }

	// BehaviorModule
	virtual DieModuleInterface* getDie() override { return this; }

	// UpdateModuleInterface
	virtual UpdateSleepTime update() override;
	virtual SlowDeathBehaviorInterface* getSlowDeathBehaviorInterface() override { return this; }
	// Disabled conditions to process -- all
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }

	// DieModuleInterface
	virtual void onDie( const DamageInfo *damageInfo ) override;

	// SlowDeathBehaviorInterface
	virtual void beginSlowDeath( const DamageInfo *damageInfo ) override;
	virtual Int getProbabilityModifier( const DamageInfo *damageInfo ) const override;
	// (OpenCNC, rules 4, E153 12-05, package 9 Kirov: NBM-13) a ShipSlowDeath but under rules 4 (ra3ShipOn): never (inert, as before)
	virtual Bool isDieApplicable(const DamageInfo *damageInfo) const override { return !ra3ShipInert() && getSlowDeathBehaviorModuleData()->m_dieMuxData.isDieApplicable(getObject(), damageInfo); }
	/// OpenCNC (rules 4, E153 12-05, package 9 Kirov: NBM-13 / R46B-16; claude_docs/pkg9_1205.md) GGC_RA3_SHIP_SLOWDEATH_OLD unset
	static Bool ra3ShipOn();
	/// OpenCNC (rules 4, E270 12-16, the fifth cycle's no. 6 WRECK_FALL: R52-23 = R52B-20; 777400 -> 7BB7D0, E1; the data, E2) an OCL's
	/// INHERIT_VELOCITY on a wreck with RA3WreckFall*: its sideways speed = source's 2-D facing x source's locomotor's speed (0, or none:
	/// 0.1) x VelocityScale, and it falls from its next update (update). STAND-IN: VelocityScale taken as 1 (the data's, for both
	/// wrecks' OCLs; not imported); the locomotor's speed is its top for its damage state (the original's +0x38 "a frame's speed", E1).
	/// Nothing for an object without such a module, under rules 3, or with GGC_RA3_WRECK_FALL_OLD=1
	static void ra3WreckInherit( Object *wreck, const Object *source );

protected:

	void doPhaseStuff(SlowDeathPhaseType sdphase);
	Bool isSlowDeathActivated() const { return (m_flags & (1<<SLOW_DEATH_ACTIVATED)) != 0; }
	UnsignedInt getDestructionFrame() const { return m_destructionFrame; }

private:

	enum
	{
		SLOW_DEATH_ACTIVATED,
		MIDPOINT_EXECUTED,
		FLUNG_INTO_AIR,
		BOUNCED
	};

	UnsignedInt m_sinkFrame;							///< Frame to be sunken into the ground on
	UnsignedInt m_midpointFrame;					///< The midpoint is between .25 through life and .75 through life (eg)
	UnsignedInt m_destructionFrame;
	Real				m_acceleratedTimeScale;		///<used to speedup deaths when needed to improve game performance.
	UnsignedInt	m_flags;
	UnsignedInt	m_ra3FadeStart;	///< OpenCNC (V4 step 4): when its fade starts (only for the eye: not saved; after a load, from then)
	Bool				m_ra3ShipPending;		///< (rules 4, E153 12-05, NBM-13: 705020's +0x58) its own death due (the frame after birth)
	Real				m_ra3ShipRate[2];		///< (rules 4, E153 12-05, NBM-13: 7D1DE0's +0x4C / +0x50) its turn a frame about x, about z
	Bool m_ra3WreckDue;	///< (rules 4, E258 12-14, WRECK_DETONATE) found low: it goes off at the next update (saved, version 3)
	Bool m_ra3FallArmed = FALSE;	///< (rules 4, E270 12-16, WRECK_FALL) ra3WreckInherit handed it its sideways speed: it falls (saved, version 4)
	Real m_ra3FallSpeed = 0.0f;	///< (E270, WRECK_FALL) its fall a frame, from 0 (saved)
	Real m_ra3FallVelX = 0.0f, m_ra3FallVelY = 0.0f;	///< (E270, WRECK_FALL) its sideways speed a frame (saved)
	void ra3WreckFallStep();	///< (E270, WRECK_FALL: MoveToGround's step, as the bombs' 6EA600) a frame of its fall
	Bool ra3ShipInert() const { return getSlowDeathBehaviorModuleData()->m_ra3ShipSeconds >= 0.0f && !ra3ShipOn(); }
	void ra3ShipTurn();	///< (rules 4, NBM-13: 7D1EB0) the frame's two turns
};
