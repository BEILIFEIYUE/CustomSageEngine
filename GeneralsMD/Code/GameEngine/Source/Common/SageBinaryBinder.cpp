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

// SageBinaryBinder.cpp -- see SageBinaryBinder.h.

#include "PreRTS.h"

#include "Common/SageBinaryBinder.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/ModelState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/SageXmlView.h"
#include "Common/Science.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingSort.h"
#include "Common/ThingTemplate.h"
#include "Common/ModuleFactory.h"
#include "Common/ProductionPrerequisite.h"
#include "Common/Radar.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Eva.h"
#include "GameClient/FXList.h"
#include "GameClient/GameText.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/Module/RA3EvaAnnounceClientUpdate.h"
#include "GameClient/Module/RA3SoundClientUpdate.h"
#include "GameLogic/Armor.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/Damage.h"
#include "GameLogic/FPUControl.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/TurretAI.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/ArmorUpgrade.h"
#include "GameLogic/Module/AutoDepositUpdate.h"
#include "GameLogic/Module/AutoHealBehavior.h"
#include "GameLogic/Module/CC3CaptureBehavior.h"
#include "GameLogic/Module/CC3Combine.h"
#include "GameLogic/Module/CC3DispatchSpecialPower.h"
#include "GameLogic/Module/CC3FindCoverBehavior.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/CC3HordeGarrisonContain.h"
#include "GameLogic/Module/CC3HordeTransportContain.h"
#include "GameLogic/Module/CC3ShieldBody.h"
#include "GameLogic/Module/CC3SuppressionUpdate.h"
#include "GameLogic/Module/CC3TemporaryOwnerSpecialPower.h"
#include "GameLogic/Module/CC3Tiberium.h"
#include "GameLogic/Module/CC3TransportPowers.h"
#include "GameLogic/Module/CC3TunnelContain.h"
#include "GameLogic/Module/CommandSetUpgrade.h"
#include "GameLogic/Module/CrateCollide.h"
#include "GameLogic/Module/CreateObjectDie.h"
#include "GameLogic/Module/DumbProjectileBehavior.h"
#include "GameLogic/Module/FXListDie.h"
#include "GameLogic/Module/FireWeaponWhenDeadBehavior.h"
#include "GameLogic/Module/GarrisonContain.h"
#include "GameLogic/Module/HealCrateCollide.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "GameLogic/Module/MinefieldBehavior.h"
#include "GameLogic/Module/ModelConditionUpgrade.h"
#include "GameLogic/Module/MoneyCrateCollide.h"
#include "GameLogic/Module/OCLSpecialPower.h"
#include "GameLogic/Module/ObjectCreationUpgrade.h"
#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/PowerPlantUpgrade.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3BehaviorsPart5.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3Chrono.h"
#include "GameLogic/Module/RA3Construction.h"
#include "GameLogic/Module/RA3DisguiseUpdate.h"
#include "GameLogic/Module/RA3Drones.h"
#include "GameLogic/Module/RA3EjectPassengersUpdate.h"
#include "GameLogic/Module/RA3EngineerContain.h"
#include "GameLogic/Module/RA3FireWeaponCollide.h"
#include "GameLogic/Module/RA3FireWeaponUpdate.h"
#include "GameLogic/Module/RA3GrapplingHookUpdate.h"
#include "GameLogic/Module/RA3Intel.h"
#include "GameLogic/Module/RA3InvisibilityBroadcastUpdate.h"
#include "GameLogic/Module/RA3KillListener.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3LoseHealthUpdate.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/RA3MovementAbilityUpdate.h"
#include "GameLogic/Module/RA3PlayerPowers.h"
#include "GameLogic/Module/RA3PrematureDischargeUpdate.h"
#include "GameLogic/Module/RA3ScatterUpdate.h"
#include "GameLogic/Module/RA3SecondaryDamageTracker.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3SpiderHoleUpdate.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3Superweapons.h"
#include "GameLogic/Module/RA3SweepDamageUpdate.h"
#include "GameLogic/Module/RA3TimeBeltUpdate.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3Upgrades.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SalvageCrateCollide.h"
#include "GameLogic/Module/ShroudCrateCollide.h"
#include "GameLogic/Module/SlowDeathBehavior.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/SpecialAbility.h"
#include "GameLogic/Module/StealthDetectorUpdate.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/SubObjectsUpgrade.h"
#include "GameLogic/Module/SupplyCenterDockUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Module/TransportContain.h"
#include "GameLogic/Module/TunnelContain.h"
#include "GameLogic/Module/UnitCrateCollide.h"
#include "GameLogic/Module/UnpauseSpecialPowerUpgrade.h"
#include "GameLogic/Module/VeterancyCrateCollide.h"
#include "GameLogic/Module/WanderAIUpdate.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace
{

const float kSagePi = 3.14159265358979f;

const char *const kRA3LocomotorAppearanceNames[] =
{
	"TWO_LEGS", "FOUR_WHEELS", "HOVER", "HOVER_TANK", "WINGS", "HORDE", "HUGE_TWO_LEGS", "TREADS", "SHIP", "OTHER",
	nullptr
};

const char *const kRA3LocoZNames[] =
{
	"NO_MOTIVE_FORCE", "SEA_LEVEL", "SURFACE_RELATIVE_HEIGHT_ALLOW_ZERO_HEIGHT", "SURFACE_RELATIVE_HEIGHT", "ABSOLUTE_HEIGHT",
	"FIXED_SURFACE_RELATIVE_HEIGHT", "FIXED_ABSOLUTE_HEIGHT", "RELATIVE_TO_GROUND_AND_BUILDINGS", "SMOOTH_RELATIVE_TO_HIGHEST_LAYER",
	"FLOATING_Z", "SCALING_WALLS", "DO_NOT_MODIFY_HEIGHT", "SEA_LEVEL_SMOOTH_Z",
	nullptr
};

bool flagBitSet(const std::vector<uint32_t> &words, int bit)
{
	return bit >= 0 && (size_t)(bit / 32) < words.size() && ((words[bit / 32] >> (bit % 32)) & 1u) != 0;
}

int sageEnumVal(const Sage::EnumName *table, const char *name)
{
	for (; table && table->name; ++table)
	{
		if (strcmp(table->name, name) == 0)
			return table->value;
	}
	return -1;
}

int indexInList(const char *name, const char *const *list)
{
	if (!name || !list)
		return -1;
	for (int i = 0; list[i] != nullptr; ++i)
	{
		if (_stricmp(name, list[i]) == 0)
			return i;
	}
	return -1;
}

void assignAsciiVec(const std::vector<std::string> &src, std::vector<AsciiString> &dst)
{
	dst.clear();
	dst.reserve(src.size());
	for (const std::string &s : src)
		dst.push_back(AsciiString(s.c_str()));
}

AsciiString firstTokenAscii(const std::string &s)
{
	size_t p = 0;
	while (p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n'))
		++p;
	size_t e = p;
	while (e < s.size() && s[e] != ' ' && s[e] != '\t' && s[e] != '\r' && s[e] != '\n')
		++e;
	return AsciiString(s.substr(p, e - p).c_str());
}

const Sage::Asset *resolveTypedRef(const Sage::TokenObject &o, const char *field, const char *type, const Sage::ImportOptions &opt)
{
	if (const Sage::Asset *a = o.getRef(field))
	{
		if (a->typeId == Sage::hash(type))
			return a;
	}
	if (!opt.find)
		return nullptr;
	const uint32_t id = o.getU32(field);
	return id ? opt.find(type, id) : nullptr;
}

std::string readEvaName(const Sage::TokenObject &o, const char *field, const Sage::ImportOptions &opt)
{
	if (o.isStructure())
	{
		const Sage::XmlField *f = o.view().field(field);
		if (f && f->value == Sage::XV_STRING)
			return o.getString(field);
	}
	const Sage::Asset *a = resolveTypedRef(o, field, "EvaEvent", opt);
	return a ? std::string(a->instanceName()) : std::string();
}

void collectStatusNames(const Sage::TokenObject &t, const char *field, std::vector<AsciiString> &dst)
{
	if (!t.has(field))
		return;
	const std::vector<uint32_t> words = t.getFlags(field, Sage::ObjectStatusWords);
	std::vector<AsciiString> found;
	for (const Sage::EnumName *e = Sage::ObjectStatusNames; e->name; ++e)
	{
		if (flagBitSet(words, e->value))
			found.push_back(AsciiString(e->name));
	}
	if (!found.empty())
		dst = std::move(found);
}

bool ra3LocoXsdBindOn()
{
	if (GGC_LOGIC_ENV("GGC_RA3_LOCO_XSD_OLD") && GGC_LOGIC_ENV("GGC_RA3_LOCO_XSD_OLD")[0] == '1')
		return false;
	if (Sage::isUprisingData() &&
		((GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') ||
		 (GGC_LOGIC_ENV("GGC_RAU_LOCOMOTOR_OLD") && GGC_LOGIC_ENV("GGC_RAU_LOCOMOTOR_OLD")[0] == '1')))
		return false;
	return true;
}

} // namespace

Bool SageBinaryBinder::directBinaryOn()
{
	if (GGC_LOGIC_ENV("GGC_SAGE_INI_IMPORT_OLD") && GGC_LOGIC_ENV("GGC_SAGE_INI_IMPORT_OLD")[0] == '1')
		return FALSE;
	const char *skip = GGC_LOGIC_ENV("RA3_IMPORT_SKIP");
	if (skip && *skip)
		return FALSE;
	const char *dump1 = getenv("GGC_RA3_INI_DUMP");
	if (dump1 && *dump1)
		return FALSE;
	const char *dump2 = getenv("RA3_DUMP_INI");
	if (dump2 && *dump2)
		return FALSE;
	const char *impAll = getenv("RA3_IMPORT_ALL");
	if (impAll && strcmp(impAll, "dump") == 0)
		return FALSE;
	return TRUE;
}

Real SageBinaryBinder::iniQuantizeNum(float v)
{
	if (fabsf(v - roundf(v)) < 1e-4f)
		return (Real)(int)roundf(v);
	char b[32];
	snprintf(b, sizeof(b), "%.4f", v);
	char *e = b + strlen(b) - 1;
	while (*e == '0')
		*e-- = 0;
	if (*e == '.')
		*e = 0;
	return INI::scanReal(b);
}

Real SageBinaryBinder::percentToReal(float fraction)
{
	return iniQuantizeNum(fraction * 100.0f) / 100.0f;
}

Real SageBinaryBinder::velocityToPerFrame(float unitsPerSec)
{
	return ConvertVelocityInSecsToFrames(iniQuantizeNum(unitsPerSec));
}

Real SageBinaryBinder::accelToPerFrameSq(float unitsPerSecSq)
{
	return ConvertAccelerationInSecsToFrames(iniQuantizeNum(unitsPerSecSq));
}

Real SageBinaryBinder::degPerSecToRadPerFrame(float degPerSec)
{
	return ConvertAngularVelocityInDegreesPerSecToRadsPerFrame(iniQuantizeNum(degPerSec));
}

Real SageBinaryBinder::degToRad(float deg)
{
	const Real kRadsPerDegree = PI / 180.0f;
	return iniQuantizeNum(deg) * kRadsPerDegree;
}

UnsignedInt SageBinaryBinder::secondsToFramesDuration(float seconds)
{
	const int ms = (int)roundf(seconds * 1000.0f);
	const UnsignedInt uMs = ms > 0 ? (UnsignedInt)ms : 0u;
	return (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)uMs));
}

UnsignedInt SageBinaryBinder::msToFramesDuration(UnsignedInt uMs)
{
	return (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)uMs));
}

void SageBinaryBinder::bindUpgrades(const Sage::ImportResult &r)
{
	if (!TheUpgradeCenter || !TheNameKeyGenerator || r.binaryUpgrades.empty())
		return;
	for (const Sage::BinaryUpgradeItem &item : r.binaryUpgrades)
	{
		const NameKeyType key = TheNameKeyGenerator->nameToKey(item.name.c_str());
		UpgradeTemplate *upg = TheUpgradeCenter->findNonConstUpgradeByKey(key);
		if (!upg)
			upg = TheUpgradeCenter->newUpgrade(AsciiString(item.name.c_str()));
		if (!upg)
			continue;
		uint32_t type = 1;
		float buildTime = 0.0f;
		int32_t cost = 0;
		uint32_t options = 0;
		if (item.asset && item.asset->data)
		{
			const Sage::TokenObject t = Sage::TokenObject::root(*item.asset);
			type = t.getU32("Type", 1);
			buildTime = t.getFloat("BuildTime");
			cost = t.getInt("BuildCost");
			if (Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising)
				options = t.getU32("Options", 0);
		}
		upg->m_type = (type == 0) ? UPGRADE_TYPE_PLAYER : UPGRADE_TYPE_OBJECT;
		upg->m_buildTime = iniQuantizeNum(buildTime);
		upg->m_cost = (Int)cost;
		if (options != 0)
			upg->m_ra3Options = (Int)options;
		if (!item.requiredObjects.empty())
			assignAsciiVec(item.requiredObjects, upg->m_ra3RequiredObjects);
		if (!item.neededUpgrades.empty())
			assignAsciiVec(item.neededUpgrades, upg->m_ra3NeededUpgrades);
		if (!item.dep.forbiddenUpgrades.empty())
			assignAsciiVec(item.dep.forbiddenUpgrades, upg->m_ra3DepForbiddenUpgrades);
		if (!item.dep.forbiddenConditions.empty())
			assignAsciiVec(item.dep.forbiddenConditions, upg->m_ra3DepForbiddenConditions);
		if (!item.dep.requiredConditionsAny.empty())
			assignAsciiVec(item.dep.requiredConditionsAny, upg->m_ra3DepRequiredConditionsAny);
		if (!item.dep.requiredStatusAny.empty())
			assignAsciiVec(item.dep.requiredStatusAny, upg->m_ra3DepRequiredStatusAny);
		if (item.depNeedsItself)
			upg->m_ra3DepNeedsItself = TRUE;
	}
}

void SageBinaryBinder::bindSpecialPowers(const Sage::ImportResult &r, const Sage::ImportOptions &opt)
{
	if (!TheSpecialPowerStore || r.binarySpecialPowers.empty())
		return;
	for (const Sage::BinarySpecialPowerItem &item : r.binarySpecialPowers)
	{
		const AsciiString name(item.name.c_str());
		if (TheSpecialPowerStore->findSpecialPowerTemplatePrivate(name) != nullptr)
			continue;
		SpecialPowerTemplate *sp = newInstance(SpecialPowerTemplate);
		const SpecialPowerTemplate *defaultTemplate = TheSpecialPowerStore->findSpecialPowerTemplate("DefaultSpecialPower");
		if (defaultTemplate)
			*sp = *defaultTemplate;
		sp->friend_setNameAndID(name, ++TheSpecialPowerStore->m_nextSpecialPowerID);
		TheSpecialPowerStore->m_specialPowerTemplates.push_back(sp);

		const Sage::TokenObject t = (item.asset && item.asset->data) ? Sage::TokenObject::root(*item.asset) : Sage::TokenObject();
		const float reload = t.getFloat("ReloadTime");
		const int32_t money = t.getInt("Money");
		const float cursorRadius = t.getFloat("RadiusCursorRadius");

		sp->m_reloadTime = secondsToFramesDuration(reload);
		if (money != 0)
			sp->m_ra3Money = (Int)money;
		if (cursorRadius > 0.0f)
			sp->m_radiusCursorRadius = iniQuantizeNum(cursorRadius);
		if (t.getFloat("ViewObjectDuration") > 0.0f)
			sp->m_viewObjectDuration = secondsToFramesDuration(t.getFloat("ViewObjectDuration"));
		if (t.getFloat("ViewObjectRange") > 0.0f)
			sp->m_viewObjectRange = iniQuantizeNum(t.getFloat("ViewObjectRange"));

		{
			const std::string dispName = t.getString("DisplayName");
			if (!dispName.empty())
				sp->m_ra3DisplayName = firstTokenAscii(dispName);
			const std::string desc = t.getString("Description");
			if (!desc.empty())
				sp->m_ra3Description = firstTokenAscii(desc);
		}
		if (t.getInt("NumTargets", 1) != 1)
			sp->m_ra3NumTargets = t.getInt("NumTargets", 1);
		if (t.getInt("RestrictionType", 0) != 0)
			sp->m_ra3RestrictionType = t.getInt("RestrictionType", 0);
		if (!t.getBool("WaypointModeTerminal", true))
			sp->m_ra3WaypointModeTerminal = FALSE;
		if (t.getFloat("ReachableTargetsCircleDisplayRadius") > 0.0f)
			sp->m_ra3ReachableTargetsRadius = iniQuantizeNum(t.getFloat("ReachableTargetsCircleDisplayRadius"));

		{
			static const char *const kVoiceFields[8] = {
				"NameOfVoiceNameToUseAsInitiateIntendToDoVoice",
				"NameOfVoiceNameToUseAsInitiateIntendToDoAfterMoveVoice",
				"NameOfVoiceNameToUseAsInitiateIntendToDoWhileUnderAttackVoice",
				"NameOfVoiceNameToUseAsInitiateIntendToDoAfterMoveWhileUnderAttackVoice",
				"NameOfVoiceNameToUseAsEnterStateInitiateIntendToDoVoice",
				"NameOfVoiceNameToUseAsEnterStateInitiateIntendToDoAfterMoveVoice",
				"NameOfVoiceNameToUseAsEnterStateInitiateIntendToDoWhileUnderAttackVoice",
				"NameOfVoiceNameToUseAsEnterStateInitiateIntendToDoAfterMoveWhileUnderAttackVoice"
			};
			for (int i = 0; i < 8; ++i)
			{
				if (const uint32_t vh = t.getU32(kVoiceFields[i]))
					sp->m_ra3VoiceHashes[i] = vh;
			}
		}

		if (!item.requiredScience.empty() && TheScienceStore)
		{
			sp->m_requiredScience = INI::scanScience(item.requiredScience.c_str());
			if (!item.forbiddenSciences.empty())
			{
				sp->m_ra3ForbiddenSciences.clear();
				for (const std::string &fs : item.forbiddenSciences)
					sp->m_ra3ForbiddenSciences.push_back(INI::scanScience(fs.c_str()));
			}
			if (!item.requiredObjects.empty())
				assignAsciiVec(item.requiredObjects, sp->m_ra3RequiredObjects);
		}

		if (t.valid() && (Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising))
		{
			if (!item.dep.forbiddenUpgrades.empty())
				assignAsciiVec(item.dep.forbiddenUpgrades, sp->m_ra3DepForbiddenUpgrades);
			if (!item.dep.forbiddenConditions.empty())
				assignAsciiVec(item.dep.forbiddenConditions, sp->m_ra3DepForbiddenConditions);
			if (!item.dep.requiredConditionsAny.empty())
				assignAsciiVec(item.dep.requiredConditionsAny, sp->m_ra3DepRequiredConditionsAny);
			if (!item.dep.requiredStatusAny.empty())
				assignAsciiVec(item.dep.requiredStatusAny, sp->m_ra3DepRequiredStatusAny);
			if (!item.depNeededUpgrades.empty())
				assignAsciiVec(item.depNeededUpgrades, sp->m_ra3DepNeededUpgrades);
			if (!item.depRequiredObjects.empty())
				assignAsciiVec(item.depRequiredObjects, sp->m_ra3DepRequiredObjects);
			if (!item.depObjectFilter.empty())
			{
				WeaponObjectFilter *filter = new WeaponObjectFilter;
				filter->parseString(item.depObjectFilter.c_str());
				sp->m_ra3DepObjectFilter = filter;
			}
		}

		auto bindAudioRef = [](const Sage::Asset *a, AudioEventRTS &sound)
		{
			if (!a)
				return;
			const char *evName = a->instanceName();
			if (evName && _stricmp(evName, "NoSound") != 0)
				sound.setEventName(AsciiString(evName));
			if (TheAudio)
				TheAudio->getInfoForAudioEvent(&sound);
		};
		bindAudioRef(t.getRef("InitiateSound"), sp->m_initiateSound);
		bindAudioRef(t.getRef("InitiateAtLocationSound"), sp->m_initiateAtLocationSound);

		{
			const std::string evSuccess = readEvaName(t, "EvaEventToPlayOnSuccess", opt);
			if (!evSuccess.empty())
				sp->m_ra3EvaSuccess = firstTokenAscii(evSuccess);
			const std::string evSelect = readEvaName(t, "EvaEventToPlayWhenSelectingTarget", opt);
			if (!evSelect.empty())
				sp->m_ra3EvaSelectingTarget = firstTokenAscii(evSelect);
			const std::string evOwner = readEvaName(t, "EvaEventToPlayOnInitiateOwner", opt);
			if (!evOwner.empty())
				sp->m_ra3EvaInitiateOwner = firstTokenAscii(evOwner);
			const std::string evAlly = readEvaName(t, "EvaEventToPlayOnInitiateAlly", opt);
			if (!evAlly.empty())
				sp->m_ra3EvaInitiateAlly = firstTokenAscii(evAlly);
			const std::string evEnemy = readEvaName(t, "EvaEventToPlayOnInitiateEnemy", opt);
			if (!evEnemy.empty())
				sp->m_ra3EvaInitiateEnemy = firstTokenAscii(evEnemy);
		}

		if (t.flagNamed("Flags", "HAS_PUBLIC_TIMER"))
			sp->m_ra3PublicTimer = TRUE;
		if (t.flagNamed("Flags", "CAN_NOT_BE_SCRAMBLED"))
			sp->m_ra3CannotBeScrambled = TRUE;
		if (t.flagNamed("Flags", "DO_NOT_REACQUIRE_TARGET"))
			sp->m_ra3DoNotReacquireTarget = TRUE;
		if (const Sage::Asset *img = t.getRef("TimerImage"))
			sp->m_ra3TimerImage = AsciiString(img->instanceName());

		if (t.valid() && (Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising))
		{
			collectStatusNames(t, "PreventConditions", sp->m_ra3PreventConditions);
			collectStatusNames(t, "RequiredConditions", sp->m_ra3RequiredConditions);
			if (t.flagNamed("Flags", "TARGET_NEEDS_OBJECT_STATUS"))
			{
				collectStatusNames(t, "RequiredTargetObjectStatus", sp->m_ra3RequiredTargetStatus);
				collectStatusNames(t, "DisallowedTargetObjectStatus", sp->m_ra3DisallowedTargetStatus);
			}
			if (!item.objectFilter.empty())
			{
				WeaponObjectFilter *filter = new WeaponObjectFilter;
				filter->parseString(item.objectFilter.c_str());
				sp->m_ra3ObjectFilter = filter;
			}
			sp->m_ra3TargetType = t.getInt("TargetType", 4);
			if (t.flagNamed("Flags", "FOGGED_SHROUDED_CELLS_OK")) sp->m_ra3FoggedCellsOK = TRUE;
			if (t.flagNamed("Flags", "NOT_IN_NANOSWARM")) sp->m_ra3NotInNanoswarm = TRUE;
			if (t.flagNamed("Flags", "CANNOT_LEAVE_ENCLOSURE")) sp->m_ra3CannotLeaveEnclosure = TRUE;
			if (t.flagNamed("Flags", "NOT_WHILE_BENEATH_BRIDGE")) sp->m_ra3NotWhileBeneathBridge = TRUE;
			if (t.flagNamed("Flags", "NOT_ON_BRIDGE")) sp->m_ra3NotOnBridge = TRUE;
			if (t.flagNamed("Flags", "NOT_BENEATH_BRIDGE")) sp->m_ra3NotBeneathBridge = TRUE;
			if (t.flagNamed("Flags", "IGNORE_MAP_EXTENTS")) sp->m_ra3IgnoreMapExtents = TRUE;
			if (t.flagNamed("Flags", "WATER_OK")) sp->m_ra3WaterOK = TRUE;
			if (t.flagNamed("Flags", "PATHABLE_ONLY")) sp->m_ra3PathableOnly = TRUE;
			if (t.flagNamed("Flags", "PATHABLE_ONLY_NO_LOCOMOTOR_CHECK")) sp->m_ra3PathableOnlyNoLoco = TRUE;
			if (t.flagNamed("Flags", "NOT_CLIFF_CELL")) sp->m_ra3NotCliffCell = TRUE;
			if (t.flagNamed("Flags", "NOT_ON_OBSTACLES")) sp->m_ra3NotOnObstacles = TRUE;
			if (t.flagNamed("Flags", "NO_FORBIDDEN_MODEL_STATES")) sp->m_ra3NoForbiddenModelStates = TRUE;
			if (t.flagNamed("Flags", "CANNOT_TARGET_SELF")) sp->m_ra3CannotTargetSelf = TRUE;
			if (t.flagNamed("Flags", "SHARED_SYNC")) sp->m_ra3SharedSync = TRUE;
			if (t.flagNamed("Flags", "RESPECT_RECHARGE_TIME_DISCOUNT")) sp->m_ra3RespectRechargeDiscount = TRUE;
			if (t.flagNamed("Flags", "FIND_REACHABLE_TARGETS")) sp->m_ra3FindReachableTargets = TRUE;
			if (t.flagNamed("Flags", "IGNORE_SELF_IN_NEEDED_OBJECT_FILTER")) sp->m_ra3IgnoreSelfInFilter = TRUE;
			if (t.flagNamed("Flags", "DISABLE_FOR_MULTIPLE_SELECTION")) sp->m_ra3DisableForMultipleSelection = TRUE;
			if (t.flagNamed("Flags", "TREAT_BRIDGES_AS_LOCATIONS")) sp->m_ra3TreatBridgesAsLocations = TRUE;
			if (t.flagNamed("Flags", "IS_PLAYER_POWER")) sp->m_ra3IsPlayerPower = TRUE;
			if (t.flagNamed("Flags", "KILL_SPECIAL_OBJECTS")) sp->m_ra3KillSpecialObjects = TRUE;
			if (t.flagNamed("Flags", "CHECK_SPECIALPOWERSTORE_CANUSE")) sp->m_ra3CheckSpecialPowerStoreCanUse = TRUE;
			if (t.flagNamed("Flags", "USE_CHAINED_COMMAND_MONEY")) sp->m_ra3UseChainedCommandMoney = TRUE;

			if (cursorRadius != 0.0f)
				sp->m_ra3RadiusLogic = cursorRadius;
			sp->m_ra3ReloadSeconds = reload;
			if (!item.forbiddenObjectFilter.empty())
			{
				WeaponObjectFilter *filter = new WeaponObjectFilter;
				filter->parseString(item.forbiddenObjectFilter.c_str());
				sp->m_ra3ForbiddenObjectFilter = filter;
				sp->m_ra3ForbiddenObjectRange = t.getFloat("ForbiddenObjectRange");
			}
			if (!item.disallowedTargetModelStates.empty())
				assignAsciiVec(item.disallowedTargetModelStates, sp->m_ra3DisallowedTargetModelStates);
			if (t.flagNamed("Flags", "LIMIT_DISTANCE"))
			{
				sp->m_ra3CastRange[0] = t.getFloat("MaxCastRange", 1000000.0f);
				sp->m_ra3CastRange[1] = t.getFloat("MinCastRange");
			}
		}
	}
}

void SageBinaryBinder::bindArmors(const Sage::ImportResult &r)
{
	if (!TheArmorStore || !TheNameKeyGenerator || r.binaryArmors.empty())
		return;
	for (const Sage::BinaryArmorItem &item : r.binaryArmors)
	{
		if (!item.asset)
			continue;
		const NameKeyType key = TheNameKeyGenerator->nameToKey(item.name.c_str());
		ArmorTemplate &armorTmpl = TheArmorStore->m_armorTemplates[key];
		armorTmpl.clear();

		const Sage::TokenObject t = Sage::TokenObject::root(*item.asset);
		const float defRaw = t.getFloat("Default", 1.0f);
		const Real defPct = percentToReal(defRaw);
		for (Int i = 0; i < DAMAGE_NUM_TYPES; ++i)
			armorTmpl.m_damageCoefficient[i] = defPct;
		armorTmpl.m_ra3DefaultRaw = defRaw;
		armorTmpl.m_ra3DefaultPct = defPct;
		armorTmpl.m_ra3Table = true;

		for (const Sage::TokenObject &e : t.list("Armor"))
		{
			bool isStandIn = false;
			const char *dmgName = Sage::mapEngineDamageType(e.getInt("Damage"), &isStandIn);
			if (isStandIn)
				continue;
			const DamageType dt = (DamageType)INI::scanIndexList(dmgName, DamageTypeFlags::getBitNames());
			const Real raw = e.getFloat("Percent", 1.0f);
			const Real pct = percentToReal(raw);
			armorTmpl.m_damageCoefficient[dt] = pct;
			ArmorTemplate::RA3Entry entry;
			entry.type = (Int)dt;
			entry.raw = raw;
			entry.pct = pct;
			armorTmpl.m_ra3Entries.push_back(entry);
		}
		if (t.getFloat("DamageScalar", 1.0f) != 1.0f)
			armorTmpl.m_damageScalar = percentToReal(t.getFloat("DamageScalar", 1.0f));
		if (t.getFloat("SideDamageScalar", 1.0f) != 1.0f)
			armorTmpl.m_sideScalar = percentToReal(t.getFloat("SideDamageScalar", 1.0f));
		if (t.getFloat("RearDamageScalar", 1.0f) != 1.0f)
			armorTmpl.m_rearScalar = percentToReal(t.getFloat("RearDamageScalar", 1.0f));
	}
}

