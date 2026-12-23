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
// RA3PlayerTech.h -- Standalone 1:1 Red Alert 3 / Uprising PlayerTech asset
// and store (AssetTypePlayerTech.xsd: PlayerTech 0x7F0818D9, retail RA3
// 0x00855400 / 0x0083C300 / 0x007DF750, EP1 0x00863C50).
// Completely independent of Zero Hour Science / ScienceStore.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"

#include <map>
#include <string>
#include <vector>

class SageAssetManager;
namespace Sage { struct Asset; }

class RA3PlayerTech
{
public:
	RA3PlayerTech();

	Bool initFromAsset(const Sage::Asset &asset, Sage::Game game, const char *engineKeyName = nullptr);

	/// Engine-prefixed unique name ("RA3_PlayerTech_..." or "RAU_PlayerTech_...")
	const AsciiString &getName() const { return m_name; }
	/// Raw XML asset id ("PlayerTech_Allied_SatelliteSweep")
	const AsciiString &getRawName() const { return m_rawName; }
	NameKeyType getNameKey() const { return m_nameKey; }
	UnsignedInt getUniqueIndex() const { return m_uniqueIndex; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }

	/// +4 TechPointsRequired (0x007DF750)
	UnsignedInt getTechPointsRequired() const { return m_techPointsRequired; }

	/// EP1 +8 GrantFX (FXListWeakRef, e.g. FX_YurikoPowerUp on Yuriko's 9 skill protocols)
	UnsignedInt getGrantFXId() const { return m_grantFXId; }
	const AsciiString &getGrantFXName() const { return m_grantFXName; }

	/// +8 (RA3) / +12 (EP1) TechDependency[] (PlayerTechRefs)
	const std::vector<const RA3PlayerTech *> &getTechDependencies() const { return m_techDependencies; }
	const std::vector<UnsignedInt> &getTechDependencyIds() const { return m_techDependencyIds; }

private:
	friend class RA3PlayerTechStore;

	AsciiString m_name;
	AsciiString m_rawName;
	NameKeyType m_nameKey;
	UnsignedInt m_uniqueIndex;
	UnsignedInt m_instanceId;
	Sage::Game m_game;
	UnsignedInt m_techPointsRequired;
	UnsignedInt m_grantFXId;
	AsciiString m_grantFXName;
	std::vector<UnsignedInt> m_techDependencyIds;
	std::vector<const RA3PlayerTech *> m_techDependencies;
};

class RA3PlayerTechStore : public SubsystemInterface
{
public:
	RA3PlayerTechStore();
	virtual ~RA3PlayerTechStore() override;

	virtual void init() override {}
	virtual void reset() override {}
	virtual void update() override {}

	void clear();
	void loadFromAssetManager(SageAssetManager *mgr);

	/// Lookup by engine-prefixed name ("RA3_PlayerTech_..."), raw XML name ("PlayerTech_..."), or case-insensitive match
	const RA3PlayerTech *findPlayerTech(const char *name, Sage::Game preferredGame = Sage::currentGame()) const;
	const RA3PlayerTech *findPlayerTech(const AsciiString &name, Sage::Game preferredGame = Sage::currentGame()) const
	{
		return findPlayerTech(name.str(), preferredGame);
	}
	const RA3PlayerTech *findPlayerTechByKey(NameKeyType key) const;
	const RA3PlayerTech *findPlayerTechByUniqueIndex(UnsignedInt index) const;
	const RA3PlayerTech *findPlayerTechById(UnsignedInt instanceId, Sage::Game game = Sage::currentGame()) const;

	const std::vector<RA3PlayerTech *> &getAllTechs() const { return m_all; }

private:
	void resolveDependencies();

	std::vector<RA3PlayerTech *> m_all;
	std::map<std::string, RA3PlayerTech *> m_byLowerName;
	std::map<NameKeyType, RA3PlayerTech *> m_byKey;
	std::map<unsigned long long, RA3PlayerTech *> m_byGameAndId;
};

extern RA3PlayerTechStore *TheRA3PlayerTechStore;
