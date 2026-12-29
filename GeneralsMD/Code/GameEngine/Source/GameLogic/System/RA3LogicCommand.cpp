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
// RA3LogicCommand.cpp -- Standalone 1:1 Red Alert 3 / Uprising LogicCommand
// asset & store (AssetTypeLogicCommand.xsd, TypeId = 0x7D464170).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3LogicCommand.h"

#include "Common/LogicSwitch.h"
#include "Common/SageEnums.h"
#include "Common/SageTextCase.h"
#include "Common/SageAssetManager.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"

#include <cctype>
#include <cstring>

RA3LogicCommandStore *TheRA3LogicCommandStore = nullptr;

namespace
{

unsigned long long makeInstKey(Sage::Game game, UnsignedInt id)
{
	return ((unsigned long long)(unsigned)game << 32) | (unsigned long long)id;
}

UnsignedInt resolvePtrRefSlotId(const Sage::Asset &a, UnsignedInt ptrOffset, const char *type,
                                const Sage::Asset **outTarget, SageAssetManager *mgr)
{
	if (outTarget)
		*outTarget = nullptr;
	if (!a.data || !ptrOffset || ptrOffset + 4 > a.size)
		return 0;
	const UnsignedInt targetSlot = a.u32(ptrOffset);
	if (!targetSlot || targetSlot + 4 > a.size)
		return 0;
	const UnsignedInt v = a.u32(targetSlot);
	UnsignedInt id = v;
	const UnsignedInt wantType = Sage::hash(type);
	if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == wantType)
		id = a.refs[v - 1].instanceId;
	if (id && outTarget && mgr)
		*outTarget = mgr->find(wantType, id);
	return id;
}

const char *const kLogicCommandTypeNames[RA3_LOGIC_COMMAND_COUNT] =
{
	"NONE",
	"SPECIAL_POWER",
	"STOP",
	"OBJECT_UPGRADE",
	"PLAYER_UPGRADE",
	"DOZER_CONSTRUCT",
	"UNIT_BUILD",
	"EVACUATE",
	"EXIT_CONTAINER",
	"SET_STANCE",
	"ATTACK_MOVE",
	"CANCEL_UNIT_BUILD",
	"CANCEL_UPGRADE",
	"CONSTRUCTION_YARD_CONSTRUCT",
	"HORDE_TOGGLE_FORMATION",
	"GARRISON_BUILDING",
	"COLLECT"
};

bool cc3LogicCmdEnumOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_LOGIC_CMD_ENUM_OLD");
	return Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

RA3LogicCommandType mapLogicCommandTypeByName(const char *typeName)
{
	if (!typeName || !*typeName)
		return RA3_LOGIC_COMMAND_NONE;
	for (Int i = 0; i < (Int)RA3_LOGIC_COMMAND_COUNT; ++i)
	{
		if (strcmp(typeName, kLogicCommandTypeNames[i]) == 0)
			return (RA3LogicCommandType)i;
	}
	return RA3_LOGIC_COMMAND_NONE;
}

