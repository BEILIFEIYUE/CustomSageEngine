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

// CC3Modules.cpp -- the modules Command & Conquer 3 has of their own (SageCC3Modules.h)

#include "PreRTS.h"

#include <cstring>
#include <string>

#include "Common/LogicSwitch.h"
#include "Common/SageCC3Modules.h"

namespace
{

struct ClassPair
{
	const char *ra3;
	const char *cc3;
};

bool cc3Game()
{
	return Sage::tiberiumGame();
}

const ClassPair s_core[] =
{
	{ "RA3ActiveBody", "CC3ActiveBody" },
	{ "RA3ImmortalBody", "CC3ImmortalBody" },
	{ "RA3HighlanderBody", "CC3HighlanderBody" },
	{ "RA3SlowDeathBehavior", "CC3SlowDeathBehavior" },
	{ "RA3FXListBehavior", "CC3FXListBehavior" },
	{ "RA3FireWeaponWhenDeadBehavior", "CC3FireWeaponWhenDeadBehavior" },
	{ "RA3AutoHealBehavior", "CC3AutoHealBehavior" },
	{ "RA3DestroyDie", "CC3DestroyDie" },
	{ "RA3CrushDie", "CC3CrushDie" },
	{ "RA3CreateObjectDie", "CC3CreateObjectDie" },
	{ "RA3LifetimeUpdate", "CC3LifetimeUpdate" },
	{ "RA3PhysicsBehavior", "CC3PhysicsBehavior" },
	{ "RA3SquishCollide", "CC3SquishCollide" },
	{ "RA3AIUpdateInterface", "CC3AIUpdateInterface" },
	{ "RA3DeployStyleAIUpdate", "CC3DeployStyleAIUpdate" },
	{ "RA3JetAIUpdate", "CC3JetAIUpdate" },
	{ "RA3SupplyCenterCreate", "CC3SupplyCenterCreate" },
	{ "RA3MinefieldBehavior", "CC3MinefieldBehavior" },
	{ "RA3HordeTransportContain", "CC3HordeTransportContain" },
	{ "RA3HordeGarrisonContain", "CC3HordeGarrisonContain" },
	{ "RA3TunnelContain", "CC3TunnelContain" },
	// SAGE 2.0 base modules mapped to Command & Conquer 3 / Kane's Wrath derived classes
	{ "RA3SpecialPowerDispatchSpecialPower", "CC3SpecialPowerDispatchSpecialPower" },
	{ "RA3HordeDispatchSpecialPower", "CC3HordeDispatchSpecialPowerModule" },
	{ "RA3MoveToPositionAndEvacuateSpecialPower", "CC3MoveToPositionAndEvacuateSpecialPower" },
	{ "RA3CreateAndEnterObjectSpecialPower", "CC3CreateAndEnterObjectSpecialPower" },
	{ "RA3UnpauseSpecialPowerUpgrade", "CC3UnpauseSpecialPowerUpgrade" },
	{ "RA3TransportHelicopterAIUpdate", "CC3TransportHelicopterAIUpdate" },
	{ "RA3SupplyTruckAIUpdate", "CC3SupplyTruckAIUpdate" },
	{ "RA3StealthUpgrade", "CC3StealthUpgrade" },
	{ "RA3CaptureSpecialAbilityUpdate", "CC3CaptureSpecialAbilityUpdate" },
	{ "RA3TeleportToCasterSpecialPower", "CC3TeleportToCasterSpecialPower" },
	{ "RA3OCLSpecialPower", "CC3OCLSpecialPower" },
	{ "RA3StrafeAreaUpdate", "CC3StrafeAreaUpdate" },
	{ "RA3OCLMonitorSpecialAbilityUpdate", "CC3OCLMonitorSpecialAbilityUpdate" },
	{ "RA3RadarJamSpecialPower", "CC3RadarJamSpecialPower" },
	{ "RA3RadarScanMapSpecialAbilityUpdate", "CC3RadarScanMapSpecialAbilityUpdate" },
	{ "RA3RadarHackSpecialPower", "CC3RadarHackSpecialPower" },
	{ "RA3CloneStoredObjectsSpecialPower", "CC3CloneStoredObjectsSpecialPower" },
	{ "RA3GrantUpgradeAreaSpecialPower", "CC3GrantUpgradeAreaSpecialPower" },
	{ "RA3ReplaceSelfUpgrade", "CC3ReplaceSelfUpgrade" },
	{ "RA3GiveOrRestoreUpgradeSpecialPower", "CC3GiveOrRestoreUpgradeSpecialPower" },
	{ "RA3GrantUpgradeCreate", "CC3GrantUpgradeCreate" },
	{ "RA3UpgradeDie", "CC3UpgradeDie" },
	{ "RA3RemoveUpgradeUpgrade", "CC3RemoveUpgradeUpgrade" },
	{ "RA3ReturnToDockSpecialPower", "CC3ReturnToDockSpecialPower" },
	{ "RA3CombineSpecialPower", "CC3CombineSpecialPowerModule" },
	{ "RA3UncombineSpecialPower", "CC3UncombineSpecialPowerModule" },
	{ "CC3TemporaryOwnerSpecialPower", "CC3TemporaryOwnerSpecialPowerModule" },
	{ "RA3TemporarilyDefectUpdate", "CC3TemporarilyDefectUpdate" },
	{ "RA3DominateEnemySpecialPower", "CC3DominateEnemySpecialPower" },
	{ "RA3InvisibilityUpdate", "CC3InvisibilityUpdate" },
	{ "RA3KeepObjectDie", "CC3KeepObjectDie" },
	{ "RA3InitiateRepairDie", "CC3InitiateRepairDie" },
	{ "RA3GatherSlavesUpdate", "CC3GatherSlavesUpdate" },
	{ "RA3CompositeStructureInfoModule", "CC3CompositeStructureInfoModule" },
	{ "RA3WallHubBehavior", "CC3WallHubBehavior" },
	{ "RA3CombinedInfoModule", "CC3CombinedInfoModule" },
	{ "RA3DamageStateList", "CC3DamageStateList" },
	{ "RA3PowerUpdate", "CC3PowerUpdate" },
	{ "RA3HealContain", "CC3HealContain" },
	{ "RA3TunnelTeleportContain", "CC3TunnelTeleportContain" },
	{ "RA3TiberiumGrowthModBehavior", "CC3TiberiumGrowthModBehavior" },
	{ "RA3CaptureBehavior", "CC3CaptureBehavior" },
	{ "RA3FindCoverBehavior", "CC3FindCoverBehavior" },
	{ "RA3SuppressionUpdate", "CC3SuppressionUpdate" },
	{ "RA3ShieldBody", "CC3ShieldBody" },
	{ "RA3ShieldBodyUpdate", "CC3ShieldBodyUpdate" },
	{ "RA3DistributedMoney", "CC3DistributedMoney" },
	{ "RA3TiberiumFieldBehavior", "CC3TiberiumFieldBehavior" },
	{ "RA3TiberiumCrystalBehavior", "CC3TiberiumCrystalBehavior" },
	{ "RA3ClusterBombUpdate", "CC3ClusterBombUpdate" },
	{ "RA3RandomModelCondition", "CC3RandomModelCondition" },
	{ "RA3WanderAIUpdate", "CC3WanderAIUpdate" },
	{ "RA3LocomotorSetUpgrade", "CC3LocomotorSetUpgrade" },
	{ "RA3StorePurchasedUpgradeBehavior", "CC3StorePurchasedUpgradeBehavior" },
	{ "RA3AreaRestrictSpecialPowerBehavior", "CC3AreaRestrictSpecialPowerBehavior" },
	{ "RA3RestrictSpecialPowerBehavior", "CC3RestrictSpecialPowerBehavior" },
	{ "RA3HelicopterSlowDeathBehavior", "CC3HelicopterSlowDeathBehavior" },
	{ "RA3SwitchLocomotorsSpecialAbilityUpdate", "CC3SwitchLocomotorsSpecialAbilityUpdate" },
	{ "RA3BeamTargetBehavior", "CC3BeamTargetBehavior" },
};

const ClassPair s_sharedSubmodules[] =
{
	{ "RA3ArmorUpgrade", "CC3ArmorUpgrade" },
	{ "RA3AudioLoopUpgrade", "CC3AudioLoopUpgrade" },
	{ "RA3ToppleUpdate", "CC3ToppleUpdate" },
	{ "RA3AnimalAIUpdate", "CC3AnimalAIUpdate" },
	{ "RA3SpawnCrateUpdate", "CC3SpawnCrateUpdate" },
	{ "RA3CrateCollide", "CC3CrateCollide" },
	{ "RA3HealCrateCollide", "CC3HealCrateCollide" },
	{ "RA3MoneyCrateCollide", "CC3MoneyCrateCollide" },
	{ "RA3VeterancyCrateCollide", "CC3VeterancyCrateCollide" },
	{ "RA3UnitCrateCollide", "CC3UnitCrateCollide" },
	{ "RA3SalvageCrateCollide", "CC3SalvageCrateCollide" },
	{ "RA3AttributeCrateCollide", "CC3AttributeCrateCollide" },
	{ "RA3RandomCrateCollide", "CC3RandomCrateCollide" },
};

}

