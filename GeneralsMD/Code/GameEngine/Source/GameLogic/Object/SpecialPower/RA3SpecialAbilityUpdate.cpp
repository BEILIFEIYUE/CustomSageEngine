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
#include "Common/SageSettings/SageBuildSystemSettings.h"
#include "Common/OpenCNCRules.h"	// (e22_reach) rules 4


#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/SageAssetManager.h"	// (E265M 12-16) SageAssetManager::gameForEngineName
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/DrawModule.h"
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
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3Mover.h"	// OpenCNC (rules 4, E147 RP11 (c)-2) RA3Mover::takePose
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3Horde.h"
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
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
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
/** (the BUSY package; the coordinator 11-18) its four switches, each rules 4 unless its _OLD=1: B1 GGC_RA3_ABILITY_BUSY_OLD,
	B2 GGC_RA3_ABILITY_FREEZE_OLD, B3 GGC_RA3_ABILITY_TRIGSTATUS_OLD, B4 GGC_RA3_ABILITY_OPTPARSE_OLD */
//-------------------------------------------------------------------------------------------------
static Bool abilitySwitchOn(const char *value)	// (GGC_LOGIC_ENV reads a literal name at each site)
{
	return RA3Pathfinder::ra3Rules4Game() && !(value != nullptr && value[0] == '1');
}
static Bool busyOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_BUSY_OLD")); }
static Bool freezeOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_FREEZE_OLD")); }
static Bool trigStatusOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_TRIGSTATUS_OLD")); }
Bool RA3SpecialAbilityUpdate::optParseOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_OPTPARSE_OLD")); }
// (rules 4, SM-17; the coordinator 11-22) GGC_RA3_ABILITY_RANGEBITS_OLD: the Options' approach and range bits, AbilityOptions'
// (so with OPTPARSE too)
Bool RA3SpecialAbilityUpdate::rangeBitsOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_RANGEBITS_OLD")) && optParseOn(); }
// (rules 4, F-13 = S-A5b; the coordinator 11-23) GGC_RA3_SCRAMBLE96_OLD: an ability aborted at any stage once its unit may not
// use its power
Bool RA3SpecialAbilityUpdate::scramble96On() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_SCRAMBLE96_OLD")); }
// OpenCNC (rules 4, MC-1) GGC_RA3_SPECIAL_WEAPON_MC_OLD (L2: SPECIAL_WEAPON_n), GGC_RA3_REPLACE_UNPACK201_OLD (R41A-17: UNPACKING on
// what it becomes)
Bool RA3SpecialAbilityUpdate::specialWeaponMcOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_SPECIAL_WEAPON_MC_OLD")); }
Bool RA3SpecialAbilityUpdate::replaceUnpack201On() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_REPLACE_UNPACK201_OLD")); }
Bool RA3SpecialAbilityUpdate::rauProjReplaceOn()
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *projOld = GGC_LOGIC_ENV("GGC_RAU_PROJ_REPLACE_OLD");
	return !(compatOld && compatOld[0] == '1') && !(projOld && projOld[0] == '1');
}
static Bool rauBeamAbilityOn()
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *beamOld = GGC_LOGIC_ENV("GGC_RAU_BEAM_ABILITY_OLD");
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
		if (RA3SpecialAbilityUpdate *a = dynamic_cast<RA3SpecialAbilityUpdate *>(*m))
			if (!sp || a->getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate == sp)
				a->m_powerSelectedFrame = selected ? now : 0u;
}
// OpenCNC (rules 4, result-A package 1) GGC_RA3_ABILITY_ACTIVE_OLD (R40A-3 / R41A-3: statuses 25 / 153 from the order, off at the end)
static Bool abilityActiveOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_ACTIVE_OLD")); }
// OpenCNC (rules 4, result-A package 3 A) GGC_RA3_REPLACE_BUSY_OLD (R40A-5 / R41B-3: the new unit frozen while it unpacks, not HELD)
static Bool replaceBusyOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_REPLACE_BUSY_OLD")); }
// OpenCNC (rules 4, E131 12-01, the random alignment package: claude_docs/rndpkg_1201.md) GGC_RA3_REPLACE_CLEAR_SELF_OLD: a
// ReplaceSelf's CLEAR_LOCATION leaves out nobody (7C0650 -> 551B90(template, place, angle, player, 0), E1): the unit being
// replaced is moved off too (Generals' moveObjectsForConstruction: two draws), then deleted (t44s E3: t22d-2's power plant
// cores, f155 / f312, two draws before the building's own)
static Bool replaceClearSelfOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_REPLACE_CLEAR_SELF_OLD")); }
// OpenCNC (rules 4, E147 12-04, the RP11 package: claude_docs/rp11pkg_1204.md; r46_trace_result.md 2-5) GGC_RA3_REPLACE_SLIDE_OLD
// ((a): 7D9670's stage after a ReplaceSelf's trigger), GGC_RA3_REPLACE_EARLY_CLEAR_OLD ((b): 70A300's early clearing),
// GGC_RA3_ABILITY_WALK_AT_ORDER_OLD ((c)-1: the walk into range sent with the order), GGC_RA3_ABILITY_RANGE_POSE_OLD ((c)-2: the
// range looked at after this frame's mover step)
static Bool replaceSlideOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_REPLACE_SLIDE_OLD")); }
static Bool replaceEarlyClearOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_REPLACE_EARLY_CLEAR_OLD")); }
static Bool walkAtOrderOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_WALK_AT_ORDER_OLD")); }
static Bool rangePoseOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_RANGE_POSE_OLD")); }
/// (CC3 1.9: 635840 asks isIdle; Red Alert 3's 8107C0 its walk's own state, E1) see update's approach. GGC_RA3_ABILITY_CIRCLER_WALK_OLD=1:
/// isMoving, as before: always yes for one that circles (755BD0)
static Bool circlerWalkOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_CIRCLER_WALK_OLD")); }
// OpenCNC (rules 4, E208 12-08, the 12-07 order's 9-9; r47_trace346_result.md 1-2 / 1-5, R47T3-1..-4: 81F990 -> 81F800, E1 + E2; t47p
// E3) GGC_RA3_ABILITY_APPROACH_SPOT_OLD: the walk into range (ra3Walk) goes to 81F800's approach spot (ra3ApproachSpot), not to the
// place itself; =1: to the place, as before
static Bool approachSpotOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_APPROACH_SPOT_OLD")); }
// OpenCNC (rules 4, E218-SPOT 12-08, 10'-c SPOT124: E208-SPOT124; 81F990 sets +124 = 0 with a spot found, 609A70 / 6114D0, E1)
// GGC_RA3_ABILITY_SPOT_NOADJUST_OLD: the walk to the approach spot claims its goal where the spot is, not moved off a cell another has
// claimed (RA3Orders::aiAbilityApproachSpot -> CHILD_NO_PICK); =1: adjusted as any move's, as before
static Bool spotNoAdjustOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_SPOT_NOADJUST_OLD")); }
/// (E208; 81F800: E = O + 300 dir) how far the approach spot's line goes
static const Real APPROACH_SPOT_REACH = 300.0f;
/// (E208; 68CE80: (int)(p x [CB11F4]), [CB11F4] = 0.05, E2) a place's cell of 20, truncated
static const Real APPROACH_SPOT_CELL = 0.05f;
/// (RP11 (a); 7D9670's fld1, E2) slid while farther than this (2D) from its place
static const Real REPLACE_SLIDE_NEAR = 1.0f;
/// (RP11 (a); [[CE97FC]+8], t46c E3: 4.0, so a turn of any size takes 4 frames) the turn's steps. STAND-IN: the global's source
/// not known (R47-T2 (c))
/// (RP11 (a); C1C6F8, E2) the turn is done when | |now| - |to| | is below this
static const Real REPLACE_TURN_DONE = 0.0001f;

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E147 12-04, RP11 (c)-2; R46T-3: the original's frame runs every AI update, whose 7D7BA0 puts the step on
	the object, before the modules' (773A60), t46c E3; ours: the AI update makes the step's pose (RA3Mover::step), the physics
	(phase 2, which may come after this module in its array) puts it on) where obj is after this frame's step: the pose not put
	on yet, else as it is. GGC_RA3_ABILITY_RANGE_POSE_OLD=1: not asked */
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
// (S-A2) B6 GGC_RA3_ABILITY_NOTARGET_OLD (noTargetScatter), K GGC_RA3_ABILITY_KEEPPOWER_OLD (the store slot for a power's order)
static Bool noTargetOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_NOTARGET_OLD")); }
static Bool keepPowerOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_KEEPPOWER_OLD")); }
// OpenCNC (rules 4, E47 11-24, the give-back / ability package; claude_docs/gbab_1124.md) GGC_RA3_FORGET_GIVEBACK_OLD (GB-7: the
// repeated-command memory forgotten only by the RECONSTITUTE give-back), GGC_RA3_ABILITY_FACE_SNAP_OLD (R38-17 F1: within 9
// degrees the facing set to the aim)
static Bool forgetGiveBackOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_FORGET_GIVEBACK_OLD")); }
static Bool faceSnapOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ABILITY_FACE_SNAP_OLD")); }
// OpenCNC (rules 4, E103 11-30, the ability leftovers package MC1-8; R42A-12) GGC_RA3_THROWN_HOLD_OLD: a WeaponFire ability's
// unpack / pack stand still while its unit flies itself (thrownHoldNow)
static Bool thrownHoldOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_THROWN_HOLD_OLD")); }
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

