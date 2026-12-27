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
// CC3AISpecialPowerUpdate.h -- Command & Conquer 3 1.9 AISpecialPowerUpdate
// (AISpecialPowerUpdate.xsd; IDA 0x670D2F ctor, 0x5E2604 lazy init binding
// CommandButtonName / SecondaryCommandButtonName from unit's LogicCommandSet,
// 0x5E28A3 update with 0x495501 human-player auto-disable, 0x6D104A 19-case
// AISpecialPowerHeuristic factory, 0x6E10EB / 0x6CE7D3 / 0x6CE81C evaluation
// and command execution, 0x5E2A02 xfer).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/KindOf.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

class RA3LogicCommand;

enum CC3AISpecialPowerType CPP_11(: Int)
{
	CC3_AI_SP_BASIC_SELF_BUFF = 0,
	CC3_AI_SP_AOE_BUFF = 1,
	CC3_AI_SP_CAPTURE_BUILDING = 2,
	CC3_AI_SP_ENEMY_TYPE_KILLER_STRUCTURES = 3,
	CC3_AI_SP_RANGED_AOE_ATTACK = 4,
	CC3_AI_SP_MOVEMENT = 5,
	CC3_AI_SP_BUILD_CONYARD = 6,
	CC3_AI_SP_BUFF_ALLY = 7,
	CC3_AI_SP_SUPERWEAPON = 8,
	CC3_AI_SP_REINFORCEMENT = 9,
	CC3_AI_SP_HEAL_AOE = 10,
	CC3_AI_SP_TARGET_STEALTH = 11,
	CC3_AI_SP_SPECIFIC_UNIT = 12,
	CC3_AI_SP_SEED_TIBERIUM = 13,
	CC3_AI_SP_EMP_COUNTER = 14,
	CC3_AI_SP_DECOY_ARMY = 15,
	CC3_AI_SP_STANCE_BATTLE = 16,
	CC3_AI_SP_STANCE_AGGRESSIVE = 17,
	CC3_AI_SP_STANCE_HOLD_GROUND = 18,
	CC3_AI_SP_COUNT = 19
};

class CC3AISpecialPowerUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_commandButtonName;
	AsciiString m_secondaryCommandButtonName;
	Int m_specialPowerAIType = CC3_AI_SP_BASIC_SELF_BUFF;
	Real m_specialPowerRadius = -1.0f;
	Real m_reinforceDistance = 0.0f;
	AsciiString m_spellMakesAStructure;
	AsciiString m_specificUnit;
	std::vector<AsciiString> m_unitKindOf;
	std::vector<AsciiString> m_allyUnitInclude;
	std::vector<AsciiString> m_allyUnitExclude;
	std::vector<AsciiString> m_enemyUnitInclude;
	std::vector<AsciiString> m_enemyUnitExclude;
	Int m_minimumCutoff = 0;
	Real m_updateTimeSeconds = 1.0f;
	Int m_maxFrequency = 0;
	Bool m_randomizeTargetLocation = FALSE;

	CC3AISpecialPowerUpdateModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
};

class CC3AISpecialPowerUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3AISpecialPowerUpdate, "CC3AISpecialPowerUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(CC3AISpecialPowerUpdate, CC3AISpecialPowerUpdateModuleData)

public:
	CC3AISpecialPowerUpdate(Thing *thing, const ModuleData *moduleData);

	static CC3AISpecialPowerUpdate *of(const Object *obj);

	virtual UpdateSleepTime update() override;

	Bool isEnabledForAI() const { return m_enabled; }
	Bool isInitialized() const { return m_initialized; }

private:
	void lazyInit();
	Bool isCommandReadyAndAffordable(const RA3LogicCommand *cmd) const;
	Bool evaluateHeuristic(Object *&outTargetObj, Coord3D &outTargetPos, Bool &outUsePos) const;
	void executeHeuristicCommand(const RA3LogicCommand *cmd, Object *targetObj, const Coord3D &targetPos, Bool usePos);
	Real effectiveScanRange() const;
	Bool isUnitEngaged() const;

	const RA3LogicCommand *m_primaryCommand = nullptr;
	const RA3LogicCommand *m_secondaryCommand = nullptr;
	Real m_castRange = 0.0f;
	Bool m_enabled = FALSE;
	Bool m_initialized = FALSE;
	UnsignedInt m_elapsedFrames = 0;
	Bool m_decoyPendingSecondary = FALSE;
	Coord3D m_decoyTargetPos = {0.0f, 0.0f, 0.0f};
};
