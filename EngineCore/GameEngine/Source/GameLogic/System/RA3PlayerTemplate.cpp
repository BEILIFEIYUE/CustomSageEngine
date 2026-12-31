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
// RA3PlayerTemplate.cpp -- Standalone 1:1 Red Alert 3 / Uprising
// PlayerTemplate asset and store (0xF231D60D).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3PlayerTemplate.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3PlayerTechRank.h"
#include "GameLogic/RA3PlayerTechUpgradeBinding.h"
#include "GameLogic/RA3RedAlertTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"

#include "Common/PlayerTemplate.h"
#include "Common/SageAssetManager.h"
#include "Common/SageObjectImport.h"
#include "Common/SageSettings/SageMultiplayerColor.h"
#include "Common/SageTokenized.h"
#include "Common/SageXmlView.h"
#include "GameClient/GameText.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstring>

RA3PlayerTemplateStore *TheRA3PlayerTemplateStore = nullptr;

namespace
{

unsigned long long makeInstKey(Sage::Game game, UnsignedInt id)
{
	return ((unsigned long long)(unsigned)game << 32) | (unsigned long long)id;
}

std::string toLowerStr(const char *s)
{
	std::string out = s ? s : "";
	for (size_t i = 0; i < out.size(); ++i)
		out[i] = (char)std::tolower((unsigned char)out[i]);
	return out;
}

UnsignedInt resolveRefSlotId(const Sage::Asset &a, UnsignedInt slot, const char *type)
{
	if (!a.data || !slot || slot + 4 > a.size)
		return 0;
	const UnsignedInt v = a.u32(slot);
	if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == Sage::hash(type))
		return a.refs[v - 1].instanceId;
	return v;
}

RGBColor readRgbColor(const Sage::TokenObject &tok, const char *field)
{
	RGBColor c = { 1.0f, 1.0f, 1.0f };
	const uint32_t off = tok.offset(field);
	const Sage::Asset *a = tok.asset();
	if (off && a && a->data && off + 3 <= a->size)
	{
		c.red = a->data[off + 2] / 255.0f;
		c.green = a->data[off + 1] / 255.0f;
		c.blue = a->data[off + 0] / 255.0f;
	}
	return c;
}

