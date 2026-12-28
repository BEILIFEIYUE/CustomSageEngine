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

#include "GameLogic/Module/RA3OpenContain.h"

//-------------------------------------------------------------------------------------------------
// RA3TransportContain -- standalone 1:1 module for TransportContain.xsd (IDA 0x00794EF0)
//-------------------------------------------------------------------------------------------------
class RA3TransportContainModuleData : public RA3OpenContainModuleData
{
public:
	struct InitialPayload
	{
		AsciiString name;
		Int count;
	};

	Int m_slotCapacity;
	AsciiString m_exitBone;
	InitialPayload m_initialPayload;
	std::vector<InitialPayload> m_payloads;	///< Red Alert 3's: each InitialPayload in turn
	Real m_healthRegen;
	UnsignedInt m_exitDelay;
	Bool m_scatterNearbyOnExit;
	Bool m_orientLikeContainerOnExit;
	Bool m_resetMoodCheckTimeOnExit;
	Bool m_destroyRidersWhoAreNotFreeToExit;
	Bool m_extendedExitChecks;		///< ExtendedExitContainerChecks
	KWTransportUpgradeOverrideSpec m_kwTransportOverride;

	RA3TransportContainModuleData();

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3TransportContain : public RA3OpenContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TransportContain, "RA3TransportContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TransportContain, RA3TransportContainModuleData )

public:
	RA3TransportContain( Thing *thing, const ModuleData *moduleData );

	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;

	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;
	virtual void onContaining( Object *obj, Bool wasSelected ) override;
	virtual void onRemoving( Object *obj ) override;
	virtual UpdateSleepTime update() override;
	virtual void onObjectCreated() override;

	virtual Bool isRiderChangeContain() const override { return FALSE; }
	virtual Bool isSpecialOverlordStyleContainer() const override { return FALSE; }

	virtual Int getContainMax() const override;
	virtual Int getExtraSlotsInUse() override { return m_extraSlotsInUse; }

	virtual Bool isExitBusy() const override;
	virtual ExitDoorType reserveDoorForExit( const ThingTemplate *objType, Object *specificObject ) override;
	virtual Bool isDisplayedOnControlBar() const override { return TRUE; }
	virtual Bool canLetOut() const override;

protected:
	virtual void killRidersWhoAreNotFreeToExit( ObjectID killer ) override;
	virtual Bool isSpecificRiderFreeToExit( Object *obj );
	Bool isSpecificRiderFreeToExitOld( Object *obj );
	void putIn( const RA3TransportContainModuleData::InitialPayload &payload );
	virtual Bool isPassengerAllowedToFire( ObjectID id = INVALID_ID ) const override;

	virtual void createPayload();

	Bool m_payloadCreated;

private:
	Int m_extraSlotsInUse;
	UnsignedInt m_frameExitNotBusy;
};
