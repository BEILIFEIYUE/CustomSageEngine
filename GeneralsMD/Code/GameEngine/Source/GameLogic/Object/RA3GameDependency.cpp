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
// RA3GameDependency.cpp -- Unified 1:1 Red Alert 3 / Uprising
// GameDependencyType evaluator (0x6D7966DE, retail IDA 0x004E2C10).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3GameDependency.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3UpgradeTemplate.h"

#include "Common/DisabledTypes.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3GlobalSettings1C.h"
#include "GameLogic/GameLogic.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/SageXmlView.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3TechUpgradeReceiver.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <cstring>

namespace
{

std::map<NameKeyType, RA3GameDependency> s_templateDependencies;

Bool testBitInWords(const std::vector<uint32_t> &words, int bit)
{
	return bit >= 0 && (size_t)(bit / 32) < words.size() && ((words[bit / 32] >> (bit % 32)) & 1u) != 0;
}

const char *mapSageModelConditionToEngine(const char *sageName)
{
	if (!sageName)
		return nullptr;
	if (strcmp(sageName, "STRUCTURE_UNPACKING") == 0)
		return "UNPACKING";
	return sageName;
}

/// CSE_RA3_DEP_FILTER_SCAN_OLD=1: anything of the player's the filter takes, but nothing without power
Bool filterScanOn()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_DEP_FILTER_SCAN_OLD"));
}

/// (547260) by name; without it
const RA3UpgradeTemplate *upgradeOf(const AsciiString &name)
{
	return TheRA3UpgradeCenter != nullptr ? TheRA3UpgradeCenter->findUpgrade(name) : nullptr;
}

Bool playerHas(const Player *player, const RA3UpgradeTemplate *upgrade)
{
	return player != nullptr && RA3Player::of(player)->hasRA3UpgradeComplete(upgrade);		// (84A2D0)
}

Bool objectHas(const Object *obj, const RA3UpgradeTemplate *upgrade)
{
	return obj != nullptr && RA3ObjectExtension::hasUpgrade(obj, upgrade);					// (75D460)
}

/// one of a player's objects the filter takes
struct FilterScan
{
	const RA3ObjectFilter &filter;
	Bool found;
	Bool whateverThePower;

	/// (83B890, 6FC510, E1) a building of his (852550: no mine, no TIBERIUM, no wall), alive, not without power (unless that is not asked); one being built too
	static void building(Object *obj, void *data)
	{
		FilterScan &scan = *static_cast<FilterScan *>(data);
		if (scan.found || !obj->isKindOf(KINDOF_STRUCTURE) || (!scan.whateverThePower && obj->isDisabledByType(DISABLED_UNDERPOWERED)) || !there(obj))
			return;
		static const Int s_mine = RA3GameObjectTemplate::kindOfBit("MINE"), s_tiberium = RA3GameObjectTemplate::kindOfBit("TIBERIUM"),
			s_segment = RA3GameObjectTemplate::kindOfBit("WALL_SEGMENT"), s_hub = RA3GameObjectTemplate::kindOfBit("WALL_HUB");
		const RA3GameObjectTemplate &kinds = RA3GameObjectTemplate::of(obj->getTemplate());
		if (!kinds.hasKindOfBit(s_mine) && !kinds.hasKindOfBit(s_tiberium) && !kinds.hasKindOfBit(s_segment) && !kinds.hasKindOfBit(s_hub))
			scan.found = scan.filter.matches(obj, nullptr, TRUE);
	}

	/// (845090, E1) one of his UNITS (the registered set 13), alive; no projectile, none of KindOf IGNORE_FOR_VICTORY
	void unit(const Object *obj)
	{
		static const Int s_projectile = RA3GameObjectTemplate::kindOfBit("PROJECTILE"), s_ignored = RA3GameObjectTemplate::kindOfBit("IGNORE_FOR_VICTORY");
		if (obj == nullptr || !there(obj))
			return;
		const RA3GameObjectTemplate &kinds = RA3GameObjectTemplate::of(obj->getTemplate());
		if (!kinds.hasKindOfBit(s_projectile) && !kinds.hasKindOfBit(s_ignored))
			found = filter.matches(obj, nullptr, TRUE);
	}

	static Bool there(const Object *obj)
	{
		return !obj->isEffectivelyDead() && !obj->isDestroyed();
	}

	Bool among(const Player *player)
	{
		enum { UNITS = 13 };
		player->iterateObjects(building, this);
		for (ObjectID id : RA3GlobalSettings1C::playerObjectSet(player->getPlayerIndex(), UNITS))
			if (!found)
				unit(TheGameLogic->findObjectByID(id));
		return found;
	}
};

} // namespace

