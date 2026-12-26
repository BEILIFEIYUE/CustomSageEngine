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

#include "Common/AsciiString.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class SageFXList;
class WeaponTemplate;
class RA3WeaponTemplate;

//-------------------------------------------------------------------------------------------------
// RA3LinearDamageUpdate -- 1:1 module for LinearDamageUpdate.xsd (retail 0x0070E8B0)
//-------------------------------------------------------------------------------------------------
class RA3LinearDamageUpdateModuleData : public UpdateModuleData
{
public:
	Real m_rawSpeed = 0.0f;
	Real m_startOffset = 0.0f;
	Real m_radius = 10.0f;
	Real m_length = 100.0f;
	Real m_speed = 1.0f;
	Bool m_followTerrain = TRUE;
	const WeaponTemplate *m_sweepWeapon = nullptr;
	const SageFXList *m_sweepFX = nullptr;
	WeaponObjectFilter m_filter;
	WeaponObjectFilter m_blockingFilter;
	Bool m_locomotorNoWater = FALSE;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3LinearDamageUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LinearDamageUpdate, "RA3LinearDamageUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3LinearDamageUpdate, RA3LinearDamageUpdateModuleData )

public:
	RA3LinearDamageUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static void activate(Object *shooter, const Coord3D *at, UnsignedInt lifetime, const RA3WeaponTemplate *weapon);

	virtual DisabledMaskType getDisabledTypesToProcess() const override;
	virtual UpdateSleepTime update() override;

private:
	Bool statusesFit() const;
	void start(const Coord3D *at, UnsignedInt lifetime);
	void startSteps(const Coord3D &at, UnsignedInt lifetime, const RA3WeaponTemplate *weapon);
	void strikePoint(Real along);
	UpdateSleepTime updateSteps();
	void hit(Object *victim);
	void playFront(Real reach) const;
	static Bool sweepFXOld();

	Bool m_active = FALSE;
	Coord3D m_origin;
	Coord3D m_dir;
	UnsignedInt m_startFrame = 0;
	UnsignedInt m_endFrame = 0;
	Real m_done = 0.0f;
	Real m_maxBlockDist = 0.0f;
	Int m_weaponSlot = -1;		///< (+84, +88) where the weapon that fired it is; -1: not known
	std::vector<ObjectID> m_hit;
};
