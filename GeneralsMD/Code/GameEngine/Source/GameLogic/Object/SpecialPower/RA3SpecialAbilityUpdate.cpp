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

// RA3SpecialAbilityUpdate.cpp -- Red Alert 3's SpecialAbilityUpdate, WeaponFireSpecialAbilityUpdate (RA3SpecialAbilityUpdate.h, R5.9)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/RA3Player.h"
#include "Common/SageSettings/SageBuildSystemSettings.h"
#include "Common/CustomSageRules.h"	// (e22_reach) rules 4


#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/CC3BuildAssistant.h"
#include "Common/SageAssetManager.h"	// (E265M 12-16) SageAssetManager::gameForEngineName
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/DrawModule.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3StructureSellUpdate.h"
#include "Common/BitFlagsIO.h"
#include "Common/GameAudio.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3Mover.h"	// CustomSageEngine (rules 4, E147 RP11 (c)-2) RA3Mover::takePose
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3DominateEnemySpecialPower.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/CC3TiberiumThiefSpecialAbilityUpdate.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"	// (rules 4, SM-17) LOSE_STEALTH_ON_TRIGGER
#include "GameLogic/Module/RA3EjectPassengersUpdate.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/Module/RA3ProductionUpdateInfo.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3SecondaryDamageTracker.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3TurretAI.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameClient/RA3DrawableExtension.h"

// (R6.10) how near a place one that stopped going there counts as there: a pathfinding cell and a half
static const Real ARRIVED_NEAR = 15.0f;
// (R8.7) one going to a place that gets no nearer for APPROACH_PATIENCE within APPROACH_NEAR of it is there when
// SETTLE_NEAR (else it gives up)
static const Real SETTLE_NEAR = 60.0f;
static const Real APPROACH_NEAR = 200.0f;
#define APPROACH_PATIENCE ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 10))

//-------------------------------------------------------------------------------------------------
static void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<RA3ObjectFilter *>(store)->parse(ini);
}

//-------------------------------------------------------------------------------------------------
/// (multi-game 1.3.10b) SwitchLocomotors (RA3SpecialAbilityUpdateModuleData::SWITCH_*)
static const char *const SwitchLocomotorsNames[] = { "NONE", "FLY", "LAND", nullptr };
/// (multi-game 1.3.10b) landed: this near the ground
static const Real LANDED_HEIGHT = 1.0f;
static void parseAbilityTime(INI *ini, void *, void *store, const void *);   // (IDA round 9, 9.3.3: below)
/// (multi-game 1.3.10b) at most this long coming down (then its own locomotor set all the same)
#define LAND_PATIENCE ((UnsignedInt)(10 * LOGICFRAMES_PER_SECOND))

/// ActivatePower = <power> <0 its own place, 1 the target's, 2 the target>
static void parseActivated(INI *ini, void *, void *store, const void *)
{
	RA3SpecialAbilityUpdateModuleData::Activated a = { nullptr, 1 };
	RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI(ini, nullptr, &a.power, nullptr);
	a.at = INI::scanInt(ini->getNextToken());
	if (a.power != nullptr)
		static_cast<std::vector<RA3SpecialAbilityUpdateModuleData::Activated> *>(store)->push_back(a);
}

static void parseIntVectorAppend(INI *ini, void *, void *store, const void *)
{
	std::vector<Int> *vec = static_cast<std::vector<Int> *>(store);
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		vec->push_back(INI::scanInt(token));
}

void RA3SpecialAbilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_specialPowerTemplate) },
		{ "Weapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_weapon) },
		{ "StartAbilityRange", INI::parseReal, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_startAbilityRange) },
		{ "UnpackTime", parseAbilityTime, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_unpackTime) },
		{ "PackTime", parseAbilityTime, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_packTime) },
		{ "PreparationTime", parseAbilityTime, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_prepTime) },
		{ "StartRechargeOnExit", INI::parseBool, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_rechargeOnExit) },
		{ "ActivatePower", parseActivated, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_activated) },
		{ "BusyTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_busyTime) },
		{ "UnpackConditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_unpackConditions) },
		{ "ActiveConditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_activeConditions) },
		{ "UnpackingConditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_unpackingConditions) },
		{ "PackingConditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_packingConditions) },
		{ "SpecialWeaponConditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_specialWeaponConditions) },	// (rules 4, MC-1 L2)
		{ "FaceTarget", INI::parseBool, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_faceTarget) },
		{ "WeaponSlotID", INI::parseInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_weaponSlotId) },
		{ "WeaponSlotOrdering", INI::parseInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_weaponSlotOrdering) },
		{ "TriggerSound", INI::parseAsciiString, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_triggerSound) },
		{ "TriggerStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_triggerStatus) },
		{ "ExitClearStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_exitClearStatus) },
		{ "DominateRadius", INI::parseReal, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_dominateRadius) },
		{ "DominateFilter", parseFilter, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_dominateFilter) },
		{ "DominatedFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_dominatedFX) },
		{ "ReplaceWith", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_replaceWith) },
		{ "ProjectileReplaceOCL", RA3ObjectCreationListStore::parseRA3ObjectCreationList, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_projectileReplaceOCL) },
		{ "ReplaceUnpackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_replaceUnpackTime) },
		{ "RA3ReplaceUnpackFrames", INI::parseInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_ra3ReplaceUnpackFrames) },
		{ "ReplaceOptions", RA3SpecialAbilityUpdateModuleData::parseReplaceOptions, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_replaceOptions) },
		{ "Assemble", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_assemble) },
		{ "AssemblyTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_assemblyTime) },
		{ "AssemblyCondition", INI::parseAsciiString, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_assemblyCondition) },
		{ "BusyDuringAssembly", INI::parseBool, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_busyDuringAssembly) },
		{ "ChainedPower", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_chainedPower) },
		{ "SwitchLocomotors", INI::parseIndexList, SwitchLocomotorsNames, offsetof(RA3SpecialAbilityUpdateModuleData, m_switchLocomotors) },
		{ "LandingRange", INI::parseReal, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_landingRange) },
		{ "Teleport", INI::parseBool, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_teleport) },
		{ "TeleportMaxDistance", INI::parseReal, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_teleportMaxDistance) },
		{ "TeleportHeight", INI::parseReal, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_teleportHeight) },
		{ "SourceWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_sourceWeapon) },
		{ "DestinationWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_destinationWeapon) },
		{ "ReconstituteStoredCommand", INI::parseBool, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_reconstitute) },
		{ "MustFinish", INI::parseBool, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_mustFinish) },
		{ "BusyDuringUnpack", INI::parseBool, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_busyDuringUnpack) },
		{ "BusyDuringPack", INI::parseBool, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_busyDuringPack) },
		{ "BusyTimeR4", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_busyTimeR4) },	// (the BUSY package)
		{ "FreezeTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_freezeTime) },
		{ "TriggerStatusR4", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_triggerStatusR4) },
		{ "ExitClearStatusR4", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_exitClearStatusR4) },
		{ "AbilityOptions", RA3SpecialAbilityUpdateModuleData::parseAbilityOptions, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_abilityOptions) },
		{ "ParalyzeAbortTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_paralyzeAbortTime) },	// (rules 4, F-13)
		{ "ClearTriggerDistance", INI::parseReal, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_clearTriggerDistance) },	// (rules 4, E147 RP11 (b))
		{ "BeamDuration", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_beamDuration) },
		{ "BeamSweepDistance", INI::parseReal, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_beamSweepDistance) },
		{ "BeamDamageInterval", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_beamDamageInterval) },
		{ "BeamOptions", INI::parseUnsignedInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_beamOptions) },
		{ "BeamLaserIds", parseIntVectorAppend, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_beamLaserIds) },
		{ "BeamDissipateWhenTargetDead", INI::parseBool, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_beamDissipateOnDead) },
		{ "MinimumUnpackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_minimumUnpackTime) },
		{ "PersistentPrepTime", parseAbilityTime, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_persistentPrepTime) },
		{ "PersistentCount", INI::parseInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_persistentCount) },
		{ "PreTriggerUnstealthTime", parseAbilityTime, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_preTriggerUnstealth) },
		{ "PackUnpackVariationFactor", INI::parseReal, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_timeVariation) },
		{ "UnpackingVariation", INI::parseInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_packingVariation) },
		{ "PackSound", INI::parseAsciiString, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_packSound) },
		{ "UnpackSound", INI::parseAsciiString, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_unpackSound) },
		{ "ParalyzeDoneTime", parseAbilityTime, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_paralyzeDoneTime) },
		{ "AwardXPForTriggering", INI::parseInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_triggerXP) },
		{ "TriggerAttributeModifier", INI::parseAsciiString, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_triggerModifier) },
		{ "AttributeModifierDuration", parseAbilityTime, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_triggerModifierTime) },
		{ "FleeRangeAfterCompletion", INI::parseReal, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_fleeRange) },
		{ "RequireAndSpendTiberiumOnCaster", INI::parseUnsignedInt, nullptr, offsetof(RA3SpecialAbilityUpdateModuleData, m_requireAndSpendTiberium) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdateModuleData::parseReplaceOptions(INI *ini, void *, void *store, const void *)
{
	static const struct { const char *name; UnsignedInt bit; } OPTIONS[] = {
		{"CHECK_BUILD_ASSISTANT", REPLACE_CHECK_BUILD_ASSISTANT}, {"DISABLE_DURING_REPLACE", REPLACE_DISABLE_DURING_REPLACE},
		{"COPY_UPGRADES", REPLACE_COPY_UPGRADES}, {"DISABLE_NEW_OBJECT_DURING_UNPACK", REPLACE_DISABLE_NEW_OBJECT_DURING_UNPACK},
		{"IGNORE_TERRAIN_RESTRICTIONS", REPLACE_IGNORE_TERRAIN_RESTRICTIONS}, {"CLEAR_LOCATION", REPLACE_CLEAR_LOCATION},
		{"REPLACE_OVER_ENEMIES", REPLACE_OVER_ENEMIES}, {"TRANSFER_EXPERIENCE", REPLACE_TRANSFER_EXPERIENCE},
	};
	UnsignedInt *bits = static_cast<UnsignedInt *>(store);
	*bits = 0;
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		for (const auto &o : OPTIONS)
			if (stricmp(token, o.name) == 0)
				*bits |= o.bit;
}

//-------------------------------------------------------------------------------------------------
/** (the BUSY package, B4; the coordinator 11-18) "AbilityOptions = 12 26 28" (SageObjectImport's abilityOptionsLine) */
//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdateModuleData::parseAbilityOptions(INI *ini, void *, void *store, const void *)
{
	UnsignedInt *words = static_cast<UnsignedInt *>(store);
	words[0] = words[1] = 0;
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		const UnsignedInt bit = INI::scanUnsignedInt(token);
		if (bit < 64)
			words[bit / 32] |= 1u << (bit % 32);
	}
}

//-------------------------------------------------------------------------------------------------
/** (the BUSY package; the coordinator 11-18) its four switches, each rules 4 unless its _OLD=1: B1 CSE_RA3_ABILITY_BUSY_OLD,
	B2 CSE_RA3_ABILITY_FREEZE_OLD, B3 CSE_RA3_ABILITY_TRIGSTATUS_OLD, B4 CSE_RA3_ABILITY_OPTPARSE_OLD */
