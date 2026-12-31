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
// RA3PlayerTemplate.h -- Standalone 1:1 Red Alert 3 / Uprising PlayerTemplate
// asset and store (AssetTypePlayerTemplate.xsd: PlayerTemplate 0xF231D60D,
// sizeof=188B, 36 fields; retail RA3 0x00CB1DA4 / EP1 0x00CC5E34 & 0x008641E0).
// Dynamically loads ALL faction templates (including Uprising Yuriko
// PLAYABLE_SP_ONLY=5, SpellBookSP/SpellBookMP, per-faction 16-rank TechRank[],
// TechProductionBonuses[], InitialUpgrade[], RedAlertTemplate, PowerOutageTurnsOffRadar),
// completely eliminating RA3 pollution in Zero Hour PlayerTemplate.h/.cpp.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameClient/Color.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"

#include <map>
#include <string>
#include <vector>

class RA3PlayerTech;
class RA3PlayerTechRank;
class RA3PlayerTechUpgradeBinding;
class RA3RedAlertTemplate;
class RA3UpgradeTemplate;
class SageAssetManager;
namespace Sage { struct Asset; }

enum RA3PlayerTemplateType CPP_11(: Int)
{
	RA3_PT_NONPLAYABLE = 0,
	RA3_PT_PLAYABLE = 1,
	RA3_PT_OBSERVER = 2,
	RA3_PT_RANDOM = 3,
	RA3_PT_COMMENTATOR = 4,
	RA3_PT_PLAYABLE_SP_ONLY = 5,
	RA3_PT_NULL = 6
};

struct RA3TechProductionBonusInfo
{
	UnsignedInt requiredTechId = 0;
	const RA3PlayerTech *requiredTech = nullptr;
	Real mine[3] = { 0.0f, 0.0f, 0.0f };   // 0 BuildCost, 1 BuildTime, 2 Harvester
	Real allies[3] = { 0.0f, 0.0f, 0.0f }; // 0 BuildCost, 1 BuildTime, 2 Harvester
};

class RA3PlayerTemplate
{
public:
	RA3PlayerTemplate();

	Bool initFromAsset(const Sage::Asset &asset, Sage::Game game, Bool secondaryRau);

	/// what makeEngineFactions found
	struct EngineFactions
	{
		std::vector<std::string> startingBuildings;	///< GameObjects, by the data's names
		std::vector<std::string> spellBooks;		///< GameObjects that hold the players' powers
		UnsignedInt startMoney = 0;					///< the first playable faction's
		std::vector<std::string> notes;
	};
	/** The engine's PlayerTemplates of a game's factions, in the order the lobby, the replays and network games number them:
		* the name, the side, the colour, the starting building. All else is this class's; the engine's is there because
		* everything finds a side by its number in ThePlayerTemplateStore. FactionAllies...; FactionRAUAllies... for the second
		* data of the two at once (without its Civilian and Observer). onlyKnown: those there already, in their place */
	static void makeEngineFactions(SageAssetManager *mgr, EngineFactions &out, Bool onlyKnown = FALSE);

	const AsciiString &getEngineName() const { return m_engineName; }
	const AsciiString &getRawName() const { return m_rawName; }
	const AsciiString &getSide() const { return m_side; }
	NameKeyType getEngineNameKey() const { return m_engineNameKey; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }

	RA3PlayerTemplateType getType() const { return m_type; }
	/// Retail EP1 Player::init @ 0x008641E0: type == PLAYABLE (1) || type == PLAYABLE_SP_ONLY (5)
	Bool hasPlayerTechManager() const { return m_type == RA3_PT_PLAYABLE || m_type == RA3_PT_PLAYABLE_SP_ONLY; }
	Bool isPlayableInSkirmish() const { return m_type == RA3_PT_PLAYABLE; }
	Bool isObserver() const { return m_type == RA3_PT_OBSERVER; }
	Int getFactionEnumIndex() const { return m_factionEnumIndex; }

	const AsciiString &getDisplayNameToken() const { return m_displayNameToken; }
	const AsciiString &getFactionIconImageName() const { return m_factionIconImageName; }
	const RGBColor &getPreferredColor() const { return m_preferredColor; }
	const RGBColor &getPreferredCampaignRadarColor() const { return m_preferredCampaignRadarColor; }

	const AsciiString &getStartingBuilding() const { return m_startingBuilding; }
	const AsciiString &getSpellBookSP() const { return m_spellBookSP; }
	const AsciiString &getSpellBookMP() const { return m_spellBookMP; }
	const AsciiString &getParachuteOCL() const { return m_parachuteOCL; }		///< +92 (7F40D0)
	const AsciiString &getSpellBookForMode(Bool isSinglePlayerCampaign) const;

	const AsciiString &getUnattachedMpBeaconTemplate() const { return m_unattachedMpBeaconTemplate; }
	const AsciiString &getAttachedMpBeaconTemplate() const { return m_attachedMpBeaconTemplate; }
	UnsignedInt getMaxMpBeacons() const { return m_maxMpBeacons; }
	UnsignedInt getNumberOfResourceAccounts() const { return m_numberOfResourceAccounts; }
	UnsignedInt getDefaultStartingMoney() const { return m_defaultStartingMoney; }
	UnsignedInt getDefaultMoneyCap() const { return m_defaultMoneyCap; }