//-------------------------------------------------------------------------------------------------
RA3GameDependency::RA3GameDependency()
	: m_hasForbiddenModelConditions(FALSE),
	  m_hasRequiredModelConditionsAny(FALSE),
	  m_impossibleRequiredModelCondition(FALSE),
	  m_hasObjectFilter(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
void RA3GameDependency::clear()
{
	m_requiredObjects.clear();
	m_neededUpgrades.clear();
	m_forbiddenUpgrades.clear();
	m_forbiddenModelConditions.clear();
	m_requiredModelConditionsAny.clear();
	m_hasForbiddenModelConditions = FALSE;
	m_forbidsUnpacking = FALSE;
	m_hasRequiredModelConditionsAny = FALSE;
	m_impossibleRequiredModelCondition = FALSE;
	m_requiredObjectStatusAny.clear();
	m_hasObjectFilter = FALSE;
	m_objectFilter.clear();
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameDependency::isEmpty() const
{
	return m_requiredObjects.empty() &&
	       m_neededUpgrades.empty() &&
	       m_forbiddenUpgrades.empty() &&
	       !m_hasForbiddenModelConditions &&
	       !m_hasRequiredModelConditionsAny &&
	       !m_impossibleRequiredModelCondition &&
	       m_requiredObjectStatusAny.empty() &&
	       !m_hasObjectFilter;
}

//-------------------------------------------------------------------------------------------------
void RA3GameDependency::addForbiddenModelConditionName(const char *mcName)
{
	if (!mcName || !*mcName)
		return;
	if (strcmp(mcName, "STRUCTURE_UNPACKING") == 0)		// (which of ours it is: evaluateConditions)
	{
		m_forbidsUnpacking = TRUE;
		m_hasForbiddenModelConditions = TRUE;
		return;
	}
	const Int bit = ModelConditionFlags::getSingleBitFromName(mcName);
	if (bit >= 0)
	{
		m_forbiddenModelConditions.set((ModelConditionFlagType)bit);
		m_hasForbiddenModelConditions = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GameDependency::addRequiredModelConditionAnyName(const char *mcName)
{
	if (!mcName || !*mcName)
		return;
	m_hasRequiredModelConditionsAny = TRUE;
	const char *mapped = mapSageModelConditionToEngine(mcName);
	const Int bit = ModelConditionFlags::getSingleBitFromName(mapped);
	if (bit >= 0)
		m_requiredModelConditionsAny.set((ModelConditionFlagType)bit);
	else if (!m_requiredModelConditionsAny.any())
		m_impossibleRequiredModelCondition = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3GameDependency::addRequiredObjectStatusAnyName(const char *stName)
{
	if (stName && *stName)
		m_requiredObjectStatusAny.push_back(AsciiString(stName));
}

//-------------------------------------------------------------------------------------------------
void RA3GameDependency::setObjectFilterFromString(const char *filterSpec)
{
	if (!filterSpec || !*filterSpec)
		return;
	m_objectFilter.clear();
	m_objectFilter.parseString(filterSpec);
	m_hasObjectFilter = m_objectFilter.isSet();
}

//-------------------------------------------------------------------------------------------------
void RA3GameDependency::setObjectFilter(const RA3ObjectFilter &filter)
{
	m_objectFilter = filter;
	m_hasObjectFilter = m_objectFilter.isSet();
}

//-------------------------------------------------------------------------------------------------
void RA3GameDependency::initFromTokenObject(const Sage::TokenObject &dep, Sage::Game game, const AssetFinder &find)
{
	clear();
	if (!dep.valid())
		return;

	Sage::ScopedGame sg(game);
	const std::string prefix = Sage::definitionPrefix();
	SageAssetManager *mgr = SageAssetManager::forGame(game);
	auto findAsset = [&](const char *type, uint32_t id) -> const Sage::Asset *
	{
		if (!id)
			return nullptr;
		if (find)
			if (const Sage::Asset *a = find(type, id))
				return a;
		if (mgr)
			if (const Sage::Asset *a = mgr->find(Sage::hash(type), id))
				return a;
		return SageAssetManager::findAny(Sage::hash(type), id);
	};

	// RequiredObject[]
	for (uint32_t off : dep.valueList("RequiredObject"))
	{
		const uint32_t id = dep.u32At(off);
		if (const Sage::Asset *go = findAsset("GameObject", id))
			m_requiredObjects.push_back(AsciiString(Sage::objectName(go->instanceName()).c_str()));
	}

	// ForbiddenUpgrade[]
	for (uint32_t off : dep.valueList("ForbiddenUpgrade"))
	{
		const uint32_t id = dep.u32At(off);
		if (const Sage::Asset *u = findAsset("UpgradeTemplate", id))
			m_forbiddenUpgrades.push_back(AsciiString((prefix + u->instanceName()).c_str()));
	}

	// NeededUpgrade[]
	for (uint32_t off : dep.valueList("NeededUpgrade"))
	{
		const uint32_t id = dep.u32At(off);
		if (const Sage::Asset *u = findAsset("UpgradeTemplate", id))
			m_neededUpgrades.push_back(AsciiString((prefix + u->instanceName()).c_str()));
	}

	// ForbiddenModelConditions
	const std::vector<uint32_t> forbidMc = dep.getFlags("ForbiddenModelConditions", Sage::ModelConditionWords);
	if (!forbidMc.empty())
	{
		for (const Sage::EnumName *e = Sage::ModelConditionNames; e && e->name; ++e)
			if (testBitInWords(forbidMc, e->value))
				addForbiddenModelConditionName(e->name);
	}

	// RequiredModelConditionsAny
	const std::vector<uint32_t> reqMc = dep.getFlags("RequiredModelConditionsAny", Sage::ModelConditionWords);
	if (!reqMc.empty())
	{
		bool anyBit = false;
		for (size_t w = 0; w < reqMc.size(); ++w)
			if (reqMc[w] != 0)
				anyBit = true;
		if (anyBit)
		{
			m_hasRequiredModelConditionsAny = TRUE;
			for (const Sage::EnumName *e = Sage::ModelConditionNames; e && e->name; ++e)
				if (testBitInWords(reqMc, e->value))
					addRequiredModelConditionAnyName(e->name);
			if (m_requiredModelConditionsAny.any())
				m_impossibleRequiredModelCondition = FALSE;
			else
				m_impossibleRequiredModelCondition = TRUE;
		}
	}

	// RequiredObjectStatusAny
	const std::vector<uint32_t> reqSt = dep.getFlags("RequiredObjectStatusAny", Sage::ObjectStatusWords);
	if (!reqSt.empty())
	{
		for (const Sage::EnumName *e = Sage::ObjectStatusNames; e && e->name; ++e)
			if (testBitInWords(reqSt, e->value))
				addRequiredObjectStatusAnyName(e->name);
	}

	// ObjectFilter (0x004DB800: active when Rule is ALL/ANY or Include/IncludeThing is non-empty)
	const Sage::TokenObject filterTok = dep.object("ObjectFilter");
	if (filterTok.valid())
	{
		const int rule = filterTok.has("Rule") ? filterTok.getInt("Rule", 3) : 3;
		const std::vector<uint32_t> incKinds = filterTok.getFlags("Include", Sage::KindOfWords);
		bool hasIncKind = false;
		for (size_t w = 0; w < incKinds.size(); ++w)
			if (incKinds[w] != 0)
				hasIncKind = true;
		const bool hasIncThing = !filterTok.ids("IncludeThing").empty();
		if (rule == 1 /*ALL*/ || rule == 2 /*ANY*/ || hasIncKind || hasIncThing)
		{
			m_objectFilter.initFromTokenObject(filterTok, game);
			m_hasObjectFilter = m_objectFilter.isSet();
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameDependency::ra3DepFullOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DEP_FORBIDMC_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameDependency::ra3DepObjFilterOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DEP_OBJFILTER_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** (4D7CC0, E1) one of ForbiddenUpgrade is there: a player's with him, an object's with it */
Bool RA3GameDependency::hasForbiddenUpgrade(const Player *player, const Object *obj, Int levels) const
{
	for (const AsciiString &name : m_forbiddenUpgrades)
		if (const RA3UpgradeTemplate *upgrade = upgradeOf(name))
		{
			const Bool his = upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER;
			if ((levels & (his ? OF_PLAYER : OF_OBJECT)) != 0 && (his ? playerHas(player, upgrade) : objectHas(obj, upgrade)))
				return TRUE;
		}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (4D7C00, E1) each of NeededUpgrade in turn: not there; or an object's that a tech building gave which is out of work (741E70) */
Int RA3GameDependency::neededUpgradeCode(const Player *player, const Object *obj, Int levels) const
{
	if (TheRA3UpgradeCenter == nullptr)
		return DEP_OK;
	for (const AsciiString &name : m_neededUpgrades)
	{
		const RA3UpgradeTemplate *upgrade = upgradeOf(name);
		if (upgrade == nullptr)
		{
			if ((levels & OF_PLAYER) == 0)
				continue;		// (told with the player's)
			return DEP_MISSING_NEEDED_UPGRADE;
		}
		const Bool his = upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER;
		if ((levels & (his ? OF_PLAYER : OF_OBJECT)) == 0)
			continue;
		if (his ? !playerHas(player, upgrade) : !objectHas(obj, upgrade))
			return DEP_MISSING_NEEDED_UPGRADE;
		if (!his && RA3TechUpgradeReceiver::ra3SourceBrokenFor(obj, upgrade))
			return DEP_TECH_SOURCE_BROKEN;
	}
	return DEP_OK;
}

//-------------------------------------------------------------------------------------------------
Int RA3GameDependency::evaluateNeededUpgrades(const Player *player, const Object *contextObj) const
{
	return neededUpgradeCode(player, contextObj, OF_PLAYER | OF_OBJECT);
}

//-------------------------------------------------------------------------------------------------
/** (4D7D70, 83B740, E1) he has a building of each RequiredObject, or one equivalent to it */
Bool RA3GameDependency::hasRequiredObjects(const Player *player, Bool whateverThePower) const
{
	if (m_requiredObjects.empty())
		return TRUE;
	if (player == nullptr)
		return FALSE;
	for (const AsciiString &name : m_requiredObjects)
	{
		const ThingTemplate *what = TheThingFactory->findTemplate(name, FALSE);
		Int count = 0;
		if (what != nullptr)
			RA3Player::of(player)->ra3DepCountObjects(1, &what, &count, FALSE, !TheGlobalData->m_ra3Only, whateverThePower);
		if (count == 0)
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (4DB800, E1) he has a building or a unit ObjectFilter takes; with Relationship ALLIES an ally's will do */
Bool RA3GameDependency::evaluateObjectFilter(const Player *player, Bool whateverThePower) const
{
	if (!m_hasObjectFilter)
		return TRUE;
	if (player == nullptr)
		return FALSE;
	if (!filterScanOn())
		return evaluateObjectFilterOld(player);
	FilterScan scan = { m_objectFilter, FALSE, whateverThePower };
	if (scan.among(player))
		return TRUE;
	enum { WITH_ALLIES = 1 };
	for (Int i = 0; (m_objectFilter.getRA3Relationships() & WITH_ALLIES) != 0 && i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *ally = ThePlayerList->getNthPlayer(i);
		if (ally != nullptr && ally != player && player->getRelationship(ally->getDefaultTeam()) == ALLIES && scan.among(ally))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (4D7E00, 4D7E80, E1) the object shows none of ForbiddenModelConditions; one of RequiredModelConditionsAny, when there are any; and has one of
	* RequiredObjectStatusAny, when there are any */
Bool RA3GameDependency::evaluateConditions(const Object *obj) const
{
	const Drawable *draw = obj != nullptr ? obj->getDrawable() : nullptr;
	if (m_hasForbiddenModelConditions && draw != nullptr && draw->getModelConditionFlags().anyIntersectionWith(m_forbiddenModelConditions))
		return FALSE;
	// (758F70, 775270, E1: a building that unpacks shows STRUCTURE_UNPACKING, and nothing else.) CSE_RA3_DEP_UNPACKING_OLD=1: UNPACKING is looked for,
	// which it never shows
	if (m_forbidsUnpacking && draw != nullptr && draw->getModelConditionFlags().test(RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_DEP_UNPACKING_OLD"))
		? MODELCONDITION_STRUCTURE_UNPACKING : MODELCONDITION_UNPACKING))
		return FALSE;
	if (m_impossibleRequiredModelCondition)		// (only such that our engine does not know)
		return FALSE;
	if (m_hasRequiredModelConditionsAny && (draw == nullptr || !draw->getModelConditionFlags().anyIntersectionWith(m_requiredModelConditionsAny)))
		return FALSE;
	if (m_requiredObjectStatusAny.empty())
		return TRUE;
	for (const AsciiString &status : m_requiredObjectStatusAny)
		if (obj != nullptr && RA3WeaponStatuses::isOn(obj, status.str()))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (4E2C10, 4DEA60, E1) in the original's order: what is forbidden, what is needed, whom the filter takes, which objects, how the object looks */
Int RA3GameDependency::evaluate(const Object *contextObj, const Player *explicitPlayer, Bool whateverThePower) const
{
	const Player *player = explicitPlayer ? explicitPlayer : (contextObj ? contextObj->getControllingPlayer() : nullptr);
	const Bool all = ra3DepFullOn();
	if (all && hasForbiddenUpgrade(player, contextObj, OF_PLAYER | OF_OBJECT))
		return DEP_FORBIDDEN_UPGRADE;
	const Int needed = evaluateNeededUpgrades(player, contextObj);
	if (needed != DEP_OK)
		return needed;
	if (!evaluateObjectFilter(player, whateverThePower))
		return DEP_OBJECT_FILTER_FAILED;
	if (!hasRequiredObjects(player, whateverThePower))
		return DEP_MISSING_REQUIRED_OBJECT;
	return !all || evaluateConditions(contextObj) ? DEP_OK : DEP_CONDITIONS_FAILED;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine: what of it is asked of the player alone (the object that would do it is not known yet)
Bool RA3GameDependency::evaluateForPlayer(const Player *player) const
{
	return isEmpty() || (player != nullptr && !(ra3DepFullOn() && hasForbiddenUpgrade(player, nullptr, OF_PLAYER)) &&
		neededUpgradeCode(player, nullptr, OF_PLAYER) == DEP_OK && evaluateObjectFilter(player) && hasRequiredObjects(player));
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine: ... and of the object alone
Bool RA3GameDependency::evaluateForProducer(const Object *producer) const
{
	if (neededUpgradeCode(nullptr, producer, OF_OBJECT) != DEP_OK)
		return FALSE;
	return !ra3DepFullOn() || (!hasForbiddenUpgrade(nullptr, producer, OF_OBJECT) && evaluateConditions(producer));
}

//-------------------------------------------------------------------------------------------------
// before CSE_RA3_DEP_FILTER_SCAN_OLD
//-------------------------------------------------------------------------------------------------
namespace
{
struct DepFilterScanCtx
{
	const RA3ObjectFilter *filter;
	Int mineKindBit;
	Bool found;

	static void visit(Object *obj, void *userData)
	{
		DepFilterScanCtx *ctx = static_cast<DepFilterScanCtx *>(userData);
		if (ctx->found || !obj || obj->isEffectivelyDead() || obj->getStatusBits().test(OBJECT_STATUS_DESTROYED))
			return;
		const ThingTemplate *ot = obj->getTemplate();
		if (ot && RA3GameObjectTemplate::of(ot).hasKindOf() ? (ctx->mineKindBit >= 0 && RA3GameObjectTemplate::of(ot).hasKindOfBit(ctx->mineKindBit)) : obj->isKindOf(KINDOF_MINE))
			return;
		if (obj->isDisabledByType(DISABLED_UNDERPOWERED))
			return;
		if (ctx->filter->matches(obj, nullptr, TRUE))
			ctx->found = TRUE;
	}
};
} // namespace

Bool RA3GameDependency::evaluateObjectFilterOld(const Player *player) const
{
	if (!m_hasObjectFilter)
		return TRUE;
	if (!player)
		return FALSE;

	DepFilterScanCtx ctx = { &m_objectFilter, RA3GameObjectTemplate::kindOfBit("MINE"), FALSE };
	player->iterateObjects(DepFilterScanCtx::visit, &ctx);
	if (ctx.found || !ra3DepObjFilterOn())
		return ctx.found;

	if ((m_objectFilter.getRA3Relationships() & 1u) != 0 && ThePlayerList != nullptr)
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount() && !ctx.found; ++i)
		{
			Player *ally = ThePlayerList->getNthPlayer(i);
			if (ally && ally != player && player->getRelationship(ally->getDefaultTeam()) == ALLIES)
				ally->iterateObjects(DepFilterScanCtx::visit, &ctx);
		}
	}
	return ctx.found;
}

//-------------------------------------------------------------------------------------------------
void RA3GameDependency::registerForTemplate(NameKeyType templateKey, const RA3GameDependency &dep)
{
	if (templateKey == NAMEKEY_INVALID)
		return;
	if (dep.isEmpty())
		s_templateDependencies.erase(templateKey);
	else
		s_templateDependencies[templateKey] = dep;
}

//-------------------------------------------------------------------------------------------------
void RA3GameDependency::clearForTemplate(NameKeyType templateKey)
{
	if (templateKey != NAMEKEY_INVALID)
		s_templateDependencies.erase(templateKey);
}

//-------------------------------------------------------------------------------------------------
void RA3GameDependency::clearAllTemplateDependencies()
{
	s_templateDependencies.clear();
}

//-------------------------------------------------------------------------------------------------
const RA3GameDependency *RA3GameDependency::findForTemplate(const ThingTemplate *tmpl)
{
	if (!tmpl || !TheNameKeyGenerator)
		return nullptr;
	const NameKeyType key = TheNameKeyGenerator->nameToKey(tmpl->getName());
	auto it = s_templateDependencies.find(key);
	return it != s_templateDependencies.end() ? &it->second : nullptr;
}
