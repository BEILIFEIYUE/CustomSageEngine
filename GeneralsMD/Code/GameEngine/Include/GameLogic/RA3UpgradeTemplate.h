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
// RA3UpgradeTemplate.h -- Standalone 1:1 Red Alert 3 / Uprising
// UpgradeTemplate and RA3UpgradeCenter (AssetTypeUpgradeTemplate.xsd:
// UpgradeTemplate 0xE1AFE75B, sizeof=140B, 28 fields; retail IDA 0x00547090
// time calculation, 0x00547140 cost & discount calculation, 0x004D7C00 /
// 0x004E2C10 GameDependency evaluation).
// Completely independent of Zero Hour Upgrade / UpgradeTemplate / UpgradeCenter.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/AudioEventRTS.h"
#include "Common/BitFlags.h"
#include "Common/GameCommon.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"
#include "GameLogic/RA3GameDependency.h"

#include <map>
#include <string>
#include <vector>

class INI;
class Object;
class Player;
class SageAssetManager;
class Xfer;

namespace Sage { struct Asset; }

#define RA3_UPGRADE_MAX_COUNT 512
typedef BitFlags<RA3_UPGRADE_MAX_COUNT, struct RA3UpgradeMaskTypeTag> RA3UpgradeMaskType;

enum RA3UpgradeType CPP_11(: Int)
{
	RA3_UPGRADE_TYPE_PLAYER = 0,
	RA3_UPGRADE_TYPE_OBJECT = 1
};

enum RA3UpgradeStatusType CPP_11(: Int)
{
	RA3_UPGRADE_STATUS_INVALID = 0,
	RA3_UPGRADE_STATUS_IN_PRODUCTION = 1,
	RA3_UPGRADE_STATUS_COMPLETE = 2
};

enum RA3UpgradeOptionsValue CPP_11(: Int)
{
	RA3_UPGRADE_OPT_DO_NOT_TRANSFER = 0,
	RA3_UPGRADE_OPT_PERSISTS_IN_CAMPAIGN = 1,
	RA3_UPGRADE_OPT_NO_UPGRADE_DISCOUNT = 2,
	RA3_UPGRADE_OPT_OBJECT_UPGRADE_PROJECTED = 3
};

enum RA3AIUpgradeHeuristicType CPP_11(: Int)
{
	RA3_AI_UPGRADE_HEURISTIC_INVALID = -1,
	RA3_AI_UPGRADE_HEURISTIC_IMPORTANT = 0,
	RA3_AI_UPGRADE_HEURISTIC_BOILINGOIL = 1,
	RA3_AI_UPGRADE_HEURISTIC_FACTORY_UNITUNLOCK = 2,
	RA3_AI_UPGRADE_HEURISTIC_FORTRESS = 3,
	RA3_AI_UPGRADE_HEURISTIC_IGNORE = 4
};

class RA3UpgradeTemplate
{
public:
	RA3UpgradeTemplate();

	Bool initFromAsset(const Sage::Asset &asset, Sage::Game game, const char *engineKeyName = nullptr);

	/// Retail 0x00547090: BuildTime / player->ra3PowerRate() * (speed * 15.0f)
	Int calcTimeToBuild(const Player *player) const;
	/// Retail 0x00547140: UseObjectTemplateForCostDiscount or BuildCost with RedAlert & object-upgrade discounts
	Int calcCostToBuild(const Player *player) const;

	/// Retail 0x004E2C10: whether `producer` and its player satisfy this upgrade's GameDependency
	Bool allows(const Object *producer) const;

	const AsciiString &getUpgradeName() const { return m_name; }
	const AsciiString &getRawName() const { return m_rawName; }
	NameKeyType getUpgradeNameKey() const { return m_nameKey; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }
	const RA3UpgradeMaskType &getUpgradeMask() const { return m_upgradeMask; }

