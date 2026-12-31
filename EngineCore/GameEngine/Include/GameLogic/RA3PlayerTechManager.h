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
// RA3PlayerTechManager.h -- Standalone 1:1 Red Alert 3 / Uprising per-player
// PlayerTechManager & RA3 player state (retail Player + 4896, sizeof=84B,
// vtable RA3 0x00C5BA78 / EP1 0x00C6DC00, init 0x008550F0 / 0x00863940,
// rank advance 0x00855180 / 0x00854850, hasTech 0x0083C320, hasPrereqs
// 0x0083C350, isDisabled 0x0083C3A0, canPurchase 0x00886540, purchase
// 0x008543B0, grantTech 0x00854300 / EP1 0x00862A80, xfer 0x00853110).
// Also hosts the player's standalone RA3UpgradeMaskType completed/in-progress
// upgrades and RA3 shared special-power timers so Zero Hour Player / Science /
// RankInfo / Upgrade / SpecialPower remain 100% unpolluted.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameCommon.h"
#include "Common/GameType.h"
#include "Common/Snapshot.h"
#include "GameLogic/RA3UpgradeTemplate.h"

#include <list>
#include <vector>

class Object;
class Player;
class RA3PlayerTech;
class RA3PlayerTemplate;
class RA3SpecialPowerTemplate;
class Xfer;

class RA3PlayerTechManager : public Snapshot
{
public:
	struct SharedPowerTimer
	{
		UnsignedInt templateID = 0;
		UnsignedInt readyFrame = 0;
	};

	explicit RA3PlayerTechManager(Player *owner);
	virtual ~RA3PlayerTechManager();

	void init(const RA3PlayerTemplate *tmpl);
	void update();

	const RA3PlayerTemplate *getPlayerTemplate() const { return m_playerTemplate; }

	// --- Rank & Tech Points (0x008550F0 / 0x00855180 / 0x00854850) ---
	Int getRankLevel() const { return m_rankLevel; }
	Int getMaxRankLevel() const;
	Int getRankPoints() const { return m_rankPoints; }
	Int getNextRankPoints() const { return m_nextRankPoints; }
	Int getPrevRankPoints() const { return m_prevRankPoints; }
	Int getTechPoints() const { return m_techPoints; }

	Bool setRankLevel(Int newRankLevel);
	Bool addRankPoints(Int delta);
	void addTechPoints(Int delta);
	void setTechPoints(Int points);
	/// the points the ranks may give in all, -1: no limit (+56, 0x854850)
	Int getMaxTechPoints() const { return m_maxTechPoints; }
	void setMaxTechPoints(Int points) { m_maxTechPoints = points; }

	// --- Secret Protocols / PlayerTech (0x0083C320 .. 0x008543B0) ---
	Bool hasTech(const RA3PlayerTech *tech) const;
	Bool hasPrerequisites(const RA3PlayerTech *tech) const;
	Bool isTechDisabled(const RA3PlayerTech *tech) const;
	void setTechDisabled(const RA3PlayerTech *tech, Bool disabled);
	Bool canPurchaseTech(const RA3PlayerTech *tech) const;
	Bool purchaseTech(const RA3PlayerTech *tech);
	Bool grantTech(const RA3PlayerTech *tech, Bool playEffects = TRUE);

	const std::vector<const RA3PlayerTech *> &getAcquiredTechs() const { return m_acquiredTechs; }
	const std::vector<const RA3PlayerTech *> &getDisabledTechs() const { return m_disabledTechs; }

	// --- TechProductionBonuses (0: BuildCost, 1: BuildTime, 2: Harvester) ---
	Real getProductionBonus(Int which) const;
	/// (8529B0) from a power: three numbers for himself, three for his allies; 0 changes nothing. (Not saved here: the power gives them again)
	void giveProductionBonus(const Real mine[3], const Real allies[3]);

	// --- Standalone RA3 Player Upgrades ---
	const RA3UpgradeMaskType &getCompletedUpgradeMask() const { return m_completedUpgrades; }
	const RA3UpgradeMaskType &getInProgressUpgradeMask() const { return m_inProgressUpgrades; }
	Bool hasUpgradeComplete(const RA3UpgradeTemplate *upg) const;
	Bool hasUpgradeInProduction(const RA3UpgradeTemplate *upg) const;
	void addUpgrade(const RA3UpgradeTemplate *upg, RA3UpgradeStatusType status);
	void removeUpgrade(const RA3UpgradeTemplate *upg);

	// --- Shared SpecialPower Ready Timers (0x006E40E0) ---
	Bool hasSharedPowerTimer(const RA3SpecialPowerTemplate *sp) const;
	void resetOrStartSpecialPowerReadyFrame(const RA3SpecialPowerTemplate *sp);
	UnsignedInt getOrStartSpecialPowerReadyFrame(const RA3SpecialPowerTemplate *sp);
	void expressSpecialPowerReadyFrame(const RA3SpecialPowerTemplate *sp, UnsignedInt frame);
	void addNewSharedSpecialPowerTimer(const RA3SpecialPowerTemplate *sp, UnsignedInt frame);
	void updateSharedPowerTimers();

	// --- SpellBook & StoreTemplateID stack ---
	ObjectID getSpellBookID() const { return m_spellBookID; }
	void setSpellBookID(ObjectID id) { m_spellBookID = id; }
	void storePush(const AsciiString &name) { m_templateIdStore.push_back(name); }
	UnsignedInt storeCount() const { return (UnsignedInt)m_templateIdStore.size(); }
	AsciiString storePop();

	// Snapshot
	virtual void crc(Xfer *xfer) override;
	virtual void xfer(Xfer *xfer) override;
	virtual void loadPostProcess() override {}

private:
	Real givesBonus(Bool toHimself, Int which) const;
	Real m_powerBonus[2][3] = {};		///< to his allies, to himself
	void applyInitialFactionUpgrades();
	SharedPowerTimer *findSharedPowerTimer(const RA3SpecialPowerTemplate *sp) const;
	Bool gainRankPoints();				///< (859690) a frame's. FALSE: once a second, as before
	void notifyObjectsOfTechGranted(const RA3PlayerTech *tech, Bool playEffects);

	Player *m_owner;
	const RA3PlayerTemplate *m_playerTemplate;

	Int m_rankLevel;
	Int m_rankPoints;
	Int m_prevRankPoints;
	Int m_nextRankPoints;
	Int m_techPoints;
	Int m_maxTechPoints;
	Int m_rankTechPointsGiven;
	Real m_rankPointCarry;				///< (+44's fraction)

	std::vector<const RA3PlayerTech *> m_acquiredTechs;
	std::vector<const RA3PlayerTech *> m_disabledTechs;

	RA3UpgradeMaskType m_completedUpgrades;
	RA3UpgradeMaskType m_inProgressUpgrades;
	std::vector<const RA3UpgradeTemplate *> m_completedUpgradeList;
	std::vector<const RA3UpgradeTemplate *> m_inProgressUpgradeList;

	mutable std::list<SharedPowerTimer> m_sharedPowerTimers;

	ObjectID m_spellBookID;
	std::vector<AsciiString> m_templateIdStore;
};