//-------------------------------------------------------------------------------------------------
/** (S-A2, B6; R34-05b, E1: 7CBA60 with no target object and no place fires where it stands; 70B2A0 then moves that point by
	the weapon's scatter: a radius above 0.001 -> angle = rand(0, 2 pi), then radius = rand(0, it), two logic draws, point
	+= (cos, sin) x radius) the radius: the original's [[[module+0xBC]+4]+4]+0x24, its name to be checked; ours the weapon's
	ScatterRadius (STAND-IN). No stock WeaponFire ability's weapon has one (24 of them, E6 11-19): for mods. Whether the
	original's fire (790FB0) at that point scatters again is not known; ours does (Weapon.cpp, ScatterRadius at a place) */
//-------------------------------------------------------------------------------------------------
static void noTargetScatter( Coord3D &at, const Object *target, Bool atPos, const WeaponTemplate *weapon )
{
	if (target != nullptr || atPos || weapon == nullptr || !noTargetOn())
		return;
	const Real radius = weapon->getScatterRadius();
	if (radius <= 0.001f)
		return;
	const Real angle = GameLogicRandomValueReal(0.0f, 2.0f * PI);
	const Real r = GameLogicRandomValueReal(0.0f, radius);
	at.x += r * DETMATH_cosf(angle);
	at.y += r * DETMATH_sinf(angle);
}