//-------------------------------------------------------------------------------------------------
static Bool abilitySwitchOn(const char *value)	// (CSE_LOGIC_ENV reads a literal name at each site)
{
	return RA3Pathfinder::ra3Rules4Game() && !(value != nullptr && value[0] == '1');
}
static Bool busyOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_BUSY_OLD")); }
static Bool freezeOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_FREEZE_OLD")); }
static Bool trigStatusOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_TRIGSTATUS_OLD")); }
Bool RA3SpecialAbilityUpdate::optParseOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_OPTPARSE_OLD")); }
// (rules 4, SM-17; the coordinator 11-22) CSE_RA3_ABILITY_RANGEBITS_OLD: the Options' approach and range bits, AbilityOptions'
// (so with OPTPARSE too)
Bool RA3SpecialAbilityUpdate::rangeBitsOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_RANGEBITS_OLD")) && optParseOn(); }
// (rules 4, F-13 = S-A5b; the coordinator 11-23) CSE_RA3_SCRAMBLE96_OLD: an ability aborted at any stage once its unit may not
// use its power
Bool RA3SpecialAbilityUpdate::scramble96On() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_SCRAMBLE96_OLD")); }
// CustomSageEngine (rules 4, MC-1) CSE_RA3_SPECIAL_WEAPON_MC_OLD (L2: SPECIAL_WEAPON_n), CSE_RA3_REPLACE_UNPACK201_OLD (R41A-17: UNPACKING on
// what it becomes)
Bool RA3SpecialAbilityUpdate::specialWeaponMcOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_SPECIAL_WEAPON_MC_OLD")); }
Bool RA3SpecialAbilityUpdate::replaceUnpack201On() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_REPLACE_UNPACK201_OLD")); }
Bool RA3SpecialAbilityUpdate::rauProjReplaceOn()
{
	const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
	const char *projOld = CSE_LOGIC_ENV("CSE_RAU_PROJ_REPLACE_OLD");
	return !(compatOld && compatOld[0] == '1') && !(projOld && projOld[0] == '1');
}
static Bool rauBeamAbilityOn()
{
	const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
	const char *beamOld = CSE_LOGIC_ENV("CSE_RAU_BEAM_ABILITY_OLD");
	return !(compatOld && compatOld[0] == '1') && !(beamOld && beamOld[0] == '1');
}
void RA3SpecialAbilityUpdate::rauNotePowerSelected(Object *obj, const RA3SpecialPowerTemplate *sp, Bool selected)
{
	if (!obj || (!rauProjReplaceOn() && !rauBeamAbilityOn()))
		return;
	RA3WeaponStatuses::set(obj, "SPECIAL_POWER_SELECTED", selected);
	if (selected)
		obj->setModelConditionState(MODELCONDITION_SPECIAL_POWER_SELECTED);
	else
		obj->clearModelConditionState(MODELCONDITION_SPECIAL_POWER_SELECTED);
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0u;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (RA3SpecialAbilityUpdate *a = of(*m))
			if (!sp || a->getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate == sp)
				a->m_powerSelectedFrame = selected ? now : 0u;
}
// CustomSageEngine (rules 4, result-A package 1) CSE_RA3_ABILITY_ACTIVE_OLD (R40A-3 / R41A-3: statuses 25 / 153 from the order, off at the end)
static Bool abilityActiveOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_ACTIVE_OLD")); }
// CustomSageEngine (rules 4, result-A package 3 A) CSE_RA3_REPLACE_BUSY_OLD (R40A-5 / R41B-3: the new unit frozen while it unpacks, not HELD)
static Bool replaceBusyOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_REPLACE_BUSY_OLD")); }
// CustomSageEngine (rules 4, E131 12-01, the random alignment package: claude_docs/rndpkg_1201.md) CSE_RA3_REPLACE_CLEAR_SELF_OLD: a
// ReplaceSelf's CLEAR_LOCATION leaves out nobody (7C0650 -> 551B90(template, place, angle, player, 0), E1): the unit being
// replaced is moved off too (Generals' moveObjectsForConstruction: two draws), then deleted (t44s E3: t22d-2's power plant
// cores, f155 / f312, two draws before the building's own)
static Bool replaceClearSelfOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_REPLACE_CLEAR_SELF_OLD")); }
// CustomSageEngine (rules 4, E147 12-04, the RP11 package: claude_docs/rp11pkg_1204.md; r46_trace_result.md 2-5) CSE_RA3_REPLACE_SLIDE_OLD
// ((a): 7D9670's stage after a ReplaceSelf's trigger), CSE_RA3_REPLACE_EARLY_CLEAR_OLD ((b): 70A300's early clearing),
// CSE_RA3_ABILITY_WALK_AT_ORDER_OLD ((c)-1: the walk into range sent with the order), CSE_RA3_ABILITY_RANGE_POSE_OLD ((c)-2: the
// range looked at after this frame's mover step)
static Bool replaceSlideOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_REPLACE_SLIDE_OLD")); }
static Bool replaceEarlyClearOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_REPLACE_EARLY_CLEAR_OLD")); }
static Bool walkAtOrderOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_WALK_AT_ORDER_OLD")); }
static Bool rangePoseOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_RANGE_POSE_OLD")); }
/// (CC3 1.9: 635840 asks isIdle; Red Alert 3's 8107C0 its walk's own state, E1) see update's approach. CSE_RA3_ABILITY_CIRCLER_WALK_OLD=1:
/// isMoving, as before: always yes for one that circles (755BD0)
static Bool circlerWalkOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_CIRCLER_WALK_OLD")); }
// CustomSageEngine (rules 4, E208 12-08, the 12-07 order's 9-9; r47_trace346_result.md 1-2 / 1-5, R47T3-1..-4: 81F990 -> 81F800, E1 + E2; t47p
// E3) CSE_RA3_ABILITY_APPROACH_SPOT_OLD: the walk into range (ra3Walk) goes to 81F800's approach spot (ra3ApproachSpot), not to the
// place itself; =1: to the place, as before
static Bool approachSpotOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_APPROACH_SPOT_OLD")); }
// CustomSageEngine (rules 4, E218-SPOT 12-08, 10'-c SPOT124: E208-SPOT124; 81F990 sets +124 = 0 with a spot found, 609A70 / 6114D0, E1)
// CSE_RA3_ABILITY_SPOT_NOADJUST_OLD: the walk to the approach spot claims its goal where the spot is, not moved off a cell another has
// claimed (RA3Orders::aiAbilityApproachSpot -> CHILD_NO_PICK); =1: adjusted as any move's, as before
static Bool spotNoAdjustOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_SPOT_NOADJUST_OLD")); }
/// (E208; 81F800: E = O + 300 dir) how far the approach spot's line goes
static const Real APPROACH_SPOT_REACH = 300.0f;
/// (E208; 68CE80: (int)(p x [CB11F4]), [CB11F4] = 0.05, E2) a place's cell of 20, truncated
static const Real APPROACH_SPOT_CELL = 0.05f;
/// (RP11 (a); 7D9670's fld1, E2) slid while farther than this (2D) from its place
static const Real REPLACE_SLIDE_NEAR = 1.0f;
/// (RP11 (a); [[CE97FC]+8], t46c E3: 4.0, so a turn of any size takes 4 frames) the turn's steps: the data's RotationalSnapIterations
/// (SageBuildSystemSettings)
/// (RP11 (a); C1C6F8, E2) the turn is done when | |now| - |to| | is below this
static const Real REPLACE_TURN_DONE = 0.0001f;

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E147 12-04, RP11 (c)-2; R46T-3: the original's frame runs every AI update, whose 7D7BA0 puts the step on
	the object, before the modules' (773A60), t46c E3; ours: the AI update makes the step's pose (RA3Mover::step), the physics
	(phase 2, which may come after this module in its array) puts it on) where obj is after this frame's step: the pose not put
	on yet, else as it is. CSE_RA3_ABILITY_RANGE_POSE_OLD=1: not asked */