	// All 28 AssetTypeUpgradeTemplate.xsd fields:
	const AsciiString &getDisplayName() const { return m_displayName; }
	const AsciiString &getDescription() const { return m_description; }
	const AsciiString &getTypeDescription() const { return m_typeDescription; }
	const AsciiString &getAcquireHint() const { return m_acquireHint; }
	RA3UpgradeType getUpgradeType() const { return m_type; }
	Real getBuildTimeSeconds() const { return m_buildTime; }
	Int getBuildCost() const { return m_buildCost; }
	const AudioEventRTS *getResearchCompleteSound() const { return &m_researchSound; }
	const AsciiString &getResearchCompleteEvaEvent() const { return m_researchCompleteEvaEvent; }
	const AudioEventRTS *getUnitSpecificSound() const { return &m_unitSpecificSound; }
	UnsignedInt getUpgradeFXId() const { return m_upgradeFXId; }
	const AsciiString &getUpgradeFXName() const { return m_upgradeFXName; }
	const AsciiString &getGainsUpgradeEvaEvent(Int relationIndex) const { return m_gainsUpgradeEva[relationIndex >= 0 && relationIndex < 3 ? relationIndex : 0]; }
	const AsciiString &getLosesUpgradeEvaEvent(Int relationIndex) const { return m_losesUpgradeEva[relationIndex >= 0 && relationIndex < 3 ? relationIndex : 0]; }
	const AsciiString &getLocalPlayerProductionStartedEvaEvent() const { return m_productionStartedEva; }
	const AsciiString &getLocalPlayerBuildOnHoldEvaEvent() const { return m_buildOnHoldEva; }
	const AsciiString &getLocalPlayerBuildCancelledEvaEvent() const { return m_buildCancelledEva; }
	const AsciiString &getUseObjectTemplateForCostDiscount() const { return m_useObjectTemplateForCostDiscount; }
	const AsciiString &getGroupName() const { return m_groupName; }
	UnsignedInt getGroupOrder() const { return m_groupOrder; }
	RA3AIUpgradeHeuristicType getSkirmishAIHeuristic() const { return m_skirmishAIHeuristic; }
	Int getOptions() const { return m_options; }
	Bool isDoNotTransfer() const { return m_hasExplicitOptions && m_options == RA3_UPGRADE_OPT_DO_NOT_TRANSFER; }
	Bool isPersistsInCampaign() const { return (m_options & 1) != 0; }
	Bool isNoUpgradeDiscount() const { return (m_options & 2) != 0; }
	Bool isObjectUpgradeProjected() const { return (m_options & 3) == RA3_UPGRADE_OPT_OBJECT_UPGRADE_PROJECTED; }
	const AsciiString &getIconImage() const { return m_iconImage; }
	const RA3GameDependency &getGameDependency() const { return m_dependency; }
	Bool hasPrerequisites() const { return !m_dependency.isEmpty(); }
	Bool isWaypointQueueable() const { return m_waypointQueueable; }

private:
	friend class RA3UpgradeCenter;
	friend class SageBinaryBinder;

	AsciiString m_name;
	AsciiString m_rawName;
	NameKeyType m_nameKey;
	UnsignedInt m_instanceId;
	Sage::Game m_game;
	RA3UpgradeMaskType m_upgradeMask;

	AsciiString m_displayName;
	AsciiString m_description;
	AsciiString m_typeDescription;
	AsciiString m_acquireHint;
	RA3UpgradeType m_type;
	Real m_buildTime;
	Int m_buildCost;
	AudioEventRTS m_researchSound;
	AsciiString m_researchCompleteEvaEvent;
	AudioEventRTS m_unitSpecificSound;
	UnsignedInt m_upgradeFXId;
	AsciiString m_upgradeFXName;
	AsciiString m_gainsUpgradeEva[3]; // 0 local, 1 ally, 2 enemy
	AsciiString m_losesUpgradeEva[3]; // 0 local, 1 ally, 2 enemy
	AsciiString m_productionStartedEva;
	AsciiString m_buildOnHoldEva;
	AsciiString m_buildCancelledEva;
	AsciiString m_useObjectTemplateForCostDiscount;
	AsciiString m_groupName;
	UnsignedInt m_groupOrder;
	RA3AIUpgradeHeuristicType m_skirmishAIHeuristic;
	Int m_options;
	Bool m_hasExplicitOptions;
	AsciiString m_iconImage;
	RA3GameDependency m_dependency;
	Bool m_waypointQueueable;
};

class RA3UpgradeCenter : public SubsystemInterface
{
public:
	RA3UpgradeCenter();
	virtual ~RA3UpgradeCenter() override;

	virtual void init() override;
	virtual void reset() override {}
	virtual void update() override {}

	void clear();
	void loadFromAssetManager(SageAssetManager *mgr);

	RA3UpgradeTemplate *createOrGet(const char *engineName, Sage::Game game = Sage::currentGame());

	const RA3UpgradeTemplate *findUpgrade(const char *name, Sage::Game preferredGame = Sage::currentGame()) const;
	const RA3UpgradeTemplate *findUpgrade(const AsciiString &name, Sage::Game preferredGame = Sage::currentGame()) const
	{
		return findUpgrade(name.str(), preferredGame);
	}
	const RA3UpgradeTemplate *findUpgradeByKey(NameKeyType key) const;
	const RA3UpgradeTemplate *findUpgradeById(UnsignedInt instanceId, Sage::Game game = Sage::currentGame()) const;
	const RA3UpgradeTemplate *findVeterancyUpgrade(VeterancyLevel level) const;

	Bool canAffordUpgrade(Player *player, const RA3UpgradeTemplate *upgradeTemplate, Bool displayReason = FALSE) const;

	const std::vector<RA3UpgradeTemplate *> &getAllUpgrades() const { return m_all; }

	static void parseRA3UpgradeTemplateINI(INI *ini, void *instance, void *store, const void *userData);
	static void xferUpgradeMask(Xfer *xfer, RA3UpgradeMaskType *mask);

private:
	void ensureVeterancyUpgrades();

	std::vector<RA3UpgradeTemplate *> m_all;
	std::map<std::string, RA3UpgradeTemplate *> m_byLowerName;
	std::map<NameKeyType, RA3UpgradeTemplate *> m_byKey;
	std::map<unsigned long long, RA3UpgradeTemplate *> m_byGameAndId;
	Int m_nextMaskBit;
	Bool m_veterancyUpgradesEnsured;
};

extern RA3UpgradeCenter *TheRA3UpgradeCenter;
