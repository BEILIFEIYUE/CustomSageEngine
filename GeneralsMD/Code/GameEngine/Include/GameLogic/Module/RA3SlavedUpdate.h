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

#include "GameLogic/Damage.h"
#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3SlavedUpdateModuleData : public UpdateModuleData
{
public:
	Real m_leashRange = 0.0f;
	Real m_guardMaxRange = 0.0f;
	Real m_guardWanderRange = 0.0f;
	Real m_attackRange = 0.0f;
	Bool m_dieOnMastersDeath = FALSE;
	DamageType m_dieOnMastersDeathDamageType = DAMAGE_UNRESISTABLE;
	DeathType m_dieOnMastersDeathType = DEATH_NORMAL;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SlavedUpdate : public UpdateModule, public SlavedUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SlavedUpdate, "RA3SlavedUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SlavedUpdate, RA3SlavedUpdateModuleData )

public:
	RA3SlavedUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's slaved module, if it has one
	static RA3SlavedUpdate *of(const Object *obj);

	virtual SlavedUpdateInterface* getSlavedUpdateInterface() override { return this; }
	virtual ObjectID getSlaverID() const override { return m_master; }
	virtual void onEnslave( const Object *slaver ) override;
	virtual void onSlaverDie( const DamageInfo *info ) override {}
	virtual void onSlaverDamage( const DamageInfo *info ) override {}
	virtual Bool isSelfTasking() const override { return FALSE; }

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

	/// 0x602446 (CC3 E2) / 0x73F420 (RA3 E2): true when DieOnMastersDeath is enabled and the
	/// slave has no living master (including unslaved m_master == INVALID_ID).
	Bool isMasterDeadForHusk() const;

protected:
	ObjectID m_master;
	Bool m_registered;	///< told its master's RA3SlaveWatcher
};
