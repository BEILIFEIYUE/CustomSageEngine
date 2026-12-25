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
}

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
	if (mustFinish() || m_heldForReplace)
		return FALSE;
	return m_state == STATE_APPROACH || m_state == STATE_FACE;
}

//-------------------------------------------------------------------------------------------------
/** Its special power: at a unit, a place, or none (around itself). Not while it is still at the last one. */
//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate,
	const Object *targetObj, const Coord3D *targetPos, const Waypoint *, UnsignedInt commandOptions )
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	if (specialPowerTemplate != nullptr && specialPowerTemplate == d->m_specialPowerTemplate &&
	    s_ownCalls == 0 && m_state != STATE_IDLE && ra3CanRetriggerReplace())
	{
		const Bool wasMoving = m_moving;
		if (callOff() && wasMoving)
		{
			if (AIUpdateInterface *ai = getObject()->getAI())
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
		}
	}
	// (S-A2, K: RA3AIUpdateInterface::ra3KeepPowerOrder) its order while its unit is busy or frozen from an ability: kept in
	// the one slot, not started (not an order from its own trigger: the chained power, a weapon's power)
	if (specialPowerTemplate != nullptr && specialPowerTemplate == d->m_specialPowerTemplate && s_ownCalls == 0 && keepPowerOn())
		if (AIUpdateInterface *ai = getObject()->getAI())
			if (RA3AIUpdateInterface::fromAI(ai)->ra3KeepPowerOrder(specialPowerTemplate, targetObj, targetPos, s_orderAngle, commandOptions))
				return TRUE;
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || m_state != STATE_IDLE)
		return FALSE;
	if (spMinRangeCursorOn() && targetObj == nullptr && targetPos != nullptr &&
	    !isValidTargetLocation(getObject(), specialPowerTemplate, *targetPos))
		return FALSE;
	m_target = targetObj ? targetObj->getID() : INVALID_ID;
	m_atPos = targetPos != nullptr && !targetObj;
	if (m_atPos)
		m_targetPos = *targetPos;
	// (2026-10-30, test5) the order's angle (the nanocores' building turned as the player turned its ghost: the original's
	// replay gives refineries -135 degrees, the war factory 135); before, the building's PlacementViewAngle, and its room
	// was looked for turned as the core stood. GGC_RA3_UNPACK_ANGLE_OLD=1: as before
	const bool angleOld = GGC_LOGIC_ENV("GGC_RA3_UNPACK_ANGLE_OLD") && GGC_LOGIC_ENV("GGC_RA3_UNPACK_ANGLE_OLD")[0] == '1';
	m_angle = m_atPos && !angleOld ? s_orderAngle : INVALID_ANGLE;
	m_moving = FALSE;
	m_state = STATE_APPROACH;
	m_landWalks = 0;
	m_landPathSeen = m_landSpotSet = FALSE;
	// OpenCNC (rules 4, E147 12-04, RP11 (a) / (b)) a new order: its stage's turn and its early clearing not yet, its frame
	m_stageTurning = FALSE;
	m_earlyCleared = FALSE;
	m_orderFrame = TheGameLogic->getFrame();
	// OpenCNC (rules 4, result-A package 1; R40A-3 / R41A-3; busy34.c 73F6E0, E1: with a target object, a place, or Options
	// without INSTANT (+44 bit 15), on a unit with an AI) Red Alert 3's statuses 25 NO_AUTO_ACQUIRE and 153 SPECIALABILITY_ACTIVE
	// on (inline, then 727370, whose hook does nothing for these two): the scan's gate reads 25 (ra3ScanMayRun: no scan without
	// a victim), the data's weapon sets 153; finish clears them (773E10). STAND-IN: AI+0x449 = 1 not ported (its reader not
	// known). GGC_RA3_ABILITY_ACTIVE_OLD=1: not
	if (abilityActiveOn() && getObject()->getAI() != nullptr && (targetObj != nullptr || targetPos != nullptr || !optBit(15)))
	{
		RA3WeaponStatuses::set(getObject(), "NO_AUTO_ACQUIRE", TRUE);
		RA3WeaponStatuses::set(getObject(), "SPECIALABILITY_ACTIVE", TRUE);
	}
	// OpenCNC (rules 4, E103 11-30, AP1-7; R42A-9) the target chooser's freeze noted as 25 goes on (its AI may sleep through
	// the ability: RA3AIUpdateInterface::ra3ScanFreezeEdge). GGC_RA3_SCAN_FREEZE_EDGE_OLD=1: not
	if (AIUpdateInterface *ai = getObject()->getAI())
		RA3AIUpdateInterface::fromAI(ai)->ra3ScanFreezeEdge();
	m_bestDistance = 1.0e9f;
	// (IDA round 13, 13.5: 0x55) the unit's command is kept, to be given back when this is done
	if (reconstitute())
		if (AIUpdateInterface *ai = getObject()->getAI())
			RA3AIUpdateInterface::fromAI(ai)->ra3StoreCommand();
	m_bestFrame = TheGameLogic->getFrame();
	// (R8.7) a miner that turns into a building (the Prospector, an outpost): off work meanwhile (else its supply truck
	// AI takes it back to the ore mine); back to work after when it did not
	if (!d->m_replaceWith.empty() && !m_offWork)
		if (AIUpdateInterface *ai = getObject()->getAI())
			if (SupplyTruckAIInterface *st = ai->getSupplyTruckAIInterface())
			{
				st->setForceBusyState(TRUE);
				m_offWork = TRUE;
			}
	if (logAbility())
		fprintf(stderr, "[ra3ability] frame %u %s %s: at %s\n", TheGameLogic->getFrame(), getObject()->getTemplate()->getName().str(),
			specialPowerTemplate->getName().str(), targetObj ? targetObj->getTemplate()->getName().str() : m_atPos ? "a place" : "none");
	// (IDA round 9, 9.3.1: 0x73F6E0) the order starts it at once: its ActiveModelCondition on from now (9.3.5), its first
	// steps this frame (as far as they go at once: in range, facing, no unpacking...), not the next one
	if (!abilityTimingOld())
	{
		getObject()->setModelConditionFlags(d->m_activeConditions);
		// OpenCNC (rules 4, S-A1b) a kept power's order given back when the busy time is over (setReexecDelay): from the next
		// frame (t35a, E3: 1021 re-sent 2260, unpack from 2261, trigger 2268); a first order as before
		TheGameLogic->friend_awakenUpdateModule(getObject(), this, TheGameLogic->getFrame() + (s_reexecDelay ? 1 : 0));
	}
	else
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	// OpenCNC (rules 4, E147 12-04, RP11 (c)-1; R46T-3: t46c f130, the order in segment 1 (787500 cmd 85) and the same frame's AI
	// update already 1.0 on its way, E3) the walk into range sent with the order, not in the module's update (phase 2, after its
	// unit's AI update: its first step a frame later): the path asked before the pathfinder's first batch, its first step this
	// frame. Not a chained power's order (inside another update), not a kept order given back (its first steps the next frame:
	// setReexecDelay). STAND-IN: the approach is our move order (RA3Orders::aiAbilityApproach), not the original's 96 / 8107C0's 1.
	// GGC_RA3_ABILITY_WALK_AT_ORDER_OLD=1: in the update, as before
	if (walkAtOrderOn() && rangeBitsOn() && !abilityTimingOld() && !s_reexecDelay && s_ownCalls == 0)
		if (AIUpdateInterface *ai = getObject()->getAI())
		{
			Coord3D aim;
			if (aimPoint(aim) && !ra3InStartRange(aim, ra3StartRange()))
			{
				ra3Walk(ai, aim, TheGameLogic->getFrame());
				if (logAbility())
					fprintf(stderr, "[ra3ability] frame %u %s: walks into range with the order (at %.4f %.4f)\n", TheGameLogic->getFrame(),
						getObject()->getTemplate()->getName().str(), getObject()->getPosition()->x, getObject()->getPosition()->y);
			}
		}
	return TRUE;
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
void RA3SpecialAbilityUpdate::finish()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	const Bool cc3Land = d->m_switchLocomotors == RA3SpecialAbilityUpdateModuleData::SWITCH_LAND && m_state != STATE_IDLE && cc3GlideLandOn();
	const Bool cc3LandDone = m_state == STATE_PACK && TheGameLogic->getFrame() >= m_stateEnd && !getObject()->isEffectivelyDead();
	onEnded();
	// OpenCNC (rules 4, E218 12-08, 10'-c REPLACE_TRIGGER_BUSY; 784C90 (+0x90, the end / abort) clears 162, E1) the UNPACKING its
	// stage's trigger put on its unit, off. GGC_RA3_REPLACE_TRIGGER_BUSY_OLD=1: none was put on
	if (m_state == STATE_REPLACE_STAGE && replaceTriggerBusyOn())
		RA3WeaponStatuses::set(getObject(), "UNPACKING", FALSE);
	// OpenCNC (rules 4, E256 12-14, REPLACE_NOROOM_PACK: 784C90 clears 162 at any end, the quiet one too, E2) the no-room wait's UNPACKING off
	if (m_state == STATE_NOROOM_PACK)
		RA3WeaponStatuses::set(getObject(), "UNPACKING", FALSE);
	// OpenCNC (rules 4, result-A package 1; R41A-3; 773E10, E2: 773E65 clears the stack mask {25, 26, 73}, then 153 through its
	// hook, then ClearObjectStatusOnExit, below) NO_AUTO_ACQUIRE, USING_ABILITY, SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING and
	// SPECIALABILITY_ACTIVE off, whoever set them (Red Alert 3's statuses; USING_ABILITY's engine mirror is left: nothing sets it
	// for Red Alert 3). GGC_RA3_ABILITY_ACTIVE_OLD=1: not
	static const char *const ENDED[] = { "NO_AUTO_ACQUIRE", "USING_ABILITY", "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING", "SPECIALABILITY_ACTIVE" };
	if (abilityActiveOn())
		for (const char *status : ENDED)
			RA3WeaponStatuses::set(getObject(), status, FALSE);
	// OpenCNC (rules 4, E103 11-30, AP1-7; R42A-9) and as 25 goes off: the timer runs again, its dues moved on by the frames it
	// stood still. GGC_RA3_SCAN_FREEZE_EDGE_OLD=1: not
	if (AIUpdateInterface *ai = getObject()->getAI())
		RA3AIUpdateInterface::fromAI(ai)->ra3ScanFreezeEdge();
	if (m_heldForReplace)
	{
		getObject()->clearDisabled(DISABLED_HELD);
		m_heldForReplace = FALSE;
	}
	getObject()->clearModelConditionFlags(d->m_unpackConditions);
	getObject()->clearModelConditionFlags(d->m_activeConditions);
	getObject()->clearModelConditionFlags(d->m_unpackingConditions);
	getObject()->clearModelConditionFlags(d->m_packingConditions);
	if (m_assembled != INVALID_ID)
	{
		const Int bit = d->m_assemblyCondition.isEmpty() ? -1 : ModelConditionFlags::getSingleBitFromName(d->m_assemblyCondition.str());
		if (bit >= 0)
			getObject()->clearModelConditionState((ModelConditionFlagType)bit);
		m_assembled = INVALID_ID;
	}
	if (m_state == STATE_PACK)
		for (const AsciiString &st : d->m_exitClearStatus)
			setStatus(getObject(), st, FALSE);
	// (the BUSY package, B3) WeaponFire's ClearObjectStatusOnExit; then a command kept meanwhile (IGNORE_AI_COMMAND,
	// AIUpdateInterface::aiDoCommand) runs (the original's pending command, AI+784: STAND-IN)
	// (S-A1 v3, B3; r34_results_A_p3: ClearObjectStatusOnExit at any end of the ability, not only out of its pack)
	if (!d->m_exitClearStatusR4.empty() && trigStatusOn())
	{
		for (const AsciiString &st : d->m_exitClearStatusR4)
			setStatus(getObject(), st, FALSE);
		if (AIUpdateInterface *ai = getObject()->getAI())
			RA3AIUpdateInterface::fromAI(ai)->ra3GiveKeptCommand();
	}
	if (cc3Land)
		cc3LandEnded(!cc3LandDone);
	// (S3-3) the unit it made wait: idle again (unless something else has it now; (F7) in 96 its update ends it, 7EEA00:
	// -2 -> 0)
	if (m_madeBusy)
	{
		m_madeBusy = FALSE;
		// (rules 4, S-B3 B3-1; r35 R35-02 (4), E1: 773E10 -> cmd 45 / 5 / 0, 774000-7740A4) through 787500. STAND-IN: our
		// finish taken as 773E10, its idle as its cmd 5 (its 45 and 0 not sent by ours)
		RA3AIUpdateInterface::Ra3DupOrderScope ra3Entry( RA3AIUpdateInterface::ra3DupModuleOn( "GGC_RA3_DUPCMD_MOD_ABILITY_OLD" ) );
		if (AIUpdateInterface *ai = getObject()->getAI())
			if (ai->getAIStateType() == AI_BUSY && !getObject()->isEffectivelyDead())
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	}
	// (rules 4, S-B3 B3-2; r35 R35-03 (2), E1: 773E10 calls 76D5D0 at 7740CF, after its commands: AI+0x4A4 = -1, the
	// frame 0) the memory forgotten as the ability ends. STAND-IN: 76D5D0's 76D500 (the stored slot) is S-A's; our finish as
	// 773E10. GGC_RA3_DUPCMD_FORGET_OLD=1: not
	// OpenCNC (rules 4, E47 11-24, GB-7 = T38G-2; t38g, E3: 1041's bark (its end 785889), 1060's engineer heal and 1145's
	// bribe (773DD3) end without 76D5D0: the next command finds the memory as their command 85 left it, its type and frame; it
	// is forgotten only where 76D5D0 runs: 773E10's RECONSTITUTE done branch (7740D4) and the throw (7714E0)) not here but in
	// giveCommandBack's RECONSTITUTE branch: an abort, a call-off, a target gone, a walk given up, an end without RECONSTITUTE
	// keep it. GGC_RA3_FORGET_GIVEBACK_OLD=1: here at every end, as before
	if (AIUpdateInterface *ai = forgetGiveBackOn() ? nullptr : getObject()->getAI())
		RA3AIUpdateInterface::fromAI(ai)->ra3DupForgetB3();	// (rules 4 only: E11's review F)
	m_state = STATE_IDLE;
	m_target = INVALID_ID;
	m_moving = FALSE;
	if (m_offWork)
	{
		m_offWork = FALSE;
		if (AIUpdateInterface *ai = getObject()->getAI())
			if (SupplyTruckAIInterface *st = ai->getSupplyTruckAIInterface())
			{
				st->setForceBusyState(FALSE);
				st->setForceWantingState(TRUE);
			}
	}
	// OpenCNC (rules 4, MC-1 L2; busy34.c 785870, E1: WeaponFire's end, after 773E10) SPECIAL_WEAPON_n off (the WEAPONSLOTID_*
	// 785870 clears too: no names of ours)
	if (specialWeaponMcOn() && d->m_specialWeaponConditions.any())
		getObject()->clearModelConditionFlags(d->m_specialWeaponConditions);
	if (m_powerSelectedFrame != 0 && (d->m_beamDuration > 0 ? rauBeamAbilityOn() : rauProjReplaceOn()))
	{
		m_powerSelectedFrame = 0;
		RA3WeaponStatuses::set(getObject(), "SPECIAL_POWER_SELECTED", FALSE);
		getObject()->clearModelConditionState(MODELCONDITION_SPECIAL_POWER_SELECTED);
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SpecialAbilityUpdate::update()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	// (rules 4, F-13) the busy time of an abort made inside its unit's machine (96's exit): now, out of it
	if (m_abortBusy > 0)
	{
		const UnsignedInt frames = m_abortBusy;
		m_abortBusy = 0;
		if (AIUpdateInterface *ai = obj->getAI())
			RA3AIUpdateInterface::fromAI(ai)->ra3BusyFor(frames);
	}
	if (m_state == STATE_IDLE)
		return UPDATE_SLEEP_FOREVER;
	if (obj->isEffectivelyDead())
	{
		finish();
		return UPDATE_SLEEP_FOREVER;
	}
	// OpenCNC (rules 4, F-13 = S-A5b; IDA R37-13, E1: 7EDA50 sends a unit whose power 6FB480 refuses from 96 to 0, and 96's
	// exit 7EEA40 aborts the module, 773E10(0, 1)) ours is in 96 only from waitForIt on (its approach is a move, its stages in
	// 96 aborted by the machine: callOff): aborted here whatever its stage, its walk stopped (the original's machine from 96
	// to 0). STAND-IN: looked at in its own update (the original's in its unit's AI update). GGC_RA3_SCRAMBLE96_OLD=1: not
	if (scramble96On() && ra3PowerRefused() && ra3Abort(FALSE))
		return UPDATE_SLEEP_FOREVER;
	// (Command & Conquer 3) CHECK_SPECIALPOWER_REQUIREMENTS_DURING_UPDATE
	if (cc3TargetRefused() && ra3Abort(FALSE))
		return UPDATE_SLEEP_FOREVER;
	// OpenCNC (rules 4, E147 12-04, RP11 (b); 7D9670 calls 70A300 first in each of its updates, E2) CLEAR_LOCATION's early clearing.
	// GGC_RA3_REPLACE_EARLY_CLEAR_OLD=1: none
	if (replaceEarlyClearOn())
		ra3EarlyClear(now);
	// OpenCNC (rules 4, E147 12-04, RP11 (a); 7D9670 with its stage flag set, E2) a ReplaceSelf triggered: its stage
	if (m_state == STATE_REPLACE_STAGE)
		return ra3ReplaceStage(now);
	// OpenCNC (rules 4, E256 12-14, REPLACE_NOROOM_PACK: 102 Pack's PackTime, then 773DD1 784C90(1, 0), E2 + E1) a no-room trigger's wait
	// (below, the trigger's room test): at its end the announcer (6EB220: "no room", the local player's), UNPACKING off (finish), the end
	if (m_state == STATE_NOROOM_PACK)
	{
		if (now < m_stateEnd)
			return UPDATE_SLEEP_NONE;
		if (logAbility())
			fprintf(stderr, "[ra3ability] frame %u %s: no room, its PackTime over: the announcer, the end (REPLACE_NOROOM_PACK)\n", now,
				obj->getTemplate()->getName().str());
		if (TheEva)
			RA3Eva::get()->playRA3Of(obj->getTemplate(), "placementFailed", obj->getControllingPlayer());
		finish();
		return UPDATE_SLEEP_FOREVER;
	}
	Coord3D aim;
	if (m_state == STATE_APPROACH)
	{
		if (!aimPoint(aim))
		{
			// the target is gone: nothing to do
			if (m_moving && obj->getAI())
				RA3Orders::aiIdle(obj->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
			finish();
			return UPDATE_SLEEP_FOREVER;
		}
		const Real dx = aim.x - obj->getPosition()->x, dy = aim.y - obj->getPosition()->y;
		// (no StartAbilityRange, or 0: its weapon's range, a little inside it; the burst drone's 80, the Akula's ultra
		// torpedoes from anywhere)
		Real range = d->m_startAbilityRange;
		if ((range >= 1000000.0f || range <= 0.0f) && d->m_weapon && m_target != INVALID_ID)
			range = d->m_weapon->getUnmodifiedAttackRange() * 0.9f;
		if (logAbility() && now % 15 == 0)
			fprintf(stderr, "[ra3ability] frame %u %s: %.1f from it, range %.1f, moving %d\n", now, obj->getTemplate()->getName().str(),
				sqrtf(dx * dx + dy * dy), range, (int)m_moving);
		// (rules 4, SM-17) GGC_RA3_ABILITY_RANGEBITS_OLD unset: neither stand-in below (R6.10's, R8.7's) but the original's walk
		// into range (8107C0's 1 / 110, further below)
		const Bool rangeBits = rangeBitsOn();
		// (R6.10) at a place: one that has gone as near as the pathfinder takes it (a cell from it) and stopped is there (a
		// nanocore told to unpack 300 away stopped 6 short of its 2 for ever)
		Bool stoppedNear = !rangeBits && m_atPos && m_moving && obj->getAI() && !obj->getAI()->isMoving() &&
		                   dx * dx + dy * dy <= ARRIVED_NEAR * ARRIVED_NEAR;
		// (R8.7) near a place (APPROACH_NEAR), getting no nearer for APPROACH_PATIENCE (a nanocore going round and round
		// 40 short of it): there when that near (SETTLE_NEAR), else it gives up; farther off it goes on (a long way round)
		const Real dist = sqrtf(dx * dx + dy * dy);
		// (the user's ability fix) the same for one that has stopped farther off (the place out of its reach: an MCV told
		// to unpack by the rocks stopped 145 short for ever): it gives up after that long
		const Bool stoppedFar = obj->getAI() && !obj->getAI()->isMoving();
		if (!rangeBits && m_atPos && m_moving && !stoppedNear && (dist <= APPROACH_NEAR || stoppedFar))
		{
			if (dist < m_bestDistance - 10.0f)
			{
				m_bestDistance = dist;
				m_bestFrame = now;
			}
			else if (now > m_bestFrame + APPROACH_PATIENCE)
			{
				if (dist <= SETTLE_NEAR)
					stoppedNear = TRUE;
				else
				{
					if (logAbility())
						fprintf(stderr, "[ra3ability] frame %u %s: gets no nearer (%.1f): gives up\n", now,
							obj->getTemplate()->getName().str(), dist);
					m_failFrame = now;	// (e19_exp) lastFailedAt
					m_failPos = m_targetPos;
					m_failWhy = 1;
					if (obj->getAI())
						RA3Orders::aiIdle(obj->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
					finish();
					return UPDATE_SLEEP_FOREVER;
				}
			}
		}
		// (multi-game 1.3.10b) landing (the Shadows' gliders): within LandingRange it glides down towards the place, at its
		// start range at the ground
		const Bool cc3Land = d->m_switchLocomotors == RA3SpecialAbilityUpdateModuleData::SWITCH_LAND && cc3GlideLandOn();
		if (cc3Land)
		{
			const Int cc3Way = cc3LandApproach(aim, range, now);
			if (cc3Way != CC3_LAND_THERE)
				return cc3Way == CC3_LAND_OVER ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE;
		}
		if (!cc3Land && d->m_switchLocomotors == RA3SpecialAbilityUpdateModuleData::SWITCH_LAND && d->m_landingRange > range)
			if (AIUpdateInterface *ai = obj->getAI())
			{
				if (RA3Locomotor *ra3Loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor())
				{
					ra3Loco->restorePreferredHeightFromTemplate();
					const Real full = ra3Loco->getPreferredHeight();
					const Real k = dist >= d->m_landingRange ? 1.0f : (dist <= range ? 0.0f : (dist - range) / (d->m_landingRange - range));
					ra3Loco->setPreferredHeight(full * k);
				}
				else if (Locomotor *loco = ai->getCurLocomotor())
				{
					loco->restorePreferredHeightFromTemplate();
					const Real full = loco->getPreferredHeight();
					const Real k = dist >= d->m_landingRange ? 1.0f : (dist <= range ? 0.0f : (dist - range) / (d->m_landingRange - range));
					loco->setPreferredHeight(full * k);
				}
			}
		// OpenCNC (rules 4, SM-17; IDA R34-14, E1 opts34.c + E2 8107C0 / 73FB70 / 7F44D0) the original's ability machine 8107C0:
		// its 1 (SA_AIApproachTargetState) succeeds as soon as it is in range (7F23F0 -> 73FB70: ra3InStartRange, Options bit 20 at
		// a place less its own radius) or when its walk there is over; its conditions (C5932C) also send it to 83 (the goal set
		// again, then 1 walks again) when its target object has moved off the walk's goal (7FDC60(157): ra3TargetMoved). Then 110
		// (SA_AIValidateApproachTargetState, 7F44D0): with Options bit 30 (FAIL_WITH_INVALID_APPROACH: the Dolphin's jump, the
		// Sickle's leap, the MCVs', ore collectors' and nanocores' unpacking) and still not in range the ability fails (9999);
		// without it, it goes on where it stands (87: faces, unpacks, triggers). No 10 s give-up (R8.7's), no "stopped within 15
		// is there" (R6.10's). STAND-IN: the walk is over when its AI no longer moves (nor waits for a path) a second at least
		// after it was given, arrived or not (the original's walk failing goes to 9999 whatever bit 30); status 157
		// (RESET_GOAL_POSITION) not set. GGC_RA3_ABILITY_RANGEBITS_OLD=1: as before
		if (!cc3Land && rangeBits && !ra3InStartRange(aim, range))
		{
			AIUpdateInterface *ai = obj->getAI();
			if (!ai)
			{
				finish();
				return UPDATE_SLEEP_FOREVER;
			}
			if (!m_moving || ra3TargetMoved(aim))
			{
				ra3Walk(ai, aim, now);
				return UPDATE_SLEEP_NONE;
			}
			// (one whose locomotor circles is always "moving", 755BD0: its walk is over when it is idle)
			const RA3Locomotor *circler = circlerWalkOn() ? RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() : nullptr;
			const Bool walks = circler != nullptr && circler->getLocomotorTemplate()->getRA3CirclingRadius() > 0.0f ? !ai->isIdle()
				: ai->isMoving() || ai->isWaitingForPath();
			if (walks || now < m_stateEnd)
				return UPDATE_SLEEP_NONE;
			if (optBit(30))
			{
				if (logAbility())
					fprintf(stderr, "[ra3ability] frame %u %s: its walk over %.1f from it, not in range: fails (FAIL_WITH_INVALID_APPROACH)\n",
						now, obj->getTemplate()->getName().str(), dist);
				if (m_atPos)
				{
					m_failFrame = now;	// (e19_exp) lastFailedAt: it got no nearer
					m_failPos = m_targetPos;
					m_failWhy = 1;
				}
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
				finish();
				return UPDATE_SLEEP_FOREVER;
			}
			if (logAbility())
				fprintf(stderr, "[ra3ability] frame %u %s: its walk over %.1f from it, not in range: on where it stands\n", now,
					obj->getTemplate()->getName().str(), dist);
		}
		if (!cc3Land && !rangeBits && dx * dx + dy * dy > range * range && !stoppedNear)
		{
			// into range first
			AIUpdateInterface *ai = obj->getAI();
			if (!ai)
			{
				finish();
				return UPDATE_SLEEP_FOREVER;
			}
			// (again if it stopped short: not more often than once a second)
			if (!m_moving || (!ai->isMoving() && now >= m_stateEnd))
			{
				aim.z = TheTerrainLogic->getGroundHeight(aim.x, aim.y);
				// (R8.7) a miner at work (docking): stopped first, else the move would be a passing one (the AI's own
				// move while it is busy) and the dock would take it back
				if (m_offWork && !ai->isIdle())
					RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
				// (rules 4, e21_amove) an order, not a state's own move (AIUpdateInterface::privateMoveToPosition)
				RA3Orders::aiAbilityApproach(ai, &aim, CMD_FROM_AI);
				m_moving = TRUE;
				m_stateEnd = now + LOGICFRAMES_PER_SECOND;
			}
			return UPDATE_SLEEP_NONE;
		}
		// (S3-3) there: the unit waits for the ability (busy, not idle: the old way idle when it had moved)
		// TODO(S7 - AUDIT MARK ONLY, DO NOT MODIFY): Previous fd37d6b13 hack skips waitForIt() for instantUntargetedShot so
		// Akula's SuperTorpedos does not clear an active force-attack order. In retail RA3 1.12, ModuleTag_SuperTorpedosUpdate
		// (WeaponFireSpecialAbilityUpdate) has BusyForDuration="1.0s" and ClipSize="2" / FiringDuration="1s", preserving/resuming
		// the unit's attack state across the ability's busy window rather than skipping BusyForDuration altogether.
		const char *akulaOld = GGC_LOGIC_ENV("GGC_RA3_AKULA_SUPERTORPEDO_OLD");
		const Bool instantUntargetedShot = !(akulaOld != nullptr && akulaOld[0] == '1') &&
			TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!m_atPos && m_target == INVALID_ID && !m_moving && !d->m_faceTarget &&
			d->m_unpackTime == 0 && d->m_packTime == 0 && d->m_beamDuration == 0 &&
			d->m_replaceWith.empty() && d->m_assemble.empty() && d->m_weapon != nullptr &&
			!RA3WeaponTemplate::of(d->m_weapon).isRA3ProjectileSelf();
		if (fsmOld())
		{
			if (m_moving && obj->getAI())
				RA3Orders::aiIdle(obj->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
		}
		else if (!instantUntargetedShot)
			waitForIt();
		m_moving = FALSE;
		// (R5.13) turning to face what it is aimed at first (at most 3 s); (2026-10-29, test4) not a building (the
		// superweapons: they cannot turn, they waited the 3 s; GGC_RA3_FACE_OLD=1: as before)
		const Bool faceOld = GGC_LOGIC_ENV("GGC_RA3_FACE_OLD") && GGC_LOGIC_ENV("GGC_RA3_FACE_OLD")[0] == '1';
		const Bool cannotTurn = !faceOld && (obj->isKindOf(KINDOF_IMMOBILE) || obj->isKindOf(KINDOF_STRUCTURE));
		// (6357A3: IGNORE_FACING_CHECK, the Shadows' members: at once)
		if (d->m_faceTarget && !cannotTurn && (m_atPos || m_target != INVALID_ID) && obj->getAI() && !(cc3Land && optBit(19)))
		{
			m_state = STATE_FACE;
			m_stateEnd = now + 3 * LOGICFRAMES_PER_SECOND;
			RA3Orders::aiFacePosition(obj->getAI(), RA3Orders::ORIGIN_ABILITY, &aim, CMD_FROM_AI);
		}
		else
		{
			obj->setModelConditionFlags(d->m_unpackConditions);
			obj->setModelConditionFlags(d->m_unpackingConditions);
			if (specialWeaponMcOn() && d->m_specialWeaponConditions.any())	// (rules 4, MC-1 L2: 76C3E0)
				obj->setModelConditionFlags(d->m_specialWeaponConditions);
			m_state = STATE_UNPACK;
			UnsignedInt unpackFrames = d->m_unpackTime;
			if ((d->m_beamDuration > 0 ? rauBeamAbilityOn() : rauProjReplaceOn()) && d->m_minimumUnpackTime > 0 && optBit(31))
			{
				const UnsignedInt elapsedSel = (m_powerSelectedFrame > 0 && now >= m_powerSelectedFrame) ? (now - m_powerSelectedFrame) : 0u;
				const UnsignedInt minLeft = d->m_minimumUnpackTime > elapsedSel ? (d->m_minimumUnpackTime - elapsedSel) : 0u;
				if (minLeft > unpackFrames)
					unpackFrames = minLeft;
			}
			m_stateEnd = now + unpackFrames;
			if (RA3TurretAI::ra3AbilityActiveOn() && unpackFrames > 0)
				RA3WeaponStatuses::set(obj, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING", TRUE);
			startUnpackBusy(now);	// (S-A1 v3, B4)
		}
	}
	if (m_state == STATE_FACE)
	{
		if (!aimPoint(aim))
		{
			finish();
			return UPDATE_SLEEP_FOREVER;
		}
		Real off = DETMATH_atan2f(aim.y - obj->getPosition()->y, aim.x - obj->getPosition()->x) - obj->getOrientation();
		while (off > PI)
			off -= 2 * PI;
		while (off < -PI)
			off += 2 * PI;
		// (IDA round 9, 9.3.2: 0x7EF080) done within 9 degrees (0.15707964), not 5
		const Real tolerance = abilityTimingOld() ? PI / 36 : 0.15707964f;
		if (fabsf(off) >= tolerance && now < m_stateEnd)
		{
			if (logAbility())
				fprintf(stderr, "[ra3ability] frame %u %s: turning, %.1f degrees to go\n", now, obj->getTemplate()->getName().str(),
					off * 180.0f / PI);
			return UPDATE_SLEEP_NONE;
		}
		if (logAbility())
			fprintf(stderr, "[ra3ability] frame %u %s: faces it (%.1f degrees off)\n", now, obj->getTemplate()->getName().str(),
				off * 180.0f / PI);
		// OpenCNC (rules 4, E47 11-24, T38G-13 = R38-17 F1; IDA R38-17, E1: 87 SA_AIFaceTargetState's enter 8014D0 and update
		// 7F4410 -> 7EF080 AI_rotateStep: within 0.15707964 of the aim 7E3170 sets the facing to it, then success; t38f, E3
		// indirect: 1021's facing 2.0752 -> 1.9435 (7.55 degrees) in its order's frame, still the next) within the tolerance the
		// facing set to the aim, at once or after turning; not when its time ran out (3 s). STAND-IN: in the module's own update
		// (that frame's phase 2; the original's enter chain in segment 1). GGC_RA3_ABILITY_FACE_SNAP_OLD=1: not (the residual kept)
		if (fabsf(off) < tolerance && faceSnapOn())
			obj->setOrientation(DETMATH_atan2f(aim.y - obj->getPosition()->y, aim.x - obj->getPosition()->x));
		if (fsmOld())
		{
			if (obj->getAI())
				RA3Orders::aiIdle(obj->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
		}
		else
			waitForIt();
		obj->setModelConditionFlags(d->m_unpackConditions);
		obj->setModelConditionFlags(d->m_unpackingConditions);
		if (specialWeaponMcOn() && d->m_specialWeaponConditions.any())	// (rules 4, MC-1 L2: 76C3E0)
			obj->setModelConditionFlags(d->m_specialWeaponConditions);
		m_state = STATE_UNPACK;
		UnsignedInt unpackFrames = d->m_unpackTime;
		if ((d->m_beamDuration > 0 ? rauBeamAbilityOn() : rauProjReplaceOn()) && d->m_minimumUnpackTime > 0 && optBit(31))
		{
			const UnsignedInt elapsedSel = (m_powerSelectedFrame > 0 && now >= m_powerSelectedFrame) ? (now - m_powerSelectedFrame) : 0u;
			const UnsignedInt minLeft = d->m_minimumUnpackTime > elapsedSel ? (d->m_minimumUnpackTime - elapsedSel) : 0u;
			if (minLeft > unpackFrames)
				unpackFrames = minLeft;
		}
		m_stateEnd = now + unpackFrames;
		if (RA3TurretAI::ra3AbilityActiveOn() && unpackFrames > 0)
			RA3WeaponStatuses::set(obj, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING", TRUE);
		startUnpackBusy(now);	// (S-A1 v3, B4)
	}
	if (m_state == STATE_UNPACK || m_state == STATE_PREPARE)
	{
		// OpenCNC (rules 4, E103 11-30, the ability leftovers package MC1-8; R42A-12: 76C540, E1) while its unit flies itself the
		// step stands still: its end one frame on (the original's count not taken down). GGC_RA3_THROWN_HOLD_OLD=1: not
		if (thrownHoldNow(obj, d))
		{
			m_stateEnd = (m_stateEnd > now ? m_stateEnd : now) + 1;
			return UPDATE_SLEEP_NONE;
		}
		if (now < m_stateEnd)
			return UPDATE_SLEEP_NONE;
		obj->clearModelConditionFlags(d->m_unpackingConditions);
		if (m_state == STATE_UNPACK && d->m_prepTime > 0)
		{
			m_state = STATE_PREPARE;
			m_stateEnd = now + d->m_prepTime;
			if (RA3TurretAI::ra3AbilityActiveOn())
			{
				RA3WeaponStatuses::set(obj, "USING_ABILITY", TRUE);
				RA3WeaponStatuses::set(obj, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING", TRUE);
			}
			return UPDATE_SLEEP_NONE;
		}
		if (RA3TurretAI::ra3AbilityActiveOn())
		{
			RA3WeaponStatuses::set(obj, "USING_ABILITY", TRUE);
			RA3WeaponStatuses::set(obj, "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING", TRUE);
		}
		// fire: at the target, the place, or where it stands; the power reloads from now
		Object *target = m_target != INVALID_ID ? TheGameLogic->findObjectByID(m_target) : nullptr;
		if (m_target != INVALID_ID && (!target || target->isEffectivelyDead()))
		{
			finish();
			return UPDATE_SLEEP_FOREVER;
		}
		// OpenCNC (rules 4, E238 12-12, L5b PACK_REFUND_TRIGGER: R50-24, 7DB8D0 step 1, E2) a ReplaceSelf's queue given back now, before the
		// room test (room or not). GGC_RA3_PACK_REFUND_TRIGGER_OLD=1: at the swap (replaceSelf), as before
		if (!d->m_replaceWith.empty() && packRefundTriggerOn())
			if (RA3ConstructionQueue *cq = RA3ConstructionQueue::of(obj))
			{
				if (logAbility())
					fprintf(stderr, "[ra3ability] frame %u %s: its queue given back at its trigger (PACK_REFUND_TRIGGER)\n", now,
						obj->getTemplate()->getName().str());
				cq->cancelAll();
			}
		// (R6.4) about to become a building: only where it may stand (else nothing happens)
		// (rules 4, E218 12-08, 10'-c: replaceNeedsRoom, GGC_RA3_REPLACE_STRUCT_GATE_OLD) a STRUCTURE replacement (=1: CHECK_BUILD_ASSISTANT)
		const Bool rauSelfProj = rauProjReplaceOn() && d->m_weapon != nullptr && RA3WeaponTemplate::of(d->m_weapon).isRA3ProjectileSelf();
		if (!d->m_replaceWith.empty() && !rauSelfProj && replaceNeedsRoom(d) &&
		    !canReplaceHere())
		{
			if (logAbility())
				fprintf(stderr, "[ra3ability] frame %u %s: no room for %s here\n", now, obj->getTemplate()->getName().str(),
					d->m_replaceWith.front().str());
			if (m_atPos)
			{
				m_failFrame = now;	// (e19_exp) lastFailedAt
				m_failPos = m_targetPos;
				m_failWhy = 0;
			}
			// OpenCNC (rules 4, E218 12-08, 10'-c REPLACE_STRUCT_GATE; R47B-1: 7DB8D0 with no room does nothing: no 6EB220, no +0xC9,
			// E1 + E2; the original's bug B-R1, kept) no announcer; the ability ends (STAND-IN: 773A60's way on, E0), its unit busy as the
			// trigger's step 3 left it (REPLACE_TRIGGER_BUSY; no stage, no UNPACKING). lastFailedAt (above) stays: our computer's own
			// stand-in (e19_exp: the place kept off 60 s; without it a Sputnik tried one place 248 times), no state of the original's.
			// GGC_RA3_REPLACE_STRUCT_GATE_OLD=1: the announcer, as before (below)
			if (replaceStructGateOn())
			{
				if (logAbility())
					fprintf(stderr, "[ra3ability] frame %u %s: nothing (the original's: no announcer)\n", now,
						obj->getTemplate()->getName().str());
				// OpenCNC (rules 4, E239 12-12, group 2 no. 12 REPLACE_NOROOM_UNPACK: R50-10 = R50B-16, E2: 7DB8D0 puts 162 UNPACKING on
				// its unit at 7DB903, before the room test, room or not) on now. GGC_RA3_REPLACE_NOROOM_UNPACK_OLD=1: not, as before
				const Bool ra3Unpack162 = replaceNoRoomUnpackOn();
				if (ra3Unpack162)
				{
					RA3WeaponStatuses::set(obj, "UNPACKING", TRUE);
					if (logAbility())
						fprintf(stderr, "[ra3ability] frame %u %s: UNPACKING on (its trigger, before the room test)\n", now,
							obj->getTemplate()->getName().str());
				}
				// OpenCNC (rules 4, E256 12-14, REPLACE_NOROOM_PACK: R51-23, E2 + E1) the ability on for its PackTime (STATE_NOROOM_PACK, its
				// unit kept in 96, UNPACKING as above), the busy time from the trigger as below; the announcer and the end then (above).
				// GGC_RA3_REPLACE_NOROOM_PACK_OLD=1: the end now, as before
				if (replaceNoRoomPackOn())
				{
					replaceTriggerBusy(obj, d, now, FALSE);
					m_state = STATE_NOROOM_PACK;
					m_stateEnd = now + d->m_packTime;
					if (logAbility())
						fprintf(stderr, "[ra3ability] frame %u %s: no room: its PackTime (%u frames) first (REPLACE_NOROOM_PACK)\n", now,
							obj->getTemplate()->getName().str(), (unsigned)d->m_packTime);
					return UPDATE_SLEEP_NONE;
				}
				finish();
				replaceTriggerBusy(obj, d, now, FALSE);
				// OpenCNC (rules 4, E239 12-12, group 2 no. 12 REPLACE_NOROOM_UNPACK: R50-10, E2) 784C90's clear of 162 at the end (ours:
				// this update, STAND-IN). Its 6EB220 there (+0xC9 == 0, its 2nd argument 0, +0x9D 0) is the announcer, not a reload (6EB220's
				// machine code: TheEva [CDB744], event 0x17, the local player's): with what our no-room end compares to E0, not played here
				if (ra3Unpack162)
				{
					RA3WeaponStatuses::set(obj, "UNPACKING", FALSE);
					if (logAbility())
						fprintf(stderr, "[ra3ability] frame %u %s: UNPACKING off at the end (no room)\n", now, obj->getTemplate()->getName().str());
				}
				return UPDATE_SLEEP_FOREVER;
			}
			// (R6.10 (3)) the announcer: not here (its EvaEventArray: the nanocores, the MCVs)
			if (TheEva)
				RA3Eva::get()->playRA3Of(obj->getTemplate(), "placementFailed", obj->getControllingPlayer());
			finish();
			return UPDATE_SLEEP_FOREVER;
		}
		// (R6.4 (3)) about to put a building up: only where it may stand
		// OpenCNC (rules 4, E256 12-14, ASSEMBLE_PLACE_OPTS: E239-D4 / D8, R51E-63 / -66, E2 + E1) under ASSEMBLE_BUSY's way no room (off the
		// map now) is not the end here: nothing built below, no announcer (ra3AssembleNoRoom). GGC_RA3_ASSEMBLE_PLACE_OPTS_OLD=1: as before
		const Bool ra3AssembleGoesOn = assemblePlaceOptsOn() && assembleBusyOn();
		const Bool ra3AssembleNoRoom = ra3AssembleGoesOn && !d->m_assemble.empty() && !canAssembleThere();
		if (ra3AssembleNoRoom && logAbility())
			fprintf(stderr, "[ra3ability] frame %u %s: no room for %s there (off the map): nothing built, no announcer, on\n", now,
				obj->getTemplate()->getName().str(), d->m_assemble.front().str());
		if (!d->m_assemble.empty() && !ra3AssembleGoesOn && !canAssembleThere())
		{
			if (logAbility())
				fprintf(stderr, "[ra3ability] frame %u %s: no room for %s there\n", now, obj->getTemplate()->getName().str(),
					d->m_assemble.front().str());
			// (R6.10 (3)) the announcer: not there (the building's)
			if (TheEva)
				if (const ThingTemplate *b = TheThingFactory->findTemplate(d->m_assemble.front()))
					RA3Eva::get()->playRA3Of(b, "placementFailed", obj->getControllingPlayer());
			finish();
			return UPDATE_SLEEP_FOREVER;
		}
		// OpenCNC (rules 4, SM-17; IDA R34-14, E2: the trigger 7BBFD0 tests Options bit 9, LOSE_STEALTH_ON_TRIGGER: the spy's
		// bribe) its disguise off as it triggers (its SpecialDisguiseUpdate's module, 753BB0(module, 0): RA3DisguiseUpdate::
		// ra3Undisguise), then 4F9A00(GameLogic+396, it, 0, 0, 1): its invisibility looked at anew.
		// GGC_RA3_ABILITY_RANGEBITS_OLD=1: not
		if (rangeBitsOn() && optBit(9))
			if (RA3SpecialDisguiseUpdate *disguise = RA3SpecialDisguiseUpdate::of(obj))
			{
				if (logAbility())
					fprintf(stderr, "[ra3ability] frame %u %s: its disguise off (LOSE_STEALTH_ON_TRIGGER)\n", now,
						obj->getTemplate()->getName().str());
				disguise->ra3Undisguise();
			}
		if (rangeBitsOn() && optBit(9))
			RA3InvisibilityManager::detect(obj, nullptr, 0);
		for (const AsciiString &st : d->m_triggerStatus)
			setStatus(obj, st, TRUE);
		if (!d->m_triggerStatusR4.empty() && trigStatusOn())	// (the BUSY package, B3)
			for (const AsciiString &st : d->m_triggerStatusR4)
				setStatus(obj, st, TRUE);
		// (the BUSY package, B1 / B2; the coordinator 11-18; I34's capstone reading, E2, STAND-IN till IDA R34-01 / R34-04)
		// from the trigger: BusyForDuration (WeaponFire's 7CBA60 -> 727930(obj, now + trunc(Busy x 15))): IGNORE_AI_COMMAND
		// on and the deadline on its AI (+0x468 kept the later); FreezeAfterTriggerDuration (7BBFD0 -> 7AE860(obj, 8,
		// now + whole seconds x 15): TEMPORARILY_BUSY, ours a deadline on its AI that keeps commands the same way)
		if (AIUpdateInterface *ai = obj->getAI())
		{
			if (busyOn() && d->m_busyTimeR4 > 0)
				RA3AIUpdateInterface::fromAI(ai)->ra3StartBusy(now + d->m_busyTimeR4);
			if (freezeOn() && d->m_freezeTime > 0)
				RA3AIUpdateInterface::fromAI(ai)->ra3StartFreeze(now + d->m_freezeTime);
		}
		// (the spy's bribe: those around it become its owner's)
		if (d->m_dominateRadius > 0.0f && obj->getControllingPlayer())
		{
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_dominateRadius, FROM_CENTER_2D);
			MemoryPoolObjectHolder hold(iter);
			std::vector<Object *> taken;
			for (Object *o = iter->first(); o; o = iter->next())
				if (o != obj && !o->isEffectivelyDead() && d->m_dominateFilter.matches(o, obj))
					taken.push_back(o);
			for (Object *o : taken)
			{
				o->setTeam(obj->getControllingPlayer()->getDefaultTeam());
				if (AIUpdateInterface *ai = o->getAI())
					RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
				if (d->m_dominatedFX)
					SageFXList::doFXObj(d->m_dominatedFX, o);
			}
		}
		++s_ownCalls;	// (S-A2, K) to the chained power's end
		// (R5.13) a weapon whose projectile is the object itself (ProjectileSelf: the Sickle's leap): it flies there
		RA3BezierProjectileUpdate *self = d->m_weapon && RA3WeaponTemplate::of(d->m_weapon).isRA3ProjectileSelf() ? RA3BezierProjectileUpdate::of(obj) : nullptr;
		if (d->m_beamDuration > 0)
		{
			if (target)
				m_targetPos = *target->getPosition();
			else if (aimPoint(aim))
				m_targetPos = aim;
			if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, d->m_specialPowerTemplate))
				spm->markSpecialPowerTriggered(&m_targetPos);
			if (d->m_triggerSound.isNotEmpty() && TheAudio)
			{
				AudioEventRTS ev(d->m_triggerSound);
				ev.setObjectID(obj->getID());
				TheAudio->addAudioEvent(&ev);
			}
			--s_ownCalls;
			m_state = STATE_BEAM;
			m_beamStart = now;
			m_stateEnd = now + d->m_beamDuration;
			m_beamNextFire = now;
		}
		else
		{
		if (self)
		{
			if (d->m_projectileReplaceOCL != nullptr && !rauProjReplaceOn())
				RA3ObjectCreationList::create(d->m_projectileReplaceOCL, obj, nullptr);
			aimPoint(aim);
			noTargetScatter(aim, target, m_atPos, d->m_weapon);	// (S-A2, B6)
			self->launch(d->m_weapon, target, aim);
		}
		else if (d->m_weapon)
		{
			// (at a unit: whatever the weapon's own range, measured here in 2D; the burst drone hovers at 130, its
			// weapon reaches 80)
			// (2026-10-29, the user's issue) from the bones of the game's weapon slot the ability names (WeaponSlotID,
			// WeaponSlotType: the carrier's EMP missile from slot 2's RunwayTakeOff, not the drones' slot 1 of the engine
			// PRIMARY), while it fires (RA3DrawableExtension::firingSlot). GGC_RA3_ABILITY_SLOT_OLD=1: the engine PRIMARY's, as before
			const Bool slotOld = GGC_LOGIC_ENV("GGC_RA3_ABILITY_SLOT_OLD") && GGC_LOGIC_ENV("GGC_RA3_ABILITY_SLOT_OLD")[0] == '1';
			Int *firing = RA3DrawableExtension::firingSlot();
			if (d->m_weaponSlotId >= 0 && !slotOld)
			{
				firing[0] = d->m_weaponSlotId;
				firing[1] = d->m_weaponSlotOrdering;
				firing[2] = (Int)obj->getID();
			}
			// OpenCNC (rules 4, E222 12-12, the 10' leftovers 10'-b R50-28 (1): 7CBA60 WeaponFireSpecialAbilityUpdate calls 747810 before its
			// shot, each time, E2) its temporary weapon chooses its contact point at its victim (WeaponStore::RA3AbilityWeaponScope)
			const RA3WeaponTemplateStore::RA3AbilityWeaponScope ra3AbilityWeapon;
			if (target)
				TheRA3WeaponStore->createAndForceFireTempWeapon(d->m_weapon, obj, target);
			else
			{
				aimPoint(aim);
				noTargetScatter(aim, target, m_atPos, d->m_weapon);	// (S-A2, B6)
				TheWeaponStore->createAndFireTempWeapon(d->m_weapon, obj, &aim);
			}
			firing[0] = -1;
		}
		aimPoint(aim);
		if (logAbility())
			fprintf(stderr, "[ra3ability] frame %u %s: triggered%s\n", now, obj->getTemplate()->getName().str(), d->m_weapon ? ", fired" : "");
		if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, d->m_specialPowerTemplate))
			spm->markSpecialPowerTriggered(&aim, !d->m_rechargeOnExit);
		if (d->m_triggerSound.isNotEmpty() && TheAudio)
		{
			AudioEventRTS ev(d->m_triggerSound);
			ev.setObjectID(obj->getID());
			TheAudio->addAudioEvent(&ev);
		}
		// (multi-game 1.3.10) the power it chains to (ChainedButton), at the same target
		if (d->m_chainedPower)
			if (RA3SpecialPowerModule *next = RA3ObjectExtension::specialPowerModule(obj, d->m_chainedPower))
			{
				if (target)
					next->doSpecialPowerAtObject(target, 0);
				else if (m_atPos)
					next->doSpecialPowerAtLocation(&aim, INVALID_ANGLE, 0);
				else
					next->doSpecialPower(0);
			}
		for (const RA3SpecialAbilityUpdateModuleData::Activated &a : d->m_activated)
			if (RA3SpecialPowerModule *next = RA3ObjectExtension::specialPowerModule(obj, a.power))
			{
				if (a.at == 0)
					next->doSpecialPowerAtLocation(obj->getPosition(), INVALID_ANGLE, 0);
				else if (a.at == 1)
					next->doSpecialPowerAtLocation(&aim, INVALID_ANGLE, 0);
				else if (target)
					next->doSpecialPowerAtObject(target, 0);
			}
		onTriggered( target, aim );
		--s_ownCalls;	// (S-A2, K)
		// (multi-game 1.3.17a) a teleport: there now
		if (d->m_teleport)
			teleportTo(aim);
		// (multi-game 1.3.10b) the gliders: up (its upgraded locomotor set: the flying one), or down (to the ground, then its
		// own set again: STATE_LAND)
		if (d->m_switchLocomotors == RA3SpecialAbilityUpdateModuleData::SWITCH_FLY)
		{
			if (AIUpdateInterface *ai = obj->getAI())
				ai->setLocomotorUpgrade(TRUE);
		}
		else if (d->m_switchLocomotors == RA3SpecialAbilityUpdateModuleData::SWITCH_LAND && cc3GlideLandOn())
		{
			// (631CA4) its own locomotors at once, wherever it is by now: they put it on the ground. Awake for that (ours)
			if (AIUpdateInterface *ai = obj->getAI())
			{
				ai->setLocomotorUpgrade(FALSE);
				ai->wakeAIUpNow();
			}
			RA3WeaponStatuses::set(obj, "MOVING_TO_DISMOUNT", FALSE);
			if (logAbility())
				fprintf(stderr, "[ra3ability] frame %u %s: lands at %.1f %.1f, %.1f above the ground\n", now, obj->getTemplate()->getName().str(),
					obj->getPosition()->x, obj->getPosition()->y, obj->getHeightAboveTerrain());
		}
		else if (d->m_switchLocomotors == RA3SpecialAbilityUpdateModuleData::SWITCH_LAND)
		{
			if (AIUpdateInterface *ai = obj->getAI())
			{
				if (RA3Locomotor *ra3Loco = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor())
					ra3Loco->setPreferredHeight(0.0f);
				else if (Locomotor *loco = ai->getCurLocomotor())
					loco->setPreferredHeight(0.0f);
			}
			m_state = STATE_LAND;
			m_stateEnd = now + LAND_PATIENCE;
			return UPDATE_SLEEP_NONE;
		}
		// (R6.4 (3)) the building it puts up: there under construction, it busy till it is finished
		if (!d->m_assemble.empty())
		{
			// OpenCNC (rules 4, E239 12-12, the third cycle's group 2 no. 12 ASSEMBLE_BUSY: E218-ASM's engineer half; t50e W-b = R50T-12, E3:
			// 1215 at 18541 put the bunker up, TEMPORARILY_BUSY to 18691 (+150), its moves at 18566 / 18571 / 18576 kept, the last one given
			// at 18691 by 7DA0D9; 7C6690 7C681E-7C690B, E2: frames = trunc(trunc(NewObjectAssemblyTime) x 15 x [CD8CE4]+0x1BC), 7AE860(8,
			// now + frames) only with BusyDuringAssembly, 734FC0(ModelConditionsOnAssembly, frames) whatever, then 7BBFD0, whose 773E10 ends
			// the ability in this frame) the building put up (as before: UNDER_CONSTRUCTION for AssemblyTime, ASSEMBLE_FULLHP), its unit
			// frozen till now + AssemblyTime (ra3StartFreeze: no disabled bit, commands kept; its goal claimed where it stands), the condition
			// timed, the ability over now: finish's idle and giveCommandBack's command go into the slot (frozen), given at the deadline.
			// STAND-INs: AssemblyTime our ms rounded up (the data's 10 s: 150, as the original's), the global taken as 1; the frozen time not
			// saved (ra3StartFreeze's). BUILD_VARIATION_ONE (the data's condition) is no name of ours: nothing set, as before.
			// GGC_RA3_ASSEMBLE_BUSY_OLD=1: STATE_ASSEMBLE, HELD till finished (below)
			// (E256 12-14, R51-81 = R51E-67: the global is 1 in an ordinary game, E2 + E3) "the global taken as 1" is the original's: no longer a
			// STAND-IN (the comment only)
			if (assembleBusyOn())
			{
				// OpenCNC (rules 4, E256 12-14, ASSEMBLE_PLACE_OPTS: 7C6690's loop makes nothing, the rest after it all the same, E2) no room:
				// no building; its unit TEMPORARILY_BUSY, the condition timed, the end, as with one
				if (ra3AssembleNoRoom)
				{
					const UnsignedInt frames = d->m_assemblyTime;
					if (d->m_busyDuringAssembly && frames > 0)
						if (AIUpdateInterface *ai = obj->getAI())
							RA3AIUpdateInterface::fromAI(ai)->ra3StartFreeze(now + frames);
					const Int cond = d->m_assemblyCondition.isEmpty() ? -1 : ModelConditionFlags::getSingleBitFromName(d->m_assemblyCondition.str());
					if (cond >= 0 && frames > 0)
						RA3WeaponStatuses::setTimedCondition(obj, cond, now + frames);
					if (logAbility())
						fprintf(stderr, "[ra3ability] frame %u %s: nothing put up (no room); the ability over, its unit %s till %u\n", now,
							obj->getTemplate()->getName().str(), d->m_busyDuringAssembly && frames > 0 ? "TEMPORARILY_BUSY (frozen)" : "free",
							now + frames);
					finish();
					giveCommandBack();
					return UPDATE_SLEEP_FOREVER;
				}
				Object *built = assemble();
				if (!built)
				{
					finish();
					return UPDATE_SLEEP_FOREVER;
				}
				const UnsignedInt frames = d->m_assemblyTime;
				if (d->m_busyDuringAssembly && frames > 0)
					if (AIUpdateInterface *ai = obj->getAI())
						RA3AIUpdateInterface::fromAI(ai)->ra3StartFreeze(now + frames);
				const Int cond = d->m_assemblyCondition.isEmpty() ? -1 : ModelConditionFlags::getSingleBitFromName(d->m_assemblyCondition.str());
				if (cond >= 0 && frames > 0)
					RA3WeaponStatuses::setTimedCondition(obj, cond, now + frames);
				if (logAbility())
					fprintf(stderr, "[ra3ability] frame %u %s: %s (id %u) put up; the ability over, its unit %s till %u\n", now,
						obj->getTemplate()->getName().str(), d->m_assemble.front().str(), (unsigned)built->getID(),
						d->m_busyDuringAssembly && frames > 0 ? "TEMPORARILY_BUSY (frozen)" : "free", now + frames);
				finish();
				giveCommandBack();
				return UPDATE_SLEEP_FOREVER;
			}
			Object *b = assemble();
			if (!b)
			{
				finish();
				return UPDATE_SLEEP_FOREVER;
			}
			m_assembled = b->getID();
			m_state = STATE_ASSEMBLE;
			const Int bit = d->m_assemblyCondition.isEmpty() ? -1 : ModelConditionFlags::getSingleBitFromName(d->m_assemblyCondition.str());
			if (bit >= 0)
				obj->setModelConditionState((ModelConditionFlagType)bit);
			if (d->m_busyDuringAssembly)
			{
				if (obj->getAI())
					RA3Orders::aiIdle(obj->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
				obj->setDisabled(DISABLED_HELD);
				m_heldForReplace = TRUE;
			}
			return UPDATE_SLEEP_NONE;
		}
		// (2026-10-30, test5) the object it becomes: there as it triggers, not after its PackTime (the original's
		// nanocores: the power plant's core reached its place at f194-197 and was the building at f199-200, which then
		// finished its 10 s unpacking at f350; the barracks' likewise within a few frames). The transition is the new
		// object's own (the building's unpacking, the MCV's UNPACKING fold-up for NewObjectUnpackTime).
		// GGC_RA3_REPLACE_PACK_OLD=1: it packs for its PackTime first, as before
		const Bool replacePackOld = GGC_LOGIC_ENV("GGC_RA3_REPLACE_PACK_OLD") && GGC_LOGIC_ENV("GGC_RA3_REPLACE_PACK_OLD")[0] == '1';
		if (self && !d->m_replaceWith.empty())
		{
			// Uprising ProjectileReplaceSelfSpecialAbility (0x769900): wait in STATE_PACK while airborne (thrownHoldNow),
			// then replace immediately upon landing.
			m_state = STATE_PACK;
			m_stateEnd = now;
			obj->setModelConditionFlags(d->m_packingConditions);
			if (!abilityTimingOld())
				obj->clearModelConditionFlags(d->m_unpackConditions);
			return UPDATE_SLEEP_NONE;
		}
		if (!d->m_replaceWith.empty() && !replacePackOld)
		{
			// OpenCNC (rules 4, E147 12-04, RP11 (a); R46T-1: 7D9670 with +0xC9 set from the trigger on, E2; t46c E3: 977 triggered f144,
			// slid f145-f150, turned f151-f154, the power plant f155) not now: its stage from its next update (ra3ReplaceStage); its
			// unit stays waiting (96 / busy: no walk). STAND-IN: a command calls it off meanwhile (callOff's rules). GGC_RA3_REPLACE_SLIDE_OLD=1:
			// now, as before
			if (replaceSlideOn())
			{
				m_state = STATE_REPLACE_STAGE;
				m_stageTurning = FALSE;
				// OpenCNC (rules 4, E218 12-08, 10'-c REPLACE_TRIGGER_BUSY; 7DB8D0 steps 1 / 3, E1) UNPACKING and the busy time on its
				// unit: a command meanwhile kept (the MCVs' stage goes on). GGC_RA3_REPLACE_TRIGGER_BUSY_OLD=1: none
				replaceTriggerBusy(obj, d, now, TRUE);
				if (logAbility())
					fprintf(stderr, "[ra3ability] frame %u %s: triggered; its stage from the next frame (at %.4f %.4f facing %.4f)\n", now,
						obj->getTemplate()->getName().str(), obj->getPosition()->x, obj->getPosition()->y, obj->getOrientation());
				return UPDATE_SLEEP_NONE;
			}
			finish();
			replaceSelf();
			return UPDATE_SLEEP_FOREVER;
		}
		m_state = STATE_PACK;
		startPack(now);	// (the BUSY package: its length)
		obj->setModelConditionFlags(d->m_packingConditions);
		// (IDA round 9, 9.3.5: 0x785840) ModelConditionsOnUnpack off as it starts packing up (the Proton Collider's USER_6)
		if (!abilityTimingOld())
			obj->clearModelConditionFlags(d->m_unpackConditions);
		// (R6.4) held in place while it packs to become the building
		if (!d->m_replaceWith.empty() && (d->m_replaceOptions & RA3SpecialAbilityUpdateModuleData::REPLACE_DISABLE_DURING_REPLACE))
		{
			if (obj->getAI())
				RA3Orders::aiIdle(obj->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
			obj->setDisabled(DISABLED_HELD);
			m_heldForReplace = TRUE;
		}
		} // end non-beam trigger
	}
	if (m_state == STATE_BEAM)
	{
		if (thrownHoldNow(obj, d))
		{
			m_stateEnd = (m_stateEnd > now ? m_stateEnd : now) + 1;
			return UPDATE_SLEEP_NONE;
		}
		if (now >= m_stateEnd)
		{
			m_state = STATE_PACK;
			startPack(now);
			obj->setModelConditionFlags(d->m_packingConditions);
			if (!abilityTimingOld())
				obj->clearModelConditionFlags(d->m_unpackConditions);
		}
		else
		{
			Object *target = m_target != INVALID_ID ? TheGameLogic->findObjectByID(m_target) : nullptr;
			if (m_target != INVALID_ID && (!target || target->isEffectivelyDead()) && d->m_beamDissipateOnDead)
			{
				m_state = STATE_PACK;
				startPack(now);
				obj->setModelConditionFlags(d->m_packingConditions);
				if (!abilityTimingOld())
					obj->clearModelConditionFlags(d->m_unpackConditions);
				return UPDATE_SLEEP_NONE;
			}
			if (target && !target->isEffectivelyDead())
				m_targetPos = *target->getPosition();
			else if (m_atPos)
				aimPoint(m_targetPos);
			const Coord3D *pos = obj->getPosition();
			const Real dx = m_targetPos.x - pos->x, dy = m_targetPos.y - pos->y, dz = m_targetPos.z - pos->z;
			const Real len2D = sqrtf(dx * dx + dy * dy);
			const Real len3D = sqrtf(dx * dx + dy * dy + dz * dz);
			const Real ux = len2D > 1e-4f ? dx / len2D : DETMATH_cosf(obj->getOrientation());
			const Real uy = len2D > 1e-4f ? dy / len2D : DETMATH_sinf(obj->getOrientation());
			const Real fx = len3D > 1e-4f ? dx / len3D : ux;
			const Real fy = len3D > 1e-4f ? dy / len3D : uy;
			const Real fz = len3D > 1e-4f ? dz / len3D : 0.0f;
			// RAU 1.0 E2 (0x007BA440): right = normalize((fy, -fx, 0)), left = -right; BeamOptions (+280):
			// 0x01 SWEEP_LEFT_TO_RIGHT (+right -> -right), 0x02 SWEEP_RIGHT_TO_LEFT (-right -> +right),
			// 0x04 SWEEP_CRISSCROSS (alternating -right->+right and +right->-right), 0x08 DIAGONAL_SWEEPING (-fwd -> +fwd),
			// 0x10 FIRES_MULTIPLE_LASERS (all LaserStates active & each endpoint fires WeaponTemplate in 0x007BA320).
			const Real rx = uy, ry = -ux;
			const Real span = (Real)std::max<UnsignedInt>(1u, d->m_beamDuration);
			const Real frac = std::min(1.0f, std::max(0.0f, (Real)(now - m_beamStart) / span));
			const Real s = 2.0f * frac - 1.0f;
			const Real halfSweep = d->m_beamSweepDistance * 0.5f;
			const Bool beamNew = rauBeamAbilityOn();
			const Bool multi = beamNew
				? ((d->m_beamOptions & 0x10u) != 0 && !d->m_beamLaserIds.empty())
				: ((d->m_beamOptions & 4u) != 0 && !d->m_beamLaserIds.empty());
			const size_t beamCount = beamNew
				? (multi ? d->m_beamLaserIds.size() : 1u)
				: (!d->m_beamLaserIds.empty() ? d->m_beamLaserIds.size() : 1u);
			const Bool fireNow = d->m_weapon != nullptr && now >= m_beamNextFire;
			if (fireNow)
				m_beamNextFire = now + std::max<UnsignedInt>(1u, d->m_beamDamageInterval);
			Drawable *draw = obj->getDrawable();
			for (size_t k = 0; k < beamCount; ++k)
			{
				Coord3D pt = m_targetPos;
				if (beamNew)
				{
					if (halfSweep > 0.0f)
					{
						Real rightSign = 0.0f;
						if ((d->m_beamOptions & 2u) != 0)
							rightSign = s; // -right -> +right
						else if ((d->m_beamOptions & 1u) != 0)
							rightSign = -s; // +right -> -right
						else if ((d->m_beamOptions & 4u) != 0)
							rightSign = ((k & 1u) == 0) ? s : -s; // crisscross
						pt.x += rx * (rightSign * halfSweep);
						pt.y += ry * (rightSign * halfSweep);
						if ((d->m_beamOptions & 8u) != 0)
						{
							pt.x += fx * (s * halfSweep);
							pt.y += fy * (s * halfSweep);
							pt.z += fz * (s * halfSweep);
						}
					}
				}
				else
				{
					const Real px = -uy, py = ux;
					const Real dirSign = ((d->m_beamOptions & 1u) != 0 && (k & 1u) != 0) ? -1.0f : 1.0f;
					const Real lat = s * halfSweep * dirSign;
					const Real lon = (d->m_beamOptions & 2u) != 0 ? s * halfSweep : 0.0f;
					pt.x += px * lat + ux * lon;
					pt.y += py * lat + uy * lon;
				}
				if (TheTerrainLogic)
				{
					Real sea = 0.0f;
					Real gz = TheTerrainLogic->getGroundHeight(pt.x, pt.y);
					if (TheTerrainLogic->isUnderwater(pt.x, pt.y, &sea) && sea > gz)
						gz = sea;
					if (pt.z < gz)
						pt.z = gz;
				}
				if (draw && k < d->m_beamLaserIds.size())
				{
					const Int lid = d->m_beamLaserIds[k];
					for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
						if (LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
							li->activateLaser(lid, PRIMARY_WEAPON, INVALID_ID, pt, 2, 0.0f);
				}
				if (fireNow && (multi || k == 0))
				{
					const RA3WeaponTemplateStore::RA3AbilityWeaponScope ra3AbilityWeapon;
					TheWeaponStore->createAndFireTempWeapon(d->m_weapon, obj, &pt);
					if (obj->isEffectivelyDead())
						return UPDATE_SLEEP_FOREVER;
				}
			}
			return UPDATE_SLEEP_NONE;
		}
	}
	if (m_state == STATE_LAND)
	{
		// (multi-game 1.3.10b) on the ground (or after LAND_PATIENCE): its own locomotor set again; then it packs (its
		// ExitClearStatus off)
		if (obj->getHeightAboveTerrain() > LANDED_HEIGHT && now < m_stateEnd)
			return UPDATE_SLEEP_NONE;
		if (AIUpdateInterface *ai = obj->getAI())
			ai->setLocomotorUpgrade(FALSE);
		if (logAbility())
			fprintf(stderr, "[ra3ability] frame %u %s: landed at %.1f %.1f (%.1f above the ground)\n", now, obj->getTemplate()->getName().str(),
				obj->getPosition()->x, obj->getPosition()->y, obj->getHeightAboveTerrain());
		m_state = STATE_PACK;
		startPack(now);	// (the BUSY package: its length)
		obj->setModelConditionFlags(d->m_packingConditions);
	}
	if (m_state == STATE_ASSEMBLE)
	{
		// (till the building is finished, or gone)
		const Object *b = TheGameLogic->findObjectByID(m_assembled);
		if (b && !b->isEffectivelyDead() && b->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			return UPDATE_SLEEP_NONE;
		if (logAbility())
			fprintf(stderr, "[ra3ability] frame %u %s: %s %s\n", now, obj->getTemplate()->getName().str(), d->m_assemble.front().str(),
				b && !b->isEffectivelyDead() ? "finished" : "gone");
		finish();
		giveCommandBack();
		return UPDATE_SLEEP_FOREVER;
	}
	if (m_state == STATE_PACK)
	{
		// OpenCNC (rules 4, E103 11-30, MC1-8; R42A-12: 76C540 / 758550, E1) the same for its pack: the Sickle's leap (PackTime 0)
		// ends after it has landed (RA3SelfProjectileUpdate::land clears THROWN_PROJECTILE), SPECIAL_WEAPON_ONE on through the
		// flight, the command given back then. GGC_RA3_THROWN_HOLD_OLD=1: at the trigger, as before
		if (thrownHoldNow(obj, d))
		{
			m_stateEnd = (m_stateEnd > now ? m_stateEnd : now) + 1;
			return UPDATE_SLEEP_NONE;
		}
		if (now < m_stateEnd)
			return UPDATE_SLEEP_NONE;
		if (packHeld())
			return UPDATE_SLEEP_NONE;
		if (d->m_rechargeOnExit)
			if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, d->m_specialPowerTemplate))
				spm->startPowerRecharge();
		const Bool replace = !d->m_replaceWith.empty();
		finish();
		if (replace)
			replaceSelf();
		else
			giveCommandBack();
	}
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
/// (73F6E0 -> 71B6C0: command 85, the root state 96)
void RA3SpecialAbilityUpdate::waitForIt()
{
	if (AIUpdateInterface *ai = getObject()->getAI())
	{
		// (rules 4, F7: IDA round 22 B 22.4.3) in state 96 when the unit's machine has it native (order96: the power, the
		// target; GGC_RA3_SPECIALPOWER96_OLD=1: none), else busy (S3-3)
		const RA3SpecialPowerTemplate *power = getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate;
		if (power == nullptr || !RA3Orders::aiDoSpecialPower(ai, RA3Orders::ORIGIN_ABILITY, power->getID(),
			TheGameLogic->findObjectByID(m_target), CMD_FROM_AI))
			RA3Orders::aiBusy(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
		m_madeBusy = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::callOff()
{
	// OpenCNC (rules 4, F-13; R37-13, E1: 7EEA40 -> 773E10(0, 1) asks nothing but isActive) a power its unit may not use now:
	// aborted whatever MUST_FINISH / BUSY_DURING_*. GGC_RA3_SCRAMBLE96_OLD=1: callOff's rules
	if (m_state != STATE_IDLE && scramble96On() && ra3PowerRefused())
		return ra3Abort(TRUE);
	// (S-A1 v3, B4; R34-03, E1+E2: BUSY_DURING_UNPACK / PACK are the busy time (727930) as the unpack / pack starts, its
	// commands kept, not a refusal here) with OPTPARSE the two no longer refuse
	if (m_state == STATE_IDLE || mustFinish() || (!optParseOn() && ((m_state == STATE_UNPACK && busyDuringUnpack()) ||
	    (m_state == STATE_PACK && busyDuringPack()))))
		return FALSE;
	// (it would become something, or puts something up, or is coming down: those go on)
	if (m_heldForReplace || m_state == STATE_ASSEMBLE || m_state == STATE_LAND)
		return FALSE;
	if (logAbility())
		fprintf(stderr, "[ra3ability] frame %u %s: called off by a command (state %d)\n", TheGameLogic->getFrame(),
			getObject()->getTemplate()->getName().str(), (int)m_state);
	m_madeBusy = FALSE;	// (the command has the AI now)
	finish();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (6FB480)
Bool RA3SpecialAbilityUpdate::ra3PowerRefused() const
{
	const RA3SpecialPowerTemplate *power = getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate;
	return power != nullptr && power->ra3ScrambleBlocks(getObject()) && !getObject()->isKindOf(KINDOF_AIRCRAFT);
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, F-13 = S-A5b; IDA R37-13, E1: 773E10(a = 0, b = 1), sb336.c 865-997) the abort: statuses 25 / 26 / 73 / 153 (ours
	sets 25 / 153 from the order and finish clears the four: GGC_RA3_ABILITY_ACTIVE_OLD), ClearObjectStatusOnExit (finish), only
	the abort's paralysis (909: cmd 45 for ParalyzeDurationWhen-
	Aborted), no give-back (940's RECONSTITUTE is in the done branch), not back to idle (918's cmd 5 / 0 likewise), the kept
	command AI+0x3D0 left. Ours: finish without its idle; its walk (the approach, not 96) stopped as the machine's 96 -> 0.
	STAND-IN: becoming a building, putting one up and coming down go on (ours only); the paralysis through no command */
//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::ra3Abort( Bool inMachine )
{
	if (m_state == STATE_IDLE || m_heldForReplace || m_state == STATE_ASSEMBLE || m_state == STATE_LAND)
		return FALSE;
	Object *obj = getObject();
	if (logAbility())
		fprintf(stderr, "[ra3ability] frame %u %s: aborted, its power refused now (scrambled / NO_SPECIAL_ABILITY; state %d)\n",
			TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (int)m_state);
	if (m_moving && !inMachine && obj->getAI() && !obj->isEffectivelyDead())
		RA3Orders::aiIdle(obj->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	m_madeBusy = FALSE;	// (in 96 its machine goes to 0 itself: 96's update finds it done)
	finish();
	const UnsignedInt busy = getRA3SpecialAbilityUpdateModuleData()->m_paralyzeAbortTime;
	if (busy > 0 && obj->getAI() != nullptr)
	{
		if (!inMachine)
			RA3AIUpdateInterface::fromAI(obj->getAI())->ra3BusyFor(busy);
		else
		{
			m_abortBusy = busy;
			TheGameLogic->friend_awakenUpdateModule(obj, this, TheGameLogic->getFrame());
		}
	}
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
				a->callOff();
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
			a->callOff();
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
			if (a->ra3Abort(FALSE))
				any = TRUE;
		}
	return any;
}

//-------------------------------------------------------------------------------------------------
/** (IDA round 13, 13.5: 773E10) done normally: with RECONSTITUTE_STORED_COMMAND (and no ParalyzeDurationWhenCompleted:
	the data sets none) the unit's command from before it, again (stored -> pending). Called off (its target gone, no room,
	given up, a new command) it is not */
void RA3SpecialAbilityUpdate::giveCommandBack()
{
	if (reconstitute())
		if (AIUpdateInterface *ai = getObject()->getAI())
		{
			// OpenCNC (rules 4, E47 11-24, GB-7 = T38G-2) 76D5D0 forgets the repeated-command memory (AI+0x4A4 = -1, +0x504 = 0;
			// R35-03 (2), E1) as it puts 976 back: here, no longer in finish. STAND-IN: 976 != -1 taken as always (773E10 tests
			// it); the give-back itself forgets again before its command (F-21a). GGC_RA3_FORGET_GIVEBACK_OLD=1: in finish, as before
			if (forgetGiveBackOn())
				RA3AIUpdateInterface::fromAI(ai)->ra3DupForgetB3();	// (rules 4 only: E11's review F)
			RA3AIUpdateInterface::fromAI(ai)->ra3RestoreStoredCommand();
			// (S-A4 = SM-08 (2); t33cE, E3: the Imperial Warrior's Bonzai, the Tsunami's armour: 7DA0D9 in the frame it is
			// done, segment 3) given back now when the gate lets it (before: at the next AI update, a frame later)
			// (rules 4, F-21b, the coordinator 11-23: STAND-IN, DEFERRED 234 / 236) not left to the AI update as a toggle's is:
			// ours ends in phase 2, after the unit's AI update (phase 0), so that would be the next frame, a frame later than the
			// original's (its instant abilities end in the order's segment 1 and give back in segment 3 of that frame, t33cE)
			if (RA3AIUpdateInterface::ra3GiveBackNowOn())
				RA3AIUpdateInterface::fromAI(ai)->ra3GiveStoredNow();
		}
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
void RA3SpecialAbilityUpdate::teleportTo( const Coord3D &aim )
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	Object *obj = getObject();
	const Coord3D from = *obj->getPosition();
	Coord3D to = aim;
	Real dx = to.x - from.x, dy = to.y - from.y;
	const Real dist = sqrtf(dx * dx + dy * dy);
	// (no farther than TeleportMaxDistance: that far along the way there)
	if (d->m_teleportMaxDistance > 0.0f && dist > d->m_teleportMaxDistance)
	{
		to.x = from.x + dx * d->m_teleportMaxDistance / dist;
		to.y = from.y + dy * d->m_teleportMaxDistance / dist;
	}
	const Real heading = dist > 1.0f ? DETMATH_atan2f(dy, dx) : obj->getOrientation();
	AIUpdateInterface *ai = obj->getAI();
	to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
	if (d->m_teleportHeight > 0.0f)
		to.z += d->m_teleportHeight;
	else if (ai != nullptr)
		RA3Pathfinder::get()->adjustExitPoint(obj, ai->getPathfindLocoProps(), &to);
	if (d->m_sourceWeapon)
		TheWeaponStore->createAndFireTempWeapon(d->m_sourceWeapon, obj, &from);
	obj->setPosition(&to);
	obj->setOrientation(heading);
	if (ai != nullptr)
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	// (a squad: its members there with it, each at its place)
	if (CC3HordeContain *horde = CC3HordeContain::of(obj))
		horde->membersTeleport(to, heading);
	if (d->m_destinationWeapon)
		TheWeaponStore->createAndFireTempWeapon(d->m_destinationWeapon, obj, &to);
	if (logAbility())
		fprintf(stderr, "[ra3ability] frame %u %s: teleported %.1f %.1f -> %.1f %.1f\n", TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), from.x, from.y, to.x, to.y);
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
		if (replaces && (m_heldForReplace || m_state == STATE_REPLACE_STAGE))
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
/** (the BUSY package) into STATE_PACK: as long as PackTime and the busy time, as before (BusyForDuration: truncated with B1,
	rounded up without; STAND-IN till IDA R34-02: whether the busy time keeps the ability on); the busy and frozen times
	themselves are its AI's (RA3AIUpdateInterface::ra3StartBusy / ra3StartFreeze, from the trigger) */
//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::startPack( UnsignedInt now )
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	// (S-A1 v3, B1; R34-02, E1+E2: 773E10 clears +0x94 at the end of PackTime alone, the busy time does not keep the ability
	// on) with B1 PackTime only; (B4) BUSY_DURING_PACK: the busy time for it as the pack starts
	if (busyOn())
	{
		m_stateEnd = now + d->m_packTime;
		if (optParseOn() && busyDuringPack() && d->m_packTime > 0)
			if (AIUpdateInterface *ai = getObject()->getAI())
				RA3AIUpdateInterface::fromAI(ai)->ra3StartBusy(now + d->m_packTime);
		return;
	}
	const UnsignedInt busyTime = d->m_busyTime;
	m_stateEnd = now + (d->m_packTime > busyTime ? d->m_packTime : busyTime);
}

//-------------------------------------------------------------------------------------------------
/** (S-A1 v3, B4; R34-03, E1+E2) BUSY_DURING_UNPACK: the busy time (727930: IGNORE_AI_COMMAND, its commands kept) for the
	unpack as it starts; with B1 on (the busy time's machinery) and OPTPARSE */
//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::startUnpackBusy( UnsignedInt now )
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	if (busyOn() && optParseOn() && busyDuringUnpack() && d->m_unpackTime > 0)
		if (AIUpdateInterface *ai = getObject()->getAI())
			RA3AIUpdateInterface::fromAI(ai)->ra3StartBusy(now + d->m_unpackTime);
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::setNamedStatus( Object *obj, const char *status, Bool on )
{
	setStatus(obj, AsciiString(status), on);
}

//-------------------------------------------------------------------------------------------------
/** Command & Conquer 3's option 0, CHECK_SPECIALPOWER_REQUIREMENTS_DURING_UPDATE (63556F-6355AE): each of its updates asks whether
	its power may still have that object (5E78BF, not whether it is ready); not: aborted (6358F5: +4C(0, 1)). Asked here until it
	triggers. (A place: 635642, not here.) GGC_CC3_MINDCONTROL_OLD=1: not asked, as before */
//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::cc3TargetRefused() const
{
	if (!optBit(0) || m_target == INVALID_ID  || (m_state != STATE_APPROACH && m_state != STATE_FACE && m_state != STATE_UNPACK && m_state != STATE_PREPARE)  ||
		!Sage::structuredGame(Sage::currentGame()))
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_CC3_MINDCONTROL_OLD");
	if (old != nullptr && old[0] == '1')
		return FALSE;
	const Object *target = TheGameLogic->findObjectByID(m_target);
	return target != nullptr && !RA3SpecialPowerModule::ra3TargetValid(getObject(),
		getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate, nullptr, target, nullptr);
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
/** (rules 4, SM-17; IDA R34-14, E2: 73FB70, its R = StartAbilityRange) in range of where it is aimed: a place, 2D, with
	Options bit 20 (USE_OBJECT_GEOMETRY_FOR_WITHIN_RANGE_CHECK: the MCVs', ore collectors' and nanocores' unpacking at
	StartAbilityRange 2) less its own radius first (Object+288: our bounding circle; at least 0), squared, at most R squared
	(an Allied MCV within its 43 + 2 of the place); an object (or none: its own place), the centres' 2D distance, as before.
	Not ported (STAND-IN; the stock data's 16 with bit 20 are all at a place): its first test (Object+0xBC bit 8), a horde
	with bit 18 (APPROACH_UNTIL_MEMBERS_IN_RANGE), an object's ways (the data's contact point 717190, KindOf 130's geometry
	against geometry 7189B0, bit 16's footprints, bit 20's nearest point of the target's geometry 988D40 less 20, bit 10's
	line of sight) */
//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::ra3InStartRange( const Coord3D &aim, Real range ) const
{
	const Object *obj = getObject();
	// OpenCNC (rules 4, E147 12-04, RP11 (c)-2) where it is after this frame's step (ra3PosAfterStep). GGC_RA3_ABILITY_RANGE_POSE_OLD=1:
	// where it was put last
	Coord3D at = *obj->getPosition();
	if (rangePoseOn())
		ra3PosAfterStep(obj, at);
	const Real dx = aim.x - at.x, dy = aim.y - at.y;
	Real distSqr = dx * dx + dy * dy;
	if (m_atPos && optBit(20))
	{
		const Real d = sqrtf(distSqr) - obj->getGeometryInfo().getBoundingCircleRadius();
		distSqr = d > 0.0f ? d * d : 0.0f;
	}
	return distSqr <= range * range;
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, SM-17; IDA R34-14, E1: 8107C0's 1 has C5932C {7FDC60 -> 83, 157}; r22 A item 7 and S-C1's goalMovedAway, E1 + E2)
	its target object (not an IMMOBILE one) has moved off its walk's goal: their 2D distance squared above 0.16 times the
	target's from it squared */
//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::ra3TargetMoved( const Coord3D &aim ) const
{
	if (m_atPos || m_target == INVALID_ID)
		return FALSE;
	const Object *t = TheGameLogic->findObjectByID(m_target);
	if (t == nullptr || t->isKindOf(KINDOF_IMMOBILE))
		return FALSE;
	const Coord3D *at = getObject()->getPosition();
	const Real mx = aim.x - m_walkGoal.x, my = aim.y - m_walkGoal.y, ox = aim.x - at->x, oy = aim.y - at->y;
	return mx * mx + my * my > 0.16f * (ox * ox + oy * oy);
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
	const Real range = ra3StartRange();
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
		if (ra3InStartRangeAt(at, aim, range))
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
/** (E208; 7F23F0 -> 7745E0 at a cell's place, 73FB70's test) ra3InStartRange's test from at: 2D, Options bit 20 at a place less its
	own radius */
//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::ra3InStartRangeAt( const Coord3D &at, const Coord3D &aim, Real range ) const
{
	const Real dx = aim.x - at.x, dy = aim.y - at.y;
	Real distSqr = dx * dx + dy * dy;
	if (m_atPos && optBit(20))
	{
		const Real d = sqrtf(distSqr) - getObject()->getGeometryInfo().getBoundingCircleRadius();
		distSqr = d > 0.0f ? d * d : 0.0f;
	}
	return distSqr <= range * range;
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
/** (602553, at a place) coming down: the distance in three dimensions (602689: 49689C). Else over the ground: a squad's with
	APPROACH_UNTIL_MEMBERS_IN_RANGE from its middle, any other's less its own radius (4F53BB) */
//-------------------------------------------------------------------------------------------------
Bool RA3SpecialAbilityUpdate::cc3LandInRange( const Coord3D &at, const Coord3D &aim, Real range ) const
{
	const Object *obj = getObject();
	const Real dx = at.x - aim.x, dy = at.y - aim.y, dz = at.z - aim.z;
	Real distSqr = dx * dx + dy * dy;
	if (cc3ComingDown(obj))
		distSqr += dz * dz;
	else if (!(CC3HordeContain::of(obj) != nullptr && optBit(18)))
	{
		const Real d = sqrtf(distSqr) - obj->getGeometryInfo().getBoundingCircleRadius();
		distSqr = d > 0.0f ? d * d : 0.0f;
	}
	return distSqr <= range * range;
}

//-------------------------------------------------------------------------------------------------
/** (6411DE) nearer than LandingRange (over the ground): it comes down. Then the ability's own update (6354C6): in range it goes on; not
	while its AI is at something; idle (635840: isIdle, not isMoving) it is sent to the place again (623740), but gives up when it stands
	where a path that does not reach the range ended (63584A), or after more than 2 seconds' frames of times to the same place (623753) */
//-------------------------------------------------------------------------------------------------
Int RA3SpecialAbilityUpdate::cc3LandApproach( Coord3D aim, Real range, UnsignedInt now )
{
	const Real landing = getRA3SpecialAbilityUpdateModuleData()->m_landingRange;
	Object *obj = getObject();
	const Coord3D at = *obj->getPosition();
	aim.z = TheTerrainLogic->getGroundHeight(aim.x, aim.y);
	const Real dx = at.x - aim.x, dy = at.y - aim.y;
	if (landing * landing > dx * dx + dy * dy && !cc3ComingDown(obj))
	{
		RA3WeaponStatuses::set(obj, "MOVING_TO_DISMOUNT", TRUE);
		if (logAbility())
			fprintf(stderr, "[ra3ability] frame %u %s: comes down, %.1f from its place\n", now, obj->getTemplate()->getName().str(),
				sqrtf(dx * dx + dy * dy));
	}
	if (cc3LandInRange(at, aim, range))
		return CC3_LAND_THERE;
	AIUpdateInterface *ai = obj->getAI();
	Bool gone = ai == nullptr;
	if (!gone && m_moving && !ai->isIdle())
	{
		Path *path = m_landPathSeen ? nullptr : ai->getPath();
		if (path != nullptr && path->getLastNode() != nullptr)
		{
			Coord3D end = *path->getLastNode()->getPosition();
			end.z = TheTerrainLogic->getGroundHeight(end.x, end.y);
			m_landPathSeen = TRUE;
			if (!cc3LandInRange(end, aim, range))
			{
				m_landSpot = end;
				m_landSpotSet = TRUE;
			}
		}
		return CC3_LAND_WAITS;
	}
	if (!gone && m_moving)
	{
		const Real sx = at.x - m_landSpot.x, sy = at.y - m_landSpot.y, radius = obj->getGeometryInfo().getBoundingCircleRadius();
		const Real gx = aim.x - m_walkGoal.x, gy = aim.y - m_walkGoal.y, gz = aim.z - m_walkGoal.z;
		gone = (m_landSpotSet && radius * radius > sx * sx + sy * sy) ||
			(m_landWalks > (UnsignedInt)(2 * LOGICFRAMES_PER_SECOND) && 5.0f > sqrtf(gx * gx + gy * gy + gz * gz));
	}
	if (gone)
	{
		if (logAbility())
			fprintf(stderr, "[ra3ability] frame %u %s: cannot land there (sent %u times)\n", now, obj->getTemplate()->getName().str(), m_landWalks);
		finish();
		return CC3_LAND_OVER;
	}
	++m_landWalks;
	m_landPathSeen = FALSE;
	ra3Walk(ai, aim, now);
	return CC3_LAND_WAITS;
}

//-------------------------------------------------------------------------------------------------
/** (631D60) it comes down no more. Given up: what ClearObjectStatusOnExit took off is on again, and its upgraded locomotors with it, but
	not a squad member's (6054EE). A squad's members have the squad's locomotors either way.
	Not done: a squad that gives up ends its members' landing too (631E4A, HordeMembersSpecialPowerTemplate: not imported) */
//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::cc3LandEnded( Bool aborted )
{
	Object *obj = getObject();
	RA3WeaponStatuses::set(obj, "MOVING_TO_DISMOUNT", FALSE);
	AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
		return;
	if (aborted)
	{
		// (5E7BD9: one that does not fly never begins)
		if (m_state != STATE_PACK && ai->getCurLocomotorSetType() != LOCOMOTORSET_NORMAL_UPGRADED)
			return;
		const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
		for (const AsciiString &st : d->m_exitClearStatus)
			setStatus(obj, st, TRUE);
		for (const AsciiString &st : d->m_exitClearStatusR4)
			setStatus(obj, st, TRUE);
		if (CC3HordeMemberUpdate::squadOf(obj) != nullptr)
			return;
		ai->setLocomotorUpgrade(TRUE);
	}
	const CC3HordeContain *horde = CC3HordeContain::of(obj);
	if (horde == nullptr)
		return;
	const Bool flies = ai->getCurLocomotorSetType() == LOCOMOTORSET_NORMAL_UPGRADED;
	for (const ObjectID id : horde->getMemberIDs())
	{
		Object *member = TheGameLogic->findObjectByID(id);
		if (AIUpdateInterface *mai = member != nullptr ? member->getAI() : nullptr)
		{
			mai->setLocomotorUpgrade(flies);
			mai->wakeAIUpNow();
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, SM-17) its walk into range, to aim on the ground (as the old way's: a miner at work stopped first; an order,
	RA3Orders::aiAbilityApproach), its goal kept for ra3TargetMoved; not over for a second at least */
//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::ra3Walk( AIUpdateInterface *ai, Coord3D aim, UnsignedInt now )
{
	if (logAbility() && m_moving)
		fprintf(stderr, "[ra3ability] frame %u %s: its target moved off its walk's goal: walks again\n", now,
			getObject()->getTemplate()->getName().str());
	// OpenCNC (rules 4, E208 12-08, ABILITY_APPROACH_SPOT; R47T3-2 / R47T3-4: 81F990's enter, E1) the spot it walks to: 81F800's
	// (ra3ApproachSpot), from where it is toward the place as it was given (before its z is put on the ground); none: the place, as
	// before (81F990's +124 = 1, the goal as it is). Its goal for ra3TargetMoved stays the place (7FDC60 reads the machine's +56;
	// Goal_setPoint writes +44 / +72, E1). GGC_RA3_ABILITY_APPROACH_SPOT_OLD=1: the place
	Coord3D spot;
	// (623740: a glider's goes to the place itself)
	const Bool cc3Land = getRA3SpecialAbilityUpdateModuleData()->m_switchLocomotors == RA3SpecialAbilityUpdateModuleData::SWITCH_LAND && cc3GlideLandOn();
	const Bool toSpot = !cc3Land && approachSpotOn() && ra3ApproachSpot(aim, spot);
	aim.z = TheTerrainLogic->getGroundHeight(aim.x, aim.y);
	if (m_offWork && !ai->isIdle())
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	// (rules 4, E218-SPOT 12-08, 10'-c SPOT124) to the spot: its goal not moved (spotNoAdjustOn; =1: aiAbilityApproach, as before)
	if (toSpot && spotNoAdjustOn())
	{
		if (logAbility())
			fprintf(stderr, "[ra3ability] frame %u %s: walks to its approach spot %.4f %.4f, its goal not moved\n", now,
				getObject()->getTemplate()->getName().str(), spot.x, spot.y);
		RA3Orders::aiAbilityApproachSpot(ai, &spot, CMD_FROM_AI);
	}
	else
		RA3Orders::aiAbilityApproach(ai, toSpot ? &spot : &aim, CMD_FROM_AI);	// (E208 12-08) the spot, or the place
	m_walkGoal = aim;
	m_moving = TRUE;
	m_stateEnd = now + LOGICFRAMES_PER_SECOND;
}

//-------------------------------------------------------------------------------------------------
/** (RP11 (c)-1) update()'s range for the approach (kept there as it was) */
//-------------------------------------------------------------------------------------------------
/// (73FB70: StartAbilityRange)
Real RA3SpecialAbilityUpdate::ra3StartRange() const
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	Real range = d->m_startAbilityRange;
	if ((range >= 1000000.0f || range <= 0.0f) && d->m_weapon && m_target != INVALID_ID)
		range = d->m_weapon->getUnmodifiedAttackRange() * 0.9f;
	return range;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E147 12-04, the RP11 package (a): claude_docs/rp11pkg_1204.md 2; r46_trace_result.md 2-2 / 2-5 (a); R46T-1 /
	R46T-5: 7D9670 after 70A300 with +0xC9 set, E2; t46c 977 E3) a ReplaceSelf's stage after its trigger, a step an update:
	1. more than REPLACE_SLIDE_NEAR (2D) from its place, with an AI and a locomotor: a straight step toward it, the locomotor's
	   speed (777A40: Locomotor::getMaxSpeedForCondition) or what is left, its facing and z as they are (7D7BA0(obj, place,
	   99999, speed, 0); t46c: 4.3333 a frame, the last onto the place bit for bit). STAND-IN: set as a position (the original's
	   is its mover's step: whom it bumps, its model conditions, Locomotor+56 set to the speed: R47-T2 (b));
	2. there: its turn, from its facing (folded) to the order's angle (folded; none: no turn), the folded difference over
	   RotationalSnapIterations a frame while | |now| - |to| | >= REPLACE_TURN_DONE (7D97A5..7D97BD: the absolute values; B-1: from +a
	   to -a it does not turn, it may stop half way), its facing set each step (7E3170); the first step in the frame it is there;
	3. turned: the build assistant's check (CHECK_BUILD_ASSISTANT: 5535F0 at the angle it has; without an order's angle at
	   replaceAngle's, as canReplaceHere: STAND-IN) -> its facing the order's angle, replaced (7D8FA0: replaceSelf); no room ->
	   R6.4's end (the announcer, lastFailedAt), its facing as it is (6EB220 + vt+0x90(0, 1): STAND-IN) */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SpecialAbilityUpdate::ra3ReplaceStage( UnsignedInt now )
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3SpecialAbilityUpdateModuleData();
	Object *obj = getObject();
	if (!m_stageTurning)
	{
		Coord3D place;
		if (!aimPoint(place))
			place = *obj->getPosition();
		const Coord3D *pos = obj->getPosition();
		const Real dx = place.x - pos->x, dy = place.y - pos->y;
		const Real dist = sqrtf(dx * dx + dy * dy);
		AIUpdateInterface *ai = obj->getAI();
		const RA3Locomotor *ra3Loco = ai != nullptr ? RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() : nullptr;
		const Locomotor *zhLoco = (ra3Loco == nullptr && ai != nullptr) ? ai->getCurLocomotor() : nullptr;
		if (dist > REPLACE_SLIDE_NEAR && (ra3Loco != nullptr || zhLoco != nullptr))
		{
			const BodyDamageType dmg = obj->getBodyModule() ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE;
			const Real speed = ra3Loco != nullptr ? ra3Loco->getMaxSpeedForCondition(dmg) : zhLoco->getMaxSpeedForCondition(dmg);
			Coord3D to = *pos;
			if (dist <= speed)
			{
				to.x = place.x;
				to.y = place.y;
			}
			else
			{
				to.x = pos->x + dx * (speed / dist);
				to.y = pos->y + dy * (speed / dist);
			}
			obj->setPosition(&to);
			if (logAbility())
				fprintf(stderr, "[ra3ability] frame %u %s: slides to %.4f %.4f (%.4f to go, speed %.4f), facing %.4f\n", now,
					obj->getTemplate()->getName().str(), to.x, to.y, dist - (dist <= speed ? dist : speed), speed, obj->getOrientation());
			return UPDATE_SLEEP_NONE;
		}
		m_stageTurning = TRUE;
		m_stageNow = normalizeAngle(obj->getOrientation());
		m_stageTo = m_angle != INVALID_ANGLE ? normalizeAngle(m_angle) : m_stageNow;
		m_stageDelta = normalizeAngle(m_stageTo - m_stageNow);
		if (logAbility())
			fprintf(stderr, "[ra3ability] frame %u %s: there (%.4f off), turns %.4f -> %.4f (%.4f)\n", now, obj->getTemplate()->getName().str(),
				dist, m_stageNow, m_stageTo, m_stageDelta);
	}
	if (fabsf(fabsf(m_stageNow) - fabsf(m_stageTo)) >= REPLACE_TURN_DONE)
	{
		m_stageNow = normalizeAngle(m_stageNow + m_stageDelta / SageBuildSystemSettings::get().m_rotationalSnapIterations);
		obj->setOrientation(m_stageNow);
		if (logAbility())
			fprintf(stderr, "[ra3ability] frame %u %s: turns to %.4f\n", now, obj->getTemplate()->getName().str(), m_stageNow);
		return UPDATE_SLEEP_NONE;
	}
	const Real checkAngle = m_angle != INVALID_ANGLE ? m_stageNow : replaceAngle();
	// (rules 4, E218 12-08, 10'-c: replaceNeedsRoom, GGC_RA3_REPLACE_STRUCT_GATE_OLD; 7D9670's end checks every time, its stage is a
	// STRUCTURE's only) a STRUCTURE replacement (=1: CHECK_BUILD_ASSISTANT); no room: its announcer, as before
	if (replaceNeedsRoom(d) && !ra3StageCanPlace(checkAngle))
	{
		if (logAbility())
			fprintf(stderr, "[ra3ability] frame %u %s: no room for %s here after its stage (turned %.4f)\n", now,
				obj->getTemplate()->getName().str(), d->m_replaceWith.front().str(), checkAngle);
		if (m_atPos)
		{
			m_failFrame = now;	// (e19_exp) lastFailedAt
			m_failPos = m_targetPos;
			m_failWhy = 0;
		}
		if (TheEva)
			RA3Eva::get()->playRA3Of(obj->getTemplate(), "placementFailed", obj->getControllingPlayer());
		finish();
		return UPDATE_SLEEP_FOREVER;
	}
	m_stageNow = m_stageTo;
	m_stageDelta = 0.0f;
	obj->setOrientation(m_stageTo);
	if (logAbility())
		fprintf(stderr, "[ra3ability] frame %u %s: its stage done at %.4f %.4f facing %.4f (checked at %.4f)\n", now,
			obj->getTemplate()->getName().str(), obj->getPosition()->x, obj->getPosition()->y, m_stageTo, checkAngle);
	finish();
	replaceSelf();
	return UPDATE_SLEEP_FOREVER;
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
	*    order's frame */
//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 7;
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
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialAbilityUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
