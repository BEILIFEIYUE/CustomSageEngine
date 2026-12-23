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
// RA3PlayerTechStoreTemplate.cpp -- Standalone 1:1 Red Alert 3 / Uprising
// PlayerTechStoreTemplate asset and store (0x484D7CF8).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameClient/RA3PlayerTechStoreTemplate.h"
#include "GameClient/RA3PurchasePlayerTechButtonTemplate.h"

#include "Common/SageAssetManager.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"

#include <cstring>

RA3PlayerTechStoreTemplateStore *TheRA3PlayerTechStoreTemplateStore = nullptr;

namespace
{

unsigned long long makeInstKey(Sage::Game game, UnsignedInt id)
{
	return ((unsigned long long)(unsigned)game << 32) | (unsigned long long)id;
}

UnsignedInt resolveRefSlotId(const Sage::Asset &a, UnsignedInt slot, const char *type)
{
	if (!a.data || static_cast<unsigned long long>(slot) + 4 > a.size)
		return 0;
	const UnsignedInt v = a.u32(slot);
	if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == Sage::hash(type))
		return a.refs[v - 1].instanceId;
	return v;
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3PlayerTechStoreTemplate::RA3PlayerTechStoreTemplate()
	: m_instanceId(0),
	  m_game(Sage::Game::RedAlert3),
	  m_factionIndex(-1)
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTechStoreTemplate::initFromAsset(const Sage::Asset &asset, Sage::Game game)
{
	if (!asset.data || asset.size < 16)
		return FALSE;

	m_game = game;
	m_instanceId = asset.instanceId;
	m_name = asset.instanceName();
	m_factionIndex = (Int)asset.u32(4);

	m_rowButtonIds.clear();
	m_rows.clear();

	const UnsignedInt rowCount = asset.u32(8);
	const UnsignedInt rowsAt = asset.u32(12);
	if (rowsAt && static_cast<unsigned long long>(rowsAt) + static_cast<unsigned long long>(rowCount) * 8 <= asset.size)
	{
		for (UnsignedInt r = 0; r < rowCount; ++r)
		{
			const UnsignedInt btnCount = asset.u32(rowsAt + r * 8);
			const UnsignedInt btnsAt = asset.u32(rowsAt + r * 8 + 4);
			if (!btnsAt || static_cast<unsigned long long>(btnsAt) + static_cast<unsigned long long>(btnCount) * 4 > asset.size)
				continue;
			std::vector<UnsignedInt> rowIds;
			for (UnsignedInt c = 0; c < btnCount; ++c)
			{
				const UnsignedInt btnId = resolveRefSlotId(asset, btnsAt + c * 4, "PurchasePlayerTechButtonTemplate");
				if (btnId != 0)
					rowIds.push_back(btnId);
			}
			if (!rowIds.empty())
				m_rowButtonIds.push_back(rowIds);
		}
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
RA3PlayerTechStoreTemplateStore::RA3PlayerTechStoreTemplateStore()
{
	memset(m_byGameFaction, 0, sizeof(m_byGameFaction));
}

//-------------------------------------------------------------------------------------------------
RA3PlayerTechStoreTemplateStore::~RA3PlayerTechStoreTemplateStore()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechStoreTemplateStore::clear()
{
	for (size_t i = 0; i < m_all.size(); ++i)
		delete m_all[i];
	m_all.clear();
	m_byGameAndId.clear();
	memset(m_byGameFaction, 0, sizeof(m_byGameFaction));
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechStoreTemplateStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	const Sage::Game game = mgr->game();
	const int gIdx = (game == Sage::Game::Uprising) ? 1 : 0;
	Sage::ScopedGame sg(game);

	for (const Sage::Asset *listed : mgr->database().all(Sage::hash("PlayerTechStoreTemplate")))
	{
		if (!listed)
			continue;
		const Sage::Asset *a = mgr->find(listed->typeId, listed->instanceId);
		if (!a || !a->data)
			continue;

		const unsigned long long gk = makeInstKey(game, a->instanceId);
		RA3PlayerTechStoreTemplate *st = nullptr;
		auto it = m_byGameAndId.find(gk);
		if (it != m_byGameAndId.end())
		{
			st = it->second;
		}
		else
		{
			st = new RA3PlayerTechStoreTemplate();
			m_all.push_back(st);
		}
		if (!st->initFromAsset(*a, game))
			continue;

		m_byGameAndId[gk] = st;
		if (st->m_factionIndex >= 0 && st->m_factionIndex <= 4 && !st->m_rowButtonIds.empty())
			m_byGameFaction[gIdx][st->m_factionIndex] = st;
	}
	resolveReferences();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechStoreTemplateStore::resolveReferences()
{
	if (!TheRA3PurchasePlayerTechButtonTemplateStore)
		return;
	for (size_t i = 0; i < m_all.size(); ++i)
	{
		RA3PlayerTechStoreTemplate *st = m_all[i];
		st->m_rows.clear();
		for (size_t r = 0; r < st->m_rowButtonIds.size(); ++r)
		{
			std::vector<const RA3PurchasePlayerTechButtonTemplate *> row;
			for (size_t c = 0; c < st->m_rowButtonIds[r].size(); ++c)
			{
				if (const RA3PurchasePlayerTechButtonTemplate *btn =
				        TheRA3PurchasePlayerTechButtonTemplateStore->findById(st->m_rowButtonIds[r][c], st->m_game))
				{
					row.push_back(btn);
				}
			}
			if (!row.empty())
				st->m_rows.push_back(row);
		}
	}
}

//-------------------------------------------------------------------------------------------------
const RA3PlayerTechStoreTemplate *RA3PlayerTechStoreTemplateStore::findByFactionIndex(Int factionIndex, Sage::Game game) const
{
	if (factionIndex < 0 || factionIndex > 4)
		return nullptr;
	const int gIdx = (game == Sage::Game::Uprising) ? 1 : 0;
	if (m_byGameFaction[gIdx][factionIndex])
		return m_byGameFaction[gIdx][factionIndex];
	return m_byGameFaction[1 - gIdx][factionIndex];
}

//-------------------------------------------------------------------------------------------------
const RA3PlayerTechStoreTemplate *RA3PlayerTechStoreTemplateStore::findByFactionName(const char *factionName) const
{
	if (!factionName || !*factionName)
		return nullptr;
	Sage::Game game = TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame();
	const char *base = factionName;
	if (Sage::isDualRauSide(factionName))
	{
		game = Sage::Game::Uprising;
		base = factionName + 3;
	}
	else if (_strnicmp(factionName, "FactionRAU", 10) == 0)
	{
		game = Sage::Game::Uprising;
		base = factionName + 10;
	}
	else if (_strnicmp(factionName, "Faction", 7) == 0)
	{
		base = factionName + 7;
	}

	Int idx = -1;
	if (_stricmp(base, "Allies") == 0)
		idx = 0;
	else if (_stricmp(base, "Soviet") == 0)
		idx = 1;
	else if (_stricmp(base, "Japan") == 0)
		idx = 2;
	else if (_stricmp(base, "Yuriko") == 0)
	{
		idx = 3;
		game = Sage::Game::Uprising;
	}
	else if (_stricmp(base, "Neutral") == 0)
	{
		idx = (game == Sage::Game::Uprising) ? 4 : 3;
	}

	return findByFactionIndex(idx, game);
}
