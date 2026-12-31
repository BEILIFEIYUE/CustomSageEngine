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

//-------------------------------------------------------------------------------------------------
// RA3CircularDamageUpdate -- 1:1 module for CircularDamageUpdate.xsd (retail 0x0070DCD0)
//-------------------------------------------------------------------------------------------------
class RA3CircularDamageUpdateModuleData : public UpdateModuleData
{
public:
	Real m_maxRadius = 100.0f;
	Real m_arcDistance = 10.0f;
	UnsignedInt m_fxTimeout = 0;
	Bool m_onlyOnWater = FALSE;
	const WeaponTemplate *m_sweepWeapon = nullptr;
	const SageFXList *m_sweepFX = nullptr;
	WeaponObjectFilter m_filter;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3CircularDamageUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CircularDamageUpdate, "RA3CircularDamageUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3CircularDamageUpdate, RA3CircularDamageUpdateModuleData )

public:
	RA3CircularDamageUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// at: what was shot at, or the place the shot went to
	static void activate(Object *shooter, const Coord3D *at, UnsignedInt lifetime);
	static Bool hasOwnRings();		///< CSE_RA3_SWEEP_RING_OLD not 1, Red Alert 3 or Uprising
	/// (70DC60, E1) how far its rings go: MaxRadius times its RANGE; below 0: it has none
	static Real reachOf(const Object *obj);

	virtual DisabledMaskType getDisabledTypesToProcess() const override;
	virtual UpdateSleepTime update() override;

private:
	Bool statusesFit() const;
	void start(UnsignedInt lifetime);
	void startRings(const Coord3D &at, UnsignedInt lifetime);
	UpdateSleepTime nextRing();
	void playRingFX();
	void hit(Object *victim);
	void playRing(Real radius) const;
	static Bool sweepFXOld();

	Bool m_active = FALSE;
	Coord3D m_origin;
	UnsignedInt m_startFrame = 0;
	UnsignedInt m_endFrame = 0;
	Real m_done = 0.0f;				///< the ring's radius now
	Real m_step = 0.0f;				///< ... more each frame
	Real m_reach = 0.0f;			///< ... till it is more than this
	UnsignedInt m_nextFX = 0;
	std::vector<ObjectID> m_hit;
};
