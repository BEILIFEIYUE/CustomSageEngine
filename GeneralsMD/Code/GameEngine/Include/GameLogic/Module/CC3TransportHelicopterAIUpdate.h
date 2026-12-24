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

// CC3TransportHelicopterAIUpdate.h -- Command & Conquer 3's transport helicopters (TransportHelicopterAIUpdate, 1.9: 66BFB's
// class: the V-35 Ox, Nod's Carryall): Zero Hour's Chinook (ChinookAIUpdate) grown up. It comes down when someone wants to
// get in or out, waits DelayAFterLoadingOrUnloading, and flies again; told to put its passengers down at a place it flies
// there, lands and lets them out; with FlyOffMapOnUnload it then leaves the map

#pragma once

#include "GameLogic/AI.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"

//-------------------------------------------------------------------------------------------------
class CC3TransportHelicopterAIUpdateModuleData : public RA3AIUpdateModuleData
{
public:
	Bool m_flyOffMapOnUnload = FALSE;
	Int m_flyOffMap = 1;						///< FlyOffMapType: 0 CONTINUE_STRAIGHT, 1 REVERSE_DIRECTION, 2 CLOSEST_MAP_EDGE
	Real m_delay = 0.0f;						///< (seconds)

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class CC3TransportHelicopterAIUpdate : public RA3AIUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3TransportHelicopterAIUpdate, "CC3TransportHelicopterAIUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3TransportHelicopterAIUpdate, CC3TransportHelicopterAIUpdateModuleData )

public:
	CC3TransportHelicopterAIUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's AI, if it is one of these
	static CC3TransportHelicopterAIUpdate *of( const Object *obj );

	/// (AI+1500) as ChinookFlightStatus; 2, its combat drop, is not used
	enum Flight { TAKING_OFF = 0, FLYING = 1, LANDING = 3, LANDED = 4 };
	void setFlight( Flight flight ) { m_flight = flight; }
	Bool isLanded() const { return m_flight == LANDED; }	///< (5C5478)
	/// (5C548B) DelayAFterLoadingOrUnloading, in frames
	UnsignedInt getDelay() const;
	Int getFlyOffMap() const { return getCC3TransportHelicopterAIUpdateModuleData()->m_flyOffMap; }
	/// (5F0D69) someone wants to get in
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
