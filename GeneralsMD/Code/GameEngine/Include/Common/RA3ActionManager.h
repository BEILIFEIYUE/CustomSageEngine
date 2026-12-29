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

// RA3ActionManager.h -- Red Alert 3's part of what one object may do to another (ActionManager).

#pragma once

#include "Common/ActionManager.h"

class ContainModuleInterface;

/// SAGE 2.0's action manager is [CB1B84]; its functions: 83A470 repaired at, 83A5E0 supplies, 83A790 dock, 83A860 / 83A920 harvest, 83A9A0
/// healed at, 83AA80 repair, 83ABF0 go on building, 83AC60 enter, 83AEE0 attack, 83AFE0 sell, 838460 / 8384B0 / 838500 / 838540 special powers
/// (they ask the power's module), 838580 let out there, 84C410 garrison. Hijacking, car bombs, sabotage, hacking, sniping: none.
class RA3ActionManager : public ActionManager
{
public:
	virtual Bool canGetRepairedAt( const Object *obj, const Object *repairDest, CommandSourceType commandSource ) override;
	virtual Bool canTransferSuppliesAt( const Object *obj, const Object *transferDest ) override;
	virtual Bool canDockAt( const Object *obj, const Object *dockDest, CommandSourceType commandSource ) override;
	virtual Bool canGetHealedAt( const Object *obj, const Object *healDest, CommandSourceType commandSource ) override;
	virtual Bool canRepairObject( const Object *obj, const Object *objectToRepair, CommandSourceType commandSource ) override;
	virtual Bool canResumeConstructionOf( const Object *obj, const Object *objectBeingConstructed, CommandSourceType commandSource ) override;
	virtual Bool canEnterObject( const Object *obj, const Object *objectToEnter, CommandSourceType commandSource, CanEnterType mode ) override;
	virtual CanAttackResult getCanAttackObject( const Object *obj, const Object *objectToAttack, CommandSourceType commandSource, AbleToAttackType attackType ) override;
	virtual Bool canConvertObjectToCarBomb( const Object *obj, const Object *objectToConvert, CommandSourceType commandSource ) override;
	virtual Bool canHijackVehicle( const Object *obj, const Object *ObjectToHijack, CommandSourceType commandSource ) override;
	virtual Bool canSabotageBuilding( const Object *obj, const Object *objectToSabotage, CommandSourceType commandSource ) override;
	virtual Bool canCaptureBuilding( const Object *obj, const Object *objectToCapture, CommandSourceType commandSource ) override;
	virtual Bool canDisableVehicleViaHacking( const Object *obj, const Object *objectToHack, CommandSourceType commandSource, Bool checkSourceRequirements ) override;
#ifdef ALLOW_SURRENDER
	virtual Bool canPickUpPrisoner( const Object *obj, const Object *prisoner, CommandSourceType commandSource ) override;
#endif
	virtual Bool canStealCashViaHacking( const Object *obj, const Object *objectToHack, CommandSourceType commandSource ) override;
	virtual Bool canDisableBuildingViaHacking( const Object *obj, const Object *objectToHack, CommandSourceType commandSource ) override;
	virtual Bool canDoSpecialPowerAtLocation( const Object *obj, const Coord3D *loc, CommandSourceType commandSource, const SpecialPowerTemplate *spTemplate, const Object *objectInWay, UnsignedInt commandOptions, Bool checkSourceRequirements ) override;
	virtual Bool canDoSpecialPowerAtObject( const Object *obj, const Object *target, CommandSourceType commandSource, const SpecialPowerTemplate *spTemplate, UnsignedInt commandOptions, Bool checkSourceRequirements) override;
	virtual Bool canDoSpecialPower( const Object *obj, const SpecialPowerTemplate *spTemplate, CommandSourceType commandSource, UnsignedInt commandOptions, Bool checkSourceRequirements ) override;
	virtual Bool canMakeObjectDefector( const Object *obj, const Object *objectToMakeDefector, CommandSourceType commandSource ) override;
	virtual Bool canFireWeaponAtLocation( const Object *obj, const Coord3D *loc, CommandSourceType commandSource, const WeaponSlotType slot, const Object *objectInWay ) override;
	virtual Bool canFireWeaponAtObject( const Object *obj, const Object *target, CommandSourceType commandSource, const WeaponSlotType slot ) override;
	virtual Bool canFireWeapon( const Object *obj, const WeaponSlotType slot, CommandSourceType commandSource ) override;
	virtual Bool canOverrideSpecialPowerDestination( const Object *obj, const Coord3D *loc, SpecialPowerType spType, CommandSourceType commandSource ) override;
	virtual Bool canPlayerGarrison( const Player *player, const Object *target, CommandSourceType commandSource ) override;

protected:
	Bool judgesAttack( const Object *obj, const Object *target, CommandSourceType commandSource, AbleToAttackType type, CanAttackResult &result ) const;

private:
	CanAttackResult getCanRidersAttack( const Object *obj, const Object *objectToAttack, CommandSourceType commandSource, AbleToAttackType attackType );

	// RA3ActionManagerOld.inl
	Bool canGetRepairedAtOld( const Object *obj, const Object *repairDest, CommandSourceType commandSource );
	Bool canTransferSuppliesAtOld( const Object *obj, const Object *transferDest );
	Bool canDockAtOld( const Object *obj, const Object *dockDest, CommandSourceType commandSource );
	Bool canGetHealedAtOld( const Object *obj, const Object *healDest, CommandSourceType commandSource );
	Bool canEnterObjectOld( const Object *obj, const Object *objectToEnter, CommandSourceType commandSource, CanEnterType mode );
	CanAttackResult getCanAttackObjectOld( const Object *obj, const Object *objectToAttack, CommandSourceType commandSource, AbleToAttackType attackType );
	ObjectShroudStatus getShroudOutOfReach() const;
	Bool isShroudedForAction( const Object *source, const Object *target, CommandSourceType commandSource ) const;
	Bool isOtherSupplyDock( const Object *obj, const Object *dest, Int boxes, Bool &allows ) const;
	Bool subduedShutsDoors() const;
	Bool judgesParking( const Object *aircraft, const Object *airfield, Bool &parks ) const;
	Bool squadMayEnter( const Object *obj, const Object *container ) const;
	Bool entersFactionStructures( const ContainModuleInterface *contain ) const;
};
