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

#include "Common/ClientUpdateModule.h"
#include "Common/ModelState.h"

#include <vector>

class Drawable;
class Thing;

//-------------------------------------------------------------------------------------------------
// RA3AnimationSoundClientBehavior -- 1:1 module for AnimationSoundClientBehavior.xsd (retail 0x00879B50)
//-------------------------------------------------------------------------------------------------
class RA3AnimationSoundClientBehaviorModuleData : public ClientUpdateModuleData
{
public:
	struct Entry
	{
		AsciiString sound;
		UnsignedInt anim = 0;         ///< W3DAnimation instanceId hash
		ModelConditionFlags required;
		ModelConditionFlags excluded;
		std::vector<Int> frames;
	};
	Real m_maxUpdateRangeCap = 0.0f;
	std::vector<Entry> m_entries;
	mutable Real m_cachedMaxRangeSq = -1.0f;

	RA3AnimationSoundClientBehaviorModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3AnimationSoundClientBehavior : public ClientUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AnimationSoundClientBehavior, "RA3AnimationSoundClientBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3AnimationSoundClientBehavior, RA3AnimationSoundClientBehaviorModuleData)

public:
	RA3AnimationSoundClientBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual void clientUpdate() override {}

	/// Plays matching frame-crossed animation sounds for all RA3AnimationSoundClientBehavior modules on `draw`.
	/// Returns TRUE if `draw` has at least one RA3AnimationSoundClientBehavior module attached.
	static Bool notifyAnimationFrames(const Drawable *draw, UnsignedInt animId, const ModelConditionFlags &now,
		Real fromFrame, Real toFrame, Bool wrapped);

	/// Triggers notifyAnimationFrames using the first defined entry's animId and required ModelConditionFlags (scenario test helper).
	static Bool triggerFirstEntryForTest(const Drawable *draw, Real fromFrame, Real toFrame);
};
