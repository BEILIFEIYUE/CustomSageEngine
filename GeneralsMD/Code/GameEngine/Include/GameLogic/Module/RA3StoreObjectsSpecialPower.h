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

#include <vector>

class SageFXList;
class RA3ObjectCreationList;
class ThingTemplate;
class RA3TeleportStoredObjectsSpecialPower;
class RA3TeleportStoredObjectsUpdate;

//-------------------------------------------------------------------------------------------------
// RA3StoreObjectsSpecialPower -- 1:1 module for StoreObjectsSpecialPower.xsd
//-------------------------------------------------------------------------------------------------
class RA3StoreObjectsSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	Int m_linkID = 0;                 ///< TeleportLinkID
	Real m_radius = 0.0f;
	WeaponObjectFilter m_filter;      ///< CanAffectObjectFilter
	const RA3ObjectCreationList *m_ocl = nullptr;
	AsciiString m_targetMarker;       ///< TargetMarkerObjectRef
	const SageFXList *m_initiateFX = nullptr;
	// Legacy rules-3 rift fallback fields when GGC_RA3_PP_RIFT_TELEPORT_OLD=1
	UnsignedInt m_riftDelay = 0;
	UnsignedInt m_riftDuration = 0;
	AsciiString m_legacyRiftBeaconOCL;

	RA3StoreObjectsSpecialPowerModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3StoreObjectsSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StoreObjectsSpecialPower, "RA3StoreObjectsSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StoreObjectsSpecialPower, RA3StoreObjectsSpecialPowerModuleData )

public:
	RA3StoreObjectsSpecialPower( Thing *thing, const ModuleData *moduleData );

	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;

	static RA3StoreObjectsSpecialPower *findByLink( const Object *obj, Int link );
	Int linkID() const { return getRA3StoreObjectsSpecialPowerModuleData()->m_linkID; }
	const RA3StoreObjectsSpecialPowerModuleData *data() const { return getRA3StoreObjectsSpecialPowerModuleData(); }

	ObjectID storedObject() const { return m_stored; }
	void clearStored() { m_stored = INVALID_ID; m_hasPlace = FALSE; }
	Bool storedPlace(Coord3D &place) const { place = m_place; return m_hasPlace; }

	/// (795680; 769C20) whom a power of this kind takes round a place, the nearest first
	static std::vector<Object *> takenRound( const Object *owner, const RA3SpecialPowerTemplate *power, const Coord3D &at, Real radius );
	/// (6EBD40) given up, a power is ready at once
	static void readyAgain( const Object *owner, RA3SpecialPowerModule *module );

	/// 1.12's steps for both chrono powers. GGC_RA3_CHRONO_POWERS_OLD=1: the bodies ...Old
	static Bool ownSteps();
	static Bool ra3TimeOn();
	static Bool ra3MarkerOn();
	static Bool markerRides();		///< by its AttachUpdate. GGC_RA3_CHRONO_MARKER_ATTACH_OLD=1: moved by ra3TendMarkers
	static Bool ra3MarkerDieOn();
	static Bool ra3RestoreOn();
	static Bool ra3RiftTeleportOn();
	static Bool ra3AppearOrderOn();

	Bool ra3RiftSplit() const;
	Bool ra3NewWay() const;
	RA3TeleportStoredObjectsSpecialPower *linkedTeleportPower() const;
	RA3TeleportStoredObjectsUpdate *linkedTeleportUpdate() const;

	void ra3Store(Object *obj);
	void ra3ClearStore();
	void ra3StoreAt(const Coord3D &at);
	void ra3UseAgain();
	void ra3ReadyNow();
	void ra3Refund();
	void ra3KillFx();
	void ra3ForgetPlace() { m_place.zero(); m_hasPlace = FALSE; }
	const std::vector<ObjectID> &ra3Stored() const { return m_ra3Stored; }
	Real ra3Radius() const { return getRA3StoreObjectsSpecialPowerModuleData()->m_radius; }
	Bool ra3TendMarkers();
	static std::vector<AsciiString> markerObjectsOf(const ThingTemplate *t);

private:
	void doSpecialPowerAtObjectOld( Object *obj, UnsignedInt commandOptions );
	void doSpecialPowerAtLocationOld( const Coord3D *loc, Real angle, UnsignedInt commandOptions );
	void beginStore( const Coord3D &at );
	void showBeacon();
	void ra3AtObject(Object *obj);
	void ra3AtLocation(const Coord3D &loc);

	ObjectID m_stored;
	Coord3D m_place;
	Bool m_hasPlace;
	std::vector<ObjectID> m_ra3Stored;
	std::vector<ObjectID> m_ra3Markers;
	ObjectID m_ra3Fx;
};
