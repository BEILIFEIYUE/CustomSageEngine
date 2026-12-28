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
// RA3WallHubBehavior.h -- Red Alert 3 1.12 WallHubBehavior (0x7DFB80 create,
// 0x764CC0 update, 0x6E6400..0x6E6510 accessors; CC3 1.9 0x66E0C6 create,
// 0x5BFC07 update, 0x5D9EDC xfer, 0x5D1467..0x5D14AD segment pattern).
// ---------------------------------------------------------------------------

#pragma once

#include <vector>

#include "Common/AsciiString.h"
#include "Common/INI.h"
#include "GameLogic/Module/UpdateModule.h"

class Object;
class Thing;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3WallHubBehaviorModuleData : public UpdateModuleData
{
public:
	AsciiString m_hubCapTemplateId;
	AsciiString m_defaultSegmentTemplateId;
	AsciiString m_cliffCapTemplateId;
	AsciiString m_shoreCapTemplateId;
	AsciiString m_borderCapTemplateId;
	AsciiString m_elevatedSegmentTemplateId;
	Real m_builderRadius = 0.0f;
	Real m_maxBuildoutDistance = 0.0f;
	UnsignedInt m_options = 0;
	Int m_staggeredBuildFactor = 0;
	std::vector<AsciiString> m_segmentPattern;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3WallHubBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3WallHubBehavior, "RA3WallHubBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3WallHubBehavior, RA3WallHubBehaviorModuleData)

public:
	RA3WallHubBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static Bool wallHubOn();
	static RA3WallHubBehavior *of(const Object *obj);
	static const RA3WallHubBehaviorModuleData *dataOf(const ThingTemplate *tmpl);

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

	Real getBuilderRadius() const;
	Bool getMaxBuildoutDistance(Real *outDist) const;
	AsciiString getSegmentTemplateName(UnsignedInt index) const;
	const AsciiString &getHubCapTemplateName() const { return getRA3WallHubBehaviorModuleData()->m_hubCapTemplateId; }
	const AsciiString &getDefaultSegmentTemplateName() const { return getRA3WallHubBehaviorModuleData()->m_defaultSegmentTemplateId; }
	const AsciiString &getCliffCapTemplateName() const { return getRA3WallHubBehaviorModuleData()->m_cliffCapTemplateId; }
	UnsignedInt getOptions() const { return getRA3WallHubBehaviorModuleData()->m_options; }
	Int getStaggeredBuildFactor() const { return getRA3WallHubBehaviorModuleData()->m_staggeredBuildFactor; }

	/// Begin building a wall span from this hub toward endPos (optionally linking targetHubID).
	Bool beginWallBuild(const Coord3D &endPos, ObjectID targetHubID = INVALID_ID);
	void cancelWallBuild();
	Bool isBuildingWall() const { return m_building; }
	const std::vector<ObjectID> &getSegmentIDs() const { return m_segmentIDs; }
	ObjectID getEndCapHubID() const { return m_endCapHubID; }

protected:
	Real m_resolvedBuilderRadius = 0.0f;
	Bool m_building = FALSE;
	Coord3D m_targetPos;
	ObjectID m_targetHubID = INVALID_ID;
	ObjectID m_endCapHubID = INVALID_ID;
	UnsignedInt m_nextStepIndex = 0;
	UnsignedInt m_totalSteps = 0;
	std::vector<ObjectID> m_segmentIDs;
};
