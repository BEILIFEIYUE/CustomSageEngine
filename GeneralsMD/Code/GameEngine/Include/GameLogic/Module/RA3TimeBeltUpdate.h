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
// RA3TimeBeltUpdate.h -- OpenCNC (Red Alert 3, R5.9): Red Alert 3's StoreCurrentStateUpdate and
// ReconstituteStateSpecialAbility together (Tanya's time belt). Every SnapshotInterval it notes where the object is
// and its health, for the last MaxTime; its special power puts it back as it was TimeStepsBack ago (or as long ago as
// it has noted), with LeaveFX where it was and ReturnFX where it comes back, and the attribute modifier Modifier.
//
//   Behavior = RA3TimeBeltUpdate ModuleTag_RA3TimeBelt
//     SpecialPowerTemplate = RA3_SpecialPower_TimeBelt
//     SnapshotInterval = 250
//     MaxTime = 5000
//     TimeStepsBack = 10000
//     LeaveFX = FX_TanyaTimeWarp
//     ReturnFX = FX_TanyaTimeWarp
//     Modifier = AttributeModifier_TimeBelt
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/SpecialPowerUpdateModule.h"

#include <vector>

class FXList;
class SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3TimeBeltUpdateModuleData : public UpdateModuleData
{
public:
	const SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	UnsignedInt m_interval = 8;         ///< frames
	UnsignedInt m_intervalR4 = UINT_MAX;	///< OpenCNC (rules 4, E179 12-06, R45C-18) SnapshotIntervalR4: SleepTime as the original's frames (trunc); UINT_MAX: none
	UnsignedInt m_maxTime = 150;
	UnsignedInt m_stepsBack = 300;
	const FXList *m_leaveFX = nullptr;
	const FXList *m_returnFX = nullptr;
	AsciiString m_modifier;

	UnsignedInt m_abilityOptions[2] = { 0, 0 };	///< (the BUSY package, B4) Options' bits (AbilityOptions; for M-13)
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3TimeBeltUpdate : public SpecialPowerUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TimeBeltUpdate, "RA3TimeBeltUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TimeBeltUpdate, RA3TimeBeltUpdateModuleData )

public:
	RA3TimeBeltUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual SpecialPowerUpdateInterface *getSpecialPowerUpdateInterface() override { return this; }

	// SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isSpecialAbility() const override { return TRUE; }
	virtual Bool isSpecialPower() const override { return TRUE; }
	virtual Bool isActive() const override { return FALSE; }
	virtual CommandOption getCommandOption() const override { return (CommandOption)0; }
	virtual Bool doesSpecialPowerHaveOverridableDestinationActive() const override { return FALSE; }
	virtual Bool doesSpecialPowerHaveOverridableDestination() const override { return FALSE; }
	virtual void setSpecialPowerOverridableDestination( const Coord3D * ) override {}
	virtual Bool isPowerCurrentlyInUse( const CommandButton * = nullptr ) const override { return FALSE; }

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

private:
	struct Snapshot
	{
		UnsignedInt frame;
		Coord3D pos;
		Real health;
	};
	std::vector<Snapshot> m_snapshots;    ///< oldest first
};
