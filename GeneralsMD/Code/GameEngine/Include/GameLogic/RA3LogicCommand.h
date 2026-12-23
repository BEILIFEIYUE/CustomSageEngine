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
// RA3LogicCommand.h -- Standalone 1:1 Red Alert 3 / Uprising LogicCommand
// asset & store (AssetTypeLogicCommand.xsd, TypeId = 0x7D464170, AssetFactory =
// 0x00CAD31C, binary block = 0x004BC0A6, sizeof = 28B).
// Completely independent of Zero Hour CommandButton / ControlBar.h.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"

#include <map>
#include <string>
#include <vector>

class RA3SpecialPowerTemplate;
class RA3UpgradeTemplate;
class SageAssetManager;
class ThingTemplate;
namespace Sage { struct Asset; }

enum RA3LogicCommandType CPP_11(: Int)
{
	RA3_LOGIC_COMMAND_NONE = 0,
	RA3_LOGIC_COMMAND_SPECIAL_POWER = 1,
	RA3_LOGIC_COMMAND_STOP = 2,
	RA3_LOGIC_COMMAND_OBJECT_UPGRADE = 3,
	RA3_LOGIC_COMMAND_PLAYER_UPGRADE = 4,
	RA3_LOGIC_COMMAND_DOZER_CONSTRUCT = 5,
	RA3_LOGIC_COMMAND_UNIT_BUILD = 6,
	RA3_LOGIC_COMMAND_EVACUATE = 7,
	RA3_LOGIC_COMMAND_EXIT_CONTAINER = 8,
	RA3_LOGIC_COMMAND_SET_STANCE = 9,
	RA3_LOGIC_COMMAND_ATTACK_MOVE = 10,
	RA3_LOGIC_COMMAND_CANCEL_UNIT_BUILD = 11,
	RA3_LOGIC_COMMAND_CANCEL_UPGRADE = 12,
	RA3_LOGIC_COMMAND_CONSTRUCTION_YARD_CONSTRUCT = 13,
	RA3_LOGIC_COMMAND_HORDE_TOGGLE_FORMATION = 14,
	RA3_LOGIC_COMMAND_GARRISON_BUILDING = 15,
	RA3_LOGIC_COMMAND_COLLECT = 16,

	RA3_LOGIC_COMMAND_COUNT = 17
};

enum RA3LogicCommandOptionBits : UnsignedInt
{
	RA3_LOGIC_CMD_OPT_NEED_TARGET_ENEMY_OBJECT   = (1u << 0),
	RA3_LOGIC_CMD_OPT_NEED_TARGET_NEUTRAL_OBJECT = (1u << 1),
	RA3_LOGIC_CMD_OPT_NEED_TARGET_ALLY_OBJECT    = (1u << 2),
	RA3_LOGIC_CMD_OPT_FIRED_BY_SCRIPT            = (1u << 3),
	RA3_LOGIC_CMD_OPT_OPTION_ONE                 = (1u << 4),
	RA3_LOGIC_CMD_OPT_OPTION_TWO                 = (1u << 5),
	RA3_LOGIC_CMD_OPT_OPTION_THREE               = (1u << 6),
	RA3_LOGIC_CMD_OPT_AUTO_ABILITY_TRIGGERED     = (1u << 7),
	RA3_LOGIC_CMD_OPT_NEED_TARGET_POS            = (1u << 8),
	RA3_LOGIC_CMD_OPT_NEED_TARGET_ORIENTATION    = (1u << 9),
	RA3_LOGIC_CMD_OPT_OK_FOR_MULTI_EXECUTE       = (1u << 10),

	RA3_LOGIC_CMD_OPT_NEED_OBJECT_MASK =
		(RA3_LOGIC_CMD_OPT_NEED_TARGET_ENEMY_OBJECT |
		 RA3_LOGIC_CMD_OPT_NEED_TARGET_NEUTRAL_OBJECT |
		 RA3_LOGIC_CMD_OPT_NEED_TARGET_ALLY_OBJECT)
};

class RA3LogicCommand
{
public:
	RA3LogicCommand();

	Bool initFromAsset(const Sage::Asset &asset, Sage::Game game, Bool secondaryRau);

	const AsciiString &getEngineName() const { return m_engineName; }
	const AsciiString &getRawName() const { return m_rawName; }
	NameKeyType getNameKey() const { return m_nameKey; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }

	RA3LogicCommandType getCommandType() const { return m_type; }
	const char *getCommandTypeName() const;
	static const char *typeNameFor(RA3LogicCommandType type);

