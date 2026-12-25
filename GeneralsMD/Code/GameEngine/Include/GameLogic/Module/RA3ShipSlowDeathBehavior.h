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
// RA3ShipSlowDeathBehavior.h -- 1:1 module for ShipSlowDeathBehavior.xsd
// (inherits RA3SlowDeathBehavior).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SlowDeathBehavior.h"

//-------------------------------------------------------------------------------------------------
class RA3ShipSlowDeathBehaviorModuleData : public RA3SlowDeathBehaviorModuleData
{
public:
	Real m_shipSeconds = 0.0f;
	Real m_wreckDetonate = -1.0f;
	Real m_wreckFallAccel = -1.0f;
	Real m_wreckFallTerminal = -1.0f;
	Real m_wreckFallDamping = -1.0f;

	RA3ShipSlowDeathBehaviorModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ShipSlowDeathBehavior : public RA3SlowDeathBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ShipSlowDeathBehavior, "RA3ShipSlowDeathBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3ShipSlowDeathBehavior, RA3ShipSlowDeathBehaviorModuleData)

public:
	RA3ShipSlowDeathBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual void beginSlowDeath(const DamageInfo *damageInfo) override;
	virtual Bool isDieApplicable(const DamageInfo *damageInfo) const override
	{
		return ra3ShipOn() && RA3SlowDeathBehavior::isDieApplicable(damageInfo);
	}

	static Bool ra3ShipOn();
	static void ra3WreckInherit(Object *wreck, const Object *source, Real velocityScale);

private:
	void shipTurn();
	void wreckFallStep();

	Bool m_shipPending = FALSE;
	Real m_shipRate[2] = { 0.0f, 0.0f };
	Bool m_wreckDue = FALSE;
	Bool m_fallArmed = FALSE;
	Real m_fallSpeed = 0.0f;
	Real m_fallVelX = 0.0f;
	Real m_fallVelY = 0.0f;
};
