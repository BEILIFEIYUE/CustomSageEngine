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
// RA3Chrono.h -- OpenCNC (Red Alert 3, R6.7 (6)): the Allies' Chrono Swap and Chronal Rift.
//
// RA3ChronoSpecialPower (Red Alert 3's StoreObjectsSpecialPower and TeleportStoredObjectsSpecialPower, linked by their
// LinkID). Store: at a unit (Radius 0: the Chrono Swap's first pick) it remembers it, if its Filter takes it; at a place it
// takes what the Filter takes within Radius, and with RiftDuration (its linked teleport's TeleportStoredObjectsUpdate,
// GetObjectsCurrentlyAtStorePosition: the Chronal Rift) they are out of time: after RiftDelay they leave play (hidden,
// masked, held, not to be hurt) and come back where they were RiftDuration later; without (R6.8: the Chronosphere's
// first pick) it remembers the place. Teleport: at a unit, the stored one and it change places after SwapDelay (the
// Chrono Swap's second pick); at a place, what the store's Filter takes within its Radius of the remembered place now
// goes there, as it stood (the Chronosphere's second pick), or the stored unit. OCL: made at the place picked (the
// Chronosphere's marks).
// (R6.8 (3)) What its teleports do to what arrives (the TeleportStoredObjectsUpdate's): InstaKillFilter -- what it takes
// dies on the way (the Chronosphere's infantry); Telefrag -- when what arrives (out of time and back, or sent there) is on
// something CollidesWith takes (not one that came with it): INSTANT_DEATH_TELEPORTER_ONLY, what arrives dies (the
// Chronosphere); HEALTH_SUBTRACTION, each loses as much health as the other had (the Chronal Rift: the weaker dies);
// NONE or SWAP (the Chrono Swap: they change places), nothing.
// (Multi-game 1.3.17b) Command & Conquer 3's and Kane's Wrath's Mastermind teleport is the Chronosphere's two picks: STORE
// (StoreObjectsSpecialPowerUpdate, Radius 50, its Filter the power template's targets) and TELEPORT
// (TeleportToCasterSpecialPower). A squad's member goes with its squad, the squad's members to their places around it
// (CC3Horde.h).
//
//   Behavior = RA3ChronoSpecialPower ModuleTag_RA3Chrono1
//     SpecialPowerTemplate = RA3_SpecialPowerChronoRiftSelectLvl1
//     Mode = STORE
//     LinkID = 1
//     Radius = 100
//     Filter = ANY +STRUCTURE +INFANTRY +PROJECTILE +VEHICLE -ORE_NODE
//     RiftDelay = 1000
//     RiftDuration = 5000
//     Telefrag = HEALTH_SUBTRACTION
//     CollidesWith = ANY +STRUCTURE +INFANTRY +VEHICLE -ORE_NODE
//   End
//
// RA3ChronoUpdate: the object's timer for them (the spell book's): what is to happen when.
//
//   Behavior = RA3ChronoUpdate ModuleTag_RA3ChronoUpdate
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class ObjectCreationList;

/// (R6.8 (3)) Red Alert 3's TelefragType
enum RA3ChronoTelefrag
{
	RA3_TELEFRAG_NONE,
	RA3_TELEFRAG_HEALTH_SUBTRACTION,
	RA3_TELEFRAG_INSTANT_DEATH_TELEPORTER_ONLY,
	RA3_TELEFRAG_SWAP,
};

//-------------------------------------------------------------------------------------------------
class RA3ChronoSpecialPowerModuleData : public SpecialPowerModuleData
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
	// GGC_RA3_PP_RIFT_TELEPORT_OLD not 1 (RA3ChronoSpecialPower::isModuleForPower)
	Bool m_ra3RiftTeleport = FALSE;
	// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 RIFT_SHADER: R51-87 = R51C-87, 7CAA70 7CABC7-7CABE1, E2) RA3RiftShader: its
	// TeleportStoredObjectsUpdate's Shader (a ShaderOverride, by name; the Chronal Rift's ShaderOverride_ObjectsChronoRift), on the module
	// that carries the teleport out; empty: none (the swap's, the Chronosphere's). Read only under rules 4 (GGC_RA3_RIFT_SHADER_OLD)
	AsciiString m_ra3RiftShader;
	const FXList *m_ra3InitiateFX = nullptr;
	const FXList *m_ra3TriggerFX = nullptr;
	const FXList *m_ra3TargetFX = nullptr;

	RA3ChronoSpecialPowerModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ChronoSpecialPower : public SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ChronoSpecialPower, "RA3ChronoSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ChronoSpecialPower, RA3ChronoSpecialPowerModuleData )