	Bool getPowerOutageTurnsOffRadar() const { return m_powerOutageTurnsOffRadar; }
	Bool getPowerOutageKeepsRadar() const { return !m_powerOutageTurnsOffRadar; }
	Bool isPowerOutageKeepsRadar() const { return !m_powerOutageTurnsOffRadar; }

	const RA3PlayerTech *getDefaultTech() const { return m_defaultTech; }
	const RA3PlayerTechUpgradeBinding *getUpgradeBinding() const { return m_upgradeBinding; }
	UnsignedInt getTechRankPointsPerSecond() const { return m_techRankPointsPerSecond; }
	UnsignedInt getInitialTechPoints() const { return m_initialTechPoints; }
	const RA3RedAlertTemplate *getRedAlertTemplate() const { return m_redAlertTemplate; }

	const std::vector<const RA3UpgradeTemplate *> &getInitialUpgrades() const { return m_initialUpgrades; }
	const std::vector<AsciiString> &getInitialUpgradeNames() const { return m_initialUpgradeNames; }
	const std::vector<const RA3PlayerTechRank *> &getTechRanks() const { return m_techRanks; }
	const std::vector<RA3TechProductionBonusInfo> &getTechProductionBonuses() const { return m_techProductionBonuses; }

	/// Cumulative skill/rank points required to reach 1-based `rankLevel` (Rank 1 -> 0)
	Int getCumulativePointsForRank(Int rankLevel) const;

private:
	friend class RA3PlayerTemplateStore;

	AsciiString m_engineName;
	AsciiString m_rawName;
	AsciiString m_side;
	NameKeyType m_engineNameKey;
	UnsignedInt m_instanceId;
	Sage::Game m_game;

	RA3PlayerTemplateType m_type;
	Int m_factionEnumIndex;
	AsciiString m_displayNameToken;
	AsciiString m_factionIconImageName;
	RGBColor m_preferredColor;
	RGBColor m_preferredCampaignRadarColor;

	AsciiString m_startingBuilding;
	AsciiString m_spellBookSP;
	AsciiString m_spellBookMP;
	AsciiString m_parachuteOCL;
	AsciiString m_unattachedMpBeaconTemplate;
	AsciiString m_attachedMpBeaconTemplate;
	UnsignedInt m_maxMpBeacons;
	UnsignedInt m_numberOfResourceAccounts;
	UnsignedInt m_defaultStartingMoney;
	UnsignedInt m_defaultMoneyCap;
	Bool m_powerOutageTurnsOffRadar;

	UnsignedInt m_defaultTechId;
	UnsignedInt m_upgradeBindingId;
	UnsignedInt m_redAlertTemplateId;
	const RA3PlayerTech *m_defaultTech;
	const RA3PlayerTechUpgradeBinding *m_upgradeBinding;
	const RA3RedAlertTemplate *m_redAlertTemplate;

	UnsignedInt m_techRankPointsPerSecond;
	UnsignedInt m_initialTechPoints;

	std::vector<UnsignedInt> m_initialUpgradeIds;
	std::vector<AsciiString> m_initialUpgradeNames;
	std::vector<const RA3UpgradeTemplate *> m_initialUpgrades;

	std::vector<UnsignedInt> m_techRankIds;
	std::vector<const RA3PlayerTechRank *> m_techRanks;

	std::vector<RA3TechProductionBonusInfo> m_techProductionBonuses;
};

class RA3PlayerTemplateStore : public SubsystemInterface
{
public:
	RA3PlayerTemplateStore();
	virtual ~RA3PlayerTemplateStore() override;

	virtual void init() override {}
	virtual void reset() override {}
	virtual void update() override {}

	void clear();
	void loadFromAssetManager(SageAssetManager *mgr);
	void resolveReferences();

	/// Lookup by engine template name ("FactionAllies", "FactionYuriko", "FactionRAUAllies"), side ("Allies", "Yuriko"), or raw name
	const RA3PlayerTemplate *findPlayerTemplate(const char *name) const;
	const RA3PlayerTemplate *findPlayerTemplate(const AsciiString &name) const { return findPlayerTemplate(name.str()); }
	const RA3PlayerTemplate *findByName(const AsciiString &name) const { return findPlayerTemplate(name.str()); }
	const RA3PlayerTemplate *findBySide(const AsciiString &side) const { return findPlayerTemplate(side.str()); }
	const RA3PlayerTemplate *findPlayerTemplateByKey(NameKeyType key) const;

	Int getPlayerTemplateCount() const { return (Int)m_all.size(); }
	const RA3PlayerTemplate *getNthPlayerTemplate(Int idx) const { return (idx >= 0 && idx < (Int)m_all.size()) ? m_all[idx] : nullptr; }
	const std::vector<RA3PlayerTemplate *> &getAllTemplates() const { return m_all; }

private:
	std::vector<RA3PlayerTemplate *> m_all;
	std::map<std::string, RA3PlayerTemplate *> m_byLowerName;
	std::map<NameKeyType, RA3PlayerTemplate *> m_byKey;
	std::map<unsigned long long, RA3PlayerTemplate *> m_byGameAndId;
};

extern RA3PlayerTemplateStore *TheRA3PlayerTemplateStore;
