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
// RA3SecondaryDamageTracker.h -- OpenCNC (Red Alert 3, R5.10): Red Alert 3's SecondaryDamageTracker, the cold the
// Cryocopter's beam and the Cryo satellite put into an object (a weapon's SecondaryDamageNugget: the SecondaryDamage
// effect, WeaponEffect.h). What comes in adds up (up to MaxDamageClamp times the full health) and goes down by
// DissipateAmount every UpdateDuration. Each Effect is a part of the full health: with that much or more the object
// has that effect's attribute modifier (the highest one reached; the lower ones slow it, the last freezes it: speed
// and rate of fire 0, UNDER_FROZEN); with DISABLE it is shut down while there (the engine's DISABLED_SUBDUED, which
// Red Alert 3's objects do not otherwise get: no subdual damage), with ARMOR it has the SECONDARY_DAMAGE armor set
// (CryoBeamFrozenArmor: most hits shatter it). Nothing comes in while it has one of ForbiddenStatus (Red Alert 3's
// statuses: UNDER_IRON_CURTAIN).
// (rules 4, E187 12-07, the damage package: NBM-7 / R44C-11; 7CEAB0, E1 + E2) An Effect may also say CANCEL (OnEnterCancelSpecialAbilities:
// entering it, the object's abilities unpacking .. packing up are called off) and DIE (Options DIE_ON_ENTER: entering it, the object dies,
// UNRESISTABLE, SHATTERED: the Burst drone, the point-defence drone). GGC_RA3_SDT_ENTER_OLD=1: neither
//
//   Behavior = RA3SecondaryDamageTracker ModuleTag_RA3SecondaryDamage
//     UpdateDuration = 1000
//     DissipateAmount = 25
//     MaxDamageClamp = 200%
//     Effect = 0.2 AttributeModifer_CryoBeam_02
//     Effect = 1.0 AttributeModifer_CryoBeam_10 DISABLE ARMOR
//     ForbiddenStatus = UNDER_IRON_CURTAIN
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3SecondaryDamageTrackerModuleData : public UpdateModuleData
{
public:
	struct Effect
	{
		Real fraction = 1.0f;       ///< of the full health
		AsciiString modifier;       ///< an AttributeModifier, or empty
		Bool disable = FALSE;
		Bool armor = FALSE;
		Bool cancel = FALSE;	///< (rules 4, E187 12-07, NBM-7) OnEnterCancelSpecialAbilities ("CANCEL")
		Bool die = FALSE;	///< (rules 4, E187 12-07, NBM-7) Options DIE_ON_ENTER ("DIE")
	};
	UnsignedInt m_updateFrames = 30;
	Real m_dissipate = 0.0f;
	Real m_maxClamp = 1.25f;
	std::vector<Effect> m_effects;      ///< by fraction, low to high
	std::vector<AsciiString> m_forbiddenStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseEffect(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3SecondaryDamageTracker : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SecondaryDamageTracker, "RA3SecondaryDamageTracker" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SecondaryDamageTracker, RA3SecondaryDamageTrackerModuleData )

public:
	RA3SecondaryDamageTracker( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's tracker, if it has one
	static RA3SecondaryDamageTracker *of(const Object *obj);
	/// that much secondary damage into the object (nothing without a tracker)
	static void add(Object *obj, Real amount);
	/// (rules 4 in use, S-11; test16-2 B1, E3) the frames the object has been frozen (its DISABLE effect on) since it was
	/// made, one going on counted up to this frame; 0 without a tracker (JetAIUpdate's reload on the pad leaves them out)
	static UnsignedInt frozenFrames(const Object *obj);

	Real getAmount() const { return m_amount; }

	virtual UpdateSleepTime update() override;
	/// (the cold goes while it is frozen: shut down by it)
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }

private:
	void setLevel(Int level);           ///< from one effect to another (-1: none)
	Int levelFor(Real amount) const;

	Real m_amount = 0.0f;
	Int m_level = -1;
	Bool m_frozen = FALSE;				///< (S-11) its DISABLE effect on since m_frozenSince
	UnsignedInt m_frozenSince = 0;
	UnsignedInt m_frozenTotal = 0;		///< (S-11) the frames of its DISABLE effects that have ended
};
