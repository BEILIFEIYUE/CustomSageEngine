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
// RA3LogicCommandSet.h -- Standalone 1:1 Red Alert 3 / Uprising LogicCommandSet
// asset & store (AssetTypeLogicCommandSet.xsd, TypeId = 0xEC066D65, AssetFactory
// = 0x00CAD32C, binary block = 0x004C6165, dynamic Cmd[] list with no slot cap).
// Completely independent of Zero Hour CommandSet / ControlBar.h.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"
#include "GameLogic/RA3LogicCommand.h"

#include <map>
#include <string>
#include <vector>

class Object;
class RA3UpgradeTemplate;
class SageAssetManager;
class ThingTemplate;
namespace Sage { struct Asset; }

class RA3LogicCommandSet
{
public:
	RA3LogicCommandSet();

	Bool initFromAsset(const Sage::Asset &asset, Sage::Game game, Bool secondaryRau);

	const AsciiString &getEngineName() const { return m_engineName; }
	const AsciiString &getRawName() const { return m_rawName; }
	NameKeyType getNameKey() const { return m_nameKey; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }

	Int getCommandCount() const { return (Int)m_commands.size(); }
	const RA3LogicCommand *getCommand(Int index) const
	{
		return (index >= 0 && index < (Int)m_commands.size()) ? m_commands[(size_t)index] : nullptr;
	}
	const std::vector<const RA3LogicCommand *> &getCommands() const { return m_commands; }
	const std::vector<UnsignedInt> &getCommandIds() const { return m_commandIds; }

	const RA3LogicCommand *findBuildCommandFor(const ThingTemplate *what) const;
	Bool hasBuildCommandFor(const ThingTemplate *what) const { return findBuildCommandFor(what) != nullptr; }

	const RA3LogicCommand *findUpgradeCommandFor(const RA3UpgradeTemplate *upgrade) const;
	Bool hasUpgradeCommandFor(const RA3UpgradeTemplate *upgrade) const { return findUpgradeCommandFor(upgrade) != nullptr; }

	Bool isConstructionYardSet() const;

private:
	friend class RA3LogicCommandSetStore;

	AsciiString m_engineName;
	AsciiString m_rawName;
	NameKeyType m_nameKey;
	UnsignedInt m_instanceId;
	Sage::Game m_game;

	std::vector<UnsignedInt> m_commandIds;
	std::vector<const RA3LogicCommand *> m_commands;
};

class RA3LogicCommandSetStore : public SubsystemInterface
{
public:
	RA3LogicCommandSetStore();
	virtual ~RA3LogicCommandSetStore() override;

	virtual void init() override {}
	virtual void reset() override {}
	virtual void update() override {}

	void clear();
	void loadFromAssetManager(SageAssetManager *mgr);
	void resolveReferences();

	const RA3LogicCommandSet *findLogicCommandSet(const char *name, Sage::Game preferredGame = Sage::currentGame()) const;
	const RA3LogicCommandSet *findLogicCommandSet(const AsciiString &name, Sage::Game preferredGame = Sage::currentGame()) const
	{
		return findLogicCommandSet(name.str(), preferredGame);
	}
	const RA3LogicCommandSet *findLogicCommandSetByKey(NameKeyType key) const;
	const RA3LogicCommandSet *findLogicCommandSetById(UnsignedInt instanceId, Sage::Game game = Sage::currentGame()) const;

	const RA3LogicCommandSet *findForObject(const Object *obj) const;

	const std::vector<RA3LogicCommandSet *> &getAllCommandSets() const { return m_all; }

private:
	std::vector<RA3LogicCommandSet *> m_all;
	std::map<std::string, RA3LogicCommandSet *> m_byLowerName;
	std::map<NameKeyType, RA3LogicCommandSet *> m_byKey;
	std::map<unsigned long long, RA3LogicCommandSet *> m_byGameAndId;
};

extern RA3LogicCommandSetStore *TheRA3LogicCommandSetStore;
