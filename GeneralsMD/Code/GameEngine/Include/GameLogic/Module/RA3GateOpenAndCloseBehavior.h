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
#include "GameLogic/Module/UpgradeModule.h"
#include "GameLogic/WeaponEffect.h"

#include <utility>
#include <vector>

class FXList;
class ObjectCreationList;
class Team;


// =================================================================================================
// 6. RA3GateOpenAndCloseBehavior (GateOpenAndCloseBehavior, RAU 0x006F3330 / 0x00776920 / 0x007407D0)
// =================================================================================================
class RA3GateOpenAndCloseBehaviorModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_resetFrames = 30;
	Real m_percentOpenForPathing = 50.0f;
	Bool m_openByDefault = FALSE;
	Bool m_repelCollidingUnits = TRUE;
	AsciiString m_soundOpeningLoop;
	AsciiString m_soundClosingLoop;
	AsciiString m_soundFinishedOpen;
	AsciiString m_soundFinishedClose;
	std::vector<AsciiString> m_geometriesForOpen;
	std::vector<AsciiString> m_geometriesForClosed;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3GateOpenAndCloseBehavior : public UpdateModule, public CollideModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3GateOpenAndCloseBehavior, "RA3GateOpenAndCloseBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3GateOpenAndCloseBehavior, RA3GateOpenAndCloseBehaviorModuleData)

public:
	RA3GateOpenAndCloseBehavior(Thing *thing, const ModuleData *moduleData);

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | MODULEINTERFACE_COLLIDE; }
	virtual CollideModuleInterface *getCollide() override { return this; }

	void setGateWantOpen(Bool wantOpen);
	Bool isGatePassable() const { return m_passable; }

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

	// CollideModuleInterface
	virtual void onCollide(Object *other, const Coord3D *loc, const Coord3D *normal) override;
	virtual Bool wouldLikeToCollideWith(const Object *) const override { return FALSE; }
	virtual Bool isHijackedVehicleCrateCollide() const override { return FALSE; }
	virtual Bool isCarBombCrateCollide() const override { return FALSE; }
	virtual Bool isRailroad() const override { return FALSE; }
	virtual Bool isSalvageCrateCollide() const override { return FALSE; }
	virtual Bool isSabotageBuildingCrateCollide() const override { return FALSE; }

private:
	void applyPassableState(Bool passable);
	void playSound(const AsciiString &sndName);

	Real m_openPercent = 0.0f;
	Bool m_wantOpen = FALSE;
	Bool m_passable = FALSE;
	UnsignedInt m_autoCloseFrame = 0;
};

