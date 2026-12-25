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
// RA3CaptureSpecialAbilityUpdate.h -- 1:1 module for CaptureSpecialAbilityUpdate.xsd
// (retail CaptureSpecialAbilityUpdate ctor 0x00769F60, hash 0x313998B5).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"

//-------------------------------------------------------------------------------------------------
class RA3CaptureSpecialAbilityUpdateModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
/// 1.12's CaptureSpecialAbilityUpdate (C42308): a special ability that ends in its target being its player's
class RA3CaptureSpecialAbilityUpdate : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CaptureSpecialAbilityUpdate, "RA3CaptureSpecialAbilityUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3CaptureSpecialAbilityUpdate, RA3CaptureSpecialAbilityUpdateModuleData )

public:
	RA3CaptureSpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual Bool initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *at,
		const Waypoint *way, UnsignedInt options ) override;
	virtual Bool isActive() const override { return ownMachine() ? RA3SpecialAbilityUpdate::isActive() : m_active; }
	virtual Bool isPowerCurrentlyInUse() const override { return ownMachine() ? RA3SpecialAbilityUpdate::isPowerCurrentlyInUse() : m_active; }

	virtual void startUnpacking() override;
	virtual Bool stepAnimation() override;
	virtual void startPreparing() override;
	virtual void trigger() override;
	virtual UpdateSleepTime update() override;

protected:
	virtual Bool ownMachine() const override { return kindsOn(); }
	virtual Bool countsAsAbility() const override { return ownMachine(); }
	virtual Bool step() override;
	virtual Bool inAbortRange() const override;
	virtual void end( Bool over, Bool aborted ) override;

private:
	Bool startOld( const RA3SpecialPowerTemplate *power, const Object *target );
	void stepOld();
	Bool isAnothers( const Object *target ) const;
	static void showProgress( Object *target, Real part );

	mutable Real m_flash = 0.0f;	///< (+184) goes up a third of what is done, each frame
};
