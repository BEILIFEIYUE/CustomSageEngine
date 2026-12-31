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

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class SageFXList;
//-------------------------------------------------------------------------------------------------
class RA3PassiveAreaEffectModuleData : public UpdateModuleData
{
public:
	Real m_radius = 0.0f;
	Real m_pointsPerSecond = 0.0f;
	Real m_percentPerSecond = 0.0f;
	Real m_ra3PercentRaw = -1.0f;	///< CustomSageEngine (rules 4, E153 12-05, package 9B: ARP-8 / R42B-26) RA3HealingPercentRaw, below 0 none
	UnsignedInt m_maxBeneficiaries = 0;
	Bool m_affectAttached = FALSE;
	Bool m_woundedOnly = FALSE;
	Bool m_nonStackable = FALSE;      ///< (R6.9 (4))
	Bool m_affectContained = FALSE;   ///< (R6.9 (4))
	Bool m_affectUnderAttack = FALSE; ///< (R6.10 (2)) else not the ones hurt in the last 3 s
	WeaponObjectFilter m_filter;
	WeaponObjectFilter m_containerFilter;   ///< (R6.9 (4))
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;
	const SageFXList *m_healFX = nullptr;
	DisabledMaskType m_disabledTypesToProcess;	///< (the engineer's tent: HELD, it is held while the tent is up)
	UnsignedInt m_surveyDelayFrames = 20;	///< (rules 4, M-36) SurveyDelayFrames: how often a local one heals (CSE_RA3_PASSIVE_PULSE_OLD)

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3PassiveAreaEffect : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PassiveAreaEffect, "RA3PassiveAreaEffect" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3PassiveAreaEffect, RA3PassiveAreaEffectModuleData )

public:
	RA3PassiveAreaEffect( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return getRA3PassiveAreaEffectModuleData()->m_disabledTypesToProcess; }
	virtual UpdateSleepTime update() override;

	/// (5E40FD, CC3 E2) TiberiumFieldBehavior toggles its crystals' PassiveAreaEffect off while no HealFilter target is near
	static void setFieldActive( Object *obj, Bool active );

private:
	Bool isOn() const;		///< its object is built and in the state the data asks for
	void findPatients( std::vector<Object *> &patients ) const;
	void healOne( Object *patient, UnsignedInt pulse ) const;
	Bool m_fieldActive = TRUE;
};
