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

class Waypoint;
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/WeaponEffect.h"

class SageFXList;
class RA3ObjectCreationList;
class RA3StoreObjectsSpecialPower;
class RA3TeleportStoredObjectsUpdate;

//-------------------------------------------------------------------------------------------------
// RA3TeleportStoredObjectsSpecialPower -- 1:1 module for TeleportStoredObjectsSpecialPower.xsd
//-------------------------------------------------------------------------------------------------
class RA3TeleportStoredObjectsSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	Int m_linkID = 0;                 ///< StoreObjectsLinkID
	WeaponObjectFilter m_filter;      ///< CanAffectObjectFilter
	const RA3ObjectCreationList *m_ocl = nullptr;
	AsciiString m_teleportOCL;        ///< Deferred beacon OCL name for Chronal Rift
	const SageFXList *m_initiateFX = nullptr;
	Bool m_riftTeleport = FALSE;      ///< Chronal Rift stage-2 power (inert when CSE_RA3_PP_RIFT_TELEPORT_OLD=1)
	UnsignedInt m_swapDelay = 0;      ///< Legacy rules-3 fallback delay frames

	RA3TeleportStoredObjectsSpecialPowerModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3TeleportStoredObjectsSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TeleportStoredObjectsSpecialPower, "RA3TeleportStoredObjectsSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TeleportStoredObjectsSpecialPower, RA3TeleportStoredObjectsSpecialPowerModuleData )

public:
	RA3TeleportStoredObjectsSpecialPower( Thing *thing, const ModuleData *moduleData );

	virtual Bool isModuleForPower( const RA3SpecialPowerTemplate *specialPowerTemplate ) const override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;

	static RA3TeleportStoredObjectsSpecialPower *findByLink( const Object *obj, Int link );
	Int linkID() const { return getRA3TeleportStoredObjectsSpecialPowerModuleData()->m_linkID; }
	const RA3TeleportStoredObjectsSpecialPowerModuleData *data() const { return getRA3TeleportStoredObjectsSpecialPowerModuleData(); }

	RA3StoreObjectsSpecialPower *linkedStore() const;
	RA3TeleportStoredObjectsUpdate *linkedUpdate() const;

private:
	void doSpecialPowerAtObjectOld( Object *obj, UnsignedInt commandOptions );
	void doSpecialPowerAtLocationOld( const Coord3D *loc, Real angle, UnsignedInt commandOptions );
	void showBeacon( const Coord3D &at );
	void ra3AtObject(Object *obj);
	void ra3AtLocation(const Coord3D &loc);
};
