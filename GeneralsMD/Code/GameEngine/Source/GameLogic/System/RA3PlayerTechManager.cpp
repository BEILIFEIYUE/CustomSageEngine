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
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/RA3FXList.h"
#include "GameLogic/AIPathfind.h"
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

	if (tmpl->hasPlayerTechManager())
	{
		m_techPoints = (Int)tmpl->getInitialTechPoints();
		if (tmpl->getDefaultTech())
			grantTech(tmpl->getDefaultTech(), FALSE);
		if (!tmpl->getTechRanks().empty())
			setRankLevel(1);
		else
			m_rankLevel = 1;
	}
	else
	{
		m_rankLevel = 1;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::applyInitialFactionUpgrades()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_FACTION_UPGRADE_OLD");
	if (!m_playerTemplate || !TheGlobalData || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() ||
	    (old != nullptr && old[0] == '1'))
		return;

	static const Bool log = getenv("GGC_RA3_ASSIST_LOG") != nullptr && getenv("GGC_RA3_ASSIST_LOG")[0] == '1';
	const std::vector<const RA3UpgradeTemplate *> &initial = m_playerTemplate->getInitialUpgrades();
	for (size_t i = 0; i < initial.size(); ++i)
	{
		const RA3UpgradeTemplate *u = initial[i];
		const Bool given = u != nullptr && u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER;
		if (given)
			addUpgrade(u, RA3_UPGRADE_STATUS_COMPLETE);
		if (log && u)
		{
			fprintf(stderr, "[factionupgrade] player %d (%s): %s %s\n",
			        m_owner ? (int)m_owner->getPlayerIndex() : -1,
			        m_playerTemplate->getSide().str(),
			        u->getUpgradeName().str(),
			        given ? "given at its start" : "NOT given (no such player upgrade)");
		}
	}
}

