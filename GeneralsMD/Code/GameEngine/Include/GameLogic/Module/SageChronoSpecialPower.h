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
class ObjectCreationList;
class ThingTemplate;

/// (R6.8 (3)) Red Alert 3's TelefragType
enum RA3ChronoTelefrag
{
	RA3_TELEFRAG_NONE,
	RA3_TELEFRAG_HEALTH_SUBTRACTION,
	RA3_TELEFRAG_INSTANT_DEATH_TELEPORTER_ONLY,
	RA3_TELEFRAG_SWAP,
};

//-------------------------------------------------------------------------------------------------
class RA3ChronoSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	Int m_mode = 0;                   ///< 0 STORE, 1 TELEPORT
	Int m_linkID = 0;
	Real m_radius = 0.0f;
	WeaponObjectFilter m_filter;
	UnsignedInt m_riftDelay = 0;      ///< frames
	UnsignedInt m_riftDuration = 0;
	UnsignedInt m_swapDelay = 0;
	const ObjectCreationList *m_ocl = nullptr;
	Int m_telefrag = 0;               ///< RA3ChronoTelefrag
	WeaponObjectFilter m_instaKill;
	WeaponObjectFilter m_collidesWith;
	// OpenCNC (rules 4, E146 12-04, the chrono package: claude_docs/chronopkg_1204.md) the TeleportStoredObjectsUpdate's as the
	// original reads it (r45 2.2 / R45A-1: seconds, cut to frames when used) on the module that carries it out (the teleport; the
	// rift's store); RA3TeleportOCL: the rift's teleport's OCL by name (its beacon, R46A-7); RA3TargetMarker: what a store makes on
	// each object it stores (r45 2.1: the Chrono Swap's ChronoTargetMarker). Read only under rules 4 (GGC_RA3_PP_CHRONOTIME_OLD,
	// GGC_RA3_PP_CHRONOMARKER_OLD)
	Real m_ra3InitialDelay = -1.0f;   ///< < 0: not written (not Red Alert 3's: the old way)
	Real m_ra3DelayTime = 0.0f;
	Real m_ra3FadeInTime = 0.0f;
	Real m_ra3FadeScale = 0.0f;       ///< ScaleFadeInTimeByDistance (0: none)
	Bool m_ra3GetObjectsAtStore = FALSE;
	AsciiString m_ra3TeleportOCL;
	AsciiString m_ra3TargetMarker;
	// OpenCNC (rules 4, E219 12-08, 10'-d PP_RIFT_TELEPORT: OCP2-11 / CHR-R1 plan A) RA3RiftTeleport: this is the Chronal Rift's teleport
	// imported as its own module (the human's button; its store only picks): inert unless a Red Alert 3 game of rules 4 with
	// GGC_RA3_PP_RIFT_TELEPORT_OLD not 1 (SageChronoSpecialPower::isModuleForPower)
	Bool m_ra3RiftTeleport = FALSE;
	// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 RIFT_SHADER: R51-87 = R51C-87, 7CAA70 7CABC7-7CABE1, E2) RA3RiftShader: its
	// TeleportStoredObjectsUpdate's Shader (a ShaderOverride, by name; the Chronal Rift's ShaderOverride_ObjectsChronoRift), on the module
	// that carries the teleport out; empty: none (the swap's, the Chronosphere's). Read only under rules 4 (GGC_RA3_RIFT_SHADER_OLD)
	AsciiString m_ra3RiftShader;
	const SageFXList *m_ra3InitiateFX = nullptr;
	const SageFXList *m_ra3TriggerFX = nullptr;
	const SageFXList *m_ra3TargetFX = nullptr;

	RA3ChronoSpecialPowerModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class SageChronoSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SageChronoSpecialPower, "SageChronoSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( SageChronoSpecialPower, RA3ChronoSpecialPowerModuleData )

