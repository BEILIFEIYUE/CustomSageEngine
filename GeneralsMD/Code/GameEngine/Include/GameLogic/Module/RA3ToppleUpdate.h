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
// RA3ToppleUpdate.h -- 1:1 Red Alert 3 module for ToppleUpdate.xsd
// (completely decoupled from Zero Hour ToppleUpdate).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Module/UpdateModule.h"

class SageFXList;
//-------------------------------------------------------------------------------------------------
class RA3ToppleUpdateModuleData : public UpdateModuleData
{
public:
	const SageFXList *m_toppleFX;
	const SageFXList *m_bounceFX;
	AsciiString m_stumpName;
	Real m_initialVelocityPercent;
	Real m_initialAccelPercent;
	Real m_bounceVelocityPercent;
	Bool m_killWhenToppled;
	Bool m_killWhenStartToppled;
	Bool m_killStumpWhenToppled;
	Bool m_toppleLeftOrRightOnly;
	Bool m_reorientToppledRubble;
	Real m_minimumToppleSpeed = 0.5f;
	Bool m_crushEqualLevelProps = FALSE;

	RA3ToppleUpdateModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ToppleUpdate : public UpdateModule,
                        public CollideModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ToppleUpdate, "RA3ToppleUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3ToppleUpdate, RA3ToppleUpdateModuleData)

public:
	RA3ToppleUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static RA3ToppleUpdate *of(Object *obj);

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | MODULEINTERFACE_COLLIDE; }

	virtual CollideModuleInterface *getCollide() override { return this; }

	void applyTopplingForce(const Coord3D *toppleDirection, Real toppleSpeed, UnsignedInt options);
	Bool isAbleToBeToppled() const;

	virtual UpdateSleepTime update() override;

	virtual void onCollide(Object *other, const Coord3D *loc, const Coord3D *normal) override;
	virtual Bool wouldLikeToCollideWith(const Object *other) const override { return false; }
	virtual Bool isHijackedVehicleCrateCollide() const override { return false; }
	virtual Bool isCarBombCrateCollide() const override { return false; }
	virtual Bool isRailroad() const override { return false; }
	virtual Bool isSalvageCrateCollide() const override { return false; }
	virtual Bool isSabotageBuildingCrateCollide() const override { return FALSE; }

protected:
	enum ToppleState
	{
		TOPPLE_UPRIGHT = 0,
		TOPPLE_FALLING,
		TOPPLE_DOWN
	};

	void hitGround();
	void layDown();

	Real m_angularVelocity;
	Real m_angularAcceleration;
	Coord3D m_toppleDirection;
	ToppleState m_toppleState;
	Real m_angularAccumulation;
	Real m_angleDeltaX;
	Int m_numAngleDeltaX;
	Bool m_doBounceFX;
	UnsignedInt m_options;
	ObjectID m_stumpID;
	Real m_bounceReduction = 0.0f;
};
