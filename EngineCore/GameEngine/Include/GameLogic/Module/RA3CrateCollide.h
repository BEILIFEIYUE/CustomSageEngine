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
// RA3CrateCollide.h -- Red Alert 3's 1:1 module and base class for
// CrateCollide.xsd (completely decoupled from Zero Hour CrateCollide).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/CollideModule.h"

#include <vector>

class Thing;
class SageFXList;
class RA3PlayerTech;

//-------------------------------------------------------------------------------------------------
class RA3CrateCollideModuleData : public CollideModuleData
{
public:
	KindOfMaskType m_kindof;
	KindOfMaskType m_kindofnot;
	Bool m_isForbidOwnerPlayer;
	Bool m_isBuildingPickup;
	Bool m_isHumanOnlyPickup;
	Bool m_allowMultiPickup;
	const RA3PlayerTech *m_pickupScience;
	const SageFXList *m_executeFX;
	AsciiString m_executeAudioEvent;
	Bool m_killOnPickup;
	AsciiString m_executionAnimationTemplate;
	Real m_executeAnimationDisplayTimeInSeconds;
	Real m_executeAnimationZRisePerSecond;
	Bool m_executeAnimationFades;

	RA3CrateCollideModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3CrateCollide : public CollideModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3CrateCollide, "RA3CrateCollide")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3CrateCollide, RA3CrateCollideModuleData)

public:
	RA3CrateCollide(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual void onCollide(Object *other, const Coord3D *loc, const Coord3D *normal) override;
	virtual Bool wouldLikeToCollideWith(const Object *other) const override { return isValidToExecute(other); }

	virtual Bool isRailroad() const override { return FALSE; }
	virtual Bool isCarBombCrateCollide() const override { return FALSE; }
	virtual Bool isHijackedVehicleCrateCollide() const override { return FALSE; }
	virtual Bool isSabotageBuildingCrateCollide() const override { return FALSE; }

	/// Invoked by RA3RandomCrateCollide to trigger the chosen crate's behavior directly (retail 0x007B20C0).
	Bool executeDirect(Object *other) { return executeCrateBehavior(other); }

	/// (765D40, 74DD90) one is on its way to it; it is not any more (RA3CollectState)
	void expect(ObjectID id);
	void forget(ObjectID id);

	/// Red Alert 3's and Uprising's own rules for who may have a crate (6E6D30) and what one does (7A32F0)
	static Bool ownPickup();
	static Bool ownEffect();
	/// its money, to the player; what he got of it
	static UnsignedInt payFor(Player *player, UnsignedInt money);

protected:
	virtual Bool executeCrateBehavior(Object *other);
	virtual Bool isValidToExecute(const Object *other) const;
	void soundFor(const Object *other) const;		///< (6D5D20) ExecuteAudioEvent, at the one that took it

private:
	void onCollideOld(Object *other, const Coord3D *loc, const Coord3D *normal);
	Bool isValidToExecuteOld(const Object *other) const;
	Bool executeCrateBehaviorOld(Object *other);

	Bool m_taken = FALSE;		///< (7A32F0) somebody has it: nobody else gets it
	std::vector<ObjectID> m_expected;		///< (+24) who was sent to fetch it
};
