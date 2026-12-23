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
// RA3PurchasePlayerTechButtonTemplate.cpp -- Standalone 1:1 Red Alert 3 /
// Uprising PurchasePlayerTechButtonTemplate asset and store (0x5D65A2E0).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameClient/RA3PurchasePlayerTechButtonTemplate.h"
#include "GameLogic/RA3PlayerTech.h"

#include "Common/SageAssetManager.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"

RA3PurchasePlayerTechButtonTemplateStore *TheRA3PurchasePlayerTechButtonTemplateStore = nullptr;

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

std::string readAssetStringAt(const Sage::Asset &a, UnsignedInt slot)
{
	if (!a.data || static_cast<unsigned long long>(slot) + 8 > a.size)
		return std::string();
	const UnsignedInt len = a.u32(slot);
	const UnsignedInt at = a.u32(slot + 4);
	if (!at || static_cast<unsigned long long>(at) + len > a.size)
		return std::string();
	return std::string(reinterpret_cast<const char *>(a.data) + at, len);
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3PurchasePlayerTechButtonTemplate::RA3PurchasePlayerTechButtonTemplate()
	: m_instanceId(0),
	  m_game(Sage::Game::RedAlert3),
	  m_playerTechId(0),
	  m_playerTech(nullptr),
	  m_hasStateData(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3PurchasePlayerTechButtonTemplate::initFromAsset(const Sage::Asset &asset, Sage::Game game)
{
	if (!asset.data || asset.size < 12)
		return FALSE;

	SageAssetManager *mgr = (game == Sage::Game::Uprising && TheRauAssetManager) ? TheRauAssetManager : TheSageAssetManager;
	m_game = game;
	m_instanceId = asset.instanceId;
	m_name = asset.instanceName();
	m_playerTechId = resolveRefSlotId(asset, 4, "PlayerTech");
	m_hasStateData = FALSE;
	m_image.clear();
	m_title.clear();
	m_description.clear();
	m_typeDescription.clear();

	const UnsignedInt stateId = resolveRefSlotId(asset, 8, "ButtonSingleStateData");
	const Sage::Asset *stateAsset = (stateId && mgr) ? mgr->find(Sage::hash("ButtonSingleStateData"), stateId) : nullptr;
	if (!stateAsset && stateId)
		stateAsset = SageAssetManager::findAny(Sage::hash("ButtonSingleStateData"), stateId);
	if (stateAsset && stateAsset->data && stateAsset->size >= 32)
	{
		const UnsignedInt imgId = resolveRefSlotId(*stateAsset, 4, "PackedTextureImage");
		const Sage::Asset *imgAsset = (imgId && mgr) ? mgr->find(Sage::hash("PackedTextureImage"), imgId) : nullptr;
		if (!imgAsset && imgId)
			imgAsset = SageAssetManager::findAny(Sage::hash("PackedTextureImage"), imgId);
		if (imgAsset)
			m_image = imgAsset->instanceName();
		m_title = readAssetStringAt(*stateAsset, 8);
		m_description = readAssetStringAt(*stateAsset, 16);
		m_typeDescription = readAssetStringAt(*stateAsset, 24);
		m_hasStateData = TRUE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
RA3PurchasePlayerTechButtonTemplateStore::RA3PurchasePlayerTechButtonTemplateStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3PurchasePlayerTechButtonTemplateStore::~RA3PurchasePlayerTechButtonTemplateStore()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3PurchasePlayerTechButtonTemplateStore::clear()
{
	for (size_t i = 0; i < m_all.size(); ++i)
		delete m_all[i];
	m_all.clear();
	m_byGameAndId.clear();
	m_byTech.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3PurchasePlayerTechButtonTemplateStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	const Sage::Game game = mgr->game();
	Sage::ScopedGame sg(game);

	for (const Sage::Asset *listed : mgr->database().all(Sage::hash("PurchasePlayerTechButtonTemplate")))
	{
		if (!listed)
			continue;
		const Sage::Asset *a = mgr->find(listed->typeId, listed->instanceId);
		if (!a || !a->data)
			continue;

		const unsigned long long gk = makeInstKey(game, a->instanceId);
		RA3PurchasePlayerTechButtonTemplate *btn = nullptr;
		auto it = m_byGameAndId.find(gk);
		if (it != m_byGameAndId.end())
		{
			btn = it->second;
		}
		else
		{
			btn = new RA3PurchasePlayerTechButtonTemplate();
			m_all.push_back(btn);
		}
		if (btn->initFromAsset(*a, game))
			m_byGameAndId[gk] = btn;
	}
	resolveReferences();
}

//-------------------------------------------------------------------------------------------------
void RA3PurchasePlayerTechButtonTemplateStore::resolveReferences()
{
	m_byTech.clear();
	if (!TheRA3PlayerTechStore)
		return;
	for (size_t i = 0; i < m_all.size(); ++i)
	{
		RA3PurchasePlayerTechButtonTemplate *btn = m_all[i];
		btn->m_playerTech = TheRA3PlayerTechStore->findPlayerTechById(btn->m_playerTechId, btn->m_game);
		if (btn->m_playerTech)
			m_byTech[btn->m_playerTech] = btn;
	}
}

//-------------------------------------------------------------------------------------------------
const RA3PurchasePlayerTechButtonTemplate *RA3PurchasePlayerTechButtonTemplateStore::findById(UnsignedInt instanceId, Sage::Game game) const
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

//-------------------------------------------------------------------------------------------------
const RA3PurchasePlayerTechButtonTemplate *RA3PurchasePlayerTechButtonTemplateStore::findByPlayerTech(const RA3PlayerTech *tech) const
{
	if (!tech)
		return nullptr;
	auto it = m_byTech.find(tech);
	return it != m_byTech.end() ? it->second : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3PurchasePlayerTechButtonTemplate *RA3PurchasePlayerTechButtonTemplateStore::findByPlayerTechName(const char *techName, Sage::Game game) const
{
	if (!techName || !TheRA3PlayerTechStore)
		return nullptr;
	return findByPlayerTech(TheRA3PlayerTechStore->findPlayerTech(techName, game));
}