void SageBinaryBinder::bindLocomotors(const Sage::ImportResult &r, const Sage::ImportOptions &opt)
{
	if (!TheLocomotorStore || !TheNameKeyGenerator || r.binaryLocomotors.empty())
		return;
	for (const Sage::BinaryLocomotorItem &item : r.binaryLocomotors)
	{
		if (!item.asset)
			continue;
		const NameKeyType namekey = TheNameKeyGenerator->nameToKey(item.name.c_str());
		Bool isOverride = FALSE;
		LocomotorTemplate *loco = TheLocomotorStore->findLocomotorTemplate(namekey);
		if (loco)
			isOverride = TRUE;
		else
			loco = newInstance(LocomotorTemplate);
		loco->friend_setName(AsciiString(item.name.c_str()));

		const Sage::TokenObject t = item.asset->data ? Sage::TokenObject::root(*item.asset) : Sage::TokenObject();
		auto f = [&](const char *field) { return t.getFloat(field); };
		auto b = [&](const char *field) { return t.getBool(field); };
		const float speed = item.speed;
		const float gravityMult = item.gravityMult;
		const uint32_t surfaces = t.getU32("Surfaces", 1);
		const int appearance = t.getInt("Appearance", 1);
		const char *app = Sage::enumName(Sage::AppearanceNames, appearance);
		const bool squadHovers = item.squad && Sage::structuredGame(Sage::currentGame()) && app && strcmp(app, "WINGS") == 0;

		const int deepWaterBit = sageEnumVal(Sage::LocomotorSurfaceNames, "DEEP_WATER");
		const int waterBit = sageEnumVal(Sage::LocomotorSurfaceNames, "WATER");
		const int airBit = sageEnumVal(Sage::LocomotorSurfaceNames, "AIR");
		LocomotorSurfaceTypeMask surfMask = 0;
		for (int bit = 0; bit < 5; ++bit)
		{
			if (((surfaces >> bit) & 1u) != 0 || (bit == 1 && deepWaterBit >= 0 && ((surfaces >> deepWaterBit) & 1u) != 0))
				surfMask |= (1 << bit);
		}
		if (surfMask == 0)
			surfMask = LOCOMOTORSURFACE_GROUND;
		loco->m_surfaces = surfMask;

		const int behaviorZ = t.getInt("BehaviorZ");
		const char *zName = Sage::enumName(Sage::LocoZNames, behaviorZ);
		const bool air = airBit >= 0 && ((surfaces >> airBit) & 1u) != 0;
		const bool rauShipSeaLevel = Sage::isUprisingData() && !air && app && strcmp(app, "SHIP") == 0 &&
			zName && strcmp(zName, "SURFACE_RELATIVE_HEIGHT") == 0 &&
			!(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
			!(GGC_LOGIC_ENV("GGC_RAU_UNIT_UNPACK_OLD") && GGC_LOGIC_ENV("GGC_RAU_UNIT_UNPACK_OLD")[0] == '1');
		const bool seaLevel = (zName && (strcmp(zName, "SEA_LEVEL") == 0 || strcmp(zName, "SEA_LEVEL_SMOOTH_Z") == 0)) || rauShipSeaLevel;

		LocomotorBehaviorZ engineZ = seaLevel ? Z_SEA_LEVEL : Z_NO_Z_MOTIVE_FORCE;
		if (air && zName)
		{
			if (strcmp(zName, "SURFACE_RELATIVE_HEIGHT") == 0 || strcmp(zName, "SURFACE_RELATIVE_HEIGHT_ALLOW_ZERO_HEIGHT") == 0)
				engineZ = Z_SURFACE_RELATIVE_HEIGHT;
			else if (strcmp(zName, "ABSOLUTE_HEIGHT") == 0)
				engineZ = Z_ABSOLUTE_HEIGHT;
			else if (strcmp(zName, "FIXED_SURFACE_RELATIVE_HEIGHT") == 0)
				engineZ = Z_FIXED_SURFACE_RELATIVE_HEIGHT;
			else if (strcmp(zName, "FIXED_ABSOLUTE_HEIGHT") == 0)
				engineZ = Z_FIXED_ABSOLUTE_HEIGHT;
			else if (strcmp(zName, "RELATIVE_TO_GROUND_AND_BUILDINGS") == 0)
				engineZ = Z_RELATIVE_TO_GROUND_AND_BUILDINGS;
			else if (strcmp(zName, "SMOOTH_RELATIVE_TO_HIGHEST_LAYER") == 0)
				engineZ = Z_SMOOTH_RELATIVE_TO_HIGHEST_LAYER;
		}

		LocomotorAppearance engineApp = LOCO_TREADS;
		if (app)
		{
			if (strcmp(app, "TWO_LEGS") == 0 || strcmp(app, "HUGE_TWO_LEGS") == 0 || strcmp(app, "HORDE") == 0)
				engineApp = LOCO_LEGS_TWO;
			else if (strcmp(app, "FOUR_WHEELS") == 0)
				engineApp = LOCO_WHEELS_FOUR;
			else if (strcmp(app, "HOVER") == 0 || strcmp(app, "HOVER_TANK") == 0 || strcmp(app, "SHIP") == 0)
				engineApp = LOCO_HOVER;
			else if (strcmp(app, "WINGS") == 0)
				engineApp = squadHovers ? LOCO_HOVER : LOCO_WINGS;
			else if (strcmp(app, "OTHER") == 0)
				engineApp = LOCO_OTHER;
		}

		const float damagedPct = f("MaxSpeedDamaged");
		const float turnTime = f("TurnTimeSeconds");
		const float turnTimeDamaged = f("TurnTimeDamagedSeconds");
		const float accelS = f("AccelerationSeconds");
		const float brakeS = f("BrakingSeconds");
		const bool turnOld = GGC_LOGIC_ENV("GGC_RA3_TURNTIME_OLD") && GGC_LOGIC_ENV("GGC_RA3_TURNTIME_OLD")[0] == '1';
		const bool wholeTurn = !turnOld && (Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising);
		auto rateOf = [wholeTurn](float seconds, float fallback) -> float
		{
			if (seconds <= 0.01f)
				return fallback;
			if (!wholeTurn)
				return 180.0f / seconds;
			const float steps = ceilf(seconds * 15.0f);
			return 360.0f / steps * 15.0f;
		};
		const float turnRate = rateOf(turnTime, 360.0f);
		const float turnRateDamaged = rateOf(turnTimeDamaged, turnRate);
		const float accel = speed / (accelS > 0.05f ? accelS : 0.05f);
		float brake = speed / (brakeS > 0.05f ? brakeS : 0.05f);
		const bool move14Old = GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD") && GGC_LOGIC_ENV("GGC_RA3_MOVE14_OLD")[0] == '1';
		const bool brakeSteps = !move14Old && (Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising);
		if (brakeSteps)
		{
			const float steps = ceilf(brakeS * 15.0f);
			brake = steps >= 1.0f ? speed * 15.0f / steps : 0.0f;
		}

		loco->m_maxSpeed = velocityToPerFrame(speed);
		loco->m_maxSpeedDamaged = velocityToPerFrame(speed * (damagedPct > 0.0f ? damagedPct : 1.0f));
		loco->m_maxTurnRate = degPerSecToRadPerFrame(turnRate);
		loco->m_maxTurnRateDamaged = degPerSecToRadPerFrame(turnRateDamaged);
		loco->m_acceleration = accelToPerFrameSq(accel);
		loco->m_accelerationDamaged = accelToPerFrameSq(accel);
		if (brake > 0.0f)
			loco->m_braking = accelToPerFrameSq(brake);
		loco->m_minTurnSpeed = velocityToPerFrame(speed * f("MinTurnSpeed"));
		loco->m_behaviorZ = engineZ;

		if (!air && zName && strcmp(zName, "SURFACE_RELATIVE_HEIGHT") == 0 &&
			((waterBit >= 0 && ((surfaces >> waterBit) & 1u) != 0) ||
			 (deepWaterBit >= 0 && ((surfaces >> deepWaterBit) & 1u) != 0)))
		{
			loco->m_ra3StandsOnWater = TRUE;
		}

		if (seaLevel && f("PreferredHeight") != 0.0f)
			loco->m_preferredHeight = iniQuantizeNum(f("PreferredHeight"));
		if (seaLevel)
		{
			const float takeOffAndLanding = f("TakeOffAndLandingSpeed");
			if (zName && strcmp(zName, "SEA_LEVEL_SMOOTH_Z") == 0 && takeOffAndLanding > 0.0f)
				loco->m_seaLevelZSpeed = velocityToPerFrame(takeOffAndLanding * 15.0f);
			if (t.has("ResubmergeDelay"))
			{
				const float delayMs = iniQuantizeNum(f("ResubmergeDelay") * 1000.0f);
				const UnsignedInt uMs = delayMs > 0.0f ? (UnsignedInt)delayMs : 0u;
				loco->m_resubmergeDelay = (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)uMs));
			}
			if (t.has("ResubmergeDelay") && (Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising))
				loco->m_ra3ResubmergeDelaySeconds = f("ResubmergeDelay");
			if (f("WaterSurfaceHeightOffset") != 0.0f)
				loco->m_ra3WaterSurfaceOffset = iniQuantizeNum(f("WaterSurfaceHeightOffset"));
			if (zName && strcmp(zName, "SEA_LEVEL_SMOOTH_Z") == 0)
				loco->m_ra3SmoothZ = TRUE;
			if (zName && strcmp(zName, "SEA_LEVEL_SMOOTH_Z") == 0 &&
				(Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising))
			{
				loco->m_ra3SeaStepSpeed = t.getFloat("TakeOffAndLandingSpeed");
				loco->m_ra3SeaStepDelta = t.getFloat("TakeOffAndLandingSlowDownDelta");
				loco->m_ra3SeaStepTime = t.getFloat("TakeOffAndLandingSlowDownTime", 2.0f);
				if (t.getBool("EasingTakeOffAndLanding"))
					loco->m_ra3SeaStepEasing = t.getFloat("EasingPercentage");
				loco->m_ra3SeaDamping = t.getFloat("PreferredHeightDamping", 1.0f);
				loco->m_ra3SeaMinZ = t.getFloat("AbsoluteMinHeightWorldSpace", -1000.0f);
			}
			const bool seaFrictionOld = GGC_LOGIC_ENV("GGC_RA3_SEA_FRICTION_OLD") && GGC_LOGIC_ENV("GGC_RA3_SEA_FRICTION_OLD")[0] == '1';
			if (!air && !seaFrictionOld)
				loco->m_apply2DFrictionWhenAirborne = TRUE;
		}

		if (air)
		{
			const float kRa3Gravity = 64.0f * gravityMult;
			const float lift = f("Lift");
			const float liftDamaged = f("LiftDamaged");
			if (f("PreferredHeight") != 0.0f)
				loco->m_preferredHeight = iniQuantizeNum(f("PreferredHeight"));
			if (f("PreferredHeightDamping") > 0.0f)
				loco->m_preferredHeightDamping = iniQuantizeNum(f("PreferredHeightDamping"));
			loco->m_lift = accelToPerFrameSq(lift * kRa3Gravity);
			loco->m_liftDamaged = accelToPerFrameSq((liftDamaged > 0.0f ? liftDamaged : lift) * kRa3Gravity);
			loco->m_allowMotiveForceWhileAirborne = TRUE;
			loco->m_apply2DFrictionWhenAirborne = TRUE;
			if (t.has("AirborneTargetingHeight"))
				loco->m_airborneTargetingHeight = t.getInt("AirborneTargetingHeight");
			if (f("MinSpeed") > 0.0f && !squadHovers)
				loco->m_minSpeed = velocityToPerFrame(speed * std::min(f("MinSpeed"), 1.0f));
			if (f("CirclingRadius") != 0.0f && !squadHovers)
				loco->m_circlingRadius = iniQuantizeNum(f("CirclingRadius"));
			const bool circlingSpeedOld = GGC_LOGIC_ENV("GGC_RA3_CIRCLING_SPEED_OLD") && GGC_LOGIC_ENV("GGC_RA3_CIRCLING_SPEED_OLD")[0] == '1';
			if (f("CirclingSpeed") > 0.0f && !squadHovers && !circlingSpeedOld)
				loco->m_ra3CirclingSpeed = iniQuantizeNum(f("CirclingSpeed"));
			if (f("AttackPathTrailDistance") > 0.0f)
				loco->m_ra3AttackPathTrailDistance = iniQuantizeNum(f("AttackPathTrailDistance"));
			if (t.has("AttackPathTrailDistanceMinScale"))
				loco->m_ra3AttackPathTrailMinScale = iniQuantizeNum(f("AttackPathTrailDistanceMinScale"));
			if (t.has("AttackPathTrailDistanceMaxScale"))
				loco->m_ra3AttackPathTrailMaxScale = iniQuantizeNum(f("AttackPathTrailDistanceMaxScale"));
			if (f("TakeOffAndLandingSpeed") > 0.0f)
			{
				loco->m_ra3TakeOffAndLandingSpeed = velocityToPerFrame(f("TakeOffAndLandingSpeed") * 15.0f);
				loco->m_ra3TakeOffAndLandingSlowDownDelta = iniQuantizeNum(f("TakeOffAndLandingSlowDownDelta"));
				loco->m_ra3TakeOffAndLandingSlowDownTime = iniQuantizeNum(f("TakeOffAndLandingSlowDownTime"));
				if (b("EasingTakeOffAndLanding"))
					loco->m_ra3TakeOffAndLandingEasing = percentToReal(f("EasingPercentage"));
			}
		}

		const bool liftOnly = air && Sage::structuredGame(Sage::currentGame()) && f("Lift") <= 1.0f && zName &&
			strcmp(zName, "SURFACE_RELATIVE_HEIGHT") == 0;
		const bool hasWaterFx = !item.waterTransitionFxName.empty();
		if (hasWaterFx && TheFXListStore)
			loco->m_ra3WaterTransitionFX = TheFXListStore->findFXList(item.waterTransitionFxName.c_str());
		if ((b("EasingTakeOffAndLanding") || liftOnly || (hasWaterFx && air)) && f("TakeOffAndLandingSpeed") > 0.0f && engineZ != Z_SEA_LEVEL)
		{
			loco->m_takeOffAndLandingSpeed = velocityToPerFrame(f("TakeOffAndLandingSpeed") * 15.0f);
			if (f("EasingPercentage") > 0.0f)
				loco->m_takeOffAndLandingEasing = percentToReal(f("EasingPercentage"));
			const bool takeOffSlowOld = GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_SLOWDOWN_OLD") && GGC_LOGIC_ENV("GGC_RA3_TAKEOFF_SLOWDOWN_OLD")[0] == '1';
			if (!air && Sage::currentGame() == Sage::Game::RedAlert3 && !takeOffSlowOld)
			{
				loco->m_ra3TakeOffAndLandingSlowDownDelta = iniQuantizeNum(f("TakeOffAndLandingSlowDownDelta"));
				loco->m_ra3TakeOffAndLandingSlowDownTime = iniQuantizeNum(f("TakeOffAndLandingSlowDownTime"));
			}
		}
		if (f("EasingPercentage") > 0.0f)
			loco->m_ra3EasingRaw = f("EasingPercentage");

		loco->m_appearance = engineApp;
		const bool startTurnOld = GGC_LOGIC_ENV("GGC_RA3_STARTTURN_OLD") && GGC_LOGIC_ENV("GGC_RA3_STARTTURN_OLD")[0] == '1';
		if (!startTurnOld && !air && (Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising) &&
			b("ReorientIfTurnTooSharp") && f("SlowTurnRadius") == 0.0f)
		{
			loco->m_ra3ReorientAtStart = TRUE;
		}

		if (Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising)
		{
			loco->m_ra3Surfaces = surfaces;
			loco->m_ra3FastTurnRadius = f("FastTurnRadius");
			loco->m_ra3SlowTurnRadius = f("SlowTurnRadius");
			loco->m_ra3MinRandomTurnRadiusScale = t.getFloat("MinRandomTurnRadiusScale", 1.0f);
			loco->m_ra3MaxRandomTurnRadiusScale = t.getFloat("MaxRandomTurnRadiusScale", 1.0f);
			loco->m_ra3MaxTurnWithoutReform = t.getFloat("MaxTurnWithoutReform", 2.0f * kSagePi);
			loco->m_ra3TurnThresholdHS = t.getFloat("TurnThresholdHS", kSagePi);
			loco->m_ra3MinSpeed = f("MinSpeed");
			loco->m_ra3AccelerationSeconds = t.getFloat("AccelerationSeconds", 1.0f);
			loco->m_ra3BrakingSeconds = t.getFloat("BrakingSeconds", 1.0f);
			loco->m_ra3TurnWhileMoving = t.getBool("TurnWhileMoving", true) ? TRUE : FALSE;
			if (app)
			{
				const int appIdx = indexInList(app, kRA3LocomotorAppearanceNames);
				if (appIdx >= 0)
					loco->m_ra3Appearance = appIdx;
			}
			const Sage::TokenObject jet = t.object("JetLocomotorData");
			if (jet.valid() && jet.has("AttackPathStartRunDistance"))
				loco->m_ra3AttackPathStartRunDistance = jet.getFloat("AttackPathStartRunDistance");
			if (zName)
			{
				const int zIdx = indexInList(zName, kRA3LocoZNames);
				if (zIdx >= 0)
					loco->m_ra3BehaviorZ = zIdx;
			}
			loco->m_ra3CanMoveBackward = b("CanMoveBackward") ? TRUE : FALSE;
			loco->m_ra3ReorientIfTurnTooSharp = b("ReorientIfTurnTooSharp") ? TRUE : FALSE;
			loco->m_ra3ClampOrientationToPathTangent = b("ClampOrientationToPathTangent") ? TRUE : FALSE;
			loco->m_ra3TurnTimeSeconds = t.getFloat("TurnTimeSeconds", 1.0f);
			loco->m_ra3TurnTimeDamagedSeconds = t.getFloat("TurnTimeDamagedSeconds", 0.0f);
			loco->m_ra3TurnThreshold = t.getFloat("TurnThreshold", kSagePi / 12.0f);
			loco->m_ra3TurnPivotOffset = f("TurnPivotOffset");
			loco->m_ra3BackingUpSpeed = t.getFloat("BackingUpSpeed", 0.75f);
			loco->m_ra3BackingUpStopWhenTurning = b("BackingUpStopWhenTurning") ? TRUE : FALSE;
			loco->m_ra3BackingUpDistanceMin = f("BackingUpDistanceMin");
			loco->m_ra3BackingUpDistanceMax = f("BackingUpDistanceMax");
			loco->m_ra3BackingUpAngle = t.getFloat("BackingUpAngle", 0.5f);
			loco->m_ra3AccDecTrigger = t.getFloat("AccDecTrigger", 0.5f);
			loco->m_ra3WalkDistance = f("WalkDistance");
			loco->m_ra3CirclingRadius = f("CirclingRadius");
			loco->m_ra3LateralRollFactor = t.getFloat("LateralVelocityRollFactor", 0.0f);
			loco->m_ra3UniformAxialDamping = t.getFloat("UniformAxialDamping", 1.0f);
		}

		const bool shipTurnOld = GGC_LOGIC_ENV("GGC_RA3_SHIP_TURN_OLD") && GGC_LOGIC_ENV("GGC_RA3_SHIP_TURN_OLD")[0] == '1';
		if (!air && engineApp == LOCO_HOVER && !shipTurnOld)
		{
			loco->m_ra3TurnSlowdown = TRUE;
			if (b("ClampOrientationToPathTangent"))
				loco->m_ra3ClampToPathTangent = TRUE;
		}
		loco->m_accelPitchLimit = degToRad(f("AccelPitchLimit") * 180.0f / kSagePi);
		loco->m_pitchStiffness = iniQuantizeNum(f("PitchStiffness"));
		loco->m_rollStiffness = iniQuantizeNum(f("RollStiffness"));
		loco->m_pitchDamping = iniQuantizeNum(f("PitchDamping"));
		loco->m_rollDamping = iniQuantizeNum(f("RollDamping"));
		loco->m_forwardAccelCoef = iniQuantizeNum(f("ForwardAccelerationPitchFactor"));
		loco->m_lateralAccelCoef = iniQuantizeNum(f("LateralAccelerationRollFactor"));
		loco->m_turnPivotOffset = iniQuantizeNum(std::max(-1.0f, std::min(1.0f, f("TurnPivotOffset"))));
		loco->m_hasSuspension = b("HasSuspension") ? TRUE : FALSE;
		if ((Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising) && b("UseTerrainSmoothing"))
			loco->m_ra3UseTerrainSmoothing = TRUE;
		loco->m_canMoveBackward = b("CanMoveBackward") ? TRUE : FALSE;
		if (b("LocomotorWorksWhenDead"))
			loco->m_ra3LocomotorWorksWhenDead = TRUE;
		if (b("CanReverseMove"))
		{
			loco->m_ra3CanReverseMove = TRUE;
			loco->m_ra3ReverseMoveSpeed = percentToReal(t.getFloat("ReverseMoveSpeed", 0.75f));
		}

		{
			const std::vector<uint32_t> stWords = t.getFlags("ActiveObjectStatus", Sage::ObjectStatusWords);
			std::vector<AsciiString> activeSt;
			for (const Sage::EnumName *e = Sage::ObjectStatusNames; e->name; ++e)
			{
				if (flagBitSet(stWords, e->value) && strcmp(e->name, "SUBMERGED") != 0 && strcmp(e->name, "SURFACED") != 0)
					activeSt.push_back(AsciiString(e->name));
			}
			if (!activeSt.empty())
				loco->m_ra3ActiveStatus = std::move(activeSt);

			const std::vector<uint32_t> mcWords = t.getFlags("ActiveModelConditions", Sage::ModelConditionWords);
			ModelConditionFlags mcFlags;
			bool hadOverWater = false;
			for (const Sage::EnumName *e = Sage::ModelConditionNames; e->name; ++e)
			{
				if (!flagBitSet(mcWords, e->value))
					continue;
				if (opt.knowsModelCondition && !opt.knowsModelCondition(e->name))
					continue;
				if (strcmp(e->name, "OVER_WATER") == 0)
				{
					hadOverWater = true;
					continue;
				}
				const Int bit = ModelConditionFlags::getSingleBitFromName(e->name);
				if (bit >= 0)
					mcFlags.set(bit, TRUE);
			}
			if (mcFlags.any())
				loco->m_ra3ActiveModelConditions = mcFlags;
			if (hadOverWater)
				loco->m_ra3ActiveOverWater = TRUE;
		}

		if (Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising)
		{
			if (t.has("AirborneTargetingHeight"))
				loco->m_ra3AirborneTargetingHeight = t.getInt("AirborneTargetingHeight");
			const std::vector<uint32_t> forbWords = t.getFlags("ForbiddenObjectStatus", Sage::ObjectStatusWords);
			std::vector<AsciiString> forbSt;
			for (const Sage::EnumName *e = Sage::ObjectStatusNames; e->name; ++e)
			{
				if (flagBitSet(forbWords, e->value))
					forbSt.push_back(AsciiString(e->name));
			}
			if (!forbSt.empty())
				loco->m_ra3LocoForbiddenStatus = std::move(forbSt);
		}

		if ((Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising) && ra3LocoXsdBindOn())
		{
			const float accelPitchDeg = t.getFloat("AccelPitchLimit") * 180.0f / kSagePi;
			if (accelPitchDeg != 0.0f)
				loco->m_decelPitchLimit = degToRad(accelPitchDeg);
			if (t.getBool("DontNegateDeceleratePitchFactor"))
				loco->m_ra3DontNegateDecelPitch = TRUE;
			const float bounceDeg = t.getFloat("BounceKick") * 180.0f / kSagePi;
			if (bounceDeg != 0.0f)
				loco->m_bounceKick = degPerSecToRadPerFrame(bounceDeg);
			if (t.getFloat("PitchByZVelCoef") != 0.0f)
				loco->m_pitchByZVelCoef = t.getFloat("PitchByZVelCoef");
			if (t.getFloat("ForwardVelocityPitchFactor") != 0.0f)
				loco->m_forwardVelCoef = t.getFloat("ForwardVelocityPitchFactor");
			const float wheelTurnDeg = t.getFloat("WheelTurnAngle") * 180.0f / kSagePi;
			if (wheelTurnDeg != 0.0f)
				loco->m_wheelTurnAngle = degToRad(wheelTurnDeg);
			if (t.getFloat("MaximumWheelExtension") != 0.0f)
				loco->m_maximumWheelExtension = t.getFloat("MaximumWheelExtension");
			if (t.getFloat("MaximumWheelCompression") != 0.0f)
				loco->m_maximumWheelCompression = t.getFloat("MaximumWheelCompression");
			if (t.getFloat("RudderCorrectionDegree") != 0.0f)
				loco->m_rudderCorrectionDegree = t.getFloat("RudderCorrectionDegree");
			if (t.getFloat("RudderCorrectionRate") != 0.0f)
				loco->m_rudderCorrectionRate = t.getFloat("RudderCorrectionRate");
			if (t.getFloat("ElevatorCorrectionDegree") != 0.0f)
				loco->m_elevatorCorrectionDegree = t.getFloat("ElevatorCorrectionDegree");
			if (t.getFloat("ElevatorCorrectionRate") != 0.0f)
				loco->m_elevatorCorrectionRate = t.getFloat("ElevatorCorrectionRate");
			if (t.getFloat("AeleronCorrectionDegree") != 0.0f)
				loco->m_ra3AeleronCorrectionDegree = t.getFloat("AeleronCorrectionDegree");
			if (t.getFloat("AeleronCorrectionRate") != 0.0f)
				loco->m_ra3AeleronCorrectionRate = t.getFloat("AeleronCorrectionRate");
			if (const Sage::Asset *bktm = resolveTypedRef(t, "BounceKickTerrainMap", "BounceKickTerrainMapping", opt))
			{
				if (bktm->data && bktm->size >= 12)
				{
					const uint32_t cnt = bktm->u32(4);
					const uint32_t off = bktm->u32(8);
					if (cnt > 0 && (uint64_t)off + (uint64_t)cnt * 8 <= bktm->size)
					{
						loco->m_ra3BounceKickTerrainMap.clear();
						for (uint32_t i = 0; i < cnt; ++i)
						{
							LocomotorTemplate::RA3BounceKickTerrainEntry entry;
							entry.terrainClass = (Int)(int32_t)bktm->u32(off + i * 8);
							float mult = 1.0f;
							memcpy(&mult, bktm->data + off + i * 8 + 4, 4);
							entry.multiplier = mult;
							loco->m_ra3BounceKickTerrainMap.push_back(entry);
						}
					}
				}
			}
			loco->m_ra3LookAheadMult = t.getFloat("LookAheadMult", 1.0f);
			loco->m_ra3AbsoluteMinHeightWorldSpace = t.getFloat("AbsoluteMinHeightWorldSpace", -1000.0f);
			if (t.getFloat("SpeedBasedHeightOffset") != 0.0f)
				loco->m_ra3SpeedBasedHeightOffset = t.getFloat("SpeedBasedHeightOffset");
			if (t.getFloat("PreferredAttackHeight") != 0.0f)
				loco->m_ra3PreferredAttackHeight = t.getFloat("PreferredAttackHeight");
			if (t.getFloat("PreferredHeightPitchingEpsilon", 10.0f) != 10.0f)
				loco->m_ra3PreferredHeightPitchingEpsilon = t.getFloat("PreferredHeightPitchingEpsilon", 10.0f);
			if (t.getBool("BrakeBeforeReorienting"))
				loco->m_ra3BrakeBeforeReorienting = TRUE;
			if (t.has("IgnoreLowSpeedAngleMultiplier") && t.getBool("IgnoreLowSpeedAngleMultiplier"))
				loco->m_ra3IgnoreLowSpeedAngleMultiplier = TRUE;
			const Sage::TokenObject jld = t.object("JetLocomotorData");
			if (jld.valid())
			{
				const std::vector<uint32_t> opts = jld.getFlags("Options", 1);
				if (!opts.empty() && (opts[0] & 1u) != 0)
					loco->m_ra3JetNoCircleWhileUsingSpecialPower = TRUE;
				if (jld.getFloat("AttackPathClimbDistance") != 0.0f)
					loco->m_ra3AttackPathClimbDistance = jld.getFloat("AttackPathClimbDistance");
				if (jld.getFloat("AttackPathDiveDistanceStart") != 0.0f)
					loco->m_ra3AttackPathDiveDistanceStart = jld.getFloat("AttackPathDiveDistanceStart");
				if (jld.getFloat("AttackPathDiveDistanceEnd") != 0.0f)
					loco->m_ra3AttackPathDiveDistanceEnd = jld.getFloat("AttackPathDiveDistanceEnd");
			}
		}

		loco->validate();
		if (!isOverride)
			TheLocomotorStore->m_locomotorTemplates[namekey] = loco;
	}
}

void SageBinaryBinder::bindFXLists(const Sage::ImportResult &r)
{
	if (!TheFXListStore || r.binaryFXLists.empty())
		return;
	for (const Sage::BinaryFXListItem &item : r.binaryFXLists)
		TheFXListStore->bindRA3FXList(item.name.c_str(), (UnsignedInt)item.fxListId, item.playEvenIfShrouded ? TRUE : FALSE);
}

void SageBinaryBinder::bindWeapons(const Sage::ImportResult &r)
{
	if (!TheWeaponStore || r.binaryWeapons.empty())
		return;
	for (const Sage::BinaryWeaponItem &item : r.binaryWeapons)
		TheWeaponStore->bindFromSageBinary(item);
}

void SageBinaryBinder::bindOCLs(const Sage::ImportResult &r)
{
	if (!TheObjectCreationListStore || r.binaryOCLs.empty())
		return;
	for (const Sage::BinaryOCLItem &item : r.binaryOCLs)
		TheObjectCreationListStore->bindFromSageBinary(item);
}

void SageBinaryBinder::bindCommands(const std::vector<Sage::BinaryCommandButtonItem> &buttons,
                                    const std::vector<Sage::BinaryCommandSetItem> &sets)
{
	if (!TheControlBar)
		return;
	for (const Sage::BinaryCommandButtonItem &b : buttons)
	{
		const AsciiString name(b.name.c_str());
		CommandButton *button = TheControlBar->findNonConstCommandButton(name);
		if (!button)
			button = TheControlBar->newCommandButton(name);
		if (!button)
			continue;
		switch (b.kind)
		{
		case Sage::BinaryCommandButtonItem::CMD_OBJECT_UPGRADE:
			button->m_command = GUI_COMMAND_OBJECT_UPGRADE;
			button->m_upgradeTemplate = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(AsciiString(b.targetName.c_str())) : nullptr;
			break;
		case Sage::BinaryCommandButtonItem::CMD_PLAYER_UPGRADE:
			button->m_command = GUI_COMMAND_PLAYER_UPGRADE;
			button->m_upgradeTemplate = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(AsciiString(b.targetName.c_str())) : nullptr;
			break;
		case Sage::BinaryCommandButtonItem::CMD_DOZER_CONSTRUCT:
			button->m_command = GUI_COMMAND_DOZER_CONSTRUCT;
			button->m_thingTemplate = TheThingFactory ? TheThingFactory->findTemplate(AsciiString(b.targetName.c_str())) : nullptr;
			break;
		case Sage::BinaryCommandButtonItem::CMD_UNIT_BUILD:
		default:
			button->m_command = GUI_COMMAND_UNIT_BUILD;
			button->m_thingTemplate = TheThingFactory ? TheThingFactory->findTemplate(AsciiString(b.targetName.c_str())) : nullptr;
			break;
		}
	}
	for (const Sage::BinaryCommandSetItem &s : sets)
	{
		const AsciiString name(s.name.c_str());
		CommandSet *commandSet = TheControlBar->findNonConstCommandSet(name);
		if (!commandSet)
			commandSet = TheControlBar->newCommandSet(name);
		else
		{
			for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
				commandSet->m_command[i] = nullptr;
		}
		if (!commandSet)
			continue;
		for (const auto &entry : s.slots)
		{
			const Int slot = entry.first;
			if (slot >= 1 && slot <= MAX_COMMANDS_PER_SET)
				commandSet->m_command[slot - 1] = TheControlBar->findCommandButton(AsciiString(entry.second.c_str()));
		}
	}
}

namespace
{

const char *const kBinderDeathNames[] =
{
	"NORMAL", "NONE", "CRUSHED", "BURNED", "EXPLODED", "POISONED", "TOPPLED", "FLOODED",
	"SUICIDED", "LASERED", "DETONATED", "SPLATTED", "POISONED_BETA", "EXTRA_2", "EXTRA_3", "EXTRA_4",
	"EXTRA_5", "EXTRA_6", "EXTRA_7", "EXTRA_8", "POISONED_GAMMA", "ELECTROCUTED", "STABBED", "IRRADIATED",
	"BITTEN", "CATALYST", "SHATTERED", "FADED", "INTERNAL_DESTRUCTION", "KNOCKBACK", "SUPERNATURAL", "PRODUCTION_CANCELLED",
	nullptr
};
static_assert(ARRAY_SIZE(kBinderDeathNames) == DEATH_NUM_TYPES + 1, "Incorrect death names array size");

const char *const kBinderWeaponSlotNames[] =
{
	"PRIMARY", "SECONDARY", "TERTIARY",
	"RA3_SLOT4", "RA3_SLOT5", "RA3_SLOT6", "RA3_SLOT7", "RA3_SLOT8",
	"RA3_SLOT9", "RA3_SLOT10", "RA3_SLOT11", "RA3_SLOT12",
	nullptr
};

const char *const kBinderLocomotorSetNames[] =
{
	"SET_NORMAL", "SET_NORMAL_UPGRADED", "SET_FREEFALL", "SET_WANDER", "SET_PANIC",
	"SET_TAXIING", "SET_SUPERSONIC", "SET_SLUGGISH", "SET_ATTACKING",
	"SET_EXITING_PRODUCTION", "SET_SPECIALABILITY_ACTIVE",
	nullptr
};
static_assert(ARRAY_SIZE(kBinderLocomotorSetNames) == LOCOMOTORSET_COUNT + 1, "Incorrect locomotor set array size");

const char *const kBinderRA3KindOfExtraNames[] =
{
	"MOVE_FOR_NOONE", "PATH_THROUGH_INFANTRY", "HORDE", "PATH_THROUGH_EACH_OTHER", "OPTIMIZED_PROP", "OPTIMIZED_SOUND",
	"COMMANDO", "CAN_PLACE_CHARGE", "SNIPER", "CRUSHABLE_OBSTACLE", "CRUSHABLE_BUILDING", "SIMPLE_OBJECT_PROP",
	"WALL_PIECE", "CLASSIFY_ENTIRE_FOOTPRINT", "SCALEABLE_WALL", "CAN_BUILD_ON_WATER", "CAN_BUILD_ON_DEEP_WATER",
	"DO_NOT_CLASSIFY", "WALL_HUB", "DEBRIS", "CAN_CAPTURE", "EXPANSION_UNIT", "ORE_NODE", "LIMITED_PRODUCTION_AIRCRAFT",
	"PATH_THROUGH_ENEMY_VEHICLES", "AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED",
	nullptr
};

Int mapTTAudioFieldIndex(const std::string &name)
{
	struct Entry { const char *key; Int idx; };
	static const Entry kTable[] = {
		{ "VoiceSelect", TTAUDIO_voiceSelect },
		{ "VoiceGroupSelect", TTAUDIO_voiceGroupSelect },
		{ "VoiceMove", TTAUDIO_voiceMove },
		{ "VoiceAttack", TTAUDIO_voiceAttack },
		{ "VoiceEnter", TTAUDIO_voiceEnter },
		{ "VoiceFear", TTAUDIO_voiceFear },
		{ "VoiceSelectElite", TTAUDIO_voiceSelectElite },
		{ "VoiceCreated", TTAUDIO_voiceCreated },
		{ "VoiceTaskUnable", TTAUDIO_voiceTaskUnable },
		{ "VoiceTaskComplete", TTAUDIO_voiceTaskComplete },
		{ "VoiceMeetEnemy", TTAUDIO_voiceMeetEnemy },
		{ "VoiceGarrison", TTAUDIO_voiceGarrison },
#ifdef ALLOW_SURRENDER
		{ "VoiceSurrender", TTAUDIO_voiceSurrender },
#endif
		{ "VoiceDefect", TTAUDIO_voiceDefect },
		{ "VoiceAttackSpecial", TTAUDIO_voiceAttackSpecial },
		{ "VoiceAttackAir", TTAUDIO_voiceAttackAir },
		{ "VoiceGuard", TTAUDIO_voiceGuard },
		{ "SoundMoveStart", TTAUDIO_soundMoveStart },
		{ "SoundMoveStartDamaged", TTAUDIO_soundMoveStartDamaged },
		{ "SoundMoveLoop", TTAUDIO_soundMoveLoop },
		{ "SoundMoveLoopDamaged", TTAUDIO_soundMoveLoopDamaged },
		{ "SoundAmbient", TTAUDIO_soundAmbient },
		{ "SoundAmbientDamaged", TTAUDIO_soundAmbientDamaged },
		{ "SoundAmbientReallyDamaged", TTAUDIO_soundAmbientReallyDamaged },
		{ "SoundAmbientRubble", TTAUDIO_soundAmbientRubble },
		{ "SoundStealthOn", TTAUDIO_soundStealthOn },
		{ "SoundStealthOff", TTAUDIO_soundStealthOff },
		{ "SoundCreated", TTAUDIO_soundCreated },
		{ "SoundOnDamaged", TTAUDIO_soundOnDamaged },
		{ "SoundOnReallyDamaged", TTAUDIO_soundOnReallyDamaged },
		{ "SoundEnter", TTAUDIO_soundEnter },
		{ "SoundExit", TTAUDIO_soundExit },
		{ "SoundPromotedVeteran", TTAUDIO_soundPromotedVeteran },
		{ "SoundPromotedElite", TTAUDIO_soundPromotedElite },
		{ "SoundPromotedHero", TTAUDIO_soundPromotedHero },
		{ "SoundFallingFromPlane", TTAUDIO_soundFalling },
	};
	for (size_t i = 0; i < ARRAY_SIZE(kTable); ++i)
		if (name == kTable[i].key)
			return kTable[i].idx;
	return -1;
}

GeometryType mapGeometryType(const std::string &typeName)
{
	if (typeName == "BOX")
		return GEOMETRY_BOX;
	if (typeName == "CYLINDER")
		return GEOMETRY_CYLINDER;
	return GEOMETRY_SPHERE;
}

DeathTypeFlags parseDeathTypeFlagsSpec(const std::string &spec)
{
	DeathTypeFlags flags = DEATH_TYPE_FLAGS_ALL;
	size_t p = 0;
	while (p < spec.size())
	{
		while (p < spec.size() && spec[p] == ' ')
			++p;
		size_t e = p;
		while (e < spec.size() && spec[e] != ' ')
			++e;
		if (e > p)
		{
			const std::string tok = spec.substr(p, e - p);
			if (_stricmp(tok.c_str(), "ALL") == 0)
				flags = DEATH_TYPE_FLAGS_ALL;
			else if (_stricmp(tok.c_str(), "NONE") == 0)
				flags = DEATH_TYPE_FLAGS_NONE;
			else if (tok[0] == '+')
			{
				const int dt = indexInList(tok.c_str() + 1, kBinderDeathNames);
				if (dt >= 0)
					flags = setDeathTypeFlag(flags, (DeathType)dt);
			}
			else if (tok[0] == '-')
			{
				const int dt = indexInList(tok.c_str() + 1, kBinderDeathNames);
				if (dt >= 0)
					flags = clearDeathTypeFlag(flags, (DeathType)dt);
			}
		}
		p = e;
	}
	return flags;
}

void bindDieMuxData(const Sage::BinaryDieMuxSpec &src, DieMuxData &dst)
{
	if (!src.deathTypesSpec.empty())
		dst.m_deathTypes = parseDeathTypeFlagsSpec(src.deathTypesSpec);
	if (!src.veterancyLevelsSpec.empty())
	{
		VeterancyLevelFlags vflags = VETERANCY_LEVEL_FLAGS_ALL;
		size_t p = 0;
		while (p < src.veterancyLevelsSpec.size())
		{
			while (p < src.veterancyLevelsSpec.size() && src.veterancyLevelsSpec[p] == ' ')
				++p;
			size_t e = p;
			while (e < src.veterancyLevelsSpec.size() && src.veterancyLevelsSpec[e] != ' ')
				++e;
			if (e > p)
			{
				const std::string tok = src.veterancyLevelsSpec.substr(p, e - p);
				if (_stricmp(tok.c_str(), "ALL") == 0)
					vflags = VETERANCY_LEVEL_FLAGS_ALL;
				else if (_stricmp(tok.c_str(), "NONE") == 0)
					vflags = VETERANCY_LEVEL_FLAGS_NONE;
				else if (tok[0] == '+')
				{
					const int vl = indexInList(tok.c_str() + 1, TheVeterancyNames);
					if (vl >= 0)
						vflags = setVeterancyLevelFlag(vflags, (VeterancyLevel)vl);
				}
				else if (tok[0] == '-')
				{
					const int vl = indexInList(tok.c_str() + 1, TheVeterancyNames);
					if (vl >= 0)
						vflags = clearVeterancyLevelFlag(vflags, (VeterancyLevel)vl);
				}
			}
			p = e;
		}
		dst.m_veterancyLevels = vflags;
	}
	if (!src.exemptStatus.empty())
	{
		dst.m_exemptStatus.clear();
		for (const std::string &s : src.exemptStatus)
		{
			const Int bit = ObjectStatusMaskType::getSingleBitFromName(s.c_str());
			if (bit >= 0)
				dst.m_exemptStatus.set((ObjectStatusTypes)bit);
		}
	}
	if (!src.requiredStatus.empty())
	{
		dst.m_requiredStatus.clear();
		for (const std::string &s : src.requiredStatus)
		{
			const Int bit = ObjectStatusMaskType::getSingleBitFromName(s.c_str());
			if (bit >= 0)
				dst.m_requiredStatus.set((ObjectStatusTypes)bit);
		}
	}
	for (const std::string &s : src.ra3ExemptStatus)
		dst.m_ra3ExemptStatus.push_back(AsciiString(s.c_str()));
	for (const std::string &s : src.ra3RequiredStatus)
		dst.m_ra3RequiredStatus.push_back(AsciiString(s.c_str()));
	for (const std::string &s : src.ra3UpgradeRequired)
		dst.m_ra3UpgradeRequired.push_back(AsciiString(s.c_str()));
	for (const std::string &s : src.ra3UpgradeForbidden)
		dst.m_ra3UpgradeForbidden.push_back(AsciiString(s.c_str()));
}

void bindUpgradeMuxData(const Sage::BinaryUpgradeMuxSpec &src, UpgradeMuxData &dst)
{
	if (!src.triggeredBy.empty())
		assignAsciiVec(src.triggeredBy, dst.m_activationUpgradeNames);
	if (!src.conflictsWith.empty())
		assignAsciiVec(src.conflictsWith, dst.m_conflictingUpgradeNames);
	if (!src.removesUpgrades.empty())
		assignAsciiVec(src.removesUpgrades, dst.m_removalUpgradeNames);
	if (!src.fxListUpgrade.empty() && TheFXListStore)
		dst.m_fxListUpgrade = TheFXListStore->findFXList(src.fxListUpgrade.c_str());
	if (src.requiresAllTriggers)
		dst.m_requiresAllTriggers = TRUE;
	if (src.ra3Permanent)
		dst.m_ra3Permanent = TRUE;
}

void bindModelConditions(const std::vector<std::string> &names, ModelConditionFlags &dst)
{
	dst.clear();
	for (const std::string &n : names)
	{
		const Int bit = ModelConditionFlags::getSingleBitFromName(n.c_str());
		if (bit >= 0)
			dst.set((ModelConditionFlagType)bit);
	}
}

void bindKindOfMask(const std::vector<std::string> &names, KindOfMaskType &dst)
{
	dst.clear();
	for (const std::string &n : names)
	{
		const Int bit = KindOfMaskType::getSingleBitFromName(n.c_str());
		if (bit >= 0)
			dst.set((KindOfType)bit);
	}
}

void bindSpecialPowerBaseData(const Sage::BinarySpecialPowerBaseSpec &src, SpecialPowerModuleData *dst)
{
	if (!src.specialPowerTemplate.empty() && TheSpecialPowerStore)
		dst->m_specialPowerTemplate = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerTemplate.c_str()));
	dst->m_updateModuleStartsAttack = src.updateModuleStartsAttack ? TRUE : FALSE;
	dst->m_startsPaused = src.startsPaused ? TRUE : FALSE;
	dst->m_startsReady = src.startsReady ? TRUE : FALSE;
	if (!src.initiateSound.empty())
	{
		if (_stricmp(src.initiateSound.c_str(), "NoSound") == 0)
			dst->m_initiateSound.setEventName(AsciiString::TheEmptyString);
		else
			dst->m_initiateSound.setEventName(AsciiString(src.initiateSound.c_str()));
		if (TheAudio)
			TheAudio->getInfoForAudioEvent(&dst->m_initiateSound);
	}
	dst->m_scriptedSpecialPowerOnly = src.scriptedSpecialPowerOnly ? TRUE : FALSE;
	if (!src.selfAttributeModifier.empty())
		dst->m_selfAttributeModifier = src.selfAttributeModifier.c_str();
	dst->m_ra3ReturnToProducer = src.ra3ReturnToProducer ? TRUE : FALSE;
	dst->m_ra3RecallUnits = src.ra3RecallUnits ? TRUE : FALSE;
	if (!src.ra3AreaModifier.empty())
		dst->m_ra3AreaModifier = src.ra3AreaModifier.c_str();
	if (src.ra3AreaModifierRange != 0.0f)
		dst->m_ra3AreaModifierRange = SageBinaryBinder::iniQuantizeNum(src.ra3AreaModifierRange);
	if (!src.ra3AreaModifierAffects.empty())
		assignAsciiVec(src.ra3AreaModifierAffects, dst->m_ra3AreaModifierAffects);
	if (src.hasRA3SelfOpacity)
		dst->m_ra3SelfOpacity = SageBinaryBinder::iniQuantizeNum(src.ra3SelfOpacity);
	if (src.ra3SelfOpacityTimeMs != 0)
		dst->m_ra3SelfOpacityTime = SageBinaryBinder::msToFramesDuration(src.ra3SelfOpacityTimeMs);
	if (!src.ra3SetModelCondition.empty())
		dst->m_ra3SetModelCondition = src.ra3SetModelCondition.c_str();
	if (src.ra3SetModelConditionTimeMs != 0)
		dst->m_ra3SetModelConditionTime = SageBinaryBinder::msToFramesDuration(src.ra3SetModelConditionTimeMs);
	if (src.hasRA3DisabledTypesToIgnore)
	{
		dst->m_ra3DisabledTypesToIgnore.clear();
		for (const std::string &dn : src.ra3DisabledTypesToIgnore)
		{
			if (_stricmp(dn.c_str(), "NONE") == 0)
				continue;
			Int bit = DisabledMaskType::getSingleBitFromName(dn.c_str());
			if (bit < 0)
			{
				const std::string full = "DISABLED_" + dn;
				bit = DisabledMaskType::getSingleBitFromName(full.c_str());
			}
			if (bit >= 0)
				dst->m_ra3DisabledTypesToIgnore.set((DisabledType)bit, 1);
		}
	}
	if (!src.ra3LeechTrigger.empty())
		dst->m_ra3LeechTrigger = src.ra3LeechTrigger.c_str();
	if (!src.ra3LeechFrom.empty())
		dst->m_ra3LeechFrom = src.ra3LeechFrom.c_str();
	if (!src.ra3AreaModifierFilter.empty())
		dst->m_ra3AreaModifierFilter.parseString(src.ra3AreaModifierFilter.c_str());
	dst->m_ra3IgnoreTemporarilyBusy = src.ra3IgnoreTemporarilyBusy ? TRUE : FALSE;
	dst->m_ra3IdleWhenStarting = src.ra3IdleWhenStartingPower ? TRUE : FALSE;
	dst->m_ra3MaxAircraftToRecall = src.ra3MaxAircraftToRecall;
	dst->m_ra3PlayReturnVoice = src.ra3PlayReturnVoice ? TRUE : FALSE;
	dst->m_ra3ObjectFilterDistType = src.ra3ObjectFilterDistType;
	if (!src.ra3CanAffectFilter.empty())
	{
		dst->m_ra3CanAffectFilter.parseString(src.ra3CanAffectFilter.c_str());
		dst->m_ra3HasCanAffectFilter = TRUE;
	}
	if (!src.ra3SetModelCondition.empty())
		dst->m_ra3SetModelCondition = src.ra3SetModelCondition.c_str();
	if (src.ra3SetModelConditionTimeMs > 0)
		dst->m_ra3SetModelConditionTime = SageBinaryBinder::msToFramesDuration(src.ra3SetModelConditionTimeMs);
}

UnsignedInt abilityMsToFrames(uint32_t ms)
{
	const bool timingOld = GGC_LOGIC_ENV("GGC_RA3_ABILITY_TIMING_OLD") && GGC_LOGIC_ENV("GGC_RA3_ABILITY_TIMING_OLD")[0] == '1';
	if (!timingOld && TheGlobalData && TheGlobalData->m_ra3Only &&
		(Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising))
	{
		return ((UnsignedInt)ms * 15u / 1000u) * (UnsignedInt)(LOGICFRAMES_PER_SECOND / 15);
	}
	return SageBinaryBinder::msToFramesDuration(ms);
}

void bindAbilityOptions(const std::vector<uint32_t> &bits, UnsignedInt outWords[2])
{
	outWords[0] = outWords[1] = 0;
	for (uint32_t bit : bits)
	{
		if (bit < 64u)
			outWords[bit / 32u] |= (1u << (bit % 32u));
	}
}