//-------------------------------------------------------------------------------------------------
Int RA3PlayerTechManager::getMaxRankLevel() const
{
	if (!m_playerTemplate || m_playerTemplate->getTechRanks().empty())
		return 1;
	return (Int)m_playerTemplate->getTechRanks().size();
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
Bool RA3PlayerTechManager::addRankPoints(Int delta)
{
	if (!m_owner || !m_playerTemplate || m_playerTemplate->getTechRanks().empty())
		return FALSE;

	delta = (Int)ceilf(m_owner->getSkillPointsModifier() * INT_TO_REAL(delta));
	if (delta == 0)
		return FALSE;

	const Int maxRanks = getMaxRankLevel();
	const Int pointCap = m_playerTemplate->getCumulativePointsForRank(maxRanks);
	m_rankPoints = std::min(pointCap, m_rankPoints + delta);
	if (m_rankPoints < 0)
		m_rankPoints = 0;

	Bool gained = FALSE;
	while (m_rankPoints >= m_nextRankPoints && m_rankLevel < maxRanks)
	{
		setRankLevel(m_rankLevel + 1);
		gained = TRUE;
	}
	return gained;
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
Bool RA3PlayerTechManager::hasTech(const RA3PlayerTech *tech) const
{
	if (!tech)
		return FALSE;
	return std::find(m_acquiredTechs.begin(), m_acquiredTechs.end(), tech) != m_acquiredTechs.end();
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTechManager::hasPrerequisites(const RA3PlayerTech *tech) const
{
	if (!tech)
		return FALSE;
	const std::vector<const RA3PlayerTech *> &deps = tech->getTechDependencies();
	for (size_t i = 0; i < deps.size(); ++i)
	{
		if (!hasTech(deps[i]))
			return FALSE;
	}
	return TRUE;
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
Bool RA3PlayerTechManager::canPurchaseTech(const RA3PlayerTech *tech) const
{
	// Retail IDA 0x00886540: cost > 0 && cost <= techPoints && !hasTech && hasPrerequisites && !isDisabled
	if (!tech)
		return FALSE;
	const UnsignedInt cost = tech->getTechPointsRequired();
	if (cost == 0 || (Int)cost > m_techPoints)
		return FALSE;
	if (hasTech(tech) || isTechDisabled(tech) || !hasPrerequisites(tech))
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTechManager::purchaseTech(const RA3PlayerTech *tech)
{
	// Retail IDA 0x008543B0: deduct points and grantTech (no ZH AcademyStats side effects!)
	if (!canPurchaseTech(tech))
		return FALSE;
	addTechPoints(-(Int)tech->getTechPointsRequired());
	return grantTech(tech, TRUE);
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTechManager::grantTech(const RA3PlayerTech *tech, Bool playEffects)
{
	// Retail IDA 0x00854300 / EP1 0x00862A80
	if (!tech || hasTech(tech))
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

	if (playEffects && tech->getGrantFXId() != 0)
	{
		// EP1 GrantFX (e.g. FX_YurikoPowerUp on Yuriko's 9 skill protocols)
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() == m_owner && !o->isEffectivelyDead() && o->getID() != m_spellBookID &&
			    RA3GameObjectTemplate::isNamedKindOf(o->getTemplate(), "COMMANDO"))
			{
				RA3FXListStore::playFXListById(tech->getGrantFXId(), o->getPosition(), o->getTransformMatrix(), o, nullptr, nullptr);
			}
		}
	}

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
			}
			if (leechOn)
			{
				spm->ra3Leech(tech);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Real RA3PlayerTechManager::getProductionBonus(Int which) const
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || which < 0 || which > 2 || !ThePlayerList || !m_owner)
		return 0.0f;

	Real bonus = 0.0f;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *p = ThePlayerList->getNthPlayer(i);
		const RA3PlayerTechManager *ptm = p ? p->getRA3PlayerTechManager() : nullptr;
		const RA3PlayerTemplate *pt = ptm ? ptm->getPlayerTemplate() : nullptr;
		if (!pt || pt->getTechProductionBonuses().empty())
			continue;

		const Bool mine = (p == m_owner);
		const Bool ally = !mine && p->getDefaultTeam() && m_owner->getDefaultTeam() &&
		                  m_owner->getRelationship(p->getDefaultTeam()) == ALLIES &&
		                  p->getRelationship(m_owner->getDefaultTeam()) == ALLIES;
		if (!mine && !ally)
			continue;

		const std::vector<RA3TechProductionBonusInfo> &bonuses = pt->getTechProductionBonuses();
		for (size_t k = 0; k < bonuses.size(); ++k)
		{
			if (bonuses[k].requiredTech && ptm->hasTech(bonuses[k].requiredTech))
				bonus += mine ? bonuses[k].mine[which] : bonuses[k].allies[which];
		}
	}
	return bonus;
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
void RA3PlayerTechManager::addUpgrade(const RA3UpgradeTemplate *upg, RA3UpgradeStatusType status)
{
	if (!upg)
		return;

	if (status == RA3_UPGRADE_STATUS_IN_PRODUCTION)
	{
		m_inProgressUpgrades.set(upg->getUpgradeMask());
		if (std::find(m_inProgressUpgradeList.begin(), m_inProgressUpgradeList.end(), upg) == m_inProgressUpgradeList.end())
			m_inProgressUpgradeList.push_back(upg);
	}
	else if (status == RA3_UPGRADE_STATUS_COMPLETE)
	{
		m_inProgressUpgrades.clear(upg->getUpgradeMask());
		auto itProg = std::find(m_inProgressUpgradeList.begin(), m_inProgressUpgradeList.end(), upg);
		if (itProg != m_inProgressUpgradeList.end())
			m_inProgressUpgradeList.erase(itProg);

		const Bool wasNew = !hasUpgradeComplete(upg);
		m_completedUpgrades.set(upg->getUpgradeMask());
		if (std::find(m_completedUpgradeList.begin(), m_completedUpgradeList.end(), upg) == m_completedUpgradeList.end())
			m_completedUpgradeList.push_back(upg);

		if (wasNew && m_owner)
		{
			// Refresh all objects owned by this player so their RA3UpgradeModules fire immediately
			for (Player::PlayerTeamList::const_iterator it = m_owner->getPlayerTeams()->begin();
			     it != m_owner->getPlayerTeams()->end(); ++it)
			{
				for (DLINK_ITERATOR<Team> iter = (*it)->iterate_TeamInstanceList(); !iter.done(); iter.advance())
				{
					Team *team = iter.cur();
					if (!team)
						continue;
					for (DLINK_ITERATOR<Object> iterObj = team->iterate_TeamMemberList(); !iterObj.done(); iterObj.advance())
					{
						if (Object *obj = iterObj.cur())
							obj->updateUpgradeModules();
					}
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::removeUpgrade(const RA3UpgradeTemplate *upg)
{
	if (!upg)
		return;
	const Bool wasCompleted = hasUpgradeComplete(upg);
	m_inProgressUpgrades.clear(upg->getUpgradeMask());
	m_completedUpgrades.clear(upg->getUpgradeMask());
	auto it1 = std::find(m_inProgressUpgradeList.begin(), m_inProgressUpgradeList.end(), upg);
	if (it1 != m_inProgressUpgradeList.end())
		m_inProgressUpgradeList.erase(it1);
	auto it2 = std::find(m_completedUpgradeList.begin(), m_completedUpgradeList.end(), upg);
	if (it2 != m_completedUpgradeList.end())
		m_completedUpgradeList.erase(it2);
	if (wasCompleted && m_owner && RA3WeaponSet::ra3NativeWeaponSlotsOn())
	{
		for (Player::PlayerTeamList::const_iterator it = m_owner->getPlayerTeams()->begin();
		     it != m_owner->getPlayerTeams()->end(); ++it)
		{
			for (DLINK_ITERATOR<Team> iter = (*it)->iterate_TeamInstanceList(); !iter.done(); iter.advance())
			{
				Team *team = iter.cur();
				if (!team)
					continue;
				for (DLINK_ITERATOR<Object> iterObj = team->iterate_TeamMemberList(); !iterObj.done(); iterObj.advance())
				{
					if (Object *obj = iterObj.cur())
						RA3ObjectExtension::refreshNativeWeaponSet(obj);
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3PlayerTechManager::hasSharedPowerTimer(const RA3SpecialPowerTemplate *sp) const
{
	if (!sp)
		return FALSE;
	const UnsignedInt id = sp->getID();
	for (auto it = m_sharedPowerTimers.begin(); it != m_sharedPowerTimers.end(); ++it)
	{
		if (it->templateID == id)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::resetOrStartSpecialPowerReadyFrame(const RA3SpecialPowerTemplate *sp)
{
	if (!sp || !TheGameLogic)
		return;
	const UnsignedInt id = sp->getID();
	const UnsignedInt now = TheGameLogic->getFrame();
	for (auto it = m_sharedPowerTimers.begin(); it != m_sharedPowerTimers.end(); ++it)
	{
		if (it->templateID == id)
		{
			it->readyFrame = now + sp->getReloadFrames();
			return;
		}
	}
	addNewSharedSpecialPowerTimer(sp, now);
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3PlayerTechManager::getOrStartSpecialPowerReadyFrame(const RA3SpecialPowerTemplate *sp)
{
	if (!sp || !TheGameLogic)
		return 0;
	const UnsignedInt id = sp->getID();
	const UnsignedInt now = TheGameLogic->getFrame();
	for (auto it = m_sharedPowerTimers.begin(); it != m_sharedPowerTimers.end(); ++it)
	{
		if (it->templateID == id)
			return it->readyFrame;
	}
	addNewSharedSpecialPowerTimer(sp, now);
	return now;
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::expressSpecialPowerReadyFrame(const RA3SpecialPowerTemplate *sp, UnsignedInt frame)
{
	if (!sp)
		return;
	const UnsignedInt id = sp->getID();
	for (auto it = m_sharedPowerTimers.begin(); it != m_sharedPowerTimers.end(); ++it)
	{
		if (it->templateID == id)
		{
			it->readyFrame = frame;
			return;
		}
	}
	addNewSharedSpecialPowerTimer(sp, frame);
}

//-------------------------------------------------------------------------------------------------
void RA3PlayerTechManager::addNewSharedSpecialPowerTimer(const RA3SpecialPowerTemplate *sp, UnsignedInt frame)
{
	if (!sp)
		return;
	SharedPowerTimer t;
	t.templateID = sp->getID();
	t.readyFrame = frame;
	m_sharedPowerTimers.push_back(t);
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
void RA3PlayerTechManager::update()
{
	if (!m_owner || !TheGameLogic)
		return;

	// Per-frame shared special-power timer maintenance (0x006E40E0)
	updateSharedPowerTimers();

	// Per-second threat decay, RedAlert building damage, and TechRank point accumulation
	if (TheGameLogic->getFrame() == 0 || TheGameLogic->getFrame() % LOGICFRAMES_PER_SECOND != 0)
		return;

	RA3RedAlertManager *ram = m_owner->getRA3RedAlertManager();
	const Real techMult = ram ? ram->getTechPointMultiplier() : 1.0f;
	if (ram)
		ram->updateOneSecond();

	if (!m_playerTemplate || !m_playerTemplate->hasPlayerTechManager() || m_owner->isPlayerObserver() ||
	    m_playerTemplate->getTechRankPointsPerSecond() == 0)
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