	UnsignedInt getOptions() const { return m_options; }
	Bool hasOption(UnsignedInt mask) const { return (m_options & mask) != 0; }
	Bool needsTargetObject() const { return (m_options & RA3_LOGIC_CMD_OPT_NEED_OBJECT_MASK) != 0; }
	Bool needsTargetPos() const { return (m_options & RA3_LOGIC_CMD_OPT_NEED_TARGET_POS) != 0; }
	Bool needsTargetOrientation() const { return (m_options & RA3_LOGIC_CMD_OPT_NEED_TARGET_ORIENTATION) != 0; }
	Bool isFiredByScript() const { return (m_options & RA3_LOGIC_CMD_OPT_FIRED_BY_SCRIPT) != 0; }
	Bool isAutoAbilityTriggered() const { return (m_options & RA3_LOGIC_CMD_OPT_AUTO_ABILITY_TRIGGERED) != 0; }
	Bool isOkForMultiExecute() const { return (m_options & RA3_LOGIC_CMD_OPT_OK_FOR_MULTI_EXECUTE) != 0; }

	Bool isUnitOrStructureBuild() const
	{
		return m_type == RA3_LOGIC_COMMAND_UNIT_BUILD ||
		       m_type == RA3_LOGIC_COMMAND_DOZER_CONSTRUCT ||
		       m_type == RA3_LOGIC_COMMAND_CONSTRUCTION_YARD_CONSTRUCT;
	}

	Bool isUpgradeResearch() const
	{
		return m_type == RA3_LOGIC_COMMAND_OBJECT_UPGRADE ||
		       m_type == RA3_LOGIC_COMMAND_PLAYER_UPGRADE;
	}

	UnsignedInt getSpecialPowerId() const { return m_specialPowerId; }
	const AsciiString &getSpecialPowerRawName() const { return m_specialPowerRawName; }
	const AsciiString &getSpecialPowerEngineName() const { return m_specialPowerEngineName; }
	const RA3SpecialPowerTemplate *getSpecialPowerTemplate() const;

	UnsignedInt getUpgradeId() const { return m_upgradeId; }
	const AsciiString &getUpgradeRawName() const { return m_upgradeRawName; }
	const AsciiString &getUpgradeEngineName() const { return m_upgradeEngineName; }
	const RA3UpgradeTemplate *getUpgradeTemplate() const;

	UnsignedInt getObjectId() const { return m_objectId; }
	const AsciiString &getObjectRawName() const { return m_objectRawName; }
	const AsciiString &getObjectEngineName() const { return m_objectEngineName; }
	const ThingTemplate *getThingTemplate() const;

	Bool hasAISpecialPowerInfo() const { return m_aiSpecialPowerInfoOffset != 0; }
	UnsignedInt getAISpecialPowerInfoOffset() const { return m_aiSpecialPowerInfoOffset; }

private:
	friend class RA3LogicCommandStore;

	AsciiString m_engineName;
	AsciiString m_rawName;
	NameKeyType m_nameKey;
	UnsignedInt m_instanceId;
	Sage::Game m_game;

	RA3LogicCommandType m_type;
	UnsignedInt m_options;

	UnsignedInt m_specialPowerId;
	AsciiString m_specialPowerRawName;
	AsciiString m_specialPowerEngineName;
	mutable const RA3SpecialPowerTemplate *m_specialPower;

	UnsignedInt m_upgradeId;
	AsciiString m_upgradeRawName;
	AsciiString m_upgradeEngineName;
	mutable const RA3UpgradeTemplate *m_upgrade;

	UnsignedInt m_objectId;
	AsciiString m_objectRawName;
	AsciiString m_objectEngineName;
	mutable const ThingTemplate *m_thingTemplate;

	UnsignedInt m_aiSpecialPowerInfoOffset;
};

class RA3LogicCommandStore : public SubsystemInterface
{
public:
	RA3LogicCommandStore();
	virtual ~RA3LogicCommandStore() override;

	virtual void init() override {}
	virtual void reset() override {}
	virtual void update() override {}

	void clear();
	void loadFromAssetManager(SageAssetManager *mgr);
	void resolveReferences();

	const RA3LogicCommand *findLogicCommand(const char *name, Sage::Game preferredGame = Sage::currentGame()) const;
	const RA3LogicCommand *findLogicCommand(const AsciiString &name, Sage::Game preferredGame = Sage::currentGame()) const
	{
		return findLogicCommand(name.str(), preferredGame);
	}
	const RA3LogicCommand *findLogicCommandByKey(NameKeyType key) const;
	const RA3LogicCommand *findLogicCommandById(UnsignedInt instanceId, Sage::Game game = Sage::currentGame()) const;

	void findCommandsForSpecialPower(UnsignedInt specialPowerInstanceId, Sage::Game game,
	                                 std::vector<const RA3LogicCommand *> &out) const;

	const std::vector<RA3LogicCommand *> &getAllCommands() const { return m_all; }

private:
	std::vector<RA3LogicCommand *> m_all;
	std::map<std::string, RA3LogicCommand *> m_byLowerName;
	std::map<NameKeyType, RA3LogicCommand *> m_byKey;
	std::map<unsigned long long, RA3LogicCommand *> m_byGameAndId;
	std::multimap<unsigned long long, RA3LogicCommand *> m_byGameAndPowerId;
};

extern RA3LogicCommandStore *TheRA3LogicCommandStore;
