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
// RA3TiberiumFieldBehavior.h -- Red Alert 3 1.12 & Command & Conquer 3 1.9
// TiberiumFieldBehavior (CC3 1.9: 0x652574 create, 0x65C67C update, 0x614AA1 initial,
// 0x6148F5 spawn, 0x61474A damageFilterPass, 0x61480E healFilterPass,
// 0x5F8424 setDamageActive, 0x5E40FD setHealActive, 0x5D134B calcSleep;
// RA3 1.12: 0x71D6D0 / 0x72E330).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3TiberiumFieldBehaviorModuleData : public UpdateModuleData
{
public:
	Real m_radius = 0.0f;
	Int m_fieldResolution = 40;
	Int m_maxFieldMoney = 0;
	Int m_startingFieldMoney = 0;
	AsciiString m_thingToSpawn;
	Real m_spawnOffset = 0.0f;
	Real m_clusterScaleFactor = 1.0f;
	Real m_clusterPowerFactor = 1.0f;
	Int m_crystalGrowthRate = 0;
	UnsignedInt m_lifetimeFieldMoney = 0;
	Bool m_killWhenEmpty = FALSE;
	Bool m_allowStartingGrow = FALSE;
	Real m_damageUpdateFrequencySeconds = 1.0f;
	Real m_healUpdateFrequencySeconds = 1.0f;
	Real m_damageRadiusAdd = 30.0f;
	Real m_healRadiusAdd = 30.0f;
	WeaponObjectFilter m_damageFilter;
	WeaponObjectFilter m_healFilter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3TiberiumFieldBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3TiberiumFieldBehavior, "RA3TiberiumFieldBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3TiberiumFieldBehavior, RA3TiberiumFieldBehaviorModuleData)

public:
	RA3TiberiumFieldBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static RA3TiberiumFieldBehavior *of(const Object *obj);
	static Bool fieldFilterExtOn();
	static void takeMoneyFrom(Object *field, const Object *source);

	virtual UpdateSleepTime update() override;

	Bool hasCrystals() const;
	Object *findCrystal(const Coord3D &from) const;
	Object *anyCrystal() const;
	Int getCrystalMoney() const;
	Int getCrystalCount() const;
	Int getMaxFieldMoney() const { return m_maxMoney; }
	Real getRadius() const { return getRA3TiberiumFieldBehaviorModuleData()->m_radius; }
	const AsciiString &getCrystalTemplateName() const { return getRA3TiberiumFieldBehaviorModuleData()->m_thingToSpawn; }
	void setGrowthMod(Real mod);
	Real getGrowthMod() const { return m_growthMod; }

private:
	enum CellState { CELL_FREE = 1, CELL_BARRED = 2, CELL_NO_PLACE = 4, CELL_CRYSTAL = 8 };
	struct Cell
	{
		Int state = 0;
		ObjectID crystal = INVALID_ID;
	};

	Object *crystalOf(const Cell &cell) const;
	Coord3D middleOf(Int x, Int y) const;
	Bool isGround(Real x, Real y) const;
	void checkCells();
	Bool nearestCell(const Coord3D &from, Int state, Int *x, Int *y) const;
	Bool placeIn(Int x, Int y, Coord3D *pos) const;
	void spawn(Bool fullGrown);
	Bool hasFreeCell() const;
	void checkDamageFilter();
	void checkHealFilter();
	void setCrystalsDamageActive(Bool active);
	void setCrystalsHealActive(Bool active);

	std::vector<Cell> m_cells;
	Int m_side;
	Bool m_started;
	UnsignedInt m_spawnedMoney;
	UnsignedInt m_nextFrame;
	UnsignedInt m_nextDamageCheckFrame = 0;
	UnsignedInt m_nextHealCheckFrame = 0;
	Bool m_damageActive = FALSE;
	Bool m_healActive = FALSE;
	Int m_maxMoney;
	Int m_startingMoney;
	UnsignedInt m_lifetimeMoney;
	Real m_growthMod = 0.0f;
};