//-------------------------------------------------------------------------------------------------
static void ra3PosAfterStep( const Object *obj, Coord3D &at )
{
	const AIUpdateInterface *ai = const_cast<Object *>(obj)->getAI();
	const RA3Mover *mover = ai != nullptr ? RA3AIUpdateInterface::fromAI(ai)->getRA3Mover() : nullptr;
	Coord3D pose;
	Real ax, ay;
	if (mover != nullptr && mover->takePose(TheGameLogic->getFrame(), &pose, &ax, &ay))
	{
		at.x = pose.x;
		at.y = pose.y;
	}
}
static Bool keepPowerOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_KEEPPOWER_OLD")); }
// CustomSageEngine (rules 4, E47 11-24, the give-back / ability package; claude_docs/gbab_1124.md) CSE_RA3_FORGET_GIVEBACK_OLD (GB-7: the
// repeated-command memory forgotten only by the RECONSTITUTE give-back), CSE_RA3_ABILITY_FACE_SNAP_OLD (R38-17 F1: within 9
// degrees the facing set to the aim)
static Bool forgetGiveBackOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_FORGET_GIVEBACK_OLD")); }
static Bool faceSnapOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_FACE_SNAP_OLD")); }
// CustomSageEngine (rules 4, E103 11-30, the ability leftovers package MC1-8; R42A-12) CSE_RA3_THROWN_HOLD_OLD: a WeaponFire ability's
// unpack / pack stand still while its unit flies itself (thrownHoldNow)
static Bool thrownHoldOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_THROWN_HOLD_OLD")); }
/// (MC1-8; WeaponFireSpecialAbilityUpdate's vtable C45008 slot 23, 76C540: "not done" while the model condition 232
/// THROWN_PROJECTILE is on, before the base step 758550 counts; slot 42 6ED4E0 the same bit, busy34.c / sm27.c, E1) a WeaponFire
/// ability (ours: the one with a Weapon, the importer's WeaponFireSpecialAbilityUpdate; DelayedWeaponFire is not imported) whose
/// unit has THROWN_PROJECTILE now (RA3SelfProjectileUpdate: the Sickle's leap, from its launch to its landing)
static Bool thrownHoldNow(const Object *obj, const RA3SpecialAbilityUpdateModuleData *d)
{
	return d->m_weapon != nullptr && thrownHoldOn() && obj->getDrawable() != nullptr &&
	       obj->getDrawable()->getModelConditionFlags().test(MODELCONDITION_THROWN_PROJECTILE);
}
static Int s_ownCalls = 0;	///< (S-A2, K) inside its own trigger (the chained power, a weapon's power): not kept
/// what it becomes is put there and takes over what it had as 7D8FA0 has it. CSE_RA3_REPLACE_SWAP_OLD=1: replaceSelfWithOld
static Bool replaceSwapOn() { return Sage::isRedAlert3Family() && abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_REPLACE_SWAP_OLD")); }
/// (7DB8D0, 7D9670, 7D8FA0, 7C6690, 70A1D0, 6EA8E0: 544E30, 544E40, E1 + E2) without an angle in the order a building stands the way its unit
/// faces, not at its PlacementViewAngle (that is the interface's and the computer's to order); and whatever was ordered, turned to 45 + 90 n
/// degrees and on the grid. CSE_RA3_REPLACE_SNAP_OLD=1: as before
static Bool replaceSnapOn() { return Sage::isRedAlert3Family() && abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_REPLACE_SNAP_OLD")); }
/// (A81320: +148, E1) 96 as its unit leaves it ends an ability that is under way, not one that is only being ordered again after it was over
/// (then it is still "packed", and unpacks). CSE_RA3_ABILITY_LEAVE_ACTIVE_OLD=1: that one too
static Bool leaveEndsActiveOnly() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ABILITY_LEAVE_ACTIVE_OLD")); }
/// (7D9670: +200, set there and by the constructor alone, E2) the turn begins once in an object's life: one that found no room, and is sent again, has
/// its first order's angle still (the original's error, kept). CSE_RA3_REPLACE_TURN_ONCE_OLD=1: with each order
static Bool turnsOnce() { return Sage::isRedAlert3Family() && abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_REPLACE_TURN_ONCE_OLD")); }
/// (7694F0: no status given, E1) what an AssembleStructure puts up never has status 2. CSE_RA3_ASSEMBLE_STATUS_OLD=1: till it has unpacked
static Bool assembleBuiltOn() { return Sage::isRedAlert3Family() && abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ASSEMBLE_STATUS_OLD")); }


//-------------------------------------------------------------------------------------------------
/** CSE_RA3_ABILITY=1: the abilities' steps in the log */
//-------------------------------------------------------------------------------------------------
static bool logAbility()
{
	static const bool on = getenv("CSE_RA3_ABILITY") && getenv("CSE_RA3_ABILITY")[0] == '1';
	return on;
}

/// (6EB150, 6EAA00: KindOf 9 STRUCTURE)
static Bool isPlacedLikeStructure( const ThingTemplate *tt )
{
	if (tt == nullptr)
		return FALSE;
	if (tt->isKindOf(KINDOF_STRUCTURE))
		return TRUE;
	// Uprising Giga-Fortress: VEHICLE with UNIT_BUILT_LIKE_STRUCTURE + UnitUnpackUpdate + water Buildability
	return RA3StructureUnpackUpdate::dataOf(tt) != nullptr && RA3ProjectedBuildabilityInfo::of(tt) != nullptr;
}

static Bool replaceUnpackTruncOn() { return TheGlobalData->m_ra3Only && abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_REPLACE_UNPACK_TRUNC_OLD")); }
static Bool replaceSelfWaterVoiceOn() { return TheGlobalData->m_ra3Only && abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_REPLACESELF_WATER_VOICE_OLD")); }
static UnsignedInt ra3ReplaceUnpackFramesOf( const RA3SpecialAbilityUpdateModuleData *d )
{
	if (replaceUnpackTruncOn() && d->m_ra3ReplaceUnpackFrames >= 0)
		return (UnsignedInt)d->m_ra3ReplaceUnpackFrames;
	return d->m_replaceUnpackTime;
}

/** CustomSageEngine (rules 4, E256 12-14, the fourth cycle's no. 6 ASSEMBLE_PLACE_OPTS: R51-81 = R51E-63 / -64 / -66, 7C6690: 7C67CC push 1A20h ->
	7C67E1 5535F0, no bit 0 (the ground) nor bit 2 (the overlap): the map's extent (and KindOf 85's distance) only; a STRUCTURE made when
	it answers 0, any other whatever; after the loop, built or not, busy (7AE860(8, now + n) with BusyDuringAssembly), the condition timed,
	7BBFD0 (no money taken there), no announcer; E2 + E1; E239-D4 / D8 in it) CSE_RA3_ASSEMBLE_PLACE_OPTS_OLD: canAssembleThere asks the
	map's extent only (a building may stand on units and buildings), and under ASSEMBLE_BUSY's way no room (off the map) builds nothing,
	plays no announcer and goes on as with a building. (7694F0 clears nothing at the building's making: ASSEMBLE_NOCLEAR, below.) =1: the ground and the overlap looked at, no room: the building's announcer and the end, as before */
static Bool assemblePlaceOptsOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ASSEMBLE_PLACE_OPTS_OLD")); }
static Bool assembleNoClearOn() { return TheGlobalData->m_ra3Only && abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_ASSEMBLE_NOCLEAR_OLD")); }
/// CustomSageEngine (rules 4, E256 12-14, CANCEL_ABILITY_CMD) see the header
Bool RA3SpecialAbilityUpdate::ra3CancelCmdOn() { return abilitySwitchOn(CSE_LOGIC_ENV("CSE_RA3_CANCEL_ABILITY_CMD_OLD")); }

/// CustomSageEngine (rules 4, S-A1b) see setReexecDelay
Bool RA3SpecialAbilityUpdate::s_reexecDelay = FALSE;

//-------------------------------------------------------------------------------------------------
/** (S3-3, IDA round 11 11.6) CSE_RA3_ABILITY_FSM_OLD=1: a command does not call an ability off, its unit idle (not busy)
	* during its stages, as before */
//-------------------------------------------------------------------------------------------------
static bool fsmOld()
{
	const bool old = CSE_LOGIC_ENV("CSE_RA3_ABILITY_FSM_OLD") && CSE_LOGIC_ENV("CSE_RA3_ABILITY_FSM_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
/** (IDA round 9, 9.3) CSE_RA3_ABILITY_TIMING_OLD=1: the abilities' timing as before round 9 (the first step the frame
	* after the order, facing to within 5 degrees, Unpack/PackTime rounded up, ActiveModelCondition from the unpacking) */
//-------------------------------------------------------------------------------------------------
static bool abilityTimingOld()
{
	const bool old = CSE_LOGIC_ENV("CSE_RA3_ABILITY_TIMING_OLD") && CSE_LOGIC_ENV("CSE_RA3_ABILITY_TIMING_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
/** (IDA round 9, 9.3.3: 0x758730) UnpackTime, PackTime: Red Alert 3 (and Uprising) cuts its frames off, seconds x 15
	* (0.5 s: 7, not 8), two of ours each; the other games (and CSE_RA3_ABILITY_TIMING_OLD=1) as the engine, rounded up */
//-------------------------------------------------------------------------------------------------
UnsignedInt RA3SpecialAbilityUpdateModuleData::framesOf(UnsignedInt ms)
{
	const Sage::Game game = Sage::currentGame();
	if (!abilityTimingOld() && TheGlobalData->m_ra3Only && (game == Sage::Game::RedAlert3 || game == Sage::Game::Uprising || Sage::sage2PathsOn()))
		return (ms * 15u / 1000u) * (UnsignedInt)(LOGICFRAMES_PER_SECOND / 15);
	return (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)ms));
}

static void parseAbilityTime(INI *ini, void *, void *store, const void *)
{
	*(UnsignedInt *)store = RA3SpecialAbilityUpdateModuleData::framesOf(INI::scanUnsignedInt(ini->getNextToken()));
}

//-------------------------------------------------------------------------------------------------
/** A status on or off: Red Alert 3's (RA3WeaponStatuses: its weapons, what checks it) and the engine's of that name */
//-------------------------------------------------------------------------------------------------
static void setStatus(Object *obj, const AsciiString &status, Bool on)
{
	RA3WeaponStatuses::setByData(obj, status.str(), on);
}

//-------------------------------------------------------------------------------------------------
RA3SpecialAbilityUpdate::RA3SpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ), m_state(STATE_IDLE), m_target(INVALID_ID), m_atPos(FALSE),
	  m_moving(FALSE), m_stateEnd(0), m_heldForReplace(FALSE), m_assembled(INVALID_ID), m_offWork(FALSE),
	  m_bestDistance(1.0e9f), m_bestFrame(0), m_angle(INVALID_ANGLE)
{
	m_targetPos.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3SpecialAbilityUpdate::~RA3SpecialAbilityUpdate()
{
	if( m_machine != nullptr )
	{
		m_machine->halt();
		deleteInstance( m_machine );
		m_machine = nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
// 1.12's special ability (C3FD10). A machine of its own (8107C0: RA3FsmTableAbility.inl) takes its unit there, turns it, unpacks, gets ready,
// triggers and packs up, from the order on (73F6E0) and then once a frame (773A60); the unit's machine only waits in 96. The kinds of ability
// have their own trigger, end and so on (RA3WeaponFireSpecialAbilityUpdate, RA3ReplaceSelfSpecialAbility, RA3AssembleStructure..., RA3Dominate...).
// What none of Red Alert 3's data asks for is not here: SpecialObject, PrepSoundLoop, ActiveLoopSound, CustomAnimAndDuration, ContactPointOverride,
// AbilityAbortRange (never out of 10000000: 754130), the conditions required or rejected, tiberium, and the options 2 to 6, 8, 10, 11, 13, 14, 16 to
// 18, 21 to 25. CSE_RA3_ABILITY_MACHINE_OLD=1: RA3SpecialAbilityUpdateOld.inl
//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::ra3MachineOn()
{
	return TheGlobalData && TheGlobalData->m_ra3Only && !Sage::tiberiumGame() && abilitySwitchOn( CSE_LOGIC_ENV( "CSE_RA3_ABILITY_MACHINE_OLD" ) );
}

Bool RA3SpecialAbilityUpdate::uprisingSteps()
{
	return Sage::currentGame() == Sage::Game::Uprising && ra3MachineOn() && abilitySwitchOn( CSE_LOGIC_ENV( "CSE_RAU_ABILITY_MACHINE_OLD" ) );
}

Bool RA3SpecialAbilityUpdate::showsStages() const
{
	return !( uprisingSteps() && getObject()->isKindOf( KINDOF_DISGUISER ) );
}

Bool RA3SpecialAbilityUpdate::kindsOn() { return ra3MachineOn() && abilitySwitchOn( CSE_LOGIC_ENV( "CSE_RA3_ABILITY_KINDS_OLD" ) ); }

RA3SpecialAbilityUpdate *RA3SpecialAbilityUpdate::of( BehaviorModule *module )
{
	RA3SpecialAbilityUpdate *ability = dynamic_cast<RA3SpecialAbilityUpdate *>( module );
	return ability != nullptr && ability->countsAsAbility() ? ability : nullptr;
}

/// (not Uprising's beam and projectile that becomes something: classes of its own)
Bool RA3SpecialAbilityUpdate::ownMachine() const
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	return ra3MachineOn() && d->m_beamDuration == 0 && ( d->m_minimumUnpackTime == 0 || uprisingSteps() ) && d->m_projectileReplaceOCL == nullptr && !d->m_teleport &&
		d->m_switchLocomotors == RA3SpecialAbilityUpdateModuleData::SWITCH_NONE &&
		( d->m_replaceWith.empty() || d->m_weapon == nullptr || !RA3WeaponTemplate::of( d->m_weapon ).isRA3ProjectileSelf() );
}

/// (6DDDD0)
RA3SpecialAbilityUpdate *RA3SpecialAbilityUpdate::ofPower( Object *obj, UnsignedInt power )
{
	for( BehaviorModule **m = obj != nullptr ? obj->getBehaviorModules() : nullptr; m != nullptr && *m; ++m )
		if( RA3SpecialAbilityUpdate *ability = of( *m ) )
		{
			const RA3SpecialPowerTemplate *its = ability->getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate;
			if( its != nullptr && its->getID() == power )
				return ability;
		}
	return nullptr;
}

SageChildMachine *RA3SpecialAbilityUpdate::abilityMachine()
{
	if( m_machine == nullptr )
		m_machine = SageFsm::makeAbilityMachine( getObject(), getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate->getID() );
	return m_machine;
}

RA3SpecialPowerModule *RA3SpecialAbilityUpdate::powerModule() const
{
	return RA3ObjectExtension::specialPowerModule( getObject(), getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate );
}

Object *RA3SpecialAbilityUpdate::targetObject() const
{
	return m_target != INVALID_ID ? TheGameLogic->findObjectByID( m_target ) : nullptr;
}

/// a model condition by its name, when there is one of that name
void RA3SpecialAbilityUpdate::show( const char *condition, Bool on )
{
	const Int bit = ModelConditionFlags::getSingleBitFromName( condition );
	if( bit >= 0 && on )
		getObject()->setModelConditionState( (ModelConditionFlagType)bit );
	else if( bit >= 0 )
		getObject()->clearModelConditionState( (ModelConditionFlagType)bit );
}

void RA3SpecialAbilityUpdate::showPackingType( Bool on )
{
	static const char *const TYPES[] = { "PACKING_TYPE_1", "PACKING_TYPE_2", "PACKING_TYPE_3", "PACKING_TYPE_4", "PACKING_TYPE_5", "PACKING_TYPE_6" };
	const Int its = getRA3SpecialAbilityUpdateModuleData()->m_packingVariation;
	for( Int i = 0; i < (Int)ARRAY_SIZE( TYPES ); ++i )
		if( !on || i + 1 == its )
			show( TYPES[i], on );
}

/// (710290)
void RA3SpecialAbilityUpdate::showNothing()
{
	static const char *const ITS[] = { "UNPACKING", "PACKING", "FIRING_A", "RAISING_FLAG", "PREPARING", "CHARGING", "START_CAPTURE", "CANCEL_CAPTURE" };
	for( const char *condition : ITS )
		show( condition, FALSE );
	showPackingType( FALSE );
}

/// THROWN_PROJECTILE: its unit flies itself (the Sickle's leap)
Bool RA3SpecialAbilityUpdate::isThrown( const Object *obj )
{
	return obj->getDrawable() != nullptr && obj->getDrawable()->getModelConditionFlags().test( MODELCONDITION_THROWN_PROJECTILE );
}

/// (70B2A0) what it fires at no object goes that far off its place: two draws, the way and how far
void RA3SpecialAbilityUpdate::scatter( Coord3D &at, const WeaponTemplate *weapon )
{
	const Real radius = weapon->getScatterRadius();
	if( radius <= 0.001f )
		return;
	const Real way = GameLogicRandomValueReal( 0.0f, 2.0f * PI ), off = GameLogicRandomValueReal( 0.0f, radius );
	at.x += DETMATH_cosf( way ) * off;
	at.y += DETMATH_sinf( way ) * off;
}

Bool RA3SpecialAbilityUpdate::isPlacedAsBuilding( const ThingTemplate *tt ) { return isPlacedLikeStructure( tt ); }

UnsignedInt RA3SpecialAbilityUpdate::replaceUnpackFrames() const { return ra3ReplaceUnpackFramesOf( getRA3SpecialAbilityUpdateModuleData() ); }

/// (727930) no command is taken till then
void RA3SpecialAbilityUpdate::busyTill( UnsignedInt frame )
{
	if( AIUpdateInterface *ai = getObject()->getAI() )
		RA3AIUpdateInterface::fromAI( ai )->ra3StartBusy( frame );
}

/// (753BB0, 4F9A00) LOSE_STEALTH_ON_TRIGGER
void RA3SpecialAbilityUpdate::uncover()
{
	if( RA3SpecialDisguiseUpdate *disguise = RA3SpecialDisguiseUpdate::of( getObject() ) )
		disguise->ra3Undisguise();
	RA3InvisibilityManager::detect( getObject(), nullptr, 0 );
}

/// a time varies by TimeVariation of it either way
UnsignedInt RA3SpecialAbilityUpdate::varied( UnsignedInt frames ) const
{
	const Real by = getRA3SpecialAbilityUpdateModuleData()->m_timeVariation;
	return by > 0.0f ? (UnsignedInt)( GameLogicRandomValueReal( 1.0f - by, 1.0f + by ) * (Real)frames ) : frames;
}

static void playAt( const AsciiString &sound, const Object *obj )
{
	if( sound.isEmpty() || TheAudio == nullptr )
		return;
	AudioEventRTS event( sound );
	event.setObjectID( obj->getID() );
	TheAudio->addAudioEvent( &event );
}

//-------------------------------------------------------------------------------------------------
/** (73F6E0) the order: what was, forgotten; its goal; its unit into 96, but not with DO_NOT_DO_AI_SPECIAL_POWER; its other abilities that are at
	* work called off; its machine begun: with a target and a unit that can move by going there, else by unpacking. What takes no time is done when
	* this returns. INSTANT without a target: only its trigger.
	* The original's error, kept: ordered again while its unit still waits for it, it is ended first, and that ending takes the "packed" from it that
	* it was just given: it does not unpack then (nor pack up), but goes off at once.
	* A player's or a computer's order to a unit that takes none now does not come as far as here: 81D5E0 lets it wait, 70AB10 refuses it (ours:
	* keepsForLater). What a script fires does: it begins at once, only the order 96 to its unit waits (787500; ra3KeepPowerState) */
Bool RA3SpecialAbilityUpdate::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *power, const Object *targetObj, const Coord3D *targetPos,
	const Waypoint *way, UnsignedInt options )
{
	if( !ownMachine() )
		return initiateOld( power, targetObj, targetPos, way, options );
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	if( power == nullptr || power != d->m_specialPowerTemplate )
		return FALSE;
	Object *obj = getObject();
	AIUpdateInterface *ai = obj->getAI();
	// (73F6E0, E1) it asks for none of 77, 93 and TEMPORARILY_BUSY, whatever starts it: only an order waits, before it comes here (81D5E0: RA3OrderChain;
	// the computer's does here). CSE_RA3_ABILITY_HELD_OLD=1: what no script fires waits
	const char *heldOld = CSE_LOGIC_ENV( "CSE_RA3_ABILITY_HELD_OLD" );
	const Bool heldNew = !( heldOld != nullptr && heldOld[0] == '1' ), byScript = BitIsSet( options, COMMAND_FIRED_BY_SCRIPT );
	const Bool startsFirst = ( byScript || ( heldNew && !RA3Orders::givingPowerOrder() ) ) && RA3AIUpdateInterface::ra3AbilityStartsFirst();
	// (7B5E70, 7B5ED0, 7B5F30: 70AB10, E1 + E2) but it does not come here at all for a unit that is TEMPORARILY_BUSY, for ours a time of its AI's and no
	// disabled type: no power ignores that. One disabled by a type the power ignores as well gets through
	if( heldNew && startsFirst && !byScript && ai != nullptr && s_ownCalls == 0 && RA3SpecialPowerModule::ra3DisabledGateOn() &&
		!obj->getDisabledFlags().any() && RA3AIUpdateInterface::fromAI( ai )->ra3FrozenNow() )
	{
		const RA3SpecialPowerModule *module = powerModule();
		if( module == nullptr || !module->ignoresTemporarilyBusy() )
			return TRUE;
	}
	if( ai != nullptr && s_ownCalls == 0 && !startsFirst && keepsForLater( ai, power, targetObj, targetPos, options ) )
		return TRUE;

	if( m_active && uprisingSteps() )		// (755982: that error is put right there)
		end( FALSE, TRUE );
	m_target = INVALID_ID;
	m_targetPos.zero();
	m_atPos = FALSE;
	m_angle = INVALID_ANGLE;
	m_stage = STAGE_PACKED;
	m_animLeft = m_prepLeft = m_triggers = 0;
	m_goesBack = FALSE;
	m_timesLeft = d->m_persistentCount > 0 ? d->m_persistentCount - 1 : d->m_persistentCount;		// (-1, the default: without end)
	m_replacing = m_earlyCleared = FALSE;
	if( !turnsOnce() )
		m_stageTurning = FALSE;
	m_orderFrame = TheGameLogic->getFrame();
	showNothing();

	SageChildMachine *machine = abilityMachine();
	m_noTarget = targetObj == nullptr && targetPos == nullptr;
	if( targetObj != nullptr )
	{
		m_target = targetObj->getID();
		machine->setGoalObject( targetObj );
		machine->setGoalPoint( targetObj->getPosition(), FLT_MAX );
		m_walkGoal = *targetObj->getPosition();
	}
	else if( targetPos != nullptr )
	{
		m_targetPos = *targetPos;
		m_atPos = TRUE;
		m_angle = s_orderAngle;
		machine->setGoalPoint( targetPos, FLT_MAX );
		if( m_angle != INVALID_ANGLE )
			machine->setAngle( m_angle );
	}
	else if( optBit( INSTANT ) )
	{
		trigger();
		if( RA3SpecialPowerModule *module = powerModule() )
			module->markSpecialPowerTriggered( nullptr, FALSE );
		end( FALSE, TRUE );
		return TRUE;
	}
	if( ai == nullptr )
		return TRUE;

	obj->setModelConditionFlags( d->m_activeConditions );
	if( !optBit( DO_NOT_DO_AI ) )
	{
		machine->lock( "RA3SpecialAbilityUpdate: its unit goes to wait for it" );
		if( !RA3AIUpdateInterface::fromAI( ai )->ra3KeepPowerState( power->getID(), const_cast<Object *>( targetObj ), BitIsSet( options, COMMAND_FIRED_BY_SCRIPT ) ) )
			takeUnit( ai, const_cast<Object *>( targetObj ) );
		machine->unlock();
	}
	RA3WeaponStatuses::set( obj, "NO_AUTO_ACQUIRE", TRUE );
	RA3AIUpdateInterface::fromAI( ai )->ra3ScanFreezeEdge();
	if( d->m_unpackTime == 0 || ( m_noTarget && optBit( SKIP_PACKING_WITH_NO_TARGET ) ) )
		m_stage = STAGE_UNPACKED;
	m_active = TRUE;
	RA3WeaponStatuses::set( obj, "SPECIALABILITY_ACTIVE", TRUE );
	endOthers();

	if( logAbility() )
		fprintf( stderr, "[ra3ability] frame %u %s %u: %s at %s\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(),
			power->getName().str(), targetObj != nullptr ? targetObj->getTemplate()->getName().str() : targetPos != nullptr ? "a place" : "none" );
	machine->setState( obj->isKindOf( KINDOF_IMMOBILE ) || m_noTarget ? 99 : 1 );
	ai = obj->getAI();		// (its trigger can have given it another: a toggle's state)
	if( !obj->isDestroyed() && ai != nullptr )
		ai->wakeAIUpNow();
	setWakeFrame( obj, m_active ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER );
	return TRUE;
}

/// (787EC0, and 96 left for itself ends the ability that is waited for)
void RA3SpecialAbilityUpdate::takeUnit( AIUpdateInterface *ai, Object *target )
{
	const UnsignedInt power = getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate->getID();
	if( SageFsm::waitsForPower( ai, power ) && ( m_active || !leaveEndsActiveOnly() ) )
		end( FALSE, TRUE );
	RA3AIUpdateInterface::fromAI( ai )->ra3StoreCommand();
	m_madeBusy = !RA3Orders::aiDoSpecialPower( ai, RA3Orders::ORIGIN_ABILITY, power, target, CMD_FROM_AI );
	if( m_madeBusy )
	{
		const RA3Orders::NoCommand ours;
		RA3Orders::aiBusy( ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI );	// (a unit whose machine has no 96)
	}
	RA3AIUpdateInterface::fromAI( ai )->ra3LastCommandIsNone( RA3AIUpdateInterface::ra3DupAbilityType() );
}

void RA3SpecialAbilityUpdate::takeUnitFor( Object *obj, UnsignedInt power, Object *target )
{
	RA3SpecialAbilityUpdate *its = ofPower( obj, power );
	if( its != nullptr && obj->getAI() != nullptr )
		its->takeUnit( obj->getAI(), target );
}

Bool RA3SpecialAbilityUpdate::keepsForLater( AIUpdateInterface *ai, const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *at,
	UnsignedInt options )
{
	return RA3AIUpdateInterface::fromAI( ai )->ra3KeepPowerOrder( power, target, at, s_orderAngle, options );
}

/// (73F6E0: those whose machine is in 99 to 102, 6F6040)
void RA3SpecialAbilityUpdate::endOthers()
{
	for( BehaviorModule **m = getObject()->getBehaviorModules(); *m; ++m )
	{
		RA3SpecialAbilityUpdate *other = of( *m );
		if( other != nullptr && other != this && other->isAtWork() )
			other->end( FALSE, TRUE );
	}
	RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze( getObject() );
}

Bool RA3SpecialAbilityUpdate::turnsNow( const Object *obj )
{
	for( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
	{
		const RA3SpecialAbilityUpdate *ability = dynamic_cast<const RA3SpecialAbilityUpdate *>( *m );
		if( ability != nullptr && ability->m_machine != nullptr && ability->m_machine->getCurrentStateID() == 87 )
			return TRUE;
	}
	return FALSE;
}

/// (6F6040) unpacking to packing up; but not packing up, or packed, for a power that has no reload
Bool RA3SpecialAbilityUpdate::isAtWork() const
{
	const RA3SpecialPowerTemplate *power = getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate;
	if( m_stage == STAGE_NONE || m_machine == nullptr || ( ( m_stage == STAGE_PACKING || m_stage == STAGE_PACKED ) && power != nullptr && power->getReloadTime() == 0 ) )
		return FALSE;
	const StateID now = m_machine->getCurrentStateID();
	return now >= 99 && now <= 102;
}

//-------------------------------------------------------------------------------------------------
/** (773A60) dead: ended. CHECK_SPECIALPOWER_REQUIREMENTS_DURING_UPDATE: called off when its power may not have its target any more. It goes after its
	* target where that is now; one that is gone, to where it was. Its machine over, whether it got there or not: ended, and its unit's machine back
	* to its default state, unless its command is given back (RECONSTITUTE_STORED_COMMAND) or another power follows */
UpdateSleepTime RA3SpecialAbilityUpdate::update()
{
	if( !ownMachine() )
		return updateOld();
	if( m_abortBusy > 0 )
	{
		const UnsignedInt frames = m_abortBusy;
		m_abortBusy = 0;
		if( AIUpdateInterface *ai = getObject()->getAI() )
			RA3AIUpdateInterface::fromAI( ai )->ra3BusyFor( frames );
	}
	if( !m_active && m_stage == STAGE_NONE )
		return UPDATE_SLEEP_FOREVER;
	// (6F61B0: DisabledTypesToProcess, HELD; so not while TEMPORARILY_BUSY, for ours a time of its AI's. E3 t38gsa: a dog's bark, 2 s of each:
	// f9642 to f9701)
	if( const AIUpdateInterface *ai = getObject()->getAI() )
		if( RA3AIUpdateInterface::fromAI( ai )->ra3FrozenNow() )
			return UPDATE_SLEEP_NONE;
	const Bool was = m_inUpdate;
	m_inUpdate = TRUE;
	const Bool goesOn = step();
	m_inUpdate = was;
	return goesOn && m_active ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
}

Bool RA3SpecialAbilityUpdate::step()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	Object *obj = getObject();
	if( obj->isEffectivelyDead() )
	{
		end( TRUE, TRUE );
		return TRUE;
	}
	const Object *target = targetObject();
	const Bool refused = optBit( CHECK_REQUIREMENTS ) && ( target != nullptr ? !RA3SpecialPowerModule::ra3TargetValid( obj, d->m_specialPowerTemplate, nullptr, target, nullptr )
		: m_atPos && !RA3SpecialPowerModule::ra3TargetValid( obj, d->m_specialPowerTemplate, &m_targetPos, nullptr, nullptr, FALSE, m_angle ) );
	AIUpdateInterface *ai = obj->getAI();
	if( refused || ai == nullptr )
	{
		end( FALSE, TRUE );
		return FALSE;
	}
	if( target != nullptr )
		m_targetPos = *target->getPosition();
	const StateReturnType went = abilityMachine()->updateStateMachine();
	ai = obj->getAI();		// (its trigger can have given it another: a toggle's state)
	if( went != STATE_CONTINUE )
	{
		end( TRUE, FALSE );
		if( d->m_chainedPower == nullptr && !optBit( RECONSTITUTE ) && !obj->isDestroyed() && ai != nullptr )
			SageFsm::endWaitForPower( ai );
	}
	if( !obj->isDestroyed() && ai != nullptr )
		ai->wakeAIUpNow();		// (ours sleeps: its machine may have given it a path or a way to turn)
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// The machine's questions and orders
//-------------------------------------------------------------------------------------------------

/** (7745E0, 73FB70) from there, or from where it is once it has made its step of this frame: within StartAbilityRange of its target's edge, or of its
	* place: over the ground, its own radius less with USE_OBJECT_GEOMETRY_FOR_WITHIN_RANGE_CHECK; with the status MOVING_TO_DISMOUNT through the air
	* (73FCFB: status 94, E2; nothing in Red Alert 3 comes down that way).
	* Without a target always. Never while it flies itself; not when its target is gone. (Not here, for there is none: a target that is a
	* CHUNK_VENDOR, measured to its box) */
Bool RA3SpecialAbilityUpdate::inStartRange( const Coord3D *from ) const
{
	const Object *obj = getObject();
	if( isThrown( obj ) )
		return FALSE;
	Coord3D at = from != nullptr ? *from : *obj->getPosition();
	if( from == nullptr )
		ra3PosAfterStep( obj, at );
	const Object *target = targetObject();
	if( target == nullptr && m_target != INVALID_ID )
		return FALSE;
	if( target == nullptr && !m_atPos )
		return TRUE;
	const Coord3D &to = target != nullptr ? *target->getPosition() : m_targetPos;
	const Real dx = at.x - to.x, dy = at.y - to.y, dz = at.z - to.z;
	Real off = dx * dx + dy * dy;
	static const Int comingDown = RA3WeaponStatuses::statusIndex( "MOVING_TO_DISMOUNT" );
	if( target == nullptr && comingDown >= 0 && RA3WeaponStatuses::isOn( obj, comingDown ) )
		off += dz * dz;
	else if( target != nullptr || optBit( USE_OBJECT_GEOMETRY ) )
	{
		const Real edge = sqrtf( off ) - ( target != nullptr ? target : obj )->getGeometryInfo().getBoundingCircleRadius();
		off = edge > 0.0f ? edge * edge : 0.0f;
	}
	const Real range = getRA3SpecialAbilityUpdateModuleData()->m_startAbilityRange;
	return range * range >= off;
}

Bool RA3SpecialAbilityUpdate::mustBeInRange() const { return optBit( FAIL_WITH_INVALID_APPROACH ); }

/// (6F6140)
Bool RA3SpecialAbilityUpdate::facesTarget() const
{
	return getObject()->getAI() != nullptr && !optBit( IGNORE_FACING ) && getRA3SpecialAbilityUpdateModuleData()->m_faceTarget;
}

/// it did not get there, or there was no room (lastFailedAt, for our computer player)
void RA3SpecialAbilityUpdate::noteFailed( Int why )
{
	if( !m_atPos )
		return;
	m_failFrame = TheGameLogic->getFrame();
	m_failPos = m_targetPos;
	m_failWhy = why;
}

/// (6F60F0)
Bool RA3SpecialAbilityUpdate::needsUnpacking() const
{
	return m_stage == STAGE_PACKED && !( m_noTarget && optBit( SKIP_PACKING_WITH_NO_TARGET ) ) && getRA3SpecialAbilityUpdateModuleData()->m_unpackTime != 0;
}

/// (6F60A0)
Bool RA3SpecialAbilityUpdate::needsPacking() const
{
	return m_stage == STAGE_UNPACKED && ( isHeldUp() ||
		( !( m_noTarget && optBit( SKIP_PACKING_WITH_NO_TARGET ) ) && getRA3SpecialAbilityUpdateModuleData()->m_packTime != 0 ) );
}

/// (758730)
void RA3SpecialAbilityUpdate::startUnpacking()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	m_stage = STAGE_UNPACKING;
	m_animLeft = varied( d->m_unpackTime );
	if( uprisingSteps() && optBit( MINIMUM_UNPACK ) )		// (76E8DA) so long, in whole seconds, since its power was chosen
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		const UnsignedInt due = m_powerSelectedFrame + d->m_minimumUnpackTime / LOGICFRAMES_PER_SECOND * LOGICFRAMES_PER_SECOND;
		if( due > now )
			m_animLeft = std::max( m_animLeft, due - now );
		m_powerSelectedFrame = 0;
	}
	RA3WeaponStatuses::set( getObject(), "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING", TRUE );
	if( showsStages() )
	{
		show( "PACKING", FALSE );
		show( "UNPACKING", TRUE );
		showPackingType( TRUE );
	}
	playAt( d->m_unpackSound, getObject() );
	if( m_animLeft > 0 && optBit( BUSY_DURING_UNPACK ) )
		busyTill( TheGameLogic->getFrame() + m_animLeft );
}

/// (774230; its last parts are what only a player hears: the voice for a power done, 87C1D0's 17, and the power's EvaEventToPlayOnSuccess)
void RA3SpecialAbilityUpdate::startPacking()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	m_stage = STAGE_PACKING;
	m_animLeft = varied( d->m_packTime );
	if( m_animLeft == 0 && isHeldUp() )
		m_animLeft = 1;
	RA3WeaponStatuses::set( getObject(), "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING", TRUE );
	if( showsStages() )
	{
		show( "UNPACKING", FALSE );
		show( "RAISING_FLAG", FALSE );
		show( "PACKING", TRUE );
		showPackingType( TRUE );
	}
	playAt( d->m_packSound, getObject() );
	if( m_animLeft > 0 && optBit( BUSY_DURING_PACK ) )
		busyTill( TheGameLogic->getFrame() + m_animLeft );
}

/// (758550) FALSE: done
Bool RA3SpecialAbilityUpdate::stepAnimation()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	if( m_animLeft == 0 )
		return FALSE;
	if( m_stage == STAGE_PACKING && m_animLeft == 1 && packHeld() )
		return TRUE;
	if( m_stage == STAGE_UNPACKING || !isHeldUp() || m_animLeft > 1 )
		--m_animLeft;
	if( m_animLeft == 0 )
	{
		show( "UNPACKING", FALSE );
		show( "PACKING", FALSE );
		showPackingType( FALSE );
		if( m_stage == STAGE_UNPACKING )
		{
			if( optBit( FLIP_AFTER_UNPACKING ) )
				getObject()->setOrientation( getObject()->getOrientation() + PI );
			m_stage = STAGE_UNPACKED;
		}
		else if( m_stage == STAGE_PACKING )
			m_stage = STAGE_PACKED;
		return FALSE;
	}
	if( optBit( LOSE_STEALTH ) && m_animLeft < d->m_preTriggerUnstealth )
		uncover();
	return TRUE;
}

/// (740440) its power goes off as it begins to get ready: its modifiers, its effects at the goal
void RA3SpecialAbilityUpdate::startPreparing()
{
	m_prepLeft = getRA3SpecialAbilityUpdateModuleData()->m_prepTime;
	if( m_prepLeft > 0 && showsStages() )
	{
		show( "UNPACKING", FALSE );
		show( "RAISING_FLAG", FALSE );
		show( "PREPARING", TRUE );
		showPackingType( TRUE );
	}
	if( RA3SpecialPowerModule *module = powerModule() )
		module->markSpecialPowerTriggered( &m_targetPos, FALSE );
	RA3WeaponStatuses::set( getObject(), "USING_ABILITY", TRUE );
	RA3WeaponStatuses::set( getObject(), "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING", TRUE );
}

/// (6DB1E0)
Bool RA3SpecialAbilityUpdate::isPrepared()
{
	if( m_prepLeft == 0 )
		return TRUE;
	--m_prepLeft;
	return !inAbortRange();
}

/// (740840)
void RA3SpecialAbilityUpdate::stopPreparing()
{
	RA3WeaponStatuses::set( getObject(), "USING_ABILITY", FALSE );
	show( "PREPARING", FALSE );
}

/// (6DB120, 6DB150: the time it sets, 7F4450 sets anew)
Bool RA3SpecialAbilityUpdate::preparesAgain()
{
	if( m_timesLeft == 0 || getRA3SpecialAbilityUpdateModuleData()->m_persistentPrepTime == 0 )
		return FALSE;
	if( m_timesLeft > 0 )
		--m_timesLeft;
	return TRUE;
}

/// (7BBFD0)
void RA3SpecialAbilityUpdate::trigger()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	Object *obj = getObject();
	if( d->m_requireAndSpendTiberium > 0 )
	{
		const char *thiefOld = CSE_LOGIC_ENV( "CSE_CC3_TIBERIUM_THIEF_OLD" );
		if( !( thiefOld != nullptr && thiefOld[0] == '1' ) )
		{
			CC3TiberiumThiefSpecialAbilityUpdate *thief = CC3TiberiumThiefSpecialAbilityUpdate::of( obj );
			if( thief == nullptr || thief->getStolenAmount() < d->m_requireAndSpendTiberium )
				return;
			thief->spendStolenTiberium( d->m_requireAndSpendTiberium );
		}
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	RA3SpecialPowerModule *module = powerModule();
	if( module != nullptr && d->m_chainedPower == nullptr && !d->m_rechargeOnExit )
		module->startPowerRecharge();
	++m_triggers;
	for( const AsciiString &status : d->m_triggerStatus )
		setStatus( obj, status, TRUE );
	for( const AsciiString &status : d->m_triggerStatusR4 )
		setStatus( obj, status, TRUE );
	if( d->m_triggerXP != 0 && RA3ObjectExtension::experienceTracker( obj ) )
		RA3ObjectExtension::experienceTracker( obj )->addExperiencePoints( d->m_triggerXP );
	playAt( d->m_triggerSound, obj );
	if( optBit( LOSE_STEALTH ) )
		uncover();
	if( d->m_freezeTime > 0 )
		if( AIUpdateInterface *ai = obj->getAI() )
			RA3AIUpdateInterface::fromAI( ai )->ra3StartFreeze( now + d->m_freezeTime );
	if( d->m_triggerModifier.isNotEmpty() )
		if( SageAttributeModifierPool *pool = SageAttributeModifierPool::of( obj ) )
			pool->add( d->m_triggerModifier, (Int)d->m_triggerModifierTime );
	if( logAbility() )
		fprintf( stderr, "[ra3ability] frame %u %s %u: triggered\n", now, obj->getTemplate()->getName().str(), (unsigned)obj->getID() );
	onTriggered( targetObject(), m_targetPos );
}

/** (799660) packed up. FleeRangeAfterCompletion: that far on, the way it faces (back, when it turns about); without one the power it is chained to,
	* at the same target. (Not here: away from a MINE of its owner's that near, for nothing in Red Alert 3 lays one) */
void RA3SpecialAbilityUpdate::finished()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	Object *obj = getObject();
	m_stage = STAGE_NONE;
	if( d->m_fleeRange != 0.0f && !m_noTarget )
	{
		if( obj->getAI() != nullptr )
		{
			const Real way = optBit( FLIP_AFTER_UNPACKING ) || optBit( FLIP_AFTER_PACKING ) ? -d->m_fleeRange : d->m_fleeRange;
			const Coord3D *dir = obj->getUnitDirectionVector2D();
			m_targetPos = *obj->getPosition();
			m_targetPos.x += dir->x * way;
			m_targetPos.y += dir->y * way;
			m_goesBack = TRUE;
		}
	}
	else if( d->m_chainedPower != nullptr )
		if( RA3SpecialPowerModule *next = RA3ObjectExtension::specialPowerModule( obj, d->m_chainedPower ) )
		{
			++s_ownCalls;
			if( Object *target = targetObject() )
				next->doSpecialPowerAtObject( target, 0 );
			else if( m_atPos )
				next->doSpecialPowerAtLocation( &m_targetPos, INVALID_ANGLE, 0 );
			else
				next->doSpecialPower( 0 );
			--s_ownCalls;
		}
	end( FALSE, FALSE );
}

/** (773E10) over, or aborted: its statuses and conditions off; StartRechargeOnExit's charge when it was not aborted; its unit told to wait for
	* ParalyzeDurationWhenAborted or WhenCompleted, or to go where it flees to, or its command from before given back. (over: nothing here asks) */
void RA3SpecialAbilityUpdate::end( Bool over, Bool aborted )
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	Object *obj = getObject();
	AIUpdateInterface *ai = obj->getAI();
	RA3AIUpdateInterface *ra3Ai = ai != nullptr ? RA3AIUpdateInterface::fromAI( ai ) : nullptr;
	if( logAbility() && m_stage != STAGE_NONE )
		fprintf( stderr, "[ra3ability] frame %u %s %u: %s (stage %d)\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(),
			aborted ? "aborted" : "over", (int)m_stage );
	showNothing();
	static const char *const ITS[] = { "NO_AUTO_ACQUIRE", "USING_ABILITY", "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING", "SPECIALABILITY_ACTIVE" };
	for( const char *status : ITS )
		RA3WeaponStatuses::set( obj, status, FALSE );
	if( ra3Ai != nullptr )
		ra3Ai->ra3ScanFreezeEdge();
	if( RA3SpecialPowerModule *module = powerModule() )
	{
		module->firedByScriptIsOver();
		if( d->m_rechargeOnExit && !aborted )
			module->startPowerRecharge();
	}
	const UnsignedInt waits = aborted ? d->m_paralyzeAbortTime : d->m_paralyzeDoneTime;
	if( ra3Ai == nullptr )
	{
	}
	else if( waits > 0 )
	{
		if( !s_rootLeaves )
			ra3Ai->ra3BusyFor( waits );
		else		// (its unit's machine is changing its state: from its own update, then)
		{
			m_abortBusy = waits;
			TheGameLogic->friend_awakenUpdateModule( obj, this, TheGameLogic->getFrame() );
		}
	}
	else if( !aborted && m_goesBack )
	{
		RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI );
		if( Object *target = targetObject() )
			ai->ignoreObstacle( target );
		RA3Orders::aiMoveToPosition( ai, RA3Orders::ORIGIN_ABILITY, &m_targetPos, CMD_FROM_AI );
		m_goesBack = FALSE;
	}
	else if( !aborted && optBit( RECONSTITUTE ) && !obj->isDestroyed() )		// (76D5D0, 7DA0D9: its unit's next update gives it, before its machine;
	{																																				// in this one's own update that has been, this frame; at the order it is to come)
		ra3Ai->ra3DupForgetB3();
		ra3Ai->ra3RestoreStoredCommand();
		if( m_inUpdate )		// (880710, 8805C0, E2: phase 2, the AI's 0: the next frame's)
		{
			if( !RA3AIUpdateInterface::ra3SlotWaitsForUpdate() )
				ra3Ai->ra3GiveStoredNow();
		}
		else if( !s_rootLeaves && kindsOn() )
			ra3Ai->ra3WakeForGiveBack();
	}
	if( m_madeBusy )
	{
		m_madeBusy = FALSE;
		if( ai != nullptr && !s_rootLeaves && ai->getAIStateType() == AI_BUSY && !obj->isEffectivelyDead() )
		{
			const RA3Orders::NoCommand ours;
			RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI );
		}
	}
	m_active = FALSE;
	obj->clearModelConditionFlags( d->m_activeConditions );
	if( uprisingSteps() )
		show( "SPECIAL_POWER_SELECTED_PENDING", FALSE );
	m_stage = STAGE_NONE;
	for( const AsciiString &status : d->m_exitClearStatus )
		setStatus( obj, status, FALSE );
	for( const AsciiString &status : d->m_exitClearStatusR4 )
		setStatus( obj, status, FALSE );
	if( m_machine != nullptr && !m_machine->isLocked() )
	{
		m_machine->clear();
		m_machine->setAngle( FLT_MAX );
	}
	onEnded();
	if( !m_inUpdate && m_abortBusy == 0 )
		setWakeFrame( obj, UPDATE_SLEEP_FOREVER );
	if( ra3Ai != nullptr && !( d->m_exitClearStatus.empty() && d->m_exitClearStatusR4.empty() ) )
		ra3Ai->ra3GiveKeptCommand();
}
Bool RA3SpecialAbilityUpdate::s_rootLeaves = FALSE;

Bool RA3SpecialAbilityUpdate::ra3CanRetriggerReplace() const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_REPLACE_RETRIGGER_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	if (d->m_replaceWith.empty() && d->m_assemble.empty())
		return FALSE;
	if (ownMachine())
	{
		const StateID now = m_machine != nullptr ? m_machine->getCurrentStateID() : INVALID_STATE_ID;
		return m_active && (now == 1 || now == 83 || now == 87 || now == 110);
	}
	if (mustFinish() || m_heldForReplace)
		return FALSE;
	return m_state == STATE_APPROACH || m_state == STATE_FACE;
}

//-------------------------------------------------------------------------------------------------
/// (773A60, 7745E0: its goal, +80, or where its target is now; none: where it stands)
Bool RA3SpecialAbilityUpdate::aimPoint( Coord3D &out ) const
{
	if (m_atPos)
	{
		out = m_targetPos;
		return TRUE;
	}
	if (m_target != INVALID_ID)
	{
		const Object *t = TheGameLogic->findObjectByID(m_target);
		if (!t || t->isEffectivelyDead())
			return FALSE;
		out = *t->getPosition();
		return TRUE;
	}
	out = *getObject()->getPosition();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (7EEA00 -> 70A540 -> 51C070)
Bool RA3SpecialAbilityUpdate::activeFor(Object *obj, UnsignedInt powerID)
{
	if (!obj)
		return FALSE;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (const RA3SpecialAbilityUpdate *a = of(*m))
		{
			const RA3SpecialPowerTemplate *power = a->getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate;
			if (a->isActive() && power && power->getID() == powerID)
				return TRUE;
		}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (7EEA40 -> 773E10(0, 1)) those of this power that are under way; orderDriven: also one without a machine of its own
void RA3SpecialAbilityUpdate::callOffFor(Object *obj, UnsignedInt powerID, Bool orderDriven)
{
	if (!obj)
		return;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (RA3SpecialAbilityUpdate *a = of(*m))
		{
			const RA3SpecialPowerTemplate *power = a->getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate;
			if (a->ownMachine() && leaveEndsActiveOnly() && !a->m_active)
				continue;
			if (a->isActive() && power && power->getID() == powerID)
			{
				if (!a->ownMachine())
				{
					if (orderDriven)
						a->callOffOld();
				}
				else	// (7EEA40)
				{
					s_rootLeaves = TRUE;
					a->end(FALSE, TRUE);
					s_rootLeaves = FALSE;
				}
			}
		}
}

//-------------------------------------------------------------------------------------------------
/// a command takes its unit out of 96 (7EEA40)
void RA3SpecialAbilityUpdate::onCommand(Object *obj)
{
	if (fsmOld() || !obj)
		return;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
	{
		if (RA3SpecialAbilityUpdate *a = of(*m))
		{
			if (!a->ownMachine())
				a->callOffOld();
			else if (a->m_madeBusy)	// (else 96 ends it as its unit's machine leaves it)
			{
				a->m_madeBusy = FALSE;
				a->end(FALSE, TRUE);
			}
		}
		else if (RA3EjectPassengersUpdate *e = dynamic_cast<RA3EjectPassengersUpdate *>(*m))
			e->callOffOnCommand();
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::spMinRangeCursorOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SP_MIN_RANGE_CURSOR_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (rules 4, Allied Playtest-17 #8: ra3_1.12.game.i64 0x007385D0 -> 0x00558D20, E1 + E2)
Bool RA3SpecialAbilityUpdate::isValidTargetLocation( const Object *caster, const RA3SpecialPowerTemplate *sp, const Coord3D &targetPos )
{
	if (caster == nullptr || sp == nullptr)
		return TRUE;
	const char *bfOld = CSE_LOGIC_ENV("CSE_RA3_BULLFROG_FACE_WATER_OLD");
	if (!(bfOld != nullptr && bfOld[0] == '1') && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
	{
		if (!sp->ra3WaterOK() && TheTerrainLogic && TheTerrainLogic->isUnderwater(targetPos.x, targetPos.y))
			return FALSE;
	}
	for (BehaviorModule **m = caster->getBehaviorModules(); m && *m; ++m)
	{
		const RA3SpecialAbilityUpdate *a = of(*m);
		if (a == nullptr || !a->ra3IsForPower(sp))
			continue;
		const RA3SpecialAbilityUpdateModuleData *d = a->getRA3SpecialAbilityUpdateModuleData();
		if (d->m_weapon == nullptr)
			continue;
		const Real dx = caster->getPosition()->x - targetPos.x;
		const Real dy = caster->getPosition()->y - targetPos.y;
		const Real edge = std::max(0.0f, sqrtf(dx * dx + dy * dy) - caster->getGeometryInfo().getBoundingCircleRadius());
		const Real edgeSq = edge * edge;
		const Real minR = std::max(0.0f, d->m_weapon->getMinimumAttackRange() - 5.0f);
		if (minR * minR > edgeSq)
			return FALSE;
		if (caster->isKindOf(KINDOF_IMMOBILE))
		{
			const Real maxR = std::max(0.0f, d->m_weapon->getUnmodifiedAttackRange() - 5.0f);
			if (edgeSq > maxR * maxR)
				return FALSE;
		}
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E187 12-07, the damage package: NBM-7): see the header. ra3Abort's own exceptions stay (becoming a building,
	putting one up, coming down: ours) */
Bool RA3SpecialAbilityUpdate::ra3CancelForFreeze(Object *obj)
{
	Bool any = FALSE;
	if (!obj)
		return any;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (RA3SpecialAbilityUpdate *a = of(*m))
		{
			if (a->ownMachine())
			{
				if (a->isAtWork())
				{
					a->end(FALSE, TRUE);
					any = TRUE;
				}
				continue;
			}
			// 6F6040: the machine in 99 .. 102 (ours: unpacking to the trigger, packing up; not the approach, the turn (87), our stages)
			// (E256 12-14, REPLACE_NOROOM_PACK) the no-room wait (STATE_NOROOM_PACK, only with that switch on) is its machine's 102 Pack too
			const Bool ra3Packing = a->m_state == STATE_PACK || a->m_state == STATE_NOROOM_PACK;
			if (a->m_state != STATE_UNPACK && a->m_state != STATE_PREPARE && !ra3Packing)
				continue;
			// and not packing up (+56 1 / 3) with no reload (839C50 0)
			const RA3SpecialPowerTemplate *power = a->getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate;
			if (ra3Packing && power != nullptr && power->getReloadTime() == 0)
				continue;
			if (logAbility())
				fprintf(stderr, "[ra3ability] frame %u %s: called off by the cold (state %d)\n", TheGameLogic->getFrame(),
					obj->getTemplate()->getName().str(), (int)a->m_state);
			if (a->ra3AbortOld(FALSE))
				any = TRUE;
		}
	return any;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E179 12-06, the command give-back package: M-13's rest; claude_docs/pkg_cmdrestore_1206.md) giveCommandBack's
	RECONSTITUTE branch for an object of the SpecialAbilityUpdate family's other modules (Tanya's time belt, the paratroopers' drop): the
	original runs them on the family's machine (their vtables' slot 27: ReconstituteStateSpecialAbility's 7D42E0 calls the base's
	7BBFD0, EjectPassengersSpecialAbilityUpdate's is 7BBFD0; E2), whose normal end with RECONSTITUTE_STORED_COMMAND gives back the
	command kept as it started (773E10 -> 76D5D0, E1). As giveCommandBack: the memory forgotten first (GB-7, its switch), the stored
	command pending (ra3RestoreStoredCommand), given now when 7DA0D9's gate lets it (S-A4, its switch) */
void RA3SpecialAbilityUpdate::ra3GiveBackStored( Object *obj )
{
	AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	if (ai == nullptr)
		return;
	if (forgetGiveBackOn())
		RA3AIUpdateInterface::fromAI(ai)->ra3DupForgetB3();
	RA3AIUpdateInterface::fromAI(ai)->ra3RestoreStoredCommand();
	if (RA3AIUpdateInterface::ra3GiveBackNowOn())
		RA3AIUpdateInterface::fromAI(ai)->ra3GiveStoredNow();
}

//-------------------------------------------------------------------------------------------------
/// (e19_exp) canReplaceHere's options (no object in the way but itself; the terrain's restrictions unless the data says not)
Int RA3SpecialAbilityUpdate::replaceCode(const ThingTemplate *tt, Coord3D &at, Real standAngle) const
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	const Object *obj = getObject();
	const Bool overEnemies = rauProjReplaceOn() && (d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_OVER_ENEMIES) != 0;
	UnsignedInt options = BuildAssistant::IGNORE_BUILDER;
	if (!overEnemies)
		options |= BuildAssistant::NO_OBJECT_OVERLAP;
	if (!(d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_IGNORE_TERRAIN_RESTRICTIONS))
		options |= BuildAssistant::TERRAIN_RESTRICTIONS;
	if (overEnemies && RA3BuildabilityGrid::footprintBlockedBy(tt, at, standAngle) != nullptr)
		return (Int)LBC_OBJECTS_IN_THE_WAY;
	return (Int)TheBuildAssistant->isLocationLegalToBuild(&at, tt, standAngle, options, obj, obj->getControllingPlayer());
}

//-------------------------------------------------------------------------------------------------
/// (70A1D0) the first of what it becomes, there
Bool RA3SpecialAbilityUpdate::canReplaceAt(const Coord3D &where, Real angle) const
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	const ThingTemplate *tt = d->m_replaceWith.empty() ? nullptr : TheThingFactory->findTemplate(d->m_replaceWith.front());
	if (!tt)
		return FALSE;
	Coord3D at = where;
	Real turned = replaceAngleFor(angle);
	standingPlace(tt, at, turned);
	return replaceCode(tt, at, turned) == LBC_OK;
}

//-------------------------------------------------------------------------------------------------
/** (6F5F70, 7539C0, 7355F0, 7385D0) One that becomes or puts up something: not before it is done itself (unless it is under repair), not once it
	* has gone off; at a place, what it puts there fits: for a ReplaceSelf only with CHECK_BUILD_ASSISTANT, and a person is not told of a place he does
	* not see (720120, 70A1D0; 7099F0, 6EA8E0). One with a weapon: not nearer than its least range, 5 let; one that cannot move not farther than its
	* range. (RequiredConditions, RejectedConditions, CHECK_CHAINED_COMMAND, and the object of DestealthClosestObjectMatchingFilter, +204, which has to
	* be where it was: Red Alert 3's data has none) */
Bool RA3SpecialAbilityUpdate::ra3CanUseAt( const Coord3D *at, Real angle ) const
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	const Object *obj = getObject();
	if (d->m_requireAndSpendTiberium > 0)
	{
		const char *thiefOld = CSE_LOGIC_ENV("CSE_CC3_TIBERIUM_THIEF_OLD");
		if (!(thiefOld != nullptr && thiefOld[0] == '1'))
		{
			const CC3TiberiumThiefSpecialAbilityUpdate *thief = CC3TiberiumThiefSpecialAbilityUpdate::of(obj);
			if (thief == nullptr || thief->getStolenAmount() < d->m_requireAndSpendTiberium)
				return FALSE;
		}
	}
	const Bool replaces = !d->m_replaceWith.empty();
	if (replaces || !d->m_assemble.empty())
	{
		if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !RA3WeaponStatuses::isOn(obj, "UNDERGOING_REPAIR"))
			return FALSE;
		if (at == nullptr)
			return TRUE;
		if (replaces && (m_heldForReplace || m_state == STATE_REPLACE_STAGE || m_replacing))
			return FALSE;
		const Player *player = obj->getControllingPlayer();
		if (replaces && player != nullptr && player->getPlayerType() != PLAYER_COMPUTER &&
		    ThePartitionManager->getShroudStatusForPlayer(player->getPlayerIndex(), at) != CELLSHROUD_CLEAR)
			return TRUE;
		if (replaces && !(d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_CHECK_BUILD_ASSISTANT))
			return TRUE;
		const Real turned = angle != INVALID_ANGLE ? angle : obj->getOrientation();
		for (const AsciiString &name : replaces ? d->m_replaceWith : d->m_assemble)
		{
			const ThingTemplate *tt = TheThingFactory->findTemplate(name);
			if (tt == nullptr)
				continue;
			Coord3D there = *at;
			Real turns = turned;
			standingPlace(tt, there, turns);
			there.z = TheTerrainLogic->getGroundHeight(there.x, there.y);
			// (6688: the map's extent alone)
			const Int code = replaces ? replaceCode(tt, there, turns) : (Int)TheBuildAssistant->isLocationLegalToBuild(&there, tt, turns,
				BuildAssistant::IGNORE_BUILDER, obj, obj->getControllingPlayer());
			if (code != LBC_OK)
				return FALSE;
		}
		return TRUE;
	}
	if (at == nullptr || d->m_weapon == nullptr)
		return TRUE;
	const Real dx = at->x - obj->getPosition()->x, dy = at->y - obj->getPosition()->y;
	const Real away = std::max(0.0f, sqrtf(dx * dx + dy * dy) - obj->getGeometryInfo().getBoundingCircleRadius());
	return away >= std::max(0.0f, d->m_weapon->getMinimumAttackRange() - 5.0f) &&
		(!obj->isKindOf(KINDOF_IMMOBILE) || away <= d->m_weapon->getUnmodifiedAttackRange() - 5.0f);
}

//-------------------------------------------------------------------------------------------------
namespace
{
/// (E121 11-30, BTN-1) the first STRUCTURE of a ReplaceWith / Assemble list (6EB150 / 6EAA00: KindOf word 0 bit 9)
const ThingTemplate *firstStructure(const std::vector<AsciiString> &names)
{
	for (const AsciiString &n : names)
		if (const ThingTemplate *tt = TheThingFactory->findTemplate(n))
			if (isPlacedLikeStructure(tt))
				return tt;
	return nullptr;
}
}

/// (6EB150, 6EAA00)
const ThingTemplate *RA3SpecialAbilityUpdate::placedBuilding(const Object *obj, const RA3SpecialPowerTemplate *sp)
{
	if (!obj || !sp)
		return nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (const RA3SpecialAbilityUpdate *a = of(*m))
		{
			const RA3SpecialAbilityUpdateModuleData *d = a->getRA3SpecialAbilityUpdateModuleData();
			if (d->m_specialPowerTemplate != sp)
				continue;
			if (const ThingTemplate *tt = firstStructure(d->m_replaceWith))
				return tt;
			if (const ThingTemplate *tt = firstStructure(d->m_assemble))
				return tt;
		}
	return nullptr;
}

Int RA3SpecialAbilityUpdate::unpackCode(const Object *obj, const ThingTemplate *building, const Coord3D &at, Real angle)
{
	if (!obj || !building || !TheBuildAssistant || !TheTerrainLogic)
		return -1;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (const RA3SpecialAbilityUpdate *a = of(*m))
		{
			const RA3SpecialAbilityUpdateModuleData *d = a->getRA3SpecialAbilityUpdateModuleData();
			const Bool unpack = firstStructure(d->m_replaceWith) == building;
			if (!unpack && firstStructure(d->m_assemble) != building)
				continue;
			UnsignedInt options = BuildAssistant::NO_OBJECT_OVERLAP | BuildAssistant::IGNORE_BUILDER;
			if (!unpack || !(d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_IGNORE_TERRAIN_RESTRICTIONS))
				options |= BuildAssistant::TERRAIN_RESTRICTIONS;
			Coord3D p = at;
			p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
			return (Int)TheBuildAssistant->isLocationLegalToBuild(&p, building, angle, options, obj, obj->getControllingPlayer());
		}
	return -1;
}

//-------------------------------------------------------------------------------------------------
const RA3SpecialAbilityUpdate *RA3SpecialAbilityUpdate::replacingInto(const Object *obj, const ThingTemplate *building)
{
	if (!obj || !building)
		return nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (const RA3SpecialAbilityUpdate *a = of(*m))
		{
			const RA3SpecialAbilityUpdateModuleData *d = a->getRA3SpecialAbilityUpdateModuleData();
			if (!d->m_replaceWith.empty() && TheThingFactory->findTemplate(d->m_replaceWith.front()) == building)
				return a;
		}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (7DB8D0: 5535F0 where it stands, turned as it will be, 793120 / 793121 with IGNORE_TERRAIN_RESTRICTIONS or without)
Bool RA3SpecialAbilityUpdate::canReplaceHere( const ThingTemplate *becomes ) const
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	const ThingTemplate *tt = becomes ? becomes : d->m_replaceWith.empty() ? nullptr : TheThingFactory->findTemplate(d->m_replaceWith.front());
	const Object *obj = getObject();
	if (!tt)
		return FALSE;
	// (itself out of the way: it becomes the building; turned as it will stand, where it will stand). (2026-11-02) Turned
	// as replaceSelf turns it (replaceAngle: without an angle asked for, a building at its PlacementViewAngle), not as the
	// unit happens to face: the computer's Sputnik, told where without an angle, was checked turned the way it drove up
	// and never fitted by the ore mine (ai2: 105 times at the same place). CSE_RA3_REPLACE_FACING_OLD=1: as before
	const Bool facingOld = CSE_LOGIC_ENV("CSE_RA3_REPLACE_FACING_OLD") && CSE_LOGIC_ENV("CSE_RA3_REPLACE_FACING_OLD")[0] == '1';
	Real standAngle = facingOld && m_angle == INVALID_ANGLE ? obj->getOrientation() : replaceAngleFor(m_angle, becomes);
	Coord3D at = *obj->getPosition();
	replacePlace(at);
	standingPlace(tt, at, standAngle);
	const LegalBuildCode code = (LegalBuildCode)replaceCode(tt, at, standAngle);
	if (logAbility() && code != LBC_OK)
	{
		fprintf(stderr, "[ra3ability] %s: %s may not stand here (legal build code %d)\n", obj->getTemplate()->getName().str(),
			tt->getName().str(), (int)code);
		ObjectIterator *iter = ThePartitionManager->iteratePotentialCollisions(obj->getPosition(), tt->getTemplateGeometryInfo(),
		                                                                      obj->getOrientation());
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
			fprintf(stderr, "[ra3ability]   in its way: %s (id %u) at %.1f %.1f%s%s\n", o->getTemplate()->getName().str(), (unsigned)o->getID(),
				o->getPosition()->x, o->getPosition()->y, o->isKindOf(KINDOF_IMMOBILE) ? " immobile" : "", o->isDisabled() ? " disabled" : "");
	}
	// (2026-10-30) where it may stand, and the buildings around (test5)
	if (logAbility() && code == LBC_OK)
	{
		fprintf(stderr, "[ra3ability] %s: %s may stand at %.1f %.1f facing %.3f\n", obj->getTemplate()->getName().str(), tt->getName().str(),
			at.x, at.y, standAngle);
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o != obj && o->isKindOf(KINDOF_STRUCTURE) && ThePartitionManager->getDistanceSquared(o, obj->getPosition(), FROM_CENTER_2D) < 250.0f * 250.0f)
			{
				const GeometryInfo &g = o->getGeometryInfo();
				fprintf(stderr, "[ra3ability]   near: %s at %.1f %.1f facing %.3f, box %.1f x %.1f\n", o->getTemplate()->getName().str(),
					o->getPosition()->x, o->getPosition()->y, o->getOrientation(), g.getMajorRadius(), g.getMinorRadius());
			}
	}
	return code == LBC_OK;
}

//-------------------------------------------------------------------------------------------------
static Bool bunkerGridAngleOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_BUNKER_GRID_ANGLE_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool RA3SpecialAbilityUpdate::canAssembleThere() const
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	const ThingTemplate *tt = d->m_assemble.empty() ? nullptr : TheThingFactory->findTemplate(d->m_assemble.front());
	const Object *obj = getObject();
	Coord3D pos;
	if (!tt || !aimPoint(pos))
		return FALSE;
	const Bool gridAngle = bunkerGridAngleOn();
	if (gridAngle)
		replacePlace(pos);
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	// CustomSageEngine (Soviet Playtest-20 S18: 0x007C6690 / 0x00AD4500 AssembleStructure placement angle):
	// Use the player's placement ghost angle (m_angle, snapped to RA3's 45-deg map grid) or the building's
	// PlacementViewAngle (225 deg for SovietBunker), NOT atan2(pos - engineerPos)!
	Real angle = gridAngle
		? (m_angle != INVALID_ANGLE ? m_angle : replaceAngleFor(INVALID_ANGLE))
		: DETMATH_atan2f(pos.y - obj->getPosition()->y, pos.x - obj->getPosition()->x);
	standingPlace(tt, pos, angle);
	// CustomSageEngine (rules 4, E256 12-14, the fourth cycle's no. 6 ASSEMBLE_PLACE_OPTS: R51-81 = R51E-63, 7C67CC push 1A20h -> 5535F0, E2 + E1) the
	// original's options: neither the ground (bit 0) nor the overlap (bit 2): the map's extent only (isLocationLegalToBuild's own first test;
	// KindOf CANNOT_BUILD_NEAR_SUPPLIES's distance after it: none of Red Alert 3's buildings), and a building not a STRUCTURE put up whatever
	// the answer. CSE_RA3_ASSEMBLE_PLACE_OPTS_OLD=1: the ground and the overlap too, as before (below)
	if (assemblePlaceOptsOn())
	{
		if (!tt->isKindOf(KINDOF_STRUCTURE))
			return TRUE;
		const LegalBuildCode ra3Code = TheBuildAssistant->isLocationLegalToBuild(&pos, tt, angle, BuildAssistant::IGNORE_BUILDER, obj,
			obj->getControllingPlayer());
		if (logAbility() && ra3Code != LBC_OK)
			fprintf(stderr, "[ra3ability] %s: %s may not stand there (legal build code %d; the map's extent only)\n",
				obj->getTemplate()->getName().str(), tt->getName().str(), (int)ra3Code);
		return ra3Code == LBC_OK;
	}
	const LegalBuildCode code = TheBuildAssistant->isLocationLegalToBuild(&pos, tt, angle,
		BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP | BuildAssistant::IGNORE_BUILDER, obj, obj->getControllingPlayer());
	if (logAbility() && code != LBC_OK)
		fprintf(stderr, "[ra3ability] %s: %s may not stand there (legal build code %d)\n", obj->getTemplate()->getName().str(),
			tt->getName().str(), (int)code);
	return code == LBC_OK;
}

//-------------------------------------------------------------------------------------------------
Object *RA3SpecialAbilityUpdate::assemble()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	Object *obj = getObject();
	const ThingTemplate *tt = TheThingFactory->findTemplate(d->m_assemble.front());
	Player *player = obj->getControllingPlayer();
	Coord3D pos;
	if (!tt || !player || !aimPoint(pos))
		return nullptr;
	const Bool gridAngle = bunkerGridAngleOn();
	if (gridAngle)
		replacePlace(pos);
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	// (S18: map grid placement angle / PlacementViewAngle instead of engineer approach bearing)
	Real angle = gridAngle
		? (m_angle != INVALID_ANGLE ? m_angle : replaceAngleFor(INVALID_ANGLE))
		: DETMATH_atan2f(pos.y - obj->getPosition()->y, pos.x - obj->getPosition()->x);
	standingPlace(tt, pos, angle);
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	// CustomSageEngine (rules 4, Route 1 R1-1 ASSEMBLE_NOCLEAR: 0x7C6690 -> 0x7694F0 spawns via Object_create without 0x54C820/0x85A650 clearForConstruction, E1 + E2)
	if (!assembleNoClearOn())
		TheBuildAssistant->clearForConstruction(tt, &pos, angle, player, obj);
	Object *b = TheThingFactory->newObject(tt, obj->getTeam(), MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
	b->setProducer(obj);
	b->setBuilder(obj);
	b->setOrientation(angle);
	b->setPosition(&pos);
	TheTerrainLogic->flattenTerrain(b);
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	b->setPosition(&pos);
	TheAI->pathfinder()->addObjectToPathfindMap(b);
	// (7694F0 makes it and no more: not 84A0B0, so nothing that lasts on its player, a spy's paralysis or his red alert, falls on it, E1 + E2)
	if (!RA3StructureUnpackUpdate::assembledUntold())
		player->onStructureCreated(obj, b);
	if (RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(b))
	{
		unpack->begin(obj, d->m_assemblyTime, RA3StructureUnpackUpdate::RA3_FULLHP_ASSEMBLE);	// (rules 4, E218 10'-c: CSE_RA3_ASSEMBLE_FULLHP_OLD)
		if (assembleBuiltOn())
			unpack->ra3NoteStatusCleared();
	}
	else
		RA3StructureUnpackUpdate::complete(b, obj);
	if (logAbility())
		fprintf(stderr, "[ra3ability] frame %u %s: puts up %s (id %u)\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			tt->getName().str(), (unsigned)b->getID());
	return b;
}

//-------------------------------------------------------------------------------------------------
Real RA3SpecialAbilityUpdate::s_orderAngle = INVALID_ANGLE;

/// (2026-10-30, test5) a building at the order's place (its ghost, on the placement grid), not where its core stopped
/// (StartAbilityRange 2 short of it: the naval yard and a power plant ordered side by side then overlapped by 2 units)
void RA3SpecialAbilityUpdate::replacePlace(Coord3D &pos) const
{
	if (m_atPos && (m_angle != INVALID_ANGLE || replaceSnapOn() || CC3BuildAssistant::freePlacementOn()))
	{
		pos.x = m_targetPos.x;
		pos.y = m_targetPos.y;
	}
}

/// (544E30, 544E40) see replaceSnapOn
void RA3SpecialAbilityUpdate::standingPlace( const ThingTemplate *what, Coord3D &at, Real &angle )
{
	if (replaceSnapOn() && isPlacedLikeStructure(what))
		RA3BuildabilityGrid::snapToGrid(what, at, angle);
}
Bool RA3SpecialAbilityUpdate::snapsAsOriginal() { return replaceSnapOn(); }
Real RA3SpecialAbilityUpdate::snappedAngle( Real angle )
{
	Coord3D none = { 0.0f, 0.0f, 0.0f };
	if (replaceSnapOn())
		RA3BuildabilityGrid::snapToGrid(none, angle);
	return angle;
}

Real RA3SpecialAbilityUpdate::replaceAngle() const
{
	return replaceAngleFor(m_angle);
}

Real RA3SpecialAbilityUpdate::replaceAngleFor(Real asked, const ThingTemplate *becomes) const
{
	if (asked != INVALID_ANGLE)
		return asked;
	if (replaceSnapOn())
		return getObject()->getOrientation();
	// (R10.10) a building stands at its PlacementViewAngle (the MCV's construction yard: 315 degrees), whichever way
	// what it was faced; else as that
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	const ThingTemplate *tt = becomes ? becomes : !d->m_replaceWith.empty() ? TheThingFactory->findTemplate(d->m_replaceWith.front())
		: (bunkerGridAngleOn() && !d->m_assemble.empty() ? TheThingFactory->findTemplate(d->m_assemble.front()) : nullptr);
	return tt && tt->isKindOf(KINDOF_STRUCTURE) && tt->getPlacementViewAngle() != 0.0f ? tt->getPlacementViewAngle()
	                                                                                    : getObject()->getOrientation();
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::replaceSelf()
{
	std::vector<const ThingTemplate *> all;
	for (const AsciiString &name : getRA3SpecialAbilityUpdateModuleData()->m_replaceWith)
		if (all.empty() || !Sage::tiberiumGame())
			if (const ThingTemplate *tt = TheThingFactory->findTemplate(name))
				all.push_back(tt);
	for (size_t i = 0; i < all.size(); ++i)
		replaceSelfWith(all[i], i + 1 == all.size());
}

//-------------------------------------------------------------------------------------------------
/** (7D8FA0, E1 + E2; Uprising's 7F8A10 is the same function, with TRANSFER_EXPERIENCE besides) an entry of its list, there in its place. It is put
	* there as any object is (552920): its place cleared first, whatever CLEAR_LOCATION says, a unit counted as made by the old one and told to its
	* player. Then what the old one had is the new one's: its attribute modifiers for as long as they had left (4F1290), its upgrades, its name,
	* what was paid for it, its part of the cold (7D6B60) and of its health (7375C0). It goes itself last of all. The areas it is in are
	* the new one's (+1104), and so are a spy's marks (753AA0) and the mission objectives that point at it (86B700 -> 4EA7D0). (Not here: the hit of
	* 0 it takes first, 78E2F0, which pushes nobody and announces nothing; how each player saw it last, 990510: its next look finds that anew, and
	* whether he has ever seen it, +196, is not handed over; its sub-structures, 78AE20 and 764470, and COPY_TARGET_OBJECT: no data has them.) The original's error, kept: cold taken over does not go down until there is more of it, for only
	* 7D69F0 wakes the tracker. CSE_RA3_REPLACE_SWAP_OLD=1: RA3SpecialAbilityUpdateOld.inl; the older switches of its parts
	* (CSE_RA3_REPLACE_BUSY_OLD, _REPLACE_CLEAR_SELF_OLD, _REPLACE_UNPACK201_OLD, _REPLACE_UNPACK_TRUNC_OLD, _SWAP_SCORED_OLD,
	* _REPLACESELF_WATER_VOICE_OLD, _JAPAN_WATER_PLATFORM_OLD) at 1: that part alone as before */
void RA3SpecialAbilityUpdate::replaceSelfWith( const ThingTemplate *tt, Bool last )
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	const Bool itsShot = d->m_projectileReplaceOCL != nullptr || ( d->m_weapon != nullptr && RA3WeaponTemplate::of( d->m_weapon ).isRA3ProjectileSelf() );
	if( itsShot || !replaceSwapOn() )		// (Uprising's ProjectileReplaceSelfSpecialAbility is a class of its own)
	{
		replaceSelfWithOld( tt, last );
		return;
	}
	Object *obj = getObject();
	Player *player = obj->getControllingPlayer();
	if( tt == nullptr || player == nullptr || obj->isEffectivelyDead() )
		return;
	const Bool structure = tt->isKindOf( KINDOF_STRUCTURE );
	const RA3StructureUnpackUpdateModuleData *unpackData = structure ? nullptr : RA3StructureUnpackUpdate::dataOf( tt );
	const Bool unpacks = structure || unpackData != nullptr;
	const Bool busyOld = !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_REPLACE_BUSY_OLD" ) );
	const Bool clearSelfOld = !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_REPLACE_CLEAR_SELF_OLD" ) );
	const Bool unpackingOld = !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_REPLACE_UNPACK201_OLD" ) );
	const Bool statusOld = unpackingOld || !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_REPLACE_UNPACK_TRUNC_OLD" ) );
	const Bool scoredOld = !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_SWAP_SCORED_OLD" ) );
	const Bool waterOld = !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_REPLACESELF_WATER_VOICE_OLD" ) );
	const Bool platformOld = !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_JAPAN_WATER_PLATFORM_OLD" ) );

	// where, and which way: the order's place, else its own; it has been turned to the order's angle by now
	Coord3D at = *obj->getPosition();
	Real angle = replaceSnapOn() && ownMachine() ? obj->getOrientation() : replaceAngleFor( m_angle, tt );		// (the old machine does not always turn it)
	if( unpacks || replaceSnapOn() )
		replacePlace( at );
	standingPlace( tt, at, angle );
	Real ground = TheTerrainLogic->getGroundHeight( at.x, at.y ), water = 0.0f;
	const Bool onWater = TheTerrainLogic->isUnderwater( at.x, at.y, &water ) && water > ground &&
		( !waterOld || SageAssetManager::gameForEngineName( tt->getName().str() ) == Sage::Game::Uprising );
	at.z = structure || !onWater ? ground : water + ( unpackData != nullptr ? unpackData->m_offsetHeightAboveWater : 0.0f );

	// (552920: 54C820, 85A650, 551B90, nobody left out; the box at the old one's height: E3 t44s)
	if( !RA3GameObjectTemplate::isNamedKindOf( tt, "NO_COLLIDE" ) && !RA3GameObjectTemplate::isNamedKindOf( tt, "DO_NOT_CLASSIFY" ) )
	{
		Coord3D clear = at;
		if( !clearSelfOld )
			clear.z = obj->getPosition()->z;
		TheBuildAssistant->clearForConstruction( tt, &clear, angle, player, clearSelfOld ? obj : nullptr );
	}
	Team *team = obj->getTeam() != nullptr ? obj->getTeam() : RA3Player::givenTeam( player );
	Object *n = TheThingFactory->newObject( tt, team, unpacks ? MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_UNDER_CONSTRUCTION ) : ObjectStatusMaskType() );
	if( n == nullptr )
	{
		if( last )
			TheGameLogic->destroyObject( obj );
		return;
	}
	if( last && !scoredOld )		// (8513A0 with -1) in the tally the old one was never made
		player->getScoreKeeper()->removeObjectBuilt( obj );
	n->setProducer( obj );
	n->setOrientation( angle );
	n->setPosition( &at );
	if( onWater && !structure && !waterOld )
	{
		n->setModelConditionState( MODELCONDITION_OVER_WATER );
		RA3WeaponStatuses::set( n, "OVER_WATER", TRUE );
	}
	if( structure )
	{
		if( !RA3GameObjectTemplate::isNamedKindOf( tt, "WALL_PIECE" ) )
			RA3WeaponStatuses::set( n, "PLACED_BY_PLAYER", TRUE );
		TheTerrainLogic->flattenTerrain( n );
		at.z = TheTerrainLogic->getGroundHeight( at.x, at.y );
		n->setPosition( &at );
		if( !platformOld )
			RA3BuildabilityGrid::settleOnWater( n );
		TheAI->pathfinder()->addObjectToPathfindMap( n );
		player->onStructureCreated( obj, n );
	}
	else if( unpacks )
		RA3BuildabilityGrid::settleOnWater( n );
	else
	{
		player->onUnitCreated( obj, n );		// (84D460)
		if( scoredOld )
			player->getScoreKeeper()->removeObjectBuilt( n );
		const AudioEventRTS *voice = n->getTemplate()->getVoiceCreated();
		if( !waterOld && voice != nullptr && voice->getEventName().isNotEmpty() && TheAudio != nullptr && player == ThePlayerList->getLocalPlayer() )
		{
			AudioEventRTS said = *voice;
			said.setObjectID( n->getID() );
			TheAudio->addAudioEvent( &said );
		}
	}
	const UnsignedInt frames = ra3ReplaceUnpackFramesOf( d );
	if( unpacks )
	{
		if( RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of( n ) )
		{
			unpack->begin( nullptr, frames, RA3StructureUnpackUpdate::RA3_FULLHP_OTHER );
			if( frames > 0 )
				unpack->ra3NoteStatusCleared();
		}
		else
			RA3StructureUnpackUpdate::complete( n, nullptr );
	}
	else
		for( BehaviorModule **m = n->getBehaviorModules(); *m; ++m )
			if( CreateModuleInterface *create = (*m)->getCreate() )
				create->onBuildComplete();

	if( RA3GameLogic *logic = RA3GameLogic::get() )
		logic->noteReplaced( obj->getID(), n->getID() );		// (4EE210)
	const SageAttributeModifierPool *hadModifiers = SageAttributeModifierPool::of( obj );
	SageAttributeModifierPool *modifiers = SageAttributeModifierPool::of( n );
	if( hadModifiers != nullptr && modifiers != nullptr )
		modifiers->takeFrom( *hadModifiers );
	RA3AttachUpdate::ra3TransferOnReplace( obj, n );
	if( ( d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_COPY_UPGRADES ) && TheRA3UpgradeCenter != nullptr )
		for( const RA3UpgradeTemplate *u : TheRA3UpgradeCenter->getAllUpgrades() )
			if( u != nullptr && u->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && RA3ObjectExtension::hasUpgrade( obj, u ) )
				RA3ObjectExtension::giveUpgrade( n, u );
	if( ( d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_TRANSFER_EXPERIENCE ) && RA3ObjectExtension::experienceTracker( n ) != nullptr &&
		RA3ObjectExtension::experienceTracker( obj ) != nullptr )
		RA3ObjectExtension::experienceTracker( n )->transferExperienceFrom( RA3ObjectExtension::experienceTracker( obj ), FALSE );		// (7F8DBC)
	if( obj->getName().isNotEmpty() )
		RA3Scripts::transferObjectName( obj->getName(), n );
	if( RA3Scripts::hasRA3Scripts() )
		RA3Scripts::notifyObjectReplaced( obj, n );
	RA3Scripts::takeOverMarks( obj, n );
	if( RA3ObjectExtension::purchasePriceOn() )
		RA3ObjectExtension::setPurchasePrice( n, RA3ObjectExtension::purchasePrice( obj ) );
	RA3ProductionUpdateInfo::carry( obj, n );
	RA3ObjectExtension::takeTriggerAreas( obj, n );		// (no script hears it come into an area it was in)
	RA3SecondaryDamageTracker::takeOver( obj, n );
	const BodyModuleInterface *was = obj->getBodyModule();
	BodyModuleInterface *body = n->getBodyModule();
	if( was != nullptr && body != nullptr )
	{
		// (7375C0: Body vt+64, its health by its most health; vt+128, 6D5AC0: that part of its initial health)
		const Real part = was->getMaxHealth() > 0.0f ? was->getHealth() / was->getMaxHealth() : 0.0f;
		if( part != 1.0f )
			body->internalChangeHealth( body->getInitialHealth() * part - body->getHealth() );
	}
	if( frames > 0 )
	{
		const UnsignedInt until = TheGameLogic->getFrame() + frames;
		if( !unpackingOld )
			RA3WeaponStatuses::setTimedCondition( n, MODELCONDITION_UNPACKING, until );
		if( !statusOld && RA3StructureUnpackUpdate::of( n ) == nullptr )
		{
			n->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_UNDER_CONSTRUCTION ) );
			RA3WeaponStatuses::set( n, "UNDER_CONSTRUCTION", FALSE );
		}
		if( !unpacks && ( d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_DISABLE_NEW_OBJECT_DURING_UNPACK ) )
		{
			if( busyOld )
				n->setDisabledUntil( DISABLED_HELD, until );
			else if( n->getAI() != nullptr )
				RA3AIUpdateInterface::fromAI( n->getAI() )->ra3StartFreeze( until );
		}
	}
	if( logAbility() )
		fprintf( stderr, "[ra3ability] frame %u %s: becomes %s (id %u) at %.1f %.1f facing %.3f, health %.3f\n", TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), tt->getName().str(), (unsigned)n->getID(), at.x, at.y, angle,
			body != nullptr && body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : 0.0f );
	if( last )
		TheGameLogic->destroyObject( obj );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::setNamedStatus( Object *obj, const char *status, Bool on )
{
	setStatus(obj, AsciiString(status), on);
}