public:
	RA3ChronoSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool object

	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;

	/// (a STORE one's) what it holds now
	ObjectID storedObject() const { return m_stored; }
	void clearStored() { m_stored = INVALID_ID; m_hasPlace = FALSE; }
	/// (a STORE one's) the place it remembers (the Chronosphere's), if any
	Bool storedPlace(Coord3D &place) const { place = m_place; return m_hasPlace; }

	/// (R6.8 (3)) the power of this LinkID and Mode on the object (nullptr: none)
	static const RA3ChronoSpecialPower *find(const Object *obj, Int link, Int mode);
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
	virtual Bool isModuleForPower( const SpecialPowerTemplate *specialPowerTemplate ) const override;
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
	RA3ChronoSpecialPower *linkedStore() const;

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

//-------------------------------------------------------------------------------------------------
class RA3ChronoUpdateModuleData : public UpdateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p) { UpdateModuleData::buildFieldParse(p); }
};

//-------------------------------------------------------------------------------------------------
class RA3ChronoUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ChronoUpdate, "RA3ChronoUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ChronoUpdate, RA3ChronoUpdateModuleData )

public:
	RA3ChronoUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static RA3ChronoUpdate *of(const Object *obj);
	/// these leave play after `delay` frames and come back `duration` frames later (`by`: the power, for what happens
	/// when they arrive)
	void startRift(const std::vector<ObjectID> &ids, UnsignedInt delay, UnsignedInt duration, const RA3ChronoSpecialPower *by);
	/// a and b change places after `delay` frames
	void startSwap(ObjectID a, ObjectID b, UnsignedInt delay, const RA3ChronoSpecialPower *by);
	/// a goes to `to` after `delay` frames (the ones sent in the same frame by the same power arrive together)
	void startMove(ObjectID a, const Coord3D &to, UnsignedInt delay, const RA3ChronoSpecialPower *by);
	/// OpenCNC (rules 4, E146 12-04, r45 2.2: 76BD10 / 7B62D0 -> 6ED260) the original's teleport: A (where from), B (where to), `by` the
	/// power whose data it is; its first wake InitialDelay later (7D4ED0: the store's list gone), the second DelayTime after (7D4740:
	/// back at their places - A + B)
	void ra3StartTeleport(const Coord3D &a, const Coord3D &b, const RA3ChronoSpecialPower *by);
	/// awake now (a store of its object has markers to keep: RA3ChronoSpecialPower::ra3TendMarkers)
	void ra3WakeNow();

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	enum Kind { RIFT_LEAVE, RIFT_RETURN, SWAP, MOVE, RA3_TELEPORT };	// (rules 4, E146 12-04: RA3_TELEPORT)
	struct Job
	{
		Int kind = RIFT_LEAVE;
		UnsignedInt frame = 0;
		UnsignedInt duration = 0;      ///< RIFT_LEAVE: how long they stay away
		std::vector<ObjectID> ids;
		std::vector<Bool> wasIndestructible;
		Coord3D to;
		Int link = 0;                  ///< the power's LinkID and Mode (RA3ChronoSpecialPower::find)
		Int mode = 0;
		Coord3D from;                  ///< (RA3_TELEPORT) A
		Int stage = 0;                 ///< (RA3_TELEPORT) 0: the first wake to come, 1: the second
		ObjectID partner = INVALID_ID; ///< (RA3_TELEPORT) the swap's second (it goes to A)
	};
	static void setOutOfTime(Object *o, Bool on);
	/// what arrived together (sent there, or back from out of time) and what is there: InstaKillFilter (sent), Telefrag
	void arrived(const std::vector<ObjectID> &ids, Int link, Int mode, Bool sent);
	/// (rules 4, E146 12-04) 7D4ED0 (FALSE: done) and 7D4740 with 7D9E50's end
	Bool ra3FirstWake(Job &j, UnsignedInt now);
	void ra3SecondWake(Job &j);
	static void ra3Vanish(Job &j, Object *o);
	static void ra3Appear(Object *o, const Coord3D &to, UnsignedInt frames, Bool wasIndestructible);
	Bool m_ra3InUpdate = FALSE;    ///< (not saved) TRUE while its update runs (ra3WakeNow: nothing then)

	std::vector<Job> m_jobs;
};
