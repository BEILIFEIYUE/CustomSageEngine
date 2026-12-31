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

#include "Common/AudioAffect.h"
#include "Common/AudioEventRTS.h"
#include "Common/DisabledTypes.h"
#include "Common/GameAudio.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/CrateCollide.h"
#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <utility>
#include <vector>

class Team;


// =================================================================================================
// 3. RA3LureObjectsUpdate (LureObjectsUpdate, RAU 0x007FA1C0 / 0x007FA460 / 0x007F9150)
// =================================================================================================
class RA3LureObjectsUpdateModuleData : public UpdateModuleData
{
public:
	Int m_linkId = 0;
	Real m_guardRadiusMaxSqr = 1000000.0f;
	Real m_guardAttackRange = 99999.0f;
	UnsignedInt m_updateRate = 10;	///< frames
	std::vector<AsciiString> m_guardStatus;
	AsciiString m_guardMarkerObject;
	std::vector<Coord3D> m_guardOffsets;
	DisabledMaskType m_disabledTypesToProcess;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseGuardOffset(INI *ini, void *instance, void *store, const void *userData);
};

class RA3LureObjectsUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3LureObjectsUpdate, "RA3LureObjectsUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3LureObjectsUpdate, RA3LureObjectsUpdateModuleData)

public:
	RA3LureObjectsUpdate(Thing *thing, const ModuleData *moduleData);

	static RA3LureObjectsUpdate *ofLink(const Object *obj, Int linkId);
	Int getLinkId() const { return getRA3LureObjectsUpdateModuleData()->m_linkId; }

	void addLuredVictim(Object *victim);
	/// lured away: the status 65 TEMPORARILY_DEFECTED. CSE_RA3_DEFECTOR_HOME_OLD=1, and the other games: FALSE
	static Bool isLured(const Object *unit);
	static void sendHome(Object *unit);			///< (7D0A00) one lured away is let go, to his own team
	void releaseAll();

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	struct LuredEntry
	{
		ObjectID victimId = INVALID_ID;
		ObjectID markerId = INVALID_ID;
		Bool tookTeam = FALSE;	///< this module gave it its owner's team
	};
	void releaseEntry(size_t index);
	Coord3D guardOffset(size_t slot) const;
	std::vector<LuredEntry> m_lured;
};

