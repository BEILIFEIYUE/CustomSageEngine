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
// RA3LoseHealthUpdate.h -- CustomSageEngine (Red Alert 3, R5.10): Red Alert 3's LoseHealthUpdate (the Kirov's afterburners, the
// Dreadnought's rapid launch). While the object has all of RequiredStatus and none of ForbiddenStatus (Red Alert 3's
// statuses), it loses DamagePerSecond (in steps of a few frames), as damage that no armor takes (DeathType when it dies
// of it).
//
//   Behavior = RA3LoseHealthUpdate ModuleTag_RA3LoseHealth
//     DamagePerSecond = 200
//     RequiredStatus = GENERIC_TOGGLE_STATE
//     ForbiddenStatus = UNDER_IRON_CURTAIN
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/DamageModule.h"	// CustomSageEngine (rules 4, E153 12-05, package 9 Kirov: BHR-5) HealthTrigger's wakes

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3LoseHealthUpdateModuleData : public UpdateModuleData
{
public:
	Real m_damagePerSecond = 100.0f;
	DeathType m_deathType = DEATH_NORMAL;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;
	Real m_ra3HealthTrigger = 0.1f;	///< CustomSageEngine (rules 4, E153 12-05, BHR-5) RA3HealthTrigger (the data's, as it holds it; the schema's 10 %)

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3LoseHealthUpdate : public UpdateModule, public DamageModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LoseHealthUpdate, "RA3LoseHealthUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3LoseHealthUpdate, RA3LoseHealthUpdateModuleData )

public:
	RA3LoseHealthUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

	// CustomSageEngine (rules 4, E153 12-05, package 9 Kirov: BHR-5 / R45C-6; 6F35F0 / 6F36D0 / 6F3820 / 6F3890 E1 + E2;
	// claude_docs/pkg9_1205.md) CSE_RA3_LOSEHEALTH_TICK_OLD unset: asleep from birth; its toggle state's Module list wakes it the
	// next frame (asleep for good on leaving); DPS / 15 every frame while validated, else a look again in 15 frames; damage wakes
	// it the next frame (asleep, validated, HealthTrigger > health / max), healing (awake, health / max > HealthTrigger) keeps it
	// up or puts it to sleep for good (not validated). =1: every 5 frames from birth, as before
	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DAMAGE); }
	virtual DamageModuleInterface* getDamage() override { return this; }
	virtual void onDamage( DamageInfo *damageInfo ) override;
	virtual void onHealing( DamageInfo *damageInfo ) override;
	virtual void onBodyDamageStateChange( const DamageInfo *, BodyDamageType, BodyDamageType ) override {}
	static Bool ra3TickOn();
	/// (70B170) a toggle state's Module list naming it: on, the next frame; off, asleep for good
	static void ra3ListWake( Object *obj, Bool on );

private:
	UpdateSleepTime ra3Tick();
	Bool ra3Validated() const;
	Real ra3HealthRatio() const;
};