const char *stripCommandButtonPrefix(const char *name, Bool *outIsRau)
{
	if (outIsRau)
		*outIsRau = FALSE;
	if (!name)
		return "";
	const bool sage2Paths = Sage::sage2PathsOn();
	if (cc3LogicCmdEnumOn() || sage2Paths)
	{
		if (_strnicmp(name, "CC3CB_", 6) == 0)
			return name + 6;
		if (_strnicmp(name, "KWCB_", 5) == 0)
			return name + 5;
		if (_strnicmp(name, "CC3_", 4) == 0)
			return name + 4;
		if (_strnicmp(name, "KW_", 3) == 0)
			return name + 3;
	}
	if (_strnicmp(name, "RAUCB_", 6) == 0 || ((Sage::isDualCC4Mode() || sage2Paths) && _strnicmp(name, "CC4CB_", 6) == 0))
	{
		if (outIsRau && (_strnicmp(name, "RAU", 3) == 0 || Sage::isDualCC4Mode()))
			*outIsRau = TRUE;
		return name + 6;
	}
	if (_strnicmp(name, "RA3CB_", 6) == 0)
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
RA3LogicCommand::RA3LogicCommand()
	: m_nameKey(NAMEKEY_INVALID),
	  m_instanceId(0),
	  m_game(Sage::Game::RedAlert3),
	  m_type(RA3_LOGIC_COMMAND_NONE),
	  m_options(0),
	  m_specialPowerId(0),
	  m_specialPower(nullptr),
	  m_upgradeId(0),
	  m_upgrade(nullptr),
	  m_objectId(0),
	  m_thingTemplate(nullptr),
	  m_aiSpecialPowerInfoOffset(0)
{
}

//-------------------------------------------------------------------------------------------------
const char *RA3LogicCommand::typeNameFor(RA3LogicCommandType type)
{
	const Int idx = (Int)type;
	if (idx >= 0 && idx < (Int)RA3_LOGIC_COMMAND_COUNT)
		return kLogicCommandTypeNames[idx];
	return "NONE";
}

//-------------------------------------------------------------------------------------------------
const char *RA3LogicCommand::getCommandTypeName() const
{
	return typeNameFor(m_type);
}

//-------------------------------------------------------------------------------------------------
/// (4BC129, 493040, E1 + E2) 28 bytes: Type +4, Options +8, then a reference each (0: none), SpecialPower +12, Upgrade +16, Object +20, and
/// AISpecialPowerInfo +24. The readers: 4D7190, 4D71B0, 4D8E90, 546680, 7904E0
Bool RA3LogicCommand::initFromAsset(const Sage::Asset &asset, Sage::Game game, Bool secondaryRau)
{
	if (!asset.data || asset.size < 24)
		return FALSE;

	Sage::ScopedGame sg(game);
	SageAssetManager *mgr = secondaryRau ? TheRauAssetManager : TheSageAssetManager;
	const std::string defPrefix = Sage::definitionPrefix();
	const std::string tagPrefix = std::string(Sage::nameTag()) + "CB_";

	m_game = game;
	m_instanceId = asset.instanceId;
	m_rawName = asset.instanceName();
	m_engineName = (tagPrefix + asset.instanceName()).c_str();
	m_nameKey = TheNameKeyGenerator ? TheNameKeyGenerator->nameToKey(m_engineName) : NAMEKEY_INVALID;

	const UnsignedInt rawType = asset.u32(4);
	const UnsignedInt rawOpts = asset.u32(8);
	if (cc3LogicCmdEnumOn() || (Sage::sage2PathsOn() && game == Sage::Game::TiberianTwilight))
	{
		m_type = mapLogicCommandTypeByName(Sage::enumName(Sage::LogicCommandTypeNames, (int)rawType));
		// CC3/KW LogicCommandOptionsBitFlags omits RA3 bit 9 (NEED_TARGET_ORIENTATION), so bit 9 is OK_FOR_MULTI_EXECUTE
		m_options = Sage::tiberiumGame()
			? ((rawOpts & 0x1FFu) | ((rawOpts & (1u << 9)) ? RA3_LOGIC_CMD_OPT_OK_FOR_MULTI_EXECUTE : 0u))
			: rawOpts;
	}
	else
	{
		m_type = (rawType < (UnsignedInt)RA3_LOGIC_COMMAND_COUNT) ? (RA3LogicCommandType)rawType : RA3_LOGIC_COMMAND_NONE;
		m_options = rawOpts;
	}

	const Sage::Asset *spAsset = nullptr;
	m_specialPowerId = resolvePtrRefSlotId(asset, 12, "SpecialPowerTemplate", &spAsset, mgr);
	if (spAsset)
	{
		m_specialPowerRawName = spAsset->instanceName();
		m_specialPowerEngineName = (defPrefix + spAsset->instanceName()).c_str();
	}
	else
	{
		m_specialPowerRawName.clear();
		m_specialPowerEngineName.clear();
	}
	m_specialPower = nullptr;

	const Sage::Asset *upgAsset = nullptr;
	m_upgradeId = resolvePtrRefSlotId(asset, 16, "UpgradeTemplate", &upgAsset, mgr);
	if (upgAsset)
	{
		m_upgradeRawName = upgAsset->instanceName();
		m_upgradeEngineName = (defPrefix + upgAsset->instanceName()).c_str();
	}
	else
	{
		m_upgradeRawName.clear();
		m_upgradeEngineName.clear();
	}
	m_upgrade = nullptr;

	const Sage::Asset *objAsset = nullptr;
	m_objectId = resolvePtrRefSlotId(asset, 20, "GameObject", &objAsset, mgr);
	if (objAsset)
	{
		m_objectRawName = objAsset->instanceName();
		m_objectEngineName = Sage::objectName(objAsset->instanceName()).c_str();
	}
	else
	{
		m_objectRawName.clear();
		m_objectEngineName.clear();
	}
	m_thingTemplate = nullptr;

	m_aiSpecialPowerInfoOffset = (asset.size >= 28) ? asset.u32(24) : 0;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
const RA3SpecialPowerTemplate *RA3LogicCommand::getSpecialPowerTemplate() const
{
	if (!m_specialPower && m_specialPowerId != 0 && TheRA3SpecialPowerStore)
	{
		m_specialPower = TheRA3SpecialPowerStore->findSpecialPowerTemplateByAssetId(m_specialPowerId, m_game);
		if (!m_specialPower && m_specialPowerEngineName.isNotEmpty())
			m_specialPower = TheRA3SpecialPowerStore->findSpecialPowerTemplate(m_specialPowerEngineName, m_game);
	}
	return m_specialPower;
}

//-------------------------------------------------------------------------------------------------
const RA3UpgradeTemplate *RA3LogicCommand::getUpgradeTemplate() const
{
	if (!m_upgrade && m_upgradeId != 0 && TheRA3UpgradeCenter)
	{
		m_upgrade = TheRA3UpgradeCenter->findUpgradeById(m_upgradeId, m_game);
		if (!m_upgrade && m_upgradeEngineName.isNotEmpty())
			m_upgrade = TheRA3UpgradeCenter->findUpgrade(m_upgradeEngineName, m_game);
	}
	return m_upgrade;
}

//-------------------------------------------------------------------------------------------------
const ThingTemplate *RA3LogicCommand::getThingTemplate() const
{
	if (!m_thingTemplate && m_objectEngineName.isNotEmpty() && TheThingFactory)
		m_thingTemplate = TheThingFactory->findTemplate(m_objectEngineName, FALSE);
	return m_thingTemplate;
}

//=================================================================================================
// RA3LogicCommandStore
//=================================================================================================

RA3LogicCommandStore::RA3LogicCommandStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3LogicCommandStore::~RA3LogicCommandStore()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3LogicCommandStore::clear()
{
	for (size_t i = 0; i < m_all.size(); ++i)
		delete m_all[i];
	m_all.clear();
	m_byLowerName.clear();
	m_byKey.clear();
	m_byGameAndId.clear();
	m_byGameAndPowerId.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3LogicCommandStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	const Sage::Game game = mgr->game();
	const Bool secondaryRau = (mgr == TheRauAssetManager) ? TRUE : FALSE;
	Sage::ScopedGame sg(game);

	for (const Sage::Asset *listed : mgr->database().all(Sage::hash("LogicCommand")))
	{
		if (!listed)
			continue;
		const Sage::Asset *a = mgr->find(listed->typeId, listed->instanceId);
		if (!a || !a->data)
			continue;

		const unsigned long long gk = makeInstKey(game, a->instanceId);
		RA3LogicCommand *cmd = nullptr;
		auto it = m_byGameAndId.find(gk);
		if (it != m_byGameAndId.end())
		{
			cmd = it->second;
		}
		else
		{
			cmd = new RA3LogicCommand();
			m_all.push_back(cmd);
		}
		if (!cmd->initFromAsset(*a, game, secondaryRau))
			continue;

		m_byGameAndId[gk] = cmd;
		m_byLowerName[Sage::lowerCase(cmd->getEngineName().str())] = cmd;
		const std::string rawLow = Sage::lowerCase(cmd->getRawName().str());
		if (!secondaryRau || m_byLowerName.find(rawLow) == m_byLowerName.end())
			m_byLowerName[rawLow] = cmd;
		if (cmd->getNameKey() != NAMEKEY_INVALID)
			m_byKey[cmd->getNameKey()] = cmd;
	}

	resolveReferences();
}

//-------------------------------------------------------------------------------------------------
void RA3LogicCommandStore::resolveReferences()
{
	m_byGameAndPowerId.clear();
	for (size_t i = 0; i < m_all.size(); ++i)
	{
		RA3LogicCommand *cmd = m_all[i];
		cmd->getSpecialPowerTemplate();
		cmd->getUpgradeTemplate();
		cmd->m_thingTemplate = nullptr; // Lazy resolve via TheThingFactory after object import
		if (cmd->getSpecialPowerId() != 0)
			m_byGameAndPowerId.insert(std::make_pair(makeInstKey(cmd->getGame(), cmd->getSpecialPowerId()), cmd));
	}
}

//-------------------------------------------------------------------------------------------------
const RA3LogicCommand *RA3LogicCommandStore::findLogicCommandById(UnsignedInt instanceId, Sage::Game game) const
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
const RA3LogicCommand *RA3LogicCommandStore::findLogicCommandByKey(NameKeyType key) const
{
	if (key == NAMEKEY_INVALID)
		return nullptr;
	auto it = m_byKey.find(key);
	if (it != m_byKey.end())
		return it->second;
	if (TheNameKeyGenerator)
		return findLogicCommand(TheNameKeyGenerator->keyToName(key).str());
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3LogicCommand *RA3LogicCommandStore::findLogicCommand(const char *name, Sage::Game preferredGame) const
{
	if (!name || !*name)
		return nullptr;

	auto it = m_byLowerName.find(Sage::lowerCase(name));
	if (it != m_byLowerName.end())
		return it->second;

	Bool isRau = FALSE;
	const char *raw = stripCommandButtonPrefix(name, &isRau);
	const Sage::Game wantGame = isRau ? (Sage::isDualMode() ? Sage::dualGame() : Sage::Game::Uprising) : preferredGame;
	const UnsignedInt id = Sage::instanceHash(raw);
	if (const RA3LogicCommand *byGame = findLogicCommandById(id, wantGame))
		return byGame;

	it = m_byLowerName.find(Sage::lowerCase(raw));
	if (it != m_byLowerName.end())
		return it->second;

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3LogicCommandStore::findCommandsForSpecialPower(UnsignedInt specialPowerInstanceId, Sage::Game game,
                                                       std::vector<const RA3LogicCommand *> &out) const
{
	out.clear();
	if (!specialPowerInstanceId)
		return;
	const unsigned long long key = makeInstKey(game, specialPowerInstanceId);
	auto range = m_byGameAndPowerId.equal_range(key);
	for (auto it = range.first; it != range.second; ++it)
		out.push_back(it->second);
}
