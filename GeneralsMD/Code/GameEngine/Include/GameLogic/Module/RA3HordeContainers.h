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

// RA3HordeContainers.h -- the containers that take infantry squads (Red Alert 3 1.12's HordeTransportContain 7E01A0,
// HordeGarrisonContain 7B3200, TunnelContain 7B54D0; Command & Conquer 3 1.9's of the same names, the same code). Red Alert 3's
// own data has none of them. The squads are CC3HordeContain's in every game that has squads.
//
//   - a squad gets in taking its own place (its TransportSlotCount, one of ContainMax); its members get in with it
//     (CC3HordeContain) and take none: what is inside, as the container counts it, is the squads and the units of their own;
//   - an order to everyone to get out goes to those: a squad's members go out before it, each through the door (782490,
//     7814C0; 63FB68, 63F996), the squad last;
//   - a member may get in when its squad is inside (707630, 707250; 5F0AED, 5FB86A);
//   - whoever is inside has the status INSIDE_GARRISON (7D3730, 7A4E30; 653F7A, 649589, 61751F, 62E245).

#pragma once

#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/RA3GarrisonContain.h"
#include "GameLogic/Module/RA3TransportContain.h"

class TunnelTracker;

//-------------------------------------------------------------------------------------------------
/** a transport */
class RA3HordeTransportContain : public RA3TransportContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3HordeTransportContain, "RA3HordeTransportContain" )
	MAKE_STANDARD_MODULE_MACRO( RA3HordeTransportContain )

public:
	RA3HordeTransportContain( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's module of this kind, if it has one
	static RA3HordeTransportContain *of( const Object *obj );
	/// whether the object is a squad's member (it takes no slot: its squad does)
	static Bool isSquadMember( const Object *obj );

	virtual UnsignedInt getContainCount() const override;
	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	virtual void exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor ) override;
	virtual void onContaining( Object *obj, Bool wasSelected ) override;
	virtual void onRemoving( Object *obj ) override;
	virtual void onDie( const DamageInfo *damageInfo ) override;
	virtual void orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly ) override;
};

//-------------------------------------------------------------------------------------------------
class RA3HordeGarrisonContainModuleData : public RA3GarrisonContainModuleData
{
public:
	Coord3D m_entryPosition;		///< (5D27B4) where one gets in and comes out at, from its middle, turned as it is
	Coord3D m_exitOffset;			///< (5D2826) where one that comes out walks to
	UnsignedInt m_exitDelay = 0;	///< (+160: 7C55F0; 5C1ED3) frames between two that come out (0: all at once)

	RA3HordeGarrisonContainModuleData();
	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
/** a building */
class RA3HordeGarrisonContain : public RA3GarrisonContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3HordeGarrisonContain, "RA3HordeGarrisonContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3HordeGarrisonContain, RA3HordeGarrisonContainModuleData )

public:
	RA3HordeGarrisonContain( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's module of this kind, if it has one
	static RA3HordeGarrisonContain *of( const Object *obj );

	virtual UnsignedInt getContainCount() const override;
	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	/// (6D64E0; 5C1ED3)
	virtual Bool isExitBusy() const override;
	virtual void exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor ) override;
	virtual void onContaining( Object *obj, Bool wasSelected ) override;
	virtual void onRemoving( Object *obj ) override;
	virtual void orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly ) override;

private:
	UnsignedInt m_exitBusyUntil;	///< (+1852)
};

//-------------------------------------------------------------------------------------------------
class RA3TunnelContainModuleData : public RA3OpenContainModuleData
{
public:
	Coord3D m_entryPosition;		///< (as a garrison's)
	Coord3D m_exitOffset;
	UnsignedInt m_exitDelay = 0;
	AsciiString m_masterObject;		///< TunnelMasterObject (+176; 1.9 +140): with it gone its network is
	Bool m_deleteRemoved = FALSE;	///< DeleteRemoved (+180; 1.9 +144): those inside go with the last of a network

	RA3TunnelContainModuleData();
	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
/** a station of a network: those inside are in the player's list (TunnelTracker, the player's +164; 1.9 +224), in at one and
	* out at any. In the originals it is a HordeGarrisonContain; what of that it uses (the way in and out, the squads) is here,
	* not the fire points, which it has none of */
class RA3TunnelContain : public RA3OpenContain, public CreateModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TunnelContain, "RA3TunnelContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TunnelContain, RA3TunnelContainModuleData )

public:
	RA3TunnelContain( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's module of this kind, if it has one
	static RA3TunnelContain *of( const Object *obj );
	/// whether it is inside a container: in it, or (a station) anywhere in its network
	static Bool holds( const Object *container, const Object *obj );

	const Coord3D &getTunnelEntryPosition() const { return getRA3TunnelContainModuleData()->m_entryPosition; }
	const Coord3D &getTunnelExitOffset() const { return getRA3TunnelContainModuleData()->m_exitOffset; }

	virtual CreateModuleInterface *getCreate() override { return this; }
	static Int getInterfaceMask() { return RA3OpenContain::getInterfaceMask() | (MODULEINTERFACE_CREATE); }

	// CreateModuleInterface
	virtual void onCreate() override;
	virtual void onBuildComplete() override;
	virtual Bool shouldDoOnBuildComplete() const override { return m_needToRunOnBuildComplete; }

	virtual void onObjectCreated() override;
	virtual void onDelete() override;
	virtual void onDie( const DamageInfo *damageInfo ) override;
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;
	virtual UpdateSleepTime update() override;

	virtual Bool isBustable() const override { return TRUE; }
	virtual Bool isDisplayedOnControlBar() const override { return TRUE; }
	virtual Bool isKickOutOnCapture() override { return FALSE; }

	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	virtual UnsignedInt getContainCount() const override;
	virtual UnsignedInt getHeroUnitsContained() const override;
	virtual const ContainedItemsList *getContainedItemsList() const override;
	virtual Bool isContained( const Object *obj ) const override;
	virtual void iterateContained( ContainIterateFunc func, void *userData, Bool reverse ) override;
	virtual void addToContainList( Object *obj ) override;
	virtual void removeFromContain( Object *obj, Bool exposeStealthUnits = FALSE ) override;
	virtual void removeAllContained( Bool exposeStealthUnits = FALSE ) override;
	virtual void killAllContained() override;
	virtual void harmAndForceExitAllContained( DamageInfo *info ) override;
	virtual void onContaining( Object *obj, Bool wasSelected ) override;
	virtual void onRemoving( Object *obj ) override;
	virtual void onSelling() override;
	virtual void orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly ) override;
	virtual void orderAllPassengersToIdle( CommandSourceType commandSource ) override;

	virtual Bool isExitBusy() const override;
	virtual void exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor ) override;

protected:
	Bool m_needToRunOnBuildComplete;	///< (+1908)
	Bool m_registered;					///< (+1909) it is one of its player's network
	ObjectID m_master;					///< (+1912) the TunnelMasterObject, if there was one as it was made
	UnsignedInt m_exitBusyUntil;

	TunnelTracker *network() const;
	void join();
	void leave( Player *owner );
	void walkOut( Object *obj );
};
