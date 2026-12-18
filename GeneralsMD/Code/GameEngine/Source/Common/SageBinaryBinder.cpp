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
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/FXList.h"
#include "GameLogic/Armor.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"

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
	const char *dump1 = getenv("GGC_RA3_INI_DUMP");
	if (dump1 && *dump1)
		return FALSE;
	const char *dump2 = getenv("RA3_DUMP_INI");
	if (dump2 && *dump2)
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
