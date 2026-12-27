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
// RA3ObjectFilterAsset.cpp -- Standalone 1:1 Red Alert 3 / Uprising
// ObjectFilterAsset & Store (0x44A5973D).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3ObjectFilterAsset.h"

#include "Common/SageAssetManager.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"

RA3ObjectFilterAssetStore *TheRA3ObjectFilterAssetStore = nullptr;

namespace
{

unsigned long long makeInstKey(Sage::Game game, UnsignedInt id)
{
	return ((unsigned long long)(unsigned)game << 32) | (unsigned long long)id;
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool RA3ObjectFilterAsset::initFromAsset(const Sage::Asset &asset, Sage::Game game)
{
	if (!asset.data)
		return FALSE;
	Sage::ScopedGame sg(game);
	const Sage::TokenObject root = Sage::TokenObject::root(asset);
	if (!root.isStructure())
		return FALSE;
	m_game = game;
	m_instanceId = asset.instanceId;
	m_name = asset.instanceName();
	const Sage::TokenObject filterTok = root.object("Filter");
	if (filterTok.valid())
		m_filter.initFromTokenObject(filterTok, game);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
RA3ObjectFilterAssetStore::RA3ObjectFilterAssetStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3ObjectFilterAssetStore::~RA3ObjectFilterAssetStore()
{
	m_byKey.clear();
	m_byInstance.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectFilterAssetStore::init()
{
	m_byKey.clear();
	m_byInstance.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectFilterAssetStore::reset()
{
}

//-------------------------------------------------------------------------------------------------
void RA3ObjectFilterAssetStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr || !TheNameKeyGenerator)
		return;
	Sage::ScopedGame sg(mgr->game());
	const bool isDualSecondary = (TheRauAssetManager != nullptr && mgr == TheRauAssetManager);
	for (const Sage::Asset *a : mgr->database().all(Sage::hash("ObjectFilterAsset")))
	{
		if (!a || !a->data)
			continue;
		RA3ObjectFilterAsset entry;
		if (!entry.initFromAsset(*a, mgr->game()))
			continue;
		const std::string keyName = isDualSecondary
			? (std::string(Sage::dualTag()) + ":" + a->instanceName())
			: std::string(a->instanceName());
		const NameKeyType key = TheNameKeyGenerator->nameToKey(keyName.c_str());
		m_byKey[key] = entry;
		m_byInstance[makeInstKey(mgr->game(), a->instanceId)] = key;
	}
}

//-------------------------------------------------------------------------------------------------
const RA3ObjectFilterAsset *RA3ObjectFilterAssetStore::findByName(const AsciiString &name) const
{
	return findByName(name.str());
}

//-------------------------------------------------------------------------------------------------
const RA3ObjectFilterAsset *RA3ObjectFilterAssetStore::findByName(const char *name) const
{
	if (!name || !name[0] || !TheNameKeyGenerator)
		return nullptr;
	const NameKeyType key = TheNameKeyGenerator->nameToKey(name);
	std::map<NameKeyType, RA3ObjectFilterAsset>::const_iterator it = m_byKey.find(key);
	return it != m_byKey.end() ? &it->second : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3ObjectFilterAsset *RA3ObjectFilterAssetStore::findByInstanceId(UnsignedInt instanceId, Sage::Game game) const
{
	if (!instanceId)
		return nullptr;
	std::map<unsigned long long, NameKeyType>::const_iterator kit = m_byInstance.find(makeInstKey(game, instanceId));
	if (kit == m_byInstance.end())
		return nullptr;
	std::map<NameKeyType, RA3ObjectFilterAsset>::const_iterator it = m_byKey.find(kit->second);
	return it != m_byKey.end() ? &it->second : nullptr;
}
