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
// RA3OreMinerBehavior.h -- what a miner carries: OreMinerBehavior (Red Alert 3 1.12: 7E0340, 704280, vtable C2F568, 60 bytes).
// Its way round is its machine's (ORE_MINER_ROWS: 80FD40 / 810170).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"

#include <vector>

class AICommandParms;

//-------------------------------------------------------------------------------------------------
class RA3OreMinerBehaviorModuleData : public CreateModuleData
{
public:
	Int m_deliveryCapacity = 1000;
	UnsignedInt m_deliveryTime = LOGICFRAMES_PER_SECOND;
	std::vector<AsciiString> m_forbiddenStatus;

	RA3OreMinerBehaviorModuleData() = default;
	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3OreMinerBehavior : public CreateModule, public SupplyTruckAIInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3OreMinerBehavior, "RA3OreMinerBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3OreMinerBehavior, RA3OreMinerBehaviorModuleData )

public:
	RA3OreMinerBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3OreMinerBehavior *of( Object *obj );
	static const RA3OreMinerBehavior *of( const Object *obj );

	// CreateModuleInterface
	virtual void onCreate() override;

	/// (7622B0) a load begins, of units worth so much each
	void beginLoad( Real worth );
	/// (71C890) more of the last load, as far as there is room
	void addLoad( Int units );
	/// (7043D0) the last load is that much, as far as there is room
	void setLastLoad( Int units );
	/// (sum over +36) the units it carries
	Int getLoad() const;
	/// (74BEA0) so many units out, the first load first: what they are worth
	Real unload( UnsignedInt units );
	/// (74BE80) nothing left
	void clearLoad() { m_loads.clear(); }
	/// (723E30) the last load thrown away. Its worth in units
	Int dumpLoad();
	/// (+32; 7F3F00) the dock, a mine or a refinery, whose place it went to last
	void setLastDock( ObjectID dock ) { m_lastDock = dock; }
	ObjectID getLastDock() const { return m_lastDock; }
	/// (71C8D0) its look by its load
	void showLoad();

	// SupplyTruckAIInterface. There are no boxes: one is a load of any size
	virtual Int getNumberBoxes() const override { return isOld() ? m_numberBoxes : getLoad() > 0 ? 1 : 0; }
	virtual Int getMaxBoxes() const override { return 1; }
	virtual Bool loseOneBox() override;
	virtual Bool gainOneBox( Int remainingStock ) override;
	virtual Bool isAvailableForSupplying() const override { return !m_suspended; }
	virtual Bool isCurrentlyFerryingSupplies() const override;
	virtual Real getWarehouseScanDistance() const override;
	virtual void setForceWantingState( Bool v ) override { m_forcePending = v; }
	virtual Bool isForcedIntoWantingState() const override { return m_forcePending && !m_suspended; }
	virtual void setForceBusyState( Bool v ) override { m_forcedBusyPending = v; }
	virtual Bool isForcedIntoBusyState() const override { return m_forcedBusyPending; }
	virtual ObjectID getPreferredDockID() const override { return m_preferredDock; }
	virtual UnsignedInt getActionDelayForDock( Object *dock ) override;
	virtual Int getUpgradedSupplyBoost() const override { return 0; }
	virtual void addCargoValue( Int value ) override { if ( isOld() ) m_cargo += value; else addLoad( value ); }
	virtual Int takeCargoValue() override { if ( !isOld() ) return dumpLoad(); const Int v = m_cargo; m_cargo = 0; return v; }
	virtual Int getCargoValue() const override { return isOld() ? m_cargo : getLoad(); }

	/// (CSE_RA3_QUEUE_DOCK_OLD)
	Int takeCargoUpTo( Int most )
	{
		const Int v = most < m_cargo ? ( most > 0 ? most : 0 ) : m_cargo;
		m_cargo -= v;
		return v;
	}
	UnsignedInt getDeliveryTime() const { return getRA3OreMinerBehaviorModuleData()->m_deliveryTime; }
	Int getDeliveryCapacity() const { return getRA3OreMinerBehaviorModuleData()->m_deliveryCapacity; }
	Bool isForbiddenNow() const;

	// Hooks driven by the miner's AIUpdateInterface
	void preAIUpdate( AIUpdateInterface *ai );
	UpdateSleepTime tickLegacyMachine( AIUpdateInterface *ai );
	void postAIUpdate( AIUpdateInterface *ai );
	void onAIDoCommandBefore( AIUpdateInterface *ai, Bool &wasInExitProduction );
	void onAIDoCommandAfter( AIUpdateInterface *ai, Bool wasInExitProduction );
	void onPrivateIdle( CommandSourceType cmdSource );
	Bool onPrivateDock( AIUpdateInterface *ai, Object *dock, CommandSourceType cmdSource );

private:
	struct Load
	{
		UnsignedInt units;
		Real worth;
	};
	static Bool isOld();
	void trimLastLoad();

	std::vector<Load> m_loads;				///< (+36)
	ObjectID m_lastDock = INVALID_ID;		///< (+32)
	SupplyTruckStateMachine *m_legacyStateMachine = nullptr;	///< (CSE_RA3_MINER_OLD)
	ObjectID m_preferredDock = INVALID_ID;
	Int m_numberBoxes = 0;					///< (CSE_RA3_QUEUE_DOCK_OLD)
	Bool m_forcePending = TRUE;
	Bool m_forcedBusyPending = FALSE;
	Int m_cargo = 0;							///< (CSE_RA3_QUEUE_DOCK_OLD)
	Bool m_suspended = FALSE;
	Bool m_resumeAfter = FALSE;
};