//-------------------------------------------------------------------------------------------------
const char *CC3Modules::engineClass(const char *className)
{
	if (className == nullptr || !cc3Game())
		return className;
	if (strcmp(className, "RA3StealthDetectorUpdate") == 0)
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_INVISIBILITY_OLD");
		return (old != nullptr && old[0] == '1') ? className : "CC3StealthDetectorUpdate";
	}
	if (strcmp(className, "RA3SpotlightDraw") == 0)
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_SPOTLIGHT_DRAW_OLD");
		return (old != nullptr && old[0] == '1') ? className : "CC3SpotlightDraw";
	}
	if (strcmp(className, "RA3ModelDraw") == 0)
	{
		const char *old = getenv("GGC_CC3_MODEL_ANIM_OLD");
		return (old != nullptr && old[0] == '1') ? className : "CC3ModelDraw";
	}
	if (strcmp(className, "RA3ScriptedModelDraw") == 0)
	{
		const char *old = getenv("GGC_CC3_MODEL_ANIM_OLD");
		return (old != nullptr && old[0] == '1') ? className : "CC3ScriptedModelDraw";
	}
	if (strcmp(className, "RA3TankDraw") == 0)
	{
		const char *old = getenv("GGC_CC3_MODEL_ANIM_OLD");
		return (old != nullptr && old[0] == '1') ? className : "CC3TankDraw";
	}
	if (strcmp(className, "RA3TruckDraw") == 0)
	{
		const char *old = getenv("GGC_CC3_MODEL_ANIM_OLD");
		return (old != nullptr && old[0] == '1') ? className : "CC3TruckDraw";
	}
	if (strcmp(className, "RA3HordeContain") == 0)
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_HORDE_CONTAIN_OLD");
		return (old != nullptr && old[0] == '1') ? className : "CC3HordeContain";
	}
	if (strcmp(className, "RA3HordeMemberUpdate") == 0)
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_HORDE_CONTAIN_OLD");
		return (old != nullptr && old[0] == '1') ? className : "CC3HordeMemberUpdate";
	}
	if (strcmp(className, "RA3HordeAIUpdate") == 0)
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_HORDE_CONTAIN_OLD");
		return (old != nullptr && old[0] == '1') ? "CC3AIUpdateInterface" : "CC3HordeAIUpdate";
	}
	if (strcmp(className, "RA3BuildingBehavior") == 0)
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_BUILDING_BEHAVIOR_OLD");
		return (old != nullptr && old[0] == '1') ? className : "CC3BuildingBehavior";
	}
	const char *subOld = GGC_LOGIC_ENV("GGC_CC3_SHARED_SUBMODULES_OLD");
	if (!(subOld != nullptr && subOld[0] == '1'))
	{
		for (const ClassPair &p : s_sharedSubmodules)
			if (strcmp(p.ra3, className) == 0)
				return p.cc3;
	}
	for (const ClassPair &p : s_core)
		if (strcmp(p.ra3, className) == 0)
			return p.cc3;
	return className;
}

//-------------------------------------------------------------------------------------------------
std::string CC3Modules::engineIni(const std::string &text)
{
	if (!cc3Game())
		return text;
	static const char *const LINES[] = { "\n  Behavior = ", "\n  Body = ", "\n  Draw = ", "\n  ClientUpdate = " };
	std::string out = text;
	for (const char *line : LINES)
	{
		const size_t len = strlen(line);
		for (size_t at = out.find(line); at != std::string::npos; at = out.find(line, at + len))
		{
			const size_t end = out.find(' ', at + len);
			if (end == std::string::npos)
				break;
			const std::string name = out.substr(at + len, end - at - len);
			const char *own = engineClass(name.c_str());
			if (name != own)
				out.replace(at + len, name.size(), own);
		}
	}
	return out;
}
