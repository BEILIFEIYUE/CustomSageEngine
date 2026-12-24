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
	const char *mapped = mapSageModelConditionToEngine(mcName);
	const Int bit = ModelConditionFlags::getSingleBitFromName(mapped);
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
	SageAssetManager *mgr = (game == Sage::Game::Uprising && TheRauAssetManager) ? TheRauAssetManager : TheSageAssetManager;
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
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DEP_FORBIDMC_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameDependency::ra3DepObjFilterOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DEP_OBJFILTER_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Int RA3GameDependency::evaluateNeededUpgrades(const Player *player, const Object *contextObj) const
{
	if (m_neededUpgrades.empty() || !TheRA3UpgradeCenter)
		return DEP_OK;

	for (size_t i = 0; i < m_neededUpgrades.size(); ++i)
	{
		const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade(m_neededUpgrades[i]);
		if (!u)
			return DEP_MISSING_NEEDED_UPGRADE;
		if (u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER)
		{
			if (!player || !RA3Player::of(player)->hasRA3UpgradeComplete(u))
				return DEP_MISSING_NEEDED_UPGRADE;
			continue;
		}
		if (!contextObj || !RA3ObjectExtension::hasUpgrade(contextObj, u))
			return DEP_MISSING_NEEDED_UPGRADE;
		if (RA3TechUpgradeReceiver::ra3SourceBrokenFor(contextObj, u))
			return DEP_TECH_SOURCE_BROKEN;
	}
	return DEP_OK;
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameDependency::evaluateObjectFilter(const Player *player) const
{
	if (!m_hasObjectFilter)
		return TRUE;
	if (!player)
		return FALSE;

	if (!ra3DepObjFilterOn())
	{
		// Legacy IncludeThing template-count fallback when GGC_RA3_DEP_OBJFILTER_OLD=1
		DepFilterScanCtx ctx = { &m_objectFilter, RA3GameObjectTemplate::kindOfBit("MINE"), FALSE };
		player->iterateObjects(DepFilterScanCtx::visit, &ctx);
		return ctx.found;
	}

	DepFilterScanCtx ctx = { &m_objectFilter, RA3GameObjectTemplate::kindOfBit("MINE"), FALSE };
	player->iterateObjects(DepFilterScanCtx::visit, &ctx);
	if (ctx.found)
		return TRUE;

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
Bool RA3GameDependency::evaluateConditions(const Object *obj) const
{
	if (!m_hasForbiddenModelConditions && !m_hasRequiredModelConditionsAny &&
	    !m_impossibleRequiredModelCondition && m_requiredObjectStatusAny.empty())
		return TRUE;

	const Drawable *d = obj ? obj->getDrawable() : nullptr;
	if (m_hasForbiddenModelConditions && d)
	{
		if (d->getModelConditionFlags().anyIntersectionWith(m_forbiddenModelConditions))
			return FALSE;
	}
	if (m_impossibleRequiredModelCondition)
		return FALSE;
	if (m_hasRequiredModelConditionsAny)
	{
		if (!d || !d->getModelConditionFlags().anyIntersectionWith(m_requiredModelConditionsAny))
			return FALSE;
	}
	if (!m_requiredObjectStatusAny.empty())
	{
		Bool anyStatus = FALSE;
		for (size_t i = 0; i < m_requiredObjectStatusAny.size(); ++i)
		{
			if (obj && RA3WeaponStatuses::isOn(obj, m_requiredObjectStatusAny[i].str()))
			{
				anyStatus = TRUE;
				break;
			}
		}
		if (!anyStatus)
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Int RA3GameDependency::evaluate(const Object *contextObj, const Player *explicitPlayer) const
{
	if (isEmpty())
		return DEP_OK;

	const Player *player = explicitPlayer ? explicitPlayer : (contextObj ? contextObj->getControllingPlayer() : nullptr);
	const Bool fullOn = ra3DepFullOn();

	// 1. ForbiddenUpgrade (0x004D7CC0)
	if (fullOn && !m_forbiddenUpgrades.empty() && TheRA3UpgradeCenter)
	{
		for (size_t i = 0; i < m_forbiddenUpgrades.size(); ++i)
		{
			const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade(m_forbiddenUpgrades[i]);
			if (!u)
				continue;
			const Bool had = (u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER)
				? (player && RA3Player::of(player)->hasRA3UpgradeComplete(u))
				: (contextObj && RA3ObjectExtension::hasUpgrade(contextObj, u));
			if (had)
				return DEP_FORBIDDEN_UPGRADE;
		}
	}

	// 2. NeededUpgrade (0x004D7C00: returns 2 or 6)
	const Int upgCode = evaluateNeededUpgrades(player, contextObj);
	if (upgCode != DEP_OK)
		return upgCode;

	// 3. RequiredObject (0x004D7D70 -> 0x0083B740)
	if (!m_requiredObjects.empty())
	{
		if (!player || !TheThingFactory)
			return DEP_MISSING_REQUIRED_OBJECT;
		for (size_t i = 0; i < m_requiredObjects.size(); ++i)
		{
			const ThingTemplate *tt = TheThingFactory->findTemplate(m_requiredObjects[i], FALSE);
			Int count = 0;
			if (tt)
				RA3Player::of(player)->ra3DepCountObjects(1, &tt, &count, FALSE, !TheGlobalData->m_ra3Only);
			if (count == 0)
				return DEP_MISSING_REQUIRED_OBJECT;
		}
	}

	// 4. ObjectFilter (0x004DB800)
	if (m_hasObjectFilter)
	{
		if (!evaluateObjectFilter(player))
			return DEP_OBJECT_FILTER_FAILED;
	}

	// 5. ModelConditions & ObjectStatus (0x004DEA60 / 0x004D7E00 / 0x004D7E80)
	if (fullOn && !evaluateConditions(contextObj))
		return DEP_CONDITIONS_FAILED;

	return DEP_OK;
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameDependency::evaluateForPlayer(const Player *player) const
{
	if (isEmpty())
		return TRUE;
	if (!player)
		return FALSE;

	if (ra3DepFullOn() && !m_forbiddenUpgrades.empty() && TheRA3UpgradeCenter)
	{
		for (size_t i = 0; i < m_forbiddenUpgrades.size(); ++i)
		{
			if (const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade(m_forbiddenUpgrades[i]))
				if (u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER && RA3Player::of(player)->hasRA3UpgradeComplete(u))
					return FALSE;
		}
	}

	if (!m_neededUpgrades.empty() && TheRA3UpgradeCenter)
	{
		for (size_t i = 0; i < m_neededUpgrades.size(); ++i)
		{
			const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade(m_neededUpgrades[i]);
			if (!u)
				return FALSE;
			if (u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER && !RA3Player::of(player)->hasRA3UpgradeComplete(u))
				return FALSE;
		}
	}

	if (!m_requiredObjects.empty())
	{
		if (!TheThingFactory)
			return FALSE;
		for (size_t i = 0; i < m_requiredObjects.size(); ++i)
		{
			const ThingTemplate *tt = TheThingFactory->findTemplate(m_requiredObjects[i], FALSE);
			Int count = 0;
			if (tt)
				RA3Player::of(player)->ra3DepCountObjects(1, &tt, &count, FALSE, !TheGlobalData->m_ra3Only);
			if (count == 0)
				return FALSE;
		}
	}

	if (m_hasObjectFilter && !evaluateObjectFilter(player))
		return FALSE;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameDependency::evaluateForProducer(const Object *producer) const
{
	if (isEmpty())
		return TRUE;

	if (!m_neededUpgrades.empty() && TheRA3UpgradeCenter)
	{
		for (size_t i = 0; i < m_neededUpgrades.size(); ++i)
		{
			const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade(m_neededUpgrades[i]);
			if (u && u->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT)
			{
				if (!producer || !RA3ObjectExtension::hasUpgrade(producer, u))
					return FALSE;
				if (RA3TechUpgradeReceiver::ra3SourceBrokenFor(producer, u))
					return FALSE;
			}
		}
	}

	if (ra3DepFullOn())
	{
		if (!m_forbiddenUpgrades.empty() && TheRA3UpgradeCenter)
		{
			for (size_t i = 0; i < m_forbiddenUpgrades.size(); ++i)
			{
				if (const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade(m_forbiddenUpgrades[i]))
					if (u->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && producer && RA3ObjectExtension::hasUpgrade(producer, u))
						return FALSE;
			}
		}
		if (!evaluateConditions(producer))
			return FALSE;
	}
	return TRUE;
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