//-------------------------------------------------------------------------------------------------
/** (the BUSY package, B4) MUST_FINISH_ABILITY 12, RECONSTITUTE_STORED_COMMAND 26, BUSY_DURING_UNPACK 28, BUSY_DURING_PACK 29 */
//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::optBit( Int bit ) const
{
	const UnsignedInt *w = getRA3SpecialAbilityUpdateModuleData()->m_abilityOptions;
	return bit >= 0 && bit < 64 && ((w[bit / 32] >> (bit % 32)) & 1) != 0;
}
Bool RA3SpecialAbilityUpdate::mustFinish() const
{
	return optParseOn() ? optBit(12) : getRA3SpecialAbilityUpdateModuleData()->m_mustFinish;
}
Bool RA3SpecialAbilityUpdate::busyDuringUnpack() const
{
	return optParseOn() ? optBit(28) : getRA3SpecialAbilityUpdateModuleData()->m_busyDuringUnpack;
}
Bool RA3SpecialAbilityUpdate::busyDuringPack() const
{
	return optParseOn() ? optBit(29) : getRA3SpecialAbilityUpdateModuleData()->m_busyDuringPack;
}
Bool RA3SpecialAbilityUpdate::reconstitute() const
{
	return optParseOn() ? optBit(26) : getRA3SpecialAbilityUpdateModuleData()->m_reconstitute;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E208 12-08, the 12-07 order's 9-9 ABILITY_APPROACH_SPOT; r47_trace346_result.md 1-2, R47T3-2: 81F800 with
	7F4260 / 81C990 / 68CE80 / 80E7F0 / 7F4310 / 68D0F0 / 7F23F0, E1 + E2; recomputed bit for bit against t47p, t22d-2's core 977
	f130 / f131 -> (5581, 1141), E3) 81F800's approach spot: O where it is (after this frame's step, as ra3InStartRange), T aim (the
	target object's position or the ability's place), dir = T - O normalized (3D; none: no spot), the line O -> O + 300 dir on Red
	Alert 3's 20-unit cells ((Int)(p x 0.05): truncated), Bresenham's integer walk (80E7F0: n = |long| + 1 cells, d = 2 short - long, a
	diagonal step while d >= 0) from its own cell: a cell off the map ends it (none); a cell its locomotor may not enter or its
	footprint does not fit (7F4310: Cell_gateIsZero, 6A6E40; ours RA3Pathfinder::ra3Spot20Fits, as SPOT20's attack spot) ends it (+49:
	none); else the cell's place (68D0F0: RA3Pathfinder::ra3Spot20Point, 20X + 1 for an even footprint, the centre for an odd one) in its
	start range of T (7F23F0 -> 7745E0: ra3InStartRangeAt) is the spot. (None before the map's 20-unit cells are there; in a game of
	Red Alert 3's they always are.) The layer as the attack spot's (initAttackSpot's L) */
//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::ra3ApproachSpot( const Coord3D &aim, Coord3D &spot ) const
{
	const Object *obj = getObject();
	RA3Pathfinder *pathfinder = RA3Pathfinder::get();
	if (pathfinder == nullptr || !pathfinder->ra3Spot20Cells() || const_cast<Object *>(obj)->getAI() == nullptr)
		return FALSE;
	Coord3D o = *obj->getPosition();
	if (rangePoseOn())
		ra3PosAfterStep(obj, o);
	Real ux = aim.x - o.x, uy = aim.y - o.y, uz = aim.z - o.z;
	const Real lengthSqr = ux * ux + uy * uy + uz * uz;
	if (lengthSqr < 0.0001f)
		return FALSE;
	const Real inv = 1.0f / sqrtf(lengthSqr);
	ux *= inv;
	uy *= inv;
	const Real ex = o.x + ux * APPROACH_SPOT_REACH, ey = o.y + uy * APPROACH_SPOT_REACH;
	const Int L = obj->getLayer() != LAYER_GROUND && pathfinder->ra3G20LayersBuilt() ? (Int)obj->getLayer() : 1;
	Int x = (Int)(o.x * APPROACH_SPOT_CELL), y = (Int)(o.y * APPROACH_SPOT_CELL);
	const Int x1 = (Int)(ex * APPROACH_SPOT_CELL), y1 = (Int)(ey * APPROACH_SPOT_CELL);
	const Int dx = abs(x1 - x), dy = abs(y1 - y);
	Int n, e, straight, diagonal, sx, sy;
	if (dx < dy)
	{
		n = dy + 1;
		straight = 2 * dx;
		e = 2 * dx - dy;
		diagonal = 2 * (dx - dy);
		sx = 0;
		sy = 1;
	}
	else
	{
		n = dx + 1;
		straight = 2 * dy;
		e = 2 * dy - dx;
		diagonal = 2 * (dy - dx);
		sx = 1;
		sy = 0;
	}
	Int dxs = 1, dys = 1;
	if (x > x1)
	{
		sx = -sx;
		dxs = -1;
	}
	if (y > y1)
	{
		sy = -sy;
		dys = -1;
	}
	const Bool own = ownMachine();
	const Real range = own ? 0.0f : ra3StartRangeOld();
	const char *why = "none in reach";
	Int i = 0;
	for (; i < n; ++i)
	{
		if (pathfinder->ra3Cell(x, y) == nullptr)
		{
			why = "off the map";
			break;
		}
		if (!pathfinder->ra3Spot20Fits(obj, x, y, L, TRUE))	// (7F4310: 6A6E40's last argument 1)
		{
			why = "a cell it may not stand on";
			break;
		}
		const Coord3D at = pathfinder->ra3Spot20Point(obj, x, y, L);
		if (own ? inStartRange(&at) : ra3InStartRangeAtOld(at, aim, range))
		{
			spot = at;
			if (logAbility())
				fprintf(stderr, "[ra3ability] frame %u %s: approach spot %.4f %.4f (cell %d %d, %d of %d from %.4f %.4f)\n",
					TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), at.x, at.y, x, y, i + 1, n, o.x, o.y);
			return TRUE;
		}
		if (e >= 0)
		{
			e += diagonal;
			x += dxs;
			y += dys;
		}
		else
		{
			e += straight;
			x += sx;
			y += sy;
		}
	}
	if (logAbility())
		fprintf(stderr, "[ra3ability] frame %u %s: no approach spot (%s, cell %d %d, %d of %d from %.4f %.4f): to the place\n",
			TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), why, x, y, i + 1, n, o.x, o.y);
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::cc3GlideLandOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_GLIDE_LAND_OLD"), *heightOld = CSE_LOGIC_ENV("CSE_CC3_FLY_Z_OLD");
	return Sage::tiberiumGame() && !(old != nullptr && old[0] == '1') && !(heightOld != nullptr && heightOld[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::cc3ComingDown( const Object *obj )
{
	if (!Sage::tiberiumGame())
		return FALSE;
	static const Int status = RA3WeaponStatuses::statusIndex("MOVING_TO_DISMOUNT");
	return status >= 0 && RA3WeaponStatuses::isOn(obj, status) && cc3GlideLandOn();
}

//-------------------------------------------------------------------------------------------------
/// (7D9670's last step: 5535F0 at the angle it has)
Bool RA3SpecialAbilityUpdate::ra3StageCanPlace( Real angle ) const
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	const ThingTemplate *tt = d->m_replaceWith.empty() ? nullptr : TheThingFactory->findTemplate(d->m_replaceWith.front());
	if (!isPlacedLikeStructure(tt) && !Sage::tiberiumGame())		// (6EB150) the first of its buildings
		for (const AsciiString &name : d->m_replaceWith)
			if (isPlacedLikeStructure(TheThingFactory->findTemplate(name)))
			{
				tt = TheThingFactory->findTemplate(name);
				break;
			}
	if (!tt)
		return FALSE;
	Coord3D at = *getObject()->getPosition();
	replacePlace(at);
	standingPlace(tt, at, angle);
	const Int code = replaceCode(tt, at, angle);
	if (logAbility())
		fprintf(stderr, "[ra3ability] %s: %s at %.1f %.1f turned %.4f: legal build code %d\n", getObject()->getTemplate()->getName().str(),
			tt->getName().str(), at.x, at.y, angle, (int)code);
	return code == LBC_OK;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E147 12-04, the RP11 package (b); R46T-2 / R46T-6: 70A300, E2: ReplaceOptions' CLEAR_LOCATION and +0xCA
	still 0, the 3D distance squared from the place (module +0x50) at most ClearTriggerDistance's (data +0xF8) -> +0xCA = 1,
	551B90(the template, the place, the object's facing +0x44, its owner, left out: itself); t22d-2 f131 E3: 77 from it, the
	first update after the order) the early clearing, once an order. Its first chance the update after the order's frame (the
	original's module is not updated in the order's frame: t46c, 773A60 from f131). B-2 (as the original): turned as the unit
	faces now, not as the order's angle. The clearing is 551B90's own (RA3BuildAssistant::moveObjectsForConstruction); only at a place */
//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::ra3EarlyClear( UnsignedInt now )
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	if (m_earlyCleared || now <= m_orderFrame || !m_atPos || d->m_replaceWith.empty() ||
		!(d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_CLEAR_LOCATION))
		return;
	Object *obj = getObject();
	const Coord3D *pos = obj->getPosition();
	// (the place on the water's surface where there is water: the original's order carries the surface's z, t22d-2's 200.00 (E3);
	// ours, RA3Commands', is the ground's, so it is put there here: the same point)
	Coord3D at = m_targetPos;
	Real waterZ = 0.0f;
	if (TheTerrainLogic->isUnderwater(at.x, at.y, &waterZ) && waterZ > at.z)
		at.z = waterZ;
	const Real dx = at.x - pos->x, dy = at.y - pos->y, dz = at.z - pos->z;
	const Real r = d->m_clearTriggerDistance;
	if (dx * dx + dy * dy + dz * dz > r * r)
		return;
	m_earlyCleared = TRUE;
	const ThingTemplate *tt = TheThingFactory->findTemplate(d->m_replaceWith.front());
	Player *player = obj->getControllingPlayer();
	if (!tt || !player)
		return;
	if (logAbility())
		fprintf(stderr, "[ra3ability] frame %u %s: clears %.1f %.1f early (%.1f from it, turned %.4f)\n", now, obj->getTemplate()->getName().str(),
			at.x, at.y, sqrtf(dx * dx + dy * dy + dz * dz), obj->getOrientation());
	TheBuildAssistant->clearForConstruction(tt, &at, obj->getOrientation(), player, obj);
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferInt( &m_state );
	xfer->xferObjectID( &m_target );
	xfer->xferUnsignedInt( &m_stateEnd );
	if( ownMachine() )
	{
		xfer->xferInt( &m_stage );
		xfer->xferUnsignedInt( &m_animLeft );
		xfer->xferUnsignedInt( &m_prepLeft );
		xfer->xferCoord3D( &m_targetPos );
	}
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the state, the target, the end of the unpacking or packing
	* 2: (R6.4) held while it packs to be replaced
	* 3: (R6.4 (3)) the building it is putting up
	* 4: (R8.7) a miner kept from its work; how near it got to the place, when
	* 5: (2026-10-30) the order's angle
	* 6: CustomSageEngine (rules 4, E147 12-04, RP11) the ReplaceSelf stage's turn (started, now, to, the difference), cleared early, the
	*    order's frame
	* 8: 1.12's own machine and what goes with it */
//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 8;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferInt( &m_state );
	xfer->xferObjectID( &m_target );
	xfer->xferCoord3D( &m_targetPos );
	xfer->xferBool( &m_atPos );
	xfer->xferBool( &m_moving );
	xfer->xferUnsignedInt( &m_stateEnd );
	if( version >= 2 )
		xfer->xferBool( &m_heldForReplace );
	if( version >= 3 )
		xfer->xferObjectID( &m_assembled );
	if( version >= 4 )
	{
		xfer->xferBool( &m_offWork );
		xfer->xferReal( &m_bestDistance );
		xfer->xferUnsignedInt( &m_bestFrame );
	}
	if( version >= 5 )
		xfer->xferReal( &m_angle );
	if( version >= 6 )
	{
		xfer->xferBool( &m_stageTurning );
		xfer->xferReal( &m_stageNow );
		xfer->xferReal( &m_stageTo );
		xfer->xferReal( &m_stageDelta );
		xfer->xferBool( &m_earlyCleared );
		xfer->xferUnsignedInt( &m_orderFrame );
	}
	if( version >= 7 )
	{
		xfer->xferUnsignedInt( &m_landWalks );
		xfer->xferBool( &m_landPathSeen );
		xfer->xferBool( &m_landSpotSet );
		xfer->xferCoord3D( &m_landSpot );
		xfer->xferCoord3D( &m_walkGoal );
	}
	if( version >= 8 )
	{
		xfer->xferInt( &m_stage );
		xfer->xferUnsignedInt( &m_animLeft );
		xfer->xferUnsignedInt( &m_prepLeft );
		xfer->xferUnsignedInt( &m_triggers );
		xfer->xferInt( &m_timesLeft );
		xfer->xferBool( &m_active );
		xfer->xferBool( &m_noTarget );
		xfer->xferBool( &m_goesBack );
		xfer->xferBool( &m_replacing );
		xfer->xferBool( &m_madeBusy );
		xfer->xferUnsignedInt( &m_abortBusy );
		Bool hasMachine = m_machine != nullptr;
		xfer->xferBool( &hasMachine );
		if( hasMachine )
			xfer->xferSnapshot( abilityMachine() );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

#include "RA3SpecialAbilityUpdateOld.inl"
