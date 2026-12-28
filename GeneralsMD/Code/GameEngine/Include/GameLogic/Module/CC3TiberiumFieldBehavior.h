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

// CC3TiberiumFieldBehavior.h -- Command & Conquer 3: a Tiberium field (TiberiumFieldBehavior; 1.9: made 652574, 65C67C each
// time it wakes). Square cells of FieldResolution over its Radius; the first crystals till they are worth StartingFieldMoney
// (614AA1), then one more every CrystalGrowthRate seconds (5D134B, 494866) while there is a free cell and they are worth less
// than MaxFieldMoney (6148F5: the free cell nearest to its middle, its distance varied by 15%: 5F845E). LifetimeFieldMoney's
// worth in all, if given; then, with KillWhenEmptyAndFinishedSpawning, it goes with its last crystal.
// (Not here: DamageFilter and HealFilter, which switch the crystals' FireWeaponUpdate and PassiveAreaEffect off while nobody
// is near, 61474A / 61480E; the growth's modifier, +136, 1.0 when made.)

#pragma once

#include "GameLogic/Module/UpdateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class CC3TiberiumFieldBehaviorModuleData : public UpdateModuleData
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
	Int m_crystalGrowthRate = 0;			///< seconds from one new crystal to the next
	UnsignedInt m_lifetimeFieldMoney = 0;	///< 0: no end
	Bool m_killWhenEmpty = FALSE;
	Bool m_allowStartingGrow = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3TiberiumFieldBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3TiberiumFieldBehavior, "CC3TiberiumFieldBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3TiberiumFieldBehavior, CC3TiberiumFieldBehaviorModuleData )

public:
	CC3TiberiumFieldBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static CC3TiberiumFieldBehavior *of( const Object *obj );

	/// (63C3EA .. 63C474) made where a harvester or a storage building died (SCALE_TIBERIUM_FIELD): as much as that one had,
	/// at once and in all
	static void takeMoneyFrom( Object *field, const Object *source );

	virtual UpdateSleepTime update() override;

	/// (5E41EE) whether it has a crystal
	Bool hasCrystals() const;
	/// (5F87D3) the crystal nearest to there that no harvester holds, its distance varied by 15%
	Object *findCrystal( const Coord3D &from ) const;
	/// (5D13E5) any of them
	Object *anyCrystal() const;
	/// (5F8780) what they are worth
	Int getCrystalMoney() const;
	Int getCrystalCount() const;
	Int getMaxFieldMoney() const { return m_maxMoney; }
	Real getRadius() const { return getCC3TiberiumFieldBehaviorModuleData()->m_radius; }
	const AsciiString &getCrystalTemplateName() const { return getCC3TiberiumFieldBehaviorModuleData()->m_thingToSpawn; }
	void setGrowthMod( Real mod );
	Real getGrowthMod() const { return m_growthMod; }

private:
	enum CellState { CELL_FREE = 1, CELL_BARRED = 2, CELL_NO_PLACE = 4, CELL_CRYSTAL = 8 };
	struct Cell
	{
		Int state = 0;
		ObjectID crystal = INVALID_ID;
	};

	Object *crystalOf( const Cell &cell ) const;
	Coord3D middleOf( Int x, Int y ) const;
	/// (5F867C) ground a crystal may stand on
	Bool isGround( Real x, Real y ) const;
	void checkCells();
	/// (5F845E) the cell of that state nearest to there; FALSE: none
	Bool nearestCell( const Coord3D &from, Int state, Int *x, Int *y ) const;
	/// (6082C3) where in the cell: SpawnOffset either way, then drawn to the crystals around it; FALSE: no ground there
	Bool placeIn( Int x, Int y, Coord3D *pos ) const;
	void spawn( Bool fullGrown );
	Bool hasFreeCell() const;

	std::vector<Cell> m_cells;		///< m_side x m_side, row after row
	Int m_side;
	Bool m_started;
	UnsignedInt m_spawnedMoney;		///< what all it ever made were worth
	UnsignedInt m_nextFrame;
	Int m_maxMoney;					///< the data's MaxFieldMoney, StartingFieldMoney, LifetimeFieldMoney, or the dead one's
	Int m_startingMoney;
	UnsignedInt m_lifetimeMoney;
	Real m_growthMod = 0.0f;		///< (+136 in CC3 1.9: TiberiumGrowthModBehavior multiplier, 0 = 1.0x)
};
