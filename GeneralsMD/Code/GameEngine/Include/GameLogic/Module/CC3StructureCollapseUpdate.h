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
// CC3StructureCollapseUpdate.h -- Command & Conquer 3 1.9 StructureCollapseUpdate
// (0x6707EC ctor, 0x656A56 onDie, 0x65698A beginStructureCollapse,
// 0x5C86E7 getCollapseHeight, 0x656B10 update, 0x64E4EE doPhaseStuff,
// 0x64E5AC doCollapseDoneStuff, 0x5EB4D7 getDisabledTypesToProcess,
// 0x5EB4EF xfer).
// ---------------------------------------------------------------------------

#pragma once

#include <vector>

#include "Common/DisabledTypes.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/RA3DieModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"

class SageFXList;
class WeaponTemplate;
class DamageInfo;

//-------------------------------------------------------------------------------------------------
enum CC3StructureCollapsePhaseType CPP_11(: Int)
{
	CC3_SCPHASE_INITIAL = 0,
	CC3_SCPHASE_DELAY,
	CC3_SCPHASE_BURST,
	CC3_SCPHASE_ALMOST_FINAL,
	CC3_SCPHASE_FINAL,

	CC3_SC_PHASE_COUNT
};

//-------------------------------------------------------------------------------------------------
class CC3StructureCollapseUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_minCollapseDelay = 0;   ///< +8 raw logic frames
	UnsignedInt m_maxCollapseDelay = 0;   ///< +12 raw logic frames
	UnsignedInt m_minBurstDelay = 9999;   ///< +16 raw logic frames
	UnsignedInt m_maxBurstDelay = 0;      ///< +20 raw logic frames
	Int m_bigBurstFrequency = 0;          ///< +24
	Real m_collapseDamping = 0.0f;        ///< +28
	Real m_maxShudder = 0.0f;             ///< +32
	Real m_collapseHeight = 0.0f;         ///< +36
	const WeaponTemplate *m_crushingWeapon = nullptr; ///< +40
	RA3OCLVec m_ocls[CC3_SC_PHASE_COUNT]; ///< +44
	std::vector<const SageFXList *> m_fxs[CC3_SC_PHASE_COUNT]; ///< +52
	Bool m_hasDieMux = FALSE;             ///< +60 optional DieMuxData pointer present
	RA3DieMuxData m_dieMuxData;
	Bool m_destroyObjectWhenDone = FALSE; ///< +64

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3StructureCollapseUpdate : public UpdateModule,
                                   public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3StructureCollapseUpdate, "CC3StructureCollapseUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(CC3StructureCollapseUpdate, CC3StructureCollapseUpdateModuleData)

public:
	CC3StructureCollapseUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | MODULEINTERFACE_DIE; }

	virtual DieModuleInterface *getDie() override { return this; }
	virtual DisabledMaskType getDisabledTypesToProcess() const override;
	virtual UpdateSleepTime update() override;
	virtual void onDie(const DamageInfo *damageInfo) override;

private:
	enum CollapseStateType
	{
		COLLAPSESTATE_STANDING = 0,
		COLLAPSESTATE_WAITINGFORCOLLAPSESTART = 1,
		COLLAPSESTATE_COLLAPSING = 2,
		COLLAPSESTATE_DONE = 3
	};

	void beginStructureCollapse(const DamageInfo *damageInfo);
	Real getCollapseHeight() const;
	void doPhaseStuff(CC3StructureCollapsePhaseType phase, const Coord3D *targetPos);
	void doCollapseDoneStuff();

	UnsignedInt m_collapseFrame = 0;      ///< +44
	UnsignedInt m_burstFrame = 0;         ///< +48
	CollapseStateType m_collapseState = COLLAPSESTATE_STANDING; ///< +52
	Real m_collapseVelocity = 0.0f;       ///< +56
	Real m_currentHeight = 0.0f;          ///< +60
	Coord3D m_initialPosition;            ///< +64..72
	Bool m_crushingWeaponFired = FALSE;   ///< +76
};