public:
	SageChronoSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool object

	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;

	/// (a STORE one's) what it holds now
	ObjectID storedObject() const { return m_stored; }
	void clearStored() { m_stored = INVALID_ID; m_hasPlace = FALSE; }
	/// (a STORE one's) the place it remembers (the Chronosphere's), if any
	Bool storedPlace(Coord3D &place) const { place = m_place; return m_hasPlace; }

	/// (R6.8 (3)) the power of this LinkID and Mode on the object (nullptr: none)
	static const SageChronoSpecialPower *find(const Object *obj, Int link, Int mode);
	Int linkID() const { return getRA3ChronoSpecialPowerModuleData()->m_linkID; }
	Int mode() const { return getRA3ChronoSpecialPowerModuleData()->m_mode; }
	const RA3ChronoSpecialPowerModuleData *data() const { return getRA3ChronoSpecialPowerModuleData(); }

	/// OpenCNC (rules 4, E146 12-04, claude_docs/chronopkg_1204.md) a Red Alert 3 game of rules 4 with the switch not 1:
	/// GGC_RA3_PP_CHRONOTIME_OLD (r45 2.2: the original's two wakes); GGC_RA3_PP_CHRONOMARKER_OLD (r45 2.1: the store's list and
	/// markers; with the first); GGC_RA3_PP_MARKERDIE_OLD (spec D; with the marker's); GGC_RA3_PP_RESTORE_OLD (spec C; with the first)
	static Bool ra3TimeOn();
	static Bool ra3MarkerOn();
	static Bool ra3MarkerDieOn();
	static Bool ra3RestoreOn();
	/// OpenCNC (rules 4, E219 12-08, 10'-d) GGC_RA3_PP_RIFT_TELEPORT_OLD (with the first: the rift's teleport its own module, its store
	/// only picks); GGC_RA3_CHRONO_APPEAR_ORDER_OLD (with the first: the swap's store one back first)
	static Bool ra3RiftTeleportOn();
	static Bool ra3AppearOrderOn();
	/// (a store's, rules 4, E219) its rift's teleport is its own module (ra3RiftTeleportOn, and one of its LinkID with RA3RiftTeleport)
	Bool ra3RiftSplit() const;
	/// (rules 4, E219) the rift's teleport (RA3RiftTeleport) is no module for its power while not ra3RiftTeleportOn (inert: the computer,
	/// the interface, the messages do not find it)
	virtual Bool isModuleForPower( const RA3SpecialPowerTemplate *specialPowerTemplate ) const override;
	/// (rules 4) the original's teleport data on this module (the importer's RA3InitialDelay ...)
	Bool ra3HasTeleportData() const { return data()->m_ra3InitialDelay >= 0.0f; }
	/// (rules 4) this one goes the original's way: ra3TimeOn, and it (or, a store, its linked teleport) has the teleport data
	Bool ra3NewWay() const;
	/// (a store's, rules 4) 785200: the object stored (a squad's member as its squad), once; 76BA10: a marker made on it then
	/// (RA3TargetMarker, ra3MarkerOn)
	void ra3Store(Object *obj);
	/// 754060: its markers deleted, its list emptied
	void ra3ClearStore();
	/// 7B6110 after 7B5F30: the place stored, the list made anew there (the old markers gone; what the Filter takes within Radius);
	/// its OCL there only when it has none (the Chronosphere's persistent sphere)
	void ra3StoreAt(const Coord3D &at);
	/// 7B5F30 from 7B6110 (spec C): used again (a full recharge: its timer from now) unless paused or its object disabled
	void ra3UseAgain();
	/// 6EBD40: ready again now (not paused, not a shared timer)
	void ra3ReadyNow();
	/// 7B6240's rest (the swap with one stored): its list and markers gone, its persistent object killed, ready again now
	void ra3Refund();
	/// 7A7CA0: its OCL's persistent object (the Chronosphere's sphere) killed
	void ra3KillFx();
	/// its place forgotten (+0x70..+0x78 = 0)
	void ra3ForgetPlace() { m_place.zero(); m_hasPlace = FALSE; }
	const std::vector<ObjectID> &ra3Stored() const { return m_ra3Stored; }
	/// (each frame while it has markers) each marker kept on its object; spec D: the one whose object is gone or dead dies (STAND-IN
	/// for the marker's own AttachUpdate: 7A9D30 / 7A9BE0 / 73BC40 DIE_WHEN_DETACH_ALWAYS); TRUE while it has markers
	Bool ra3TendMarkers();
	/// (rules 4 data) the marker objects the stores of that thing make (RA3TargetMarker: imported last by RA3Game's prepareMap)
	static std::vector<AsciiString> markerObjectsOf(const ThingTemplate *t);

private:
	SageChronoSpecialPower *linkedStore() const;

	ObjectID m_stored;
	Coord3D m_place;
	Bool m_hasPlace;
	// OpenCNC (rules 4, E146 12-04) the original's
	void ra3AtObject(Object *obj);
	void ra3AtLocation(const Coord3D &loc);
	std::vector<ObjectID> m_ra3Stored;    ///< the store's list (Store +0x60)
	std::vector<ObjectID> m_ra3Markers;   ///< marker, the object it is on; marker, ... (Store +0x50)
	ObjectID m_ra3Fx;                     ///< its OCL's persistent object (Store +0x80)
};
