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

#include "Common/ModelState.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

class RA3ObjectCreationList;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E82 11-29, MT-9 / R41B-16; GGC_RA3_DUMP_ORE_OLD; claude_docs/oredump_1129.md) Red Alert 3's
	* MonitorConditionUpdate (757220 / 723E30 / 71C8D0, E1: mine39.c; t22d-2 992 f1783 / f1790, E3), what the data uses of it
	* (the Japanese miners only, JapanMiner.xml 835-841: ModelConditionFlags CARRYING WEAPONSTATE_ONE, ActionsOnTriggered
	* DUMP_ORE, OCL_DroppedOrePile, PreDelay 0.5 s, PostDelay 5 s). A sleeping update. Not triggered: all of its
	* ModelConditionFlags on (51CC70) -> triggered, asleep PreDelay (7 frames); else again the next frame. Woken triggered (the
	* conditions not looked at again): DUMP_ORE (723E30) makes its OCL at the object (the pile) and empties its load (the look
	* with it: CARRYING off, 71C8D0); not triggered, asleep PostDelay (75 frames). The AI is not touched. CARRYING is read from
	* the logic: a load, boxes > 0 (as the miner's look, updateDrawableSupplyStatus; 71C8D0's load > 0); the other conditions
	* from its drawable (none without one). STAND-IN: the original reads the object's own model conditions, and zeroes the
	* last entry of the load's list (a load from one mine: all of it), ours the whole load. Not rules 4: no update (getUpdate
	* gives nullptr once the object is made, before GameLogic::registerObject: never in the update heap or arrays);
	* GGC_RA3_DUMP_ORE_OLD=1: not imported at all (as before)
	*
	*   Behavior = RA3MonitorConditionUpdate ModuleTag_RA3MonitorCondition1
	*     ModelConditionFlags = CARRYING WEAPONSTATE_ONE
	*     PreDelay = 466                  (the original's frames, truncated, as milliseconds)
	*     PostDelay = 5000
	*     DumpOre = Yes                   (ActionsOnTriggered DUMP_ORE)
	*     OCL = <the OCL>
	*     LaterObject = DroppedOrePile    (what the OCL makes: defined last, by RA3Game's prepareMap)
	*   End */
class RA3MonitorConditionUpdateModuleData : public UpdateModuleData
{
public:
	ModelConditionFlags m_conditions;
	UnsignedInt m_preDelay = 0;		///< frames
	UnsignedInt m_postDelay = 0;	///< frames
	Bool m_dumpOre = FALSE;			///< ActionsOnTriggered DUMP_ORE
	const RA3ObjectCreationList *m_ocl = nullptr;
	std::vector<AsciiString> m_laterObjects;	///< the objects its OCL makes (the engine's names)

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseNames(INI *ini, void *instance, void *store, const void *userData);
};

class RA3MonitorConditionUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MonitorConditionUpdate, "RA3MonitorConditionUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3MonitorConditionUpdate, RA3MonitorConditionUpdateModuleData )

public:
	RA3MonitorConditionUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the objects the OCLs of a template's such modules make (LaterObject): RA3Game's prepareMap defines them last
	static std::vector<AsciiString> laterObjectsOf( const ThingTemplate *t );

	virtual void onObjectCreated() override;
	virtual UpdateModuleInterface* getUpdate() override { return m_off ? nullptr : this; }
	virtual UpdateSleepTime update() override;

private:
	Bool conditionsOn();
	Bool m_off;			///< (set as the object is made) not rules 4, or GGC_RA3_DUMP_ORE_OLD=1: no update
	Bool m_triggered;	///< asleep its PreDelay: its actions when it wakes
};
