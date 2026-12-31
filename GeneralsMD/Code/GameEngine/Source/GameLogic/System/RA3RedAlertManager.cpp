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
// RA3RedAlertManager.cpp -- Standalone 1:1 Red Alert 3 / Uprising per-player
// RedAlert & Threat runtime manager (retail 0x008557A0 / 0x008397A0).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3RedAlertManager.h"
#include "GameLogic/RA3RedAlertTemplate.h"

#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/Xfer.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Scripts.h"
#include "Common/LogicSwitch.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/Module/RA3RepairUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3DOTManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <algorithm>
#include <cmath>

#include <algorithm>

//-------------------------------------------------------------------------------------------------
RA3RedAlertManager::RA3RedAlertManager(Player *owner)
	: m_owner(owner), m_template(nullptr), m_threat(0.0f), m_redAlertStartFrame(0)
{
}

//-------------------------------------------------------------------------------------------------
RA3RedAlertManager::~RA3RedAlertManager()
{
}

namespace
{
/// CSE_RA3_REDALERT_STEPS_OLD=1: as before (RA3RedAlertManagerOld.inl)
Bool stepsOn()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_REDALERT_STEPS_OLD"));
}

/// (GameLogic +328 is 1, 2 or 4) players against each other, or the computer
Bool versus()
{
	return TheGameLogic->isInSkirmishGame() || TheGameLogic->isInMultiplayerGame();
}
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::init(const RA3RedAlertTemplate *tmpl)
{
	m_template = tmpl;
	m_threat = 0.0f;
	m_redAlertStartFrame = 0;
	m_level = 0;
	m_lastDecayFrame = 0;
	m_damageRaised = FALSE;
	m_shownLevel = NONE_SHOWN;
	m_alertShown = FALSE;
	m_deposit = 0;
}

//-------------------------------------------------------------------------------------------------
/// 0 yellow, 1 orange, 2 red (the original's 1 to 3): as update left it
Int RA3RedAlertManager::getThreatLevel() const
{
	return stepsOn() ? m_level : threatLevelOld();
}

//-------------------------------------------------------------------------------------------------
/** (83BDA0, E1) what the rank points are times */
Real RA3RedAlertManager::getTechPointMultiplier() const
{
	return m_template ? m_template->getTechPointMultiplier(getThreatLevel()) : 1.0f;
}

//-------------------------------------------------------------------------------------------------
/// (the scenarios) whole, and MaxAllowedThreat at most
void RA3RedAlertManager::setThreat(Real threat)
{
	if (!stepsOn())
		setThreatOld(threat);
	else if (m_template != nullptr)
		m_threat = std::min(floorf(std::max(threat, 0.0f)), m_template->getMaxAllowedThreat());
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::addThreat(Real amount)
{
	if (m_template && amount > 0.0f)
		setThreat(m_threat + amount);
}

//-------------------------------------------------------------------------------------------------
/** (79ECB0, E1) whatever dies: its price (BuildCost, without what changes it: 7DF7E0) times DeathThreatMultiplier to its player (8466C0), but not for
	* a SUICIDED or a PRODUCTION_CANCELLED one; times KillThreatMultiplier to another player whose object killed it (8467A0). A clone as any other
	* (CSE_RA3_CLONE_THREAT_OLD=1: neither) */
/*static*/ void RA3RedAlertManager::died(const Object *victim, const DamageInfo *damageInfo)
{
	if (!stepsOn())
		return;
	const char *cloneOld = CSE_LOGIC_ENV("CSE_RA3_CLONE_THREAT_OLD");
	if (cloneOld != nullptr && cloneOld[0] == '1' && RA3WeaponStatuses::isOn(victim, "CLONED"))
		return;
	const Real price = (Real)RA3ObjectResourceInfo::of(victim->getTemplate()).getBuildCost();
	Player *loser = victim->getControllingPlayer();
	RA3RedAlertManager *his = loser != nullptr ? RA3Player::of(loser)->getRA3RedAlertManager() : nullptr;
	const DeathType how = damageInfo->in.m_deathType;
	if (his != nullptr && his->m_template != nullptr && how != DEATH_SUICIDED && how != DEATH_PRODUCTION_CANCELLED)
		his->addThreat(price * his->m_template->getDeathThreatMultiplier());
	const Object *killer = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
	Player *winner = killer != nullptr ? killer->getControllingPlayer() : nullptr;
	RA3RedAlertManager *theirs = winner != nullptr && loser != nullptr && winner != loser ? RA3Player::of(winner)->getRA3RedAlertManager() : nullptr;
	if (theirs != nullptr && theirs->m_template != nullptr)
		theirs->addThreat(price * theirs->m_template->getKillThreatMultiplier());
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_REDALERT_STEPS_OLD=1: only what one kills for the rank points (addSkillPointsForKill)
void RA3RedAlertManager::onUnitKilled(Player *loser, Real victimBuildCost)
{
	if (stepsOn())
		return;
	if (m_template && victimBuildCost > 0.0f)
		addThreat(victimBuildCost * m_template->getKillThreatMultiplier());
	RA3RedAlertManager *his = loser ? RA3Player::of(loser)->getRA3RedAlertManager() : nullptr;
	if (his && his->getTemplate() && victimBuildCost > 0.0f)
		his->addThreat(victimBuildCost * his->getTemplate()->getDeathThreatMultiplier());
}

//-------------------------------------------------------------------------------------------------
Real RA3RedAlertManager::getThreatModifier(Int attribute) const
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !m_template || effectsOn())		// (each object has it)
		return 1.0f;
	if (m_owner && RA3Scripts::threatBonusDisabled(m_owner->getPlayerIndex()))
		return 1.0f;
	const AsciiString &name = m_template->getAreaEffect(getThreatLevel());
	return name.isEmpty() ? 1.0f : SageAttributeModifierPool::modifierValue(name, attribute);
}

