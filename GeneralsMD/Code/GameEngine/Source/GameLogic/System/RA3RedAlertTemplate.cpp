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
// RA3RedAlertTemplate.cpp -- Standalone 1:1 Red Alert 3 / Uprising
// RedAlertTemplate asset and store (0xF6D753D1).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3RedAlertTemplate.h"

#include "Common/SageAssetManager.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/SageXmlView.h"

RA3RedAlertTemplateStore *TheRA3RedAlertTemplateStore = nullptr;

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

AsciiString resolveSimplePtrRefName(const Sage::TokenObject &tok, const char *field, const char *type,
                                    SageAssetManager *mgr, bool addModPrefix)
{
	if (!tok.has(field) || !tok.asset())
		return AsciiString::TheEmptyString;
	const Sage::Asset *a = tok.getRef(field);
	if (!a && mgr)
	{
		const UnsignedInt ptrOff = tok.asset()->u32(tok.offset(field));
		const UnsignedInt id = ptrOff ? resolveRefSlotId(*tok.asset(), ptrOff, type) : resolveRefSlotId(*tok.asset(), tok.offset(field), type);
		if (id)
			a = mgr->find(Sage::hash(type), id);
	}
	if (!a)
		return AsciiString::TheEmptyString;
	if (addModPrefix)
		return AsciiString(Sage::modifierName(a->instanceName()).c_str());
	return AsciiString(a->instanceName());
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3RedAlertTemplate::RA3RedAlertTemplate()
	: m_instanceId(0),
	  m_game(Sage::Game::RedAlert3),
	  m_orangeAreaThreatThreshold(0.0f),
	  m_redAreaThreatThreshold(0.0f),
	  m_maxAllowedThreat(0.0f),
	  m_killThreatMultiplier(0.0f),
	  m_deathThreatMultiplier(0.0f),
	  m_buildingDamagePerSecond(0.0f),
	  m_updatedBuildingDamagePerSecond(0.0f),
	  m_buildingDamageIncreaseTime(0.0f),
	  m_maxDepositChunkSize(100),
	  m_disableNonRepairability(FALSE),
	  m_disableStructureBuilding(FALSE),
	  m_showAllUnitsAndStructures(FALSE)
{
	for (int i = 0; i < 3; ++i)
	{
		m_threatDecayPerSecond[i] = 0.0f;
		m_techPointMultiplier[i] = 1.0f;
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3RedAlertTemplate::initFromAsset(const Sage::Asset &asset, Sage::Game game)
{
	if (!asset.data)
		return FALSE;

	Sage::ScopedGame sg(game);
	const Sage::TokenObject ra = Sage::TokenObject::root(asset);
	if (!ra.isStructure())
		return FALSE;

	SageAssetManager *mgr = (game == Sage::Game::Uprising && TheRauAssetManager) ? TheRauAssetManager : TheSageAssetManager;

	m_game = game;
	m_instanceId = asset.instanceId;
	m_name = asset.instanceName();

	m_orangeAreaThreatThreshold = (Real)ra.getU32("OrangeAreaThreatThreshold", 0);
	m_redAreaThreatThreshold = (Real)ra.getU32("RedAreaThreatThreshold", 0);
	m_maxAllowedThreat = (Real)ra.getU32("MaxAllowedThreat", 0);
	m_killThreatMultiplier = ra.getFloat("KillThreatMultiplier", 0.0f);
	m_deathThreatMultiplier = ra.getFloat("DeathThreatMultiplier", 0.0f);

	m_threatDecayPerSecond[0] = (Real)ra.getU32("YellowAreaThreatDecayPerSecond", 0);
	m_threatDecayPerSecond[1] = (Real)ra.getU32("OrangeAreaThreatDecayPerSecond", 0);
	m_threatDecayPerSecond[2] = (Real)ra.getU32("RedAreaThreatDecayPerSecond", 0);

	m_techPointMultiplier[0] = ra.getFloat("YellowAlertTechPointMultiplier", 1.0f);
	m_techPointMultiplier[1] = ra.getFloat("OrangeAlertTechPointMultiplier", 1.0f);
	m_techPointMultiplier[2] = ra.getFloat("RedAlertTechPointMultiplier", 1.0f);

	m_buildingDamagePerSecond = (Real)ra.getU32("RedAlertBuildingDamagePerSecond", 0);
	m_updatedBuildingDamagePerSecond = (Real)ra.getU32("RedAlertUpdatedBuildingDamagePerSecond", 0);
	m_buildingDamageIncreaseTime = ra.getFloat("RedAlertBuildingDamageIncreaseTime", 0.0f);

	m_evaInitiateOwner = resolveSimplePtrRefName(ra, "EvaEventToPlayOnRedAlertInitiateOwner", "EvaEvent", mgr, false);
	m_evaInitiateAlly = resolveSimplePtrRefName(ra, "EvaEventToPlayOnRedAlertInitiateAlly", "EvaEvent", mgr, false);
	m_evaInitiateEnemy = resolveSimplePtrRefName(ra, "EvaEventToPlayOnRedAlertInitiateEnemy", "EvaEvent", mgr, false);

	m_maxDepositChunkSize = ra.has("MaxDepositChunkSize") ? ra.getU32("MaxDepositChunkSize", 100) : 100;

	m_areaEffects[0] = resolveSimplePtrRefName(ra, "YellowAreaEffect", "AttributeModifier", mgr, true);
	m_areaEffects[1] = resolveSimplePtrRefName(ra, "OrangeAreaEffect", "AttributeModifier", mgr, true);
	m_areaEffects[2] = resolveSimplePtrRefName(ra, "RedAreaEffect", "AttributeModifier", mgr, true);
	m_redAlertEffect = resolveSimplePtrRefName(ra, "RedAlertEffect", "AttributeModifier", mgr, true);

	m_disableNonRepairability = ra.getBool("DisableNonRepairability", false) ? TRUE : FALSE;
	m_disableStructureBuilding = ra.getBool("RedAlertDisableStructureBuilding", false) ? TRUE : FALSE;
	m_showAllUnitsAndStructures = ra.getBool("RedAlertShowAllUnitsAndStructures", false) ? TRUE : FALSE;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
RA3RedAlertTemplateStore::RA3RedAlertTemplateStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3RedAlertTemplateStore::~RA3RedAlertTemplateStore()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertTemplateStore::clear()
{
	for (size_t i = 0; i < m_all.size(); ++i)
		delete m_all[i];
	m_all.clear();
	m_byGameAndId.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertTemplateStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	const Sage::Game game = mgr->game();
	Sage::ScopedGame sg(game);

	for (const Sage::Asset *listed : mgr->database().all(Sage::hash("RedAlertTemplate")))
	{
		if (!listed)
			continue;
		const Sage::Asset *a = mgr->find(listed->typeId, listed->instanceId);
		if (!a || !a->data)
			continue;

		const unsigned long long gk = makeInstKey(game, a->instanceId);
		RA3RedAlertTemplate *tmpl = nullptr;
		auto it = m_byGameAndId.find(gk);
		if (it != m_byGameAndId.end())
		{
			tmpl = it->second;
		}
		else
		{
			tmpl = new RA3RedAlertTemplate();
			m_all.push_back(tmpl);
		}
		if (tmpl->initFromAsset(*a, game))
			m_byGameAndId[gk] = tmpl;
	}
}

//-------------------------------------------------------------------------------------------------
const RA3RedAlertTemplate *RA3RedAlertTemplateStore::findTemplateById(UnsignedInt instanceId, Sage::Game game) const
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
const RA3RedAlertTemplate *RA3RedAlertTemplateStore::findTemplate(const char *name, Sage::Game game) const
{
	if (!name || !*name)
		return nullptr;
	const std::string stripped = Sage::stripDefinitionPrefix(name);
	return findTemplateById(Sage::instanceHash(stripped.c_str()), game);
}