//-------------------------------------------------------------------------------------------------
/** GGC_RA3_ABILITY=1: the abilities' steps in the log */
//-------------------------------------------------------------------------------------------------
static bool logAbility()
{
	static const bool on = getenv("GGC_RA3_ABILITY") && getenv("GGC_RA3_ABILITY")[0] == '1';
	return on;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E218 12-08, the 10' leftovers package 10'-c; R47B-1 / R47B-4: 7DB8D0, ReplaceSelfSpecialAbility's trigger (its
	vtable C43BF8 slot 27), busy34.c 553 on, its machine code 7DBA40-7DBB05, E1 + E2)
	GGC_RA3_REPLACE_STRUCT_GATE_OLD: the build assistant's check (5535F0) looked at for a replacement that is a STRUCTURE (KindOf 9), not
	by ReplaceOptions' CHECK_BUILD_ASSISTANT (bit 4: no reader in the game, E2); no room at the trigger: nothing (no announcer: the
	original's bug B-R1, kept), then the ability ends (our finish: STAND-IN for 773A60's way on, E0); lastFailedAt, our computer's
	stand-in (e19_exp), still written.
	GGC_RA3_REPLACE_TRIGGER_BUSY_OLD: as its stage begins its unit gets UNPACKING (162) and, with NewObjectUnpackTime > 0,
	IGNORE_AI_COMMAND (77) and the busy deadline now + that (727930's way: ra3StartBusy): a command meanwhile is kept, not a call-off
	(the MCVs' 2 s outlast their stage; the cores' 0 do not); finish (784C90) takes 162 off. STAND-IN: the time our frames
	(ReplaceUnpackTime, rounded up; the original's trunc(x [CD8CE4]+0x1BC x 15), the global not known: 1); none on a unit replaced at
	once. Not built: 7191D0, the weapon slots' vt+76, AI+0x449 */
// (E249 12-13, the third cycle's group 2 no. 20 L9: t50e W-c = r50_trace_result-cont R50T-15, E3: the MCVs (NewObjectUnpackTime 2 s)
// took 3-4 move orders in their stage and unpacked at +19 / +19 / +16; the Empire power plant's seed (none) stopped at the order's
// frame, 784C90) REPLACE_TRIGGER_BUSY's way E1 -> E3 (the comment only). Correction (R50-24 = r50_result_D R50D-28, E2): "the weapon
// slots' vt+76" is 717A60 inlined for the 7 production queues (C3F8C8+0x4C = 6DA9A0 cancel and refund), made by E238
// (PACK_REFUND_TRIGGER); the time's global (E218-BUSYMUL) still E0
// (E256 12-14, the 51st round: R51-81 = R51E-67, the global [CD8CE4]+0x1BC written only by 604D90 at the game's start, 1 / pct for an
// opening setting's percentage in 0 .. 1 and modes 1 / 2 / 4, else 1, 4D5840 max(G, 1), E2; t50e / t50a G = 1, E3) the global taken as 1 is
// the original's in an ordinary game: E218-BUSYMUL / E239-D6 no longer a STAND-IN (the comment only; a game started below 100 % would
// differ, a test29 item). Correction (R51-23 = R51B-89, E2 + E1): R47B-1's "no room: no announcer" (B-R1) is the trigger's alone; the
// ability's end, a PackTime later, plays it (784C90(1, 0) -> 6EB220): REPLACE_NOROOM_PACK
//-------------------------------------------------------------------------------------------------
static Bool replaceStructGateOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_REPLACE_STRUCT_GATE_OLD")); }
static Bool replaceTriggerBusyOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_REPLACE_TRIGGER_BUSY_OLD")); }
/** OpenCNC (rules 4, E238 12-12, the third cycle's group 2 no. 11 L5b PACK_REFUND_TRIGGER: R50-24 = r50_result_D R50-24 1 (R50D-28), E2:
	7DB8D0's step 1, 7DB930-7DB98A, 717A60 inlined for the 7 production queues, each one's C3F8C8+0x4C = 6DA9A0 cancelAndRefund, before
	the room test) GGC_RA3_PACK_REFUND_TRIGGER_OLD: under PACK_REFUND's way, a ReplaceSelf's unit gives back what its queue holds in its
	trigger's frame (a construction yard packing up: not at the swap, our stage's next frame). STAND-IN: our construction queue only
	(RA3ConstructionQueue, PACK_REFUND's). (E260 12-14, the 51st round's: R51-80 = R51E-62, 6DA9A0 gives back what was paid (+0x68, type 9,
	no cap) for an item not finished or finished and not put down, 7ABA60(..., 3) for one put down unpacking with ACTIVATE_AFTER_UNPACK,
	nothing for one without, E2 + E1: our cancelAll's way, the refund made final; its stop at an item neither 1 nor 2, the original's
	quirk, meets no item of ours). =1 (or GGC_RA3_PACK_REFUND_OLD=1): at the swap, as before */
static Bool packRefundTriggerOn()
{
	const char *packOld = GGC_LOGIC_ENV("GGC_RA3_PACK_REFUND_OLD");
	return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_PACK_REFUND_TRIGGER_OLD")) && !(packOld != nullptr && packOld[0] == '1');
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

/// (E218, REPLACE_STRUCT_GATE) a ReplaceSelf looks for room: what it becomes is a STRUCTURE (=1: its CHECK_BUILD_ASSISTANT)
static Bool replaceNeedsRoom( const RA3SpecialAbilityUpdateModuleData *d )
{
	if (d->m_weapon != nullptr && RA3WeaponTemplate::of(d->m_weapon).isRA3ProjectileSelf())
		return FALSE; // Uprising ProjectileReplaceSelfSpecialAbility leaps to target first
	if (!replaceStructGateOn())
		return (d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_CHECK_BUILD_ASSISTANT) != 0;
	const ThingTemplate *tt = d->m_replaceWith.empty() ? nullptr : TheThingFactory->findTemplate(d->m_replaceWith.front());
	return isPlacedLikeStructure(tt);
}
static Bool replaceUnpackTruncOn() { return TheGlobalData->m_ra3Only && abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_REPLACE_UNPACK_TRUNC_OLD")); }
static Bool replaceSelfWaterVoiceOn() { return TheGlobalData->m_ra3Only && abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_REPLACESELF_WATER_VOICE_OLD")); }
static UnsignedInt ra3ReplaceUnpackFramesOf( const RA3SpecialAbilityUpdateModuleData *d )
{
	if (replaceUnpackTruncOn() && d->m_ra3ReplaceUnpackFrames >= 0)
		return (UnsignedInt)d->m_ra3ReplaceUnpackFrames;
	return d->m_replaceUnpackTime;
}
/// (E218, REPLACE_TRIGGER_BUSY) 7DB8D0's steps 1 and 3 on its unit: UNPACKING (as its stage begins), the busy time
static void replaceTriggerBusy( Object *obj, const RA3SpecialAbilityUpdateModuleData *d, UnsignedInt now, Bool stage )
{
	if (!replaceTriggerBusyOn())
		return;
	if (stage)
		RA3WeaponStatuses::set(obj, "UNPACKING", TRUE);
	AIUpdateInterface *ai = obj->getAI();
	const UnsignedInt unpackFrames = ra3ReplaceUnpackFramesOf(d);
	const Bool busy = ai != nullptr && unpackFrames > 0;
	if (busy)
		RA3AIUpdateInterface::fromAI(ai)->ra3StartBusy(now + unpackFrames);
	if (logAbility())
		fprintf(stderr, "[ra3ability] frame %u %s: its trigger's unit: %s%s till %u\n", now, obj->getTemplate()->getName().str(),
			stage ? "UNPACKING, " : "", busy ? "busy" : "not busy", busy ? now + unpackFrames : now);
}

/** OpenCNC (rules 4, E239 12-12, the third cycle's group 2 no. 12 ASSEMBLE_BUSY: E218-ASM's engineer half; t50e W-b = R50T-12, E3: the
	trace's 1215 / 1220 / 1223; 7C6690's machine code, E2) GGC_RA3_ASSEMBLE_BUSY_OLD: AssembleStructure (the Soviet combat engineer's
	bunker) puts its building up and is over in that frame (773E10 twice: finish, giveCommandBack), its unit TEMPORARILY_BUSY (7AE860(8,
	now + frames) with BusyDuringAssembly: ra3StartFreeze, our stand-in for that disabled type: a command meanwhile kept in the one slot,
	the last one wins, given at the deadline's AI update, 7DA0D9; t50e: 1215's three moves kept, the last one given at +150) and
	ModelConditionsOnAssembly timed for the same frames (734FC0: setTimedCondition). =1: the HEAD's (the ability waits in STATE_ASSEMBLE
	till the building is finished, its unit HELD and idle meanwhile, then given its command back) */
static Bool assembleBusyOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ASSEMBLE_BUSY_OLD")); }
/** OpenCNC (rules 4, E239 12-12, group 2 no. 12 REPLACE_NOROOM_UNPACK: R50-10 = R50B-16 / R50B-17, E2: 7DB8D0 puts 162 on before any
	room test, 784C90 takes it off at the ability's end) GGC_RA3_REPLACE_NOROOM_UNPACK_OLD: a no-room trigger (REPLACE_STRUCT_GATE) puts
	UNPACKING on its unit too, off at our end in the same update (STAND-IN: the original's end after a no-room trigger, E0). =1: none */
static Bool replaceNoRoomUnpackOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_REPLACE_NOROOM_UNPACK_OLD")); }
/** OpenCNC (rules 4, E256 12-14, the fourth cycle's no. 6 REPLACE_NOROOM_PACK: R51-23 = R51B-89, r51_result_B-cont2 23-2: no room, 7DB8D0
	leaves +0xC9 0, 7D9670 goes to 773A60, whose ability machine (8107C0) runs 101 Trigger -> 102 Pack (PackTime: the Allied MCV 2 s, the
	Japanese barracks core 3 s) -> 103 Finish; then 773DD1 calls 784C90(1, 0): +0xC9 0, its 2nd argument (quiet) 0, +0x9D (never written)
	0 -> 6EB220, the announcer's "no room" (event 0x17, the local player's), 162 off, 773E10; E2 + E1 for the machine's order)
	GGC_RA3_REPLACE_NOROOM_PACK_OLD: under REPLACE_STRUCT_GATE's way a no-room trigger leaves the ability on for its PackTime
	(STATE_NOROOM_PACK: its unit in 96, UNPACKING on with REPLACE_NOROOM_UNPACK), then the announcer, UNPACKING off (finish), the end;
	a command or the cold meanwhile calls it off quietly (callOff, ra3CancelForFreeze: 102 Pack's). This replaces REPLACE_NOROOM_UNPACK's
	STAND-IN (the end in the trigger's update). (E274 12-18, R52-16, t52a 17637->17667, E3 + E2: end at trigger + PackTime and no command
	given back on ReplaceSelf confirmed exact -- promoted final; packing conditions / BUSY_DURING_PACK unused on MCV / cores).
	=1: the end in the trigger's update, as before */
static Bool replaceNoRoomPackOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_REPLACE_NOROOM_PACK_OLD")); }
/** OpenCNC (rules 4, E256 12-14, the fourth cycle's no. 6 ASSEMBLE_PLACE_OPTS: R51-81 = R51E-63 / -64 / -66, 7C6690: 7C67CC push 1A20h ->
	7C67E1 5535F0, no bit 0 (the ground) nor bit 2 (the overlap): the map's extent (and KindOf 85's distance) only; a STRUCTURE made when
	it answers 0, any other whatever; after the loop, built or not, busy (7AE860(8, now + n) with BusyDuringAssembly), the condition timed,
	7BBFD0 (no money taken there), no announcer; E2 + E1; E239-D4 / D8 in it) GGC_RA3_ASSEMBLE_PLACE_OPTS_OLD: canAssembleThere asks the
	map's extent only (a building may stand on units and buildings), and under ASSEMBLE_BUSY's way no room (off the map) builds nothing,
	plays no announcer and goes on as with a building. STAND-IN: our clearForConstruction at the building's making stays (7694F0 has none:
	ASSEMBLE_NOCLEAR, not done here). =1: the ground and the overlap looked at, no room: the building's announcer and the end, as before */
static Bool assemblePlaceOptsOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ASSEMBLE_PLACE_OPTS_OLD")); }
static Bool assembleNoClearOn() { return TheGlobalData->m_ra3Only && abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_ASSEMBLE_NOCLEAR_OLD")); }
/// OpenCNC (rules 4, E256 12-14, CANCEL_ABILITY_CMD) see the header
Bool RA3SpecialAbilityUpdate::ra3CancelCmdOn() { return abilitySwitchOn(GGC_LOGIC_ENV("GGC_RA3_CANCEL_ABILITY_CMD_OLD")); }

/// OpenCNC (rules 4, S-A1b) see setReexecDelay
Bool RA3SpecialAbilityUpdate::s_reexecDelay = FALSE;

//-------------------------------------------------------------------------------------------------
/** (S3-3, IDA round 11 11.6) GGC_RA3_ABILITY_FSM_OLD=1: a command does not call an ability off, its unit idle (not busy)
	* during its stages, as before */
//-------------------------------------------------------------------------------------------------
static bool fsmOld()
{
	const bool old = GGC_LOGIC_ENV("GGC_RA3_ABILITY_FSM_OLD") && GGC_LOGIC_ENV("GGC_RA3_ABILITY_FSM_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
/** (IDA round 9, 9.3) GGC_RA3_ABILITY_TIMING_OLD=1: the abilities' timing as before round 9 (the first step the frame
	* after the order, facing to within 5 degrees, Unpack/PackTime rounded up, ActiveModelCondition from the unpacking) */
//-------------------------------------------------------------------------------------------------
static bool abilityTimingOld()
{
	const bool old = GGC_LOGIC_ENV("GGC_RA3_ABILITY_TIMING_OLD") && GGC_LOGIC_ENV("GGC_RA3_ABILITY_TIMING_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
/** (IDA round 9, 9.3.3: 0x758730) UnpackTime, PackTime: Red Alert 3 (and Uprising) cuts its frames off, seconds x 15
	* (0.5 s: 7, not 8), two of ours each; the other games (and GGC_RA3_ABILITY_TIMING_OLD=1) as the engine, rounded up */
//-------------------------------------------------------------------------------------------------
static void parseAbilityTime(INI *ini, void *, void *store, const void *)
{
	const UnsignedInt ms = INI::scanUnsignedInt(ini->getNextToken());
	const Sage::Game game = Sage::currentGame();
	if (!abilityTimingOld() && TheGlobalData->m_ra3Only && (game == Sage::Game::RedAlert3 || game == Sage::Game::Uprising))
		*(UnsignedInt *)store = (ms * 15u / 1000u) * (UnsignedInt)(LOGICFRAMES_PER_SECOND / 15);
	else
		*(UnsignedInt *)store = (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)ms));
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
// 18, 21 to 25. GGC_RA3_ABILITY_MACHINE_OLD=1: RA3SpecialAbilityUpdateOld.inl
//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::ra3MachineOn()
{
	return TheGlobalData && TheGlobalData->m_ra3Only && !Sage::tiberiumGame() && abilitySwitchOn( GGC_LOGIC_ENV( "GGC_RA3_ABILITY_MACHINE_OLD" ) );
}

/// (not with what only Uprising's data has)
Bool RA3SpecialAbilityUpdate::ownMachine() const
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	return ra3MachineOn() && d->m_beamDuration == 0 && d->m_minimumUnpackTime == 0 && d->m_projectileReplaceOCL == nullptr && !d->m_teleport &&
		d->m_switchLocomotors == RA3SpecialAbilityUpdateModuleData::SWITCH_NONE &&
		( d->m_replaceWith.empty() || d->m_weapon == nullptr || !RA3WeaponTemplate::of( d->m_weapon ).isRA3ProjectileSelf() );
}

/// (6DDDD0)
RA3SpecialAbilityUpdate *RA3SpecialAbilityUpdate::ofPower( Object *obj, UnsignedInt power )
{
	for( BehaviorModule **m = obj != nullptr ? obj->getBehaviorModules() : nullptr; m != nullptr && *m; ++m )
		if( RA3SpecialAbilityUpdate *ability = dynamic_cast<RA3SpecialAbilityUpdate *>( *m ) )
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
	* (Ours: an order to a unit that takes none now is kept whole, ra3KeepPowerOrder) */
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
	if( ai != nullptr && s_ownCalls == 0 && RA3AIUpdateInterface::fromAI( ai )->ra3KeepPowerOrder( power, targetObj, targetPos, s_orderAngle, options ) )
		return TRUE;

	m_target = INVALID_ID;
	m_targetPos.zero();
	m_atPos = FALSE;
	m_angle = INVALID_ANGLE;
	m_stage = STAGE_PACKED;
	m_animLeft = m_prepLeft = m_triggers = 0;
	m_goesBack = FALSE;
	m_timesLeft = d->m_persistentCount > 0 ? d->m_persistentCount - 1 : 0;
	m_replacing = m_stageTurning = m_earlyCleared = FALSE;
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
		if( SageFsm::waitsForPower( ai, power->getID() ) )
			end( FALSE, TRUE );
		RA3AIUpdateInterface::fromAI( ai )->ra3StoreCommand();
		m_madeBusy = !RA3Orders::aiDoSpecialPower( ai, RA3Orders::ORIGIN_ABILITY, power->getID(), const_cast<Object *>( targetObj ), CMD_FROM_AI );
		if( m_madeBusy )
			RA3Orders::aiBusy( ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI );	// (a unit whose machine has no 96)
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
	if( !obj->isDestroyed() )
		ai->wakeAIUpNow();
	setWakeFrame( obj, m_active ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER );
	return TRUE;
}

/// (73F6E0: those whose machine is in 99 to 102, 6F6040)
void RA3SpecialAbilityUpdate::endOthers()
{
	for( BehaviorModule **m = getObject()->getBehaviorModules(); *m; ++m )
	{
		RA3SpecialAbilityUpdate *other = dynamic_cast<RA3SpecialAbilityUpdate *>( *m );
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
	if( abilityMachine()->updateStateMachine() != STATE_CONTINUE )
	{
		end( TRUE, FALSE );
		if( d->m_chainedPower == nullptr && !optBit( RECONSTITUTE ) && !obj->isDestroyed() )
			SageFsm::endWaitForPower( ai );
	}
	if( !obj->isDestroyed() )
		ai->wakeAIUpNow();		// (ours sleeps: its machine may have given it a path or a way to turn)
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// The machine's questions and orders
//-------------------------------------------------------------------------------------------------

/** (7745E0, 73FB70) from there, or from where it is once it has made its step of this frame: within StartAbilityRange of its target's edge, or of its
	* place: over the ground, its own radius less with USE_OBJECT_GEOMETRY_FOR_WITHIN_RANGE_CHECK; with the status RIFT_OCCUPIED through the air.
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
	static const Int rift = RA3WeaponStatuses::statusIndex( "RIFT_OCCUPIED" );
	if( target == nullptr && rift >= 0 && RA3WeaponStatuses::isOn( obj, rift ) )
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
	show( "PACKING", FALSE );
	show( "UNPACKING", TRUE );
	RA3WeaponStatuses::set( getObject(), "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING", TRUE );
	showPackingType( TRUE );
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
	show( "UNPACKING", FALSE );
	show( "RAISING_FLAG", FALSE );
	show( "PACKING", TRUE );
	RA3WeaponStatuses::set( getObject(), "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING", TRUE );
	showPackingType( TRUE );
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
	if( m_prepLeft > 0 )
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
	if( m_timesLeft <= 0 || getRA3SpecialAbilityUpdateModuleData()->m_persistentPrepTime == 0 )
		return FALSE;
	--m_timesLeft;
	return TRUE;
}

/// (7BBFD0)
void RA3SpecialAbilityUpdate::trigger()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	Object *obj = getObject();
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
	else if( !aborted && optBit( RECONSTITUTE ) && !obj->isDestroyed() )		// (76D5D0; in its own update its unit's has been this frame)
	{
		ra3Ai->ra3DupForgetB3();
		ra3Ai->ra3RestoreStoredCommand();
		if( m_inUpdate )
			ra3Ai->ra3GiveStoredNow();
	}
	if( m_madeBusy )
	{
		m_madeBusy = FALSE;
		if( ai != nullptr && !s_rootLeaves && ai->getAIStateType() == AI_BUSY && !obj->isEffectivelyDead() )
			RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI );
	}
	m_active = FALSE;
	obj->clearModelConditionFlags( d->m_activeConditions );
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
	const char *old = GGC_LOGIC_ENV("GGC_RA3_REPLACE_RETRIGGER_OLD");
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
		if (const RA3SpecialAbilityUpdate *a = dynamic_cast<const RA3SpecialAbilityUpdate *>(*m))
		{
			const RA3SpecialPowerTemplate *power = a->getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate;
			if (a->isActive() && power && power->getID() == powerID)
				return TRUE;
		}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (7EEA40 -> 773E10(0, 1)) those of this power that are under way
void RA3SpecialAbilityUpdate::callOffFor(Object *obj, UnsignedInt powerID)
{
	if (!obj)
		return;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (RA3SpecialAbilityUpdate *a = dynamic_cast<RA3SpecialAbilityUpdate *>(*m))
		{
			const RA3SpecialPowerTemplate *power = a->getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate;
			if (a->isActive() && power && power->getID() == powerID)
			{
				if (!a->ownMachine())
					a->callOffOld();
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
		if (RA3SpecialAbilityUpdate *a = dynamic_cast<RA3SpecialAbilityUpdate *>(*m))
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
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SP_MIN_RANGE_CURSOR_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, Allied Playtest-17 #8: ra3_1.12.game.i64 0x007385D0 -> 0x00558D20, E1 + E2)
Bool RA3SpecialAbilityUpdate::isValidTargetLocation( const Object *caster, const RA3SpecialPowerTemplate *sp, const Coord3D &targetPos )
{
	if (caster == nullptr || sp == nullptr)
		return TRUE;
	const char *bfOld = GGC_LOGIC_ENV("GGC_RA3_BULLFROG_FACE_WATER_OLD");
	if (!(bfOld != nullptr && bfOld[0] == '1') && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
	{
		if (!sp->ra3WaterOK() && TheTerrainLogic && TheTerrainLogic->isUnderwater(targetPos.x, targetPos.y))
			return FALSE;
	}
	for (BehaviorModule **m = caster->getBehaviorModules(); m && *m; ++m)
	{
		const RA3SpecialAbilityUpdate *a = dynamic_cast<const RA3SpecialAbilityUpdate *>(*m);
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
/** OpenCNC (rules 4, E187 12-07, the damage package: NBM-7): see the header. ra3Abort's own exceptions stay (becoming a building,
	putting one up, coming down: ours) */
Bool RA3SpecialAbilityUpdate::ra3CancelForFreeze(Object *obj)
{
	Bool any = FALSE;
	if (!obj)
		return any;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (RA3SpecialAbilityUpdate *a = dynamic_cast<RA3SpecialAbilityUpdate *>(*m))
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
/** OpenCNC (rules 4, E179 12-06, the command give-back package: M-13's rest; claude_docs/pkg_cmdrestore_1206.md) giveCommandBack's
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
	return replaceCode(tt, at, replaceAngleFor(angle)) == LBC_OK;
}

//-------------------------------------------------------------------------------------------------
/** (6F5F70, 7539C0, 7355F0, 7385D0) One that becomes or puts up something: not before it is done itself (unless it is under repair), not once it
	* has gone off; at a place, what it puts there fits: for a ReplaceSelf only with CHECK_BUILD_ASSISTANT, and a person is not told of a place he does
	* not see (720120, 70A1D0; 7099F0, 6EA8E0). One with a weapon: not nearer than its least range, 5 let; one that cannot move not farther than its
	* range. (RequiredConditions, RejectedConditions, CHECK_CHAINED_COMMAND: Red Alert 3's data has none) */
Bool RA3SpecialAbilityUpdate::ra3CanUseAt( const Coord3D *at, Real angle ) const
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	const Object *obj = getObject();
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
			there.z = TheTerrainLogic->getGroundHeight(there.x, there.y);
			// (6688: the map's extent alone)
			const Int code = replaces ? replaceCode(tt, there, turned) : (Int)TheBuildAssistant->isLocationLegalToBuild(&there, tt, turned,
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
		if (const RA3SpecialAbilityUpdate *a = dynamic_cast<const RA3SpecialAbilityUpdate *>(*m))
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
		if (const RA3SpecialAbilityUpdate *a = dynamic_cast<const RA3SpecialAbilityUpdate *>(*m))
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
		if (const RA3SpecialAbilityUpdate *a = dynamic_cast<const RA3SpecialAbilityUpdate *>(*m))
		{
			const RA3SpecialAbilityUpdateModuleData *d = a->getRA3SpecialAbilityUpdateModuleData();
			if (!d->m_replaceWith.empty() && TheThingFactory->findTemplate(d->m_replaceWith.front()) == building)
				return a;
		}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (7DB8D0: 5535F0 where it stands, turned as it will be, 793120 / 793121 with IGNORE_TERRAIN_RESTRICTIONS or without)
Bool RA3SpecialAbilityUpdate::canReplaceHere() const
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	const ThingTemplate *tt = d->m_replaceWith.empty() ? nullptr : TheThingFactory->findTemplate(d->m_replaceWith.front());
	const Object *obj = getObject();
	if (!tt)
		return FALSE;
	// (itself out of the way: it becomes the building; turned as it will stand, where it will stand). (2026-11-02) Turned
	// as replaceSelf turns it (replaceAngle: without an angle asked for, a building at its PlacementViewAngle), not as the
	// unit happens to face: the computer's Sputnik, told where without an angle, was checked turned the way it drove up
	// and never fitted by the ore mine (ai2: 105 times at the same place). GGC_RA3_REPLACE_FACING_OLD=1: as before
	const Bool facingOld = GGC_LOGIC_ENV("GGC_RA3_REPLACE_FACING_OLD") && GGC_LOGIC_ENV("GGC_RA3_REPLACE_FACING_OLD")[0] == '1';
	const Real standAngle = facingOld && m_angle == INVALID_ANGLE ? obj->getOrientation() : replaceAngle();
	Coord3D at = *obj->getPosition();
	replacePlace(at);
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
	const char *old = GGC_LOGIC_ENV("GGC_RA3_BUNKER_GRID_ANGLE_OLD");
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
	// OpenCNC (Soviet Playtest-20 S18: 0x007C6690 / 0x00AD4500 AssembleStructure placement angle):
	// Use the player's placement ghost angle (m_angle, snapped to RA3's 45-deg map grid) or the building's
	// PlacementViewAngle (225 deg for SovietBunker), NOT atan2(pos - engineerPos)!
	const Real angle = gridAngle
		? (m_angle != INVALID_ANGLE ? m_angle : replaceAngleFor(INVALID_ANGLE))
		: DETMATH_atan2f(pos.y - obj->getPosition()->y, pos.x - obj->getPosition()->x);
	// OpenCNC (rules 4, E256 12-14, the fourth cycle's no. 6 ASSEMBLE_PLACE_OPTS: R51-81 = R51E-63, 7C67CC push 1A20h -> 5535F0, E2 + E1) the
	// original's options: neither the ground (bit 0) nor the overlap (bit 2): the map's extent only (isLocationLegalToBuild's own first test;
	// KindOf CANNOT_BUILD_NEAR_SUPPLIES's distance after it: none of Red Alert 3's buildings), and a building not a STRUCTURE put up whatever
	// the answer. GGC_RA3_ASSEMBLE_PLACE_OPTS_OLD=1: the ground and the overlap too, as before (below)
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
	const Real angle = gridAngle
		? (m_angle != INVALID_ANGLE ? m_angle : replaceAngleFor(INVALID_ANGLE))
		: DETMATH_atan2f(pos.y - obj->getPosition()->y, pos.x - obj->getPosition()->x);
	// OpenCNC (rules 4, Route 1 R1-1 ASSEMBLE_NOCLEAR: 0x7C6690 -> 0x7694F0 spawns via Object_create without 0x54C820/0x85A650 clearForConstruction, E1 + E2)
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
	player->onStructureCreated(obj, b);
	if (RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(b))
		unpack->begin(obj, d->m_assemblyTime, RA3StructureUnpackUpdate::RA3_FULLHP_ASSEMBLE);	// (rules 4, E218 10'-c: GGC_RA3_ASSEMBLE_FULLHP_OLD)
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
	if (m_atPos && m_angle != INVALID_ANGLE)
	{
		pos.x = m_targetPos.x;
		pos.y = m_targetPos.y;
	}
}

Real RA3SpecialAbilityUpdate::replaceAngle() const
{
	return replaceAngleFor(m_angle);
}

Real RA3SpecialAbilityUpdate::replaceAngleFor(Real asked) const
{
	if (asked != INVALID_ANGLE)
		return asked;
	// (R10.10) a building stands at its PlacementViewAngle (the MCV's construction yard: 315 degrees), whichever way
	// what it was faced; else as that
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	const ThingTemplate *tt = !d->m_replaceWith.empty() ? TheThingFactory->findTemplate(d->m_replaceWith.front())
		: (bunkerGridAngleOn() && !d->m_assemble.empty() ? TheThingFactory->findTemplate(d->m_assemble.front()) : nullptr);
	return tt && tt->isKindOf(KINDOF_STRUCTURE) && tt->getPlacementViewAngle() != 0.0f ? tt->getPlacementViewAngle()
	                                                                                    : getObject()->getOrientation();
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::replaceSelf()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	Object *obj = getObject();
	const ThingTemplate *tt = TheThingFactory->findTemplate(d->m_replaceWith.front());
	Player *player = obj->getControllingPlayer();
	if (!tt || !player || obj->isEffectivelyDead())
		return;
	const Bool structure = tt->isKindOf(KINDOF_STRUCTURE);
	const RA3StructureUnpackUpdateModuleData *unitUnpackData = !structure ? RA3StructureUnpackUpdate::dataOf(tt) : nullptr;
	const Bool hasUnitUnpack = unitUnpackData != nullptr;
	const BodyModuleInterface *oldBody = obj->getBodyModule();
	const Real oldHealthRatio = oldBody && oldBody->getMaxHealth() > 0.0f ? oldBody->getHealth() / oldBody->getMaxHealth() : 1.0f;
	const VeterancyLevel oldVet = obj->getVeterancyLevel();
	const Real oldPurchasePrice = RA3ObjectExtension::purchasePrice(obj);
	const Bool rauSelfProj = rauProjReplaceOn() && d->m_weapon != nullptr && RA3WeaponTemplate::of(d->m_weapon).isRA3ProjectileSelf();
	Coord3D pos = *obj->getPosition();
	if ((structure || hasUnitUnpack) && !rauSelfProj)
		replacePlace(pos);
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	Real waterZ = 0.0f;
	const Bool waterSurfaceSpawn = !structure &&
		(SageAssetManager::gameForEngineName(tt->getName().str()) == Sage::Game::Uprising || replaceSelfWaterVoiceOn()) &&
		TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ) && waterZ > pos.z &&
		(!replaceSelfWaterVoiceOn() || obj->getPosition()->z >= waterZ - 2.0f);
	if (waterSurfaceSpawn)
		pos.z = waterZ + (unitUnpackData ? unitUnpackData->m_offsetHeightAboveWater : 0.0f);
	const Real angle = replaceAngle();
	// (its place cleared: shrubs gone, units told to move off)
	if (d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_CLEAR_LOCATION)
	{
		// (E131 12-01, GGC_RA3_REPLACE_CLEAR_SELF_OLD above) nobody left out; the clearing's box at the replaced unit's height
		// (the place is on the ground, under the water for a core on the sea: the box missed it there; the original's query,
		// 551B90's radius from the place in 3D, reaches it, t44s E3. STAND-IN: our box, not its query)
		Coord3D clearPos = pos;
		if (replaceClearSelfOn())
			clearPos.z = obj->getPosition()->z;
		TheBuildAssistant->clearForConstruction(tt, &clearPos, angle, player, replaceClearSelfOn() ? nullptr : obj);
	}
	Object *n = TheThingFactory->newObject(tt, obj->getTeam(),
	                                       (structure || hasUnitUnpack) ? MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION) : ObjectStatusMaskType());
	if (RA3ObjectExtension::purchasePriceOn())
		RA3ObjectExtension::setPurchasePrice(n, oldPurchasePrice);
	n->setProducer(obj);
	RA3ProductionUpdateInfo::carry(obj, n);
	n->setOrientation(angle);
	n->setPosition(&pos);
	if (waterSurfaceSpawn && replaceSelfWaterVoiceOn())
	{
		n->setModelConditionState(MODELCONDITION_OVER_WATER);
		RA3WeaponStatuses::set(n, "OVER_WATER", TRUE);
	}
	if (replaceSelfWaterVoiceOn() && TheAudio && ThePlayerList && player == ThePlayerList->getLocalPlayer())
	{
		const AudioEventRTS *voice = n->getTemplate()->getVoiceCreated();
		if (voice != nullptr && voice->getEventName().isNotEmpty())
		{
			AudioEventRTS ev = *voice;
			ev.setObjectID(n->getID());
			TheAudio->addAudioEvent(&ev);
		}
	}
	if (hasUnitUnpack)
	{
		RA3BuildabilityGrid::settleOnWater(n);
		if (unitUnpackData->m_offsetHeightAboveWater != 0.0f && TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ))
		{
			Coord3D wp = *n->getPosition();
			wp.z = waterZ + unitUnpackData->m_offsetHeightAboveWater;
			n->setPosition(&wp);
		}
	}
	if (structure)
	{
		TheTerrainLogic->flattenTerrain(n);
		pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
		n->setPosition(&pos);
		const char *platOld = GGC_LOGIC_ENV("GGC_RA3_JAPAN_WATER_PLATFORM_OLD");
		if (!(platOld != nullptr && platOld[0] == '1') && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
			RA3BuildabilityGrid::settleOnWater(n);
		TheAI->pathfinder()->addObjectToPathfindMap(n);
		player->onStructureCreated(obj, n);
	}
	// (its object upgrades go with it)
	if ((d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_COPY_UPGRADES) && TheRA3UpgradeCenter)
	{
		for (const RA3UpgradeTemplate *u : TheRA3UpgradeCenter->getAllUpgrades())
			if (u && u->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && RA3ObjectExtension::hasUpgrade(obj, u))
				RA3ObjectExtension::giveUpgrade(n, u);
	}
	if ((d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_TRANSFER_EXPERIENCE) && RA3ObjectExtension::experienceTracker(n))
	{
		if (rauProjReplaceOn() && RA3ObjectExtension::experienceTracker(obj))
			RA3ObjectExtension::experienceTracker(n)->transferExperienceFrom(RA3ObjectExtension::experienceTracker(obj), FALSE);
		else if (oldVet > LEVEL_REGULAR)
			RA3ObjectExtension::experienceTracker(n)->setVeterancyLevel(oldVet, FALSE);
	}
	if (rauProjReplaceOn() && d->m_weapon != nullptr && RA3WeaponTemplate::of(d->m_weapon).isRA3ProjectileSelf() && oldHealthRatio < 0.999f)
		if (BodyModuleInterface *nb = n->getBodyModule())
			nb->internalChangeHealth(nb->getMaxHealth() * oldHealthRatio - nb->getHealth());
	if (logAbility())
		fprintf(stderr, "[ra3ability] frame %u %s: becomes %s (id %u)\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			tt->getName().str(), (unsigned)n->getID());
	// (rules 4, e22_reach; the coordinator 11-15) a yard packing up: what its queue holds (in the making, or ready to be put down)
	// given back first, as when it is sold (RA3StructureSellUpdate: cancelAll); before, it went with the yard (ai2: a ready,
	// paid refinery, 2000, when the AI packed its yard under fire: e21p). STAND-IN: what the original does with the queue then
	// is not known (round 32). GGC_RA3_PACK_REFUND_OLD=1, or not rules 4: as before
	{
		const char *packOld = GGC_LOGIC_ENV("GGC_RA3_PACK_REFUND_OLD");
		const Bool rules4 = OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE);
		if (!(packOld != nullptr && packOld[0] == '1') && rules4)
			if (RA3ConstructionQueue *cq = RA3ConstructionQueue::of(obj))
				cq->cancelAll();
	}
	// OpenCNC (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: R48B-2 8; 7D8FA0 -> 73B5E0, E1) its attachments with TRANSFER_ON_REPLACE_SELF (the
	// chrono marker, the vision observer, the kickback helper) told to take the new object. GGC_RA3_ATTACH_FLAGS2_OLD=1: nothing
	RA3AttachUpdate::ra3TransferOnReplace(obj, n);
	if (obj->getName().isNotEmpty() && TheScriptEngine)
		RA3Scripts::transferObjectName(obj->getName(), n);
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Scripts::hasRA3Scripts())
		RA3Scripts::notifyObjectReplaced(obj, n);
	if (rauProjReplaceOn() && d->m_projectileReplaceOCL != nullptr)
		RA3ObjectCreationList::create(d->m_projectileReplaceOCL, obj, nullptr);
	TheGameLogic->destroyObject(obj);
	const UnsignedInt unpackFrames = ra3ReplaceUnpackFramesOf(d);
	if (structure || hasUnitUnpack)
	{
		if (RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(n))
		{
			unpack->begin(nullptr, unpackFrames, RA3StructureUnpackUpdate::RA3_FULLHP_OTHER);	// (rules 4, RP11 12: GGC_RA3_UNPACK_FULLHP_ALL_OLD)
			if (unpackFrames > 0)
				unpack->ra3NoteStatusCleared();	// (7D8FA0, E1)
		}
		else
			RA3StructureUnpackUpdate::complete(n, nullptr);
	}
	else
	{
		// (a unit: as if built; held while it "unpacks": the MCV out of its construction yard)
		for (BehaviorModule **m = n->getBehaviorModules(); *m; ++m)
			if (CreateModuleInterface *create = (*m)->getCreate())
				create->onBuildComplete();
		if ((d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_DISABLE_NEW_OBJECT_DURING_UNPACK) && unpackFrames > 0)
		{
			// OpenCNC (rules 4, result-A package 3 A; R40A-5 / R41B-3: pa30.c 7D8FA0, E1; ReplaceOptions bit 5 0x20 by the game's
			// name table BDEC84-BDECB4, E2) the original's new object is TEMPORARILY_BUSY (8) for the unpack time, not HELD:
			// frozen here (ra3StartFreeze, the stand-in for 8: its AI not updated, a command given meanwhile kept and run at the
			// end; the MCV out of its construction yard, 30 frames). STAND-IN: one without an AI held, as before.
			// GGC_RA3_REPLACE_BUSY_OLD=1: HELD, as before
			if (replaceBusyOn() && n->getAI() != nullptr)
				RA3AIUpdateInterface::fromAI(n->getAI())->ra3StartFreeze(TheGameLogic->getFrame() + unpackFrames);
			else
				n->setDisabledUntil(DISABLED_HELD, TheGameLogic->getFrame() + unpackFrames);
		}
	}
	// OpenCNC (rules 4, MC-1, R41A-17 + Route 1 R1-1 REPLACE_UNPACK_TRUNC; pa30.c 7D8FA0, E1 + E2: NewObjectUnpackTime > 0 sets timed
	// model condition 201 for truncated frames and clears status 2 UNDER_CONSTRUCTION). GGC_RA3_REPLACE_UNPACK201_OLD=1: none
	if (replaceUnpack201On() && unpackFrames > 0)
	{
		RA3WeaponStatuses::setTimedCondition(n, MODELCONDITION_UNPACKING, TheGameLogic->getFrame() + unpackFrames);
		if (replaceUnpackTruncOn() && RA3StructureUnpackUpdate::of(n) == nullptr)
		{
			n->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
			RA3WeaponStatuses::set(n, "UNDER_CONSTRUCTION", FALSE);
		}
	}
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
/** OpenCNC (rules 4, E208 12-08, the 12-07 order's 9-9 ABILITY_APPROACH_SPOT; r47_trace346_result.md 1-2, R47T3-2: 81F800 with
	7F4260 / 81C990 / 68CE80 / 80E7F0 / 7F4310 / 68D0F0 / 7F23F0, E1 + E2; recomputed bit for bit against t47p, t22d-2's core 977
	f130 / f131 -> (5581, 1141), E3) 81F800's approach spot: O where it is (after this frame's step, as ra3InStartRange), T aim (the
	target object's position or the ability's place), dir = T - O normalized (3D; none: no spot), the line O -> O + 300 dir on Red
	Alert 3's 20-unit cells ((Int)(p x 0.05): truncated), Bresenham's integer walk (80E7F0: n = |long| + 1 cells, d = 2 short - long, a
	diagonal step while d >= 0) from its own cell: a cell off the map ends it (none); a cell its locomotor may not enter or its
	footprint does not fit (7F4310: Cell_gateIsZero, 6A6E40; ours RA3Pathfinder::ra3Spot20Fits, as SPOT20's attack spot) ends it (+49:
	none); else the cell's place (68D0F0: RA3Pathfinder::ra3Spot20Point, 20X + 1 for an even footprint, the centre for an odd one) in its
	start range of T (7F23F0 -> 7745E0: ra3InStartRangeAt) is the spot. STAND-IN: no spot without Red Alert 3's 20-unit cells (the
	place, as before); the layer as the attack spot's (initAttackSpot's L) */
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
		if (!pathfinder->ra3Spot20Fits(obj, x, y, L))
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
	const char *old = GGC_LOGIC_ENV("GGC_CC3_GLIDE_LAND_OLD"), *heightOld = GGC_LOGIC_ENV("GGC_CC3_FLY_Z_OLD");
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
	if (!tt)
		return FALSE;
	Coord3D at = *getObject()->getPosition();
	replacePlace(at);
	const Int code = replaceCode(tt, at, angle);
	if (logAbility())
		fprintf(stderr, "[ra3ability] %s: %s at %.1f %.1f turned %.4f: legal build code %d\n", getObject()->getTemplate()->getName().str(),
			tt->getName().str(), at.x, at.y, angle, (int)code);
	return code == LBC_OK;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E147 12-04, the RP11 package (b); R46T-2 / R46T-6: 70A300, E2: ReplaceOptions' CLEAR_LOCATION and +0xCA
	still 0, the 3D distance squared from the place (module +0x50) at most ClearTriggerDistance's (data +0xF8) -> +0xCA = 1,
	551B90(the template, the place, the object's facing +0x44, its owner, left out: itself); t22d-2 f131 E3: 77 from it, the
	first update after the order) the early clearing, once an order. Its first chance the update after the order's frame (the
	original's module is not updated in the order's frame: t46c, 773A60 from f131). B-2 (as the original): turned as the unit
	faces now, not as the order's angle. STAND-IN: the place's z on the water's surface (below); our clearing's box, not
	551B90's query; only at a place (m_atPos) */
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
	// ours is on the ground, RA3Commands. STAND-IN)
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
	* 6: OpenCNC (rules 4, E147 12-04, RP11) the ReplaceSelf stage's turn (started, now, to, the difference), cleared early, the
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
