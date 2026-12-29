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
// RA3LogicCommandSet.cpp -- Standalone 1:1 Red Alert 3 / Uprising
// LogicCommandSet asset & store (AssetTypeLogicCommandSet.xsd, 0xEC066D65).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3LogicCommandSet.h"

#include "Common/LogicSwitch.h"
#include "Common/SageTextCase.h"
#include "Common/SageAssetManager.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3UpgradeTemplate.h"

#include <cctype>
#include <cstring>

RA3LogicCommandSetStore *TheRA3LogicCommandSetStore = nullptr;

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

const char *stripCommandSetPrefix(const char *name, Bool *outIsRau)
{
	if (outIsRau)
		*outIsRau = FALSE;
	if (!name)
		return "";
	const char *old = GGC_LOGIC_ENV("GGC_CC3_LOGIC_CMD_ENUM_OLD");
	const bool sage2Paths = Sage::sage2PathsOn();
	if ((Sage::tiberiumGame() && !(old != nullptr && old[0] == '1')) || sage2Paths)
	{
		if (_strnicmp(name, "CC3CS_", 6) == 0)
			return name + 6;
		if (_strnicmp(name, "KWCS_", 5) == 0)
			return name + 5;
		if (_strnicmp(name, "CC3_", 4) == 0)
			return name + 4;
		if (_strnicmp(name, "KW_", 3) == 0)
			return name + 3;
	}
	if (_strnicmp(name, "RAUCS_", 6) == 0 || ((Sage::isDualCC4Mode() || sage2Paths) && _strnicmp(name, "CC4CS_", 6) == 0))
	{
		if (outIsRau && (_strnicmp(name, "RAU", 3) == 0 || Sage::isDualCC4Mode()))
			*outIsRau = TRUE;
		return name + 6;
	}
	if (_strnicmp(name, "RA3CS_", 6) == 0)
		return name + 6;
	if (_strnicmp(name, "RAU_", 4) == 0 || ((Sage::isDualCC4Mode() || sage2Paths) && _strnicmp(name, "CC4_", 4) == 0))
	{
		if (outIsRau && (_strnicmp(name, "RAU", 3) == 0 || Sage::isDualCC4Mode()))
			*outIsRau = TRUE;
		return name + 4;
	}
	if (_strnicmp(name, "RA3_", 4) == 0)
		return name + 4;
	return name;
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3LogicCommandSet::RA3LogicCommandSet()
	: m_nameKey(NAMEKEY_INVALID),
	  m_instanceId(0),
	  m_game(Sage::Game::RedAlert3)
{
}

//-------------------------------------------------------------------------------------------------
/// (4C6171, 435AB0, 43EC30, E1 + E2) 12 bytes: how many Cmd +4, their references +8, in the data's order (4D8FC0)
Bool RA3LogicCommandSet::initFromAsset(const Sage::Asset &asset, Sage::Game game, Bool secondaryRau)
{
	if (!asset.data || asset.size < 12)
		return FALSE;

	Sage::ScopedGame sg(game);
	const std::string tagPrefix = std::string(Sage::nameTag()) + "CS_";

	m_game = game;
	m_instanceId = asset.instanceId;
	m_rawName = asset.instanceName();
	m_engineName = (tagPrefix + asset.instanceName()).c_str();
	m_nameKey = TheNameKeyGenerator ? TheNameKeyGenerator->nameToKey(m_engineName) : NAMEKEY_INVALID;

	m_commandIds.clear();
	m_commands.clear();

	const Sage::TokenObject root = Sage::TokenObject::root(asset);
	for (uint32_t off : root.valueList("Cmd"))
	{
		const UnsignedInt cid = resolveRefSlotId(asset, off, "LogicCommand");
		if (cid != 0)
			m_commandIds.push_back(cid);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
const RA3LogicCommand *RA3LogicCommandSet::findBuildCommandFor(const ThingTemplate *what) const
{
	if (!what)
		return nullptr;
	const RA3LogicCommand *found = nullptr;
	for (size_t i = 0; i < m_commands.size(); ++i)
	{
		const RA3LogicCommand *cmd = m_commands[i];
		if (!cmd || !cmd->isUnitOrStructureBuild())
			continue;
		const ThingTemplate *tt = cmd->getThingTemplate();
		if (tt && tt->isEquivalentTo(what))
			found = cmd;
	}
	return found;
}

//-------------------------------------------------------------------------------------------------
const RA3LogicCommand *RA3LogicCommandSet::findUpgradeCommandFor(const RA3UpgradeTemplate *upgrade) const
{
	if (!upgrade)
		return nullptr;
	for (size_t i = 0; i < m_commands.size(); ++i)
	{
		const RA3LogicCommand *cmd = m_commands[i];
		if (!cmd || !cmd->isUpgradeResearch())
			continue;
		const RA3UpgradeTemplate *u = cmd->getUpgradeTemplate();
		if (u == upgrade || (u && u->getUpgradeName().compareNoCase(upgrade->getUpgradeName()) == 0))
			return cmd;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3LogicCommandSet::isConstructionYardSet() const
{
	for (size_t i = 0; i < m_commands.size(); ++i)
	{
		if (m_commands[i] && m_commands[i]->getCommandType() == RA3_LOGIC_COMMAND_CONSTRUCTION_YARD_CONSTRUCT)
			return TRUE;
	}
	return FALSE;
}

//=================================================================================================
// RA3LogicCommandSetStore
//=================================================================================================

RA3LogicCommandSetStore::RA3LogicCommandSetStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3LogicCommandSetStore::~RA3LogicCommandSetStore()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3LogicCommandSetStore::clear()
{
	for (size_t i = 0; i < m_all.size(); ++i)
		delete m_all[i];
	m_all.clear();
	m_byLowerName.clear();
	m_byKey.clear();
	m_byGameAndId.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3LogicCommandSetStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	const Sage::Game game = mgr->game();
	const Bool secondaryRau = (mgr == TheRauAssetManager) ? TRUE : FALSE;
	Sage::ScopedGame sg(game);

	for (const Sage::Asset *listed : mgr->database().all(Sage::hash("LogicCommandSet")))
	{
		if (!listed)
			continue;
		const Sage::Asset *a = mgr->find(listed->typeId, listed->instanceId);
		if (!a || !a->data)
			continue;

		const unsigned long long gk = makeInstKey(game, a->instanceId);
		RA3LogicCommandSet *cs = nullptr;
		auto it = m_byGameAndId.find(gk);
		if (it != m_byGameAndId.end())
		{
			cs = it->second;
		}
		else
		{
			cs = new RA3LogicCommandSet();
			m_all.push_back(cs);
		}
		if (!cs->initFromAsset(*a, game, secondaryRau))
			continue;

		m_byGameAndId[gk] = cs;
		m_byLowerName[Sage::lowerCase(cs->getEngineName().str())] = cs;
		const std::string rawLow = Sage::lowerCase(cs->getRawName().str());
		if (!secondaryRau || m_byLowerName.find(rawLow) == m_byLowerName.end())
			m_byLowerName[rawLow] = cs;
		if (cs->getNameKey() != NAMEKEY_INVALID)
			m_byKey[cs->getNameKey()] = cs;
	}

	resolveReferences();
}

//-------------------------------------------------------------------------------------------------
void RA3LogicCommandSetStore::resolveReferences()
{
	if (!TheRA3LogicCommandStore)
		return;
	for (size_t i = 0; i < m_all.size(); ++i)
	{
		RA3LogicCommandSet *cs = m_all[i];
		cs->m_commands.clear();
		cs->m_commands.reserve(cs->m_commandIds.size());
		for (size_t k = 0; k < cs->m_commandIds.size(); ++k)
		{
			if (const RA3LogicCommand *cmd = TheRA3LogicCommandStore->findLogicCommandById(cs->m_commandIds[k], cs->m_game))
				cs->m_commands.push_back(cmd);
		}
	}
}

//-------------------------------------------------------------------------------------------------
const RA3LogicCommandSet *RA3LogicCommandSetStore::findLogicCommandSetById(UnsignedInt instanceId, Sage::Game game) const
{
	if (!instanceId)
		return nullptr;
	auto it = m_byGameAndId.find(makeInstKey(game, instanceId));
	if (it != m_byGameAndId.end())
		return it->second;
	for (size_t i = 0; i < m_all.size(); ++i)
	{
		if (m_all[i]->getInstanceId() == instanceId)
			return m_all[i];
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3LogicCommandSet *RA3LogicCommandSetStore::findLogicCommandSetByKey(NameKeyType key) const
{
	if (key == NAMEKEY_INVALID)
		return nullptr;
	auto it = m_byKey.find(key);
	if (it != m_byKey.end())
		return it->second;
	if (TheNameKeyGenerator)
		return findLogicCommandSet(TheNameKeyGenerator->keyToName(key).str());
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3LogicCommandSet *RA3LogicCommandSetStore::findLogicCommandSet(const char *name, Sage::Game preferredGame) const
{
	if (!name || !*name)
		return nullptr;

	auto it = m_byLowerName.find(Sage::lowerCase(name));
	if (it != m_byLowerName.end())
		return it->second;

	Bool isRau = FALSE;
	const char *raw = stripCommandSetPrefix(name, &isRau);
	const Sage::Game wantGame = isRau ? (Sage::isDualMode() ? Sage::dualGame() : Sage::Game::Uprising) : preferredGame;
	const UnsignedInt id = Sage::instanceHash(raw);
	if (const RA3LogicCommandSet *byGame = findLogicCommandSetById(id, wantGame))
		return byGame;

	it = m_byLowerName.find(Sage::lowerCase(raw));
	if (it != m_byLowerName.end())
		return it->second;

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3LogicCommandSet *RA3LogicCommandSetStore::findForObject(const Object *obj) const
{
	if (!obj)
		return nullptr;
	const AsciiString &csName = obj->getCommandSetString();
	if (csName.isEmpty())
		return nullptr;
	const Sage::Game game = obj->getTemplate()
		? SageAssetManager::gameForEngineName(obj->getTemplate()->getName().str())
		: Sage::currentGame();
	return findLogicCommandSet(csName.str(), game);
}
