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
// RA3PlayerTechUpgradeBinding.cpp -- Standalone 1:1 Red Alert 3 / Uprising
// PlayerTechUpgradeBinding asset and store (0x7F96D96D).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3PlayerTechUpgradeBinding.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3UpgradeTemplate.h"

#include "Common/SageAssetManager.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/SageXmlView.h"

RA3PlayerTechUpgradeBindingStore *TheRA3PlayerTechUpgradeBindingStore = nullptr;

namespace
{

unsigned long long makeInstKey(Sage::Game game, UnsignedInt id)
{
	return ((unsigned long long)(unsigned)game << 32) | (unsigned long long)id;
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
RA3PlayerTechUpgradeBinding::RA3PlayerTechUpgradeBinding()
	: m_instanceId(0),
	  m_game(Sage::Game::RedAlert3)
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTechUpgradeBinding::initFromAsset(const Sage::Asset &asset, Sage::Game game)
{
	if (!asset.data)
		return FALSE;
	Sage::ScopedGame sg(game);
	const Sage::TokenObject tok = Sage::TokenObject::root(asset);
	if (!tok.isStructure())
		return FALSE;

	m_game = game;
	m_instanceId = asset.instanceId;
	m_name = asset.instanceName();
	m_entries.clear();

	for (const Sage::TokenObject &b : tok.list("Binding"))
	{
		Entry e;
		e.techId = resolveRefSlotId(asset, b.offset("TechDependency"), "PlayerTech");
		e.upgradeId = resolveRefSlotId(asset, b.offset("UpgradeToGrant"), "UpgradeTemplate");
		if (e.techId != 0 && e.upgradeId != 0)
			m_entries.push_back(e);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
RA3PlayerTechUpgradeBindingStore::RA3PlayerTechUpgradeBindingStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3PlayerTechUpgradeBindingStore::~RA3PlayerTechUpgradeBindingStore()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechUpgradeBindingStore::clear()
{
	for (size_t i = 0; i < m_all.size(); ++i)
		delete m_all[i];
	m_all.clear();
	m_byGameAndId.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechUpgradeBindingStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	const Sage::Game game = mgr->game();
	Sage::ScopedGame sg(game);

	for (const Sage::Asset *listed : mgr->database().all(Sage::hash("PlayerTechUpgradeBinding")))
	{
		if (!listed)
			continue;
		const Sage::Asset *a = mgr->find(listed->typeId, listed->instanceId);
		if (!a || !a->data)
			continue;

		const unsigned long long gk = makeInstKey(game, a->instanceId);
		RA3PlayerTechUpgradeBinding *bind = nullptr;
		auto it = m_byGameAndId.find(gk);
		if (it != m_byGameAndId.end())
		{
			bind = it->second;
		}
		else
		{
			bind = new RA3PlayerTechUpgradeBinding();
			m_all.push_back(bind);
		}
		if (bind->initFromAsset(*a, game))
			m_byGameAndId[gk] = bind;
	}
	resolveReferences();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechUpgradeBindingStore::resolveReferences()
{
	for (size_t i = 0; i < m_all.size(); ++i)
	{
		RA3PlayerTechUpgradeBinding *b = m_all[i];
		for (size_t k = 0; k < b->m_entries.size(); ++k)
		{
			RA3PlayerTechUpgradeBinding::Entry &e = b->m_entries[k];
			if (TheRA3PlayerTechStore)
				e.tech = TheRA3PlayerTechStore->findPlayerTechById(e.techId, b->m_game);
			if (TheRA3UpgradeCenter)
				e.upgrade = TheRA3UpgradeCenter->findUpgradeById(e.upgradeId, b->m_game);
		}
	}
}

//-------------------------------------------------------------------------------------------------
const RA3PlayerTechUpgradeBinding *RA3PlayerTechUpgradeBindingStore::findBindingById(UnsignedInt instanceId, Sage::Game game) const
{
	if (!instanceId)
		return nullptr;
	auto it = m_byGameAndId.find(makeInstKey(game, instanceId));
	if (it != m_byGameAndId.end())
		return it->second;
	const Sage::Game alt = (game == Sage::Game::Uprising) ? Sage::Game::RedAlert3 : Sage::Game::Uprising;
	it = m_byGameAndId.find(makeInstKey(alt, instanceId));
	return it != m_byGameAndId.end() ? it->second : nullptr;
}
