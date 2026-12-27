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

// ZHActionManager.h -- Generals' and Zero Hour's rules of what one object may do to another (ActionManager.cpp).

#pragma once

#include "Common/ActionManager.h"

class ZHActionManager : public ActionManager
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
	Bool canSnipeVehicle( const Object *obj, const Object *objectToSnipe, CommandSourceType commandSource );
	Bool canBribeUnit( const Object *obj, const Object *objectToBribe, CommandSourceType commandSource );
	Bool canCutBuildingPower( const Object *obj, const Object *building, CommandSourceType commandSource );
	virtual Bool canDisableBuildingViaHacking( const Object *obj, const Object *objectToHack, CommandSourceType commandSource ) override;
	virtual Bool canDoSpecialPowerAtLocation( const Object *obj, const Coord3D *loc, CommandSourceType commandSource, const SpecialPowerTemplate *spTemplate, const Object *objectInWay, UnsignedInt commandOptions, Bool checkSourceRequirements ) override;
	virtual Bool canDoSpecialPowerAtObject( const Object *obj, const Object *target, CommandSourceType commandSource, const SpecialPowerTemplate *spTemplate, UnsignedInt commandOptions, Bool checkSourceRequirements) override;
	virtual Bool canDoSpecialPower( const Object *obj, const SpecialPowerTemplate *spTemplate, CommandSourceType commandSource, UnsignedInt commandOptions, Bool checkSourceRequirements ) override;
	virtual Bool canMakeObjectDefector( const Object *obj, const Object *objectToMakeDefector, CommandSourceType commandSource ) override;
	virtual Bool canFireWeaponAtLocation( const Object *obj, const Coord3D *loc, CommandSourceType commandSource, const WeaponSlotType slot, const Object *objectInWay ) override;
	virtual Bool canFireWeaponAtObject( const Object *obj, const Object *target, CommandSourceType commandSource, const WeaponSlotType slot ) override;
	virtual Bool canFireWeapon( const Object *obj, const WeaponSlotType slot, CommandSourceType commandSource ) override;
	Bool canGarrison( const Object *obj, const Object *target, CommandSourceType commandSource );
	virtual Bool canOverrideSpecialPowerDestination( const Object *obj, const Coord3D *loc, SpecialPowerType spType, CommandSourceType commandSource ) override;
	virtual Bool canPlayerGarrison( const Player *player, const Object *target, CommandSourceType commandSource ) override;
};
