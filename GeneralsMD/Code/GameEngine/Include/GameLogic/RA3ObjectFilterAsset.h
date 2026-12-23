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
// RA3ObjectFilterAsset.h -- Standalone 1:1 Red Alert 3 / Uprising
// ObjectFilterAsset & Store (AssetTypeObjectFilter.xsd: ObjectFilterAsset
// 0x44A5973D).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"
#include "GameLogic/RA3ObjectFilter.h"

#include <map>

class SageAssetManager;
namespace Sage { struct Asset; }

class RA3ObjectFilterAsset
{
public:
	RA3ObjectFilterAsset() : m_instanceId(0), m_game(Sage::Game::RedAlert3) {}

	Bool initFromAsset(const Sage::Asset &asset, Sage::Game game);

	const AsciiString &getName() const { return m_name; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }
	const RA3ObjectFilter &getFilter() const { return m_filter; }

private:
	AsciiString m_name;
	UnsignedInt m_instanceId;
	Sage::Game m_game;
	RA3ObjectFilter m_filter;
};

class RA3ObjectFilterAssetStore : public SubsystemInterface
{
public:
	RA3ObjectFilterAssetStore();
	virtual ~RA3ObjectFilterAssetStore() override;

	virtual void init() override;
	virtual void reset() override;
	virtual void update() override {}

	void loadFromAssetManager(SageAssetManager *mgr);

	const RA3ObjectFilterAsset *findByName(const AsciiString &name) const;
	const RA3ObjectFilterAsset *findByName(const char *name) const;
	const RA3ObjectFilterAsset *findByInstanceId(UnsignedInt instanceId, Sage::Game game = Sage::currentGame()) const;

private:
	std::map<NameKeyType, RA3ObjectFilterAsset> m_byKey;
	std::map<unsigned long long, NameKeyType> m_byInstance;
};

extern RA3ObjectFilterAssetStore *TheRA3ObjectFilterAssetStore;
