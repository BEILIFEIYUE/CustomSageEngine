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
// RA3UpgradeTemplate.cpp -- Standalone 1:1 Red Alert 3 / Uprising
// UpgradeTemplate and RA3UpgradeCenter (0xE1AFE75B).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3Object/RA3ObjectResourceInfo.h"
#include "GameLogic/RA3UpgradeTemplate.h"

#include "Common/GameAudio.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageAssetManager.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/SageXmlView.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Object.h"

#include <cctype>
#include <cmath>
#include <cstring>

RA3UpgradeCenter *TheRA3UpgradeCenter = nullptr;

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

AsciiString readEvaRefName(const Sage::TokenObject &tok, const char *field, SageAssetManager *mgr)
{
	if (!tok.has(field) || !tok.asset())
		return AsciiString::TheEmptyString;
	if (const Sage::Asset *ev = tok.getRef(field))
		return AsciiString(ev->instanceName());
	const UnsignedInt id = resolveRefSlotId(*tok.asset(), tok.offset(field), "EvaEvent");
	if (id && mgr)
		if (const Sage::Asset *ev = mgr->find(Sage::hash("EvaEvent"), id))
			return AsciiString(ev->instanceName());
	return AsciiString::TheEmptyString;
}

void bindAudioRef(const Sage::TokenObject &tok, const char *field, AudioEventRTS &out, SageAssetManager *mgr)
{
	if (!tok.has(field) || !tok.asset())
		return;
	const Sage::Asset *a = tok.getRef(field);
	if (!a && mgr)
	{
		const UnsignedInt id = tok.asset()->u32(tok.offset(field));
		if (id >= 1 && id <= tok.asset()->refCount && tok.asset()->refs)
			a = mgr->find(tok.asset()->refs[id - 1].typeId, tok.asset()->refs[id - 1].instanceId);
	}
	if (!a)
		return;
	const char *evName = a->instanceName();
	if (evName && _stricmp(evName, "NoSound") != 0)
	{
		out.setEventName(AsciiString(evName));
		if (TheAudio)
			TheAudio->getInfoForAudioEvent(&out);
	}
}