void bindToggleStateLine(const std::string &line, RA3ToggleAbilityUpdateModuleData::State &st)
{
	size_t p = 0;
	while (p < line.size())
	{
		while (p < line.size() && line[p] == ' ')
			++p;
		size_t e = p;
		while (e < line.size() && line[e] != ' ')
			++e;
		if (e > p)
		{
			const std::string tok = line.substr(p, e - p);
			const char *token = tok.c_str();
			if (_strnicmp(token, "STATUS:", 7) == 0)
				st.statuses.push_back(AsciiString(token + 7));
			else if (_strnicmp(token, "CONDITION:", 10) == 0)
			{
				const Int bit = ModelConditionFlags::getSingleBitFromName(token + 10);
				if (bit >= 0)
					st.conditions.set(bit);
			}
			else if (_strnicmp(token, "ARMOR:", 6) == 0)
				st.armorSet = ArmorSetFlags::getSingleBitFromName(token + 6);
			else if (_strnicmp(token, "MODIFIER:", 9) == 0)
				st.modifier = token + 9;
			else if (_strnicmp(token, "SOUND:", 6) == 0)
				st.sound = token + 6;
			else if (_strnicmp(token, "LUA:", 4) == 0)
				st.luaEvent = token + 4;
			else if (_strnicmp(token, "DISABLED:", 9) == 0)
			{
				const char *dis = _stricmp(token + 9, "USER_PARALYZED") == 0 ? "PARALYZED" : token + 9;
				AsciiString name("DISABLED_");
				name.concat(dis);
				Int bit = DisabledMaskType::getSingleBitFromName(name.str());
				if (bit < 0)
					bit = DisabledMaskType::getSingleBitFromName(dis);
				if (bit >= 0)
					st.disabled.push_back(bit);
			}
			else if (_strnicmp(token, "SWITCHLOCO:", 11) == 0)
			{
				char buf[128];
				strncpy(buf, token + 11, sizeof(buf) - 1);
				buf[sizeof(buf) - 1] = 0;
				char *c1 = strchr(buf, ':');
				char *c2 = c1 ? strchr(c1 + 1, ':') : nullptr;
				if (c1 && c2)
				{
					*c1 = 0;
					*c2 = 0;
					const std::string setName = std::string("SET_") + buf;
					const int idx = indexInList(setName.c_str(), kBinderLocomotorSetNames);
					if (idx >= 0)
						st.ra3SwitchSet = idx;
					st.ra3SwitchMinHealth = (Real)atof(c1 + 1);
					const Int frames = atoi(c2 + 1);
					st.ra3SwitchFrames = frames > 0 ? (UnsignedInt)frames : 1u;
				}
			}
			else if (_strnicmp(token, "AIMODULE:", 9) == 0)
				st.ra3AIModule = token + 9;
			else if (_strnicmp(token, "GEOMETRY:", 9) == 0)
				st.activeGeometries.push_back(AsciiString(token + 9));
			else if (_stricmp(token, "WAKE:LOSEHEALTH") == 0)
				st.ra3WakeLoseHealth = TRUE;
			else if (_strnicmp(token, "LOCOMOTOR:", 10) == 0)
			{
				const std::string setName = std::string("SET_") + (token + 10);
				const int idx = indexInList(setName.c_str(), kBinderLocomotorSetNames);
				if (idx >= 0)
					st.locomotorSet = idx;
			}
		}
		p = e;
	}
}

void bindAIUpdateData(const Sage::BinaryAIUpdateSpec &src, ModuleData *md)
{
	AIUpdateModuleData *ai = static_cast<AIUpdateModuleData *>(md);
	static const char *const kAutoAcquireNames[] = { "YES", "STEALTHED", "NO", "NOTWHILEATTACKING", "ATTACK_BUILDINGS", nullptr };
	static const char *const kDynamicTargetTypeNames[] = { "NEVER", "ATTACK_MOVE", "AGGRESSIVE_STANCE", "ALWAYS", nullptr };

	for (int t = 0; t < MAX_TURRETS && t < 9; ++t)
	{
		const Sage::BinaryTurretSpec &ts = src.turrets[t];
		if (!ts.present)
			continue;
		TurretAIData *td = newInstance(TurretAIData);
		if (ts.hasTurnRate)
			td->m_turnRate = SageBinaryBinder::degPerSecToRadPerFrame(ts.turnRateDegPerSec);
		if (ts.hasPitchRate)
			td->m_pitchRate = SageBinaryBinder::degPerSecToRadPerFrame(ts.pitchRateDegPerSec);
		if (ts.hasNaturalAngle)
			td->m_naturalTurretAngle = SageBinaryBinder::degToRad(ts.naturalTurretAngleDeg);
		if (ts.hasNaturalPitch)
			td->m_naturalTurretPitch = SageBinaryBinder::degToRad(ts.naturalTurretPitchDeg);
		if (ts.hasFirePitch)
			td->m_firePitch = SageBinaryBinder::degToRad(ts.firePitchDeg);
		if (ts.hasMinPhysicalPitch)
			td->m_minPitch = SageBinaryBinder::degToRad(ts.minPhysicalPitchDeg);
		if (ts.hasGroundUnitPitch)
			td->m_groundUnitPitch = SageBinaryBinder::degToRad(ts.groundUnitPitchDeg);
		for (const auto &sw : ts.fireAngleSweeps)
		{
			const int wslot = indexInList(sw.first.c_str(), kBinderWeaponSlotNames);
			if (wslot >= 0 && wslot < WEAPONSLOT_COUNT)
				td->m_turretFireAngleSweep[wslot] = SageBinaryBinder::degToRad(sw.second);
		}
		for (const auto &sm : ts.sweepSpeedModifiers)
		{
			const int wslot = indexInList(sm.first.c_str(), kBinderWeaponSlotNames);
			if (wslot >= 0 && wslot < WEAPONSLOT_COUNT)
				td->m_turretSweepSpeedModifier[wslot] = SageBinaryBinder::iniQuantizeNum(sm.second);
		}
		for (const std::string &cws : ts.controlledWeaponSlots)
		{
			const int wslot = indexInList(cws.c_str(), kBinderWeaponSlotNames);
			if (wslot >= 0 && wslot < WEAPONSLOT_COUNT)
				td->m_turretWeaponSlots |= (1u << wslot);
		}
		if (ts.hasAllowsPitch)
			td->m_isAllowsPitch = ts.allowsPitch ? TRUE : FALSE;
		if (ts.hasMinIdleScanAngle)
			td->m_minIdleScanAngle = SageBinaryBinder::degToRad(ts.minIdleScanAngleDeg);
		if (ts.hasMaxIdleScanAngle)
			td->m_maxIdleScanAngle = SageBinaryBinder::degToRad(ts.maxIdleScanAngleDeg);
		if (ts.hasMinIdleScanInterval)
			td->m_minIdleScanInterval = SageBinaryBinder::msToFramesDuration(ts.minIdleScanIntervalMs);
		if (ts.hasMaxIdleScanInterval)
			td->m_maxIdleScanInterval = SageBinaryBinder::msToFramesDuration(ts.maxIdleScanIntervalMs);
		if (ts.hasRecenterTime)
			td->m_recenterTime = SageBinaryBinder::msToFramesDuration(ts.recenterTimeMs);
		if (ts.hasInitiallyDisabled)
			td->m_initiallyDisabled = ts.initiallyDisabled ? TRUE : FALSE;
		if (ts.hasFiresWhileTurning)
			td->m_firesWhileTurning = ts.firesWhileTurning ? TRUE : FALSE;
		if (ts.hasRA3IdleTurnRate)
			td->m_ra3IdleTurnRate = SageBinaryBinder::iniQuantizeNum(ts.ra3IdleTurnRate);
		if (ts.ra3HasMaxDeflection)
		{
			td->m_ra3DeflectionCW = SageBinaryBinder::iniQuantizeNum(ts.ra3DeflectionCWDeg) * PI / 180.0f;
			td->m_ra3DeflectionACW = SageBinaryBinder::iniQuantizeNum(ts.ra3DeflectionACWDeg) * PI / 180.0f;
			td->m_ra3Deflects = TRUE;
		}
		if (ts.hasRA3RecenterOutOfRange)
			td->m_ra3RecenterOutOfRange = ts.ra3RecenterOutOfRange ? TRUE : FALSE;
		for (const std::string &s : ts.ra3InvalidIdleScanStatus)
			td->m_ra3InvalidIdleScanStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : ts.ra3HardpointWeapons)
			td->m_ra3HardpointWeapons.push_back(AsciiString(s.c_str()));
		for (const std::string &s : ts.ra3TurretWeapons)
			td->m_ra3TurretWeapons.push_back(AsciiString(s.c_str()));
		if (ts.hasRA3BlindFireDistance)
			td->m_ra3BlindFireDistance = SageBinaryBinder::iniQuantizeNum(ts.ra3BlindFireDistance);
		if (ts.ra3SlotTurret != 0)
			td->m_ra3SlotTurret = ts.ra3SlotTurret;
		td->m_ra3PickOutOfArc = ts.ra3PickOutOfArc ? TRUE : FALSE;
		td->m_ra3DynOutOfRange = ts.ra3DynOutOfRange ? TRUE : FALSE;
		if (ts.hasRA3VisionMult)
			td->m_ra3VisionMult = SageBinaryBinder::iniQuantizeNum(ts.ra3VisionMult);
		if (ts.hasRA3ScanDelay)
			td->m_ra3ScanDelay = SageBinaryBinder::iniQuantizeNum(ts.ra3ScanDelay);
		td->m_ra3ActiveInAbility = ts.ra3ActiveInAbility ? TRUE : FALSE;
		td->m_ra3CheckVisionRange = ts.ra3CheckVisionRange ? TRUE : FALSE;
		if (!ts.ra3CompareList.empty())
			td->m_ra3CompareList = ts.ra3CompareList.c_str();
		for (const auto &vr : ts.ra3VisionRules)
		{
			TurretAIData::RA3TurretVisionRule rule;
			rule.mult = SageBinaryBinder::iniQuantizeNum(vr.first);
			if (!vr.second.empty())
				rule.filter.parseString(vr.second.c_str());
			td->m_ra3VisionRules.push_back(rule);
		}
		if (ts.hasRA3ForceRotateHull)
			td->m_ra3ForceRotateHull = ts.ra3ForceRotateHull ? TRUE : FALSE;
		ai->m_turretData[t] = td;
	}

	if (src.hasAutoAcquire)
	{
		UnsignedInt bits = 0;
		for (const std::string &tk : src.autoAcquireTokens)
		{
			const int idx = indexInList(tk.c_str(), kAutoAcquireNames);
			if (idx >= 0)
				bits |= (1u << idx);
		}
		ai->m_autoAcquireEnemiesWhenIdle = bits;
	}
	if (src.hasMoodAttackCheckRate)
		ai->m_moodAttackCheckRate = SageBinaryBinder::msToFramesDuration(src.moodAttackCheckRateMs);
	if (src.hasForbidPlayerCommands)
		ai->m_forbidPlayerCommands = src.forbidPlayerCommands ? TRUE : FALSE;
	if (src.hasTurretsLinked)
		ai->m_turretsLinked = src.turretsLinked ? TRUE : FALSE;
	if (src.hasRA3MachineMode)
		ai->m_ra3MachineMode = src.ra3MachineMode;
	if (src.hasRA3IdleScanDelay)
		ai->m_ra3IdleScanDelay = SageBinaryBinder::iniQuantizeNum(src.ra3IdleScanDelay);
	if (src.hasRA3ReacquireDelay)
		ai->m_ra3ReacquireDelay = SageBinaryBinder::iniQuantizeNum(src.ra3ReacquireDelay);
	if (src.hasRA3StartupDelay)
		ai->m_ra3StartupDelay = SageBinaryBinder::iniQuantizeNum(src.ra3StartupDelay);
	if (src.hasRA3SympathyRange)
		ai->m_ra3SympathyRange = SageBinaryBinder::iniQuantizeNum(src.ra3SympathyRange);
	if (src.hasRA3CanPickDynamicTargets)
		ai->m_ra3CanPickDynamicTargets = src.ra3CanPickDynamicTargets ? TRUE : FALSE;
	if (src.hasRA3CanPickDynamicTargetTypes)
	{
		UnsignedInt bits = 0;
		for (const std::string &tk : src.ra3CanPickDynamicTargetTypes)
		{
			const int idx = indexInList(tk.c_str(), kDynamicTargetTypeNames);
			if (idx >= 0)
				bits |= (1u << idx);
		}
		ai->m_ra3CanPickDynamicTargetType = bits;
	}
	if (src.ra3CanAutoAcquireNonAutoAcquirable)
		ai->m_ra3CanAutoAcquireNonAutoAcquirable = TRUE;
	if (src.ra3FirstAIModule)
		ai->m_ra3FirstAIModule = TRUE;
	if (src.ra3RotateToTarget)
		ai->m_ra3RotateToTarget = TRUE;
	if (src.ra3NoChooser)
		ai->m_ra3NoChooser = TRUE;
	if (src.ra3HasWeaponSetActiveSpec)
	{
		ai->m_ra3WeaponSetActiveMask.clear();
		ai->m_ra3WeaponSetActiveWhileBusy = FALSE;
		ai->m_ra3HasWeaponSetActiveSpec = TRUE;
		for (const std::string &tk : src.ra3WeaponSetActiveTokens)
		{
			if (_stricmp(tk.c_str(), "NONE") == 0)
				continue;
			if (_stricmp(tk.c_str(), "TEMPORARILY_BUSY") == 0)
			{
				ai->m_ra3WeaponSetActiveWhileBusy = TRUE;
				continue;
			}
			Int bit = DisabledMaskType::getSingleBitFromName(tk.c_str());
			if (bit < 0)
			{
				const std::string full = "DISABLED_" + tk;
				bit = DisabledMaskType::getSingleBitFromName(full.c_str());
			}
			if (bit >= 0)
				ai->m_ra3WeaponSetActiveMask.set((DisabledType)bit, 1);
		}
	}
	if (src.hasRA3DefaultLocomotorSet)
		ai->m_ra3DefaultLocomotorSet = src.ra3DefaultLocomotorSet;
	if (src.hasRA3CanChaseAttack)
		ai->m_ra3CanChaseAttack = src.ra3CanChaseAttack ? TRUE : FALSE;
	if (src.ra3CheckVisionRange)
		ai->m_ra3CheckVisionRange = TRUE;
	if (src.ra3CanOnlyAttackTargetsInFront)
		ai->m_ra3CanOnlyAttackTargetsInFront = TRUE;
	if (src.hasRA3ComboLocoAttackDistance)
		ai->m_ra3ComboLocoAttackDistance = SageBinaryBinder::iniQuantizeNum(src.ra3ComboLocoAttackDistance);
	if (src.hasRA3StopChaseDistance)
		ai->m_ra3StopChaseDistance = SageBinaryBinder::iniQuantizeNum(src.ra3StopChaseDistance);
	if (!src.ra3CompareList.empty())
		ai->m_ra3CompareList = src.ra3CompareList.c_str();
	for (const auto &vr : src.ra3VisionRules)
	{
		AIUpdateModuleData::RA3VisionRangeRule rule;
		rule.mult = SageBinaryBinder::iniQuantizeNum(vr.first);
		if (!vr.second.empty())
			rule.filter.parseString(vr.second.c_str());
		ai->m_ra3VisionRules.push_back(rule);
	}

	if (src.aiKind == Sage::BinaryAIUpdateSpec::AI_JET)
	{
		JetAIUpdateModuleData *jet = static_cast<JetAIUpdateModuleData *>(md);
		if (src.hasOutOfAmmoDamage)
			jet->m_outOfAmmoDamagePerSecond = SageBinaryBinder::iniQuantizeNum(src.outOfAmmoDamagePct) / 100.0f;
		if (src.hasNeedsRunway)
			jet->m_needsRunway = src.needsRunway ? TRUE : FALSE;
		if (src.hasKeepsParkingSpace)
			jet->m_keepsParkingSpaceWhenAirborne = src.keepsParkingSpaceWhenAirborne ? TRUE : FALSE;
		if (src.hasRA3ParkingOffset)
			jet->m_ra3ParkingOffset = SageBinaryBinder::iniQuantizeNum(src.ra3ParkingOffset);
		if (src.ra3ReturnToBaseWhenVictimDead)
			jet->m_ra3ReturnToBaseWhenVictimDead = TRUE;
		if (src.ra3TransportHelicopter)
			jet->m_ra3TransportHelicopter = TRUE;
		if (src.ra3CirclesForAttack)
			jet->m_ra3CirclesForAttack = TRUE;
	}
	else if (src.aiKind == Sage::BinaryAIUpdateSpec::AI_SUPPLY_TRUCK)
	{
		SupplyTruckAIUpdateModuleData *st = static_cast<SupplyTruckAIUpdateModuleData *>(md);
		if (src.hasMaxBoxes)
			st->m_maxBoxesData = src.maxBoxes;
		if (src.hasCenterDelay)
			st->m_centerDelay = SageBinaryBinder::msToFramesDuration(src.centerDelayMs);
		if (src.hasWarehouseDelay)
			st->m_warehouseDelay = SageBinaryBinder::msToFramesDuration(src.warehouseDelayMs);
		if (src.hasWarehouseScanDistance)
			st->m_warehouseScanDistance = SageBinaryBinder::iniQuantizeNum(src.warehouseScanDistance);
		if (src.ra3StartsGathering)
			st->m_ra3StartsGathering = TRUE;
		for (const std::string &fs : src.ra3ForbiddenStatus)
			st->m_ra3ForbiddenStatus.push_back(AsciiString(fs.c_str()));
		if (src.hasCC3HarvestTime)
			st->m_cc3HarvestTime = SageBinaryBinder::msToFramesDuration(src.cc3HarvestTimeMs);
		if (src.hasCC3HarvestNearRange)
			st->m_cc3HarvestNearRange = SageBinaryBinder::iniQuantizeNum(src.cc3HarvestNearRange);
		if (src.hasRA3DeliveryCapacity)
			st->m_ra3DeliveryCapacity = src.ra3DeliveryCapacity;
	}
	else if (src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_ANIMAL)
	{
		RA3AnimalAIUpdateModuleData *an = static_cast<RA3AnimalAIUpdateModuleData *>(md);
		if (src.hasFleeRadius)
			an->m_fleeRadius = src.fleeRadius;
		if (src.hasFleeDistance)
			an->m_fleeDistance = src.fleeDistance;
		if (src.hasWanderPercentage)
			an->m_wanderPercentage = src.wanderPercentage;
		if (src.hasMinDistance)
			an->m_minDistance = src.minDistance;
		if (src.hasMaxDistance)
			an->m_maxDistance = src.maxDistance;
		if (src.hasAnimalRadius)
			an->m_radius = src.animalRadius;
		if (src.hasFleeTimer)
			an->m_fleeUpdateFrames = SageBinaryBinder::msToFramesDuration(src.fleeTimerMs);
		if (src.hasWanderTimer)
			an->m_wanderUpdateFrames = SageBinaryBinder::msToFramesDuration(src.wanderTimerMs);
		if (src.hasAfraidOfCastles)
			an->m_afraidOfCastles = src.afraidOfCastles ? TRUE : FALSE;
		if (src.hasInitialFleeBlindlyRadius)
			an->m_initialFleeBlindlyRadius = SageBinaryBinder::iniQuantizeNum(src.initialFleeBlindlyRadius);
	}
}

