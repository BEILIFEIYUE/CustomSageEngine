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
// RA3PlayerTechRank.h -- Standalone 1:1 Red Alert 3 / Uprising PlayerTechRank
// asset and store (AssetTypePlayerTechRank.xsd: PlayerTechRank 0x6B7227C2,
// retail 0x00854850 / 0x00855180). Supports per-faction rank chains (1..10 in
// RA3, 1..16 for Yuriko in Uprising), completely independent of Zero Hour
// RankInfo / TheRankInfoStore.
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

class RA3PlayerTechRank
{
public:
	RA3PlayerTechRank();

	Bool initFromAsset(const Sage::Asset &asset, Sage::Game game);

	const AsciiString &getName() const { return m_name; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }

	/// +4 ExperiencePointsToNextRank
	UnsignedInt getExperiencePointsToNextRank() const { return m_experiencePointsToNextRank; }
	/// +8 TechPointsGranted
	UnsignedInt getTechPointsGranted() const { return m_techPointsGranted; }
	/// +12 TechGranted[]
	const std::vector<const RA3PlayerTech *> &getTechGranted() const { return m_techGranted; }

private:
	friend class RA3PlayerTechRankStore;

	AsciiString m_name;
	UnsignedInt m_instanceId;
	Sage::Game m_game;
	UnsignedInt m_experiencePointsToNextRank;
	UnsignedInt m_techPointsGranted;
	std::vector<UnsignedInt> m_techGrantedIds;
	std::vector<const RA3PlayerTech *> m_techGranted;
};

class RA3PlayerTechRankStore : public SubsystemInterface
{
public:
	RA3PlayerTechRankStore();
	virtual ~RA3PlayerTechRankStore() override;

	virtual void init() override {}
	virtual void reset() override {}
	virtual void update() override {}

	void clear();
	void loadFromAssetManager(SageAssetManager *mgr);
	void resolveTechReferences();

	const RA3PlayerTechRank *findRankById(UnsignedInt instanceId, Sage::Game game = Sage::currentGame()) const;
	const RA3PlayerTechRank *findRank(const char *name, Sage::Game game = Sage::currentGame()) const;

private:
	std::vector<RA3PlayerTechRank *> m_all;
	std::map<unsigned long long, RA3PlayerTechRank *> m_byGameAndId;
};

extern RA3PlayerTechRankStore *TheRA3PlayerTechRankStore;
