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
// CC3TiberiumThiefSpecialAbilityUpdate.h -- Command & Conquer 3 1.9
// TiberiumThiefSpecialAbilityUpdate (TiberiumThiefSpecialAbilityUpdate.xsd,
// Alien/Units/AlienDevourerTank.xml ConversionBeam; IDA 0x6701CE ctor,
// 0x631F85 trigger, 0x660D4A update, 0x660CE3 crystal theft, 0x5FD932 storage
// theft, 0x5FD87E setThiefState, 0x5FD8FD stopStealing, 0x417A82 status/MC
// toggle, 0x5FD9CB spendStolenTiberium, 0x63204C xfer).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"

#include <vector>

class CC3TiberiumThiefSpecialAbilityUpdateModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	Int m_tiberiumStolenPerUpdate = 1;
	Real m_delayBetweenTheftsSeconds = 0.0f;
	Int m_tiberiumCapacity = 1;
	std::vector<AsciiString> m_objectStatusWhenNotEmpty;
	ModelConditionFlags m_modelConditionWhenNotEmpty;

	CC3TiberiumThiefSpecialAbilityUpdateModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
};

class CC3TiberiumThiefSpecialAbilityUpdate : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3TiberiumThiefSpecialAbilityUpdate, "CC3TiberiumThiefSpecialAbilityUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(CC3TiberiumThiefSpecialAbilityUpdate, CC3TiberiumThiefSpecialAbilityUpdateModuleData)

public:
	enum ThiefState CPP_11(: Int)
	{
		THIEF_EMPTY = 0,
		THIEF_PARTIAL = 1,
		THIEF_FULL = 2,
		THIEF_STEALING_CRYSTAL = 3,
		THIEF_STEALING_STORAGE = 4
	};

	CC3TiberiumThiefSpecialAbilityUpdate(Thing *thing, const ModuleData *moduleData);

	static CC3TiberiumThiefSpecialAbilityUpdate *of(const Object *obj);

	virtual UpdateSleepTime update() override;

	UnsignedInt getStolenAmount() const { return m_stolenAmount; }
	ThiefState getThiefState() const { return m_thiefState; }
	UnsignedInt spendStolenTiberium(UnsignedInt amount);

protected:
	virtual void onTriggered(Object *target, const Coord3D &at) override;
	virtual Bool packHeld() const override { return m_thiefState == THIEF_STEALING_CRYSTAL || m_thiefState == THIEF_STEALING_STORAGE; }
	virtual void onEnded() override;

private:
	UpdateSleepTime stealFromCrystal();
	UpdateSleepTime stealFromStorage();
	Bool validCrystalTarget(ObjectID id) const;
	Bool validStorageTarget(ObjectID id) const;
	void setThiefState(ThiefState newState);
	void stopStealing(Bool clearTarget);
	void updateNotEmptyFlags(Bool notEmpty);
	void releaseHeldCrystal();

	ObjectID m_stealTargetID = INVALID_ID;
	ThiefState m_thiefState = THIEF_EMPTY;
	UnsignedInt m_stolenAmount = 0;
	UnsignedInt m_stealStartFrame = 0;
	Bool m_stoppingAbility = FALSE;
};