//-------------------------------------------------------------------------------------------------
Real RA3RedAlertManager::getRedAlertModifier(Int attribute) const
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !m_template || m_redAlertStartFrame == 0)
		return 1.0f;
	const AsciiString &name = m_template->getRedAlertEffect();
	return name.isEmpty() ? 1.0f : SageAttributeModifierPool::modifierValue(name, attribute);
}

//-------------------------------------------------------------------------------------------------
Real RA3RedAlertManager::getProductionCostScale() const
{
	// (723F50, E1: a building with the modifier divides the price by it; the player has no part in it: 7DF7E0)
	return m_redAlertStartFrame == 0 || effectsOn() ? 1.0f : getRedAlertModifier(SageAttributeModifierPool::PRODUCTION_COST);
}

//-------------------------------------------------------------------------------------------------
Bool RA3RedAlertManager::isStructureBuildingDisabled() const
{
	return m_redAlertStartFrame != 0 && m_template && m_template->isDisableStructureBuilding();
}

//-------------------------------------------------------------------------------------------------
Bool RA3RedAlertManager::isNonRepairabilityDisabled() const
{
	return m_redAlertStartFrame != 0 && m_template && m_template->isDisableNonRepairability();
}

//-------------------------------------------------------------------------------------------------
Bool RA3RedAlertManager::isShowAllActive() const
{
	return m_redAlertStartFrame != 0 && m_template && m_template->isShowAllUnitsAndStructures();
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3RedAlertManager::getMaxDepositChunkSize() const
{
	return m_template ? m_template->getMaxDepositChunkSize() : 100u;
}

//-------------------------------------------------------------------------------------------------
/** (846CC0, E1; 859D50: every frame, before the rank points) more than a second after the last time the level's decay off the threat: every 16
	* frames; then the level anew. In a red alert, RedAlertBuildingDamageIncreaseTime after it began, more damage on what he has then */
void RA3RedAlertManager::update()
{
	if (!stepsOn() || m_template == nullptr)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now > m_lastDecayFrame + LOGICFRAMES_PER_SECOND)
	{
		m_threat = std::max(m_threat - m_template->getThreatDecayPerSecond(m_level), 0.0f);
		m_lastDecayFrame = now;
	}
	m_level = m_threat < m_template->getOrangeAreaThreatThreshold() ? 0 : m_threat < m_template->getRedAreaThreatThreshold() ? 1 : 2;
	showLevel();
	if (m_redAlertStartFrame != 0 && !m_alertShown && versus() && !Sage::isUprisingData())
		showAlert();		// (a file of before)
	if (m_redAlertStartFrame == 0 || m_damageRaised || !versus() || Sage::isUprisingData())	// (Uprising 85F120: no damage there)
		return;
	const UnsignedInt later = (UnsignedInt)( (Int)m_template->getBuildingDamageIncreaseTime() * LOGICFRAMES_PER_SECOND );
	if (now <= m_redAlertStartFrame + later)
		return;
	for (Object *obj : hisStructures())		// (846A50, 83C650, 4F73A0) instead of what each has on it
	{
		TheRA3DOTManager->clearForObject(obj->getID());
		wearAway(obj, m_template->getUpdatedBuildingDamagePerSecond());
	}
	m_damageRaised = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::startDeposit(UnsignedInt amount)
{
	if (!m_owner || !m_template || !TheGameLogic || amount == 0 || m_redAlertStartFrame != 0 || getThreatLevel() < 2)
		return;
	m_redAlertStartFrame = std::max(TheGameLogic->getFrame(), 1u);
	m_deposit = amount;
	// 0x84B260
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != m_owner || !o->isKindOf(KINDOF_CAN_ATTACK) || o->isKindOf(KINDOF_STRUCTURE) || o->isEffectivelyDead())
			continue;
		RA3ExperienceTracker *tracker = RA3ObjectExtension::experienceTracker(o);
		for (Int rank = -1; tracker && tracker->canGainExpForLevel(1) && tracker->getCurrentRank() != rank; )
		{
			rank = tracker->getCurrentRank();
			tracker->setMinVeterancyLevel(static_cast<VeterancyLevel>(rank), TRUE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::updateDeposit()
{
	if (m_deposit == 0)
		return;
	const UnsignedInt chunk = std::min(m_deposit, std::max(getMaxDepositChunkSize(), 1u));
	RA3Player::of(m_owner)->depositRA3Category(chunk, 20);
	m_deposit -= chunk;
	if (m_deposit == 0)
	{
		m_redAlertStartFrame = 0;
		m_threat = 0.0f;
	}
}

//-------------------------------------------------------------------------------------------------
/// (the callers' beat once a second)
void RA3RedAlertManager::updateOneSecond()
{
	if (!stepsOn())
		updateOneSecondOld();
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_REDALERT_EFFECTS_OLD=1: no object has the modifiers; the level's EXPERIENCE is asked for with the experience, the red alert's
/// RECHARGE_TIME shortens only the charges that run as it begins
Bool RA3RedAlertManager::effectsOn()
{
	return stepsOn() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_REDALERT_EFFECTS_OLD"));
}

/// (846880, 84AE00, E1) his UNITS_AND_STRUCTURES: no projectiles and the like
std::vector<Object *> RA3RedAlertManager::hisObjects() const
{
	std::vector<Object *> all;
	for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(m_owner->getPlayerIndex(), RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES))
		if (Object *obj = TheGameLogic->findObjectByID(id))
			all.push_back(obj);
	return all;
}

//-------------------------------------------------------------------------------------------------
/** (846880, 83C530, E1) another level: the area effect of the last one off all he has, the new one's on. The scripts can switch that off (846910):
	* then none */
void RA3RedAlertManager::showLevel()
{
	if (!effectsOn())
		return;
	const Int level = RA3Scripts::threatBonusDisabled(m_owner->getPlayerIndex()) ? (Int)NONE_SHOWN : m_level;
	if (level == m_shownLevel)
		return;
	const AsciiString off = m_shownLevel != NONE_SHOWN ? m_template->getAreaEffect(m_shownLevel) : AsciiString::TheEmptyString;
	const AsciiString on = level != NONE_SHOWN ? m_template->getAreaEffect(level) : AsciiString::TheEmptyString;
	for (Object *obj : hisObjects())
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
		{
			if (off.isNotEmpty())
				pool->remove(off);
			if (on.isNotEmpty())
				pool->add(on);
		}
	m_shownLevel = level;
}

//-------------------------------------------------------------------------------------------------
/** (83C570, E1) RedAlertEffect for good on all he has as it begins; what he gets later has it not */
void RA3RedAlertManager::showAlert()
{
	if (!effectsOn())
		return;
	m_alertShown = TRUE;
	const AsciiString &effect = m_template->getRedAlertEffect();
	if (effect.isEmpty())
		return;
	for (Object *obj : hisObjects())
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
			pool->add(effect);
}

//-------------------------------------------------------------------------------------------------
/** (83C6A0, E1) a new one of his: the area effect of the level that shows */
void RA3RedAlertManager::onObjectCreated(Object *obj)
{
	if (!effectsOn() || m_template == nullptr || m_shownLevel == NONE_SHOWN || m_template->getAreaEffect(m_shownLevel).isEmpty())
		return;
	if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
		pool->add(m_template->getAreaEffect(m_shownLevel));
}

//-------------------------------------------------------------------------------------------------
/** (73E190, E1) between players, in his red alert no building that is ready is put down, whatever DisableStructureBuilding says.
	* CSE_RA3_REDALERT_PLACE_OLD=1: as ever */
Bool RA3RedAlertManager::keepsBuildings() const
{
	return m_redAlertStartFrame != 0 && versus() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_REDALERT_PLACE_OLD"));
}

//-------------------------------------------------------------------------------------------------
std::vector<Object *> RA3RedAlertManager::hisStructures() const
{
	std::vector<Object *> all;
	for (Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject())
		if (obj->getControllingPlayer() == m_owner && obj->isKindOf(KINDOF_STRUCTURE))
			all.push_back(obj);
	return all;
}

//-------------------------------------------------------------------------------------------------
/** (83F5A0, 4F7320, E1) UNRESISTABLE, a second from now and every second, for good: the damage over time does it, whoever has it later */
void RA3RedAlertManager::wearAway(Object *obj, Real damage)
{
	TheRA3DOTManager->addDOT(obj, damage, LOGICFRAMES_PER_SECOND, 0, INVALID_ID, DAMAGE_UNRESISTABLE, DEATH_NORMAL, FALSE);
}

//-------------------------------------------------------------------------------------------------
/** (842660, E1) a structure put down in his red alert: RedAlertBuildingDamagePerSecond, also when the others take more by now (the original's own) */
void RA3RedAlertManager::onStructureCreated(Object *structure)
{
	if (stepsOn() && !Sage::isUprisingData() && m_template != nullptr && m_redAlertStartFrame != 0 && structure->isKindOf(KINDOF_STRUCTURE) &&
		!RA3Scripts::threatBonusDisabled(m_owner->getPlayerIndex()))
		wearAway(structure, m_template->getBuildingDamagePerSecond());
}

//-------------------------------------------------------------------------------------------------
/** (84AE00, E1) from the red level only, once: the announcement (the others': the enemies' one, but for his allies); between players: what he has
	* wears away, its powers charge by RedAlertEffect, its buildings are not repaired any more (83C5D0), everything of his is seen by all.
	* CSE_RA3_REDALERT_STEPS_OLD=1: from any level. In a mission nothing at all (its first question, 4D5400: the modes 5 to 8).
	* CSE_RA3_REDALERT_MISSION_OLD=1: there the announcement and the alert, as before */
void RA3RedAlertManager::activateRedAlert()
{
	// Uprising 854F10: it has no other than a challenge's (startDeposit)
	if (Sage::isUprisingData())
		return;
	if (!stepsOn())
	{
		activateRedAlertOld();
		return;
	}
	if (m_owner == nullptr || m_template == nullptr || m_redAlertStartFrame != 0 || m_level != 2)
		return;
	if (TheGameLogic->isInSinglePlayerGame() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_REDALERT_MISSION_OLD")))
		return;
	m_redAlertStartFrame = std::max(TheGameLogic->getFrame(), 1u);
	const Player *local = rts::getObservedOrLocalPlayer();
	RA3Eva::get()->playRA3(local == m_owner ? m_template->getEvaInitiateOwner() :
		local != nullptr && local->getRelationship(m_owner->getDefaultTeam()) == ALLIES ? m_template->getEvaInitiateAlly() :
		m_template->getEvaInitiateEnemy());
	if (!versus())
		return;
	for (Object *obj : hisStructures())
		wearAway(obj, m_template->getBuildingDamagePerSecond());
	if (effectsOn())
		showAlert();
	else
		chargeFaster();
	if (!m_template->isDisableNonRepairability())
		for (Object *obj : hisStructures())
			if (RA3RepairUpdate *repair = RA3RepairUpdate::of(obj))
				repair->forbid();
	if (m_template->isShowAllUnitsAndStructures())
		for (Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject())
			if (obj->getControllingPlayer() == m_owner)
				obj->handlePartitionCellMaintenance();
}

//-------------------------------------------------------------------------------------------------
/// RedAlertEffect's RECHARGE_TIME on what his powers still have to wait (as before: 83C570 puts the modifier on each; how it reaches a charge that
/// runs was not read)
void RA3RedAlertManager::chargeFaster()
{
	const Real recharge = getRedAlertModifier(SageAttributeModifierPool::RECHARGE_TIME);
	const UnsignedInt now = TheGameLogic->getFrame();
	if (recharge == 1.0f)
		return;
	for (Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != m_owner)
			continue;
		for (BehaviorModule **module = obj->getBehaviorModules(); *module != nullptr; ++module)
		{
			RA3SpecialPowerModule *power = RA3SpecialPowerModule::fromBehavior(*module);
			const UnsignedInt ready = power != nullptr ? power->getReadyFrame() : 0;
			if (ready > now && ready != 0xFFFFFFFF)
				power->setReadyFrame(now + (UnsignedInt)REAL_TO_INT_CEIL((ready - now) * recharge));
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3RedAlertManager::crc(Xfer *xfer)
{
	xfer->xferReal(&m_threat);
	xfer->xferUnsignedInt(&m_redAlertStartFrame);
}

//-------------------------------------------------------------------------------------------------
/** what 8397A0 (E1) keeps: the threat, when it last decayed, whether and since when there is a red alert, whether its damage is raised, the level.
	* Version Info
	* 1: the threat, since when the red alert
	* 2: the rest
	* 3: which effects his objects have */
void RA3RedAlertManager::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	xfer->xferReal(&m_threat);
	xfer->xferUnsignedInt(&m_redAlertStartFrame);
	if (version >= 2)
	{
		xfer->xferUnsignedInt(&m_lastDecayFrame);
		xfer->xferInt(&m_level);
		xfer->xferBool(&m_damageRaised);
	}
	if (version >= 3)
	{
		xfer->xferInt(&m_shownLevel);
		xfer->xferBool(&m_alertShown);
	}
}

#include "RA3RedAlertManagerOld.inl"