AsciiString vetUpgradeName(VeterancyLevel v)
{
	AsciiString tmp = "Upgrade_Veterancy_";
	tmp.concat(TheVeterancyNames[v]);
	return tmp;
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3UpgradeTemplate::RA3UpgradeTemplate()
	: m_nameKey(NAMEKEY_INVALID),
	  m_instanceId(0),
	  m_game(Sage::Game::RedAlert3),
	  m_type(RA3_UPGRADE_TYPE_OBJECT),
	  m_buildTime(0.0f),
	  m_buildCost(0),
	  m_upgradeFXId(0),
	  m_groupOrder(0),
	  m_skirmishAIHeuristic(RA3_AI_UPGRADE_HEURISTIC_INVALID),
	  m_options(0),
	  m_hasExplicitOptions(FALSE),
	  m_waypointQueueable(FALSE)
{
	m_upgradeMask.clear();
}

//-------------------------------------------------------------------------------------------------
Bool RA3UpgradeTemplate::initFromAsset(const Sage::Asset &asset, Sage::Game game, const char *engineKeyName)
{
	if (!asset.data)
		return FALSE;

	Sage::ScopedGame sg(game);
	const Sage::TokenObject tok = Sage::TokenObject::root(asset);
	if (!tok.isStructure())
		return FALSE;

	SageAssetManager *mgr = SageAssetManager::forGame(game);

	m_game = game;
	m_instanceId = asset.instanceId;
	m_rawName = asset.instanceName();
	if (engineKeyName && *engineKeyName)
		m_name = engineKeyName;
	else
		m_name = (Sage::definitionPrefix() + asset.instanceName()).c_str();
	m_nameKey = TheNameKeyGenerator ? TheNameKeyGenerator->nameToKey(m_name) : NAMEKEY_INVALID;

	m_displayName = tok.getString("DisplayName").c_str();
	m_description = tok.getString("Description").c_str();
	m_typeDescription = tok.getString("TypeDescription").c_str();
	m_acquireHint = tok.getString("AcquireHint").c_str();

	m_type = (tok.getU32("Type", 1) == 0) ? RA3_UPGRADE_TYPE_PLAYER : RA3_UPGRADE_TYPE_OBJECT;
	m_buildTime = tok.getFloat("BuildTime", 0.0f);
	m_buildCost = tok.getInt("BuildCost", 0);

	bindAudioRef(tok, "ResearchSound", m_researchSound, mgr);
	bindAudioRef(tok, "UnitSpecificSound", m_unitSpecificSound, mgr);

	m_researchCompleteEvaEvent = readEvaRefName(tok, "ResearchCompleteEvaEvent", mgr);
	m_gainsUpgradeEva[0] = readEvaRefName(tok, "LocalPlayerGainsUpgradeEvaEvent", mgr);
	m_gainsUpgradeEva[1] = readEvaRefName(tok, "AlliedPlayerGainsUpgradeEvaEvent", mgr);
	m_gainsUpgradeEva[2] = readEvaRefName(tok, "EnemyPlayerGainsUpgradeEvaEvent", mgr);
	m_losesUpgradeEva[0] = readEvaRefName(tok, "LocalPlayerLosesUpgradeEvaEvent", mgr);
	m_losesUpgradeEva[1] = readEvaRefName(tok, "AlliedPlayerLosesUpgradeEvaEvent", mgr);
	m_losesUpgradeEva[2] = readEvaRefName(tok, "EnemyPlayerLosesUpgradeEvaEvent", mgr);
	m_productionStartedEva = readEvaRefName(tok, "LocalPlayerProductionStartedEvaEvent", mgr);
	m_buildOnHoldEva = readEvaRefName(tok, "LocalPlayerBuildOnHoldEvaEvent", mgr);
	m_buildCancelledEva = readEvaRefName(tok, "LocalPlayerBuildCancelledEvaEvent", mgr);

	m_upgradeFXId = 0;
	m_upgradeFXName.clear();
	if (tok.has("UpgradeFX"))
	{
		if (const Sage::Asset *fx = tok.getRef("UpgradeFX"))
		{
			m_upgradeFXId = fx->instanceId;
			m_upgradeFXName = fx->instanceName();
		}
		else
		{
			m_upgradeFXId = resolveRefSlotId(asset, tok.offset("UpgradeFX"), "FXList");
		}
	}

	m_useObjectTemplateForCostDiscount.clear();
	if (tok.has("UseObjectTemplateForCostDiscount"))
	{
		const UnsignedInt objId = resolveRefSlotId(asset, tok.offset("UseObjectTemplateForCostDiscount"), "GameObject");
		if (objId && mgr)
		{
			if (const Sage::Asset *go = mgr->find(Sage::hash("GameObject"), objId))
				m_useObjectTemplateForCostDiscount = Sage::objectName(go->instanceName()).c_str();
		}
	}

	m_groupName = tok.getString("GroupName").c_str();
	m_groupOrder = tok.getU32("GroupOrder", 0);
	m_skirmishAIHeuristic = (RA3AIUpgradeHeuristicType)tok.getInt("SkirmishAIHeuristic", -1);
	m_options = tok.getInt("Options", 0);
	m_hasExplicitOptions = tok.has("Options") ? TRUE : FALSE;
	m_iconImage = tok.getString("IconImage").c_str();
	m_waypointQueueable = tok.getBool("WaypointQueueable", false) ? TRUE : FALSE;

	const Sage::TokenObject dep = tok.object("GameDependency");
	const bool prereqOld = GGC_LOGIC_ENV("GGC_RA3_UPGRADE_PREREQ_OLD") && GGC_LOGIC_ENV("GGC_RA3_UPGRADE_PREREQ_OLD")[0] == '1';
	if (dep.valid() && !prereqOld)
	{
		m_dependency.initFromTokenObject(dep, game, [mgr](const char *type, uint32_t id) -> const Sage::Asset * {
			return mgr ? mgr->find(Sage::hash(type), id) : nullptr;
		});
	}
	else
	{
		m_dependency.clear();
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Int RA3UpgradeTemplate::calcTimeToBuild(const Player *player) const
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	if (player && const_cast<Player *>(player)->buildsInstantly())
		return 1;
#endif
	const char *powerOld = GGC_LOGIC_ENV("GGC_RA3_UPGRADE_POWER_OLD");
	if (player != nullptr && RA3Pathfinder::ra3Rules4Game() && !(powerOld != nullptr && powerOld[0] == '1'))
	{
		const Real seconds = m_buildTime / RA3Player::of(player)->ra3PowerRate();
		const Real frames = seconds * (1.0f * LOGICFRAMES_PER_SECOND);
		return (Int)frames;
	}
	return (Int)(m_buildTime * LOGICFRAMES_PER_SECOND);
}

//-------------------------------------------------------------------------------------------------
Int RA3UpgradeTemplate::calcCostToBuild(const Player *player) const
{
	if (!player)
		return m_buildCost;

	// Retail IDA 0x00547140: if UseObjectTemplateForCostDiscount (+100) is set, its own cost with that object's discounts
	if (m_useObjectTemplateForCostDiscount.isNotEmpty() && TheThingFactory)
	{
		if (const ThingTemplate *tt = TheThingFactory->findTemplate(m_useObjectTemplateForCostDiscount, FALSE))
			return RA3ObjectResourceInfo::of(tt).calcCost(player, RA3ObjectResourceInfo::WITH_PRODUCER, m_buildCost);
	}

	// (547140 -> 83EF50, E1 + E2) else its own cost with the discounts of the player's table for a CostModifierUpgrade (+460, written by 859430
	// and 857100), and no object of the data has that module. What a technology gives (83EFD0, his other lists) is asked by a factory for what
	// it makes (7DF7E0), never here. GGC_RA3_UPGRADE_PRICE_OLD=1: an OBJECT upgrade has the technologies' discount too
	const char *priceOld = GGC_LOGIC_ENV("GGC_RA3_UPGRADE_PRICE_OLD");
	if (Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(priceOld != nullptr && priceOld[0] == '1'))
		return m_buildCost;

	Real scale = RA3Player::of(player)->getRA3ProductionCostScale();
	if (m_type == RA3_UPGRADE_TYPE_OBJECT && (m_options & 2) == 0)
	{
		const Real bonus = RA3Player::of(player)->getRA3ProductionBonus(0);
		if (bonus != 0.0f)
		{
			Real mult = 1.0f + bonus;
			if (mult < 0.0f)
				mult = 0.0f;
			scale *= mult;
		}
	}
	if (scale == 1.0f)
		return m_buildCost;
	return REAL_TO_INT_FLOOR((Real)m_buildCost * scale);
}

//-------------------------------------------------------------------------------------------------
/// (4E2C10, E1: 0 for one without a GameDependency)
Bool RA3UpgradeTemplate::allows(const Object *producer) const
{
	return m_dependency.isEmpty() || (producer != nullptr && producer->getControllingPlayer() != nullptr && m_dependency.evaluate(producer) == RA3GameDependency::DEP_OK);
}

//=================================================================================================
// RA3UpgradeCenter
//=================================================================================================

RA3UpgradeCenter::RA3UpgradeCenter()
	: m_nextMaskBit(0),
	  m_veterancyUpgradesEnsured(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
RA3UpgradeCenter::~RA3UpgradeCenter()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeCenter::init()
{
	// Lazy init: ensureVeterancyUpgrades() is called on first createOrGet / loadFromAssetManager
	// so Zero Hour's NameKeyGenerator counter is 100% untouched.
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeCenter::clear()
{
	for (size_t i = 0; i < m_all.size(); ++i)
		delete m_all[i];
	m_all.clear();
	m_byLowerName.clear();
	m_byKey.clear();
	m_byGameAndId.clear();
	m_nextMaskBit = 0;
	m_veterancyUpgradesEnsured = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeCenter::ensureVeterancyUpgrades()
{
	if (m_veterancyUpgradesEnsured || !TheNameKeyGenerator)
		return;
	m_veterancyUpgradesEnsured = TRUE;
	const VeterancyLevel levels[3] = { LEVEL_VETERAN, LEVEL_ELITE, LEVEL_HEROIC };
	for (int i = 0; i < 3; ++i)
	{
		const AsciiString name = vetUpgradeName(levels[i]);
		RA3UpgradeTemplate *u = createOrGet(name.str(), Sage::sage2PathsOn() ? Sage::currentGame() : Sage::Game::RedAlert3);
		if (u)
		{
			u->m_rawName = name;
			u->m_type = RA3_UPGRADE_TYPE_OBJECT;
		}
	}
}

//-------------------------------------------------------------------------------------------------
RA3UpgradeTemplate *RA3UpgradeCenter::createOrGet(const char *engineName, Sage::Game game)
{
	if (!engineName || !*engineName)
		return nullptr;

	ensureVeterancyUpgrades();

	const std::string low = toLowerStr(engineName);
	auto it = m_byLowerName.find(low);
	if (it != m_byLowerName.end())
		return it->second;

	RA3UpgradeTemplate *u = new RA3UpgradeTemplate();
	u->m_name = engineName;
	u->m_rawName = Sage::stripDefinitionPrefix(engineName);
	u->m_game = game;
	u->m_nameKey = TheNameKeyGenerator ? TheNameKeyGenerator->nameToKey(u->m_name) : NAMEKEY_INVALID;
	if (m_nextMaskBit < RA3_UPGRADE_MAX_COUNT)
	{
		u->m_upgradeMask.set(m_nextMaskBit++);
	}
	else
	{
		DEBUG_ASSERTCRASH(FALSE, ("RA3UpgradeCenter exceeded %d max upgrades!", RA3_UPGRADE_MAX_COUNT));
	}

	m_all.push_back(u);
	m_byLowerName[low] = u;
	const std::string rawLow = toLowerStr(u->m_rawName.str());
	if (m_byLowerName.find(rawLow) == m_byLowerName.end())
		m_byLowerName[rawLow] = u;
	if (u->m_nameKey != NAMEKEY_INVALID)
		m_byKey[u->m_nameKey] = u;
	return u;
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeCenter::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	ensureVeterancyUpgrades();

	const Sage::Game game = mgr->game();
	Sage::ScopedGame sg(game);
	const std::string prefix = Sage::definitionPrefix();

	for (const Sage::Asset *listed : mgr->database().all(Sage::hash("UpgradeTemplate")))
	{
		if (!listed)
			continue;
		const Sage::Asset *a = mgr->find(listed->typeId, listed->instanceId);
		if (!a || !a->data)
			continue;

		const std::string engName = prefix + a->instanceName();
		RA3UpgradeTemplate *u = createOrGet(engName.c_str(), game);
		if (!u)
			continue;
		if (!u->initFromAsset(*a, game, engName.c_str()))
			continue;

		m_byGameAndId[makeInstKey(game, a->instanceId)] = u;
		const std::string rawLow = toLowerStr(a->instanceName());
		if (m_byLowerName.find(rawLow) == m_byLowerName.end() || mgr != TheRauAssetManager)
			m_byLowerName[rawLow] = u;
		if (u->m_nameKey != NAMEKEY_INVALID)
			m_byKey[u->m_nameKey] = u;
	}
}

//-------------------------------------------------------------------------------------------------
const RA3UpgradeTemplate *RA3UpgradeCenter::findUpgradeById(UnsignedInt instanceId, Sage::Game game) const
{
	if (!instanceId)
		return nullptr;
	auto it = m_byGameAndId.find(makeInstKey(game, instanceId));
	if (it != m_byGameAndId.end())
		return it->second;
	const Sage::Game alt = (game == Sage::dualGame()) ? Sage::Game::RedAlert3 : Sage::dualGame();
	it = m_byGameAndId.find(makeInstKey(alt, instanceId));
	return it != m_byGameAndId.end() ? it->second : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3UpgradeTemplate *RA3UpgradeCenter::findUpgradeByKey(NameKeyType key) const
{
	if (key == NAMEKEY_INVALID)
		return nullptr;
	auto it = m_byKey.find(key);
	if (it != m_byKey.end())
		return it->second;
	if (TheNameKeyGenerator)
		return findUpgrade(TheNameKeyGenerator->keyToName(key).str());
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3UpgradeTemplate *RA3UpgradeCenter::findVeterancyUpgrade(VeterancyLevel level) const
{
	if (level <= LEVEL_REGULAR || level > LEVEL_HEROIC)
		return nullptr;
	return findUpgrade(vetUpgradeName(level));
}

//-------------------------------------------------------------------------------------------------
const RA3UpgradeTemplate *RA3UpgradeCenter::findUpgrade(const char *name, Sage::Game preferredGame) const
{
	if (!name || !*name)
		return nullptr;
	if (Sage::isDualEngineName(name))
		preferredGame = Sage::dualGame();

	const std::string low = toLowerStr(name);
	auto it = m_byLowerName.find(low);
	if (it != m_byLowerName.end())
	{
		if (it->second->getGame() == preferredGame || !Sage::isDualRauMode() || _strnicmp(name, "Upgrade_Veterancy_", 18) == 0)
			return it->second;
	}

	const std::string stripped = Sage::stripAnyDefinitionPrefix(name);
	if (Sage::sage2PathsOn())
	{
		auto itPref = m_byLowerName.find(toLowerStr((std::string(Sage::nameTag(preferredGame)) + "_" + stripped).c_str()));
		if (itPref != m_byLowerName.end())
			return itPref->second;
	}
	if (Sage::isDualMode() && preferredGame == Sage::dualGame())
	{
		auto itRau = m_byLowerName.find(toLowerStr((std::string(Sage::dualTag()) + "_" + stripped).c_str()));
		if (itRau != m_byLowerName.end())
			return itRau->second;
	}
	auto itRa3 = m_byLowerName.find(toLowerStr(("RA3_" + stripped).c_str()));
	if (itRa3 != m_byLowerName.end())
		return itRa3->second;

	return findUpgradeById(Sage::instanceHash(stripped.c_str()), preferredGame);
}

//-------------------------------------------------------------------------------------------------
/// whether he has its price now (one for a player only; an object's is paid as it is made: 70F440)
Bool RA3UpgradeCenter::canAffordUpgrade(Player *player, const RA3UpgradeTemplate *upgradeTemplate) const
{
	return player != nullptr && upgradeTemplate != nullptr && upgradeTemplate->calcCostToBuild(player) <= (Int)player->getMoney()->countMoney();
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeCenter::parseRA3UpgradeTemplateINI(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	const char *token = ini->getNextToken();
	const RA3UpgradeTemplate *tmpl = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(token) : nullptr;
	if (!tmpl && TheRA3UpgradeCenter && token && *token)
		tmpl = TheRA3UpgradeCenter->createOrGet(token);
	*static_cast<const RA3UpgradeTemplate **>(store) = tmpl;
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeCenter::xferUpgradeMask(Xfer *xfer, RA3UpgradeMaskType *mask)
{
	if (!xfer || !mask)
		return;
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	if (xfer->getXferMode() == XFER_SAVE)
	{
		UnsignedShort count = 0;
		if (TheRA3UpgradeCenter)
		{
			for (const RA3UpgradeTemplate *u : TheRA3UpgradeCenter->m_all)
				if (u && mask->testForAll(u->getUpgradeMask()))
					++count;
		}
		xfer->xferUnsignedShort(&count);
		if (TheRA3UpgradeCenter)
		{
			for (const RA3UpgradeTemplate *u : TheRA3UpgradeCenter->m_all)
			{
				if (u && mask->testForAll(u->getUpgradeMask()))
				{
					AsciiString name = u->getUpgradeName();
					xfer->xferAsciiString(&name);
				}
			}
		}
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		UnsignedShort count = 0;
		xfer->xferUnsignedShort(&count);
		mask->clear();
		for (UnsignedShort i = 0; i < count; ++i)
		{
			AsciiString name;
			xfer->xferAsciiString(&name);
			if (TheRA3UpgradeCenter)
			{
				if (const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade(name))
					mask->set(u->getUpgradeMask());
			}
		}
	}
	else if (xfer->getXferMode() == XFER_CRC)
	{
		xfer->xferUser(mask, sizeof(RA3UpgradeMaskType));
	}
}
