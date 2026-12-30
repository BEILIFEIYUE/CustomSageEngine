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
// RA3ExperienceLevelTemplate.h -- Standalone 1:1 Red Alert 3 / Uprising
// ExperienceLevelTemplate & Store (AssetTypeExperienceLevelTemplate.xsd:
// ExperienceLevelTemplate 0x6FBC4A9F, sizeof=108B, retail 0x004F18E0).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameType.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"

#include <map>
#include <vector>

class SageAssetManager;
class ThingTemplate;
namespace Sage { struct Asset; }

class RA3ExperienceLevelTemplate
{
public:
	struct TintColorInfo
	{
		Real preColorTime = 0.0f;
		Real postColorTime = 0.0f;
		Real sustainedColorTime = 0.0f;
		Real frequency = 1.0f;
		Real amplitude = 1.0f;
		RGBColor color = { 0.0f, 0.0f, 0.0f };
	};

	struct DecalInfo
	{
		AsciiString texture;
		AsciiString texture2;
		AsciiString style;
		Int styleEnum = 0;
		Real sizeX = 0.0f;
		Real sizeY = 0.0f;
		Real opacityMin = 0.0f;
		Real opacityMax = 1.0f;
		Real opacityThrobTime = 1000.0f;
		Real rotationsPerMinute = 0.0f;
		Real minRadius = 0.0f;
		Real maxRadius = 0.0f;
		UnsignedInt maxSelectedUnits = 40;
		Bool onlyVisibleToOwningPlayer = FALSE;
	};

	RA3ExperienceLevelTemplate();

	Bool initFromAsset(const Sage::Asset &asset, SageAssetManager *mgr);

	const AsciiString &getName() const { return m_name; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }

	Int getRank() const { return m_rank; }
	Int getRequiredExperience() const { return m_requiredExperience; }
	Int getExperienceAward() const { return m_experienceAward; }
	Int getExperienceAwardOwnGuysDie() const { return m_experienceAwardOwnGuysDie; }
	UnsignedInt getLevelUpFX() const { return m_levelUpFX; }
	UnsignedInt getLevelUpOCLId() const { return m_levelUpOCLId; }
	const AsciiString &getLevelUpOCLName() const { return m_levelUpOCLName; }
	const std::vector<UnsignedInt> &getModelConditions() const { return m_modelConditions; }
	Bool getInformUpdateModule() const { return m_informUpdateModule; }
	Bool isSinglePlayerOnly() const { return m_singlePlayerOnly; }
	Bool isMultiPlayerOnly() const { return m_multiPlayerOnly; }

	Bool hasLevelUpTint() const { return m_hasLevelUpTint; }
	const TintColorInfo &getLevelUpTint() const { return m_levelUpTint; }

	Bool hasDecal() const { return m_hasDecal; }
	const DecalInfo &getDecal() const { return m_decal; }

	Bool hasSelectionDecal() const { return m_hasSelectionDecal; }
	const DecalInfo &getSelectionDecal() const { return m_selectionDecal; }

	const std::vector<UnsignedInt> &getTargetIds() const { return m_targets; }
	const std::vector<UnsignedInt> &getPrerequisiteIds() const { return m_prerequisites; }
	const std::vector<UnsignedInt> &getUpgradeIds() const { return m_upgradeIds; }
	const std::vector<AsciiString> &getUpgradeNames() const { return m_upgradeNames; }
	const std::vector<UnsignedInt> &getModifierIds() const { return m_modifierIds; }
	const std::vector<AsciiString> &getModifierNames() const { return m_modifierNames; }

private:
	AsciiString m_name;
	UnsignedInt m_instanceId;
	Sage::Game m_game;

	Int m_rank;
	Int m_requiredExperience;
	Int m_experienceAward;
	Int m_experienceAwardOwnGuysDie;
	UnsignedInt m_levelUpFX;
	UnsignedInt m_levelUpOCLId;
	AsciiString m_levelUpOCLName;
	std::vector<UnsignedInt> m_modelConditions;
	Bool m_informUpdateModule;
	Bool m_singlePlayerOnly;
	Bool m_multiPlayerOnly;

	Bool m_hasLevelUpTint;
	TintColorInfo m_levelUpTint;
	Bool m_hasDecal;
	DecalInfo m_decal;
	Bool m_hasSelectionDecal;
	DecalInfo m_selectionDecal;

	std::vector<UnsignedInt> m_targets;
	std::vector<UnsignedInt> m_prerequisites;
	std::vector<UnsignedInt> m_upgradeIds;
	std::vector<AsciiString> m_upgradeNames;
	std::vector<UnsignedInt> m_modifierIds;
	std::vector<AsciiString> m_modifierNames;
};

class RA3ExperienceLevelStore : public SubsystemInterface
{
public:
	RA3ExperienceLevelStore();
	virtual ~RA3ExperienceLevelStore() override;

	virtual void init() override;
	virtual void reset() override;
	virtual void update() override {}

	void loadFromAssetManager(SageAssetManager *mgr);

	const std::vector<const RA3ExperienceLevelTemplate *> *findLevelsForTemplate(const ThingTemplate *tmpl) const;

	/// Retail 0x004F18E0: finds the lowest-Rank ExperienceLevelTemplate strictly above `currentRank`
	/// matching the current SP / MP game mode.
	const RA3ExperienceLevelTemplate *findNextLevel(const ThingTemplate *tmpl, Int currentRank, Bool isSinglePlayer) const;
	const RA3ExperienceLevelTemplate *findLevelByRank(const ThingTemplate *tmpl, Int rank, Bool isSinglePlayer) const;
	const RA3ExperienceLevelTemplate *findByName(const char *name) const;

	/// Count of contiguous ranks starting from Rank 1 (0 if template has no ExperienceLevelTemplate entries)
	Int countContiguousRanks(const ThingTemplate *tmpl, Bool isSinglePlayer) const;

	static Bool isCurrentGameSinglePlayer();

private:
	std::vector<RA3ExperienceLevelTemplate *> m_allTemplates;
	std::map<unsigned long long, std::vector<const RA3ExperienceLevelTemplate *> > m_byTargetHash;
	std::map<const Sage::Asset *, Bool> m_loadedAssets;
};

extern RA3ExperienceLevelStore *TheRA3ExperienceLevelStore;
