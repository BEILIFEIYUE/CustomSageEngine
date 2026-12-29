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
// CC3InvisibilityUpdate.h -- Command & Conquer 3 1.9 InvisibilityUpdate
// (0x60141E ctor, 0x601526 onObjectCreated, 0x6203F6 dtor, 0x62044B update,
// 0x60CD94 clearBroadcastRecipients, 0x60CE0D hasRequiredUpgrades,
// 0x6207F5 xfer, 0x6D44F0 DISABLED_HELD).
// ---------------------------------------------------------------------------

#pragma once

#include <vector>

#include "Common/AsciiString.h"
#include "GameLogic/Module/RA3InvisibilityUpdate.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/WeaponEffect.h"

//-------------------------------------------------------------------------------------------------
class CC3InvisibilityUpdateModuleData : public RA3InvisibilityUpdateModuleData
{
public:
	enum OptionBits
	{
		OPT_STARTS_ACTIVE     = 1u << 0,
		OPT_BROADCAST         = 1u << 1,
		OPT_BROADCAST_INVERSE = 1u << 2,
	};

	UnsignedInt m_options = 0;
	Real m_broadcastRange = 0.0f;
	Real m_opacityMin = 0.4f;
	Real m_opacityMax = 1.0f;
	Bool m_hasBroadcastFilter = FALSE;
	WeaponObjectFilter m_broadcastFilter;
	std::vector<AsciiString> m_requiresUpgrades;
	RA3InvisibilityTemplate m_nugget;

	CC3InvisibilityUpdateModuleData();

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3InvisibilityUpdate : public RA3InvisibilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3InvisibilityUpdate, "CC3InvisibilityUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(CC3InvisibilityUpdate, CC3InvisibilityUpdateModuleData)

public:
	CC3InvisibilityUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

private:
	void clearBroadcastRecipients();
	Bool hasRequiredUpgrades() const;

	std::vector<ObjectID> m_recipients;
	Bool m_isCivilianGarrison = FALSE;
};
