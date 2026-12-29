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
// RA3PlayerTechManager.cpp -- Standalone 1:1 Red Alert 3 / Uprising per-player
// PlayerTechManager (retail 0x008550F0 / 0x00854300 / 0x00853110).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3PlayerTechRank.h"
#include "GameLogic/RA3PlayerTechUpgradeBinding.h"
#include "GameLogic/RA3PlayerTemplate.h"
#include "GameLogic/RA3RedAlertManager.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>

//-------------------------------------------------------------------------------------------------
RA3PlayerTechManager::RA3PlayerTechManager(Player *owner)
	: m_owner(owner),
	  m_playerTemplate(nullptr),
	  m_rankLevel(0),
	  m_rankPoints(0),
	  m_prevRankPoints(0),
	  m_nextRankPoints(INT_MAX),
	  m_techPoints(0),
	  m_maxTechPoints(-1),
	  m_rankTechPointsGiven(0),
	  m_rankPointCarry(0.0f),
	  m_spellBookID(INVALID_ID)
{
	m_completedUpgrades.clear();
	m_inProgressUpgrades.clear();
}

//-------------------------------------------------------------------------------------------------
RA3PlayerTechManager::~RA3PlayerTechManager()
{
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::init(const RA3PlayerTemplate *tmpl)
{
	m_playerTemplate = tmpl;
	m_rankLevel = 0;
	m_rankPoints = 0;
	m_prevRankPoints = 0;
	m_nextRankPoints = INT_MAX;
	m_techPoints = 0;
	m_maxTechPoints = -1;
	m_rankTechPointsGiven = 0;
	m_rankPointCarry = 0.0f;
	m_acquiredTechs.clear();
	m_disabledTechs.clear();
	m_completedUpgrades.clear();
	m_inProgressUpgrades.clear();
	m_completedUpgradeList.clear();
	m_inProgressUpgradeList.clear();
	m_sharedPowerTimers.clear();
	m_spellBookID = INVALID_ID;
	m_templateIdStore.clear();

	if (!tmpl)
		return;

	applyInitialFactionUpgrades();

	if (!tmpl->hasPlayerTechManager())
	{
		m_rankLevel = 1;
		return;
	}
	// (8550F0, E1) the first rank, his DefaultTech, and then his points are InitialTechPoints, whatever the rank gave: they count as given (854850's
	// maximum). GGC_RA3_TECH_START_OLD=1, and the other games: the points and the technology first, and the rank's points on top
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TECH_START_OLD");
	const Bool rankFirst = Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
	const Int points = (Int)tmpl->getInitialTechPoints();
	const auto firstRank = [this, tmpl]()
	{
		if (tmpl->getTechRanks().empty())
			m_rankLevel = 1;
		else
			setRankLevel(1);
	};
	if (rankFirst)
		firstRank();
	else
		m_techPoints = points;
	if (tmpl->getDefaultTech())
		grantTech(tmpl->getDefaultTech(), FALSE);
	if (rankFirst)
		m_techPoints = m_rankTechPointsGiven = points;
	else
		firstRank();
	if (getenv("GGC_RA3_MAP_DATA_LOG"))
		fprintf(stderr, "[ra3mapdata] player of %s: %d protocol points, %u per second\n", tmpl->getEngineName().str(), m_techPoints,
		        tmpl->getTechRankPointsPerSecond());
}

//-------------------------------------------------------------------------------------------------
/** 8557A0 (E1 + E2: 855EC5-855EED), the player's own beginning, before his technologies (8550F0): each InitialUpgrade of his template (+124) that
	* there is is given to him, done (84D7C0 with 2), whatever its Type. He has no objects yet; the three the data have (Upgrade_AlliesFaction,
	* _SovietFaction, _JapanFaction) have no announcement. GGC_RA3_FACTION_UPGRADE_OLD=1: none */
void RA3PlayerTechManager::applyInitialFactionUpgrades()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_FACTION_UPGRADE_OLD");
	if (!m_playerTemplate || !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() ||
	    (old != nullptr && old[0] == '1'))
		return;

	static const Bool log = getenv("GGC_RA3_ASSIST_LOG") != nullptr && getenv("GGC_RA3_ASSIST_LOG")[0] == '1';
	for (const RA3UpgradeTemplate *upgrade : m_playerTemplate->getInitialUpgrades())
	{
		if (upgrade == nullptr)
			continue;
		addUpgrade(upgrade, RA3_UPGRADE_STATUS_COMPLETE);
		if (log)
			fprintf(stderr, "[factionupgrade] player %d (%s): %s given at its start\n", m_owner ? (int)m_owner->getPlayerIndex() : -1,
			        m_playerTemplate->getSide().str(), upgrade->getUpgradeName().str());
	}
}

