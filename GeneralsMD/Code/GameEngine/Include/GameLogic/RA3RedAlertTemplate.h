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
// RA3RedAlertTemplate.h -- Standalone 1:1 Red Alert 3 / Uprising
// RedAlertTemplate asset and store (AssetTypeRedAlert.xsd: RedAlertTemplate
// 0xF6D753D1, RA3 sizeof=92B / EP1 sizeof=96B, retail RA3 0x0083A0F0 /
// EP1 0x00848EB0).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"

#include <map>
#include <vector>

class SageAssetManager;
namespace Sage { struct Asset; }

class RA3RedAlertTemplate
{
public:
	RA3RedAlertTemplate();

	Bool initFromAsset(const Sage::Asset &asset, Sage::Game game);

	const AsciiString &getName() const { return m_name; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }

	Real getOrangeAreaThreatThreshold() const { return m_orangeAreaThreatThreshold; }
	Real getRedAreaThreatThreshold() const { return m_redAreaThreatThreshold; }
	Real getMaxAllowedThreat() const { return m_maxAllowedThreat; }
	Real getKillThreatMultiplier() const { return m_killThreatMultiplier; }
	Real getDeathThreatMultiplier() const { return m_deathThreatMultiplier; }
	Real getThreatDecayPerSecond(Int level) const { return m_threatDecayPerSecond[level >= 0 && level < 3 ? level : 0]; }
	Real getTechPointMultiplier(Int level) const { return m_techPointMultiplier[level >= 0 && level < 3 ? level : 0]; }

	Real getBuildingDamagePerSecond() const { return m_buildingDamagePerSecond; }
	Real getUpdatedBuildingDamagePerSecond() const { return m_updatedBuildingDamagePerSecond; }
	Real getBuildingDamageIncreaseTime() const { return m_buildingDamageIncreaseTime; }

	const AsciiString &getEvaInitiateOwner() const { return m_evaInitiateOwner; }
	const AsciiString &getEvaInitiateAlly() const { return m_evaInitiateAlly; }
	const AsciiString &getEvaInitiateEnemy() const { return m_evaInitiateEnemy; }

	UnsignedInt getMaxDepositChunkSize() const { return m_maxDepositChunkSize; }

	const AsciiString &getAreaEffect(Int level) const { return m_areaEffects[level >= 0 && level < 3 ? level : 0]; }
	const AsciiString &getRedAlertEffect() const { return m_redAlertEffect; }

	Bool isDisableNonRepairability() const { return m_disableNonRepairability; }
	Bool isDisableStructureBuilding() const { return m_disableStructureBuilding; }
	Bool isShowAllUnitsAndStructures() const { return m_showAllUnitsAndStructures; }

private:
	AsciiString m_name;
	UnsignedInt m_instanceId;
	Sage::Game m_game;

	Real m_orangeAreaThreatThreshold;
	Real m_redAreaThreatThreshold;
	Real m_maxAllowedThreat;
	Real m_killThreatMultiplier;
	Real m_deathThreatMultiplier;
	Real m_threatDecayPerSecond[3];
	Real m_techPointMultiplier[3];

	Real m_buildingDamagePerSecond;
	Real m_updatedBuildingDamagePerSecond;
	Real m_buildingDamageIncreaseTime;

	AsciiString m_evaInitiateOwner;
	AsciiString m_evaInitiateAlly;
	AsciiString m_evaInitiateEnemy;

	UnsignedInt m_maxDepositChunkSize;
	AsciiString m_areaEffects[3];
	AsciiString m_redAlertEffect;

	Bool m_disableNonRepairability;
	Bool m_disableStructureBuilding;
	Bool m_showAllUnitsAndStructures;
};

class RA3RedAlertTemplateStore : public SubsystemInterface
{
public:
	RA3RedAlertTemplateStore();
	virtual ~RA3RedAlertTemplateStore() override;

	virtual void init() override {}
	virtual void reset() override {}
	virtual void update() override {}

	void clear();
	void loadFromAssetManager(SageAssetManager *mgr);

	const RA3RedAlertTemplate *findTemplateById(UnsignedInt instanceId, Sage::Game game = Sage::currentGame()) const;
	const RA3RedAlertTemplate *findTemplate(const char *name, Sage::Game game = Sage::currentGame()) const;

private:
	std::vector<RA3RedAlertTemplate *> m_all;
	std::map<unsigned long long, RA3RedAlertTemplate *> m_byGameAndId;
};

extern RA3RedAlertTemplateStore *TheRA3RedAlertTemplateStore;
