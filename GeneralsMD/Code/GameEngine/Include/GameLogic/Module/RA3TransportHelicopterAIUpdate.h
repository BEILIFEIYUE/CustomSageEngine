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
// RA3TransportHelicopterAIUpdate.h -- SAGE 2.0 TransportHelicopterAIUpdate
// (CC3 1.9: 0x666C4A, 0x5C5169, 0x5FF629, 0x5E866D, 0x5E86A1, 0x5D70B9, 0x61C3ED, 0x66C845).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/AI.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"

//-------------------------------------------------------------------------------------------------
class RA3TransportHelicopterAIUpdateModuleData : public RA3AIUpdateModuleData
{
public:
	Bool m_flyOffMapOnUnload = FALSE;
	Int m_flyOffMap = 1;						///< FlyOffMapType: 0 CONTINUE_STRAIGHT, 1 REVERSE_DIRECTION, 2 CLOSEST_MAP_EDGE
	Real m_delay = 0.0f;						///< DelayAfterLoadingOrUnloading (seconds)

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3TransportHelicopterAIUpdate : public RA3AIUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TransportHelicopterAIUpdate, "RA3TransportHelicopterAIUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TransportHelicopterAIUpdate, RA3TransportHelicopterAIUpdateModuleData )

public:
	RA3TransportHelicopterAIUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3TransportHelicopterAIUpdate *of( const Object *obj );

	enum Flight { TAKING_OFF = 0, FLYING = 1, LANDING = 3, LANDED = 4 };
	void setFlight( Flight flight ) { m_flight = flight; }
	Bool isLanded() const { return m_flight == LANDED; }	///< (5C5478)
	UnsignedInt getDelay() const;
	Int getFlyOffMap() const { return getRA3TransportHelicopterAIUpdateModuleData()->m_flyOffMap; }
	static Bool isWantedInside( const Object *obj );

	virtual void aiDoCommand( const AICommandParms *parms ) override;
	virtual UpdateSleepTime update() override;
	virtual Bool isIdle() const override;
	virtual AIFreeToExitType getAiFreeToExit( const Object *exiter ) const override;
	virtual Bool isAllowedToAdjustDestination() const override { return m_flight != LANDED; }
	virtual Bool chooseLocomotorSet( LocomotorSetType wst ) override;

protected:
	virtual AIStateMachine *makeStateMachine() override;

private:
	void enter( StateID state, const Coord3D *where = nullptr );
	void keep( const AICommandParms &parms );

	Int m_flight = FLYING;					///< (666C4A: also when made on the ground)
	Bool m_kept = FALSE;						///< an order waits till it is up or down
	AICommandParmsStorage m_order;
	UnsignedInt m_quietSince = 0;		///< on the ground with nobody wanting in or out
};
