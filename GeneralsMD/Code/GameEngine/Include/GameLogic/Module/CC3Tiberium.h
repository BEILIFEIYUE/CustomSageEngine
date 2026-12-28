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
// CC3Tiberium.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.4.1): Tiberium.
//
// CC3TiberiumField (the games' TiberiumField): the field grows its crystals (Crystal, each one of the engine's supply
// warehouses: the harvesters take its boxes, CrystalBoxValue each, and it is gone when it is empty). Once, it lays them
// out over Radius in FieldResolution steps (the ground there passable; SpawnOffset at random off the step), from the
// middle out, full ones (CrystalBoxes) to StartingFieldMoney's worth. Every StageTime it has CrystalGrowthRate a second
// more to grow with (as long as what it has stays within MaxFieldMoney), and from the middle out a crystal that grew there
// grows one of its CrystalStages, or an empty place gets a new crystal of one stage, while that lasts. The first ones do
// not grow (AllowStartingFieldCrystalsToGrow: they do, starting at one stage).
// One left where a harvester or a storage building died (KillWhenEmptyAndFinishedSpawning) has what that one had
// (ObjectCreationList's CC3ScaleTiberiumField: the harvester's load, the storage's OnDieSpawnPercentage of what it had):
// no more grows, and it is gone once that is all harvested.
//
//   Behavior = CC3TiberiumField ModuleTag_CC3TiberiumField
//     Crystal = CC3_TiberiumCrystal
//     CrystalBoxes = 50
//     CrystalBoxValue = 7
//     CrystalStages = 3
//     StageTime = 30000
//     Radius = 200
//     FieldResolution = 40
//     SpawnOffset = 15
//     StartingFieldMoney = 24000
//     MaxFieldMoney = 25000
//     CrystalGrowthRate = 20
//   End
//
// CC3DistributedMoney (the games' DistributedMoney: the refineries, the silos): the Tiberium a player's harvesters bring
// is kept in his storage buildings, Capacity each (the refinery's first); what does not fit is lost. The money he has
// from elsewhere (what he started with) is not kept anywhere; what he spends comes out of that first (what is kept is
// never more than what he has). A storage building destroyed loses what it kept, OnDieSpawnPercentage of it a Tiberium
// field there (its CreateObjectDie); one sold (RedistributeMoneyOnDeathType: SUICIDED) gives what it kept to the others,
// as much as they hold.
//
//   Behavior = CC3DistributedMoney ModuleTag_CC3DistributedMoney
//     Capacity = 2000
//     OnDieSpawnPercentage = 25%
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Damage.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class CC3TiberiumFieldModuleData : public UpdateModuleData
{
public:
	AsciiString m_crystal;              ///< ThingToSpawn
	Int m_crystalBoxes = 50;            ///< a full crystal's boxes (its NumBoxes)
	Int m_crystalBoxValue = 7;          ///< (its ValuePerBox)
	Int m_crystalStages = 3;            ///< (its GrowthStages)
	UnsignedInt m_stageTime = 900;      ///< frames (its TimeBetweenGrowthStages)
	Real m_radius = 200.0f;
	Real m_resolution = 40.0f;
	Real m_spawnOffset = 0.0f;
	Int m_startingMoney = 0;
	Int m_maxMoney = 0;
	Int m_growthRate = 0;               ///< a second
	Bool m_killWhenEmpty = FALSE;       ///< KillWhenEmptyAndFinishedSpawning
	Bool m_startingGrow = FALSE;        ///< AllowStartingFieldCrystalsToGrow

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3TiberiumField : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3TiberiumField, "CC3TiberiumField" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3TiberiumField, CC3TiberiumFieldModuleData )

public:
	CC3TiberiumField( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static CC3TiberiumField *of( const Object *obj );
	/// (an ObjectCreationList's CC3ScaleTiberiumField) the field made where that one died has what it had: a harvester's
	/// load, a storage building's spill
	static void takeMoneyFrom( Object *field, const Object *source );

	virtual UpdateSleepTime update() override;

	/// what its crystals are worth now, and what it has yet to grow with
	Int getCrystalMoney() const;
	Int getBudget() const { return m_budget; }
	Int getCrystalCount() const;
	Int getMaxFieldMoney() const { return getCC3TiberiumFieldModuleData()->m_maxMoney; }
	Real getRadius() const { return getCC3TiberiumFieldModuleData()->m_radius; }
	const AsciiString &getCrystalTemplateName() const { return getCC3TiberiumFieldModuleData()->m_crystal; }
	void setGrowthMod( Real mod );
	Real getGrowthMod() const { return m_growthMod; }

private:
	struct Cell
	{
		Coord3D pos;
		ObjectID crystal;
		Bool grows;
	};

	Int stageBoxes() const;
	Object *crystalAt( const Cell &cell ) const;
	/// a new crystal of that many boxes in the cell
	Bool spawn( Cell &cell, Int boxes, Bool grows );
	void layOut();
	void grow();

	std::vector<Cell> m_cells;
	Bool m_laidOut;
	Bool m_moneySet;           ///< (CC3ScaleTiberiumField) its money given, not its StartingFieldMoney
	Int m_money;               ///< (with m_moneySet)
	Int m_budget;              ///< what it has to grow with
	UnsignedInt m_nextGrowth;  ///< frame
	Real m_growthMod = 0.0f;   ///< TiberiumGrowthModBehavior multiplier (0 = 1.0x)
};

//-------------------------------------------------------------------------------------------------
class CC3DistributedMoneyModuleData : public BehaviorModuleData
{
public:
	UnsignedInt m_capacity = 0;
	Real m_spill = 0.0f;                        ///< OnDieSpawnPercentage
	DeathType m_redistributeOn = DEATH_SUICIDED;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3DistributedMoney : public BehaviorModule, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3DistributedMoney, "CC3DistributedMoney" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3DistributedMoney, CC3DistributedMoneyModuleData )

public:
	CC3DistributedMoney( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return BehaviorModule::getInterfaceMask() | (MODULEINTERFACE_DIE); }

	/// the object's, if it has one
	static CC3DistributedMoney *of( const Object *obj );
	/// a harvester's load brought to that refinery (one of these): what fits in its player's storage buildings (the
	/// refinery's first) is kept there and is what he gets; the rest is lost
	static UnsignedInt store( Object *refinery, UnsignedInt value );
	/// withdraw up to amount of stored Tiberium from this specific storage building and its player's account (0x5FD932)
	static UnsignedInt stealFrom( Object *storage, UnsignedInt amount );
	/// what a player keeps in his storage buildings, and how much they hold
	static void totals( Player *player, UnsignedInt *stored, UnsignedInt *capacity );

	/// what is kept in it
	UnsignedInt getStored() const { return m_stored; }
	/// what is left as Tiberium where it is destroyed
	UnsignedInt getSpill() const;

	virtual DieModuleInterface* getDie() override { return this; }
	virtual void onDie( const DamageInfo *damageInfo ) override;

private:
	/// whether it keeps money now (alive, built)
	Bool keeps() const;
	void syncContainTiberiumStatus();
	/// what the player keeps is never more than what he has (he spends what is not kept first)
	static void clampToMoney( Player *player );

	UnsignedInt m_stored;
	UnsignedInt m_spill;       ///< (once destroyed)
	Bool m_gone;               ///< destroyed or sold: it keeps nothing
};
