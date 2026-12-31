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
// RA3PlayerTechUpgradeBinding.h -- Standalone 1:1 Red Alert 3 / Uprising
// PlayerTechUpgradeBinding asset and store
// (AssetTypePlayerTechUpgradeBinding.xsd: PlayerTechUpgradeBinding 0x7F96D96D,
// retail RA3 0x0084DC70 / EP1 0x0085C320).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"

#include <map>
#include <vector>

class RA3PlayerTech;
class RA3UpgradeTemplate;
class SageAssetManager;
namespace Sage { struct Asset; }

class RA3PlayerTechUpgradeBinding
{
public:
	struct Entry
	{
		UnsignedInt techId = 0;
		UnsignedInt upgradeId = 0;
		const RA3PlayerTech *tech = nullptr;
		const RA3UpgradeTemplate *upgrade = nullptr;
	};

	RA3PlayerTechUpgradeBinding();

	Bool initFromAsset(const Sage::Asset &asset, Sage::Game game);

	const AsciiString &getName() const { return m_name; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }
	const std::vector<Entry> &getEntries() const { return m_entries; }

private:
	friend class RA3PlayerTechUpgradeBindingStore;

	AsciiString m_name;
	UnsignedInt m_instanceId;
	Sage::Game m_game;
	std::vector<Entry> m_entries;
};

class RA3PlayerTechUpgradeBindingStore : public SubsystemInterface
{
public:
	RA3PlayerTechUpgradeBindingStore();
	virtual ~RA3PlayerTechUpgradeBindingStore() override;

	virtual void init() override {}
	virtual void reset() override {}
	virtual void update() override {}

	void clear();
	void loadFromAssetManager(SageAssetManager *mgr);
	void resolveReferences();

	const RA3PlayerTechUpgradeBinding *findBindingById(UnsignedInt instanceId, Sage::Game game = Sage::currentGame()) const;

private:
	std::vector<RA3PlayerTechUpgradeBinding *> m_all;
	std::map<unsigned long long, RA3PlayerTechUpgradeBinding *> m_byGameAndId;
};

extern RA3PlayerTechUpgradeBindingStore *TheRA3PlayerTechUpgradeBindingStore;
