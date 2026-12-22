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
// RA3OreMinerBehavior.h -- Standalone 1:1 RA3 OreMinerBehavior
// (OreMinerBehavior.xsd: CreateModuleData extension with DeliveryCapacity,
// DeliveryTime, and ObjectStatusValidation), decoupling RA3/Uprising miners
// from ZH SupplyTruckAIUpdate.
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

	// SupplyTruckAIInterface
	virtual Int getNumberBoxes() const override { return m_numberBoxes; }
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
	virtual void addCargoValue( Int value ) override { m_cargo += value; }
	virtual Int takeCargoValue() override { const Int v = m_cargo; m_cargo = 0; return v; }
	virtual Int getCargoValue() const override { return m_cargo; }

	// RA3 OreMiner-specific API
	Int takeCargoUpTo( Int most )
	{
		const Int v = most < m_cargo ? ( most > 0 ? most : 0 ) : m_cargo;
		m_cargo -= v;
		return v;
	}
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
	SupplyTruckStateMachine *m_legacyStateMachine = nullptr;
	ObjectID m_preferredDock = INVALID_ID;
	Int m_numberBoxes = 0;
	Bool m_forcePending = TRUE;
	Bool m_forcedBusyPending = FALSE;
	Int m_cargo = 0;
	Bool m_suspended = FALSE;
	Bool m_resumeAfter = FALSE;
};
