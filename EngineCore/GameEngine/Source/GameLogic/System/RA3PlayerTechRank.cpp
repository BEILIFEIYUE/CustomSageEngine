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
// RA3PlayerTechRank.cpp -- Standalone 1:1 Red Alert 3 / Uprising
// PlayerTechRank asset and store (0x6B7227C2).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3PlayerTechRank.h"
#include "GameLogic/RA3PlayerTech.h"

#include "Common/SageAssetManager.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/SageXmlView.h"

RA3PlayerTechRankStore *TheRA3PlayerTechRankStore = nullptr;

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
RA3PlayerTechRank::RA3PlayerTechRank()
	: m_instanceId(0),
	  m_game(Sage::Game::RedAlert3),
	  m_experiencePointsToNextRank(0),
	  m_techPointsGranted(0)
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTechRank::initFromAsset(const Sage::Asset &asset, Sage::Game game)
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
	m_experiencePointsToNextRank = tok.getU32("ExperiencePointsToNextRank", 0);
	m_techPointsGranted = tok.getU32("TechPointsGranted", 0);

	m_techGrantedIds.clear();
	m_techGranted.clear();
	for (uint32_t off : tok.valueList("TechGranted"))
	{
		const UnsignedInt tid = resolveRefSlotId(asset, off, "PlayerTech");
		if (tid != 0)
			m_techGrantedIds.push_back(tid);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
RA3PlayerTechRankStore::RA3PlayerTechRankStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3PlayerTechRankStore::~RA3PlayerTechRankStore()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechRankStore::clear()
{
	for (size_t i = 0; i < m_all.size(); ++i)
		delete m_all[i];
	m_all.clear();
	m_byGameAndId.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechRankStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	const Sage::Game game = mgr->game();
	Sage::ScopedGame sg(game);

	for (const Sage::Asset *listed : mgr->database().all(Sage::hash("PlayerTechRank")))
	{
		if (!listed)
			continue;
		const Sage::Asset *a = mgr->find(listed->typeId, listed->instanceId);
		if (!a || !a->data)
			continue;

		const unsigned long long gk = makeInstKey(game, a->instanceId);
		RA3PlayerTechRank *rank = nullptr;
		auto it = m_byGameAndId.find(gk);
		if (it != m_byGameAndId.end())
		{
			rank = it->second;
		}
		else
		{
			rank = new RA3PlayerTechRank();
			m_all.push_back(rank);
		}
		if (rank->initFromAsset(*a, game))
			m_byGameAndId[gk] = rank;
	}
	resolveTechReferences();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechRankStore::resolveTechReferences()
{
	if (!TheRA3PlayerTechStore)
		return;
	for (size_t i = 0; i < m_all.size(); ++i)
	{
		RA3PlayerTechRank *r = m_all[i];
		r->m_techGranted.clear();
		for (size_t k = 0; k < r->m_techGrantedIds.size(); ++k)
		{
			if (const RA3PlayerTech *t = TheRA3PlayerTechStore->findPlayerTechById(r->m_techGrantedIds[k], r->m_game))
				r->m_techGranted.push_back(t);
		}
	}
}

//-------------------------------------------------------------------------------------------------
const RA3PlayerTechRank *RA3PlayerTechRankStore::findRankById(UnsignedInt instanceId, Sage::Game game) const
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
const RA3PlayerTechRank *RA3PlayerTechRankStore::findRank(const char *name, Sage::Game game) const
{
	if (!name || !*name)
		return nullptr;
	const std::string stripped = Sage::stripDefinitionPrefix(name);
	return findRankById(Sage::instanceHash(stripped.c_str()), game);
}