AsciiString resolveGameObjectRefName(const Sage::TokenObject &tok, const char *field, SageAssetManager *mgr)
{
	if (!tok.has(field) || !tok.asset())
		return AsciiString::TheEmptyString;
	const UnsignedInt id = resolveRefSlotId(*tok.asset(), tok.offset(field), "GameObject");
	if (!id || !mgr)
		return AsciiString::TheEmptyString;
	if (const Sage::Asset *go = mgr->find(Sage::hash("GameObject"), id))
		return AsciiString(Sage::objectName(go->instanceName()).c_str());
	return AsciiString::TheEmptyString;
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3PlayerTemplate::RA3PlayerTemplate()
	: m_engineNameKey(NAMEKEY_INVALID),
	  m_instanceId(0),
	  m_game(Sage::Game::RedAlert3),
	  m_type(RA3_PT_NONPLAYABLE),
	  m_factionEnumIndex(-1),
	  m_maxMpBeacons(0),
	  m_numberOfResourceAccounts(1),
	  m_defaultStartingMoney(0),
	  m_defaultMoneyCap(0),
	  m_powerOutageTurnsOffRadar(TRUE),
	  m_defaultTechId(0),
	  m_upgradeBindingId(0),
	  m_redAlertTemplateId(0),
	  m_defaultTech(nullptr),
	  m_upgradeBinding(nullptr),
	  m_redAlertTemplate(nullptr),
	  m_techRankPointsPerSecond(0),
	  m_initialTechPoints(0)
{
	m_preferredColor = { 1.0f, 1.0f, 1.0f };
	m_preferredCampaignRadarColor = { 1.0f, 1.0f, 1.0f };
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTemplate::initFromAsset(const Sage::Asset &asset, Sage::Game game, Bool secondaryRau)
{
	if (!asset.data)
		return FALSE;

	Sage::ScopedGame sg(game);
	const Sage::TokenObject pt = Sage::TokenObject::root(asset);
	if (!pt.isStructure())
		return FALSE;

	SageAssetManager *mgr = secondaryRau ? TheRauAssetManager : TheSageAssetManager;
	const std::string prefix = Sage::definitionPrefix();

	m_game = game;
	m_instanceId = asset.instanceId;
	m_rawName = asset.instanceName();

	if (secondaryRau)
	{
		m_engineName = (std::string("FactionRAU") + asset.instanceName()).c_str();
		m_side = (std::string("RAU") + asset.instanceName()).c_str();
	}
	else
	{
		m_engineName = (std::string("Faction") + asset.instanceName()).c_str();
		m_side = asset.instanceName();
	}
	m_engineNameKey = TheNameKeyGenerator ? TheNameKeyGenerator->nameToKey(m_engineName) : NAMEKEY_INVALID;

	const UnsignedInt rawType = pt.getU32("Type", 0);
	// In RA3 1.12, PlayerTemplateType has 6 entries (5 = NULL); Uprising inserted 5 = PLAYABLE_SP_ONLY and shifted NULL to 6.
	if (game == Sage::Game::RedAlert3 && rawType == 5)
		m_type = RA3_PT_NULL;
	else
		m_type = (RA3PlayerTemplateType)rawType;
	m_factionEnumIndex = pt.getInt("Side", -1);
	m_displayNameToken = pt.getString("DisplayNameToken").c_str();
	m_factionIconImageName = pt.getString("FactionIconImageName").c_str();
	m_preferredColor = readRgbColor(pt, "PreferredColor");
	m_preferredCampaignRadarColor = readRgbColor(pt, "PreferredCampaignRadarColor");

	m_startingBuilding = resolveGameObjectRefName(pt, "StartingBuilding", mgr);
	m_spellBookSP = resolveGameObjectRefName(pt, "SpellBookSP", mgr);
	m_spellBookMP = resolveGameObjectRefName(pt, "SpellBookMP", mgr);
	const UnsignedInt chuteId = pt.has("ParachuteOCL") ? resolveRefSlotId(asset, pt.offset("ParachuteOCL"), "ObjectCreationList") : 0;
	if (const Sage::Asset *chute = chuteId != 0 && mgr != nullptr ? mgr->find(Sage::hash("ObjectCreationList"), chuteId) : nullptr)
		m_parachuteOCL = AsciiString(chute->instanceName());
	m_unattachedMpBeaconTemplate = resolveGameObjectRefName(pt, "UnattachedMpBeaconTemplate", mgr);
	m_attachedMpBeaconTemplate = resolveGameObjectRefName(pt, "AttachedMpBeaconTemplate", mgr);

	m_maxMpBeacons = pt.getU32("MaxMpBeacons", 3);
	m_numberOfResourceAccounts = pt.getU32("NumberOfResourceAccounts", 1);
	m_powerOutageTurnsOffRadar = pt.getBool("PowerOutageTurnsOffRadar", true) ? TRUE : FALSE;

	const std::vector<Sage::TokenObject> moneyList = pt.list("StartingMoney");
	m_defaultStartingMoney = !moneyList.empty() ? moneyList.front().getU32("Amount", 0) : 0;
	const std::vector<Sage::TokenObject> capList = pt.list("MoneyCap");
	m_defaultMoneyCap = !capList.empty() ? capList.front().getU32("Amount", 0) : 0;

	m_defaultTechId = pt.has("DefaultTech") ? resolveRefSlotId(asset, pt.offset("DefaultTech"), "PlayerTech") : 0;
	m_upgradeBindingId = pt.has("PlayerTechUpgradeBinding") ? resolveRefSlotId(asset, pt.offset("PlayerTechUpgradeBinding"), "PlayerTechUpgradeBinding") : 0;

	m_redAlertTemplateId = 0;
	if (pt.has("RedAlertTemplate"))
	{
		// XF_SIMPLE_PTR to WeakRef: TokenObject::getU32 dereferences XF_SIMPLE_PTR automatically
		m_redAlertTemplateId = pt.getU32("RedAlertTemplate", 0);
	}

	m_techRankPointsPerSecond = pt.getU32("TechRankPointsPerSecond", 0);
	m_initialTechPoints = pt.getU32("InitialTechPoints", 0);

	m_initialUpgradeIds.clear();
	m_initialUpgradeNames.clear();
	m_initialUpgrades.clear();
	for (uint32_t off : pt.valueList("InitialUpgrade"))
	{
		const UnsignedInt uid = resolveRefSlotId(asset, off, "UpgradeTemplate");
		if (uid != 0)
		{
			m_initialUpgradeIds.push_back(uid);
			if (mgr)
			{
				if (const Sage::Asset *up = mgr->find(Sage::hash("UpgradeTemplate"), uid))
					m_initialUpgradeNames.push_back(AsciiString((prefix + up->instanceName()).c_str()));
			}
		}
	}

	m_techRankIds.clear();
	m_techRanks.clear();
	for (uint32_t off : pt.valueList("TechRank"))
	{
		const UnsignedInt rid = resolveRefSlotId(asset, off, "PlayerTechRank");
		if (rid != 0)
			m_techRankIds.push_back(rid);
	}

	m_techProductionBonuses.clear();
	for (const Sage::TokenObject &b : pt.list("TechProductionBonuses"))
	{
		RA3TechProductionBonusInfo info;
		info.requiredTechId = resolveRefSlotId(asset, b.offset("RequiredTech"), "PlayerTech");
		info.mine[0] = b.getFloat("BuildCostBonus", 0.0f);
		info.allies[0] = b.getFloat("BuildCostBonusAllies", 0.0f);
		info.mine[1] = b.getFloat("BuildTimeBonus", 0.0f);
		info.allies[1] = b.getFloat("BuildTimeBonusAllies", 0.0f);
		info.mine[2] = b.getFloat("HarvesterBonus", 0.0f);
		info.allies[2] = b.getFloat("HarvesterBonusAllies", 0.0f);
		if (info.requiredTechId != 0)
			m_techProductionBonuses.push_back(info);
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTemplate::makeEngineFactions(SageAssetManager *mgr, EngineFactions &out, Bool onlyKnown)
{
	if (!mgr || !ThePlayerTemplateStore || !TheNameKeyGenerator)
		return;
	const Sage::Game game = mgr->game();
	const Bool secondaryRau = mgr == TheRauAssetManager;
	Sage::ScopedGame sg(game);

	std::vector<const Sage::Asset *> assets;
	for (const Sage::Asset *listed : mgr->database().all(Sage::hash("PlayerTemplate")))
		if (const Sage::Asset *a = listed ? mgr->find(listed->typeId, listed->instanceId) : nullptr)
			if (a->data)
				assets.push_back(a);
	auto order = [](const char *name) -> Int {
		static const char *const FIRST[] = { "Allies", "Soviet", "Japan", "Civilian", "Observer" };
		for (Int i = 0; i < (Int)ARRAY_SIZE(FIRST); ++i)
			if (strcmp(name, FIRST[i]) == 0)
				return i;
		return 10;
	};
	std::sort(assets.begin(), assets.end(), [&](const Sage::Asset *a, const Sage::Asset *b) {
		const Int x = order(a->instanceName()), y = order(b->instanceName());
		return x != y ? x < y : strcmp(a->instanceName(), b->instanceName()) < 0;
	});
	auto addOnce = [](std::vector<std::string> &list, const char *name) {
		if (std::find(list.begin(), list.end(), name) == list.end())
			list.push_back(name);
	};

	for (const Sage::Asset *a : assets)
	{
		const Sage::TokenObject t = Sage::TokenObject::root(*a);
		if (!t.isStructure())
			continue;
		// (Red Alert 3's 5 is NULL: Uprising put PLAYABLE_SP_ONLY before it)
		Int type = (Int)t.getU32("Type", 0);
		if (game == Sage::Game::RedAlert3 && type == RA3_PT_PLAYABLE_SP_ONLY)
			type = RA3_PT_NULL;
		if (type == RA3_PT_RANDOM || type == RA3_PT_NULL)
			continue;
		if (secondaryRau && (type == RA3_PT_OBSERVER || strcmp(a->instanceName(), "Civilian") == 0))
			continue;

		const std::string side = std::string(secondaryRau ? "RAU" : "") + a->instanceName();
		const std::string name = "Faction" + side;
		if (onlyKnown && !ThePlayerTemplateStore->findPlayerTemplate(TheNameKeyGenerator->nameToKey(name.c_str())))
			continue;
		UnicodeString displayName;
		const std::string label = t.getString("DisplayNameToken");
		if (!label.empty() && label != "GUI:NULL" && label != "NULL" && TheGameText)
			displayName = TheGameText->fetch(label.c_str());

		AsciiString building;
		if (const uint32_t id = t.getId("StartingBuilding"))
		{
			if (const Sage::Asset *go = mgr->find(Sage::hash("GameObject"), id))
			{
				building = Sage::objectName(go->instanceName()).c_str();
				addOnce(out.startingBuildings, go->instanceName());
			}
			else
				out.notes.push_back(name + ": its starting building is not loaded");
		}
		for (const char *field : { "SpellBookMP", "SpellBookSP" })
			if (const uint32_t id = t.getId(field))
			{
				if (const Sage::Asset *go = mgr->find(Sage::hash("GameObject"), id))
					addOnce(out.spellBooks, go->instanceName());
				else
					out.notes.push_back(name + ": its " + field + " is not loaded");
			}
		const std::vector<Sage::TokenObject> money = t.list("StartingMoney");
		if (!money.empty() && type == RA3_PT_PLAYABLE && !out.startMoney)
			out.startMoney = money.front().getU32("Amount");

		PlayerTemplate *pt = ThePlayerTemplateStore->findOrAddPlayerTemplate(TheNameKeyGenerator->nameToKey(name.c_str()));
		pt->setSide(side.c_str(), type == RA3_PT_PLAYABLE || type == RA3_PT_PLAYABLE_SP_ONLY || type == RA3_PT_OBSERVER,
			type == RA3_PT_OBSERVER, displayName, SageMultiplayerColor::readColor(t, "PreferredColor"), building);
	}
}

//-------------------------------------------------------------------------------------------------
const AsciiString &RA3PlayerTemplate::getSpellBookForMode(Bool isSinglePlayerCampaign) const
{
	if (isSinglePlayerCampaign && m_spellBookSP.isNotEmpty())
		return m_spellBookSP;
	if (m_spellBookMP.isNotEmpty())
		return m_spellBookMP;
	return m_spellBookSP;
}

//-------------------------------------------------------------------------------------------------
Int RA3PlayerTemplate::getCumulativePointsForRank(Int rankLevel) const
{
	if (rankLevel <= 1 || m_techRanks.empty())
		return 0;
	if (rankLevel > (Int)m_techRanks.size())
		return INT_MAX;
	UnsignedInt total = 0;
	for (Int i = 0; i < rankLevel - 1; ++i)
	{
		if (m_techRanks[i])
			total += m_techRanks[i]->getExperiencePointsToNextRank();
	}
	return (Int)total;
}

//=================================================================================================
// RA3PlayerTemplateStore
//=================================================================================================

RA3PlayerTemplateStore::RA3PlayerTemplateStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3PlayerTemplateStore::~RA3PlayerTemplateStore()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTemplateStore::clear()
{
	for (size_t i = 0; i < m_all.size(); ++i)
		delete m_all[i];
	m_all.clear();
	m_byLowerName.clear();
	m_byKey.clear();
	m_byGameAndId.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTemplateStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	const Sage::Game game = mgr->game();
	const Bool secondaryRau = (mgr == TheRauAssetManager) ? TRUE : FALSE;
	Sage::ScopedGame sg(game);

	for (const Sage::Asset *listed : mgr->database().all(Sage::hash("PlayerTemplate")))
	{
		if (!listed)
			continue;
		const Sage::Asset *a = mgr->find(listed->typeId, listed->instanceId);
		if (!a || !a->data)
			continue;

		const unsigned long long gk = makeInstKey(game, a->instanceId);
		RA3PlayerTemplate *tmpl = nullptr;
		auto it = m_byGameAndId.find(gk);
		if (it != m_byGameAndId.end())
		{
			tmpl = it->second;
		}
		else
		{
			tmpl = new RA3PlayerTemplate();
			m_all.push_back(tmpl);
		}
		if (!tmpl->initFromAsset(*a, game, secondaryRau))
			continue;

		m_byGameAndId[gk] = tmpl;
		m_byLowerName[toLowerStr(tmpl->getEngineName().str())] = tmpl;
		m_byLowerName[toLowerStr(tmpl->getSide().str())] = tmpl;
		if (!secondaryRau || m_byLowerName.find(toLowerStr(tmpl->getRawName().str())) == m_byLowerName.end())
			m_byLowerName[toLowerStr(tmpl->getRawName().str())] = tmpl;
		if (tmpl->getEngineNameKey() != NAMEKEY_INVALID)
			m_byKey[tmpl->getEngineNameKey()] = tmpl;
	}

	resolveReferences();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTemplateStore::resolveReferences()
{
	for (size_t i = 0; i < m_all.size(); ++i)
	{
		RA3PlayerTemplate *pt = m_all[i];
		const Sage::Game g = pt->m_game;

		pt->m_defaultTech = (pt->m_defaultTechId && TheRA3PlayerTechStore)
			? TheRA3PlayerTechStore->findPlayerTechById(pt->m_defaultTechId, g)
			: nullptr;
		pt->m_upgradeBinding = (pt->m_upgradeBindingId && TheRA3PlayerTechUpgradeBindingStore)
			? TheRA3PlayerTechUpgradeBindingStore->findBindingById(pt->m_upgradeBindingId, g)
			: nullptr;
		pt->m_redAlertTemplate = (pt->m_redAlertTemplateId && TheRA3RedAlertTemplateStore)
			? TheRA3RedAlertTemplateStore->findTemplateById(pt->m_redAlertTemplateId, g)
			: nullptr;

		pt->m_initialUpgrades.clear();
		if (TheRA3UpgradeCenter)
		{
			for (size_t k = 0; k < pt->m_initialUpgradeIds.size(); ++k)
			{
				const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgradeById(pt->m_initialUpgradeIds[k], g);
				if (!u && k < pt->m_initialUpgradeNames.size())
					u = TheRA3UpgradeCenter->findUpgrade(pt->m_initialUpgradeNames[k], g);
				if (u)
					pt->m_initialUpgrades.push_back(u);
			}
		}

		pt->m_techRanks.clear();
		if (TheRA3PlayerTechRankStore)
		{
			for (size_t k = 0; k < pt->m_techRankIds.size(); ++k)
			{
				if (const RA3PlayerTechRank *r = TheRA3PlayerTechRankStore->findRankById(pt->m_techRankIds[k], g))
					pt->m_techRanks.push_back(r);
			}
		}

		if (TheRA3PlayerTechStore)
		{
			for (size_t k = 0; k < pt->m_techProductionBonuses.size(); ++k)
			{
				RA3TechProductionBonusInfo &b = pt->m_techProductionBonuses[k];
				b.requiredTech = TheRA3PlayerTechStore->findPlayerTechById(b.requiredTechId, g);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
const RA3PlayerTemplate *RA3PlayerTemplateStore::findPlayerTemplateByKey(NameKeyType key) const
{
	if (key == NAMEKEY_INVALID)
		return nullptr;
	auto it = m_byKey.find(key);
	if (it != m_byKey.end())
		return it->second;
	if (TheNameKeyGenerator)
		return findPlayerTemplate(TheNameKeyGenerator->keyToName(key).str());
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3PlayerTemplate *RA3PlayerTemplateStore::findPlayerTemplate(const char *name) const
{
	if (!name || !*name)
		return nullptr;
	auto it = m_byLowerName.find(toLowerStr(name));
	return it != m_byLowerName.end() ? it->second : nullptr;
}
