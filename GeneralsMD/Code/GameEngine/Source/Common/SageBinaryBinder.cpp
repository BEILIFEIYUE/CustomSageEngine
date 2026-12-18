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
#include "GameClient/FXList.h"
#include "GameClient/GameText.h"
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
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/CC3ShieldBody.h"
#include "GameLogic/Module/DumbProjectileBehavior.h"
#include "GameLogic/Module/FXListDie.h"
#include "GameLogic/Module/FireWeaponWhenDeadBehavior.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3FireWeaponCollide.h"
#include "GameLogic/Module/RA3Upgrades.h"
#include "GameLogic/Module/StealthUpdate.h"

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

void bindDieMuxData(const Sage::BinaryDieMuxSpec &src, DieMuxData &dst)
{
	if (!src.deathTypesSpec.empty())
	{
		DeathTypeFlags flags = DEATH_TYPE_FLAGS_ALL;
		size_t p = 0;
		while (p < src.deathTypesSpec.size())
		{
			while (p < src.deathTypesSpec.size() && src.deathTypesSpec[p] == ' ')
				++p;
			size_t e = p;
			while (e < src.deathTypesSpec.size() && src.deathTypesSpec[e] != ' ')
				++e;
			if (e > p)
			{
				const std::string tok = src.deathTypesSpec.substr(p, e - p);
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
		dst.m_deathTypes = flags;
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
				pb->m_mass = iniQuantizeNum(ms.physics.mass);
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
				lt->m_ra3DeathNone = ms.lifetime.ra3DeathNone ? TRUE : FALSE;
				break;
			}
			case Sage::BinaryModuleSpec::MOD_FIRE_WEAPON_COLLIDE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				RA3FireWeaponCollideModuleData *fwc = static_cast<RA3FireWeaponCollideModuleData *>(md);
				fwc->m_weapon = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(AsciiString(ms.fireWeaponCollide.weaponName.c_str())) : nullptr;
				fwc->m_where = ms.fireWeaponCollide.where;
				fwc->m_fireOnce = ms.fireWeaponCollide.fireOnce ? TRUE : FALSE;
				fwc->m_destroySelf = ms.fireWeaponCollide.destroySelf ? TRUE : FALSE;
				fwc->m_notProducer = ms.fireWeaponCollide.notProducer ? TRUE : FALSE;
				assignAsciiVec(ms.fireWeaponCollide.requiredStatus, fwc->m_requiredStatus);
				assignAsciiVec(ms.fireWeaponCollide.forbiddenStatus, fwc->m_forbiddenStatus);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_FIRE_WEAPON_WHEN_DEAD:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				FireWeaponWhenDeadBehaviorModuleData *fwwd = static_cast<FireWeaponWhenDeadBehaviorModuleData *>(md);
				fwwd->m_deathWeapon = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(AsciiString(ms.fireWeaponWhenDead.deathWeaponName.c_str())) : nullptr;
				fwwd->m_initiallyActive = ms.fireWeaponWhenDead.startsActive ? TRUE : FALSE;
				bindDieMuxData(ms.fireWeaponWhenDead.dieMux, fwwd->m_dieMuxData);
				fwwd->m_ra3AtDestination = ms.fireWeaponWhenDead.ra3AtDestination ? TRUE : FALSE;
				fwwd->m_ra3KillerIsSource = ms.fireWeaponWhenDead.ra3KillerIsSource ? TRUE : FALSE;
				for (const std::string &kn : ms.fireWeaponWhenDead.ra3FocusFireKindOf)
				{
					const Int bit = KindOfMaskType::getSingleBitFromName(kn.c_str());
					if (bit >= 0)
						fwwd->m_ra3FocusFireKindOf.set((KindOfType)bit);
				}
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
				break;
			}
			case Sage::BinaryModuleSpec::MOD_INI_SNIPPET:
			default:
			{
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
		for (const auto &ev : item.ra3Eva)
			tt->m_ra3Eva.push_back(std::make_pair(AsciiString(ev.first.c_str()), AsciiString(ev.second.c_str())));

		tt->validate();
	}
}
