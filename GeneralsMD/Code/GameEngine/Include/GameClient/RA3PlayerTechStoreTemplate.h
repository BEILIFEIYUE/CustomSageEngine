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
// RA3PlayerTechStoreTemplate.h -- Standalone 1:1 Red Alert 3 / Uprising
// PlayerTechStoreTemplate asset and store (UI/PlayerTechStoreTemplate.xsd:
// 0x484D7CF8, sizeof=16B; retail RA3 0x00A82980 [0..3] / EP1 0x00A92810 [0..4]
// supporting Yuriko's 5x3 skill tree).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"

#include <map>
#include <vector>

class RA3PurchasePlayerTechButtonTemplate;
class SageAssetManager;
namespace Sage { struct Asset; }

class RA3PlayerTechStoreTemplate
{
public:
	RA3PlayerTechStoreTemplate();

	Bool initFromAsset(const Sage::Asset &asset, Sage::Game game);

	const AsciiString &getName() const { return m_name; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }
	Int getFactionIndex() const { return m_factionIndex; }

	const std::vector<std::vector<const RA3PurchasePlayerTechButtonTemplate *> > &getRows() const { return m_rows; }

private:
	friend class RA3PlayerTechStoreTemplateStore;

	AsciiString m_name;
	UnsignedInt m_instanceId;
	Sage::Game m_game;
	Int m_factionIndex;
	std::vector<std::vector<UnsignedInt> > m_rowButtonIds;
	std::vector<std::vector<const RA3PurchasePlayerTechButtonTemplate *> > m_rows;
};

class RA3PlayerTechStoreTemplateStore : public SubsystemInterface
{
public:
	RA3PlayerTechStoreTemplateStore();
	virtual ~RA3PlayerTechStoreTemplateStore() override;

	virtual void init() override {}
	virtual void reset() override {}
	virtual void update() override {}

	void clear();
	void loadFromAssetManager(SageAssetManager *mgr);
	void resolveReferences();

	/// Find by faction name ("Allies", "Soviet", "Japan", "Yuriko", "RAUAllies", etc.)
	const RA3PlayerTechStoreTemplate *findByFactionName(const char *factionName) const;
	const RA3PlayerTechStoreTemplate *findByFactionIndex(Int factionIndex, Sage::Game game = Sage::currentGame()) const;

private:
	std::vector<RA3PlayerTechStoreTemplate *> m_all;
	std::map<unsigned long long, RA3PlayerTechStoreTemplate *> m_byGameAndId;
	const RA3PlayerTechStoreTemplate *m_byGameFaction[2][5]; // [0=RA3, 1=Uprising][0..4: Allies, Soviet, Japan, Yuriko/Neutral, Neutral]
};

extern RA3PlayerTechStoreTemplateStore *TheRA3PlayerTechStoreTemplateStore;
