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
// RA3ExperienceLevelTemplate.cpp -- Standalone 1:1 Red Alert 3 / Uprising
// ExperienceLevelTemplate & Store (retail 0x004F18E0).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3ExperienceLevelTemplate.h"

#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/ThingTemplate.h"
#include "GameNetwork/GameInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <algorithm>
#include <cstdio>

RA3ExperienceLevelStore *TheRA3ExperienceLevelStore = nullptr;

namespace
{

unsigned long long makeTargetKey(Sage::Game game, UnsignedInt targetHash)
{
	return ((unsigned long long)(unsigned)game << 32) | (unsigned long long)targetHash;
}

Bool modeAllowsTemplate(const RA3ExperienceLevelTemplate *t, Bool isSinglePlayer)
{
	if (!t)
		return FALSE;
	// Retail 0x004F18E0: SP modes reject MultiPlayerOnly (+106), MP modes reject SinglePlayerOnly (+105)
	if (isSinglePlayer)
		return !t->isMultiPlayerOnly();
	return !t->isSinglePlayerOnly();
}

struct ScopedGameSelect
{
	Sage::Game prev;
	bool changed;
	explicit ScopedGameSelect(Sage::Game g) : prev(Sage::currentGame()), changed(prev != g)
	{
		if (changed)
			Sage::selectGame(g);
	}
	~ScopedGameSelect()
	{
		if (changed)
			Sage::selectGame(prev);
	}
};

void readDecalInfo(const Sage::TokenObject &tok, RA3ExperienceLevelTemplate::DecalInfo &out)
{
	if (const Sage::Asset *tex = tok.getRef("Texture"))
		out.texture = tex->instanceName();
	else if (tok.has("Texture"))
		out.texture = tok.getString("Texture").c_str();
	if (const Sage::Asset *tex2 = tok.getRef("Texture2"))
		out.texture2 = tex2->instanceName();
	else if (tok.has("Texture2"))
		out.texture2 = tok.getString("Texture2").c_str();
	if (tok.has("Style"))
	{
		out.style = tok.getString("Style").c_str();
		out.styleEnum = tok.getInt("Style", 0);
	}
	out.sizeX = tok.getFloat("SizeX", 0.0f);
	out.sizeY = tok.getFloat("SizeY", 0.0f);
	out.opacityMin = tok.getFloat("OpacityMin", 0.0f);
	out.opacityMax = tok.getFloat("OpacityMax", 1.0f);
	out.opacityThrobTime = tok.getFloat("OpacityThrobTime", 1000.0f);
	if (out.opacityThrobTime <= 0.0f)
		out.opacityThrobTime = 1000.0f;
	out.rotationsPerMinute = tok.getFloat("RotationsPerMinute", 0.0f);
	out.minRadius = tok.getFloat("MinRadius", 0.0f);
	out.maxRadius = tok.getFloat("MaxRadius", 0.0f);
	const Int maxUnits = tok.getInt("MaxSelectedUnits", 40);
	out.maxSelectedUnits = static_cast<UnsignedInt>(maxUnits > 0 ? maxUnits : 40);
	out.onlyVisibleToOwningPlayer = tok.getBool("OnlyVisibleToOwningPlayer", false) ? TRUE : FALSE;
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3ExperienceLevelTemplate::RA3ExperienceLevelTemplate()
	: m_instanceId(0),
	  m_game(Sage::Game::RedAlert3),
	  m_rank(0),
	  m_requiredExperience(0),
	  m_experienceAward(0),
	  m_experienceAwardOwnGuysDie(0),
	  m_levelUpFX(0),
	  m_levelUpOCLId(0),
	  m_informUpdateModule(FALSE),
	  m_singlePlayerOnly(FALSE),
	  m_multiPlayerOnly(FALSE),
	  m_hasLevelUpTint(FALSE),
	  m_hasDecal(FALSE),
	  m_hasSelectionDecal(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3ExperienceLevelTemplate::initFromAsset(const Sage::Asset &asset, SageAssetManager *mgr)
{
	if (!asset.data || !mgr)
		return FALSE;
	const Sage::Game game = mgr->game();
	ScopedGameSelect sg(game);
	const Sage::TokenObject t = Sage::TokenObject::root(asset);
	if (!t.isStructure())
		return FALSE;

	const bool isDualSecondary = (TheRauAssetManager != nullptr && mgr == TheRauAssetManager);
	const bool sage2Paths = Sage::sage2PathsOn();
	const std::string legacyPrefix = isDualSecondary ? (Sage::isDualCC4Mode() ? "CC4_" : "RAU:RA3_") : "RA3_";
	const std::string upgPrefix = sage2Paths ? Sage::definitionPrefix() : legacyPrefix;
	const std::string oclPrefix = sage2Paths ? (std::string(Sage::nameTag()) + "OCL_") : legacyPrefix;
	const std::string modPrefix = isDualSecondary ? std::string(Sage::dualTag()) + ":" : std::string();

	m_name = asset.instanceName();
	m_instanceId = asset.instanceId;
	m_game = game;

	m_rank = t.getInt("Rank", 0);
	m_requiredExperience = t.getInt("RequiredExperience", 0);
	m_experienceAward = t.getInt("ExperienceAward", 0);
	m_experienceAwardOwnGuysDie = t.getInt("ExperienceAwardOwnGuysDie", 0);

	// (the data's own layout, which 4DB0B0 reads) a list, each with its FxList; the data gives one, on no bone.
	// GGC_RA3_LEVELUP_DATA_OLD=1: its count is taken for the effect, and every level flashes, in black
	const Bool asData = RA3ObjectExtension::isNew(getenv("GGC_RA3_LEVELUP_DATA_OLD"));
	if (asData)
	{
		m_levelUpFX = 0u;
		for (const Sage::XmlView &one : t.view().list("LevelUpFxList"))
			if (const Sage::Asset *fx = m_levelUpFX == 0u ? one.ref("FxList") : nullptr)
				m_levelUpFX = fx->instanceId;
	}
	else if (const Sage::Asset *fx = t.getRef("LevelUpFxList"))
		m_levelUpFX = fx->instanceId;
	else
		m_levelUpFX = t.has("LevelUpFxList") ? t.getU32("LevelUpFxList") : 0u;

	if (const Sage::Asset *ocl = t.getRef("LevelUpOCL"))
	{
		m_levelUpOCLId = ocl->instanceId;
		m_levelUpOCLName = (oclPrefix + ocl->instanceName()).c_str();
	}
	else if (t.has("LevelUpOCL"))
	{
		m_levelUpOCLId = t.getU32("LevelUpOCL");
		if (m_levelUpOCLId)
			if (const Sage::Asset *foundOcl = mgr->find(Sage::hash("ObjectCreationList"), m_levelUpOCLId))
				m_levelUpOCLName = (oclPrefix + foundOcl->instanceName()).c_str();
	}

	m_modelConditions.clear();
	if (t.has("ModelConditionState"))
	{
		const std::vector<uint32_t> mc = t.getFlags("ModelConditionState", Sage::ModelConditionWords, Sage::ModelConditionNames);
		for (uint32_t w : mc)
			m_modelConditions.push_back((UnsignedInt)w);
	}

	m_informUpdateModule = t.getBool("InformUpdateModule", false) ? TRUE : FALSE;
	m_singlePlayerOnly = t.getBool("SinglePlayerOnly", false) ? TRUE : FALSE;
	m_multiPlayerOnly = t.getBool("MultiPlayerOnly", false) ? TRUE : FALSE;

	const Sage::TokenObject tint = t.object("LevelUpTintColor");
	if (asData)
	{
		m_hasLevelUpTint = t.getBool("ShowLevelUpTint", false) ? TRUE : FALSE;
		m_levelUpTint.preColorTime = t.getFloat("LevelUpTintPreColorTime", 0.0f);
		m_levelUpTint.postColorTime = t.getFloat("LevelUpTintPostColorTime", 0.0f);
		m_levelUpTint.sustainedColorTime = t.getFloat("LevelUpTintSustainColorTime", 0.0f);
		m_levelUpTint.frequency = t.getFloat("LevelUpTintFrequency", 0.0f);
		m_levelUpTint.amplitude = t.getFloat("LevelUpTintAmplitude", 0.0f);
		m_levelUpTint.color.red = tint.valid() ? tint.getFloat("r", 0.0f) : 0.0f;
		m_levelUpTint.color.green = tint.valid() ? tint.getFloat("g", 0.0f) : 0.0f;
		m_levelUpTint.color.blue = tint.valid() ? tint.getFloat("b", 0.0f) : 0.0f;
	}
	else if (tint.valid())
	{
		m_hasLevelUpTint = TRUE;
		m_levelUpTint.preColorTime = tint.getFloat("PreColorTime", 0.0f);
		m_levelUpTint.postColorTime = tint.getFloat("PostColorTime", 0.0f);
		m_levelUpTint.sustainedColorTime = tint.getFloat("SustainedColorTime", 0.0f);
		m_levelUpTint.frequency = tint.getFloat("Frequency", 1.0f);
		m_levelUpTint.amplitude = tint.getFloat("Amplitude", 1.0f);
		const Sage::TokenObject col = tint.object("Color");
		if (col.valid())
		{
			m_levelUpTint.color.red = col.getFloat("R", 0.0f);
			m_levelUpTint.color.green = col.getFloat("G", 0.0f);
			m_levelUpTint.color.blue = col.getFloat("B", 0.0f);
		}
	}

	const Sage::TokenObject dec = t.object("Decal");
	if (dec.valid())
	{
		m_hasDecal = TRUE;
		readDecalInfo(dec, m_decal);
	}

	const Sage::TokenObject selDec = t.object("SelectionDecal");
	if (selDec.valid())
	{
		m_hasSelectionDecal = TRUE;
		readDecalInfo(selDec, m_selectionDecal);
	}

	m_targets.clear();
	for (uint32_t id : t.ids("Target"))
		if (id)
			m_targets.push_back((UnsignedInt)id);

	m_prerequisites.clear();
	for (uint32_t id : t.ids("Prerequisite"))
		if (id)
			m_prerequisites.push_back((UnsignedInt)id);

	m_upgradeIds.clear();
	m_upgradeNames.clear();
	for (uint32_t id : t.ids("Upgrade"))
	{
		if (!id)
			continue;
		m_upgradeIds.push_back((UnsignedInt)id);
		if (const Sage::Asset *upg = mgr->find(Sage::hash("UpgradeTemplate"), id))
			m_upgradeNames.push_back(AsciiString((upgPrefix + upg->instanceName()).c_str()));
	}

	m_modifierIds.clear();
	m_modifierNames.clear();
	for (uint32_t id : t.ids("AttributeModifier"))
	{
		if (!id)
			continue;
		m_modifierIds.push_back((UnsignedInt)id);
		const Sage::Asset *am = mgr->find(Sage::hash("AttributeModifier"), id);
		if (am && am->instanceName()[0])
		{
			m_modifierNames.push_back(AsciiString((modPrefix + am->instanceName()).c_str()));
		}
		else
		{
			m_modifierNames.push_back(AsciiString((modPrefix + Sage::hashName(id)).c_str()));
		}
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
RA3ExperienceLevelStore::RA3ExperienceLevelStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3ExperienceLevelStore::~RA3ExperienceLevelStore()
{
	for (RA3ExperienceLevelTemplate *p : m_allTemplates)
		delete p;
	m_allTemplates.clear();
	m_byTargetHash.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceLevelStore::init()
{
	for (RA3ExperienceLevelTemplate *p : m_allTemplates)
		delete p;
	m_allTemplates.clear();
	m_byTargetHash.clear();
	m_loadedAssets.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceLevelStore::reset()
{
}

//-------------------------------------------------------------------------------------------------
const RA3ExperienceLevelTemplate *RA3ExperienceLevelStore::findByName(const char *name) const
{
	if (!name || !*name)
		return nullptr;
	const char *colon = strchr(name, ':');
	const char *clean = (colon && colon[1]) ? (colon + 1) : name;
	const UnsignedInt id = Sage::hash(clean);
	const Sage::Game curGame = Sage::currentGame();
	const RA3ExperienceLevelTemplate *fallback = nullptr;
	for (const RA3ExperienceLevelTemplate *t : m_allTemplates)
	{
		if (!t)
			continue;
		if (t->getInstanceId() == id || t->getName().compareNoCase(clean) == 0)
		{
			if (t->getGame() == curGame)
				return t;
			if (!fallback)
				fallback = t;
		}
	}
	return fallback;
}

//-------------------------------------------------------------------------------------------------
void RA3ExperienceLevelStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	Sage::ScopedGame sg(mgr->game());
	for (const Sage::Asset *a : mgr->database().all(Sage::hash("ExperienceLevelTemplate")))
	{
		if (!a || !a->data || m_loadedAssets.count(a))
			continue;
		m_loadedAssets[a] = TRUE;
		RA3ExperienceLevelTemplate *tmpl = new RA3ExperienceLevelTemplate();
		if (!tmpl->initFromAsset(*a, mgr) || tmpl->getRank() <= 0)
		{
			delete tmpl;
			continue;
		}
		m_allTemplates.push_back(tmpl);
		for (UnsignedInt targetHash : tmpl->getTargetIds())
		{
			std::vector<const RA3ExperienceLevelTemplate *> &vec = m_byTargetHash[makeTargetKey(mgr->game(), targetHash)];
			vec.push_back(tmpl);
		}
	}

	for (std::pair<const unsigned long long, std::vector<const RA3ExperienceLevelTemplate *> > &kv : m_byTargetHash)
	{
		std::stable_sort(kv.second.begin(), kv.second.end(),
			[](const RA3ExperienceLevelTemplate *a, const RA3ExperienceLevelTemplate *b)
			{
				return a->getRank() < b->getRank();
			});
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3ExperienceLevelStore::isCurrentGameSinglePlayer()
{
	// Retail 0x004F18E0: SP campaign / challenge modes have no multiplayer SkirmishGameInfo (or non-skirmish SP)
	return TheGameInfo == nullptr ? TRUE : FALSE;
}

//-------------------------------------------------------------------------------------------------
const std::vector<const RA3ExperienceLevelTemplate *> *RA3ExperienceLevelStore::findLevelsForTemplate(const ThingTemplate *tmpl) const
{
	if (!tmpl)
		return nullptr;
	const char *engName = tmpl->getName().str();
	const Sage::Game game = SageAssetManager::gameForEngineName(engName);
	const std::string rawName = Sage::dataObjectName(engName);
	const UnsignedInt h = Sage::instanceHash(rawName.c_str());
	std::map<unsigned long long, std::vector<const RA3ExperienceLevelTemplate *> >::const_iterator it =
		m_byTargetHash.find(makeTargetKey(game, h));
	return (it != m_byTargetHash.end() && !it->second.empty()) ? &it->second : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3ExperienceLevelTemplate *RA3ExperienceLevelStore::findNextLevel(const ThingTemplate *tmpl, Int currentRank, Bool isSinglePlayer) const
{
	const std::vector<const RA3ExperienceLevelTemplate *> *vec = findLevelsForTemplate(tmpl);
	if (!vec)
		return nullptr;
	const RA3ExperienceLevelTemplate *best = nullptr;
	Int bestRank = 0x7FFFFFFF;
	for (const RA3ExperienceLevelTemplate *cand : *vec)
	{
		if (!modeAllowsTemplate(cand, isSinglePlayer))
			continue;
		const Int r = cand->getRank();
		if (r > currentRank && r < bestRank)
		{
			bestRank = r;
			best = cand;
		}
	}
	return best;
}

//-------------------------------------------------------------------------------------------------
const RA3ExperienceLevelTemplate *RA3ExperienceLevelStore::findLevelByRank(const ThingTemplate *tmpl, Int rank, Bool isSinglePlayer) const
{
	const std::vector<const RA3ExperienceLevelTemplate *> *vec = findLevelsForTemplate(tmpl);
	if (!vec)
		return nullptr;
	for (const RA3ExperienceLevelTemplate *cand : *vec)
		if (cand->getRank() == rank && modeAllowsTemplate(cand, isSinglePlayer))
			return cand;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Int RA3ExperienceLevelStore::countContiguousRanks(const ThingTemplate *tmpl, Bool isSinglePlayer) const
{
	Int r = 0;
	while (findLevelByRank(tmpl, r + 1, isSinglePlayer) != nullptr)
		++r;
	return r;
}