//-------------------------------------------------------------------------------------------------
/// (855180, E1: the template's +168) as many as it has TechRanks; one without them: 1
Int RA3PlayerTechManager::getMaxRankLevel() const
{
	const Int ranks = m_playerTemplate ? (Int)m_playerTemplate->getTechRanks().size() : 0;
	return ranks > 0 ? ranks : 1;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTechManager::setRankLevel(Int newRankLevel)
{
	if (!m_playerTemplate || m_playerTemplate->getTechRanks().empty())
		return FALSE;

	const std::vector<const RA3PlayerTechRank *> &ranks = m_playerTemplate->getTechRanks();
	const Int maxRanks = (Int)ranks.size();
	if (newRankLevel < 1)
		newRankLevel = 1;
	if (newRankLevel > maxRanks)
		newRankLevel = maxRanks;
	if (newRankLevel == m_rankLevel)
		return FALSE;

	if (newRankLevel > m_rankLevel)
	{
		for (Int r = m_rankLevel + 1; r <= newRankLevel; ++r)
		{
			const RA3PlayerTechRank *rank = ranks[r - 1];
			if (!rank)
				continue;
			// 0x854850: under a maximum of the scripts' (PLAYER_SET_MAX_PLAYER_POWER_POINTS) the ranks give no more in all
			Int given = (Int)rank->getTechPointsGranted();
			if (m_maxTechPoints >= 0)
			{
				if (m_rankTechPointsGiven >= m_maxTechPoints)
					given = 0;
				else if (m_techPoints + given > m_maxTechPoints)
					given = m_maxTechPoints - m_techPoints;
			}
			m_rankTechPointsGiven += given;
			m_techPoints += given;
			if (m_techPoints < 0)
				m_techPoints = 0;

			const Int needed = m_playerTemplate->getCumulativePointsForRank(r);
			if (m_rankPoints < needed)
				m_rankPoints = needed;

			const std::vector<const RA3PlayerTech *> &granted = rank->getTechGranted();
			for (size_t k = 0; k < granted.size(); ++k)
				grantTech(granted[k], FALSE);

			m_prevRankPoints = needed;
		}
	}
	else
	{
		m_prevRankPoints = m_playerTemplate->getCumulativePointsForRank(newRankLevel);
	}

	m_rankLevel = newRankLevel;
	m_nextRankPoints = (newRankLevel < maxRanks) ? m_playerTemplate->getCumulativePointsForRank(newRankLevel + 1) : INT_MAX;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (857840, 855180, E1) the points come on top of what he has, and he goes up as long as they reach for the next rank. (Its points begin at 0 again with
	* each rank, ours add up: the same ranks.) GGC_RA3_RANK_POINTS_OLD=1, and the other games: times Generals' SkillPointsModifier, rounded up; fewer
	* points take some away, and beyond the last rank's none are kept */
Bool RA3PlayerTechManager::addRankPoints(Int delta)
{
	if (!m_owner || !m_playerTemplate || m_playerTemplate->getTechRanks().empty())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RANK_POINTS_OLD");
	const Bool original = Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
	if (!original)
		delta = (Int)ceilf(m_owner->getSkillPointsModifier() * INT_TO_REAL(delta));
	if (delta == 0 || (original && delta < 0))
		return FALSE;

	const Int last = getMaxRankLevel();
	m_rankPoints += delta;
	if (!original)
		m_rankPoints = std::max(std::min(m_playerTemplate->getCumulativePointsForRank(last), m_rankPoints), 0);

	const Int before = m_rankLevel;
	while (m_rankLevel < last && m_rankPoints >= m_nextRankPoints)
		setRankLevel(m_rankLevel + 1);
	return m_rankLevel > before;
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::addTechPoints(Int delta)
{
	m_techPoints += delta;
	if (m_techPoints < 0)
		m_techPoints = 0;
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::setTechPoints(Int points)
{
	m_techPoints = points < 0 ? 0 : points;
}

//-------------------------------------------------------------------------------------------------
/// (83C320, E1)
Bool RA3PlayerTechManager::hasTech(const RA3PlayerTech *tech) const
{
	return tech != nullptr && std::find(m_acquiredTechs.begin(), m_acquiredTechs.end(), tech) != m_acquiredTechs.end();
}

//-------------------------------------------------------------------------------------------------
/// (83C350, E1) all of its TechDependencies are his; none given: yes
Bool RA3PlayerTechManager::hasPrerequisites(const RA3PlayerTech *tech) const
{
	if (tech == nullptr)
		return FALSE;
	const std::vector<const RA3PlayerTech *> &needed = tech->getTechDependencies();
	return std::all_of(needed.begin(), needed.end(), [this](const RA3PlayerTech *t) { return hasTech(t); });
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTechManager::isTechDisabled(const RA3PlayerTech *tech) const
{
	if (!tech)
		return TRUE;
	return std::find(m_disabledTechs.begin(), m_disabledTechs.end(), tech) != m_disabledTechs.end();
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::setTechDisabled(const RA3PlayerTech *tech, Bool disabled)
{
	if (!tech)
		return;
	auto it = std::find(m_disabledTechs.begin(), m_disabledTechs.end(), tech);
	if (disabled)
	{
		if (it == m_disabledTechs.end())
			m_disabledTechs.push_back(tech);
	}
	else if (it != m_disabledTechs.end())
	{
		m_disabledTechs.erase(it);
	}
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_PURCHASE_TECH_OLD=1, and the other games: one that costs nothing is not for sale; an order for one he has already, or one a script has
/// closed, does nothing
static Bool sellsAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PURCHASE_TECH_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/// (886540, E1) what the computer asks before it wants one, and our interface
Bool RA3PlayerTechManager::canPurchaseTech(const RA3PlayerTech *tech) const
{
	if (tech == nullptr || hasTech(tech) || isTechDisabled(tech) || !hasPrerequisites(tech))
		return FALSE;
	const Int cost = (Int)tech->getTechPointsRequired();
	return cost <= m_techPoints && (cost != 0 || sellsAsOriginal());
}

//-------------------------------------------------------------------------------------------------
/// (8543B0, E1) the order itself only asks for what it depends on and for the points: they go also for one he has already (two orders in one
/// frame: a bug of the original's, kept)
Bool RA3PlayerTechManager::purchaseTech(const RA3PlayerTech *tech)
{
	const Bool sells = sellsAsOriginal() ? tech != nullptr && hasPrerequisites(tech) && (Int)tech->getTechPointsRequired() <= m_techPoints
		: canPurchaseTech(tech);
	if (!sells)
		return FALSE;
	addTechPoints(-(Int)tech->getTechPointsRequired());
	return grantTech(tech, TRUE);
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTechManager::grantTech(const RA3PlayerTech *tech, Bool playEffects)
{
	// (854300, 854323, E2; Uprising 862A80) one he has already: nothing at all, nobody hears of it
	if (tech == nullptr || hasTech(tech))
		return FALSE;

	m_acquiredTechs.push_back(tech);

	// 1. PlayerTechUpgradeBinding (0x0084DC70 / EP1 0x0085C320)
	if (m_playerTemplate && m_playerTemplate->getUpgradeBinding())
	{
		const std::vector<RA3PlayerTechUpgradeBinding::Entry> &entries = m_playerTemplate->getUpgradeBinding()->getEntries();
		for (size_t i = 0; i < entries.size(); ++i)
		{
			if (entries[i].tech == tech && entries[i].upgrade && entries[i].upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER)
				addUpgrade(entries[i].upgrade, RA3_UPGRADE_STATUS_COMPLETE);
		}
	}

	// 2. Notify SpecialPowerModules (wake + 0x0070AAA0 leech recharge) & EP1 GrantFX
	notifyObjectsOfTechGranted(tech, playEffects);

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::notifyObjectsOfTechGranted(const RA3PlayerTech *tech, Bool playEffects)
{
	if (!TheGameLogic || !m_owner || !tech)
		return;

	const Bool leechOn = RA3SpecialPowerModule::ra3LeechOn();
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_owner)
			continue;
		for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
		{
			RA3SpecialPowerModule *spm = RA3SpecialPowerModule::fromBehavior(*m);
			if (!spm)
				continue;
			if (spm->getRequiredPlayerTech() == tech)
			{
				spm->onPlayerTechUnlocked();
				// Uprising (862A80 -> 848240 -> each module's 71D580 -> 6FE050, E1): the GrantFX at the object whose power needs the
				// technology, whatever kind it is (FX_YurikoPowerUp: Yuriko's nine skills)
				if (tech->getGrantFXId() != 0)
					SageFXListStore::playFXListById(tech->getGrantFXId(), o->getPosition(), o->getTransformMatrix(), o, nullptr, nullptr);
			}
			if (leechOn)
			{
				spm->ra3Leech(tech);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_PRODUCTION_BONUS_OLD=1, and the other games: what a player who is out has given still counts, and all together may take more than all
static Bool bonusAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PRODUCTION_BONUS_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/// (8532D0, E1) what a player's TechProductionBonuses give to himself, or to his allies
Real RA3PlayerTechManager::givesBonus(Bool toHimself, Int which) const
{
	if (m_powerBonus[toHimself ? 1 : 0][which] != 0.0f)
		return m_powerBonus[toHimself ? 1 : 0][which];
	Real given = 0.0f;
	for (const RA3TechProductionBonusInfo &b : getPlayerTemplate()->getTechProductionBonuses())
		if (b.requiredTech != nullptr && hasTech(b.requiredTech))
			given += toHimself ? b.mine[which] : b.allies[which];
	return given;
}

void RA3PlayerTechManager::giveProductionBonus(const Real mine[3], const Real allies[3])
{
	for (Int which = 0; which < 3; ++which)
	{
		if (mine[which] != 0.0f)
			m_powerBonus[1][which] = mine[which];
		if (allies[which] != 0.0f)
			m_powerBonus[0][which] = allies[which];
	}
}

/** (83EFD0, 8529B0, E1) what he and his allies give him, added up, for those who are still in the game; no less than -1, which leaves nothing. (The
	* original writes it into three lists at the moment a technology comes, one entry for each giver; ours asks the technologies each time) */
Real RA3PlayerTechManager::getProductionBonus(Int which) const
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || which < 0 || which > 2 || !ThePlayerList || !m_owner)
		return 0.0f;
	const Bool original = bonusAsOriginal();
	Real sum = 0.0f;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *giver = ThePlayerList->getNthPlayer(i);
		const RA3PlayerTechManager *his = giver ? RA3Player::techManagerOf(giver) : nullptr;
		if (his == nullptr || his->getPlayerTemplate() == nullptr || (original && giver->isPlayerDead()))
			continue;
		const Bool himself = giver == m_owner;
		const Bool friends = himself || (giver->getDefaultTeam() && m_owner->getDefaultTeam() &&
			m_owner->getRelationship(giver->getDefaultTeam()) == ALLIES && giver->getRelationship(m_owner->getDefaultTeam()) == ALLIES);
		if (friends)
			sum += his->givesBonus(himself, which);
	}
	return original ? std::max(sum, -1.0f) : sum;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTechManager::hasUpgradeComplete(const RA3UpgradeTemplate *upg) const
{
	return upg ? m_completedUpgrades.testForAll(upg->getUpgradeMask()) : FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTechManager::hasUpgradeInProduction(const RA3UpgradeTemplate *upg) const
{
	return upg ? m_inProgressUpgrades.testForAll(upg->getUpgradeMask()) : FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (83F140, 83F240, E1) each object of the player's: its upgrade modules hear of a player upgrade. Only those in his own list of teams (84A324 and
/// 84A409: +168, once), not those in a computer's teams of the map. GGC_RA3_UPGRADE_TOLD_OLD=1: them too
template <class Tell>
static void tellObjects(Player *owner, Tell tell)
{
	if (owner == nullptr)
		return;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_UPGRADE_TOLD_OLD");
	RA3Player *own = Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') ? RA3Player::of(owner) : nullptr;
	auto one = [own, &tell](Object *obj)
	{
		if (own == nullptr || !own->isInScriptsTeam(obj))
			tell(obj);
	};
	owner->iterateObjects([](Object *obj, void *with) { (*static_cast<decltype(one) *>(with))(obj); }, &one);
}

static void addOnce(std::vector<const RA3UpgradeTemplate *> &list, const RA3UpgradeTemplate *upg)
{
	if (std::find(list.begin(), list.end(), upg) == list.end())
		list.push_back(upg);
}

static void takeOut(std::vector<const RA3UpgradeTemplate *> &list, const RA3UpgradeTemplate *upg)
{
	list.erase(std::remove(list.begin(), list.end(), upg), list.end());
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_UPGRADE_LOST_OLD=1, and the other games (not read): his objects hear of an upgrade the first time only, and when it is
/// lost they only look at their weapons again
static Bool lossUndoesModules()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_UPGRADE_LOST_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/** (84D7C0, 84A320, E1) in production, or complete: then it is no longer in production and his objects' modules are told, again when he
	* had it already. (Not here: who hears that somebody has it now or has lost it, the template's six ...GainsUpgrade / ...LosesUpgradeEvaEvent,
	* 84A320, 84A400; the data has none, E2) */
void RA3PlayerTechManager::addUpgrade(const RA3UpgradeTemplate *upg, RA3UpgradeStatusType status)
{
	if (upg == nullptr)
		return;
	const RA3UpgradeMaskType &bit = upg->getUpgradeMask();
	if (status == RA3_UPGRADE_STATUS_IN_PRODUCTION)
	{
		m_inProgressUpgrades.set(bit);
		addOnce(m_inProgressUpgradeList, upg);
	}
	else if (status == RA3_UPGRADE_STATUS_COMPLETE)
	{
		m_inProgressUpgrades.clear(bit);
		takeOut(m_inProgressUpgradeList, upg);
		const Bool had = hasUpgradeComplete(upg);
		m_completedUpgrades.set(bit);
		addOnce(m_completedUpgradeList, upg);
		if (!had || lossUndoesModules())
			tellObjects(m_owner, [](Object *obj) { obj->updateUpgradeModules(); });
	}
}

//-------------------------------------------------------------------------------------------------
/** (84A4E0, 84A400 -> 83F240 -> 75D4B0, E1) out of both sets; when it was complete, or is one of the objects' own, each of his objects loses it: the modules it had set
	* off are undone, but the permanent ones (RA3ObjectExtension::removeUpgrade) */
void RA3PlayerTechManager::removeUpgrade(const RA3UpgradeTemplate *upg)
{
	if (upg == nullptr)
		return;
	const Bool had = hasUpgradeComplete(upg);
	m_inProgressUpgrades.clear(upg->getUpgradeMask());
	m_completedUpgrades.clear(upg->getUpgradeMask());
	takeOut(m_inProgressUpgradeList, upg);
	takeOut(m_completedUpgradeList, upg);
	if (!had && !(lossUndoesModules() && upg->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT))
		return;
	if (lossUndoesModules())
		tellObjects(m_owner, [upg](Object *obj) { RA3ObjectExtension::removeUpgrade(obj, upg); });
	else if (RA3WeaponSet::ra3NativeWeaponSlotsOn())
		tellObjects(m_owner, [](Object *obj) { RA3ObjectExtension::refreshNativeWeaponSet(obj); });
}

//-------------------------------------------------------------------------------------------------
/// the shared timer of a power (the list at the original's +536), nullptr: none yet
RA3PlayerTechManager::SharedPowerTimer *RA3PlayerTechManager::findSharedPowerTimer(const RA3SpecialPowerTemplate *sp) const
{
	if (sp != nullptr)
		for (SharedPowerTimer &timer : m_sharedPowerTimers)
			if (timer.templateID == sp->getID())
				return &timer;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTechManager::hasSharedPowerTimer(const RA3SpecialPowerTemplate *sp) const
{
	return findSharedPowerTimer(sp) != nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (845430, E1; 839C50) the power was used: ready after its reload time, one frame at least, whether it had a timer or not.
	* GGC_RA3_SHARED_START_OLD=1: a new timer is ready at once, as before. (A template with
	* RESPECT_RECHARGE_TIME_DISCOUNT takes 1 + the player's +504 times as long: 8557A0 sets that to 0 and nobody else writes it, E2) */
void RA3PlayerTechManager::resetOrStartSpecialPowerReadyFrame(const RA3SpecialPowerTemplate *sp)
{
	if (sp == nullptr || TheGameLogic == nullptr)
		return;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHARED_START_OLD");
	const Bool on = Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt reload = on ? std::max(sp->getReloadFrames(), 1u) : sp->getReloadFrames();
	if (SharedPowerTimer *timer = findSharedPowerTimer(sp))
		timer->readyFrame = now + reload;
	else
		addNewSharedSpecialPowerTimer(sp, on ? now + reload : now);
}

//-------------------------------------------------------------------------------------------------
/// (8456F0, E1) the first one asked for is ready now
UnsignedInt RA3PlayerTechManager::getOrStartSpecialPowerReadyFrame(const RA3SpecialPowerTemplate *sp)
{
	if (sp == nullptr || TheGameLogic == nullptr)
		return 0;
	if (const SharedPowerTimer *timer = findSharedPowerTimer(sp))
		return timer->readyFrame;
	const UnsignedInt now = TheGameLogic->getFrame();
	addNewSharedSpecialPowerTimer(sp, now);
	return now;
}

//-------------------------------------------------------------------------------------------------
/// (8455D0, E1) ready at a frame given
void RA3PlayerTechManager::expressSpecialPowerReadyFrame(const RA3SpecialPowerTemplate *sp, UnsignedInt frame)
{
	if (SharedPowerTimer *timer = findSharedPowerTimer(sp))
		timer->readyFrame = frame;
	else
		addNewSharedSpecialPowerTimer(sp, frame);
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::addNewSharedSpecialPowerTimer(const RA3SpecialPowerTemplate *sp, UnsignedInt frame)
{
	if (sp != nullptr)
		m_sharedPowerTimers.push_back(SharedPowerTimer{ sp->getID(), frame });
}

//-------------------------------------------------------------------------------------------------
namespace
{
struct SharedSourceScanCtx
{
	const RA3SpecialPowerTemplate *sp;
	Int builtCount;
	Int usableCount;

	static void visit(Object *obj, void *userData)
	{
		SharedSourceScanCtx *c = static_cast<SharedSourceScanCtx *>(userData);
		if (!obj || obj->isEffectivelyDead() || obj->getStatusBits().test(OBJECT_STATUS_DESTROYED) ||
		    obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION))
			return;
		const RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, c->sp);
		if (!spm)
			return;
		++c->builtCount;
		if (spm->ra3SharedSourceUsable())
			++c->usableCount;
	}
};
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::updateSharedPowerTimers()
{
	if (!m_owner || m_sharedPowerTimers.empty() || !TheRA3SpecialPowerStore || !TheGameLogic)
		return;
	const Bool removeOn = RA3SpecialPowerModule::ra3SharedBuiltOn();
	const Bool pauseOn = RA3SpecialPowerModule::ra3SharedPauseOn();
	if (!removeOn && !pauseOn)
		return;

	const UnsignedInt now = TheGameLogic->getFrame();
	for (auto it = m_sharedPowerTimers.begin(); it != m_sharedPowerTimers.end(); )
	{
		const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore->findSpecialPowerTemplateByID(it->templateID);
		if (sp == nullptr || !sp->ra3SharedSync())
		{
			++it;
			continue;
		}
		SharedSourceScanCtx c = { sp, 0, 0 };
		m_owner->iterateObjects(SharedSourceScanCtx::visit, &c);
		if (removeOn && c.builtCount == 0)
		{
			if (RA3SpecialPowerModule::ra3SharedTimerLog())
				fprintf(stderr, "[sharedtimer] t=%u player %d %s: entry removed (ready %u), no built source\n",
				        now, (int)m_owner->getPlayerIndex(), sp->getName().str(), it->readyFrame);
			it = m_sharedPowerTimers.erase(it);
			continue;
		}
		if (pauseOn && c.usableCount == 0 && it->readyFrame > now && it->readyFrame < 0xFFFFFFFFu)
		{
			++it->readyFrame;
			if (RA3SpecialPowerModule::ra3SharedTimerLog() && now % LOGICFRAMES_PER_SECOND == 0)
				fprintf(stderr, "[sharedtimer] t=%u player %d %s: held (ready %u, built %d, usable 0)\n",
				        now, (int)m_owner->getPlayerIndex(), sp->getName().str(), it->readyFrame, (int)c.builtCount);
		}
		++it;
	}
}

//-------------------------------------------------------------------------------------------------
/** (859690, 83BDA0, 857840, 855180, E1) every frame the template's points of a second (8550F0: / 15), times the red alert's TechPointMultiplier of now; none in the
	* last rank, nor once the ranks have given the scripts' maximum of tech points. The original's points (+44) are a Real and begin at 0 again with each rank;
	* ours are the whole ones of all ranks, and the fraction. GGC_RA3_RANK_PER_FRAME_OLD=1, and the other games: once a second */
Bool RA3PlayerTechManager::gainRankPoints()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RANK_PER_FRAME_OLD");
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		return FALSE;
	const Int last = getMaxRankLevel();
	if (m_rankLevel >= last || (UnsignedInt)m_rankTechPointsGiven >= (UnsignedInt)m_maxTechPoints)
		return TRUE;
	const RA3RedAlertManager *alert = RA3Player::of(m_owner)->getRA3RedAlertManager();
	const Real each = (Real)((double)m_playerTemplate->getTechRankPointsPerSecond() / (double)LOGICFRAMES_PER_SECOND);
	const Real gain = (Real)((double)(alert ? alert->getTechPointMultiplier() : 1.0f) * each);
	if (!(gain >= 0.0f))
		return TRUE;
	Real points = gain + ((Real)(m_rankPoints - m_playerTemplate->getCumulativePointsForRank(m_rankLevel)) + m_rankPointCarry);
	while (m_rankLevel < last)
	{
		const RA3PlayerTechRank *rank = m_playerTemplate->getTechRanks()[m_rankLevel - 1];
		if (rank == nullptr || (double)rank->getExperiencePointsToNextRank() > points)
			break;
		points = std::max((Real)(points - (double)rank->getExperiencePointsToNextRank()), 0.0f);
		m_rankPoints = m_nextRankPoints;
		if (!setRankLevel(m_rankLevel + 1))
			break;
	}
	m_rankPoints = m_playerTemplate->getCumulativePointsForRank(m_rankLevel) + REAL_TO_INT_FLOOR(points);
	m_rankPointCarry = points - (Real)REAL_TO_INT_FLOOR(points);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::update()
{
	if (!m_owner || !TheGameLogic)
		return;

	// Per-frame shared special-power timer maintenance (0x006E40E0)
	updateSharedPowerTimers();
	if (RA3RedAlertManager *alert = RA3Player::of(m_owner)->getRA3RedAlertManager())
		alert->update();		// (859D50: before the rank points)
	const Bool gains = m_playerTemplate != nullptr && m_playerTemplate->hasPlayerTechManager() && !m_owner->isPlayerObserver() &&
		m_playerTemplate->getTechRankPointsPerSecond() != 0;
	const Bool gained = gains && gainRankPoints();

	if (RA3RedAlertManager *alert = RA3Player::of(m_owner)->getRA3RedAlertManager())
		alert->updateDeposit();

	// Per-second threat decay, RedAlert building damage, and TechRank point accumulation
	if (TheGameLogic->getFrame() == 0 || TheGameLogic->getFrame() % LOGICFRAMES_PER_SECOND != 0)
		return;

	RA3RedAlertManager *ram = RA3Player::of(m_owner)->getRA3RedAlertManager();
	const Real techMult = ram ? ram->getTechPointMultiplier() : 1.0f;
	if (ram)
		ram->updateOneSecond();

	if (!gains || gained)
		return;

	m_rankPointCarry += (Real)m_playerTemplate->getTechRankPointsPerSecond() * techMult;
	const Int whole = REAL_TO_INT_FLOOR(m_rankPointCarry);
	if (whole > 0)
	{
		m_rankPointCarry -= (Real)whole;
		addRankPoints(whole);
	}
}

//-------------------------------------------------------------------------------------------------
AsciiString RA3PlayerTechManager::storePop()
{
	AsciiString n;
	if (!m_templateIdStore.empty())
	{
		n = m_templateIdStore.back();
		m_templateIdStore.pop_back();
	}
	return n;
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::crc(Xfer *xfer)
{
	xfer->xferInt(&m_rankLevel);
	xfer->xferInt(&m_rankPoints);
	xfer->xferInt(&m_techPoints);
	UnsignedShort techCount = (UnsignedShort)m_acquiredTechs.size();
	xfer->xferUnsignedShort(&techCount);
	for (size_t i = 0; i < m_acquiredTechs.size(); ++i)
	{
		UnsignedInt id = m_acquiredTechs[i] ? m_acquiredTechs[i]->getInstanceId() : 0u;
		xfer->xferUnsignedInt(&id);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 2;	// 2: the maximum of the ranks' points and what they gave
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	if (version >= 2)
	{
		xfer->xferInt(&m_maxTechPoints);
		xfer->xferInt(&m_rankTechPointsGiven);
	}

	xfer->xferInt(&m_rankLevel);
	xfer->xferInt(&m_rankPoints);
	xfer->xferInt(&m_prevRankPoints);
	xfer->xferInt(&m_nextRankPoints);
	xfer->xferInt(&m_techPoints);
	xfer->xferReal(&m_rankPointCarry);
	xfer->xferObjectID(&m_spellBookID);

	const Sage::Game game = m_playerTemplate ? m_playerTemplate->getGame() : Sage::currentGame();

	// Acquired PlayerTechs ("PlayerTechId" @ 0x00853110)
	UnsignedShort acqCount = (UnsignedShort)m_acquiredTechs.size();
	xfer->xferUnsignedShort(&acqCount);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_acquiredTechs.clear();
		for (UnsignedShort i = 0; i < acqCount; ++i)
		{
			AsciiString name;
			xfer->xferAsciiString(&name);
			if (TheRA3PlayerTechStore)
				if (const RA3PlayerTech *t = TheRA3PlayerTechStore->findPlayerTech(name, game))
					m_acquiredTechs.push_back(t);
		}
	}
	else
	{
		for (size_t i = 0; i < m_acquiredTechs.size(); ++i)
		{
			AsciiString name = m_acquiredTechs[i] ? m_acquiredTechs[i]->getName() : AsciiString::TheEmptyString;
			xfer->xferAsciiString(&name);
		}
	}

	// Disabled PlayerTechs (0x0083C3A0)
	UnsignedShort disCount = (UnsignedShort)m_disabledTechs.size();
	xfer->xferUnsignedShort(&disCount);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_disabledTechs.clear();
		for (UnsignedShort i = 0; i < disCount; ++i)
		{
			AsciiString name;
			xfer->xferAsciiString(&name);
			if (TheRA3PlayerTechStore)
				if (const RA3PlayerTech *t = TheRA3PlayerTechStore->findPlayerTech(name, game))
					m_disabledTechs.push_back(t);
		}
	}
	else
	{
		for (size_t i = 0; i < m_disabledTechs.size(); ++i)
		{
			AsciiString name = m_disabledTechs[i] ? m_disabledTechs[i]->getName() : AsciiString::TheEmptyString;
			xfer->xferAsciiString(&name);
		}
	}

	// Completed & In-Progress RA3 Player Upgrades
	UnsignedShort compCount = (UnsignedShort)m_completedUpgradeList.size();
	xfer->xferUnsignedShort(&compCount);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_completedUpgrades.clear();
		m_completedUpgradeList.clear();
		for (UnsignedShort i = 0; i < compCount; ++i)
		{
			AsciiString name;
			xfer->xferAsciiString(&name);
			if (TheRA3UpgradeCenter)
			{
				if (const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade(name, game))
				{
					m_completedUpgrades.set(u->getUpgradeMask());
					m_completedUpgradeList.push_back(u);
				}
			}
		}
	}
	else
	{
		for (size_t i = 0; i < m_completedUpgradeList.size(); ++i)
		{
			AsciiString name = m_completedUpgradeList[i]->getUpgradeName();
			xfer->xferAsciiString(&name);
		}
	}

	UnsignedShort progCount = (UnsignedShort)m_inProgressUpgradeList.size();
	xfer->xferUnsignedShort(&progCount);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_inProgressUpgrades.clear();
		m_inProgressUpgradeList.clear();
		for (UnsignedShort i = 0; i < progCount; ++i)
		{
			AsciiString name;
			xfer->xferAsciiString(&name);
			if (TheRA3UpgradeCenter)
			{
				if (const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade(name, game))
				{
					m_inProgressUpgrades.set(u->getUpgradeMask());
					m_inProgressUpgradeList.push_back(u);
				}
			}
		}
	}
	else
	{
		for (size_t i = 0; i < m_inProgressUpgradeList.size(); ++i)
		{
			AsciiString name = m_inProgressUpgradeList[i]->getUpgradeName();
			xfer->xferAsciiString(&name);
		}
	}

	// Shared SpecialPower Timers
	UnsignedShort timerCount = (UnsignedShort)m_sharedPowerTimers.size();
	xfer->xferUnsignedShort(&timerCount);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_sharedPowerTimers.clear();
		for (UnsignedShort i = 0; i < timerCount; ++i)
		{
			SharedPowerTimer t;
			xfer->xferUnsignedInt(&t.templateID);
			xfer->xferUnsignedInt(&t.readyFrame);
			m_sharedPowerTimers.push_back(t);
		}
	}
	else
	{
		for (auto it = m_sharedPowerTimers.begin(); it != m_sharedPowerTimers.end(); ++it)
		{
			UnsignedInt id = it->templateID;
			UnsignedInt rf = it->readyFrame;
			xfer->xferUnsignedInt(&id);
			xfer->xferUnsignedInt(&rf);
		}
	}

	// StoreTemplateID stack
	UnsignedShort storeN = (UnsignedShort)m_templateIdStore.size();
	xfer->xferUnsignedShort(&storeN);
	if (xfer->getXferMode() == XFER_LOAD)
		m_templateIdStore.resize(storeN);
	for (size_t i = 0; i < m_templateIdStore.size(); ++i)
		xfer->xferAsciiString(&m_templateIdStore[i]);
}
