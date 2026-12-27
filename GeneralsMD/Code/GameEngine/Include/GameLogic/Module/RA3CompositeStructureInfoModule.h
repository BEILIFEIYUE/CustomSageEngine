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
// RA3CompositeStructureInfoModule.h -- Red Alert 3 1.12 CompositeStructureInfoModule
// (0x709070 ctor, 0x795040 addChild, 0x75A4F0 xfer; CC3 1.9 0x671A0D ctor,
// 0x62F963 addChild, 0x5D367A matchesTemplate, 0x5FC592 forEachChild).
// ---------------------------------------------------------------------------

#pragma once

#include <vector>

#include "Common/AsciiString.h"
#include "GameLogic/Module/BehaviorModule.h"

class Object;
class Thing;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3CompositeStructureInfoModuleData : public BehaviorModuleData
{
public:
	AsciiString m_thingTemplate;
	UnsignedInt m_count = 0;
	Real m_buildableDistance = 0.0f;
	Bool m_hasConnectionShadow = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3CompositeStructureInfoModule : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3CompositeStructureInfoModule, "RA3CompositeStructureInfoModule")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3CompositeStructureInfoModule, RA3CompositeStructureInfoModuleData)

public:
	RA3CompositeStructureInfoModule(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static RA3CompositeStructureInfoModule *of(const Object *obj);
	static const RA3CompositeStructureInfoModuleData *dataOf(const ThingTemplate *tmpl);

	/// True when composite hub / husk mechanics are active for the current game.
	static Bool compositeHuskOn();

	Bool matchesTemplate(const ThingTemplate *tmpl) const;
	void addChild(ObjectID childID);
	const std::vector<ObjectID> &getChildren() const { return m_children; }

protected:
	std::vector<ObjectID> m_children;
};
