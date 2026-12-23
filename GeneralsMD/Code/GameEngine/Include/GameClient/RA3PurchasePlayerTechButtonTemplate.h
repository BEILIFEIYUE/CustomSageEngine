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
// RA3PurchasePlayerTechButtonTemplate.h -- Standalone 1:1 Red Alert 3 /
// Uprising PurchasePlayerTechButtonTemplate asset and store
// (UI/PurchasePlayerTechButtonTemplate.xsd: 0x5D65A2E0, sizeof=12B; retail
// RA3 0x00CC9EDC / EP1 0x00CDDBC4).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"

#include <map>
#include <string>
#include <vector>

class RA3PlayerTech;
class SageAssetManager;
namespace Sage { struct Asset; }

class RA3PurchasePlayerTechButtonTemplate
{
public:
	RA3PurchasePlayerTechButtonTemplate();

	Bool initFromAsset(const Sage::Asset &asset, Sage::Game game);

	const AsciiString &getName() const { return m_name; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }

	const RA3PlayerTech *getPlayerTech() const { return m_playerTech; }
	const std::string &getImage() const { return m_image; }
	const std::string &getTitle() const { return m_title; }
	const std::string &getDescription() const { return m_description; }
	const std::string &getTypeDescription() const { return m_typeDescription; }
	Bool hasStateData() const { return m_hasStateData; }

private:
	friend class RA3PurchasePlayerTechButtonTemplateStore;

	AsciiString m_name;
	UnsignedInt m_instanceId;
	Sage::Game m_game;
	UnsignedInt m_playerTechId;
	const RA3PlayerTech *m_playerTech;
	Bool m_hasStateData;
	std::string m_image;
	std::string m_title;
	std::string m_description;
	std::string m_typeDescription;
};

class RA3PurchasePlayerTechButtonTemplateStore : public SubsystemInterface
{
public:
	RA3PurchasePlayerTechButtonTemplateStore();
	virtual ~RA3PurchasePlayerTechButtonTemplateStore() override;

	virtual void init() override {}
	virtual void reset() override {}
	virtual void update() override {}

	void clear();
	void loadFromAssetManager(SageAssetManager *mgr);
	void resolveReferences();

	const RA3PurchasePlayerTechButtonTemplate *findById(UnsignedInt instanceId, Sage::Game game = Sage::currentGame()) const;
	const RA3PurchasePlayerTechButtonTemplate *findByPlayerTech(const RA3PlayerTech *tech) const;
	const RA3PurchasePlayerTechButtonTemplate *findByPlayerTechName(const char *techName, Sage::Game game = Sage::currentGame()) const;

private:
	std::vector<RA3PurchasePlayerTechButtonTemplate *> m_all;
	std::map<unsigned long long, RA3PurchasePlayerTechButtonTemplate *> m_byGameAndId;
	std::map<const RA3PlayerTech *, RA3PurchasePlayerTechButtonTemplate *> m_byTech;
};

extern RA3PurchasePlayerTechButtonTemplateStore *TheRA3PurchasePlayerTechButtonTemplateStore;