void bindUpgradeFamilyData(const Sage::BinaryUpgradeModuleSpec &src, ModuleData *md)
{
	if (src.subKind == Sage::BinaryUpgradeModuleSpec::UPG_RA3_TECH_RECEIVER)
	{
		RA3TechUpgradeReceiverModuleData *rc = static_cast<RA3TechUpgradeReceiverModuleData *>(md);
		if (!src.receiverUpgrade.empty())
			rc->m_upgrade = src.receiverUpgrade.c_str();
		rc->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		rc->m_rectangular = src.rectangular ? TRUE : FALSE;
		if (!src.fxLineBoneName.empty())
			rc->m_fxLineBoneName = src.fxLineBoneName.c_str();
		if (!src.radarDrawModule.empty())
			rc->m_radarDrawModule = src.radarDrawModule.c_str();
		if (src.hasRadarRotateSpeed)
			rc->m_radarRotateSpeed = src.radarRotateSpeed;
		if (src.hasRadarRotateOffset)
			rc->m_radarRotateOffset = src.radarRotateOffset;
		assignAsciiVec(src.objectsOrSources, rc->m_sources);
		return;
	}

	UpgradeModuleData *up = static_cast<UpgradeModuleData *>(md);
	bindUpgradeMuxData(src.mux, up->m_upgradeMuxData);

	switch (src.subKind)
	{
	case Sage::BinaryUpgradeModuleSpec::UPG_POWER_PLANT:
		break;
	case Sage::BinaryUpgradeModuleSpec::UPG_SUB_OBJECTS:
	{
		SubObjectsUpgradeModuleData *so = static_cast<SubObjectsUpgradeModuleData *>(md);
		for (const std::string &s : src.showSubObjects)
			so->m_showSubObjectNames.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.hideSubObjects)
			so->m_hideSubObjectNames.push_back(AsciiString(s.c_str()));
		so->m_ra3HideOnRemove = src.ra3HideOnRemove ? TRUE : FALSE;
		so->m_ra3UnhideOnRemove = src.ra3UnhideOnRemove ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_MODEL_CONDITION:
	{
		ModelConditionUpgradeModuleData *mc = static_cast<ModelConditionUpgradeModuleData *>(md);
		if (!src.conditionFlag.empty())
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(src.conditionFlag.c_str());
			if (bit >= 0)
				mc->m_conditionFlag = (ModelConditionFlagType)bit;
		}
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_COMMAND_SET:
	{
		CommandSetUpgradeModuleData *cs = static_cast<CommandSetUpgradeModuleData *>(md);
		if (!src.newCommandSet.empty())
			cs->m_newCommandSet = src.newCommandSet.c_str();
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_OBJECT_CREATION:
	{
		ObjectCreationUpgradeModuleData *oc = static_cast<ObjectCreationUpgradeModuleData *>(md);
		if (!src.upgradeObjectOCL.empty() && TheObjectCreationListStore)
			oc->m_ocl = TheObjectCreationListStore->findObjectCreationList(src.upgradeObjectOCL.c_str());
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_UNPAUSE_SPECIAL_POWER:
	{
		UnpauseSpecialPowerUpgradeModuleData *usp = static_cast<UnpauseSpecialPowerUpgradeModuleData *>(md);
		if (!src.specialPowerName.empty() && TheSpecialPowerStore)
			usp->m_specialPower = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerName.c_str()));
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_ARMOR:
	{
		ArmorUpgradeModuleData *au = static_cast<ArmorUpgradeModuleData *>(md);
		if (!src.armorSetFlag.empty())
		{
			const Int bit = ArmorSetFlags::getSingleBitFromName(src.armorSetFlag.c_str());
			if (bit >= 0)
				au->m_armorSetFlag = (ArmorSetType)bit;
		}
		au->m_killArmorUpgrade = src.killArmorUpgrade ? TRUE : FALSE;
		au->m_ignoreArmorUpgrade = src.ignoreArmorUpgrade ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_RA3_STATUS_BITS:
	{
		RA3StatusBitsUpgradeModuleData *sb = static_cast<RA3StatusBitsUpgradeModuleData *>(md);
		assignAsciiVec(src.statusToSet, sb->m_statusToSet);
		assignAsciiVec(src.statusToClear, sb->m_statusToClear);
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_RA3_LEVEL_UP:
	{
		RA3LevelUpUpgradeModuleData *lu = static_cast<RA3LevelUpUpgradeModuleData *>(md);
		lu->m_levelsToGain = src.levelsToGain;
		lu->m_levelCap = src.levelCap;
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_RA3_ATTRIBUTE_MODIFIER:
	{
		RA3AttributeModifierUpgradeModuleData *am = static_cast<RA3AttributeModifierUpgradeModuleData *>(md);
		if (!src.attributeModifier.empty())
			am->m_attributeModifier = src.attributeModifier.c_str();
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_RA3_TECH:
	{
		RA3TechUpgradeModuleData *tu = static_cast<RA3TechUpgradeModuleData *>(md);
		tu->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		tu->m_rectangular = src.rectangular ? TRUE : FALSE;
		if (!src.fxLineBoneName.empty())
			tu->m_fxLineBoneName = src.fxLineBoneName.c_str();
		assignAsciiVec(src.objectsOrSources, tu->m_objects);
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_RA3_AUDIO_LOOP:
	{
		RA3AudioLoopUpgradeModuleData *al = static_cast<RA3AudioLoopUpgradeModuleData *>(md);
		if (!src.soundToPlay.empty())
			al->m_soundToPlay = src.soundToPlay.c_str();
		al->m_killAfterMS = src.killAfterMS;
		al->m_killOnDeath = src.killOnDeath ? TRUE : FALSE;
		break;
	}
	default:
		break;
	}
}

void bindAudioEventFromName(const std::string &name, AudioEventRTS &ev)
{
	if (name.empty())
		return;
	if (_stricmp(name.c_str(), "NoSound") == 0)
		ev.setEventName(AsciiString::TheEmptyString);
	else
		ev.setEventName(AsciiString(name.c_str()));
	if (TheAudio)
		TheAudio->getInfoForAudioEvent(&ev);
}

template <typename BitFlagsT>
void bindBitFlagsTokens(const std::vector<std::string> &tokens, BitFlagsT &dst)
{
	bool foundNormal = false;
	for (const std::string &tk : tokens)
	{
		if (_stricmp(tk.c_str(), "NONE") == 0)
		{
			dst.clear();
			break;
		}
		if (!tk.empty() && tk[0] == '+')
		{
			const Int bit = BitFlagsT::getSingleBitFromName(tk.c_str() + 1);
			if (bit >= 0)
				dst.set(bit, 1);
		}
		else if (!tk.empty() && tk[0] == '-')
		{
			const Int bit = BitFlagsT::getSingleBitFromName(tk.c_str() + 1);
			if (bit >= 0)
				dst.set(bit, 0);
		}
		else
		{
			if (!foundNormal)
			{
				dst.clear();
				foundNormal = true;
			}
			const Int bit = BitFlagsT::getSingleBitFromName(tk.c_str());
			if (bit >= 0)
				dst.set(bit, 1);
		}
	}
}

DamageTypeFlags parseDamageTypeFlagsSpec(const std::string &spec)
{
	DamageTypeFlags flags = DAMAGE_TYPE_FLAGS_ALL;
	size_t p = 0;
	while (p < spec.size())
	{
		while (p < spec.size() && spec[p] == ' ')
			++p;
		size_t e = p;
		while (e < spec.size() && spec[e] != ' ')
			++e;
		if (e > p)
		{
			const std::string tok = spec.substr(p, e - p);
			if (_stricmp(tok.c_str(), "ALL") == 0)
				flags = DAMAGE_TYPE_FLAGS_ALL;
			else if (_stricmp(tok.c_str(), "NONE") == 0)
				flags = DAMAGE_TYPE_FLAGS_NONE;
			else if (tok[0] == '+')
			{
				const int dt = indexInList(tok.c_str() + 1, DamageTypeFlags::getBitNames());
				if (dt >= 0)
					flags = setDamageTypeFlag(flags, (DamageType)dt);
			}
			else if (tok[0] == '-')
			{
				const int dt = indexInList(tok.c_str() + 1, DamageTypeFlags::getBitNames());
				if (dt >= 0)
					flags = clearDamageTypeFlag(flags, (DamageType)dt);
			}
		}
		p = e;
	}
	return flags;
}

void bindContainFamilyData(const Sage::BinaryContainFamilySpec &src, ModuleData *md)
{
	if (src.subKind == Sage::BinaryContainFamilySpec::CNT_CC3_HORDE)
	{
		CC3HordeContainModuleData *hc = static_cast<CC3HordeContainModuleData *>(md);
		for (const auto &m : src.hordeMembers)
		{
			CC3HordeContainModuleData::Member em;
			em.thing = m.thing.c_str();
			em.count = m.count;
			hc->m_members.push_back(std::move(em));
		}
		for (const auto &r : src.hordeRanks)
		{
			CC3HordeContainModuleData::Rank er;
			er.id = r.id;
			er.thing = r.thing.c_str();
			for (const auto &pl : r.places)
			{
				Coord2D c;
				c.x = SageBinaryBinder::iniQuantizeNum(pl.first);
				c.y = SageBinaryBinder::iniQuantizeNum(pl.second);
				er.places.push_back(c);
			}
			hc->m_ranks.push_back(std::move(er));
		}
		for (int rr : src.hordeReleaseRanks)
			hc->m_releaseRanks.push_back(rr);
		if (src.hasSlowHordeMovement)
			hc->m_slowHordeMovement = src.slowHordeMovement ? TRUE : FALSE;
		return;
	}

	OpenContainModuleData *oc = static_cast<OpenContainModuleData *>(md);
	if (src.hasContainMax)
		oc->m_containMax = src.containMax;
	if (!src.enterSound.empty())
		bindAudioEventFromName(src.enterSound, oc->m_enterSound);
	if (!src.exitSound.empty())
		bindAudioEventFromName(src.exitSound, oc->m_exitSound);
	if (src.hasDamagePercentToUnits)
		oc->m_damagePercentageToUnits = SageBinaryBinder::iniQuantizeNum(src.damagePercentToUnitsPct) / 100.0f;
	if (src.hasBurnedDeathToUnits)
		oc->m_isBurnedDeathToUnits = src.burnedDeathToUnits ? TRUE : FALSE;
	if (src.hasAllowInsideKindOf)
		bindBitFlagsTokens(src.allowInsideKindOf, oc->m_allowInsideKindOf);
	if (src.hasForbidInsideKindOf)
		bindBitFlagsTokens(src.forbidInsideKindOf, oc->m_forbidInsideKindOf);
	if (src.hasPassengersAllowedToFire)
		oc->m_passengersAllowedToFire = src.passengersAllowedToFire ? TRUE : FALSE;
	if (src.hasPassengersInTurret)
		oc->m_passengersInTurret = src.passengersInTurret ? TRUE : FALSE;
	if (src.hasNumberOfExitPaths)
		oc->m_numberOfExitPaths = src.numberOfExitPaths;
	if (src.hasDoorOpenTime)
		oc->m_doorOpenTime = SageBinaryBinder::msToFramesDuration(src.doorOpenTimeMs);
	if (src.hasWeaponBonusPassed)
		oc->m_weaponBonusPassedToPassengers = src.weaponBonusPassedToPassengers ? TRUE : FALSE;
	if (src.hasAllowAlliesInside)
		oc->m_allowAlliesInside = src.allowAlliesInside ? TRUE : FALSE;
	if (src.hasAllowEnemiesInside)
		oc->m_allowEnemiesInside = src.allowEnemiesInside ? TRUE : FALSE;
	if (src.hasAllowNeutralInside)
		oc->m_allowNeutralInside = src.allowNeutralInside ? TRUE : FALSE;
	if (src.hasAllowOwnPlayerInside)
		oc->m_allowOwnPlayerInside = src.allowOwnPlayerInside ? TRUE : FALSE;
	if (!src.passengerFilter.empty())
		oc->m_passengerFilter.parseString(src.passengerFilter.c_str());
	if (!src.firePointBone.empty())
		oc->m_firePointBone = src.firePointBone.c_str();
	for (const auto &puSpec : src.passengerUpgrades)
	{
		OpenContainModuleData::PassengerUpgrade pu;
		pu.upgrade = puSpec.first.c_str();
		if (!puSpec.second.empty())
			pu.filter.parseString(puSpec.second.c_str());
		oc->m_passengerUpgrades.push_back(std::move(pu));
	}
	if (!src.ra3StatusWhileContaining.empty())
		assignAsciiVec(src.ra3StatusWhileContaining, oc->m_ra3StatusWhileContaining);
	if (src.hasRA3PassDisabilityToRiders)
		oc->m_ra3PassDisabilityToRiders = src.ra3PassDisabilityToRiders ? TRUE : FALSE;
	if (src.hasRA3IgnoreDisabledBits)
		bindBitFlagsTokens(src.ra3IgnoreDisabledBits, oc->m_ra3IgnoreDisabledForRiders);
	if (src.hasRA3ShowPips)
		oc->m_ra3ShowPips = src.ra3ShowPips ? TRUE : FALSE;
	if (!src.ra3SlingBone.empty())
		oc->m_ra3SlingBone.set(src.ra3SlingBone.c_str());
	if (src.ra3SlingMax > 0)
		oc->m_ra3SlingMax = src.ra3SlingMax;
	if (!src.ra3SlingFilter.empty())
		oc->m_ra3SlingFilter.parseString(src.ra3SlingFilter.c_str());
	if (src.hasDieMux)
		bindDieMuxData(src.dieMux, oc->m_dieMuxData);

	switch (src.subKind)
	{
	case Sage::BinaryContainFamilySpec::CNT_TRANSPORT:
	{
		TransportContainModuleData *tc = static_cast<TransportContainModuleData *>(md);
		if (src.hasSlots) tc->m_slotCapacity = src.slots;
		if (src.hasScatterNearbyOnExit) tc->m_scatterNearbyOnExit = src.scatterNearbyOnExit ? TRUE : FALSE;
		if (src.hasOrientLikeContainerOnExit) tc->m_orientLikeContainerOnExit = src.orientLikeContainerOnExit ? TRUE : FALSE;
		if (src.hasKeepContainerVelocityOnExit) tc->m_keepContainerVelocityOnExit = src.keepContainerVelocityOnExit ? TRUE : FALSE;
		if (src.hasGoAggressiveOnExit) tc->m_goAggressiveOnExit = src.goAggressiveOnExit ? TRUE : FALSE;
		if (src.hasResetMoodCheckTimeOnExit) tc->m_resetMoodCheckTimeOnExit = src.resetMoodCheckTimeOnExit ? TRUE : FALSE;
		if (src.hasDestroyRidersNotFree) tc->m_destroyRidersWhoAreNotFreeToExit = src.destroyRidersNotFree ? TRUE : FALSE;
		if (!src.exitBone.empty()) tc->m_exitBone = src.exitBone.c_str();
		if (src.hasExitPitchRate) tc->m_exitPitchRate = SageBinaryBinder::degPerSecToRadPerFrame(src.exitPitchRateDegPerSec);
		if (!src.initialPayloadName.empty())
		{
			tc->m_initialPayload.name.set(src.initialPayloadName.c_str());
			tc->m_initialPayload.count = src.initialPayloadCount;
		}
		if (src.hasHealthRegen) tc->m_healthRegen = SageBinaryBinder::iniQuantizeNum(src.healthRegenPctPerSec);
		if (src.hasExitDelay) tc->m_exitDelay = SageBinaryBinder::msToFramesDuration(src.exitDelayMs);
		if (src.hasArmedRidersUpgrade) tc->m_armedRidersUpgradeWeaponSet = src.armedRidersUpgradeWeaponSet ? TRUE : FALSE;
		if (src.hasDelayExitInAir) tc->m_isDelayExitInAir = src.delayExitInAir ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryContainFamilySpec::CNT_GARRISON:
	{
		GarrisonContainModuleData *gc = static_cast<GarrisonContainModuleData *>(md);
		if (src.hasMobileGarrison) gc->m_mobileGarrison = src.mobileGarrison ? TRUE : FALSE;
		if (src.hasHealObjects) gc->m_doIHealObjects = src.healObjects ? TRUE : FALSE;
		if (src.hasTimeForFullHeal) gc->m_framesForFullHeal = ConvertDurationFromMsecsToFrames(SageBinaryBinder::iniQuantizeNum(src.timeForFullHealMs));
		if (!src.initialRosterName.empty())
		{
			gc->m_initialRoster.templateName.set(src.initialRosterName.c_str());
			gc->m_initialRoster.count = src.initialRosterCount;
		}
		if (src.hasImmuneToClearBuilding) gc->m_immuneToClearBuildingAttacks = src.immuneToClearBuilding ? TRUE : FALSE;
		if (src.hasIsEnclosingContainer) gc->m_isEnclosingContainer = src.isEnclosingContainer ? TRUE : FALSE;
		if (src.hasPassengersHoldFire) gc->m_passengersHoldFire = src.passengersHoldFire ? TRUE : FALSE;
		gc->m_ra3Contestable = src.ra3Contestable ? TRUE : FALSE;
		if (!src.ra3RequiredClearingStatus.empty()) assignAsciiVec(src.ra3RequiredClearingStatus, gc->m_ra3RequiredClearingStatus);
		if (!src.ra3ForbiddenContainerStatus.empty()) assignAsciiVec(src.ra3ForbiddenContainerStatus, gc->m_ra3ForbiddenContainerStatus);
		if (src.hasRA3EjectSpeed) gc->m_ra3EjectSpeed = SageBinaryBinder::iniQuantizeNum(src.ra3EjectSpeed);
		break;
	}
	case Sage::BinaryContainFamilySpec::CNT_CC3_TUNNEL:
	{
		CC3TunnelContainModuleData *tuc = static_cast<CC3TunnelContainModuleData *>(md);
		if (src.hasTimeForFullHeal) tuc->m_framesForFullHeal = ConvertDurationFromMsecsToFrames(SageBinaryBinder::iniQuantizeNum(src.timeForFullHealMs));
		if (src.hasExitOffset)
		{
			tuc->m_exitOffset.x = SageBinaryBinder::iniQuantizeNum(src.exitOffsetX);
			tuc->m_exitOffset.y = SageBinaryBinder::iniQuantizeNum(src.exitOffsetY);
			tuc->m_exitOffset.z = SageBinaryBinder::iniQuantizeNum(src.exitOffsetZ);
		}
		break;
	}
	case Sage::BinaryContainFamilySpec::CNT_RA3_ENGINEER:
	case Sage::BinaryContainFamilySpec::CNT_RA3_SLAUGHTER:
	{
		static const char *const kInfiltrateEffectNames[] = {
			"RADAR_FREEZE", "DISABLE", "STEAL_MONEY", "VISION", "ENERGY", "RESET",
			"VISION_UNITS", "PARALYZE", "KILL", nullptr
		};
		RA3EngineerContainModuleData *ec = static_cast<RA3EngineerContainModuleData *>(md);
		if (!src.fxForCapture.empty() && TheFXListStore) ec->m_fxForCapture = TheFXListStore->findFXList(src.fxForCapture.c_str());
		if (!src.fxForRepair.empty() && TheFXListStore) ec->m_fxForRepair = TheFXListStore->findFXList(src.fxForRepair.c_str());
		if (!src.evaForCapture.empty()) ec->m_evaForCapture = src.evaForCapture.c_str();
		if (!src.evaForRepair.empty()) ec->m_evaForRepair = src.evaForRepair.c_str();
		if (!src.infiltratorFilter.empty()) ec->m_infiltratorFilter.parseString(src.infiltratorFilter.c_str());
		if (src.hasInfiltrateBlocked) ec->m_infiltrateBlocked = SageBinaryBinder::msToFramesDuration(src.infiltrateBlockedMs);
		if (!src.infiltrateFX.empty() && TheFXListStore) ec->m_infiltrateFX = TheFXListStore->findFXList(src.infiltrateFX.c_str());
		if (src.hasInfiltrateEva)
		{
			ec->m_evaInfiltrating = src.evaInfiltrating.c_str();
			ec->m_evaInfiltrated = src.evaInfiltrated.c_str();
		}
		for (const auto &infSpec : src.infiltrations)
		{
			RA3EngineerContainModuleData::Infiltration inf;
			const int effIdx = indexInList(infSpec.effect.c_str(), kInfiltrateEffectNames);
			if (effIdx >= 0)
				inf.effect = effIdx;
			if (infSpec.hasDuration)
			{
				const Int ms = infSpec.durationMs;
				inf.duration = ms > 0 ? (UnsignedInt)ceilf(ms * LOGICFRAMES_PER_SECOND / 1000.0f) : 0u;
				inf.forever = ms < 0 ? TRUE : FALSE;
			}
			if (infSpec.hasUnitDuration)
			{
				const Int ms = infSpec.unitDurationMs;
				inf.unitDuration = ms > 0 ? (UnsignedInt)ceilf(ms * LOGICFRAMES_PER_SECOND / 1000.0f) : 0u;
			}
			if (infSpec.hasAmount)
				inf.amount = SageBinaryBinder::iniQuantizeNum(infSpec.amount);
			if (!infSpec.unitsFilter.empty())
				inf.units.parseString(infSpec.unitsFilter.c_str());
			if (!infSpec.structuresFilter.empty())
				inf.structures.parseString(infSpec.structuresFilter.c_str());
			ec->m_infiltrations.push_back(std::move(inf));
		}
		if (!src.captureStatus.empty()) assignAsciiVec(src.captureStatus, ec->m_captureStatus);
		if (!src.infiltrateStatus.empty()) assignAsciiVec(src.infiltrateStatus, ec->m_infiltrateStatus);
		if (src.subKind == Sage::BinaryContainFamilySpec::CNT_RA3_SLAUGHTER)
		{
			RA3SlaughterContainModuleData *sc = static_cast<RA3SlaughterContainModuleData *>(md);
			if (!src.ra3SlaughterFilter.empty()) sc->m_slaughterFilter.parseString(src.ra3SlaughterFilter.c_str());
			if (src.hasRA3CashBackPercent) sc->m_cashBackPercent = SageBinaryBinder::iniQuantizeNum(src.ra3CashBackPercent);
			if (!src.ra3SlaughterFX.empty() && TheFXListStore) sc->m_slaughterFX = TheFXListStore->findFXList(src.ra3SlaughterFX.c_str());
		}
		break;
	}
	default:
		break;
	}
}

void bindSlowDeathAndStructData(const Sage::BinarySlowDeathAndStructSpec &src, ModuleData *md)
{
	switch (src.subKind)
	{
	case Sage::BinarySlowDeathAndStructSpec::SDS_SLOW_DEATH:
	{
		static const char *const kPhaseNames[] = { "INITIAL", "MIDPOINT", "FINAL", nullptr };
		SlowDeathBehaviorModuleData *sd = static_cast<SlowDeathBehaviorModuleData *>(md);
		if (src.hasSinkRate) sd->m_sinkRate = SageBinaryBinder::velocityToPerFrame(src.sinkRateUnitsPerSec);
		if (src.hasProbabilityModifier) sd->m_probabilityModifier = src.probabilityModifier;
		if (src.hasModifierBonusPerOverkill) sd->m_modifierBonusPerOverkillPercent = SageBinaryBinder::iniQuantizeNum(src.modifierBonusPerOverkillPct) / 100.0f;
		if (src.hasSinkDelay) sd->m_sinkDelay = SageBinaryBinder::msToFramesDuration(src.sinkDelayMs);
		if (src.hasSinkDelayVariance) sd->m_sinkDelayVariance = SageBinaryBinder::msToFramesDuration(src.sinkDelayVarianceMs);
		if (src.hasDestructionDelay) sd->m_destructionDelay = SageBinaryBinder::msToFramesDuration(src.destructionDelayMs);
		if (src.hasDestructionDelayVariance) sd->m_destructionDelayVariance = SageBinaryBinder::msToFramesDuration(src.destructionDelayVarianceMs);
		if (src.hasDestructionAltitude) sd->m_destructionAltitude = SageBinaryBinder::iniQuantizeNum(src.destructionAltitude);
		for (const auto &pe : src.fxPhases)
		{
			const int ph = indexInList(pe.phase.c_str(), kPhaseNames);
			if (ph >= 0 && ph < SD_PHASE_COUNT)
			{
				for (const std::string &nm : pe.names)
				{
					const FXList *fxl = TheFXListStore ? TheFXListStore->findFXList(nm.c_str()) : nullptr;
					sd->m_fx[ph].push_back(fxl);
					if (fxl)
						sd->m_maskOfLoadedEffects |= SlowDeathBehaviorModuleData::HAS_FX;
				}
			}
		}
		for (const auto &pe : src.oclPhases)
		{
			const int ph = indexInList(pe.phase.c_str(), kPhaseNames);
			if (ph >= 0 && ph < SD_PHASE_COUNT)
			{
				for (const std::string &nm : pe.names)
				{
					const ObjectCreationList *ocl = TheObjectCreationListStore ? TheObjectCreationListStore->findObjectCreationList(nm.c_str()) : nullptr;
					sd->m_ocls[ph].push_back(ocl);
					if (ocl)
						sd->m_maskOfLoadedEffects |= SlowDeathBehaviorModuleData::HAS_OCL;
				}
			}
		}
		for (const auto &pe : src.weaponPhases)
		{
			const int ph = indexInList(pe.phase.c_str(), kPhaseNames);
			if (ph >= 0 && ph < SD_PHASE_COUNT)
			{
				for (const std::string &nm : pe.names)
				{
					const WeaponTemplate *wt = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(AsciiString(nm.c_str())) : nullptr;
					sd->m_weapons[ph].push_back(wt);
					if (wt)
						sd->m_maskOfLoadedEffects |= SlowDeathBehaviorModuleData::HAS_WEAPON;
				}
			}
		}
		for (const auto &pe : src.ra3SoundPhases)
		{
			const int ph = indexInList(pe.phase.c_str(), kPhaseNames);
			if (ph >= 0 && ph < SD_PHASE_COUNT)
			{
				for (const std::string &nm : pe.names)
					sd->m_ra3Sounds[ph].push_back(AsciiString(nm.c_str()));
			}
		}
		if (src.hasFlingForce) sd->m_flingForce = SageBinaryBinder::iniQuantizeNum(src.flingForce);
		if (src.hasFlingForceVariance) sd->m_flingForceVariance = SageBinaryBinder::iniQuantizeNum(src.flingForceVariance);
		if (src.hasFlingPitch) sd->m_flingPitch = SageBinaryBinder::degToRad(src.flingPitchDeg);
		if (src.hasFlingPitchVariance) sd->m_flingPitchVariance = SageBinaryBinder::degToRad(src.flingPitchVarianceDeg);
		if (!src.ra3DeathFlags.empty()) bindBitFlagsTokens(src.ra3DeathFlags, sd->m_ra3DeathFlags);
		sd->m_ra3Fade = src.ra3Fade ? TRUE : FALSE;
		if (src.hasRA3FadeTime) sd->m_ra3FadeTime = SageBinaryBinder::msToFramesDuration(src.ra3FadeTimeMs);
		if (src.hasRA3FadeDelay) sd->m_ra3FadeDelay = SageBinaryBinder::msToFramesDuration(src.ra3FadeDelayMs);
		if (src.hasRA3ShipSlowDeath) sd->m_ra3ShipSeconds = SageBinaryBinder::iniQuantizeNum(src.ra3ShipSeconds);
		if (src.hasRA3WreckDetonate) sd->m_ra3WreckDetonate = SageBinaryBinder::iniQuantizeNum(src.ra3WreckDetonate);
		if (src.hasRA3WreckFallAccel) sd->m_ra3WreckFallAccel = SageBinaryBinder::iniQuantizeNum(src.ra3WreckFallAccel);
		if (src.hasRA3WreckFallTerminal) sd->m_ra3WreckFallTerminal = SageBinaryBinder::iniQuantizeNum(src.ra3WreckFallTerminal);
		if (src.hasRA3WreckFallDamping) sd->m_ra3WreckFallDamping = SageBinaryBinder::iniQuantizeNum(src.ra3WreckFallDamping);
		if (src.hasRA3SinkDelayR4) sd->m_ra3SinkDelayR4 = SageBinaryBinder::msToFramesDuration(src.ra3SinkDelayR4Ms);
		if (src.hasRA3DestructionDelayR4) sd->m_ra3DestructionDelayR4 = SageBinaryBinder::msToFramesDuration(src.ra3DestructionDelayR4Ms);
		if (src.hasRA3FadeDelayR4) sd->m_ra3FadeDelayR4 = SageBinaryBinder::msToFramesDuration(src.ra3FadeDelayR4Ms);
		if (src.hasRA3SinkRatePerFrame) sd->m_ra3SinkRatePerFrame = SageBinaryBinder::iniQuantizeNum(src.ra3SinkRatePerFrame);
		if (src.hasDieMux) bindDieMuxData(src.dieMux, sd->m_dieMuxData);
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_BUILDING_DESTRUCTION:
	{
		RA3BuildingDestructionModuleData *bd = static_cast<RA3BuildingDestructionModuleData *>(md);
		if (src.hasDieMux) bindDieMuxData(src.dieMux, bd->m_dieMuxData);
		for (const auto &it : src.destructionItems)
		{
			RA3BuildingDestructionModuleData::Item item;
			item.bonePrefix = it.bonePrefix.c_str();
			if (!it.fx.empty() && TheFXListStore)
				item.fx = TheFXListStore->findFXList(it.fx.c_str());
			bd->m_items.push_back(std::move(item));
		}
		for (const auto &db : src.debrisItems)
		{
			RA3BuildingDestructionModuleData::Debris d;
			d.bonePrefix = db.bonePrefix.c_str();
			if (!db.object.empty())
				d.object = db.object.c_str();
			if (db.hasFling)
				d.fling = db.fling;
			bd->m_debris.push_back(std::move(d));
		}
		if (src.hasRA3DebrisPerSecond) bd->m_debrisPerSecond = SageBinaryBinder::iniQuantizeNum(src.ra3DebrisPerSecond);
		if (src.hasRA3DebrisDraw) bd->m_debrisDraw = src.ra3DebrisDraw;
		if (!src.ra3FillerMesh.empty()) bd->m_fillerMesh = src.ra3FillerMesh.c_str();
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_REPAIR:
	{
		RA3RepairUpdateModuleData *rp = static_cast<RA3RepairUpdateModuleData *>(md);
		if (src.hasHealPerSecond) rp->m_healPerSecond = SageBinaryBinder::iniQuantizeNum(src.healPerSecond);
		if (src.hasCostPercent)
		{
			for (int i = 0; i < 4; ++i)
				rp->m_costPercent[i] = SageBinaryBinder::iniQuantizeNum(src.costPercent[i]);
		}
		rp->m_toggleable = src.toggleable ? TRUE : FALSE;
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_WALL_PIECE:
	{
		RA3WallPieceModuleData *wp = static_cast<RA3WallPieceModuleData *>(md);
		if (!src.wallConnects.empty()) assignAsciiVec(src.wallConnects, wp->m_connects);
		if (src.hasMaxSegments) wp->m_maxSegments = src.maxSegments;
		if (!src.segmentCondition.empty()) wp->m_segmentCondition = src.segmentCondition.c_str();
		if (!src.segmentStatus.empty()) wp->m_segmentStatus = src.segmentStatus.c_str();
		wp->m_startAsSegment = src.startAsSegment ? TRUE : FALSE;
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_TOPPLE:
	{
		ToppleUpdateModuleData *tp = static_cast<ToppleUpdateModuleData *>(md);
		if (!src.toppleFX.empty() && TheFXListStore) tp->m_toppleFX = TheFXListStore->findFXList(src.toppleFX.c_str());
		if (!src.bounceFX.empty() && TheFXListStore) tp->m_bounceFX = TheFXListStore->findFXList(src.bounceFX.c_str());
		if (!src.stumpName.empty()) tp->m_stumpName = src.stumpName.c_str();
		if (src.hasKillWhenStartToppling) tp->m_killWhenStartToppled = src.killWhenStartToppling ? TRUE : FALSE;
		if (src.hasKillWhenFinishedToppling) tp->m_killWhenToppled = src.killWhenFinishedToppling ? TRUE : FALSE;
		if (src.hasKillStumpWhenToppled) tp->m_killStumpWhenToppled = src.killStumpWhenToppled ? TRUE : FALSE;
		if (src.hasToppleLeftOrRightOnly) tp->m_toppleLeftOrRightOnly = src.toppleLeftOrRightOnly ? TRUE : FALSE;
		if (src.hasReorientToppledRubble) tp->m_reorientToppledRubble = src.reorientToppledRubble ? TRUE : FALSE;
		if (src.hasInitialVelocityPercent) tp->m_initialVelocityPercent = SageBinaryBinder::iniQuantizeNum(src.initialVelocityPct) / 100.0f;
		if (src.hasInitialAccelPercent) tp->m_initialAccelPercent = SageBinaryBinder::iniQuantizeNum(src.initialAccelPct) / 100.0f;
		if (src.hasBounceVelocityPercent) tp->m_bounceVelocityPercent = SageBinaryBinder::iniQuantizeNum(src.bounceVelocityPct) / 100.0f;
		if (src.hasRA3MinimumToppleSpeed) tp->m_ra3MinimumToppleSpeed = SageBinaryBinder::iniQuantizeNum(src.ra3MinimumToppleSpeed);
		if (src.hasRA3CrushEqualLevelProps) tp->m_ra3CrushEqualLevelProps = src.ra3CrushEqualLevelProps ? TRUE : FALSE;
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_MINEFIELD:
	{
		static const char *const kRelNames[] = { "ENEMIES", "NEUTRAL", "ALLIES", nullptr };
		MinefieldBehaviorModuleData *mf = static_cast<MinefieldBehaviorModuleData *>(md);
		if (!src.detonationWeapon.empty() && TheWeaponStore) mf->m_detonationWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.detonationWeapon.c_str()));
		if (!src.detonatedBy.empty())
		{
			Int bits = 0;
			for (const std::string &rn : src.detonatedBy)
			{
				if (_stricmp(rn.c_str(), "NONE") == 0) { bits = 0; break; }
				const int idx = indexInList(rn.c_str(), kRelNames);
				if (idx >= 0) bits |= (1 << idx);
			}
			mf->m_detonatedBy = bits;
		}
		if (src.hasStopsRegen) mf->m_stopsRegenAfterCreatorDies = src.stopsRegenAfterCreatorDies ? TRUE : FALSE;
		if (src.hasRegenerates) mf->m_regenerates = src.regenerates ? TRUE : FALSE;
		if (src.hasWorkersDetonate) mf->m_workersDetonate = src.workersDetonate ? TRUE : FALSE;
		if (src.hasCreatorDeathCheckRate) mf->m_creatorDeathCheckRate = SageBinaryBinder::msToFramesDuration(src.creatorDeathCheckRateMs);
		if (src.hasScootTime) mf->m_scootFromStartingPointTime = SageBinaryBinder::msToFramesDuration(src.scootTimeMs);
		if (src.hasNumVirtualMines) mf->m_numVirtualMines = src.numVirtualMines;
		if (src.hasRepeatDetonateThresh) mf->m_repeatDetonateMoveThresh = SageBinaryBinder::iniQuantizeNum(src.repeatDetonateMoveThresh);
		if (src.hasDegenPercent) mf->m_healthPercentToDrainPerSecond = SageBinaryBinder::iniQuantizeNum(src.degenPctPerSec) / 100.0f;
		if (!src.creationList.empty() && TheObjectCreationListStore) mf->m_ocl = TheObjectCreationListStore->findObjectCreationList(src.creationList.c_str());
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_STEALTH:
	{
		static const char *const kStealthLevelNames[] = {
			"ATTACKING", "MOVING", "USING_ABILITY", "FIRING_PRIMARY", "FIRING_SECONDARY",
			"FIRING_TERTIARY", "NO_BLACK_MARKET", "TAKING_DAMAGE", "RIDERS_ATTACKING", "REALLY_DAMAGED", nullptr
		};
		StealthUpdateModuleData *su = static_cast<StealthUpdateModuleData *>(md);
		if (src.hasStealthDelay) su->m_stealthDelay = SageBinaryBinder::msToFramesDuration(src.stealthDelayMs);
		if (src.hasMoveThresholdSpeed) su->m_stealthSpeed = SageBinaryBinder::velocityToPerFrame(src.moveThresholdSpeed);
		if (!src.stealthForbiddenConditions.empty())
		{
			UnsignedInt lvl = 0;
			for (const std::string &cn : src.stealthForbiddenConditions)
			{
				if (_stricmp(cn.c_str(), "NONE") == 0) { lvl = 0; break; }
				const int idx = indexInList(cn.c_str(), kStealthLevelNames);
				if (idx >= 0) lvl |= (1u << idx);
			}
			su->m_stealthLevel = lvl;
		}
		if (!src.hintDetectableConditions.empty()) bindBitFlagsTokens(src.hintDetectableConditions, su->m_hintDetectableStates);
		if (!src.stealthRequiredStatus.empty()) bindBitFlagsTokens(src.stealthRequiredStatus, su->m_requiredStatus);
		if (!src.stealthForbiddenStatus.empty()) bindBitFlagsTokens(src.stealthForbiddenStatus, su->m_forbiddenStatus);
		if (src.hasFriendlyOpacityMin) su->m_friendlyOpacityMin = SageBinaryBinder::iniQuantizeNum(src.friendlyOpacityMinPct) / 100.0f;
		if (src.hasFriendlyOpacityMax) su->m_friendlyOpacityMax = SageBinaryBinder::iniQuantizeNum(src.friendlyOpacityMaxPct) / 100.0f;
		if (src.hasPulseFrequency) su->m_pulseFrames = SageBinaryBinder::msToFramesDuration(src.pulseFrequencyMs);
		if (src.hasDisguisesAsTeam) su->m_teamDisguised = src.disguisesAsTeam ? TRUE : FALSE;
		if (src.hasRevealDistance) su->m_revealDistanceFromTarget = SageBinaryBinder::iniQuantizeNum(src.revealDistanceFromTarget);
		if (src.hasOrderIdleEnemies) su->m_orderIdleEnemiesToAttackMeUponReveal = src.orderIdleEnemies ? TRUE : FALSE;
		if (!src.disguiseFX.empty() && TheFXListStore) su->m_disguiseFX = const_cast<FXList *>(TheFXListStore->findFXList(src.disguiseFX.c_str()));
		if (!src.disguiseRevealFX.empty() && TheFXListStore) su->m_disguiseRevealFX = const_cast<FXList *>(TheFXListStore->findFXList(src.disguiseRevealFX.c_str()));
		if (src.hasDisguiseTransitionTime) su->m_disguiseTransitionFrames = SageBinaryBinder::msToFramesDuration(src.disguiseTransitionMs);
		if (src.hasDisguiseRevealTransitionTime) su->m_disguiseRevealTransitionFrames = SageBinaryBinder::msToFramesDuration(src.disguiseRevealTransitionMs);
		if (src.hasInnateStealth) su->m_innateStealth = src.innateStealth ? TRUE : FALSE;
		if (src.hasUseRiderStealth) su->m_useRiderStealth = src.useRiderStealth ? TRUE : FALSE;
		if (!src.enemyDetectionEvaEvent.empty()) su->m_enemyDetectionEvaEvent = Eva::nameToMessage(AsciiString(src.enemyDetectionEvaEvent.c_str()));
		if (!src.ownDetectionEvaEvent.empty()) su->m_ownDetectionEvaEvent = Eva::nameToMessage(AsciiString(src.ownDetectionEvaEvent.c_str()));
		if (src.hasBlackMarketCheckDelay) su->m_blackMarketCheckFrames = SageBinaryBinder::msToFramesDuration(src.blackMarketCheckMs);
		if (src.hasGrantedBySpecialPower) su->m_grantedBySpecialPower = src.grantedBySpecialPower ? TRUE : FALSE;
		if (src.hasGrantKeptOnCommands) su->m_grantKeptOnCommands = src.grantKeptOnCommands ? TRUE : FALSE;
		if (src.hasRA3ReinvisibilityDelay) su->m_ra3ReinvisibilityDelay = SageBinaryBinder::iniQuantizeNum(src.ra3ReinvisibilityDelay);
		su->m_ra3DisguiseInstant = src.ra3DisguiseInstant ? TRUE : FALSE;
		su->m_ra3FieldFireStatus = src.ra3FieldFireStatus ? TRUE : FALSE;
		su->m_ra3Camouflage = src.ra3Camouflage ? TRUE : FALSE;
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_STEALTH_DETECTOR:
	{
		StealthDetectorUpdateModuleData *sdu = static_cast<StealthDetectorUpdateModuleData *>(md);
		if (src.hasDetectionRate) sdu->m_updateRate = SageBinaryBinder::msToFramesDuration(src.detectionRateMs);
		if (src.hasDetectionRange) sdu->m_detectionRange = SageBinaryBinder::iniQuantizeNum(src.detectionRange);
		sdu->m_initiallyDisabled = src.detectorInitiallyDisabled ? TRUE : FALSE;
		if (!src.pingSound.empty()) bindAudioEventFromName(src.pingSound, sdu->m_pingSound);
		if (!src.loudPingSound.empty()) bindAudioEventFromName(src.loudPingSound, sdu->m_loudPingSound);
		if (!src.irBeaconParticleSys.empty() && TheParticleSystemManager) sdu->m_IRBeaconParticleSysTmpl = TheParticleSystemManager->findTemplate(AsciiString(src.irBeaconParticleSys.c_str()));
		if (!src.irParticleSys.empty() && TheParticleSystemManager) sdu->m_IRParticleSysTmpl = TheParticleSystemManager->findTemplate(AsciiString(src.irParticleSys.c_str()));
		if (!src.irBrightParticleSys.empty() && TheParticleSystemManager) sdu->m_IRBrightParticleSysTmpl = TheParticleSystemManager->findTemplate(AsciiString(src.irBrightParticleSys.c_str()));
		if (!src.irGridParticleSys.empty() && TheParticleSystemManager) sdu->m_IRGridParticleSysTmpl = TheParticleSystemManager->findTemplate(AsciiString(src.irGridParticleSys.c_str()));
		if (!src.irParticleSysBone.empty()) sdu->m_IRParticleSysBone = src.irParticleSysBone.c_str();
		if (!src.extraRequiredKindOf.empty()) bindBitFlagsTokens(src.extraRequiredKindOf, sdu->m_extraDetectKindof);
		if (!src.extraForbiddenKindOf.empty()) bindBitFlagsTokens(src.extraForbiddenKindOf, sdu->m_extraDetectKindofNot);
		sdu->m_canDetectWhileGarrisoned = src.canDetectWhileGarrisoned ? TRUE : FALSE;
		sdu->m_canDetectWhileTransported = src.canDetectWhileContained ? TRUE : FALSE;
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_BRIDGE_BUILDER:
	{
		RA3BridgeBuilderBehaviorModuleData *bb = static_cast<RA3BridgeBuilderBehaviorModuleData *>(md);
		if (!src.endCap.empty()) bb->m_endCap = src.endCap.c_str();
		if (!src.endCap2.empty()) bb->m_endCap2 = src.endCap2.c_str();
		bb->m_endCapLen = SageBinaryBinder::iniQuantizeNum(src.endCapLen);
		if (!src.centerPiece.empty()) bb->m_centerPiece = src.centerPiece.c_str();
		bb->m_centerPieceLen = SageBinaryBinder::iniQuantizeNum(src.centerPieceLen);
		if (!src.centerPieceB.empty()) bb->m_centerPieceB = src.centerPieceB.c_str();
		bb->m_centerPieceBLen = SageBinaryBinder::iniQuantizeNum(src.centerPieceBLen);
		bb->m_width = SageBinaryBinder::iniQuantizeNum(src.bridgeWidth);
		if (!src.gateHouse.empty()) bb->m_gateHouse = src.gateHouse.c_str();
		if (!src.gateHouse2.empty()) bb->m_gateHouse2 = src.gateHouse2.c_str();
		if (src.hasDamageNeighborsAt) bb->m_damageNeighborsAt = SageBinaryBinder::iniQuantizeNum(src.damageNeighborsAt);
		bb->m_partRangeMin = SageBinaryBinder::iniQuantizeNum(src.partRangeMin);
		bb->m_partRangeMax = SageBinaryBinder::iniQuantizeNum(src.partRangeMax);
		if (!src.partRangeModifier.empty()) bb->m_partRangeModifier = src.partRangeModifier.c_str();
		break;
	}
	default:
		break;
	}
}

void bindCrateBaseData(const Sage::BinaryPart5AndCrateSpec &src, CrateCollideModuleData *cc)
{
	if (!src.crateRequiredKindOf.empty()) bindBitFlagsTokens(src.crateRequiredKindOf, cc->m_kindof);
	if (!src.crateForbiddenKindOf.empty()) bindBitFlagsTokens(src.crateForbiddenKindOf, cc->m_kindofnot);
	cc->m_isForbidOwnerPlayer = src.forbidOwnerPlayer ? TRUE : FALSE;
	cc->m_isBuildingPickup = src.buildingPickup ? TRUE : FALSE;
	cc->m_isHumanOnlyPickup = src.humanOnly ? TRUE : FALSE;
	cc->m_allowMultiPickup = src.allowMultiPickup ? TRUE : FALSE;
	if (!src.pickupScience.empty()) cc->m_pickupScience = INI::scanScience(src.pickupScience.c_str());
	if (!src.executeFX.empty() && TheFXListStore) cc->m_executeFX = const_cast<FXList *>(TheFXListStore->findFXList(src.executeFX.c_str()));
	if (!src.executeAudioEvent.empty()) cc->m_executeAudioEvent = src.executeAudioEvent.c_str();
	if (src.hasKillOnPickup) cc->m_killOnPickup = src.killOnPickup ? TRUE : FALSE;
	if (!src.executeAnimation.empty()) cc->m_executionAnimationTemplate = src.executeAnimation.c_str();
	if (src.executeAnimationTime != 0.0f) cc->m_executeAnimationDisplayTimeInSeconds = SageBinaryBinder::iniQuantizeNum(src.executeAnimationTime);
	if (src.executeAnimationZRise != 0.0f) cc->m_executeAnimationZRisePerSecond = SageBinaryBinder::iniQuantizeNum(src.executeAnimationZRise);
	if (src.hasExecuteAnimationFades) cc->m_executeAnimationFades = src.executeAnimationFades ? TRUE : FALSE;
}

void bindPart5AndCrateData(const Sage::BinaryPart5AndCrateSpec &src, ModuleData *md)
{
	switch (src.subKind)
	{
	case Sage::BinaryPart5AndCrateSpec::P5C_ADD_TO_LIFT:
	{
		RA3AddToLiftSpecialPowerModuleData *d = static_cast<RA3AddToLiftSpecialPowerModuleData *>(md);
		bindSpecialPowerBaseData(src.spBase, d);
		d->m_liftLinkId = src.liftLinkId;
		d->m_storeLinkId = src.storeLinkId;
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.oclName.empty() && TheObjectCreationListStore) d->m_ocl = TheObjectCreationListStore->findObjectCreationList(src.oclName.c_str());
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_FLING_STORED:
	{
		RA3FlingStoredSpecialPowerModuleData *d = static_cast<RA3FlingStoredSpecialPowerModuleData *>(md);
		bindSpecialPowerBaseData(src.spBase, d);
		d->m_liftLinkId = src.liftLinkId;
		d->m_storeLinkId = src.storeLinkId;
		d->m_minVelocity = SageBinaryBinder::iniQuantizeNum(src.minVelocity);
		d->m_maxVelocity = SageBinaryBinder::iniQuantizeNum(src.maxVelocity);
		for (const auto &om : src.objectMap)
			d->m_objectMap.emplace_back(om.first.c_str(), om.second.c_str());
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_LURE_OBJECTS:
	{
		RA3LureObjectsUpdateModuleData *d = static_cast<RA3LureObjectsUpdateModuleData *>(md);
		d->m_linkId = src.lureLinkId;
		d->m_guardRadiusMaxSqr = SageBinaryBinder::iniQuantizeNum(src.guardRadiusMaxSqr);
		d->m_guardAttackRange = SageBinaryBinder::iniQuantizeNum(src.guardAttackRange);
		d->m_updateRate = src.updateRateRaw;
		for (const std::string &gs : src.guardStatus)
			d->m_guardStatus.push_back(AsciiString(gs.c_str()));
		if (!src.guardMarkerObject.empty()) d->m_guardMarkerObject = src.guardMarkerObject.c_str();
		for (const auto &go : src.guardOffsets)
		{
			Coord3D c;
			c.x = SageBinaryBinder::iniQuantizeNum(go.x);
			c.y = SageBinaryBinder::iniQuantizeNum(go.y);
			c.z = SageBinaryBinder::iniQuantizeNum(go.z);
			d->m_guardOffsets.push_back(c);
		}
		if (!src.disabledTypesToProcess.empty())
			bindBitFlagsTokens(src.disabledTypesToProcess, d->m_disabledTypesToProcess);
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_ADD_TO_LURE:
	{
		RA3AddToLureSpecialPowerModuleData *d = static_cast<RA3AddToLureSpecialPowerModuleData *>(md);
		bindSpecialPowerBaseData(src.spBase, d);
		d->m_lureLinkId = src.lureLinkId;
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.oclName.empty() && TheObjectCreationListStore) d->m_ocl = TheObjectCreationListStore->findObjectCreationList(src.oclName.c_str());
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_REACTION_FX:
	{
		RA3ReactionFXOnDamageModuleData *d = static_cast<RA3ReactionFXOnDamageModuleData *>(md);
		for (const auto &tr : src.reactionTriggers)
		{
			RA3ReactionFXOnDamageModuleData::TriggerEntry e;
			e.isHealing = tr.isHealing ? TRUE : FALSE;
			e.percentDamagedThreshold = tr.threshold;
			e.cooldownFrames = tr.cooldownFrames;
			e.resetTimerWhenBlocked = tr.resetTimer ? TRUE : FALSE;
			if (!tr.voice.empty()) e.voiceName = tr.voice.c_str();
			if (!tr.sound.empty()) e.soundName = tr.sound.c_str();
			if (!tr.sourceFilter.empty()) e.sourceFilter.parseString(tr.sourceFilter.c_str());
			d->m_triggers.push_back(std::move(e));
		}
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_GATE_OPEN_CLOSE:
	{
		RA3GateOpenAndCloseBehaviorModuleData *d = static_cast<RA3GateOpenAndCloseBehaviorModuleData *>(md);
		d->m_resetFrames = src.resetFrames;
		d->m_percentOpenForPathing = SageBinaryBinder::iniQuantizeNum(src.percentOpenForPathing);
		d->m_openByDefault = src.openByDefault ? TRUE : FALSE;
		d->m_repelCollidingUnits = src.repelCollidingUnits ? TRUE : FALSE;
		if (!src.soundOpeningLoop.empty()) d->m_soundOpeningLoop = src.soundOpeningLoop.c_str();
		if (!src.soundClosingLoop.empty()) d->m_soundClosingLoop = src.soundClosingLoop.c_str();
		if (!src.soundFinishedOpen.empty()) d->m_soundFinishedOpen = src.soundFinishedOpen.c_str();
		if (!src.soundFinishedClose.empty()) d->m_soundFinishedClose = src.soundFinishedClose.c_str();
		if (!src.geometriesForOpen.empty()) assignAsciiVec(src.geometriesForOpen, d->m_geometriesForOpen);
		if (!src.geometriesForClosed.empty()) assignAsciiVec(src.geometriesForClosed, d->m_geometriesForClosed);
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_DYNAMICS_COLLIDE:
	{
		RA3DynamicsCollideBehaviorModuleData *d = static_cast<RA3DynamicsCollideBehaviorModuleData *>(md);
		d->m_hasDamage = src.hasDamage ? TRUE : FALSE;
		d->m_maxMagnitude = SageBinaryBinder::iniQuantizeNum(src.maxMagnitude);
		d->m_damageAmount = SageBinaryBinder::iniQuantizeNum(src.damageAmount);
		d->m_damageRadius = SageBinaryBinder::iniQuantizeNum(src.damageRadius);
		if (!src.damageType.empty())
		{
			const int dt = indexInList(src.damageType.c_str(), DamageTypeFlags::getBitNames());
			if (dt >= 0) d->m_damageType = (DamageType)dt;
		}
		if (!src.deathType.empty())
		{
			const int dth = indexInList(src.deathType.c_str(), kBinderDeathNames);
			if (dth >= 0) d->m_deathType = (DeathType)dth;
		}
		d->m_killSelfOnImpact = src.killSelfOnImpact ? TRUE : FALSE;
		if (!src.damageFilter.empty()) d->m_damageFilter.parseString(src.damageFilter.c_str());
		d->m_hasAudio = src.hasAudio ? TRUE : FALSE;
		d->m_minImpactVelocity = SageBinaryBinder::iniQuantizeNum(src.minImpactVelocity);
		for (const auto &sb : src.soundBands)
		{
			RA3DynamicsCollideBehaviorModuleData::SoundBand b;
			b.minMagSqr = sb.minMagSqr;
			b.maxMagSqr = sb.maxMagSqr;
			b.soundName = sb.sound.c_str();
			d->m_soundBands.push_back(std::move(b));
		}
		d->m_enableDynamicsOnCollide = src.enableDynamicsOnCollide ? TRUE : FALSE;
		d->m_weight = SageBinaryBinder::iniQuantizeNum(src.weight);
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_SPAWN_CRATE:
	{
		RA3SpawnCrateUpdateModuleData *d = static_cast<RA3SpawnCrateUpdateModuleData *>(md);
		d->m_maxCrates = src.maxCrates;
		d->m_createFrequency = SageBinaryBinder::msToFramesDuration(src.createFrequencyMs);
		d->m_crateLifetime = SageBinaryBinder::msToFramesDuration(src.crateLifetimeMs);
		d->m_mapExclusionMargin = SageBinaryBinder::iniQuantizeNum(src.mapExclusionMargin);
		d->m_blockingUnitRange = SageBinaryBinder::iniQuantizeNum(src.blockingUnitRange);
		d->m_blockingStartRange = SageBinaryBinder::iniQuantizeNum(src.blockingStartRange);
		d->m_deleteExpiredCrates = src.deleteExpiredCrates ? TRUE : FALSE;
		for (const std::string &cn : src.crateList)
			d->m_crateList.push_back(AsciiString(cn.c_str()));
		if (!src.blockingFilter.empty()) d->m_blockingFilter.parseString(src.blockingFilter.c_str());
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_DISTRIBUTE_ENERGY:
	{
		RA3DistributeEnergyBehaviorModuleData *d = static_cast<RA3DistributeEnergyBehaviorModuleData *>(md);
		d->m_comradePercentage = SageBinaryBinder::iniQuantizeNum(src.comradePercentagePct) / 100.0f;
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_SELECTIVE_VISIBILITY:
	{
		RA3SelectiveVisibilityBehaviorModuleData *d = static_cast<RA3SelectiveVisibilityBehaviorModuleData *>(md);
		d->m_allowedMask = src.allowedMask;
		d->m_updateRate = SageBinaryBinder::msToFramesDuration(src.updateRateMs);
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_UNIT_VISION:
	{
		RA3UnitVisionBehaviorModuleData *d = static_cast<RA3UnitVisionBehaviorModuleData *>(md);
		d->m_updateRate = src.unitVisionFrames > 0 ? src.unitVisionFrames : SageBinaryBinder::msToFramesDuration(src.updateRateMs);
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_ACTIVATE_POWER_ON_CREATE:
	{
		RA3ActivatePowerOnCreateModuleData *d = static_cast<RA3ActivatePowerOnCreateModuleData *>(md);
		if (!src.activateSpecialPower.empty() && TheSpecialPowerStore)
			d->m_specialPowerTemplate = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.activateSpecialPower.c_str()));
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_RUN_OFF_MAP:
	{
		RA3RunOffMapBehaviorModuleData *d = static_cast<RA3RunOffMapBehaviorModuleData *>(md);
		d->m_requiresSpecificTrigger = src.requiresSpecificTrigger ? TRUE : FALSE;
		if (!src.waypointName.empty()) d->m_waypointName = src.waypointName.c_str();
		d->m_dieOnMap = src.dieOnMap ? TRUE : FALSE;
		d->m_flyingOffMap = src.flyingOffMap ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_SET_LOCO_SPEED:
	{
		RA3SetLocomotorSpeedUpdateModuleData *d = static_cast<RA3SetLocomotorSpeedUpdateModuleData *>(md);
		d->m_type = src.locoType;
		d->m_speedToSet = SageBinaryBinder::iniQuantizeNum(src.speedToSet);
		d->m_deltaPerUpdate = SageBinaryBinder::iniQuantizeNum(src.deltaPerUpdate);
		d->m_otherScaredScanRangeMultiplier = SageBinaryBinder::iniQuantizeNum(src.otherScaredMultiplier);
		d->m_range = SageBinaryBinder::iniQuantizeNum(src.locoRange);
		d->m_updatePeriod = SageBinaryBinder::msToFramesDuration(src.updatePeriodMs);
		if (src.hasVisionArc) d->m_visionArc = SageBinaryBinder::degToRad(src.visionArcDeg);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_HEAL_CRATE:
	{
		HealCrateCollideModuleData *d = static_cast<HealCrateCollideModuleData *>(md);
		bindCrateBaseData(src, d);
		d->m_range = SageBinaryBinder::iniQuantizeNum(src.healRange);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_MONEY_CRATE:
	{
		MoneyCrateCollideModuleData *d = static_cast<MoneyCrateCollideModuleData *>(md);
		bindCrateBaseData(src, d);
		d->m_moneyProvided = src.moneyProvided;
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_VETERANCY_CRATE:
	{
		VeterancyCrateCollideModuleData *d = static_cast<VeterancyCrateCollideModuleData *>(md);
		bindCrateBaseData(src, d);
		d->m_rangeOfEffect = src.vetEffectRange;
		d->m_addsOwnerVeterancy = src.addsOwnerVeterancy ? TRUE : FALSE;
		d->m_isPilot = src.isPilot ? TRUE : FALSE;
		d->m_affectsUpToLevel = src.affectsUpToLevel;
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_UNIT_CRATE:
	{
		UnitCrateCollideModuleData *d = static_cast<UnitCrateCollideModuleData *>(md);
		bindCrateBaseData(src, d);
		d->m_unitCount = src.unitCount;
		if (!src.unitName.empty()) d->m_unitType = src.unitName.c_str();
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_SALVAGE_CRATE:
	{
		SalvageCrateCollideModuleData *d = static_cast<SalvageCrateCollideModuleData *>(md);
		bindCrateBaseData(src, d);
		d->m_weaponChance = SageBinaryBinder::iniQuantizeNum(src.weaponChancePct) / 100.0f;
		d->m_levelChance = SageBinaryBinder::iniQuantizeNum(src.levelChancePct) / 100.0f;
		d->m_moneyChance = SageBinaryBinder::iniQuantizeNum(src.moneyChancePct) / 100.0f;
		d->m_minimumMoney = src.minMoney;
		d->m_maximumMoney = src.maxMoney;
		d->m_levelUpRadius = SageBinaryBinder::iniQuantizeNum(src.levelUpRadius);
		d->m_allowAIPickup = src.allowAIPickup ? TRUE : FALSE;
		d->m_ra3AnyUnitPickup = src.ra3AnyUnitPickup ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_SHROUD_CRATE:
	{
		CrateCollideModuleData *d = static_cast<CrateCollideModuleData *>(md);
		bindCrateBaseData(src, d);
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_ATTRIBUTE_CRATE:
	{
		RA3AttributeCrateCollideModuleData *d = static_cast<RA3AttributeCrateCollideModuleData *>(md);
		bindCrateBaseData(src, d);
		d->m_mode = src.crateMode;
		if (!src.attributeModifier.empty()) d->m_attributeModifier = src.attributeModifier.c_str();
		d->m_applyToSelf = src.applyToSelf ? TRUE : FALSE;
		d->m_allowAIPickup = src.allowAIPickup ? TRUE : FALSE;
		d->m_attrChance = SageBinaryBinder::iniQuantizeNum(src.attrCrateChance);
		d->m_unitChance = SageBinaryBinder::iniQuantizeNum(src.unitCrateChance);
		d->m_bombChance = SageBinaryBinder::iniQuantizeNum(src.bombCrateChance);
		d->m_healChance = SageBinaryBinder::iniQuantizeNum(src.healCrateChance);
		d->m_moneyChance = SageBinaryBinder::iniQuantizeNum(src.moneyCrateChance);
		d->m_shroudChance = SageBinaryBinder::iniQuantizeNum(src.shroudCrateChance);
		d->m_vetChance = SageBinaryBinder::iniQuantizeNum(src.vetCrateChance);
		for (const std::string &rt : src.randomTemplates)
			d->m_randomTemplates.push_back(AsciiString(rt.c_str()));
		break;
	}
	default:
		break;
	}
}

void bindRA3PowerDroneIntelData(const Sage::BinaryRA3PowerDroneIntelSpec &src, ModuleData *md)
{
	switch (src.subKind)
	{
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_DIE_ON_PRODUCER_DEATH:
	{
		RA3DieOnProducerDeathModuleData *d = static_cast<RA3DieOnProducerDeathModuleData *>(md);
		d->m_dieOnProducerDisabled = src.dieOnProducerDisabled ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_SLAVED_UPDATE:
	{
		RA3SlavedUpdateModuleData *d = static_cast<RA3SlavedUpdateModuleData *>(md);
		d->m_leashRange = SageBinaryBinder::iniQuantizeNum(src.leashRange);
		d->m_guardMaxRange = SageBinaryBinder::iniQuantizeNum(src.guardMaxRange);
		d->m_guardWanderRange = SageBinaryBinder::iniQuantizeNum(src.guardWanderRange);
		d->m_attackRange = SageBinaryBinder::iniQuantizeNum(src.attackRange);
		d->m_dieOnMastersDeath = src.dieOnMastersDeath ? TRUE : FALSE;
		d->m_spawnedSlave = src.spawnedSlave ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_SLAVE_WATCHER:
	{
		RA3SlaveWatcherModuleData *d = static_cast<RA3SlaveWatcherModuleData *>(md);
		for (const std::string &u : src.removeUpgrades) d->m_removeUpgrades.push_back(AsciiString(u.c_str()));
		d->m_letSlaveLive = src.letSlaveLive ? TRUE : FALSE;
		d->m_forceSameTeam = src.forceSameTeam ? TRUE : FALSE;
		d->m_watchingSpawnedSlave = src.watchingSpawnedSlave ? TRUE : FALSE;
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		if (src.hasRA3LetSlaveLive) d->m_ra3LetSlaveLive = src.ra3LetSlaveLive ? TRUE : FALSE;
		d->m_ra3ShareUpgrades = src.ra3ShareUpgrades ? TRUE : FALSE;
		for (const std::string &u : src.ra3GrantUpgrades) d->m_ra3GrantUpgrades.push_back(AsciiString(u.c_str()));
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_PASSIVE_AREA_EFFECT:
	{
		RA3PassiveAreaEffectModuleData *d = static_cast<RA3PassiveAreaEffectModuleData *>(md);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		d->m_pointsPerSecond = SageBinaryBinder::iniQuantizeNum(src.pointsPerSecond);
		if (src.hasPercentPerSecond) d->m_percentPerSecond = SageBinaryBinder::iniQuantizeNum(src.percentPerSecondPct) / 100.0f;
		if (src.hasRA3PercentRaw) d->m_ra3PercentRaw = SageBinaryBinder::iniQuantizeNum(src.ra3PercentRaw);
		d->m_maxBeneficiaries = src.maxBeneficiaries;
		d->m_affectAttached = src.affectAttached ? TRUE : FALSE;
		d->m_woundedOnly = src.woundedOnly ? TRUE : FALSE;
		d->m_nonStackable = src.nonStackable ? TRUE : FALSE;
		d->m_affectContained = src.affectContained ? TRUE : FALSE;
		if (src.hasAffectUnderAttack) d->m_affectUnderAttack = src.affectUnderAttack ? TRUE : FALSE;
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.secondFilter.empty()) d->m_containerFilter.parseString(src.secondFilter.c_str());
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		if (!src.fxName.empty() && TheFXListStore) d->m_healFX = TheFXListStore->findFXList(src.fxName.c_str());
		if (!src.disabledTypes.empty()) bindBitFlagsTokens(src.disabledTypes, d->m_disabledTypesToProcess);
		if (src.hasSurveyDelayFrames) d->m_surveyDelayFrames = src.surveyDelayFrames;
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_ASSIGN_SLAVES_POWER:
	{
		SpecialPowerModuleData *d = static_cast<SpecialPowerModuleData *>(md);
		bindSpecialPowerBaseData(src.spBase, d);
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_FLUNG_UPDATE:
	{
		RA3FlungUpdateModuleData *d = static_cast<RA3FlungUpdateModuleData *>(md);
		if (src.hasOrientToFlight) d->m_orientToFlight = src.orientToFlight ? TRUE : FALSE;
		if (src.ra3FallStep)
		{
			d->m_ra3FallStep = TRUE;
			d->m_ra3FallSpeed = SageBinaryBinder::iniQuantizeNum(src.ra3FallSpeed);
			d->m_ra3FallDelta = SageBinaryBinder::iniQuantizeNum(src.ra3FallDelta);
			d->m_ra3FallTime = SageBinaryBinder::iniQuantizeNum(src.ra3FallTime);
			d->m_ra3FallEasing = SageBinaryBinder::iniQuantizeNum(src.ra3FallEasing);
			d->m_ra3FallHeight = SageBinaryBinder::iniQuantizeNum(src.ra3FallHeight);
			d->m_ra3FallDamping = SageBinaryBinder::iniQuantizeNum(src.ra3FallDamping);
		}
		if (src.ra3HeightDie)
		{
			d->m_ra3HeightDie = TRUE;
			d->m_ra3HdTarget = SageBinaryBinder::iniQuantizeNum(src.ra3HdTarget);
			d->m_ra3HdDelay = src.ra3HdDelay;
			d->m_ra3HdStructures = src.ra3HdStructures ? TRUE : FALSE;
			d->m_ra3HdMovingDown = src.ra3HdMovingDown ? TRUE : FALSE;
			d->m_ra3HdSnap = src.ra3HdSnap ? TRUE : FALSE;
		}
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_BOMBARD_AREA:
	{
		RA3BombardAreaUpdateModuleData *d = static_cast<RA3BombardAreaUpdateModuleData *>(md);
		if (!src.weaponName.empty()) d->m_weaponName = src.weaponName.c_str();
		d->m_maxShots = src.maxShots;
		if (src.hasDelayMin) d->m_delayMin = SageBinaryBinder::msToFramesDuration(src.delayMinMs);
		if (src.hasDelayMax) d->m_delayMax = SageBinaryBinder::msToFramesDuration(src.delayMaxMs);
		d->m_spreadMin = SageBinaryBinder::iniQuantizeNum(src.spreadMin);
		d->m_spreadMax = SageBinaryBinder::iniQuantizeNum(src.spreadMax);
		if (src.hasRA3DelayFramesMin) d->m_ra3DelayLo = src.ra3DelayFramesMin;
		if (src.hasRA3DelayFramesMax) d->m_ra3DelayHi = src.ra3DelayFramesMax;
		d->m_ra3UsePlayerStore = src.ra3UsePlayerStore ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_SUCK_UP_OBJECTS:
	{
		RA3SuckUpObjectsUpdateModuleData *d = static_cast<RA3SuckUpObjectsUpdateModuleData *>(md);
		if (src.hasInitialDelay) d->m_initialDelay = SageBinaryBinder::msToFramesDuration(src.initialDelayMs);
		if (src.hasDuration) d->m_duration = SageBinaryBinder::msToFramesDuration(src.durationMs);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		d->m_deathHeight = SageBinaryBinder::iniQuantizeNum(src.deathHeight);
		d->m_liftVelocity = SageBinaryBinder::iniQuantizeNum(src.liftVelocity);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_SQUEEZE_FLING:
	{
		RA3SqueezeFlingUpdateModuleData *d = static_cast<RA3SqueezeFlingUpdateModuleData *>(md);
		if (src.hasDelayBetweenVictims) d->m_delayBetweenVictims = SageBinaryBinder::msToFramesDuration(src.delayBetweenVictimsMs);
		d->m_effectDistance = SageBinaryBinder::iniQuantizeNum(src.effectDistance);
		d->m_gatherAcceleration = SageBinaryBinder::iniQuantizeNum(src.gatherAcceleration);
		d->m_heightOffGround = SageBinaryBinder::iniQuantizeNum(src.heightOffGround);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (src.hasRA3ScanTime) d->m_ra3ScanTime = SageBinaryBinder::iniQuantizeNum(src.ra3ScanTime);
		if (src.hasRA3DelayTime) d->m_ra3DelayTime = SageBinaryBinder::iniQuantizeNum(src.ra3DelayTime);
		if (!src.secondFilter.empty()) d->m_ra3KillFilter.parseString(src.secondFilter.c_str());
		if (!src.ra3ArmTemplate.empty()) d->m_ra3ArmTemplate = src.ra3ArmTemplate.c_str();
		if (src.hasRA3ModelLength) d->m_ra3ModelLength = SageBinaryBinder::iniQuantizeNum(src.ra3ModelLength);
		if (!src.ra3VictimShader.empty()) d->m_ra3VictimShader = src.ra3VictimShader.c_str();
		for (const auto &pb : src.ra3Particles)
		{
			RA3SqueezeFlingUpdateModuleData::RA3ParticleBonePair p;
			p.srcBone = pb.srcBone.c_str();
			p.dstBone = pb.dstBone.c_str();
			p.particleSys = pb.particleSys.c_str();
			d->m_ra3Particles.push_back(std::move(p));
		}
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_DESTROY_OBJECTS:
	{
		RA3DestroyObjectsUpdateModuleData *d = static_cast<RA3DestroyObjectsUpdateModuleData *>(md);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_STRAFE_AREA:
	{
		RA3StrafeAreaUpdateModuleData *d = static_cast<RA3StrafeAreaUpdateModuleData *>(md);
		if (!src.weaponName.empty()) d->m_weaponName = src.weaponName.c_str();
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		d->m_preattackDistance = SageBinaryBinder::iniQuantizeNum(src.preattackDistance);
		d->m_useTargetChooser = src.useTargetChooser ? TRUE : FALSE;
		if (!src.secondFilter.empty()) d->m_chooserFilter.parseString(src.secondFilter.c_str());
		d->m_randomPositionOnOverflow = src.randomPositionOnOverflow ? TRUE : FALSE;
		d->m_ra3FleeStraightAhead = src.ra3FleeStraightAhead ? TRUE : FALSE;
		d->m_ra3MinRadius = SageBinaryBinder::iniQuantizeNum(src.ra3MinRadius);
		d->m_ra3DivingFloor = SageBinaryBinder::iniQuantizeNum(src.ra3DivingFloor);
		d->m_ra3JitterOffset = SageBinaryBinder::iniQuantizeNum(src.ra3JitterOffset);
		d->m_ra3CannotIdle = src.ra3CannotIdle ? TRUE : FALSE;
		d->m_ra3ShotsPerFrame = src.ra3ShotsPerFrame;
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_STRAFE_CHOOSER:
	{
		RA3StrafeChooserModuleData *d = static_cast<RA3StrafeChooserModuleData *>(md);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		d->m_maxAttacks = src.maxAttacksPerTarget;
		d->m_overflowRandom = src.randomPositionOnOverflow ? TRUE : FALSE;
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_LINE_SEGMENT_DAMAGE:
	{
		RA3LineSegmentDamageUpdateModuleData *d = static_cast<RA3LineSegmentDamageUpdateModuleData *>(md);
		if (src.hasNodeLifetime) d->m_nodeLifetime = SageBinaryBinder::msToFramesDuration(src.nodeLifetimeMs);
		if (src.hasDamageInterval) d->m_damageInterval = SageBinaryBinder::msToFramesDuration(src.damageIntervalMs);
		d->m_distance = SageBinaryBinder::iniQuantizeNum(src.distance);
		d->m_damage = SageBinaryBinder::iniQuantizeNum(src.damage);
		if (!src.damageType.empty())
		{
			const Int bit = DamageTypeFlags::getSingleBitFromName(src.damageType.c_str());
			if (bit >= 0) d->m_damageType = (DamageType)bit;
		}
		if (!src.deathType.empty())
		{
			const int dth = indexInList(src.deathType.c_str(), kBinderDeathNames);
			if (dth >= 0) d->m_deathType = (DeathType)dth;
		}
		d->m_tolerance = SageBinaryBinder::iniQuantizeNum(src.tolerance);
		d->m_maxHeight = SageBinaryBinder::iniQuantizeNum(src.maxHeight);
		for (const std::string &s : src.forbiddenDamageStatus) d->m_forbiddenDamageStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.fxName.empty() && TheFXListStore) d->m_nodeFX = TheFXListStore->findFXList(src.fxName.c_str());
		if (!src.weaponName.empty() && TheWeaponStore) d->m_weapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_ATTR_MOD_AURA:
	{
		RA3AttributeModifierAuraUpdateModuleData *d = static_cast<RA3AttributeModifierAuraUpdateModuleData *>(md);
		if (!src.modifier.empty()) d->m_modifier = src.modifier.c_str();
		if (src.hasRefreshDelay) d->m_refreshDelay = SageBinaryBinder::msToFramesDuration(src.refreshDelayMs);
		d->m_range = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		d->m_allowSelf = src.allowSelf ? TRUE : FALSE;
		if (src.hasAllowPowerWhenAttacking) d->m_allowPowerWhenAttacking = src.allowPowerWhenAttacking ? TRUE : FALSE;
		d->m_ra3ContainedOnly = src.ra3ContainedOnly ? TRUE : FALSE;
		d->m_ra3AttacheeOnly = src.ra3AttacheeOnly ? TRUE : FALSE;
		d->m_ra3HordeMembersOnly = src.ra3HordeMembersOnly ? TRUE : FALSE;
		if (!src.ra3RequiredStatus.empty()) assignAsciiVec(src.ra3RequiredStatus, d->m_ra3RequiredStatus);
		d->m_ra3RunWhileDead = src.ra3RunWhileDead ? TRUE : FALSE;
		if (src.hasRA3MaxActiveRank) d->m_ra3MaxActiveRank = src.ra3MaxActiveRank;
		d->m_ra3AntiCategory = src.ra3AntiCategory;
		if (src.hasRA3RefreshSeconds) d->m_ra3RefreshSeconds = SageBinaryBinder::iniQuantizeNum(src.ra3RefreshSeconds);
		d->m_ra3ShowDebugCircle = src.ra3ShowDebugCircle ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_GATHER_EJECT:
	{
		RA3GatherEjectUpdateModuleData *d = static_cast<RA3GatherEjectUpdateModuleData *>(md);
		if (src.hasDuration) d->m_lifetime = SageBinaryBinder::msToFramesDuration(src.durationMs);
		d->m_slots = src.slots;
		if (src.hasScanTime) d->m_scanTime = SageBinaryBinder::msToFramesDuration(src.scanTimeMs);
		d->m_heightOffGround = SageBinaryBinder::iniQuantizeNum(src.heightOffGround);
		d->m_effectDistance = SageBinaryBinder::iniQuantizeNum(src.effectDistance);
		d->m_liftOffGroundDistance = SageBinaryBinder::iniQuantizeNum(src.liftOffGroundDistance);
		d->m_gatherAcceleration = SageBinaryBinder::iniQuantizeNum(src.gatherAcceleration);
		if (src.hasRotationSpeed)
		{
			d->m_rotationSpeed.x = SageBinaryBinder::iniQuantizeNum(src.rotX);
			d->m_rotationSpeed.y = SageBinaryBinder::iniQuantizeNum(src.rotY);
			d->m_rotationSpeed.z = SageBinaryBinder::iniQuantizeNum(src.rotZ);
		}
		if (src.hasUnitSpacing)
		{
			d->m_unitSpacing.x = SageBinaryBinder::iniQuantizeNum(src.spaceX);
			d->m_unitSpacing.y = SageBinaryBinder::iniQuantizeNum(src.spaceY);
			d->m_unitSpacing.z = SageBinaryBinder::iniQuantizeNum(src.spaceZ);
		}
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_ENCLOSE_UPDATE:
	{
		RA3EncloseUpdateModuleData *d = static_cast<RA3EncloseUpdateModuleData *>(md);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (!src.fxName.empty() && TheFXListStore) d->m_hitFX = TheFXListStore->findFXList(src.fxName.c_str());
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (src.hasRA3RingInnerRadius) d->m_ra3RingInnerRadius = SageBinaryBinder::iniQuantizeNum(src.ra3RingInnerRadius);
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_MONITOR_SP_TIMER:
	{
		RA3MonitorSpecialPowerTimerUpdateModuleData *d = static_cast<RA3MonitorSpecialPowerTimerUpdateModuleData *>(md);
		if (!src.specialPowerName.empty() && TheSpecialPowerStore)
			d->m_specialPower = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerName.c_str()));
		if (!src.modelConditionNames.empty())
			bindBitFlagsTokens(src.modelConditionNames, d->m_readyCondition);
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_CAPTURE_AND_GIVE_UPGRADE:
	{
		RA3CaptureAndGiveUpgradeModuleData *d = static_cast<RA3CaptureAndGiveUpgradeModuleData *>(md);
		d->m_allies = src.unificationAllies ? TRUE : FALSE;
		for (const auto &gr : src.upgradeGrants)
		{
			RA3CaptureAndGiveUpgradeModuleData::Grant g;
			g.count = gr.first;
			g.upgrade = gr.second.c_str();
			d->m_grants.push_back(std::move(g));
		}
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_MONITOR_CONDITION:
	{
		RA3MonitorConditionUpdateModuleData *d = static_cast<RA3MonitorConditionUpdateModuleData *>(md);
		if (!src.modelConditionNames.empty())
			bindBitFlagsTokens(src.modelConditionNames, d->m_conditions);
		if (src.hasPreDelay) d->m_preDelay = SageBinaryBinder::msToFramesDuration(src.preDelayMs);
		if (src.hasPostDelay) d->m_postDelay = SageBinaryBinder::msToFramesDuration(src.postDelayMs);
		d->m_dumpOre = src.dumpOre ? TRUE : FALSE;
		if (!src.oclName.empty() && TheObjectCreationListStore) d->m_ocl = TheObjectCreationListStore->findObjectCreationList(src.oclName.c_str());
		for (const std::string &lo : src.laterObjects)
			d->m_laterObjects.push_back(AsciiString(lo.c_str()));
		break;
	}
	default:
		break;
	}
}

void bindRA3CombatAbilityData(const Sage::BinaryRA3CombatAbilitySpec &src, ModuleData *md)
{
	switch (src.subKind)
	{
	case Sage::BinaryRA3CombatAbilitySpec::RCA_FIRE_WEAPON:
	{
		RA3FireWeaponUpdateModuleData *d = static_cast<RA3FireWeaponUpdateModuleData *>(md);
		if (!src.weaponName.empty()) d->m_weaponName = src.weaponName.c_str();
		if (src.hasInitialDelay) d->m_initialDelay = SageBinaryBinder::msToFramesDuration(src.initialDelayMs);
		if (src.hasInitialDelayR4) d->m_initialDelayR4 = SageBinaryBinder::msToFramesDuration(src.initialDelayR4Ms);
		if (src.hasInterval) d->m_interval = SageBinaryBinder::msToFramesDuration(src.intervalMs);
		d->m_oneShot = src.oneShot ? TRUE : FALSE;
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &tok : src.activeWhenDisabled)
		{
			const char *t = _stricmp(tok.c_str(), "USER_PARALYZED") == 0 ? "PARALYZED" : tok.c_str();
			AsciiString name("DISABLED_");
			name.concat(t);
			Int bit = DisabledMaskType::getSingleBitFromName(name.str());
			if (bit < 0) bit = DisabledMaskType::getSingleBitFromName(t);
			if (bit >= 0) d->m_activeWhenDisabled.set(bit);
		}
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_SCATTER:
	{
		RA3ScatterUpdateModuleData *d = static_cast<RA3ScatterUpdateModuleData *>(md);
		if (!src.weaponName.empty()) d->m_weaponName = src.weaponName.c_str();
		d->m_amount = src.amount;
		if (src.hasDelay) d->m_delay = SageBinaryBinder::msToFramesDuration(src.delayMs);
		if (src.hasLaserLifetime) d->m_laserLifetime = SageBinaryBinder::msToFramesDuration(src.laserLifetimeMs);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		d->m_ra3Scatter3D = src.ra3Scatter3D ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_MOVEMENT_ABILITY:
	{
		RA3MovementAbilityUpdateModuleData *d = static_cast<RA3MovementAbilityUpdateModuleData *>(md);
		if (!src.specialPowerTemplate.empty() && TheSpecialPowerStore)
			d->m_specialPowerTemplate = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerTemplate.c_str()));
		d->m_targeted = src.targeted ? TRUE : FALSE;
		if (src.hasDuration) d->m_duration = SageBinaryBinder::msToFramesDuration(src.durationMs);
		if (src.hasBusyOnExit) d->m_busyOnExit = SageBinaryBinder::msToFramesDuration(src.busyOnExitMs);
		if (!src.modelConditions.empty()) bindBitFlagsTokens(src.modelConditions, d->m_conditions);
		for (const std::string &s : src.statuses) d->m_statuses.push_back(AsciiString(s.c_str()));
		if (!src.locomotorSet.empty())
			d->m_locomotorSet = indexInList(src.locomotorSet.c_str(), kBinderLocomotorSetNames);
		if (src.hasCollisionBounceHeight) d->m_ra3BounceHeight = src.collisionBounceHeight;
		if (src.hasCollisionBounceDistance) d->m_ra3BounceDistance = src.collisionBounceDistance;
		if (src.hasCollisionBounceSpeedScalar) d->m_ra3BounceSpeedScalar = src.collisionBounceSpeedScalar;
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_ATTACH:
	{
		static const struct { const char *name; UnsignedInt bit; } kAttachFlags[] = {
			{ "ONE_ATTACH_PER_PARENT", RA3AttachUpdateModuleData::ONE_ATTACH_PER_PARENT },
			{ "STICK_TO_PARENT", RA3AttachUpdateModuleData::STICK_TO_PARENT },
			{ "DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS", RA3AttachUpdateModuleData::DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS },
			{ "DIE_WHEN_PARENT_DIES_FROM_NOT_ME", RA3AttachUpdateModuleData::DIE_WHEN_PARENT_DIES_FROM_NOT_ME },
			{ "DETACH_WHEN_PARENT_UNMANNED", RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_UNMANNED },
			{ "MOVE_ORDER_FORCES_DETACH", RA3AttachUpdateModuleData::MOVE_ORDER_FORCES_DETACH },
			{ "DETACH_WHEN_IDLE", RA3AttachUpdateModuleData::DETACH_WHEN_IDLE },
			{ "DETACH_WHEN_PARENT_HEALED", RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_HEALED },
			{ "PARENT_MUST_BE_FULL_HEALTH_TO_DETACH", RA3AttachUpdateModuleData::PARENT_MUST_BE_FULL_HEALTH_TO_DETACH },
			{ "DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE", RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE },
			{ "FIND_BEST_PARENT", RA3AttachUpdateModuleData::FIND_BEST_PARENT },
			{ "SCAN_FOR_NEW_PARENT_WHEN_DETACHED", RA3AttachUpdateModuleData::SCAN_FOR_NEW_PARENT_WHEN_DETACHED },
			{ "UNCONTAINED_ONLY", RA3AttachUpdateModuleData::UNCONTAINED_ONLY },
			{ "USE_GEOMETRY", RA3AttachUpdateModuleData::USE_GEOMETRY },
			{ "TELEPORT", RA3AttachUpdateModuleData::TELEPORT },
		};
		RA3AttachUpdateModuleData *d = static_cast<RA3AttachUpdateModuleData *>(md);
		for (const std::string &s : src.parentStatus) d->m_parentStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.attachedStatus) d->m_attachedStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &cn : src.attachedConditions)
		{
			if (_stricmp(cn.c_str(), "HIDDEN") == 0)
				d->m_hidden = TRUE;
			const Int bit = ModelConditionFlags::getSingleBitFromName(cn.c_str());
			if (bit >= 0)
				d->m_attachedConditions.set(bit);
		}
		for (const std::string &s : src.forbiddenParentStatus) d->m_forbiddenParentStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.ignoreForbiddenParentStatus) d->m_ignoreForbiddenParentStatus.push_back(AsciiString(s.c_str()));
		if (!src.attachFlags.empty())
		{
			UnsignedInt flg = 0;
			for (const std::string &fn : src.attachFlags)
				for (size_t i = 0; i < ARRAY_SIZE(kAttachFlags); ++i)
					if (_stricmp(fn.c_str(), kAttachFlags[i].name) == 0)
						flg |= kAttachFlags[i].bit;
			d->m_flags = flg;
		}
		if (!src.fxName.empty() && TheFXListStore) d->m_attachFX = TheFXListStore->findFXList(src.fxName.c_str());
		if (!src.secondFXName.empty() && TheFXListStore) d->m_detachFX = TheFXListStore->findFXList(src.secondFXName.c_str());
		for (const std::string &s : src.parentStatusAttached) d->m_parentStatusAttached.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.parentStatusToPrefer) d->m_parentStatusToPrefer.push_back(AsciiString(s.c_str()));
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		d->m_range = SageBinaryBinder::iniQuantizeNum(src.range);
		if (src.hasCloseEnoughRange) d->m_closeEnoughRange = SageBinaryBinder::iniQuantizeNum(src.closeEnoughRange);
		if (src.hasInitialDelay) d->m_initialAttachDelay = SageBinaryBinder::msToFramesDuration(src.initialDelayMs);
		if (src.hasIdleScanDelay)
		{
			d->m_idleScanDelay = (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)src.idleScanDelayMs));
			const UnsignedInt cut = (UnsignedInt)ConvertDurationFromMsecsToFrames((Real)src.idleScanDelayMs);
			d->m_ra3IdleScanFrames = cut > 0 ? cut : 1u;
		}
		if (src.hasMoneyOnParentDeath) d->m_moneyOnParentDeath = SageBinaryBinder::iniQuantizeNum(src.moneyOnParentDeathPct) / 100.0f;
		for (const std::string &s : src.moneyRequiredStatus) d->m_moneyRequiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.moneyForbiddenStatus) d->m_moneyForbiddenStatus.push_back(AsciiString(s.c_str()));
		if (!src.weaponName.empty() && TheWeaponStore) d->m_specialWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
		for (const std::string &s : src.fireConditionsOnParent) d->m_fireConditionsOnParent.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.preventEnteringStatusOnParent) d->m_preventEnteringStatusOnParent.push_back(AsciiString(s.c_str()));
		d->m_allowTriggerOnAllies = src.allowTriggerOnAllies ? TRUE : FALSE;
		for (const std::string &s : src.ra3LeechModifiers) d->m_ra3LeechModifiers.push_back(AsciiString(s.c_str()));
		if (src.hasRA3Flags)
		{
			d->m_ra3Flags = src.ra3Flags;
			d->m_ra3HasFlags = TRUE;
		}
		if (src.hasRA3NotLeechDamage) d->m_ra3NotLeechDamage = parseDamageTypeFlagsSpec(src.ra3NotLeechDamageSpec);
		if (src.hasRA3NotLeechDeath) d->m_ra3NotLeechDeath = parseDeathTypeFlagsSpec(src.ra3NotLeechDeathSpec);
		for (const std::string &s : src.ra3ParentStatusToCopy) d->m_ra3ParentStatusToCopy.push_back(AsciiString(s.c_str()));
		if (!src.ra3ParentDeathType.empty())
		{
			const int dt = indexInList(src.ra3ParentDeathType.c_str(), kBinderDeathNames);
			if (dt >= 0) d->m_ra3ParentDeath = (DeathType)dt;
		}
		if (!src.ra3ForbiddenDeathType.empty())
		{
			const int dt = indexInList(src.ra3ForbiddenDeathType.c_str(), kBinderDeathNames);
			if (dt >= 0) d->m_ra3ForbiddenDeath = (DeathType)dt;
		}
		for (const std::string &s : src.ra3NoDieIfStatus) d->m_ra3NoDieIfStatus.push_back(AsciiString(s.c_str()));
		d->m_ra3BounceFrames = src.ra3BounceFrames;
		d->m_ra3BounceAmount = SageBinaryBinder::iniQuantizeNum(src.ra3BounceAmount);
		if (!src.ra3SourceId.empty()) d->m_ra3SourceId = src.ra3SourceId.c_str();
		if (!src.ra3ParentOwnerAttachEva.empty()) d->m_ra3ParentOwnerAttachEva = src.ra3ParentOwnerAttachEva.c_str();
		if (!src.ra3ParentAllyAttachEva.empty()) d->m_ra3ParentAllyAttachEva = src.ra3ParentAllyAttachEva.c_str();
		if (!src.ra3ParentEnemyAttachEva.empty()) d->m_ra3ParentEnemyAttachEva = src.ra3ParentEnemyAttachEva.c_str();
		if (!src.ra3ParentOwnerDiedEva.empty()) d->m_ra3ParentOwnerDiedEva = src.ra3ParentOwnerDiedEva.c_str();
		if (!src.ra3ParentAllyDiedEva.empty()) d->m_ra3ParentAllyDiedEva = src.ra3ParentAllyDiedEva.c_str();
		if (!src.ra3ParentEnemyDiedEva.empty()) d->m_ra3ParentEnemyDiedEva = src.ra3ParentEnemyDiedEva.c_str();
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_EJECT_PASSENGERS:
	{
		RA3EjectPassengersUpdateModuleData *d = static_cast<RA3EjectPassengersUpdateModuleData *>(md);
		if (!src.specialPowerTemplate.empty() && TheSpecialPowerStore)
			d->m_specialPowerTemplate = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerTemplate.c_str()));
		if (src.hasStartAbilityRange) d->m_startAbilityRange = SageBinaryBinder::iniQuantizeNum(src.startAbilityRange);
		if (src.hasTimePerPassenger) d->m_timePerPassenger = SageBinaryBinder::msToFramesDuration(src.timePerPassengerMs);
		d->m_speed = SageBinaryBinder::iniQuantizeNum(src.speed);
		d->m_height = SageBinaryBinder::iniQuantizeNum(src.height);
		d->m_apexHeight = SageBinaryBinder::iniQuantizeNum(src.apexHeight);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (!src.fxName.empty() && TheFXListStore) d->m_ejectionFX = TheFXListStore->findFXList(src.fxName.c_str());
		if (!src.boneName.empty()) d->m_ejectionBoneName = src.boneName.c_str();
		if (src.hasCoordOffset)
		{
			d->m_ejectionBoneOffset.x = SageBinaryBinder::iniQuantizeNum(src.offX);
			d->m_ejectionBoneOffset.y = SageBinaryBinder::iniQuantizeNum(src.offY);
			d->m_ejectionBoneOffset.z = SageBinaryBinder::iniQuantizeNum(src.offZ);
		}
		d->m_runOffMapWhenDone = src.runOffMapWhenDone ? TRUE : FALSE;
		d->m_ignoreTargetLocation = src.ignoreTargetLocation ? TRUE : FALSE;
		if (!src.abilityOptionBits.empty()) bindAbilityOptions(src.abilityOptionBits, d->m_abilityOptions);
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_TIME_BELT:
	{
		RA3TimeBeltUpdateModuleData *d = static_cast<RA3TimeBeltUpdateModuleData *>(md);
		if (!src.specialPowerTemplate.empty() && TheSpecialPowerStore)
			d->m_specialPowerTemplate = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerTemplate.c_str()));
		if (src.hasSnapshotInterval) d->m_interval = SageBinaryBinder::msToFramesDuration(src.snapshotIntervalMs);
		if (src.hasSnapshotIntervalR4) d->m_intervalR4 = SageBinaryBinder::msToFramesDuration(src.snapshotIntervalR4Ms);
		if (src.hasMaxTime) d->m_maxTime = SageBinaryBinder::msToFramesDuration(src.maxTimeMs);
		if (src.hasTimeStepsBack) d->m_stepsBack = SageBinaryBinder::msToFramesDuration(src.timeStepsBackMs);
		if (!src.fxName.empty() && TheFXListStore) d->m_leaveFX = TheFXListStore->findFXList(src.fxName.c_str());
		if (!src.secondFXName.empty() && TheFXListStore) d->m_returnFX = TheFXListStore->findFXList(src.secondFXName.c_str());
		if (!src.modifier.empty()) d->m_modifier = src.modifier.c_str();
		if (!src.abilityOptionBits.empty()) bindAbilityOptions(src.abilityOptionBits, d->m_abilityOptions);
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_LIFT_OBJECT:
	{
		RA3LiftObjectUpdateModuleData *d = static_cast<RA3LiftObjectUpdateModuleData *>(md);
		d->m_linkId = src.linkId;
		d->m_liftVelocity = SageBinaryBinder::iniQuantizeNum(src.liftVelocity);
		d->m_maxElevation = SageBinaryBinder::iniQuantizeNum(src.maxElevation);
		if (src.hasMaxTimeLifted) d->m_maxTimeLifted = SageBinaryBinder::msToFramesDuration(src.maxTimeLiftedMs);
		if (src.hasTimeIncrement) d->m_timeIncrement = ConvertDurationFromMsecsToFrames(SageBinaryBinder::iniQuantizeNum(src.timeIncrementMs));
		if (src.hasCrusherModifiesVelocity) d->m_crusherModifiesVelocity = src.crusherModifiesVelocity ? TRUE : FALSE;
		d->m_maxStructureShakeVelocity = SageBinaryBinder::iniQuantizeNum(src.maxStructureShakeVelocity);
		if (!src.weaponName.empty() && TheWeaponStore) d->m_airplaneCrashWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
		if (!src.secondWeaponName.empty() && TheWeaponStore) d->m_softLandingWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.secondWeaponName.c_str()));
		d->m_shakeIntensity = SageBinaryBinder::iniQuantizeNum(src.shakeIntensity);
		if (src.hasShakeRadius) d->m_shakeRadius = SageBinaryBinder::iniQuantizeNum(src.shakeRadius);
		for (const auto &msf : src.modelStateFilters)
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(msf.first.c_str());
			if (bit >= 0)
			{
				RA3LiftObjectUpdateModuleData::ModelStateEntry e;
				e.m_condition = (ModelConditionFlagType)bit;
				if (!msf.second.empty()) e.m_filter.parseString(msf.second.c_str());
				d->m_modelStates.push_back(std::move(e));
			}
		}
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_SELF_PROJECTILE:
		break;
	case Sage::BinaryRA3CombatAbilitySpec::RCA_GRAPPLING_HOOK:
	{
		RA3GrapplingHookUpdateModuleData *d = static_cast<RA3GrapplingHookUpdateModuleData *>(md);
		d->m_pullRate = SageBinaryBinder::iniQuantizeNum(src.pullRate);
		if (!src.weaponName.empty() && TheWeaponStore) d->m_singleFire = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
		if (!src.secondWeaponName.empty() && TheWeaponStore) d->m_continuousFire = TheWeaponStore->findWeaponTemplate(AsciiString(src.secondWeaponName.c_str()));
		if (src.hasInterval) d->m_continuousDelay = SageBinaryBinder::msToFramesDuration(src.intervalMs);
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		if (!src.keepAliveFilter.empty()) d->m_keepAliveFilter.parseString(src.keepAliveFilter.c_str());
		if (src.hasMinBounceDelay) d->m_minBounceDelay = src.minBounceDelaySec;
		if (src.hasMaxBounceDelay) d->m_maxBounceDelay = src.maxBounceDelaySec;
		if (src.hasBouncePercentage) d->m_bouncePercentage = src.bouncePercentage;
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_DISGUISE:
	{
		RA3DisguiseUpdateModuleData *d = static_cast<RA3DisguiseUpdateModuleData *>(md);
		if (!src.specialPowerTemplate.empty() && TheSpecialPowerStore)
			d->m_specialPowerTemplate = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerTemplate.c_str()));
		if (src.hasInitialDelay) d->m_unpackTime = SageBinaryBinder::msToFramesDuration(src.initialDelayMs);
		if (!src.propDisguise.empty()) d->m_propDisguise = src.propDisguise.c_str();
		d->m_propScanRadius = SageBinaryBinder::iniQuantizeNum(src.propScanRadius);
		for (const auto &td : src.terrainDisguise)
			d->m_terrainDisguise.push_back(std::make_pair(td.first, AsciiString(td.second.c_str())));
		if (src.hasDelay) d->m_autoDelay = SageBinaryBinder::msToFramesDuration(src.delayMs);
		for (const std::string &s : src.forbiddenStatus) d->m_preventStatus.push_back(AsciiString(s.c_str()));
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_INVISIBILITY_BROADCAST:
	{
		RA3InvisibilityBroadcastUpdateModuleData *d = static_cast<RA3InvisibilityBroadcastUpdateModuleData *>(md);
		d->m_range = SageBinaryBinder::iniQuantizeNum(src.range);
		if (src.hasInterval) d->m_period = SageBinaryBinder::msToFramesDuration(src.intervalMs);
		d->m_affectsSelf = src.affectsSelf ? TRUE : FALSE;
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_SWEEP_DAMAGE:
	{
		RA3SweepDamageUpdateModuleData *d = static_cast<RA3SweepDamageUpdateModuleData *>(md);
		if (!src.sweepShape.empty())
		{
			d->m_circle = _stricmp(src.sweepShape.c_str(), "CIRCLE") == 0 ? TRUE : FALSE;
			d->m_laserSweep = _stricmp(src.sweepShape.c_str(), "LASER_SWEEP") == 0 ? TRUE : FALSE;
			d->m_sphere = _stricmp(src.sweepShape.c_str(), "SPHERE") == 0 ? TRUE : FALSE;
		}
		d->m_laserId = src.laserId;
		d->m_sweepOptions = src.sweepOptions;
		if (src.hasSweepAngle) d->m_sweepAngle = SageBinaryBinder::degToRad(src.sweepAngleDeg);
		d->m_rawSpeed = SageBinaryBinder::iniQuantizeNum(src.rawSpeed);
		d->m_startOffset = SageBinaryBinder::iniQuantizeNum(src.startOffset);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		d->m_length = SageBinaryBinder::iniQuantizeNum(src.length);
		if (src.hasVelocitySpeed) d->m_speed = SageBinaryBinder::velocityToPerFrame(src.velocitySpeedPerSec);
		d->m_maxRadius = SageBinaryBinder::iniQuantizeNum(src.maxRadius);
		d->m_arcDistance = SageBinaryBinder::iniQuantizeNum(src.arcDistance);
		if (src.hasFXTimeout) d->m_fxTimeout = SageBinaryBinder::msToFramesDuration(src.fxTimeoutMs);
		if (src.hasSphereUnpackTime) d->m_sphereUnpackTime = SageBinaryBinder::msToFramesDuration(src.sphereUnpackTimeMs);
		if (src.hasSphereDuration) d->m_sphereDuration = SageBinaryBinder::msToFramesDuration(src.sphereDurationMs);
		if (src.hasSphereScanInterval) d->m_sphereScanInterval = SageBinaryBinder::msToFramesDuration(src.sphereScanIntervalMs);
		d->m_sphereExpansionPerSec = SageBinaryBinder::iniQuantizeNum(src.sphereExpansionPerSec);
		if (!src.modelConditions.empty()) bindBitFlagsTokens(src.modelConditions, d->m_sphereUnpackConditions);
		if (!src.secondModelConditions.empty()) bindBitFlagsTokens(src.secondModelConditions, d->m_sphereActiveConditions);
		for (const std::string &s : src.sphereUnpackStatus) d->m_sphereUnpackStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.sphereActiveStatus) d->m_sphereActiveStatus.push_back(AsciiString(s.c_str()));
		d->m_onlyOnWater = src.onlyOnWater ? TRUE : FALSE;
		if (src.hasFollowTerrain) d->m_followTerrain = src.followTerrain ? TRUE : FALSE;
		if (!src.weaponName.empty() && TheWeaponStore) d->m_sweepWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
		if (!src.fxName.empty() && TheFXListStore) d->m_sweepFX = TheFXListStore->findFXList(src.fxName.c_str());
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.secondFilter.empty()) d->m_blockingFilter.parseString(src.secondFilter.c_str());
		d->m_locomotorNoWater = src.sweepLocomotorNoWater ? TRUE : FALSE;
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_SHIELD_SPHERE:
	{
		RA3ShieldSphereUpdateModuleData *d = static_cast<RA3ShieldSphereUpdateModuleData *>(md);
		if (!src.specialPowerTemplate.empty() && TheSpecialPowerStore)
			d->m_specialPowerTemplate = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerTemplate.c_str()));
		d->m_radiusMin = SageBinaryBinder::iniQuantizeNum(src.radiusMin);
		d->m_radiusMax = SageBinaryBinder::iniQuantizeNum(src.radiusMax);
		if (src.hasDuration) d->m_duration = SageBinaryBinder::msToFramesDuration(src.durationMs);
		d->m_maxDamage = SageBinaryBinder::iniQuantizeNum(src.maxDamage);
		for (const std::string &s : src.notAbsorbed) d->m_notAbsorbed.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.statuses) d->m_status.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.modelConditions) d->m_modelConditions.push_back(AsciiString(s.c_str()));
		if (!src.boneName.empty()) d->m_shieldBone = src.boneName.c_str();
		d->m_shieldSize = SageBinaryBinder::iniQuantizeNum(src.shieldSize);
		d->m_alliesPass = src.alliesPass ? TRUE : FALSE;
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.secondFilter.empty()) d->m_insideFilter.parseString(src.secondFilter.c_str());
		if (src.hasRA3DurationSeconds) d->m_ra3DurationSeconds = SageBinaryBinder::iniQuantizeNum(src.ra3DurationSeconds);
		if (src.hasRA3ScanFrequency) d->m_ra3ScanFrequency = SageBinaryBinder::iniQuantizeNum(src.ra3ScanFrequency);
		if (src.hasCoordOffset)
		{
			d->m_ra3Offset.x = SageBinaryBinder::iniQuantizeNum(src.offX);
			d->m_ra3Offset.y = SageBinaryBinder::iniQuantizeNum(src.offY);
			d->m_ra3Offset.z = SageBinaryBinder::iniQuantizeNum(src.offZ);
		}
		d->m_ra3InitiallyActive = src.ra3InitiallyActive ? TRUE : FALSE;
		d->m_yurikoReflect = src.yurikoReflect ? TRUE : FALSE;
		if (!src.fxName.empty() && TheFXListStore) d->m_majorShieldHitFX = TheFXListStore->findFXList(src.fxName.c_str());
		if (!src.secondFXName.empty() && TheFXListStore) d->m_minorShieldHitFX = TheFXListStore->findFXList(src.secondFXName.c_str());
		for (const std::string &s : src.minorShieldDamageTypes) d->m_minorShieldDamageTypes.push_back(AsciiString(s.c_str()));
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_MAGNETIC_EFFECT:
	{
		RA3MagneticEffectUpdateModuleData *d = static_cast<RA3MagneticEffectUpdateModuleData *>(md);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.victimStatus.empty()) d->m_victimStatus = src.victimStatus.c_str();
		if (src.hasRA3MinPull) d->m_ra3MinPull = SageBinaryBinder::iniQuantizeNum(src.ra3MinPull);
		if (src.hasRA3MaxPull) d->m_ra3MaxPull = SageBinaryBinder::iniQuantizeNum(src.ra3MaxPull);
		if (!src.scalableDrawModuleId.empty()) d->m_ra3ScalableDrawModuleId = src.scalableDrawModuleId.c_str();
		if (!src.boneName.empty()) d->m_ra3ScaledBoneName = src.boneName.c_str();
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_PREMATURE_DISCHARGE:
	{
		RA3PrematureDischargeUpdateModuleData *d = static_cast<RA3PrematureDischargeUpdateModuleData *>(md);
		if (!src.specialPowerTemplate.empty() && TheSpecialPowerStore)
			d->m_specialPowerTemplate = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerTemplate.c_str()));
		if (src.hasMinFraction) d->m_minFraction = SageBinaryBinder::iniQuantizeNum(src.minFractionPct) / 100.0f;
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_KILL_LISTENER:
	{
		RA3KillListenerModuleData *d = static_cast<RA3KillListenerModuleData *>(md);
		for (const auto &ke : src.killEntries)
		{
			RA3KillListenerModuleData::Entry e;
			e.upgrade = ke.first.c_str();
			e.filter = WeaponEffect::createFilterFromSageString(ke.second.c_str());
			d->m_entries.push_back(std::move(e));
		}
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_LOSE_HEALTH:
	{
		RA3LoseHealthUpdateModuleData *d = static_cast<RA3LoseHealthUpdateModuleData *>(md);
		d->m_damagePerSecond = SageBinaryBinder::iniQuantizeNum(src.damagePerSecond);
		if (!src.deathType.empty())
		{
			const int dt = indexInList(src.deathType.c_str(), kBinderDeathNames);
			if (dt >= 0) d->m_deathType = (DeathType)dt;
		}
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		if (src.hasRA3HealthTrigger) d->m_ra3HealthTrigger = SageBinaryBinder::iniQuantizeNum(src.ra3HealthTrigger);
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_SECONDARY_DAMAGE_TRACKER:
	{
		RA3SecondaryDamageTrackerModuleData *d = static_cast<RA3SecondaryDamageTrackerModuleData *>(md);
		if (src.hasInterval) d->m_updateFrames = SageBinaryBinder::msToFramesDuration(src.intervalMs);
		d->m_dissipate = SageBinaryBinder::iniQuantizeNum(src.dissipateAmount);
		if (src.hasMaxDamageClamp) d->m_maxClamp = SageBinaryBinder::iniQuantizeNum(src.maxDamageClampPct) / 100.0f;
		for (const auto &ef : src.sdtEffects)
		{
			RA3SecondaryDamageTrackerModuleData::Effect e;
			e.fraction = SageBinaryBinder::iniQuantizeNum(ef.fraction);
			if (!ef.modifier.empty()) e.modifier = ef.modifier.c_str();
			e.disable = ef.disable ? TRUE : FALSE;
			e.armor = ef.armor ? TRUE : FALSE;
			e.cancel = ef.cancel ? TRUE : FALSE;
			e.die = ef.die ? TRUE : FALSE;
			d->m_effects.push_back(std::move(e));
			std::stable_sort(d->m_effects.begin(), d->m_effects.end(),
				[](const RA3SecondaryDamageTrackerModuleData::Effect &a, const RA3SecondaryDamageTrackerModuleData::Effect &b) {
					return a.fraction < b.fraction;
				});
		}
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_SPIDER_HOLE:
	{
		RA3SpiderHoleUpdateModuleData *d = static_cast<RA3SpiderHoleUpdateModuleData *>(md);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (src.hasScanFrequency) d->m_scanFrames = SageBinaryBinder::msToFramesDuration(src.scanFrequencyMs);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	default:
		break;
	}
}

void bindCC3FamilyData(const Sage::BinaryCC3ModuleSpec &src, ModuleData *md)
{
	switch (src.subKind)
	{
	case Sage::BinaryCC3ModuleSpec::CC3_CAPTURE:
	{
		CC3CaptureBehaviorModuleData *d = static_cast<CC3CaptureBehaviorModuleData *>(md);
		d->m_grantMoney = src.grantMoney;
		d->m_grantMoneyOneTime = src.grantMoneyOneTime ? TRUE : FALSE;
		if (!src.slavedCaptureObject.empty()) d->m_slaved = src.slavedCaptureObject.c_str();
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_COMBINE:
	{
		CC3CombineUpdateModuleData *d = static_cast<CC3CombineUpdateModuleData *>(md);
		if (!src.specialPowerTemplate.empty() && TheSpecialPowerStore)
			d->m_specialPowerTemplate = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerTemplate.c_str()));
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (src.hasCloseEnough) d->m_closeEnough = SageBinaryBinder::iniQuantizeNum(src.closeEnough);
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_UNCOMBINE:
	case Sage::BinaryCC3ModuleSpec::CC3_MOVE_AND_EVACUATE:
	case Sage::BinaryCC3ModuleSpec::CC3_HORDE_DISPATCH:
	{
		SpecialPowerModuleData *d = static_cast<SpecialPowerModuleData *>(md);
		bindSpecialPowerBaseData(src.spBase, d);
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_CREATE_AND_ENTER:
	{
		OCLSpecialPowerModuleData *oclSp = static_cast<OCLSpecialPowerModuleData *>(md);
		static const char *const kOCLCreateLocNames[] = {
			"CREATE_AT_EDGE_NEAR_SOURCE", "CREATE_AT_EDGE_NEAR_TARGET", "CREATE_AT_LOCATION",
			"USE_OWNER_OBJECT", "CREATE_ABOVE_LOCATION", "CREATE_AT_EDGE_FARTHEST_FROM_TARGET",
			"RA3_CREATE_AT_EDGE_ALONG_PATH_LINE", nullptr
		};
		bindSpecialPowerBaseData(src.spBase, oclSp);
		for (const auto &uo : src.upgradeOCLs)
		{
			OCLSpecialPowerModuleData::Upgrades u;
			u.m_science = INI::scanScience(uo.first.c_str());
			u.m_ocl = TheObjectCreationListStore ? TheObjectCreationListStore->findObjectCreationList(uo.second.c_str()) : nullptr;
			oclSp->m_upgradeOCL.push_back(u);
		}
		if (!src.defaultOCL.empty() && TheObjectCreationListStore)
			oclSp->m_defaultOCL = TheObjectCreationListStore->findObjectCreationList(src.defaultOCL.c_str());
		if (!src.createLocation.empty())
		{
			const int locIdx = indexInList(src.createLocation.c_str(), kOCLCreateLocNames);
			if (locIdx >= 0 && locIdx < OCL_CREATE_LOC_COUNT)
				oclSp->m_createLoc = (OCLCreateLocType)locIdx;
		}
		if (!src.referenceObject.empty())
			oclSp->m_referenceThingName = src.referenceObject.c_str();
		oclSp->m_isOCLAdjustPositionToPassable = src.adjustPositionToPassable ? TRUE : FALSE;
		if (!src.ra3DestinationOCL.empty() && TheObjectCreationListStore)
			oclSp->m_ra3DestinationOCL = TheObjectCreationListStore->findObjectCreationList(src.ra3DestinationOCL.c_str());
		if (src.hasRA3CreateLocationOffset) oclSp->m_ra3CreateOffset = SageBinaryBinder::iniQuantizeNum(src.ra3CreateLocationOffset);
		if (!src.ra3NearestSecondary.empty()) oclSp->m_ra3NearestSecondary.parseString(src.ra3NearestSecondary.c_str());
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_DISPATCH:
	{
		CC3DispatchSpecialPowerModuleData *d = static_cast<CC3DispatchSpecialPowerModuleData *>(md);
		bindSpecialPowerBaseData(src.spBase, d);
		for (const auto &dp : src.dispatchPowers)
		{
			CC3DispatchSpecialPowerModuleData::Power p;
			p.power = TheSpecialPowerStore ? TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(dp.powerName.c_str())) : nullptr;
			if (!dp.targetKind.empty())
			{
				if (_stricmp(dp.targetKind.c_str(), "OBJECT") == 0)
					p.targets = CC3DispatchSpecialPowerModuleData::TARGETS_OBJECT;
				else if (_stricmp(dp.targetKind.c_str(), "LOCATION") == 0)
					p.targets = CC3DispatchSpecialPowerModuleData::TARGETS_LOCATION;
				else if (_stricmp(dp.targetKind.c_str(), "OBJECT_OR_LOCATION") == 0)
					p.targets = CC3DispatchSpecialPowerModuleData::TARGETS_OBJECT | CC3DispatchSpecialPowerModuleData::TARGETS_LOCATION;
				else if (_stricmp(dp.targetKind.c_str(), "NONE") == 0)
					p.targets = CC3DispatchSpecialPowerModuleData::TARGETS_NONE;
			}
			if (!dp.filter.empty())
				p.filter.parseString(dp.filter.c_str());
			if (p.power != nullptr)
				d->m_powers.push_back(std::move(p));
		}
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_TIBERIUM_FIELD:
	{
		CC3TiberiumFieldModuleData *d = static_cast<CC3TiberiumFieldModuleData *>(md);
		if (!src.crystal.empty()) d->m_crystal = src.crystal.c_str();
		d->m_crystalBoxes = src.crystalBoxes;
		d->m_crystalBoxValue = src.crystalBoxValue;
		d->m_crystalStages = src.crystalStages;
		if (src.hasStageTime) d->m_stageTime = SageBinaryBinder::msToFramesDuration(src.stageTimeMs);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		d->m_resolution = SageBinaryBinder::iniQuantizeNum(src.fieldResolution);
		d->m_spawnOffset = SageBinaryBinder::iniQuantizeNum(src.spawnOffset);
		d->m_startingMoney = src.startingFieldMoney;
		d->m_maxMoney = src.maxFieldMoney;
		d->m_growthRate = src.crystalGrowthRate;
		d->m_killWhenEmpty = src.killWhenEmpty ? TRUE : FALSE;
		d->m_startingGrow = src.allowStartingGrow ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_DISTRIBUTED_MONEY:
	{
		CC3DistributedMoneyModuleData *d = static_cast<CC3DistributedMoneyModuleData *>(md);
		d->m_capacity = src.capacity;
		if (src.hasOnDieSpawnPct) d->m_spill = SageBinaryBinder::iniQuantizeNum(src.onDieSpawnPct) / 100.0f;
		if (!src.redistributeOnDeathType.empty())
		{
			const int dt = indexInList(src.redistributeOnDeathType.c_str(), kBinderDeathNames);
			if (dt >= 0) d->m_redistributeOn = (DeathType)dt;
		}
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_FIND_COVER:
	{
		CC3FindCoverBehaviorModuleData *d = static_cast<CC3FindCoverBehaviorModuleData *>(md);
		d->m_range = SageBinaryBinder::iniQuantizeNum(src.coverScanRange);
		if (!src.coverModifier.empty()) d->m_modifier = src.coverModifier.c_str();
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_SUPPRESSION:
	{
		CC3SuppressionUpdateModuleData *d = static_cast<CC3SuppressionUpdateModuleData *>(md);
		d->m_suppressability = SageBinaryBinder::iniQuantizeNum(src.suppressability);
		if (src.hasUpdateDelay) d->m_updateDelay = SageBinaryBinder::msToFramesDuration(src.updateDelayMs);
		if (src.hasSuppressionDuration) d->m_suppressionDuration = SageBinaryBinder::msToFramesDuration(src.suppressionDurationMs);
		if (!src.suppressedModifier.empty()) d->m_suppressedModifier = src.suppressedModifier.c_str();
		if (!src.forceMoveModifier.empty()) d->m_forceMoveModifier = src.forceMoveModifier.c_str();
		if (!src.ignoreSuppressionStatus.empty())
			bindBitFlagsTokens(src.ignoreSuppressionStatus, d->m_ignoreStatus);
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_TEMPORARY_OWNER:
	{
		CC3TemporaryOwnerSpecialPowerModuleData *d = static_cast<CC3TemporaryOwnerSpecialPowerModuleData *>(md);
		bindSpecialPowerBaseData(src.spBase, d);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	default:
		break;
	}
}

void attachModuleToTemplate(ThingTemplate *tt, ModuleInfo *mi,
	ModuleInfo &behaviorMi, ModuleInfo &drawMi, ModuleInfo &clientUpdateMi,
	Bool isBody, ModuleType type,
	const AsciiString &className, const AsciiString &moduleTag, ModuleData *data)
{
	if (!tt || !mi || !data)
		return;
	const Int interfaceMask = TheModuleFactory->findModuleInterfaceMask(className, type);
	if (isBody)
	{
		if ((interfaceMask & MODULEINTERFACE_BODY) == 0)
			throw INI_INVALID_DATA;
	}
	else
	{
		if ((interfaceMask & MODULEINTERFACE_BODY) != 0)
			throw INI_INVALID_DATA;
	}
	behaviorMi.clearCopiedFromDefaultEntries(interfaceMask, className, tt);
	drawMi.clearCopiedFromDefaultEntries(interfaceMask, className, tt);
	clientUpdateMi.clearCopiedFromDefaultEntries(interfaceMask, className, tt);
	if (data->isAiModuleData() && !data->ra3IsFirstAIModuleData())
		mi->clearAiModuleInfo();
	mi->addModuleInfo(tt, className, moduleTag, data, interfaceMask, FALSE, FALSE);
}

void bindLocomotorSetsToTemplate(ThingTemplate *tt, const std::vector<Sage::BinaryLocomotorSetSpec> &sets)
{
	if (!tt || sets.empty())
		return;
	AIUpdateModuleData *aiData = tt->friend_getAIModuleInfo();
	if (!aiData)
		throw INI_INVALID_DATA;
	AIUpdateModuleData *otherAI = tt->friend_getRA3FirstAIModuleInfo();
	for (const Sage::BinaryLocomotorSetSpec &ls : sets)
	{
		const int setIdx = indexInList(ls.setName.c_str(), kBinderLocomotorSetNames);
		if (setIdx < 0 || setIdx >= LOCOMOTORSET_COUNT)
			throw INI_INVALID_DATA;
		const LocomotorSetType setType = (LocomotorSetType)setIdx;
		aiData->m_locomotorTemplates[setType].clear();
		for (const std::string &locoName : ls.locomotorNames)
		{
			if (locoName.empty() || _stricmp(locoName.c_str(), "None") == 0)
				continue;
			const NameKeyType locoKey = NAMEKEY(locoName.c_str());
			const LocomotorTemplate *lt = TheLocomotorStore ? TheLocomotorStore->findLocomotorTemplate(locoKey) : nullptr;
			if (!lt)
				throw INI_INVALID_DATA;
			aiData->m_locomotorTemplates[setType].push_back(lt);
		}
		if (otherAI && otherAI != aiData)
			otherAI->m_locomotorTemplates[setType] = aiData->m_locomotorTemplates[setType];
	}
}

} // namespace

void SageBinaryBinder::bindProjectiles(const Sage::ImportResult &r)
{
	bindObjectList(r.binaryProjectiles);
}

void SageBinaryBinder::bindCreatedObjects(const Sage::ImportResult &r)
{
	bindObjectList(r.binaryCreatedObjects);
}

void SageBinaryBinder::bindObjects(const Sage::ImportResult &r)
{
	bindObjectList(r.binaryObjects);
}

void SageBinaryBinder::bindObjectList(const std::vector<Sage::BinaryObjectItem> &items)
{
	if (!TheThingFactory || !TheModuleFactory || items.empty())
		return;
	setFPMode();

	for (const Sage::BinaryObjectItem &item : items)
	{
		const AsciiString name(item.name.c_str());
		ThingTemplate *tt = TheThingFactory->findTemplateInternal(name, FALSE);
		if (!tt)
			tt = TheThingFactory->newTemplate(name);
		if (!tt)
			continue;

		if (!item.displayNameLabel.empty() && TheGameText != nullptr)
		{
			UnicodeString translated = TheGameText->fetch(item.displayNameLabel.c_str());
			if (translated.isEmpty())
				throw INI_INVALID_DATA;
			tt->m_displayName.set(translated.str());
		}

		// 1. Draw modules
		for (const Sage::BinaryDrawModuleSpec &ds : item.draws)
		{
			const AsciiString cls(ds.className.c_str());
			const AsciiString tag(ds.moduleTag.c_str());
			ModuleData *md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_DRAW, tag);
			if (!md)
				throw INI_INVALID_DATA;
			Int slotIds[12] = {};
			Int slotOrders[12] = {};
			Int slotCount = 0;
			for (size_t i = 0; i < ds.weaponSlots.size() && i < 12; ++i)
			{
				slotIds[slotCount] = ds.weaponSlots[i].first;
				slotOrders[slotCount] = ds.weaponSlots[i].second;
				++slotCount;
			}
			md->initFromSageDraw(AsciiString(ds.gameObjectTag.c_str()), ds.drawModuleIndex,
				AsciiString(ds.model.c_str()), AsciiString(ds.turretBone.c_str()), AsciiString(ds.turretPitchBone.c_str()),
				slotIds, slotOrders, slotCount);
			attachModuleToTemplate(tt, &tt->m_drawModuleInfo,
				tt->m_behaviorModuleInfo, tt->m_drawModuleInfo, tt->m_clientUpdateModuleInfo,
				FALSE, MODULETYPE_DRAW, cls, tag, md);
		}

		// 2. Audio fields & UnitSpecificSounds
		for (const auto &af : item.audioFields)
		{
			const Int audioIdx = mapTTAudioFieldIndex(af.first);
			if (audioIdx < 0 || audioIdx >= TTAUDIO_COUNT)
				continue;
			RefCountPtr<DynamicAudioEventRTS> &slot = tt->m_audioarray.m_audio[audioIdx];
			if (_stricmp(af.second.c_str(), "NoSound") == 0)
			{
				slot.Clear();
			}
			else
			{
				if (slot == nullptr)
					slot = Create_No_Add_Ref(newInstance(DynamicAudioEventRTS));
				slot->setEventName(AsciiString(af.second.c_str()));
			}
			if (slot != nullptr && TheAudio != nullptr)
				TheAudio->getInfoForAudioEvent(slot.Peek());
		}
		if (!item.perUnitSounds.empty())
		{
			tt->m_perUnitSounds.clear();
			for (const auto &ns : item.perUnitSounds)
			{
				AudioEventRTS ev;
				if (!ns.second.empty())
					ev.setEventName(AsciiString(ns.second.c_str()));
				tt->m_perUnitSounds.insert(std::make_pair(AsciiString(ns.first.c_str()), ev));
			}
		}

		// 3. KindOf, RA3KindOf, RA3KindOfExtra, EditorSorting
		if (!item.kindOfNames.empty())
		{
			tt->m_kindof.clear();
			for (const std::string &kn : item.kindOfNames)
			{
				const Int bit = KindOfMaskType::getSingleBitFromName(kn.c_str());
				if (bit >= 0)
					tt->m_kindof.set((KindOfType)bit);
			}
#if RTS_GENERALS
			if (tt->m_kindof.test(KINDOF_AIRFIELD))
				tt->m_kindof.set(KINDOF_FS_AIRFIELD);
			if (tt->m_kindof.test(KINDOF_DRONE))
				tt->m_kindof.set(KINDOF_NO_SELECT);
#endif
		}
		if (item.hasRA3KindOf)
		{
			tt->m_hasRA3KindOf = TRUE;
			for (Int k = 0; k < ThingTemplate::RA3_KINDOF_WORDS; ++k)
				tt->m_ra3KindOf[k] = 0;
			for (const std::string &kn : item.ra3KindOfNames)
			{
				const Int bit = ThingTemplate::ra3KindOfBit(kn.c_str());
				if (bit >= 0 && bit < ThingTemplate::RA3_KINDOF_WORDS * 32)
					tt->m_ra3KindOf[bit >> 5] |= (1u << (bit & 31));
			}
		}
		if (!item.ra3KindOfExtraNames.empty())
		{
			UnsignedInt mask = 0;
			for (const std::string &kn : item.ra3KindOfExtraNames)
			{
				const int bit = indexInList(kn.c_str(), kBinderRA3KindOfExtraNames);
				if (bit >= 0 && bit < 32)
					mask |= (1u << bit);
			}
			tt->m_ra3KindOfExtra = mask;
		}
		if (!item.editorSorting.empty())
		{
			if (item.editorSorting == "STRUCTURE") tt->m_editorSorting = (Byte)ES_STRUCTURE;
			else if (item.editorSorting == "INFANTRY") tt->m_editorSorting = (Byte)ES_INFANTRY;
			else if (item.editorSorting == "VEHICLE") tt->m_editorSorting = (Byte)ES_VEHICLE;
			else if (item.editorSorting == "SHRUBBERY") tt->m_editorSorting = (Byte)ES_SHRUBBERY;
			else if (item.editorSorting == "SYSTEM") tt->m_editorSorting = (Byte)ES_SYSTEM;
			else tt->m_editorSorting = (Byte)ES_MISC_MAN_MADE;
		}

		// 4. Crushing
		if (item.hasCrushLevels)
		{
			tt->m_crusherLevel = (UnsignedByte)std::max(0, std::min(255, item.crusherLevel));
			tt->m_crushableLevel = (UnsignedByte)std::max(0, std::min(255, item.crushableLevel));
		}
		if (item.ra3CrushAllies)
			tt->m_ra3CrushAllies = TRUE;
		if (!item.ra3CrushWeapon.empty() && TheWeaponStore != nullptr)
			tt->m_ra3CrushWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(item.ra3CrushWeapon.c_str()));
		if (item.ra3CrushWhileStationary)
			tt->m_ra3CrushWhileStationary = TRUE;
		if (item.hasRA3MinCrushVelocity)
			tt->m_ra3MinCrushVelocity = iniQuantizeNum(item.ra3MinCrushVelocity);
		if (item.hasRA3CrushKillDelay)
			tt->m_ra3CrushKillDelayMs = item.ra3CrushKillDelayMs;
		if (item.hasRA3CrushDirectionCheck)
			tt->m_ra3CrushDirectionCheck = item.ra3CrushDirectionCheck ? TRUE : FALSE;
		if (item.hasRA3VehicleStyleCrush)
			tt->m_ra3VehicleStyleCrush = item.ra3VehicleStyleCrush ? TRUE : FALSE;
		if (item.ra3AllowAllyCrush)
			tt->m_ra3AllowAllyCrush = TRUE;
		if (item.ra3CannotCrushTarget)
			tt->m_ra3CannotCrushTarget = TRUE;
		if (item.ra3CrushAircraftWhileStationary)
			tt->m_ra3CrushAircraftWhileStationary = TRUE;
		if (item.ra3ShouldSquishOnCollide)
			tt->m_ra3ShouldSquishOnCollide = TRUE;
		if (item.ra3DecelerateForAllCollides)
			tt->m_ra3DecelerateForAllCollides = TRUE;
		for (const Sage::BinaryExtraCrushDelaySpec &ed : item.ra3ExtraCrushDelays)
		{
			ThingTemplate::RA3ExtraCrushDelay entry;
			entry.delayMs = ed.delayMs;
			entry.deceleratePct = iniQuantizeNum(ed.deceleratePct);
			entry.filter = ed.filter.c_str();
			tt->m_ra3ExtraCrushDelays.push_back(entry);
		}
		for (const Sage::BinaryExtraCrushSpec &ec : item.ra3ExtraCrush)
		{
			ThingTemplate::RA3ExtraCrush entry;
			entry.crusher = (UnsignedByte)std::max(0, std::min(255, ec.crusher));
			entry.crushable = (UnsignedByte)std::max(0, std::min(255, ec.crushable));
			for (const std::string &cn : ec.conditions)
			{
				const Int bit = ModelConditionFlags::getSingleBitFromName(cn.c_str());
				if (bit >= 0)
					entry.conditions.push_back(bit);
			}
			if (!ec.filter.empty())
				entry.filter = ec.filter.c_str();
			if (!entry.conditions.empty() || entry.filter.isNotEmpty())
				tt->m_ra3ExtraCrush.push_back(entry);
		}

		// 5. Production, economy, UI, veterancy
		if (item.hasBuildTime)
			tt->m_buildTime = iniQuantizeNum(item.buildTime);
		if (item.hasBuildCost)
			tt->m_buildCost = (UnsignedShort)std::max(0, std::min(65535, item.buildCost));
		if (!item.commandSet.empty())
			tt->m_commandSetString = item.commandSet.c_str();
		if (item.ra3MaxSimultaneousOfType != 0)
			tt->m_ra3MaxSimultaneousOfType = item.ra3MaxSimultaneousOfType;
		if (item.ra3RefundValue != 0)
			tt->m_ra3RefundValue = item.ra3RefundValue;
		if (item.ra3JustBuiltTime > 0.0f)
			tt->m_ra3JustBuiltTime = iniQuantizeNum(item.ra3JustBuiltTime);
		if (item.ra3ConsumeStoreItem)
			tt->m_ra3ConsumeStoreItem = TRUE;
		if (item.ra3StoreTemplateID)
			tt->m_ra3StoreTemplateID = TRUE;
		if (!item.ra3EquivalentTo.empty())
			assignAsciiVec(item.ra3EquivalentTo, tt->m_ra3EquivalentTo);
		if (item.hasPlacementViewAngle)
			tt->m_placementViewAngle = degToRad(item.placementViewAngleDeg);
		if (!item.ra3QueueType.empty())
			tt->m_ra3QueueType = item.ra3QueueType.c_str();
		if (!item.ra3ButtonImage.empty())
			tt->m_ra3ButtonImage = item.ra3ButtonImage.c_str();
		if (!item.ra3Portrait.empty())
			tt->m_ra3Portrait = item.ra3Portrait.c_str();
		if (item.hasRA3SubGroupPriority)
			tt->m_ra3SubGroupPriority = item.ra3SubGroupPriority;
		if (item.hasRA3PathPriority)
			tt->m_ra3PathPriority = item.ra3PathPriority;
		if (item.ra3UnitCategory >= 0)
			tt->m_ra3UnitCategory = item.ra3UnitCategory;
		if (item.ra3WeaponCategory >= 0)
			tt->m_ra3WeaponCategory = item.ra3WeaponCategory;
		if (item.hasScale)
			tt->m_assetScale = iniQuantizeNum(item.scale);
		if (item.hasInstanceScaleFuzziness)
			tt->m_instanceScaleFuzziness = iniQuantizeNum(item.instanceScaleFuzziness);
		if (!item.ra3UnitIntroVideo.empty())
			tt->m_ra3UnitIntroVideo = item.ra3UnitIntroVideo.c_str();
		if (!item.ra3UnitIntroAudio.empty())
			tt->m_ra3UnitIntroAudio = item.ra3UnitIntroAudio.c_str();
		if (!item.radarPriority.empty())
		{
			if (item.radarPriority == "NOT_ON_RADAR") tt->m_radarPriority = (Byte)RADAR_PRIORITY_NOT_ON_RADAR;
			else if (item.radarPriority == "STRUCTURE") tt->m_radarPriority = (Byte)RADAR_PRIORITY_STRUCTURE;
			else if (item.radarPriority == "UNIT") tt->m_radarPriority = (Byte)RADAR_PRIORITY_UNIT;
		}
		if (item.hasTransportSlotCount)
			tt->m_transportSlotCount = (Byte)std::max(0, std::min(255, item.transportSlotCount));
		if (item.hasVeterancy)
		{
			for (Int i = 0; i < LEVEL_COUNT && i < 4; ++i)
			{
				tt->m_experienceValues[i] = item.experienceValue[i];
				tt->m_experienceRequired[i] = item.experienceRequired[i];
			}
			tt->m_isTrainable = item.isTrainable ? TRUE : FALSE;
			if (item.ra3ExperienceLevels > 0)
				tt->m_ra3ExperienceLevels = item.ra3ExperienceLevels;
			if (item.ra3StartExperience != 0)
				tt->m_ra3StartExperience = item.ra3StartExperience;
		}

		// 6. Prerequisites, Energy, Vision
		for (const Sage::BinaryPrerequisiteSpec &ps : item.prerequisites)
		{
			ProductionPrerequisite prereq;
			switch (ps.kind)
			{
			case Sage::BinaryPrerequisiteSpec::PREREQ_OBJECT:
			{
				Bool orPrev = FALSE;
				for (const std::string &nm : ps.names)
				{
					prereq.addUnitPrereq(AsciiString(nm.c_str()), orPrev);
					orPrev = TRUE;
				}
				break;
			}
			case Sage::BinaryPrerequisiteSpec::PREREQ_ANY_OBJECT:
			{
				Bool orPrev = FALSE;
				for (const std::string &nm : ps.names)
				{
					prereq.addUnitPrereq(AsciiString(nm.c_str()), orPrev);
					orPrev = TRUE;
				}
				prereq.setRA3AnyOf(TRUE);
				if (!ps.depObjectFilter.empty())
					prereq.setRA3DepFilterFromSageString(ps.depObjectFilter);
				break;
			}
			case Sage::BinaryPrerequisiteSpec::PREREQ_DEP_FILTER_ONLY:
				prereq.setRA3AnyOf(TRUE);
				prereq.setRA3DepFilterFromSageString(ps.depObjectFilter);
				break;
			case Sage::BinaryPrerequisiteSpec::PREREQ_UPGRADE:
				if (!ps.names.empty())
					prereq.addUpgradePrereq(AsciiString(ps.names[0].c_str()));
				break;
			case Sage::BinaryPrerequisiteSpec::PREREQ_FORBIDDEN_UPGRADE:
				if (!ps.names.empty())
					prereq.addForbiddenUpgradePrereq(AsciiString(ps.names[0].c_str()));
				break;
			case Sage::BinaryPrerequisiteSpec::PREREQ_DEP_FORBIDDEN_CONDITIONS:
				for (const std::string &nm : ps.names)
					prereq.addRA3DepForbiddenCondition(AsciiString(nm.c_str()));
				break;
			case Sage::BinaryPrerequisiteSpec::PREREQ_DEP_REQUIRED_CONDITIONS_ANY:
				for (const std::string &nm : ps.names)
					prereq.addRA3DepRequiredConditionAny(AsciiString(nm.c_str()));
				break;
			case Sage::BinaryPrerequisiteSpec::PREREQ_DEP_REQUIRED_STATUS_ANY:
				for (const std::string &nm : ps.names)
					prereq.addRA3DepRequiredStatusAny(AsciiString(nm.c_str()));
				break;
			}
			tt->m_prereqInfo.push_back(prereq);
		}
		if (item.energyProduction != 0)
			tt->m_energyProduction = item.energyProduction;
		if (item.energyBonus != 0)
			tt->m_energyBonus = item.energyBonus;
		if (item.hasVisionRange)
			tt->m_visionRange = iniQuantizeNum(item.visionRange);
		if (item.hasShroudClearingRange)
			tt->m_shroudClearingRange = iniQuantizeNum(item.shroudClearingRange);
		if (item.hasRA3VisionScanMultiplier)
			tt->m_ra3VisionScanMultiplier = iniQuantizeNum(item.ra3VisionScanMultiplier);

		// 7. ArmorSets, RA3WeaponSlots, WeaponSets
		if (!item.armorSets.empty())
		{
			if (tt->m_armorCopiedFromDefault == TRUE)
			{
				tt->m_armorCopiedFromDefault = FALSE;
				tt->m_armorTemplateSets.clear();
			}
			for (const Sage::BinaryArmorSetSpec &asSpec : item.armorSets)
			{
				ArmorTemplateSet as;
				for (const std::string &cn : asSpec.conditions)
				{
					const Int bit = ArmorSetFlags::getSingleBitFromName(cn.c_str());
					if (bit >= 0)
						as.m_types.set((ArmorSetType)bit, 1);
				}
				as.m_template = TheArmorStore ? TheArmorStore->findArmorTemplate(AsciiString(asSpec.armorName.c_str())) : nullptr;
				as.m_ra3DamageFX = (UnsignedInt)asSpec.ra3DamageFX;
				tt->m_armorTemplateSets.push_back(as);
			}
			tt->m_armorTemplateSetFinder.clear();
		}
		for (const Sage::BinaryWeaponSlotSpec &wsSpec : item.ra3WeaponSlots)
		{
			ThingTemplate::RA3WeaponSlotSpec spec;
			spec.slotId = wsSpec.slotId;
			spec.isTurret = wsSpec.isTurret ? TRUE : FALSE;
			spec.interleaved = wsSpec.interleaved ? TRUE : FALSE;
			spec.criteria = wsSpec.criteria;
			spec.checkCombinedAttached = wsSpec.checkCombined ? TRUE : FALSE;
			for (const Sage::BinaryWeaponSlotEntrySpec &e : wsSpec.entries)
			{
				ThingTemplate::RA3WeaponSlotEntry ent;
				ent.ordering = e.ordering;
				ent.weaponName = e.weaponName.c_str();
				if (!e.upgradeName.empty())
					ent.upgradeName = e.upgradeName.c_str();
				assignAsciiVec(e.requiredStatuses, ent.requiredStatuses);
				assignAsciiVec(e.forbiddenStatuses, ent.forbiddenStatuses);
				spec.entries.push_back(std::move(ent));
			}
			tt->addRA3WeaponSlot(spec, wsSpec.maxEngineSlots, wsSpec.slotChoice ? TRUE : FALSE);
		}
		if (!item.weaponSets.empty())
		{
			if (tt->m_weaponsCopiedFromDefault == TRUE)
			{
				tt->m_weaponsCopiedFromDefault = FALSE;
				tt->m_weaponTemplateSets.clear();
			}
			for (const Sage::BinaryWeaponSetSpec &wsSpec : item.weaponSets)
			{
				WeaponTemplateSet ws;
				ws.m_thingTemplate = tt;
				for (const std::string &cn : wsSpec.conditions)
				{
					const Int bit = WeaponSetFlags::getSingleBitFromName(cn.c_str());
					if (bit >= 0)
						ws.m_types.set((WeaponSetType)bit, 1);
				}
				for (int s = 0; s < WEAPONSLOT_COUNT && s < 12; ++s)
				{
					if (!wsSpec.weapons[s].empty() && TheWeaponStore != nullptr)
						ws.m_template[s] = TheWeaponStore->findWeaponTemplate(AsciiString(wsSpec.weapons[s].c_str()));
					if (wsSpec.hasSlotOf[s])
					{
						ws.m_ra3SlotId[s] = wsSpec.slotId[s];
						if (wsSpec.isHardpoint[s])
							ws.m_ra3HardpointSlots |= (1u << s);
						else
							ws.m_ra3HardpointSlots &= ~(1u << s);
					}
				}
				for (const std::string &ind : wsSpec.independentSlots)
				{
					const int sIdx = indexInList(ind.c_str(), kBinderWeaponSlotNames);
					if (sIdx >= 0 && sIdx < WEAPONSLOT_COUNT)
						ws.m_independentSlots |= (1u << sIdx);
				}
				if (wsSpec.hasSlotGroups)
				{
					ws.m_ra3Grouped = TRUE;
					for (size_t g = 0; g < wsSpec.slotGroups.size() && g < WEAPONSLOT_COUNT; ++g)
						ws.m_ra3Group[g] = wsSpec.slotGroups[g];
					for (size_t c = 0; c < wsSpec.slotCriteria.size() && c < WEAPONSLOT_COUNT; ++c)
						ws.m_ra3Criteria[c] = wsSpec.slotCriteria[c];
				}
				ws.m_noInterleavedFiring = wsSpec.noInterleavedFiring ? TRUE : FALSE;
				tt->m_weaponTemplateSets.push_back(ws);
			}
			tt->m_weaponTemplateSetFinder.clear();
		}

		// 8. Modules (Early Behaviors -> Body -> AI [+ LocomotorSets] -> Main Behaviors -> ClientUpdates)
		if (item.bindLocomotorsAfterModuleIndex == 0 && !item.locomotorSets.empty())
			bindLocomotorSetsToTemplate(tt, item.locomotorSets);
		for (size_t mIdx = 0; mIdx < item.modules.size(); ++mIdx)
		{
			const Sage::BinaryModuleSpec &ms = item.modules[mIdx];
			const AsciiString cls(ms.className.c_str());
			const AsciiString tag(ms.moduleTag.c_str());
			const ModuleType modType = (ms.moduleType == 2) ? MODULETYPE_CLIENT_UPDATE : MODULETYPE_BEHAVIOR;
			ModuleInfo *targetMI = (ms.moduleType == 2) ? &tt->m_clientUpdateModuleInfo : &tt->m_behaviorModuleInfo;
			Bool isBody = FALSE;
			ModuleData *md = nullptr;

			switch (ms.kind)
			{
			case Sage::BinaryModuleSpec::MOD_BODY:
			{
				isBody = TRUE;
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				if (!ms.body.isInactive)
				{
					ActiveBodyModuleData *ab = static_cast<ActiveBodyModuleData *>(md);
					ab->m_maxHealth = iniQuantizeNum(ms.body.maxHealth);
					ab->m_initialHealth = iniQuantizeNum(ms.body.initialHealth);
					ab->m_ra3PropBody = ms.body.ra3PropBody ? TRUE : FALSE;
					ab->m_ra3ProjPropBody = ms.body.ra3ProjPropBody ? TRUE : FALSE;
					if (ms.body.ra3ProjMaxHealth > 0.0f)
						ab->m_ra3ProjMaxHealth = iniQuantizeNum(ms.body.ra3ProjMaxHealth);
					if (ms.body.ra3ProjInitialHealth > 0.0f)
						ab->m_ra3ProjInitialHealth = iniQuantizeNum(ms.body.ra3ProjInitialHealth);
					if (ms.body.isCC3Shield)
					{
						CC3ShieldBodyModuleData *sb = static_cast<CC3ShieldBodyModuleData *>(md);
						sb->m_shieldAmount = iniQuantizeNum(ms.body.shieldAmount);
						if (!ms.body.shieldArmor.empty())
							sb->m_shieldArmor = ms.body.shieldArmor.c_str();
						sb->m_rechargeIdleTime = msToFramesDuration(ms.body.shieldRechargeMs);
						if (!ms.body.shieldActiveModelCondition.empty())
							sb->m_activeCondition = ModelConditionFlags::getSingleBitFromName(ms.body.shieldActiveModelCondition.c_str());
						if (!ms.body.shieldEnabledFX.empty() && TheFXListStore)
							sb->m_enabledFX = TheFXListStore->findFXList(ms.body.shieldEnabledFX.c_str());
						if (!ms.body.shieldDepleteFX.empty() && TheFXListStore)
							sb->m_depleteFX = TheFXListStore->findFXList(ms.body.shieldDepleteFX.c_str());
						if (!ms.body.shieldRechargeEndFX.empty() && TheFXListStore)
							sb->m_rechargeEndFX = TheFXListStore->findFXList(ms.body.shieldRechargeEndFX.c_str());
						if (!ms.body.shieldTakeDamageFX.empty() && TheFXListStore)
							sb->m_takeDamageFX = TheFXListStore->findFXList(ms.body.shieldTakeDamageFX.c_str());
					}
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_EMPTY:
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, modType, tag);
				break;
			case Sage::BinaryModuleSpec::MOD_RA3_BEZIER_PROJECTILE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3BezierProjectileUpdateModuleData *bp = static_cast<RA3BezierProjectileUpdateModuleData *>(md);
				const Sage::BinaryRA3BezierProjectileSpec &ps = *static_cast<const Sage::BinaryRA3BezierProjectileSpec *>(ms.ext.get());
				bp->m_firstHeight = iniQuantizeNum(ps.firstHeight);
				bp->m_secondHeight = iniQuantizeNum(ps.secondHeight);
				if (ps.hasFirstHeightMax)
					bp->m_firstHeightMax = iniQuantizeNum(ps.firstHeightMax);
				if (ps.hasSecondHeightMax)
					bp->m_secondHeightMax = iniQuantizeNum(ps.secondHeightMax);
				bp->m_firstPercentIndent = iniQuantizeNum(ps.firstPercentIndentPct) / 100.0f;
				bp->m_secondPercentIndent = iniQuantizeNum(ps.secondPercentIndentPct) / 100.0f;
				if (ps.hasRA3PercentIndentRaw)
				{
					bp->m_ra3FirstPercentIndentRaw = ps.ra3FirstPercentIndentRaw;
					bp->m_ra3SecondPercentIndentRaw = ps.ra3SecondPercentIndentRaw;
				}
				bp->m_ignoreTerrainHeight = ps.ignoreTerrainHeight ? TRUE : FALSE;
				bp->m_firstPercentHeight = ps.firstPercentHeight;
				bp->m_secondPercentHeight = ps.secondPercentHeight;
				bp->m_flightPathAdjustDistPerFrame = velocityToPerFrame(ps.flightPathAdjustDistPerSec);
				if (ps.hasRA3FlightPathAdjustRaw)
					bp->m_ra3FlightPathAdjustRaw = ps.ra3FlightPathAdjustRaw;
				bp->m_dontTrackTarget = ps.dontTrackTarget ? TRUE : FALSE;
				bp->m_adjustStraightOnly = ps.adjustStraightOnly ? TRUE : FALSE;
				bp->m_maxPathPoints = ps.maxPathPoints;
				if (ps.accelerationPerSecSq > 0.0f)
					bp->m_acceleration = accelToPerFrameSq(ps.accelerationPerSecSq);
				if (ps.curveFlattenMinDist > 0.0f)
					bp->m_curveFlattenMinDist = iniQuantizeNum(ps.curveFlattenMinDist);
				bp->m_fireStraightThenCurve = ps.fireStraightThenCurve ? TRUE : FALSE;
				bp->m_straightDistance = ps.straightDistance;
				if (ps.sidewaysDrift != 0.0f)
					bp->m_sidewaysDrift = iniQuantizeNum(ps.sidewaysDrift);
				bp->m_pingPongSidewaysDrift = ps.pingPongSidewaysDrift ? TRUE : FALSE;
				bp->m_orientToFlightPath = ps.orientToFlightPath ? TRUE : FALSE;
				bp->m_tumbleRandomly = ps.tumbleRandomly ? TRUE : FALSE;
				bp->m_crushStyle = ps.crushStyle ? TRUE : FALSE;
				bp->m_dontSetNoAttackStatus = ps.dontSetNoAttackStatus ? TRUE : FALSE;
				bp->m_torpedo = ps.torpedo ? TRUE : FALSE;
				bp->m_detonateCallsKill = ps.detonateCallsKill ? TRUE : FALSE;
				bp->m_noDetonate = ps.noDetonate ? TRUE : FALSE;
				bp->m_dieOnImpact = ps.dieOnImpact ? TRUE : FALSE;
				bp->m_dontDieOnDetonate = ps.dontDieOnDetonate ? TRUE : FALSE;
				bp->m_detonateOnApex = ps.detonateOnApex ? TRUE : FALSE;
				bp->m_onlyOnCollision = ps.onlyOnCollision ? TRUE : FALSE;
				bp->m_ignoreContactPoints = ps.ignoreContactPoints ? TRUE : FALSE;
				bp->m_useAttachPosOnVictim = ps.useAttachPosOnVictim ? TRUE : FALSE;
				bp->m_targetVectorOffset = ps.targetVectorOffset;
				bp->m_targetOffsetAlongVec = ps.targetOffsetAlongVec ? TRUE : FALSE;
				if (ps.maxDistanceToTravel > 0.0f)
				{
					bp->m_maxDistanceToTravel = ps.maxDistanceToTravel;
					if (!ps.maxDistanceReachedFX.empty() && TheFXListStore)
						bp->m_maxDistanceReachedFX = TheFXListStore->findFXList(ps.maxDistanceReachedFX.c_str());
				}
				if (!ps.groundHitFX.empty() && TheFXListStore)
					bp->m_groundHitFX = TheFXListStore->findFXList(ps.groundHitFX.c_str());
				if (!ps.groundHitWeapon.empty() && TheWeaponStore)
					bp->m_groundHitWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(ps.groundHitWeapon.c_str()));
				bp->m_bounceCount = ps.bounceCount;
				if (ps.bounceCount > 0)
				{
					bp->m_bounceDistance = ps.bounceDistance;
					bp->m_bounceFirstHeight = ps.bounceFirstHeight;
					bp->m_bounceSecondHeight = ps.bounceSecondHeight;
					bp->m_bounceFirstPercentIndent = ps.bounceFirstPercentIndent;
					bp->m_bounceSecondPercentIndent = ps.bounceSecondPercentIndent;
					if (!ps.groundBounceFX.empty() && TheFXListStore)
						bp->m_groundBounceFX = TheFXListStore->findFXList(ps.groundBounceFX.c_str());
					if (!ps.groundBounceWeapon.empty() && TheWeaponStore)
						bp->m_groundBounceWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(ps.groundBounceWeapon.c_str()));
				}
				if (ps.hasFinalStuckTime)
					bp->m_finalStuckTime = msToFramesDuration(ps.finalStuckTimeMs);
				if (ps.hasPreLandingStateTime)
					bp->m_preLandingStateTime = msToFramesDuration(ps.preLandingStateTimeMs);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_DUMB_PROJECTILE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				DumbProjectileBehaviorModuleData *dp = static_cast<DumbProjectileBehaviorModuleData *>(md);
				const Sage::BinaryDumbProjectileSpec &ps = ms.dumbProjectile;
				dp->m_firstHeight = iniQuantizeNum(ps.firstHeight);
				dp->m_secondHeight = iniQuantizeNum(ps.secondHeight);
				if (ps.hasFirstHeightMax)
					dp->m_firstHeightMax = iniQuantizeNum(ps.firstHeightMax);
				if (ps.hasSecondHeightMax)
					dp->m_secondHeightMax = iniQuantizeNum(ps.secondHeightMax);
				dp->m_firstPercentIndent = iniQuantizeNum(ps.firstPercentIndentPct) / 100.0f;
				dp->m_secondPercentIndent = iniQuantizeNum(ps.secondPercentIndentPct) / 100.0f;
				if (ps.hasRA3PercentIndentRaw)
				{
					dp->m_ra3FirstPercentIndentRaw = ps.ra3FirstPercentIndentRaw;
					dp->m_ra3SecondPercentIndentRaw = ps.ra3SecondPercentIndentRaw;
				}
				dp->m_flightPathAdjustDistPerFrame = velocityToPerFrame(ps.flightPathAdjustDistPerSec);
				if (ps.hasRA3FlightPathAdjustRaw)
					dp->m_ra3FlightPathAdjustRaw = ps.ra3FlightPathAdjustRaw;
				dp->m_ra3MaxPathPoints = ps.ra3MaxPathPoints;
				if (ps.ra3AccelerationPerSecSq > 0.0f)
					dp->m_ra3Acceleration = accelToPerFrameSq(ps.ra3AccelerationPerSecSq);
				if (ps.ra3CurveFlattenMinDist > 0.0f)
					dp->m_ra3CurveFlattenMinDist = iniQuantizeNum(ps.ra3CurveFlattenMinDist);
				if (ps.sidewaysDrift != 0.0f)
					dp->m_sidewaysDrift = iniQuantizeNum(ps.sidewaysDrift);
				dp->m_pingPongSidewaysDrift = ps.pingPongSidewaysDrift ? TRUE : FALSE;
				dp->m_orientToFlightPath = ps.orientToFlightPath ? TRUE : FALSE;
				dp->m_tumbleRandomly = ps.tumbleRandomly ? TRUE : FALSE;
				dp->m_detonateCallsKill = ps.detonateCallsKill ? TRUE : FALSE;
				dp->m_ra3DetonateOnApex = ps.ra3DetonateOnApex ? TRUE : FALSE;
				dp->m_ra3IgnoreContactPoints = ps.ra3IgnoreContactPoints ? TRUE : FALSE;
				dp->m_ra3TargetVectorOffset = ps.ra3TargetVectorOffset;
				dp->m_ra3TargetOffsetAlongVec = ps.ra3TargetOffsetAlongVec ? TRUE : FALSE;
				if (!ps.ra3ProjectilePath.empty())
					dp->m_ra3ProjectilePath = ps.ra3ProjectilePath.c_str();
				if (ps.ra3MaxDistance > 0.0f)
				{
					dp->m_ra3MaxDistance = ps.ra3MaxDistance;
					if (!ps.ra3MaxDistanceFX.empty() && TheFXListStore)
						dp->m_ra3MaxDistanceFX = TheFXListStore->findFXList(ps.ra3MaxDistanceFX.c_str());
				}
				dp->m_ra3Torpedo = ps.ra3Torpedo ? TRUE : FALSE;
				if (!ps.ra3GroundHitFX.empty() && TheFXListStore)
					dp->m_ra3GroundHitFX = TheFXListStore->findFXList(ps.ra3GroundHitFX.c_str());
				dp->m_ra3StraightLine = ps.ra3StraightLine ? TRUE : FALSE;
				if (ps.ra3BombFall)
				{
					dp->m_ra3BombFall = TRUE;
					dp->m_ra3BombInitialSpeed = ps.ra3BombInitialSpeed;
					dp->m_ra3BombAccel = ps.ra3BombAccel;
					dp->m_ra3BombTerminal = ps.ra3BombTerminal;
					dp->m_ra3BombForwardDamping = ps.ra3BombForwardDamping;
					dp->m_ra3BombRotSpeed = ps.ra3BombRotSpeed;
					dp->m_ra3BombTerminalRot = ps.ra3BombTerminalRot;
					dp->m_ra3MinDetonationHeight = ps.ra3MinDetonationHeight;
					dp->m_ra3MinTargetDistance = ps.ra3MinTargetDistance;
					dp->m_ra3LaunchAtTargetPos = ps.ra3LaunchAtTargetPos ? TRUE : FALSE;
				}
				if (ps.ra3UpdateSM != -1 || !ps.hasRA3PercentIndentRaw)
				{
					dp->m_ra3UpdateSM = ps.ra3UpdateSM;
					if (ps.ra3UpdateSM == 1)
					{
						dp->m_ra3LineMuzzle = ps.ra3LineMuzzle;
						dp->m_ra3LineAccel = ps.ra3LineAccel;
						dp->m_ra3LineTerminal = ps.ra3LineTerminal;
						dp->m_ra3LineMinTarget = ps.ra3LineMinTarget;
						dp->m_ra3LineAtTarget = ps.ra3LineAtTarget ? TRUE : FALSE;
					}
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_PHYSICS:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				PhysicsBehaviorModuleData *pb = static_cast<PhysicsBehaviorModuleData *>(md);
				const Sage::BinaryPhysicsSpec &ps = ms.physics;
				pb->m_mass = iniQuantizeNum(ps.mass);
				pb->m_gravityMult = iniQuantizeNum(ps.gravityMult);
				pb->m_killWhenRestingOnGround = ps.killWhenRestingOnGround ? TRUE : FALSE;
				if (ps.hasMinFallHeightForDamage && TheGlobalData)
					pb->m_minFallSpeedForDamage = (Real)sqrt(fabs(2.0f * TheGlobalData->m_gravity * iniQuantizeNum(ps.minFallHeightForDamage)));
				if (ps.hasCurveHeights)
				{
					pb->m_ra3Shape.firstHeight = iniQuantizeNum(ps.firstHeight);
					pb->m_ra3Shape.secondHeight = iniQuantizeNum(ps.secondHeight);
				}
				if (ps.hasCurveIndents)
				{
					pb->m_ra3Shape.firstIndent = iniQuantizeNum(ps.firstIndent);
					pb->m_ra3Shape.secondIndent = iniQuantizeNum(ps.secondIndent);
				}
				if (ps.hasBounceHeights)
				{
					pb->m_ra3Shape.bounceFirstHeight = iniQuantizeNum(ps.bounceFirstHeight);
					pb->m_ra3Shape.bounceSecondHeight = iniQuantizeNum(ps.bounceSecondHeight);
				}
				if (ps.hasBounceIndents)
				{
					pb->m_ra3Shape.bounceFirstIndent = iniQuantizeNum(ps.bounceFirstIndent);
					pb->m_ra3Shape.bounceSecondIndent = iniQuantizeNum(ps.bounceSecondIndent);
				}
				if (ps.hasCurvePercentHeights)
				{
					pb->m_ra3Shape.firstPercentHeight = iniQuantizeNum(ps.firstPercentHeight);
					pb->m_ra3Shape.secondPercentHeight = iniQuantizeNum(ps.secondPercentHeight);
				}
				if (ps.curveFlattenMinDist != 0.0f)
					pb->m_ra3Shape.flattenMinDist = iniQuantizeNum(ps.curveFlattenMinDist);
				if (ps.ignoreTerrainHeight)
					pb->m_ra3Shape.ignoreTerrainHeight = true;
				pb->m_ra3TumbleRandomly = ps.tumbleRandomly ? TRUE : FALSE;
				if (ps.hasMaxRotationVelocity)
				{
					pb->m_ra3MaxRotationVelocity[0] = iniQuantizeNum(ps.maxRotX);
					pb->m_ra3MaxRotationVelocity[1] = iniQuantizeNum(ps.maxRotY);
					pb->m_ra3MaxRotationVelocity[2] = iniQuantizeNum(ps.maxRotZ);
				}
				pb->m_ra3OrientToFlightPath = ps.orientToFlightPath ? TRUE : FALSE;
				pb->m_ra3AllowBouncing = ps.allowBouncing ? TRUE : FALSE;
				pb->m_ra3BounceCount = ps.bounceCount;
				if (!ps.groundHitFX.empty() && TheFXListStore)
					pb->m_ra3GroundHitFX = TheFXListStore->findFXList(ps.groundHitFX.c_str());
				break;
			}
			case Sage::BinaryModuleSpec::MOD_DIE_MUX_ONLY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				DieModuleData *dd = static_cast<DieModuleData *>(md);
				bindDieMuxData(ms.dieMux, dd->m_dieMuxData);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_FXLIST_DIE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				FXListDieModuleData *fxd = static_cast<FXListDieModuleData *>(md);
				if (!ms.fxListDie.deathFXName.empty() && TheFXListStore)
					fxd->m_defaultDeathFX = TheFXListStore->findFXList(ms.fxListDie.deathFXName.c_str());
				fxd->m_orientToObject = ms.fxListDie.orientToObject ? TRUE : FALSE;
				if (ms.fxListDie.hasDieMux)
					bindDieMuxData(ms.fxListDie.dieMux, fxd->m_dieMuxData);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_LIFETIME:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				LifetimeUpdateModuleData *lt = static_cast<LifetimeUpdateModuleData *>(md);
				lt->m_minFrames = msToFramesDuration(ms.lifetime.minLifetimeMs);
				lt->m_maxFrames = msToFramesDuration(ms.lifetime.maxLifetimeMs);
				if (ms.lifetime.hasR4)
				{
					lt->m_ra3MinFramesR4 = msToFramesDuration(ms.lifetime.minLifetimeR4Ms);
					lt->m_ra3MaxFramesR4 = msToFramesDuration(ms.lifetime.maxLifetimeR4Ms);
				}
				if (!ms.lifetime.ra3DeathType.empty())
				{
					const int dt = indexInList(ms.lifetime.ra3DeathType.c_str(), kBinderDeathNames);
					if (dt >= 0)
						lt->m_ra3DeathType = (DeathType)dt;
				}
				lt->m_ra3DeathNone = ms.lifetime.ra3DeathNone ? TRUE : FALSE;
				lt->m_ra3IgnoreProjectileState = ms.lifetime.ra3IgnoreProjectileState ? TRUE : FALSE;
				if (!ms.lifetime.ra3CountdownSound.empty())
					lt->m_ra3CountdownSound = ms.lifetime.ra3CountdownSound.c_str();
				if (!ms.lifetime.ra3CountdownCompleteSound.empty())
					lt->m_ra3CountdownCompleteSound = ms.lifetime.ra3CountdownCompleteSound.c_str();
				lt->m_ra3CountdownCompleteLeadFrames = ms.lifetime.ra3CountdownCompleteLeadFrames;
				lt->m_ra3CountdownIntervalFrames = ms.lifetime.ra3CountdownIntervalFrames;
				lt->m_ra3CountdownPlays = ms.lifetime.ra3CountdownPlays;
				break;
			}
			case Sage::BinaryModuleSpec::MOD_FIRE_WEAPON_COLLIDE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				RA3FireWeaponCollideModuleData *fwc = static_cast<RA3FireWeaponCollideModuleData *>(md);
				const Sage::BinaryFireWeaponCollideSpec &fc = ms.fireWeaponCollide;
				if (!fc.weaponName.empty() && TheWeaponStore)
					fwc->m_weapon = TheWeaponStore->findWeaponTemplate(AsciiString(fc.weaponName.c_str()));
				fwc->m_where = fc.where;
				fwc->m_fireOnce = fc.fireOnce ? TRUE : FALSE;
				fwc->m_destroySelf = fc.destroySelf ? TRUE : FALSE;
				fwc->m_notProducer = fc.notProducer ? TRUE : FALSE;
				for (const std::string &s : fc.requiredStatus) fwc->m_requiredStatus.push_back(AsciiString(s.c_str()));
				for (const std::string &s : fc.forbiddenStatus) fwc->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
				fwc->m_ra3Own = fc.ra3Own ? TRUE : FALSE;
				fwc->m_ra3MustBeMoving = fc.ra3MustBeMoving ? TRUE : FALSE;
				fwc->m_onlyWhileMoving = fc.onlyWhileMoving ? TRUE : FALSE;
				fwc->m_whenBeingCrushed = fc.whenBeingCrushed ? TRUE : FALSE;
				fwc->m_onlyFrontCollides = fc.onlyFrontCollides ? TRUE : FALSE;
				fwc->m_disableWhileFiring = fc.disableWhileFiring ? TRUE : FALSE;
				fwc->m_notWhileAttacking = fc.notWhileAttacking ? TRUE : FALSE;
				fwc->m_checkAimDelta = fc.checkAimDelta ? TRUE : FALSE;
				fwc->m_enemiesOnly = fc.enemiesOnly ? TRUE : FALSE;
				fwc->m_stanceOnlyWhileStationary = fc.stanceOnlyWhileStationary ? TRUE : FALSE;
				if (!fc.forbiddenStance.empty()) fwc->m_forbiddenStance = fc.forbiddenStance.c_str();
				if (fc.hasFiringInterval) fwc->m_firingInterval = msToFramesDuration(fc.firingIntervalMs);
				fwc->m_firingIntervalR4 = fc.firingIntervalR4;
				if (!fc.disableType.empty())
				{
					if (_stricmp(fc.disableType.c_str(), "TEMPORARILY_BUSY") == 0)
						fwc->m_disableType = -2;
					else if (_stricmp(fc.disableType.c_str(), "NONE") != 0 && _stricmp(fc.disableType.c_str(), "DEFAULT") != 0)
					{
						Int bit = DisabledMaskType::getSingleBitFromName(fc.disableType.c_str());
						if (bit < 0)
						{
							const std::string full = "DISABLED_" + fc.disableType;
							bit = DisabledMaskType::getSingleBitFromName(full.c_str());
						}
						fwc->m_disableType = bit;
					}
					else
						fwc->m_disableType = -1;
				}
				if (fc.hasDisableDuration) fwc->m_disableDuration = msToFramesDuration(fc.disableDurationMs);
				if (fc.hasAimDirection) fwc->m_aimDirection = degToRad(fc.aimDirectionDeg);
				if (fc.hasAcceptableAimDelta) fwc->m_acceptableAimDelta = degToRad(fc.acceptableAimDeltaDeg);
				if (!fc.targetFilter.empty()) fwc->m_targetFilter.parseString(fc.targetFilter.c_str());
				break;
			}
			case Sage::BinaryModuleSpec::MOD_FIRE_WEAPON_WHEN_DEAD:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				FireWeaponWhenDeadBehaviorModuleData *fwwd = static_cast<FireWeaponWhenDeadBehaviorModuleData *>(md);
				if (!ms.fireWeaponWhenDead.deathWeaponName.empty() && TheWeaponStore)
					fwwd->m_deathWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(ms.fireWeaponWhenDead.deathWeaponName.c_str()));
				fwwd->m_initiallyActive = ms.fireWeaponWhenDead.startsActive ? TRUE : FALSE;
				bindDieMuxData(ms.fireWeaponWhenDead.dieMux, fwwd->m_dieMuxData);
				bindUpgradeMuxData(ms.fireWeaponWhenDead.upgradeMux, fwwd->m_upgradeMuxData);
				fwwd->m_ra3AtDestination = ms.fireWeaponWhenDead.ra3AtDestination ? TRUE : FALSE;
				fwwd->m_ra3KillerIsSource = ms.fireWeaponWhenDead.ra3KillerIsSource ? TRUE : FALSE;
				fwwd->m_ra3FireAtGround = ms.fireWeaponWhenDead.ra3FireAtGround ? TRUE : FALSE;
				for (const std::string &kn : ms.fireWeaponWhenDead.ra3FocusFireKindOf)
				{
					const Int bit = KindOfMaskType::getSingleBitFromName(kn.c_str());
					if (bit >= 0)
						fwwd->m_ra3FocusFireKindOf.set((KindOfType)bit);
				}
				for (const auto &fc : ms.fireWeaponWhenDead.ra3FireChance)
					fwwd->m_ra3FireChance.push_back(std::make_pair((Int)fc.first, parseDeathTypeFlagsSpec(fc.second)));
				break;
			}
			case Sage::BinaryModuleSpec::MOD_WEAPONSET_UPGRADE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				RA3WeaponSetUpgradeModuleData *wsu = static_cast<RA3WeaponSetUpgradeModuleData *>(md);
				wsu->m_upgradeMuxData.m_activationUpgradeNames.clear();
				if (!ms.weaponSetUpgrade.triggeredBy.empty())
					wsu->m_upgradeMuxData.m_activationUpgradeNames.push_back(AsciiString(ms.weaponSetUpgrade.triggeredBy.c_str()));
				wsu->m_index = ms.weaponSetUpgrade.index;
				break;
			}
			case Sage::BinaryModuleSpec::MOD_INVISIBILITY_STEALTH:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				StealthUpdateModuleData *su = static_cast<StealthUpdateModuleData *>(md);
				su->m_stealthDelay = 0;
				su->m_innateStealth = FALSE;
				su->m_grantedBySpecialPower = TRUE;
				su->m_grantKeptOnCommands = TRUE;
				su->m_ra3ReinvisibilityDelay = iniQuantizeNum(ms.invisStealth.ra3ReinvisibilityDelay);
				if (ms.invisStealth.friendlyOpacityFull)
				{
					su->m_friendlyOpacityMin = 1.0f;
					su->m_friendlyOpacityMax = 1.0f;
				}
				su->m_stealthLevel = STEALTH_NOT_WHILE_FIRING_PRIMARY | STEALTH_NOT_WHILE_FIRING_SECONDARY | STEALTH_NOT_WHILE_FIRING_TERTIARY;
				su->m_ra3FieldFireStatus = ms.invisStealth.ra3FieldFireStatus ? TRUE : FALSE;
				su->m_ra3Camouflage = ms.invisStealth.ra3Camouflage ? TRUE : FALSE;
				break;
			}
			case Sage::BinaryModuleSpec::MOD_AUDIO_LOOP_CLIENT:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_CLIENT_UPDATE, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3AudioLoopClientUpdateModuleData *al = static_cast<RA3AudioLoopClientUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryAudioLoopClientSpec *>(ms.ext.get());
				for (const auto &es : src.entries)
				{
					RA3AudioLoopClientUpdateModuleData::Entry e;
					if (!es.sound.empty() && _stricmp(es.sound.c_str(), "NoSound") != 0)
						e.sound = es.sound.c_str();
					bindModelConditions(es.requiredFlags, e.required);
					bindModelConditions(es.excludedFlags, e.excluded);
					al->m_entries.push_back(std::move(e));
				}
				al->m_largeGroupWeight = src.largeGroupWeight > 0 ? src.largeGroupWeight : 1;
				al->m_largeGroupKeys.assign(src.largeGroupKeys.begin(), src.largeGroupKeys.end());
				break;
			}
			case Sage::BinaryModuleSpec::MOD_SOUND_SELECTOR_CLIENT:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_CLIENT_UPDATE, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3SoundSelectorClientUpdateModuleData *ss = static_cast<RA3SoundSelectorClientUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinarySoundSelectorClientSpec *>(ms.ext.get());
				for (const auto &os : src.overrides)
				{
					RA3SoundSelectorClientUpdateModuleData::Override ov;
					bindModelConditions(os.requiredFlags, ov.required);
					bindModelConditions(os.excludedFlags, ov.excluded);
					assignAsciiVec(os.reqUpgrades, ov.reqUpgrades);
					assignAsciiVec(os.excUpgrades, ov.excUpgrades);
					if (os.hasChance)
					{
						ov.hasChance = TRUE;
						ov.chance = iniQuantizeNum(os.chance);
					}
					ov.rerollEveryFrame = os.rerollEveryFrame ? TRUE : FALSE;
					if (os.hasVoicePriority)
					{
						ov.hasVoicePriority = TRUE;
						ov.voicePriorityOverride = os.voicePriorityOverride;
					}
					for (const auto &sp : os.sounds)
					{
						AudioEventRTS sound;
						sound.setEventName(sp.second.c_str());
						ov.sounds[AsciiString(sp.first.c_str())] = sound;
					}
					for (const auto &ep : os.evaEvents)
					{
						ov.evaEvents[AsciiString(ep.first.c_str())] =
							(!ep.second.empty() && _stricmp(ep.second.c_str(), "NoEva") != 0)
							? AsciiString(ep.second.c_str())
							: AsciiString::TheEmptyString;
					}
					ss->m_overrides.push_back(std::move(ov));
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_EVA_ANNOUNCE_CLIENT:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_CLIENT_UPDATE, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3EvaAnnounceClientUpdateModuleData *ev = static_cast<RA3EvaAnnounceClientUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryEvaAnnounceClientSpec *>(ms.ext.get());
				if (!src.owner.empty())
					ev->m_owner = src.owner.c_str();
				if (!src.ally.empty())
					ev->m_ally = src.ally.c_str();
				if (!src.enemy.empty())
					ev->m_enemy = src.enemy.c_str();
				if (!src.specialPowerName.empty() && TheSpecialPowerStore)
					ev->m_specialPower = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerName.c_str()));
				ev->m_justMonitorPercentReady = src.justMonitorPercentReady ? TRUE : FALSE;
				ev->m_checkPlayerPowerVisibility = src.checkPlayerPowerVisibility ? TRUE : FALSE;
				ev->m_delay = src.delayFrames;
				ev->m_onlyIfVisible = src.onlyIfVisible ? TRUE : FALSE;
				ev->m_countAsFirstSighted = src.countAsFirstSighted ? TRUE : FALSE;
				break;
			}
			case Sage::BinaryModuleSpec::MOD_AI_UPDATE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindAIUpdateData(*static_cast<const Sage::BinaryAIUpdateSpec *>(ms.ext.get()), md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_CONSTRUCTION_QUEUE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3ConstructionQueueModuleData *cq = static_cast<RA3ConstructionQueueModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryConstructionQueueSpec *>(ms.ext.get());
				assignAsciiVec(src.queues, cq->m_queues);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_BUILDABILITY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3BuildabilityModuleData *bd = static_cast<RA3BuildabilityModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryBuildabilitySpec *>(ms.ext.get());
				if (!src.placementType.empty())
					bd->m_placementType = src.placementType.c_str();
				if (!src.queueType.empty())
					bd->m_queueType = src.queueType.c_str();
				if (src.hasBuildOn)
					bd->m_buildOn = src.buildOnMask;
				for (const auto &as : src.areas)
				{
					RA3BuildabilityModuleData::Area a;
					a.radiusX = iniQuantizeNum(as.radiusX);
					a.radiusY = iniQuantizeNum(as.radiusY);
					a.heightVariation = iniQuantizeNum(as.heightVariation);
					assignAsciiVec(as.types, a.types);
					assignAsciiVec(as.objects, a.objects);
					a.only = as.only ? TRUE : FALSE;
					bd->m_areas.push_back(std::move(a));
				}
				if (src.restrictedArea.shape != 0)
				{
					bd->m_restrictedArea.shape = src.restrictedArea.shape;
					bd->m_restrictedArea.major = iniQuantizeNum(src.restrictedArea.major);
					bd->m_restrictedArea.minor = iniQuantizeNum(src.restrictedArea.minor);
					bd->m_restrictedArea.height = iniQuantizeNum(src.restrictedArea.height);
					bd->m_restrictedArea.x = iniQuantizeNum(src.restrictedArea.x);
					bd->m_restrictedArea.y = iniQuantizeNum(src.restrictedArea.y);
					bd->m_restrictedArea.z = iniQuantizeNum(src.restrictedArea.z);
				}
				if (src.placementShape.shape != 0)
				{
					bd->m_placementShape.shape = src.placementShape.shape;
					bd->m_placementShape.major = iniQuantizeNum(src.placementShape.major);
					bd->m_placementShape.minor = iniQuantizeNum(src.placementShape.minor);
					bd->m_placementShape.height = iniQuantizeNum(src.placementShape.height);
					bd->m_placementShape.x = iniQuantizeNum(src.placementShape.x);
					bd->m_placementShape.y = iniQuantizeNum(src.placementShape.y);
					bd->m_placementShape.z = iniQuantizeNum(src.placementShape.z);
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_STRUCTURE_UNPACK:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3StructureUnpackUpdateModuleData *su = static_cast<RA3StructureUnpackUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryStructureUnpackSpec *>(ms.ext.get());
				su->m_unpackTime = msToFramesDuration(src.unpackTimeMs);
				if (src.hasUnpackTimeR4)
					su->m_unpackTimeR4 = msToFramesDuration(src.unpackTimeR4Ms);
				su->m_unitUnpack = src.unitUnpack ? TRUE : FALSE;
				su->m_offsetHeightAboveWater = iniQuantizeNum(src.offsetHeightAboveWater);
				if (!src.unpackCompleteSound.empty())
					su->m_unpackCompleteSound = src.unpackCompleteSound.c_str();
				break;
			}
			case Sage::BinaryModuleSpec::MOD_STRUCTURE_SELL:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3StructureSellUpdateModuleData *ss = static_cast<RA3StructureSellUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryStructureSellSpec *>(ms.ext.get());
				ss->m_sellTime = msToFramesDuration(src.sellTimeMs);
				if (src.hasSellTimeR4)
					ss->m_sellTimeR4 = msToFramesDuration(src.sellTimeR4Ms);
				if (!src.activeCondition.empty())
					ss->m_activeCondition = src.activeCondition.c_str();
				break;
			}
			case Sage::BinaryModuleSpec::MOD_PRODUCTION_UPDATE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				ProductionUpdateModuleData *pu = static_cast<ProductionUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryProductionUpdateSpec *>(ms.ext.get());
				pu->m_maxQueueEntries = src.maxQueueEntries;
				if (src.hasNumDoorAnimations)
					pu->m_numDoorAnimations = src.numDoorAnimations;
				pu->m_doorOpeningTime = msToFramesDuration(src.doorOpeningTimeMs);
				pu->m_doorWaitOpenTime = msToFramesDuration(src.doorWaitOpenTimeMs);
				pu->m_doorClosingTime = msToFramesDuration(src.doorCloseTimeMs);
				if (src.hasDoorTimesR4)
				{
					pu->m_ra3DoorTimesR4 = TRUE;
					pu->m_ra3DoorOpeningTimeR4 = msToFramesDuration(src.doorOpeningTimeR4Ms);
					pu->m_ra3DoorWaitOpenTimeR4 = msToFramesDuration(src.doorWaitOpenTimeR4Ms);
					pu->m_ra3DoorClosingTimeR4 = msToFramesDuration(src.doorCloseTimeR4Ms);
				}
				pu->m_ra3GiveNoXP = src.ra3GiveNoXP ? TRUE : FALSE;
				for (const auto &gu : src.ra3GiveUpgrades)
					pu->m_ra3GiveUpgrades.push_back(std::make_pair(AsciiString(gu.first.c_str()), AsciiString(gu.second.c_str())));
				if (src.hasRA3NewObjectFadeInTime)
					pu->m_ra3NewObjectFadeInFrames = msToFramesDuration(src.ra3NewObjectFadeInTimeMs);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_QUEUE_EXIT:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				QueueProductionExitUpdateModuleData *qe = static_cast<QueueProductionExitUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryQueueExitSpec *>(ms.ext.get());
				qe->m_unitCreatePoint.x = iniQuantizeNum(src.createX);
				qe->m_unitCreatePoint.y = iniQuantizeNum(src.createY);
				qe->m_unitCreatePoint.z = iniQuantizeNum(src.createZ);
				qe->m_naturalRallyPoint.x = iniQuantizeNum(src.rallyX);
				qe->m_naturalRallyPoint.y = iniQuantizeNum(src.rallyY);
				qe->m_naturalRallyPoint.z = iniQuantizeNum(src.rallyZ);
				if (src.hasExitDelay)
					qe->m_exitDelayData = msToFramesDuration(src.exitDelayMs);
				if (src.hasExitDelayR4)
					qe->m_exitDelayR4 = msToFramesDuration(src.exitDelayR4Ms);
				qe->m_allowAirborneCreationData = src.allowAirborneCreation ? TRUE : FALSE;
				qe->m_initialBurst = src.initialBurst;
				break;
			}
			case Sage::BinaryModuleSpec::MOD_PARKING_PLACE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				ParkingPlaceBehaviorModuleData *pp = static_cast<ParkingPlaceBehaviorModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryParkingPlaceSpec *>(ms.ext.get());
				pp->m_numRows = src.numRows;
				pp->m_numCols = src.numCols;
				pp->m_approachHeight = iniQuantizeNum(src.approachHeight);
				pp->m_hasRunways = src.hasRunways ? TRUE : FALSE;
				pp->m_parkInHangars = src.parkInHangars ? TRUE : FALSE;
				pp->m_ra3Bones = src.ra3Bones ? TRUE : FALSE;
				if (!src.ra3HelipadBone.empty())
					pp->m_ra3HelipadBone = src.ra3HelipadBone.c_str();
				pp->m_ra3LimitedSpots = src.ra3LimitedSpots;
				if (src.hasRA3QueueDistance)
					pp->m_ra3QueueDistance = iniQuantizeNum(src.ra3QueueDistance);
				if (src.hasRA3ProducedAboveHeight)
					pp->m_ra3ProducedAboveHeight = iniQuantizeNum(src.ra3ProducedAboveHeight);
				if (src.hasRA3DoorsUnpackOpen)
					pp->m_ra3DoorsUnpackOpen = src.ra3DoorsUnpackOpen ? TRUE : FALSE;
				if (src.hasRA3DoorOpenTime)
					pp->m_ra3DoorOpenFrames = msToFramesDuration(src.ra3DoorOpenTimeMs);
				if (src.hasRA3DoorCloseTime)
					pp->m_ra3DoorCloseFrames = msToFramesDuration(src.ra3DoorCloseTimeMs);
				if (!src.ra3CanParkFilter.empty())
					pp->m_ra3CanParkFilter.parseString(src.ra3CanParkFilter.c_str());
				break;
			}
			case Sage::BinaryModuleSpec::MOD_DOCK_UPDATE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				DockUpdateModuleData *dk = static_cast<DockUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryDockUpdateSpec *>(ms.ext.get());
				if (src.hasNumberApproachPositions)
					dk->m_numberApproachPositionsData = src.numberApproachPositions;
				if (src.hasAllowsPassthrough)
					dk->m_isAllowPassthrough = src.allowsPassthrough ? TRUE : FALSE;
				if (!src.approachBonePrefix.empty())
					dk->m_approachBonePrefix = src.approachBonePrefix.c_str();
				if (!src.ra3TurnTableBone.empty())
					dk->m_ra3TurnTableBone = src.ra3TurnTableBone.c_str();
				dk->m_ra3QueueDock = src.ra3QueueDock ? TRUE : FALSE;
				if (!src.ra3DockStartBone.empty())
					dk->m_ra3DockStartBone = src.ra3DockStartBone.c_str();
				if (!src.ra3DockActionBone.empty())
					dk->m_ra3DockActionBone = src.ra3DockActionBone.c_str();
				if (!src.ra3DockEndBone.empty())
					dk->m_ra3DockEndBone = src.ra3DockEndBone.c_str();
				if (!src.ra3DockingCondition.empty())
				{
					const Int bit = ModelConditionFlags::getSingleBitFromName(src.ra3DockingCondition.c_str());
					if (bit >= 0)
						dk->m_ra3DockingCondition = (ModelConditionFlagType)bit;
				}
				dk->m_ra3PlacementInfo = src.ra3PlacementInfo ? TRUE : FALSE;
				if (src.hasRA3PlacementOffset)
				{
					dk->m_ra3PlacementOffset.x = iniQuantizeNum(src.ra3OffsetX);
					dk->m_ra3PlacementOffset.y = iniQuantizeNum(src.ra3OffsetY);
					dk->m_ra3PlacementOffset.z = iniQuantizeNum(src.ra3OffsetZ);
				}
				dk->m_ra3AssistedPlacement = src.ra3AssistedPlacement ? TRUE : FALSE;
				if (src.hasRA3PlacementAllowShrouded)
					dk->m_ra3PlacementAllowShrouded = src.ra3PlacementAllowShrouded ? TRUE : FALSE;
				if (src.hasRA3Restriction)
				{
					dk->m_ra3PlacementRestriction.set = TRUE;
					dk->m_ra3PlacementRestriction.radius = iniQuantizeNum(src.ra3RestrictionRadius);
					if (!src.ra3RestrictionFilter.empty())
						dk->m_ra3PlacementRestriction.filter = src.ra3RestrictionFilter.c_str();
				}
				for (const auto &hs : src.ra3PlacementHints)
				{
					DockUpdateModuleData::RA3HintObject h;
					h.displayObject = hs.displayObject.c_str();
					h.opacity = iniQuantizeNum(hs.opacity);
					h.shaders = hs.shaders ? TRUE : FALSE;
					if (!hs.playerTemplate.empty())
						h.playerTemplate = hs.playerTemplate.c_str();
					if (!hs.filter.empty())
						h.filter = hs.filter.c_str();
					dk->m_ra3PlacementHints.push_back(std::move(h));
				}
				if (src.ra3PlacementHintFlags != 0)
					dk->m_ra3PlacementHintFlags = src.ra3PlacementHintFlags;
				if (src.hasRA3SnappingDistance)
					dk->m_ra3SnappingDistance = iniQuantizeNum(src.ra3SnappingDistance);
				if (!src.ra3PlacementRequirement.empty())
					dk->m_ra3PlacementRequirement = src.ra3PlacementRequirement.c_str();
				if (!src.isWarehouse)
				{
					SupplyCenterDockUpdateModuleData *sc = static_cast<SupplyCenterDockUpdateModuleData *>(md);
					if (src.hasGrantTemporaryStealth)
						sc->m_grantTemporaryStealthFrames = msToFramesDuration(src.grantTemporaryStealthMs);
					if (src.hasCC3MinDockTime)
						sc->m_cc3MinDockTime = msToFramesDuration(src.cc3MinDockTimeMs);
				}
				else
				{
					SupplyWarehouseDockUpdateModuleData *sw = static_cast<SupplyWarehouseDockUpdateModuleData *>(md);
					if (src.hasStartingBoxes)
						sw->m_startingBoxesData = src.startingBoxes;
					sw->m_deleteWhenEmpty = src.deleteWhenEmpty ? TRUE : FALSE;
					sw->m_ra3DeliveryAmount = src.ra3DeliveryAmount;
					sw->m_ra3DeliveryAmountWhenEmpty = src.ra3DeliveryAmountWhenEmpty;
					if (src.hasRA3CashMultiplier)
						sw->m_ra3CashMultiplier = iniQuantizeNum(src.ra3CashMultiplierPct) / 100.0f;
					if (src.hasRA3ActionTime)
						sw->m_ra3ActionTime = msToFramesDuration(src.ra3ActionTimeMs);
					if (src.hasRA3DeliveryTime)
						sw->m_ra3DeliveryTime = msToFramesDuration(src.ra3DeliveryTimeMs);
					if (src.hasRA3MoveToExtractTime)
						sw->m_ra3MoveToExtractTime = msToFramesDuration(src.ra3MoveToExtractTimeMs);
					if (src.hasRA3ExtractTime)
						sw->m_ra3ExtractTime = msToFramesDuration(src.ra3ExtractTimeMs);
					if (src.hasRA3MoveToDeliverTime)
						sw->m_ra3MoveToDeliverTime = msToFramesDuration(src.ra3MoveToDeliverTimeMs);
					if (!src.ra3DeliveryCondition.empty())
					{
						const Int bit = ModelConditionFlags::getSingleBitFromName(src.ra3DeliveryCondition.c_str());
						if (bit >= 0)
							sw->m_ra3DeliveryCondition = (ModelConditionFlagType)bit;
					}
					if (!src.ra3ReturnCondition.empty())
					{
						const Int bit = ModelConditionFlags::getSingleBitFromName(src.ra3ReturnCondition.c_str());
						if (bit >= 0)
							sw->m_ra3ReturnCondition = (ModelConditionFlagType)bit;
					}
					if (!src.ra3ExtractCondition.empty())
					{
						const Int bit = ModelConditionFlags::getSingleBitFromName(src.ra3ExtractCondition.c_str());
						if (bit >= 0)
							sw->m_ra3ExtractCondition = (ModelConditionFlagType)bit;
					}
					if (!src.ra3MoveBackCondition.empty())
					{
						const Int bit = ModelConditionFlags::getSingleBitFromName(src.ra3MoveBackCondition.c_str());
						if (bit >= 0)
							sw->m_ra3MoveBackCondition = (ModelConditionFlagType)bit;
					}
					sw->m_ra3MaxGatheredValue = src.ra3MaxGatheredValue;
					if (src.hasRA3LowNotificationPercent)
						sw->m_ra3LowNotificationPercent = iniQuantizeNum(src.ra3LowNotificationPct) / 100.0f;
					if (!src.ra3LowNotificationEva.empty())
						sw->m_ra3LowNotificationEva = src.ra3LowNotificationEva.c_str();
					if (!src.ra3DepletedNotificationEva.empty())
						sw->m_ra3DepletedNotificationEva = src.ra3DepletedNotificationEva.c_str();
					if (!src.ra3DepletedAudio.empty())
						sw->m_ra3DepletedAudio = src.ra3DepletedAudio.c_str();
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_AUTO_DEPOSIT:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				AutoDepositUpdateModuleData *ad = static_cast<AutoDepositUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryAutoDepositSpec *>(ms.ext.get());
				ad->m_depositFrame = msToFramesDuration(src.depositTimingMs);
				if (src.hasRA3DepositTimingR4)
				{
					ad->m_ra3HasDepositFrameR4 = TRUE;
					ad->m_ra3DepositFrameR4 = msToFramesDuration(src.ra3DepositTimingR4Ms);
				}
				ad->m_depositAmount = src.depositAmount;
				ad->m_initialCaptureBonus = src.initialCaptureBonus;
				ad->m_isActualMoney = src.actualMoney ? TRUE : FALSE;
				ad->m_ra3GiveNoXP = src.ra3GiveNoXP ? TRUE : FALSE;
				ad->m_ra3OnlyWhenGarrisoned = src.ra3OnlyWhenGarrisoned ? TRUE : FALSE;
				ad->m_ra3ActiveWhenRepairing = src.ra3ActiveWhenRepairing ? TRUE : FALSE;
				break;
			}
			case Sage::BinaryModuleSpec::MOD_ATTR_MOD_POOL:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3AttributeModifierPoolModuleData *amp = static_cast<RA3AttributeModifierPoolModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryAttrModPoolSpec *>(ms.ext.get());
				for (const auto &lm : src.levelModifiers)
				{
					RA3AttributeModifierPoolModuleData::LevelThing lt;
					lt.level = lm.first;
					lt.name = lm.second.c_str();
					amp->m_levelModifiers.push_back(lt);
				}
				for (const auto &lu : src.levelUpgrades)
				{
					RA3AttributeModifierPoolModuleData::LevelThing lt;
					lt.level = lu.first;
					lt.name = lu.second.c_str();
					amp->m_levelUpgrades.push_back(lt);
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_WEAPON_STATUSES:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3WeaponStatusesModuleData *ws = static_cast<RA3WeaponStatusesModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryWeaponStatusesSpec *>(ms.ext.get());
				static const char *const kMonitorOptionNames[] = { "MASTER", "KILL_WHEN_RELEASED", "RELEASE_WHEN_MASTER_CHANGES_TARGET", nullptr };
				assignAsciiVec(src.statuses, ws->m_statuses);
				assignAsciiVec(src.initial, ws->m_initial);
				assignAsciiVec(src.rules4Statuses, ws->m_rules4Statuses);
				ws->m_ra3ChargeFrames = src.ra3ChargeFrames;
				ws->m_ra3OverChargeFrames = src.ra3OverChargeFrames;
				ws->m_ra3OverChargePercent = iniQuantizeNum(src.ra3OverChargePercent);
				assignAsciiVec(src.ra3ChargeRequired, ws->m_ra3ChargeRequired);
				assignAsciiVec(src.ra3ChargeForbidden, ws->m_ra3ChargeForbidden);
				ws->m_ra3NotifyRadius = iniQuantizeNum(src.ra3NotifyRadius);
				ws->m_ra3NotifyMax = src.ra3NotifyMax;
				ws->m_ra3NotifySlotType = src.ra3NotifySlotType;
				ws->m_ra3NotifyMobile = src.ra3NotifyMobile ? TRUE : FALSE;
				ws->m_ra3NotifyIgnoreDisabled = src.ra3NotifyIgnoreDisabled ? TRUE : FALSE;
				assignAsciiVec(src.ra3NotifyFriends, ws->m_ra3NotifyFriends);
				if (!src.ra3NotifyFilter.empty())
					ws->m_ra3NotifyFilter.parseString(src.ra3NotifyFilter.c_str());
				if (!src.ra3NotifyAssistModuleId.empty())
					ws->m_ra3NotifyAssistModuleId = src.ra3NotifyAssistModuleId.c_str();
				ws->m_ra3Assist = src.ra3Assist ? TRUE : FALSE;
				assignAsciiVec(src.ra3AssistStatus, ws->m_ra3AssistStatus);
				ws->m_ra3AssistSlotType = src.ra3AssistSlotType;
				ws->m_ra3InvalidTargetsDeath = src.ra3InvalidTargetsDeath ? TRUE : FALSE;
				assignAsciiVec(src.ra3InvalidStatus, ws->m_ra3InvalidStatus);
				ws->m_ra3Monitor = src.ra3Monitor ? TRUE : FALSE;
				if (!src.ra3MonitorOptionNames.empty())
				{
					UnsignedInt opts = 0;
					for (const std::string &on : src.ra3MonitorOptionNames)
					{
						const int idx = indexInList(on.c_str(), kMonitorOptionNames);
						if (idx >= 0)
							opts |= (1u << idx);
					}
					ws->m_ra3MonitorOptions = opts;
				}
				assignAsciiVec(src.ra3MonitorRequired, ws->m_ra3MonitorRequired);
				ws->m_ra3HitReact = src.ra3HitReact ? TRUE : FALSE;
				ws->m_ra3HitLightFrames = src.ra3HitLightFrames;
				ws->m_ra3HitMediumFrames = src.ra3HitMediumFrames;
				ws->m_ra3HitHeavyFrames = src.ra3HitHeavyFrames;
				ws->m_ra3HitLight = iniQuantizeNum(src.ra3HitLight);
				ws->m_ra3HitMedium = iniQuantizeNum(src.ra3HitMedium);
				ws->m_ra3HitHeavy = iniQuantizeNum(src.ra3HitHeavy);
				if (src.hasRA3HitDeaths)
					ws->m_ra3HitDeaths = parseDeathTypeFlagsSpec(src.ra3HitDeathTypesSpec);
				assignAsciiVec(src.ra3HitRequired, ws->m_ra3HitRequired);
				assignAsciiVec(src.ra3HitForbidden, ws->m_ra3HitForbidden);
				ws->m_ra3HitRotate = src.ra3HitRotate ? TRUE : FALSE;
				ws->m_ra3HitIgnoreIdle = src.ra3HitIgnoreIdle ? TRUE : FALSE;
				ws->m_ra3HitGoIdle = src.ra3HitGoIdle ? TRUE : FALSE;
				ws->m_ra3Aim = src.ra3Aim ? TRUE : FALSE;
				ws->m_ra3AimLow = iniQuantizeNum(src.ra3AimLow);
				ws->m_ra3AimHigh = iniQuantizeNum(src.ra3AimHigh);
				ws->m_ra3AimNear = iniQuantizeNum(src.ra3AimNear);
				ws->m_ra3AimFar = iniQuantizeNum(src.ra3AimFar);
				assignAsciiVec(src.ra3Emotions, ws->m_ra3Emotions);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_STANCES:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3StancesBehaviorModuleData *st = static_cast<RA3StancesBehaviorModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryStancesSpec *>(ms.ext.get());
				assignAsciiVec(src.stances, st->m_stances);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_UPGRADE_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindUpgradeFamilyData(*static_cast<const Sage::BinaryUpgradeModuleSpec *>(ms.ext.get()), md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_CREATE_OBJECT_DIE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				CreateObjectDieModuleData *cd = static_cast<CreateObjectDieModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryCreateObjectDieSpec *>(ms.ext.get());
				if (!src.creationListName.empty() && TheObjectCreationListStore)
					cd->m_ocl = TheObjectCreationListStore->findObjectCreationList(src.creationListName.c_str());
				cd->m_transferPreviousHealth = src.transferPreviousHealth ? TRUE : FALSE;
				cd->m_transferSelection = src.transferSelection ? TRUE : FALSE;
				bindDieMuxData(src.dieMux, cd->m_dieMuxData);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_AUTO_HEAL:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				AutoHealBehaviorModuleData *ah = static_cast<AutoHealBehaviorModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryAutoHealSpec *>(ms.ext.get());
				bindUpgradeMuxData(src.mux, ah->m_upgradeMuxData);
				ah->m_initiallyActive = src.startsActive ? TRUE : FALSE;
				ah->m_singleBurst = src.singleBurst ? TRUE : FALSE;
				ah->m_healingAmount = src.healingAmount;
				if (src.hasHealingDelay)
					ah->m_healingDelay = msToFramesDuration(src.healingDelayMs);
				if (src.hasStartHealingDelay)
					ah->m_startHealingDelay = msToFramesDuration(src.startHealingDelayMs);
				ah->m_radius = iniQuantizeNum(src.radius);
				ah->m_affectsWholePlayer = src.affectsWholePlayer ? TRUE : FALSE;
				ah->m_skipSelfForHealing = src.skipSelfForHealing ? TRUE : FALSE;
				ah->m_healOnlyIfNotUnderAttack = src.healOnlyIfNotUnderAttack ? TRUE : FALSE;
				ah->m_healOnlyIfNotInCombat = src.healOnlyIfNotInCombat ? TRUE : FALSE;
				for (const std::string &rs : src.ra3RequiredStatus)
					ah->m_ra3RequiredStatus.push_back(AsciiString(rs.c_str()));
				if (src.hasHealingDelayR4)
					ah->m_ra3HealingDelayR4 = msToFramesDuration(src.healingDelayR4Ms);
				if (src.hasStartHealingDelayR4)
					ah->m_ra3StartHealingDelayR4 = msToFramesDuration(src.startHealingDelayR4Ms);
				if (!src.kindOf.empty())
					bindKindOfMask(src.kindOf, ah->m_kindOf);
				if (!src.forbiddenKindOf.empty())
					bindKindOfMask(src.forbiddenKindOf, ah->m_forbiddenKindOf);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_SPAWN_BEHAVIOR:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				SpawnBehaviorModuleData *sb = static_cast<SpawnBehaviorModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinarySpawnBehaviorSpec *>(ms.ext.get());
				sb->m_spawnNumberData = src.spawnNumber;
				sb->m_spawnReplaceDelayData = (Int)msToFramesDuration(src.spawnReplaceDelayMs);
				sb->m_initialBurst = src.initialBurst;
				sb->m_isOneShotData = src.oneShot ? TRUE : FALSE;
				sb->m_canReclaimOrphans = src.canReclaimOrphans ? TRUE : FALSE;
				sb->m_aggregateHealth = src.aggregateHealth ? TRUE : FALSE;
				sb->m_exitByBudding = src.exitByBudding ? TRUE : FALSE;
				sb->m_spawnedRequireSpawner = src.spawnedRequireSpawner ? TRUE : FALSE;
				sb->m_ra3SpawnInsideBuilding = src.ra3SpawnInsideBuilding ? TRUE : FALSE;
				sb->m_ra3SpawnOnUnpack = src.ra3SpawnOnUnpack ? TRUE : FALSE;
				sb->m_ra3KillOnDisabled = src.ra3KillOnDisabled ? TRUE : FALSE;
				sb->m_ra3KillOnCaptured = src.ra3KillOnCaptured ? TRUE : FALSE;
				sb->m_ra3KillWhenInvalid = src.ra3KillWhenInvalid ? TRUE : FALSE;
				for (const std::string &rs : src.ra3RequiredStatus)
					sb->m_ra3RequiredStatus.push_back(AsciiString(rs.c_str()));
				for (const std::string &fs : src.ra3ForbiddenStatus)
					sb->m_ra3ForbiddenStatus.push_back(AsciiString(fs.c_str()));
				sb->m_ra3SetPurchasePrice = src.ra3SetPurchasePrice ? TRUE : FALSE;
				if (src.hasRA3FadeInTime)
					sb->m_ra3FadeInFrames = msToFramesDuration(src.ra3FadeInTimeMs);
				sb->m_slavesHaveFreeWill = src.slavesHaveFreeWill ? TRUE : FALSE;
				for (const std::string &tn : src.spawnTemplateNames)
					sb->m_spawnTemplateNameData.push_back(AsciiString(tn.c_str()));
				if (src.hasDieMux)
					bindDieMuxData(src.dieMux, sb->m_dieMuxData);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_CHRONO_POWER:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3ChronoSpecialPowerModuleData *cp = static_cast<RA3ChronoSpecialPowerModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryChronoPowerSpec *>(ms.ext.get());
				static const char *const kTelefragNames[] = { "NONE", "HEALTH_SUBTRACTION", "INSTANT_DEATH_TELEPORTER_ONLY", "SWAP", nullptr };
				bindSpecialPowerBaseData(src.base, cp);
				cp->m_mode = src.mode;
				cp->m_linkID = src.linkID;
				cp->m_radius = iniQuantizeNum(src.radius);
				if (!src.filter.empty())
					cp->m_filter.parseString(src.filter.c_str());
				if (src.hasRiftDelay)
					cp->m_riftDelay = msToFramesDuration(src.riftDelayMs);
				if (src.hasRiftDuration)
					cp->m_riftDuration = msToFramesDuration(src.riftDurationMs);
				if (src.hasSwapDelay)
					cp->m_swapDelay = msToFramesDuration(src.swapDelayMs);
				if (!src.oclName.empty() && TheObjectCreationListStore)
					cp->m_ocl = TheObjectCreationListStore->findObjectCreationList(src.oclName.c_str());
				if (!src.telefrag.empty())
				{
					const int tf = indexInList(src.telefrag.c_str(), kTelefragNames);
					if (tf >= 0)
						cp->m_telefrag = tf;
				}
				if (!src.instaKillFilter.empty())
					cp->m_instaKill.parseString(src.instaKillFilter.c_str());
				if (!src.collidesWithFilter.empty())
					cp->m_collidesWith.parseString(src.collidesWithFilter.c_str());
				if (src.hasRA3InitialDelay)
					cp->m_ra3InitialDelay = iniQuantizeNum(src.ra3InitialDelay);
				cp->m_ra3DelayTime = iniQuantizeNum(src.ra3DelayTime);
				cp->m_ra3FadeInTime = iniQuantizeNum(src.ra3FadeInTime);
				cp->m_ra3FadeScale = iniQuantizeNum(src.ra3FadeScale);
				cp->m_ra3GetObjectsAtStore = src.ra3GetObjectsAtStore ? TRUE : FALSE;
				if (!src.ra3TeleportOCL.empty())
					cp->m_ra3TeleportOCL = src.ra3TeleportOCL.c_str();
				if (!src.ra3TargetMarker.empty())
					cp->m_ra3TargetMarker = src.ra3TargetMarker.c_str();
				cp->m_ra3RiftTeleport = src.ra3RiftTeleport ? TRUE : FALSE;
				if (!src.ra3RiftShader.empty())
					cp->m_ra3RiftShader = src.ra3RiftShader.c_str();
				if (!src.ra3InitiateFX.empty() && TheFXListStore)
					cp->m_ra3InitiateFX = TheFXListStore->findFXList(src.ra3InitiateFX.c_str());
				if (!src.ra3TriggerFX.empty() && TheFXListStore)
					cp->m_ra3TriggerFX = TheFXListStore->findFXList(src.ra3TriggerFX.c_str());
				if (!src.ra3TargetFX.empty() && TheFXListStore)
					cp->m_ra3TargetFX = TheFXListStore->findFXList(src.ra3TargetFX.c_str());
				break;
			}
			case Sage::BinaryModuleSpec::MOD_TOGGLE_ABILITY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3ToggleAbilityUpdateModuleData *tg = static_cast<RA3ToggleAbilityUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryToggleAbilitySpec *>(ms.ext.get());
				if (!src.specialPowerTemplate.empty() && TheSpecialPowerStore)
					tg->m_specialPowerTemplate = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerTemplate.c_str()));
				for (const std::string &sl : src.stateLines)
				{
					RA3ToggleAbilityUpdateModuleData::State st;
					bindToggleStateLine(sl, st);
					tg->m_states.push_back(std::move(st));
				}
				if (!src.triggerModifier.empty())
					tg->m_triggerModifier = src.triggerModifier.c_str();
				if (src.hasUnpackTime)
					tg->m_unpackFrames = msToFramesDuration(src.unpackTimeMs);
				if (src.hasPackTime)
					tg->m_packFrames = msToFramesDuration(src.packTimeMs);
				tg->m_reconstitute = src.reconstitute ? TRUE : FALSE;
				tg->m_handOver = src.handOver ? TRUE : FALSE;
				tg->m_forceIdleAfterToggle = src.forceIdleAfterToggle ? TRUE : FALSE;
				if (src.hasRA3ReloadAll)
					tg->m_ra3ReloadAll = src.ra3ReloadAll ? TRUE : FALSE;
				if (src.hasRA3TriggerModFrames)
					tg->m_ra3TriggerModFrames = src.ra3TriggerModFrames;
				for (const std::string &re : src.ra3ReloadEntries)
					tg->m_ra3ReloadEntries.push_back(AsciiString(re.c_str()));
				if (!src.abilityOptionBits.empty())
					bindAbilityOptions(src.abilityOptionBits, tg->m_abilityOptions);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_SPECIAL_ABILITY_UPDATE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3SpecialAbilityUpdateModuleData *sa = static_cast<RA3SpecialAbilityUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinarySpecialAbilityUpdateSpec *>(ms.ext.get());
				static const char *const kSwitchLocomotorNames[] = { "NONE", "FLY", "LAND", nullptr };
				static const struct { const char *name; UnsignedInt bit; } kReplaceOptions[] = {
					{ "CHECK_BUILD_ASSISTANT", RA3SpecialAbilityUpdateModuleData::REPLACE_CHECK_BUILD_ASSISTANT },
					{ "DISABLE_DURING_REPLACE", RA3SpecialAbilityUpdateModuleData::REPLACE_DISABLE_DURING_REPLACE },
					{ "COPY_UPGRADES", RA3SpecialAbilityUpdateModuleData::REPLACE_COPY_UPGRADES },
					{ "DISABLE_NEW_OBJECT_DURING_UNPACK", RA3SpecialAbilityUpdateModuleData::REPLACE_DISABLE_NEW_OBJECT_DURING_UNPACK },
					{ "IGNORE_TERRAIN_RESTRICTIONS", RA3SpecialAbilityUpdateModuleData::REPLACE_IGNORE_TERRAIN_RESTRICTIONS },
					{ "CLEAR_LOCATION", RA3SpecialAbilityUpdateModuleData::REPLACE_CLEAR_LOCATION },
					{ "REPLACE_OVER_ENEMIES", RA3SpecialAbilityUpdateModuleData::REPLACE_OVER_ENEMIES },
					{ "TRANSFER_EXPERIENCE", RA3SpecialAbilityUpdateModuleData::REPLACE_TRANSFER_EXPERIENCE },
				};
				if (!src.specialPowerTemplate.empty() && TheSpecialPowerStore)
					sa->m_specialPowerTemplate = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerTemplate.c_str()));
				if (!src.weaponName.empty() && TheWeaponStore)
					sa->m_weapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
				if (src.hasStartAbilityRange)
					sa->m_startAbilityRange = iniQuantizeNum(src.startAbilityRange);
				if (src.hasUnpackTime)
					sa->m_unpackTime = abilityMsToFrames(src.unpackTimeMs);
				if (src.hasPackTime)
					sa->m_packTime = abilityMsToFrames(src.packTimeMs);
				if (src.hasBusyTime)
					sa->m_busyTime = msToFramesDuration(src.busyTimeMs);
				if (!src.unpackConditions.empty())
					bindModelConditions(src.unpackConditions, sa->m_unpackConditions);
				if (!src.activeConditions.empty())
					bindModelConditions(src.activeConditions, sa->m_activeConditions);
				if (!src.unpackingConditions.empty())
					bindModelConditions(src.unpackingConditions, sa->m_unpackingConditions);
				if (!src.packingConditions.empty())
					bindModelConditions(src.packingConditions, sa->m_packingConditions);
				if (!src.specialWeaponConditions.empty())
					bindModelConditions(src.specialWeaponConditions, sa->m_specialWeaponConditions);
				sa->m_faceTarget = src.faceTarget ? TRUE : FALSE;
				sa->m_weaponSlotId = src.weaponSlotId;
				sa->m_weaponSlotOrdering = src.weaponSlotOrdering;
				if (!src.triggerSound.empty())
					sa->m_triggerSound = src.triggerSound.c_str();
				for (const std::string &ts : src.triggerStatus)
					sa->m_triggerStatus.push_back(AsciiString(ts.c_str()));
				for (const std::string &es : src.exitClearStatus)
					sa->m_exitClearStatus.push_back(AsciiString(es.c_str()));
				sa->m_dominateRadius = iniQuantizeNum(src.dominateRadius);
				if (!src.dominateFilter.empty())
					sa->m_dominateFilter.parseString(src.dominateFilter.c_str());
				if (!src.dominatedFX.empty() && TheFXListStore)
					sa->m_dominatedFX = TheFXListStore->findFXList(src.dominatedFX.c_str());
				for (const std::string &rw : src.replaceWith)
					sa->m_replaceWith.push_back(AsciiString(rw.c_str()));
				if (!src.projectileReplaceOCL.empty() && TheObjectCreationListStore)
					sa->m_projectileReplaceOCL = TheObjectCreationListStore->findObjectCreationList(src.projectileReplaceOCL.c_str());
				if (src.hasReplaceUnpackTime)
					sa->m_replaceUnpackTime = msToFramesDuration(src.replaceUnpackTimeMs);
				if (src.hasRA3ReplaceUnpackFrames)
					sa->m_ra3ReplaceUnpackFrames = src.ra3ReplaceUnpackFrames;
				if (!src.replaceOptions.empty())
				{
					UnsignedInt rbits = 0;
					for (const std::string &ro : src.replaceOptions)
					{
						for (size_t i = 0; i < ARRAY_SIZE(kReplaceOptions); ++i)
							if (_stricmp(ro.c_str(), kReplaceOptions[i].name) == 0)
								rbits |= kReplaceOptions[i].bit;
					}
					sa->m_replaceOptions = rbits;
				}
				for (const std::string &as : src.assemble)
					sa->m_assemble.push_back(AsciiString(as.c_str()));
				if (src.hasAssemblyTime)
					sa->m_assemblyTime = msToFramesDuration(src.assemblyTimeMs);
				if (!src.assemblyCondition.empty())
					sa->m_assemblyCondition = src.assemblyCondition.c_str();
				sa->m_busyDuringAssembly = src.busyDuringAssembly ? TRUE : FALSE;
				if (!src.chainedPower.empty() && TheSpecialPowerStore)
					sa->m_chainedPower = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.chainedPower.c_str()));
				if (!src.switchLocomotors.empty())
				{
					const int sw = indexInList(src.switchLocomotors.c_str(), kSwitchLocomotorNames);
					if (sw >= 0)
						sa->m_switchLocomotors = sw;
				}
				sa->m_landingRange = iniQuantizeNum(src.landingRange);
				sa->m_teleport = src.teleport ? TRUE : FALSE;
				sa->m_teleportMaxDistance = iniQuantizeNum(src.teleportMaxDistance);
				sa->m_teleportHeight = iniQuantizeNum(src.teleportHeight);
				if (!src.sourceWeapon.empty() && TheWeaponStore)
					sa->m_sourceWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.sourceWeapon.c_str()));
				if (!src.destinationWeapon.empty() && TheWeaponStore)
					sa->m_destinationWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.destinationWeapon.c_str()));
				sa->m_reconstitute = src.reconstitute ? TRUE : FALSE;
				sa->m_mustFinish = src.mustFinish ? TRUE : FALSE;
				sa->m_busyDuringUnpack = src.busyDuringUnpack ? TRUE : FALSE;
				sa->m_busyDuringPack = src.busyDuringPack ? TRUE : FALSE;
				if (src.hasBusyTimeR4)
					sa->m_busyTimeR4 = msToFramesDuration(src.busyTimeR4Ms);
				if (src.hasFreezeTime)
					sa->m_freezeTime = msToFramesDuration(src.freezeTimeMs);
				for (const std::string &ts : src.triggerStatusR4)
					sa->m_triggerStatusR4.push_back(AsciiString(ts.c_str()));
				for (const std::string &es : src.exitClearStatusR4)
					sa->m_exitClearStatusR4.push_back(AsciiString(es.c_str()));
				if (!src.abilityOptionBits.empty())
					bindAbilityOptions(src.abilityOptionBits, sa->m_abilityOptions);
				if (src.hasParalyzeAbortTime)
					sa->m_paralyzeAbortTime = msToFramesDuration(src.paralyzeAbortTimeMs);
				if (src.hasClearTriggerDistance)
					sa->m_clearTriggerDistance = iniQuantizeNum(src.clearTriggerDistance);
				if (src.hasBeamDuration)
					sa->m_beamDuration = msToFramesDuration(src.beamDurationMs);
				sa->m_beamSweepDistance = iniQuantizeNum(src.beamSweepDistance);
				if (src.hasBeamDamageInterval)
					sa->m_beamDamageInterval = msToFramesDuration(src.beamDamageIntervalMs);
				sa->m_beamOptions = src.beamOptions;
				for (int lid : src.beamLaserIds)
					sa->m_beamLaserIds.push_back(lid);
				sa->m_beamDissipateOnDead = src.beamDissipateOnDead ? TRUE : FALSE;
				if (src.hasMinimumUnpackTime)
					sa->m_minimumUnpackTime = msToFramesDuration(src.minimumUnpackTimeMs);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_SPECIAL_POWER_MODULE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				SpecialPowerModuleData *sp = static_cast<SpecialPowerModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinarySpecialPowerModuleSpec *>(ms.ext.get());
				bindSpecialPowerBaseData(src.base, sp);
				if (src.isOCLPower)
				{
					OCLSpecialPowerModuleData *oclSp = static_cast<OCLSpecialPowerModuleData *>(md);
					static const char *const kOCLCreateLocNames[] = {
						"CREATE_AT_EDGE_NEAR_SOURCE", "CREATE_AT_EDGE_NEAR_TARGET", "CREATE_AT_LOCATION",
						"USE_OWNER_OBJECT", "CREATE_ABOVE_LOCATION", "CREATE_AT_EDGE_FARTHEST_FROM_TARGET",
						"RA3_CREATE_AT_EDGE_ALONG_PATH_LINE", nullptr
					};
					for (const auto &uo : src.upgradeOCLs)
					{
						OCLSpecialPowerModuleData::Upgrades u;
						u.m_science = INI::scanScience(uo.first.c_str());
						u.m_ocl = TheObjectCreationListStore ? TheObjectCreationListStore->findObjectCreationList(uo.second.c_str()) : nullptr;
						oclSp->m_upgradeOCL.push_back(u);
					}
					if (!src.defaultOCL.empty() && TheObjectCreationListStore)
						oclSp->m_defaultOCL = TheObjectCreationListStore->findObjectCreationList(src.defaultOCL.c_str());
					if (!src.createLocation.empty())
					{
						const int locIdx = indexInList(src.createLocation.c_str(), kOCLCreateLocNames);
						if (locIdx >= 0 && locIdx < OCL_CREATE_LOC_COUNT)
							oclSp->m_createLoc = (OCLCreateLocType)locIdx;
					}
					if (!src.referenceObject.empty())
						oclSp->m_referenceThingName = src.referenceObject.c_str();
					oclSp->m_isOCLAdjustPositionToPassable = src.adjustPositionToPassable ? TRUE : FALSE;
					if (!src.ra3DestinationOCL.empty() && TheObjectCreationListStore)
						oclSp->m_ra3DestinationOCL = TheObjectCreationListStore->findObjectCreationList(src.ra3DestinationOCL.c_str());
					if (src.hasRA3CreateLocationOffset) oclSp->m_ra3CreateOffset = SageBinaryBinder::iniQuantizeNum(src.ra3CreateLocationOffset);
					if (!src.ra3NearestSecondary.empty()) oclSp->m_ra3NearestSecondary.parseString(src.ra3NearestSecondary.c_str());
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_CONTAIN_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindContainFamilyData(*static_cast<const Sage::BinaryContainFamilySpec *>(ms.ext.get()), md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_SLOWDEATH_AND_STRUCT_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindSlowDeathAndStructData(*static_cast<const Sage::BinarySlowDeathAndStructSpec *>(ms.ext.get()), md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_PART5_AND_CRATE_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindPart5AndCrateData(*static_cast<const Sage::BinaryPart5AndCrateSpec *>(ms.ext.get()), md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_RA3_POWER_DRONE_INTEL_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindRA3PowerDroneIntelData(*static_cast<const Sage::BinaryRA3PowerDroneIntelSpec *>(ms.ext.get()), md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_RA3_COMBAT_ABILITY_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindRA3CombatAbilityData(*static_cast<const Sage::BinaryRA3CombatAbilitySpec *>(ms.ext.get()), md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_CC3_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindCC3FamilyData(*static_cast<const Sage::BinaryCC3ModuleSpec *>(ms.ext.get()), md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_INI_SNIPPET:
			default:
			{
				if (getenv("GGC_SAGE_ASSERT_NO_SNIPPET") && getenv("GGC_SAGE_ASSERT_NO_SNIPPET")[0] == '1')
				{
					fprintf(stderr, "[SNIPPET_FALLBACK] obj=%s cls=%s tag=%s\n%s\n",
						item.name.c_str(), ms.className.c_str(), ms.moduleTag.c_str(), ms.iniSnippet.c_str());
					throw INI_INVALID_DATA;
				}
				INI ini;
				AsciiString dbgName;
				dbgName.format("SageMod:%s:%s", item.name.c_str(), ms.moduleTag.c_str());
				md = ini.loadModuleDataFromSnippet(dbgName, ms.iniSnippet.c_str(), ms.iniSnippet.size(), cls, ms.moduleType, tag);
				break;
			}
			}

			if (!md)
				throw INI_INVALID_DATA;
			attachModuleToTemplate(tt, targetMI,
				tt->m_behaviorModuleInfo, tt->m_drawModuleInfo, tt->m_clientUpdateModuleInfo,
				isBody, modType, cls, tag, md);

			if ((int)(mIdx + 1) == item.bindLocomotorsAfterModuleIndex && !item.locomotorSets.empty())
				bindLocomotorSetsToTemplate(tt, item.locomotorSets);
		}

		// 9. UnitSpecificFX, Freefall, Geometry, RA3Eva
		if (!item.perUnitFX.empty())
		{
			tt->m_perUnitFX.clear();
			for (const auto &fxPair : item.perUnitFX)
			{
				const FXList *fxl = TheFXListStore ? TheFXListStore->findFXList(fxPair.second.c_str()) : nullptr;
				tt->m_perUnitFX.insert(std::make_pair(AsciiString(fxPair.first.c_str()), fxl));
			}
		}
		if (item.freefall.has)
		{
			ThingTemplate::RA3Freefall f;
			f.has = TRUE;
			f.initialVelocity = iniQuantizeNum(item.freefall.initialVelocity);
			f.acceleration = iniQuantizeNum(item.freefall.acceleration);
			f.terminalVelocity = iniQuantizeNum(item.freefall.terminalVelocity);
			for (const std::string &cn : item.freefall.conditions)
			{
				const Int bit = ModelConditionFlags::getSingleBitFromName(cn.c_str());
				if (bit >= 0)
					f.conditions.push_back(bit);
			}
			tt->m_ra3Freefall = f;
		}
		if (item.hasGeometry)
		{
			if (item.isProjectileRawSphere)
			{
				tt->m_geometryInfo.setRawFromSage(GEOMETRY_SPHERE, item.geometryIsSmall ? TRUE : FALSE,
					1.0f, iniQuantizeNum(item.geometryMajorRadius), 1.0f, nullptr);
			}
			else
			{
				std::vector<GeometryInfo::RA3Shape> shapes;
				shapes.reserve(item.ra3Shapes.size());
				for (const Sage::BinaryGeometryShapeSpec &gs : item.ra3Shapes)
				{
					GeometryInfo::RA3Shape s;
					s.type = mapGeometryType(gs.type);
					s.height = iniQuantizeNum(gs.height);
					s.majorRadius = iniQuantizeNum(gs.majorRadius);
					s.minorRadius = iniQuantizeNum(gs.minorRadius);
					s.x = iniQuantizeNum(gs.x);
					s.y = iniQuantizeNum(gs.y);
					s.z = iniQuantizeNum(gs.z);
					s.nameKey = (!gs.name.empty() && TheNameKeyGenerator) ? (Int)TheNameKeyGenerator->nameToKey(gs.name.c_str()) : 0;
					shapes.push_back(s);
				}
				tt->m_geometryInfo.setRawFromSage(mapGeometryType(item.geometryType), item.geometryIsSmall ? TRUE : FALSE,
					iniQuantizeNum(item.geometryHeight), iniQuantizeNum(item.geometryMajorRadius), iniQuantizeNum(item.geometryMinorRadius),
					shapes.empty() ? nullptr : &shapes);
			}
		}
		for (const Sage::BinaryObjectItem::ContactPt &cp : item.ra3ContactPoints)
		{
			Coord3D pt;
			pt.x = iniQuantizeNum(cp.x);
			pt.y = iniQuantizeNum(cp.y);
			pt.z = iniQuantizeNum(cp.z);
			tt->m_ra3ContactPoints.push_back(pt);
		}
		if (item.hasRA3HealthBoxHeight)
			tt->m_ra3HealthBoxHeight = iniQuantizeNum(item.ra3HealthBoxHeight);
		if (item.hasRA3HealthBoxOffset)
			tt->m_ra3HealthBoxOffset = iniQuantizeNum(item.ra3HealthBoxOffset);
		for (const auto &ev : item.ra3Eva)
			tt->m_ra3Eva.push_back(std::make_pair(AsciiString(ev.first.c_str()), AsciiString(ev.second.c_str())));

		tt->validate();
	}
}
