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
//
//   Behavior = RA3ChronoSpecialPower ModuleTag_RA3Chrono1
//     SpecialPowerTemplate = RA3_SpecialPowerChronoRiftSelectLvl1
//     Mode = STORE
//     LinkID = 1
//     Radius = 100
//     Filter = ANY +STRUCTURE +INFANTRY +PROJECTILE +VEHICLE -ORE_NODE
//     RiftDelay = 1000
//     RiftDuration = 5000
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
	/// these leave play after `delay` frames and come back `duration` frames later
	void startRift(const std::vector<ObjectID> &ids, UnsignedInt delay, UnsignedInt duration);
	/// a and b change places after `delay` frames
	void startSwap(ObjectID a, ObjectID b, UnsignedInt delay);
	/// a goes to `to` after `delay` frames
	void startMove(ObjectID a, const Coord3D &to, UnsignedInt delay);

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
	};
	static void setOutOfTime(Object *o, Bool on);

	std::vector<Job> m_jobs;
};
