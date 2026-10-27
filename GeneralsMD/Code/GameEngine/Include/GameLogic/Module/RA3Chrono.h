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

private:
	RA3ChronoSpecialPower *linkedStore() const;

	ObjectID m_stored;
	Coord3D m_place;
	Bool m_hasPlace;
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

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	enum Kind { RIFT_LEAVE, RIFT_RETURN, SWAP, MOVE };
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
	};
	static void setOutOfTime(Object *o, Bool on);
	/// what arrived together (sent there, or back from out of time) and what is there: InstaKillFilter (sent), Telefrag
	void arrived(const std::vector<ObjectID> &ids, Int link, Int mode, Bool sent);

	std::vector<Job> m_jobs;
};
