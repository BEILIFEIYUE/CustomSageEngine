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
// RA3AttributeModifier.cpp -- Standalone 1:1 Red Alert 3 / Uprising
// AttributeModifier asset & Store (0xC5E07887).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3AttributeModifier.h"

#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageTokenized.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

RA3AttributeModifierStore *TheRA3AttributeModifierStore = nullptr;

namespace
{

unsigned long long makeInstKey(Sage::Game game, UnsignedInt id)
{
	return ((unsigned long long)(unsigned)game << 32) | (unsigned long long)id;
}

Int mapCanonicalRA3AttributeType(Int gameType)
{
	if (Sage::AttributeTypeNames == Sage::Enums::RedAlert3::AttributeTypeNames)
		return gameType;
	const char *name = Sage::enumName(Sage::AttributeTypeNames, gameType);
	if (!name)
		return gameType;
	if (strcmp(name, "KNOCKBACK_RESISTANCE") == 0)
		name = "RESIST_KNOCKBACK";
	if (strcmp(name, "SPECIAL_ABILTY_RANGE") == 0 || strcmp(name, "SPECIAL_ABILITY_RANGE") == 0)
		return RA3_ATTR_SPECIAL_ABILITY_RANGE;
	if (strcmp(name, "RADIATION_ARMOR") == 0)
		return RA3_ATTR_RADIATION_ARMOR;
	Int ra3 = -1;
	for (const Sage::EnumName *e = Sage::Enums::RedAlert3::AttributeTypeNames; e && e->name; ++e)
	{
		if (strcmp(e->name, name) == 0)
		{
			ra3 = e->value;
			break;
		}
	}
	return ra3 >= 0 ? ra3 : gameType;
}

RA3ArmorSetType mapCanonicalRA3ArmorSetType(Int rawArmorSet)
{
	if (rawArmorSet <= 0)
		return RA3_ARMORSET_INVALID;
	if (Sage::ArmorSetNames == Sage::Enums::RedAlert3::ArmorSetNames && rawArmorSet < (Int)RA3_ARMORSET_COUNT)
		return (RA3ArmorSetType)rawArmorSet;
	if (const char *name = Sage::enumName(Sage::ArmorSetNames, rawArmorSet))
	{
		const Int bit = RA3ArmorTemplateSet::flagFromName(name);
		if (bit > 0 && bit < (Int)RA3_ARMORSET_COUNT)
			return (RA3ArmorSetType)bit;
	}
	return RA3_ARMORSET_INVALID;
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3AttributeModifier::RA3AttributeModifier()
	: m_instanceId(0),
	  m_game(Sage::Game::RedAlert3),
	  m_category(RA3_ATTRMOD_CAT_NONE),
	  m_duration(0.0f),
	  m_removeWhenDisabledByTypes(0),
	  m_startFX(nullptr),
	  m_endFX(nullptr),
	  m_shader(nullptr),
	  m_stackingLimit(1),
	  m_armorSetType(RA3_ARMORSET_INVALID),
	  m_replaceInCategoryIfLongest(FALSE),
	  m_ignoreIfAnticategoryActive(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3AttributeModifier::initFromAsset(const Sage::Asset &asset, Sage::Game game, const char *keyName)
{
	if (!asset.data)
		return FALSE;
	Sage::ScopedGame sg(game);
	const Sage::TokenObject t = Sage::TokenObject::root(asset);
	if (!t.isStructure())
		return FALSE;

	m_game = game;
	m_instanceId = asset.instanceId;
	m_name = (keyName && keyName[0]) ? keyName : asset.instanceName();
	m_category = t.getInt("Category", 0);
	m_duration = t.getFloat("Duration", 0.0f);
	m_removeWhenDisabledByTypes = t.has("RemoveWhenDisabledByTypes") ? t.getU32("RemoveWhenDisabledByTypes") : 0u;
	m_startFX = t.getRef("StartFX");
	m_endFX = t.getRef("EndFX");
	m_shader = t.has("Shader") ? t.getRef("Shader") : nullptr;

	auto readFlagWords = [&](const char *field, unsigned wordCount, const Sage::EnumName *names, std::vector<UnsignedInt> &dst)
	{
		dst.clear();
		if (!t.has(field))
			return;
		const std::vector<uint32_t> w = t.getFlags(field, wordCount, names);
		dst.reserve(w.size());
		for (uint32_t v : w)
			dst.push_back((UnsignedInt)v);
	};
	readFlagWords("ModelConditionsSet", Sage::ModelConditionWords, Sage::ModelConditionNames, m_modelConditionsSet);
	readFlagWords("ModelConditionsClear", Sage::ModelConditionWords, Sage::ModelConditionNames, m_modelConditionsClear);
	readFlagWords("ObjectStatusToSet", Sage::ObjectStatusWords, Sage::ObjectStatusNames, m_objectStatusToSet);

	m_stackingLimit = t.getU32("StackingLimit", 1u);
	m_armorSetType = mapCanonicalRA3ArmorSetType(t.getInt("ArmorSetType", 0));
	m_replaceInCategoryIfLongest = t.getBool("ReplaceInCategoryIfLongest", false) ? TRUE : FALSE;
	m_ignoreIfAnticategoryActive = t.getBool("IgnoreIfAnticategoryActive", false) ? TRUE : FALSE;

	m_modifiers.clear();
	for (const Sage::TokenObject &m : t.list("Modifier"))
	{
		Entry entry;
		entry.gameType = m.getInt("Type", 0);
		entry.type = mapCanonicalRA3AttributeType(entry.gameType);
		entry.value = m.getFloat("Value", 1.0f);
		m_modifiers.push_back(entry);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3AttributeModifier::getDurationFrames(Bool truncFrames) const
{
	if (!truncFrames)
	{
		if (m_duration <= 0.0f)
			return 0u;
		const Int f = (Int)ceilf(m_duration * LOGICFRAMES_PER_SECOND - 0.001f);
		return f > 0 ? (UnsignedInt)f : 1u;
	}
	if (m_duration <= 0.0f)
		return 0u;
	const Real scaled = (Real)LOGICFRAMES_PER_SECOND * m_duration;
	const Int f = (Int)scaled;
	return f > 0 ? (UnsignedInt)f : 0u;
}

//-------------------------------------------------------------------------------------------------
RA3AttributeModifierStore::RA3AttributeModifierStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3AttributeModifierStore::~RA3AttributeModifierStore()
{
	m_byKey.clear();
	m_byInstance.clear();
	m_missing.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierStore::init()
{
	m_byKey.clear();
	m_byInstance.clear();
	m_missing.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierStore::reset()
{
}

//-------------------------------------------------------------------------------------------------
void RA3AttributeModifierStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	Sage::ScopedGame sg(mgr->game());
	const bool isDualSecondary = (TheRauAssetManager != nullptr && mgr == TheRauAssetManager);
	for (const Sage::Asset *a : mgr->database().all(Sage::hash("AttributeModifier")))
	{
		if (!a || !a->data)
			continue;
		const char *instName = a->instanceName();
		char hashBuf[16];
		snprintf(hashBuf, sizeof(hashBuf), "#%08X", (unsigned)a->instanceId);
		const std::string primaryKey = isDualSecondary
			? (std::string(Sage::dualTag()) + ":" + (instName && instName[0] ? instName : hashBuf))
			: std::string(instName && instName[0] ? instName : hashBuf);

		RA3AttributeModifier mod;
		if (!mod.initFromAsset(*a, mgr->game(), primaryKey.c_str()))
			continue;
		m_byKey[primaryKey] = mod;
		m_byInstance[makeInstKey(mgr->game(), a->instanceId)] = primaryKey;

		const std::string hashKey = isDualSecondary ? (std::string(Sage::dualTag()) + ":" + hashBuf) : std::string(hashBuf);
		if (hashKey != primaryKey)
			m_byKey[hashKey] = mod;
	}
	m_missing.clear();
}

//-------------------------------------------------------------------------------------------------
const RA3AttributeModifier *RA3AttributeModifierStore::findModifier(const AsciiString &name)
{
	return findModifier(name.str());
}

//-------------------------------------------------------------------------------------------------
const RA3AttributeModifier *RA3AttributeModifierStore::findModifier(const char *name)
{
	if (!name || !name[0])
		return nullptr;
	const std::string key(name);
	std::map<std::string, RA3AttributeModifier>::const_iterator it = m_byKey.find(key);
	if (it != m_byKey.end())
		return &it->second;
	if (m_missing.count(key))
		return nullptr;

	const bool rau = (TheRauAssetManager != nullptr && Sage::isDualDrawTag(key.c_str()));
	SageAssetManager *mgr = rau ? TheRauAssetManager : TheSageAssetManager;
	if (!mgr)
		return nullptr;

	Sage::ScopedGame sg(mgr->game());
	const std::string raw = rau ? key.substr(4) : key;
	const Sage::Asset *a = (raw.size() == 9 && raw[0] == '#')
		? mgr->find(Sage::hash("AttributeModifier"), (UnsignedInt)strtoul(raw.c_str() + 1, nullptr, 16))
		: mgr->find("AttributeModifier", raw.c_str());
	RA3AttributeModifier mod;
	if (!a || !mod.initFromAsset(*a, mgr->game(), key.c_str()))
	{
		m_missing.insert(key);
		return nullptr;
	}
	m_byInstance[makeInstKey(mgr->game(), a->instanceId)] = key;
	return &(m_byKey[key] = mod);
}

//-------------------------------------------------------------------------------------------------
const RA3AttributeModifier *RA3AttributeModifierStore::findByInstanceId(UnsignedInt instanceId, Sage::Game game)
{
	if (!instanceId)
		return nullptr;
	std::map<unsigned long long, std::string>::const_iterator kit = m_byInstance.find(makeInstKey(game, instanceId));
	if (kit != m_byInstance.end())
	{
		std::map<std::string, RA3AttributeModifier>::const_iterator it = m_byKey.find(kit->second);
		if (it != m_byKey.end())
			return &it->second;
	}
	char hashBuf[24];
	if (TheRauAssetManager != nullptr && game == TheRauAssetManager->game() && TheSageAssetManager && game != TheSageAssetManager->game())
		snprintf(hashBuf, sizeof(hashBuf), "%s:#%08X", Sage::dualTag(), (unsigned)instanceId);
	else
		snprintf(hashBuf, sizeof(hashBuf), "#%08X", (unsigned)instanceId);
	return findModifier(hashBuf);
}
