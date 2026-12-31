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

#pragma once

#include "GameLogic/Module/UpdateModule.h"

class Player;

//-------------------------------------------------------------------------------------------------
class RA3RepairUpdateModuleData : public UpdateModuleData
{
public:
	Real m_healPerSecond;
	Real m_costPercent[4];      ///< of its cost for all of its health: pristine, damaged, really damaged, rubble
	Bool m_toggleable;
	Bool m_repairableWhenDead = FALSE;

	RA3RepairUpdateModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseCostPercent(INI *ini, void *instance, void *store, const void *userData);
};

class RA3RepairUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RepairUpdate, "RA3RepairUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3RepairUpdate, RA3RepairUpdateModuleData )

public:
	RA3RepairUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3RepairUpdate *of(const Object *obj);
	/// the player's repair switch: starts (damaged, finished, not being sold) or stops it; null when it does, else why not
	/// payer: who pays for it, when it is not the owner (789CA0)
	const char *toggle( const Player *payer = nullptr );
	Bool canToggle() const;		///< (A81E50) it repairs itself, or can begin to
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;
	Bool isRepairing() const;
	/// 0x622260 (CC3 E2) / 0x789CA0 (RA3 E2): starts repair on a living or RepairableWhenDead husk.
	Bool startFromHusk( Bool freeRepair, const Player *payer = nullptr );
	void forbid() { m_forbidden = TRUE; }		///< (83C5D0) a red alert: not started any more

	virtual UpdateSleepTime update() override;
	/// (0x0070E190: repair continues at low power, but pauses while EMP'd / frozen / paralyzed under !CSE_RA3_REPAIR_SPEED_OLD)
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

private:
	const char *start();
	void stop();
	Real stepOf( const BodyModuleInterface &body ) const;
	const char *toggleOld();
	UpdateSleepTime updateOld();

	Bool m_active;
	Bool m_forbidden = FALSE;	///< (+76, read by 73E6E0)
	Player *payingPlayer() const;
	Int m_payer = -1;	///< (+56) the player who pays; -1: the owner
	Int m_cost;        ///< the money for this repair session
	Real m_owed;       ///< what it has cost that is not taken yet (less than 1)
	Real m_pendingHeal = 0.0f; ///< (0x00772480) accumulated HP waiting for the next 1-credit deduction
};
