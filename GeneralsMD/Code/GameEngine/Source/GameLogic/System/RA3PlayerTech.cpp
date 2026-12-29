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
// RA3PlayerTech.cpp -- Standalone 1:1 Red Alert 3 / Uprising PlayerTech asset
// and store (0x7F0818D9).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3PlayerTech.h"

#include "Common/SageAssetManager.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/SageXmlView.h"

#include <algorithm>
#include <cctype>
#include <cstring>

RA3PlayerTechStore *TheRA3PlayerTechStore = nullptr;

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

} // namespace

//-------------------------------------------------------------------------------------------------
RA3PlayerTech::RA3PlayerTech()
	: m_nameKey(NAMEKEY_INVALID),
	  m_uniqueIndex(0),
	  m_instanceId(0),
	  m_game(Sage::Game::RedAlert3),
	  m_techPointsRequired(0),
	  m_grantFXId(0)
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTech::initFromAsset(const Sage::Asset &asset, Sage::Game game, const char *engineKeyName)
{
	if (!asset.data)
		return FALSE;

	Sage::ScopedGame sg(game);
	const Sage::TokenObject tok = Sage::TokenObject::root(asset);
	if (!tok.isStructure())
		return FALSE;

	m_game = game;
	m_instanceId = asset.instanceId;
	m_rawName = asset.instanceName();
	if (engineKeyName && *engineKeyName)
		m_name = engineKeyName;
	else
		m_name = (Sage::definitionPrefix() + asset.instanceName()).c_str();
	m_nameKey = TheNameKeyGenerator ? TheNameKeyGenerator->nameToKey(m_name) : NAMEKEY_INVALID;

	m_techPointsRequired = tok.getU32("TechPointsRequired", 0);
	m_grantFXId = 0;
	m_grantFXName.clear();
	if (tok.has("GrantFX"))
	{
		m_grantFXId = resolveRefSlotId(asset, tok.offset("GrantFX"), "FXList");
		if (m_grantFXId != 0)
		{
			SageAssetManager *mgr = SageAssetManager::forGame(game);
			if (mgr)
			{
				if (const Sage::Asset *fx = mgr->find(Sage::hash("FXList"), m_grantFXId))
					m_grantFXName = fx->instanceName();
			}
		}
	}

	m_techDependencyIds.clear();
	m_techDependencies.clear();
	for (uint32_t off : tok.valueList("TechDependency"))
	{
		const UnsignedInt depId = resolveRefSlotId(asset, off, "PlayerTech");
		if (depId != 0)
			m_techDependencyIds.push_back(depId);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
RA3PlayerTechStore::RA3PlayerTechStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3PlayerTechStore::~RA3PlayerTechStore()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechStore::clear()
{
	for (size_t i = 0; i < m_all.size(); ++i)
		delete m_all[i];
	m_all.clear();
	m_byLowerName.clear();
	m_byKey.clear();
	m_byGameAndId.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	const Sage::Game game = mgr->game();
	Sage::ScopedGame sg(game);
	const std::string prefix = Sage::definitionPrefix();

	for (const Sage::Asset *listed : mgr->database().all(Sage::hash("PlayerTech")))
	{
		if (!listed)
			continue;
		const Sage::Asset *a = mgr->find(listed->typeId, listed->instanceId);
		if (!a || !a->data)
			continue;

		const std::string engName = prefix + a->instanceName();
		const unsigned long long gk = makeInstKey(game, a->instanceId);
		RA3PlayerTech *tech = nullptr;
		auto itExisting = m_byGameAndId.find(gk);
		if (itExisting != m_byGameAndId.end())
		{
			tech = itExisting->second;
		}
		else
		{
			tech = new RA3PlayerTech();
			tech->m_uniqueIndex = (UnsignedInt)(m_all.size() + 1);
			m_all.push_back(tech);
		}

		if (!tech->initFromAsset(*a, game, engName.c_str()))
			continue;

		m_byGameAndId[gk] = tech;
		m_byLowerName[toLowerStr(engName.c_str())] = tech;
		const std::string rawLower = toLowerStr(a->instanceName());
		if (m_byLowerName.find(rawLower) == m_byLowerName.end() || mgr != TheRauAssetManager)
			m_byLowerName[rawLower] = tech;
		if (tech->m_nameKey != NAMEKEY_INVALID)
			m_byKey[tech->m_nameKey] = tech;
	}

	resolveDependencies();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechStore::resolveDependencies()
{
	for (size_t i = 0; i < m_all.size(); ++i)
	{
		RA3PlayerTech *tech = m_all[i];
		tech->m_techDependencies.clear();
		for (size_t d = 0; d < tech->m_techDependencyIds.size(); ++d)
		{
			const RA3PlayerTech *dep = findPlayerTechById(tech->m_techDependencyIds[d], tech->m_game);
			if (dep)
				tech->m_techDependencies.push_back(dep);
		}
	}
}

//-------------------------------------------------------------------------------------------------
const RA3PlayerTech *RA3PlayerTechStore::findPlayerTechById(UnsignedInt instanceId, Sage::Game game) const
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
const RA3PlayerTech *RA3PlayerTechStore::findPlayerTechByKey(NameKeyType key) const
{
	if (key == NAMEKEY_INVALID)
		return nullptr;
	auto it = m_byKey.find(key);
	if (it != m_byKey.end())
		return it->second;
	if (TheNameKeyGenerator)
		return findPlayerTech(TheNameKeyGenerator->keyToName(key).str());
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3PlayerTech *RA3PlayerTechStore::findPlayerTechByUniqueIndex(UnsignedInt index) const
{
	if (index == 0 || index > m_all.size())
		return nullptr;
	return m_all[index - 1];
}

//-------------------------------------------------------------------------------------------------
const RA3PlayerTech *RA3PlayerTechStore::findPlayerTech(const char *name, Sage::Game preferredGame) const
{
	if (!name || !*name)
		return nullptr;
	if (Sage::isDualEngineName(name))
		preferredGame = Sage::dualGame();

	const std::string low = toLowerStr(name);
	auto it = m_byLowerName.find(low);
	if (it != m_byLowerName.end())
	{
		if (it->second->getGame() == preferredGame || !Sage::isDualRauMode())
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

	const UnsignedInt h = Sage::instanceHash(stripped.c_str());
	return findPlayerTechById(h, preferredGame);
}
