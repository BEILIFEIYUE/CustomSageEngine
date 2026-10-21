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
// RA3Construction.h -- OpenCNC (Red Alert 3, R6.4): how Red Alert 3's Allied and Soviet bases are built. A construction
// yard (its CONSTRUCTION_YARD_CONSTRUCT commands) builds a building in one of its queues (a main building, a defence)
// for the building's BuildTime -- the Allies' take some seconds, the Soviets' none -- and the player then puts it down
// where his buildings let him build (ProjectedBuildabilityInfo); there it unpacks (StructureUnpackUpdate): under
// construction for UnpackTime (the Soviets' ten seconds), then finished like a building a dozer has built.
//
//   Behavior = RA3Buildability ModuleTag_RA3Buildability       ; on a building
//     PlacementType = MAIN_STRUCTURE        ; what it is when it is put down (BuildPlacementTypeFlag)
//     QueueType = MAIN_STRUCTURE            ; the construction yard's queue that builds it (ProductionQueueType)
//     Area = 600 600 MAIN_STRUCTURE OTHER_STRUCTURE [EXCEPT <objects> | ONLY <objects>]
//                                           ; where it lets its player put buildings (ProjectedBuildabilityInfo:
//                                           ; Radius, RadiusY in its own frame; AllowedObjectFilter)
//   End
//   Behavior = RA3ConstructionQueue ModuleTag_RA3Construction  ; on a construction yard
//     Queues = MAIN_STRUCTURE OTHER_STRUCTURE   ; one building at a time in each
//   End
//   Behavior = RA3StructureUnpackUpdate ModuleTag_RA3Unpack    ; on a building
//     UnpackTime = 10000                    ; ms
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

#include <vector>

class Player;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3BuildabilityModuleData : public UpdateModuleData
{
public:
	struct Area
	{
		Real radiusX = 0, radiusY = 0;
		std::vector<AsciiString> types;      ///< the placement types it allows
		std::vector<AsciiString> objects;    ///< EXCEPT / ONLY these objects
		Bool only = FALSE;
	};
	AsciiString m_placementType;
	AsciiString m_queueType;
	std::vector<Area> m_areas;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseArea(INI *ini, void *instance, void *store, const void *userData);
};

class RA3Buildability : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3Buildability, "RA3Buildability" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3Buildability, RA3BuildabilityModuleData )

public:
	RA3Buildability( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// a template's (its placement and queue types), if it has one
	static const RA3BuildabilityModuleData *dataOf(const ThingTemplate *t);
	/// whether the player's finished buildings let him put that building there
	static Bool canPlace(const ThingTemplate *what, const Coord3D &pos, const Player *player);
	/// whether this building's areas take that building there
	Bool allows(const ThingTemplate *what, const AsciiString &placementType, const Coord3D &pos) const;

	virtual UpdateSleepTime update() override { return UPDATE_SLEEP_FOREVER; }
};

//-------------------------------------------------------------------------------------------------
class RA3ConstructionQueueModuleData : public UpdateModuleData
{
public:
	std::vector<AsciiString> m_queues;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3ConstructionQueue : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ConstructionQueue, "RA3ConstructionQueue" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ConstructionQueue, RA3ConstructionQueueModuleData )

public:
	enum { MAX_QUEUES = 4 };
	enum State { NONE, BUILDING, READY };

	RA3ConstructionQueue( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3ConstructionQueue *of(const Object *obj);

	/// starts building it (its queue free, a command for it, the prerequisites, the money: taken now); null when it
	/// does, else why not
	const char *start(const ThingTemplate *what);
	/// puts the built one down there (where the player may build, the ground free); null when it does, else why not
	const char *place(const ThingTemplate *what, const Coord3D &pos, Real angle, Object **placed);
	/// what has become of it, and how far it is
	State stateOf(const ThingTemplate *what, Real *progress = nullptr) const;

	virtual UpdateSleepTime update() override;

private:
	struct Slot
	{
		AsciiString queue;
		const ThingTemplate *what;
		Real progress;   ///< 0..1
	};
	Slot m_slots[MAX_QUEUES];
	Int m_slotCount;
};

//-------------------------------------------------------------------------------------------------
class RA3StructureUnpackUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_unpackTime;   ///< frames

	RA3StructureUnpackUpdateModuleData() : m_unpackTime(0) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3StructureUnpackUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StructureUnpackUpdate, "RA3StructureUnpackUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StructureUnpackUpdate, RA3StructureUnpackUpdateModuleData )

public:
	RA3StructureUnpackUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3StructureUnpackUpdate *of(const Object *obj);
	/// it has just been put down (under construction): it unpacks (for its UnpackTime, or that many frames)
	void begin(Object *builder, UnsignedInt frames = 0);
	/// a building put down under construction is finished (as a dozer finishes one)
	static void complete(Object *obj, Object *builder);

	virtual UpdateSleepTime update() override;
	/// (it goes on unpacking at low power, as a dozer goes on building)
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }

private:
	Bool m_active;
	ObjectID m_builder;
	UnsignedInt m_frames;	///< how long it unpacks this time (0: its UnpackTime)
};
